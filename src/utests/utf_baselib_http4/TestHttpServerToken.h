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

#ifndef __UTEST_TESTHTTPSERVERTOKEN_H_
#define __UTEST_TESTHTTPSERVERTOKEN_H_

#include <baselib/httpserver/HttpServer.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/SimpleTaskControlToken.h>
#include <baselib/tasks/Task.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <string>

#include <utests/baselib/Utf.h>

/************************************************************************
 * A server whose control token was cancelled before it started - Carbon's row 2.7, point 10 of
 * notes/plans/issues/http2-branch-review-2026-12-31-record.md, CS-51 of
 * notes/plans/http2-branch-review-implementation-plan.md
 */

namespace utest
{
    namespace httpservertoken
    {
        /**
         * @brief Waits, with a bound, for the end of a task. The state is the library's own, and its queue has no wait
         * with a bound, so this asks for it in a loop
         */

        inline bool endsInTime( SAA_in const bl::om::ObjPtr< bl::tasks::Task >& task )
        {
            const auto deadline = bl::os::chrono::steady_clock::now() + bl::os::chrono::seconds( 10 );

            while( bl::tasks::Task::Completed != task -> getState() )
            {
                if( bl::os::chrono::steady_clock::now() >= deadline )
                {
                    return false;
                }

                bl::os::sleep( bl::time::milliseconds( 5 ) );
            }

            return true;
        }

    } // httpservertoken

} // utest

/**
 * @brief The server stops by itself, as if the token had been cancelled right behind its start
 */

UTF_AUTO_TEST_CASE( HttpServer_ACancelledTokenStopsTheServerTests )
{
    using namespace bl;
    using namespace bl::tasks;

    const auto token = SimpleTaskControlTokenImpl::createInstance< TaskControlTokenRW >();

    token -> requestCancel();

    /*
     * No client ever comes, so there is no backend
     */

    const om::ObjPtr< httpserver::ServerBackendProcessing > backend;

    const auto server = httpserver::HttpServer::createInstance<>(
        om::copy( backend ),
        token,
        "127.0.0.1"                                                             /* host */,
        static_cast< unsigned short >( 0 /* ephemeral */ )                      /* port */,
        std::string()                                                           /* privateKeyPem */,
        std::string()                                                           /* certificatePem */
        );

    const auto task = om::qi< Task >( server );

    bool hasEnded = false;

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            eq -> push_back( task );

            hasEnded = utest::httpservertoken::endsInTime( task );

            /*
             * Only for a server which goes on, so that the case ends all the same
             */

            token -> requestCancel();

            eq -> wait( task );
            eq -> forceFlushNoThrow();
        }
        );

    UTF_CHECK( hasEnded );

    /*
     * By the cancel, and not by a failure of its own
     */

    UTF_REQUIRE( task -> isFailed() );
    UTF_CHECK_EQUAL(
        eh::errorCodeFromExceptionPtr( task -> exception() ),
        eh::error_code( asio::error::operation_aborted )
        );
}

#endif /* __UTEST_TESTHTTPSERVERTOKEN_H_ */
