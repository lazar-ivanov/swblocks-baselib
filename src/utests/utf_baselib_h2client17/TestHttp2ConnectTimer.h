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

#ifndef __UTEST_TESTHTTP2CONNECTTIMER_H_
#define __UTEST_TESTHTTP2CONNECTTIMER_H_

#include <baselib/http2/Http2ConnectionTask.h>

#include <baselib/tasks/Task.h>
#include <baselib/tasks/TimerArming.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <string>

#include <utests/baselib/Http2DirectedPeer.h>
#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * An expiry of the connect timer which comes late - finding 29 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-27 of
 * notes/plans/http2-full-review-implementation-plan.md
 */

namespace utest
{
    namespace h2connecttimer
    {
        using namespace utest::h2driver;

        /**
         * @brief A driver which knows the number of its connect deadline, and whose timer handler a case
         * can call
         */

        template
        <
            typename E = void
        >
        class ConnectTimerProbeT : public DriverProbeT< plain_policy_t >
        {
            BL_DECLARE_OBJECT_IMPL( ConnectTimerProbeT )

        public:

            typedef DriverProbeT< plain_policy_t >                              base_type;
            typedef bl::tasks::TimerArming::number_t                            number_t;

        protected:

            bl::cpp::ScalarTypeIniter< number_t >                               m_deadline;

            ConnectTimerProbeT(
                SAA_in          ConnectionKey                                   key,
                SAA_in          typename base_type::factory_ptr_t               driverFactory,
                SAA_in          Http2ConnectionConfig                           h2config,
                SAA_in          ClientConnectionConfig                          config
                )
                :
                base_type(
                    BL_PARAM_FWD( key ),
                    BL_PARAM_FWD( driverFactory ),
                    BL_PARAM_FWD( h2config ),
                    BL_PARAM_FWD( config )
                    )
            {
            }

            /**
             * @brief The deadline is armed by now, and disarmed only once the preface is away
             */

            virtual bool onProtocolNegotiated() OVERRIDE
            {
                m_deadline = base_type::m_connectTimerArming.current();

                return base_type::onProtocolNegotiated();
            }

        public:

            /**
             * @brief The number of the deadline with which the connection was established
             */

            number_t deadline() const
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                return m_deadline;
            }

            /**
             * @brief Arms the deadline again and then takes the step which the end of an attempt takes, both
             * under the task lock, as the base does. Returns the number of that deadline
             */

            number_t armThenEndTheAttempt()
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                base_type::armConnectDeadline();

                const auto number = base_type::m_connectTimerArming.current();

                UTF_REQUIRE( ! base_type::scheduleTaskFinishContinuation() );

                return number;
            }

            void expire( SAA_in const number_t number ) NOEXCEPT
            {
                base_type::onConnectDeadline( number, bl::eh::error_code() );
            }
        };

        typedef bl::om::ObjectImpl< ConnectTimerProbeT<> >                      ConnectTimerProbe;

    } // h2connecttimer

} // utest

/**
 * @brief A connect deadline whose expiry comes only after the connection was established, or after its
 * attempt has ended, does not end the connection: a request which comes then is served
 */

UTF_AUTO_TEST_CASE( H2Driver_ALateConnectExpiryIsIgnoredTests )
{
    using namespace bl;
    using namespace utest::h2connecttimer;

    for( const auto isAttemptEnded : { false, true } )
    {
        UTF_MESSAGE(
            std::string( "The deadline is disarmed by the " ) +
            ( isAttemptEnded ? "end of its attempt" : "preface, which is away" )
            );

        DirectedPeer::Options options;

        options.isAnswering = true;

        DirectedPeer peer( options );

        const auto driver = makeDriver< ConnectTimerProbe >( peer.port() );
        const auto connection = om::qi< ClientConnection >( driver );

        const auto sink = RecordingSink::createInstance();

        runDriver(
            driver,
            [ & ]() -> void
            {
                const EndsThePeer guard( peer );

                /*
                 * The driver's second write, so the handler of the first one, the preface, has run
                 */

                UTF_REQUIRE( peer.waitForSettingsAcknowledged( 1U ) );

                driver -> expire( isAttemptEnded ? driver -> armThenEndTheAttempt() : driver -> deadline() );

                UTF_CHECK( ! driver -> isCanceled() );

                ( void ) submitTo( connection, requestTo( "/" ), sink );

                sink -> waitForClosed();
            }
            );

        UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

        UTF_CHECK_EQUAL( sink -> errorCode(), eh::error_code() );
        UTF_CHECK_EQUAL( sink -> status(), 200U );
    }
}

#endif /* __UTEST_TESTHTTP2CONNECTTIMER_H_ */
