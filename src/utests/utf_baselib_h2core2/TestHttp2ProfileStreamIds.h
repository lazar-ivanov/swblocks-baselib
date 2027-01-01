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

#ifndef __UTEST_TESTHTTP2PROFILESTREAMIDS_H_
#define __UTEST_TESTHTTP2PROFILESTREAMIDS_H_

#include <baselib/http2/Globals.h>
#include <baselib/http2/Http2Profile.h>
#include <baselib/http2/Session.h>
#include <baselib/http2/StreamStateMachine.h>

#include <baselib/core/BaseIncludes.h>
#include <baselib/core/ErrorHandling.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <utests/baselib/Utf.h>

/*
 * Where a client's request streams start when its profile names streams of its own - CS-12, the
 * fix of L7-C's review O-2 (notes/plans/issues/l7-f-wiring-design.md 3.2 and 7, step 1)
 *
 * A profile's idle-stream PRIORITY frames name streams, 3 to 13 in Firefox's older tree, and the
 * engine used to open its requests on 1, 3, 5 and so on regardless. So a profile whose HEADERS
 * priority depends on idle stream 3 made the second request open stream 3 depending on itself,
 * which RFC 7540 section 5.3.1 makes a stream error. The engine now opens the first request above
 * every identifier the profile names, as a browser using idle priority groups does, and refuses a
 * profile naming one above http2::Globals::MAX_PROFILE_STREAM_ID
 *
 * The bytes are read back by hand, as TestHttp2Fingerprint.h's are, through its helpers: this
 * header is included after it (UtfBaselibH2Core2Main.cpp), and uses its makeRequest( ),
 * produceText( ), baseTime( ) and priority( ) rather than copies of them
 */

namespace utest
{
    namespace h2profilestreams
    {
        /**
         * @brief A HEADERS frame's stream and, when its PRIORITY flag is set, the dependency it
         * carries - the first four octets of the payload, past the pad length when PADDED is set
         * (RFC 9113 6.2)
         */

        struct HeadersSummary
        {
            std::uint32_t                                           streamId;
            bool                                                    hasPriority;
            std::uint32_t                                           dependency;
        };

        inline std::uint32_t octetIn(
            SAA_in          const std::string&                   bytes,
            SAA_in          const std::size_t                    offset
            )
        {
            return static_cast< unsigned char >( bytes[ offset ] );
        }

        inline std::uint32_t uint31At(
            SAA_in          const std::string&                   bytes,
            SAA_in          const std::size_t                    offset
            )
        {
            return
                (
                    ( octetIn( bytes, offset ) << 24 ) |
                    ( octetIn( bytes, offset + 1U ) << 16 ) |
                    ( octetIn( bytes, offset + 2U ) << 8 ) |
                    octetIn( bytes, offset + 3U )
                ) & 0x7FFFFFFFU;
        }

        inline std::vector< HeadersSummary > headersFramesOf( SAA_in const std::string& bytes )
        {
            std::vector< HeadersSummary > result;

            /*
             * A client's opening starts with the connection preface, which is not a frame
             */

            const auto& preface = bl::http2::Globals::g_connectionPreface;

            std::size_t offset = 0U == bytes.compare( 0U, preface.size(), preface ) ? preface.size() : 0U;

            while( offset + bl::http2::Globals::FRAME_HEADER_SIZE <= bytes.size() )
            {
                const auto length =
                    ( octetIn( bytes, offset ) << 16 ) |
                    ( octetIn( bytes, offset + 1U ) << 8 ) |
                    octetIn( bytes, offset + 2U );

                const auto type = octetIn( bytes, offset + 3U );
                const auto flags = octetIn( bytes, offset + 4U );
                const auto payload = offset + bl::http2::Globals::FRAME_HEADER_SIZE;

                UTF_REQUIRE( payload + length <= bytes.size() );

                if( bl::http2::Globals::FRAME_TYPE_HEADERS == type )
                {
                    HeadersSummary summary = HeadersSummary();

                    summary.streamId = uint31At( bytes, offset + 5U );
                    summary.hasPriority = 0U != ( flags & bl::http2::Globals::FRAME_FLAG_PRIORITY );

                    if( summary.hasPriority )
                    {
                        const std::size_t padLength =
                            0U != ( flags & bl::http2::Globals::FRAME_FLAG_PADDED ) ? 1U : 0U;

                        UTF_REQUIRE( padLength + 5U <= length );

                        summary.dependency = uint31At( bytes, payload + padLength );
                    }

                    result.push_back( summary );
                }

                offset = payload + length;
            }

            return result;
        }

