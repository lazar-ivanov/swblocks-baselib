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

#ifndef __UTEST_TESTSIMPLEHTTP2SSLTASK_H_
#define __UTEST_TESTSIMPLEHTTP2SSLTASK_H_

#include <baselib/httpclient/SimpleHttp2Task.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <utests/baselib/FailureTestUtils.h>
#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Http2TlsTestServer.h>
#include <utests/baselib/SimpleHttp2TestUtils.h>
#include <utests/baselib/UtfCrypto.h>
#include <utests/baselib/Utf.h>

/*
 * The compatibility facade over TLS, httpclient/SimpleHttp2Task.h (notes/plans/issues/l8-s8-1-compatibility-facade-
 * design.md 7): its TLS types against the peer of design 8.2, which settles h2, through the TLS default session, and
 * read back through the old task's getters
 *
 * The host is "localhost" because the client verifies the peer name: UtfMain registers the dev root CA for every test
 * binary and the test server certificate is issued for that name
 */

namespace utest
{
    namespace facadetls
    {
        inline auto h2Preference() -> std::vector< std::string >
        {
            std::vector< std::string > preference;

            preference.push_back( "h2" );
            preference.push_back( "http/1.1" );

            return preference;
        }

        inline auto field( SAA_in const std::string& name, SAA_in const std::string& value ) -> bl::http2::HpackField
        {
            return bl::http2::HpackField( std::string( name ), std::string( value ) );
        }

        inline auto portText( SAA_in const unsigned short port ) -> std::string
        {
            return bl::utils::lexical_cast< std::string >( port );
        }

        /**
         * @brief A TLS facade type with its request URL exposed, for the cases which need no peer
         */

        template
        <
            typename E = void
        >
        class UrlProbeT : public bl::tasks::SimpleHttp2SslTask
        {
            BL_DECLARE_OBJECT_IMPL( UrlProbeT )

        protected:

            UrlProbeT(
                SAA_in          std::string&&                                   host,
                SAA_in          const unsigned short                            port,
                SAA_in          const std::string&                              path
                )
                :
                bl::tasks::SimpleHttp2SslTask( BL_PARAM_FWD( host ), port, path, "GET", std::string(), HeadersMap() )
            {
            }

        public:

            auto url() const -> std::string
            {
                return createRequestUrl().toString();
            }
        };

        typedef bl::om::ObjectImpl< UrlProbeT<> > UrlProbeImpl;

    } // facadetls

} // utest

