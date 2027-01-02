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

#ifndef __UTEST_TESTREQUESTFIELDS_H_
#define __UTEST_TESTREQUESTFIELDS_H_

#include <baselib/http/RequestFields.h>
#include <baselib/http/HeaderList.h>

#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/core/Uri.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/Http1DriverStartupHook.h>
#include <utests/baselib/Http1DriverTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * CS-13 - ONE RULE FOR A REQUEST'S METHOD AND Host FIELD, WHATEVER THE PROTOCOL
 * (notes/plans/issues/cs13-rider-host-refusal-design.md)
 *
 * RFC 9112 3.2 has an HTTP/1.1 client send a Host identical to the target URI's authority, RFC 9113
 * 8.3.1 forbids an HTTP/2 client one which differs from :authority, and RFC 9110 9.1 makes a method
 * a token on every protocol. http::RequestFields holds the rule and both drivers call it at submit( ),
 * so the outcome no longer depends on which protocol a connection turns out to speak. Before CS-13
 * the HTTP/1.1 driver sent a Host naming another authority, and refused a method only at render,
 * where the refusal is answered retryable.
 *
 * THE RULE'S OWN CASES ARE PURE. The driver's take the cleartext hook driver this module already
 * pays for, with the hook disarmed, and what they assert is what reached the peer. The HTTP/2
 * driver's side is utf_baselib_h2client8's, read from the header block it emits.
 */

namespace utest
{
    namespace requestfields
    {
        inline auto makeRequestTo(
            SAA_in          const std::string&                                  url,
            SAA_in_opt      const std::string&                                  method = "GET"
            )
            -> bl::httpclient::ClientRequest
        {
            bl::httpclient::ClientRequest request;

            request.method( bl::cpp::copy( method ) );
            request.url( bl::net::Uri::parse( url ) );

            return request;
        }

        inline auto headersWith(
            SAA_in          const std::string&                                  name,
            SAA_in          const std::string&                                  value
            )
            -> bl::http::HeaderList
        {
            bl::http::HeaderList headers;

            headers.append( bl::cpp::copy( name ), bl::cpp::copy( value ) );

            return headers;
        }

        /**
         * @brief What a refusal of this type said, or empty when there was none - for the two
         * assertions a substring match cannot make: that no protocol is named, and that what was
         * refused is not echoed
         */

        template
        <
            typename EXCEPTION,
            typename CALLABLE
        >
        inline auto refusalOf( SAA_in const CALLABLE& callable ) -> std::string
        {
            try
            {
                callable();
            }
            catch( EXCEPTION& e )
            {
                return std::string( e.what() );
            }

            return std::string();
        }

        inline bool namesAProtocol( SAA_in const std::string& message )
        {
            return std::string::npos != message.find( "HTTP" );
        }

        /**
         * @brief The fields of a request a peer read, in wire order, as the peer saw them
         */

        inline auto fieldsOf( SAA_in const std::string& request )
            -> std::vector< std::pair< std::string, std::string > >
        {
            std::vector< std::pair< std::string, std::string > > fields;

            std::size_t begin = request.find( "\r\n" );

            while( std::string::npos != begin )
            {
                begin += 2U;

                const auto end = request.find( "\r\n", begin );

                if( std::string::npos == end || end == begin )
                {
                    break;
                }

                const auto line = request.substr( begin, end - begin );
                const auto colon = line.find( ':' );

                auto value = std::string::npos == colon ? std::string() : line.substr( colon + 1U );

                while( ! value.empty() && ' ' == value[ 0 ] )
                {
                    value.erase( 0U, 1U );
                }

                fields.push_back( std::make_pair( line.substr( 0U, colon ), value ) );

                begin = end;
            }

            return fields;
        }

        inline auto namesOf( SAA_in const std::vector< std::pair< std::string, std::string > >& fields )
            -> std::string
        {
            std::string names;

            for( std::size_t i = 0U; i < fields.size(); ++i )
            {
                names += fields[ i ].first;
                names += "|";
            }

            return names;
        }

        /**
         * @brief A peer which answers every request with an empty 200 until it has read the one
         * for 'lastTarget', and then holds the connection open until it is released
         *
         * Every request it reads is recorded whole and in order, so a case can say both what
         * reached the wire and that nothing else did. One the driver should have refused and sent
         * - which is the red - is answered like any other, so a red runs to its assertions rather
         * than out of a bound
         */

