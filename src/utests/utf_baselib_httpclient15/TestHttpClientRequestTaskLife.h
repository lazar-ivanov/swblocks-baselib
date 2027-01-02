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

#ifndef __UTEST_TESTHTTPCLIENTREQUESTTASKLIFE_H_
#define __UTEST_TESTHTTPCLIENTREQUESTTASKLIFE_H_

#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/HttpClientRequestTask.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TimerArming.h>

#include <baselib/http/HeaderList.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/ThreadPool.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>

#include <utests/baselib/HeldIoThreads.h>
#include <utests/baselib/HttpClientRequestTaskTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * How long a request may live, and that it lives once - findings 6, 28 and 29 and nits N3 and N6 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-31 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * The request task takes everything from one mailbox, on the general purpose threads. So a case which holds
 * those threads decides what is in the mailbox, and in which order, before any of it is applied. The
 * session's part has its cases in utf_baselib_httpclient14
 */

namespace utest
{
    namespace requesttasklife
    {
        using namespace utest::requesttask;

        /**
         * @brief The request task, with a look at its timers and a way to queue an expiry as a timer would
         */

        template
        <
            typename E = void
        >
        class LifeTaskT : public bl::httpclient::HttpClientRequestTaskT<>
        {
            BL_DECLARE_OBJECT_IMPL( LifeTaskT )

        public:

            typedef bl::httpclient::HttpClientRequestTaskT<>                    base_type;
            typedef bl::tasks::TimerArming::number_t                            number_t;

        protected:

            const bool                                                          m_isCancelledFirst;

            LifeTaskT(
                SAA_in          const bl::om::ObjPtr< ProbePool >&              pool,
                SAA_in          const bl::httpclient::HttpClientRequestConfig&  config,
                SAA_in_opt      const bool                                      isCancelledFirst = false
                )
                :
                base_type( makeRequest(), makeKey(), bl::om::qi< ConnectionPool >( pool ), config ),
                m_isCancelledFirst( isCancelledFirst )
            {
            }

            virtual void scheduleTask( SAA_in const std::shared_ptr< bl::tasks::ExecutionQueue >& eq ) OVERRIDE
            {
                if( m_isCancelledFirst )
                {
                    this -> requestCancel();
                }

                base_type::scheduleTask( eq );
            }

        public:

            /**
             * @brief When the timer expires, or a special value when it was never armed
             */

            auto expiresAt( SAA_in const TimeoutKind kind ) -> bl::time::ptime
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                const auto& timer = base_type::timerOf( kind ).timer;

                return timer ? timer -> expires_at() : bl::time::ptime();
            }

            /**
             * @brief Waits until the timer is armed for the first time, and returns its number
             */

            auto waitUntilArmed( SAA_in const TimeoutKind kind ) -> number_t
            {
                waitUntil(
                    [ & ]() -> bool
                    {
                        return ! expiresAt( kind ).is_special();
                    },
                    "arms the timer"
                    );

                BL_MUTEX_GUARD( base_type::m_lock );

                return base_type::timerOf( kind ).arming.current();
            }

            void waitUntilCompleted()
            {
                waitUntil(
                    [ & ]() -> bool
                    {
                        return bl::tasks::Task::Completed == base_type::getState();
                    },
                    "completes"
                    );
            }

            void expire(
                SAA_in          const TimeoutKind                               kind,
                SAA_in          const number_t                                  number
                )
            {
                typename base_type::Event event;

                event.kind = base_type::EventKind::Expired;
                event.timeoutKind = kind;
                event.bytes = number;

                base_type::post( std::move( event ) );
            }

            /**
             * @brief How much of the body the task holds beside its response
             */

            std::size_t heldBodySize()
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                return base_type::m_responseBody.capacity();
            }

            /**
             * @brief Ends a run which nothing else would end, so that the case can fail and not hang
             */

            void endAnyway()
            {
                base_type::notifyReady();
            }

        private:

            /**
             * @brief Waits, BOUNDED, for a state of the task, for which it has no event
             */

