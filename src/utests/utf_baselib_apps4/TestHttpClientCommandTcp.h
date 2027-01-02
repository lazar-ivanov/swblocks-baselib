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

#include <baselib/core/FileEncoding.h>
#include <baselib/core/Logging.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <exception>
#include <iostream>
#include <iterator>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <utests/baselib/BlToolHttpClientTestUtils.h>
#include <utests/baselib/Http1DriverTestUtils.h>
#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Http2TestServer.h>
#include <utests/baselib/UtfDirectoryFixture.h>
#include <utests/baselib/Utf.h>

/*
 * S8.2's 'httpclient request' over cleartext (notes/plans/issues/l8-s8-2-bl-tool-command-design.md 6), each run parsed
 * under a bare root of its own over the cleartext transport alone, so that this module makes the cleartext session
 * alone: against the HTTP/1.1 scripted peer and the h2 peer by prior knowledge; and the cases which need no peer -
 * the refusals, the status rule's failure, the URL, the ALPN list and the tree, and CS-21's root CA file refusals and
 * a failed request's one-line cause
 */

namespace utest
{
    namespace blhttpclienttcp
    {
        typedef bltool::commands::HttpClientTcpTransport                        transport_t;
        typedef bltool::commands::HttpClientRequestT< transport_t >             command_t;
        typedef http1driver::ScriptedPeer                                       ScriptedPeer;

        inline void run( SAA_in std::vector< std::string > commandLine )
        {
            blhttpclient::runCommand< transport_t >( std::move( commandLine ) );
        }

        /**
         * @brief What is behind the message with which a command line is refused, or null
         */

        inline auto behindTheMessage( SAA_in std::vector< std::string > commandLine ) -> std::exception_ptr
        {
            using namespace bl;

            try
            {
                run( std::move( commandLine ) );
            }
            catch( UserMessageException& e )
            {
                const auto* const cause = eh::get_error_info< eh::errinfo_nested_exception_ptr >( e );

                return cause ? *cause : std::exception_ptr();
            }

            return std::exception_ptr();
        }

        /**
         * @brief A cleartext HTTP/1.1 peer's script: it records the request it is sent and answers it as given
         */

        inline auto answering( SAA_in std::string&& response ) -> ScriptedPeer::script_t
        {
            return [ response ]( SAA_inout ScriptedPeer& peer, SAA_inout bl::asio::ip::tcp::socket& socket ) -> void
            {
                peer.record( ScriptedPeer::readRequest( socket ) );

                ScriptedPeer::send( socket, response );
            };
        }

        inline auto makeCleartextHttp2Peer() -> bl::om::ObjPtr< h2peer::Http2TestServer >
        {
            using namespace bl::tasks;

            const auto controlToken = SimpleTaskControlTokenImpl::createInstance< TaskControlTokenRW >();

            return h2peer::Http2TestServer::createInstance<>( controlToken );
        }

        /**
         * @brief Standard output, captured for the life of the object: the command writes the body there when no --out
         * is given
         */

        class CoutCapture
        {
            BL_NO_COPY_OR_MOVE( CoutCapture )

        private:

            std::ostringstream                                                  m_captured;
            std::streambuf*                                                     m_prev;

        public:

            CoutCapture()
                :
                m_prev( std::cout.rdbuf( m_captured.rdbuf() ) )
            {
            }

            ~CoutCapture() NOEXCEPT
            {
                std::cout.rdbuf( m_prev );
            }

            auto str() const -> std::string
            {
                return m_captured.str();
            }
        };

        /**
         * @brief Standard output which cannot be written, for the life of the object: its badbit is set, so that
         * a write to it does nothing and fails, as one to a full disk does
         */

        class CoutFailure
        {
            BL_NO_COPY_OR_MOVE( CoutFailure )

        public:

            CoutFailure()
            {
                std::cout.setstate( std::ios::badbit );
            }

            ~CoutFailure() NOEXCEPT
            {
                std::cout.clear();
            }
        };

        inline auto readBinaryFile( SAA_in const bl::fs::path& path ) -> std::string
        {
            bl::fs::SafeInputFileStreamWrapper file( path );

            auto& is = file.stream();

            return std::string( std::istreambuf_iterator< char >( is ), std::istreambuf_iterator< char >() );
        }

    } // blhttpclienttcp

} // utest

