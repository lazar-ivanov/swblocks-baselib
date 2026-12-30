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

#ifndef __UTEST_TESTPROFILEBROWSERORDER_H_
#define __UTEST_TESTPROFILEBROWSERORDER_H_

#include <baselib/httpclient/impersonation/BrowserProfiles.h>
#include <baselib/httpclient/impersonation/FidelityReport.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <vector>

#include <utests/baselib/HttpClientSessionTlsTestUtils.h>
#include <utests/baselib/ProfileVectorTestUtils.h>
#include <utests/baselib/TlsWirePeer.h>
#include <utests/baselib/Utf.h>

#include "TestProfileShapes.h"

/************************************************************************
 * WHAT A PROFILE SENDS, AGAINST THE BROWSER (CS-35 of notes/plans/http2-full-review-implementation-plan.md)
 *
 * The files of TestProfileShapes.h hold what this client sent when they were written. The lists here are
 * written by hand from the browsers' own source - the section "What the browsers send" of that change-set, and
 * Appendix B of the plan, whose vectors have the order of Chrome's hash table for the two fields of the caller's
 * which are neither origin nor referer
 */

namespace utest
{
    namespace profileorder
    {
        using bl::httpclient::HttpRequestKind;
        using bl::httpclient::impersonation::BrowserProfiles;
        using bl::httpclient::impersonation::FidelityReport;
        using bl::httpclient::impersonation::KnobStatus;

        /**
         * @brief What the peer saw of a POST with every kind of field which a page can give it
         */

        struct Sent
        {
            std::string                                                         names;
            std::string                                                         accept;
            std::string                                                         priority;
            std::string                                                         length;

            /*
             * Over HTTP/2 only
             */

            std::string                                                         frame;
            std::string                                                         data;
        };

        inline Sent sentBy(
            SAA_in          const std::string&                                  family,
            SAA_in          const HttpRequestKind                               kind,
            SAA_in          const bool                                          isHttp2,
            SAA_in          const bool                                          hasBody
            )
        {
            sessionprofile::WirePeer peer( profileshapes::preferenceOf( isHttp2 ) );

            const auto session = profileshapes::makeSession( BrowserProfiles::get( family ), isHttp2 );

            BL_SCOPE_EXIT_WARN_ON_FAILURE(
                {
                    session -> dispose();
                },
                "utest::profileorder::sentBy"
                );

            auto request = sessiontls::makeRequest( peer.port(), "/page", "POST" );

            request.kind( kind );

            if( hasBody )
            {
                request = profileshapes::withBody( std::move( request ) );
            }

            request.headers().append( "X-Own", "1" );
            request.headers().append( "Origin", "https://caller.example" );
            request.headers().append( "Cookie", "id=1" );
            request.headers().append( "Content-Type", "text/plain" );
            request.headers().append( "Referer", "https://caller.example/page" );

            profileshapes::requireAnswered( session, request, isHttp2 );

            sessionprofile::waitForAnsweredOf( peer, 1U );

            const auto seen = profileshapes::seenBy( peer );

            const auto requests =
                isHttp2 ? profileshapes::http2RequestsOf( seen ) : profileshapes::http11RequestsOf( seen );

            UTF_REQUIRE_EQUAL( requests.size(), 1U );

            Sent sent;

            for( const auto& line : requests[ 0U ] )
            {
                const auto pos = line.find( ": " );

                if( 0U == line.compare( 0U, 6U, "flags:" ) || 0U == line.compare( 0U, 10U, "priority: " ) )
                {
                    /*
                     * The lines of the HEADERS frame come first, and its priority is not the field of that name
                     */

                    if( isHttp2 && sent.names.empty() )
                    {
                        sent.frame += ( sent.frame.empty() ? "" : "; " ) + line;

                        continue;
                    }
                }

                if( 0U == line.compare( 0U, 5U, "DATA:" ) )
                {
                    sent.data += line;

                    continue;
                }

                if( std::string::npos == pos || ':' == line[ 0U ] || 0U == line.compare( 0U, 5U, "body:" ) )
                {
                    continue;
                }

                const auto name = line.substr( 0U, pos );
                const auto value = line.substr( pos + 2U );
                const auto lowered = bl::str::ascii::to_lower_copy( name );

                if( 0U == line.compare( 0U, 8U, "literal " ) || 0U == line.compare( 0U, 8U, "indexed " ) )
                {
                    continue;
                }

                sent.names += ( sent.names.empty() ? "" : " " ) + name;

                if( "accept" == lowered )
                {
                    sent.accept = value;
                }
                else if( "priority" == lowered )
                {
                    sent.priority = value;
                }
                else if( "content-length" == lowered )
                {
                    sent.length = value;
                }
            }

            return sent;
        }

    } // profileorder

} // utest

