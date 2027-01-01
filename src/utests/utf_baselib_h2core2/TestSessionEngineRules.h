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

#ifndef __UTEST_TESTSESSIONENGINERULES_H_
#define __UTEST_TESTSESSIONENGINERULES_H_

#include <baselib/http2/Globals.h>
#include <baselib/http2/HpackDecoder.h>
#include <baselib/http2/HpackEncoder.h>
#include <baselib/http2/Http2Profile.h>
#include <baselib/http2/Session.h>

#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <utests/baselib/Utf.h>

/************************************************************************
 * Rules of the HTTP/2 engine - CS-26 of notes/plans/http2-full-review-implementation-plan.md, for
 * findings 13, 16, 17, 26 and 27 and nits N8, N9, N10, N11, N25 and N29 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md
 *
 * Every case feeds a session by hand and reads what it writes. The frames are built by
 * TestHttp2Fingerprint.h's helpers, and the octets are counted by TestHpackBlockBounds.h's: this
 * module's Main.cpp includes both ahead of this file
 */

namespace utest
{
    namespace h2rules
    {
        using namespace utest::h2fingerprint;

        using bl::http2::Globals;
        using bl::http2::HpackField;
        using bl::http2::HpackFieldList;
        using bl::http2::HpackSensitiveFields;
        using bl::http2::Http2Profile;
        using bl::http2::Session;
        using bl::http2::SessionEvent;
        using bl::http2::SessionEventType;
        using bl::http2::SessionLimits;
        using bl::http2::StreamRole;

        struct WireFrame
        {
            std::uint32_t                                           type;
            std::uint32_t                                           flags;
            std::uint32_t                                           streamId;
            std::string                                             payload;
        };

        /**
         * @brief The frames of what a session wrote, behind the connection preface if it is there
         */

        inline std::vector< WireFrame > wireFramesOf( SAA_in const std::string& bytes )
        {
            const auto& preface = Globals::g_connectionPreface;

            std::size_t offset = 0U == bytes.compare( 0U, preface.size(), preface ) ? preface.size() : 0U;

            std::vector< WireFrame > result;

            for( const auto& summary : framesOf( bytes.substr( offset ) ) )
            {
                WireFrame frame;

                frame.type = summary.type;
                frame.flags = summary.flags;
                frame.streamId = summary.streamId;
                frame.payload = bytes.substr( offset + 9U, summary.length );

                result.push_back( frame );

                offset += 9U + summary.length;
            }

            return result;
        }

        inline std::vector< WireFrame > framesOfType(
            SAA_in          const std::string&                   bytes,
            SAA_in          const std::uint32_t                  type
            )
        {
            std::vector< WireFrame > result;

            for( const auto& frame : wireFramesOf( bytes ) )
            {
                if( frame.type == type )
                {
                    result.push_back( frame );
                }
            }

            return result;
        }

        inline std::uint32_t uint32At(
            SAA_in          const std::string&                   bytes,
            SAA_in          const std::size_t                    offset
            )
        {
            return
                ( octetAt( bytes, offset ) << 24 ) |
                ( octetAt( bytes, offset + 1U ) << 16 ) |
                ( octetAt( bytes, offset + 2U ) << 8 ) |
                octetAt( bytes, offset + 3U );
        }

        inline void feed(
            SAA_inout       Session&                             session,
            SAA_in          const std::string&                   bytes,
            SAA_in          const bl::time::ptime&               now
            )
        {
            session.feed( octetsOf( bytes ), bytes.size(), now );
        }

        inline std::vector< SessionEvent > drain( SAA_inout Session& session )
        {
            std::vector< SessionEvent > events;

            while( session.hasEvents() )
            {
                events.push_back( session.frontEvent() );

                session.popEvent();
            }

            return events;
        }

        /**
         * @brief The openings are exchanged and acknowledged, and nothing of them is left
         */

        inline void settle(
            SAA_inout       Session&                             session,
            SAA_in          const bl::time::ptime&               now
            )
        {
            ( void ) produceText( session, now );

            feed( session, settingsFrame( std::vector< bl::http2::Http2Setting >() ) + settingsAckFrame(), now );

            ( void ) produceText( session, now );
            ( void ) drain( session );
        }

