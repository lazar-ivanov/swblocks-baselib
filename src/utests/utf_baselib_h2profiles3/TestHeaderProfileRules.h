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
#ifndef __UTEST_TESTHEADERPROFILERULES_H_
#define __UTEST_TESTHEADERPROFILERULES_H_

#include <baselib/httpclient/impersonation/BrowserProfiles.h>
#include <baselib/httpclient/HeaderProfile.h>
#include <baselib/httpclient/HeaderProfileRules.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/BaseIncludes.h>

#include <functional>
#include <string>

#include <utests/baselib/Utf.h>

/************************************************************************
 * The rules which a header profile is held to whoever made it - finding 31 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-34 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * They are pure. Where a session asks for them has its cases in utf_baselib_httpclient14 and
 * utf_baselib_h2profiles6
 */

namespace utest
{
    namespace headerprofilerules
    {
        using bl::httpclient::HeaderProfile;
        using bl::httpclient::HeaderProfileForKind;
        using bl::httpclient::HeaderProfileRules;
        using bl::httpclient::HttpRequestKind;
        using bl::httpclient::ProfileHeader;

        inline auto header(
            SAA_in          const std::string&                                  name,
            SAA_in          const std::string&                                  value,
            SAA_in_opt      const bool                                          isComputed = false
            )
            -> ProfileHeader
        {
            ProfileHeader result;

            result.name = name;
            result.value = value;
            result.isComputed = isComputed;

            return result;
        }

        /**
         * @brief A profile which is right, with one change to it or to its fetch kind
         */

        inline auto changed(
            SAA_in          const std::function< void ( HeaderProfile& profile, HeaderProfileForKind& fetch ) >& change
            )
            -> HeaderProfile
        {
            HeaderProfile profile;

            auto& fetch = profile.byRequestKind[ HttpRequestKind::Fetch ];

            fetch.defaultHeaders = { header( "User-Agent", "a program" ), header( "Accept", "*/*" ) };
            fetch.http1CaseMap[ "user-agent" ] = "User-Agent";

            profile.acceptEncoding = { "gzip", "br" };
            profile.acceptLanguageQValues = { "0.9", "0" };

            change( profile, fetch );

            return profile;
        }

        inline auto withDefault(
            SAA_in          const std::string&                                  name,
            SAA_in          const std::string&                                  value
            )
            -> HeaderProfile
        {
            return changed(
                [ & ]( SAA_inout HeaderProfile&, SAA_inout HeaderProfileForKind& fetch ) -> void
                {
                    fetch.defaultHeaders.push_back( header( name, value ) );
                }
                );
        }

        inline auto withCase(
            SAA_in          const std::string&                                  key,
            SAA_in          const std::string&                                  spelling
            )
            -> HeaderProfile
        {
            return changed(
                [ & ]( SAA_inout HeaderProfile&, SAA_inout HeaderProfileForKind& fetch ) -> void
                {
                    fetch.http1CaseMap[ key ] = spelling;
                }
                );
        }

        /**
         * @brief The message of the refusal, or an empty text for a profile which is taken
         */

        inline auto refusalOf( SAA_in const HeaderProfile& profile ) -> std::string
        {
            try
            {
                HeaderProfileRules::chkHeaderProfile( profile );
            }
            catch( bl::ArgumentException& e )
            {
                return e.what();
            }

            return std::string();
        }

    } // headerprofilerules

} // utest

/**
 * @brief Each rule refuses, names the kind of request and the field, and never shows a value
 */

