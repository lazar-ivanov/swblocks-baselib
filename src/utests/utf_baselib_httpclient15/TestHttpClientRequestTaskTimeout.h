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

#ifndef __UTEST_TESTHTTPCLIENTREQUESTTASKTIMEOUT_H_
#define __UTEST_TESTHTTPCLIENTREQUESTTASKTIMEOUT_H_

#include <baselib/httpclient/HttpClientRequestTask.h>

#include <baselib/tasks/Task.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <string>

#include <utests/baselib/HttpClientRequestTaskTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * Why a request gives its stream up - CS-28 of notes/plans/http2-full-review-implementation-plan.md, for
 * finding 2 of notes/plans/issues/http2-full-review-2026-12-27-record.md
 *
 * What a connection does with it is utf_baselib_h2client19's subject
 */

namespace utest
{
    namespace requesttasktimeout
    {
        using namespace utest::requesttask;

        /**
         * @brief The code with which a request gives its stream up, when the timeout which 'config' sets ends it,
         * or a cancel
         */

        inline auto cancelCodeOf(
            SAA_in          const bl::httpclient::HttpClientRequestConfig&      config,
            SAA_in          const bool                                          isCancelled,
            SAA_in          const std::string&                                  expectedMessage
            )
            -> bl::eh::error_code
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

            const auto taskImpl = HttpClientRequestTaskImpl::createInstance(
                makeRequest(),
                makeKey(),
                om::qi< ConnectionPool >( pool ),
                config
                );

            const auto task = om::qi< tasks::Task >( taskImpl );

            runTask(
                task,
                [ &connection, &config, &task, isCancelled ]() -> void
                {
                    connection -> waitFor( "submit" );

                    if( HttpClientRequestConfig::isArmed( config.streamIdleTimeout ) )
                    {
                        /*
                         * That timeout begins with the response
                         */

                        connection -> deliverHeaders( 200U, http::HeaderList(), false /* isInterim */ );
                    }

                    if( isCancelled )
                    {
                        task -> requestCancel();
                    }

                    connection -> waitFor( "cancel:42" );

                    /*
                     * As a driver answers every cancel, which also lets go of the request
                     */

                    connection -> deliverClosed( connection -> cancelCode() );
                }
                );

            UTF_REQUIRE( task -> isFailed() );

            requireTrue(
                messageOf( task ).find( expectedMessage ) != std::string::npos,
                "the request failed with: " + messageOf( task )
                );

            return connection -> cancelCode();
        }

    } // requesttasktimeout

} // utest

/**
 * @brief The connection is told a timeout, whichever it was, from a caller's own cancel, since only the first
 * says that the server may be gone
 */

UTF_AUTO_TEST_CASE( HttpClientRequestTask_ATimeoutNamesItselfTests )
{
    using namespace bl;
    using namespace utest::requesttasktimeout;

    const auto timedOut = eh::errc::make_error_code( eh::errc::timed_out );
    const auto shortTime = time::milliseconds( 100 );

    httpclient::HttpClientRequestConfig total;
    httpclient::HttpClientRequestConfig headers;
    httpclient::HttpClientRequestConfig idle;

    total.totalTimeout = shortTime;
    headers.responseHeadersTimeout = shortTime;
    idle.streamIdleTimeout = shortTime;

    UTF_CHECK_EQUAL( cancelCodeOf( total, false /* isCancelled */, "has timed out" ), timedOut );
    UTF_CHECK_EQUAL( cancelCodeOf( headers, false /* isCancelled */, "time" ), timedOut );
    UTF_CHECK_EQUAL( cancelCodeOf( idle, false /* isCancelled */, "time" ), timedOut );

    /*
     * The control
     */

    UTF_CHECK_EQUAL(
        cancelCodeOf( httpclient::HttpClientRequestConfig(), true /* isCancelled */, "was cancelled" ),
        asio::error::make_error_code( asio::error::operation_aborted )
        );
}

#endif /* __UTEST_TESTHTTPCLIENTREQUESTTASKTIMEOUT_H_ */