/**
 * @brief Chrome and Edge: a page load, a fetch and an image, with a body and without one
 */

UTF_AUTO_TEST_CASE( ProfileShapes_FetchMatchesChromeTests )
{
    using namespace utest::profileorder;

    for( const std::string family : { "chrome", "edge" } )
    {
        for( const bool hasBody : { true, false } )
        {
            const std::string flags(
                hasBody ? "flags: END_HEADERS, PRIORITY; " : "flags: END_STREAM, END_HEADERS, PRIORITY; "
                );
            const std::string priority( "priority: exclusive, stream dependency 0, weight octet " );
            const std::string data( hasBody ? "DATA: length 5, flags 0x01" : "" );
            const std::string length( hasBody ? "5" : "0" );

            for( const auto kind : { HttpRequestKind::Fetch, HttpRequestKind::Subresource } )
            {
                const bool isFetch = HttpRequestKind::Fetch == kind;

                const auto sent = sentBy( family, kind, true /* isHttp2 */, hasBody );

                UTF_CHECK_EQUAL(
                    sent.names,
                    "content-length sec-ch-ua-platform x-own user-agent sec-ch-ua content-type sec-ch-ua-mobile "
                    "accept origin sec-fetch-site sec-fetch-mode sec-fetch-dest referer accept-encoding "
                    "accept-language cookie priority"
                    );

                UTF_CHECK_EQUAL( sent.frame, flags + priority + ( isFetch ? "219" : "146" ) );
                UTF_CHECK_EQUAL( sent.priority, isFetch ? "u=1, i" : "i" );
                UTF_CHECK_EQUAL(
                    sent.accept,
                    isFetch ? "*/*" : "image/avif,image/webp,image/apng,image/svg+xml,image/*,*/*;q=0.8"
                    );
                UTF_CHECK_EQUAL( sent.length, length );
                UTF_CHECK_EQUAL( sent.data, data );

                UTF_CHECK_EQUAL(
                    sentBy( family, kind, false /* isHttp2 */, hasBody ).names,
                    "Host Connection Content-Length sec-ch-ua-platform X-Own User-Agent sec-ch-ua Content-Type "
                    "sec-ch-ua-mobile Accept Origin Sec-Fetch-Site Sec-Fetch-Mode Sec-Fetch-Dest Referer "
                    "Accept-Encoding Accept-Language Cookie Priority"
                    );
            }

            /*
             * A page load has none of the caller's fields in a browser, so they stay last, in the caller's order
             */

            const auto sent = sentBy( family, HttpRequestKind::Navigation, true /* isHttp2 */, hasBody );

            UTF_CHECK_EQUAL(
                sent.names,
                "content-length sec-ch-ua sec-ch-ua-mobile sec-ch-ua-platform upgrade-insecure-requests user-agent "
                "accept sec-fetch-site sec-fetch-mode sec-fetch-user sec-fetch-dest referer accept-encoding "
                "accept-language cookie priority x-own origin content-type"
                );

            UTF_CHECK_EQUAL( sent.frame, flags + priority + "255" );
            UTF_CHECK_EQUAL( sent.priority, "u=0, i" );
            UTF_CHECK_EQUAL( sent.length, length );
            UTF_CHECK_EQUAL( sent.data, data );

            UTF_CHECK_EQUAL(
                sentBy( family, HttpRequestKind::Navigation, false /* isHttp2 */, hasBody ).names,
                "Host Connection Content-Length sec-ch-ua sec-ch-ua-mobile sec-ch-ua-platform "
                "Upgrade-Insecure-Requests User-Agent Accept Sec-Fetch-Site Sec-Fetch-Mode Sec-Fetch-User "
                "Sec-Fetch-Dest Referer Accept-Encoding Accept-Language Cookie Priority X-Own Origin Content-Type"
                );
        }
    }
}

