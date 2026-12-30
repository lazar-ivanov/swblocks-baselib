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
#ifndef __UTEST_TESTCONNECTIONPOOLUNDERTHELIMIT_H_
#define __UTEST_TESTCONNECTIONPOOLUNDERTHELIMIT_H_

#include <baselib/http2/Globals.h>

#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/ConnectionPool.h>

#include <baselib/tasks/Task.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <utests/baselib/Http2DirectedPeer.h>
#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * The pool over a real driver and a server which allows few streams - CS-25 of
 * notes/plans/http2-full-review-implementation-plan.md, for finding 21 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md
 *
 * What the pool hands out is a promise that the server takes it. The driver holds back what is over the
 * limit since CS-24, so the wire says nothing of the pool's half: it is read off the pool's own numbers,
 * at a moment when the driver has heard the server's limit and has not heard of the request which is out
 */

namespace utest
{
    namespace h2poollimit
    {
        using namespace utest::h2driver;

        typedef bl::om::ObjectImpl< bl::httpclient::ConnectionPoolImplT<> >     pool_impl_t;

        /**
         * @brief The connections which the pool has answered with, in order
         */

        class Answers FINAL
        {
        private:

            mutable bl::os::mutex                                               m_lock;
            mutable bl::os::condition_variable                                  m_cv;

            std::vector< bl::om::ObjPtrCopyable< ClientConnection > >           m_connections;

        public:

            void add( SAA_in_opt const bl::om::ObjPtr< ClientConnection >& connection )
            {
                BL_MUTEX_GUARD( m_lock );

                m_connections.push_back( bl::om::ObjPtrCopyable< ClientConnection >( connection ) );

                m_cv.notify_all();
            }

            /**
             * @brief The answer at 'index', or null when there is none in time or it is an exception
             */

            auto waitFor( SAA_in const std::size_t index ) const -> bl::om::ObjPtrCopyable< ClientConnection >
            {
                bl::os::mutex_unique_lock guard( m_lock );

                const bool isAnswered = m_cv.wait_for(
                    guard,
                    bl::os::chrono::milliseconds( static_cast< std::size_t >( DEFAULT_WAIT_IN_MILLISECONDS ) ),
                    [ this, index ]() -> bool
                    {
                        return index < m_connections.size();
                    }
                    );

                return isAnswered ? m_connections[ index ] : bl::om::ObjPtrCopyable< ClientConnection >();
            }
        };

        /**
         * @brief Twenty requests at once: one while the server is silent, and the others when the driver
         * has heard its limit
         */

        inline void runABusyClient(
            SAA_in          const DirectedPeer::Options&                        options,
            SAA_in          const std::size_t                                   expectedSlots
            )
        {
            using namespace bl;

            const std::size_t count = 20U;

            DirectedPeer peer( options );

            const auto port = peer.port();

            httpclient::ConnectionPoolPolicy policy;

            policy.maxRetriesPerRequest = 0U;

            const auto pool = pool_impl_t::createInstance(
                [ port ](
                    SAA_in          const httpclient::ConnectionKey&            /* key */,
                    SAA_in          const httpclient::ConnectionPoolPolicy&     /* policy */
                    )
                    -> httpclient::ConnectionAttempt
                {
                    httpclient::ConnectionAttempt attempt;

                    attempt.task = om::ObjPtrCopyable< tasks::Task >(
                        om::qi< tasks::Task >( makeDriver< PlainDriver >( port ) )
                        );

                    return attempt;
                },
                policy
                );

            BL_SCOPE_EXIT(
                {
                    pool -> dispose();
                }
                );

            const auto answers = std::make_shared< Answers >();

            const auto acquire = [ &pool, &answers, port ]() -> void
            {
                const auto held = answers;

                pool -> acquire(
                    makeKey( "http", "127.0.0.1", port ),
                    requestTo( "/" ),
                    [ held ](
                        SAA_in_opt      const om::ObjPtr< ClientConnection >&   connection,
                        SAA_in_opt      const std::exception_ptr&               /* exception */
                        ) -> void
                    {
                        held -> add( connection );
                    }
                    );
            };

            acquire();

            const auto connection = answers -> waitFor( 0U );

            UTF_REQUIRE( connection );
            UTF_REQUIRE( peer.waitForSettingsAcknowledged( 1U ) );

            for( std::size_t i = 1U; i < count; ++i )
            {
                acquire();
            }

            UTF_CHECK_EQUAL( pool -> slotsInUse( connection ), expectedSlots );
            UTF_CHECK_EQUAL( pool -> waiterCount(), count - expectedSlots );

            /*
             * And all of them are served, one after another
             */

            for( std::size_t i = 0U; i < count; ++i )
            {
                UTF_REQUIRE( answers -> waitFor( i ).get() == connection.get() );

                const auto sink = RecordingSink::createInstance();

                const auto handle = submitTo( connection, requestTo( "/" + std::to_string( i ) ), sink );

                sink -> waitForClosed();

                UTF_CHECK_EQUAL( sink -> status(), 200U );
                UTF_CHECK_EQUAL( sink -> errorCode(), eh::error_code() );

                pool -> releaseStream( connection, handle, httpclient::RequestOutcome::Completed );
            }

            UTF_CHECK_EQUAL( pool -> slotsInUse( connection ), 0U );
            UTF_CHECK_EQUAL( pool -> stats().connectionsCreated.value(), 1U );
            UTF_CHECK_EQUAL( peer.seen().openedOverTheLimit.value(), 0U );
            UTF_CHECK_EQUAL( peer.failure(), std::string() );
        }

    } // h2poollimit

} // utest

/**
 * @brief The pool hands out what the server allows, and counts what is on its way to the driver once
 */

UTF_AUTO_TEST_CASE( H2Pool_ABusyClientStaysUnderTheLimitTests )
{
    using namespace utest::h2poollimit;

    {
        DirectedPeer::Options options;

        options.isAnswering = true;
        options.maxConcurrentStreams = 2U;

        runABusyClient( options, 2U /* expectedSlots */ );
    }

    {
        /*
         * The largest limit there is, which the driver states as it is on a 64-bit build, and one lower
         * where that number means "not known"
         */

        DirectedPeer::Options options;

        options.isAnswering = true;
        options.settings = DirectedPeer::settingOctets(
            bl::http2::Globals::SETTINGS_MAX_CONCURRENT_STREAMS,
            0xFFFFFFFFU
            );

        runABusyClient( options, 20U /* expectedSlots */ );
    }
}

#endif /* __UTEST_TESTCONNECTIONPOOLUNDERTHELIMIT_H_ */
