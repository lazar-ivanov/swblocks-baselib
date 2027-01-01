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

#ifndef __UTEST_RESTBRIDGETESTUTILS_H_
#define __UTEST_RESTBRIDGETESTUTILS_H_

#include <baselib/rest/HttpServerBackendMessagingBridge.h>

#include <baselib/messaging/BackendProcessing.h>
#include <baselib/messaging/BackendProcessingBase.h>
#include <baselib/messaging/MessagingUtils.h>

#include <baselib/httpserver/Request.h>
#include <baselib/httpserver/Response.h>

#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/ExecutionQueueImpl.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TaskBase.h>

#include <baselib/data/models/JsonMessaging.h>
#include <baselib/data/DataBlock.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/Uuid.h>
#include <baselib/core/BaseIncludes.h>

#include <atomic>
#include <cstddef>
#include <functional>
#include <string>
#include <unordered_set>
#include <utility>

#include <utests/baselib/Utf.h>

/*
 * The state of the messaging bridge by itself, for the cases on its table and on the replies: without the bridge around
 * it no timer runs unless a case calls it, and the table can be read and changed
 */

namespace utest
{
    namespace restbridge
    {
        typedef bl::om::ObjPtrCopyable< bl::data::DataBlock >                   block_t;
        typedef bl::om::ObjPtrCopyable< bl::tasks::Task >                       task_ptr_t;

        /**
         * @brief Waits, BOUNDED, until something is so. There is no event for what the cases wait for, so it is polled
         */

        inline bool waitUntil( SAA_in const std::function< bool () >& isSo )
        {
            const auto deadline = bl::os::chrono::steady_clock::now() + bl::os::chrono::seconds( 30 );

            while( ! isSo() )
            {
                if( bl::os::chrono::steady_clock::now() >= deadline )
                {
                    return false;
                }

                bl::os::sleep( bl::time::milliseconds( 2 ) );
            }

            return true;
        }

        /**
         * @brief The conversation id of a message, as a backend reads it
         */

        inline bl::uuid_t idOf( SAA_in const block_t& message )
        {
            return bl::uuids::string2uuid(
                bl::messaging::MessagingUtils::deserializeBlockToObjects( message, true /* brokerProtocolOnly */ )
                    .first -> conversationId()
                );
        }

        /**
         * @brief A message with this content. 'metadata' is the JSON text of a reply's metadata, or empty for none
         */

        inline block_t messageFor(
            SAA_in          const bl::uuid_t&                                   conversationId,
            SAA_in_opt      const std::string&                                  metadata = std::string(),
            SAA_in_opt      const std::string&                                  content = std::string()
            )
        {
            auto protocol =
                "{ \"messageType\": \"AsyncRpcDispatch\", \"messageId\": \"" +
                bl::uuids::uuid2string( bl::uuids::create() ) +
                "\", \"conversationId\": \"" + bl::uuids::uuid2string( conversationId ) + "\"";

            if( ! metadata.empty() )
            {
                protocol += ", \"passThroughUserData\": { \"httpResponseMetadata\": " + metadata + " }";
            }

            protocol += " }";

            const auto block = bl::data::DataBlock::createInstance();

            block -> reset();
            block -> write( content.data(), content.size() );
            block -> setOffset1( block -> size() );
            block -> write( protocol.data(), protocol.size() );

            return block_t( block );
        }

        /**
         * @brief What the broker does to a message before it hands it on: it writes the ids of both peers into the
         * protocol part, and who the sender is in place of its token. Throws if the block has no room for that
         */

        inline void writeAsTheBroker( SAA_in const block_t& message )
        {
            using namespace bl;

            const auto principal = dm::messaging::SecurityPrincipal::createInstance();

            principal -> sid( "S-1-5-21-3623811015-3361044348-30300820-1013" );
            principal -> givenName( std::string( 64U, 'g' ) );
            principal -> familyName( std::string( 64U, 'f' ) );
            principal -> email( std::string( 254U, 'e' ) );

            const auto identity = dm::messaging::PrincipalIdentityInfo::createInstance();

            identity -> securityPrincipal( principal );

            const auto protocol =
                messaging::MessagingUtils::deserializeBlockToObjects( message, true /* brokerProtocolOnly */ ).first;

            protocol -> principalIdentityInfo( identity );

            messaging::MessagingUtils::updateBrokerProtocolMessageInBlock(
                protocol,
                message,
                uuids::create()                                                 /* sourcePeerId */,
                uuids::create()                                                 /* targetPeerId */
                );
        }

