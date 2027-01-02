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

#include <apps/bl-tool/commands/HttpClient.h>

#include <baselib/http2/HpackDynamicTable.h>

#include <baselib/core/FileEncoding.h>
#include <baselib/core/Logging.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <memory>
#include <string>
#include <vector>

#include <utests/baselib/BlToolHttpClientTestUtils.h>
#include <utests/baselib/Http1DriverTlsTestUtils.h>
#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Http2TlsTestServer.h>
#include <utests/baselib/UtfDirectoryFixture.h>
#include <utests/baselib/Utf.h>

/*
 * S8.2's 'httpclient request' over TLS (notes/plans/issues/l8-s8-2-bl-tool-command-design.md 6), each run parsed
 * under a bare root of its own over the TLS transport alone, so that this module makes the TLS session alone: against
 * the h2 peer, and against the HTTP/1.1 peer over TLS for an offer of http/1.1
 *
 * The host is "localhost" because the client verifies the peer name: UtfMain registers the dev root CA for every test
 * binary and the test server certificate is issued for that name. So --verify-root-ca has no case: its effect cannot
 * be seen here, and the manual TLS run uses it
 */

namespace utest
{
    namespace blhttpclienttls
    {
        typedef bltool::commands::HttpClientTlsTransport                        transport_t;
        typedef http1drivertls::TlsPeer                                         TlsPeer;

        inline void run( SAA_in std::vector< std::string > commandLine )
        {
            blhttpclient::runCommand< transport_t >( std::move( commandLine ) );
        }

        inline auto preference( SAA_in std::initializer_list< std::string > items ) -> std::vector< std::string >
        {
            return std::vector< std::string >( items );
        }

        inline auto field( SAA_in const std::string& name, SAA_in const std::string& value ) -> bl::http2::HpackField
        {
            return bl::http2::HpackField( std::string( name ), std::string( value ) );
        }

        /**
         * @brief An HTTP/1.1 peer over TLS which records the request head it reads, answers it as given, and waits
         * to be released
         */

        inline auto answeringHead( SAA_in std::string&& response ) -> TlsPeer::script_t
        {
            return [ response ]( SAA_inout TlsPeer& self, SAA_inout TlsPeer::sslstream_t& stream ) -> void
            {
                self.record( self.readRequestHead( stream ) );

                TlsPeer::send( stream, response );

                self.waitForRelease();
            };
        }

    } // blhttpclienttls

} // utest

/**
 * @brief A GET over TLS, which the h2 peer settles as h2: the request the peer sees, the status line the command
 * logs, and the body in --out exactly as it was received
 */

UTF_AUTO_TEST_CASE( HttpClient_TlsGetOverHttp2Tests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::blhttpclient;
    using namespace utest::blhttpclienttls;

    const auto seen = std::make_shared< Seen >();

    const auto peer = h2peer::makeTlsPeer( preference( { "h2", "http/1.1" } ) );

    peer -> setResponder(
        [ seen ]( SAA_in const h2peer::Http2TestRequest& request ) -> h2peer::Http2ResponseScript
        {
            seen -> add( request.method + " " + request.scheme + " " + request.authority + " " + request.path );

            http2::HpackFieldList fields;

            fields.push_back( field( "content-type", "text/plain" ) );

            return h2peer::Http2ResponseScript()
                .headers( 200U, fields )
                .data( "hello\nworld" )
                .endStream();
        }
        );

    TestDirectory dir;

    const auto out = dir.testFile( "out.txt" );

    LogLines log;

    unsigned short peerPort = 0U;

    {
        const Logging::LineLoggerPusher pushLogger( log.logger() );

        h2driver::withPeer(
            peer,
            [ & ]( SAA_in const unsigned short port ) -> void
            {
                peerPort = port;

                run(
                    args(
                        {
                            "httpclient", "request", "--host", "localhost", "--port", portText( port ),
                            "--path", "/get", "--ssl", "--out", out.string()
                        }
                        )
                    );
            }
            );
    }

    UTF_REQUIRE_EQUAL( peer -> recorder().failure(), std::string() );

    const auto entries = seen -> entries();

    UTF_REQUIRE_EQUAL( entries.size(), 1U );
    UTF_REQUIRE_EQUAL( entries[ 0 ], "GET https localhost:" + portText( peerPort ) + " /get" );

    UTF_REQUIRE( log.has( "HTTP status 200 over HTTP/2, ALPN h2" ) );

    UTF_REQUIRE_EQUAL( encoding::readTextFile( out ), std::string( "hello\nworld" ) );
}

/**
 * @brief HTTP/1.1 over TLS, against the HTTP/1.1 peer, which settles http/1.1 for any offer: the request line
 * and the protocol line. --alpn's own effect is HttpClient_TlsAlpnH2OnlyTests'
 */