        inline std::string dataFrame(
            SAA_in          const std::uint32_t                  streamId,
            SAA_in          const std::size_t                    size,
            SAA_in          const bool                           endStream
            )
        {
            return makeFrame(
                Globals::FRAME_TYPE_DATA,
                endStream ? Globals::FRAME_FLAG_END_STREAM : Globals::FRAME_FLAG_NONE,
                streamId,
                std::string( size, 'd' )
                );
        }

        inline std::string pingFrame()
        {
            return makeFrame( Globals::FRAME_TYPE_PING, Globals::FRAME_FLAG_NONE, 0U, "12345678" );
        }

        inline HpackField field(
            SAA_in          const std::string&                   name,
            SAA_in          const std::string&                   value
            )
        {
            return HpackField( bl::cpp::copy( name ), bl::cpp::copy( value ) );
        }

        inline HpackFieldList fieldsOf( SAA_in const std::initializer_list< HpackField >& fields )
        {
            return HpackFieldList( fields );
        }

        /**
         * @brief A header block for these fields in one HEADERS frame, by an encoder which keeps no table
         */

        inline std::string headersOf(
            SAA_in          const std::uint32_t                  streamId,
            SAA_in          const HpackFieldList&                fields,
            SAA_in          const bool                           endStream
            )
        {
            bl::http2::HpackEncoder encoder;
            bl::http2::HpackEncoder::Policy policy;

            policy.indexingPolicy = bl::http2::HpackIndexingPolicy::WithoutIndexing;

            encoder.setPolicy( policy );

            std::string block;

            encoder.encode( fields, block );

            return makeFrame(
                Globals::FRAME_TYPE_HEADERS,
                Globals::FRAME_FLAG_END_HEADERS |
                    ( endStream ? Globals::FRAME_FLAG_END_STREAM : Globals::FRAME_FLAG_NONE ),
                streamId,
                block
                );
        }

        inline HpackFieldList decoded(
            SAA_inout       bl::http2::HpackDecoder&             decoder,
            SAA_in          const std::string&                   block
            )
        {
            HpackFieldList fields;

            UTF_REQUIRE(
                bl::http2::HpackDecoder::Outcome::Complete ==
                    decoder.decode( block.data(), block.size(), 1024U * 1024U, fields )
                );

            return fields;
        }

        /**
         * @brief Which of these fields go out never-indexed under a policy, one letter for each field on
         * the wire: N for never-indexed, and i for any other form
         */

        inline std::string representations(
            SAA_inout       bl::http2::HpackEncoder&             encoder,
            SAA_inout       bl::http2::HpackDecoder&             decoder,
            SAA_in          const HpackFieldList&                fields
            )
        {
            std::string block;

            encoder.encode( fields, block );

            std::string result;

            for( const auto& sent : decoded( decoder, block ) )
            {
                result += sent.neverIndexed() ? 'N' : 'i';
            }

            return result;
        }

        inline std::string representationsUnder(
            SAA_in          const HpackSensitiveFields           sensitiveFields,
            SAA_in          const HpackFieldList&                fields,
            SAA_in_opt      const bool                           crumbleCookies = false
            )
        {
            bl::http2::HpackEncoder encoder;
            bl::http2::HpackDecoder decoder;
            bl::http2::HpackEncoder::Policy policy;

            policy.sensitiveFields = sensitiveFields;
            policy.crumbleCookies = crumbleCookies;

            encoder.setPolicy( policy );

            return representations( encoder, decoder, fields );
        }

        /**
         * @brief What became of a response, or of its trailers
         *
         * "malformed" for a stream which was reset with PROTOCOL_ERROR; otherwise the names of the last
         * header block's fields, and the status when that is no trailer section
         */

