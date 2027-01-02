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

#ifndef __UTEST_TESTHTTP2REQUESTFIELDS_H_
#define __UTEST_TESTHTTP2REQUESTFIELDS_H_

#include <baselib/http2/Http2ConnectionTask.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>

#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/LocaleTestUtils.h>
#include <utests/baselib/Utf.h>

/**
 * @brief CS-13 - the HTTP/2 driver keeps http::RequestFields, the rule the HTTP/1.1 driver keeps too
 * (notes/plans/issues/cs13-rider-host-refusal-design.md)
 *
 * THE Host REFUSALS are the ones H2Driver_HostFieldIsParsedAsAnAuthorityTests pins, made now by the
 * shared rule with the same reasons. What this adds is that no message names a protocol: the same
 * refusal is made on a connection of either protocol, so a message which said "HTTP/2" would be
 * wrong on the other half of them.
 *
 * THE METHOD IS A TOKEN (RFC 9110 9.1). Before CS-13 nothing on this path checked a method's octets
 * - the engine requires only that it is not empty, and HPACK encodes anything - so a method carrying
 * CR LF went out as :method, which RFC 9113 8.2.1 makes malformed and names as a smuggling risk
 * wherever the message is forwarded over HTTP/1.1. toSessionRequest( ) is what submit( ) calls on
 * the caller's thread, so a refusal here is the throw out of submit( ).
 *
 * RED AT cebdd6f, where every Host message began "An HTTP/2 request carries" and no method was
 * refused.
 *
 * It uses utest::h2boundary's helpers, which TestHttp2RequestBoundary.h defines and this module's
 * main includes first.
 */

