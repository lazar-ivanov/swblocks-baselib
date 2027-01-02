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

#ifndef __UTEST_TESTOBSERVABLEFAILURES_H_
#define __UTEST_TESTOBSERVABLEFAILURES_H_

#include <baselib/reactive/FanoutTasksObservable.h>
#include <baselib/reactive/ObservableBase.h>
#include <baselib/reactive/ObserverBase.h>

#include <baselib/tasks/Algorithms.h>

#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <functional>
#include <string>

#include <utests/baselib/LogCollector.h>
#include <utests/baselib/Utf.h>
#include <utests/baselib/UtfConcurrent.h>

/************************************************************************
 * What an observable does with a failure: with its own one, with that of its last flush, and with those of its
 * observers - CS-54b of notes/plans/http2-branch-review-implementation-plan.md
 */

namespace utest
{
    namespace observablefailures
    {
        typedef bl::om::ObjPtr< bl::tasks::ExecutionQueue >                     queue_t;

        inline auto infoOf( SAA_in const std::string& text ) -> std::string
        {
            return "<the info of " + text + ">";
        }

        template
        <
            typename T
        >
        inline auto failureOf( SAA_in const std::string& text ) -> std::exception_ptr
        {
            return std::make_exception_ptr(
                BL_EXCEPTION( T() << bl::eh::errinfo_string_value( infoOf( text ) ), text )
                );
        }

        /**
         * @brief Keeps what it is told, and fails with each value where it was given a failure
         */

        template
        <
            typename E = void
        >
        class ObserverProbeT : public bl::reactive::ObserverBase
        {
            BL_DECLARE_OBJECT_IMPL( ObserverProbeT )

        protected:

            const std::exception_ptr                                            m_failure;
            std::exception_ptr                                                  m_told;

            ObserverProbeT( SAA_in_opt const std::exception_ptr& failure = nullptr )
                :
                m_failure( failure )
            {
            }

        public:

            /**
             * @brief To be asked when the observable has ended
             */

            auto told() const NOEXCEPT -> const std::exception_ptr&
            {
                return m_told;
            }

            virtual bool onNext( SAA_in const bl::cpp::any& /* value */ ) OVERRIDE
            {
                if( m_failure )
                {
                    std::rethrow_exception( m_failure );
                }

                return true;
            }

            virtual void onError( SAA_in const std::exception_ptr& eptr ) OVERRIDE
            {
                m_told = eptr;
            }
        };

        typedef bl::om::ObjectImpl< ObserverProbeT<> >                          ObserverProbe;

        inline auto observerOf( SAA_in_opt const std::exception_ptr& failure = nullptr )
            -> bl::om::ObjPtr< ObserverProbe >
        {
            return ObserverProbe::createInstance( failure );
        }

        /**
         * @brief Has one value, and ends when each observer has failed with it
         */

        template
        <
            typename E = void
        >
        class OneValueObservableT : public bl::reactive::ObservableBase
        {
            BL_DECLARE_OBJECT_IMPL_NO_DESTRUCTOR( OneValueObservableT )

        protected:

            bool                                                                m_isSent;

            OneValueObservableT( SAA_in const bool ignoresFailures )
                :
                m_isSent( false )
            {
                m_ignoreSubscribersFailures = ignoresFailures;
                m_allowNoSubscribers = true;
            }

            virtual void tryStopObservable() OVERRIDE
            {
            }

            bool haveAllFailed() const
            {
                for( const auto& subscription : m_subscriptions )
                {
                    if( ! subscription.second -> eventsQueue || ! subscription.second -> eventsQueue -> hasReady() )
                    {
                        return false;
                    }
                }

                return true;
            }