        inline std::string outcomeOf( SAA_inout Session& session )
        {
            std::string result = "nothing";

            for( const auto& event : drain( session ) )
            {
                if( event.type == SessionEventType::StreamClosed && event.errorCode != Globals::ERROR_CODE_NO_ERROR )
                {
                    UTF_CHECK_EQUAL( event.errorCode.value(), Globals::ERROR_CODE_PROTOCOL_ERROR );

                    return "malformed";
                }

                if( event.type == SessionEventType::Headers )
                {
                    result = event.isTrailers ?
                        std::string( "trailers" ) : std::to_string( event.status.value() );

                    for( const auto& sent : event.fields )
                    {
                        if( ':' != sent.name()[ 0U ] )
                        {
                            result += " " + sent.name();
                        }
                    }
                }
            }

            UTF_CHECK( ! session.isClosed() );

            return result;
        }

        /**
         * @brief One response in a session of its own
         */

        inline std::string outcomeOfResponse(
            SAA_in          const std::string&                   status,
            SAA_in_opt      const HpackFieldList&                extra = HpackFieldList()
            )
        {
            const auto now = baseTime();

            Session session( StreamRole::Client, now );

            settle( session, now );

            const auto streamId = session.submitRequest( makeRequest() );

            ( void ) produceText( session, now );

            auto fields = fieldsOf( { field( ":status", status ) } );

            fields.insert( fields.end(), extra.begin(), extra.end() );

            feed( session, headersOf( streamId, fields, "100" != status /* endStream */ ), now );

            return outcomeOf( session );
        }

        /**
         * @brief One response with a trailer section, in a session of its own
         */

        inline std::string outcomeOfTrailers( SAA_in const HpackFieldList& trailers )
        {
            const auto now = baseTime();

            Session session( StreamRole::Client, now );

            settle( session, now );

            const auto streamId = session.submitRequest( makeRequest() );

            ( void ) produceText( session, now );

            feed(
                session,
                headersOf( streamId, fieldsOf( { field( ":status", "200" ) } ), false /* endStream */ ) +
                    headersOf( streamId, trailers, true /* endStream */ ),
                now
                );

            return outcomeOf( session );
        }

    } // h2rules

} // utest

/**
 * @brief One SETTINGS frame with many window sizes costs arithmetic for each open stream, and no text
 */

UTF_AUTO_TEST_CASE( FlowControl_AWindowChangeBuildsNoTextTests )
{
    using namespace utest::h2rules;

    UTF_SKIP_UNLESS(
        utest::hpackbounds::isAllocationCountAvailable(),
        "this build's sanitizer defines the allocation functions itself, so nothing counts them"
        );

    const auto now = baseTime();

    Session session( StreamRole::Client, now );

    settle( session, now );

    std::uint32_t streamId = 0U;

    for( std::size_t i = 0U; i < 100U; ++i )
    {
        streamId = session.submitRequest( makeRequest() );
    }

    ( void ) produceText( session, now );

    std::vector< bl::http2::Http2Setting > settings;

    for( std::uint32_t i = 0U; i < 1000U; ++i )
    {
        settings.push_back( setting( Globals::SETTINGS_INITIAL_WINDOW_SIZE, 70000U + i ) );
    }

    const auto frame = settingsFrame( settings );

    std::size_t allocated = 0U;

    {
        utest::hpackbounds::AllocationCountGuard guard;

        feed( session, frame, now );

        allocated = utest::hpackbounds::disarmAllocationCount();
    }

    UTF_REQUIRE( ! session.isClosed() );
    UTF_CHECK_EQUAL( session.streamSendWindow( streamId ), 70999 );

    /*
     * The frame, the list of settings and the event which carries it are some 10 KB each; 100,000 texts
     * are more than 7 MB
     */

    UTF_CHECK( allocated < 512U * 1024U );
}

/**
 * @brief Credit which is owed for a stream goes out when a smaller window needs it, and not before
 */

