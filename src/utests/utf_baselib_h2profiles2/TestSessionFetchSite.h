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

#ifndef __UTEST_TESTSESSIONFETCHSITE_H_
#define __UTEST_TESTSESSIONFETCHSITE_H_

#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/HeaderProfile.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <utests/baselib/HttpClientSessionTlsTestUtils.h>
#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * The names a session computes, on every hop of a redirect chain - the L7-F note
 * (notes/plans/issues/l7-f-wiring-design.md), 3.7 to 3.10
 *
 * sec-fetch-site is walked over the chain's URLs as Fetch Metadata 2.3 walks a request's URL list:
 * same-origin while every hop has shared the initiator's origin, same-site only for hops to the
 * host the caller declared same-site, cross-site from the first other hop for the rest of the
 * chain - even on a hop that returns to the initiator's origin. accept-language is the caller's
 * languages under the profile's ladder, host the hop's own authority, and priority the profile's
 * literal.
 *
 * The two origins of a chain are two ports on "localhost", because the client verifies the peer
 * name and the test server certificate names that host alone. They are cross-origin and, to a
 * library without a public suffix list, cross-site - which is the case D-L7-5 is about.
 */

namespace utest
{
    namespace sessionfetchsite
    {
        /**
         * @brief A browser profile whose Fetch kind marks the computed names, with a literal on
         * either side - over a TLS layer of the defaults, which every build of 3.5 can make
         */

        inline auto computingProfile() -> bl::httpclient::impersonation::BrowserProfile
        {
            using namespace bl;

            httpclient::impersonation::BrowserProfile profile;

            profile.id = "computing";
            profile.tls.alpnProtocols = sessionprofile::listOf( "h2", "http/1.1" );

            httpclient::HeaderProfileForKind kind;

            kind.defaultHeaders.push_back( sessionprofile::profileHeader( "host", "", true ) );
            kind.defaultHeaders.push_back( sessionprofile::profileHeader( "user-agent", "UA/1" ) );
            kind.defaultHeaders.push_back( sessionprofile::profileHeader( "accept-language", "en-US,en;q=0.9", true ) );
            kind.defaultHeaders.push_back( sessionprofile::profileHeader( "sec-fetch-site", "none", true ) );
            kind.defaultHeaders.push_back( sessionprofile::profileHeader( "priority", "u=1, i" ) );

            kind.http1CaseMap[ "host" ] = "Host";
            kind.http1CaseMap[ "user-agent" ] = "User-Agent";
            kind.http1CaseMap[ "accept-language" ] = "Accept-Language";
            kind.http1CaseMap[ "sec-fetch-site" ] = "Sec-Fetch-Site";

            profile.headers = sessionprofile::fetchProfileOf( kind );

            profile.headers.acceptLanguageQValues.push_back( "0.9" );
            profile.headers.acceptLanguageQValues.push_back( "0.8" );

            return profile;
        }

        inline auto languages() -> std::vector< std::string >
        {
            std::vector< std::string > result;

            result.push_back( "fr-CH" );
            result.push_back( "fr" );
            result.push_back( "en" );

            return result;
        }

        inline auto firstValueOf(
            SAA_in          const sessionprofile::SeenRequest&                  seen,
            SAA_in          const std::string&                                  name
            )
            -> std::string
        {
            const auto values = sessionprofile::valuesOf( seen.fields, name );

            return values.empty() ? std::string( "<none>" ) : values[ 0 ];
        }

        /**
         * @brief Runs a three hop chain over two HTTP/2 origins - A /first, B /second, A /third -
         * and hands back what each hop's server saw, in order
         *
         * The request is the case's, aimed at A's /first; 'prepare' gives it its initiator once
         * the ports are known
         */

