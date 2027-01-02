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

#ifndef __UTEST_TESTSESSION_H_
#define __UTEST_TESTSESSION_H_

#include <baselib/http2/Session.h>

#include <baselib/core/BaseIncludes.h>
#include <baselib/core/ErrorHandling.h>
#include <baselib/core/TimeUtils.h>

#include <cstdint>
#include <string>
#include <vector>

#include <utests/baselib/Utf.h>

/*
 * The HTTP/2 session engine - notes/plans/http2-design.md 4.5 and 4.6, RFC 9113
 *
 * Conformance is expressed as BYTE SCRIPTS: exact octets are fed in and the exact event sequence
 * and the exact octets produced are asserted. That is only possible because the engine calls
 * nothing back - feed( ) appends to a queue which the test drains - so every case here is a
 * statement about a pure function of its input
 *
 * The four contracts the slice was asked to decide each have a case of their own, named for it,
 * because each of them is a SILENT failure: the wrong answer still compiles, still passes every
 * other case here, and shows up as an interoperability defect or a crash against a slow peer
 *
 *  - Session_HeaderBlockGranularityTests      contract 1
 *  - Session_HpackDecoderCeilingTests         contract 2
 *  - Session_LocalSettingsTakeEffectOnAckTests contract 3
 *  - Session_StreamErrorOnClosedStreamTests   contract 4
 */

namespace utest
{
    namespace session
    {
        typedef bl::http2::Session::wire_buffer_t                   wire_buffer_t;

        inline std::string toText( SAA_in const wire_buffer_t& buffer )
        {
            return buffer.empty() ?
                std::string() :
                std::string(
                    reinterpret_cast< const char* >( &buffer[ 0 ] ),
                    buffer.size()
                    );
        }

        /**
         * @brief The nine octet frame header plus a payload, built by hand
         *
         * Deliberately not through FrameCodec: a byte script which builds its input with the same
         * serializer the engine parses with proves only that the two agree
         */

        inline std::string makeFrame(
            SAA_in          const std::uint8_t                   type,
            SAA_in          const std::uint8_t                   flags,
            SAA_in          const std::uint32_t                  streamId,
            SAA_in          const std::string&                   payload
            )
        {
            std::string out;

            out.push_back( static_cast< char >( ( payload.size() >> 16 ) & 0xFFU ) );
            out.push_back( static_cast< char >( ( payload.size() >> 8 ) & 0xFFU ) );
            out.push_back( static_cast< char >( payload.size() & 0xFFU ) );
            out.push_back( static_cast< char >( type ) );
            out.push_back( static_cast< char >( flags ) );
            out.push_back( static_cast< char >( ( streamId >> 24 ) & 0xFFU ) );
            out.push_back( static_cast< char >( ( streamId >> 16 ) & 0xFFU ) );
            out.push_back( static_cast< char >( ( streamId >> 8 ) & 0xFFU ) );
            out.push_back( static_cast< char >( streamId & 0xFFU ) );

            out.append( payload );

            return out;
        }

        inline std::string uint32Octets( SAA_in const std::uint32_t value )
        {
            std::string out;

            out.push_back( static_cast< char >( ( value >> 24 ) & 0xFFU ) );
            out.push_back( static_cast< char >( ( value >> 16 ) & 0xFFU ) );
            out.push_back( static_cast< char >( ( value >> 8 ) & 0xFFU ) );
            out.push_back( static_cast< char >( value & 0xFFU ) );

            return out;
        }

        inline std::string settingsPayload(
            SAA_in          const std::vector< bl::http2::Http2Setting >&    settings
            )
        {
            std::string out;

            for( std::size_t i = 0U; i < settings.size(); ++i )
            {
                out.push_back( static_cast< char >( ( settings[ i ].id >> 8 ) & 0xFFU ) );
                out.push_back( static_cast< char >( settings[ i ].id & 0xFFU ) );

                out.append( uint32Octets( settings[ i ].value ) );
            }

            return out;
        }

        inline bl::http2::Http2Setting setting(
            SAA_in          const std::uint16_t                  id,
            SAA_in          const std::uint32_t                  value
            )
        {
            bl::http2::Http2Setting result;

            result.id = id;
            result.value = value;

            return result;
        }

        inline std::string settingsFrame(
            SAA_in          const std::vector< bl::http2::Http2Setting >&    settings
            )
        {
            return makeFrame(
                bl::http2::Globals::FRAME_TYPE_SETTINGS,
                bl::http2::Globals::FRAME_FLAG_NONE,
                0U,
                settingsPayload( settings )
                );
        }

        inline std::string settingsAckFrame()
        {
            return makeFrame(
                bl::http2::Globals::FRAME_TYPE_SETTINGS,
                bl::http2::Globals::FRAME_FLAG_ACK,
                0U,
                std::string()
                );
        }

        inline std::string rstStreamFrame(
            SAA_in          const std::uint32_t                  streamId,
            SAA_in          const std::uint32_t                  errorCode
            )
        {
            return makeFrame(
                bl::http2::Globals::FRAME_TYPE_RST_STREAM,
                bl::http2::Globals::FRAME_FLAG_NONE,
                streamId,
                uint32Octets( errorCode )
                );
        }

        inline std::string windowUpdateFrame(
            SAA_in          const std::uint32_t                  streamId,
            SAA_in          const std::uint32_t                  increment
            )
        {
            return makeFrame(
                bl::http2::Globals::FRAME_TYPE_WINDOW_UPDATE,
                bl::http2::Globals::FRAME_FLAG_NONE,
                streamId,
                uint32Octets( increment )
                );
        }

        inline std::string goAwayFrame(
            SAA_in          const std::uint32_t                  lastStreamId,
            SAA_in          const std::uint32_t                  errorCode,
            SAA_in_opt      const std::string&                   debugData = std::string()
            )
        {
            return makeFrame(
                bl::http2::Globals::FRAME_TYPE_GOAWAY,
                bl::http2::Globals::FRAME_FLAG_NONE,
                0U,
                uint32Octets( lastStreamId ) + uint32Octets( errorCode ) + debugData
                );
        }

        inline std::string pingFrame(
            SAA_in          const std::string&                   opaqueData,
            SAA_in          const bool                           isAck
            )
        {
            return makeFrame(
                bl::http2::Globals::FRAME_TYPE_PING,
                isAck ?
                    bl::http2::Globals::FRAME_FLAG_ACK : bl::http2::Globals::FRAME_FLAG_NONE,
                0U,
                opaqueData
                );
        }

        inline std::string dataFrame(
            SAA_in          const std::uint32_t                  streamId,
            SAA_in          const std::string&                   payload,
            SAA_in          const bool                           endStream
            )
        {
            return makeFrame(
                bl::http2::Globals::FRAME_TYPE_DATA,
                endStream ?
                    bl::http2::Globals::FRAME_FLAG_END_STREAM :
                    bl::http2::Globals::FRAME_FLAG_NONE,
                streamId,
                payload
                );
        }

        inline std::string headersFrame(
            SAA_in          const std::uint32_t                  streamId,
            SAA_in          const std::string&                   block,
            SAA_in          const bool                           endStream,
            SAA_in          const bool                           endHeaders
            )
        {
            const auto flags = static_cast< std::uint8_t >(
                ( endStream ? bl::http2::Globals::FRAME_FLAG_END_STREAM : 0U ) |
                ( endHeaders ? bl::http2::Globals::FRAME_FLAG_END_HEADERS : 0U )
                );

            return makeFrame(
                bl::http2::Globals::FRAME_TYPE_HEADERS,
                flags,
                streamId,
                block
                );
        }

        inline std::string continuationFrame(
            SAA_in          const std::uint32_t                  streamId,
            SAA_in          const std::string&                   block,
            SAA_in          const bool                           endHeaders
            )
        {
            return makeFrame(
                bl::http2::Globals::FRAME_TYPE_CONTINUATION,
                endHeaders ?
                    bl::http2::Globals::FRAME_FLAG_END_HEADERS :
                    bl::http2::Globals::FRAME_FLAG_NONE,
                streamId,
                block
                );
        }

        inline bl::http2::HpackField field(
            SAA_in          const std::string&                   name,
            SAA_in          const std::string&                   value
            )
        {
            return bl::http2::HpackField( bl::cpp::copy( name ), bl::cpp::copy( value ) );
        }

        /**
         * @brief One RFC 7541 6.2.2 literal without indexing, new name, neither string Huffman coded
         *
         * Built by hand rather than through HpackEncoder, because the encoder lowercases a field
         * name as RFC 9113 8.2.1 requires it to - so a block which is supposed to carry
         * "Uppercase-Name" cannot be produced by it at all. Only names and values shorter than 127
         * octets are needed here, so the length prefixes are one octet each
         */

        inline std::string rawLiteral(
            SAA_in          const std::string&                   name,
            SAA_in          const std::string&                   value
            )
        {
            UTF_REQUIRE( name.size() < 127U && value.size() < 127U );

            std::string out;

            out.push_back( static_cast< char >( 0x00 ) );
            out.push_back( static_cast< char >( name.size() ) );
            out.append( name );
            out.push_back( static_cast< char >( value.size() ) );
            out.append( value );

            return out;
        }

        /**
         * @brief The peer's HPACK encoder, so that a test writes a field list and gets a block
         *
         * One of these per script, because the encoding context is per connection and per
         * direction (RFC 7541 2.2) - a second one would drift from the session's decoder exactly
         * as two peers would
         */

        class PeerEncoder FINAL
        {
            BL_NO_COPY_OR_MOVE( PeerEncoder )

        private:

            bl::http2::HpackEncoder                     m_encoder;

        public:

            explicit PeerEncoder(
                SAA_in_opt      const std::size_t                capacity =
                    static_cast< std::size_t >(
                        bl::http2::Globals::HEADER_TABLE_SIZE_DEFAULT
                        )
                )
                :
                m_encoder( capacity )
            {
            }

            void setCapacity( SAA_in const std::size_t capacity ) NOEXCEPT
            {
                m_encoder.setDynamicTableCapacity( capacity );
            }

            std::string encode( SAA_in const bl::http2::HpackFieldList& fields )
            {
                std::string block;

                m_encoder.encode( fields, block );

                return block;
            }

            std::string response(
                SAA_in          const std::string&              status,
                SAA_in_opt      const bl::http2::HpackFieldList& extra =
                                    bl::http2::HpackFieldList()
                )
            {
                bl::http2::HpackFieldList fields;

                fields.push_back( field( ":status", status ) );

                for( std::size_t i = 0U; i < extra.size(); ++i )
                {
                    fields.push_back( extra[ i ] );
                }

                return encode( fields );
            }
        };

        /**
         * @brief A request for the cases which do not care what it says
         *
         * 'method' exists because ONE of them does: a response to HEAD may not carry content, and
         * the session learns that from the request it was given and from nothing else - so a case
         * about bodyless responses cannot be written with the GET this helper used to hard-code
         */

        inline bl::http2::SessionRequest makeRequest(
            SAA_in_opt      const bool                           hasBody = false,
            SAA_in_opt      const std::string&                   method = "GET"
            )
        {
            bl::http2::SessionRequest request;

            request.method = method;
            request.scheme = "https";
            request.authority = "example.com";
            request.path = "/";
            request.hasBody = hasBody;

            return request;
        }

        /**
         * @brief Drains the session and returns the events, for assertions on the whole sequence
         */

        inline std::vector< bl::http2::SessionEvent > drain(
            SAA_inout       bl::http2::Session&                  session
            )
        {
            std::vector< bl::http2::SessionEvent > events;

            while( session.hasEvents() )
            {
                events.push_back( session.frontEvent() );

                session.popEvent();
            }

            return events;
        }

        inline std::string produceText(
            SAA_inout       bl::http2::Session&                  session,
            SAA_in          const bl::time::ptime&               now
            )
        {
            wire_buffer_t out;

            session.produce( out, now );

            return toText( out );
        }

        inline void feedText(
            SAA_inout       bl::http2::Session&                  session,
            SAA_in          const std::string&                   bytes,
            SAA_in          const bl::time::ptime&               now
            )
        {
            session.feed( bytes, now );
        }

        inline bl::time::ptime baseTime()
        {
            return bl::time::ptime( bl::time::date( 2026, 9, 19 ) );
        }

        /**
         * @brief How many frames of a given type are in a buffer, walking the nine octet headers
         */

        inline std::size_t countFrames(
            SAA_in          const std::string&                   bytes,
            SAA_in          const std::uint8_t                   type
            )
        {
            std::size_t count = 0U;
            std::size_t offset = 0U;

            while( offset + 9U <= bytes.size() )
            {
                const auto length =
                    ( static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset ] ) ) << 16 ) |
                    ( static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset + 1U ] ) ) << 8 ) |
                      static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset + 2U ] ) );

                if( static_cast< std::uint8_t >( bytes[ offset + 3U ] ) == type )
                {
                    ++count;
                }

                offset += 9U + length;
            }

            return count;
        }

        /**
         * @brief The type of every frame in a buffer, in order
         */

        inline std::vector< std::uint8_t > frameTypes( SAA_in const std::string& bytes )
        {
            std::vector< std::uint8_t > types;

            std::size_t offset = 0U;

            while( offset + 9U <= bytes.size() )
            {
                const auto length =
                    ( static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset ] ) ) << 16 ) |
                    ( static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset + 1U ] ) ) << 8 ) |
                      static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset + 2U ] ) );

                types.push_back( static_cast< std::uint8_t >( bytes[ offset + 3U ] ) );

                offset += 9U + length;
            }

            return types;
        }

        /**
         * @brief The declared length of every frame in a buffer, in order
         *
         * frameTypes( )'s sibling, for the cases whose subject is whether a frame FITS - the
         * peer's SETTINGS_MAX_FRAME_SIZE bounds the Length field, and nothing on the read side of
         * our own tests would notice a frame five octets over it
         */

        inline std::vector< std::uint32_t > frameLengths( SAA_in const std::string& bytes )
        {
            std::vector< std::uint32_t > lengths;

            std::size_t offset = 0U;

            while( offset + 9U <= bytes.size() )
            {
                const auto length =
                    ( static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset ] ) ) << 16 ) |
                    ( static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset + 1U ] ) ) << 8 ) |
                      static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset + 2U ] ) );

                lengths.push_back( length );

                offset += 9U + length;
            }

            return lengths;
        }

        /**
         * @brief The stream identifier of every frame in a buffer, in order
         *
         * frameTypes( )'s sibling. WHICH stream a frame is for is the whole question once one
         * stream out of several has been doomed and the others have not
         */

        inline std::vector< std::uint32_t > frameStreamIds( SAA_in const std::string& bytes )
        {
            std::vector< std::uint32_t > ids;

            std::size_t offset = 0U;

            while( offset + 9U <= bytes.size() )
            {
                const auto length =
                    ( static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset ] ) ) << 16 ) |
                    ( static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset + 1U ] ) ) << 8 ) |
                      static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset + 2U ] ) );

                const auto streamId =
                    ( static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset + 5U ] ) ) << 24 ) |
                    ( static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset + 6U ] ) ) << 16 ) |
                    ( static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset + 7U ] ) ) << 8 ) |
                      static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset + 8U ] ) );

                /*
                 * The high bit is the reserved bit of RFC 9113 4.1 and is not part of the value
                 */

                ids.push_back( streamId & 0x7FFFFFFFU );

                offset += 9U + length;
            }

            return ids;
        }

        /**
         * @brief How many frames of a given type are in a buffer FOR ONE STREAM
         *
         * countFrames( ) counts by type alone, which cannot tell a connection-level
         * WINDOW_UPDATE from a stream's own - and for the window accounting that difference is
         * the whole question, since the two windows are replenished by different code
         */

        inline std::size_t countFramesForStream(
            SAA_in          const std::string&                   bytes,
            SAA_in          const std::uint8_t                   type,
            SAA_in          const std::uint32_t                  streamId
            )
        {
            const auto types = frameTypes( bytes );
            const auto ids = frameStreamIds( bytes );

            UTF_REQUIRE_EQUAL( types.size(), ids.size() );

            std::size_t count = 0U;

            for( std::size_t i = 0U; i < types.size(); ++i )
            {
                if( types[ i ] == type && ids[ i ] == streamId )
                {
                    ++count;
                }
            }

            return count;
        }

        /**
         * @brief Whether the first HEADERS frame in a buffer opens with an HPACK dynamic table
         * size update - RFC 7541 section 6.3, the pattern 001xxxxx
         *
         * WHAT ANNOUNCES A CAPACITY CHANGE, and the only thing that does. Section 4.2 requires
         * the update at the start of the first block after the change, and a case which asserted
         * only the capacity would pass just as well against an encoder which raised its own table
         * and told the peer nothing - which is the defect H12 is about, one layer down
         *
         * It reads the payload's first octet directly, which is sound for the frames THIS library
         * produces: it pads no HEADERS frame, and it puts no PRIORITY fields on one unless the
         * profile asks for them, which no caller of this helper does
         */

        inline bool headerBlockOpensWithSizeUpdate( SAA_in const std::string& bytes )
        {
            std::size_t offset = 0U;

            while( offset + 9U <= bytes.size() )
            {
                const auto length =
                    ( static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset ] ) ) << 16 ) |
                    ( static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset + 1U ] ) ) << 8 ) |
                      static_cast< std::uint32_t >(
                        static_cast< unsigned char >( bytes[ offset + 2U ] ) );

                if(
                    static_cast< std::uint8_t >( bytes[ offset + 3U ] ) ==
                        bl::http2::Globals::FRAME_TYPE_HEADERS &&
                    length != 0U
                    )
                {
                    const auto first = static_cast< unsigned char >( bytes[ offset + 9U ] );

                    return 0x20U == ( first & 0xE0U );
                }

                offset += 9U + length;
            }

            return false;
        }

        /**
         * @brief Establishes a connection - the opening write is produced and the peer's SETTINGS
         * and its acknowledgement are fed, so the session is in its steady state
         */

        inline void settle(
            SAA_inout       bl::http2::Session&                  session,
            SAA_in          const bl::time::ptime&               now,
            SAA_in_opt      const std::vector< bl::http2::Http2Setting >& peerSettings =
                                std::vector< bl::http2::Http2Setting >()
            )
        {
            ( void ) produceText( session, now );

            feedText( session, settingsFrame( peerSettings ), now );
            feedText( session, settingsAckFrame(), now );

            ( void ) drain( session );
            ( void ) produceText( session, now );
        }

    } // session

} // utest