        inline auto servingUntil( SAA_in const std::string& lastTarget )
            -> utest::http1driver::ScriptedPeer::script_t
        {
            using utest::http1driver::ScriptedPeer;

            const auto lastLine = "GET " + lastTarget + " HTTP/1.1";

            return [ lastLine ](
                SAA_inout   ScriptedPeer&                                       self,
                SAA_inout   bl::asio::ip::tcp::socket&                          socket
                ) -> void
            {
                for( ;; )
                {
                    const auto request = ScriptedPeer::readRequest( socket );

                    if( request.empty() )
                    {
                        return;
                    }

                    self.record( bl::cpp::copy( request ) );

                    ScriptedPeer::send(
                        socket,
                        "HTTP/1.1 200 OK\r\n"
                        "Content-Length: 0\r\n"
                        "\r\n"
                        );

                    if( lastLine == ScriptedPeer::requestLineOf( request ) )
                    {
                        self.waitForRelease();

                        return;
                    }
                }
            };
        }

        /**
         * @brief A peer which answers the one request it reads with an empty 200, and then holds the
         * connection open until it is released
         */

        inline auto servingOne() -> utest::http1driver::ScriptedPeer::script_t
        {
            using utest::http1driver::ScriptedPeer;

            return [](
                SAA_inout   ScriptedPeer&                                       self,
                SAA_inout   bl::asio::ip::tcp::socket&                          socket
                ) -> void
            {
                self.record( ScriptedPeer::readRequest( socket ) );

                ScriptedPeer::send(
                    socket,
                    "HTTP/1.1 200 OK\r\n"
                    "Content-Length: 0\r\n"
                    "\r\n"
                    );

                self.waitForRelease();
            };
        }

        /**
         * @brief What one submission came to: the refusal it met, if any, and what its sink heard
         */

        struct Submission
        {
            std::string                                                         argument;
            std::string                                                         notSupported;
            std::string                                                         other;
            bool                                                                isAccepted;
            std::vector< std::string >                                          events;

            Submission()
                :
                isAccepted( false )
            {
            }
        };

        /**
         * @brief Submits one request and records what came of it - a refusal, or a stream
         *
         * A request the driver takes has its stream waited out; for one which ought to have been
         * refused, that is the red, and the case still reaches its assertions
         */

        inline auto submitAndRecord(
            SAA_in          const bl::om::ObjPtr< bl::httpclient::ClientConnection >& driver,
            SAA_in          const bl::httpclient::ClientRequest&                request
            )
            -> Submission
        {
            using namespace bl;
            using namespace utest::http1driver;

            Submission result;

            const auto sink = RecordingSinkImpl::createInstance();

            try
            {
                const auto handle = driver -> submit(
                    request,
                    om::qi< httpclient::ClientStreamEventSink >( sink )
                    );

                result.isAccepted = httpclient::ClientConnection::INVALID_STREAM_HANDLE != handle;

                if( result.isAccepted )
                {
                    ( void ) sink -> waitForClosed();
                }
            }
            catch( ArgumentException& e )
            {
                result.argument = e.what();
            }
            catch( NotSupportedException& e )
            {
                result.notSupported = e.what();
            }
            catch( std::exception& e )
            {
                result.other = e.what();
            }

            result.events = sink -> events();

            return result;
        }

        /**
         * @brief What came of one request on a connection of its own, and what the peer read there
         */

        struct Exchange
        {
            Submission                                                          submission;
            std::vector< std::string >                                          records;
        };

        /**
         * @brief Sends the request 'requestFor' makes for the peer's port on a connection of its own,
         * to a peer which answers it with an empty 200
         *
         * OF ITS OWN, because an HTTP/1.1 connection which has answered one request does not always
         * take another: the driver gives it up when the response is complete before it has learned
         * that its own write of the request is, and a peer on loopback is quick enough to bring that
         * about now and then (Http1ConnectionTask.h's finishStream( );
         * notes/plans/issues/h01-reuse-verdict-design.md, section 11)
         */