        template
        <
            typename CALLABLE
        >
        inline auto runChain(
            SAA_in          const bl::om::ObjPtr< sessiontls::TlsSessionImpl >& session,
            SAA_in          const CALLABLE&                                     prepare
            )
            -> std::vector< sessionprofile::SeenRequest >
        {
            using namespace bl;
            using namespace utest::sessionprofile;

            const auto seen = std::make_shared< SeenRequests >();

            const auto ports = std::make_shared< std::vector< os::port_t > >( 2U, static_cast< os::port_t >( 0U ) );

            /*
             * Each server's responder reads the other's port from the shared slot, which is filled
             * before the first request is made
             */

            const auto originA = makeRecordingPeer(
                "A",
                seen,
                [ ports ]( SAA_in const std::string& path ) -> h2peer::Http2ResponseScript
                {
                    return
                        "/first" == path ?
                            redirectScript( urlFor( ( *ports )[ 1 ], "/second" ) ) :
                            okScript();
                }
                );

            const auto originB = makeRecordingPeer(
                "B",
                seen,
                [ ports ]( SAA_in const std::string& path ) -> h2peer::Http2ResponseScript
                {
                    BL_UNUSED( path );

                    return redirectScript( urlFor( ( *ports )[ 0 ], "/third" ) );
                }
                );

            std::vector< SeenRequest > result;

            h2driver::withPeer(
                originA,
                [ & ]( SAA_in const unsigned short portA ) -> void
                {
                    h2driver::withPeer(
                        originB,
                        [ & ]( SAA_in const unsigned short portB ) -> void
                        {
                            ( *ports )[ 0 ] = portA;
                            ( *ports )[ 1 ] = portB;

                            auto request = sessiontls::makeRequest( portA, "/first" );

                            prepare( request, portA, portB );

                            const auto task = runToEnd( session, request );

                            if( isFailed( task ) )
                            {
                                UTF_FAIL(
                                    "the redirect chain failed: " +
                                    eh::diagnostic_information( om::qi< tasks::Task >( task ) -> exception() )
                                    );
                            }

                            UTF_REQUIRE_EQUAL( task -> redirectHops(), 2U );
                            UTF_REQUIRE_EQUAL( task -> response().status(), 200U );

                            result = seen -> items();

                            UTF_REQUIRE_EQUAL( originA -> recorder().failure(), std::string() );
                            UTF_REQUIRE_EQUAL( originB -> recorder().failure(), std::string() );
                        }
                        );
                }
                );

            UTF_REQUIRE_EQUAL( result.size(), 3U );

            return result;
        }

    } // sessionfetchsite

} // utest

/**
 * @brief With an initiator, sec-fetch-site is same-origin on the hop that shares its origin, then
 * cross-site from the first hop that does not, and STAYS cross-site on a hop back to the
 * initiator's origin; accept-language is the caller's languages under the profile's ladder on
 * every hop, and priority the profile's literal (the note, 3.8 to 3.10)
 */

UTF_AUTO_TEST_CASE( ClientSessionTls_ComputedHeadersOnEveryHopTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::sessionfetchsite;

    const auto session = sessiontls::makeSession();

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "utest::sessionfetchsite::ClientSessionTls_ComputedHeadersOnEveryHopTests"
        );

    session -> redirectPolicy().isEnabled( true );
    session -> profile( computingProfile() );
    session -> acceptLanguages( languages() );

    const auto seen = runChain(
        session,
        []( SAA_inout httpclient::ClientRequest& request, SAA_in const os::port_t portA, SAA_in const os::port_t portB )
        {
            BL_UNUSED( portB );

            request.initiatorOrigin( sessionprofile::originOf( portA ) );
        }
        );

    UTF_REQUIRE_EQUAL( seen[ 0 ].where + seen[ 0 ].path, std::string( "A/first" ) );
    UTF_REQUIRE_EQUAL( seen[ 1 ].where + seen[ 1 ].path, std::string( "B/second" ) );
    UTF_REQUIRE_EQUAL( seen[ 2 ].where + seen[ 2 ].path, std::string( "A/third" ) );

    UTF_REQUIRE_EQUAL( firstValueOf( seen[ 0 ], "sec-fetch-site" ), std::string( "same-origin" ) );
    UTF_REQUIRE_EQUAL( firstValueOf( seen[ 1 ], "sec-fetch-site" ), std::string( "cross-site" ) );
    UTF_REQUIRE_EQUAL( firstValueOf( seen[ 2 ], "sec-fetch-site" ), std::string( "cross-site" ) );

    for( std::size_t i = 0U; i < seen.size(); ++i )
    {
        UTF_REQUIRE_EQUAL( firstValueOf( seen[ i ], "accept-language" ), std::string( "fr-CH,fr;q=0.9,en;q=0.8" ) );
        UTF_REQUIRE_EQUAL( firstValueOf( seen[ i ], "priority" ), std::string( "u=1, i" ) );

        /*
         * And in the profile's order on every hop. The marker's Host is the hop's authority, which
         * the HTTP/2 driver drops as agreeing with :authority (RFC 9113 8.3.1)
         */

        UTF_REQUIRE_EQUAL(
            sessionprofile::regularNamesOf( seen[ i ].fields ),
            std::string( "user-agent,accept-language,sec-fetch-site,priority" )
            );
    }
}

