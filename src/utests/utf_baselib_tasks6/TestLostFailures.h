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

#ifndef __UTEST_TESTLOSTFAILURES_H_
#define __UTEST_TESTLOSTFAILURES_H_

#include <baselib/async/AsyncExecutorImpl.h>
#include <baselib/async/AsyncExecutorWrapperBase.h>

#include <baselib/reactive/ObservableBase.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/MultiOperationTask.h>
#include <baselib/tasks/TasksUtils.h>

#include <baselib/core/BaseIncludes.h>

#include <atomic>
#include <functional>
#include <string>

#include <utests/baselib/LogCollector.h>
#include <utests/baselib/Utf.h>
#include <utests/baselib/UtfConcurrent.h>

/************************************************************************
 * Where two things fail and one failure goes on, the other one goes to the log, whole and at debug level - P37 of
 * notes/plans/http2-branch-review-implementation-plan.md, CS-54b
 */

namespace utest
{
    namespace lostfailures
    {
        typedef bl::om::ObjPtr< bl::tasks::Task >                               task_t;
        typedef bl::om::ObjPtr< bl::tasks::ExecutionQueue >                     queue_t;

        /**
         * @brief Each failure has an info of its own, by which the log is asked whether it has the failure whole
         */

        inline auto infoOf( SAA_in const std::string& text ) -> std::string
        {
            return "<the info of " + text + ">";
        }

        inline auto failureOf( SAA_in const std::string& text ) -> std::exception_ptr
        {
            return std::make_exception_ptr(
                BL_EXCEPTION( bl::UnexpectedException() << bl::eh::errinfo_string_value( infoOf( text ) ), text )
                );
        }

        inline auto failing(
            SAA_in      const std::string&                                      text,
            SAA_in_opt  const std::string&                                      name = std::string()
            )
            -> task_t
        {
            return bl::tasks::SimpleTaskImpl::createInstance< bl::tasks::Task >(
                [ text ]() -> void { std::rethrow_exception( failureOf( text ) ); },
                bl::cpp::copy( name )
                );
        }

        inline auto queueOf( SAA_in const unsigned options ) -> queue_t
        {
            return bl::tasks::ExecutionQueueImpl::createInstance< bl::tasks::ExecutionQueue >( options );
        }

        /**
         * @brief The queue has no way to wait for a task with a bound
         */

        inline void waitUntilDone( SAA_in const task_t& task )
        {
            for( std::size_t i = 0U; i < 10000U && bl::tasks::Task::Completed != task -> getState(); ++i )
            {
                bl::os::sleep( bl::time::milliseconds( 1 ) );
            }

            UTF_REQUIRE( bl::tasks::Task::Completed == task -> getState() );
        }

        /**
         * @brief Fails once it is cancelled
         */

        template
        <
            typename E = void
        >
        class FailsWhenCanceledT : public bl::tasks::SimpleTaskBase
        {
            BL_DECLARE_OBJECT_IMPL( FailsWhenCanceledT )

        protected:

            typedef bl::tasks::SimpleTaskBase                                   base_type;

            const std::exception_ptr                                            m_failure;
            utest::TestSignal                                                   m_isCancelRequested;

            FailsWhenCanceledT( SAA_in const std::exception_ptr& failure )
                :
                m_failure( failure )
            {
            }

            virtual void onExecute() NOEXCEPT OVERRIDE
            {
                BL_TASKS_HANDLER_BEGIN()

                UTF_CHECK( m_isCancelRequested.wait() );

                std::rethrow_exception( m_failure );

                BL_TASKS_HANDLER_END()
            }

        public:

            virtual void requestCancel() NOEXCEPT OVERRIDE
            {
                base_type::requestCancel();

                m_isCancelRequested.signal();
            }
        };

        typedef bl::om::ObjectImpl< FailsWhenCanceledT<> > FailsWhenCanceled;

        /**
         * @brief Runs this, and wants the log to have that failure whole and once, or not at all
         */

