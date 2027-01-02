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

#ifndef __UTEST_TESTSESSIONHEADERWIRE_H_
#define __UTEST_TESTSESSIONHEADERWIRE_H_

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
 * A session's request headers on the wire, through APIs which predate L7-F - the L7-F note
 * (notes/plans/issues/l7-f-wiring-design.md), 3.5, 3.7a and R1-11
 *
 * These cases use profile( HeaderProfile ) and the redirect policy and nothing else, so they build
 * against the code before the unit, and each is red there: the HTTP/1.1 casing was never rendered,
 * a host marker went out as its empty literal, and a caller's Host survived a cross-origin hop -
 * to the new server over HTTP/1.1, and into a refusal over HTTP/2.
 *
 * THE HTTP/1.1 CASES RUN A SESSION WHICH OFFERS http/1.1 ALONE, so that nothing rides the preface.
 * On a negotiating session a new connection's first request is dispatched as an HTTP/2 rider, and
 * the HTTP/2 driver's own check refuses a Host which names another authority before the ALPN
 * answer sends the request to HTTP/1.1 - which is how the HTTP/1.1 hop failed, rather than reached
 * the next server, when these cases were first run against the code before the unit.
 */

namespace utest
{
    namespace sessionheaderwire
    {
        /**
         * @brief Every request head an HTTP/1.1 wire peer read, over all its connections, in the
         * order they were read - the requests of a case run one after another
         */

        inline auto headsOf( SAA_in const sessionprofile::WirePeer& peer ) -> std::vector< std::string >
        {
            std::vector< std::string > heads;

            const auto connections = peer.connections();

            for( std::size_t i = 0U; i < connections.size(); ++i )
            {
                heads.insert( heads.end(), connections[ i ].heads.begin(), connections[ i ].heads.end() );
            }

            return heads;
        }

        inline auto joined( SAA_in const std::vector< std::string >& lines ) -> std::string
        {
            std::string text;

            for( std::size_t i = 0U; i < lines.size(); ++i )
            {
                text += lines[ i ];
                text += "\n";
            }

            return text;
        }

        inline auto hostLinesOf( SAA_in const std::string& head ) -> std::vector< std::string >
        {
            std::vector< std::string > hosts;

            const auto lines = sessionprofile::fieldLinesOf( head );

            for( std::size_t i = 0U; i < lines.size(); ++i )
            {
                if( 0 == bl::str::ascii::to_lower_copy( lines[ i ] ).compare( 0U, 5U, "host:" ) )
                {
                    hosts.push_back( lines[ i ] );
                }
            }

            return hosts;
        }

    } // sessionheaderwire

} // utest

/**
 * @brief Over HTTP/1.1 every name goes out in the kind's casing and in the profile's order, and a
 * host marker gets the hop's authority in its own position - without one, the driver's Host goes
 * first (the note, 3.5 and 3.7a; CS-30 of notes/plans/http2-full-review-implementation-plan.md)
 */

