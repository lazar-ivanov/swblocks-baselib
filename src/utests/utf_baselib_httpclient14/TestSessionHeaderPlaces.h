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

#ifndef __UTEST_TESTSESSIONHEADERPLACES_H_
#define __UTEST_TESTSESSIONHEADERPLACES_H_

#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/HeaderProfile.h>

#include <baselib/http/HeaderList.h>

#include <baselib/core/BaseIncludes.h>

#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/Utf.h>

/************************************************************************
 * WHERE A PROFILE PUTS THE FIELDS WHICH ONLY SOME REQUESTS HAVE, and the caller's own
 * ( SessionHeaders::buildRequestHeaders( ); CS-35 of notes/plans/http2-full-review-implementation-plan.md )
 */

namespace utest
{
    namespace headerplaces
    {
        using bl::httpclient::CallerHeaderPlacement;
        using bl::httpclient::HeaderProfileForKind;
        using bl::httpclient::ProfileHeader;
        using bl::httpclient::ProfileHeaderPlace;
        using bl::httpclient::SessionHeaders;

        typedef std::vector< std::pair< std::string, std::string > >            fields_t;

        inline auto entry(
            SAA_in          const std::string&                                  name,
            SAA_in_opt      const std::string&                                  value = std::string(),
            SAA_in_opt      const ProfileHeaderPlace                            place = ProfileHeaderPlace::None,
            SAA_in_opt      const bool                                          isComputed = false
            )
            -> ProfileHeader
        {
            ProfileHeader header;

            header.name = name;
            header.value = value;
            header.place = place;
            header.isComputed = isComputed;

            return header;
        }

        inline auto computed( SAA_in const std::string& name, SAA_in_opt const std::string& value = std::string() )
            -> ProfileHeader
        {
            return entry( name, value, ProfileHeaderPlace::None, true /* isComputed */ );
        }

        inline auto field( SAA_in const std::string& name ) -> ProfileHeader
        {
            return entry( name, std::string(), ProfileHeaderPlace::Field );
        }

        /**
         * @brief One request: what the caller gives, and what the session knows of it
         */

        struct Request
        {
            fields_t                                                            caller;
            std::string                                                         jarCookies;
            std::string                                                         bodyLength;
            bl::cpp::ScalarTypeIniter< bool >                                   isEmptyBodyLengthDue;
        };

        inline auto requestOf(
            SAA_in_opt      const fields_t&                                     caller = fields_t(),
            SAA_in_opt      const std::string&                                  jarCookies = std::string()
            )
            -> Request
        {
            Request request;

            request.caller = caller;
            request.jarCookies = jarCookies;

            return request;
        }

        /**
         * @brief The fields which go out, as "name: value | ..."
         */

        inline std::string sent( SAA_in const HeaderProfileForKind* const kind, SAA_in const Request& request )
        {
            bl::http::HeaderList caller;

            for( const auto& one : request.caller )
            {
                caller.append( bl::cpp::copy( one.first ), bl::cpp::copy( one.second ) );
            }

            SessionHeaders::ComputedValues values;

            values.host = "a.example";
            values.acceptLanguage = "de";
            values.bodyLength = request.bodyLength;
            values.isEmptyBodyLengthDue = request.isEmptyBodyLengthDue;

            const auto headers = SessionHeaders::buildRequestHeaders(
                caller,
                kind,
                std::vector< std::string >{ "gzip", "br" } /* profileCodings */,
                std::vector< std::string >{ "br" } /* registeredCodings */,
                false /* isStrict */,
                request.jarCookies,
                values
                );

            std::string result;

            for( std::size_t i = 0U; i < headers.size(); ++i )
            {
                result += ( result.empty() ? "" : " | " ) + headers.at( i ).name() + ": " + headers.at( i ).value();
            }

            return result;
        }

        inline std::string sentUnder( SAA_in const HeaderProfileForKind& kind, SAA_in const Request& request )
        {
            return sent( &kind, request );
        }

        inline auto withPlacement(
            SAA_in          HeaderProfileForKind                                kind,
            SAA_in          const CallerHeaderPlacement                         placement,
            SAA_in_opt      const std::string&                                  anchor = std::string()
            )
            -> HeaderProfileForKind
        {
            kind.callerHeaderPlacement = placement;
            kind.callerHeaderAnchor = anchor;

            return kind;
        }

        inline auto withBody( SAA_in Request request, SAA_in const std::string& length ) -> Request
        {
            request.bodyLength = length;

            return request;
        }

        inline auto withoutBody( SAA_in Request request ) -> Request
        {
            request.isEmptyBodyLengthDue = true;

            return request;
        }

    } // headerplaces

} // utest

/**
 * @brief Each mark with and without its field, and where the rest of the caller's fields goes
 */