UTF_AUTO_TEST_CASE( Session_OpeningWriteTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * A client's first octets are the 24 octet preface of RFC 9113 3.4 followed by a SETTINGS
     * frame - and D11 has us always advertise SETTINGS_ENABLE_PUSH = 0, so a profile which names
     * no settings still sends that one
     */

    {
        Session session( StreamRole::Client, now );

        const auto opening = produceText( session, now );

        std::string expected = Globals::g_connectionPreface;

        std::vector< Http2Setting > ours;

        ours.push_back( setting( Globals::SETTINGS_ENABLE_PUSH, 0U ) );

        expected += settingsFrame( ours );

        UTF_REQUIRE_EQUAL( opening, expected );

        UTF_REQUIRE( ! session.wantsWrite() );
        UTF_REQUIRE_EQUAL( session.unacknowledgedSettingsCount(), 1U );
    }

    /*
     * A profile's ordered list goes out verbatim, in its own order, because that order is part of
     * the fingerprint - and the connection WINDOW_UPDATE and the idle-stream PRIORITY frames
     * follow it, which is the opening write of design 5.1
     */

    {
        Http2Profile profile;

        profile.settings.push_back( setting( Globals::SETTINGS_HEADER_TABLE_SIZE, 65536U ) );
        profile.settings.push_back( setting( Globals::SETTINGS_ENABLE_PUSH, 0U ) );
        profile.settings.push_back( setting( Globals::SETTINGS_INITIAL_WINDOW_SIZE, 6291456U ) );

        profile.connectionWindowUpdateIncrement = 15663105U;

        Http2PriorityFrame idle;

        idle.streamId = 3U;
        idle.streamDependency = 0U;
        idle.weight = 200U;
        idle.exclusive = false;

        profile.idleStreamPriorities.push_back( idle );

        Session session( StreamRole::Client, now, profile );

        const auto opening = produceText( session, now );

        std::string expected = Globals::g_connectionPreface;

        expected += settingsFrame( profile.settings );
        expected += windowUpdateFrame( Globals::STREAM_ID_CONNECTION, 15663105U );
        expected += makeFrame(
            Globals::FRAME_TYPE_PRIORITY,
            Globals::FRAME_FLAG_NONE,
            3U,
            uint32Octets( 0U ) + std::string( 1U, static_cast< char >( 200 ) )
            );

        UTF_REQUIRE_EQUAL( opening, expected );

        /*
         * The connection receive window holds exactly what that WINDOW_UPDATE advertised, which is
         * the one place the frame and the window have to agree
         */

        UTF_REQUIRE_EQUAL(
            session.connectionReceiveWindow(),
            static_cast< std::int32_t >( 65535 + 15663105 )
            );
    }

    /*
     * A client profile cannot advertise push - D11 is not negotiable, and getting it wrong is ours
     * rather than the peer's, so the argument is refused
     */

    {
        Http2Profile profile;

        profile.settings.push_back( setting( Globals::SETTINGS_ENABLE_PUSH, 1U ) );

        UTF_REQUIRE_THROW_MESSAGE(
            Session( StreamRole::Client, now, profile ),
            ArgumentException,
            "An HTTP/2 client profile cannot advertise SETTINGS_ENABLE_PUSH with a value other "
                "than zero"
            );
    }

    /*
     * The server side of the preface (D8, the role neutrality the test peer needs): it is expected
     * on the way in, and anything else is a connection error of type PROTOCOL_ERROR
     */

    {
        Session server( StreamRole::Server, now );

        const auto opening = produceText( server, now );

        UTF_REQUIRE( opening.find( Globals::g_connectionPreface ) == std::string::npos );

        feedText( server, Globals::g_connectionPreface + settingsFrame(
            std::vector< Http2Setting >() ), now );

        UTF_REQUIRE( ! server.isClosed() );

        Session rude( StreamRole::Server, now );

        feedText( rude, "GET / HTTP/1.1\r\nHost: x\r\n\r\n", now );

        UTF_REQUIRE( rude.isClosed() );
        UTF_REQUIRE_EQUAL( rude.connectionErrorCode(), Globals::ERROR_CODE_PROTOCOL_ERROR );
    }
}

UTF_AUTO_TEST_CASE( Session_RequestAndResponseTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    Session session( StreamRole::Client, now );
    PeerEncoder peer;

    settle( session, now );

    /*
     * The first client stream is 1 and the identifiers are odd and monotonic (5.1.1)
     */

    const auto streamId = session.submitRequest( makeRequest() );

    UTF_REQUIRE_EQUAL( streamId, 1U );
    UTF_REQUIRE( session.wantsWrite() );

    const auto request = produceText( session, now );

    UTF_REQUIRE_EQUAL( frameTypes( request ).size(), 1U );
    UTF_REQUIRE_EQUAL( frameTypes( request )[ 0 ], Globals::FRAME_TYPE_HEADERS );

    /*
     * No body, so the HEADERS carries END_STREAM and END_HEADERS
     */

    UTF_REQUIRE_EQUAL(
        static_cast< std::uint8_t >( request[ 4 ] ),
        static_cast< std::uint8_t >(
            Globals::FRAME_FLAG_END_STREAM | Globals::FRAME_FLAG_END_HEADERS
            )
        );

    HpackFieldList extra;

    extra.push_back( field( "content-type", "text/plain" ) );
    extra.push_back( field( "content-length", "5" ) );

    feedText( session, headersFrame( 1U, peer.response( "200", extra ), false, true ), now );
    feedText( session, dataFrame( 1U, "hello", true ), now );

    const auto events = drain( session );

    UTF_REQUIRE_EQUAL( events.size(), 3U );

    UTF_REQUIRE( events[ 0 ].type == SessionEventType::Headers );
    UTF_REQUIRE_EQUAL( events[ 0 ].streamId.value(), 1U );
    UTF_REQUIRE_EQUAL( events[ 0 ].status.value(), 200U );
    UTF_REQUIRE( ! events[ 0 ].endStream );
    UTF_REQUIRE( ! events[ 0 ].isInformational );
    UTF_REQUIRE( ! events[ 0 ].isTrailers );
    UTF_REQUIRE_EQUAL( events[ 0 ].fields.size(), 3U );
    UTF_REQUIRE_EQUAL( events[ 0 ].fields[ 0 ].name(), std::string( ":status" ) );
    UTF_REQUIRE_EQUAL( events[ 0 ].fields[ 0 ].value(), std::string( "200" ) );

    UTF_REQUIRE( events[ 1 ].type == SessionEventType::Data );
    UTF_REQUIRE_EQUAL( events[ 1 ].data, std::string( "hello" ) );
    UTF_REQUIRE( events[ 1 ].endStream );

    UTF_REQUIRE( events[ 2 ].type == SessionEventType::StreamClosed );
    UTF_REQUIRE_EQUAL( events[ 2 ].errorCode.value(), Globals::ERROR_CODE_NO_ERROR );
    UTF_REQUIRE( events[ 2 ].isMessageComplete );
    UTF_REQUIRE( ! events[ 2 ].isRetryable );

    UTF_REQUIRE_EQUAL( session.activeStreamCount(), 0U );

    /*
     * An interim response does not end the stream and is reported as one (8.1). The final response
     * follows it on the same stream
     */

    const auto second = session.submitRequest( makeRequest() );

    ( void ) produceText( session, now );

    feedText( session, headersFrame( second, peer.response( "103" ), false, true ), now );
    feedText( session, headersFrame( second, peer.response( "200" ), true, true ), now );

    const auto interim = drain( session );

    UTF_REQUIRE_EQUAL( interim.size(), 3U );
    UTF_REQUIRE( interim[ 0 ].isInformational );
    UTF_REQUIRE_EQUAL( interim[ 0 ].status.value(), 103U );
    UTF_REQUIRE( ! interim[ 1 ].isInformational );
    UTF_REQUIRE_EQUAL( interim[ 1 ].status.value(), 200U );
    UTF_REQUIRE( interim[ 2 ].type == SessionEventType::StreamClosed );

    /*
     * A trailer section is a second header block after the final one, and it MUST end the stream
     */

    const auto third = session.submitRequest( makeRequest() );

    ( void ) produceText( session, now );

    HpackFieldList trailers;

    trailers.push_back( field( "x-checksum", "abc" ) );

    feedText( session, headersFrame( third, peer.response( "200" ), false, true ), now );
    feedText( session, dataFrame( third, "body", false ), now );
    feedText( session, headersFrame( third, peer.encode( trailers ), true, true ), now );

    const auto withTrailers = drain( session );

    UTF_REQUIRE_EQUAL( withTrailers.size(), 4U );
    UTF_REQUIRE( withTrailers[ 2 ].type == SessionEventType::Headers );
    UTF_REQUIRE( withTrailers[ 2 ].isTrailers );
    UTF_REQUIRE( withTrailers[ 2 ].endStream );
    UTF_REQUIRE_EQUAL( withTrailers[ 2 ].fields.size(), 1U );
    UTF_REQUIRE( withTrailers[ 3 ].type == SessionEventType::StreamClosed );
    UTF_REQUIRE( withTrailers[ 3 ].isMessageComplete );

    /*
     * The other side of the same call (D8): a server answering with END_STREAM closes a stream
     * which was HalfClosedRemote, and the closure is an event its caller is owed AT ONCE - not
     * whenever the next produce( ) or feed( ) happens to reap
     */

    {
        Session server( StreamRole::Server, now );
        PeerEncoder client;

        ( void ) produceText( server, now );

        feedText(
            server,
            Globals::g_connectionPreface + settingsFrame( std::vector< Http2Setting >() ),
            now
            );

        HpackFieldList request;

        request.push_back( field( ":method", "GET" ) );
        request.push_back( field( ":scheme", "https" ) );
        request.push_back( field( ":authority", "example.com" ) );
        request.push_back( field( ":path", "/" ) );

        feedText( server, headersFrame( 1U, client.encode( request ), true, true ), now );

        ( void ) drain( server );

        HpackFieldList response;

        response.push_back( field( ":status", "200" ) );

        server.submitHeaders( 1U, response, true /* endStream */ );

        const auto answered = drain( server );

        UTF_REQUIRE_EQUAL( answered.size(), 1U );
        UTF_REQUIRE( answered[ 0 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL( answered[ 0 ].streamId.value(), 1U );
        UTF_REQUIRE_EQUAL( answered[ 0 ].errorCode.value(), Globals::ERROR_CODE_NO_ERROR );
        UTF_REQUIRE_EQUAL( server.activeStreamCount(), 0U );
    }
}

UTF_AUTO_TEST_CASE( Session_HeaderBlockGranularityTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * CONTRACT 1. A HEADERS frame carrying END_STREAM but NOT END_HEADERS must not close the
     * stream: the field block is one message spread over several frames, and the transition
     * belongs to the message. Told about the frame instead, the stream would close out from under
     * its own CONTINUATION frames and they would arrive on a stream which no longer exists
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        HpackFieldList extra;

        extra.push_back( field( "x-one", "first" ) );
        extra.push_back( field( "x-two", "second" ) );

        const auto block = peer.response( "200", extra );

        const auto split = block.size() / 2U;

        feedText(
            session,
            headersFrame(
                streamId,
                block.substr( 0U, split ),
                true /* endStream */,
                false /* endHeaders */
                ),
            now
            );

        /*
         * Nothing yet - not an event, and above all not a closed stream
         */

        UTF_REQUIRE( ! session.hasEvents() );
        UTF_REQUIRE_EQUAL( session.activeStreamCount(), 1U );
        UTF_REQUIRE( ! session.isClosed() );

        feedText(
            session,
            continuationFrame( streamId, block.substr( split ), true /* endHeaders */ ),
            now
            );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 2U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::Headers );
        UTF_REQUIRE( events[ 0 ].endStream );
        UTF_REQUIRE_EQUAL( events[ 0 ].fields.size(), 3U );
        UTF_REQUIRE( events[ 1 ].type == SessionEventType::StreamClosed );

        UTF_REQUIRE( ! session.isClosed() );
        UTF_REQUIRE_EQUAL( session.activeStreamCount(), 0U );
    }

    /*
     * The same script, fed one octet at a time. feed( ) is a pure function of the byte sequence
     * and not of how the network chopped it up
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        const auto block = peer.response( "200" );

        const auto script =
            headersFrame( streamId, block.substr( 0U, 1U ), true, false ) +
            continuationFrame( streamId, block.substr( 1U ), true );

        for( std::size_t i = 0U; i < script.size(); ++i )
        {
            feedText( session, script.substr( i, 1U ), now );
        }

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 2U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::Headers );
        UTF_REQUIRE( events[ 1 ].type == SessionEventType::StreamClosed );
    }

    /*
     * A block which is refused is still DECODED, or the dynamic table stops tracking the peer's
     * encoder and the next block - on another stream, perfectly good - fails to decode. Here the
     * first response is malformed and its stream is reset; the second one indexes an entry the
     * first one added, and it must still resolve
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto first = session.submitRequest( makeRequest() );
        const auto second = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        HpackFieldList malformed;

        malformed.push_back( field( ":status", "200" ) );
        malformed.push_back( field( "x-remembered", "value-which-enters-the-table" ) );
        malformed.push_back( field( "te", "gzip" ) );

        feedText( session, headersFrame( first, peer.encode( malformed ), true, true ), now );

        const auto rejected = drain( session );

        UTF_REQUIRE_EQUAL( rejected.size(), 1U );
        UTF_REQUIRE( rejected[ 0 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL(
            rejected[ 0 ].errorCode.value(),
            Globals::ERROR_CODE_PROTOCOL_ERROR
            );

        UTF_REQUIRE( ! session.isClosed() );

        HpackFieldList good;

        good.push_back( field( ":status", "200" ) );
        good.push_back( field( "x-remembered", "value-which-enters-the-table" ) );

        feedText( session, headersFrame( second, peer.encode( good ), true, true ), now );

        const auto delivered = drain( session );

        UTF_REQUIRE_EQUAL( delivered.size(), 2U );
        UTF_REQUIRE( delivered[ 0 ].type == SessionEventType::Headers );
        UTF_REQUIRE_EQUAL( delivered[ 0 ].fields.size(), 2U );
        UTF_REQUIRE_EQUAL(
            delivered[ 0 ].fields[ 1 ].value(),
            std::string( "value-which-enters-the-table" )
            );

        UTF_REQUIRE( ! session.isClosed() );
    }
}

UTF_AUTO_TEST_CASE( Session_HpackDecoderCeilingTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * CONTRACT 2. A profile advertising LESS than the protocol's initial 4096 leaves a window
     * between our SETTINGS going out and the peer's acknowledgement in which the peer is still
     * entitled to 4096. The decoder is therefore constructed at the larger of the two and the
     * ceiling drops only on the ack
     */

    Http2Profile profile;

    profile.settings.push_back( setting( Globals::SETTINGS_HEADER_TABLE_SIZE, 1024U ) );

    {
        Session session( StreamRole::Client, now );

        UTF_REQUIRE_EQUAL(
            session.hpackDecoderCeiling(),
            static_cast< std::size_t >( Globals::HEADER_TABLE_SIZE_DEFAULT )
            );
    }

    {
        Session session( StreamRole::Client, now, profile );

        UTF_REQUIRE_EQUAL(
            session.hpackDecoderCeiling(),
            static_cast< std::size_t >( Globals::HEADER_TABLE_SIZE_DEFAULT )
            );

        /*
         * A size update to 4096 arriving BEFORE the ack is legal and must decode. A decoder
         * constructed at 1024 would have refused it with COMPRESSION_ERROR and taken the whole
         * connection down over a frame the peer was entitled to send
         */

        ( void ) produceText( session, now );

        feedText( session, settingsFrame( std::vector< Http2Setting >() ), now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        PeerEncoder peer( 1024U );

        peer.setCapacity( static_cast< std::size_t >( Globals::HEADER_TABLE_SIZE_DEFAULT ) );

        ( void ) drain( session );

        feedText( session, headersFrame( streamId, peer.response( "200" ), true, true ), now );

        UTF_REQUIRE( ! session.isClosed() );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 2U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::Headers );
        UTF_REQUIRE_EQUAL( events[ 0 ].status.value(), 200U );

        /*
         * The ack is what lowers it
         */

        feedText( session, settingsAckFrame(), now );

        UTF_REQUIRE_EQUAL( session.hpackDecoderCeiling(), static_cast< std::size_t >( 1024 ) );

        const auto acked = drain( session );

        UTF_REQUIRE_EQUAL( acked.size(), 1U );
        UTF_REQUIRE( acked[ 0 ].type == SessionEventType::SettingsAcknowledged );
    }

    /*
     * And after the ack a size update above what we advertised is a COMPRESSION_ERROR connection
     * error, because the peer has now been told
     */

    {
        Session session( StreamRole::Client, now, profile );

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        PeerEncoder peer( 1024U );

        peer.setCapacity( 2048U );

        feedText( session, headersFrame( streamId, peer.response( "200" ), true, true ), now );

        UTF_REQUIRE( session.isClosed() );
        UTF_REQUIRE_EQUAL(
            session.connectionErrorCode(),
            Globals::ERROR_CODE_COMPRESSION_ERROR
            );
    }

    /*
     * Advertising MORE than 4096 is safe at any time, so the ceiling is the advertised value from
     * the start and the ack changes nothing about it
     */

    {
        Http2Profile larger;

        larger.settings.push_back( setting( Globals::SETTINGS_HEADER_TABLE_SIZE, 65536U ) );

        Session session( StreamRole::Client, now, larger );

        UTF_REQUIRE_EQUAL( session.hpackDecoderCeiling(), static_cast< std::size_t >( 65536 ) );

        settle( session, now );

        UTF_REQUIRE_EQUAL( session.hpackDecoderCeiling(), static_cast< std::size_t >( 65536 ) );
    }
}