/**
 * @brief A GET over cleartext, which speaks HTTP/1.1 since nothing negotiates it: the request line and the Host the
 * scripted peer reads, the status line the command logs, and the body
 */

UTF_AUTO_TEST_CASE( HttpClient_CleartextGetOverHttp1Tests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::blhttpclient;
    using namespace utest::blhttpclienttcp;

    ScriptedPeer peer( answering( "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 5\r\n\r\nhello" ) );

    TestDirectory dir;

    const auto out = dir.testFile( "out.txt" );

    LogLines log;

    {
        const Logging::LineLoggerPusher pushLogger( log.logger() );

        run(
            args(
                {
                    "httpclient", "request", "--host", "127.0.0.1", "--port", portText( peer.port() ),
                    "--path", "/plain", "--out", out.string()
                }
                )
            );
    }

    UTF_REQUIRE( peer.waitForRecords( 1U ) );

    const auto request = str::ascii::to_lower_copy( peer.records()[ 0 ] );

    UTF_REQUIRE( 0U == request.find( "get /plain http/1.1\r\n" ) );
    UTF_REQUIRE( std::string::npos != request.find( "\r\nhost: 127.0.0.1:" + portText( peer.port() ) + "\r\n" ) );

    UTF_REQUIRE( log.has( "HTTP status 200 over HTTP/1.1, with no ALPN" ) );

    UTF_REQUIRE_EQUAL( encoding::readTextFile( out ), std::string( "hello" ) );
}

/**
 * @brief --h2c over cleartext, against the h2 peer, which speaks HTTP/2 by prior knowledge
 */

UTF_AUTO_TEST_CASE( HttpClient_CleartextH2cTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::blhttpclient;
    using namespace utest::blhttpclienttcp;

    const auto seen = std::make_shared< Seen >();

    const auto peer = makeCleartextHttp2Peer();

    peer -> setResponder(
        [ seen ]( SAA_in const h2peer::Http2TestRequest& request ) -> h2peer::Http2ResponseScript
        {
            seen -> add( request.method + " " + request.scheme + " " + request.authority + " " + request.path );

            return h2peer::Http2ResponseScript()
                .headers( 200U )
                .data( "h2c" )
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
                            "httpclient", "request", "--host", "127.0.0.1", "--port", portText( port ),
                            "--path", "/h2c", "--h2c", "--out", out.string()
                        }
                        )
                    );
            }
            );
    }

    UTF_REQUIRE_EQUAL( peer -> recorder().failure(), std::string() );

    const auto entries = seen -> entries();

    UTF_REQUIRE_EQUAL( entries.size(), 1U );
    UTF_REQUIRE_EQUAL( entries[ 0 ], "GET http 127.0.0.1:" + portText( peerPort ) + " /h2c" );

    UTF_REQUIRE( log.has( "HTTP status 200 over HTTP/2, with no ALPN" ) );

    UTF_REQUIRE_EQUAL( encoding::readTextFile( out ), std::string( "h2c" ) );
}

/**
 * @brief A status outside 2xx: the body is written, and then the command fails with the status, which the user reads
 */

UTF_AUTO_TEST_CASE( HttpClient_StatusTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::blhttpclient;
    using namespace utest::blhttpclienttcp;

    ScriptedPeer peer( answering( "HTTP/1.1 404 Not Found\r\nContent-Length: 7\r\n\r\nmissing" ) );

    TestDirectory dir;

    const auto out = dir.testFile( "out.txt" );

    UTF_CHECK_THROW_MESSAGE(
        run(
            args(
                {
                    "httpclient", "request", "--host", "127.0.0.1", "--port", portText( peer.port() ),
                    "--path", "/missing", "--out", out.string()
                }
                )
            ),
        UserMessageException,
        "The server answered with HTTP status 404"
        );

    UTF_REQUIRE( peer.waitForRecords( 1U ) );

    UTF_REQUIRE_EQUAL( encoding::readTextFile( out ), std::string( "missing" ) );
}

/**
 * @brief The refusals of a contradictory or malformed command line, each before anything is made: no peer listens,
 * and the port named is one nothing is connected to
 */