        /**
         * @brief The metadata of a reply with this status
         */

        inline std::string metadataOf( SAA_in const int status )
        {
            return "{ \"httpStatusCode\": " + std::to_string( status ) + ", \"contentType\": \"text/plain\" }";
        }

        /**
         * @brief A messaging backend whose sends do what a case says
         */

        class ScriptedMessagingBackend : public bl::messaging::BackendProcessingBase
        {
        public:

            typedef std::function< void ( SAA_in const block_t& message ) >     send_t;

        protected:

            send_t                                                              m_send;
            std::atomic< std::size_t >                                          m_sends;

            ScriptedMessagingBackend()
                :
                m_sends( 0U )
            {
            }

        public:

            /**
             * @brief To be set while nothing is sent
             */

            void onSend( SAA_in const send_t& send )
            {
                m_send = send;
            }

            /**
             * @brief How many sends have run. The bridge makes the task of a send before it knows whether it will
             */

            std::size_t sends() const NOEXCEPT
            {
                return m_sends;
            }

            virtual auto createBackendProcessingTask(
                SAA_in                  const OperationId                       operationId,
                SAA_in                  const CommandId                         commandId,
                SAA_in                  const bl::uuid_t&                       sessionId,
                SAA_in                  const bl::uuid_t&                       chunkId,
                SAA_in_opt              const bl::uuid_t&                       sourcePeerId,
                SAA_in_opt              const bl::uuid_t&                       targetPeerId,
                SAA_in_opt              const bl::om::ObjPtr< bl::data::DataBlock >&  data
                )
                -> bl::om::ObjPtr< bl::tasks::Task > OVERRIDE
            {
                BL_UNUSED( operationId );
                BL_UNUSED( commandId );
                BL_UNUSED( sessionId );
                BL_UNUSED( chunkId );
                BL_UNUSED( sourcePeerId );
                BL_UNUSED( targetPeerId );

                const auto message = block_t::acquireRef( data.get() );

                return bl::tasks::SimpleTaskImpl::createInstance< bl::tasks::Task >(
                    [ this, message ]() -> void
                    {
                        ++m_sends;

                        if( m_send )
                        {
                            m_send( message );
                        }
                    }
                    );
            }
        };

        typedef bl::om::ObjectImpl< ScriptedMessagingBackend >                  ScriptedMessagingBackendImpl;

        /**
         * @brief Names what is the bridge's own. Nobody makes one
         */

        class BridgeTypes : public bl::rest::HttpServerBackendMessagingBridgeT<>
        {
        public:

            typedef SharedStateT<>                                              state_t;

            static std::size_t maxRequestsInFlight() NOEXCEPT
            {
                return static_cast< std::size_t >( MAX_REQUESTS_IN_FLIGHT );
            }
        };

        class StateProbe : public BridgeTypes::state_t
        {
        protected:

            typedef BridgeTypes::state_t                                        base_type;

            explicit StateProbe( SAA_in bl::om::ObjPtr< bl::messaging::BackendProcessing >&& messagingBackend )
                :
                base_type(
                    nullptr                                                     /* controlToken */,
                    BL_PARAM_FWD( messagingBackend ),
                    bl::uuids::create()                                         /* sourcePeerId */,
                    bl::uuids::create()                                         /* targetPeerId */,
                    bl::data::datablocks_pool_type::createInstance(),
                    std::unordered_set< std::string >()                         /* tokenCookieNames */,
                    std::string()                                               /* tokenTypeDefault */,
                    std::string()                                               /* tokenDataDefault */,
                    requestTimeout(),
                    false                                                       /* serverAuthenticationRequired */,
                    std::string()                                               /* expectedSecurityId */
                    )
            {
            }

        public:

            static auto requestTimeout() -> bl::time::time_duration
            {
                return bl::time::seconds( 60 );
            }

            std::size_t size()
            {
                BL_MUTEX_GUARD( m_lock );

                return m_requestsInFlight.size();
            }

            /**
             * @brief Puts requests into the table which are waiting for their replies
             */

            void fill( SAA_in const std::size_t count )
            {
                BL_MUTEX_GUARD( m_lock );

                for( std::size_t i = 0U; i < count; ++i )
                {
                    auto& info = m_requestsInFlight[ bl::uuids::create() ];

                    info.isRegistered = true;
                    info.utcRegisteredAt = bl::time::microsec_clock::universal_time();
                }
            }

            bool isRegistered( SAA_in const bl::uuid_t& conversationId )
            {
                BL_MUTEX_GUARD( m_lock );

                const auto pos = m_requestsInFlight.find( conversationId );

                return pos != m_requestsInFlight.end() && pos -> second.isRegistered;
            }