UTF_AUTO_TEST_CASE( HeaderProfileRules_EveryRuleTests )
{
    using namespace bl;
    using namespace utest::headerprofilerules;

    const std::string fetch = " for the request kind 'fetch'";

    UTF_CHECK_EQUAL( refusalOf( HeaderProfile() ), std::string() );
    UTF_CHECK_EQUAL( refusalOf( withDefault( "X-A", "1" ) ), std::string() );

    for( const std::string name :
        {
            "cookie", "authorization", "proxy-authorization", "content-length", "transfer-encoding", "keep-alive",
            "proxy-connection", "upgrade", "expect", "Authorization", "EXPECT",
        }
        )
    {
        UTF_CHECK_EQUAL(
            refusalOf( withDefault( name, "a-secret" ) ),
            "A header profile has a default '" + name + "', which the session or the transport owns," + fetch
            );
    }

    for( const std::string name : { "", "x a", "x:a", ":path", "x\r\nCookie" } )
    {
        UTF_CHECK_EQUAL(
            refusalOf( withDefault( name, "1" ) ),
            "A header profile has a default whose name is not a token" + fetch
            );
    }

    for( const std::string value : { "a-secret\r\nCookie: a=b", " a-secret", "a-secret ", "a-secret\x01" } )
    {
        UTF_CHECK_EQUAL(
            refusalOf( withDefault( "x-a", value ) ),
            "A header profile has a default 'x-a' whose value is not a field value" + fetch
            );
    }

    for( const std::string name : { "Accept", "accept" } )
    {
        UTF_CHECK_EQUAL(
            refusalOf( withDefault( name, "text/html" ) ),
            "A header profile has the default '" + name + "' twice" + fetch
            );
    }

    for( const std::string spelling : { "Accept", "User Agent", "", "User-Agent\r\n" } )
    {
        UTF_CHECK_EQUAL(
            refusalOf( withCase( "user-agent", spelling ) ),
            "A header profile has an entry of the case map which does not spell its own key 'user-agent'" + fetch
            );
    }

    /*
     * A key which is not a token is not shown
     */

    UTF_CHECK_EQUAL(
        refusalOf( withCase( "user\r\nagent", "User-Agent" ) ),
        "A header profile has an entry of the case map which does not spell its own key" + fetch
        );

    const auto withCoding = []( SAA_in const std::string& coding ) -> HeaderProfile
    {
        return changed(
            [ &coding ]( SAA_inout HeaderProfile& profile, SAA_inout HeaderProfileForKind& ) -> void
            {
                profile.acceptEncoding.push_back( coding );
            }
            );
    };

    const auto withStep = []( SAA_in const std::string& step ) -> HeaderProfile
    {
        return changed(
            [ &step ]( SAA_inout HeaderProfile& profile, SAA_inout HeaderProfileForKind& ) -> void
            {
                profile.acceptLanguageQValues.push_back( step );
            }
            );
    };

    UTF_CHECK_EQUAL(
        refusalOf( withCoding( "gzip, br" ) ),
        std::string( "A header profile has a content coding which is not a token" )
        );

    for( const std::string step : { "", "2", "0,9", "0.1234", "1.1", ".5", "0.5, x" } )
    {
        UTF_CHECK_EQUAL(
            refusalOf( withStep( step ) ),
            std::string( "A header profile has a step of the language ladder which is not a qvalue" )
            );
    }

    /*
     * The other kinds are named as well
     */

    HeaderProfile others;

    others.byRequestKind[ HttpRequestKind::Subresource ].defaultHeaders = { header( "cookie", "a=b" ) };

    UTF_CHECK( std::string::npos != refusalOf( others ).find( "'subresource'" ) );

    others.byRequestKind[ HttpRequestKind::Navigation ].defaultHeaders = { header( "cookie", "a=b" ) };

    UTF_CHECK( std::string::npos != refusalOf( others ).find( "'navigation'" ) );
}

/**
 * @brief What the loader refuses in a document, a program's profile may have. The loader's own profiles pass
 */

UTF_AUTO_TEST_CASE( HeaderProfileRules_WhatIsTheLoadersAloneTests )
{
    using namespace bl;
    using namespace utest::headerprofilerules;

    UTF_CHECK_EQUAL( refusalOf( withDefault( "host", "example.com" ) ), std::string() );
    UTF_CHECK_EQUAL( refusalOf( withDefault( "accept-encoding", "gzip" ) ), std::string() );
    UTF_CHECK_EQUAL( refusalOf( withDefault( "connection", "upgrade" ) ), std::string() );
    UTF_CHECK_EQUAL( refusalOf( withDefault( "te", "gzip" ) ), std::string() );
    UTF_CHECK_EQUAL( refusalOf( withDefault( "sec-ch-ua-mobile", "?2" ) ), std::string() );
    UTF_CHECK_EQUAL( refusalOf( withDefault( "sec-ch-ua", "\"a program\"" ) ), std::string() );
    UTF_CHECK_EQUAL( refusalOf( withDefault( "accept-language", "en" ) ), std::string() );
    UTF_CHECK_EQUAL( refusalOf( withDefault( "sec-fetch-site", "" ) ), std::string() );
    UTF_CHECK_EQUAL( refusalOf( withCase( "X-Upper", "x-upper" ) ), std::string() );

    UTF_CHECK_EQUAL(
        refusalOf(
            changed(
                []( SAA_inout HeaderProfile& profile, SAA_inout HeaderProfileForKind& fetch ) -> void
                {
                    fetch.defaultHeaders.push_back( header( "x-computed", "1", true /* isComputed */ ) );
                    fetch.defaultHeaders.push_back( header( "accept-language", "en", true /* isComputed */ ) );

                    fetch.callerHeaderPlacement = httpclient::CallerHeaderPlacement::BeforeAnchor;
                    fetch.callerHeaderAnchor = "x-not-there";

                    profile.acceptLanguageQValues.clear();
                    profile.acceptEncoding.push_back( "gzip" );
                }
                )
            ),
        std::string()
        );

    for( const std::string family : { "chrome", "edge", "firefox", "safari" } )
    {
        UTF_CHECK_EQUAL(
            refusalOf( httpclient::impersonation::BrowserProfiles::get( family ).headers ),
            std::string()
            );
    }
}

#endif /* __UTEST_TESTHEADERPROFILERULES_H_ */
