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

#ifndef __UTEST_TESTSIMPLEHTTP2TASK_H_
#define __UTEST_TESTSIMPLEHTTP2TASK_H_

#include <baselib/httpclient/SimpleHttp2Task.h>

#include <baselib/http/SimpleHttpTask.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>

#include <baselib/core/ProcessDisposables.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <string>
#include <vector>

#include <utests/baselib/Http1DriverTestUtils.h>
#include <utests/baselib/HttpServerHelpers.h>
#include <utests/baselib/SimpleHttp2TestUtils.h>
#include <utests/baselib/UtfArgsParser.h>
#include <utests/baselib/Utf.h>

/*
 * The compatibility facade over cleartext, httpclient/SimpleHttp2Task.h (notes/plans/issues/l8-s8-1-compatibility-
 * facade-design.md 7): its cleartext types at HTTP/1.1 through the cleartext default session, against a scripted
 * peer which records what reached the wire, and the old task beside it against the library's own HTTP server
 */

namespace utest
{
    namespace facadetcp
    {
        typedef http1driver::ScriptedPeer                                       ScriptedPeer;

        /**
         * @brief A peer which records the request it is sent and answers it with a canned response
         */

        inline auto answering( SAA_in std::string&& response ) -> ScriptedPeer::script_t
        {
            return [ response ]( SAA_inout ScriptedPeer& peer, SAA_inout bl::asio::ip::tcp::socket& socket ) -> void
            {
                peer.record( ScriptedPeer::readRequest( socket ) );

                ScriptedPeer::send( socket, response );
            };
        }

        inline auto lowered( SAA_in const std::string& text ) -> std::string
        {
            return bl::str::ascii::to_lower_copy( text );
        }

        inline auto mapText( SAA_in const bl::http::HeadersMap& headers ) -> std::string
        {
            std::vector< std::string > entries;

            for( const auto& entry : headers )
            {
                entries.push_back( entry.first + "=[" + entry.second + "]" );
            }

            std::sort( entries.begin(), entries.end() );

            std::string result;

            for( const auto& entry : entries )
            {
                result += entry;
                result += "\n";
            }

            return result;
        }

        /**
         * @brief A cleartext facade type with its request URL exposed, for the cases which need no peer
         */

        template
        <
            typename E = void
        >
        class UrlProbeT : public bl::tasks::SimpleHttp2Task
        {
            BL_DECLARE_OBJECT_IMPL( UrlProbeT )

        protected:

            UrlProbeT(
                SAA_in          std::string&&                                   host,
                SAA_in          const unsigned short                            port,
                SAA_in          const std::string&                              path
                )
                :
                bl::tasks::SimpleHttp2Task( BL_PARAM_FWD( host ), port, path, "GET", std::string(), HeadersMap() )
            {
            }

        public:

            auto url() const -> std::string
            {
                return createRequestUrl().toString();
            }
        };

        typedef bl::om::ObjectImpl< UrlProbeT<> > UrlProbeImpl;

    } // facadetcp

} // utest

