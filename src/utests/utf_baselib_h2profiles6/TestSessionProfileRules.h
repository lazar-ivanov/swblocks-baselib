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
#ifndef __UTEST_TESTSESSIONPROFILERULES_H_
#define __UTEST_TESTSESSIONPROFILERULES_H_

#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/impersonation/BrowserProfiles.h>
#include <baselib/httpclient/impersonation/FidelityReport.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <algorithm>
#include <string>
#include <vector>

#include <utests/baselib/HttpClientSessionTlsTestUtils.h>
#include <utests/baselib/TlsWirePeer.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * A browser profile which a program has changed, and what the report says of a request which is not the profile's -
 * finding 31 and nit N22 of notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-34 of
 * notes/plans/http2-full-review-implementation-plan.md
 */

namespace utest
{
    namespace profilerules
    {
        using bl::httpclient::impersonation::BrowserProfile;
        using bl::httpclient::impersonation::BrowserProfiles;
        using bl::httpclient::impersonation::FidelityReport;

        /**
         * @brief What the report of an answered request says beside what the profile says of itself
         */

        inline auto ownDeviations(
            SAA_in          const bl::om::ObjPtr< sessiontls::TlsSessionImpl >&  session,
            SAA_in          const bl::httpclient::ClientRequest&                request,
            SAA_in          const BrowserProfile&                               profile
            )
            -> std::vector< std::string >
        {
            const auto task = sessiontls::runRequest( session, request );

            UTF_REQUIRE_EQUAL( task -> response().status(), 200U );

            const auto report = bl::om::tryQI< FidelityReport >( task -> response().impersonationReport() );

            UTF_REQUIRE( report );

            std::vector< std::string > result;

            const auto& known = profile.deviations;

            for( const auto& deviation : report -> parts().deviations )
            {
                if( known.end() == std::find( known.begin(), known.end(), deviation ) )
                {
                    result.push_back( deviation );
                }
            }

            return result;
        }

    } // profilerules

} // utest

/**
 * @brief A profile whose HTTP/2 or header layer breaks a rule is refused, and the session goes on with the one which it
 * has
 */

UTF_AUTO_TEST_CASE( ClientSession_ACodeBuiltBrowserProfileIsCheckedTests )
{
    using namespace bl;
    using namespace utest::profilerules;

    const auto firefox = BrowserProfiles::get( "firefox" );

    const auto session = utest::sessiontls::makeSession();

    session -> profile( firefox );

    auto withoutPath = BrowserProfiles::get( "chrome" );

    withoutPath.http2.pseudoHeaderOrder.pop_back();

    UTF_REQUIRE_EQUAL( withoutPath.http2.pseudoHeaderOrder.size(), 3U );

    UTF_CHECK_THROW( session -> profile( withoutPath ), UnexpectedException );

    auto withCookie = BrowserProfiles::get( "chrome" );

    httpclient::ProfileHeader cookie;

    cookie.name = "cookie";
    cookie.value = "a=b";

    withCookie.headers.byRequestKind[ httpclient::HttpRequestKind::Fetch ].defaultHeaders.push_back( cookie );

    UTF_CHECK_THROW( session -> profile( withCookie ), ArgumentException );

    UTF_REQUIRE( session -> browserProfile() );
    UTF_CHECK_EQUAL( session -> browserProfile() -> id, firefox.id );

    session -> dispose();
}

/**
 * @brief The report names the profile's defaults which went out with another value than the profile's, since the caller
 * gave one, and an ALPN offer which the profile does not have
 */