UTF_AUTO_TEST_CASE( HttpClient_TlsHttp11Tests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::blhttpclient;
    using namespace utest::blhttpclienttls;

    TlsPeer peer( answeringHead( "HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\nabc" ) );

    TestDirectory dir;

    const auto out = dir.testFile( "out.txt" );

    LogLines log;

    {
        const Logging::LineLoggerPusher pushLogger( log.logger() );

        BL_SCOPE_EXIT(
            {
                peer.release();
            }
            );

        run(
            args(
                {
                    "httpclient", "request", "--host", "localhost", "--port", portText( peer.port() ),
                    "--path", "/h1", "--ssl", "--alpn", "http/1.1", "--out", out.string()
                }
                )
            );
    }

    UTF_REQUIRE( peer.waitForScriptEnd() );
    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

    const auto records = peer.records();

    UTF_REQUIRE_EQUAL( records.size(), 1U );
    UTF_REQUIRE_EQUAL( TlsPeer::requestLineOf( records[ 0 ] ), std::string( "GET /h1 HTTP/1.1" ) );

    UTF_REQUIRE( log.has( "HTTP status 200 over HTTP/1.1, ALPN http/1.1" ) );

    UTF_REQUIRE_EQUAL( encoding::readTextFile( out ), std::string( "abc" ) );
}

/**
 * @brief --alpn h2 over TLS, against the h2 peer preferring http/1.1: the peer selects h2 only because the offer
 * names nothing else, so the case reads the offer --alpn made, where the default offer of both would be steered to
 * http/1.1, which this peer cannot speak
 */

UTF_AUTO_TEST_CASE( HttpClient_TlsAlpnH2OnlyTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::blhttpclient;
    using namespace utest::blhttpclienttls;

    const auto peer = h2peer::makeTlsPeer( preference( { "http/1.1", "h2" } ) );

    peer -> setResponder(
        []( SAA_in const h2peer::Http2TestRequest& /* request */ ) -> h2peer::Http2ResponseScript
        {
            return h2peer::Http2ResponseScript()
                .headers( 200U )
                .data( "h2 only" )
                .endStream();
        }
        );

    TestDirectory dir;

    const auto out = dir.testFile( "out.txt" );

    LogLines log;

    {
        const Logging::LineLoggerPusher pushLogger( log.logger() );

        h2driver::withPeer(
            peer,
            [ & ]( SAA_in const unsigned short port ) -> void
            {
                run(
                    args(
                        {
                            "httpclient", "request", "--host", "localhost", "--port", portText( port ),
                            "--path", "/h2only", "--ssl", "--alpn", "h2", "--out", out.string()
                        }
                        )
                    );
            }
            );
    }

    UTF_REQUIRE_EQUAL( peer -> recorder().failure(), std::string() );

    UTF_REQUIRE( log.has( "HTTP status 200 over HTTP/2, ALPN h2" ) );

    UTF_REQUIRE_EQUAL( encoding::readTextFile( out ), std::string( "h2 only" ) );
}

/**
 * @brief A POST over TLS with --in: the method, the body and its Content-Type as the h2 peer sees them; and a 201,
 * which is a success
 */

UTF_AUTO_TEST_CASE( HttpClient_TlsPostTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::blhttpclient;
    using namespace utest::blhttpclienttls;

    const auto seen = std::make_shared< Seen >();

    const auto peer = h2peer::makeTlsPeer( preference( { "h2", "http/1.1" } ) );

    peer -> setResponder(
        [ seen ]( SAA_in const h2peer::Http2TestRequest& request ) -> h2peer::Http2ResponseScript
        {
            seen -> add( request.method + " " + request.path + " " + request.valueOf( "content-type" ) );

            return h2peer::Http2ResponseScript()
                .headers( 201U )
                .data( "created" )
                .endStream();
        }
        );

    TestDirectory dir;

    const auto in = dir.testFile( "in.txt" );
    const auto out = dir.testFile( "out.txt" );

    encoding::writeTextFile( in, "the body\nof the request", encoding::TextFileEncoding::Utf8_NoPreamble );

    LogLines log;

    {
        const Logging::LineLoggerPusher pushLogger( log.logger() );

        h2driver::withPeer(
            peer,
            [ & ]( SAA_in const unsigned short port ) -> void
            {
                run(
                    args(
                        {
                            "httpclient", "request", "--host", "localhost", "--port", portText( port ),
                            "--path", "/post", "--ssl", "--method", "POST", "--in", in.string(),
                            "--out", out.string()
                        }
                        )
                    );

                h2driver::requireStreamClosedAtPeer( peer -> recorder(), 1U );
            }
            );
    }

    UTF_REQUIRE_EQUAL( peer -> recorder().failure(), std::string() );

    const auto entries = seen -> entries();

    UTF_REQUIRE_EQUAL( entries.size(), 1U );
    UTF_REQUIRE_EQUAL( entries[ 0 ], std::string( "POST /post text/plain; charset=UTF-8" ) );

    UTF_REQUIRE_EQUAL( peer -> recorder().bodyOf( 1U ), std::string( "the body\nof the request" ) );

    UTF_REQUIRE( log.has( "HTTP status 201 over HTTP/2, ALPN h2" ) );

    UTF_REQUIRE_EQUAL( encoding::readTextFile( out ), std::string( "created" ) );
}