        template
        <
            typename CALLABLE
        >
        inline auto exchangeAlone( SAA_in const CALLABLE& requestFor ) -> Exchange
        {
            using namespace bl;
            using namespace bl::tasks;
            using namespace utest::http1driver;

            http1startup::resetHook( false /* isArmed */ );

            ScriptedPeer peer( servingOne() );

            const auto port = peer.port();

            Exchange result;

            scheduleAndExecuteInParallel(
                [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepAll );

                    const auto driver = http1startup::establishPlainHookDriver( eq, port );
                    const auto driverTask = om::qi< Task >( driver );

                    eq -> push_back( driverTask );

                    result.submission = submitAndRecord( driver, requestFor( port ) );

                    peer.release();

                    eq -> wait( driverTask );

                    chkTaskSucceeded( driverTask );
                }
                );

            UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

            result.records = peer.records();

            return result;
        }

    } // requestfields

} // utest

/**
 * @brief The Host rule, pure: at most one Host field, and it names the URL's authority
 *
 * The spellings are utf_baselib_h2client8's, which pinned the rule on the HTTP/2 driver before
 * CS-13 moved it here, so the rule both drivers now keep is shown to be the one that was pinned.
 * Each refusal is asserted with its own reason, and with a message which names no protocol and does
 * not echo the field - a Host can carry a userinfo, and the userinfo its credentials
 */

UTF_AUTO_TEST_CASE( RequestFields_HostMustNameTheUrlsAuthorityTests )
{
    using namespace bl;
    using namespace utest::requestfields;

    struct Refused
    {
        const char*     url;
        const char*     host;
        const char*     reason;
    };

    static const Refused refused[] =
    {
        /*
         * A Host which leaves its port out names the scheme's port, never the URL's
         */

        { "https://example.com:8443/p",     "example.com",              "names a different authority"   },
        { "https://[::1]:8443/p",           "[::1]",                    "names a different authority"   },
        { "http://example.com:8080/p",      "example.com",              "names a different authority"   },

        /*
         * Another host altogether
         */

        { "https://example.com/p",          "attacker.example",         "names a different authority"   },

        /*
         * Ports: not digits, zero, above 65535, and 2^32 + 443, which a 32-bit accumulator wraps
         * to 443. Zero is grammatically a port (RFC 3986 3.2.3), so it disagrees rather than being
         * malformed
         */

        { "https://example.com/p",          "example.com:garbage",      "is not a valid host"           },
        { "https://example.com/p",          "example.com:0",            "names a different authority"   },
        { "https://example.com/p",          "example.com:99999",        "is not a valid host"           },
        { "https://example.com/p",          "example.com:4294967739",   "is not a valid host"           },

        /*
         * Anything beyond a host and an optional port
         */

        { "https://example.com/p",          "user@example.com",         "is not a valid host"           },
        { "https://example.com/p",          "example.com/p",            "is not a valid host"           },
        { "https://example.com/p",          "example.com?q",            "is not a valid host"           },
        { "https://example.com/p",          "example.com#f",            "is not a valid host"           },
    };

    for( std::size_t i = 0U; i < sizeof( refused ) / sizeof( refused[ 0 ] ); ++i )
    {
        const auto& script = refused[ i ];

        UTF_MESSAGE(
            std::string( "Host: '" ) + script.host + "' against " + script.url +
            " - refused, " + script.reason
            );

        const auto url = net::Uri::parse( script.url );
        const auto headers = headersWith( "Host", script.host );

        UTF_CHECK_THROW_MESSAGE(
            http::RequestFields::chkRequestHost( url, headers ),
            ArgumentException,
            script.reason
            );

        const auto message = refusalOf< ArgumentException >(
            [ & ]() -> void
            {
                http::RequestFields::chkRequestHost( url, headers );
            }
            );

        UTF_CHECK( ! namesAProtocol( message ) );
    }

    /*
     * More than one Host field, whatever they say and however each name is spelled: RFC 9112 3.2
     * has a server answer 400 to it, so no caller can mean it
     */

    {
        const auto url = net::Uri::parse( "https://example.com/p" );

        http::HeaderList agreeing;

        agreeing.append( "Host", "example.com" );
        agreeing.append( "HOST", "example.com" );

        UTF_CHECK_THROW_MESSAGE(
            http::RequestFields::chkRequestHost( url, agreeing ),
            ArgumentException,
            "more than one Host field"
            );

        http::HeaderList disagreeing;

        disagreeing.append( "Host", "example.com" );
        disagreeing.append( "host", "attacker.example" );

        UTF_CHECK_THROW_MESSAGE(
            http::RequestFields::chkRequestHost( url, disagreeing ),
            ArgumentException,
            "more than one Host field"
            );

        const auto message = refusalOf< ArgumentException >(
            [ & ]() -> void
            {
                http::RequestFields::chkRequestHost( url, disagreeing );
            }
            );

        UTF_CHECK( ! namesAProtocol( message ) );
        UTF_CHECK( std::string::npos == message.find( "attacker" ) );
    }

    /*
     * A userinfo is refused without being repeated
     */

    {
        const auto url = net::Uri::parse( "https://example.com/p" );
        const auto headers = headersWith( "Host", "user:s3cr3t@example.com" );

        const auto message = refusalOf< ArgumentException >(
            [ & ]() -> void
            {
                http::RequestFields::chkRequestHost( url, headers );
            }
            );

        UTF_CHECK( std::string::npos != message.find( "is not a valid host" ) );
        UTF_CHECK( std::string::npos == message.find( "s3cr3t" ) );
    }

    /*
     * Accepted: each is the same authority as its URL. An empty port is no port (RFC 3986 6.2.3),
     * an IPv6 literal compares without its brackets on both sides, and a request with no Host
     * field at all is the ordinary one
     */

    struct Accepted
    {
        const char*     url;
        const char*     host;
    };

    static const Accepted accepted[] =
    {
        { "https://example.com/p",          "EXAMPLE.com:443"           },
        { "https://example.com/p",          "example.com:"              },
        { "https://example.com:443/p",      "example.com"               },
        { "http://example.com/p",           "example.com:80"            },
        { "http://example.com:8080/p",      "Example.COM:8080"          },
        { "https://[::1]:8443/p",           "[::1]:8443"                },
        { "https://[::1]/p",                "[::1]:443"                 },
    };

    for( std::size_t i = 0U; i < sizeof( accepted ) / sizeof( accepted[ 0 ] ); ++i )
    {
        const auto& script = accepted[ i ];

        UTF_MESSAGE( std::string( "Host: '" ) + script.host + "' against " + script.url + " - accepted" );

        UTF_CHECK_NO_THROW(
            http::RequestFields::chkRequestHost(
                net::Uri::parse( script.url ),
                headersWith( "Host", script.host )
                )
            );
    }

    UTF_CHECK_NO_THROW(
        http::RequestFields::chkRequestHost( net::Uri::parse( "https://example.com/p" ), http::HeaderList() )
        );
}