UTF_AUTO_TEST_CASE( Session_LocalSettingsTakeEffectOnAckTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * CONTRACT 3. SETTINGS_MAX_FRAME_SIZE reaches the frame reader on the ack and not before: a
     * peer which has not acknowledged does not know the new value, and an oversize frame from it
     * is still a connection error
     */

    Http2Profile profile;

    profile.settings.push_back( setting( Globals::SETTINGS_MAX_FRAME_SIZE, 32768U ) );

    const std::string large( 20000U, 'x' );

    {
        Session session( StreamRole::Client, now, profile );

        ( void ) produceText( session, now );

        feedText( session, settingsFrame( std::vector< Http2Setting >() ), now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText( session, dataFrame( streamId, large, false ), now );

        UTF_REQUIRE( session.isClosed() );
        UTF_REQUIRE_EQUAL(
            session.connectionErrorCode(),
            Globals::ERROR_CODE_FRAME_SIZE_ERROR
            );
    }

    {
        Session session( StreamRole::Client, now, profile );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText( session, headersFrame( streamId, peer.response( "200" ), false, true ), now );
        feedText( session, dataFrame( streamId, large, false ), now );

        UTF_REQUIRE( ! session.isClosed() );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 2U );
        UTF_REQUIRE( events[ 1 ].type == SessionEventType::Data );
        UTF_REQUIRE_EQUAL( events[ 1 ].data.size(), large.size() );
    }

    /*
     * THE INSTANCE THAT BITES. A profile advertising a SMALLER receive window than the protocol's
     * 65535 must not make the engine refuse data the peer sent legally under the old value.
     * Applied when the SETTINGS was sent, the window would already be 1000 and 2000 octets would
     * be a FLOW_CONTROL_ERROR on a frame which broke no rule
     */

    {
        Http2Profile smaller;

        smaller.settings.push_back( setting( Globals::SETTINGS_INITIAL_WINDOW_SIZE, 1000U ) );

        Session session( StreamRole::Client, now, smaller );
        PeerEncoder peer;

        ( void ) produceText( session, now );

        feedText( session, settingsFrame( std::vector< Http2Setting >() ), now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );
        ( void ) drain( session );

        UTF_REQUIRE_EQUAL(
            session.streamReceiveWindow( streamId ),
            static_cast< std::int32_t >( Globals::INITIAL_WINDOW_SIZE_DEFAULT )
            );

        feedText( session, headersFrame( streamId, peer.response( "200" ), false, true ), now );
        feedText( session, dataFrame( streamId, std::string( 2000U, 'y' ), false ), now );

        UTF_REQUIRE( ! session.isClosed() );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 2U );
        UTF_REQUIRE( events[ 1 ].type == SessionEventType::Data );

        UTF_REQUIRE_EQUAL(
            session.streamReceiveWindow( streamId ),
            static_cast< std::int32_t >( 65535 - 2000 )
            );

        /*
         * The ack applies the difference retroactively, exactly as the peer has just applied it to
         * its own send window - and a window driven negative by it is legal (6.9.2)
         */

        feedText( session, settingsAckFrame(), now );

        UTF_REQUIRE_EQUAL(
            session.streamReceiveWindow( streamId ),
            static_cast< std::int32_t >( 65535 - 2000 ) - static_cast< std::int32_t >( 64535 )
            );
    }

    /*
     * SETTINGS_MAX_HEADER_LIST_SIZE is the decoded-size limit of the design's 4.6 table, and it is
     * the ONE setting this contract does not govern - the L3 review found the rule over-applied
     * here. 6.5.2 makes it advisory, so there is no frame the peer sent legally under an older
     * value to protect, and a bound enforced only from the ack is no bound at all for a profile
     * which advertises none. The limits row is therefore in force from construction, and it stays in
     * force behind the ack when it is the larger of the two: the number we advertised asks the peer to
     * keep to it, and a longer list is refused only above our own limit
     */

    {
        Http2Profile bounded;

        bounded.settings.push_back( setting( Globals::SETTINGS_MAX_HEADER_LIST_SIZE, 200U ) );

        Session session( StreamRole::Client, now, bounded );

        UTF_REQUIRE_EQUAL(
            session.maxDecodedHeaderListSize(),
            static_cast< std::size_t >( Globals::MAX_DECODED_HEADER_LIST_SIZE_DEFAULT )
            );

        settle( session, now );

        UTF_REQUIRE_EQUAL(
            session.maxDecodedHeaderListSize(),
            static_cast< std::size_t >( Globals::MAX_DECODED_HEADER_LIST_SIZE_DEFAULT )
            );
    }

    /*
     * An acknowledgement for a SETTINGS we never sent is a connection error - there is nothing it
     * could be acknowledging
     */

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        feedText( session, settingsAckFrame(), now );

        UTF_REQUIRE( session.isClosed() );
        UTF_REQUIRE_EQUAL( session.connectionErrorCode(), Globals::ERROR_CODE_PROTOCOL_ERROR );
    }

    /*
     * Our own value out of range is ours to have got wrong, so it is a programming error raised
     * where the mistake is rather than a protocol error much later
     */

    {
        Session session( StreamRole::Client, now );

        std::vector< Http2Setting > bad;

        bad.push_back( setting( Globals::SETTINGS_MAX_FRAME_SIZE, 1024U ) );

        UTF_REQUIRE_THROW_MESSAGE(
            session.applyLocalSettings( bad ),
            ArgumentException,
            "An HTTP/2 SETTINGS_MAX_FRAME_SIZE of ours is outside the range RFC 9113 4.2 allows"
            );

        bad[ 0U ] = setting( Globals::SETTINGS_INITIAL_WINDOW_SIZE, 0x80000000U );

        UTF_REQUIRE_THROW_MESSAGE(
            session.applyLocalSettings( bad ),
            ArgumentException,
            "An HTTP/2 SETTINGS_INITIAL_WINDOW_SIZE of ours is above 2^31-1"
            );

        bad[ 0U ] = setting( Globals::SETTINGS_ENABLE_PUSH, 2U );

        UTF_REQUIRE_THROW_MESSAGE(
            session.applyLocalSettings( bad ),
            ArgumentException,
            "An HTTP/2 SETTINGS_ENABLE_PUSH of ours carries a value other than zero or one"
            );
    }
}

UTF_AUTO_TEST_CASE( Session_SettingsTimeoutTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * An unacknowledged SETTINGS of ours times out as SETTINGS_TIMEOUT (6.5.3, design 4.5)
     */

    {
        Session session( StreamRole::Client, now );

        ( void ) produceText( session, now );

        session.onTimer( now + time::seconds( 9 ) );

        UTF_REQUIRE( ! session.isClosed() );

        session.onTimer( now + time::seconds( 10 ) );

        UTF_REQUIRE( session.isClosed() );
        UTF_REQUIRE_EQUAL( session.connectionErrorCode(), Globals::ERROR_CODE_SETTINGS_TIMEOUT );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 1U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::ConnectionError );
        UTF_REQUIRE_EQUAL( events[ 0 ].errorCode.value(), Globals::ERROR_CODE_SETTINGS_TIMEOUT );

        /*
         * And the GOAWAY is queued, because the peer is owed one
         */

        const auto out = produceText( session, now );

        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_GOAWAY ), 1U );
    }

    /*
     * The ack is what stops the timer
     */

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        UTF_REQUIRE_EQUAL( session.unacknowledgedSettingsCount(), 0U );

        session.onTimer( now + time::seconds( 600 ) );

        UTF_REQUIRE( ! session.isClosed() );
    }

    /*
     * The bound is configurable, like every other row of design 4.6
     */

    {
        SessionLimits limits;

        limits.settingsTimeoutInSeconds = 2U;

        Session session( StreamRole::Client, now, Http2Profile(), limits );

        session.onTimer( now + time::seconds( 2 ) );

        UTF_REQUIRE( session.isClosed() );
    }

    /*
     * The deadline belongs to the FRAME, not to the session. Sending another SETTINGS while an
     * older one is still unacknowledged must not push the older one's deadline out - a peer which
     * never acknowledges anything would otherwise never time out at all, as long as we keep
     * sending
     */

    {
        Session session( StreamRole::Client, now );

        ( void ) produceText( session, now );

        session.onTimer( now + time::seconds( 5 ) );

        UTF_REQUIRE( ! session.isClosed() );

        std::vector< Http2Setting > more;

        more.push_back( setting( Globals::SETTINGS_INITIAL_WINDOW_SIZE, 65535U ) );

        session.applyLocalSettings( more );

        UTF_REQUIRE_EQUAL( session.unacknowledgedSettingsCount(), 2U );

        /*
         * Ten seconds after the OPENING frame, five after the second one
         */

        session.onTimer( now + time::seconds( 10 ) );

        UTF_REQUIRE( session.isClosed() );
        UTF_REQUIRE_EQUAL( session.connectionErrorCode(), Globals::ERROR_CODE_SETTINGS_TIMEOUT );
    }
}