/**
 * @brief A GET over TLS, which the peer settles as h2: the status, the folded header map, the body decoded by the old
 * task's charset rule, the task's own user agent and the default accept on the wire, and the endpoint id
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_SslGetOverHttp2Tests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facade;
    using namespace utest::facadetls;

    const auto seen = std::make_shared< SeenRequests >();

    const auto peer = h2peer::makeTlsPeer( h2Preference() );

    peer -> setResponder(
        [ seen ]( SAA_in const h2peer::Http2TestRequest& request ) -> h2peer::Http2ResponseScript
        {
            seen -> add(
                request.method + " " + request.scheme + " " + request.authority + " " + request.path +
                " ua=" + request.valueOf( "user-agent" ) + " accept=" + request.valueOf( "accept" )
                );

            http2::HpackFieldList fields;

            fields.push_back( field( "content-type", "text/plain; charset=utf-8" ) );
            fields.push_back( field( "set-cookie", "a=1" ) );
            fields.push_back( field( "set-cookie", "b=2" ) );
            fields.push_back( field( "x-item", "first" ) );
            fields.push_back( field( "x-item", "second" ) );

            return h2peer::Http2ResponseScript()
                .headers( 200U, fields )
                .data( "caf\xc3\xa9" )
                .endStream();
        }
        );

    h2driver::withPeer(
        peer,
        [ & ]( SAA_in const unsigned short port ) -> void
        {
            const auto taskImpl = SimpleHttp2SslGetTaskImpl::createInstance(
                std::string( "localhost" ),
                port,
                "/secure",
                std::string()
                );

            taskImpl -> userAgent( "facade-test/1" );

            const auto task = om::qi< Task >( taskImpl );

            /*
             * Until it is scheduled the task answers the queue itself
             */

            UTF_REQUIRE( Task::Created == task -> getState() );
            UTF_REQUIRE( ! task -> isFailed() );
            UTF_REQUIRE( ! task -> isFailedOrFailing() );
            UTF_REQUIRE( nullptr == task -> exception() );

            runTask( task );

            requireSucceeded( task );

            UTF_REQUIRE_EQUAL( taskImpl -> getHttpStatus(), 200U );
            UTF_REQUIRE_EQUAL( taskImpl -> getResponse(), std::string( "caf\xe9" ) );

            const auto& headers = taskImpl -> getResponseHeaders();

            UTF_REQUIRE( headers.end() != headers.find( "content-type" ) );
            UTF_REQUIRE( headers.end() != headers.find( "cookie" ) );
            UTF_REQUIRE_EQUAL( headers.find( "cookie" ) -> second, std::string( "a=1;b=2;" ) );

            UTF_REQUIRE( headers.end() != headers.find( "x-item" ) );
            UTF_REQUIRE_EQUAL( headers.find( "x-item" ) -> second, std::string( "first" ) );
            UTF_REQUIRE( headers.end() == headers.find( "set-cookie" ) );
            UTF_REQUIRE( headers.end() == headers.find( "connection" ) );

            UTF_REQUIRE( taskImpl -> tryGetResponseHeader( "X-ITEM" ) );
            UTF_REQUIRE_EQUAL( *taskImpl -> tryGetResponseHeader( "X-ITEM" ), std::string( "first" ) );

            UTF_REQUIRE_EQUAL( taskImpl -> getRemoteEndpointId(), std::string( "localhost:" ) + portText( port ) );

            const auto requests = seen -> seen();

            UTF_REQUIRE_EQUAL( requests.size(), 1U );

            UTF_REQUIRE_EQUAL(
                requests[ 0 ],
                "GET https localhost:" + portText( port ) + " /secure ua=facade-test/1 accept=*/*"
                );
        }
        );
}