/**
 * @brief The method rule, pure: a method is a token (RFC 9110 9.1), checked as a field name is
 *
 * Over HTTP/2 nothing else checks a method's octets - the engine requires only that it is not empty
 * and HPACK encodes anything - and RFC 9113 8.2.1 makes a field value with CR, LF or NUL malformed.
 * The refusal does not echo the method, which is the caller's input
 */

UTF_AUTO_TEST_CASE( RequestFields_MethodMustBeATokenTests )
{
    using namespace bl;
    using namespace utest::requestfields;

    struct Refused
    {
        const char*     description;
        std::string     method;
    };

    const Refused refused[] =
    {
        { "empty",                          std::string()                                   },
        { "a CR LF and a field after it",   std::string( "GET\r\nX-Injected: 1" )           },
        { "a NUL",                          std::string( "GET\0", 4U )                      },
        { "a space inside",                 std::string( "GE T" )                           },
        { "a trailing space",               std::string( "GET " )                           },
        { "a horizontal tab",               std::string( "GET\t" )                          },
        { "a colon",                        std::string( "GET:" )                           },
        { "a delimiter",                    std::string( "(GET)" )                          },
        { "an octet above 0x7F",            std::string( "G\xC3\x89T" )                     },
    };

    for( std::size_t i = 0U; i < sizeof( refused ) / sizeof( refused[ 0 ] ); ++i )
    {
        const auto& script = refused[ i ];

        UTF_MESSAGE( std::string( "A method with " ) + script.description + " - refused" );

        UTF_CHECK_THROW_MESSAGE(
            http::RequestFields::chkRequestMethod( script.method ),
            ArgumentException,
            "is empty or carries a character which is not allowed in a token"
            );
    }

    {
        const auto message = refusalOf< ArgumentException >(
            []() -> void
            {
                http::RequestFields::chkRequestMethod( "GET\r\nX-Injected: 1" );
            }
            );

        UTF_CHECK( ! message.empty() );
        UTF_CHECK( ! namesAProtocol( message ) );
        UTF_CHECK( std::string::npos == message.find( "X-Injected" ) );
    }

    static const char* accepted[] =
    {
        "GET",
        "POST",
        "M-SEARCH",
        "PROPFIND",
        "!#$%&'*+-.^_`|~09azAZ",
    };

    for( std::size_t i = 0U; i < sizeof( accepted ) / sizeof( accepted[ 0 ] ); ++i )
    {
        UTF_MESSAGE( std::string( "The method '" ) + accepted[ i ] + "' - accepted" );

        UTF_CHECK_NO_THROW( http::RequestFields::chkRequestMethod( accepted[ i ] ) );
    }
}