UTF_AUTO_TEST_CASE( HttpClient_RefusalsTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::blhttpclient;
    using namespace utest::blhttpclienttcp;

    UTF_CHECK_THROW_MESSAGE(
        run( args( { "httpclient", "request", "--host", "127.0.0.1", "--port", "1", "--path", "/", "--alpn", "h2" } ) ),
        UserMessageException,
        "--alpn applies to a TLS request only: ALPN is a TLS extension"
        );

    UTF_CHECK_THROW_MESSAGE(
        run( args( { "httpclient", "request", "--host", "127.0.0.1", "--port", "1", "--path", "/", "--profile", "chrome" } ) ),
        UserMessageException,
        "--profile applies to a TLS request only: a browser profile's TLS and HTTP/2 layers need TLS"
        );

    UTF_CHECK_THROW_MESSAGE(
        run( args( { "httpclient", "request", "--host", "127.0.0.1", "--port", "1", "--path", "/", "--ssl", "--h2c" } ) ),
        UserMessageException,
        "--h2c applies to a cleartext request only: over TLS, ALPN settles the protocol"
        );

    UTF_CHECK_THROW_MESSAGE(
        run( args( { "httpclient", "request", "--host", "127.0.0.1", "--port", "1", "--path", "nothing" } ) ),
        UserMessageException,
        "The path of an HTTP request must begin with '/'"
        );

    /*
     * A field name which is no token: http::HeaderList refuses it, and the command says so to the user
     */

    UTF_CHECK_THROW(
        run( args( { "httpclient", "request", "--host", "127.0.0.1", "--port", "1", "--path", "/", "--headers", "x@y=1" } ) ),
        UserMessageException
        );

    /*
     * What was wrong stays behind the message
     */

    const auto ofTheHeader = behindTheMessage(
        args( { "httpclient", "request", "--host", "127.0.0.1", "--port", "1", "--path", "/", "--headers", "x@y=1" } )
        );

    UTF_REQUIRE( ofTheHeader );
    UTF_CHECK_THROW( cpp::safeRethrowException( ofTheHeader ), InvalidDataFormatException );

    TestDirectory dir;

    const auto ofTheFile = behindTheMessage(
        args(
            {
                "httpclient", "request", "--host", "127.0.0.1", "--port", "1", "--path", "/",
                "--in", dir.testFile( "missing.txt" ).string()
            }
            )
        );

    UTF_REQUIRE( ofTheFile );
    UTF_CHECK_THROW( cpp::safeRethrowException( ofTheFile ), eh::system_error );
}

/**
 * @brief The request's URL, as the facade builds its own: the default port left out, any other kept, an IPv6
 * literal in brackets, and a path which does not begin with '/' refused, as is a host which is none. And the
 * endpoint which a failure names
 */

UTF_AUTO_TEST_CASE( HttpClient_RequestUrlTests )
{
    using namespace bl;
    using namespace utest::blhttpclienttcp;

    UTF_REQUIRE_EQUAL( command_t::requestUrl( true, "example.com", 443U, "/" ).toString(), "https://example.com/" );
    UTF_REQUIRE_EQUAL( command_t::requestUrl( true, "example.com", 8443U, "/x" ).toString(), "https://example.com:8443/x" );
    UTF_REQUIRE_EQUAL( command_t::requestUrl( false, "example.com", 80U, "/a/b" ).toString(), "http://example.com/a/b" );
    UTF_REQUIRE_EQUAL( command_t::requestUrl( false, "example.com", 443U, "/" ).toString(), "http://example.com:443/" );
    UTF_REQUIRE_EQUAL( command_t::requestUrl( false, "::1", 80U, "/" ).toString(), "http://[::1]/" );
    UTF_REQUIRE_EQUAL( command_t::requestUrl( true, "::1", 8443U, "/" ).toString(), "https://[::1]:8443/" );
    UTF_REQUIRE_EQUAL( command_t::requestUrl( true, "[::1]", 8443U, "/" ).toString(), "https://[::1]:8443/" );

    UTF_CHECK_THROW( command_t::requestUrl( true, "example.com", 443U, "x" ), UserMessageException );
    UTF_CHECK_THROW( command_t::requestUrl( true, "example.com", 443U, "" ), UserMessageException );
    UTF_CHECK_THROW( command_t::requestUrl( true, "h/x", 443U, "/" ), UserMessageException );

    UTF_CHECK_EQUAL(
        command_t::endpointText( command_t::requestUrl( true, "example.com", 443U, "/" ) ),
        std::string( "example.com:443" )
        );

    for( const std::string host : { "::1", "[::1]" } )
    {
        UTF_CHECK_EQUAL(
            command_t::endpointText( command_t::requestUrl( false, host, 8080U, "/" ) ),
            std::string( "[::1]:8080" )
            );
    }
}

