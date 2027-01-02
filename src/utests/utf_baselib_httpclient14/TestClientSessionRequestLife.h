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

#ifndef __UTEST_TESTCLIENTSESSIONREQUESTLIFE_H_
#define __UTEST_TESTCLIENTSESSIONREQUESTLIFE_H_

#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/ContentDecoder.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/Uri.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <utility>

#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Utf.h>

#include "TestClientSessionRequestFields.h"

/************************************************************************
 * How long a session's request may live, that it lives once, and where it may go - findings 6, 28 and 32 and
 * nits N13 and N28 of notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-31 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * The part of the request task, which each hop of the session's task is, has its cases in
 * utf_baselib_httpclient15
 */

namespace utest
{
    namespace sessionlife
    {
        using namespace utest::sessionfields;

        typedef bl::om::ObjPtr< PlainSessionImpl >                              session_ptr_t;
        typedef bl::om::ObjPtr< bl::httpclient::ClientRequestTask >             request_task_ptr_t;

        inline auto makeSession() -> session_ptr_t
        {
            auto session = PlainSessionImpl::createInstance( bl::httpclient::ClientSessionConfig() );

            session -> redirectPolicy().isEnabled( true );

            return session;
        }

        /**
         * @brief A GET to this server under this name of its host
         */

        inline auto requestTo(
            SAA_in          const Http1Peer&                                    peer,
            SAA_in          const std::string&                                  path,
            SAA_in_opt      const std::string&                                  host = "127.0.0.1"
            )
            -> bl::httpclient::ClientRequest
        {
            bl::httpclient::ClientRequest request;

            request.method( "GET" );
            request.url( bl::net::Uri::parse( "http://" + host + ":" + std::to_string( peer.port() ) + path ) );

            return request;
        }

        /**
         * @brief Runs the task to its end, and returns the message of its failure, if any
         */

        inline auto runToTheEnd(
            SAA_in          const bl::om::ObjPtr< bl::tasks::ExecutionQueue >&  eq,
            SAA_in          const request_task_ptr_t&                           requestTask
            )
            -> std::string
        {
            using namespace bl;

            const auto task = om::qi< tasks::Task >( requestTask );

            eq -> push_back( task );
            eq -> wait( task );

            return task -> isFailed() ? utest::h2driver::exceptionMessageOf( task ) : std::string();
        }

        inline auto runOnce( SAA_in const request_task_ptr_t& requestTask ) -> std::string
        {
            using namespace bl;
            using namespace bl::tasks;

            std::string failure;

            scheduleAndExecuteInParallel(
                [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepAll );

                    failure = runToTheEnd( eq, requestTask );
                }
                );

            return failure;
        }

        /**
         * @brief Runs one request twice. The second run is refused, whatever became of the first one: nothing goes out,
         * the first answer stays, and its cookie is not stored again
         */

        inline void chkASecondRunIsRefused(
            SAA_in          const Answer&                                       answer,
            SAA_in          const std::string&                                  expectedFailure,
            SAA_in          const unsigned                                      expectedStatus,
            SAA_in_opt      const bool                                          isCancelledBefore = false
            )
        {
            using namespace bl;
            using namespace bl::tasks;

            Http1Peer peer( { answer, ok() } );

            const auto session = makeSession();

            session -> decoders().registerDecoder(
                "x-broken",
                []() -> om::ObjPtr< httpclient::ContentDecoder >
                {
                    BL_THROW(
                        UnexpectedException(),
                        BL_MSG()
                            << "This decoder does not work"
                        );
                }
                );

            const auto requestTask = session -> createRequestTask( requestTo( peer, "/" ) );
            const auto task = om::qi< Task >( requestTask );

            std::string first;
            std::string second;

            std::size_t cookiesOfTheFirst = 0U;

            if( isCancelledBefore )
            {
                task -> requestCancel();
            }

            scheduleAndExecuteInParallel(
                [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepAll );

                    first = runToTheEnd( eq, requestTask );

                    cookiesOfTheFirst = session -> cookieJar().size();

                    session -> cookieJar().clear();

                    second = runToTheEnd( eq, requestTask );
                }
                );

            const auto cookiesOfTheSecond = session -> cookieJar().size();

            session -> dispose();