UTF_AUTO_TEST_CASE( Session_CreditOwedSurvivesAWindowChangeTests )
{
    using namespace utest::h2rules;

    /*
     * Behind the change the window of 1,024 is hardly used, or half of it is owed, or it is empty, or
     * negative. In the first case no update is due
     */

    for( const std::size_t size : { 100U, 600U, 1024U, 2000U } )
    {
        const bool isDue = size >= 512U;

        const auto now = baseTime();

        Http2Profile profile;

        profile.settings.push_back( setting( Globals::SETTINGS_INITIAL_WINDOW_SIZE, 1024U ) );

        Session session( StreamRole::Client, now, profile );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        /*
         * The server has not acknowledged the small window yet, so it may send by the old one. What the
         * caller consumes is far below the threshold of that, and no update is due
         */

        feed( session, settingsFrame( std::vector< bl::http2::Http2Setting >() ), now );
        feed( session, headersOf( streamId, fieldsOf( { field( ":status", "200" ) } ), false ), now );
        feed( session, dataFrame( streamId, size, false /* endStream */ ), now );

        session.consumed( streamId, size );

        UTF_REQUIRE( framesOfType( produceText( session, now ), Globals::FRAME_TYPE_WINDOW_UPDATE ).empty() );

        feed( session, settingsAckFrame(), now );

        const auto updates = framesOfType( produceText( session, now ), Globals::FRAME_TYPE_WINDOW_UPDATE );

        UTF_REQUIRE_EQUAL( updates.size(), isDue ? 1U : 0U );
        UTF_CHECK_EQUAL( session.streamReceiveWindow( streamId ), isDue ? 1024 : 924 );

        if( isDue )
        {
            UTF_CHECK_EQUAL( updates[ 0U ].streamId, streamId );
            UTF_CHECK_EQUAL( uint32At( updates[ 0U ].payload, 0U ), size );
        }
    }
}

/**
 * @brief The encoder's small table is announced in the first block behind a server's smaller maximum
 */

UTF_AUTO_TEST_CASE( Session_ASmallTableIsAnnouncedWhenTheServerNeedsItTests )
{
    using namespace utest::h2rules;

    const auto now = baseTime();

    Http2Profile profile;

    profile.hpackEncoderTableSize = 1024U;

    Session session( StreamRole::Client, now, profile );

    bl::http2::HpackDecoder decoder;

    /*
     * The size updates at the beginning of the next request's block, which our decoder reads whole
     */

    const auto nextBlockBeginsWith = [ & ]( SAA_in const std::string& updates ) -> bool
    {
        ( void ) session.submitRequest( makeRequest() );

        const auto blocks = framesOfType( produceText( session, now ), Globals::FRAME_TYPE_HEADERS );

        UTF_REQUIRE_EQUAL( blocks.size(), 1U );

        const auto& block = blocks[ 0U ].payload;

        UTF_CHECK_EQUAL( decoded( decoder, block ).size(), 4U );

        return
            0U == block.compare( 0U, updates.size(), updates ) &&
            0x20U != ( octetAt( block, updates.size() ) & 0xE0U );
    };

    const auto serverSets = [ & ]( SAA_in const std::initializer_list< std::uint32_t >& sizes ) -> void
    {
        std::vector< bl::http2::Http2Setting > settings;

        for( const auto size : sizes )
        {
            settings.push_back( setting( Globals::SETTINGS_HEADER_TABLE_SIZE, size ) );

            decoder.setMaxDynamicTableSize( size );
        }

        feed( session, settingsFrame( settings ), now );

        UTF_REQUIRE( ! session.isClosed() );
    };

    const std::string none;

    UTF_CHECK( nextBlockBeginsWith( none ) );

    serverSets( { 2048U } );

    UTF_CHECK( nextBlockBeginsWith( sizeUpdate( 1024U ) ) );
    UTF_CHECK( nextBlockBeginsWith( none ) );

    serverSets( { 8192U } );

    UTF_CHECK( nextBlockBeginsWith( none ) );

    /*
     * Not below what was announced, and then below it, twice ahead of one block
     */

    serverSets( { 1024U } );

    UTF_CHECK( nextBlockBeginsWith( none ) );

    serverSets( { 512U, 800U } );

    UTF_CHECK( nextBlockBeginsWith( sizeUpdate( 512U ) + sizeUpdate( 800U ) ) );
    UTF_CHECK( nextBlockBeginsWith( none ) );
}

/**
 * @brief Credentials stay out of the HPACK tables, as the policy says
 */