/**
 * @brief --alpn's list: h2 and http/1.1 only, each at most once, in the order given
 */

UTF_AUTO_TEST_CASE( HttpClient_AlpnOfferTests )
{
    using namespace bl;
    using namespace utest::blhttpclienttcp;

    {
        const auto offer = command_t::alpnOffer( "h2, http/1.1" );

        UTF_REQUIRE_EQUAL( offer.size(), 2U );
        UTF_REQUIRE_EQUAL( offer[ 0 ], std::string( "h2" ) );
        UTF_REQUIRE_EQUAL( offer[ 1 ], std::string( "http/1.1" ) );
    }

    {
        const auto offer = command_t::alpnOffer( "http/1.1,h2" );

        UTF_REQUIRE_EQUAL( offer.size(), 2U );
        UTF_REQUIRE_EQUAL( offer[ 0 ], std::string( "http/1.1" ) );
        UTF_REQUIRE_EQUAL( offer[ 1 ], std::string( "h2" ) );
    }

    {
        const auto offer = command_t::alpnOffer( "http/1.1" );

        UTF_REQUIRE_EQUAL( offer.size(), 1U );
        UTF_REQUIRE_EQUAL( offer[ 0 ], std::string( "http/1.1" ) );
    }

    UTF_CHECK_THROW( command_t::alpnOffer( "spdy/3" ), UserMessageException );
    UTF_CHECK_THROW( command_t::alpnOffer( "h2,h2" ), UserMessageException );
    UTF_CHECK_THROW( command_t::alpnOffer( "" ), UserMessageException );
    UTF_CHECK_THROW( command_t::alpnOffer( "h2," ), UserMessageException );
}

/**
 * @brief The group under its parent: its one command found by its full name, and the command line of the leaf parsed
 */

UTF_AUTO_TEST_CASE( HttpClient_CmdLineTreeTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::blhttpclient;
    using namespace utest::blhttpclienttcp;

    TestRootT< transport_t > root;

    const auto command = root.parseCommandLine( "httpclient request --host localhost --path /" );

    UTF_REQUIRE( command != nullptr );
    UTF_REQUIRE_EQUAL( command -> getFullName(), std::string( "httpclient request" ) );
    UTF_REQUIRE( nullptr != dynamic_cast< command_t* >( command ) );

    /*
     * A root of its own for each line: an option keeps the value a parse gave it
     */

    {
        TestRootT< transport_t > other;

        UTF_CHECK_THROW( other.parseCommandLine( "httpclient request --path /" ), UserMessageException );
    }

    /*
     * --headers takes the several values its help names, and may be given more than once
     */

    {
        TestRootT< transport_t > other;

        UTF_REQUIRE( nullptr != other.parseCommandLine( "httpclient request --host h --path / --headers a=1 b=2" ) );
    }

    {
        TestRootT< transport_t > other;

        UTF_REQUIRE(
            nullptr != other.parseCommandLine( "httpclient request --host h --path / --headers a=1 --headers b=2" )
            );
    }
}

/**
 * @brief The body exactly as it was received, to --out and to standard output: one which holds a CR LF, a NUL and a
 * byte above 0x7f and ends in no newline comes back byte for byte, where the old command's line-by-line copy ends it
 * with one (S8.3's interop, notes/plans/issues/http2-manual-interop-procedure.md); and a standard output which cannot
 * be written fails the command
 */

