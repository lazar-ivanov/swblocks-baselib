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
#ifndef __UTEST_TESTHTTPCOMMANDHELPERS_H_
#define __UTEST_TESTHTTPCOMMANDHELPERS_H_

#include <apps/bl-tool/commands/HttpCommandHelpers.h>

#include <baselib/http/Globals.h>

#include <baselib/core/BaseIncludes.h>

#include <map>
#include <string>

#include <utests/baselib/Utf.h>

/**
 * @brief The fields which bl-tool sends: an option takes the place of the caller's field, however that is spelled, and
 * the content type is the caller's where there is one - finding 34 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-37 of
 * notes/plans/http2-full-review-implementation-plan.md
 */

UTF_AUTO_TEST_CASE( HttpCommandHelpers_HeadersTests )
{
    using bltool::commands::HttpCommandHelpers;

    typedef HttpCommandHelpers::HeadersMap                                      HeadersMap;

    const std::string cookies = "a=b";
    const std::string agent = "an agent";

    const auto textOf = []( SAA_in const HeadersMap& headers ) -> std::string
    {
        std::string result;

        for( const auto& header : std::map< std::string, std::string >( headers.begin(), headers.end() ) )
        {
            result += header.first + "=" + header.second + ";";
        }

        return result;
    };

    UTF_CHECK_EQUAL(
        textOf( HttpCommandHelpers::requestHeaders( HeadersMap(), nullptr, nullptr, false /* hasContent */ ) ),
        std::string()
        );

    UTF_CHECK_EQUAL(
        textOf( HttpCommandHelpers::requestHeaders( HeadersMap(), &cookies, &agent, true /* hasContent */ ) ),
        std::string( "Content-Type=text/plain; charset=UTF-8;Cookie=a=b;User-Agent=an agent;" )
        );

    /*
     * Each of the three in two spellings, and one more field which nothing touches
     */

    HeadersMap lower;

    lower[ "cookie" ] = "old";
    lower[ "user-agent" ] = "old";
    lower[ "content-type" ] = "application/json";
    lower[ "x-own" ] = "1";

    HeadersMap upper;

    upper[ "COOKIE" ] = "old";
    upper[ "USER-AGENT" ] = "old";
    upper[ "CONTENT-TYPE" ] = "application/json";
    upper[ "x-own" ] = "1";

    UTF_CHECK_EQUAL(
        textOf( HttpCommandHelpers::requestHeaders( lower, &cookies, &agent, true /* hasContent */ ) ),
        std::string( "Cookie=a=b;User-Agent=an agent;content-type=application/json;x-own=1;" )
        );

    UTF_CHECK_EQUAL(
        textOf( HttpCommandHelpers::requestHeaders( upper, &cookies, &agent, true /* hasContent */ ) ),
        std::string( "CONTENT-TYPE=application/json;Cookie=a=b;User-Agent=an agent;x-own=1;" )
        );

    /*
     * Without an option the caller's stays
     */

    UTF_CHECK_EQUAL(
        textOf( HttpCommandHelpers::requestHeaders( lower, nullptr, nullptr, false /* hasContent */ ) ),
        textOf( lower )
        );

    /*
     * What the old command does with the agent
     */

    HttpCommandHelpers::removeHeader( upper, bl::http::Parameters::HttpHeader::g_userAgent );

    UTF_CHECK_EQUAL( textOf( upper ), std::string( "CONTENT-TYPE=application/json;COOKIE=old;x-own=1;" ) );
}

#endif /* __UTEST_TESTHTTPCOMMANDHELPERS_H_ */