UTF_AUTO_TEST_CASE( HpackEncoder_CredentialsAreNeverIndexedTests )
{
    using namespace utest::h2rules;

    const auto shortest = std::string( 19U, 'c' );
    const auto longer = std::string( 20U, 'c' );

    const auto fields = fieldsOf(
        {
            field( "authorization", "Bearer 0123456789abcdef0123456789" ),
            field( "cookie", shortest ),
            field( "cookie", longer ),
            field( "x-other", shortest ),
        }
        );

    UTF_CHECK_EQUAL( representationsUnder( HpackSensitiveFields::NeverIndex, fields ), "NNNi" );
    UTF_CHECK_EQUAL( representationsUnder( HpackSensitiveFields::NeverIndexShortCookies, fields ), "NNii" );
    UTF_CHECK_EQUAL( representationsUnder( HpackSensitiveFields::IndexAsAnyOther, fields ), "iiii" );

    /*
     * Each piece of a cookie which is split is judged by itself
     */

    const auto pieces = fieldsOf( { field( "Cookie", "a=1; session=0123456789abcdef; b=2" ) } );

    UTF_CHECK_EQUAL( representationsUnder( HpackSensitiveFields::NeverIndex, pieces, true ), "NNN" );
    UTF_CHECK_EQUAL( representationsUnder( HpackSensitiveFields::NeverIndexShortCookies, pieces, true ), "NiN" );
    UTF_CHECK_EQUAL( representationsUnder( HpackSensitiveFields::IndexAsAnyOther, pieces, true ), "iii" );
    UTF_CHECK_EQUAL( representationsUnder( HpackSensitiveFields::NeverIndexShortCookies, pieces ), "i" );

    {
        /*
         * A value which the table holds already, put there under another policy
         */

        bl::http2::HpackEncoder encoder;
        bl::http2::HpackDecoder decoder;
        bl::http2::HpackEncoder::Policy policy;

        const auto credential = fieldsOf( { field( "authorization", "Basic YTpi" ) } );

        UTF_CHECK_EQUAL( representations( encoder, decoder, credential ), "i" );
        UTF_CHECK_EQUAL( encoder.dynamicTable().entryCount(), 1U );

        policy.sensitiveFields = HpackSensitiveFields::NeverIndex;

        encoder.setPolicy( policy );

        UTF_CHECK_EQUAL( representations( encoder, decoder, credential ), "N" );
    }

    /*
     * A session goes by its profile, and one without a profile never indexes them
     */

    const auto representationsInASession = [ & ]( SAA_in const Http2Profile& profile ) -> std::string
    {
        const auto now = baseTime();

        Session session( StreamRole::Client, now, profile );

        auto request = makeRequest();

        request.headers.append( "Authorization", "Basic YTpi" );
        request.headers.append( "Cookie", bl::cpp::copy( longer ) );

        ( void ) session.submitRequest( request );

        const auto blocks = framesOfType( produceText( session, now ), Globals::FRAME_TYPE_HEADERS );

        UTF_REQUIRE_EQUAL( blocks.size(), 1U );

        bl::http2::HpackDecoder decoder;

        std::string result;

        for( const auto& sent : decoded( decoder, blocks[ 0U ].payload ) )
        {
            if( ':' != sent.name()[ 0U ] )
            {
                result += sent.neverIndexed() ? 'N' : 'i';
            }
        }

        return result;
    };

    Http2Profile profile;

    UTF_CHECK_EQUAL( representationsInASession( profile ), "NN" );

    profile.hpackSensitiveFields = HpackSensitiveFields::NeverIndexShortCookies;

    UTF_CHECK_EQUAL( representationsInASession( profile ), "Ni" );

    profile.hpackSensitiveFields = HpackSensitiveFields::IndexAsAnyOther;

    UTF_CHECK_EQUAL( representationsInASession( profile ), "ii" );
}

/**
 * @brief PING and SETTINGS have a limit each, and a clock which is set back starts a new second
 */