        inline void chk(
            SAA_in          const std::string&                                  place,
            SAA_in          const std::string&                                  failure,
            SAA_in          const bool                                          isLogged,
            SAA_in          const std::function< void () >&                     what
            )
        {
            std::size_t count = 0U;
            auto level = bl::Logging::Level( bl::Logging::LL_NONE );

            {
                const utest::LogCollector log;

                what();

                count = log.count( infoOf( failure ) );
                level = log.levelOf( infoOf( failure ) );
            }

            if( count != ( isLogged ? 1U : 0U ) || ( isLogged && bl::Logging::LL_DEBUG != level ) )
            {
                UTF_ERROR_MESSAGE(
                    place + ": '" + failure + "' is in " + std::to_string( count ) +
                    " lines of the log, the first at level " +
                    std::to_string( static_cast< int >( level ) )
                    );
            }
        }

        /**
         * @brief Runs what throws one of the two failures
         */

        inline void failsWith( SAA_in const std::function< void () >& what )
        {
            UTF_CHECK_THROW( what(), bl::UnexpectedException );
        }

        /**
         * @brief Has no value, and ends at once or only with a failure
         */

        template
        <
            typename E = void
        >
        class SilentObservableT : public bl::reactive::ObservableBase
        {
            BL_DECLARE_OBJECT_IMPL_NO_DESTRUCTOR( SilentObservableT )

        protected:

            const bool                                                          m_isEndless;

            SilentObservableT( SAA_in const bool isEndless )
                :
                m_isEndless( isEndless )
            {
                m_allowNoSubscribers = true;
            }

            virtual void tryStopObservable() OVERRIDE
            {
            }

            virtual bl::time::time_duration chk2LoopUntilFinished() OVERRIDE
            {
                return m_isEndless ? bl::time::milliseconds( 1 ) : bl::time::time_duration( bl::time::neg_infin );
            }
        };

        typedef bl::om::ObjectImpl< SilentObservableT<>, true /* enableSharedPtr */ > SilentObservable;

        /**
         * @brief An operation of an executor which is that task
         */

        template
        <
            typename E = void
        >
        class TaskOperationStateT : public bl::AsyncOperationStatePoolable
        {
            BL_DECLARE_OBJECT_IMPL( TaskOperationStateT )

        protected:

            const task_t                                                        m_task;
            const bl::om::ObjPtr< bl::tasks::TaskControlToken >                 m_controlToken;

            TaskOperationStateT( SAA_in const task_t& task )
                :
                m_task( bl::om::copy( task ) )
            {
            }

        public:

            virtual task_t createTask() OVERRIDE
            {
                return bl::om::copy( m_task );
            }

            virtual auto controlToken() NOEXCEPT -> const bl::om::ObjPtr< bl::tasks::TaskControlToken >& OVERRIDE
            {
                return m_controlToken;
            }

            virtual void releaseResources() NOEXCEPT OVERRIDE
            {
            }
        };

        typedef bl::om::ObjectImpl< TaskOperationStateT<> >                     TaskOperationState;

        /**
         * @brief Two operations, of which the second one ends as soon as the first has failed
         */

        template
        <
            typename E = void
        >
        class TwoOperationsT : public bl::tasks::MultiOperationTask
        {
            BL_DECLARE_OBJECT_IMPL( TwoOperationsT )

        protected:

            typedef TwoOperationsT< E >                                         this_type;
            typedef bl::tasks::MultiOperationTask                               base_type;

            const std::exception_ptr                                            m_first;
            const std::exception_ptr                                            m_second;

            TwoOperationsT(
                SAA_in          const std::exception_ptr&                       first,
                SAA_in          const std::exception_ptr&                       second
                )
                :
                m_first( first ),
                m_second( second )
            {
            }

            void complete( SAA_in const std::exception_ptr& failure )
            {
                bl::ThreadPoolDefault::getDefault() -> aioService().post(
                    bl::cpp::bind(
                        &this_type::onCompleted,
                        bl::om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        failure
                        )
                    );
            }