            template
            <
                typename CALLABLE
            >
            void waitUntil(
                SAA_in          const CALLABLE&                                 condition,
                SAA_in          const std::string&                              what
                )
            {
                const auto until =
                    bl::os::chrono::steady_clock::now() +
                    bl::os::chrono::milliseconds( static_cast< std::size_t >( DEFAULT_WAIT_IN_MILLISECONDS ) );

                while( ! condition() )
                {
                    if( bl::os::chrono::steady_clock::now() > until )
                    {
                        UTF_ERROR_MESSAGE( "The request task never " + what );

                        endAnyway();

                        return;
                    }

                    bl::os::sleep( bl::time::milliseconds( 2 ) );
                }
            }
        };

        typedef bl::om::ObjectImpl< LifeTaskT<> >                               LifeTask;
        typedef LifeTask::TimeoutKind                                           TimeoutKind;

        inline auto configOf( SAA_in const bl::time::time_duration& totalTimeout )
            -> bl::httpclient::HttpClientRequestConfig
        {
            bl::httpclient::HttpClientRequestConfig config;

            config.totalTimeout = totalTimeout;

            return config;
        }

        /**
         * @brief A content which does not fit into the text object itself
         */

        inline auto content() -> std::string
        {
            return std::string( 100U, 'b' );
        }

        inline auto makeConnection() -> bl::om::ObjPtr< ProbeConnection >
        {
            return ProbeConnection::createInstance(
                NegotiatedProtocol::fromAlpn( "h2" ),
                false /* isSubmitRefused */
                );
        }

        inline auto makePool( SAA_in const bl::om::ObjPtr< ProbeConnection >& connection )
            -> bl::om::ObjPtr< ProbePool >
        {
            return ProbePool::createInstance( bl::om::qi< ClientConnection >( connection ), true /* isAnswered */ );
        }

        inline void chkFailedWith(
            SAA_in          const bl::om::ObjPtr< LifeTask >&                   lifeTask,
            SAA_in          const std::string&                                  expectedMessage
            )
        {
            const auto task = bl::om::qi< bl::tasks::Task >( lifeTask );

            UTF_CHECK( task -> isFailed() );

            requireTrue(
                messageOf( task ).find( expectedMessage ) != std::string::npos,
                "the request ended with: " + messageOf( task )
                );
        }

        /**
         * @brief What the pool was asked for by a request which had to wait before it was looked at at all
         */

        struct AfterAWait
        {
            bool                                                                isPoolAsked;
            bl::time::time_duration                                             askedFor;

            /*
             * How long after the request was made the total timer is to expire, or a special value
             */

            bl::time::time_duration                                             timerExpiresAfter;
        };

        inline auto runBehindAWait(
            SAA_in          const bl::time::time_duration&                      totalTimeout,
            SAA_in          const bl::time::time_duration&                      wait,
            SAA_in          const std::string&                                  expectedMessage
            )
            -> AfterAWait
        {
            using namespace bl;

            AfterAWait result;

            const auto pool = makePool( makeConnection() );

            pool -> holdTheAnswer();

            const auto lifeTask = LifeTask::createInstance( pool, configOf( totalTimeout ) );
            const auto task = om::qi< tasks::Task >( lifeTask );

            heldiothreads::HeldThreads held( ThreadPoolId::GeneralPurpose, 0U /* toLeave */ );

            UTF_REQUIRE( held.isHeld() );

            const auto isOver = totalTimeout > time::milliseconds( 0 ) && totalTimeout < wait;

            runTask(
                task,
                [ & ]() -> void
                {
                    const auto pushedAt = time::microsec_clock::universal_time();

                    /*
                     * The limit goes by, or the case measures what is left of it
                     */

                    os::sleep( wait );

                    held.release();

                    if( isOver )
                    {
                        lifeTask -> waitUntilCompleted();

                        return;
                    }

                    UTF_REQUIRE( pool -> waitForAcquire() );

                    const auto expiresAt = lifeTask -> expiresAt( TimeoutKind::Total );

                    result.timerExpiresAfter =
                        expiresAt.is_special() ? time::time_duration( time::neg_infin ) : expiresAt - pushedAt;

                    task -> requestCancel();
                }
                );

            chkFailedWith( lifeTask, expectedMessage );

            result.isPoolAsked = pool -> isAcquired();
            result.askedFor = pool -> totalTimeout();

            if( result.isPoolAsked )
            {
                /*
                 * The answer keeps the request alive until it is given
                 */

                pool -> answerNow();

                UTF_REQUIRE( pool -> waitForRelease() );
            }

            return result;
        }

        /**
         * @brief Runs one request which gets an answer, with an expiry of one of its timers in between
         *
         * The timers are so long that none expires by itself. A late expiry stands in the mailbox behind what its
         * timer waited for. The other one is not late, and ends the request
         */

        inline auto runWithAnExpiry(
            SAA_in          const TimeoutKind                                   kind,
            SAA_in          const bool                                          isLate
            )
            -> bl::om::ObjPtr< LifeTask >
        {
            using namespace bl;

            const auto connection = makeConnection();

            auto config = configOf( time::seconds( 600 ) );

            config.responseHeadersTimeout = time::seconds( 600 );
            config.streamIdleTimeout = time::seconds( 600 );

            auto lifeTask = LifeTask::createInstance( makePool( connection ), config );

            const auto isIdle = TimeoutKind::StreamIdle == kind;

            runTask(
                om::qi< tasks::Task >( lifeTask ),
                [ & ]() -> void
                {
                    connection -> waitFor( "submit" );

                    /*
                     * The headers timer is armed behind the submission, and the idle timer with the headers
                     */

                    auto number = lifeTask -> waitUntilArmed( TimeoutKind::ResponseHeaders );

                    if( isIdle )
                    {
                        connection -> deliverHeaders( 200U, http::HeaderList(), false /* isInterim */ );

                        number = lifeTask -> waitUntilArmed( TimeoutKind::StreamIdle );
                    }

                    if( ! isLate )
                    {
                        lifeTask -> expire( kind, number );

                        connection -> waitFor( "cancel:42" );
                        connection -> deliverClosed( connection -> cancelCode() );

                        return;
                    }

                    if( isIdle )
                    {
                        connection -> deliverData( content() );
                    }
                    else
                    {
                        connection -> deliverHeaders( 200U, http::HeaderList(), false /* isInterim */ );
                    }

                    lifeTask -> expire( kind, number );

                    if( ! isIdle )
                    {
                        connection -> deliverData( content() );
                    }

                    connection -> deliverClosed();
                }
                );

            return lifeTask;
        }

    } // requesttasklife

} // utest

