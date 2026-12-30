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

#ifndef __UTEST_TESTHTTPCLIENTREQUESTTASKWAITING_H_
#define __UTEST_TESTHTTPCLIENTREQUESTTASKWAITING_H_

#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/ClientTypes.h>
#include <baselib/httpclient/HttpClientRequestTask.h>

#include <baselib/tasks/Task.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <memory>
#include <string>
#include <utility>

#include <utests/baselib/HttpClientRequestTaskTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * A request which waits for a connection - CS-25 of notes/plans/http2-full-review-implementation-plan.md,
 * for finding 30 and nit N18 of notes/plans/issues/http2-full-review-2026-12-27-record.md
 *
 * What the pool does with what it is told is utf_baselib_h2client4's subject. These cases are about what
 * the request task and the session's task tell it
 */

namespace utest
{
    namespace requesttaskwaiting
    {
        using namespace utest::requesttask;

        /**
         * @brief Runs one request which gives up while it waits, and then answers it too late
         *
         * The request has said so through its token, and the slot of the late answer comes back once
         */

        inline void runWithdrawn(
            SAA_in          const bl::time::time_duration&                      totalTimeout,
            SAA_in          const bool                                          isCancelled,
            SAA_in          const std::string&                                  expectedMessage
            )
        {
            using namespace bl;
            using namespace bl::httpclient;

            const auto connection = ProbeConnection::createInstance(
                NegotiatedProtocol::fromAlpn( "h2" ),
                false /* isSubmitRefused */
                );

            const auto pool = ProbePool::createInstance(
                om::qi< ClientConnection >( connection ),
                true /* isAnswered */
                );

            pool -> holdTheAnswer();

            HttpClientRequestConfig config;

            config.totalTimeout = totalTimeout;

            const auto taskImpl = HttpClientRequestTaskImpl::createInstance(
                makeRequest(),
                makeKey(),
                om::qi< ConnectionPool >( pool ),
                config
                );

            const auto task = om::qi< tasks::Task >( taskImpl );

            runTask(
                task,
                [ &pool, &task, isCancelled ]() -> void
                {
                    UTF_REQUIRE( pool -> waitForAcquire() );

                    if( isCancelled )
                    {
                        UTF_CHECK( pool -> controlToken() && ! pool -> controlToken() -> isCanceled() );

                        task -> requestCancel();
                    }
                }
                );

            UTF_REQUIRE( task -> isFailed() );

            requireTrue(
                messageOf( task ).find( expectedMessage ) != std::string::npos,
                "the request failed with: " + messageOf( task )
                );

            UTF_CHECK( pool -> controlToken() && pool -> controlToken() -> isCanceled() );

            /*
             * The connection which the pool freed a moment too late
             */

            UTF_REQUIRE( pool -> releases().empty() );

            pool -> answerNow();

            UTF_REQUIRE( pool -> waitForRelease() );

            UTF_CHECK_EQUAL( pool -> releases().size(), 1U );
            UTF_CHECK_EQUAL( pool -> releases()[ 0U ], std::string( "0:failed" ) );
            UTF_CHECK( ! connection -> has( "submit" ) );
        }

    } // requesttaskwaiting

} // utest

/**
 * @brief A request which gives up while it waits tells the pool: by a cancel, and by its total timeout,
 * which is the only one that runs by then
 */

UTF_AUTO_TEST_CASE( HttpClientRequestTask_AWaitingRequestIsWithdrawnTests )
{
    using namespace utest::requesttaskwaiting;

    runWithdrawn( bl::time::seconds( 60 ), true /* isCancelled */, "was cancelled" );
    runWithdrawn( bl::time::milliseconds( 250 ), false /* isCancelled */, "has timed out" );
}

/**
 * @brief A request which has no timeout says so to the pool, where one which says nothing would get the
 * pool's default - by itself, and in a session
 */

UTF_AUTO_TEST_CASE( HttpClientRequestTask_ARequestWithoutATimeoutSaysSoToThePoolTests )
{
    using namespace bl;
    using namespace bl::httpclient;
    using namespace utest::requesttaskwaiting;

    const auto runOne = []( SAA_in const bool isInSession, SAA_in const time::time_duration& configured )
        -> time::time_duration
    {
        const auto connection = ProbeConnection::createInstance(
            NegotiatedProtocol::fromAlpn( "h2" ),
            false /* isSubmitRefused */
            );

        const auto pool = ProbePool::createInstance(
            om::qi< ClientConnection >( connection ),
            false /* isAnswered */
            );

        HttpClientRequestConfig config;

        config.totalTimeout = configured;

        om::ObjPtr< tasks::Task > task;

        if( isInSession )
        {
            SessionRequestPlan plan;

            plan.pool = om::ObjPtrCopyable< ConnectionPool >( om::qi< ConnectionPool >( pool ) );
            plan.state = om::ObjPtrCopyable< SessionState >( SessionStateImpl::createInstance< SessionState >() );
            plan.transportScheme = "https";
            plan.requestConfig = config;

            task = om::qi< tasks::Task >(
                SessionRequestTaskImpl::createInstance( std::move( plan ), makeRequest() )
                );
        }
        else
        {
            task = om::qi< tasks::Task >(
                HttpClientRequestTaskImpl::createInstance(
                    makeRequest(),
                    makeKey(),
                    om::qi< ConnectionPool >( pool ),
                    config
                    )
                );
        }

        runTask(
            task,
            [ &pool, &task ]() -> void
            {
                UTF_REQUIRE( pool -> waitForAcquire() );

                task -> requestCancel();
            }
            );

        return pool -> totalTimeout();
    };

    const time::time_duration none( time::milliseconds( 0 ) );

    UTF_CHECK_EQUAL( runOne( false /* isInSession */, none ), none );
    UTF_CHECK_EQUAL( runOne( false /* isInSession */, time::neg_infin ), none );
    UTF_CHECK_EQUAL( runOne( true /* isInSession */, none ), none );
    UTF_CHECK_EQUAL( runOne( true /* isInSession */, time::neg_infin ), none );

    /*
     * With one, a session states what is left of it, and a request by itself leaves the wait to the
     * pool's default
     */

    const auto remaining = runOne( true /* isInSession */, time::seconds( 60 ) );

    UTF_CHECK( ! remaining.is_special() && remaining > time::seconds( 30 ) );
    UTF_CHECK( runOne( false /* isInSession */, time::seconds( 60 ) ).is_special() );
}

#endif /* __UTEST_TESTHTTPCLIENTREQUESTTASKWAITING_H_ */
