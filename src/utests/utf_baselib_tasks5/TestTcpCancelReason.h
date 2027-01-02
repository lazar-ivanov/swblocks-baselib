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

#ifndef __UTEST_TESTTCPCANCELREASON_H_
#define __UTEST_TESTTCPCANCELREASON_H_

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TcpBaseTasks.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <exception>
#include <functional>
#include <memory>
#include <string>

#include <utests/baselib/DeadlineTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * Why a task with a socket was cancelled - point 4 of notes/plans/issues/http2-branch-review-2026-12-31-record.md,
 * CS-50 of notes/plans/http2-branch-review-implementation-plan.md
 */

namespace utest
{
    namespace cancelreason
    {
        /**
         * @brief A task without a socket, which ends only when the case ends it. So nothing here depends on the order
         * in which two threads run
         */

        template
        <
            typename E = void
        >
        class CancelledProbeT : public bl::tasks::TcpSocketCommonBase
        {
            BL_CTR_DEFAULT( CancelledProbeT, protected )
            BL_DECLARE_OBJECT_IMPL( CancelledProbeT )

        protected:

            typedef bl::tasks::TcpSocketCommonBase                              base_type;

            bl::cpp::ScalarTypeIniter< std::size_t >                            m_cancels;

            virtual void scheduleTask( SAA_in const std::shared_ptr< bl::tasks::ExecutionQueue >& eq ) OVERRIDE
            {
                BL_UNUSED( eq );
            }

            virtual void cancelTask() OVERRIDE
            {
                ++m_cancels.lvalue();
            }

        public:

            /**
             * @brief What the handler of a deadline does
             */

            void expire( SAA_in const std::string& message )
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                base_type::cancelOnDeadlineInternal( message );
            }

            void giveReason( SAA_in const std::exception_ptr& reason )
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                base_type::giveCancelReasonInternal( reason );
            }

            void setShutdownForcefully()
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                base_type::m_wasSocketShutdownForcefully = true;
            }

            void end( SAA_in_opt const std::exception_ptr& failure ) NOEXCEPT
            {
                base_type::notifyReady( failure );
            }

            std::size_t cancels() const
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                return m_cancels;
            }
        };

        typedef bl::om::ObjectImpl< CancelledProbeT<> >                         CancelledProbe;

        /**
         * @brief What an operation on a socket fails with which was cancelled
         */

        inline auto aborted( SAA_in_opt const std::exception_ptr& cause = nullptr ) -> std::exception_ptr
        {
            using namespace bl;

            auto exception = SystemException::create( asio::error::operation_aborted, "The operation was cancelled" );

            if( cause )
            {
                exception << eh::errinfo_nested_exception_ptr( cause );
            }

            return std::make_exception_ptr( exception );
        }

        inline auto timeout( SAA_in const std::string& message ) -> std::exception_ptr
        {
            return BL_MAKE_EXCEPTION_PTR( bl::TimeoutException(), message );
        }

    } // cancelreason

} // utest

/**
 * @brief The reason of the cancel which counts stands behind the failure, and only of that one
 */

UTF_AUTO_TEST_CASE( TcpSocketCommonBase_ADeadlineGivesItsReasonTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::cancelreason;

    const std::string text( "It took too long" );
    const std::string none( "( a failure, and no deadline behind it )" );

    const auto failureAfter = [](
        SAA_in          const om::ObjPtr< CancelledProbe >&                     probe,
        SAA_in          const std::function< void () >&                         what,
        SAA_in_opt      const std::exception_ptr&                               failure
        )
        -> std::exception_ptr
    {
        const auto task = om::qi< Task >( probe );

        scheduleAndExecuteInParallel(
            [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
            {
                eq -> setOptions( ExecutionQueue::OptionKeepAll );

                eq -> push_back( task );

                what();

                probe -> end( failure );

                eq -> wait( task );
            }
            );

        /*
         * Whoever asks for the code sees the cancel, as before
         */

        UTF_CHECK( task -> isFailed() );
        UTF_CHECK_EQUAL(
            eh::errorCodeFromExceptionPtr( task -> exception() ),
            eh::error_code( asio::error::operation_aborted )
            );

        return task -> exception();
    };

    /*
     * The deadline alone
     */

    {
        const auto probe = CancelledProbe::createInstance();

        const auto failure = failureAfter( probe, [ & ]() -> void { probe -> expire( text ); }, aborted() );

        UTF_CHECK_EQUAL( utest::deadlineTextOf( failure ), text );
        UTF_CHECK_EQUAL( probe -> cancels(), 1U );
    }

    /*
     * Behind a cancel of somebody else, which it issues again
     */

    {
        const auto probe = CancelledProbe::createInstance();

        const auto failure = failureAfter(
            probe,
            [ & ]() -> void
            {
                probe -> requestCancel();

                probe -> expire( text );
            },
            aborted()
            );

        UTF_CHECK_EQUAL( utest::deadlineTextOf( failure ), none );
        UTF_CHECK_EQUAL( probe -> cancels(), 2U );
    }

    /*
     * Behind a reason which was given ahead of the cancel
     */

    {
        const auto probe = CancelledProbe::createInstance();

        const auto failure = failureAfter(
            probe,
            [ & ]() -> void
            {
                probe -> giveReason( timeout( "The first one" ) );

                probe -> expire( text );
            },
            aborted()
            );

        UTF_CHECK_EQUAL( utest::deadlineTextOf( failure ), std::string( "The first one" ) );
    }

    /*
     * A reason for a cancel which has not come yet: the task has failed by itself
     */

    {
        const auto probe = CancelledProbe::createInstance();

        const auto failure = failureAfter(
            probe,
            [ & ]() -> void { probe -> giveReason( timeout( text ) ); },
            aborted()
            );

        UTF_CHECK_EQUAL( utest::deadlineTextOf( failure ), none );
    }

    /*
     * A failure which has a cause keeps it
     */

    {
        const auto probe = CancelledProbe::createInstance();

        const auto failure = failureAfter(
            probe,
            [ & ]() -> void { probe -> expire( text ); },
            aborted( timeout( "The cause" ) )
            );

        UTF_CHECK_EQUAL( utest::deadlineTextOf( failure ), std::string( "The cause" ) );
    }

    /*
     * The operation had ended well when the socket was shut down, so the task makes the failure by itself
     */

    {
        const auto probe = CancelledProbe::createInstance();

        const auto failure = failureAfter(
            probe,
            [ & ]() -> void
            {
                probe -> expire( text );

                probe -> setShutdownForcefully();
            },
            nullptr
            );

        UTF_CHECK_EQUAL( utest::deadlineTextOf( failure ), text );
    }

    /*
     * A second run of the same task, which somebody cancels, has nothing of the first one
     */

    {
        const auto probe = CancelledProbe::createInstance();

        auto failure = failureAfter( probe, [ & ]() -> void { probe -> expire( text ); }, aborted() );

        UTF_CHECK_EQUAL( utest::deadlineTextOf( failure ), text );

        failure = failureAfter( probe, [ & ]() -> void { probe -> requestCancel(); }, aborted() );

        UTF_CHECK_EQUAL( utest::deadlineTextOf( failure ), none );
    }
}

#endif /* __UTEST_TESTTCPCANCELREASON_H_ */