            /**
             * @brief Makes an entry older than it is
             */

            void setBack( SAA_in const bl::uuid_t& conversationId, SAA_in const bl::time::time_duration& duration )
            {
                BL_MUTEX_GUARD( m_lock );

                const auto pos = m_requestsInFlight.find( conversationId );

                if( pos != m_requestsInFlight.end() )
                {
                    auto& at = pos -> second.utcRegisteredAt;

                    at = ( at.is_special() ? bl::time::microsec_clock::universal_time() : at ) - duration;
                }
            }

            static auto idOfTask( SAA_in const task_ptr_t& task ) -> bl::uuid_t
            {
                return bl::om::qi< base_type::task_t >( task ) -> conversationId();
            }
        };

        typedef bl::om::ObjectImpl< StateProbe >                                StateProbeImpl;

        /**
         * @brief A gateway without a server: requests go in, and their tasks run on a queue of its own
         */

        class Gateway
        {
            BL_NO_COPY_OR_MOVE( Gateway )

        public:

            Gateway()
                :
                m_backend( ScriptedMessagingBackendImpl::createInstance() ),
                m_state(
                    StateProbeImpl::createInstance( bl::om::qi< bl::messaging::BackendProcessing >( m_backend ) )
                    ),
                m_queue(
                    bl::tasks::ExecutionQueueImpl::createInstance< bl::tasks::ExecutionQueue >(
                        bl::tasks::ExecutionQueue::OptionKeepNone
                        )
                    )
            {
            }

            ~Gateway() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                m_state -> dispose();

                m_queue -> forceFlushNoThrow();
                m_queue -> dispose();

                BL_NOEXCEPT_END()
            }

            ScriptedMessagingBackend& backend() NOEXCEPT
            {
                return *m_backend;
            }

            StateProbe& state() NOEXCEPT
            {
                return *m_state;
            }

            task_ptr_t start(
                SAA_in_opt      const std::string&                              body = std::string(),
                SAA_in_opt      bl::http::HeadersMap&&                          headers = bl::http::HeadersMap()
                )
            {
                const task_ptr_t task(
                    m_state -> createProcessingTask(
                        bl::httpserver::Request::createInstance(
                            std::string( "POST" ),
                            std::string( "/page" ),
                            BL_PARAM_FWD( headers ),
                            bl::cpp::copy( body )
                            )
                        )
                    );

                m_queue -> push_back( task );

                return task;
            }

            static bool isOver( SAA_in const task_ptr_t& task )
            {
                return bl::tasks::Task::Completed == task -> getState();
            }

            /**
             * @brief Waits for the end of a request, and says how it ended: 0 for one which has a reply, the status of
             * the gateway's own refusal, or -1 for one which was cancelled or has timed out. Any other failure is
             * thrown
             */

            static int endOf( SAA_in const task_ptr_t& task )
            {
                UTF_REQUIRE( waitUntil( [ &task ]() -> bool { return isOver( task ); } ) );

                if( ! task -> isFailed() )
                {
                    return 0;
                }

                try
                {
                    bl::cpp::safeRethrowException( task -> exception() );
                }
                catch( bl::HttpServerException& e )
                {
                    const auto* const status = e.httpStatusCode();

                    if( ! status )
                    {
                        throw;
                    }

                    return *status;
                }
                catch( bl::SystemException& e )
                {
                    if( bl::asio::error::operation_aborted != e.code() && bl::asio::error::timed_out != e.code() )
                    {
                        throw;
                    }
                }

                return -1;
            }

            auto responseOf( SAA_in const task_ptr_t& task ) -> bl::om::ObjPtr< bl::httpserver::Response >
            {
                return m_state -> getHttpResponse( task );
            }

            /**
             * @brief Lets go of a request, and waits until its place in the table is free again
             */

            bool isGone( SAA_inout task_ptr_t& task, SAA_in_opt const std::size_t left = 0U )
            {
                task.reset();

                return waitUntil( [ this, left ]() -> bool { return left == m_state -> size(); } );
            }

        private:

            const bl::om::ObjPtr< ScriptedMessagingBackendImpl >                m_backend;
            const bl::om::ObjPtr< StateProbeImpl >                              m_state;
            const bl::om::ObjPtr< bl::tasks::ExecutionQueue >                   m_queue;
        };

    } // restbridge

} // utest

#endif /* __UTEST_RESTBRIDGETESTUTILS_H_ */
