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

#ifndef __UTEST_TESTTASKFAILEDCANCEL_H_
#define __UTEST_TESTTASKFAILEDCANCEL_H_

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TaskBase.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/Logging.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <memory>
#include <string>

#include <utests/baselib/LogCollector.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * A task whose cancel is refused - D5 of notes/plans/http2-branch-review-implementation-plan.md, CS-51 there
 */

namespace utest
{
    namespace failedcancel
    {
        /**
         * @brief A task whose cancel the system refuses, and which ends only when the case ends it
         */

        template
        <
            typename E = void
        >
        class RefusedCancelProbeT : public bl::tasks::TaskBase
        {
            BL_CTR_DEFAULT( RefusedCancelProbeT, protected )
            BL_DECLARE_OBJECT_IMPL( RefusedCancelProbeT )

        protected:

            typedef bl::tasks::TaskBase                                         base_type;

            bl::cpp::ScalarTypeIniter< std::size_t >                            m_cancels;

            virtual void scheduleTask( SAA_in const std::shared_ptr< bl::tasks::ExecutionQueue >& eq ) OVERRIDE
            {
                BL_UNUSED( eq );
            }

            virtual void cancelTask() OVERRIDE
            {
                ++m_cancels.lvalue();

                BL_THROW_EC(
                    bl::eh::errc::make_error_code( bl::eh::errc::permission_denied ),
                    BL_MSG()
                        << "refusal number "
                        << m_cancels.value()
                    );
            }

        public:

            void cancelAgain()
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                base_type::requestCancelOrReissueInternal();
            }

            void end() NOEXCEPT
            {
                base_type::notifyReady();
            }
        };

        typedef bl::om::ObjectImpl< RefusedCancelProbeT<> >                     RefusedCancelProbe;

    } // failedcancel

} // utest

/**
 * @brief Each refusal is an error in the log, whole, and the task goes on
 */

UTF_AUTO_TEST_CASE( TaskBase_AFailedCancelIsSeenTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::failedcancel;

    const utest::LogCollector log;

    const auto probe = RefusedCancelProbe::createInstance();
    const auto task = om::qi< Task >( probe );

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            eq -> push_back( task );

            probe -> requestCancel();

            UTF_CHECK_EQUAL( log.levelOf( "refusal number 1" ), Logging::Level( Logging::LL_ERROR ) );

            probe -> cancelAgain();

            UTF_CHECK_EQUAL( log.levelOf( "refusal number 2" ), Logging::Level( Logging::LL_ERROR ) );

            /*
             * The whole exception and not only its text
             */

            UTF_CHECK( log.has( "errinfo_error_code" ) );

            UTF_CHECK_EQUAL( task -> getState(), Task::Running );

            probe -> end();

            eq -> wait( task );
        }
        );

    UTF_CHECK( ! task -> isFailed() );
}

#endif /* __UTEST_TESTTASKFAILEDCANCEL_H_ */