/**
 * @brief A GET over cleartext, at HTTP/1.1: what goes on the wire - Host with a port which is not the default,
 * Accept, no User-Agent unless one is set, as the old task's empty default, and no Connection: close - and the getters
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_GetOverHttp1Tests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facade;
    using namespace utest::facadetcp;

    for( int i = 0; i < 2; ++i )
    {
        const bool isAgentSet = ( 1 == i );

        ScriptedPeer peer(
            answering(
                "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 5\r\nSet-Cookie: s=1\r\n"
                "X-Item: first\r\nX-Item: second\r\n\r\nhello"
                )
            );

        const auto taskImpl = SimpleHttp2GetTaskImpl::createInstance( std::string( "127.0.0.1" ), peer.port(), "/plain" );

        if( isAgentSet )
        {
            taskImpl -> userAgent( "facade-test/1" );
        }

        const auto task = om::qi< Task >( taskImpl );

        runTask( task );

        requireSucceeded( task );

        UTF_REQUIRE_EQUAL( taskImpl -> getHttpStatus(), 200U );
        UTF_REQUIRE_EQUAL( taskImpl -> getResponse(), std::string( "hello" ) );

        const auto& headers = taskImpl -> getResponseHeaders();

        UTF_REQUIRE( headers.end() != headers.find( "cookie" ) );
        UTF_REQUIRE_EQUAL( headers.find( "cookie" ) -> second, std::string( "s=1;" ) );

        UTF_REQUIRE( headers.end() != headers.find( "x-item" ) );
        UTF_REQUIRE_EQUAL( headers.find( "x-item" ) -> second, std::string( "first" ) );
        UTF_REQUIRE( headers.end() == headers.find( "set-cookie" ) );

        UTF_REQUIRE_EQUAL(
            taskImpl -> getRemoteEndpointId(),
            "127.0.0.1:" + utils::lexical_cast< std::string >( peer.port() )
            );

        UTF_REQUIRE( peer.waitForRecords( 1U ) );

        const auto request = lowered( peer.records()[ 0 ] );

        UTF_REQUIRE( 0U == request.find( "get /plain http/1.1\r\n" ) );

        UTF_REQUIRE(
            std::string::npos != request.find( "host: 127.0.0.1:" + utils::lexical_cast< std::string >( peer.port() ) + "\r\n" )
            );

        UTF_REQUIRE( std::string::npos != request.find( "accept: */*\r\n" ) );
        UTF_REQUIRE( std::string::npos == request.find( "connection: close" ) );

        if( isAgentSet )
        {
            UTF_REQUIRE( std::string::npos != request.find( "user-agent: facade-test/1\r\n" ) );
        }
        else
        {
            UTF_REQUIRE( std::string::npos == request.find( "user-agent:" ) );
        }
    }
}

