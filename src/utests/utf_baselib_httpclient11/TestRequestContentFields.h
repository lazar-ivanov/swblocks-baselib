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

#ifndef __UTEST_TESTREQUESTCONTENTFIELDS_H_
#define __UTEST_TESTREQUESTCONTENTFIELDS_H_

#include <baselib/http/RequestFields.h>
#include <baselib/http/HeaderList.h>

#include <baselib/httpclient/Http1Codec.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/core/Uri.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/LocaleTestUtils.h>
#include <utests/baselib/Utf.h>

#include "TestRequestFields.h"

/************************************************************************
 * What a request says of its authority and of its content, by one rule for both protocols - findings 7, 10, 14, 18
 * and N1 of notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-30 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * The rules are pure. What a session makes of them is utf_baselib_httpclient14's subject, and the HTTP/2 driver's
 * side is in utf_baselib_h2client8
 */

/**
 * @brief The authority leaves out a port which is its scheme's own, and no other one
 */

UTF_AUTO_TEST_CASE( RequestFields_AuthorityLeavesOutADefaultPortTests )
{
    using namespace bl;

    const std::pair< std::string, std::string > rows[] =
    {
        { "https://h.example/",         "h.example"         },
        { "https://h.example:443/",     "h.example"         },
        { "http://h.example:80/",       "h.example"         },
        { "https://h.example:8443/",    "h.example:8443"    },
        { "https://h.example:80/",      "h.example:80"      },
        { "http://h.example:443/",      "h.example:443"     },
        { "https://[::1]:443/",         "[::1]"             },
        { "https://[::1]:8443/",        "[::1]:8443"        },
        { "https://u:p@h.example:443/", "h.example"         },
    };

    for( const auto& row : rows )
    {
        UTF_MESSAGE( "The URL is " + row.first );

        const auto url = net::Uri::parse( row.first );

        UTF_CHECK_EQUAL( http::RequestFields::requestAuthority( url ), row.second );
        UTF_CHECK_EQUAL( httpclient::Http1RequestSerializer::hostHeaderValue( url ), row.second );
    }
}

/**
 * @brief Content-Length and Expect follow the content which is really sent, also under a locale which groups digits
 */