            if( expectedFailure.empty() )
            {
                UTF_CHECK_EQUAL( first, std::string() );
            }
            else if( std::string::npos == first.find( expectedFailure ) )
            {
                UTF_ERROR_MESSAGE( "The first run ended with '" + first + "'" );
            }

            UTF_CHECK_EQUAL( cookiesOfTheFirst, isCancelledBefore ? 0U : 1U );

            UTF_CHECK_EQUAL( second, std::string( "An HTTP client request can be executed only once" ) );
            UTF_CHECK_THROW( cpp::safeRethrowException( task -> exception() ), UnexpectedException );

            UTF_CHECK_EQUAL( cookiesOfTheSecond, 0U );
            UTF_CHECK_EQUAL( requestTask -> response().status(), expectedStatus );
            UTF_CHECK_EQUAL( peer.received().size(), isCancelledBefore ? 0U : 1U );
        }

        inline auto withCookie( SAA_in const std::string& remainder ) -> std::string
        {
            return "Set-Cookie: a=b\r\n" + remainder;
        }

    } // sessionlife

} // utest

/**
 * @brief The budget of a request, hops and all, starts when it is run and not when it is made
 */

UTF_AUTO_TEST_CASE( ClientSession_TheBudgetStartsWithTheRunTests )
{
    using namespace bl;
    using namespace utest::sessionlife;

    Http1Peer peer( { seeOther( "/b" ), ok() } );

    const auto session = makeSession();

    auto request = requestTo( peer, "/a" );

    request.totalTimeout( time::seconds( 2 ) );

    const auto requestTask = session -> createRequestTask( request );

    /*
     * Longer than the budget, which must not have begun yet
     */

    os::sleep( time::milliseconds( 2200 ) );

    const auto failure = runOnce( requestTask );

    session -> dispose();

    UTF_CHECK_EQUAL( failure, std::string() );
    UTF_CHECK_EQUAL( requestTask -> response().status(), 200U );
    UTF_CHECK_EQUAL( requestTask -> redirectHops(), 1U );
    UTF_CHECK_EQUAL( peer.received().size(), 2U );
}

/**
 * @brief A hop which waits in its queue behind other tasks does not get that time back
 */

UTF_AUTO_TEST_CASE( ClientSession_AQueuedHopKeepsTheDeadlineTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::sessionlife;

    Http1Peer peer( { seeOther( "/b" ), ok() } );

    const auto session = makeSession();

    auto request = requestTo( peer, "/a" );

    request.totalTimeout( time::seconds( 1 ) );

    const auto requestTask = session -> createRequestTask( request );
    const auto task = om::qi< Task >( requestTask );

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );
            eq -> setThrottleLimit( 1U );

            eq -> push_back( task );

            const auto other = eq -> push_back(
                []() -> void
                {
                    /*
                     * The budget goes by while the next hop is queued
                     */

                    os::sleep( time::milliseconds( 1500 ) );
                }
                );

            eq -> wait( task );
            eq -> wait( other );
        }
        );

    session -> dispose();

    UTF_REQUIRE( task -> isFailed() );
    UTF_CHECK_THROW( cpp::safeRethrowException( task -> exception() ), TimeoutException );
    UTF_CHECK_EQUAL( requestTask -> redirectHops(), 1U );
    UTF_CHECK_EQUAL( peer.received().size(), 1U );
}

UTF_AUTO_TEST_CASE( ClientSession_ASecondRunIsRefusedAfterAnAnswerTests )
{
    using namespace utest::sessionlife;

    chkASecondRunIsRefused( ok( withCookie( noContent() ) ), "" /* expectedFailure */, 200U /* expectedStatus */ );
}

/**
 * @brief The peer closes ahead of the end of the content
 */

UTF_AUTO_TEST_CASE( ClientSession_ASecondRunIsRefusedAfterAFailureTests )
{
    using namespace utest::sessionlife;

    chkASecondRunIsRefused(
        ok( withCookie( "Content-Length: 5\r\n\r\nab" ) ),
        "The HTTP request failed" /* expectedFailure */,
        200U /* expectedStatus */
        );
}

/**
 * @brief The decoder throws after the cookie was stored
 */