/**
 * @brief Without an initiator the profile's literal goes out on every hop - for a navigation the
 * user started, a browser's "none" - and without languages the profile's accept-language literal
 * (the note, 3.8 and 3.10)
 */

UTF_AUTO_TEST_CASE( ClientSessionTls_LiteralsWithNothingToComputeFromTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::sessionfetchsite;

    const auto session = sessiontls::makeSession();

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "utest::sessionfetchsite::ClientSessionTls_LiteralsWithNothingToComputeFromTests"
        );

    session -> redirectPolicy().isEnabled( true );
    session -> profile( computingProfile() );

    const auto seen = runChain(
        session,
        []( SAA_inout httpclient::ClientRequest& request, SAA_in const os::port_t portA, SAA_in const os::port_t portB )
        {
            BL_UNUSED( request );
            BL_UNUSED( portA );
            BL_UNUSED( portB );
        }
        );

    for( std::size_t i = 0U; i < seen.size(); ++i )
    {
        UTF_REQUIRE_EQUAL( firstValueOf( seen[ i ], "sec-fetch-site" ), std::string( "none" ) );
        UTF_REQUIRE_EQUAL( firstValueOf( seen[ i ], "accept-language" ), std::string( "en-US,en;q=0.9" ) );
    }
}

/**
 * @brief A caller's declaration that its target is same-site with the initiator makes a hop to
 * that host same-site, and the chain stays same-site on a hop back to the initiator's origin, as
 * Fetch's walk does; a caller's own value for the name wins over all of it (the note, 3.7, 3.10)
 */

UTF_AUTO_TEST_CASE( ClientSessionTls_SameSiteIsTheCallersDeclarationTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::sessionfetchsite;

    const auto session = sessiontls::makeSession();

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "utest::sessionfetchsite::ClientSessionTls_SameSiteIsTheCallersDeclarationTests"
        );

    session -> redirectPolicy().isEnabled( true );
    session -> profile( computingProfile() );

    /*
     * The initiator is B's origin and the request's target is A, on the same host: declared
     * same-site, the first hop is same-site; B's own origin then keeps it so; and the hop back to
     * A, the declared host, is same-site again
     */

    const auto seen = runChain(
        session,
        []( SAA_inout httpclient::ClientRequest& request, SAA_in const os::port_t portA, SAA_in const os::port_t portB )
        {
            BL_UNUSED( portA );

            request.initiatorOrigin( sessionprofile::originOf( portB ) );
            request.isSameSite( true );
        }
        );

    UTF_REQUIRE_EQUAL( firstValueOf( seen[ 0 ], "sec-fetch-site" ), std::string( "same-site" ) );
    UTF_REQUIRE_EQUAL( firstValueOf( seen[ 1 ], "sec-fetch-site" ), std::string( "same-site" ) );
    UTF_REQUIRE_EQUAL( firstValueOf( seen[ 2 ], "sec-fetch-site" ), std::string( "same-site" ) );

    /*
     * Undeclared, the same chain is cross-site from its first hop
     */

    const auto undeclared = runChain(
        session,
        []( SAA_inout httpclient::ClientRequest& request, SAA_in const os::port_t portA, SAA_in const os::port_t portB )
        {
            BL_UNUSED( portA );

            request.initiatorOrigin( sessionprofile::originOf( portB ) );
        }
        );

    UTF_REQUIRE_EQUAL( firstValueOf( undeclared[ 0 ], "sec-fetch-site" ), std::string( "cross-site" ) );
    UTF_REQUIRE_EQUAL( firstValueOf( undeclared[ 1 ], "sec-fetch-site" ), std::string( "cross-site" ) );
    UTF_REQUIRE_EQUAL( firstValueOf( undeclared[ 2 ], "sec-fetch-site" ), std::string( "cross-site" ) );

    /*
     * The caller's own value wins on every hop, initiator or not
     */

    const auto callers = runChain(
        session,
        []( SAA_inout httpclient::ClientRequest& request, SAA_in const os::port_t portA, SAA_in const os::port_t portB )
        {
            BL_UNUSED( portB );

            request.initiatorOrigin( sessionprofile::originOf( portA ) );
            request.headers().append( std::string( "sec-fetch-site" ), std::string( "same-origin" ) );
        }
        );

    for( std::size_t i = 0U; i < callers.size(); ++i )
    {
        UTF_REQUIRE_EQUAL( firstValueOf( callers[ i ], "sec-fetch-site" ), std::string( "same-origin" ) );
        UTF_REQUIRE_EQUAL( sessionprofile::valuesOf( callers[ i ].fields, "sec-fetch-site" ).size(), 1U );
    }

    /*
     * An initiator which is not an absolute URI with a host is refused at createRequestTask( )
     */

    auto request = sessiontls::makeRequest( 443U, "/refused" );

    request.initiatorOrigin( "localhost" );

    UTF_REQUIRE_THROW( session -> createRequestTask( request ), ArgumentException );
}

