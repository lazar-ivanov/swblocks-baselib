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

#ifndef __UTEST_TESTHTTP2ERRORRAISERS_H_
#define __UTEST_TESTHTTP2ERRORRAISERS_H_

#include <baselib/http2/FlowControlWindow.h>
#include <baselib/http2/FrameCodec.h>
#include <baselib/http2/HpackDecoder.h>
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
 * The hand-written frame and HPACK writers live in the fingerprint header, and the cap's entry
 * builder in the block-bounds header - both included rather than relied on to come first
 */

#include "TestHttp2Fingerprint.h"
#include "TestHpackBlockBounds.h"

/*
 * Every raiser that renders through Globals.h, pinned - the message to the character, the
 * exception type, the error code and the stream identifier, or its absence
 *
 * WHY THIS EXISTS. The raisers are consolidated into Globals.h
 * (notes/plans/issues/http2-error-raiser-consolidation-record.md), and its rule is that the strings
 * stay byte identical - but no case asserted on any of these messages before, so nothing would have
 * caught a drift. Each raiser is reached through the public behaviour that raises it, never by
 * calling it, so that the pin survives the raiser becoming private
 */

namespace utest
{
    namespace raisers
    {
        /**
         * @brief 'callable' must raise exactly 'E', whose what( ) is 'what', with 'code', and with
         * 'streamId' attached - or with no stream identifier at all when 'hasStreamId' is false
         */

        template
        <
            typename E,
            typename F
        >
        inline void requireRaised(
            SAA_in          const F&                             callable,
            SAA_in          const std::string&                   what,
            SAA_in          const std::uint32_t                  code,
            SAA_in          const bool                           hasStreamId,
            SAA_in_opt      const std::uint32_t                  streamId = 0U
            )
        {
            bool raised = false;

            try
            {
                callable();
            }
            catch( E& e )
            {
                raised = true;

                UTF_REQUIRE_EQUAL( std::string( e.what() ), what );

                const auto* const errorCode =
                    bl::eh::get_error_info< bl::eh::errinfo_http2_error_code >( e );

                UTF_REQUIRE( errorCode != nullptr );
                UTF_REQUIRE_EQUAL( *errorCode, code );

                const auto* const id = bl::eh::get_error_info< bl::eh::errinfo_http2_stream_id >( e );

                if( hasStreamId )
                {
                    UTF_REQUIRE( id != nullptr );
                    UTF_REQUIRE_EQUAL( *id, streamId );
                }
                else
                {
                    UTF_REQUIRE( id == nullptr );
                }
            }

            UTF_REQUIRE( raised );
        }

        inline bl::http2::FrameHeader frameHeader(
            SAA_in          const std::uint32_t                  length,
            SAA_in          const std::uint8_t                   type,
            SAA_in          const std::uint32_t                  streamId
            )
        {
            bl::http2::FrameHeader header;

            header.length = length;
            header.type = type;
            header.flags = 0U;
            header.streamId = streamId;

            return header;
        }

    } // raisers

} // utest

/**
 * @brief The connection errors: FrameCodec's, the frame reader's, a flow-control window's, a stream
 * state machine's, the stream registry's, the session's own and the HPACK decoder's insertion cap
 */