UTF_AUTO_TEST_CASE( RequestFields_ContentLengthFollowsTheBodyTests )
{
    using namespace bl;

    typedef http::RequestContent                                                RequestContent;
    typedef std::vector< std::string >                                          values_t;

    struct Row
    {
        const char*                                                             name;
        std::string                                                             method;
        RequestContent                                                          content;
        std::size_t                                                             size;
        values_t                                                                given;
        values_t                                                                sent;
        bool                                                                    isExpectKept;
    };

    const Row rows[] =
    {
        { "a buffered body",          "POST",   RequestContent::Buffered, 12345U, { },          { "12345" }, true },
        { "a wrong length beside it", "POST",   RequestContent::Buffered, 12345U, { "5" },      { "12345" }, true },
        { "two lengths beside it",    "GET",    RequestContent::Buffered, 3U,     { "5", "6" }, { "3" },     true },
        { "an empty buffered body",   "GET",    RequestContent::Buffered, 0U,     { },          { "0" },     false },
        { "a streamed body",          "PUT",    RequestContent::Streamed, 0U,     { },          { },         true },
        { "its length by the caller", "PUT",    RequestContent::Streamed, 0U,     { "12345" },  { "12345" }, true },
        { "no body",                  "GET",    RequestContent::None,     0U,     { },          { },         false },
        { "no body, a length",        "GET",    RequestContent::None,     0U,     { "5" },      { },         false },
        { "no body, a zero",          "GET",    RequestContent::None,     0U,     { "0" },      { },         false },
        { "no body, a zero",          "DELETE", RequestContent::None,     0U,     { "0" },      { },         false },
        { "no body, a zero",          "POST",   RequestContent::None,     0U,     { "0" },      { "0" },     false },
        { "no body, a zero",          "PUT",    RequestContent::None,     0U,     { "0" },      { "0" },     false },
        { "no body, a zero",          "PATCH",  RequestContent::None,     0U,     { "0" },      { "0" },     false },
        { "no body, a length",        "POST",   RequestContent::None,     0U,     { "5" },      { },         false },
        { "no body",                  "POST",   RequestContent::None,     0U,     { },          { },         false },
    };

    const utest::ascii::GlobalLocaleGuard guard( utest::responserules::groupingLocale() );

    for( const auto& row : rows )
    {
        UTF_MESSAGE( row.method + " with " + row.name );

        http::HeaderList headers;

        headers.append( "Accept", "*/*" );

        for( const auto& value : row.given )
        {
            headers.append( "content-length", cpp::copy( value ) );
        }

        headers.append( "Expect", "100-continue" );

        http::RequestFields::setContentFields( row.method, row.content, row.size, headers );

        const auto sent = headers.getAll( "content-length" );

        UTF_CHECK_EQUAL_COLLECTIONS( sent.begin(), sent.end(), row.sent.begin(), row.sent.end() );
        UTF_CHECK_EQUAL( headers.has( "expect" ), row.isExpectKept );

        if( ! row.given.empty() && ! row.sent.empty() )
        {
            /*
             * In the place of the caller's first one
             */

            UTF_CHECK( http::HeaderList::equalsIgnoreCase( headers.at( 1U ).name(), "content-length" ) );
        }
    }

    http::HeaderList headers;

    headers.append( "Content-Length", "5" );
    headers.append( "Content-Length", "5" );

    UTF_CHECK_THROW_MESSAGE(
        http::RequestFields::setContentFields( "PUT", RequestContent::Streamed, 0U, headers ),
        ArgumentException,
        "A request with a streamed body carries more than one Content-Length field"
        );
}

/**
 * @brief CONNECT is refused, and no other method which looks like it
 */

UTF_AUTO_TEST_CASE( RequestFields_ConnectIsRefusedTests )
{
    using namespace bl;
    using namespace utest::requestfields;

    const auto message = refusalOf< NotSupportedException >(
        []() -> void
        {
            http::RequestFields::chkRequestMethod( "CONNECT" );
        }
        );

    UTF_CHECK( std::string::npos != message.find( "To go through a proxy, configure it on the session" ) );
    UTF_CHECK( ! namesAProtocol( message ) );

    for( const auto* const method : { "connect", "CONNECTS", "X-CONNECT" } )
    {
        UTF_CHECK_NO_THROW( http::RequestFields::chkRequestMethod( method ) );
    }
}

/**
 * @brief Without a Host of the caller's the driver's goes first, and with one it stays where the caller put it
 */

UTF_AUTO_TEST_CASE( Http1Driver_HostGoesFirstTests )
{
    using namespace bl;
    using namespace utest::requestfields;

    for( const auto hasHost : { false, true } )
    {
        const auto exchange = exchangeAlone(
            [ hasHost ]( SAA_in const os::port_t /* port */ ) -> httpclient::ClientRequest
            {
                auto request = makeRequestTo( "http://h.example:80/", "POST" );

                request.headers().append( "Accept", "*/*" );
                request.headers().append( "X-A", "1" );

                if( hasHost )
                {
                    request.headers().append( "Host", "h.example" );
                }

                request.headers().append( "X-A", "2" );

                return request;
            }
            );

        UTF_REQUIRE_EQUAL( exchange.records.size(), 1U );

        const auto fields = fieldsOf( exchange.records[ 0U ] );

        UTF_CHECK_EQUAL( namesOf( fields ), std::string( hasHost ? "Accept|X-A|Host|X-A|" : "Host|Accept|X-A|X-A|" ) );

        for( const auto& field : fields )
        {
            if( "Host" == field.first )
            {
                UTF_CHECK_EQUAL( field.second, std::string( "h.example" ) );
            }
        }
    }
}

#endif /* __UTEST_TESTREQUESTCONTENTFIELDS_H_ */