            virtual bool isExpectedException(
                SAA_in          const std::exception_ptr&                       eptr,
                SAA_in          const std::exception&                           exception,
                SAA_in_opt      const bl::eh::error_code*                       ec
                ) NOEXCEPT OVERRIDE
            {
                return
                    nullptr != bl::eh::get_error_info< bl::eh::errinfo_is_expected >( exception ) ||
                    base_type::isExpectedException( eptr, exception, ec );
            }

            void onCompleted( SAA_in const std::exception_ptr& failure ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN()

                std::rethrow_exception( failure );

                BL_TASKS_HANDLER_END_MULTIOP()
            }

            virtual void scheduleTask( SAA_in const std::shared_ptr< bl::tasks::ExecutionQueue >& eq ) OVERRIDE
            {
                BL_UNUSED( eq );

                base_type::beginOperation();
                base_type::beginOperation();

                complete( m_first );
            }

            virtual void initiateClose() NOEXCEPT OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                complete( m_second );

                BL_NOEXCEPT_END()
            }
        };

        typedef bl::om::ObjectImpl< TwoOperationsT<> >                          TwoOperations;

        /**
         * @brief An exception which counts how often it was copied
         */

        class CountsItsCopies :
            public virtual bl::eh::exception,
            public virtual std::exception
        {
        private:

            std::atomic< std::size_t >*                                         m_copies;

        public:

            explicit CountsItsCopies( SAA_in std::atomic< std::size_t >& copies )
                :
                m_copies( &copies )
            {
            }

            CountsItsCopies( SAA_in const CountsItsCopies& other )
                :
                bl::eh::exception( other ),
                std::exception( other ),
                m_copies( other.m_copies )
            {
                ++( *m_copies );
            }
        };

    } // lostfailures

} // utest