UTF_AUTO_TEST_CASE( HttpClient_BodyIsWrittenByteForByteTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::blhttpclient;
    using namespace utest::blhttpclienttcp;

    const std::string body( "a\r\nb\0c\xff", 7U );

    const std::string response = "HTTP/1.1 200 OK\r\nContent-Length: 7\r\n\r\n" + body;

    TestDirectory dir;

    const auto out = dir.testFile( "out.bin" );

    {
        ScriptedPeer peer( answering( std::string( response ) ) );

        LogLines log;

        {
            const Logging::LineLoggerPusher pushLogger( log.logger() );

            run(
                args(
                    {
                        "httpclient", "request", "--host", "127.0.0.1", "--port", portText( peer.port() ),
                        "--path", "/binary", "--out", out.string()
                    }
                    )
                );
        }

        UTF_REQUIRE( peer.waitForRecords( 1U ) );
    }

    UTF_REQUIRE_EQUAL( readBinaryFile( out ), body );

    /*
     * Standard output: the same bytes and nothing else, since the command's own lines go to the line logger. The
     * command line is parsed and checked before the capture starts: at --log_level=success Boost.Test writes each
     * passing check to std::cout, which the capture would hold
     */

    {
        ScriptedPeer peer( answering( std::string( response ) ) );

        LogLines log;

        std::string written;

        {
            const Logging::LineLoggerPusher pushLogger( log.logger() );

            TestRootT< transport_t > root;

            auto commandLine = args(
                {
                    "httpclient", "request", "--host", "127.0.0.1", "--port", portText( peer.port() ),
                    "--path", "/binary"
                }
                );

            const auto command = root.parseCommandLine( commandLine );

            UTF_REQUIRE( command != nullptr );

            {
                CoutCapture capture;

                command -> execute();

                written = capture.str();
            }
        }

        UTF_REQUIRE( peer.waitForRecords( 1U ) );

        UTF_REQUIRE( log.has( "HTTP status 200 over HTTP/1.1, with no ALPN" ) );

        UTF_REQUIRE_EQUAL( written, body );
    }

    /*
     * A standard output which cannot be written fails the command, as a --out which cannot be written does, also where
     * the report alone goes there. The stream is put back before anything is checked, since Boost.Test writes to it too
     */

    for( const bool isForTheReport : { false, true } )
    {
        ScriptedPeer peer( answering( std::string( response ) ) );

        LogLines log;

        std::string failure;

        {
            const Logging::LineLoggerPusher pushLogger( log.logger() );

            TestRootT< transport_t > root;

            auto commandLine = args(
                {
                    "httpclient", "request", "--host", "127.0.0.1", "--port", portText( peer.port() ),
                    "--path", "/binary"
                }
                );

            if( isForTheReport )
            {
                commandLine.insert( commandLine.end(), { "--report", "--out", out.string() } );
            }

            const auto command = root.parseCommandLine( commandLine );

            UTF_REQUIRE( command != nullptr );

            {
                CoutFailure broken;

                try
                {
                    command -> execute();
                }
                catch( UserMessageException& e )
                {
                    failure = e.what();
                }
            }
        }

        UTF_REQUIRE( peer.waitForRecords( 1U ) );

        UTF_REQUIRE_EQUAL(
            failure,
            std::string( isForTheReport ? "The fidelity report" : "The body" ) +
                " could not be written to standard output"
            );
    }
}

/**
 * @brief CS-21: a root CA file which cannot be read, is a directory or holds no PEM certificate is the user's mistake,
 * said before anything is made and before it is registered - the port named is one nothing is connected to, so a run
 * which went past the check would fail on the connection instead
 */

UTF_AUTO_TEST_CASE( HttpClient_RootCaFileRefusalsTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::blhttpclient;
    using namespace utest::blhttpclienttcp;

    TestDirectory dir;

    const auto missing = dir.testFile( "missing.pem" );
    const auto text = dir.testFile( "text.pem" );

    encoding::writeTextFile( text, "This is not a certificate\n" );

    const auto runWith = [ & ]( SAA_in const fs::path& root ) -> void
    {
        run(
            args(
                {
                    "httpclient", "request", "--host", "127.0.0.1", "--port", "1", "--path", "/",
                    "--verify-root-ca", root.string()
                }
                )
            );
    };

    UTF_CHECK_THROW_MESSAGE(
        runWith( missing ),
        UserMessageException,
        "The root CA file \"" + missing.string() + "\" cannot be read: "
        );

    const auto cause = behindTheMessage(
        args(
            {
                "httpclient", "request", "--host", "127.0.0.1", "--port", "1", "--path", "/",
                "--verify-root-ca", missing.string()
            }
            )
        );

    UTF_REQUIRE( cause );
    UTF_CHECK_THROW( cpp::safeRethrowException( cause ), eh::system_error );

    UTF_CHECK_THROW_MESSAGE(
        runWith( dir.path() ),
        UserMessageException,
        "The root CA file \"" + dir.path().string() + "\" is a directory"
        );

    UTF_CHECK_THROW_MESSAGE(
        runWith( text ),
        UserMessageException,
        "The root CA file \"" + text.string() + "\" holds no PEM certificate"
        );
}

