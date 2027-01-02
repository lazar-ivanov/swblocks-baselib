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

#ifndef __UTEST_TESTREQUESTURLRULES_H_
#define __UTEST_TESTREQUESTURLRULES_H_

#include <baselib/http/HeaderList.h>
#include <baselib/http/RequestFields.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/StringUtils.h>
#include <baselib/core/Uri.h>
#include <baselib/core/BaseIncludes.h>

#include <string>

#include <utests/baselib/Utf.h>

/************************************************************************
 * Two rules which a request is held to on every protocol, by themselves - points 2 and 27 of
 * notes/plans/issues/http2-branch-review-2026-12-31-record.md, CS-48 of
 * notes/plans/http2-branch-review-implementation-plan.md
 *
 * That both drivers keep them, and write nothing, is the subject of utf_baselib_httpclient11 and utf_baselib_h2client16
 */

namespace utest
{
    namespace requesturlrules
    {
        /**
         * @brief What the rule says of the request, or an empty text where it lets it pass
         */

        template
        <
            typename CALLABLE
        >
        inline auto refusalOf( SAA_in const CALLABLE& rule ) -> std::string
        {
            try
            {
                rule();
            }
            catch( bl::ArgumentException& e )
            {
                return e.what();
            }

            return std::string();
        }

    } // requesturlrules

} // utest

/**
 * @brief A request whose URL has no scheme or no host is refused, and the refusal does not echo it
 */

UTF_AUTO_TEST_CASE( RequestFields_TheUrlNeedsASchemeAndAHostTests )
{
    using namespace bl;
    using namespace utest::requesturlrules;

    const auto refusal = []( SAA_in const std::string& url ) -> std::string
    {
        return refusalOf(
            [ &url ]() -> void
            {
                http::RequestFields::chkRequestUrl( net::Uri::parse( url ) );
            }
            );
    };

    for( const std::string url : { "/p", "//example.com/p", "http:/p", "http:///p", "http:p", "" } )
    {
        UTF_MESSAGE( "The URL '" + url + "' - refused" );

        UTF_CHECK_EQUAL( refusal( url ), "The URL of a request has no scheme or no host" );
    }

    for( const std::string url : { "http://h/p", "http://h", "https://[::1]:8443/" } )
    {
        UTF_MESSAGE( "The URL '" + url + "' - accepted" );

        UTF_CHECK_EQUAL( refusal( url ), std::string() );
    }
}

/**
 * @brief A server sends a TRACE back as it came, so it has no content and no credentials (RFC 9110 9.3.8)
 */

UTF_AUTO_TEST_CASE( RequestFields_ATraceCarriesNothingSensitiveTests )
{
    using namespace bl;
    using namespace utest::requesturlrules;

    const auto refusal = [](
        SAA_in          const std::string&                                      method,
        SAA_in          const std::string&                                      name,
        SAA_in          const bool                                              hasContent
        )
        -> std::string
    {
        http::HeaderList headers;

        headers.append( "x-own", "1" );

        if( ! name.empty() )
        {
            headers.append( cpp::copy( name ), "THE-SECRET" );
        }

        return refusalOf(
            [ & ]() -> void
            {
                http::RequestFields::chkTraceRequest( method, headers, hasContent );
            }
            );
    };

    UTF_CHECK_EQUAL( refusal( "TRACE", "", false /* hasContent */ ), std::string() );
    UTF_CHECK_EQUAL( refusal( "TRACE", "cookie2", false /* hasContent */ ), std::string() );
    UTF_CHECK_EQUAL( refusal( "TRACE", "", true /* hasContent */ ), "A TRACE request cannot have content" );

    for( const std::string name :
        { "Authorization", "authorization", "Cookie", "COOKIE", "Proxy-Authorization", "proxy-authorization" } )
    {
        const auto message = refusal( "TRACE", name, false /* hasContent */ );

        UTF_CHECK_EQUAL(
            str::ascii::to_lower_copy( message ).find(
                "a trace request cannot have the field " + str::ascii::to_lower_copy( name ) + ","
                ),
            0U
            );

        UTF_CHECK( std::string::npos == message.find( "THE-SECRET" ) );

        /*
         * The controls: another method, and one which only looks like it
         */

        UTF_CHECK_EQUAL( refusal( "POST", name, true /* hasContent */ ), std::string() );
        UTF_CHECK_EQUAL( refusal( "trace", name, true /* hasContent */ ), std::string() );
    }
}

#endif /* __UTEST_TESTREQUESTURLRULES_H_ */