UTF_AUTO_TEST_CASE( Session_PingAndSettingsAreCountedApartTests )
{
    using namespace utest::h2rules;

    /*
     * Feeds 'count' frames, each at its own time, and answers how many the session has taken before it
     * ended the connection
     */

    const auto takenBy = [](
        SAA_inout       Session&                                 session,
        SAA_in          const std::string&                       frame,
        SAA_in          const std::size_t                        count,
        SAA_in          const bl::time::ptime&                   start,
        SAA_in          const bl::time::time_duration&           step
        ) -> std::size_t
    {
        auto now = start;

        for( std::size_t i = 0U; i < count; ++i )
        {
            feed( session, frame, now );

            if( session.isClosed() )
            {
                UTF_CHECK_EQUAL( session.connectionErrorCode(), Globals::ERROR_CODE_ENHANCE_YOUR_CALM );

                return i;
            }

            if( 999U == i % 1000U )
            {
                /*
                 * The answers which are owed have a bound of their own
                 */

                ( void ) produceText( session, now );
            }

            ( void ) drain( session );

            now += step;
        }

        return count;
    };

    const auto now = baseTime();
    const auto later = now + bl::time::seconds( 2 );
    const auto atOnce = bl::time::seconds( 0 );

    const auto settings = settingsFrame( std::vector< bl::http2::Http2Setting >() );

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        UTF_CHECK_EQUAL( takenBy( session, pingFrame(), 101U, later, atOnce ), 101U );
        UTF_CHECK_EQUAL( takenBy( session, settings, 100U, later, atOnce ), 100U );
    }

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        UTF_CHECK_EQUAL( takenBy( session, settings, 101U, later, atOnce ), 100U );
    }

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        UTF_CHECK_EQUAL( takenBy( session, pingFrame(), 10001U, later, atOnce ), 10000U );
    }

    {
        /*
         * An acknowledgement counts as well, also one which nothing waits for
         */

        Session session( StreamRole::Client, now );

        settle( session, now );

        const auto ack = makeFrame( Globals::FRAME_TYPE_PING, Globals::FRAME_FLAG_ACK, 0U, "12345678" );

        UTF_CHECK_EQUAL( takenBy( session, ack, 10001U, later, atOnce ), 10000U );
    }

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        const auto earlier = later - bl::time::hours( 1 );

        UTF_CHECK_EQUAL( takenBy( session, settings, 60U, later, atOnce ), 60U );
        UTF_CHECK_EQUAL( takenBy( session, settings, 60U, earlier, bl::time::seconds( 1 ) ), 60U );
    }
}

/**
 * @brief A closed stream is forgotten when its time is over, also when nobody calls onTimer( )
 */

UTF_AUTO_TEST_CASE( Session_ClosedStreamsAgeWithoutATimerTests )
{
    using namespace utest::h2rules;

    const auto isConnectionClosedByLateData = []( SAA_in const long seconds ) -> bool
    {
        const auto now = baseTime();

        Session session( StreamRole::Client, now );

        settle( session, now );

        const auto streamId = session.submitRequest( makeRequest() );

        ( void ) produceText( session, now );

        feed( session, headersOf( streamId, fieldsOf( { field( ":status", "200" ) } ), true ), now );

        UTF_REQUIRE_EQUAL( outcomeOf( session ), "200" );

        feed( session, dataFrame( streamId, 1U, false /* endStream */ ), now + bl::time::seconds( seconds ) );

        return session.isClosed();
    };

    UTF_CHECK( ! isConnectionClosedByLateData( 31L ) );

    /*
     * The control: while the stream is remembered, data behind its end is an error
     */

    UTF_CHECK( isConnectionClosedByLateData( 29L ) );
}

/**
 * @brief An error behind a graceful GOAWAY is announced with one of its own
 */