UTF_AUTO_TEST_CASE( ClientSession_ASecondRunIsRefusedAfterABadDecoderTests )
{
    using namespace utest::sessionlife;

    chkASecondRunIsRefused(
        ok( withCookie( "Content-Encoding: x-broken\r\nContent-Length: 2\r\n\r\nab" ) ),
        "This decoder does not work" /* expectedFailure */,
        200U /* expectedStatus */
        );
}

/**
 * @brief The cancel comes ahead of the first run. What the first failure says is the platform's text for the code
 */

UTF_AUTO_TEST_CASE( ClientSession_ASecondRunIsRefusedAfterACancelTests )
{
    using namespace bl;
    using namespace utest::sessionlife;

    chkASecondRunIsRefused(
        ok(),
        asio::error::make_error_code( asio::error::operation_aborted ).message() /* expectedFailure */,
        0U /* expectedStatus */,
        true /* isCancelledBefore */
        );
}

/**
 * @brief A host which no connection would reach under its own name is refused, and as a redirect's target it is not
 * followed
 */

UTF_AUTO_TEST_CASE( ClientSession_HostsNothingCanConnectToTests )
{
    using namespace bl;
    using namespace utest::sessionlife;

    for( const std::string host : { "[v1.example]", "127.1", "0x7f000001", "010.0.0.1", "127.0.0.1." } )
    {
        UTF_MESSAGE( BL_MSG() << "The host is " << host );

        Http1Peer peer( { seeOther( "http://" + host + "/b" ), ok() } );

        const auto session = makeSession();

        UTF_CHECK_THROW( ( void ) session -> createRequestTask( requestTo( peer, "/", host ) ), NotSupportedException );

        const auto requestTask = session -> createRequestTask( requestTo( peer, "/a" ) );
        const auto failure = runOnce( requestTask );

        session -> dispose();

        UTF_CHECK_EQUAL( failure, std::string() );
        UTF_CHECK_EQUAL( requestTask -> response().status(), 303U );
        UTF_CHECK_EQUAL( requestTask -> redirectHops(), 0U );
        UTF_CHECK_EQUAL( peer.received().size(), 1U );
    }

    /*
     * These are names, or addresses as they are usually written
     */

    const auto session = makeSession();

    for( const auto* const host : { "node.1", "1e100.net", "[::1]", "10.0.0.1" } )
    {
        httpclient::ClientRequest request;

        request.method( "GET" );
        request.url( net::Uri::parse( std::string( "http://" ) + host + "/" ) );

        UTF_CHECK( session -> createRequestTask( request ) );
    }

    session -> dispose();
}

/**
 * @brief The fragment of the URL goes with a redirect whose target has none, however many there are
 */

UTF_AUTO_TEST_CASE( ClientSession_ARedirectKeepsTheFragmentTests )
{
    using namespace bl;
    using namespace utest::sessionlife;

    const auto fragmentAfter = [](
        SAA_in          const std::string&                                      path,
        SAA_in          const std::vector< Answer >&                            answers
        )
        -> std::string
    {
        Http1Peer peer( answers );

        const auto session = makeSession();
        const auto requestTask = session -> createRequestTask( requestTo( peer, path ) );
        const auto failure = runOnce( requestTask );

        session -> dispose();

        UTF_CHECK_EQUAL( failure, std::string() );
        UTF_CHECK_EQUAL( requestTask -> response().status(), 200U );

        const auto& url = requestTask -> request().url();

        return url.hasFragment() ? url.path() + "#" + url.fragment() : url.path();
    };

    UTF_CHECK_EQUAL( fragmentAfter( "/a#old", { seeOther( "/b" ), ok() } ), std::string( "/b#old" ) );
    UTF_CHECK_EQUAL( fragmentAfter( "/a#old", { seeOther( "/b#new" ), ok() } ), std::string( "/b#new" ) );
    UTF_CHECK_EQUAL( fragmentAfter( "/a#old", { seeOther( "/b#" ), ok() } ), std::string( "/b#" ) );
    UTF_CHECK_EQUAL( fragmentAfter( "/a", { seeOther( "/b" ), ok() } ), std::string( "/b" ) );

    UTF_CHECK_EQUAL(
        fragmentAfter( "/a#old", { seeOther( "/b" ), seeOther( "/c" ), ok() } ),
        std::string( "/c#old" )
        );
}

#endif /* __UTEST_TESTCLIENTSESSIONREQUESTLIFE_H_ */
