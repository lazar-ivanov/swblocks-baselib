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

#ifndef __UTEST_TESTCLIENTSESSIONREQUESTSTART_H_
#define __UTEST_TESTCLIENTSESSIONREQUESTSTART_H_

#include <baselib/httpclient/ClientSession.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/Uri.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/Http2DirectedPeer.h>
#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Utf.h>

#include "TestClientSessionRequestLife.h"

/************************************************************************
 * What a session's request takes from the moment when it starts, and not from the one when it is made: the
 * cookies of the jar - point 26 of notes/plans/issues/http2-branch-review-2026-12-31-record.md, CS-46 of
 * notes/plans/http2-branch-review-implementation-plan.md
 */

namespace utest
{
    namespace sessionstart
    {
        using namespace utest::sessionlife;

        inline auto makeHttp2Session() -> session_ptr_t
        {
            bl::httpclient::ClientSessionConfig config;

            config.connectionConfig = h2driver::cleartextHttp2Config();

            return PlainSessionImpl::createInstance( std::move( config ) );
        }

        inline auto urlTo(
            SAA_in          const bl::os::port_t                                port,
            SAA_in          const std::string&                                  path
            )
            -> bl::net::Uri
        {
            return bl::net::Uri::parse( "http://127.0.0.1:" + std::to_string( port ) + path );
        }

        /**
         * @brief The cookie field of a request as it came, or "none"
         */

        inline auto cookieOf( SAA_in const Received& request ) -> std::string
        {
            const auto values = request.all( "cookie" );

            return values.empty() ? "none" : values.size() > 1U ? "more than one" : values[ 0U ];
        }

        inline auto cookieOf( SAA_in const h2driver::PeerRequest& request ) -> std::string
        {
            std::string result = "none";

            for( const auto& field : request.fields )
            {
                if( "cookie" == field.name() )
                {
                    result = field.value();
                }
            }

            return result;
        }

        /**
         * @brief Runs one request over HTTP/2. The peer has one of these answers for each try, and the case hears of
         * the try before the answer goes out. Returns how many tries reached the peer
         */

        template
        <
            typename CALLABLE
        >
        inline std::size_t runOverTries(
            SAA_inout       h2driver::DirectedPeer&                             peer,
            SAA_in          const request_task_ptr_t&                           requestTask,
            SAA_in          const std::vector< Answer >&                        answers,
            SAA_in          const CALLABLE&                                     onTry
            )
        {
            using namespace bl;
            using namespace bl::tasks;

            scheduleAndExecuteInParallel(
                [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepAll );

                    const auto task = om::qi< Task >( requestTask );

                    eq -> push_back( task );

                    for( std::size_t i = 0U; i < answers.size(); ++i )
                    {
                        if( ! peer.waitForRequests( i + 1U ) )
                        {
                            break;
                        }

                        onTry( i );

                        answerOver2(
                            peer,
                            peer.seen().requests[ i ].streamId,
                            answers[ i ],
                            false /* isStreamed */
                            );
                    }

                    eq -> wait( task );
                }
                );

            /*
             * What the client has sent by now has arrived behind this
             */

            UTF_REQUIRE( peer.roundTrip() );

            return peer.seen().requests.size();
        }

    } // sessionstart

} // utest

/**
 * @brief Requests which are made together, and run one behind the other: a login, and what goes behind it
 */