        /**
         * @brief The idle groups of the first case - one idle stream, 3, which the HEADERS priority
         * depends on, the shape design 6.4 gives Firefox's older tree in small
         */

        inline bl::http2::Http2Profile profileWithIdleGroup()
        {
            bl::http2::Http2Profile profile;

            profile.idleStreamPriorities.push_back( utest::h2fingerprint::priority( 3U, 0U, 200U, false ) );

            profile.headersPriority.isSet = true;
            profile.headersPriority.streamDependency = 3U;
            profile.headersPriority.weight = 41U;
            profile.headersPriority.exclusive = false;

            return profile;
        }

        /**
         * @brief The first request stream a client session over the profile opens
         */

        inline std::uint32_t firstRequestStreamOf( SAA_in const bl::http2::Http2Profile& profile )
        {
            const auto now = utest::h2fingerprint::baseTime();

            bl::http2::Session session( bl::http2::StreamRole::Client, now, profile );

            ( void ) utest::h2fingerprint::produceText( session, now );

            return session.submitRequest( utest::h2fingerprint::makeRequest() );
        }

    } // h2profilestreams

} // utest

/**
 * @brief The O-2 case: with idle stream 3 and a HEADERS dependency of 3, every request opens above
 * stream 3 and depends on it, and none depends on itself
 *
 * Red before CS-12, and deterministically so: the engine allocated 1 and then 3, so the second
 * request's HEADERS went out on stream 3 depending on 3 - which the characterization run at the
 * parent recorded (logs/l7/cs12/), and which this case would read as its first assertion failing
 */

UTF_AUTO_TEST_CASE( Http2ProfileStreamIds_RequestsOpenAboveTheIdleStreamsTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::h2profilestreams;

    const auto now = utest::h2fingerprint::baseTime();

    Session session( StreamRole::Client, now, profileWithIdleGroup() );

    const auto opening = utest::h2fingerprint::produceText( session, now );

    UTF_REQUIRE( headersFramesOf( opening ).empty() );

    const auto first = session.submitRequest( utest::h2fingerprint::makeRequest() );
    const auto second = session.submitRequest( utest::h2fingerprint::makeRequest() );
    const auto third = session.submitRequest( utest::h2fingerprint::makeRequest() );

    UTF_REQUIRE_EQUAL( first, 5U );
    UTF_REQUIRE_EQUAL( second, 7U );
    UTF_REQUIRE_EQUAL( third, 9U );

    const auto requests = headersFramesOf( utest::h2fingerprint::produceText( session, now ) );

    UTF_REQUIRE_EQUAL( requests.size(), 3U );

    for( std::size_t i = 0U; i < requests.size(); ++i )
    {
        UTF_REQUIRE_EQUAL( requests[ i ].streamId, 5U + 2U * static_cast< std::uint32_t >( i ) );
        UTF_REQUIRE( requests[ i ].hasPriority );
        UTF_REQUIRE_EQUAL( requests[ i ].dependency, 3U );
        UTF_REQUIRE( requests[ i ].dependency != requests[ i ].streamId );
    }
}

/**
 * @brief Every identifier the profile names counts, a profile built in code included: the idle
 * streams' dependencies, and a HEADERS dependency which names no idle stream, which the loader
 * refuses but a typed profile can carry (BrowserProfile is a plain struct)
 *
 * Red before CS-12: the first request was stream 1 in every one of these
 */

