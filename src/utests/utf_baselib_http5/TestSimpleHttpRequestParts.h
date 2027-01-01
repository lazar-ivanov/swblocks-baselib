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

#ifndef __UTEST_TESTSIMPLEHTTPREQUESTPARTS_H_
#define __UTEST_TESTSIMPLEHTTPREQUESTPARTS_H_

#include "SimpleHttpTestUtils.h"

#include <baselib/http/SimpleHttpSslTask.h>
#include <baselib/http/SimpleHttpTask.h>
#include <baselib/http/Globals.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/StringUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/LocaleTestUtils.h>
#include <utests/baselib/RawHttpResponder.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * WHAT THE OLD CLIENT PUTS INTO A REQUEST (CS-38 of
 * notes/plans/http2-full-review-implementation-plan.md, findings 19 and 7)
 */

namespace utest
{
    namespace simplehttp
    {
        /**
         * @brief How often the text is in the request, whatever the case of either
         */

        inline std::size_t countOf(
            SAA_in          const std::string&                                  request,
            SAA_in          const std::string&                                  text
            )
        {
            const auto where = bl::str::ascii::to_lower_copy( request );
            const auto what = bl::str::ascii::to_lower_copy( text );

            std::size_t count = 0U;

            for( auto pos = where.find( what ); std::string::npos != pos; pos = where.find( what, pos + 1U ) )
            {
                ++count;
            }

            return count;
        }

        /**
         * @brief Gives out what the request's Host says, for the ports on which no case can listen
         */

        template
        <
            typename BASE
        >
        class HostProbeT : public BASE
        {
            BL_DECLARE_OBJECT_IMPL( HostProbeT )

        protected:

            typedef BASE                                                        base_type;

            HostProbeT(
                SAA_in          std::string&&                                   host,
                SAA_in          const unsigned short                            port
                )
                :
                base_type(
                    BL_PARAM_FWD( host ),
                    port,
                    std::string( "/" ),
                    std::string( "GET" ),
                    std::string() /* content */,
                    bl::http::HeadersMap()
                    )
            {
            }

        public:

            std::string host() const
            {
                return base_type::hostHeaderValue();
            }
        };

        template
        <
            typename BASE
        >
        inline std::string hostOf(
            SAA_in          const std::string&                                  host,
            SAA_in          const unsigned short                                port
            )
        {
            typedef bl::om::ObjectImpl< HostProbeT< BASE > > probe_t;

            return probe_t::createInstance( bl::cpp::copy( host ), port ) -> host();
        }

    } // simplehttp

} // utest

/**
 * @brief No part of a request can hold what ends its line: the task fails with an ArgumentException which
 * names the part and does not echo it, and no connection is made
 */

