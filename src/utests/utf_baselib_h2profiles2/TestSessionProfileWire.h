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

#ifndef __UTEST_TESTSESSIONPROFILEWIRE_H_
#define __UTEST_TESTSESSIONPROFILEWIRE_H_

#include <baselib/httpclient/ClientSession.h>

#include <baselib/http2/Globals.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <utests/baselib/HttpClientSessionTlsTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * A browser profile's TLS and HTTP/2 layers on the connections a session opens, observed at a
 * loopback peer - the L7-F note (notes/plans/issues/l7-f-wiring-design.md), 3.0 to 3.4
 *
 * The peer is TestSessionProfileHelpers.h's WirePeer: the ClientHello says which context a
 * connection was built on and what it offered, and the connection's first frames say which HTTP/2
 * layer its engine runs. The profile is makeBrowserProfile( )'s, whose every layer is told apart
 * from the defaults by something those two show.
 */

namespace utest
{
    namespace sessionprofilewire
    {
        typedef std::vector< std::uint16_t >                                    suites_t;

        /**
         * @brief The TLS 1.3 suites makeBrowserProfile( ) names, in its order - OpenSSL's own is
         * 1302, 1303, 1301
         */

        inline auto profileSuites() -> suites_t
        {
            suites_t suites;

            suites.push_back( 0x1303U );
            suites.push_back( 0x1301U );
            suites.push_back( 0x1302U );

            return suites;
        }

        /**
         * @brief The SETTINGS a connection's engine sends for a profile: the profile's own, with
         * ENABLE_PUSH = 0 appended when the profile does not carry it (http2::Session, D11)
         */

        inline auto expectedSettingsOf( SAA_in const bl::http2::Http2Profile& profile ) -> std::string
        {
            auto settings = profile.settings;

            bool hasEnablePush = false;

            for( std::size_t i = 0U; i < settings.size(); ++i )
            {
                hasEnablePush = hasEnablePush || bl::http2::Globals::SETTINGS_ENABLE_PUSH == settings[ i ].id;
            }

            if( ! hasEnablePush )
            {
                settings.push_back( sessionprofile::makeSetting( bl::http2::Globals::SETTINGS_ENABLE_PUSH, 0U ) );
            }

            return sessionprofile::settingsText( settings );
        }

        inline auto settingsSent( SAA_in const sessionprofile::WireConnection& connection ) -> std::string
        {
            const auto* const frame = sessionprofile::firstFrameOf( connection, sessionprofile::WirePeer::FRAME_SETTINGS );

            UTF_REQUIRE( frame );

            return sessionprofile::settingsText( *frame );
        }

    } // sessionprofilewire

} // utest

/**
 * @brief A profile's context, ALPN offer and HTTP/2 preface reach the connection - and an
 * unprofiled session's connection carries none of them (the note, 3.1, 3.2 and 3.4), but the
 * receive windows CS-21 makes every unprofiled connection's default, or the protocol's own when
 * its session's configuration empties the HTTP/2 layer
 */