UTF_AUTO_TEST_CASE( Http2ProfileStreamIds_EveryNamedIdentifierCountsTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::h2profilestreams;

    /*
     * A HEADERS dependency above the idle streams: the first request opens above it, where before
     * the fifth request would have opened stream 9 depending on itself
     */

    {
        auto profile = profileWithIdleGroup();

        profile.headersPriority.streamDependency = 9U;

        UTF_REQUIRE_EQUAL( firstRequestStreamOf( profile ), 11U );
    }

    /*
     * An idle stream's dependency above every idle stream
     */

    {
        auto profile = profileWithIdleGroup();

        profile.idleStreamPriorities.push_back( utest::h2fingerprint::priority( 5U, 12U, 0U, false ) );

        UTF_REQUIRE_EQUAL( firstRequestStreamOf( profile ), 13U );
    }

    /*
     * The old Firefox tree as TestHttp2Fingerprint.h writes it, 3 to 11 with two dependencies
     * inside it: its first request is 13
     */

    {
        Http2Profile profile;

        profile.idleStreamPriorities.push_back( utest::h2fingerprint::priority( 3U, 0U, 200U, false ) );
        profile.idleStreamPriorities.push_back( utest::h2fingerprint::priority( 5U, 0U, 100U, false ) );
        profile.idleStreamPriorities.push_back( utest::h2fingerprint::priority( 7U, 0U, 0U, false ) );
        profile.idleStreamPriorities.push_back( utest::h2fingerprint::priority( 9U, 7U, 0U, false ) );
        profile.idleStreamPriorities.push_back( utest::h2fingerprint::priority( 11U, 3U, 0U, false ) );

        UTF_REQUIRE_EQUAL( firstRequestStreamOf( profile ), 13U );
    }

    /*
     * An even identifier is counted too: the first request is the next odd one above it
     */

    {
        Http2Profile profile;

        profile.idleStreamPriorities.push_back( utest::h2fingerprint::priority( 8U, 0U, 0U, false ) );

        UTF_REQUIRE_EQUAL( firstRequestStreamOf( profile ), 9U );
    }

    /*
     * A HEADERS dependency which is not sent does not count: with isSet false the frame carries no
     * priority fields at all, so nothing can depend on itself
     */

    {
        Http2Profile profile;

        profile.headersPriority.isSet = false;
        profile.headersPriority.streamDependency = 1000U;

        UTF_REQUIRE_EQUAL( firstRequestStreamOf( profile ), 1U );
    }
}

/**
 * @brief A profile which names no stream keeps stream 1, so nothing moves for the profiles every
 * existing case and every cited source uses: none, and the Chrome shape, an exclusive dependency
 * on stream 0
 */

UTF_AUTO_TEST_CASE( Http2ProfileStreamIds_ProfilesWithoutIdleStreamsStartAtOneTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::h2profilestreams;

    UTF_REQUIRE_EQUAL( firstRequestStreamOf( Http2Profile() ), 1U );

    Http2Profile chrome;

    chrome.headersPriority.isSet = true;
    chrome.headersPriority.streamDependency = 0U;
    chrome.headersPriority.weight = 255U;
    chrome.headersPriority.exclusive = true;

    UTF_REQUIRE_EQUAL( firstRequestStreamOf( chrome ), 1U );
}

/**
 * @brief The bound: 255 is accepted, and any identifier above it a client profile names refuses the
 * session - a programming error, as a client profile which advertises push is (TestSession.h)
 */

UTF_AUTO_TEST_CASE( Http2ProfileStreamIds_TheBoundIsEnforcedTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::h2profilestreams;

    UTF_REQUIRE_EQUAL( static_cast< std::uint32_t >( Globals::MAX_PROFILE_STREAM_ID ), 255U );

    {
        Http2Profile profile;

        profile.idleStreamPriorities.push_back( utest::h2fingerprint::priority( 255U, 0U, 0U, false ) );

        UTF_REQUIRE_EQUAL( firstRequestStreamOf( profile ), 257U );
    }

    const auto now = utest::h2fingerprint::baseTime();

    {
        Http2Profile profile;

        profile.idleStreamPriorities.push_back( utest::h2fingerprint::priority( 256U, 0U, 0U, false ) );

        UTF_REQUIRE_THROW_MESSAGE(
            Session( StreamRole::Client, now, profile ),
            UnexpectedException,
            "An HTTP/2 client profile names stream 256, above the highest a profile may name, 255"
            );
    }

    {
        Http2Profile profile;

        profile.idleStreamPriorities.push_back( utest::h2fingerprint::priority( 3U, 256U, 0U, false ) );

        UTF_REQUIRE_THROW_MESSAGE(
            Session( StreamRole::Client, now, profile ),
            UnexpectedException,
            "An HTTP/2 client profile names stream 256, above the highest a profile may name, 255"
            );
    }

    {
        Http2Profile profile;

        profile.headersPriority.isSet = true;
        profile.headersPriority.streamDependency = 2147483647U;

        UTF_REQUIRE_THROW_MESSAGE(
            Session( StreamRole::Client, now, profile ),
            UnexpectedException,
            "An HTTP/2 client profile names stream 2147483647, above the highest a profile may name, 255"
            );
    }
}

/**
 * @brief The registry's half: the first identifier above, with the side's own parity, only before
 * the first local stream, and never past the largest identifier
 */