/**
 * @brief CS-21: a request which fails says where it went and why, in one line - on a port nothing is connected to,
 * the connection's refusal - and exits as before: the line is a user friendly HttpException's message, which
 * carries the failure's system error code for CmdLineAppBase to exit with, and chains the failure
 */

UTF_AUTO_TEST_CASE( HttpClient_FailureCauseTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::blhttpclient;
    using namespace utest::blhttpclienttcp;

    const auto refused = asio::error::make_error_code( asio::error::connection_refused );

    bool isThrown = false;

    try
    {
        run( args( { "httpclient", "request", "--host", "127.0.0.1", "--port", "1", "--path", "/" } ) );
    }
    catch( HttpException& e )
    {
        isThrown = true;

        UTF_REQUIRE( eh::isUserFriendly( e ) );

        UTF_REQUIRE_EQUAL( std::string( e.what() ), "The HTTP request to 127.0.0.1:1 failed: " + refused.message() );

        const auto* const systemCode = eh::get_error_info< eh::errinfo_system_code >( e );

        UTF_REQUIRE( systemCode );
        UTF_REQUIRE_EQUAL( *systemCode, refused.value() );

        const auto* const nested = eh::get_error_info< eh::errinfo_nested_exception_ptr >( e );

        UTF_REQUIRE( nested && *nested );
    }

    UTF_REQUIRE( isThrown );
}

/**
 * @brief CS-21: the rule which picks a failure's cause, over chains made here - the innermost exception of the chain,
 * by its error code's message where it carries one; an HttpException which chains nothing, by the code the connection
 * closed the request with, said as such; a system_error, by its code; and anything else, by its what( )
 */

UTF_AUTO_TEST_CASE( HttpClient_FailureCauseRuleTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::blhttpclienttcp;

    const auto refused = asio::error::make_error_code( asio::error::connection_refused );

    /*
     * A system error carries its code's message, which is what the line gives rather than its what( ), which says
     * where it was thrown
     */

    const auto systemError = SystemException::create( refused, BL_SYSTEM_ERROR_DEFAULT_MSG );

    UTF_REQUIRE_EQUAL( command_t::causeOf( systemError ), refused.message() );

    /*
     * The request task's HttpException chains the connection's failure under an error code of its own, and the
     * chain's innermost is the cause, at any depth
     */

    HttpException inner;

    inner << eh::errinfo_nested_exception_ptr( std::make_exception_ptr( systemError ) );

    HttpException outer;

    outer << eh::errinfo_error_code( eh::errc::make_error_code( eh::errc::connection_aborted ) );
    outer << eh::errinfo_nested_exception_ptr( std::make_exception_ptr( inner ) );

    UTF_REQUIRE_EQUAL( command_t::causeOf( outer ), refused.message() );

    /*
     * A GOAWAY is said by its code. What the server wrote into it can be sensitive (RFC 9113 6.8), and is not
     * in the line
     */

    Http2ProtocolException goAway;

    goAway << eh::errinfo_http2_debug_data( "the server's text" );

    HttpException ended;

    ended << eh::errinfo_nested_exception_ptr(
        std::make_exception_ptr( BL_EXCEPTION( goAway, "The server ended the connection" ) )
        );

    UTF_REQUIRE_EQUAL( command_t::causeOf( ended ), std::string( "The server ended the connection" ) );

    /*
     * An HttpException which chains nothing is said by the code the connection closed the request with, since its
     * what( ) says only that the request failed - and said as the request's end, since the connection task maps a
     * stream's end onto these codes, REFUSED_STREAM onto connection_refused among them
     */

    const auto protocolError = eh::errc::make_error_code( eh::errc::protocol_error );

    HttpException closed;

    closed << eh::errinfo_error_code( protocolError );

    UTF_REQUIRE_EQUAL(
        command_t::causeOf( closed ),
        "the connection closed the request (" + protocolError.message() + ")"
        );

    /*
     * A file system error carries no message of the library's, and is said by its code; anything else by what( )
     */

    const auto noFile = eh::errc::make_error_code( eh::errc::no_such_file_or_directory );

    UTF_REQUIRE_EQUAL( command_t::causeOf( eh::system_error( noFile, "file_size" ) ), noFile.message() );

    UTF_REQUIRE_EQUAL( command_t::causeOf( std::runtime_error( "plain" ) ), std::string( "plain" ) );
}