UTF_AUTO_TEST_CASE( ClientSessionTls_Http11CasingOrderAndHostMarkerOnTheWireTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::sessionprofile;
    using namespace utest::sessionheaderwire;

    WirePeer peer( listOf( "http/1.1" ) );

    const auto session = sessiontls::makeSession( configOffering( listOf( "http/1.1" ) ) );

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "utest::sessionheaderwire::ClientSessionTls_Http11CasingOrderAndHostMarkerOnTheWireTests"
        );

    httpclient::HeaderProfile profile;

    {
        /*
         * Fetch, ClientRequest's default kind: the host marker first, then two literals, and the
         * caller's own header appended - all four through the case map
         */

        httpclient::HeaderProfileForKind fetch;

        fetch.defaultHeaders.push_back( profileHeader( "host", "", true ) );
        fetch.defaultHeaders.push_back( profileHeader( "user-agent", "UA/1" ) );
        fetch.defaultHeaders.push_back( profileHeader( "accept", "*/*" ) );

        fetch.http1CaseMap[ "host" ] = "Host";
        fetch.http1CaseMap[ "user-agent" ] = "User-Agent";
        fetch.http1CaseMap[ "accept" ] = "Accept";
        fetch.http1CaseMap[ "x-caller" ] = "X-Caller";

        profile.byRequestKind[ httpclient::HttpRequestKind::Fetch ] = fetch;

        /*
         * Navigation: no host marker, and a name the map spells in a casing of its own
         */

        httpclient::HeaderProfileForKind navigation;

        navigation.defaultHeaders.push_back( profileHeader( "sec-ch-ua", "\"x\"" ) );
        navigation.defaultHeaders.push_back( profileHeader( "user-agent", "UA/2" ) );

        navigation.http1CaseMap[ "sec-ch-ua" ] = "sec-CH-UA";
        navigation.http1CaseMap[ "user-agent" ] = "User-Agent";

        profile.byRequestKind[ httpclient::HttpRequestKind::Navigation ] = navigation;
    }

    session -> profile( profile );

    auto fetchRequest = sessiontls::makeRequest( peer.port(), "/fetch" );

    fetchRequest.headers().append( std::string( "x-caller" ), std::string( "1" ) );

    const auto fetched = sessiontls::runRequest( session, fetchRequest );

    UTF_REQUIRE_EQUAL( fetched -> response().status(), 200U );
    UTF_REQUIRE_EQUAL( fetched -> response().negotiatedAlpn(), std::string( "http/1.1" ) );

    auto navigationRequest = sessiontls::makeRequest( peer.port(), "/navigate" );

    navigationRequest.kind( httpclient::HttpRequestKind::Navigation );

    const auto navigated = sessiontls::runRequest( session, navigationRequest );

    UTF_REQUIRE_EQUAL( navigated -> response().status(), 200U );

    waitForAnsweredOf( peer, 2U );

    const auto heads = headsOf( peer );

    UTF_REQUIRE_EQUAL( heads.size(), 2U );

    const auto authority = "localhost:" + utils::lexical_cast< std::string >( peer.port() );

    UTF_REQUIRE_EQUAL(
        joined( fieldLinesOf( heads[ 0 ] ) ),
        "Host: " + authority + "\n"
        "User-Agent: UA/1\n"
        "Accept: */*\n"
        "X-Caller: 1\n"
        );

    UTF_REQUIRE_EQUAL(
        joined( fieldLinesOf( heads[ 1 ] ) ),
        "Host: " + authority + "\n"
        "sec-CH-UA: \"x\"\n"
        "User-Agent: UA/2\n"
        );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
}

/**
 * @brief A caller's Host names its request's first origin, so a cross-origin hop removes it with
 * the credentials - over HTTP/1.1 the next server gets its own name, not the old one (the note,
 * 3.7a, R1-11)
 */

UTF_AUTO_TEST_CASE( ClientSessionTls_CallerHostIsDroppedOnACrossOriginHopOverHttp11Tests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::sessionprofile;
    using namespace utest::sessionheaderwire;

    WirePeer target( listOf( "http/1.1" ) );

    const auto targetUrl = urlFor( target.port(), "/moved" );

    WirePeer origin(
        listOf( "http/1.1" ),
        [ targetUrl ]( SAA_in const std::string& head ) -> std::string
        {
            BL_UNUSED( head );

            return redirectTo( targetUrl );
        }
        );

    const auto session = sessiontls::makeSession( configOffering( listOf( "http/1.1" ) ) );

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "utest::sessionheaderwire::ClientSessionTls_CallerHostIsDroppedOnACrossOriginHopOverHttp11Tests"
        );

    session -> redirectPolicy().isEnabled( true );

    const auto originAuthority = "localhost:" + utils::lexical_cast< std::string >( origin.port() );
    const auto targetAuthority = "localhost:" + utils::lexical_cast< std::string >( target.port() );

    auto request = sessiontls::makeRequest( origin.port(), "/start" );

    request.headers().append( std::string( "Host" ), cpp::copy( originAuthority ) );

    const auto task = runToEnd( session, request );

    UTF_REQUIRE_EQUAL( isFailed( task ), false );
    UTF_REQUIRE_EQUAL( task -> redirectHops(), 1U );
    UTF_REQUIRE_EQUAL( task -> response().status(), 200U );

    waitForAnsweredOf( origin, 1U );
    waitForAnsweredOf( target, 1U );

    const auto originHeads = headsOf( origin );
    const auto targetHeads = headsOf( target );

    UTF_REQUIRE_EQUAL( originHeads.size(), 1U );
    UTF_REQUIRE_EQUAL( targetHeads.size(), 1U );

    /*
     * The first server got the caller's Host; the second the driver's, for its own authority -
     * and exactly one
     */

    UTF_REQUIRE_EQUAL( joined( hostLinesOf( originHeads[ 0 ] ) ), "Host: " + originAuthority + "\n" );
    UTF_REQUIRE_EQUAL( joined( hostLinesOf( targetHeads[ 0 ] ) ), "Host: " + targetAuthority + "\n" );

    UTF_REQUIRE_EQUAL( origin.failure(), std::string() );
    UTF_REQUIRE_EQUAL( target.failure(), std::string() );
}