UTF_AUTO_TEST_CASE( Session_StreamErrorOnClosedStreamTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * CONTRACT 4. The peer resets a stream and then, because its frames were already in flight,
     * sends DATA on it. RFC 9113 5.1 calls that a stream error of type STREAM_CLOSED and 5.4.2
     * says a stream error is answered with RST_STREAM - but 5.1 also forbids sending anything but
     * PRIORITY on a closed stream, so the two cannot both be obeyed. The engine IGNORES it: no
     * RST_STREAM goes out, the connection lives, and answering the peer's reset with our own
     * cannot turn into a loop
     */

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest( true /* hasBody */ ) );

        ( void ) produceText( session, now );

        feedText( session, rstStreamFrame( streamId, Globals::ERROR_CODE_CANCEL ), now );

        const auto reset = drain( session );

        UTF_REQUIRE_EQUAL( reset.size(), 1U );
        UTF_REQUIRE( reset[ 0 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL( reset[ 0 ].errorCode.value(), Globals::ERROR_CODE_CANCEL );

        const auto before = session.connectionReceiveWindow();

        /*
         * Enough to carry the credit past the half-window threshold, in frames no larger than the
         * 16384 we advertised, so that the WINDOW_UPDATE which proves the octets came back is
         * actually due
         */

        const std::string chunk( 16384U, 'z' );

        feedText( session, dataFrame( streamId, chunk, false ), now );
        feedText( session, dataFrame( streamId, chunk, false ), now );

        UTF_REQUIRE( ! session.isClosed() );
        UTF_REQUIRE( ! session.hasEvents() );

        const auto out = produceText( session, now );

        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_RST_STREAM ), 0U );

        /*
         * The octets still spent the CONNECTION window and were credited straight back, or the
         * window leaks a little on every reset stream until the connection stalls for good
         */

        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_WINDOW_UPDATE ), 1U );
        UTF_REQUIRE_EQUAL( session.connectionReceiveWindow(), before );
    }

    /*
     * Half-closed (remote) has no such problem - RST_STREAM may be sent there, so the same stream
     * error IS answered
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest( true /* hasBody */ ) );

        ( void ) produceText( session, now );

        feedText( session, headersFrame( streamId, peer.response( "200" ), true, true ), now );

        ( void ) drain( session );
        ( void ) produceText( session, now );

        feedText( session, dataFrame( streamId, "late", false ), now );

        UTF_REQUIRE( ! session.isClosed() );

        const auto out = produceText( session, now );

        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_RST_STREAM ), 1U );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 1U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL( events[ 0 ].errorCode.value(), Globals::ERROR_CODE_STREAM_CLOSED );
    }

    /*
     * A frame arriving after the peer ended the stream is the one place where STREAM_CLOSED is a
     * CONNECTION error (5.1), and that one is not ignored
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText( session, headersFrame( streamId, peer.response( "200" ), true, true ), now );

        ( void ) drain( session );

        feedText( session, dataFrame( streamId, "after", false ), now );

        UTF_REQUIRE( session.isClosed() );
        UTF_REQUIRE_EQUAL( session.connectionErrorCode(), Globals::ERROR_CODE_STREAM_CLOSED );
    }
}

UTF_AUTO_TEST_CASE( Session_MessageValidationTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * Every rejection of RFC 9113 8.1 to 8.3 is a STREAM error of type PROTOCOL_ERROR and never a
     * connection error - one malformed response must not take every other request on the
     * connection down with it
     */

    struct Script
    {
        const char*     name;
        const char*     value;
    };

    static const Script scripts[] =
    {
        { "Uppercase-Name",     "x"             },
        { "x-bad",              "line\r\nbreak" },
        { "x-bad",              " padded"       },
        { "x-bad",              "padded\t"      },
        { "connection",         "keep-alive"    },
        { "keep-alive",         "timeout=5"     },
        { "proxy-connection",   "keep-alive"    },
        { "transfer-encoding",  "chunked"       },
        { "upgrade",            "websocket"     },
        { "te",                 "gzip"          },
        { "content-length",     "not-a-number"  },
    };

    for( std::size_t i = 0U; i < sizeof( scripts ) / sizeof( scripts[ 0 ] ); ++i )
    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        const auto block =
            rawLiteral( ":status", "200" ) +
            rawLiteral( scripts[ i ].name, scripts[ i ].value );

        feedText( session, headersFrame( streamId, block, true, true ), now );

        UTF_REQUIRE( ! session.isClosed() );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 1U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL(
            events[ 0 ].errorCode.value(),
            Globals::ERROR_CODE_PROTOCOL_ERROR
            );
        UTF_REQUIRE( ! events[ 0 ].reason.empty() );

        const auto out = produceText( session, now );

        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_RST_STREAM ), 1U );
    }

    /*
     * The pseudo-header rules of 8.3, which need a whole list rather than one field
     */

    {
        std::vector< HpackFieldList > malformed;

        {
            HpackFieldList list;

            list.push_back( field( "x-regular", "v" ) );
            list.push_back( field( ":status", "200" ) );

            malformed.push_back( list );
        }

        {
            HpackFieldList list;

            list.push_back( field( ":status", "200" ) );
            list.push_back( field( ":status", "201" ) );

            malformed.push_back( list );
        }

        {
            HpackFieldList list;

            list.push_back( field( ":status", "20" ) );

            malformed.push_back( list );
        }

        {
            HpackFieldList list;

            list.push_back( field( ":status", "2xx" ) );

            malformed.push_back( list );
        }

        {
            HpackFieldList list;

            list.push_back( field( ":status", "101" ) );

            malformed.push_back( list );
        }

        {
            HpackFieldList list;

            list.push_back( field( ":method", "GET" ) );

            malformed.push_back( list );
        }

        {
            HpackFieldList list;

            list.push_back( field( "x-no-status", "v" ) );

            malformed.push_back( list );
        }

        for( std::size_t i = 0U; i < malformed.size(); ++i )
        {
            Session session( StreamRole::Client, now );
            PeerEncoder peer;

            settle( session, now );

            const auto streamId = session.submitRequest( makeRequest() );

            ( void ) produceText( session, now );

            feedText(
                session,
                headersFrame( streamId, peer.encode( malformed[ i ] ), true, true ),
                now
                );

            UTF_REQUIRE( ! session.isClosed() );

            const auto events = drain( session );

            UTF_REQUIRE_EQUAL( events.size(), 1U );
            UTF_REQUIRE( events[ 0 ].type == SessionEventType::StreamClosed );
            UTF_REQUIRE_EQUAL(
                events[ 0 ].errorCode.value(),
                Globals::ERROR_CODE_PROTOCOL_ERROR
                );
        }
    }

    /*
     * A trailer section carries no pseudo-headers and MUST end the stream (8.1)
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText( session, headersFrame( streamId, peer.response( "200" ), false, true ), now );

        ( void ) drain( session );

        HpackFieldList trailers;

        trailers.push_back( field( ":status", "200" ) );

        feedText( session, headersFrame( streamId, peer.encode( trailers ), true, true ), now );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 1U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL(
            events[ 0 ].errorCode.value(),
            Globals::ERROR_CODE_PROTOCOL_ERROR
            );
    }

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText( session, headersFrame( streamId, peer.response( "200" ), false, true ), now );

        ( void ) drain( session );

        HpackFieldList trailers;

        trailers.push_back( field( "x-checksum", "abc" ) );

        feedText(
            session,
            headersFrame( streamId, peer.encode( trailers ), false /* endStream */, true ),
            now
            );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 1U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::StreamClosed );
    }

    /*
     * An informational response which ends the stream leaves no final response - malformed (8.1)
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText( session, headersFrame( streamId, peer.response( "100" ), true, true ), now );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 1U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::StreamClosed );
    }

    /*
     * content-length and the DATA total must agree (8.1.1) - both too little and too much
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        HpackFieldList extra;

        extra.push_back( field( "content-length", "10" ) );

        feedText(
            session,
            headersFrame( streamId, peer.response( "200", extra ), false, true ),
            now
            );

        feedText( session, dataFrame( streamId, "short", true ), now );

        /*
         * TWO events and not three: the frame which ends a message short is judged BEFORE the
         * registry is told about it (contract 1 on the DATA path), so it is never delivered - the
         * body of a malformed message is not the caller's to use, and the alternative order puts
         * the delivery before the judgement
         */

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 2U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::Headers );
        UTF_REQUIRE( events[ 1 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL(
            events[ 1 ].errorCode.value(),
            Globals::ERROR_CODE_PROTOCOL_ERROR
            );
        UTF_REQUIRE( ! events[ 1 ].isMessageComplete );

        /*
         * AND THE PEER IS TOLD, which is what the ordering buys. The stream was HalfClosedLocal -
         * the ordinary client case - so judging after the transition would have closed it and 5.1
         * would forbid the RST_STREAM 8.1.1 demands; the caller would know and the peer would not
         */

        const auto out = produceText( session, now );

        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_RST_STREAM ), 1U );
    }

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        HpackFieldList extra;

        extra.push_back( field( "content-length", "2" ) );

        feedText(
            session,
            headersFrame( streamId, peer.response( "200", extra ), false, true ),
            now
            );

        feedText( session, dataFrame( streamId, "far too much", false ), now );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 2U );
        UTF_REQUIRE( events[ 1 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL(
            events[ 1 ].errorCode.value(),
            Globals::ERROR_CODE_PROTOCOL_ERROR
            );
    }

    /*
     * A 204 and a 304 are defined to carry no content, so a content-length on one is not checked
     * against a DATA total of zero (RFC 9110 8.6) - the one exception, and the one a naive
     * implementation gets wrong against real servers
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        HpackFieldList extra;

        extra.push_back( field( "content-length", "1234" ) );

        feedText(
            session,
            headersFrame( streamId, peer.response( "304", extra ), true, true ),
            now
            );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 2U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::Headers );
        UTF_REQUIRE( events[ 1 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL( events[ 1 ].errorCode.value(), Globals::ERROR_CODE_NO_ERROR );
        UTF_REQUIRE( events[ 1 ].isMessageComplete );
    }

    /*
     * te: trailers is the one connection-specific field HTTP/2 still permits (8.2.2), and only a
     * request may carry it (RFC 9110 10.1.4). So a response with it is malformed, in either spelling:
     * 'trailers' is a quoted ABNF literal, case-insensitive by RFC 5234 2.3
     */

    {
        for( const auto* const value : { "trailers", "Trailers" } )
        {
            Session session( StreamRole::Client, now );
            PeerEncoder peer;

            settle( session, now );

            const auto streamId = session.submitRequest( makeRequest() );

            ( void ) produceText( session, now );

            HpackFieldList extra;

            extra.push_back( field( "te", value ) );

            feedText(
                session,
                headersFrame( streamId, peer.response( "200", extra ), true, true ),
                now
                );

            const auto events = drain( session );

            UTF_REQUIRE_EQUAL( events.size(), 1U );
            UTF_REQUIRE( events[ 0 ].type == SessionEventType::StreamClosed );
            UTF_REQUIRE_EQUAL( events[ 0 ].errorCode.value(), Globals::ERROR_CODE_PROTOCOL_ERROR );
        }

        /*
         * And so is one with anything else on that field
         */

        Session second( StreamRole::Client, now );
        PeerEncoder secondPeer;

        settle( second, now );

        const auto other = second.submitRequest( makeRequest() );

        ( void ) produceText( second, now );

        HpackFieldList chunked;

        chunked.push_back( field( "te", "trailers, deflate" ) );

        feedText(
            second,
            headersFrame( other, secondPeer.response( "200", chunked ), true, true ),
            now
            );

        const auto refused = drain( second );

        UTF_REQUIRE_EQUAL( refused.size(), 1U );
        UTF_REQUIRE( refused[ 0 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL(
            refused[ 0 ].errorCode.value(),
            Globals::ERROR_CODE_PROTOCOL_ERROR
            );
    }
}

/**
 * @brief The message shape RFC 9113 8.1 defines, judged on the DATA path
 *
 * A message is an optional informational HEADERS, then ONE HEADERS, then zero or more DATA, then
 * optional trailers. Body octets before that header section are an invalid sequence of HTTP
 * messages, which 8.1.1 makes malformed - a stream error. nghttp2 refuses the same frame and goes
 * further, terminating the connection with PROTOCOL_ERROR ("DATA: stream not opened",
 * session_on_data_received_fail_fast); a stream error is what 8.1.1 asks for and it leaves the
 * other streams on the connection alone, so that is what this engine does
 */

UTF_AUTO_TEST_CASE( Session_DataPathValidationTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * DATA before any response at all: refused, and not delivered - the consumer must never see
     * body octets with no status to attach them to
     */

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText( session, dataFrame( streamId, "body", false ), now );

        UTF_REQUIRE( ! session.isClosed() );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 1U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL(
            events[ 0 ].errorCode.value(),
            Globals::ERROR_CODE_PROTOCOL_ERROR
            );

        const auto out = produceText( session, now );

        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_RST_STREAM ), 1U );
    }

    /*
     * An informational response is not the header section - 8.1 has the final HEADERS still to
     * come - so DATA after a 1xx is the same violation
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText(
            session,
            headersFrame( streamId, peer.response( "103" ), false, true ),
            now
            );

        feedText( session, dataFrame( streamId, "body", false ), now );

        UTF_REQUIRE( ! session.isClosed() );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 2U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::Headers );
        UTF_REQUIRE( events[ 0 ].isInformational );
        UTF_REQUIRE( events[ 1 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL(
            events[ 1 ].errorCode.value(),
            Globals::ERROR_CODE_PROTOCOL_ERROR
            );
    }

    /*
     * A RESPONSE WHICH MAY NOT CARRY CONTENT AND SENDS SOME IS MALFORMED - RFC 9110 sections
     * 9.3.2, 15.3.5 and 15.4.5. The three shapes are the response to a HEAD, a 204 and a 304, and
     * they are one arm rather than three because the session already tracks the single fact
     * behind them: this message expects no content
     *
     * It is not a nicety. A client which delivers a body the peer was not allowed to send is a
     * client two intermediaries can disagree with about where the response ended, which is the
     * shape of every response smuggling defect - and the octets arrive on a stream the caller was
     * told carries none
     */

    {
        struct Script
        {
            const char*     method;
            const char*     status;
        };

        const Script scripts[] =
        {
            { "HEAD", "200" },
            { "GET",  "204" },
            { "GET",  "304" },
        };

        for( std::size_t i = 0U; i < sizeof( scripts ) / sizeof( scripts[ 0 ] ); ++i )
        {
            Session session( StreamRole::Client, now );
            PeerEncoder peer;

            settle( session, now );

            const auto streamId = session.submitRequest(
                makeRequest( false /* hasBody */, scripts[ i ].method )
                );

            ( void ) produceText( session, now );

            feedText(
                session,
                headersFrame( streamId, peer.response( scripts[ i ].status ), false, true ),
                now
                );

            feedText( session, dataFrame( streamId, "body", false ), now );

            UTF_REQUIRE( ! session.isClosed() );

            const auto events = drain( session );

            UTF_REQUIRE_EQUAL( events.size(), 2U );
            UTF_REQUIRE( events[ 0 ].type == SessionEventType::Headers );

            /*
             * The octets never reach the caller: the stream is closed instead of a Data event
             */

            UTF_CHECK( events[ 1 ].type == SessionEventType::StreamClosed );
            UTF_CHECK_EQUAL(
                events[ 1 ].errorCode.value(),
                Globals::ERROR_CODE_PROTOCOL_ERROR
                );

            /*
             * And the peer is told, which is only possible because the judgement runs BEFORE the
             * registry is - a DATA frame carrying END_STREAM would otherwise have closed the
             * stream and 5.1 would forbid the RST_STREAM
             */

            UTF_CHECK_EQUAL(
                countFrames( produceText( session, now ), Globals::FRAME_TYPE_RST_STREAM ),
                1U
                );
        }
    }

    /*
     * THE CONTROL, AND IT IS THE POINT OF THE ARM'S SHAPE. A zero-length DATA frame carrying
     * END_STREAM is how a bodyless message legally ends, and rejecting "DATA on a 204" rather
     * than "content on a 204" would refuse it - breaking the ordinary completion of every
     * response this rule is about
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText( session, headersFrame( streamId, peer.response( "204" ), false, true ), now );

        feedText( session, dataFrame( streamId, std::string(), true /* endStream */ ), now );

        UTF_REQUIRE( ! session.isClosed() );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 3U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::Headers );
        UTF_REQUIRE( events[ 1 ].type == SessionEventType::Data );
        UTF_REQUIRE( events[ 1 ].endStream );
        UTF_REQUIRE( events[ 1 ].data.empty() );

        UTF_REQUIRE( events[ 2 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL( events[ 2 ].errorCode.value(), Globals::ERROR_CODE_NO_ERROR );
        UTF_REQUIRE( events[ 2 ].isMessageComplete );

        UTF_REQUIRE_EQUAL(
            countFrames( produceText( session, now ), Globals::FRAME_TYPE_RST_STREAM ),
            0U
            );
    }

    /*
     * The judgement does NOT take the state machine's place: a frame the stream may not receive
     * at all is still the registry's to answer, with the code 5.1 names for it, and judging first
     * there would answer a late DATA frame with PROTOCOL_ERROR where the peer is owed
     * STREAM_CLOSED. Session_StreamErrorOnClosedStreamTests pins that, on a HalfClosedRemote
     * stream and on one the peer had ended, and it is what the canReceive( ) guard here protects
     */
}

UTF_AUTO_TEST_CASE( Session_EarlyResponseTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * RFC 9113 8.1 - a complete response followed by RST_STREAM( NO_ERROR ) while we are still
     * uploading is a SUCCESS. We stop sending, and the closure says the message was complete,
     * which is what tells this apart from a peer resetting an unfinished exchange
     */

    Session session( StreamRole::Client, now );
    PeerEncoder peer;

    settle( session, now );

    const auto streamId = session.submitRequest( makeRequest( true /* hasBody */ ) );

    ( void ) produceText( session, now );

    session.provideBody( streamId, std::string( 100U, 'a' ), false /* endStream */ );

    HpackFieldList extra;

    extra.push_back( field( "content-length", "3" ) );

    feedText(
        session,
        headersFrame( streamId, peer.response( "413", extra ), false, true ),
        now
        );

    feedText( session, dataFrame( streamId, "no!", true ), now );

    ( void ) drain( session );

    feedText( session, rstStreamFrame( streamId, Globals::ERROR_CODE_NO_ERROR ), now );

    const auto events = drain( session );

    UTF_REQUIRE_EQUAL( events.size(), 1U );
    UTF_REQUIRE( events[ 0 ].type == SessionEventType::StreamClosed );
    UTF_REQUIRE_EQUAL( events[ 0 ].errorCode.value(), Globals::ERROR_CODE_NO_ERROR );
    UTF_REQUIRE( events[ 0 ].isMessageComplete );
    UTF_REQUIRE( ! events[ 0 ].isRetryable );

    /*
     * And the body we were still holding is dropped rather than written to a stream which is gone
     */

    UTF_REQUIRE( ! session.wantsWrite() );

    const auto out = produceText( session, now );

    UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_DATA ), 0U );
}

UTF_AUTO_TEST_CASE( Session_FlowControlTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * A WINDOW_UPDATE is sent when the CONSUMER took the bytes, never when they arrived - which is
     * the backpressure mechanism of the whole client (design 4.4, 5.3)
     *
     * ONE EXCEPTION, and the padding-only case below is it: PADDING is credited on arrival, because
     * nobody will ever consume it. That is not a hole in the backpressure - the octets a consumer
     * could take are still held until it takes them - it is the only way the window a padding
     * frame spent can ever come back
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText( session, headersFrame( streamId, peer.response( "200" ), false, true ), now );

        /*
         * 40000 octets, in frames no larger than the 16384 we advertised - one frame of 40000
         * would be a FRAME_SIZE_ERROR before any of this was reached
         */

        feedText( session, dataFrame( streamId, std::string( 16384U, 'd' ), false ), now );
        feedText( session, dataFrame( streamId, std::string( 16384U, 'd' ), false ), now );
        feedText( session, dataFrame( streamId, std::string( 7232U, 'd' ), false ), now );

        ( void ) drain( session );

        /*
         * Arrived, not consumed - so nothing is advertised back and the window has really shrunk
         */

        UTF_REQUIRE_EQUAL(
            countFrames( produceText( session, now ), Globals::FRAME_TYPE_WINDOW_UPDATE ),
            0U
            );

        UTF_REQUIRE_EQUAL(
            session.streamReceiveWindow( streamId ),
            static_cast< std::int32_t >( 65535 - 40000 )
            );

        /*
         * Below the half-window threshold nothing goes out yet
         */

        session.consumed( streamId, 1000U );

        UTF_REQUIRE_EQUAL(
            countFrames( produceText( session, now ), Globals::FRAME_TYPE_WINDOW_UPDATE ),
            0U
            );

        session.consumed( streamId, 39000U );

        const auto out = produceText( session, now );

        /*
         * One for the stream and one for the connection, both past their thresholds now
         */

        UTF_REQUIRE_EQUAL(
            countFrames( out, Globals::FRAME_TYPE_WINDOW_UPDATE ),
            2U
            );

        UTF_REQUIRE_EQUAL(
            session.streamReceiveWindow( streamId ),
            static_cast< std::int32_t >( Globals::INITIAL_WINDOW_SIZE_DEFAULT )
            );
    }

    /*
     * The padding of a DATA frame spends the window and is credited back at once, because nobody
     * will ever consume it - consumed( ) is about the octets the caller actually received
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText( session, headersFrame( streamId, peer.response( "200" ), false, true ), now );

        std::string padded;

        padded.push_back( static_cast< char >( 4 ) );
        padded.append( "body" );
        padded.append( 4U, '\0' );

        feedText(
            session,
            makeFrame( Globals::FRAME_TYPE_DATA, Globals::FRAME_FLAG_PADDED, streamId, padded ),
            now
            );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 2U );
        UTF_REQUIRE_EQUAL( events[ 1 ].data, std::string( "body" ) );

        /*
         * Nine octets arrived, of which five were padding and its length - the window is down by
         * all nine, and five of them have already been given back
         */

        UTF_REQUIRE_EQUAL(
            session.streamReceiveWindow( streamId ),
            static_cast< std::int32_t >( 65535 - 9 )
            );

        session.consumed( streamId, 4U );

        UTF_REQUIRE( ! session.isClosed() );
    }

    /*
     * A PADDING-ONLY FRAME HAS TO ADVERTISE THE CREDIT ITSELF, and it is the one case the rule
     * above does not reach: crediting is not advertising, and the only site which advertises a
     * stream's credit is consumed( ) - which a caller reaches by taking bytes. A frame of pure
     * padding delivers no bytes to take, so nobody ever calls it, and a stream receiving only
     * such frames never replenishes the window it is spending
     */

    {
        Http2Profile eager;

        /*
         * A threshold of 40 rather than the default half-window, so one frame of the 255 octets
         * of padding a DATA frame can carry is past it - the rule under test is when the credit
         * is advertised, not how much has to pile up first
         */

        eager.windowUpdateThreshold = 40U;

        Session session( StreamRole::Client, now, eager );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText( session, headersFrame( streamId, peer.response( "200" ), false, true ), now );

        ( void ) drain( session );
        ( void ) produceText( session, now );

        std::string padded;

        padded.push_back( static_cast< char >( 60 ) );
        padded.append( 60U, '\0' );

        feedText(
            session,
            makeFrame( Globals::FRAME_TYPE_DATA, Globals::FRAME_FLAG_PADDED, streamId, padded ),
            now
            );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 1U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::Data );
        UTF_REQUIRE( events[ 0 ].data.empty() );

        const auto out = produceText( session, now );

        /*
         * PER STREAM IDENTIFIER, because counting WINDOW_UPDATE frames by type alone cannot tell
         * the stream's from the connection's - and it is the STREAM's which was missing
         */

        UTF_CHECK_EQUAL(
            countFramesForStream( out, Globals::FRAME_TYPE_WINDOW_UPDATE, streamId ),
            1U
            );

        UTF_CHECK_EQUAL(
            countFramesForStream(
                out,
                Globals::FRAME_TYPE_WINDOW_UPDATE,
                Globals::STREAM_ID_CONNECTION
                ),
            1U
            );

        /*
         * And the window really is back where it started, which is what the advertisement means
         */

        UTF_REQUIRE_EQUAL(
            session.streamReceiveWindow( streamId ),
            static_cast< std::int32_t >( Globals::INITIAL_WINDOW_SIZE_DEFAULT )
            );
    }

    /*
     * A peer which overruns the STREAM window gets a stream error and the connection survives it
     */

    {
        Http2Profile smaller;

        smaller.settings.push_back( setting( Globals::SETTINGS_INITIAL_WINDOW_SIZE, 100U ) );

        Session session( StreamRole::Client, now, smaller );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        UTF_REQUIRE_EQUAL( session.streamReceiveWindow( streamId ), 100 );

        feedText( session, headersFrame( streamId, peer.response( "200" ), false, true ), now );
        feedText( session, dataFrame( streamId, std::string( 200U, 'x' ), false ), now );

        UTF_REQUIRE( ! session.isClosed() );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 2U );
        UTF_REQUIRE( events[ 1 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL(
            events[ 1 ].errorCode.value(),
            Globals::ERROR_CODE_FLOW_CONTROL_ERROR
            );
    }

    /*
     * A peer which overruns the CONNECTION window ends the connection (6.9.1)
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto first = session.submitRequest( makeRequest() );
        const auto second = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText( session, headersFrame( first, peer.response( "200" ), false, true ), now );
        feedText( session, headersFrame( second, peer.response( "200" ), false, true ), now );

        /*
         * Split across two streams, so that it is unambiguously the CONNECTION window which runs
         * out: neither stream has spent more than half of its own
         */

        const std::string chunk( 16384U, 'x' );

        feedText( session, dataFrame( first, chunk, false ), now );
        feedText( session, dataFrame( first, chunk, false ), now );
        feedText( session, dataFrame( second, chunk, false ), now );

        UTF_REQUIRE( ! session.isClosed() );

        feedText( session, dataFrame( second, chunk, false ), now );

        UTF_REQUIRE( session.isClosed() );
        UTF_REQUIRE_EQUAL(
            session.connectionErrorCode(),
            Globals::ERROR_CODE_FLOW_CONTROL_ERROR
            );
    }
}