/**
 * @brief How long it is until a deadline, however little that is, and "nothing left" is told from "no deadline"
 */

UTF_AUTO_TEST_CASE( HttpClientRequestTask_WhatIsLeftTests )
{
    using namespace bl;
    using utest::requesttasklife::LifeTask;

    const auto now = time::microsec_clock::universal_time();

    const auto left = [ &now ]( SAA_in const time::time_duration& until ) -> time::time_duration
    {
        return LifeTask::timeLeft( now + until, now );
    };

    const time::time_duration none( time::milliseconds( 0 ) );

    UTF_CHECK_EQUAL( left( time::milliseconds( 5 ) ), time::time_duration( time::milliseconds( 5 ) ) );
    UTF_CHECK_EQUAL( left( time::microseconds( 1001 ) ), time::time_duration( time::microseconds( 1001 ) ) );
    UTF_CHECK_EQUAL( left( time::milliseconds( 1 ) ), time::time_duration( time::milliseconds( 1 ) ) );
    UTF_CHECK_EQUAL( left( time::microseconds( 999 ) ), time::time_duration( time::microseconds( 999 ) ) );
    UTF_CHECK_EQUAL( left( time::microseconds( 1 ) ), time::time_duration( time::microseconds( 1 ) ) );
    UTF_CHECK_EQUAL( left( none ), none );
    UTF_CHECK_EQUAL( left( time::seconds( -1 ) ), none );

    UTF_CHECK( LifeTask::timeLeft( time::ptime(), now ).is_neg_infinity() );
}

/**
 * @brief The total timeout runs from the start of the task, and not from when a busy thread pool first looks at it
 */

UTF_AUTO_TEST_CASE( HttpClientRequestTask_TheTotalTimeoutCountsFromTheStartTests )
{
    using namespace bl;
    using namespace utest::requesttasklife;

    {
        const auto over = runBehindAWait( time::milliseconds( 200 ), time::milliseconds( 300 ), "has timed out" );

        UTF_CHECK( ! over.isPoolAsked );
    }

    {
        const auto rest = runBehindAWait( time::seconds( 60 ), time::seconds( 1 ), "was cancelled" );

        UTF_CHECK( rest.isPoolAsked );
        UTF_CHECK( ! rest.askedFor.is_special() && rest.askedFor > time::seconds( 0 ) );

        /*
         * The wait took a second by another clock, which need not run exactly like this one
         */

        UTF_CHECK( rest.askedFor < time::milliseconds( 59500 ) );

        /*
         * It is armed for the same moment, and not for a minute from when the threads were free
         */

        UTF_CHECK( ! rest.timerExpiresAfter.is_special() );
        UTF_CHECK( rest.timerExpiresAfter < time::milliseconds( 60500 ) );
    }

    {
        const auto unlimited = runBehindAWait( time::milliseconds( 0 ), time::milliseconds( 300 ), "was cancelled" );

        UTF_CHECK( unlimited.isPoolAsked );
        UTF_CHECK_EQUAL( unlimited.askedFor, time::time_duration( time::milliseconds( 0 ) ) );
        UTF_CHECK( unlimited.timerExpiresAfter.is_special() );
    }
}

