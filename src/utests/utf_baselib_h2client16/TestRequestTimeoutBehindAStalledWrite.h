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
#ifndef __UTEST_TESTREQUESTTIMEOUTBEHINDASTALLEDWRITE_H_
#define __UTEST_TESTREQUESTTIMEOUTBEHINDASTALLEDWRITE_H_

#include <baselib/httpclient/HttpClientRequestTask.h>
#include <baselib/httpclient/ConnectionPool.h>
#include <baselib/httpclient/ClientConnectionTaskBase.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <memory>
#include <string>

#include <utests/baselib/Http2BlockedWriteTestUtils.h>
#include <utests/baselib/Utf.h>

#include "TestHttp2DriverWaitingRequests.h"

/************************************************************************
 * Finding 22 as a caller meets it: a request which has timed out must not be sent afterwards - CS-24 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * The request tasks, the pool and the driver are the production objects. What stands in is the pool's
 * connection factory, which makes a driver with a small send buffer (BlockedWriteProbe), since a
 * client session has no way to ask for one and nothing would stall for certain without it.
 */

namespace utest
{
    namespace h2stalled
    {
        using namespace utest::h2waiting;

        typedef bl::om::ObjectImpl< bl::httpclient::ConnectionPoolImplT<> >     pool_impl_t;

        /**
         * @brief The one connection the factory made
         */

        struct Made
        {
            bl::om::ObjPtrCopyable< BlockedWriteProbe >                         driver;
        };

        inline auto factoryOf( SAA_in const std::shared_ptr< Made >& made ) -> bl::httpclient::connection_factory_t
        {
            return [ made ](
                SAA_in          const ConnectionKey&                            key,
                SAA_in          const bl::httpclient::ConnectionPoolPolicy&     /* policy */
                )
                -> bl::httpclient::ConnectionAttempt
            {
                made -> driver = bl::om::ObjPtrCopyable< BlockedWriteProbe >(
                    makeDriver< BlockedWriteProbe >( key.port )
                    );

                bl::httpclient::ConnectionAttempt attempt;

                attempt.task = bl::om::ObjPtrCopyable< bl::tasks::Task >(
                    bl::om::qi< bl::tasks::Task >( made -> driver )
                    );

                return attempt;
            };
        }

        /**
         * @brief Disposes the pool however the case leaves
         */

        class DisposesThePool
        {
            BL_NO_COPY_OR_MOVE( DisposesThePool )

        public:

            explicit DisposesThePool( SAA_in const bl::om::ObjPtr< pool_impl_t >& pool )
                :
                m_pool( pool )
            {
            }

            ~DisposesThePool() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                m_pool -> dispose();

                BL_NOEXCEPT_END()
            }

        private:

            const bl::om::ObjPtr< pool_impl_t >&                                m_pool;
        };

        /**
         * @brief Waits, BOUNDED, for a number of the pool, for which it has no event
         */

        inline bool waitForDispatched(
            SAA_in          const bl::om::ObjPtr< pool_impl_t >&                pool,
            SAA_in          const std::size_t                                   expected
            )
        {
            const auto deadline =
                bl::os::chrono::steady_clock::now() + bl::os::chrono::milliseconds( DEFAULT_WAIT_IN_MILLISECONDS );

            while( pool -> stats().dispatched.value() < expected )
            {
                if( bl::os::chrono::steady_clock::now() >= deadline )
                {
                    return false;
                }

                bl::os::sleep( bl::time::milliseconds( 2 ) );
            }

            return true;
        }

    } // h2stalled

} // utest

/**
 * @brief A POST which times out while the connection's write is stuck is never sent
 *
 * An upload holds the write. The POST is made only once the driver offers a second slot, and it is seen
 * to have left the pool before its time is over: one which timed out in the pool's own queue would
 * never have reached the driver, and would prove nothing
 */

UTF_AUTO_TEST_CASE( HttpClientRequestTask_ATimeoutBehindAStalledWriteSendsNothingTests )
{
    using namespace bl;
    using namespace bl::httpclient;
    using namespace bl::tasks;
    using namespace utest::h2stalled;

    StalledPeer peer;

    const auto made = std::make_shared< Made >();

    const auto pool = pool_impl_t::createInstance( factoryOf( made ), ConnectionPoolPolicy() );

    const DisposesThePool poolGuard( pool );

    const auto makeTask = [ &peer, &pool ]( SAA_in const ClientRequest& request )
        -> om::ObjPtr< HttpClientRequestTaskImpl >
    {
        return HttpClientRequestTaskImpl::createInstance(
            cpp::copy( request ),
            makeKey( "http", "127.0.0.1", peer.port() ),
            om::qi< ConnectionPool >( pool )
            );
    };

    const auto upload = makeTask( requestTo( "/upload", "POST", std::string( BLOCKED_BODY_SIZE, 'u' ) ) );

    auto timed = requestTo( "/timed-out", "POST", "a body" );

    timed.totalTimeout( time::milliseconds( 500 ) );

    const auto post = makeTask( timed );
    const auto get = makeTask( requestTo( "/get" ) );

    bool isDispatchedInTime = false;

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
        {
            const EndsThePeer guard( peer );

            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            const auto uploadTask = om::qi< Task >( upload );
            const auto postTask = om::qi< Task >( post );
            const auto getTask = om::qi< Task >( get );

            eq -> push_back( uploadTask );

            UTF_REQUIRE( waitForDispatched( pool, 1U ) );
            UTF_REQUIRE( made -> driver -> waitForBigWrite( UNAIDED_END_IN_MILLISECONDS ) );

            UTF_REQUIRE(
                waitForFreeSlots(
                    om::qi< ClientConnection >( made -> driver ),
                    PlainDriver::ASSUMED_MAX_CONCURRENT_STREAMS - 1U
                    )
                );

            eq -> push_back( postTask );

            isDispatchedInTime = waitForDispatched( pool, 2U ) && Task::Completed != postTask -> getState();

            eq -> wait( postTask );

            peer.release();

            eq -> push_back( getTask );

            eq -> wait( getTask );
            eq -> wait( uploadTask );

            UTF_REQUIRE( peer.roundTrip() );
        }
        );

    const auto seen = peer.seen();

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
    UTF_REQUIRE( isDispatchedInTime );

    UTF_CHECK_EQUAL( pathsText( seen ), std::string( "/upload /get " ) );
    UTF_CHECK_EQUAL( seen.count( http2::Globals::FRAME_TYPE_RST_STREAM ), 0U );

    const auto postTask = om::qi< Task >( post );

    UTF_REQUIRE( postTask -> isFailed() );
    UTF_CHECK_THROW( cpp::safeRethrowException( postTask -> exception() ), TimeoutException );

    chkTaskSucceeded( om::qi< Task >( get ) );
    chkTaskSucceeded( om::qi< Task >( upload ) );
}

#endif /* __UTEST_TESTREQUESTTIMEOUTBEHINDASTALLEDWRITE_H_ */