/**
 * @brief Each cleartext type sends its verb, path and content, and the generic one a method of its own
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_TypesOverHttp1Tests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facade;
    using namespace utest::facadetcp;

    struct TypeCase
    {
        std::string                                                             expectedHead;
        std::string                                                             expectedBody;
    };

    const auto fnRun = []( SAA_in const om::ObjPtr< SimpleHttp2Task >& taskImpl, SAA_in ScriptedPeer& peer )
        -> std::string
    {
        const auto task = om::qi< Task >( taskImpl );

        runTask( task );

        requireSucceeded( task );

        UTF_REQUIRE_EQUAL( taskImpl -> getResponse(), std::string( "ok" ) );

        UTF_REQUIRE( peer.waitForRecords( 1U ) );

        return peer.records()[ 0 ];
    };

    const std::string response( "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok" );

    std::vector< std::string > requests;

    {
        ScriptedPeer peer( answering( cpp::copy( response ) ) );

        requests.push_back( fnRun(
            SimpleHttp2GetTaskImpl::createInstance< SimpleHttp2Task >( std::string( "127.0.0.1" ), peer.port(), "/get" ),
            peer ) );
    }

    {
        ScriptedPeer peer( answering( cpp::copy( response ) ) );

        requests.push_back( fnRun(
            SimpleHttp2DeleteTaskImpl::createInstance< SimpleHttp2Task >( std::string( "127.0.0.1" ), peer.port(), "/delete" ),
            peer ) );
    }

    {
        ScriptedPeer peer( answering( cpp::copy( response ) ) );

        requests.push_back( fnRun(
            SimpleHttp2GetWithContentTaskImpl::createInstance< SimpleHttp2Task >(
                std::string( "127.0.0.1" ), peer.port(), "/get-with", "query" ),
            peer ) );
    }

    {
        ScriptedPeer peer( answering( cpp::copy( response ) ) );

        requests.push_back( fnRun(
            SimpleHttp2PutTaskImpl::createInstance< SimpleHttp2Task >(
                std::string( "127.0.0.1" ), peer.port(), "/put", "put-body" ),
            peer ) );
    }

    {
        ScriptedPeer peer( answering( cpp::copy( response ) ) );

        requests.push_back( fnRun(
            SimpleHttp2PostTaskImpl::createInstance< SimpleHttp2Task >(
                std::string( "127.0.0.1" ), peer.port(), "/post", "post-body!" ),
            peer ) );
    }

    {
        ScriptedPeer peer( answering( cpp::copy( response ) ) );

        requests.push_back( fnRun(
            SimpleHttp2TaskImpl::createInstance< SimpleHttp2Task >(
                std::string( "127.0.0.1" ), peer.port(), "/patch", "PATCH", "patch", bl::http::HeadersMap() ),
            peer ) );
    }

    UTF_REQUIRE_EQUAL( requests.size(), 6U );

    const char* const heads[] =
    {
        "get /get http/1.1\r\n", "delete /delete http/1.1\r\n", "get /get-with http/1.1\r\n",
        "put /put http/1.1\r\n", "post /post http/1.1\r\n", "patch /patch http/1.1\r\n"
    };

    const char* const bodies[] = { "", "", "query", "put-body", "post-body!", "patch" };

    for( std::size_t i = 0U; i < requests.size(); ++i )
    {
        const auto request = lowered( requests[ i ] );

        UTF_CHECK( 0U == request.find( heads[ i ] ) );

        const std::string body( bodies[ i ] );

        if( body.empty() )
        {
            UTF_CHECK( std::string::npos == request.find( "content-length:" ) );
            UTF_CHECK( request.size() >= 4U && 0 == request.compare( request.size() - 4U, 4U, "\r\n\r\n" ) );
        }
        else
        {
            UTF_CHECK(
                std::string::npos != request.find( "content-length: " + utils::lexical_cast< std::string >( body.size() ) )
                );

            UTF_CHECK( request.size() >= body.size() && 0 == request.compare( request.size() - body.size(), body.size(), body ) );
        }
    }
}

/**
 * @brief The plan's acceptance, plainly: the same request through the old task and through the facade, against the
 * library's own HTTP server, gives the same status, header map and body - the old task at HTTP/1.0, the facade at
 * HTTP/1.1, since that server negotiates no ALPN (the note's 7, P2)
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_EquivalenceTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facade;
    using namespace utest::facadetcp;

    utest::http::HttpServerHelpers::startHttpServerAndExecuteCallback(
        []() -> void
        {
            const std::string paths[] =
            {
                utest::http::g_requestUri,
                utest::http::g_redirectedRequestUri,
                utest::http::g_notFoundUri
            };

            for( const auto& path : paths )
            {
                bl::http::HeadersMap oldHeaders;
                bl::http::HeadersMap newHeaders;

                oldHeaders[ "MyHeader" ] = "MyValue";
                newHeaders[ "MyHeader" ] = "MyValue";

                const auto oldTask = SimpleHttpGetTaskImpl::createInstance(
                    std::string( "127.0.0.1" ),
                    cpp::copy( test::UtfArgsParser::port() ),
                    path,
                    std::move( oldHeaders )
                    );

                const auto newTask = SimpleHttp2GetTaskImpl::createInstance(
                    std::string( "127.0.0.1" ),
                    cpp::copy( test::UtfArgsParser::port() ),
                    path,
                    std::move( newHeaders )
                    );

                oldTask -> userAgent( "equivalence-test/1" );
                newTask -> userAgent( "equivalence-test/1" );

                runTask( om::qi< Task >( oldTask ) );
                runTask( om::qi< Task >( newTask ) );

                UTF_MESSAGE( "path " + path + ", the old task's header map:\n" + mapText( oldTask -> getResponseHeaders() ) );
                UTF_MESSAGE( "path " + path + ", the facade's header map:\n" + mapText( newTask -> getResponseHeaders() ) );

                UTF_CHECK_EQUAL( oldTask -> getHttpStatus(), newTask -> getHttpStatus() );
                UTF_CHECK_EQUAL( oldTask -> getResponse(), newTask -> getResponse() );
                UTF_CHECK_EQUAL( mapText( oldTask -> getResponseHeaders() ), mapText( newTask -> getResponseHeaders() ) );

                UTF_CHECK_EQUAL( om::qi< Task >( oldTask ) -> isFailed(), om::qi< Task >( newTask ) -> isFailed() );

                if( om::qi< Task >( oldTask ) -> isFailed() && om::qi< Task >( newTask ) -> isFailed() )
                {
                    UTF_CHECK_EQUAL( messageOf( om::qi< Task >( oldTask ) ), messageOf( om::qi< Task >( newTask ) ) );
                }
            }
        }
        );

    /*
     * A RetryableWrapperTask repeats a request which has failed, of both alike. The port is bound and nobody listens:
     * each connection is refused, and nobody else can get the port meanwhile
     */

    asio::io_service ioService;
    asio::ip::tcp::socket bound( ioService );

    bound.open( asio::ip::tcp::v4() );
    bound.bind( asio::ip::tcp::endpoint( asio::ip::address_v4::loopback(), 0U ) );

    const auto port = bound.local_endpoint().port();

    const auto requestsOf = []( SAA_in const cpp::function< om::ObjPtr< Task > () >& makeTask ) -> std::size_t
    {
        std::size_t made = 0U;

        const auto task = RetryableWrapperTask::createInstance< Task >(
            [ &made, &makeTask ]() -> om::ObjPtr< Task >
            {
                ++made;

                return makeTask();
            },
            3U                                                              /* maxRetryCount */,
            time::milliseconds( 1 )                                         /* retryTimeout */
            );

        runTask( task );

        UTF_CHECK( asio::error::connection_refused == eh::errorCodeFromExceptionPtr( task -> exception() ) );

        return made;
    };

    const auto oldRequests = requestsOf(
        [ port ]() -> om::ObjPtr< Task >
        {
            return om::qi< Task >( SimpleHttpGetTaskImpl::createInstance( std::string( "127.0.0.1" ), port, "/" ) );
        }
        );

    const auto newRequests = requestsOf(
        [ port ]() -> om::ObjPtr< Task >
        {
            return om::qi< Task >( SimpleHttp2GetTaskImpl::createInstance( std::string( "127.0.0.1" ), port, "/" ) );
        }
        );

    UTF_CHECK_EQUAL( oldRequests, 3U );
    UTF_CHECK_EQUAL( newRequests, 3U );
}