UTF_AUTO_TEST_CASE( ClientSessionTls_BrowserProfileReachesTheConnectionTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::sessionprofile;
    using namespace utest::sessionprofilewire;

    const auto profile = makeBrowserProfile( "p" );

    WirePeer peer( listOf( "h2", "http/1.1" ) );
    WirePeer plainPeer( listOf( "h2", "http/1.1" ) );
    WirePeer emptyPeer( listOf( "h2", "http/1.1" ) );

    httpclient::ClientSessionConfig emptyConfig;

    emptyConfig.http2Config.profile = http2::Http2Profile();

    const auto session = sessiontls::makeSession();
    const auto plain = sessiontls::makeSession();
    const auto empty = sessiontls::makeSession( std::move( emptyConfig ) );

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
            plain -> dispose();
            empty -> dispose();
        },
        "utest::sessionprofilewire::ClientSessionTls_BrowserProfileReachesTheConnectionTests"
        );

    session -> profile( profile );

    const auto task = sessiontls::runRequest( session, sessiontls::makeRequest( peer.port(), "/reach" ) );

    UTF_REQUIRE_EQUAL( task -> response().status(), 200U );
    UTF_REQUIRE_EQUAL( task -> response().negotiatedAlpn(), std::string( "h2" ) );

    const auto plainTask = sessiontls::runRequest( plain, sessiontls::makeRequest( plainPeer.port(), "/plain" ) );

    UTF_REQUIRE_EQUAL( plainTask -> response().status(), 200U );

    const auto emptyTask = sessiontls::runRequest( empty, sessiontls::makeRequest( emptyPeer.port(), "/empty" ) );

    UTF_REQUIRE_EQUAL( emptyTask -> response().status(), 200U );

    waitForAnsweredOf( peer, 1U );
    waitForAnsweredOf( plainPeer, 1U );
    waitForAnsweredOf( emptyPeer, 1U );

    const auto connections = peer.connections();
    const auto plainConnections = plainPeer.connections();
    const auto emptyConnections = emptyPeer.connections();

    UTF_REQUIRE_EQUAL( connections.size(), 1U );
    UTF_REQUIRE_EQUAL( plainConnections.size(), 1U );
    UTF_REQUIRE_EQUAL( emptyConnections.size(), 1U );

    /*
     * THE TLS LAYER: the profile's TLS 1.3 suites in the profile's order, which the global
     * context does not send, and the profile's ALPN list
     */

    const auto hello = parseHello( connections[ 0 ] );
    const auto plainHello = parseHello( plainConnections[ 0 ] );

    UTF_REQUIRE( tls13SuitesOf( hello ) == profileSuites() );
    UTF_REQUIRE( tls13SuitesOf( plainHello ) != profileSuites() );

    UTF_REQUIRE( hello.alpnProtocols == listOf( "h2", "http/1.1" ) );

    /*
     * THE HTTP/2 LAYER: the profile's SETTINGS in its order, and its connection WINDOW_UPDATE -
     * where the unprofiled session sends the session's own
     */

    UTF_REQUIRE_EQUAL( settingsSent( connections[ 0 ] ), std::string( "1=65536,2=0,4=6291456,6=262144" ) );
    UTF_REQUIRE_EQUAL( settingsSent( connections[ 0 ] ), expectedSettingsOf( profile.http2 ) );

    UTF_REQUIRE_EQUAL( settingsSent( plainConnections[ 0 ] ), expectedSettingsOf( plain -> config().http2Config.profile ) );
    UTF_REQUIRE( settingsSent( plainConnections[ 0 ] ) != settingsSent( connections[ 0 ] ) );

    const auto* const update = firstFrameOf( connections[ 0 ], WirePeer::FRAME_WINDOW_UPDATE );

    UTF_REQUIRE( update );
    UTF_REQUIRE_EQUAL( update -> streamId.value(), 0U );
    UTF_REQUIRE_EQUAL( uint32At( update -> payload, 0U ) & 0x7FFFFFFFU, 15663105U );

    /*
     * CS-21 - THE UNPROFILED SESSION'S OWN LAYER IS Http2ConnectionConfig::defaultProfile( ):
     * Chrome's stream window alone in its SETTINGS, the engine's ENABLE_PUSH of zero after it, and
     * the connection WINDOW_UPDATE which opens the connection window to 15 MiB. A session whose
     * configuration empties the layer advertises the protocol's windows: ENABLE_PUSH alone, and no
     * WINDOW_UPDATE at all, since the response carries no body to replenish
     */

    UTF_REQUIRE_EQUAL( settingsSent( plainConnections[ 0 ] ), std::string( "4=6291456,2=0" ) );

    const auto* const plainUpdate = firstFrameOf( plainConnections[ 0 ], WirePeer::FRAME_WINDOW_UPDATE );

    UTF_REQUIRE( plainUpdate );
    UTF_REQUIRE_EQUAL( plainUpdate -> streamId.value(), 0U );
    UTF_REQUIRE_EQUAL( uint32At( plainUpdate -> payload, 0U ) & 0x7FFFFFFFU, 15663105U );

    UTF_REQUIRE_EQUAL( settingsSent( emptyConnections[ 0 ] ), std::string( "2=0" ) );
    UTF_REQUIRE( nullptr == firstFrameOf( emptyConnections[ 0 ], WirePeer::FRAME_WINDOW_UPDATE ) );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
    UTF_REQUIRE_EQUAL( plainPeer.failure(), std::string() );
    UTF_REQUIRE_EQUAL( emptyPeer.failure(), std::string() );
}