/**
 * @brief The HTTP/1.1 driver refuses a request at fault at submit( ), and writes nothing
 *
 * Each refusal is a THROW out of submit( ), made before the driver accepts anything, which the
 * request task reads as the request's fault: not retried, and the connection kept. The sink hears
 * nothing, the peer reads nothing, and the one request after them is served on the same connection
 * - so the peer's single record is both "nothing was written" and "the connection is still good".
 *
 * A Host is refused even on a streamed upload, which the driver would otherwise refuse with an
 * invalid handle: the rule comes first, so a request whose Host is wrong is the request's fault
 * whatever else is true of it. A caller's Transfer-Encoding is this driver's own refusal - HTTP/2
 * frames its own data and drops the field - and moved here from the render with the rest.
 *
 * RED AT cebdd6f, which sent the two Host fields, the userinfo and the other authority, refused the
 * methods and the Transfer-Encoding at render as a retryable stream failure, and answered the
 * streamed upload with an invalid handle: no submit( ) threw, and the peer read three requests
 * before the last one.
 */

UTF_AUTO_TEST_CASE( Http1Driver_SubmitRefusesARequestAtFaultTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::http1driver;
    using namespace utest::http1startup;
    using namespace utest::requestfields;

    resetHook( false /* isArmed */ );

    ScriptedPeer peer( servingUntil( "/after" ) );

    const auto port = peer.port();

    const auto authority = "127.0.0.1:" + utils::lexical_cast< std::string >( port );
    const auto origin = "http://" + authority;

    struct Script
    {
        std::string                                                             description;
        httpclient::ClientRequest                                               request;
        bool                                                                    isArgument;
        std::string                                                             reason;
        std::string                                                             unechoed;
    };

    std::vector< Script > scripts;

    {
        Script script;

        script.description = "two Host fields";
        script.request = makeRequestTo( origin + "/two-hosts" );
        script.request.headers().append( "Host", cpp::copy( authority ) );
        script.request.headers().append( "Host", cpp::copy( authority ) );
        script.isArgument = true;
        script.reason = "more than one Host field";

        scripts.push_back( std::move( script ) );
    }

    {
        Script script;

        script.description = "a Host with a userinfo";
        script.request = makeRequestTo( origin + "/userinfo" );
        script.request.headers().append( "Host", "user:s3cr3t@" + authority );
        script.isArgument = true;
        script.reason = "is not a valid host";
        script.unechoed = "s3cr3t";

        scripts.push_back( std::move( script ) );
    }

    {
        Script script;

        script.description = "a Host naming another authority";
        script.request = makeRequestTo( origin + "/elsewhere" );
        script.request.headers().append( "Host", "attacker.example" );
        script.isArgument = true;
        script.reason = "names a different authority";
        script.unechoed = "attacker";

        scripts.push_back( std::move( script ) );
    }

    {
        Script script;

        script.description = "a Host naming another authority, on a streamed upload";
        script.request = makeRequestTo( origin + "/streamed", "POST" );
        script.request.headers().append( "Host", "attacker.example" );
        script.request.bodySource(
            om::ObjPtrCopyable< httpclient::BodySource >(
                om::qi< httpclient::BodySource >( RefusingBodySourceImpl::createInstance() )
                )
            );
        script.isArgument = true;
        script.reason = "names a different authority";

        scripts.push_back( std::move( script ) );
    }

    {
        Script script;

        script.description = "a method carrying CR LF";
        script.request = makeRequestTo( origin + "/crlf", "GET\r\nX-Injected: 1" );
        script.isArgument = true;
        script.reason = "is not allowed in a token";
        script.unechoed = "X-Injected";

        scripts.push_back( std::move( script ) );
    }

    {
        Script script;

        script.description = "an empty method";
        script.request = makeRequestTo( origin + "/empty", std::string() );
        script.isArgument = true;
        script.reason = "is not allowed in a token";

        scripts.push_back( std::move( script ) );
    }

    {
        Script script;

        script.description = "the method CONNECT";
        script.request = makeRequestTo( origin + "/connect", "CONNECT" );
        script.isArgument = false;
        script.reason = "To go through a proxy, configure it on the session";

        scripts.push_back( std::move( script ) );
    }

    {
        Script script;

        script.description = "a caller's Transfer-Encoding";
        script.request = makeRequestTo( origin + "/chunked", "POST" );
        script.request.headers().append( "Transfer-Encoding", "chunked" );
        script.isArgument = false;
        script.reason = "does not implement a request-side transfer coding";

        scripts.push_back( std::move( script ) );
    }

    /*
     * CS-48 of notes/plans/http2-branch-review-implementation-plan.md: a URL which does not say where the request goes,
     * and a TRACE, which the server would send back with its content and its fields. Both are asked ahead of the Host,
     * as over HTTP/2
     */

    for( const auto& url :
        { std::string( "http:/no-host" ), std::string( "/no-scheme" ), "//" + authority + "/no-scheme" } )
    {
        Script script;

        script.description = "the URL '" + url + "'";
        script.request = makeRequestTo( url );
        script.isArgument = true;
        script.reason = "has no scheme or no host";
        script.unechoed = "no-";

        scripts.push_back( std::move( script ) );
    }

    {
        Script script;

        script.description = "a URL without a scheme, and a Host naming another authority";
        script.request = makeRequestTo( "//" + authority + "/no-scheme" );
        script.request.headers().append( "Host", "attacker.example" );
        script.isArgument = true;
        script.reason = "has no scheme or no host";

        scripts.push_back( std::move( script ) );
    }

    {
        Script script;

        script.description = "a TRACE with a body";
        script.request = makeRequestTo( origin + "/trace", "TRACE" );
        script.request.body( om::ObjPtrCopyable< data::DataBlock >( data::DataBlock::copy( "body", 4U ) ) );
        script.isArgument = true;
        script.reason = "A TRACE request cannot have content";

        scripts.push_back( std::move( script ) );
    }

    {
        Script script;

        script.description = "a TRACE with a streamed body";
        script.request = makeRequestTo( origin + "/trace-streamed", "TRACE" );
        script.request.bodySource(
            om::ObjPtrCopyable< httpclient::BodySource >(
                om::qi< httpclient::BodySource >( RefusingBodySourceImpl::createInstance() )
                )
            );
        script.isArgument = true;
        script.reason = "A TRACE request cannot have content";

        scripts.push_back( std::move( script ) );
    }

    {
        Script script;

        script.description = "a TRACE with a cookie, and a Host naming another authority";
        script.request = makeRequestTo( origin + "/trace-cookie", "TRACE" );
        script.request.headers().append( "Host", "attacker.example" );
        script.request.headers().append( "cookie", "login=s3cr3t" );
        script.isArgument = true;
        script.reason = "A TRACE request cannot have the field Cookie";
        script.unechoed = "s3cr3t";

        scripts.push_back( std::move( script ) );
    }

    std::vector< Submission > submissions;

    httpclient::ConnectionState stateAfterRefusals = httpclient::ConnectionState::Closed;

    Submission after;

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            const auto driver = establishPlainHookDriver( eq, port );
            const auto driverTask = om::qi< Task >( driver );

            eq -> push_back( driverTask );

            for( std::size_t i = 0U; i < scripts.size(); ++i )
            {
                submissions.push_back( submitAndRecord( driver, scripts[ i ].request ) );
            }

            stateAfterRefusals = driver -> state();

            after = submitAndRecord( driver, makeRequest( port, "/after" ) );

            peer.release();

            eq -> wait( driverTask );

            chkTaskSucceeded( driverTask );
        }
        );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

    UTF_REQUIRE_EQUAL( submissions.size(), scripts.size() );

    for( std::size_t i = 0U; i < scripts.size(); ++i )
    {
        const auto& script = scripts[ i ];
        const auto& submission = submissions[ i ];

        UTF_MESSAGE( "Refused at submit( ): " + script.description );

        const auto& refusal = script.isArgument ? submission.argument : submission.notSupported;

        UTF_CHECK( std::string::npos != refusal.find( script.reason ) );
        UTF_CHECK_EQUAL( submission.other, std::string() );
        UTF_CHECK( ! submission.isAccepted );
        UTF_CHECK_EQUAL( joinEvents( submission.events ), std::string() );

        if( ! script.unechoed.empty() )
        {
            UTF_CHECK( std::string::npos == refusal.find( script.unechoed ) );
        }
    }

    UTF_CHECK_EQUAL( stateAfterRefusals, httpclient::ConnectionState::Ready );

    UTF_CHECK( after.isAccepted );
    UTF_CHECK_EQUAL( joinEvents( after.events ), std::string( "headers:200:final|closed:ok" ) );

    const auto records = peer.records();

    UTF_REQUIRE_EQUAL( records.size(), 1U );
    UTF_REQUIRE_EQUAL( ScriptedPeer::requestLineOf( records[ 0 ] ), std::string( "GET /after HTTP/1.1" ) );
}