/**
 * @brief A response short of its Content-Length fails the task with the session's exception and message, not the
 * old task's, and the body stays empty (the note's 3.6)
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_TruncatedBodyTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facade;
    using namespace utest::facadetcp;

    ScriptedPeer peer( answering( "HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\n12345" ) );

    const auto taskImpl = SimpleHttp2GetTaskImpl::createInstance( std::string( "127.0.0.1" ), peer.port(), "/short" );

    const auto task = om::qi< Task >( taskImpl );

    runTask( task );

    UTF_REQUIRE( task -> isFailed() );
    UTF_REQUIRE( taskImpl -> getResponse().empty() );

    const auto message = messageOf( task );

    UTF_MESSAGE( "the truncated body's failure: " + message );

    UTF_REQUIRE( std::string::npos == message.find( "The HTTP response was truncated" ) );

    try
    {
        cpp::safeRethrowException( task -> exception() );
    }
    catch( eh::exception& e )
    {
        UTF_REQUIRE( eh::get_error_info< eh::errinfo_http_url >( e ) );
    }
}

/**
 * @brief The body is decoded by the old task's charset rule: ISO-8859-1 as it is, UTF-8 to ISO-8859-1 unless UTF-8 is
 * expected, and a charset of no other kind logged and left
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_CharsetOverHttp1Tests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facade;
    using namespace utest::facadetcp;

    const auto fnRun = [](
        SAA_in          const std::string&                                      contentType,
        SAA_in          const std::string&                                      body,
        SAA_in          const bool                                              isExpectUtf8Content
        )
        -> std::string
    {
        ScriptedPeer peer(
            answering(
                "HTTP/1.1 200 OK\r\nContent-Type: " + contentType + "\r\nContent-Length: " +
                utils::lexical_cast< std::string >( body.size() ) + "\r\n\r\n" + body
                )
            );

        const auto taskImpl = SimpleHttp2GetTaskImpl::createInstance( std::string( "127.0.0.1" ), peer.port(), "/charset" );

        taskImpl -> isExpectUtf8Content( isExpectUtf8Content );

        const auto task = om::qi< Task >( taskImpl );

        runTask( task );

        requireSucceeded( task );

        return taskImpl -> getResponse();
    };

    const std::string latin1( "caf\xe9" );
    const std::string utf8( "caf\xc3\xa9" );

    UTF_CHECK_EQUAL( fnRun( "text/plain; charset=iso-8859-1", latin1, false ), latin1 );
    UTF_CHECK_EQUAL( fnRun( "text/plain; charset=UTF-8", utf8, false ), latin1 );
    UTF_CHECK_EQUAL( fnRun( "text/plain; charset=\"utf-8\"", utf8, true ), utf8 );
    UTF_CHECK_EQUAL( fnRun( "text/plain", utf8, false ), utf8 );

    {
        /*
         * The unsupported charset's warning is logged on whichever thread maps the response, and the test binaries
         * route every warning to a test error, so the level is raised globally
         */

        Logging::LevelPusher pushLevel( Logging::LL_ERROR, true /* global */ );

        UTF_CHECK_EQUAL( fnRun( "text/plain; charset=KOI8-R", utf8, false ), utf8 );
    }
}