UTF_AUTO_TEST_CASE( SessionHeaders_PlacesAreFilledTests )
{
    using namespace utest::headerplaces;

    HeaderProfileForKind kind;

    kind.defaultHeaders =
    {
        computed( "host" ),
        entry( "content-length", "", ProfileHeaderPlace::Body ),
        entry( "accept", "*/*" ),
        field( "origin" ),
        field( "referer" ),
        computed( "accept-encoding" ),
        computed( "accept-language", "en" ),
        field( "cookie" ),
        entry( "content-length", "", ProfileHeaderPlace::EmptyBody ),
        entry( "te", "trailers" ),
    };

    kind.http1CaseMap[ "referer" ] = "Referer";

    const std::string start( "host: a.example | " );
    const std::string codings( "accept-encoding: br | accept-language: de" );

    /*
     * A mark without its field sends nothing
     */

    UTF_CHECK_EQUAL( sent( &kind, requestOf() ), start + "accept: */* | " + codings + " | te: trailers" );

    /*
     * The length of a body and the zero of a request without one have a place each. The caller's own goes nowhere: a
     * length which counts has reached the session's value
     */

    UTF_CHECK_EQUAL(
        sent( &kind, withBody( requestOf( { { "Content-Length", "7" } } ), "5" ) ),
        start + "content-length: 5 | accept: */* | " + codings + " | te: trailers"
        );

    UTF_CHECK_EQUAL(
        sent( &kind, withoutBody( requestOf( { { "content-length", "7" } } ) ) ),
        start + "accept: */* | " + codings + " | content-length: 0 | te: trailers"
        );

    UTF_CHECK_EQUAL(
        sent( &kind, requestOf( { { "content-length", "7" } } ) ),
        start + "accept: */* | " + codings + " | te: trailers"
        );

    /*
     * Every field at once. The caller's cookie and the jar's are one field; a field with a mark goes out as often as
     * the caller gave it; a default's value is the caller's; and what has no place is last, in the caller's order. A
     * proxy's credentials and the caller's accept-encoding go nowhere
     */

    const fields_t everything =
    {
        { "X-Own", "1" },
        { "Cookie", "a=1" },
        { "referer", "https://b.example/" },
        { "Accept-Encoding", "identity" },
        { "Accept", "text/html" },
        { "Origin", "https://b.example" },
        { "Proxy-Authorization", "a-secret" },
        { "Origin", "https://c.example" },
        { "Accept", "text/plain" },
        { "Host", "a.example" },
        { "x-own", "2" },
    };

    const std::string placed(
        "host: a.example | content-length: 5 | accept: text/html | accept: text/plain | origin: https://b.example | "
        "origin: https://c.example | Referer: https://b.example/ | "
        );

    const auto request = withBody( requestOf( everything, "a=2; b=2" ), "5" );

    UTF_CHECK_EQUAL(
        sent( &kind, request ),
        placed + codings + " | cookie: a=1; b=2 | te: trailers | X-Own: 1 | x-own: 2"
        );

    UTF_CHECK_EQUAL(
        sentUnder( withPlacement( kind, CallerHeaderPlacement::Prepended ), request ),
        "X-Own: 1 | x-own: 2 | " + placed + codings + " | cookie: a=1; b=2 | te: trailers"
        );

    /*
     * The anchor can be a mark, whether or not something goes to it. The first one counts. With an anchor which is
     * not there the caller's are last
     */

    const auto beforeTheLength = withPlacement( kind, CallerHeaderPlacement::BeforeAnchor, "content-length" );

    UTF_CHECK_EQUAL(
        sentUnder( beforeTheLength, withBody( requestOf( { { "X-Own", "1" } } ), "5" ) ),
        start + "X-Own: 1 | content-length: 5 | accept: */* | " + codings + " | te: trailers"
        );

    UTF_CHECK_EQUAL(
        sentUnder( beforeTheLength, withoutBody( requestOf( { { "X-Own", "1" } } ) ) ),
        start + "X-Own: 1 | accept: */* | " + codings + " | content-length: 0 | te: trailers"
        );

    /*
     * So can one which is computed, where there is nothing to compute it from
     */

    auto silent = withPlacement( kind, CallerHeaderPlacement::BeforeAnchor, "x-silent" );

    silent.defaultHeaders.insert( silent.defaultHeaders.begin() + 1, computed( "x-silent" ) );

    UTF_CHECK_EQUAL(
        sentUnder( silent, requestOf( { { "X-Own", "1" } } ) ),
        start + "X-Own: 1 | accept: */* | " + codings + " | te: trailers"
        );

    const auto withoutTheAnchor = withPlacement( kind, CallerHeaderPlacement::BeforeAnchor, "x-none" );

    UTF_CHECK_EQUAL(
        sentUnder( withoutTheAnchor, requestOf( { { "X-Own", "1" } } ) ),
        start + "accept: */* | " + codings + " | te: trailers | X-Own: 1"
        );

    /*
     * A list without marks: the caller's length goes out with the rest, for the driver to correct, and the cookies are
     * last. And no list at all
     */

    HeaderProfileForKind plain;

    plain.defaultHeaders = { entry( "accept", "*/*" ) };

    const auto cookieFirst = withBody(
        requestOf( { { "Cookie", "a=1" }, { "Content-Length", "7" }, { "X-Own", "1" } } ),
        "5"
        );

    UTF_CHECK_EQUAL( sent( &plain, cookieFirst ), "accept: */* | Content-Length: 7 | X-Own: 1 | cookie: a=1" );
    UTF_CHECK_EQUAL( sent( nullptr, cookieFirst ), "Content-Length: 7 | X-Own: 1 | cookie: a=1" );
}