UTF_AUTO_TEST_CASE( Tasks_NoFailureIsLostTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::lostfailures;

    const auto twoTasks = []() -> void
    {
        failsWith(
            []() -> void
            {
                scheduleAndExecuteInParallel(
                    []( SAA_in const queue_t& eq ) -> void
                    {
                        const auto first = failing( "the first" );
                        const auto second = failing( "the second" );

                        eq -> push_back( first );
                        waitUntilDone( first );
                        eq -> push_back( second );
                    }
                    );
            }
            );
    };

    chk( "two tasks of one scheduleAndExecuteInParallel( )", "the second", true, twoTasks );
    chk( "the one of them whose failure is thrown", "the first", false, twoTasks );

    chk( "a task, and the scheduling behind it", "the task's", true, []() -> void
        {
            failsWith(
                []() -> void
                {
                    scheduleAndExecuteInParallel(
                        []( SAA_in const queue_t& eq ) -> void
                        {
                            const auto task = failing( "the task's" );

                            eq -> push_back( task );
                            waitUntilDone( task );

                            BL_THROW( UnexpectedException(), "the scheduling" );
                        }
                        );
                }
                );
        }
        );

    const auto cancelOnFailure = []( SAA_in const bool isSecondLate ) -> void
    {
        const auto eq = om::lockDisposable( queueOf( ExecutionQueue::OptionKeepAll ) );

        const auto first = failing( "the first" );

        /*
         * The late one fails once the first one was taken from the queue, and the rest is cancelled
         */

        const auto second = isSecondLate ?
            FailsWhenCanceled::createInstance< Task >( failureOf( "the second" ) ) :
            failing( "the second" );

        /*
         * The one which is ready first is the one whose failure goes on
         */

        if( isSecondLate )
        {
            eq -> push_back( second );
        }

        eq -> push_back( first );

        waitUntilDone( first );

        if( ! isSecondLate )
        {
            eq -> push_back( second );

            waitUntilDone( second );
        }

        failsWith( [ & ]() -> void { executeQueueAndCancelOnFailure( eq ); } );
    };

    chk( "two tasks of one queue, both ready", "the second", true, [ & ]() -> void { cancelOnFailure( false ); } );
    chk( "two tasks of one queue, one late", "the second", true, [ & ]() -> void { cancelOnFailure( true ); } );

    const auto continuation = []( SAA_in const std::string& name, SAA_in const unsigned options ) -> void
    {
        const auto eq = om::lockDisposable( queueOf( options ) );

        const auto task = failing( "the task's", name );

        om::qi< SimpleTaskImpl >( task ) -> setContinuationCallback(
            []( SAA_inout Task* ) -> om::ObjPtr< Task >
            {
                std::rethrow_exception( failureOf( "the continuation's" ) );
            }
            );

        eq -> push_back( task );

        waitUntilDone( task );

        eq -> flushNoThrowIfFailed();
    };

    for( const std::string lost : { "the task's", "the continuation's" } )
    {
        chk( "a continuation, without a name", lost, true, [ & ]() -> void
            {
                continuation( std::string(), ExecutionQueue::OptionKeepAll );
            }
            );

        chk( "a continuation, with a name", lost, true, [ & ]() -> void
            {
                continuation( "NAMED", ExecutionQueue::OptionKeepAll );
            }
            );

        chk( "a continuation in a queue which keeps nothing", lost, true, [ & ]() -> void
            {
                continuation( std::string(), ExecutionQueue::OptionKeepNone );
            }
            );
    }

    const auto operation = []( SAA_in const ContinuationCallback& callback, SAA_in const std::string& outcome ) -> void
    {
        /*
         * The executor is disposed ahead of the signal, in which a thread of it can still be
         */

        std::exception_ptr result;
        utest::TestSignal isDone;

        const auto executor = om::lockDisposable(
            bl::detail::AsyncExecutorImpl::createInstance< AsyncExecutor >()
            );

        const auto task = failing( "the task's" );

        om::qi< SimpleTaskImpl >( task ) -> setContinuationCallback( cpp::copy( callback ) );

        auto asyncOperation = executor -> createOperation(
            TaskOperationState::createInstance< AsyncOperationState >( task )
            );

        executor -> asyncBegin(
            asyncOperation,
            [ & ]( SAA_in const AsyncOperation::Result& operationResult ) NOEXCEPT -> void
            {
                result = operationResult.exception;

                isDone.signal();
            }
            );

        UTF_REQUIRE( isDone.wait() );

        UTF_REQUIRE( result );
        UTF_CHECK( cpp::contains( eh::diagnostic_information( result ), infoOf( outcome ) ) );

        executor -> releaseOperation( asyncOperation );
    };

    chk( "the task of an operation, and its continuation", "the task's", true, [ & ]() -> void
        {
            operation(
                []( SAA_inout Task* ) -> om::ObjPtr< Task >
                {
                    std::rethrow_exception( failureOf( "the continuation's" ) );
                },
                "the continuation's"
                );
        }
        );

    /*
     * A continuation can throw again what its task has failed with. That is one failure: the log has it once, where the
     * task goes away with its queue, and an operation tells it. On Windows each rethrow makes an exception of its own,
     * so there it has another line
     */

    if( ! os::onWindows() )
    {
        const auto again = []( SAA_inout Task* finished ) -> om::ObjPtr< Task >
        {
            std::rethrow_exception( finished -> exception() );
        };

        chk( "a continuation which throws the same again", "the task's", true, [ & ]() -> void
            {
                const auto eq = om::lockDisposable( queueOf( ExecutionQueue::OptionKeepAll ) );

                const auto task = failing( "the task's" );

                om::qi< SimpleTaskImpl >( task ) -> setContinuationCallback( again );

                eq -> push_back( task );

                waitUntilDone( task );
            }
            );

        chk( "the same in an operation", "the task's", false, [ & ]() -> void { operation( again, "the task's" ); } );
    }

    /*
     * A queue which keeps nothing says nothing of a task without a name. Whoever has chosen it looks at the task
     */

    chk( "a queue which keeps nothing", "the only one", false, []() -> void
        {
            const auto eq = om::lockDisposable( queueOf( ExecutionQueue::OptionKeepNone ) );
            const auto task = failing( "the only one" );

            eq -> push_back( task );

            waitUntilDone( task );

            eq -> flush();
        }
        );

    /*
     * A task which runs again has the failure of its last run while it waits in the queue. Somebody has dealt with that
     * one
     */

    chk( "a pending task which has failed before", "the last run's", false, []() -> void
        {
            const auto eq = om::lockDisposable( queueOf( ExecutionQueue::OptionKeepNone ) );
            const auto task = failing( "the last run's" );

            eq -> push_back( task );

            waitUntilDone( task );

            /*
             * Behind one which holds the only place in the queue
             */

            utest::TestSignal isLetGo;

            eq -> setThrottleLimit( 1U );

            eq -> push_back( [ &isLetGo ]() -> void { ( void ) isLetGo.wait(); } );
            eq -> push_back( task );

            UTF_CHECK( task -> isFailed() );

            /*
             * It is let go once the queue has thrown the waiting one away. That is a state of the queue, for which it
             * has no event, so this is a loop
             */

            os::thread letGo(
                [ & ]() -> void
                {
                    for( std::size_t i = 0U; i < 5000U && eq -> hasPending(); ++i )
                    {
                        os::sleep( time::milliseconds( 1 ) );
                    }

                    UTF_CHECK( ! eq -> hasPending() );

                    isLetGo.signal();
                }
                );

            eq -> flush( true /* discardPending */ );

            letGo.join();
        }
        );

    const auto dispatch = []( SAA_in const bool isEnded ) -> void
    {
        scheduleAndExecuteInParallel(
            [ & ]( SAA_in const queue_t& eq ) -> void
            {
                eq -> setOptions( ExecutionQueue::OptionKeepAll );

                const auto observable = SilentObservable::createInstance( true /* isEndless */ );
                const auto task = om::qi< Task >( observable );

                if( isEnded )
                {
                    eq -> push_back( task );

                    observable -> dispatchException( failureOf( "the first" ) );

                    eq -> wait( task );

                    observable -> dispatchException( failureOf( "the second" ) );
                }
                else
                {
                    observable -> dispatchException( failureOf( "the first" ) );
                    observable -> dispatchException( failureOf( "the second" ) );

                    eq -> push_back( task );
                    eq -> wait( task );
                }

                UTF_CHECK( task -> isFailed() );

                eq -> forceFlushNoThrow();
            }
            );
    };

    chk( "an observable which has a failure", "the second", true, [ & ]() -> void { dispatch( false ); } );
    chk( "an observable which has ended", "the second", true, [ & ]() -> void { dispatch( true ); } );

    chk( "an observable which has ended well", "the only one", true, []() -> void
        {
            scheduleAndExecuteInParallel(
                []( SAA_in const queue_t& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepAll );

                    const auto observable = SilentObservable::createInstance( false /* isEndless */ );
                    const auto task = om::qi< Task >( observable );

                    eq -> push_back( task );
                    eq -> wait( task );

                    UTF_CHECK( ! task -> isFailed() );

                    observable -> dispatchException( failureOf( "the only one" ) );
                }
                );
        }
        );

    /*
     * A ready task which goes away with its queue, for what may not be there: a cancel with nothing behind it, and the
     * text of a server. And for what has to: the reason of a cancel, and what stands around the text
     */

    const auto dropped = []( SAA_in const std::exception_ptr& failure ) -> void
    {
        const auto eq = om::lockDisposable( queueOf( ExecutionQueue::OptionKeepFailed ) );

        const auto task = SimpleTaskImpl::createInstance< Task >(
            [ failure ]() -> void { std::rethrow_exception( failure ); }
            );

        eq -> push_back( task );

        waitUntilDone( task );

        eq -> forceFlushNoThrow();
    };

    const auto cancel = [](
        SAA_in      const std::string&                                          text,
        SAA_in_opt  const std::exception_ptr&                                   cause
        )
        -> std::exception_ptr
    {
        auto exception = SystemException::create( asio::error::operation_aborted, text );

        exception << eh::errinfo_string_value( infoOf( text ) );

        if( cause )
        {
            exception << eh::errinfo_nested_exception_ptr( cause );
        }

        return std::make_exception_ptr( exception );
    };

    const auto twoOperations = []( SAA_in const std::exception_ptr& second ) -> void
    {
        failsWith(
            [ & ]() -> void
            {
                scheduleAndExecuteInParallel(
                    [ & ]( SAA_in const queue_t& eq ) -> void
                    {
                        eq -> push_back( TwoOperations::createInstance< Task >( failureOf( "the first" ), second ) );
                    }
                    );
            }
            );
    };

    chk( "two operations of one task", "the second", true, [ & ]() -> void
        {
            twoOperations( failureOf( "the second" ) );
        }
        );

    chk( "an operation which the first one cancels", "the cancel", false, [ & ]() -> void
        {
            twoOperations( cancel( "the cancel", nullptr ) );
        }
        );

    chk( "an operation whose failure the task expects", "the expected one", false, [ & ]() -> void
        {
            twoOperations(
                std::make_exception_ptr(
                    BL_EXCEPTION(
                        UnexpectedException()
                            << eh::errinfo_is_expected( true )
                            << eh::errinfo_string_value( infoOf( "the expected one" ) ),
                        "the expected one"
                        )
                    )
                );
        }
        );

    chk( "a cancel", "the cancel", false, [ & ]() -> void { dropped( cancel( "the cancel", nullptr ) ); } );

    chk( "the cancel of a connection", "the outer one", false, [ & ]() -> void
        {
            dropped( cancel( "the outer one", cancel( "the inner one", nullptr ) ) );
        }
        );

    chk( "a cancel with a reason", "the reason", true, [ & ]() -> void
        {
            dropped( cancel( "the cancel", failureOf( "the reason" ) ) );
        }
        );

    const auto goAway = std::make_exception_ptr(
        BL_EXCEPTION(
            Http2ProtocolException()
                << eh::errinfo_http2_debug_data( infoOf( "the server's text" ) )
                << eh::errinfo_string_value( infoOf( "the GOAWAY" ) ),
            "the GOAWAY"
            )
        );

    const auto request = std::make_exception_ptr(
        BL_EXCEPTION(
            HttpException()
                << eh::errinfo_string_value( infoOf( "the request" ) )
                << eh::errinfo_nested_exception_ptr( goAway ),
            "the request"
            )
        );

    chk( "a request behind a GOAWAY", "the request", true, [ & ]() -> void { dropped( request ); } );
    chk( "a request behind a GOAWAY", "the GOAWAY", true, [ & ]() -> void { dropped( request ); } );
    chk( "a request behind a GOAWAY", "the server's text", false, [ & ]() -> void { dropped( request ); } );

    UTF_CHECK( cpp::contains( eh::diagnostic_information( request ), infoOf( "the server's text" ) ) );

    /*
     * Nothing is copied for a line which nobody writes
     */

    std::atomic< std::size_t > copies( 0U );

    const auto counting = std::make_exception_ptr( eh::enable_current_exception( CountsItsCopies( copies ) ) );

    {
        const utest::LogCollector log( Logging::LL_INFO );

        const std::size_t before = copies;

        tasks::logLostFailure( counting, "a failure" );

        UTF_CHECK_EQUAL( before, copies.load() );
    }

    {
        const utest::LogCollector log( Logging::LL_DEBUG );

        const std::size_t before = copies;

        tasks::logLostFailure( counting, "a failure" );

        UTF_CHECK( before < copies );
    }
}

#endif /* __UTEST_TESTLOSTFAILURES_H_ */