UTF_AUTO_TEST_CASE( SimpleHttp_LineBreaksAreRefusedTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::simplehttp;

    enum class Part
    {
        Method,
        Path,
        Host,
        HeaderName,
        HeaderValue,
        UserAgent,
    };

    utest::RawHttpResponder responder( okResponse() );

    const auto createTask = [ &responder ](
        SAA_in          const Part                                              part,
        SAA_in          const std::string&                                      text
        )
        -> om::ObjPtr< SimpleHttpTaskImpl >
    {
        http::HeadersMap headers;

        headers.emplace( Part::HeaderName == part ? text : "X-Name", Part::HeaderValue == part ? text : "value" );

        auto task = SimpleHttpTaskImpl::createInstance(
            Part::Host == part ? cpp::copy( text ) : std::string( "127.0.0.1" ),
            responder.port(),
            Part::Path == part ? text : "/probe",
            Part::Method == part ? text : "GET",
            std::string() /* content */,
            std::move( headers )
            );

        task -> setTimeout( time::seconds( 60 ) );

        if( Part::UserAgent == part )
        {
            task -> userAgent( cpp::copy( text ) );
        }

        return task;
    };

    const auto chkRefused = [ &createTask ](
        SAA_in          const Part                                              part,
        SAA_in          const std::string&                                      text,
        SAA_in          const std::string&                                      message
        )
        -> void
    {
        const auto task = createTask( part, text );

        const auto exception = runToTheEnd( task );

        UTF_REQUIRE( exception );

        UTF_REQUIRE_THROW_MESSAGE(
            cpp::safeRethrowException( exception ),
            ArgumentException,
            "The HTTP request cannot be sent: " + message
            );

        UTF_REQUIRE( ! cpp::contains( eh::diagnostic_information( exception ), "MARK" ) );
        UTF_REQUIRE( task -> getRemoteEndpointId().empty() );
    };

    std::vector< std::string > breaks;

    breaks.push_back( "\r\n" );
    breaks.push_back( "\r" );
    breaks.push_back( "\n" );
    breaks.push_back( std::string( 1U, '\0' ) );
    breaks.push_back( "\x7F" );

    /*
     * And two which end no line, and are control characters all the same
     */

    breaks.push_back( "\x01" );
    breaks.push_back( "\x1F" );

    for( const auto& octets : breaks )
    {
        const auto text = "MARK" + octets + "Injected:1";

        chkRefused( Part::Method, text, "its method" );
        chkRefused( Part::Path, "/" + text, "its path" );
        chkRefused( Part::Host, text, "its host" );
        chkRefused( Part::HeaderName, text, "the name of a header" );
        chkRefused( Part::HeaderValue, text, "there is a control character in the value of its header X-Name" );
        chkRefused( Part::UserAgent, text, "its user agent" );
    }

    /*
     * What only some of the parts refuse: a method and a name are tokens, a host has no space, and a tab is
     * for values alone
     */

    chkRefused( Part::Method, std::string(), "its method" );
    chkRefused( Part::Method, "MARK /other", "its method" );
    chkRefused( Part::HeaderName, std::string(), "the name of a header" );
    chkRefused( Part::HeaderName, "MARK:1", "the name of a header" );
    chkRefused( Part::Host, "MARK other", "its host" );
    chkRefused( Part::Host, "MARK\tother", "its host" );
    chkRefused( Part::Path, "/MARK\tother", "its path" );

    /*
     * And what goes out as it was given. It is the first request which the responder has seen
     */

    UTF_REQUIRE( responder.lastRequest().empty() );

    http::HeadersMap headers;

    headers.emplace( "X-Name", " a\tvalue \xC3\xA9 " );

    const auto task = SimpleHttpTaskImpl::createInstance(
        std::string( "127.0.0.1" ),
        responder.port(),
        "/a path",
        "X-METHOD",
        std::string() /* content */,
        std::move( headers )
        );

    task -> setTimeout( time::seconds( 60 ) );
    task -> userAgent( "an\tagent" );

    UTF_REQUIRE( ! runToTheEnd( task ) );

    const auto request = responder.lastRequest();

    UTF_REQUIRE_EQUAL( 0U, request.find( "X-METHOD /a path HTTP/1.0\r\n" ) );
    UTF_REQUIRE_EQUAL( 1U, countOf( request, "\r\nX-Name: a\tvalue \xC3\xA9 \r\n" ) );
    UTF_REQUIRE_EQUAL( 1U, countOf( request, "\r\nUser-Agent: an\tagent\r\n" ) );
    UTF_REQUIRE_EQUAL( 0U, countOf( request, "Injected" ) );
}

/**
 * @brief The caller's Content-Length has to be the size of the content, and one goes out; a
 * Transfer-Encoding of theirs is refused
 */

UTF_AUTO_TEST_CASE( SimpleHttp_TheCallersFramingHasToAgreeTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::simplehttp;

    const auto run = [](
        SAA_in          const std::string&                                      content,
        SAA_in          http::HeadersMap&&                                      headers,
        SAA_out         std::string&                                            request
        )
        -> std::exception_ptr
    {
        utest::RawHttpResponder responder( okResponse() );

        const auto task = SimpleHttpTaskImpl::createInstance(
            std::string( "127.0.0.1" ),
            responder.port(),
            "/probe",
            "POST",
            content,
            BL_PARAM_FWD( headers )
            );

        task -> setTimeout( time::seconds( 60 ) );

        const auto exception = runToTheEnd( task );

        request = responder.lastRequest();

        return exception;
    };

    const auto chkSent = [ &run ](
        SAA_in          const std::string&                                      content,
        SAA_in          http::HeadersMap&&                                      headers,
        SAA_in          const std::string&                                      length
        )
        -> void
    {
        std::string request;

        UTF_REQUIRE( ! run( content, BL_PARAM_FWD( headers ), request ) );

        UTF_REQUIRE_EQUAL( 1U, countOf( request, "Content-Length" ) );
        UTF_REQUIRE_EQUAL( 1U, countOf( request, "\r\nContent-Length: " + length + "\r\n\r\n" ) );
    };

    const auto chkRefused = [ &run ](
        SAA_in          const std::string&                                      content,
        SAA_in          http::HeadersMap&&                                      headers,
        SAA_in          const std::string&                                      message
        )
        -> void
    {
        std::string request;

        const auto exception = run( content, BL_PARAM_FWD( headers ), request );

        UTF_REQUIRE( exception );
        UTF_REQUIRE_THROW_MESSAGE( cpp::safeRethrowException( exception ), ArgumentException, message );

        UTF_REQUIRE_EQUAL( request, std::string() );
    };

    const auto headersOf = [](
        SAA_in          const std::string&                                      name,
        SAA_in          const std::string&                                      value
        )
        -> http::HeadersMap
    {
        http::HeadersMap headers;

        headers.emplace( name, value );

        return headers;
    };

    const std::string content( "01234" );

    chkSent( content, http::HeadersMap(), "5" );

    for( const std::string name : { "Content-Length", "content-length" } )
    {
        chkSent( content, headersOf( name, "5" ), "5" );
        chkSent( std::string(), headersOf( name, "0" ), "0" );

        for( const std::string value : { "4", "6", "50", "abc", "+5", "-5", "5 ", "5,5", "" } )
        {
            chkRefused( content, headersOf( name, value ), "the Content-Length which is given" );
        }

        for( const std::string value : { "5", "abc", "+0", "" } )
        {
            chkRefused( std::string(), headersOf( name, value ), "the Content-Length which is given" );
        }
    }

    {
        auto headers = headersOf( "Content-Length", "5" );

        headers.emplace( "content-length", "5" );

        chkSent( content, std::move( headers ), "5" );
    }

    {
        auto headers = headersOf( "Content-Length", "5" );

        headers.emplace( "content-length", "4" );

        chkRefused( content, std::move( headers ), "the Content-Length which is given" );
    }

    chkRefused( content, headersOf( "Transfer-Encoding", "chunked" ), "a Transfer-Encoding is given" );
    chkRefused( content, headersOf( "transfer-encoding", "identity" ), "a Transfer-Encoding is given" );
    chkRefused( std::string(), headersOf( "TRANSFER-ENCODING", "" ), "a Transfer-Encoding is given" );
}