            virtual bl::time::time_duration chk2LoopUntilFinished() OVERRIDE
            {
                if( m_isSent )
                {
                    return bl::time::neg_infin;
                }

                UTF_CHECK( notifyOnNext( bl::cpp::any( 42 ) ) );

                m_isSent = true;

                /*
                 * The next turn looks at the observers, and has to find all of them. That they have failed is a state
                 * of their queues, which are the library's own and have no wait with a bound, so this is a loop
                 */

                for( std::size_t i = 0U; i < 10000U && ! haveAllFailed(); ++i )
                {
                    bl::os::sleep( bl::time::milliseconds( 1 ) );
                }

                UTF_CHECK( haveAllFailed() );

                return bl::time::milliseconds( 0 );
            }
        };

        typedef bl::om::ObjectImpl< OneValueObservableT<>, true /* enableSharedPtr */ > OneValueObservable;

        /**
         * @brief Waits for something from outside until it is stopped, and then cannot flush what it has. It can in the
         * end, so that a case which finds it asking again and again ends too
         */

        template
        <
            typename E = void
        >
        class FailingFlushObservableT : public bl::reactive::FanoutTasksObservable
        {
            BL_DECLARE_OBJECT_IMPL_NO_DESTRUCTOR( FailingFlushObservableT )

        protected:

            std::size_t                                                         m_flushes;
            utest::TestSignal                                                   m_isWaiting;

            FailingFlushObservableT()
                :
                m_flushes( 0U )
            {
                m_allowNoSubscribers = true;
            }

            virtual bl::om::ObjPtr< bl::tasks::Task > createSeedingTask() OVERRIDE
            {
                return nullptr;
            }

            virtual bool canAcceptReadyTask() OVERRIDE
            {
                return true;
            }

            virtual bool pushReadyTask( SAA_in const bl::om::ObjPtrCopyable< bl::tasks::Task >& /* task */ ) OVERRIDE
            {
                return true;
            }

            virtual bool flushAllPendingTasks() OVERRIDE
            {
                ++m_flushes;

                if( m_flushes < 20U )
                {
                    std::rethrow_exception(
                        failureOf< bl::UnexpectedException >( "flush number " + std::to_string( m_flushes ) )
                        );
                }

                return true;
            }

            virtual bool isWaitingExternalInput() NOEXCEPT OVERRIDE
            {
                m_isWaiting.signal();

                return true;
            }

        public:

            /**
             * @brief Waits, with a bound, until the observable runs and has nothing to do
             */

            bool waitUntilItWaits()
            {
                return m_isWaiting.wait();
            }

            /**
             * @brief To be asked when the observable has ended
             */

            std::size_t flushes() const NOEXCEPT
            {
                return m_flushes;
            }
        };

        typedef bl::om::ObjectImpl< FailingFlushObservableT<>, true /* enableSharedPtr */ > FailingFlushObservable;

        /**
         * @brief Runs an observable whose observers fail with these, and returns what the task has failed with
         */

        inline auto runWith(
            SAA_in          const bool                                          ignoresFailures,
            SAA_in          const std::exception_ptr&                           first,
            SAA_in_opt      const std::exception_ptr&                           second = nullptr
            )
            -> std::exception_ptr
        {
            using namespace bl;
            using namespace bl::tasks;

            const auto observable = OneValueObservable::createInstance( ignoresFailures );

            const auto one = observable -> subscribe( om::qi< reactive::Observer >( observerOf( first ) ) );

            const auto other = second ?
                observable -> subscribe( om::qi< reactive::Observer >( observerOf( second ) ) ) :
                om::ObjPtr< om::Disposable >();

            std::exception_ptr result;

            scheduleAndExecuteInParallel(
                [ & ]( SAA_in const queue_t& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepAll );

                    const auto task = om::qi< Task >( observable );

                    eq -> push_back( task );
                    eq -> wait( task );

                    result = task -> exception();

                    eq -> forceFlushNoThrow();
                }
                );

            return result;
        }

    } // observablefailures

} // utest

/**
 * @brief Each observer has a thread of its own, and writes into the exception when it writes it out
 */