/**
 * @brief A connection never offers an id its session's offer lacks: on a session which offers h2
 * alone the profile's list is narrowed to h2, and on a negotiating session the h2-only key keeps
 * its h2-only offer whatever the profile's list (the note, 3.4, its Q3 (B))
 */

UTF_AUTO_TEST_CASE( ClientSessionTls_ProfileOfferIsNarrowedToTheSessionsTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::sessionprofile;
    using namespace utest::sessionprofilewire;

    /*
     * A session whose own offer is h2 alone, and a profile which offers both
     */

    {
        WirePeer peer( listOf( "h2", "http/1.1" ) );

        const auto session = sessiontls::makeSession( configOffering( listOf( "h2" ) ) );

        BL_SCOPE_EXIT_WARN_ON_FAILURE(
            {
                session -> dispose();
            },
            "utest::sessionprofilewire::ClientSessionTls_ProfileOfferIsNarrowedToTheSessionsTests"
            );

        session -> profile( makeBrowserProfile( "p" ) );

        const auto task = sessiontls::runRequest( session, sessiontls::makeRequest( peer.port(), "/narrowed" ) );

        UTF_REQUIRE_EQUAL( task -> response().status(), 200U );

        waitForAnsweredOf( peer, 1U );

        const auto connections = peer.connections();

        UTF_REQUIRE_EQUAL( connections.size(), 1U );

        const auto hello = parseHello( connections[ 0 ] );

        UTF_REQUIRE( hello.alpnProtocols == listOf( "h2" ) );

        /*
         * The TLS layer is still the profile's: only the offer is narrowed
         */

        UTF_REQUIRE( tls13SuitesOf( hello ) == profileSuites() );
    }

    /*
     * A negotiating session, and a profile whose list puts http/1.1 first: an ordinary request's
     * connection offers the profile's list in the profile's order, and a streaming upload's - the
     * h2-only key's - offers h2 alone
     */

    {
        WirePeer peer( listOf( "h2", "http/1.1" ) );

        const auto session = sessiontls::makeSession();

        BL_SCOPE_EXIT_WARN_ON_FAILURE(
            {
                session -> dispose();
            },
            "utest::sessionprofilewire::ClientSessionTls_ProfileOfferIsNarrowedToTheSessionsTests"
            );

        auto profile = makeBrowserProfile( "p" );

        profile.tls.alpnProtocols = listOf( "http/1.1", "h2" );

        session -> profile( profile );

        const auto ordinary = sessiontls::runRequest( session, sessiontls::makeRequest( peer.port(), "/ordinary" ) );

        UTF_REQUIRE_EQUAL( ordinary -> response().status(), 200U );

        auto streaming = sessiontls::makeRequest( peer.port(), "/streamed", "PUT" );

        streaming.bodySource(
            om::ObjPtrCopyable< httpclient::BodySource >(
                om::qi< httpclient::BodySource >(
                    sessiontls::StringBodySource::createInstance( std::string( "streamed-payload" ) )
                    )
                )
            );

        const auto streamed = sessiontls::runRequest( session, streaming );

        UTF_REQUIRE_EQUAL( streamed -> response().status(), 200U );

        waitForAnsweredOf( peer, 2U );

        const auto connections = peer.connections();

        UTF_REQUIRE_EQUAL( connections.size(), 2U );

        UTF_REQUIRE( parseHello( connections[ 0 ] ).alpnProtocols == listOf( "http/1.1", "h2" ) );
        UTF_REQUIRE( parseHello( connections[ 1 ] ).alpnProtocols == listOf( "h2" ) );

        /*
         * Both on the profile's TLS layer and its HTTP/2 layer - the h2-only key names the same
         * entries, with its marker taken off for the HTTP/2 one
         */

        UTF_REQUIRE( tls13SuitesOf( parseHello( connections[ 1 ] ) ) == profileSuites() );
        UTF_REQUIRE_EQUAL( settingsSent( connections[ 1 ] ), expectedSettingsOf( profile.http2 ) );

        UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
    }
}