/**
 * @brief Each TLS type sends its verb, path and content - the GET with a body, as the old TLS GET takes one - and the
 * generic one a method of its own
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_SslTypesTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facade;
    using namespace utest::facadetls;

    const auto seen = std::make_shared< SeenRequests >();

    const auto peer = h2peer::makeTlsPeer( h2Preference() );

    peer -> setResponder(
        [ seen ]( SAA_in const h2peer::Http2TestRequest& request ) -> h2peer::Http2ResponseScript
        {
            seen -> add(
                request.method + " " + request.path + " body=" + ( request.hasBody ? "yes" : "no" ) +
                " length=" + request.valueOf( "content-length" )
                );

            return h2peer::Http2ResponseScript()
                .headers( 200U )
                .data( request.method )
                .endStream();
        }
        );

    h2driver::withPeer(
        peer,
        [ & ]( SAA_in const unsigned short port ) -> void
        {
            std::vector< om::ObjPtr< SimpleHttp2SslTask > > tasks;

            tasks.push_back( SimpleHttp2SslGetTaskImpl::createInstance< SimpleHttp2SslTask >(
                std::string( "localhost" ), port, "/get-with", "query" ) );

            tasks.push_back( SimpleHttp2SslDeleteTaskImpl::createInstance< SimpleHttp2SslTask >(
                std::string( "localhost" ), port, "/delete" ) );

            tasks.push_back( SimpleHttp2SslPutTaskImpl::createInstance< SimpleHttp2SslTask >(
                std::string( "localhost" ), port, "/put", "put-body" ) );

            tasks.push_back( SimpleHttp2SslPostTaskImpl::createInstance< SimpleHttp2SslTask >(
                std::string( "localhost" ), port, "/post", "post-body!" ) );

            tasks.push_back( SimpleHttp2SslTaskImpl::createInstance< SimpleHttp2SslTask >(
                std::string( "localhost" ), port, "/patch", "PATCH", "patch", http::HeadersMap() ) );

            for( const auto& taskImpl : tasks )
            {
                const auto task = om::qi< Task >( taskImpl );

                runTask( task );

                requireSucceeded( task );

                UTF_REQUIRE_EQUAL( taskImpl -> getHttpStatus(), 200U );
            }

            UTF_REQUIRE_EQUAL( tasks[ 0 ] -> getResponse(), std::string( "GET" ) );
            UTF_REQUIRE_EQUAL( tasks[ 1 ] -> getResponse(), std::string( "DELETE" ) );
            UTF_REQUIRE_EQUAL( tasks[ 2 ] -> getContent(), std::string( "put-body" ) );
            UTF_REQUIRE_EQUAL( tasks[ 4 ] -> getResponse(), std::string( "PATCH" ) );

            const auto requests = seen -> seen();

            UTF_REQUIRE_EQUAL( requests.size(), 5U );

            UTF_CHECK_EQUAL( requests[ 0 ], std::string( "GET /get-with body=yes length=5" ) );
            UTF_CHECK_EQUAL( requests[ 1 ], std::string( "DELETE /delete body=no length=" ) );
            UTF_CHECK_EQUAL( requests[ 2 ], std::string( "PUT /put body=yes length=8" ) );
            UTF_CHECK_EQUAL( requests[ 3 ], std::string( "POST /post body=yes length=10" ) );
            UTF_CHECK_EQUAL( requests[ 4 ], std::string( "PATCH /patch body=yes length=5" ) );
        }
        );
}

/**
 * @brief Any status but 200 fails the task with the old task's HttpException, the status, the headers and the body
 * still readable; an expected status fails it just the same; and a 3xx is not followed, its redirect URL from its
 * location, or from the body's href where there is none
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_SslStatusTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facade;
    using namespace utest::facadetls;

    const auto seen = std::make_shared< SeenRequests >();

    const auto peer = h2peer::makeTlsPeer( h2Preference() );

    peer -> setResponder(
        [ seen ]( SAA_in const h2peer::Http2TestRequest& request ) -> h2peer::Http2ResponseScript
        {
            seen -> add( std::string( request.path ) );

            http2::HpackFieldList fields;

            fields.push_back( field( "content-type", "text/plain" ) );

            if( "/target" == request.path )
            {
                return h2peer::Http2ResponseScript()
                    .headers( 200U, fields )
                    .data( "followed" )
                    .endStream();
            }

            if( "/moved" == request.path )
            {
                fields.push_back( field( "location", "https://" + request.authority + "/target" ) );

                return h2peer::Http2ResponseScript()
                    .headers( 302U, fields )
                    .data( "<a href=\"https://body.example/ignored\">moved</a>" )
                    .endStream();
            }

            if( "/moved-body" == request.path )
            {
                return h2peer::Http2ResponseScript()
                    .headers( 301U, fields )
                    .data( "<a href=\"https://body.example/new\">moved</a>" )
                    .endStream();
            }

            return h2peer::Http2ResponseScript()
                .headers( 404U, fields )
                .data( "missing" )
                .endStream();
        }
        );

    h2driver::withPeer(
        peer,
        [ & ]( SAA_in const unsigned short port ) -> void
        {
            const auto fnRun = [ & ]( SAA_in const std::string& path, SAA_in const bool isExpected )
                -> om::ObjPtr< SimpleHttp2SslGetTaskImpl >
            {
                auto taskImpl = SimpleHttp2SslGetTaskImpl::createInstance(
                    std::string( "localhost" ),
                    port,
                    path,
                    std::string()
                    );

                if( isExpected )
                {
                    taskImpl -> addExpectedHttpStatuses( http::Parameters::redirectStatuses() );
                    http::StatusesList notFound;

                    notFound.insert( 404U );

                    taskImpl -> addExpectedHttpStatuses( notFound );
                }

                runTask( om::qi< Task >( taskImpl ) );

                return taskImpl;
            };

            for( int i = 0; i < 2; ++i )
            {
                const bool isExpected = ( 1 == i );

                const auto taskImpl = fnRun( "/missing", isExpected );
                const auto task = om::qi< Task >( taskImpl );

                UTF_REQUIRE( task -> isFailed() );

                UTF_REQUIRE_EQUAL( taskImpl -> getHttpStatus(), 404U );
                UTF_REQUIRE_EQUAL( taskImpl -> getResponse(), std::string( "missing" ) );
                UTF_REQUIRE( taskImpl -> tryGetResponseHeader( "content-type" ) );

                try
                {
                    cpp::safeRethrowException( task -> exception() );

                    UTF_FAIL( "a 404 must fail the task" );
                }
                catch( HttpException& e )
                {
                    const auto* status = eh::get_error_info< eh::errinfo_http_status_code >( e );

                    UTF_REQUIRE( status && 404 == *status );
                    UTF_REQUIRE( eh::get_error_info< eh::errinfo_is_expected >( e ) );

                    const auto* url = eh::get_error_info< eh::errinfo_http_url >( e );

                    UTF_REQUIRE( url );
                    UTF_REQUIRE_EQUAL( *url, std::string( "https://localhost:" ) + portText( port ) + "/missing" );

                    UTF_REQUIRE(
                        std::string( e.what() ).find(
                            "HTTP GET request to 'https://localhost:" + portText( port ) +
                            "/missing' returned error status code: 404"
                            ) != std::string::npos
                        );
                }
            }

            /*
             * A 3xx: not followed - the peer sees each path once - and its redirect URL is the location, over the
             * body's href; with no location, the body's href
             */

            const auto moved = fnRun( "/moved", false );

            UTF_REQUIRE( om::qi< Task >( moved ) -> isFailed() );
            UTF_REQUIRE_EQUAL( moved -> getHttpStatus(), 302U );

            const auto movedBody = fnRun( "/moved-body", false );

            UTF_REQUIRE( om::qi< Task >( movedBody ) -> isFailed() );
            UTF_REQUIRE_EQUAL( movedBody -> getHttpStatus(), 301U );

            const auto fnRedirectOf = []( SAA_in const om::ObjPtr< SimpleHttp2SslGetTaskImpl >& taskImpl ) -> std::string
            {
                try
                {
                    cpp::safeRethrowException( om::qi< Task >( taskImpl ) -> exception() );
                }
                catch( HttpException& e )
                {
                    const auto* redirect = eh::get_error_info< eh::errinfo_http_redirect_url >( e );

                    if( redirect )
                    {
                        return *redirect;
                    }
                }
                catch( std::exception& )
                {
                    /*
                     * Another one, which the task still has
                     */
                }

                utest::logFailure( om::qi< Task >( taskImpl ) -> exception() );

                return std::string( "no redirect" );
            };

            UTF_REQUIRE_EQUAL( fnRedirectOf( moved ), std::string( "https://localhost:" ) + portText( port ) + "/target" );
            UTF_REQUIRE_EQUAL( fnRedirectOf( movedBody ), std::string( "https://body.example/new" ) );

            const auto requests = seen -> seen();

            UTF_REQUIRE_EQUAL( requests.size(), 4U );
            UTF_CHECK_EQUAL( requests[ 2 ], std::string( "/moved" ) );
            UTF_CHECK_EQUAL( requests[ 3 ], std::string( "/moved-body" ) );
        }
        );
}

