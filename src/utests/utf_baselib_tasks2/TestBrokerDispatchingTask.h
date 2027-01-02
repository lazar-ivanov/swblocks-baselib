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

#ifndef __UTEST_TESTBROKERDISPATCHINGTASK_H_
#define __UTEST_TESTBROKERDISPATCHINGTASK_H_

#include <baselib/messaging/BrokerDispatchingBackendProcessing.h>

#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/ExecutionQueueImpl.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TaskBase.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <atomic>
#include <cstddef>

#include <utests/baselib/Utf.h>

/************************************************************************
 * THE BROKER'S TASK WHICH PROCESSES A MESSAGE AND THEN SENDS IT, without a broker - CS-40 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * It is here because the messaging modules are over the size target. A request of the gateway is a task of the same
 * kind, and RestBridge_ARequestCanBeAskedAtAnyTimeTests (utf_baselib_rest2) holds the same for it
 */

namespace utest
{
    namespace brokertask
    {
        /**
         * @brief Stands for the acceptor of a broker where only its types are asked for
         */

        struct NoAcceptor
        {
            struct connection_t
            {
                enum : long
                {
                    DEFAULT_HEARTBEAT_INTERVAL_IN_SECONDS = 1L,
                };
            };
        };

        /**
         * @brief Names what is the broker's own. Nobody makes one
         */

        class BrokerTypes : public bl::messaging::BrokerDispatchingBackendProcessing< NoAcceptor >
        {
        public:

            typedef bl::messaging::BrokerDispatchingBackendProcessing< NoAcceptor >::DispatchingTask    task_t;
        };

    } // brokertask

} // utest

/**
 * @brief The task can be asked for its state on another thread at any time, also while it goes from the processing to
 * the send
 */

UTF_AUTO_TEST_CASE( Tasks_TheBrokersTaskCanBeAskedAtAnyTimeTests )
{
    using namespace bl;
    using namespace bl::tasks;

    const auto eq = om::lockDisposable(
        ExecutionQueueImpl::createInstance< ExecutionQueue >( ExecutionQueue::OptionKeepNone )
        );

    std::atomic< std::size_t > steps( 0U );

    const auto makeStep = [ &steps ]() -> om::ObjPtr< Task >
    {
        return SimpleTaskImpl::createInstance< Task >(
            [ &steps ]() -> void
            {
                ++steps;
            }
            );
    };

    const std::size_t count = 300U;

    for( std::size_t i = 0U; i < count; ++i )
    {
        const auto task = utest::brokertask::BrokerTypes::task_t::createInstance< Task >(
            makeStep()                                                          /* sendBlockTask */,
            makeStep()                                                          /* processingTask */
            );

        eq -> push_back( task );

        for( std::size_t j = 0U; j < 1000U; ++j )
        {
            ( void ) task -> getState();
        }

        /*
         * To ask for the state from another thread is what the case is about
         */

        const auto deadline = os::chrono::steady_clock::now() + os::chrono::seconds( 30 );

        while( Task::Completed != task -> getState() && os::chrono::steady_clock::now() < deadline )
        {
            os::sleep( time::milliseconds( 2 ) );
        }

        UTF_REQUIRE_EQUAL( Task::Completed, task -> getState() );
        UTF_REQUIRE( ! task -> isFailed() );
    }

    UTF_CHECK_EQUAL( steps.load(), 2U * count );
}

#endif /* __UTEST_TESTBROKERDISPATCHINGTASK_H_ */