UTF_AUTO_TEST_CASE( ClientSession_TheCookiesAreThoseOfTheStartTests )
{
    using namespace bl;
    using namespace utest::sessionstart;

    Http1Peer peer( { ok( "Set-Cookie: login=1; Path=/\r\n" + noContent() ), ok(), ok(), ok() } );

    const auto session = makeSession();

    const auto login = session -> createRequestTask( requestTo( peer, "/login" ) );
    const auto behindTheLogin = session -> createRequestTask( requestTo( peer, "/behind-the-login" ) );

    UTF_CHECK_EQUAL( runOnce( login ), std::string() );

    UTF_CHECK( ! behindTheLogin -> request().headers().tryGet( "cookie" ) );
    UTF_CHECK_EQUAL( runOnce( behindTheLogin ), std::string() );
    UTF_CHECK( behindTheLogin -> request().headers().tryGet( "cookie" ) );

    const auto aheadOfTheLogout = session -> createRequestTask( requestTo( peer, "/ahead-of-the-logout" ) );
    const auto behindTheLogout = session -> createRequestTask( requestTo( peer, "/behind-the-logout" ) );

    UTF_CHECK_EQUAL( runOnce( aheadOfTheLogout ), std::string() );

    session -> cookieJar().clear();

    UTF_CHECK_EQUAL( runOnce( behindTheLogout ), std::string() );

    session -> dispose();

    const auto received = peer.received();

    UTF_REQUIRE_EQUAL( received.size(), 4U );

    UTF_CHECK_EQUAL( cookieOf( received[ 0U ] ), std::string( "none" ) );
    UTF_CHECK_EQUAL( cookieOf( received[ 1U ] ), std::string( "login=1" ) );
    UTF_CHECK_EQUAL( cookieOf( received[ 2U ] ), std::string( "login=1" ) );
    UTF_CHECK_EQUAL( cookieOf( received[ 3U ] ), std::string( "none" ) );
}

/**
 * @brief A server sends a TRACE back as it came, so it gets no cookie of the jar - point 27 of the same record, CS-48
 * of the same plan
 */

UTF_AUTO_TEST_CASE( ClientSession_ATraceHasNoCookieTests )
{
    using namespace bl;
    using namespace utest::sessionstart;

    Http1Peer peer( { ok(), ok() } );

    const auto session = makeSession();

    auto request = requestTo( peer, "/" );

    ( void ) session -> cookieJar().setCookie( request.url(), "login=1" );

    const auto get = session -> createRequestTask( request );

    request.method( "TRACE" );

    const auto trace = session -> createRequestTask( request );

    UTF_CHECK_EQUAL( runOnce( get ), std::string() );
    UTF_CHECK_EQUAL( runOnce( trace ), std::string() );

    session -> dispose();

    const auto received = peer.received();

    UTF_REQUIRE_EQUAL( received.size(), 2U );

    UTF_CHECK_EQUAL( cookieOf( received[ 0U ] ), std::string( "login=1" ) );
    UTF_CHECK_EQUAL( received[ 1U ].method, std::string( "TRACE" ) );
    UTF_CHECK_EQUAL( cookieOf( received[ 1U ] ), std::string( "none" ) );
}

/**
 * @brief A request which is sent again reads the jar again
 */

UTF_AUTO_TEST_CASE( ClientSession_EachTryReadsTheJarTests )
{
    using namespace bl;
    using namespace utest::sessionstart;

    utest::h2driver::DirectedPeer peer;

    const auto session = makeHttp2Session();
    const auto url = urlTo( peer.port(), "/" );

    httpclient::ClientRequest request;

    request.method( "GET" );
    request.url( cpp::copy( url ) );

    ( void ) session -> cookieJar().setCookie( url, "try=1" );

    const auto requestTask = session -> createRequestTask( request );

    const auto tries = runOverTries(
        peer,
        requestTask,
        { refused(), ok() },
        [ & ]( SAA_in const std::size_t /* index */ ) -> void
        {
            ( void ) session -> cookieJar().setCookie( url, "try=2" );
        }
        );

    session -> dispose();

    UTF_CHECK_EQUAL( peer.failure(), std::string() );
    UTF_CHECK( ! om::qi< tasks::Task >( requestTask ) -> isFailed() );
    UTF_REQUIRE_EQUAL( tries, 2U );

    const auto requests = peer.seen().requests;

    UTF_CHECK_EQUAL( cookieOf( requests[ 0U ] ), std::string( "try=1" ) );
    UTF_CHECK_EQUAL( cookieOf( requests[ 1U ] ), std::string( "try=2" ) );
}