UTF_AUTO_TEST_CASE( Session_ALaterErrorIsAnnouncedTests )
{
    using namespace utest::h2rules;

    const auto malformedPing = makeFrame( Globals::FRAME_TYPE_PING, Globals::FRAME_FLAG_NONE, 0U, "1234567" );

    const auto goAwaysOf = []( SAA_in const std::string& bytes ) -> std::string
    {
        std::string result;

        for( const auto& frame : framesOfType( bytes, Globals::FRAME_TYPE_GOAWAY ) )
        {
            result +=
                std::to_string( uint32At( frame.payload, 0U ) ) + ":" +
                std::to_string( uint32At( frame.payload, 4U ) ) + " ";
        }

        return result;
    };

    const auto now = baseTime();

    const auto sizeError = std::to_string( +Globals::ERROR_CODE_FRAME_SIZE_ERROR );

    {
        Session session( StreamRole::Client, now );

        settle( session, now );

        session.goAway();
        session.goAway();

        UTF_CHECK_EQUAL( goAwaysOf( produceText( session, now ) ), "0:0 " );

        feed( session, malformedPing, now );

        UTF_REQUIRE( session.isClosed() );
        UTF_CHECK_EQUAL( goAwaysOf( produceText( session, now ) ), "0:" + sizeError + " " );

        session.goAway();

        UTF_CHECK_EQUAL( goAwaysOf( produceText( session, now ) ), "" );
    }

    {
        /*
         * The first one has said already that something went wrong
         */

        Session session( StreamRole::Client, now );

        settle( session, now );

        session.goAway( Globals::ERROR_CODE_INTERNAL_ERROR );

        const auto internalError = std::to_string( +Globals::ERROR_CODE_INTERNAL_ERROR );

        UTF_CHECK_EQUAL( goAwaysOf( produceText( session, now ) ), "0:" + internalError + " " );

        feed( session, malformedPing, now );

        UTF_REQUIRE( session.isClosed() );
        UTF_CHECK_EQUAL( goAwaysOf( produceText( session, now ) ), "" );
    }

    {
        /*
         * A server's second one names no higher stream than its first
         */

        Session session( StreamRole::Server, now );

        const auto request = fieldsOf(
            {
                field( ":method", "GET" ),
                field( ":scheme", "https" ),
                field( ":authority", "example.com" ),
                field( ":path", "/" ),
            }
            );

        feed(
            session,
            preface() + settingsFrame( std::vector< bl::http2::Http2Setting >() ) + settingsAckFrame() +
                headersOf( 1U, request, true /* endStream */ ),
            now
            );

        session.goAway();

        UTF_CHECK_EQUAL( goAwaysOf( produceText( session, now ) ), "1:0 " );

        feed( session, headersOf( 3U, request, true /* endStream */ ), now );

        UTF_REQUIRE( ! session.isClosed() );

        feed( session, malformedPing, now );

        UTF_REQUIRE( session.isClosed() );
        UTF_CHECK_EQUAL( goAwaysOf( produceText( session, now ) ), "1:" + sizeError + " " );
    }
}

/**
 * @brief The limit on a decoded header list is the larger one of ours and the one we advertise, before the
 * server acknowledges our SETTINGS and after
 */

UTF_AUTO_TEST_CASE( Session_TheHeaderLimitIsTheLargerOneTests )
{
    using namespace utest::h2rules;

    const auto limitsOf = [](
        SAA_in          const std::uint32_t                      advertised,
        SAA_in          const std::uint32_t                      ours
        ) -> std::string
    {
        const auto now = baseTime();

        Http2Profile profile;

        profile.settings.push_back( setting( Globals::SETTINGS_MAX_HEADER_LIST_SIZE, advertised ) );

        SessionLimits limits;

        limits.maxDecodedHeaderListSize = ours;

        Session session( StreamRole::Client, now, profile, limits );

        const auto before = session.maxDecodedHeaderListSize();

        settle( session, now );

        return std::to_string( before ) + " " + std::to_string( session.maxDecodedHeaderListSize() );
    };

    UTF_CHECK_EQUAL( limitsOf( 16384U, 65536U ), "65536 65536" );
    UTF_CHECK_EQUAL( limitsOf( 262144U, 65536U ), "262144 262144" );
    UTF_CHECK_EQUAL( limitsOf( 80U, 80U ), "80 80" );

    /*
     * What a caller advertises on a running connection counts from the acknowledgement on, and by the
     * same rule
     */

    const auto now = baseTime();

    Session session( StreamRole::Client, now );

    settle( session, now );

    const auto limitBehind = [ & ]( SAA_in const std::uint32_t advertised ) -> std::size_t
    {
        const std::vector< bl::http2::Http2Setting > settings(
            1U,
            setting( Globals::SETTINGS_MAX_HEADER_LIST_SIZE, advertised )
            );

        session.applyLocalSettings( settings );

        ( void ) produceText( session, now );

        feed( session, settingsAckFrame(), now );

        return session.maxDecodedHeaderListSize();
    };

    UTF_CHECK_EQUAL( limitBehind( 262144U ), 262144U );
    UTF_CHECK_EQUAL( limitBehind( 16384U ), 65536U );
}