/**
 * @brief Over HTTP/1.1 the computed host is each hop's own authority, in the marker's position and
 * the profile's casing (the note, 3.5 and 3.7a)
 */

UTF_AUTO_TEST_CASE( ClientSessionTls_ComputedHostOnEveryHopOverHttp11Tests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::sessionprofile;
    using namespace utest::sessionfetchsite;

    WirePeer target( listOf( "http/1.1" ) );

    const auto targetUrl = urlFor( target.port(), "/second" );

    WirePeer origin(
        listOf( "http/1.1" ),
        [ targetUrl ]( SAA_in const std::string& head ) -> std::string
        {
            BL_UNUSED( head );

            return redirectTo( targetUrl );
        }
        );

    const auto session = sessiontls::makeSession();

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "utest::sessionfetchsite::ClientSessionTls_ComputedHostOnEveryHopOverHttp11Tests"
        );

    session -> redirectPolicy().isEnabled( true );
    session -> profile( computingProfile() );
    session -> acceptLanguages( languages() );

    auto request = sessiontls::makeRequest( origin.port(), "/first" );

    request.initiatorOrigin( originOf( origin.port() ) );

    const auto task = runToEnd( session, request );

    UTF_REQUIRE_EQUAL( isFailed( task ), false );
    UTF_REQUIRE_EQUAL( task -> redirectHops(), 1U );

    waitForAnsweredOf( origin, 1U );
    waitForAnsweredOf( target, 1U );

    const auto originHead = origin.connections().at( 0U ).heads.at( 0U );
    const auto targetHead = target.connections().at( 0U ).heads.at( 0U );

    const auto authorityOf = []( SAA_in const os::port_t port ) -> std::string
    {
        return "localhost:" + utils::lexical_cast< std::string >( port );
    };

    std::string originLines;
    std::string targetLines;

    for( const auto& line : fieldLinesOf( originHead ) )
    {
        originLines += line + "\n";
    }

    for( const auto& line : fieldLinesOf( targetHead ) )
    {
        targetLines += line + "\n";
    }

    UTF_REQUIRE_EQUAL(
        originLines,
        "Host: " + authorityOf( origin.port() ) + "\n"
        "User-Agent: UA/1\n"
        "Accept-Language: fr-CH,fr;q=0.9,en;q=0.8\n"
        "Sec-Fetch-Site: same-origin\n"
        "priority: u=1, i\n"
        );

    UTF_REQUIRE_EQUAL(
        targetLines,
        "Host: " + authorityOf( target.port() ) + "\n"
        "User-Agent: UA/1\n"
        "Accept-Language: fr-CH,fr;q=0.9,en;q=0.8\n"
        "Sec-Fetch-Site: cross-site\n"
        "priority: u=1, i\n"
        );

    UTF_REQUIRE_EQUAL( origin.failure(), std::string() );
    UTF_REQUIRE_EQUAL( target.failure(), std::string() );
}

#endif /* __UTEST_TESTSESSIONFETCHSITE_H_ */
