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

#ifndef __UTEST_TESTHTTPCLIENTREQUESTTASKNORESPONSE_H_
#define __UTEST_TESTHTTPCLIENTREQUESTTASKNORESPONSE_H_

#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/HttpClientRequestTask.h>

#include <baselib/tasks/Task.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <string>

#include <utests/baselib/HttpClientRequestTaskTestUtils.h>
#include <utests/baselib/Utf.h>

/**
 * @brief A server which ends the stream in good order, but without a response, has failed the request: it is an
 * HttpException, as for a stream which ends with an error code, and not the UnexpectedException of a failure which
 * nobody expects
 */

UTF_AUTO_TEST_CASE( HttpClientRequestTask_AStreamWithoutAResponseIsAnHttpFailureTests )
{
    using namespace bl;
    using namespace bl::httpclient;
    using namespace utest::requesttask;

    /*
     * Also when an interim response has come, which is not the response
     */

    for( const auto isInterimSent : { false, true } )
    {
        const auto connection = ProbeConnection::createInstance(
            NegotiatedProtocol::fromAlpn( "h2" ),
            false /* isSubmitRefused */
            );

        const auto pool = ProbePool::createInstance(
            om::qi< ClientConnection >( connection ),
            true /* isAnswered */
            );

        const auto taskImpl = HttpClientRequestTaskImpl::createInstance(
            makeRequest(),
            makeKey(),
            om::qi< ConnectionPool >( pool )
            );

        const auto task = om::qi< tasks::Task >( taskImpl );

        runTask(
            task,
            [ & ]() -> void
            {
                connection -> waitFor( "submit" );

                if( isInterimSent )
                {
                    connection -> deliverHeaders( 103U, http::HeaderList(), true /* isInterim */ );
                }

                connection -> deliverClosed();
            }
            );

        UTF_REQUIRE( task -> isFailed() );

        UTF_CHECK_EQUAL( messageOf( task ), std::string( "The HTTP stream ended before any response header block" ) );
        UTF_CHECK_THROW( cpp::safeRethrowException( task -> exception() ), HttpException );
    }
}

/**
 * @brief A connection can close between the moment when the pool hands it out and the one when the request is given to
 * it, and refuses the request then. That is an HttpException as well: had the request come a little earlier, the
 * connection would have taken it and ended it with one
 */

UTF_AUTO_TEST_CASE( HttpClientRequestTask_ARefusedRequestIsAnHttpFailureTests )
{
    using namespace bl;
    using namespace bl::httpclient;
    using namespace utest::requesttask;

    const auto connection = ProbeConnection::createInstance(
        NegotiatedProtocol::fromAlpn( "h2" ),
        true /* isSubmitRefused */
        );

    const auto pool = ProbePool::createInstance(
        om::qi< ClientConnection >( connection ),
        true /* isAnswered */
        );

    const auto taskImpl = HttpClientRequestTaskImpl::createInstance(
        makeRequest(),
        makeKey(),
        om::qi< ConnectionPool >( pool )
        );

    const auto task = om::qi< tasks::Task >( taskImpl );

    runTask( task, []() -> void {} );

    UTF_REQUIRE( task -> isFailed() );

    UTF_CHECK_EQUAL( messageOf( task ), std::string( "The connection refused the request it was acquired for" ) );
    UTF_CHECK_THROW( cpp::safeRethrowException( task -> exception() ), HttpException );
}

#endif /* __UTEST_TESTHTTPCLIENTREQUESTTASKNORESPONSE_H_ */