/**
 * @brief A connection which comes when the time is over is not used, and gets its slot back
 */

UTF_AUTO_TEST_CASE( HttpClientRequestTask_ALateAcquisitionIsNotSubmittedTests )
{
    using namespace bl;
    using namespace utest::requesttasklife;

    const auto connection = makeConnection();
    const auto pool = makePool( connection );

    pool -> holdTheAnswer();

    const auto lifeTask = LifeTask::createInstance( pool, configOf( time::seconds( 1 ) ) );

    runTask(
        om::qi< tasks::Task >( lifeTask ),
        [ & ]() -> void
        {
            UTF_REQUIRE( pool -> waitForAcquire() );

            /*
             * The answer stands in the mailbox ahead of the expiry
             */

            utest::heldiothreads::HeldThreads held( ThreadPoolId::GeneralPurpose, 0U /* toLeave */ );

            UTF_REQUIRE( held.isHeld() );

            pool -> answerHere();

            /*
             * The limit goes by
             */

            os::sleep( time::milliseconds( 1100 ) );
        }
        );

    chkFailedWith( lifeTask, "has timed out" );

    UTF_REQUIRE( pool -> waitForRelease() );

    UTF_CHECK_EQUAL( pool -> releases().size(), 1U );
    UTF_CHECK_EQUAL( pool -> releases()[ 0U ], std::string( "0:failed" ) );
    UTF_CHECK( connection -> trace().empty() );
}

/**
 * @brief A request which has run is refused when it is run again, and keeps its answer
 */

UTF_AUTO_TEST_CASE( HttpClientRequestTask_ASecondRunIsRefusedTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::requesttasklife;

    const auto connection = makeConnection();
    const auto pool = makePool( connection );

    const auto lifeTask = LifeTask::createInstance( pool, configOf( time::seconds( 60 ) ) );
    const auto task = om::qi< Task >( lifeTask );

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            eq -> push_back( task );

            connection -> waitFor( "submit" );
            connection -> deliverHeaders( 200U, http::HeaderList(), false /* isInterim */ );
            connection -> deliverClosed();

            eq -> wait( task );

            requireSucceeded( task );

            eq -> push_back( task );

            lifeTask -> waitUntilCompleted();

            eq -> wait( task );
        }
        );

    chkFailedWith( lifeTask, "can be executed only once" );

    UTF_CHECK_THROW( cpp::safeRethrowException( task -> exception() ), UnexpectedException );
    UTF_CHECK_EQUAL( lifeTask -> response().status(), 200U );
    UTF_CHECK_EQUAL( pool -> releases().size(), 1U );
}

/**
 * @brief An expiry which stands behind the answer in the mailbox does not end the request, and one which is not late
 * does. With the answer complete, its body is held once
 */

UTF_AUTO_TEST_CASE( HttpClientRequestTask_AnExpiryBehindTheAnswerIsIgnoredTests )
{
    using namespace bl;
    using namespace utest::requesttasklife;

    for( const auto kind : { TimeoutKind::ResponseHeaders, TimeoutKind::StreamIdle } )
    {
        const auto answered = runWithAnExpiry( kind, true /* isLate */ );

        requireSucceeded( om::qi< tasks::Task >( answered ) );

        UTF_CHECK_EQUAL( answered -> response().status(), 200U );
        UTF_REQUIRE( answered -> response().body() );

        const auto& body = answered -> response().body();

        UTF_CHECK_EQUAL( std::string( body -> begin(), body -> size() ), content() );
        UTF_CHECK_EQUAL( answered -> heldBodySize(), std::string().capacity() );

        chkFailedWith( runWithAnExpiry( kind, false /* isLate */ ), "has timed out" );
    }
}

/**
 * @brief A cancel which is ahead of the start in the mailbox leaves nothing to start
 */

UTF_AUTO_TEST_CASE( HttpClientRequestTask_ACancelAheadOfTheStartTests )
{
    using namespace bl;
    using namespace utest::requesttasklife;

    const auto pool = makePool( makeConnection() );

    const auto lifeTask =
        LifeTask::createInstance( pool, configOf( time::seconds( 60 ) ), true /* isCancelledFirst */ );

    runTask( om::qi< tasks::Task >( lifeTask ), []() -> void {} );

    chkFailedWith( lifeTask, "was cancelled" );

    UTF_CHECK( ! pool -> isAcquired() );
    UTF_CHECK( lifeTask -> expiresAt( TimeoutKind::Total ).is_special() );
}

#endif /* __UTEST_TESTHTTPCLIENTREQUESTTASKLIFE_H_ */
