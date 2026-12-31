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

#ifndef __UTEST_TESTCONTROLTOKEN_H_
#define __UTEST_TESTCONTROLTOKEN_H_

#include <baselib/tasks/SimpleTaskControlToken.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TaskBase.h>
#include <baselib/tasks/TaskControlToken.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <atomic>

#include <utests/baselib/Utf.h>

/************************************************************************
 * THE TOKEN WHICH CANCELS SEVERAL TASKS, and its lock. What it does on one thread is in
 * Tasks_SimpleTaskControlTokenTests (utf_baselib_tasks, which is over the size target)
 */

namespace utest
{
    namespace controltoken
    {
        /**
         * @brief A task which says when it is cancelled, on the thread and at the moment of the cancel
         */

        template
        <
            typename E = void
        >
        class CancelWatchingTaskT : public bl::tasks::SimpleTaskBase
        {
            BL_DECLARE_OBJECT_IMPL( CancelWatchingTaskT )

        protected:

            typedef bl::tasks::SimpleTaskBase                                   base_type;

            const bl::cpp::void_callback_t                                      m_onCancel;

            CancelWatchingTaskT( SAA_in bl::cpp::void_callback_t&& onCancel )
                :
                m_onCancel( BL_PARAM_FWD( onCancel ) )
            {
            }

            virtual void onExecute() NOEXCEPT OVERRIDE
            {
                BL_TASKS_HANDLER_BEGIN()
                BL_TASKS_HANDLER_END()
            }

        public:

            virtual void requestCancel() NOEXCEPT OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                m_onCancel();

                base_type::requestCancel();

                BL_NOEXCEPT_END()
            }
        };

        typedef bl::om::ObjectImpl< CancelWatchingTaskT<> >                     CancelWatchingTaskImpl;

    } // controltoken

} // utest

/**
 * @brief While the token cancels a task, another thread can take one off its list
 *
 * An acceptor which ends by itself does that, and holds its own lock meanwhile, which the token's cancel of it waits
 * for. With the token's lock held as well, neither would ever end
 */

UTF_AUTO_TEST_CASE( Tasks_ControlTokenCancelsWithoutItsLockTests )
{
    using namespace bl;
    using namespace bl::tasks;

    const auto token = SimpleTaskControlTokenImpl::createInstance< TaskControlTokenRW >();

    std::atomic< bool > isUnregistered( false );

    bool wasTokenFree = false;

    os::thread unregistering;

    const auto task = utest::controltoken::CancelWatchingTaskImpl::createInstance< Task >(
        [ & ]() -> void
        {
            os::thread(
                [ & ]() -> void
                {
                    const auto another = SimpleTaskImpl::createInstance< Task >( []() -> void {} );

                    token -> unregisterCancelableTask( om::ObjPtrCopyable< Task >( another ) );

                    isUnregistered = true;
                }
                )
                .swap( unregistering );

            const auto deadline = os::chrono::steady_clock::now() + os::chrono::seconds( 10 );

            while( ! isUnregistered && os::chrono::steady_clock::now() < deadline )
            {
                os::sleep( time::milliseconds( 1 ) );
            }

            wasTokenFree = isUnregistered;
        }
        );

    token -> registerCancelableTask( om::ObjPtrCopyable< Task >( task ) );

    token -> requestCancel();

    UTF_REQUIRE( unregistering.joinable() );

    unregistering.join();

    UTF_CHECK( wasTokenFree );
    UTF_CHECK( token -> isCanceled() );
}

#endif /* __UTEST_TESTCONTROLTOKEN_H_ */