/**
 * @brief A full jar drops the cookie which was used least recently, and a request which does not run uses none
 */

UTF_AUTO_TEST_CASE( ClientSession_ARequestWhichDoesNotRunLeavesTheJarAloneTests )
{
    using namespace bl;
    using namespace utest::sessionstart;

    const auto session = makeSession();

    auto& jar = session -> cookieJar();

    const auto now = time::microsec_clock::universal_time();
    const bool isHttpApi = true;

    jar.maxCookiesPerDomain( 2U );

    ( void ) jar.setCookie( urlTo( 80U, "/a" ), "a=1; Path=/a", isHttpApi, now - time::seconds( 10 ) );
    ( void ) jar.setCookie( urlTo( 80U, "/b" ), "b=1; Path=/b", isHttpApi, now - time::seconds( 5 ) );

    httpclient::ClientRequest request;

    request.method( "GET" );
    request.url( urlTo( 80U, "/a" ) );

    const auto requestTask = session -> createRequestTask( request );

    UTF_REQUIRE( requestTask );

    ( void ) jar.setCookie( urlTo( 80U, "/c" ), "c=1; Path=/c" );

    UTF_CHECK_EQUAL( jar.cookieHeaderValue( urlTo( 80U, "/a" ) ), std::string() );
    UTF_CHECK_EQUAL( jar.cookieHeaderValue( urlTo( 80U, "/b" ) ), std::string( "b=1" ) );
    UTF_CHECK_EQUAL( jar.cookieHeaderValue( urlTo( 80U, "/c" ) ), std::string( "c=1" ) );

    session -> dispose();
}

/**
 * @brief The hop which stands in until the start is no try: the default policy allows three more behind the first one,
 * and no fifth
 */

UTF_AUTO_TEST_CASE( ClientSession_ARefusedRequestHasFourTriesTests )
{
    using namespace bl;
    using namespace utest::sessionstart;

    utest::h2driver::DirectedPeer peer;

    const auto session = makeHttp2Session();

    httpclient::ClientRequest request;

    request.method( "GET" );
    request.url( urlTo( peer.port(), "/" ) );

    /*
     * The peer has no answer for a fifth try, so this would end it
     */

    request.totalTimeout( time::seconds( 30 ) );

    const auto requestTask = session -> createRequestTask( request );

    const std::size_t expected = 1U + httpclient::ConnectionPoolPolicy::DEFAULT_MAX_RETRIES_PER_REQUEST;

    UTF_REQUIRE_EQUAL( expected, 4U );

    const auto tries = runOverTries(
        peer,
        requestTask,
        std::vector< Answer >( expected, refused() ),
        []( SAA_in const std::size_t /* index */ ) -> void {}
        );

    session -> dispose();

    UTF_CHECK_EQUAL( peer.failure(), std::string() );
    UTF_CHECK( om::qi< tasks::Task >( requestTask ) -> isFailed() );
    UTF_CHECK_EQUAL( tries, expected );
}

/**
 * @brief A cancel which comes before the task runs reaches the hop which is made when it does
 */

UTF_AUTO_TEST_CASE( ClientSession_ACancelAheadOfTheStartTests )
{
    using namespace bl;
    using namespace utest::sessionstart;

    Http1Peer peer( { ok() } );

    const auto session = makeSession();

    const auto requestTask = session -> createRequestTask( requestTo( peer, "/" ) );
    const auto task = om::qi< tasks::Task >( requestTask );

    task -> requestCancel();

    ( void ) runOnce( requestTask );

    session -> dispose();

    UTF_REQUIRE( task -> isFailed() );

    UTF_CHECK_EQUAL(
        eh::errorCodeFromExceptionPtr( task -> exception() ),
        asio::error::make_error_code( asio::error::operation_aborted )
        );

    UTF_CHECK_EQUAL( peer.received().size(), 0U );
}

#endif /* __UTEST_TESTCLIENTSESSIONREQUESTSTART_H_ */