/**
 * @brief A Host which agrees goes out as the URL's authority, in the caller's place and under the
 * caller's name (CS-13, its Q3)
 *
 * RFC 9112 3.2 asks for a Host IDENTICAL to the target URI's authority, and agreeing is not being
 * identical: another case, or the default port spelled out, which the authority leaves off. HTTP/2 drops the field and
 * sends the URL's authority as :authority; this driver now sends the same authority as Host. The
 * caller's position and spelling of the name are kept, since a profile's fingerprint is made of
 * the order, and the last request - with no Host at all - is the control: the authority goes ahead of
 * the caller's fields (CS-30 of notes/plans/http2-full-review-implementation-plan.md). Each request goes
 * out on a connection of its own (exchangeAlone( )).
 *
 * RED AT cebdd6f, which sent each agreeing Host as the caller wrote it.
 */

UTF_AUTO_TEST_CASE( Http1Driver_AnAgreeingHostGoesOutAsTheUrlsAuthorityTests )
{
    using namespace bl;
    using namespace utest::http1driver;
    using namespace utest::requestfields;

    struct Script
    {
        const char*     url;
        const char*     name;
        const char*     host;
        const char*     names;
        const char*     sent;
    };

    static const Script scripts[] =
    {
        { "http://example.com/case",        "HOST",     "Example.COM:80",   "Accept|HOST|X-After|",     "example.com"       },
        { "http://example.com:80/spelled",  "host",     "example.com",      "Accept|host|X-After|",     "example.com"       },
        { "http://example.com/empty-port",  "Host",     "example.com:",     "Accept|Host|X-After|",     "example.com"       },
        { "http://[::1]/literal",           "Host",     "[::1]:80",         "Accept|Host|X-After|",     "[::1]"             },
        { "http://example.com:8080/none",   nullptr,    nullptr,            "Host|Accept|X-After|",     "example.com:8080"  },
    };

    for( std::size_t i = 0U; i < sizeof( scripts ) / sizeof( scripts[ 0 ] ); ++i )
    {
        const auto& script = scripts[ i ];

        const auto exchange = exchangeAlone(
            [ &script ]( SAA_in const os::port_t /* port */ ) -> httpclient::ClientRequest
            {
                auto request = makeRequestTo( script.url );

                request.headers().append( "Accept", "*/*" );

                if( script.name )
                {
                    request.headers().append( script.name, script.host );
                }

                request.headers().append( "X-After", "1" );

                return request;
            }
            );

        UTF_MESSAGE(
            std::string( "Host: '" ) + ( script.host ? script.host : "<none>" ) + "' against " +
            script.url + " - sent as '" + script.sent + "'"
            );

        UTF_CHECK( exchange.submission.isAccepted );
        UTF_CHECK_EQUAL( joinEvents( exchange.submission.events ), std::string( "headers:200:final|closed:ok" ) );

        UTF_REQUIRE_EQUAL( exchange.records.size(), 1U );

        const auto fields = fieldsOf( exchange.records[ 0 ] );

        UTF_CHECK_EQUAL( namesOf( fields ), std::string( script.names ) );

        std::size_t hosts = 0U;

        for( std::size_t j = 0U; j < fields.size(); ++j )
        {
            if( http::HeaderList::equalsIgnoreCase( fields[ j ].first, "host" ) )
            {
                ++hosts;

                UTF_CHECK_EQUAL( fields[ j ].second, std::string( script.sent ) );
            }
        }

        UTF_CHECK_EQUAL( hosts, 1U );
    }
}

#endif /* __UTEST_TESTREQUESTFIELDS_H_ */