/**
 * @brief The caller's fields among the four defaults of Chromium's hash table, against the orders in Appendix B.2 of
 * the plan
 */

UTF_AUTO_TEST_CASE( SessionHeaders_ChromiumsTableTakesTheCallersFieldsTests )
{
    using namespace utest::headerplaces;

    HeaderProfileForKind kind;

    kind.defaultHeaders =
    {
        computed( "host" ),
        entry( "sec-ch-ua-platform", "P" ),
        entry( "user-agent", "U" ),
        entry( "sec-ch-ua", "B" ),
        entry( "sec-ch-ua-mobile", "?0" ),
        entry( "accept", "*/*" ),
        field( "origin" ),
        computed( "accept-encoding" ),
        computed( "accept-language", "en" ),
        entry( "priority", "u=1, i" ),
    };

    kind.callerHeaderPlacement = CallerHeaderPlacement::ChromiumMap;
    kind.headerMap = { "sec-ch-ua", "sec-ch-ua-mobile", "sec-ch-ua-platform", "user-agent" };
    kind.http1CaseMap[ "user-agent" ] = "User-Agent";
    kind.http1CaseMap[ "accept" ] = "Accept";

    const std::string start( "host: a.example | " );
    const std::string accept( " | Accept: */*" );
    const std::string codings( " | accept-encoding: br | accept-language: de" );
    const std::string priority( " | priority: u=1, i" );
    const std::string end( codings + priority );

    UTF_CHECK_EQUAL(
        sent( &kind, requestOf() ),
        start + "sec-ch-ua-platform: P | User-Agent: U | sec-ch-ua: B | sec-ch-ua-mobile: ?0" + accept + end
        );

    UTF_CHECK_EQUAL(
        sent(
            &kind,
            requestOf( { { "X-Own", "1" }, { "Content-Type", "text/plain" }, { "Origin", "https://b.example" } } )
            ),
        start + "sec-ch-ua-platform: P | X-Own: 1 | User-Agent: U | sec-ch-ua: B | Content-Type: text/plain | "
            "sec-ch-ua-mobile: ?0" + accept + " | origin: https://b.example" + end
        );

    /*
     * accept and accept-language of the caller's are in the table, and the defaults of their name do not go out. The
     * caller's priority stays where the list has it
     */

    UTF_CHECK_EQUAL(
        sent( &kind, requestOf( { { "accept", "text/html" } } ) ),
        start + "sec-ch-ua-platform: P | User-Agent: U | Accept: text/html | sec-ch-ua: B | sec-ch-ua-mobile: ?0" + end
        );

    UTF_CHECK_EQUAL(
        sent( &kind, requestOf( { { "Accept-Language", "fr" } } ) ),
        start + "sec-ch-ua-platform: P | Accept-Language: fr | sec-ch-ua: B | User-Agent: U | sec-ch-ua-mobile: ?0" +
            accept + " | accept-encoding: br" + priority
        );

    UTF_CHECK_EQUAL(
        sent( &kind, requestOf( { { "Accept-Language", "fr" }, { "accept", "text/html" } } ) ),
        start + "sec-ch-ua-platform: P | Accept-Language: fr | Accept: text/html | sec-ch-ua: B | User-Agent: U | "
            "sec-ch-ua-mobile: ?0 | accept-encoding: br" + priority
        );

    UTF_CHECK_EQUAL(
        sent( &kind, requestOf( { { "Priority", "u=0" } } ) ),
        start + "sec-ch-ua-platform: P | User-Agent: U | sec-ch-ua: B | sec-ch-ua-mobile: ?0" + accept + codings +
            " | priority: u=0"
        );

    /*
     * The table has a name once, so what the caller repeats is one field. The first spelling counts
     */

    UTF_CHECK_EQUAL(
        sent(
            &kind,
            requestOf( { { "Accept", "text/html" }, { "X-Own", "1" }, { "accept", "text/plain" }, { "x-own", "2" } } )
            ),
        start + "sec-ch-ua-platform: P | X-Own: 1, 2 | User-Agent: U | Accept: text/html, text/plain | sec-ch-ua: B | "
            "sec-ch-ua-mobile: ?0" + end
        );

    /*
     * An empty one among them leaves its comma, and the value has no space at either end
     */

    const std::pair< std::string, fields_t > joined[] =
    {
        { "1,",         { { "X-Own", "1" }, { "X-Own", "" } } },
        { ", 1",        { { "X-Own", "" }, { "X-Own", "1" } } },
        { ",",          { { "X-Own", "" }, { "X-Own", "" } } },
        { "",           { { "X-Own", "" } } },
    };

    for( const auto& row : joined )
    {
        UTF_CHECK_EQUAL(
            sent( &kind, requestOf( row.second ) ),
            start + "sec-ch-ua-platform: P | X-Own: " + row.first + " | User-Agent: U | sec-ch-ua: B | "
                "sec-ch-ua-mobile: ?0" + accept + end
            );
    }

    /*
     * And one which it knows keeps the place which the caller's insertion gives it
     */

    UTF_CHECK_EQUAL(
        sent( &kind, requestOf( { { "User-Agent", "a program" } } ) ),
        start + "sec-ch-ua-platform: P | User-Agent: a program | sec-ch-ua: B | sec-ch-ua-mobile: ?0" + accept + end
        );
}

