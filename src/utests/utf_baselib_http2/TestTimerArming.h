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

#ifndef __UTEST_TESTTIMERARMING_H_
#define __UTEST_TESTTIMERARMING_H_

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TaskBase.h>
#include <baselib/tasks/TcpSslBaseTasks.h>
#include <baselib/tasks/TimerArming.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/NetUtils.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/ThreadPool.h>
#include <baselib/core/BaseIncludes.h>

#include <memory>
#include <string>

#include <utests/baselib/DeadlineTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * A timer's expiry which comes late - finding 29 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-27 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * Cancelling a timer, or arming it again, does not recall a handler which is already queued. The
 * connect timer has its case in utf_baselib_h2client17 and the HTTP server's in utf_baselib_http4
 */

namespace utest
{
    namespace timerarming
    {
        /**
         * @brief A TLS task with no connection, which arms its protocol timer twice, as the handshake and
         * then the shutdown do
         *
         * The timer itself never expires here: its deadline is a minute away, and the case calls the
         * handler
         */

        template
        <
            typename E = void
        >
        class ProtocolTimerProbeT : public bl::tasks::TcpSslSocketAsyncBase
        {
            BL_DECLARE_OBJECT_IMPL( ProtocolTimerProbeT )

        public:

            typedef ProtocolTimerProbeT< E >                                    this_type;
            typedef bl::tasks::TcpSslSocketAsyncBase                            base_type;
            typedef bl::tasks::TimerArming::number_t                            number_t;

        protected:

            bl::cpp::ScalarTypeIniter< number_t >                               m_handshake;
            bl::cpp::ScalarTypeIniter< number_t >                               m_shutdown;

            ProtocolTimerProbeT()
            {
            }

            virtual void scheduleTask( SAA_in const std::shared_ptr< bl::tasks::ExecutionQueue >& eq ) OVERRIDE
            {
                BL_UNUSED( eq );

                base_type::scheduleProtocolTimer();
                m_handshake = base_type::m_protocolTimerArming.current();

                base_type::scheduleProtocolTimer();
                m_shutdown = base_type::m_protocolTimerArming.current();
            }

            /**
             * @brief There is no operation on a socket which the cancel could end, so it is ended here
             */

            virtual void cancelTask() OVERRIDE
            {
                bl::ThreadPoolDefault::getDefault( base_type::getThreadPoolId() ) -> aioService().post(
                    bl::cpp::bind(
                        &this_type::onCancelled,
                        bl::om::ObjPtrCopyable< this_type >::acquireRef( this )
                        )
                    );
            }

            void onCancelled() NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN()
                BL_TASKS_HANDLER_CHK_CANCEL_IMPL()
                BL_TASKS_HANDLER_END()
            }

        public:

            number_t handshake() const
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                return m_handshake;
            }

            number_t shutdown() const
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                return m_shutdown;
            }

            /**
             * @brief The task has come to the shutdown of its session
             */

            void setScheduledForShutdown()
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                base_type::m_scheduledForShutdown = true;
            }

            bool isCurrent( SAA_in const number_t number ) const
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                return base_type::m_protocolTimerArming.isCurrent( number );
            }

            void expire( SAA_in const number_t number ) NOEXCEPT
            {
                base_type::onProtocolTimer( number, bl::eh::error_code() );
            }
        };

        typedef bl::om::ObjectImpl< ProtocolTimerProbeT<> >                     ProtocolTimerProbe;

    } // timerarming

} // utest

/**
 * @brief Only the number of the last arming is current, and none is once the timer was cancelled
 */

UTF_AUTO_TEST_CASE( TimerArming_OnlyTheLastOneCountsTests )
{
    using namespace bl::tasks;

    TimerArming arming;

    const auto first = arming.arm();

    UTF_CHECK_EQUAL( first, arming.current() );
    UTF_CHECK( arming.isCurrent( first ) );

    const auto second = arming.arm();

    UTF_CHECK_EQUAL( second, arming.current() );
    UTF_CHECK( arming.isCurrent( second ) );
    UTF_CHECK( ! arming.isCurrent( first ) );

    arming.retire();

    UTF_CHECK( ! arming.isCurrent( second ) );
    UTF_CHECK( ! arming.isCurrent( first ) );

    const auto third = arming.arm();

    UTF_CHECK( arming.isCurrent( third ) );
    UTF_CHECK( ! arming.isCurrent( second ) );
    UTF_CHECK( ! arming.isCurrent( first ) );
}

/**
 * @brief A wait ends by its expiry or by its cancel. Any other code is a defect, and is thrown (D3 of
 * notes/plans/issues/http2-branch-review-2026-12-31-record.md)
 */

UTF_AUTO_TEST_CASE( TimerArming_AnotherCodeIsThrownTests )
{
    using namespace bl;

    UTF_CHECK( tasks::isTimerExpired( eh::error_code() ) );
    UTF_CHECK( ! tasks::isTimerExpired( asio::error::make_error_code( asio::error::operation_aborted ) ) );

    UTF_CHECK_THROW(
        ( void ) tasks::isTimerExpired( asio::error::make_error_code( asio::error::connection_reset ) ),
        SystemException
        );
}

/**
 * @brief The handshake's deadline, when its expiry comes only after the shutdown has begun, does not cut
 * the shutdown off; the shutdown's own deadline does. And the failure says which one it was
 */

UTF_AUTO_TEST_CASE( TcpSslTask_ALateHandshakeExpiryLeavesTheShutdownAloneTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::timerarming;

    for( const bool isShutdown : { false, true } )
    {
        const auto probe = ProtocolTimerProbe::createInstance();
        const auto task = om::qi< Task >( probe );

        scheduleAndExecuteInParallel(
            [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
            {
                eq -> setOptions( ExecutionQueue::OptionKeepAll );

                eq -> push_back( task );

                probe -> expire( probe -> handshake() );

                UTF_CHECK( ! probe -> isCanceled() );

                if( isShutdown )
                {
                    probe -> setScheduledForShutdown();
                }

                probe -> expire( probe -> shutdown() );

                UTF_CHECK( probe -> isCanceled() );

                eq -> wait( task );
            }
            );

        UTF_CHECK( task -> isFailed() );

        UTF_CHECK_EQUAL(
            eh::errorCodeFromExceptionPtr( task -> exception() ),
            eh::error_code( asio::error::operation_aborted )
            );

        UTF_CHECK_EQUAL(
            utest::deadlineTextOf( task -> exception() ),
            std::string( "A TLS connection did not complete its " ) +
                ( isShutdown ? "shutdown" : "handshake" ) + " within 00:01:00"
            );

        /*
         * The task's end cancelled the timer, so an expiry which comes now would find its number over
         */

        UTF_CHECK( ! probe -> isCurrent( probe -> shutdown() ) );
    }
}

#endif /* __UTEST_TESTTIMERARMING_H_ */