/**
 * @brief --headers, --agent and --cookies, as an HTTP/1.1 peer over TLS reads them: each a field of its own, and the
 * cookies one Cookie field, as the caller gave it. The last two take the place of what --headers says of the same
 */

UTF_AUTO_TEST_CASE( HttpClient_TlsRequestFieldsTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::blhttpclient;
    using namespace utest::blhttpclienttls;

    TlsPeer peer( answeringHead( "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok" ) );

    TestDirectory dir;

    const auto out = dir.testFile( "out.txt" );

    {
        BL_SCOPE_EXIT(
            {
                peer.release();
            }
            );

        run(
            args(
                {
                    "httpclient", "request", "--host", "localhost", "--port", portText( peer.port() ),
                    "--path", "/fields", "--ssl", "--alpn", "http/1.1", "--out", out.string(),
                    "--headers", "x-one=1", "x-two=2", "user-agent=old", "COOKIE=old=1",
                    "--agent", "agent/1", "--cookies", "a=1; b=2"
                }
                )
            );
    }

    UTF_REQUIRE( peer.waitForScriptEnd() );
    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

    const auto records = peer.records();

    UTF_REQUIRE_EQUAL( records.size(), 1U );

    const auto head = str::ascii::to_lower_copy( records[ 0 ] );

    UTF_REQUIRE( std::string::npos != head.find( "\r\nx-one: 1\r\n" ) );
    UTF_REQUIRE( std::string::npos != head.find( "\r\nx-two: 2\r\n" ) );
    UTF_REQUIRE( std::string::npos != head.find( "\r\nuser-agent: agent/1\r\n" ) );
    UTF_REQUIRE( std::string::npos != head.find( "\r\ncookie: a=1; b=2\r\n" ) );

    /*
     * One Cookie field, as the session merges the caller's with its jar's (ClientSession.h)
     */

    UTF_REQUIRE_EQUAL( head.find( "\r\ncookie:" ), head.rfind( "\r\ncookie:" ) );
    UTF_REQUIRE_EQUAL( head.find( "\r\nuser-agent:" ), head.rfind( "\r\nuser-agent:" ) );

    /*
     * Without --in there is no content which would have a type
     */

    UTF_REQUIRE( std::string::npos == head.find( "\r\ncontent-type:" ) );
}

/**
 * @brief --profile with --report over TLS: the request goes out under the built-in profile, and the command logs the
 * response's fidelity report; and a profile no built-in one is named, refused with the command's message
 */

UTF_AUTO_TEST_CASE( HttpClient_TlsProfileReportTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::blhttpclient;
    using namespace utest::blhttpclienttls;

    const auto seen = std::make_shared< Seen >();

    const auto peer = h2peer::makeTlsPeer( preference( { "h2", "http/1.1" } ) );

    peer -> setResponder(
        [ seen ]( SAA_in const h2peer::Http2TestRequest& request ) -> h2peer::Http2ResponseScript
        {
            seen -> add( request.valueOf( "user-agent" ) );

            return h2peer::Http2ResponseScript()
                .headers( 200U )
                .data( "profiled" )
                .endStream();
        }
        );

    TestDirectory dir;

    const auto out = dir.testFile( "out.txt" );

    LogLines log;

    {
        const Logging::LineLoggerPusher pushLogger( log.logger() );

        h2driver::withPeer(
            peer,
            [ & ]( SAA_in const unsigned short port ) -> void
            {
                run(
                    args(
                        {
                            "httpclient", "request", "--host", "localhost", "--port", portText( port ),
                            "--path", "/profiled", "--ssl", "--profile", "chrome", "--report",
                            "--out", out.string()
                        }
                        )
                    );
            }
            );
    }

    UTF_REQUIRE_EQUAL( peer -> recorder().failure(), std::string() );

    const auto entries = seen -> entries();

    UTF_REQUIRE_EQUAL( entries.size(), 1U );

    /*
     * The profile's own user agent, which no session sends without one
     */

    UTF_REQUIRE( std::string::npos != entries[ 0 ].find( "Chrome/" ) );

    UTF_REQUIRE( log.hasStartingWith( "browser profile ", ", family chrome, grade " ) );

    UTF_REQUIRE_EQUAL( encoding::readTextFile( out ), std::string( "profiled" ) );

    /*
     * A name no built-in profile has: refused before any connection, with the message the user reads
     */

    UTF_CHECK_THROW(
        run(
            args(
                {
                    "httpclient", "request", "--host", "localhost", "--port", "1",
                    "--path", "/", "--ssl", "--profile", "no-such-browser"
                }
                )
            ),
        UserMessageException
        );
}
