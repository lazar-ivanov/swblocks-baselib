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

#ifndef __UTEST_TESTPINGERCANCEL_H_
#define __UTEST_TESTPINGERCANCEL_H_

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/utils/Pinger.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <memory>
#include <string>

#include <utests/baselib/Utf.h>

/************************************************************************
 * A cancel of the pinger which sends its packet by itself - CS-51 of
 * notes/plans/http2-branch-review-implementation-plan.md, found by its review
 */

namespace utest
{
    namespace pingercancel
    {
        /**
         * @brief The pinger without its socket, which takes the rights of an administrator. It counts the cancels
         * which reach it, and ends only when the case ends it
         */

        template
        <
            typename E = void
        >
        class CancelledPingerT : public bl::tasks::IcmpPingerTaskT<>
        {
            BL_DECLARE_OBJECT_IMPL( CancelledPingerT )

        protected:

            typedef bl::tasks::IcmpPingerTaskT<>                                base_type;

            bl::cpp::ScalarTypeIniter< std::size_t >                            m_cancels;

            CancelledPingerT()
                :
                base_type( std::string( "127.0.0.1" ), 1000 /* timeoutInMilliseconds */ )
            {
            }

            virtual void scheduleTask( SAA_in const std::shared_ptr< bl::tasks::ExecutionQueue >& eq ) OVERRIDE
            {
                BL_UNUSED( eq );
            }

            virtual void cancelTask() OVERRIDE
            {
                ++m_cancels.lvalue();
            }

        public:

            std::size_t cancels() const
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                return m_cancels;
            }

            void end() NOEXCEPT
            {
                base_type::notifyReady();
            }
        };

        typedef bl::om::ObjectImpl< CancelledPingerT<> >                        CancelledPinger;

    } // pingercancel

} // utest

/**
 * @brief A cancel ends the wait of a pinger, and does not only mark it
 */

UTF_AUTO_TEST_CASE( Tasks_ACancelReachesTheIcmpPingerTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using utest::pingercancel::CancelledPinger;

    const auto pinger = CancelledPinger::createInstance();
    const auto task = om::qi< Task >( pinger );

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            eq -> push_back( task );

            task -> requestCancel();

            UTF_CHECK_EQUAL( pinger -> cancels(), 1U );

            pinger -> end();

            eq -> wait( task );
        }
        );
}

#endif /* __UTEST_TESTPINGERCANCEL_H_ */