/**
 * @brief Which status codes and which trailers a response may have, and where a te field may stand
 */

UTF_AUTO_TEST_CASE( Session_StatusAndTrailerRulesTests )
{
    using namespace utest::h2rules;

    UTF_CHECK_EQUAL( outcomeOfResponse( "000" ), "malformed" );
    UTF_CHECK_EQUAL( outcomeOfResponse( "099" ), "malformed" );
    UTF_CHECK_EQUAL( outcomeOfResponse( "100" ), "100" );
    UTF_CHECK_EQUAL( outcomeOfResponse( "600" ), "600" );
    UTF_CHECK_EQUAL( outcomeOfResponse( "999" ), "999" );

    UTF_CHECK_EQUAL( outcomeOfResponse( "200", fieldsOf( { field( "te", "trailers" ) } ) ), "malformed" );

    /*
     * What breaks the framing makes the message malformed, and the other fields which may not stand in a
     * trailer section are left out of it
     */

    const auto status = field( "grpc-status", "0" );

    UTF_CHECK_EQUAL( outcomeOfTrailers( fieldsOf( { status } ) ), "trailers grpc-status" );

    UTF_CHECK_EQUAL( outcomeOfTrailers( fieldsOf( { status, field( "content-length", "0" ) } ) ), "malformed" );
    UTF_CHECK_EQUAL( outcomeOfTrailers( fieldsOf( { status, field( "transfer-encoding", "x" ) } ) ), "malformed" );
    UTF_CHECK_EQUAL( outcomeOfTrailers( fieldsOf( { status, field( "te", "gzip" ) } ) ), "malformed" );

    UTF_CHECK_EQUAL(
        outcomeOfTrailers( fieldsOf( { status, field( "te", "trailers" ) } ) ),
        "trailers grpc-status"
        );

    const char* const leftOut[] =
    {
        "host", "location", "authorization", "proxy-authorization", "www-authenticate", "proxy-authenticate",
        "set-cookie", "cookie", "cache-control", "expect", "max-forwards", "pragma", "range", "age", "expires",
        "date", "retry-after", "vary", "content-encoding", "content-type", "content-range", "trailer",
    };

    for( const auto* const name : leftOut )
    {
        UTF_CHECK_EQUAL(
            std::string( name ) + ": " + outcomeOfTrailers( fieldsOf( { field( name, "x" ), status } ) ),
            std::string( name ) + ": trailers grpc-status"
            );
    }

    /*
     * A request may carry a te field, with that value in any case (RFC 5234 2.3)
     */

    const auto outcomeOfRequest = []( SAA_in const std::string& te ) -> std::string
    {
        const auto now = baseTime();

        Session session( StreamRole::Server, now );

        feed(
            session,
            preface() + settingsFrame( std::vector< bl::http2::Http2Setting >() ) + settingsAckFrame() +
                headersOf(
                    1U,
                    fieldsOf(
                        {
                            field( ":method", "GET" ),
                            field( ":scheme", "https" ),
                            field( ":authority", "example.com" ),
                            field( ":path", "/" ),
                            field( "te", te ),
                        }
                        ),
                    true /* endStream */
                    ),
            now
            );

        return outcomeOf( session );
    };

    UTF_CHECK_EQUAL( outcomeOfRequest( "trailers" ), "0 te" );
    UTF_CHECK_EQUAL( outcomeOfRequest( "Trailers" ), "0 te" );
    UTF_CHECK_EQUAL( outcomeOfRequest( "gzip" ), "malformed" );
}

#endif /* __UTEST_TESTSESSIONENGINERULES_H_ */