/**
 * @brief A connection gets the layers its request was planned under: a request planned before the
 * session moved to another profile, or before it had one, still gets those - the key's ids are
 * what is resolved, and an id the registry does not hold is the session's own configuration (the
 * note, 3.0 and 3.2)
 */

UTF_AUTO_TEST_CASE( ClientSessionTls_ConnectionGetsTheLayersItsRequestWasPlannedUnderTests )
{
    using namespace bl;
    using namespace utest;
    using namespace utest::sessionprofile;
    using namespace utest::sessionprofilewire;

    WirePeer peer( listOf( "h2", "http/1.1" ) );

    /*
     * The session's own configuration, with ids of its own that no registry holds and an HTTP/2
     * layer of its own
     */

    httpclient::ClientSessionConfig config;

    config.tlsProfileId = "own-tls";
    config.http2ProfileId = "own-h2";

    config.http2Config.profile.settings.push_back( makeSetting( http2::Globals::SETTINGS_MAX_CONCURRENT_STREAMS, 77U ) );

    const auto session = sessiontls::makeSession( config );

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "utest::sessionprofilewire::ClientSessionTls_ConnectionGetsTheLayersItsRequestWasPlannedUnderTests"
        );

    const auto underOwn = session -> createRequestTask( sessiontls::makeRequest( peer.port(), "/own" ) );

    /*
     * Two profiles under one id, with one TLS layer and two HTTP/2 layers
     */

    const auto first = makeBrowserProfile( "p" );

    auto second = makeBrowserProfile( "p" );

    second.http2.settings[ 2 ] = makeSetting( http2::Globals::SETTINGS_INITIAL_WINDOW_SIZE, 131072U );

    session -> profile( first );

    const auto underFirst = session -> createRequestTask( sessiontls::makeRequest( peer.port(), "/first" ) );

    session -> profile( second );

    /*
     * Checked, not required: what decides the case is what each connection carries, below
     */

    UTF_CHECK_EQUAL( session -> config().tlsProfileId, std::string( "p#1" ) );
    UTF_CHECK_EQUAL( session -> config().http2ProfileId, std::string( "p#2" ) );

    const auto underSecond = session -> createRequestTask( sessiontls::makeRequest( peer.port(), "/second" ) );

    /*
     * Run after the session has moved, in this order - one connection each, since the three keys
     * differ, and the peer sees them in the order they ran
     */

    sessiontls::runSessionTask( om::qi< tasks::Task >( underFirst ) );
    sessiontls::requireTaskSucceeded( om::qi< tasks::Task >( underFirst ) );

    sessiontls::runSessionTask( om::qi< tasks::Task >( underOwn ) );
    sessiontls::requireTaskSucceeded( om::qi< tasks::Task >( underOwn ) );

    sessiontls::runSessionTask( om::qi< tasks::Task >( underSecond ) );
    sessiontls::requireTaskSucceeded( om::qi< tasks::Task >( underSecond ) );

    waitForAnsweredOf( peer, 3U );

    const auto connections = peer.connections();

    UTF_REQUIRE_EQUAL( connections.size(), 3U );

    /*
     * The first profile's HTTP/2 layer for the request planned under it, though the session had
     * moved to the second before it ran; the session's own for the request planned before any
     * profile, on the global context; the second's for the last
     */

    UTF_REQUIRE_EQUAL( settingsSent( connections[ 0 ] ), expectedSettingsOf( first.http2 ) );
    UTF_REQUIRE_EQUAL( settingsSent( connections[ 1 ] ), expectedSettingsOf( config.http2Config.profile ) );
    UTF_REQUIRE_EQUAL( settingsSent( connections[ 2 ] ), expectedSettingsOf( second.http2 ) );

    UTF_REQUIRE( expectedSettingsOf( first.http2 ) != expectedSettingsOf( second.http2 ) );

    UTF_REQUIRE( tls13SuitesOf( parseHello( connections[ 0 ] ) ) == profileSuites() );
    UTF_REQUIRE( tls13SuitesOf( parseHello( connections[ 1 ] ) ) != profileSuites() );
    UTF_REQUIRE( tls13SuitesOf( parseHello( connections[ 2 ] ) ) == profileSuites() );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
}

#endif /* __UTEST_TESTSESSIONPROFILEWIRE_H_ */