UTF_AUTO_TEST_CASE( H2Driver_RequestFieldsAreRefusedAsOnEveryProtocolTests )
{
    using namespace bl;
    using namespace utest::h2boundary;

    struct RefusedHost
    {
        const char*     host;
        const char*     secondHost;
        const char*     reason;
    };

    static const RefusedHost refusedHosts[] =
    {
        { "attacker.example",       nullptr,            "names a different authority"   },
        { "example.com:garbage",    nullptr,            "is not a valid host"           },
        { "example.com",            "example.com",      "more than one Host field"      },
    };

    for( std::size_t i = 0U; i < sizeof( refusedHosts ) / sizeof( refusedHosts[ 0 ] ); ++i )
    {
        const auto& script = refusedHosts[ i ];

        UTF_MESSAGE( std::string( "Host: '" ) + script.host + "' - refused, " + script.reason );

        auto request = makeRequest( "https://example.com/p" );

        request.headers().append( "Host", script.host );

        if( script.secondHost )
        {
            request.headers().append( "Host", script.secondHost );
        }

        std::string message;

        try
        {
            ( void ) driver_t::toSessionRequest( request );
        }
        catch( ArgumentException& e )
        {
            message = e.what();
        }

        UTF_CHECK( std::string::npos != message.find( script.reason ) );
        UTF_CHECK( std::string::npos == message.find( "HTTP" ) );
    }

    struct RefusedMethod
    {
        const char*     description;
        std::string     method;
    };

    const RefusedMethod refusedMethods[] =
    {
        { "empty",                          std::string()                                   },
        { "a CR LF and a field after it",   std::string( "GET\r\nX-Injected: 1" )           },
        { "a NUL",                          std::string( "GET\0", 4U )                      },
        { "a space inside",                 std::string( "GE T" )                           },
        { "an octet above 0x7F",            std::string( "G\xC3\x89T" )                     },
    };

    for( std::size_t i = 0U; i < sizeof( refusedMethods ) / sizeof( refusedMethods[ 0 ] ); ++i )
    {
        const auto& script = refusedMethods[ i ];

        UTF_MESSAGE( std::string( "A method with " ) + script.description + " - refused" );

        UTF_CHECK_THROW_MESSAGE(
            ( void ) driver_t::toSessionRequest( makeRequest( "https://example.com/p", script.method ) ),
            ArgumentException,
            "is not allowed in a token"
            );
    }

    /*
     * CONNECT is a token, but as an ordinary request it is malformed (RFC 9113 8.5) - CS-30 of
     * notes/plans/http2-full-review-implementation-plan.md
     */

    UTF_CHECK_THROW_MESSAGE(
        ( void ) driver_t::toSessionRequest( makeRequest( "https://example.com/p", "CONNECT" ) ),
        NotSupportedException,
        "To go through a proxy, configure it on the session"
        );

    /*
     * CS-48 of notes/plans/http2-branch-review-implementation-plan.md: a URL which does not say where the request goes,
     * and a TRACE, which the server would send back with its content and its fields. Both are asked ahead of the Host,
     * as over HTTP/1.1. A TRACE with nothing of it goes out, and a block without octets is no content
     */

    for( const std::string url : { "http:/no-host", "/no-scheme", "//example.com/no-scheme" } )
    {
        UTF_MESSAGE( "The URL '" + url + "' - refused" );

        auto request = makeRequest( url );

        UTF_CHECK_THROW_MESSAGE(
            ( void ) driver_t::toSessionRequest( request ),
            ArgumentException,
            "has no scheme or no host"
            );

        request.headers().append( "Host", "attacker.example" );

        UTF_CHECK_THROW_MESSAGE(
            ( void ) driver_t::toSessionRequest( request ),
            ArgumentException,
            "has no scheme or no host"
            );
    }

    auto trace = makeRequest( "https://example.com/p", "TRACE" );

    UTF_CHECK_EQUAL( pseudoHeaderOf( emittedFields( trace ), ":method" ), std::string( "TRACE" ) );

    auto block = data::DataBlock::copy( "body", 4U );

    block -> setOffset1( 4U );

    trace.body( om::ObjPtrCopyable< data::DataBlock >( block ) );

    UTF_CHECK_NO_THROW( ( void ) driver_t::toSessionRequest( trace ) );

    block -> setOffset1( 3U );

    const auto chkTraceRefused = [ &trace ]( SAA_in const std::string& reason ) -> void
    {
        UTF_CHECK_THROW_MESSAGE( ( void ) driver_t::toSessionRequest( trace ), ArgumentException, reason );
    };

    chkTraceRefused( "A TRACE request cannot have content" );

    trace.bodySource(
        om::ObjPtrCopyable< httpclient::BodySource >(
            om::qi< httpclient::BodySource >( utest::h2driver::StubBodySource::createInstance() )
            )
        );

    chkTraceRefused( "A TRACE request cannot have content" );

    trace = makeRequest( "https://example.com/p", "TRACE" );

    trace.headers().append( "Host", "attacker.example" );
    trace.headers().append( "cookie", "login=1" );

    chkTraceRefused( "A TRACE request cannot have the field Cookie" );

    /*
     * Controls, green on both sides: a token which is not one of the common methods goes out as
     * :method exactly as written
     */

    static const char* acceptedMethods[] =
    {
        "M-SEARCH",
        "PROPFIND",
    };

    for( std::size_t i = 0U; i < sizeof( acceptedMethods ) / sizeof( acceptedMethods[ 0 ] ); ++i )
    {
        const std::string method( acceptedMethods[ i ] );

        UTF_MESSAGE( "The method '" + method + "' - accepted" );

        const auto fields = emittedFields( makeRequest( "https://example.com/p", method ) );

        UTF_CHECK_EQUAL( pseudoHeaderOf( fields, ":method" ), method );
    }
}

/**
 * @brief The fields on the content are those of http::RequestFields::setContentFields( ), as over HTTP/1.1, and no
 * locale of the program's reaches them - CS-30, for findings 7 and 10 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md
 *
 * A content-length of 12,345 makes the request malformed
 */

UTF_AUTO_TEST_CASE( H2Driver_LocaleDoesNotReachTheRequestTests )
{
    using namespace bl;
    using namespace utest::h2boundary;

    const utest::ascii::GlobalLocaleGuard guard( utest::responserules::groupingLocale() );

    auto request = makeRequest( "https://example.com:8443/p", "POST" );

    request.headers().append( "Content-Length", "5" );
    request.headers().append( "Expect", "100-continue" );

    /*
     * Without a body neither of the two goes out
     */

    UTF_CHECK_EQUAL( regularFieldsOf( emittedFields( request ) ), std::string() );

    const std::string body( 12345U, 'b' );

    request.body(
        om::ObjPtrCopyable< data::DataBlock >( data::DataBlock::copy( body.data(), body.size() ) )
        );

    const auto sent = driver_t::toSessionRequest( request );

    UTF_CHECK_EQUAL( sent.authority, std::string( "example.com:8443" ) );
    UTF_REQUIRE_EQUAL( sent.headers.size(), 2U );
    UTF_CHECK_EQUAL( sent.headers.at( 0U ).value(), std::string( "12345" ) );
    UTF_CHECK_EQUAL( sent.headers.at( 1U ).value(), std::string( "100-continue" ) );
}

#endif /* __UTEST_TESTHTTP2REQUESTFIELDS_H_ */
