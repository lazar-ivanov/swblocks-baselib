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

#ifndef __UTEST_TESTSESSIONHEADERSLOCALE_H_
#define __UTEST_TESTSESSIONHEADERSLOCALE_H_

#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/HeaderProfile.h>

#include <baselib/http/HeaderList.h>

#include <baselib/core/StringUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <string>
#include <vector>

#include <utests/baselib/LocaleTestUtils.h>
#include <utests/baselib/Utf.h>

/**
 * @brief A field's name goes out in the profile's casing whatever global locale the embedding process has
 * installed
 *
 * The caller spells the name in upper case, and it has the one letter which a Turkish locale lowers to something
 * else: through a key folded by the locale the profile's table would be missed, and the caller's casing would go out.
 * The codec's own rule of the kind has its case in utf_baselib_httpclient, Http1Codec_LocaleIndependenceTests
 */

UTF_AUTO_TEST_CASE( SessionHeaders_TheCaseMapIgnoresTheLocaleTests )
{
    using namespace bl;

    httpclient::ProfileHeader userAgent;

    userAgent.name = "user-agent";
    userAgent.value = "ProfileUA";

    httpclient::HeaderProfileForKind profile;

    profile.defaultHeaders.push_back( userAgent );
    profile.http1CaseMap[ "user-agent" ] = "User-Agent";
    profile.http1CaseMap[ "if-modified-since" ] = "If-Modified-Since";

    http::HeaderList caller;

    caller.append( "IF-MODIFIED-SINCE", "0" );

    const auto rendered = [ &caller, &profile ]() -> std::string
    {
        const auto headers = httpclient::SessionHeaders::buildRequestHeaders(
            caller,
            &profile,
            std::vector< std::string >()            /* profileCodings */,
            std::vector< std::string >()            /* registeredCodings */,
            false                                   /* isStrict */,
            std::string()                           /* jarCookieValue */
            );

        std::string result;

        for( const auto& header : headers )
        {
            result += header.name() + "=" + header.value() + ";";
        }

        return result;
    };

    const auto classic = rendered();

    bool isFoldPerturbed = false;

    std::string hostile;

    {
        const utest::ascii::GlobalLocaleGuard guard( utest::ascii::hostileLocale() );

        /*
         * Without this the case would show nothing. Everything is asserted when the old locale is back
         */

        isFoldPerturbed = "if-modified-since" != str::to_lower_copy( std::string( "IF-MODIFIED-SINCE" ) );

        hostile = rendered();
    }

    UTF_REQUIRE( isFoldPerturbed );

    UTF_CHECK_EQUAL( classic, std::string( "User-Agent=ProfileUA;If-Modified-Since=0;" ) );
    UTF_CHECK_EQUAL( hostile, classic );
}

#endif /* __UTEST_TESTSESSIONHEADERSLOCALE_H_ */