/**
 * @brief The request's deadline fails the task with the facade's own TimeoutException, its message over the old URL,
 * isTimedOut( ) true; in secure mode its path is [REDACTED] and the session's exception, whose message names the
 * path, is not nested
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_SslTimeoutTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facade;
    using namespace utest::facadetls;

    const auto peer = h2peer::makeTlsPeer( h2Preference() );

    peer -> setResponder(
        []( SAA_in const h2peer::Http2TestRequest& ) -> h2peer::Http2ResponseScript
        {
            return h2peer::Http2ResponseScript()
                .delay( 3000 )
                .headers( 200U )
                .data( "late" )
                .endStream();
        }
        );

    h2driver::withPeer(
        peer,
        [ & ]( SAA_in const unsigned short port ) -> void
        {
            for( int i = 0; i < 2; ++i )
            {
                const bool isSecureMode = ( 1 == i );

                const auto taskImpl = SimpleHttp2SslGetTaskImpl::createInstance(
                    std::string( "localhost" ),
                    port,
                    "/slow/secret",
                    std::string()
                    );

                taskImpl -> setTimeout( time::milliseconds( 300 ) );
                taskImpl -> isSecureMode( isSecureMode );

                const auto task = om::qi< Task >( taskImpl );

                runTask( task );

                UTF_REQUIRE( task -> isFailed() );
                UTF_REQUIRE( taskImpl -> isTimedOut() );

                try
                {
                    cpp::safeRethrowException( task -> exception() );

                    UTF_FAIL( "the request must time out" );
                }
                catch( TimeoutException& e )
                {
                    const std::string message( e.what() );

                    UTF_MESSAGE( "the timeout's message: " + message );

                    UTF_REQUIRE( eh::get_error_info< eh::errinfo_is_expected >( e ) );
                    UTF_REQUIRE( message.find( "HTTP GET request to 'https://localhost:" ) != std::string::npos );
                    UTF_REQUIRE( message.find( "has timed out" ) != std::string::npos );

                    if( isSecureMode )
                    {
                        UTF_REQUIRE( message.find( "[REDACTED]" ) != std::string::npos );
                        UTF_REQUIRE( message.find( "secret" ) == std::string::npos );
                        UTF_REQUIRE( nullptr == eh::get_error_info< eh::errinfo_nested_exception_ptr >( e ) );

                        const auto details = eh::get_error_info< eh::errinfo_http_request_details >( e );

                        UTF_REQUIRE( details && "[REDACTED]" == *details );
                    }
                    else
                    {
                        UTF_REQUIRE( message.find( "/slow/secret" ) != std::string::npos );
                        UTF_REQUIRE( nullptr != eh::get_error_info< eh::errinfo_nested_exception_ptr >( e ) );
                    }
                }
            }
        }
        );
}

/**
 * @brief A body past the maximum fails the task while it is still arriving, with the old check's message, and the
 * body stays empty
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_SslMaxResponseSizeTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facade;
    using namespace utest::facadetls;

    const auto peer = h2peer::makeTlsPeer( h2Preference() );

    peer -> setResponder(
        []( SAA_in const h2peer::Http2TestRequest& ) -> h2peer::Http2ResponseScript
        {
            return h2peer::Http2ResponseScript()
                .headers( 200U )
                .data( "0123456789" )
                .data( "0123456789" )
                .endStream();
        }
        );

    h2driver::withPeer(
        peer,
        [ & ]( SAA_in const unsigned short port ) -> void
        {
            const auto taskImpl = SimpleHttp2SslGetTaskImpl::createInstance(
                std::string( "localhost" ), port, "/big", std::string() );

            taskImpl -> setMaxResponseSize( 8U );

            UTF_REQUIRE_EQUAL( taskImpl -> getMaxResponseSize(), 8U );

            const auto task = om::qi< Task >( taskImpl );

            runTask( task );

            UTF_REQUIRE( task -> isFailed() );
            UTF_REQUIRE( taskImpl -> getResponse().empty() );

            UTF_REQUIRE(
                messageOf( task ).find( "The HTTP response body is larger than the maximum of 8 bytes" ) !=
                    std::string::npos
                );

            UTF_REQUIRE_THROW( cpp::safeRethrowException( task -> exception() ), BufferTooSmallException );
        }
        );
}

/**
 * @brief Two facade tasks to one server share one connection, which is the facade's purpose; and a stream the server
 * refuses is retried by the session, under the facade as under the session alone (the note's R2-1)
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_SslPoolingAndRetryTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facade;
    using namespace utest::facadetls;

    const auto seen = std::make_shared< SeenRequests >();

    const auto peer = h2peer::makeTlsPeer( h2Preference() );

    peer -> setResponder(
        [ seen ]( SAA_in const h2peer::Http2TestRequest& request ) -> h2peer::Http2ResponseScript
        {
            seen -> add( request.path + " stream=" + utils::lexical_cast< std::string >( request.streamIndex.value() ) );

            if( "/refused-once" == request.path && 3U == request.streamIndex.value() )
            {
                return h2peer::Http2ResponseScript().refuse();
            }

            return h2peer::Http2ResponseScript()
                .headers( 200U )
                .data( request.path )
                .endStream();
        }
        );

    h2driver::withPeer(
        peer,
        [ & ]( SAA_in const unsigned short port ) -> void
        {
            const char* paths[] = { "/first", "/second", "/refused-once" };

            for( const auto* path : paths )
            {
                const auto taskImpl = SimpleHttp2SslGetTaskImpl::createInstance(
                    std::string( "localhost" ), port, path, std::string() );

                const auto task = om::qi< Task >( taskImpl );

                runTask( task );

                requireSucceeded( task );

                UTF_REQUIRE_EQUAL( taskImpl -> getResponse(), std::string( path ) );
            }

            const auto requests = seen -> seen();

            UTF_REQUIRE_EQUAL( requests.size(), 4U );

            UTF_CHECK_EQUAL( requests[ 0 ], std::string( "/first stream=1" ) );
            UTF_CHECK_EQUAL( requests[ 1 ], std::string( "/second stream=2" ) );
            UTF_CHECK_EQUAL( requests[ 2 ], std::string( "/refused-once stream=3" ) );
            UTF_CHECK_EQUAL( requests[ 3 ], std::string( "/refused-once stream=4" ) );
        }
        );
}

/**
 * @brief A cancel before scheduling fails the scheduling at once with operation_aborted; one while the request runs
 * fails it with the session's UnexpectedException, carrying operation_aborted. A second run is refused after either,
 * and sends nothing
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_SslCancelTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facade;
    using namespace utest::facadetls;

    const auto seen = std::make_shared< SeenRequests >();

    const auto peer = h2peer::makeTlsPeer( h2Preference() );

    peer -> setResponder(
        [ seen ]( SAA_in const h2peer::Http2TestRequest& request ) -> h2peer::Http2ResponseScript
        {
            seen -> add( std::string( request.path ) );

            return h2peer::Http2ResponseScript()
                .delay( 5000 )
                .headers( 200U )
                .endStream();
        }
        );

    const auto fnEndedByACancel = []( SAA_in const om::ObjPtr< Task >& task ) -> bool
    {
        if( asio::error::operation_aborted == eh::errorCodeFromExceptionPtr( task -> exception() ) )
        {
            return true;
        }

        utest::logFailure( task -> exception() );

        return false;
    };

    const auto fnRequireRefusedAgain = []( SAA_in const om::ObjPtr< Task >& task ) -> void
    {
        runTask( task );

        UTF_REQUIRE( task -> isFailed() );

        UTF_REQUIRE_EQUAL(
            h2driver::exceptionMessageOf( task ),
            std::string( "An HTTP client request can be executed only once" )
            );
    };

    h2driver::withPeer(
        peer,
        [ & ]( SAA_in const unsigned short port ) -> void
        {
            {
                const auto taskImpl = SimpleHttp2SslGetTaskImpl::createInstance(
                    std::string( "localhost" ), port, "/never", std::string() );

                const auto task = om::qi< Task >( taskImpl );

                task -> requestCancel();

                UTF_REQUIRE( Task::Created == task -> getState() );
                UTF_REQUIRE( task -> isFailedOrFailing() );

                runTask( task );

                UTF_REQUIRE( task -> isFailed() );
                UTF_REQUIRE( fnEndedByACancel( task ) );

                fnRequireRefusedAgain( task );
            }

            {
                const auto taskImpl = SimpleHttp2SslGetTaskImpl::createInstance(
                    std::string( "localhost" ), port, "/running", std::string() );

                const auto task = om::qi< Task >( taskImpl );

                scheduleAndExecuteInParallel(
                    [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                    {
                        eq -> setOptions( ExecutionQueue::OptionKeepAll );

                        eq -> push_back( task );

                        UTF_REQUIRE( seen -> waitFor( 1U ) );

                        task -> requestCancel();

                        eq -> wait( task );
                    }
                    );

                UTF_REQUIRE( task -> isFailed() );
                UTF_REQUIRE( fnEndedByACancel( task ) );

                UTF_REQUIRE_THROW( cpp::safeRethrowException( task -> exception() ), UnexpectedException );

                fnRequireRefusedAgain( task );
            }

            UTF_REQUIRE_EQUAL( seen -> seen().size(), 1U );
        }
        );
}

/**
 * @brief What the note's 3.6 says of a request's fields: a caller's own User-Agent and Accept are each sent once, in
 * place of the defaults; an invalid header value and a Host naming another authority are refused before anything is
 * sent; and a path's dot segments are removed
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_SslRequestFieldsTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facade;
    using namespace utest::facadetls;

    const auto seen = std::make_shared< SeenRequests >();

    const auto peer = h2peer::makeTlsPeer( h2Preference() );

    peer -> setResponder(
        [ seen ]( SAA_in const h2peer::Http2TestRequest& request ) -> h2peer::Http2ResponseScript
        {
            std::size_t agents = 0U;
            std::size_t accepts = 0U;

            for( std::size_t i = 0U; i < request.fields.size(); ++i )
            {
                agents += ( "user-agent" == request.fields[ i ].name() ) ? 1U : 0U;
                accepts += ( "accept" == request.fields[ i ].name() ) ? 1U : 0U;
            }

            seen -> add(
                request.path + " agents=" + utils::lexical_cast< std::string >( agents ) +
                " accepts=" + utils::lexical_cast< std::string >( accepts ) +
                " ua=" + request.valueOf( "user-agent" ) + " accept=" + request.valueOf( "accept" ) +
                " x=" + request.valueOf( "x-caller" )
                );

            return h2peer::Http2ResponseScript()
                .headers( 200U )
                .endStream();
        }
        );

    h2driver::withPeer(
        peer,
        [ & ]( SAA_in const unsigned short port ) -> void
        {
            {
                http::HeadersMap headers;

                headers[ "User-Agent" ] = "caller-agent/2";
                headers[ "Accept" ] = "application/json";
                headers[ "X-Caller" ] = "1";

                const auto taskImpl = SimpleHttp2SslGetTaskImpl::createInstance(
                    std::string( "localhost" ), port, "/a/../fields", std::string(), std::move( headers ) );

                taskImpl -> userAgent( "task-agent/1" );

                const auto task = om::qi< Task >( taskImpl );

                runTask( task );

                requireSucceeded( task );
            }

            {
                http::HeadersMap headers;

                headers[ "X-Bad" ] = "a\r\nb";

                const auto task = om::qi< Task >(
                    SimpleHttp2SslGetTaskImpl::createInstance(
                        std::string( "localhost" ), port, "/bad-value", std::string(), std::move( headers ) )
                    );

                runTask( task );

                UTF_REQUIRE( task -> isFailed() );
                UTF_REQUIRE_THROW( cpp::safeRethrowException( task -> exception() ), InvalidDataFormatException );
            }

            {
                http::HeadersMap headers;

                headers[ "Host" ] = "elsewhere.example";

                const auto task = om::qi< Task >(
                    SimpleHttp2SslGetTaskImpl::createInstance(
                        std::string( "localhost" ), port, "/other-host", std::string(), std::move( headers ) )
                    );

                runTask( task );

                UTF_REQUIRE( task -> isFailed() );
                UTF_REQUIRE_THROW( cpp::safeRethrowException( task -> exception() ), ArgumentException );
            }

            const auto requests = seen -> seen();

            UTF_REQUIRE_EQUAL( requests.size(), 1U );

            UTF_CHECK_EQUAL(
                requests[ 0 ],
                std::string( "/fields agents=1 accepts=1 ua=caller-agent/2 accept=application/json x=1" )
                );
        }
        );
}

/**
 * @brief Secure mode redacts the path and the request's details of an HTTP failure's message and errinfo
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_SslSecureModeTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facade;
    using namespace utest::facadetls;

    const auto peer = h2peer::makeTlsPeer( h2Preference() );

    peer -> setResponder(
        []( SAA_in const h2peer::Http2TestRequest& ) -> h2peer::Http2ResponseScript
        {
            return h2peer::Http2ResponseScript()
                .headers( 500U )
                .data( "secret response" )
                .endStream();
        }
        );

    h2driver::withPeer(
        peer,
        [ & ]( SAA_in const unsigned short port ) -> void
        {
            const auto taskImpl = SimpleHttp2SslPostTaskImpl::createInstance(
                std::string( "localhost" ), port, "/token/secret", "secret request" );

            taskImpl -> isSecureMode( true );

            const auto task = om::qi< Task >( taskImpl );

            runTask( task );

            UTF_REQUIRE( task -> isFailed() );
            UTF_REQUIRE_EQUAL( taskImpl -> getHttpStatus(), 500U );

            try
            {
                cpp::safeRethrowException( task -> exception() );

                UTF_FAIL( "a 500 must fail the task" );
            }
            catch( HttpException& e )
            {
                const std::string message( e.what() );

                UTF_REQUIRE( message.find( "[REDACTED]" ) != std::string::npos );
                UTF_REQUIRE( message.find( "secret" ) == std::string::npos );

                UTF_REQUIRE( "[REDACTED]" == *eh::get_error_info< eh::errinfo_http_request_details >( e ) );

                const auto url = *eh::get_error_info< eh::errinfo_http_url >( e );

                UTF_REQUIRE_EQUAL( url, std::string( "https://localhost:" ) + portText( port ) + "[REDACTED]" );
            }
        }
        );
}

/**
 * @brief A cookie is not kept from one task to the next, since the default sessions keep none
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_SslCookiesNotKeptTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facade;
    using namespace utest::facadetls;

    const auto seen = std::make_shared< SeenRequests >();

    const auto peer = h2peer::makeTlsPeer( h2Preference() );

    peer -> setResponder(
        [ seen ]( SAA_in const h2peer::Http2TestRequest& request ) -> h2peer::Http2ResponseScript
        {
            seen -> add( request.path + " cookie=" + request.valueOf( "cookie" ) );

            http2::HpackFieldList fields;

            fields.push_back( field( "set-cookie", "session=1; Path=/" ) );

            return h2peer::Http2ResponseScript()
                .headers( 200U, fields )
                .endStream();
        }
        );

    h2driver::withPeer(
        peer,
        [ & ]( SAA_in const unsigned short port ) -> void
        {
            for( int i = 0; i < 2; ++i )
            {
                const auto task = om::qi< Task >(
                    SimpleHttp2SslGetTaskImpl::createInstance(
                        std::string( "localhost" ), port, "/cookies", std::string() )
                    );

                runTask( task );

                requireSucceeded( task );
            }

            const auto requests = seen -> seen();

            UTF_REQUIRE_EQUAL( requests.size(), 2U );
            UTF_CHECK_EQUAL( requests[ 1 ], std::string( "/cookies cookie=" ) );
        }
        );
}

/**
 * @brief The request's URL: the port only where it is not the scheme's default, an IPv6 literal in brackets, and a
 * path which does not begin with '/' refused - with no peer, since no case can bind port 443
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_SslUrlTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facadetls;

    UTF_REQUIRE_EQUAL(
        UrlProbeImpl::createInstance( std::string( "localhost" ), 443U, "/x" ) -> url(),
        std::string( "https://localhost/x" )
        );

    UTF_REQUIRE_EQUAL(
        UrlProbeImpl::createInstance( std::string( "localhost" ), 8443U, "/x?q=1" ) -> url(),
        std::string( "https://localhost:8443/x?q=1" )
        );

    UTF_REQUIRE_EQUAL(
        UrlProbeImpl::createInstance( std::string( "::1" ), 8443U, "/x" ) -> url(),
        std::string( "https://[::1]:8443/x" )
        );

    UTF_REQUIRE_THROW(
        UrlProbeImpl::createInstance( std::string( "localhost" ), 8443U, "relative" ) -> url(),
        ArgumentException
        );

    UTF_REQUIRE_THROW(
        UrlProbeImpl::createInstance( std::string( "localhost" ), 8443U, std::string() ) -> url(),
        ArgumentException
        );
}

/**
 * @brief CS-21: the TLS default session, the one every TLS facade task runs on, carries the default receive windows,
 * Chrome's, as every session with no browser profile does - its HTTP/2 layer is
 * Http2ConnectionConfig::defaultProfile( ), which utf_baselib_h2profiles2's
 * ClientSessionTls_BrowserProfileReachesTheConnectionTests shows a session's connection sends as it is
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_SslSessionHasTheDefaultWindowsTests )
{
    using namespace bl;
    using namespace bl::tasks;

    typedef bl::tasks::detail::SimpleHttp2DefaultSessions                      sessions_t;

    const auto session = sessions_t::current() -> session(
        true /* isTls */,
        &sessions_t::makeSession< TcpSslSocketAsyncStrandedBase >
        );

    const auto& profile = session -> config().http2Config.profile;

    UTF_REQUIRE_EQUAL( profile.settings.size(), 1U );

    UTF_REQUIRE_EQUAL(
        profile.settings[ 0 ].id.value(),
        static_cast< std::uint16_t >( http2::Globals::SETTINGS_INITIAL_WINDOW_SIZE )
        );

    UTF_REQUIRE_EQUAL( profile.settings[ 0 ].value.value(), 6291456U );
    UTF_REQUIRE_EQUAL( profile.connectionWindowUpdateIncrement.value(), 15663105U );
}

#endif /* __UTEST_TESTSIMPLEHTTP2SSLTASK_H_ */