UTF_AUTO_TEST_CASE( Http2ErrorRaisers_ConnectionErrorsTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::raisers;

    /*
     * FrameCodec, through validateFrameHeader( ): a RST_STREAM of five octets - no stream
     * identifier is attached to a connection error the codec raises
     */

    requireRaised< Http2ProtocolException >(
        []() -> void
        {
            ( void ) FrameCodec::validateFrameHeader(
                frameHeader( 5U, Globals::FRAME_TYPE_RST_STREAM, 1U ),
                Globals::MAX_FRAME_SIZE_DEFAULT
                );
        },
        "HTTP/2 connection error FRAME_SIZE_ERROR - a RST_STREAM frame must carry exactly 4 octets",
        Globals::ERROR_CODE_FRAME_SIZE_ERROR,
        false /* hasStreamId */
        );

    /*
     * The frame reader: a CONTINUATION frame while no header block is open
     */

    requireRaised< Http2ProtocolException >(
        []() -> void
        {
            FrameReader reader;

            const auto bytes = utest::h2fingerprint::continuationFrame( 3U, std::string(), true );

            ( void ) reader.feed(
                reinterpret_cast< const std::uint8_t* >( bytes.data() ),
                bytes.size()
                );
        },
        "HTTP/2 connection error PROTOCOL_ERROR - a CONTINUATION frame arrived while no header "
            "block was open",
        Globals::ERROR_CODE_PROTOCOL_ERROR,
        false /* hasStreamId */
        );

    /*
     * The connection's flow-control window: a WINDOW_UPDATE of zero is a connection error there,
     * and the window attaches its stream identifier, zero, even to that
     */

    requireRaised< Http2ProtocolException >(
        []() -> void
        {
            FlowControlWindow window( Globals::STREAM_ID_CONNECTION );

            window.applyWindowUpdate( 0U );
        },
        "HTTP/2 connection error PROTOCOL_ERROR - a WINDOW_UPDATE for the connection flow-control "
            "window carries an increment of zero",
        Globals::ERROR_CODE_PROTOCOL_ERROR,
        true /* hasStreamId */,
        Globals::STREAM_ID_CONNECTION
        );

    /*
     * A stream's state machine: DATA on an idle stream - the stream identifier attached, and the
     * state appended to the reason
     */

    requireRaised< Http2ProtocolException >(
        []() -> void
        {
            StreamStateMachine machine( 1U, StreamRole::Client );

            ( void ) machine.onFrameReceived( Globals::FRAME_TYPE_DATA, 0U, 0 );
        },
        "HTTP/2 connection error PROTOCOL_ERROR - a frame of type 0 arrived on a stream which "
            "cannot carry one (stream is idle)",
        Globals::ERROR_CODE_PROTOCOL_ERROR,
        true /* hasStreamId */,
        1U
        );

    /*
     * The stream registry's own: a frame on a client stream identifier this client never opened -
     * PROTOCOL_ERROR, with that identifier attached
     */

    requireRaised< Http2ProtocolException >(
        []() -> void
        {
            StreamRegistry registry( StreamRole::Client );

            ( void ) registry.onFrameReceived(
                1U,
                Globals::FRAME_TYPE_DATA,
                0U,
                0,
                utest::h2fingerprint::baseTime()
                );
        },
        "HTTP/2 connection error PROTOCOL_ERROR - a frame arrived on a stream identifier we have "
            "not opened",
        Globals::ERROR_CODE_PROTOCOL_ERROR,
        true /* hasStreamId */,
        1U
        );

    /*
     * The HPACK decoder's insertion cap: capacity 4096 and a decoded bound of 1000, so a limit of
     * 8192, passed by one octet
     */

    requireRaised< Http2ProtocolException >(
        []() -> void
        {
            HpackDecoder decoder;

            std::vector< HpackField > entries;
            HpackFieldList fields;

            const auto block = utest::hpackbounds::insertingEntries( 2U, 8193U, entries );

            ( void ) decoder.decode( block.data(), block.size(), 1000U, fields );
        },
        "HTTP/2 connection error ENHANCE_YOUR_CALM - a header block inserts more than 8192 octets "
            "into the HPACK dynamic table",
        Globals::ERROR_CODE_ENHANCE_YOUR_CALM,
        false /* hasStreamId */
        );

    /*
     * The session's own: the server's first frame is a PING, not its SETTINGS. A session raises
     * nothing out of feed( ) - the connection error becomes one event, which carries the message
     */

    {
        const auto now = utest::h2fingerprint::baseTime();

        Session session( StreamRole::Client, now );

        ( void ) utest::h2fingerprint::produceText( session, now );

        const auto ping = utest::h2fingerprint::makeFrame(
            Globals::FRAME_TYPE_PING,
            Globals::FRAME_FLAG_NONE,
            0U,
            std::string( 8U, '\0' )
            );

        session.feed( reinterpret_cast< const std::uint8_t* >( ping.data() ), ping.size(), now );

        UTF_REQUIRE( session.isClosed() );

        const auto events = utest::hpackbounds::drainAll( session );

        std::size_t connectionErrors = 0U;

        for( std::size_t i = 0U; i < events.size(); ++i )
        {
            if( events[ i ].type == SessionEventType::ConnectionError )
            {
                ++connectionErrors;

                UTF_REQUIRE_EQUAL(
                    events[ i ].reason,
                    std::string(
                        "HTTP/2 connection error PROTOCOL_ERROR - the peer's first frame was not a "
                        "SETTINGS frame (3.4)"
                        )
                    );

                UTF_REQUIRE_EQUAL(
                    events[ i ].errorCode.value(),
                    static_cast< std::uint32_t >( Globals::ERROR_CODE_PROTOCOL_ERROR )
                    );
            }
        }

        UTF_REQUIRE_EQUAL( connectionErrors, static_cast< std::size_t >( 1U ) );
    }
}

/**
 * @brief The stream errors: FrameCodec's and a stream's flow-control window's, each with its
 * stream identifier
 */

UTF_AUTO_TEST_CASE( Http2ErrorRaisers_StreamErrorsTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::raisers;

    /*
     * FrameCodec, through a parse accessor: the payload of a PRIORITY frame which failed its size
     * check is asked for - RFC 9113 6.3 makes that frame a stream error, carried on the view
     */

    requireRaised< Http2StreamException >(
        []() -> void
        {
            /*
             * The view claims four octets, and the array behind it holds a PRIORITY payload's
             * five: parsePriority( ) reads the fifth only after the check that throws, but once
             * gcc inlines it, its -Warray-bounds cannot see that, and at release it is an error
             */

            const std::uint8_t payload[ 5 ] = { 0U, 0U, 0U, 0U, 0U };

            FrameView view;

            view.header = frameHeader( 4U, Globals::FRAME_TYPE_PRIORITY, 3U );
            view.payload = payload;
            view.payloadSize = 4U;
            view.streamErrorCode = Globals::ERROR_CODE_FRAME_SIZE_ERROR;

            ( void ) FrameCodec::parsePriority( view );
        },
        "HTTP/2 stream error FRAME_SIZE_ERROR - the payload of a frame which did not pass "
            "validation was asked for",
        Globals::ERROR_CODE_FRAME_SIZE_ERROR,
        true /* hasStreamId */,
        3U
        );

    /*
     * A stream's flow-control window: the same WINDOW_UPDATE of zero is a stream error there
     */

    requireRaised< Http2StreamException >(
        []() -> void
        {
            FlowControlWindow window( 5U );

            window.applyWindowUpdate( 0U );
        },
        "HTTP/2 stream error PROTOCOL_ERROR - a WINDOW_UPDATE for the flow-control window of "
            "stream 5 carries an increment of zero",
        Globals::ERROR_CODE_PROTOCOL_ERROR,
        true /* hasStreamId */,
        5U
        );
}

#endif /* __UTEST_TESTHTTP2ERRORRAISERS_H_ */