/**
 * @brief Firefox, which has one order for every kind, and where the zero of a request without a body goes nearly
 * last and an empty DATA frame ends the stream
 */

UTF_AUTO_TEST_CASE( ProfileShapes_FetchMatchesFirefoxTests )
{
    using namespace utest::profileorder;

    for( const bool hasBody : { true, false } )
    {
        for( const auto kind : { HttpRequestKind::Navigation, HttpRequestKind::Fetch, HttpRequestKind::Subresource } )
        {
            const bool isNavigation = HttpRequestKind::Navigation == kind;
            const bool isFetch = HttpRequestKind::Fetch == kind;

            const auto sent = sentBy( "firefox", kind, true /* isHttp2 */, hasBody );

            UTF_CHECK_EQUAL(
                sent.names,
                std::string( "user-agent accept accept-language accept-encoding referer x-own content-type " ) +
                    ( hasBody ? "content-length " : "" ) + "origin cookie " +
                    ( isNavigation ? "upgrade-insecure-requests " : "" ) +
                    "sec-fetch-dest sec-fetch-mode sec-fetch-site " + ( isNavigation ? "sec-fetch-user " : "" ) +
                    "priority " + ( hasBody ? "" : "content-length " ) + "te"
                );

            UTF_CHECK_EQUAL(
                sent.frame,
                std::string( "flags: END_HEADERS, PRIORITY; " ) +
                    "priority: not exclusive, stream dependency 0, weight octet " +
                    ( isNavigation ? "41" : isFetch ? "21" : "11" )
                );

            UTF_CHECK_EQUAL( sent.priority, isNavigation ? "u=0, i" : isFetch ? "u=4" : "u=5, i" );

            if( ! isNavigation )
            {
                UTF_CHECK_EQUAL(
                    sent.accept,
                    isFetch ? "*/*" : "image/avif,image/webp,image/png,image/svg+xml,image/*;q=0.8,*/*;q=0.5"
                    );
            }

            UTF_CHECK_EQUAL( sent.length, hasBody ? "5" : "0" );
            UTF_CHECK_EQUAL( sent.data, hasBody ? "DATA: length 5, flags 0x01" : "DATA: length 0, flags 0x01" );

            UTF_CHECK_EQUAL(
                sentBy( "firefox", kind, false /* isHttp2 */, hasBody ).names,
                std::string( "Host User-Agent Accept Accept-Language Accept-Encoding Referer X-Own Content-Type " ) +
                    ( hasBody ? "Content-Length " : "" ) + "Origin Connection Cookie " +
                    ( isNavigation ? "Upgrade-Insecure-Requests " : "" ) +
                    "Sec-Fetch-Dest Sec-Fetch-Mode Sec-Fetch-Site " + ( isNavigation ? "Sec-Fetch-User " : "" ) +
                    "Priority" + ( hasBody ? "" : " Content-Length" )
                );
        }
    }
}

/**
 * @brief The length of a streamed body is known to the caller only, so the caller's goes out, in the browser's place.
 * Two of them are refused, and without one there is none
 */