UTF_AUTO_TEST_CASE( Reactive_EachObserverIsToldByItsOwnExceptionTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::observablefailures;

    const auto failure = failureOf< UnexpectedException >( "the failure" );

    const auto one = observerOf();
    const auto other = observerOf();

    const auto observable = OneValueObservable::createInstance( false /* ignoresFailures */ );

    const auto first = observable -> subscribe( om::qi< reactive::Observer >( one ) );
    const auto second = observable -> subscribe( om::qi< reactive::Observer >( other ) );

    observable -> dispatchException( failure );

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const queue_t& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            const auto task = om::qi< Task >( observable );

            eq -> push_back( task );
            eq -> wait( task );

            UTF_CHECK( task -> isFailed() );

            eq -> forceFlushNoThrow();
        }
        );

    UTF_REQUIRE( one -> told() && other -> told() );

    UTF_CHECK( one -> told() != other -> told() );
    UTF_CHECK( one -> told() != failure && other -> told() != failure );

    for( const auto& told : { one -> told(), other -> told() } )
    {
        UTF_CHECK_THROW( std::rethrow_exception( told ), UnexpectedException );
        UTF_CHECK( cpp::contains( eh::diagnostic_information( told ), infoOf( "the failure" ) ) );
    }
}

UTF_AUTO_TEST_CASE( Reactive_AFailureOfTheLastFlushEndsTheObservableTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::observablefailures;

    const utest::LogCollector log;

    const auto observable = FailingFlushObservable::createInstance();

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const queue_t& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            const auto task = om::qi< Task >( observable );

            eq -> push_back( task );

            UTF_REQUIRE( observable -> waitUntilItWaits() );

            task -> requestCancel();

            eq -> wait( task );

            /*
             * The first failure is that of the observable, and the second one is a cleanup which has failed
             */

            UTF_CHECK( cpp::contains( eh::diagnostic_information( task -> exception() ), infoOf( "flush number 1" ) ) );

            eq -> forceFlushNoThrow();
        }
        );

    UTF_CHECK_EQUAL( observable -> flushes(), 2U );

    UTF_CHECK_EQUAL( log.levelOf( infoOf( "flush number 2" ) ), Logging::Level( Logging::LL_WARNING ) );
}

UTF_AUTO_TEST_CASE( Reactive_EveryFailedObserverIsLoggedTests )
{
    using namespace bl;
    using namespace utest::observablefailures;

    const auto debug = Logging::Level( Logging::LL_DEBUG );

    {
        const utest::LogCollector log;

        const auto failure = failureOf< ObjectDisconnectedException >( "one which has gone" );

        UTF_CHECK( ! runWith( false /* ignoresFailures */, failure ) );

        UTF_CHECK_EQUAL( log.levelOf( infoOf( "one which has gone" ) ), debug );
    }

    const auto first = failureOf< UnexpectedException >( "the first" );
    const auto second = failureOf< UnexpectedException >( "the second" );

    {
        /*
         * Which of the two goes on is not said
         */

        const utest::LogCollector log;

        const auto result = runWith( false /* ignoresFailures */, first, second );

        UTF_REQUIRE( result );

        const bool isFirst = cpp::contains( eh::diagnostic_information( result ), infoOf( "the first" ) );

        UTF_CHECK( isFirst || cpp::contains( eh::diagnostic_information( result ), infoOf( "the second" ) ) );

        UTF_CHECK_EQUAL( log.levelOf( infoOf( isFirst ? "the second" : "the first" ) ), debug );
        UTF_CHECK( ! log.has( infoOf( isFirst ? "the first" : "the second" ) ) );
    }

    {
        const utest::LogCollector log;

        UTF_CHECK( ! runWith( true /* ignoresFailures */, first, second ) );

        UTF_CHECK_EQUAL( log.levelOf( infoOf( "the first" ) ), debug );
        UTF_CHECK_EQUAL( log.levelOf( infoOf( "the second" ) ), debug );
    }
}

#endif /* __UTEST_TESTOBSERVABLEFAILURES_H_ */