/**
 * @brief The request's URL over cleartext: the port only where it is not 80 - with no peer, since no case can bind
 * port 80
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_UrlOverHttp1Tests )
{
    using namespace bl;
    using namespace utest::facadetcp;

    UTF_REQUIRE_EQUAL(
        UrlProbeImpl::createInstance( std::string( "localhost" ), 80U, "/x" ) -> url(),
        std::string( "http://localhost/x" )
        );

    UTF_REQUIRE_EQUAL(
        UrlProbeImpl::createInstance( std::string( "localhost" ), 8080U, "/x" ) -> url(),
        std::string( "http://localhost:8080/x" )
        );
}

/**
 * @brief Once the process's registry has been disposed, as AppInitDone disposes it at its teardown, a facade task
 * fails with a message which says so rather than make sessions nothing would dispose; and once it is open again, as
 * an owning AppInitDone made after that opens it, a later task makes its sessions anew
 *
 * It puts the registry back as it found it, open, under the fixture, so that the cases behind it can run
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_TeardownTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facade;
    using namespace utest::facadetcp;

    auto& registry = ProcessDisposables::process();

    UTF_REQUIRE( registry.isOpen() );

    registry.disposeAll();

    UTF_REQUIRE( ! registry.isOpen() );

    {
        ScriptedPeer peer( answering( "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok" ) );

        const auto task = om::qi< Task >(
            SimpleHttp2GetTaskImpl::createInstance( std::string( "127.0.0.1" ), peer.port(), "/after-teardown" )
            );

        runTask( task );

        UTF_REQUIRE( task -> isFailed() );

        UTF_REQUIRE(
            std::string::npos != messageOf( task ).find( "The process-default HTTP sessions are not available" )
            );

        UTF_REQUIRE( peer.records().empty() );
    }

    registry.open();

    {
        ScriptedPeer peer( answering( "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok" ) );

        const auto taskImpl = SimpleHttp2GetTaskImpl::createInstance( std::string( "127.0.0.1" ), peer.port(), "/reopened" );

        const auto task = om::qi< Task >( taskImpl );

        runTask( task );

        requireSucceeded( task );

        UTF_REQUIRE_EQUAL( taskImpl -> getResponse(), std::string( "ok" ) );
    }

    UTF_REQUIRE( registry.isOpen() );
}

#endif /* __UTEST_TESTSIMPLEHTTP2TASK_H_ */