UTF_AUTO_TEST_CASE( ProfileFidelity_ReplacedDefaultsAreNamedTests )
{
    using namespace bl;
    using namespace utest::profilerules;

    utest::sessionprofile::WirePeer peer( std::vector< std::string >{ "h2", "http/1.1" } );
    utest::sessionprofile::WirePeer http1Peer( std::vector< std::string >{ "http/1.1" } );

    httpclient::ClientSessionConfig config;

    config.isStrictContentEncoding = true;
    config.poolPolicy.ridePreface = false;

    const auto session = utest::sessiontls::makeSession( std::move( config ) );

    auto profile = BrowserProfiles::get( "chrome" );

    session -> profile( profile );

    const auto chkReported = [ & ](
        SAA_in          const httpclient::ClientRequest&                        request,
        SAA_in          const std::vector< std::string >&                       expected
        )
        -> void
    {
        const auto actual = ownDeviations( session, request, profile );

        UTF_CHECK_EQUAL_COLLECTIONS( actual.begin(), actual.end(), expected.begin(), expected.end() );
    };

    chkReported( utest::sessiontls::makeRequest( peer.port() ), {} );

    auto request = utest::sessiontls::makeRequest( peer.port() );

    request.kind( httpclient::HttpRequestKind::Navigation );
    request.headers().append( "User-Agent", "a program" );
    request.headers().append( "Accept", "*/*" );
    request.headers().append( "X-Own", "1" );

    /*
     * In the profile's order. A Host is the URL's authority in any case, and is none of them
     */

    request.headers().append( "Host", "localhost:" + std::to_string( peer.port() ) );

    chkReported( request, { "headers: the caller's own user-agent and accept replaced the profile's" } );

    /*
     * A field with the value which would have gone out anyway has replaced nothing. A connection field goes out over
     * HTTP/1.1 only
     */

    const auto alike = []( SAA_in const unsigned short port ) -> httpclient::ClientRequest
    {
        auto result = utest::sessiontls::makeRequest( port );

        result.headers().append( "Accept", "*/*" );
        result.headers().append( "Accept-Language", "en-US,en;q=0.9" );
        result.headers().append( "Connection", "close" );

        return result;
    };

    chkReported( alike( peer.port() ), {} );

    chkReported(
        alike( http1Peer.port() ),
        {
            "http2: the connection fell back to HTTP/1.1, so the profile's HTTP/2 layer was not used",
            "headers: the caller's own connection replaced the profile's",
        }
        );

    /*
     * What would have gone out is one field, and for a name which the session computes the computed value: here
     * other languages, and the 'cross-site' of this initiator
     */

    session -> acceptLanguages( std::vector< std::string >{ "fr-CA", "fr" } );

    auto other = alike( peer.port() );

    other.initiatorOrigin( std::string( "https://example.com" ) );
    other.headers().append( "Sec-Fetch-Site", "cross-site" );
    other.headers().append( "Accept", "*/*" );

    chkReported( other, { "headers: the caller's own accept and accept-language replaced the profile's" } );

    /*
     * Where a program replaced the header layer, its defaults are not the profile's
     */

    httpclient::HeaderProfile headers;
    httpclient::ProfileHeader accept;

    accept.name = "accept";
    accept.value = "text/plain";

    headers.byRequestKind[ httpclient::HttpRequestKind::Fetch ].defaultHeaders.push_back( accept );

    session -> profile( headers );

    chkReported(
        alike( peer.port() ),
        {
            "headers: the header layer is not the profile's, which profile( HeaderProfile ) replaced, so the profile's "
            "own header deviations are not listed",
            "headers: the caller's own accept replaced the header layer's",
        }
        );

    /*
     * A body which is streamed goes over HTTP/2 alone, whatever the profile offers
     */

    profile.tls.alpnProtocols = { "http/1.1" };

    session -> profile( profile );

    auto streamed = utest::sessiontls::makeRequest( peer.port(), "/", "POST" );

    const auto body = utest::sessiontls::StringBodySource::createInstance( std::string( "hello" ) );

    streamed.bodySource(
        om::ObjPtrCopyable< httpclient::BodySource >( om::qi< httpclient::BodySource >( body ) )
        );

    chkReported(
        streamed,
        {
            "tls: the ALPN offer was h2, which the profile does not list: the session offers h2 alone for a streaming "
            "body (F11)",
        }
        );

    session -> dispose();

    UTF_CHECK_EQUAL( peer.failure(), std::string() );
    UTF_CHECK_EQUAL( http1Peer.failure(), std::string() );
}

#endif /* __UTEST_TESTSESSIONPROFILERULES_H_ */