UTF_AUTO_TEST_CASE( Session_WriteSchedulingTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * CONTROL FRAMES PRECEDE EVERYTHING. A PING arriving while a request and a body are waiting to
     * go out is acknowledged first, because an acknowledgement a peer is waiting for must not
     * queue behind a megabyte of upload
     */

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest( true /* hasBody */ ) );

        session.provideBody( streamId, std::string( 100U, 'b' ), true /* endStream */ );

        feedText( session, pingFrame( "12345678", false ), now );

        const auto out = produceText( session, now );
        const auto types = frameTypes( out );

        UTF_REQUIRE_EQUAL( types.size(), 3U );
        UTF_REQUIRE_EQUAL( types[ 0 ], Globals::FRAME_TYPE_PING );
        UTF_REQUIRE_EQUAL( types[ 1 ], Globals::FRAME_TYPE_HEADERS );
        UTF_REQUIRE_EQUAL( types[ 2 ], Globals::FRAME_TYPE_DATA );
    }

    /*
     * A HEADER BLOCK AND ITS CONTINUATION FRAMES ARE ONE UNIT. A block larger than the peer's
     * SETTINGS_MAX_FRAME_SIZE is split, and nothing may appear between the pieces - which here is
     * structural rather than a rule to remember, since the whole block is one element of the queue
     */

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        auto request = makeRequest();

        request.headers.append( "x-large", std::string( 100000U, 'h' ) );

        const auto streamId = session.submitRequest( request );

        UTF_REQUIRE_EQUAL( streamId, 1U );

        session.ping( reinterpret_cast< const std::uint8_t* >( "87654321" ) );

        const auto out = produceText( session, now );
        const auto types = frameTypes( out );

        UTF_REQUIRE( types.size() >= 4U );

        UTF_REQUIRE_EQUAL( types[ 0 ], Globals::FRAME_TYPE_PING );
        UTF_REQUIRE_EQUAL( types[ 1 ], Globals::FRAME_TYPE_HEADERS );

        for( std::size_t i = 2U; i < types.size(); ++i )
        {
            UTF_REQUIRE_EQUAL( types[ i ], Globals::FRAME_TYPE_CONTINUATION );
        }

        /*
         * END_HEADERS is clear on the HEADERS and on every CONTINUATION but the last
         */

        UTF_REQUIRE_EQUAL(
            static_cast< std::uint8_t >( out[ 9U + 8U + 4U ] ) &
                Globals::FRAME_FLAG_END_HEADERS,
            0U
            );
    }

    /*
     * ... AND THE PRIORITY FIELDS ARE INSIDE THAT BUDGET, NOT ON TOP OF IT. A profile which sets
     * headersPriority adds five octets - E, Stream Dependency and Weight - to the HEADERS frame,
     * and they are counted in its Length like any other payload (RFC 9113 6.2). A first fragment
     * sized at the whole of the peer's SETTINGS_MAX_FRAME_SIZE therefore produces a frame the
     * peer must answer with FRAME_SIZE_ERROR, which is a connection error (4.2)
     */

    {
        Http2Profile prioritized;

        prioritized.headersPriority.isSet = true;
        prioritized.headersPriority.streamDependency = 0U;
        prioritized.headersPriority.weight = 255U;
        prioritized.headersPriority.exclusive = true;

        Session session( StreamRole::Client, now, prioritized );

        settle( session, now );

        auto request = makeRequest();

        request.headers.append( "x-large", std::string( 100000U, 'h' ) );

        ( void ) session.submitRequest( request );

        const auto out = produceText( session, now );
        const auto types = frameTypes( out );
        const auto lengths = frameLengths( out );

        UTF_REQUIRE( types.size() >= 2U );
        UTF_REQUIRE_EQUAL( types[ 0 ], Globals::FRAME_TYPE_HEADERS );

        /*
         * The flag is asserted so that this cannot pass by the priority never being emitted at all
         */

        UTF_REQUIRE_EQUAL(
            static_cast< std::uint8_t >( out[ 4U ] ) & Globals::FRAME_FLAG_PRIORITY,
            static_cast< std::uint8_t >( Globals::FRAME_FLAG_PRIORITY )
            );

        /*
         * The first fragment fills the budget exactly - the five octets come out of it rather
         * than being added to it - and every frame after it is within the same bound
         */

        UTF_REQUIRE_EQUAL( lengths[ 0 ], session.peerMaxFrameSize() );

        for( std::size_t i = 0U; i < lengths.size(); ++i )
        {
            UTF_REQUIRE( lengths[ i ] <= session.peerMaxFrameSize() );
        }
    }

    /*
     * DATA IS SCHEDULED BY RFC 9218 URGENCY, lowest number first
     */

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        auto background = makeRequest( true );

        background.priority.urgency = 6U;
        background.priority.incremental = true;

        auto urgent = makeRequest( true );

        urgent.priority.urgency = 1U;
        urgent.priority.incremental = true;

        const auto backgroundId = session.submitRequest( background );
        const auto urgentId = session.submitRequest( urgent );

        ( void ) produceText( session, now );

        session.provideBody( backgroundId, std::string( 10U, 'b' ), true );
        session.provideBody( urgentId, std::string( 10U, 'u' ), true );

        const auto out = produceText( session, now );

        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_DATA ), 2U );

        /*
         * The urgent stream's frame is first although its identifier is higher
         */

        UTF_REQUIRE_EQUAL(
            static_cast< std::uint8_t >( out[ 8 ] ),
            static_cast< std::uint8_t >( urgentId )
            );

        UTF_REQUIRE_EQUAL(
            static_cast< std::uint8_t >( out[ 9 + 10 + 8 ] ),
            static_cast< std::uint8_t >( backgroundId )
            );
    }

    /*
     * Within one urgency band the incremental streams share it round-robin, so a long upload
     * cannot starve its peers
     */

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        auto shared = makeRequest( true );

        shared.priority.incremental = true;

        const auto first = session.submitRequest( shared );
        const auto second = session.submitRequest( shared );

        ( void ) produceText( session, now );

        session.provideBody( first, std::string( 10U, 'a' ), false );
        session.provideBody( second, std::string( 10U, 'b' ), false );

        const auto out = produceText( session, now );

        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_DATA ), 2U );
        UTF_REQUIRE_EQUAL(
            static_cast< std::uint8_t >( out[ 8 ] ),
            static_cast< std::uint8_t >( first )
            );
        UTF_REQUIRE_EQUAL(
            static_cast< std::uint8_t >( out[ 9 + 10 + 8 ] ),
            static_cast< std::uint8_t >( second )
            );

        session.provideBody( first, std::string( 10U, 'a' ), false );
        session.provideBody( second, std::string( 10U, 'b' ), false );

        const auto again = produceText( session, now );

        /*
         * The cursor left off at the second stream, so the wrap puts the first one next
         */

        UTF_REQUIRE_EQUAL(
            static_cast< std::uint8_t >( again[ 8 ] ),
            static_cast< std::uint8_t >( first )
            );
    }

    /*
     * BODIES ARE PULLED. bodyBytesWanted( ) is what a caller may hand over, and it is bounded by
     * both windows and by the peer's maximum frame size - so an upload never buffers ahead of the
     * peer, whatever the caller has ready
     */

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest( true ) );

        ( void ) produceText( session, now );

        UTF_REQUIRE_EQUAL(
            session.bodyBytesWanted( streamId ),
            static_cast< std::size_t >( Globals::MAX_FRAME_SIZE_DEFAULT )
            );

        session.provideBody(
            streamId,
            std::string( static_cast< std::size_t >( Globals::MAX_FRAME_SIZE_DEFAULT ), 'x' ),
            false
            );

        UTF_REQUIRE_EQUAL( session.bodyBytesWanted( streamId ), 0U );

        UTF_REQUIRE_THROW_MESSAGE(
            session.provideBody( streamId, "one too many", false ),
            UnexpectedException,
            "More HTTP/2 body was provided than the session asked for"
            );

        const auto out = produceText( session, now );

        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_DATA ), 1U );

        /*
         * 16384 octets of the 65535 window are gone, and the peer's maximum frame size still caps
         * what may be handed over next
         */

        UTF_REQUIRE_EQUAL(
            session.streamSendWindow( streamId ),
            static_cast< std::int32_t >( 65535 - 16384 )
            );

        UTF_REQUIRE_EQUAL(
            session.bodyBytesWanted( streamId ),
            static_cast< std::size_t >( Globals::MAX_FRAME_SIZE_DEFAULT )
            );
    }

    /*
     * A shut window stops the pull dead, and the peer's WINDOW_UPDATE is what reopens it
     */

    {
        Http2Profile tiny;

        Session session( StreamRole::Client, now, tiny );

        settle(
            session,
            now,
            std::vector< Http2Setting >(
                1U,
                setting( Globals::SETTINGS_INITIAL_WINDOW_SIZE, 10U )
                )
            );

        const auto streamId = session.submitRequest( makeRequest( true ) );

        ( void ) produceText( session, now );

        UTF_REQUIRE_EQUAL( session.bodyBytesWanted( streamId ), 10U );

        session.provideBody( streamId, "0123456789", false );

        ( void ) produceText( session, now );

        UTF_REQUIRE_EQUAL( session.bodyBytesWanted( streamId ), 0U );
        UTF_REQUIRE( ! session.wantsWrite() );

        feedText( session, windowUpdateFrame( streamId, 5U ), now );

        UTF_REQUIRE_EQUAL( session.bodyBytesWanted( streamId ), 5U );

        /*
         * Even with the window shut the caller can always say that the body is over
         */

        session.provideBody( streamId, std::string(), true /* endStream */ );

        const auto out = produceText( session, now );

        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_DATA ), 1U );
    }
}

UTF_AUTO_TEST_CASE( Session_LimitsTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * Design 4.6, row by row. Every one is configurable and every breach is stated here, because a
     * limit which is never exercised is a limit which is wrong
     */

    {
        UTF_REQUIRE_EQUAL(
            SessionLimits().maxDecodedHeaderListSize,
            static_cast< std::uint32_t >( 64U * 1024U )
            );

        UTF_REQUIRE_EQUAL(
            SessionLimits().maxCompressedHeaderBlockSize,
            static_cast< std::uint32_t >( 256U * 1024U )
            );

        UTF_REQUIRE_EQUAL(
            SessionLimits().maxContinuationFramesPerBlock,
            static_cast< std::uint32_t >( 64 )
            );

        UTF_REQUIRE_EQUAL(
            SessionLimits().maxQueuedControlFrameBytes,
            static_cast< std::uint32_t >( 64U * 1024U )
            );

        UTF_REQUIRE_EQUAL(
            SessionLimits().maxInboundSettingsPerSecond,
            static_cast< std::uint32_t >( 100 )
            );

        UTF_REQUIRE_EQUAL(
            SessionLimits().maxInboundPingsPerSecond,
            static_cast< std::uint32_t >( 10000 )
            );

        UTF_REQUIRE_EQUAL(
            SessionLimits().maxRememberedClosedStreams,
            static_cast< std::uint32_t >( 1000 )
            );

        UTF_REQUIRE_EQUAL(
            SessionLimits().rememberedClosedStreamTimeoutInSeconds,
            static_cast< std::uint32_t >( 30 )
            );
    }

    /*
     * Compressed header-block octets - a connection error with ENHANCE_YOUR_CALM
     */

    {
        SessionLimits limits;

        limits.maxCompressedHeaderBlockSize = 64U;

        Session session( StreamRole::Client, now, Http2Profile(), limits );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        HpackFieldList big;

        big.push_back( field( ":status", "200" ) );
        big.push_back( field( "x-big", std::string( 200U, 'v' ) ) );

        feedText( session, headersFrame( streamId, peer.encode( big ), true, true ), now );

        UTF_REQUIRE( session.isClosed() );
        UTF_REQUIRE_EQUAL(
            session.connectionErrorCode(),
            Globals::ERROR_CODE_ENHANCE_YOUR_CALM
            );
    }

    /*
     * CONTINUATION frames per block
     */

    {
        SessionLimits limits;

        limits.maxContinuationFramesPerBlock = 2U;

        Session session( StreamRole::Client, now, Http2Profile(), limits );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        const auto block = peer.response( "200" );

        std::string script = headersFrame( streamId, std::string(), false, false );

        for( std::size_t i = 0U; i < 3U; ++i )
        {
            script += continuationFrame( streamId, std::string(), false );
        }

        script += continuationFrame( streamId, block, true );

        feedText( session, script, now );

        UTF_REQUIRE( session.isClosed() );
        UTF_REQUIRE_EQUAL(
            session.connectionErrorCode(),
            Globals::ERROR_CODE_ENHANCE_YOUR_CALM
            );
    }

    /*
     * Control-frame octets owed to a peer which will not read them
     */

    {
        SessionLimits limits;

        limits.maxQueuedControlFrameBytes = 100U;

        Session session( StreamRole::Client, now, Http2Profile(), limits );

        settle( session, now );

        std::string script;

        for( std::size_t i = 0U; i < 20U; ++i )
        {
            script += pingFrame( "12345678", false );
        }

        feedText( session, script, now );

        UTF_REQUIRE( session.isClosed() );
        UTF_REQUIRE_EQUAL(
            session.connectionErrorCode(),
            Globals::ERROR_CODE_ENHANCE_YOUR_CALM
            );
    }

    /*
     * Inbound PINGs per second, with the window sliding
     */

    {
        SessionLimits limits;

        limits.maxInboundPingsPerSecond = 3U;
        limits.maxQueuedControlFrameBytes = 1024U * 1024U;

        Session session( StreamRole::Client, now, Http2Profile(), limits );

        settle( session, now );

        feedText( session, pingFrame( "12345678", false ), now + time::seconds( 1 ) );
        feedText( session, pingFrame( "12345678", false ), now + time::seconds( 1 ) );
        feedText( session, pingFrame( "12345678", false ), now + time::seconds( 1 ) );

        UTF_REQUIRE( ! session.isClosed() );

        /*
         * A second later the count starts again, so a steady trickle is never refused
         */

        feedText( session, pingFrame( "12345678", false ), now + time::seconds( 2 ) );
        feedText( session, pingFrame( "12345678", false ), now + time::seconds( 2 ) );
        feedText( session, pingFrame( "12345678", false ), now + time::seconds( 2 ) );

        UTF_REQUIRE( ! session.isClosed() );

        feedText( session, pingFrame( "12345678", false ), now + time::seconds( 2 ) );

        UTF_REQUIRE( session.isClosed() );
        UTF_REQUIRE_EQUAL(
            session.connectionErrorCode(),
            Globals::ERROR_CODE_ENHANCE_YOUR_CALM
            );
    }

    /*
     * The decoded header list size - the first row of the table, and the only one which is a
     * STREAM reset rather than a connection error, because the block was still consumed to the
     * last octet and the dynamic table is in step
     */

    {
        Http2Profile bounded;

        bounded.settings.push_back( setting( Globals::SETTINGS_MAX_HEADER_LIST_SIZE, 80U ) );

        SessionLimits limits;

        limits.maxDecodedHeaderListSize = 80U;

        Session session( StreamRole::Client, now, bounded, limits );
        PeerEncoder peer;

        settle( session, now );

        const auto first = session.submitRequest( makeRequest() );
        const auto second = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        HpackFieldList big;

        big.push_back( field( ":status", "200" ) );
        big.push_back( field( "x-long", std::string( 120U, 'v' ) ) );

        feedText( session, headersFrame( first, peer.encode( big ), true, true ), now );

        UTF_REQUIRE( ! session.isClosed() );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 1U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL(
            events[ 0 ].errorCode.value(),
            Globals::ERROR_CODE_ENHANCE_YOUR_CALM
            );

        /*
         * And the connection is still good: the table tracked the block we discarded, so a block
         * which indexes what it added still decodes
         */

        feedText( session, headersFrame( second, peer.encode( big ), true, true ), now );

        UTF_REQUIRE( ! session.isClosed() );
    }

    /*
     * Row 6, the remembered closed streams, has its defaults asserted above and its behaviour in
     * the registry's own cases (S2.4) rather than here - it is the one row of the table whose
     * breach is not a frame this engine answers
     *
     * The two rows which are deliberately NOT the session's - the buffered response body cap
     * belongs to the request task (design 5.3) and the retry budget to the pool (D6). What the
     * engine owes the second is the retryable flag, which Session_GoAwayAndRetryTests pins
     */
}