/**
 * @brief The same hop over HTTP/2: a Host which names another authority than its URL is refused
 * there, so the caller's Host used to fail the hop - now the next request carries none (the note,
 * 3.7a, R1-11)
 */

UTF_AUTO_TEST_CASE( ClientSessionTls_CallerHostIsDroppedOnACrossOriginHopOverHttp2Tests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::sessionprofile;

    const auto seen = std::make_shared< SeenRequests >();

    const auto target = makeRecordingPeer(
        "target",
        seen,
        []( SAA_in const std::string& path ) -> h2peer::Http2ResponseScript
        {
            BL_UNUSED( path );

            return okScript();
        }
        );

    h2driver::withPeer(
        target,
        [ & ]( SAA_in const unsigned short targetPort ) -> void
        {
            const auto targetUrl = urlFor( targetPort, "/moved" );

            const auto origin = makeRecordingPeer(
                "origin",
                seen,
                [ targetUrl ]( SAA_in const std::string& path ) -> h2peer::Http2ResponseScript
                {
                    BL_UNUSED( path );

                    return redirectScript( targetUrl );
                }
                );

            h2driver::withPeer(
                origin,
                [ & ]( SAA_in const unsigned short originPort ) -> void
                {
                    const auto session = sessiontls::makeSession();

                    BL_SCOPE_EXIT_WARN_ON_FAILURE(
                        {
                            session -> dispose();
                        },
                        "utest::sessionheaderwire::ClientSessionTls_CallerHostIsDroppedOnACrossOriginHopOverHttp2Tests"
                        );

                    session -> redirectPolicy().isEnabled( true );

                    auto request = sessiontls::makeRequest( originPort, "/start" );

                    request.headers().append(
                        std::string( "Host" ),
                        "localhost:" + utils::lexical_cast< std::string >( originPort )
                        );

                    const auto task = runToEnd( session, request );

                    if( isFailed( task ) )
                    {
                        UTF_FAIL(
                            "the redirect chain failed: " +
                            eh::diagnostic_information( om::qi< tasks::Task >( task ) -> exception() )
                            );
                    }

                    UTF_REQUIRE_EQUAL( task -> redirectHops(), 1U );
                    UTF_REQUIRE_EQUAL( task -> response().status(), 200U );

                    const auto items = seen -> items();

                    UTF_REQUIRE_EQUAL( items.size(), 2U );

                    UTF_REQUIRE_EQUAL( items[ 0 ].where, std::string( "origin" ) );
                    UTF_REQUIRE_EQUAL( items[ 1 ].where, std::string( "target" ) );

                    UTF_REQUIRE_EQUAL(
                        items[ 1 ].authority,
                        "localhost:" + utils::lexical_cast< std::string >( targetPort )
                        );

                    /*
                     * No Host on either hop: the first one's agreed with :authority and the driver
                     * dropped it (RFC 9113 8.3.1), and the second carries none at all
                     */

                    UTF_REQUIRE( valuesOf( items[ 0 ].fields, "host" ).empty() );
                    UTF_REQUIRE( valuesOf( items[ 1 ].fields, "host" ).empty() );

                    UTF_REQUIRE_EQUAL( origin -> recorder().failure(), std::string() );
                    UTF_REQUIRE_EQUAL( target -> recorder().failure(), std::string() );
                }
                );
        }
        );
}

#endif /* __UTEST_TESTSESSIONHEADERWIRE_H_ */