/**
 * @brief The length of a streamed body, which only the caller knows, goes with the rest of the caller's fields where
 * the profile has no place for it. A place for the zero of an empty body is no such place, nor the other way round
 */

UTF_AUTO_TEST_CASE( SessionHeaders_ALengthWithoutAPlaceGoesWithTheRestTests )
{
    using namespace utest::headerplaces;

    const auto kindWith = []( SAA_in const std::vector< ProfileHeaderPlace >& places ) -> HeaderProfileForKind
    {
        HeaderProfileForKind kind;

        kind.defaultHeaders.push_back( computed( "host" ) );

        for( const auto place : places )
        {
            kind.defaultHeaders.push_back( entry( "content-length", "", place ) );
        }

        kind.defaultHeaders.push_back( entry( "accept", "*/*" ) );

        return kind;
    };

    const auto none = kindWith( std::vector< ProfileHeaderPlace >() );
    const auto zeroAlone = kindWith( { ProfileHeaderPlace::EmptyBody } );
    const auto lengthAlone = kindWith( { ProfileHeaderPlace::Body } );
    const auto both = kindWith( { ProfileHeaderPlace::Body, ProfileHeaderPlace::EmptyBody } );

    const std::string start( "host: a.example | " );

    /*
     * A streamed body. The session has its length from the caller
     */

    const auto streamed = withBody( requestOf( { { "Content-Length", "1234" }, { "x-own", "1" } } ), "1234" );

    const std::string withTheRest( start + "accept: */* | Content-Length: 1234 | x-own: 1" );
    const std::string inItsPlace( start + "content-length: 1234 | accept: */* | x-own: 1" );

    UTF_CHECK_EQUAL( sentUnder( zeroAlone, streamed ), withTheRest );
    UTF_CHECK_EQUAL( sentUnder( none, streamed ), withTheRest );
    UTF_CHECK_EQUAL( sentUnder( lengthAlone, streamed ), inItsPlace );
    UTF_CHECK_EQUAL( sentUnder( both, streamed ), inItsPlace );

    /*
     * A buffered one whose caller wrote nothing. The driver puts the length last where there is no place
     */

    const auto buffered = withBody( requestOf(), "5" );

    UTF_CHECK_EQUAL( sentUnder( zeroAlone, buffered ), start + "accept: */*" );
    UTF_CHECK_EQUAL( sentUnder( lengthAlone, buffered ), start + "content-length: 5 | accept: */*" );

    /*
     * No body, and a zero which the caller wrote: a place for the length of a body is none for it
     */

    const auto empty = withoutBody( requestOf( { { "content-length", "0" } } ) );

    UTF_CHECK_EQUAL( sentUnder( zeroAlone, empty ), start + "content-length: 0 | accept: */*" );
    UTF_CHECK_EQUAL( sentUnder( both, empty ), start + "content-length: 0 | accept: */*" );
    UTF_CHECK_EQUAL( sentUnder( lengthAlone, empty ), start + "accept: */* | content-length: 0" );
    UTF_CHECK_EQUAL( sentUnder( none, empty ), start + "accept: */* | content-length: 0" );
}

#endif /* __UTEST_TESTSESSIONHEADERPLACES_H_ */