/**
 * @brief Design 4.6 row 1 again, from the other side: what bounds the decoded list when the
 * profile advertises NOTHING
 *
 * The L3 review found the bound applied only on the peer's acknowledgement of a
 * SETTINGS_MAX_HEADER_LIST_SIZE we advertised, so the default profile - which advertises none -
 * never got one, and no profile had one before the ack. HPACK expands: one 4 KB dynamic entry
 * named by a one-octet index some quarter of a million times is a 256 KB block and a gigabyte of
 * fields. That is the bomb this row exists to close, and the limits row closes it from
 * construction
 */

UTF_AUTO_TEST_CASE( Session_DecodedHeaderListBoundTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * The DEFAULT profile, which advertises nothing at all, is bounded from construction
     */

    {
        Session session( StreamRole::Client, now );

        UTF_REQUIRE_EQUAL(
            session.maxDecodedHeaderListSize(),
            static_cast< std::size_t >( Globals::MAX_DECODED_HEADER_LIST_SIZE_DEFAULT )
            );

        settle( session, now );

        UTF_REQUIRE_EQUAL(
            session.maxDecodedHeaderListSize(),
            static_cast< std::size_t >( Globals::MAX_DECODED_HEADER_LIST_SIZE_DEFAULT )
            );
    }

    /*
     * And the bound bites: the same block the advertised-value case uses, refused on the default
     * profile with a small row and no SETTINGS_MAX_HEADER_LIST_SIZE anywhere. The stream dies,
     * the connection does not, and the dynamic table is still in step afterwards
     */

    {
        SessionLimits limits;

        limits.maxDecodedHeaderListSize = 80U;

        Session session( StreamRole::Client, now, Http2Profile(), limits );
        PeerEncoder peer;

        settle( session, now );

        const auto first = session.submitRequest( makeRequest() );
        const auto second = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        HpackFieldList big;

        big.push_back( field( ":status", "200" ) );
        big.push_back( field( "x-long", std::string( 120U, 'v' ) ) );

        feedText( session, headersFrame( first, peer.encode( big ), true, true ), now );

        UTF_REQUIRE( ! session.isClosed() );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 1U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL(
            events[ 0 ].errorCode.value(),
            Globals::ERROR_CODE_ENHANCE_YOUR_CALM
            );

        const auto out = produceText( session, now );

        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_RST_STREAM ), 1U );

        feedText( session, headersFrame( second, peer.encode( big ), true, true ), now );

        UTF_REQUIRE( ! session.isClosed() );
    }

    /*
     * A profile which advertises MORE than the row raises it, and from construction - we told the
     * peer it may send that much, and a peer which read our SETTINGS may do so before it has
     * acknowledged them
     */

    {
        Http2Profile generous;

        generous.settings.push_back(
            setting( Globals::SETTINGS_MAX_HEADER_LIST_SIZE, 100000U )
            );

        Session session( StreamRole::Client, now, generous );

        UTF_REQUIRE_EQUAL(
            session.maxDecodedHeaderListSize(),
            static_cast< std::size_t >( 100000 )
            );

        settle( session, now );

        UTF_REQUIRE_EQUAL(
            session.maxDecodedHeaderListSize(),
            static_cast< std::size_t >( 100000 )
            );
    }
}

UTF_AUTO_TEST_CASE( Session_DuplicateProfileSettingTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * RFC 9113 6.5.3 - "The values in the SETTINGS frame MUST be processed in the order they
     * appear" - so a profile which names an id twice advertises the LAST of the two, and that is
     * the value every reader of the profile has to use. A profile is ours, so a repeat in it is a
     * configuration mistake and not hostile input; what makes it worth a case is that reading the
     * first entry is SILENT - the session would use one number, advertise another, and then
     * change its mind at the acknowledgement, which processes the list in order and so lands on
     * the last value anyway
     */

    Http2Profile profile;

    profile.settings.push_back( setting( Globals::SETTINGS_HEADER_TABLE_SIZE, 65536U ) );
    profile.settings.push_back( setting( Globals::SETTINGS_MAX_HEADER_LIST_SIZE, 200000U ) );
    profile.settings.push_back( setting( Globals::SETTINGS_HEADER_TABLE_SIZE, 32768U ) );
    profile.settings.push_back( setting( Globals::SETTINGS_MAX_HEADER_LIST_SIZE, 100000U ) );

    Session session( StreamRole::Client, now, profile );

    /*
     * Both construction-time readers of the profile take the later entry for their own id.
     * Reading the first would give 65536 and 200000 here
     */

    UTF_REQUIRE_EQUAL( session.hpackDecoderCeiling(), static_cast< std::size_t >( 32768 ) );
    UTF_REQUIRE_EQUAL(
        session.maxDecodedHeaderListSize(),
        static_cast< std::size_t >( 100000 )
        );

    /*
     * And the duplicate still goes out verbatim, in the profile's own order: the list is a
     * fingerprint, which is why deduplicating it or refusing it is not an option, and why the
     * engine's job is to read it the way the peer will
     */

    const auto opening = produceText( session, now );

    std::string expected = Globals::g_connectionPreface;

    auto advertised = profile.settings;

    advertised.push_back( setting( Globals::SETTINGS_ENABLE_PUSH, 0U ) );

    expected += settingsFrame( advertised );

    UTF_REQUIRE_EQUAL( opening, expected );

    /*
     * The acknowledgement applies the same last value to both, so nothing moves when it arrives -
     * which is the agreement the first-entry read gave up
     */

    settle( session, now );

    UTF_REQUIRE_EQUAL( session.hpackDecoderCeiling(), static_cast< std::size_t >( 32768 ) );
    UTF_REQUIRE_EQUAL(
        session.maxDecodedHeaderListSize(),
        static_cast< std::size_t >( 100000 )
        );
}

UTF_AUTO_TEST_CASE( Session_PushPromiseAndPingTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * D11 - server push is disabled, we say so on every connection, and a PUSH_PROMISE which
     * arrives anyway is a connection error (8.4)
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        const auto payload = uint32Octets( 2U ) + peer.response( "200" );

        feedText(
            session,
            makeFrame(
                Globals::FRAME_TYPE_PUSH_PROMISE,
                Globals::FRAME_FLAG_END_HEADERS,
                streamId,
                payload
                ),
            now
            );

        UTF_REQUIRE( session.isClosed() );
        UTF_REQUIRE_EQUAL( session.connectionErrorCode(), Globals::ERROR_CODE_PROTOCOL_ERROR );

        const auto out = produceText( session, now );

        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_GOAWAY ), 1U );
    }

    /*
     * A server enabling push is a connection error too - 6.5.2 says a client must treat
     * SETTINGS_ENABLE_PUSH set to anything but zero that way
     */

    {
        Session session( StreamRole::Client, now );

        ( void ) produceText( session, now );

        feedText(
            session,
            settingsFrame(
                std::vector< Http2Setting >(
                    1U,
                    setting( Globals::SETTINGS_ENABLE_PUSH, 1U )
                    )
                ),
            now
            );

        UTF_REQUIRE( session.isClosed() );
        UTF_REQUIRE_EQUAL( session.connectionErrorCode(), Globals::ERROR_CODE_PROTOCOL_ERROR );
    }

    /*
     * A PING is echoed back unexamined (6.7), and an acknowledgement of ours is an event
     */

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        feedText( session, pingFrame( "opaque!!", false ), now );

        const auto out = produceText( session, now );

        UTF_REQUIRE_EQUAL( out, pingFrame( "opaque!!", true ) );

        session.ping( reinterpret_cast< const std::uint8_t* >( "mine!!!!" ) );

        UTF_REQUIRE_EQUAL( produceText( session, now ), pingFrame( "mine!!!!", false ) );

        feedText( session, pingFrame( "mine!!!!", true ), now );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 1U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::PingAcknowledged );
        UTF_REQUIRE_EQUAL( events[ 0 ].pingData, std::string( "mine!!!!" ) );
    }

    /*
     * The peer's SETTINGS are applied on receipt and acknowledged (6.5.3), and an identifier we do
     * not interpret survives being read - the Safari shape of design 6.4 carries two of them
     */

    {
        Session session( StreamRole::Client, now );

        ( void ) produceText( session, now );

        std::vector< Http2Setting > peerSettings;

        peerSettings.push_back( setting( Globals::SETTINGS_MAX_CONCURRENT_STREAMS, 100U ) );
        peerSettings.push_back( setting( Globals::SETTINGS_MAX_FRAME_SIZE, 32768U ) );
        peerSettings.push_back( setting( 0x08U, 1U ) );
        peerSettings.push_back( setting( 0x09U, 1U ) );

        feedText( session, settingsFrame( peerSettings ), now );

        UTF_REQUIRE( session.peerLimitsConcurrentStreams() );
        UTF_REQUIRE_EQUAL( session.peerMaxConcurrentStreams(), 100U );
        UTF_REQUIRE_EQUAL( session.peerMaxFrameSize(), 32768U );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 1U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::SettingsReceived );
        UTF_REQUIRE_EQUAL( events[ 0 ].settings.size(), 4U );
        UTF_REQUIRE_EQUAL( events[ 0 ].settings[ 2 ].id.value(), static_cast< std::uint16_t >( 8 ) );

        UTF_REQUIRE_EQUAL( produceText( session, now ), settingsAckFrame() );
    }

    /*
     * A peer's SETTINGS_MAX_FRAME_SIZE outside the range of 4.2 is a connection error
     */

    {
        Session session( StreamRole::Client, now );

        ( void ) produceText( session, now );

        feedText(
            session,
            settingsFrame(
                std::vector< Http2Setting >(
                    1U,
                    setting( Globals::SETTINGS_MAX_FRAME_SIZE, 1024U )
                    )
                ),
            now
            );

        UTF_REQUIRE( session.isClosed() );
        UTF_REQUIRE_EQUAL( session.connectionErrorCode(), Globals::ERROR_CODE_PROTOCOL_ERROR );
    }

    /*
     * The peer's SETTINGS_HEADER_TABLE_SIZE bounds OUR encoder, which is the mirror of contract 2
     *
     * AND THE PROTOCOL'S INITIAL VALUE BOUNDS IT BEFORE THE PEER HAS SAID ANYTHING - H12, and
     * this block used to assert the opposite. RFC 9113 6.5.2 gives the setting an initial value
     * of 4096, so until a peer advertises otherwise its DECODER holds a 4096-octet table; a
     * profile asking for 65536 was taken at its word, and we indexed entries the peer had already
     * evicted with no dynamic table size update to say anything about it
     *
     * The profile's capacity is not lost, it is DEFERRED to the moment the peer permits it - so
     * the peer here advertises 16384, BETWEEN the protocol default and the profile's ask, which
     * is what makes the raise real rather than a no-op. The block that used to be here had the
     * peer advertise exactly 4096: it stayed green after the fix while its own comment, "the new
     * capacity is signalled at the start of the next block", became FALSE, because nothing
     * changed and nothing was signalled. That control is kept below, as a control, and now
     * asserts the absence it was always really about
     */

    {
        Http2Profile profile;

        profile.hpackEncoderTableSize = 65536U;

        Session session( StreamRole::Client, now, profile );

        UTF_REQUIRE_EQUAL(
            session.hpackEncoderTableCapacity(),
            static_cast< std::size_t >( Globals::HEADER_TABLE_SIZE_DEFAULT )
            );

        ( void ) produceText( session, now );

        feedText(
            session,
            settingsFrame(
                std::vector< Http2Setting >(
                    1U,
                    setting( Globals::SETTINGS_HEADER_TABLE_SIZE, 16384U )
                    )
                ),
            now
            );

        UTF_REQUIRE_EQUAL( session.peerHeaderTableSize(), 16384U );

        /*
         * The new capacity is signalled at the start of the next block, which is RFC 7541 4.2
         */

        ( void ) session.submitRequest( makeRequest() );

        const auto produced = produceText( session, now );

        UTF_REQUIRE_EQUAL(
            session.hpackEncoderTableCapacity(),
            static_cast< std::size_t >( 16384 )
            );

        UTF_REQUIRE( headerBlockOpensWithSizeUpdate( produced ) );
    }

    /*
     * THE CONTROL - a peer which advertises exactly the protocol default. min( 65536, 4096 ) is
     * what the encoder already holds, setDynamicTableCapacity( ) returns without arming an update
     * for a value equal to the current one, and so NOTHING is signalled. Without this the case
     * above could not tell "announced because it changed" from "announces every block"
     */

    {
        Http2Profile profile;

        profile.hpackEncoderTableSize = 65536U;

        Session session( StreamRole::Client, now, profile );

        ( void ) produceText( session, now );

        feedText(
            session,
            settingsFrame(
                std::vector< Http2Setting >(
                    1U,
                    setting( Globals::SETTINGS_HEADER_TABLE_SIZE, 4096U )
                    )
                ),
            now
            );

        UTF_REQUIRE_EQUAL( session.peerHeaderTableSize(), 4096U );

        ( void ) session.submitRequest( makeRequest() );

        const auto produced = produceText( session, now );

        UTF_REQUIRE_EQUAL(
            session.hpackEncoderTableCapacity(),
            static_cast< std::size_t >( Globals::HEADER_TABLE_SIZE_DEFAULT )
            );

        UTF_REQUIRE( ! headerBlockOpensWithSizeUpdate( produced ) );
    }
}