/**
 * @brief Host names the port unless it is the default one of the protocol, and has an IPv6 address in
 * brackets, without its zone
 */

UTF_AUTO_TEST_CASE( SimpleHttp_HostNamesThePortTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::simplehttp;

    {
        utest::RawHttpResponder responder( okResponse() );

        const auto task = SimpleHttpGetTaskImpl::createInstance(
            std::string( "127.0.0.1" ),
            responder.port(),
            "/probe"
            );

        task -> setTimeout( time::seconds( 60 ) );

        UTF_REQUIRE( ! runToTheEnd( task ) );

        UTF_REQUIRE_EQUAL(
            1U,
            countOf( responder.lastRequest(), "\r\nHost: 127.0.0.1:" + std::to_string( responder.port() ) + "\r\n" )
            );
    }

    UTF_REQUIRE_EQUAL( hostOf< SimpleHttpTaskT<> >( "example.com", 80U ), "example.com" );
    UTF_REQUIRE_EQUAL( hostOf< SimpleHttpTaskT<> >( "example.com", 443U ), "example.com:443" );
    UTF_REQUIRE_EQUAL( hostOf< SimpleHttpTaskT<> >( "example.com", 8443U ), "example.com:8443" );

    UTF_REQUIRE_EQUAL( hostOf< SimpleHttpSslTaskT<> >( "example.com", 80U ), "example.com:80" );
    UTF_REQUIRE_EQUAL( hostOf< SimpleHttpSslTaskT<> >( "example.com", 443U ), "example.com" );
    UTF_REQUIRE_EQUAL( hostOf< SimpleHttpSslTaskT<> >( "example.com", 8443U ), "example.com:8443" );

    UTF_REQUIRE_EQUAL( hostOf< SimpleHttpTaskT<> >( "::1", 80U ), "[::1]" );
    UTF_REQUIRE_EQUAL( hostOf< SimpleHttpTaskT<> >( "::1", 8443U ), "[::1]:8443" );
    UTF_REQUIRE_EQUAL( hostOf< SimpleHttpSslTaskT<> >( "fe80::1%eth0", 443U ), "[fe80::1]" );

    /*
     * No host, for which the resolver gives this machine
     */

    UTF_REQUIRE_EQUAL( hostOf< SimpleHttpTaskT<> >( "", 80U ), "" );
    UTF_REQUIRE_EQUAL( hostOf< SimpleHttpTaskT<> >( "", 8443U ), "" );
}

/**
 * @brief The numbers in a request are plain digits, also where the global locale groups them
 */

UTF_AUTO_TEST_CASE( SimpleHttp_NoLocaleReachesTheRequestTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::simplehttp;

    utest::RawHttpResponder responder( okResponse() );

    const auto port = std::to_string( responder.port() );

    std::exception_ptr exception;
    std::string endpointId;

    {
        const utest::ascii::GlobalLocaleGuard guard( utest::responserules::groupingLocale() );

        const auto task = SimpleHttpPostTaskImpl::createInstance(
            std::string( "127.0.0.1" ),
            responder.port(),
            "/probe",
            std::string( 1234U, 'x' )
            );

        task -> setTimeout( time::seconds( 60 ) );

        exception = runToTheEnd( task );
        endpointId = task -> getRemoteEndpointId();
    }

    UTF_REQUIRE( ! exception );
    UTF_REQUIRE_EQUAL( endpointId, "127.0.0.1:" + port );

    const auto request = responder.lastRequest();

    UTF_REQUIRE_EQUAL( 1U, countOf( request, "\r\nContent-Length: 1234\r\n" ) );
    UTF_REQUIRE_EQUAL( 1U, countOf( request, "\r\nHost: 127.0.0.1:" + port + "\r\n" ) );
}

#endif /* __UTEST_TESTSIMPLEHTTPREQUESTPARTS_H_ */
