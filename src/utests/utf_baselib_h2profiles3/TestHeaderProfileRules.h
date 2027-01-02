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

#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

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
        using bl::httpclient::ProfileHeaderPlace;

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

        inline auto mark(
            SAA_in          const std::string&                                  name,
            SAA_in          const ProfileHeaderPlace                            place
            )
            -> ProfileHeader
        {
            ProfileHeader result;

            result.name = name;
            result.place = place;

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
 * @brief The marks of a list, which have a name only, and the defaults which share Chromium's table with the caller's
 * fields
 */

UTF_AUTO_TEST_CASE( HeaderProfileRules_MarksAndTheTableTests )
{
    using namespace bl;
    using namespace utest::headerprofilerules;
    using bl::httpclient::CallerHeaderPlacement;

    const std::string fetch = " for the request kind 'fetch'";

    const auto withMarks = []( SAA_in const std::vector< ProfileHeader >& marks ) -> HeaderProfile
    {
        return changed(
            [ &marks ]( SAA_inout HeaderProfile&, SAA_inout HeaderProfileForKind& kind ) -> void
            {
                kind.defaultHeaders.insert( kind.defaultHeaders.end(), marks.begin(), marks.end() );
            }
            );
    };

    UTF_CHECK_EQUAL(
        refusalOf(
            withMarks(
                {
                    mark( "Cookie", ProfileHeaderPlace::Field ),
                    mark( "origin", ProfileHeaderPlace::Field ),
                    mark( "referer", ProfileHeaderPlace::Field ),
                    mark( "content-length", ProfileHeaderPlace::Body ),
                    mark( "Content-Length", ProfileHeaderPlace::EmptyBody ),
                }
                )
            ),
        std::string()
        );

    /*
     * Each place is for some names only
     */

    for( const std::string name : { "accept", "x-own", "host", "authorization", "content-length" } )
    {
        UTF_CHECK_EQUAL(
            refusalOf( withMarks( { mark( name, ProfileHeaderPlace::Field ) } ) ),
            "A header profile has a mark for '" + name + "' which this field cannot have" + fetch
            );
    }

    for( const auto place : { ProfileHeaderPlace::Body, ProfileHeaderPlace::EmptyBody } )
    {
        for( const std::string name : { "origin", "cookie", "x-own" } )
        {
            UTF_CHECK_EQUAL(
                refusalOf( withMarks( { mark( name, place ) } ) ),
                "A header profile has a mark for '" + name + "' which this field cannot have" + fetch
                );
        }
    }

    /*
     * A mark has no value, which is not shown, and is there once - beside a default of its name neither
     */

    auto withValue = mark( "cookie", ProfileHeaderPlace::Field );
    auto withComputed = mark( "origin", ProfileHeaderPlace::Field );

    withValue.value = "a-secret";
    withComputed.isComputed = true;

    UTF_CHECK_EQUAL(
        refusalOf( withMarks( { withValue } ) ),
        "A header profile has a mark for 'cookie' with a value of its own" + fetch
        );

    UTF_CHECK_EQUAL(
        refusalOf( withMarks( { withComputed } ) ),
        "A header profile has a mark for 'origin' with a value of its own" + fetch
        );

    UTF_CHECK_EQUAL(
        refusalOf(
            withMarks( { mark( "origin", ProfileHeaderPlace::Field ), mark( "Origin", ProfileHeaderPlace::Field ) } )
            ),
        "A header profile has the default 'Origin' twice" + fetch
        );

    UTF_CHECK_EQUAL(
        refusalOf( withMarks( { header( "origin", "null" ), mark( "origin", ProfileHeaderPlace::Field ) } ) ),
        "A header profile has the default 'origin' twice" + fetch
        );

    for( const auto place : { ProfileHeaderPlace::Body, ProfileHeaderPlace::EmptyBody } )
    {
        UTF_CHECK_EQUAL(
            refusalOf( withMarks( { mark( "content-length", place ), mark( "content-length", place ) } ) ),
            "A header profile has the default 'content-length' twice" + fetch
            );
    }

    /*
     * The table: the four of Chromium come out of it in this order when nothing else is in it
     */

    const std::vector< std::string > map = { "sec-ch-ua", "sec-ch-ua-mobile", "sec-ch-ua-platform", "user-agent" };

    const std::vector< ProfileHeader > inOrder =
    {
        header( "accept", "*/*" ),
        header( "sec-ch-ua-platform", "\"a\"" ),
        header( "user-agent", "a program" ),
        header( "sec-ch-ua", "\"b\"" ),
        header( "sec-ch-ua-mobile", "?0" ),
        mark( "cookie", ProfileHeaderPlace::Field ),
    };

    const auto withPlacement = [](
        SAA_in          const std::vector< ProfileHeader >&         headers,
        SAA_in          const std::vector< std::string >&           names,
        SAA_in          const CallerHeaderPlacement                 placement
        )
        -> HeaderProfile
    {
        return changed(
            [ & ]( SAA_inout HeaderProfile&, SAA_inout HeaderProfileForKind& kind ) -> void
            {
                kind.defaultHeaders = headers;
                kind.headerMap = names;
                kind.callerHeaderPlacement = placement;
            }
            );
    };

    const auto withTable = [ & ](
        SAA_in          const std::vector< ProfileHeader >&         headers,
        SAA_in          const std::vector< std::string >&           names
        )
        -> HeaderProfile
    {
        return withPlacement( headers, names, CallerHeaderPlacement::ChromiumMap );
    };

    const auto refusedOrder =
        "A header profile has a headerMap whose names are not defaults with a value, side by side and in the table's "
        "order" + fetch;

    UTF_CHECK_EQUAL( refusalOf( withTable( inOrder, map ) ), std::string() );
    UTF_CHECK_EQUAL( refusalOf( withTable( inOrder, { "Accept" } ) ), std::string() );

    for( const auto placement :
        { CallerHeaderPlacement::Appended, CallerHeaderPlacement::Prepended, CallerHeaderPlacement::BeforeAnchor } )
    {
        UTF_CHECK_EQUAL(
            refusalOf( withPlacement( inOrder, map, placement ) ),
            "A header profile has a headerMap without the placement ChromiumMap" + fetch
            );
    }

    UTF_CHECK_EQUAL(
        refusalOf( withTable( inOrder, std::vector< std::string >() ) ),
        "A header profile has the placement ChromiumMap without a headerMap" + fetch
        );

    /*
     * Not in the table's order, not side by side, one without a value, one which is a mark, one which is not there,
     * one named twice, an empty name by itself and behind another one, and the last one cut off
     */

    for( std::size_t i = 1U; i < 4U; ++i )
    {
        auto headers = inOrder;

        std::swap( headers[ i ], headers[ i + 1U ] );

        UTF_CHECK_EQUAL( refusalOf( withTable( headers, map ) ), refusedOrder );

        headers = inOrder;
        headers.insert( headers.begin() + static_cast< std::ptrdiff_t >( i + 1U ), header( "x-between", "1" ) );

        UTF_CHECK_EQUAL( refusalOf( withTable( headers, map ) ), refusedOrder );

        headers = inOrder;
        headers[ i ].value.clear();

        UTF_CHECK_EQUAL( refusalOf( withTable( headers, map ) ), refusedOrder );
    }

    UTF_CHECK_EQUAL( refusalOf( withTable( inOrder, { "cookie" } ) ), refusedOrder );
    UTF_CHECK_EQUAL( refusalOf( withTable( inOrder, { "x-not-there" } ) ), refusedOrder );
    UTF_CHECK_EQUAL( refusalOf( withTable( inOrder, { "user-agent", "User-Agent" } ) ), refusedOrder );
    UTF_CHECK_EQUAL( refusalOf( withTable( inOrder, std::vector< std::string >( 1U ) ) ), refusedOrder );
    UTF_CHECK_EQUAL( refusalOf( withTable( inOrder, { "user-agent", "" } ) ), refusedOrder );

    /*
     * A name counts to its end, also behind a zero octet
     */

    UTF_CHECK_EQUAL( refusalOf( withTable( inOrder, { std::string( "user-agent\0x", 12U ) } ) ), refusedOrder );

    UTF_CHECK_EQUAL(
        refusalOf( withTable( inOrder, { "user-agent", std::string( "sec-ch-ua\0x", 11U ) } ) ),
        refusedOrder
        );

    /*
     * accept-encoding is the session's: out of the table the profile's own value would go out, or the caller's
     */

    for( const std::string name : { "accept-encoding", "Accept-Encoding" } )
    {
        UTF_CHECK_EQUAL(
            refusalOf( withTable( { header( "accept-encoding", "gzip, zstd" ) }, { name } ) ),
            "A header profile has a headerMap with accept-encoding, which the session computes" + fetch
            );
    }

    UTF_CHECK_EQUAL(
        refusalOf( withTable( std::vector< ProfileHeader >( inOrder.begin(), inOrder.begin() + 4 ), map ) ),
        refusedOrder
        );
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