UTF_AUTO_TEST_CASE( Http2ProfileStreamIds_RegistryOpensAboveAnIdentifierTests )
{
    using namespace bl;
    using namespace bl::http2;

    {
        StreamRegistry client( StreamRole::Client );

        client.openLocalStreamsAbove( 0U );
        UTF_REQUIRE_EQUAL( client.nextLocalStreamId(), 1U );

        client.openLocalStreamsAbove( 13U );
        UTF_REQUIRE_EQUAL( client.nextLocalStreamId(), 15U );
    }

    {
        StreamRegistry client( StreamRole::Client );

        client.openLocalStreamsAbove( 14U );
        UTF_REQUIRE_EQUAL( client.nextLocalStreamId(), 15U );

        UTF_REQUIRE_EQUAL( client.openLocalStream().streamId(), 15U );
        UTF_REQUIRE_EQUAL( client.nextLocalStreamId(), 17U );

        UTF_REQUIRE_THROW_MESSAGE(
            client.openLocalStreamsAbove( 21U ),
            UnexpectedException,
            "Local stream identifiers can be moved only once, before the first local stream is opened"
            );
    }

    /*
     * Once: a second move is refused too, though no stream was opened, while a call which moves
     * nothing - an identifier below the first - leaves the one move to come
     */

    {
        StreamRegistry client( StreamRole::Client );

        client.openLocalStreamsAbove( 0U );
        client.openLocalStreamsAbove( 13U );

        UTF_REQUIRE_THROW_MESSAGE(
            client.openLocalStreamsAbove( 21U ),
            UnexpectedException,
            "Local stream identifiers can be moved only once, before the first local stream is opened"
            );

        UTF_REQUIRE_EQUAL( client.nextLocalStreamId(), 15U );
    }

    {
        StreamRegistry server( StreamRole::Server );

        server.openLocalStreamsAbove( 1U );
        UTF_REQUIRE_EQUAL( server.nextLocalStreamId(), 2U );

        server.openLocalStreamsAbove( 13U );
        UTF_REQUIRE_EQUAL( server.nextLocalStreamId(), 14U );
    }

    /*
     * At the top of the identifier space: a client's last identifier is 2^31-1 itself, and a server
     * has none above 2^31-2
     */

    {
        StreamRegistry client( StreamRole::Client );

        client.openLocalStreamsAbove( Globals::MAX_STREAM_ID - 1U );
        UTF_REQUIRE_EQUAL( client.nextLocalStreamId(), static_cast< std::uint32_t >( Globals::MAX_STREAM_ID ) );
        UTF_REQUIRE_EQUAL( client.remainingLocalStreams(), 1U );
    }

    {
        StreamRegistry server( StreamRole::Server );

        UTF_REQUIRE_THROW_MESSAGE(
            server.openLocalStreamsAbove( Globals::MAX_STREAM_ID - 1U ),
            UnexpectedException,
            "Stream identifier 2147483646 leaves no local stream identifier above it"
            );

        UTF_REQUIRE_EQUAL( server.nextLocalStreamId(), 2U );
    }
}

/**
 * @brief A peer's frame on an identifier the reservation skipped: refused as unopened while this side
 * has opened no stream, since every one of its identifiers is still idle (RFC 9113 5.1), and ignored
 * as closed once it has, since opening a higher identifier closed them (5.1.1)
 */

UTF_AUTO_TEST_CASE( Http2ProfileStreamIds_FramesOnSkippedIdentifiersTests )
{
    using namespace bl;
    using namespace bl::http2;

    static constexpr auto none = static_cast< std::uint8_t >( Globals::FRAME_FLAG_NONE );

    const auto now = utest::h2fingerprint::baseTime();

    StreamRegistry client( StreamRole::Client );

    client.openLocalStreamsAbove( 11U );

    UTF_REQUIRE_THROW_MESSAGE(
        client.onFrameReceived( 3U, Globals::FRAME_TYPE_DATA, none, 8, now ),
        Http2ProtocolException,
        "a frame arrived on a stream identifier we have not opened"
        );

    UTF_REQUIRE_EQUAL( client.openLocalStream().streamId(), 13U );

    const auto result = client.onFrameReceived( 3U, Globals::FRAME_TYPE_DATA, none, 8, now );

    UTF_REQUIRE( ! result.isKnownStream );
    UTF_REQUIRE( FrameDisposition::Ignored == result.disposition );
    UTF_REQUIRE_EQUAL( result.connectionWindowBytes, 8 );

    /*
     * Above the next identifier a frame is refused, as it always was
     */

    UTF_REQUIRE_THROW_MESSAGE(
        client.onFrameReceived( 15U, Globals::FRAME_TYPE_DATA, none, 8, now ),
        Http2ProtocolException,
        "a frame arrived on a stream identifier we have not opened"
        );
}

#endif /* __UTEST_TESTHTTP2PROFILESTREAMIDS_H_ */
