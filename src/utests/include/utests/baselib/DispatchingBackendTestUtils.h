/*
 * This file is part of the swblocks-baselib library.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef __UTEST_DISPATCHINGBACKENDTESTUTILS_H_
#define __UTEST_DISPATCHINGBACKENDTESTUTILS_H_

#include <baselib/messaging/AcceptorNotify.h>
#include <baselib/messaging/BackendProcessing.h>
#include <baselib/messaging/BackendProcessingBase.h>

#include <baselib/tasks/Task.h>
#include <baselib/tasks/TaskBase.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/Uuid.h>
#include <baselib/core/BaseIncludes.h>

#include <atomic>
#include <cstddef>
#include <cstring>
#include <string>

#include <utests/baselib/Utf.h>

/*
 * What the cases on the broker's dispatching backend share between utf_baselib_io and utf_baselib_io2
 */

namespace utest
{
    template
    <
        typename T
    >
    void chkTaskCompletedOkOrRunning( SAA_in const bl::om::ObjPtr< T >& task )
    {
        if( bl::tasks::Task::Completed != task -> getState() )
        {
            return;
        }

        if( task -> isFailed() )
        {
            bl::cpp::safeRethrowException( task -> exception() );
        }
    }

    /*
     * This mock also implements messaging::AcceptorNotify - it is the hook a proxy broker
     * uses to reject an unauthorized peer, and no other implementation of that interface
     * exists in the test tree, so without it
     * BrokerDispatchingBackendProcessing::peerConnectedNotify() returns false (a
     * synchronous no-op), the notify task always succeeds and the only half of
     * notifyTaskCompletedContinuationCallback() which has any effect is never executed
     *
     * With m_rejectPeers unset it still returns false, so the existing users of this mock
     * are unaffected
     */

    class LocalBackendProcessing :
        public bl::messaging::BackendProcessingBase,
        public bl::messaging::AcceptorNotify
    {
        BL_QITBL_BEGIN()
            BL_QITBL_ENTRY_CHAIN_BASE( bl::messaging::BackendProcessingBase )
            BL_QITBL_ENTRY( bl::messaging::AcceptorNotify )
        BL_QITBL_END( bl::messaging::BackendProcessing )

    protected:

        typedef LocalBackendProcessing                                              this_type;

        const std::size_t                                                           m_dataExpectedOffset;
        const std::string                                                           m_dataProcessed;
        const std::string                                                           m_dataUnprocessed;

        std::atomic< std::size_t >                                                  m_peerConnectedCalls;
        bl::cpp::ScalarTypeIniter< bool >                                           m_rejectPeers;

        LocalBackendProcessing(
            SAA_in              const std::size_t                                   dataExpectedOffset,
            SAA_in              std::string&&                                       dataProcessed,
            SAA_in              std::string&&                                       dataUnprocessed
            )
            :
            m_dataExpectedOffset( dataExpectedOffset ),
            m_dataProcessed( BL_PARAM_FWD( dataProcessed ) ),
            m_dataUnprocessed( BL_PARAM_FWD( dataUnprocessed ) ),
            m_peerConnectedCalls( 0U )
        {
        }

        void processBlock( SAA_in const bl::om::ObjPtrCopyable< bl::data::DataBlock >& dataBlock )
        {
            const auto protocolDataOffsetIn = dataBlock -> offset1();

            UTF_REQUIRE_EQUAL( protocolDataOffsetIn, m_dataExpectedOffset );

            UTF_REQUIRE( ( m_dataExpectedOffset + m_dataProcessed.size() ) == dataBlock -> size() );

            UTF_REQUIRE_EQUAL(
                0,
                std::memcmp(
                    dataBlock -> begin() + m_dataExpectedOffset,
                    m_dataUnprocessed.c_str(),
                    m_dataUnprocessed.size()
                    )
                );

            std::memcpy(
                dataBlock -> begin() + m_dataExpectedOffset,
                m_dataProcessed.c_str(),
                m_dataProcessed.size()
                );
        }

    public:

        virtual auto createBackendProcessingTask(
            SAA_in                  const OperationId                               operationId,
            SAA_in                  const CommandId                                 commandId,
            SAA_in                  const bl::uuid_t&                               sessionId,
            SAA_in                  const bl::uuid_t&                               chunkId,
            SAA_in_opt              const bl::uuid_t&                               sourcePeerId,
            SAA_in_opt              const bl::uuid_t&                               targetPeerId,
            SAA_in_opt              const bl::om::ObjPtr< bl::data::DataBlock >&    data
            )
            -> bl::om::ObjPtr< bl::tasks::Task > OVERRIDE
        {
            BL_UNUSED( operationId );
            BL_UNUSED( commandId );
            BL_UNUSED( sessionId );
            BL_UNUSED( chunkId );
            BL_UNUSED( sourcePeerId );
            BL_UNUSED( targetPeerId );

            /*
             * The mock now has two om::Object base subobjects (BackendProcessingBase and
             * AcceptorNotify), so the interface the reference is taken through has to be
             * named explicitly - same idiom as utest::BackendImplTestT
             */

            typedef bl::om::ObjPtrCopyable
            <
                this_type,
                bl::messaging::BackendProcessing        /* addRef() interface */
            >
            copyable_ptr_t;

            return bl::tasks::SimpleTaskImpl::createInstance< bl::tasks::Task >(
                bl::cpp::bind(
                    &this_type::processBlock,
                    copyable_ptr_t::acquireRef( this ),
                    bl::om::ObjPtrCopyable< bl::data::DataBlock >( data )
                    )
                );
        }

        /*
         * AcceptorNotify implementation
         */

        std::size_t peerConnectedCalls() const NOEXCEPT
        {
            return m_peerConnectedCalls;
        }

        void rejectPeers( SAA_in const bool rejectPeers ) NOEXCEPT
        {
            m_rejectPeers = rejectPeers;
        }

        virtual bool peerConnectedNotify(
            SAA_in                  const bl::uuid_t&                               peerId,
            SAA_in_opt              bl::tasks::CompletionCallback&&                 completionCallback
            )
            OVERRIDE
        {
            BL_UNUSED( completionCallback );

            ++m_peerConnectedCalls;

            if( m_rejectPeers )
            {
                /*
                 * Any exception will do - the point is that the notify task must fail
                 */

                BL_THROW(
                    bl::SecurityException(),
                    BL_MSG()
                        << "The peer with id "
                        << peerId
                        << " is not authorized"
                    );
            }

            /*
             * false means the operation completed synchronously
             */

            return false;
        }

        virtual bool peerDisconnectedNotify(
            SAA_in                  const bl::uuid_t&                               peerId,
            SAA_in_opt              bl::tasks::CompletionCallback&&                 completionCallback
            )
            OVERRIDE
        {
            BL_UNUSED( peerId );
            BL_UNUSED( completionCallback );

            return false;
        }
    };

    typedef bl::om::ObjectImpl< LocalBackendProcessing > LocalBackendProcessingImpl;

} // utest

#endif /* __UTEST_DISPATCHINGBACKENDTESTUTILS_H_ */