UTF_AUTO_TEST_CASE( Session_GoAwayAndRetryTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * D6 - a stream the peer provably did not process may be replayed, and the retryable flag on
     * the closure is what tells the pool so. A GOAWAY names the last identifier it acted on;
     * everything above it was not processed
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto first = session.submitRequest( makeRequest() );
        const auto second = session.submitRequest( makeRequest() );
        const auto third = session.submitRequest( makeRequest() );

        UTF_REQUIRE_EQUAL( first, 1U );
        UTF_REQUIRE_EQUAL( second, 3U );
        UTF_REQUIRE_EQUAL( third, 5U );

        ( void ) produceText( session, now );

        feedText( session, goAwayFrame( 1U, Globals::ERROR_CODE_NO_ERROR, "bye" ), now );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 3U );

        UTF_REQUIRE( events[ 0 ].type == SessionEventType::GoAwayReceived );
        UTF_REQUIRE_EQUAL( events[ 0 ].lastStreamId.value(), 1U );
        UTF_REQUIRE_EQUAL( events[ 0 ].debugData, std::string( "bye" ) );

        UTF_REQUIRE( events[ 1 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL( events[ 1 ].streamId.value(), 3U );
        UTF_REQUIRE( events[ 1 ].isRetryable );

        UTF_REQUIRE( events[ 2 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL( events[ 2 ].streamId.value(), 5U );
        UTF_REQUIRE( events[ 2 ].isRetryable );

        /*
         * Stream 1 is at or below the last identifier, so it is left alone and the peer is still
         * answering it
         */

        UTF_REQUIRE_EQUAL( session.activeStreamCount(), 1U );
        UTF_REQUIRE( session.isDraining() );
        UTF_REQUIRE( session.goAwayReceived() );

        feedText( session, headersFrame( first, peer.response( "200" ), true, true ), now );

        const auto finished = drain( session );

        UTF_REQUIRE_EQUAL( finished.size(), 2U );
        UTF_REQUIRE( finished[ 0 ].type == SessionEventType::Headers );
        UTF_REQUIRE( finished[ 1 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE( ! finished[ 1 ].isRetryable );
    }

    /*
     * REFUSED_STREAM says outright that the peer did not process it
     */

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText( session, rstStreamFrame( streamId, Globals::ERROR_CODE_REFUSED_STREAM ), now );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 1U );
        UTF_REQUIRE( events[ 0 ].isRetryable );
    }

    /*
     * Once any part of a response has arrived the peer has evidently acted on the request, so a
     * reset after that is NOT retryable however it is spelt
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest( true ) );

        ( void ) produceText( session, now );

        feedText( session, headersFrame( streamId, peer.response( "200" ), false, true ), now );

        ( void ) drain( session );

        feedText( session, rstStreamFrame( streamId, Globals::ERROR_CODE_REFUSED_STREAM ), now );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 1U );
        UTF_REQUIRE( ! events[ 0 ].isRetryable );
        UTF_REQUIRE( ! events[ 0 ].isMessageComplete );
    }

    /*
     * A connection error closes every live stream before it reports itself, so a caller draining
     * in order learns what happened to each request first
     */

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        ( void ) session.submitRequest( makeRequest() );
        ( void ) session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText( session, makeFrame( Globals::FRAME_TYPE_DATA, 0U, 0U, "x" ), now );

        UTF_REQUIRE( session.isClosed() );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 3U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE( events[ 1 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE( events[ 2 ].type == SessionEventType::ConnectionError );
        UTF_REQUIRE_EQUAL( events[ 2 ].errorCode.value(), Globals::ERROR_CODE_PROTOCOL_ERROR );

        /*
         * Nothing more is parsed afterwards, and what is queued is still worth writing
         */

        feedText( session, pingFrame( "12345678", false ), now );

        UTF_REQUIRE( ! session.hasEvents() );

        UTF_REQUIRE_EQUAL(
            countFrames( produceText( session, now ), Globals::FRAME_TYPE_GOAWAY ),
            1U
            );
    }

    /*
     * Our own GOAWAY names the highest peer-initiated stream we might have acted on, which for a
     * client is none at all
     */

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        session.goAway();

        const auto out = produceText( session, now );

        UTF_REQUIRE_EQUAL(
            out,
            goAwayFrame( 0U, Globals::ERROR_CODE_NO_ERROR )
            );

        UTF_REQUIRE( session.isDraining() );

        /*
         * And a graceful GOAWAY of ours does NOT close the session: the streams at or below the
         * last identifier are still being answered, which is what the comment on isClosed( ) now
         * says and what 6.8 requires
         */

        UTF_REQUIRE( ! session.isClosed() );
    }

    /*
     * A second GOAWAY is legal and may narrow the first, but 6.8 forbids RAISING its last stream
     * identifier - the streams above it may already have been retried on another connection. A
     * peer which raises it anyway is held to the value it first gave, because believing the
     * larger number would contradict the retryable closures we have already reported
     */

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        const auto first = session.submitRequest( makeRequest() );

        ( void ) session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText( session, goAwayFrame( first, Globals::ERROR_CODE_NO_ERROR ), now );

        const auto narrowed = drain( session );

        UTF_REQUIRE_EQUAL( narrowed.size(), 2U );
        UTF_REQUIRE( narrowed[ 0 ].type == SessionEventType::GoAwayReceived );
        UTF_REQUIRE_EQUAL( narrowed[ 0 ].lastStreamId.value(), first );
        UTF_REQUIRE( narrowed[ 1 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE( narrowed[ 1 ].isRetryable );

        feedText( session, goAwayFrame( 99U, Globals::ERROR_CODE_NO_ERROR ), now );

        const auto raised = drain( session );

        UTF_REQUIRE_EQUAL( raised.size(), 1U );
        UTF_REQUIRE( raised[ 0 ].type == SessionEventType::GoAwayReceived );
        UTF_REQUIRE_EQUAL( raised[ 0 ].lastStreamId.value(), first );

        UTF_REQUIRE( ! session.isClosed() );
    }

    /*
     * A connection error ends the work QUEUED before it as well: a header block queued but not
     * yet written belongs to a stream that error has just closed, and produce( ) would otherwise
     * write it AFTER the GOAWAY - new work on a connection we have told the peer is over
     */

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        ( void ) session.submitRequest( makeRequest() );

        UTF_REQUIRE( session.wantsWrite() );

        /*
         * An acknowledgement with nothing outstanding - settle( ) consumed the opening one
         */

        feedText( session, settingsAckFrame(), now );

        UTF_REQUIRE( session.isClosed() );
        UTF_REQUIRE_EQUAL( session.connectionErrorCode(), Globals::ERROR_CODE_PROTOCOL_ERROR );

        const auto out = produceText( session, now );

        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_GOAWAY ), 1U );
        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_HEADERS ), 0U );
    }
}

UTF_AUTO_TEST_CASE( Session_GoAwayDropsQueuedHeaderBlockTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * A PEER's GOAWAY ends the work queued for the streams it dooms, exactly as a connection
     * error does for all of them
     *
     * A request submitted while a write is in flight has its block queued and not yet written. If
     * a GOAWAY then names a last identifier below that stream, the engine closes the stream
     * RETRYABLE - which tells a pool it may replay the request on another connection. The block
     * must therefore not go on the wire afterwards: RFC 9113 6.8 says a conforming peer ignores
     * it, but the bytes of a request already declared unprocessed would still reach the origin,
     * and a peer which acts on them turns the replay into a duplicate
     *
     * The queue ORDER is not what changes here. A block still leaves the queue whole, with its
     * own CONTINUATION frames and nothing between them, and the blocks which survive keep their
     * order. What changes is that a doomed block does not leave the queue at all
     */

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        const auto first = session.submitRequest( makeRequest() );

        UTF_REQUIRE_EQUAL( first, 1U );

        /*
         * The first request goes out; the second is submitted while that write is in flight, so
         * its block is still queued when the GOAWAY lands
         */

        UTF_REQUIRE_EQUAL(
            countFrames( produceText( session, now ), Globals::FRAME_TYPE_HEADERS ),
            1U
            );

        const auto second = session.submitRequest( makeRequest() );

        UTF_REQUIRE_EQUAL( second, 3U );
        UTF_REQUIRE( session.wantsWrite() );

        feedText( session, goAwayFrame( first, Globals::ERROR_CODE_NO_ERROR ), now );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 2U );

        UTF_REQUIRE( events[ 0 ].type == SessionEventType::GoAwayReceived );
        UTF_REQUIRE_EQUAL( events[ 0 ].lastStreamId.value(), first );

        UTF_REQUIRE( events[ 1 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL( events[ 1 ].streamId.value(), second );
        UTF_REQUIRE( events[ 1 ].isRetryable );

        /*
         * Nothing is owed the wire any more, and the next write carries no HEADERS at all
         */

        UTF_REQUIRE( ! session.wantsWrite() );

        const auto out = produceText( session, now );

        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_HEADERS ), 0U );
        UTF_REQUIRE( out.empty() );
    }

    /*
     * Only the doomed stream's block is dropped. A block queued for a stream at or below the last
     * identifier is still written - the peer is still answering that one
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto first = session.submitRequest( makeRequest() );
        const auto second = session.submitRequest( makeRequest() );

        UTF_REQUIRE_EQUAL( first, 1U );
        UTF_REQUIRE_EQUAL( second, 3U );

        /*
         * Neither block has been written yet - both are queued when the GOAWAY arrives
         */

        feedText( session, goAwayFrame( first, Globals::ERROR_CODE_NO_ERROR ), now );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 2U );
        UTF_REQUIRE( events[ 1 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL( events[ 1 ].streamId.value(), second );

        const auto out = produceText( session, now );

        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_HEADERS ), 1U );

        const auto ids = frameStreamIds( out );

        UTF_REQUIRE_EQUAL( ids.size(), 1U );
        UTF_REQUIRE_EQUAL( ids[ 0 ], first );

        /*
         * And that stream is live: the peer answers it and it completes in the ordinary way
         */

        feedText( session, headersFrame( first, peer.response( "200" ), true, true ), now );

        const auto finished = drain( session );

        UTF_REQUIRE_EQUAL( finished.size(), 2U );
        UTF_REQUIRE( finished[ 0 ].type == SessionEventType::Headers );
        UTF_REQUIRE( finished[ 1 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE( ! finished[ 1 ].isRetryable );
    }
}

UTF_AUTO_TEST_CASE( Session_ProfileShapingTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * The pseudo-header order is the profile's, because it is the 'm,a,s,p' component of the
     * conventional HTTP/2 fingerprint (design 6.4). Here it is read back by decoding what the
     * session actually put on the wire, which is the only statement worth making about it
     */

    Http2Profile profile;

    profile.pseudoHeaderOrder.push_back( Http2PseudoHeader::Method );
    profile.pseudoHeaderOrder.push_back( Http2PseudoHeader::Path );
    profile.pseudoHeaderOrder.push_back( Http2PseudoHeader::Authority );
    profile.pseudoHeaderOrder.push_back( Http2PseudoHeader::Scheme );

    Session session( StreamRole::Client, now, profile );

    settle( session, now );

    auto request = makeRequest();

    request.headers.append( "User-Agent", "probe/1.0" );

    ( void ) session.submitRequest( request );

    const auto out = produceText( session, now );

    UTF_REQUIRE_EQUAL( frameTypes( out ).size(), 1U );

    const auto block = out.substr( 9U );

    HpackDecoder decoder;
    HpackFieldList decoded;

    UTF_REQUIRE(
        decoder.decode(
            block.data(),
            block.size(),
            ( std::numeric_limits< std::size_t >::max )(),
            decoded
            ) == HpackDecoder::Outcome::Complete
        );

    UTF_REQUIRE_EQUAL( decoded.size(), 5U );
    UTF_REQUIRE_EQUAL( decoded[ 0 ].name(), std::string( ":method" ) );
    UTF_REQUIRE_EQUAL( decoded[ 1 ].name(), std::string( ":path" ) );
    UTF_REQUIRE_EQUAL( decoded[ 2 ].name(), std::string( ":authority" ) );
    UTF_REQUIRE_EQUAL( decoded[ 3 ].name(), std::string( ":scheme" ) );

    /*
     * And the caller's spelling is folded to lowercase by the encoder, as RFC 9113 8.2.1 requires
     */

    UTF_REQUIRE_EQUAL( decoded[ 4 ].name(), std::string( "user-agent" ) );
    UTF_REQUIRE_EQUAL( decoded[ 4 ].value(), std::string( "probe/1.0" ) );

    /*
     * A profile's WINDOW_UPDATE threshold replaces the half-window default of design 4.4
     */

    {
        Http2Profile eager;

        eager.windowUpdateThreshold = 1U;

        Session eagerSession( StreamRole::Client, now, eager );
        PeerEncoder peer;

        settle( eagerSession, now );

        const auto streamId = eagerSession.submitRequest( makeRequest() );

        ( void ) produceText( eagerSession, now );

        feedText(
            eagerSession,
            headersFrame( streamId, peer.response( "200" ), false, true ),
            now
            );

        feedText( eagerSession, dataFrame( streamId, "tiny", false ), now );

        ( void ) drain( eagerSession );

        eagerSession.consumed( streamId, 4U );

        UTF_REQUIRE_EQUAL(
            countFrames(
                produceText( eagerSession, now ),
                Globals::FRAME_TYPE_WINDOW_UPDATE
                ),
            2U
            );
    }
}

/**
 * @brief S6R.2 H05 - aggregate informational responses are bounded, and the STREAM pays for them
 *
 * EVERY OTHER LIMIT IN THIS ENGINE IS PER BLOCK, and an informational block is not the last one.
 * A peer may send 1xx after 1xx, each inside maxDecodedHeaderListSize and each inside
 * maxCompressedHeaderBlockSize, and before this nothing counted them: deliverHeaderBlock( )
 * recorded NOTHING on the stream context for an informational block, so there was no count and no
 * byte total anywhere on the path. Each one costs a queued event here and a vector push in the
 * request task, for as long as the peer cares to keep going
 *
 * THE STREAM IS RESET AND NOT THE CONNECTION, which is the decision this case pins as much as the
 * bound itself: a peer flooding one stream costs that request, where a connection error would
 * cost every other request on the connection for one peer's behaviour
 */