UTF_AUTO_TEST_CASE( ProfileShapes_AStreamedBodysLengthTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::profileorder;

    const auto namesOf = []( SAA_in const std::vector< std::string >& lengths ) -> std::string
    {
        sessionprofile::WirePeer peer( profileshapes::preferenceOf( true /* isHttp2 */ ) );

        const auto session = profileshapes::makeSession( BrowserProfiles::get( "chrome" ), true /* isHttp2 */ );

        BL_SCOPE_EXIT_WARN_ON_FAILURE(
            {
                session -> dispose();
            },
            "ProfileShapes_AStreamedBodysLengthTests"
            );

        auto request = sessiontls::makeRequest( peer.port(), "/page", "POST" );

        for( const auto& length : lengths )
        {
            request.headers().append( "Content-Length", cpp::copy( length ) );
        }

        const auto body = sessiontls::StringBodySource::createInstance( std::string( "hello" ) );

        request.bodySource(
            om::ObjPtrCopyable< httpclient::BodySource >( om::qi< httpclient::BodySource >( body ) )
            );

        profileshapes::requireAnswered( session, request, true /* isHttp2 */ );

        sessionprofile::waitForAnsweredOf( peer, 1U );

        const auto fields = fidelityreport::fieldsOf(
            profileshapes::requireOneConnection( profileshapes::seenBy( peer ) )
            );

        UTF_REQUIRE_EQUAL( fields.size(), 1U );

        std::string names;

        for( const auto& field : fields[ 0U ] )
        {
            if( ':' != field.first[ 0U ] )
            {
                names += ( names.empty() ? "" : " " ) + field.first;
            }
        }

        return names;
    };

    const std::string others(
        "sec-ch-ua-platform user-agent sec-ch-ua sec-ch-ua-mobile accept sec-fetch-site sec-fetch-mode sec-fetch-dest "
        "accept-encoding accept-language priority"
        );

    UTF_CHECK_EQUAL( namesOf( { "5" } ), "content-length " + others );
    UTF_CHECK_EQUAL( namesOf( {} ), others );

    UTF_CHECK_THROW_MESSAGE(
        namesOf( { "5", "4" } ),
        ArgumentException,
        "A request with a streamed body carries more than one Content-Length field"
        );
}

/**
 * @brief The report holds the opening's weight to the one which the connection's first request asked for, whatever a
 * later request asks for
 */

UTF_AUTO_TEST_CASE( ProfileFidelity_TheOpeningsWeightIsTheAskedOneTests )
{
    using namespace utest;
    using namespace utest::profileorder;

    for( const std::string family : { "chrome", "firefox" } )
    {
        for( const auto first : { HttpRequestKind::Fetch, HttpRequestKind::Navigation } )
        {
            sessionprofile::WirePeer peer( profileshapes::preferenceOf( true /* isHttp2 */ ) );

            const auto session = profileshapes::makeSession( BrowserProfiles::get( family ), true /* isHttp2 */ );

            BL_SCOPE_EXIT_WARN_ON_FAILURE(
                {
                    session -> dispose();
                },
                "ProfileFidelity_TheOpeningsWeightIsTheAskedOneTests"
                );

            for( const auto kind : { first, HttpRequestKind::Navigation, HttpRequestKind::Subresource } )
            {
                auto request = sessiontls::makeRequest( peer.port() );

                request.kind( kind );

                const auto task = sessiontls::runRequest( session, request );

                UTF_REQUIRE_EQUAL( task -> response().status(), 200U );

                const auto report = bl::om::tryQI< FidelityReport >( task -> response().impersonationReport() );

                UTF_REQUIRE( report );

                bool isFound = false;

                for( const auto& knob : report -> parts().knobs )
                {
                    if( "headersPriority" == knob.name )
                    {
                        isFound = true;

                        UTF_CHECK_EQUAL( knob.detail, std::string() );
                        UTF_CHECK( KnobStatus::Honored == knob.status.value() );
                    }
                }

                UTF_CHECK( isFound );
            }

            UTF_REQUIRE_EQUAL( 1U, peer.connections().size() );
        }
    }
}

#endif /* __UTEST_TESTPROFILEBROWSERORDER_H_ */