UTF_AUTO_TEST_CASE( Session_InterimResponsesAreBoundedTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * THE CONTROL FIRST, because a bound which refused the legal case would be worse than none.
     * Eight interims is the default limit and is above anything a compliant server does - 103
     * Early Hints is a real feature, sent once and small - so eight and then a final response is
     * an ordinary exchange and must go through untouched
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        for( std::size_t i = 0U; i < 8U; ++i )
        {
            feedText(
                session,
                headersFrame( streamId, peer.response( "103" ), false, true ),
                now
                );
        }

        feedText(
            session,
            headersFrame( streamId, peer.response( "200" ), true /* endStream */, true ),
            now
            );

        UTF_REQUIRE( ! session.isClosed() );

        const auto events = drain( session );

        /*
         * Eight informational blocks, the final one, and the close
         */

        UTF_REQUIRE_EQUAL( events.size(), 10U );

        for( std::size_t i = 0U; i < 8U; ++i )
        {
            UTF_REQUIRE( events[ i ].type == SessionEventType::Headers );
            UTF_REQUIRE( events[ i ].isInformational );
        }

        UTF_REQUIRE( events[ 8 ].type == SessionEventType::Headers );
        UTF_REQUIRE( ! events[ 8 ].isInformational );

        UTF_REQUIRE( events[ 9 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL( events[ 9 ].errorCode.value(), Globals::ERROR_CODE_NO_ERROR );

        UTF_REQUIRE_EQUAL(
            countFrames( produceText( session, now ), Globals::FRAME_TYPE_RST_STREAM ),
            0U
            );
    }

    /*
     * ... and the ninth is one too many. The stream is reset with ENHANCE_YOUR_CALM and the
     * CONNECTION stays up, which is the half of this a connection error would have got wrong
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        for( std::size_t i = 0U; i < 9U; ++i )
        {
            feedText(
                session,
                headersFrame( streamId, peer.response( "103" ), false, true ),
                now
                );
        }

        UTF_REQUIRE( ! session.isClosed() );

        const auto events = drain( session );

        UTF_REQUIRE_EQUAL( events.size(), 9U );

        for( std::size_t i = 0U; i < 8U; ++i )
        {
            UTF_REQUIRE( events[ i ].type == SessionEventType::Headers );
        }

        UTF_REQUIRE( events[ 8 ].type == SessionEventType::StreamClosed );

        UTF_REQUIRE_EQUAL(
            events[ 8 ].errorCode.value(),
            Globals::ERROR_CODE_ENHANCE_YOUR_CALM
            );

        UTF_REQUIRE_EQUAL(
            countFrames( produceText( session, now ), Globals::FRAME_TYPE_RST_STREAM ),
            1U
            );
    }

    /*
     * THE BYTE TOTAL IS THE OTHER HALF OF THE PAIR, and it is not redundant: a count alone lets
     * eight blocks of sixty-four kilobytes through. Here the count is never reached - the limit
     * is lowered to two blocks' worth of octets and the third interim breaches it while the
     * default count of eight still has room
     */

    {
        SessionLimits limits;

        limits.maxInterimHeaderBytesPerStream = 200U;

        Session session( StreamRole::Client, now, Http2Profile(), limits );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        HpackFieldList hints;

        hints.push_back( field( "link", std::string( 60U, 'a' ) ) );

        for( std::size_t i = 0U; i < 3U; ++i )
        {
            feedText(
                session,
                headersFrame( streamId, peer.response( "103", hints ), false, true ),
                now
                );
        }

        UTF_REQUIRE( ! session.isClosed() );

        const auto events = drain( session );

        UTF_REQUIRE( events.size() >= 1U );

        const auto& last = events[ events.size() - 1U ];

        UTF_REQUIRE( last.type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL( last.errorCode.value(), Globals::ERROR_CODE_ENHANCE_YOUR_CALM );

        /*
         * FEWER THAN THREE BLOCKS GOT THROUGH, which is what says the BYTE total stopped it and
         * not the count - the count's own limit is still eight
         */

        UTF_REQUIRE( events.size() < 4U );
    }
}

/**
 * @brief S6R.2 H15 - the automatic WINDOW_UPDATE threshold follows the window when it moves
 *
 * ReceiveFlowControlWindowT derives its threshold as HALF THE WINDOW IT WAS OPENED WITH. A stream
 * opened before our SETTINGS was acknowledged is opened at 65535, so its threshold is 32767 - and
 * the acknowledgement then lowers the window to the profile's value and used to leave 32767
 * behind. With a 1024-octet window, 32767 octets of pending credit can never accumulate, so no
 * WINDOW_UPDATE was ever due and the stream stopped for good
 *
 * IT IS NARROWER THAN IT READS, AND THE NARROWING IS WHY THE STREAM HERE IS OPENED FIRST.
 * createStreamContext( ) builds each stream's window from m_localInitialWindowSize, which
 * applyLocalInitialWindowSize( ) has already updated - so a stream opened AFTER the
 * acknowledgement gets the right size and the right half of it for free. Only streams that were
 * already open are affected, which is exactly the case this reproduces
 */

UTF_AUTO_TEST_CASE( Session_WindowUpdateThresholdFollowsTheWindowTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * (a) The default policy. The stream is opened while our SETTINGS is still unacknowledged,
     * the acknowledgement lowers the initial window to 1024, and one window's worth of octets is
     * then PARTLY delivered and consumed. Half of 1024 is 512 and 600 octets is over it, so the
     * WINDOW_UPDATE is due - unless the threshold was left at half of 65535
     *
     * 600 AND NOT 1024, WHICH IS WHAT MAKES THIS BLOCK PIN (a) AND NOT (b). A full window's worth
     * would leave the window at zero, where the liveness floor of (b) emits the update whatever
     * the threshold says - so the case would go green on (b) alone and say nothing about the
     * recomputation. With 424 octets still in the window the floor cannot fire, and the only
     * thing that can produce the frame is a threshold which followed the window down
     */

    {
        Http2Profile profile;

        profile.settings.push_back( setting( Globals::SETTINGS_INITIAL_WINDOW_SIZE, 1024U ) );

        Session session( StreamRole::Client, now, profile );
        PeerEncoder peer;

        ( void ) produceText( session, now );

        feedText( session, settingsFrame( std::vector< Http2Setting >() ), now );

        /*
         * OPENED BEFORE THE ACKNOWLEDGEMENT - the whole point. At this moment the stream's window
         * is still the protocol default and so is the threshold derived from it
         */

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText( session, settingsAckFrame(), now );

        ( void ) produceText( session, now );

        feedText(
            session,
            headersFrame( streamId, peer.response( "200" ), false, true ),
            now
            );

        feedText( session, dataFrame( streamId, std::string( 600U, 'x' ), false ), now );

        ( void ) drain( session );

        session.consumed( streamId, 600U );

        UTF_REQUIRE_EQUAL(
            countFramesForStream(
                produceText( session, now ),
                Globals::FRAME_TYPE_WINDOW_UPDATE,
                streamId
                ),
            1U
            );
    }

    /*
     * (b) THE PROFILE WHICH ASKS FOR A THRESHOLD LARGER THAN THE WINDOW IT ALSO ASKS FOR. (a)
     * does nothing for this one - the threshold is EXPLICIT, so it is the caller's number and not
     * ours to recompute - and it wedges identically. The liveness floor is what makes it
     * unreachable: an exhausted window with credit owed is a stall whatever the threshold is,
     * and batching is worthless once there is nothing left to batch for
     *
     * This block is red before the floor AND after the threshold recomputation alone, which is
     * what makes it the pin for the second half of H15 rather than a second copy of the first
     */

    {
        Http2Profile profile;

        profile.settings.push_back( setting( Globals::SETTINGS_INITIAL_WINDOW_SIZE, 1024U ) );
        profile.windowUpdateThreshold = 4096U;

        Session session( StreamRole::Client, now, profile );
        PeerEncoder peer;

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText(
            session,
            headersFrame( streamId, peer.response( "200" ), false, true ),
            now
            );

        feedText( session, dataFrame( streamId, std::string( 1024U, 'x' ), false ), now );

        ( void ) drain( session );

        session.consumed( streamId, 1024U );

        UTF_REQUIRE_EQUAL(
            countFramesForStream(
                produceText( session, now ),
                Globals::FRAME_TYPE_WINDOW_UPDATE,
                streamId
                ),
            1U
            );
    }
}

/**
 * @brief S6R.2 H18 - the peer's first frame is a non-ACK SETTINGS, or there is no connection
 *
 * RFC 9113 3.4: the connection preface of each endpoint begins with a SETTINGS frame, which may
 * be empty but may NOT be an acknowledgement. handleFrame( ) dispatched on type with no notion of
 * a first frame at all, so a peer could acknowledge our settings and answer with HEADERS having
 * never stated its own - and every limit we would have read off that SETTINGS sits at the RFC's
 * initial value with nothing saying whether the peer meant it
 *
 * THE GATE RUNS BEFORE THE STREAM-ERROR ARM, and that order is what the HEADERS row below pins.
 * That arm exists so a malformed frame does not desynchronize the connection; the preface rule
 * outranks it, because a peer whose first frame is a malformed HEADERS has already broken the
 * preface and answering a stream error would leave the gate armed for the NEXT frame
 *
 * WHAT IT COSTS is a peer which opens with an extension frame, which 3.4 makes wrong but which is
 * a real-world risk - which is why this is a design decision and not a mechanical fix
 */

UTF_AUTO_TEST_CASE( Session_PeerPrefaceMustBeSettingsTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * Four ways to get it wrong, and the ACK is the one a real peer produces: it answers OUR
     * settings before sending its own, which is legal in every other respect
     */

    {
        PeerEncoder peer;

        std::vector< std::string > openings;

        openings.push_back( settingsAckFrame() );
        openings.push_back( dataFrame( 1U, "x", false ) );
        openings.push_back( pingFrame( std::string( 8U, 'p' ), false ) );
        openings.push_back( headersFrame( 1U, peer.response( "200" ), false, true ) );

        for( std::size_t i = 0U; i < openings.size(); ++i )
        {
            Session session( StreamRole::Client, now );

            ( void ) produceText( session, now );

            ( void ) session.submitRequest( makeRequest() );

            ( void ) produceText( session, now );

            feedText( session, openings[ i ], now );

            UTF_CHECK_EQUAL(
                std::to_string( i ) + ( session.isClosed() ? ":closed" : ":STILL-OPEN" ),
                std::to_string( i ) + ":closed"
                );

            UTF_CHECK_EQUAL(
                std::to_string( i ) + (
                    Globals::ERROR_CODE_PROTOCOL_ERROR == session.connectionErrorCode()
                        ? ":protocol-error"
                        : ":WRONG-CODE"
                    ),
                std::to_string( i ) + ":protocol-error"
                );
        }
    }

    /*
     * THE CONTROL, and it is fed as ONE buffer on purpose. A peer is entitled to coalesce its
     * opening SETTINGS with everything behind it into a single write, and a gate which looked at
     * the buffer rather than at the first FRAME would refuse the most ordinary thing a real peer
     * does
     */

    {
        Session session( StreamRole::Client, now );
        PeerEncoder peer;

        ( void ) produceText( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feedText(
            session,
            settingsFrame( std::vector< Http2Setting >() ) +
                settingsAckFrame() +
                headersFrame( streamId, peer.response( "200" ), true /* endStream */, true ),
            now
            );

        UTF_REQUIRE( ! session.isClosed() );

        const auto events = drain( session );

        /*
         * The peer's SETTINGS, its acknowledgement of ours, and the response the gate let past -
         * three frames out of one buffer, in the order they were written
         */

        UTF_REQUIRE_EQUAL( events.size(), 4U );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::SettingsReceived );
        UTF_REQUIRE( events[ 1 ].type == SessionEventType::SettingsAcknowledged );
        UTF_REQUIRE( events[ 2 ].type == SessionEventType::Headers );
        UTF_REQUIRE_EQUAL( events[ 2 ].status.value(), 200U );
        UTF_REQUIRE( events[ 3 ].type == SessionEventType::StreamClosed );
    }
}

/**
 * @brief H10 - where a SETTINGS acknowledgement of ours goes among the header blocks
 *
 * A HEADER BLOCK IS COMMITTED TO BYTES WHEN IT IS QUEUED, so the acknowledgement of a SETTINGS
 * which arrived after it must not overtake it.
 *
 * queueHeaderBlock( ) HPACK-encodes the block and sizes its fragments against the peer's
 * SETTINGS_MAX_FRAME_SIZE as it reads at that instant. produce( ) writes the control queue first,
 * so a block sitting in the queue while a write was in flight used to be written AFTER the ack of
 * a SETTINGS it predates - past the boundary RFC 9113 6.5.3 draws, "the sender of the altered
 * settings can rely on the values from the oldest unacknowledged SETTINGS frame having been
 * applied"
 *
 * The engine is a pure function of feed( ) and produce( ) and has no write pump, so the driver's
 * write-in-flight window needs nothing here: "queued and not yet produced" is simply "submitted
 * without an intervening produce( )"
 *
 * THREE CASES AND NOT ONE BLOCK, so that each half fails on its own rather than behind the first
 * REQUIRE the other tripped. The third is a control which is green on both sides of this change,
 * and is named at the other two because it is what makes them a POSITION for the ack rather than
 * a deferral of it
 */

UTF_AUTO_TEST_CASE( Session_StaleHeaderBlockPrecedesTheSettingsAckTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * THE HPACK HALF. A reduction of SETTINGS_HEADER_TABLE_SIZE arms 4.3.1 - "an endpoint MUST
     * treat a field block that follows an acknowledgment of the reduction to the maximum dynamic
     * table size as a connection error of type COMPRESSION_ERROR if it does not start with a
     * conformant Dynamic Table Size Update". The queued block carries no such update, because
     * setDynamicTableCapacity( ) only arms one and the block was already encoded
     */

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        /*
         * One request is produced first, so the encoder's dynamic table is NOT EMPTY when the
         * reduction arrives - which is what arms the MUST, and the reason this step is not
         * decoration. The second block below is visibly shorter for it, which is the pin that the
         * table really did fill
         */

        ( void ) session.submitRequest( makeRequest() );

        const auto firstLengths = frameLengths( produceText( session, now ) );

        UTF_REQUIRE_EQUAL( firstLengths.size(), 1U );

        /*
         * The second is submitted with no produce( ) after it, so its block is encoded under the
         * table size as it then stands and is left in the queue
         */

        ( void ) session.submitRequest( makeRequest() );

        feedText(
            session,
            settingsFrame(
                std::vector< Http2Setting >(
                    1U,
                    setting( Globals::SETTINGS_HEADER_TABLE_SIZE, 0U )
                    )
                ),
            now
            );

        const auto out = produceText( session, now );
        const auto types = frameTypes( out );
        const auto lengths = frameLengths( out );

        UTF_REQUIRE_EQUAL( types.size(), 2U );

        UTF_REQUIRE_EQUAL( types[ 0 ], Globals::FRAME_TYPE_HEADERS );
        UTF_REQUIRE_EQUAL( types[ 1 ], Globals::FRAME_TYPE_SETTINGS );

        UTF_REQUIRE( lengths[ 0 ] < firstLengths[ 0 ] );

        /*
         * AND THE SUBSTANCE, NOT ONLY THE ORDER. Order is what 6.5.3 settles; the update is what
         * 4.3.1 demands, and a case pinning only the first would go green on a mechanism which got
         * the second wrong. The stale block opens with no size update - which is exactly why it
         * must go ahead of the acknowledgement rather than behind it
         */

        UTF_REQUIRE( ! headerBlockOpensWithSizeUpdate( out ) );

        /*
         * ... and the first block encoded after it does open with one, which is 4.3.1 satisfied
         * for everything that follows the ack
         */

        ( void ) session.submitRequest( makeRequest() );

        UTF_REQUIRE( headerBlockOpensWithSizeUpdate( produceText( session, now ) ) );
    }
}

UTF_AUTO_TEST_CASE( Session_StaleFragmentSizePrecedesTheSettingsAckTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * THE MAX_FRAME_SIZE HALF, reachable only for a reduction from above 16384 - a smaller value
     * is refused outright by applyPeerSettings( ). RFC 9113 4.2: "an endpoint MUST send an error
     * code of FRAME_SIZE_ERROR if a frame exceeds the size defined in SETTINGS_MAX_FRAME_SIZE"
     */

    {
        Session session( StreamRole::Client, now );

        settle(
            session,
            now,
            std::vector< Http2Setting >(
                1U,
                setting( Globals::SETTINGS_MAX_FRAME_SIZE, 32768U )
                )
            );

        UTF_REQUIRE_EQUAL( session.peerMaxFrameSize(), 32768U );

        auto request = makeRequest();

        request.headers.append( "x-large", std::string( 100000U, 'h' ) );

        ( void ) session.submitRequest( request );

        feedText(
            session,
            settingsFrame(
                std::vector< Http2Setting >(
                    1U,
                    setting( Globals::SETTINGS_MAX_FRAME_SIZE, 16384U )
                    )
                ),
            now
            );

        UTF_REQUIRE_EQUAL(
            session.peerMaxFrameSize(),
            static_cast< std::uint32_t >( Globals::MAX_FRAME_SIZE_DEFAULT )
            );

        const auto out = produceText( session, now );
        const auto types = frameTypes( out );
        const auto lengths = frameLengths( out );

        UTF_REQUIRE( types.size() >= 3U );

        UTF_REQUIRE_EQUAL( types[ 0 ], Globals::FRAME_TYPE_HEADERS );

        /*
         * Sized to the limit the peer could still rely on when the block was framed, and over the
         * one it may rely on from our acknowledgement onwards - which is the whole hazard
         */

        UTF_REQUIRE_EQUAL( lengths[ 0 ], 32768U );

        /*
         * The block is still ONE unit and the acknowledgement is behind the whole of it, not
         * between its pieces - which now has to be said, because the ack shares the queue the
         * block's atomicity comes from
         */

        UTF_REQUIRE_EQUAL( types[ types.size() - 1U ], Globals::FRAME_TYPE_SETTINGS );
        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_SETTINGS ), 1U );

        for( std::size_t i = 1U; i + 1U < types.size(); ++i )
        {
            UTF_REQUIRE_EQUAL( types[ i ], Globals::FRAME_TYPE_CONTINUATION );
        }
    }
}

UTF_AUTO_TEST_CASE( Session_SettingsAckPrecedesABlockEncodedAfterItTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::session;

    const auto now = baseTime();

    /*
     * THE CONTROL WHICH SEPARATES THE TWO MECHANISMS, and it is the reason the acknowledgement
     * holds a POSITION among the header blocks rather than being appended after the queue. A block
     * encoded AFTER the SETTINGS is sized to the new limit and, when the capacity moved, opens
     * with the size update - and 4.3.1 says that change "takes effect when the endpoint
     * acknowledges settings", so an update to a LARGER table ahead of our ack is a
     * COMPRESSION_ERROR to a decoder which bounds the update by the setting it has applied.
     *
     * Green before this change and green after it; RED for any mechanism which defers the ack past
     * the whole queue rather than past the blocks which predate it. That is why it is here: it is
     * the pin which stops the next reader from re-deriving the second buffer
     *
     * Nor is the block after the SETTINGS a corner: the driver's onRead( ) runs applyCommands( )
     * between feed( ) and pumpWrites( ), so a submit waiting in the mailbox when a SETTINGS
     * arrives is encoded under the new values before anything is produced, with no write in flight
     */

    {
        Http2Profile profile;

        profile.hpackEncoderTableSize = 65536U;

        Session session( StreamRole::Client, now, profile );

        settle( session, now );

        feedText(
            session,
            settingsFrame(
                std::vector< Http2Setting >(
                    1U,
                    setting( Globals::SETTINGS_HEADER_TABLE_SIZE, 16384U )
                    )
                ),
            now
            );

        /*
         * Submitted AFTER the SETTINGS - and nothing was produced in between, which is what makes
         * this the mirror of Session_StaleHeaderBlockPrecedesTheSettingsAckTests rather than a
         * different situation
         */

        ( void ) session.submitRequest( makeRequest() );

        const auto out = produceText( session, now );
        const auto types = frameTypes( out );

        UTF_REQUIRE_EQUAL( types.size(), 2U );

        UTF_REQUIRE_EQUAL( types[ 0 ], Globals::FRAME_TYPE_SETTINGS );
        UTF_REQUIRE_EQUAL( types[ 1 ], Globals::FRAME_TYPE_HEADERS );

        /*
         * And it is the raise itself that is behind the acknowledgement: this block opens with the
         * update H12 deferred to exactly here
         */

        UTF_REQUIRE( headerBlockOpensWithSizeUpdate( out ) );

        UTF_REQUIRE_EQUAL(
            session.hpackEncoderTableCapacity(),
            static_cast< std::size_t >( 16384 )
            );
    }
}

#endif /* __UTEST_TESTSESSION_H_ */
