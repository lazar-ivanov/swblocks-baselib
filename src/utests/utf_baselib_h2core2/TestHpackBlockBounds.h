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

#ifndef __UTEST_TESTHPACKBLOCKBOUNDS_H_
#define __UTEST_TESTHPACKBLOCKBOUNDS_H_

#include <baselib/http2/Fingerprint.h>
#include <baselib/http2/HpackDecoder.h>
#include <baselib/http2/Session.h>

#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include <utests/baselib/Utf.h>

/*
 * THE HAND-WRITTEN FRAME AND HPACK WRITERS THESE CASES USE LIVE IN THE FINGERPRINT HEADER, and are
 * included rather than relied on to have been included first - the module's append convention
 * puts this line at the end of Main.cpp, but a header which needs another one should say so
 */

#include "TestHttp2Fingerprint.h"

/*
 * CS-11 - what one HPACK header block may insert into the dynamic table, and the work it may cost
 * (notes/plans/issues/cs11-hpack-block-insertion-cap-design.md, section 7)
 *
 * THE BYTES ARE BUILT BY HAND, as the fingerprint's cases build theirs and for the same reason: a
 * block built with the encoder the decoder is meant to agree with would prove only that the two
 * agree. Every block here is plain literals, never Huffman coded, so every octet a case counts
 * is carried in the block, plus RFC 7541 4.1's 32 octets of overhead per entry - and each count
 * is computed in the case and asserted, so that a change in an entry's size cannot move an edge
 * unseen
 */

namespace utest
{
    namespace hpackbounds
    {
        enum : std::size_t
        {
            /*
             * RFC 7541 4.1 - the size of an entry is its name, its value and 32 octets
             */

            ENTRY_OVERHEAD                                          = 32U,

            /*
             * What every entryName( ) is long: "x-bounds-" and four digits
             */

            ENTRY_NAME_SIZE                                         = 13U,

            /*
             * The largest fragment a frame carries to a session whose profile advertises no
             * SETTINGS_MAX_FRAME_SIZE - RFC 9113 6.5.2's initial value
             */

            FRAGMENT_SIZE                                           = 16384U,
        };

        /**
         * @brief The RFC 7541 4.1 size of a field, which is also what one insertion counts
         */

        inline std::size_t entrySize(
            SAA_in          const std::string&                   name,
            SAA_in          const std::string&                   value
            )
        {
            return name.size() + value.size() + ENTRY_OVERHEAD;
        }

        /**
         * @brief "x-bounds-0001" and on - a valid lowercase field name of a fixed length, so that
         * the sizes a case computes do not depend on which entry it is
         */

        inline std::string entryName( SAA_in const std::size_t index )
        {
            std::string digits = std::to_string( index % 10000U );

            digits.insert( 0U, 4U - digits.size(), '0' );

            return "x-bounds-" + digits;
        }

        /**
         * @brief A literal with incremental indexing on a name it carries - RFC 7541 6.2.1, the
         * only representation which inserts into the dynamic table
         */

        inline std::string insertingLiteral(
            SAA_in          const std::string&                   name,
            SAA_in          const std::string&                   value
            )
        {
            return utest::h2fingerprint::indexingLiteralWithNewName( name, value );
        }

        /**
         * @brief A literal with incremental indexing on a name taken from the static or dynamic
         * table by its index - RFC 7541 6.2.1 with a 6-bit name index
         */

        inline std::string insertingLiteralWithIndexedName(
            SAA_in          const std::uint32_t                  nameIndex,
            SAA_in          const std::string&                   value
            )
        {
            return
                utest::h2fingerprint::hpackInteger( nameIndex, 6U, 0x40U ) +
                utest::h2fingerprint::hpackString( value );
        }

        /**
         * @brief 'count' inserting literals whose RFC 7541 4.1 sizes sum to exactly 'total',
         * each named entryName( firstIndex + i ) - the fields go to 'entries', in block order
         *
         * The sizes are as even as the total allows: every entry is total / count octets and the
         * last one takes the remainder
         */

        inline std::string insertingEntries(
            SAA_in          const std::size_t                    count,
            SAA_in          const std::size_t                    total,
            SAA_out         std::vector< bl::http2::HpackField >&    entries,
            SAA_in_opt      const std::size_t                    firstIndex = 1U
            )
        {
            UTF_REQUIRE( count > 0U );

            const std::size_t each = total / count;

            UTF_REQUIRE( each >= ENTRY_NAME_SIZE + ENTRY_OVERHEAD );

            entries.clear();

            std::string block;
            std::size_t counted = 0U;

            for( std::size_t i = 0U; i < count; ++i )
            {
                const std::size_t size = i + 1U < count ? each : total - counted;

                const auto name = entryName( firstIndex + i );
                const auto value = std::string( size - ENTRY_NAME_SIZE - ENTRY_OVERHEAD, 'v' );

                UTF_REQUIRE_EQUAL( entrySize( name, value ), size );

                block += insertingLiteral( name, value );
                entries.push_back( bl::http2::HpackField( std::string( name ), std::string( value ) ) );

                counted += size;
            }

            UTF_REQUIRE_EQUAL( counted, total );

            return block;
        }

        inline std::size_t sizeOf( SAA_in const std::vector< bl::http2::HpackField >& fields )
        {
            std::size_t size = 0U;

            for( std::size_t i = 0U; i < fields.size(); ++i )
            {
                size += fields[ i ].hpackSize();
            }

            return size;
        }

        inline bl::http2::HpackDecoder::Outcome decodeText(
            SAA_inout       bl::http2::HpackDecoder&             decoder,
            SAA_in          const std::string&                   block,
            SAA_in          const std::size_t                    maxDecodedSize,
            SAA_out         bl::http2::HpackFieldList&           fields
            )
        {
            return decoder.decode( block.data(), block.size(), maxDecodedSize, fields );
        }

        /**
         * @brief The table, newest first, must hold exactly 'newestFirst'
         */

        inline void requireTableHolds(
            SAA_in          const bl::http2::HpackDecoder&                       decoder,
            SAA_in          const std::vector< bl::http2::HpackField >&          newestFirst
            )
        {
            const auto& table = decoder.dynamicTable();

            UTF_REQUIRE_EQUAL( table.entryCount(), newestFirst.size() );

            for( std::size_t i = 0U; i < newestFirst.size(); ++i )
            {
                UTF_REQUIRE( table.at( i ) == newestFirst[ i ] );
            }

            UTF_REQUIRE_EQUAL( table.size(), sizeOf( newestFirst ) );
        }

        /**
         * @brief A header block as a session reads it: one HEADERS frame carrying END_STREAM,
         * then CONTINUATION frames, FRAGMENT_SIZE octets of the block each, END_HEADERS on the last
         */

        inline std::string headerBlockFrames(
            SAA_in          const std::uint32_t                  streamId,
            SAA_in          const std::string&                   block
            )
        {
            std::string frames;
            std::size_t offset = 0U;

            do
            {
                const auto fragment = block.substr( offset, FRAGMENT_SIZE );
                const bool last = offset + FRAGMENT_SIZE >= block.size();

                frames += offset == 0U ?
                    utest::h2fingerprint::headersFrame( streamId, fragment, last ) :
                    utest::h2fingerprint::continuationFrame( streamId, fragment, last );

                offset += FRAGMENT_SIZE;
            }
            while( offset < block.size() );

            return frames;
        }

        inline void feedText(
            SAA_inout       bl::http2::Session&                  session,
            SAA_in          const std::string&                   bytes,
            SAA_in          const bl::time::ptime&               now
            )
        {
            session.feed(
                reinterpret_cast< const std::uint8_t* >( bytes.data() ),
                bytes.size(),
                now
                );
        }

        inline std::vector< bl::http2::SessionEvent > drainAll( SAA_inout bl::http2::Session& session )
        {
            std::vector< bl::http2::SessionEvent > events;

            while( session.hasEvents() )
            {
                events.push_back( session.frontEvent() );

                session.popEvent();
            }

            return events;
        }

        inline std::size_t countFrames(
            SAA_in          const std::string&                   bytes,
            SAA_in          const std::uint32_t                  type
            )
        {
            const auto frames = utest::h2fingerprint::framesOf( bytes );

            std::size_t count = 0U;

            for( std::size_t i = 0U; i < frames.size(); ++i )
            {
                if( frames[ i ].type == type )
                {
                    ++count;
                }
            }

            return count;
        }

        /**
         * @brief A client session past the connection preface: it has written its opening, and has
         * read the server's SETTINGS and the server's acknowledgement of its own
         */

        inline void settle(
            SAA_inout       bl::http2::Session&                  session,
            SAA_in          const bl::time::ptime&               now
            )
        {
            ( void ) utest::h2fingerprint::produceText( session, now );

            feedText(
                session,
                utest::h2fingerprint::settingsFrame( std::vector< bl::http2::Http2Setting >() ) +
                    utest::h2fingerprint::settingsAckFrame(),
                now
                );

            ( void ) drainAll( session );

            ( void ) utest::h2fingerprint::produceText( session, now );

            UTF_REQUIRE( ! session.isClosed() );
        }

    } // hpackbounds

} // utest

/**
 * @brief Blocks a legitimate peer sends, heavy in insertions, all within the decoded bound - each
 * decodes Complete before the cap and after it (section 7.2, item 1)
 *
 * By section 6.1 a block inserts no more than it emits, so a block within its decoded bound is
 * within the cap however it uses the table: these are the shapes a real encoder produces, each
 * pressed up to the bound
 */

UTF_AUTO_TEST_CASE( HpackBlockBounds_InsertionHeavyBlocksDecodeTests )
{
    using namespace bl::http2;
    using namespace utest::hpackbounds;

    const std::size_t bound = 8192U;

    /*
     * Every field inserted, summing to exactly the decoded bound, at a capacity of a quarter of it:
     * eight entries of 1024 octets, of which the table holds the newest two
     */

    {
        HpackDecoder decoder( bound / 4U );

        std::vector< HpackField > entries;

        const auto block = insertingEntries( 8U, bound, entries );

        UTF_REQUIRE_EQUAL( sizeOf( entries ), bound );

        HpackFieldList fields;

        UTF_REQUIRE( decodeText( decoder, block, bound, fields ) == HpackDecoder::Outcome::Complete );

        UTF_REQUIRE_EQUAL( fields.size(), entries.size() );

        for( std::size_t i = 0U; i < entries.size(); ++i )
        {
            UTF_REQUIRE( fields[ i ] == entries[ i ] );
        }

        std::vector< HpackField > newest;

        newest.push_back( entries[ 7 ] );
        newest.push_back( entries[ 6 ] );

        requireTableHolds( decoder, newest );
    }

    /*
     * Names re-inserted by index from the dynamic table, while each insertion evicts the oldest:
     * one entry of 444 octets, then ten more inserting literals naming the newest dynamic entry,
     * index 62, at a capacity which holds two of them
     */

    {
        HpackDecoder decoder( 1024U );

        const std::string name( "x-reinserted" );
        const std::string value( 400U, 'r' );

        UTF_REQUIRE_EQUAL( entrySize( name, value ), static_cast< std::size_t >( 444U ) );

        std::string block = insertingLiteral( name, value );

        for( std::size_t i = 0U; i < 10U; ++i )
        {
            block += insertingLiteralWithIndexedName( 62U, value );
        }

        HpackFieldList fields;

        UTF_REQUIRE( decodeText( decoder, block, bound, fields ) == HpackDecoder::Outcome::Complete );

        UTF_REQUIRE_EQUAL( fields.size(), static_cast< std::size_t >( 11U ) );

        UTF_REQUIRE_EQUAL( sizeOf( fields ), static_cast< std::size_t >( 11U * 444U ) );

        for( std::size_t i = 0U; i < fields.size(); ++i )
        {
            UTF_REQUIRE( fields[ i ] == HpackField( std::string( name ), std::string( value ) ) );
        }

        std::vector< HpackField > newest( 2U, HpackField( std::string( name ), std::string( value ) ) );

        requireTableHolds( decoder, newest );
    }

    /*
     * A block opening with size updates to 0 and back to the ceiling, then insertions up to the
     * decoded bound - after a block which had filled the table
     */

    {
        HpackDecoder decoder;

        UTF_REQUIRE_EQUAL( decoder.maxDynamicTableSize(), static_cast< std::size_t >( 4096U ) );

        std::vector< HpackField > primed;
        HpackFieldList fields;

        UTF_REQUIRE(
            decodeText( decoder, insertingEntries( 4U, 4096U, primed, 101U ), bound, fields ) ==
                HpackDecoder::Outcome::Complete
            );

        UTF_REQUIRE_EQUAL( decoder.dynamicTable().entryCount(), static_cast< std::size_t >( 4U ) );

        std::vector< HpackField > entries;

        const auto block =
            utest::h2fingerprint::sizeUpdate( 0U ) +
            utest::h2fingerprint::sizeUpdate( 4096U ) +
            insertingEntries( 8U, bound, entries );

        UTF_REQUIRE( decodeText( decoder, block, bound, fields ) == HpackDecoder::Outcome::Complete );

        UTF_REQUIRE_EQUAL( fields.size(), entries.size() );

        std::vector< HpackField > newest;

        for( std::size_t i = 0U; i < 4U; ++i )
        {
            newest.push_back( entries[ 7U - i ] );
        }

        requireTableHolds( decoder, newest );

        UTF_REQUIRE_EQUAL( decoder.dynamicTable().capacity(), static_cast< std::size_t >( 4096U ) );
    }

    /*
     * A block lowering the capacity to an eighth of the decoded bound, then inserting up to it:
     * every entry is exactly the new capacity, so each one evicts the last
     */

    {
        HpackDecoder decoder;

        std::vector< HpackField > entries;

        const auto block =
            utest::h2fingerprint::sizeUpdate( static_cast< std::uint32_t >( bound / 8U ) ) +
            insertingEntries( 8U, bound, entries );

        UTF_REQUIRE_EQUAL( entries[ 0 ].hpackSize(), bound / 8U );

        HpackFieldList fields;

        UTF_REQUIRE( decodeText( decoder, block, bound, fields ) == HpackDecoder::Outcome::Complete );

        UTF_REQUIRE_EQUAL( fields.size(), entries.size() );

        requireTableHolds( decoder, std::vector< HpackField >( 1U, entries[ 7 ] ) );

        UTF_REQUIRE_EQUAL( decoder.dynamicTable().capacity(), bound / 8U );
    }

    /*
     * An entry larger than the capacity, within the decoded bound: RFC 7541 4.4 has it empty the
     * table rather than enter it
     */

    {
        HpackDecoder decoder( 256U );

        std::vector< HpackField > primed;
        HpackFieldList fields;

        UTF_REQUIRE(
            decodeText( decoder, insertingEntries( 1U, 100U, primed, 201U ), bound, fields ) ==
                HpackDecoder::Outcome::Complete
            );

        requireTableHolds( decoder, primed );

        std::vector< HpackField > oversize;

        const auto block = insertingEntries( 1U, 300U, oversize, 202U );

        UTF_REQUIRE_EQUAL( oversize[ 0 ].hpackSize(), static_cast< std::size_t >( 300U ) );

        UTF_REQUIRE( decodeText( decoder, block, bound, fields ) == HpackDecoder::Outcome::Complete );

        UTF_REQUIRE_EQUAL( fields.size(), static_cast< std::size_t >( 1U ) );
        UTF_REQUIRE( fields[ 0 ] == oversize[ 0 ] );

        requireTableHolds( decoder, std::vector< HpackField >() );
    }

    /*
     * Ten blocks in a row, each inserting up to the decoded bound: the count is per block, so a
     * peer which fills its table block after block is never refused for it
     */

    {
        HpackDecoder decoder;

        for( std::size_t round = 0U; round < 10U; ++round )
        {
            std::vector< HpackField > entries;

            const auto block = insertingEntries( 8U, bound, entries, 1U + round * 8U );

            HpackFieldList fields;

            UTF_REQUIRE(
                decodeText( decoder, block, bound, fields ) == HpackDecoder::Outcome::Complete
                );

            UTF_REQUIRE_EQUAL( fields.size(), entries.size() );
        }
    }
}

/**
 * @brief A block over its decoded bound but within the cap keeps today's behaviour - the outcome,
 * the stream reset and the refusal it had before the cap (section 7.2, item 2)
 *
 * Each block inserts EXACTLY its limit, which the cap does not refuse: "more than" is strict
 */

UTF_AUTO_TEST_CASE( HpackBlockBounds_OverDecodedBoundWithinCapTests )
{
    using namespace bl::http2;
    using namespace utest::hpackbounds;

    /*
     * The decoder: capacity 4096 and a decoded bound of 1000, so a limit of 8192, twice the
     * capacity. The block is consumed to its end, the table holds what the block left, and the
     * next block decodes against it
     */

    {
        HpackDecoder decoder;

        std::vector< HpackField > entries;

        const auto block = insertingEntries( 8U, 8192U, entries );

        HpackFieldList fields;

        UTF_REQUIRE(
            decodeText( decoder, block, 1000U, fields ) ==
                HpackDecoder::Outcome::ExceededDecodedSizeLimit
            );

        UTF_REQUIRE( fields.empty() );

        std::vector< HpackField > newest;

        for( std::size_t i = 0U; i < 4U; ++i )
        {
            newest.push_back( entries[ 7U - i ] );
        }

        requireTableHolds( decoder, newest );

        UTF_REQUIRE(
            decodeText( decoder, utest::h2fingerprint::indexedField( 62U ), 8192U, fields ) ==
                HpackDecoder::Outcome::Complete
            );

        UTF_REQUIRE_EQUAL( fields.size(), static_cast< std::size_t >( 1U ) );
        UTF_REQUIRE( fields[ 0 ] == entries[ 7 ] );
    }

    /*
     * The session, default profile: a decoded bound of 65536 and a table of 4096, so a limit of
     * 65536. The response is :status 200, 42 octets, ahead of sixteen entries of 4096 octets,
     * which insert exactly 65536 and emit 65578. One StreamClosed with ENHANCE_YOUR_CALM, one
     * RST_STREAM written, and the connection stays open; the next response, on a second stream,
     * names the entry the refused block inserted last, and decodes to it
     */

    {
        const auto now = utest::h2fingerprint::baseTime();

        Session session( StreamRole::Client, now );

        UTF_REQUIRE_EQUAL( session.maxDecodedHeaderListSize(), static_cast< std::size_t >( 65536U ) );

        settle( session, now );

        const auto first = session.submitRequest( utest::h2fingerprint::makeRequest() );
        const auto second = session.submitRequest( utest::h2fingerprint::makeRequest() );

        ( void ) utest::h2fingerprint::produceText( session, now );

        std::vector< HpackField > entries;

        const auto block =
            utest::h2fingerprint::indexedField( 8U ) +                  /* :status 200 */
            insertingEntries( 16U, 65536U, entries );

        UTF_REQUIRE_EQUAL( entries[ 0 ].hpackSize(), static_cast< std::size_t >( 4096U ) );
        UTF_REQUIRE_EQUAL( 42U + sizeOf( entries ), static_cast< std::size_t >( 65578U ) );

        feedText( session, headerBlockFrames( first, block ), now );

        UTF_REQUIRE( ! session.isClosed() );

        const auto events = drainAll( session );

        UTF_REQUIRE_EQUAL( events.size(), static_cast< std::size_t >( 1U ) );
        UTF_REQUIRE( events[ 0 ].type == SessionEventType::StreamClosed );
        UTF_REQUIRE_EQUAL( events[ 0 ].streamId.value(), first );
        UTF_REQUIRE_EQUAL(
            events[ 0 ].errorCode.value(),
            static_cast< std::uint32_t >( Globals::ERROR_CODE_ENHANCE_YOUR_CALM )
            );

        const auto out = utest::h2fingerprint::produceText( session, now );

        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_RST_STREAM ), 1U );
        UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_GOAWAY ), 0U );

        feedText(
            session,
            headerBlockFrames(
                second,
                utest::h2fingerprint::indexedField( 8U ) + utest::h2fingerprint::indexedField( 62U )
                ),
            now
            );

        UTF_REQUIRE( ! session.isClosed() );

        const auto next = drainAll( session );

        UTF_REQUIRE( ! next.empty() );
        UTF_REQUIRE( next[ 0 ].type == SessionEventType::Headers );
        UTF_REQUIRE_EQUAL( next[ 0 ].streamId.value(), second );
        UTF_REQUIRE_EQUAL( next[ 0 ].status.value(), 200U );

        bool found = false;

        for( std::size_t i = 0U; i < next[ 0 ].fields.size(); ++i )
        {
            if( next[ 0 ].fields[ i ] == entries[ 15 ] )
            {
                found = true;
            }
        }

        UTF_REQUIRE( found );
    }

    /*
     * The fingerprint: a fresh table of 65536 and a decoded bound of 65536, so a limit of 131072.
     * The request's pseudo-headers, then two entries of 65536 octets which insert exactly 131072:
     * refused for its decoded size, with no code - today's refusal
     */

    {
        std::vector< HpackField > entries;

        const auto block =
            utest::h2fingerprint::requestBlock( "masp" ) + insertingEntries( 2U, 131072U, entries );

        UTF_REQUIRE_EQUAL( entries[ 0 ].hpackSize(), static_cast< std::size_t >( 65536U ) );

        utest::h2fingerprint::requireRefused(
            utest::h2fingerprint::preface() +
                utest::h2fingerprint::settingsFrame( std::vector< Http2Setting >() ) +
                utest::h2fingerprint::headersFrame( 1U, block, true ),
            "the opening's first header block decodes to more than 65536 octets",
            utest::h2fingerprint::NO_ERROR_CODE
            );
    }
}

/**
 * @brief Twice an enormous capacity must not wrap (section 7.2, item 3)
 *
 * The cap's second term is twice the table's capacity, and the doubling saturates (section 2.1).
 * A capacity of exactly SIZE_MAX / 2 + 1 is the one whose doubling, had it wrapped, would be 0 -
 * which, with a decoded bound of zero, would refuse the first insertion. It must decode instead.
 * Neither the decoder nor the table checks a capacity, so either takes this one
 */

UTF_AUTO_TEST_CASE( HpackBlockBounds_EnormousCapacityTests )
{
    using namespace bl::http2;
    using namespace utest::hpackbounds;

    const std::size_t capacity = std::numeric_limits< std::size_t >::max() / 2U + 1U;

    HpackDecoder decoder( capacity );

    UTF_REQUIRE_EQUAL( decoder.dynamicTable().capacity(), capacity );

    std::vector< HpackField > entries;

    const auto block = insertingEntries( 1U, 100U, entries );

    HpackFieldList fields;

    UTF_REQUIRE(
        decodeText( decoder, block, 0U, fields ) == HpackDecoder::Outcome::ExceededDecodedSizeLimit
        );

    UTF_REQUIRE( fields.empty() );

    requireTableHolds( decoder, entries );
}

namespace utest
{
    namespace hpackbounds
    {
        /**
         * @brief The reason the cap's refusal carries, at a given limit - a fixed string and our
         * own number, as HpackErrorT's rule for a reason asks
         */

        inline std::string capReason( SAA_in const std::size_t limit )
        {
            return
                "a header block inserts more than " +
                std::to_string( limit ) +
                " octets into the HPACK dynamic table";
        }

        /**
         * @brief The block must be refused by the cap: Http2ProtocolException, its RFC 9113
         * section 7 code ENHANCE_YOUR_CALM, and the cap's own reason at 'limit'
         */

        inline void requireCapRefusal(
            SAA_inout       bl::http2::HpackDecoder&             decoder,
            SAA_in          const std::string&                   block,
            SAA_in          const std::size_t                    maxDecodedSize,
            SAA_in          const std::size_t                    limit
            )
        {
            bool refused = false;

            try
            {
                bl::http2::HpackFieldList fields;

                ( void ) decodeText( decoder, block, maxDecodedSize, fields );
            }
            catch( bl::Http2ProtocolException& e )
            {
                refused = true;

                const auto* const code =
                    bl::eh::get_error_info< bl::eh::errinfo_http2_error_code >( e );

                UTF_REQUIRE( code != nullptr );

                UTF_REQUIRE_EQUAL(
                    *code,
                    static_cast< std::uint32_t >( bl::http2::Globals::ERROR_CODE_ENHANCE_YOUR_CALM )
                    );

                const std::string message( e.what() );

                if( ! bl::cpp::contains( message, capReason( limit ) ) )
                {
                    UTF_FAIL(
                        BL_MSG()
                            << "The refusal reads '"
                            << message
                            << "' and does not name '"
                            << capReason( limit )
                            << "'"
                        );
                }
            }

            UTF_REQUIRE( refused );
        }

        /**
         * @brief The error code of the one GOAWAY frame in 'bytes' - RFC 9113 6.8: the last
         * stream identifier, then the error code, each four octets
         */

        inline std::uint32_t goAwayErrorCode( SAA_in const std::string& bytes )
        {
            const auto frames = utest::h2fingerprint::framesOf( bytes );

            std::size_t offset = 0U;
            std::size_t found = 0U;
            std::uint32_t code = 0U;

            for( std::size_t i = 0U; i < frames.size(); ++i )
            {
                if( frames[ i ].type == bl::http2::Globals::FRAME_TYPE_GOAWAY )
                {
                    UTF_REQUIRE( frames[ i ].length >= 8U );

                    const std::size_t at = offset + 9U + 4U;

                    code =
                        ( utest::h2fingerprint::octetAt( bytes, at ) << 24 ) |
                        ( utest::h2fingerprint::octetAt( bytes, at + 1U ) << 16 ) |
                        ( utest::h2fingerprint::octetAt( bytes, at + 2U ) << 8 ) |
                        utest::h2fingerprint::octetAt( bytes, at + 3U );

                    ++found;
                }

                offset += 9U + frames[ i ].length;
            }

            UTF_REQUIRE_EQUAL( found, static_cast< std::size_t >( 1U ) );

            return code;
        }

        /**
         * @brief A response the session reads at the cap's edge, and what must follow from it
         *
         * The block is :status 200, 42 octets, then 'count' entries inserting 'inserted' octets
         * in all, on a session past its preface with one request open. At the limit the block is
         * over the decoded bound, so the stream is reset and the connection stays open; past it,
         * the connection ends with ENHANCE_YOUR_CALM
         */

        inline void requireSessionAtTheEdge(
            SAA_in          const bl::http2::Http2Profile&       profile,
            SAA_in          const bl::http2::SessionLimits&      limits,
            SAA_in          const std::size_t                    count,
            SAA_in          const std::size_t                    inserted,
            SAA_in          const std::size_t                    limit
            )
        {
            using namespace bl::http2;

            const auto now = utest::h2fingerprint::baseTime();

            Session session( StreamRole::Client, now, profile, limits );

            settle( session, now );

            const auto streamId = session.submitRequest( utest::h2fingerprint::makeRequest() );

            ( void ) utest::h2fingerprint::produceText( session, now );

            std::vector< HpackField > entries;

            const auto block =
                utest::h2fingerprint::indexedField( 8U ) +                  /* :status 200 */
                insertingEntries( count, inserted, entries );

            UTF_REQUIRE(
                block.size() <=
                    static_cast< std::size_t >( Globals::MAX_COMPRESSED_HEADER_BLOCK_SIZE_DEFAULT )
                );

            UTF_REQUIRE( 42U + sizeOf( entries ) > session.maxDecodedHeaderListSize() );

            feedText( session, headerBlockFrames( streamId, block ), now );

            const auto events = drainAll( session );
            const auto out = utest::h2fingerprint::produceText( session, now );

            if( inserted <= limit )
            {
                UTF_REQUIRE( ! session.isClosed() );

                UTF_REQUIRE_EQUAL( events.size(), static_cast< std::size_t >( 1U ) );
                UTF_REQUIRE( events[ 0 ].type == SessionEventType::StreamClosed );
                UTF_REQUIRE_EQUAL( events[ 0 ].streamId.value(), streamId );
                UTF_REQUIRE_EQUAL(
                    events[ 0 ].errorCode.value(),
                    static_cast< std::uint32_t >( Globals::ERROR_CODE_ENHANCE_YOUR_CALM )
                    );

                UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_RST_STREAM ), 1U );
                UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_GOAWAY ), 0U );

                return;
            }

            UTF_REQUIRE( session.isClosed() );

            UTF_REQUIRE_EQUAL(
                session.connectionErrorCode(),
                static_cast< std::uint32_t >( Globals::ERROR_CODE_ENHANCE_YOUR_CALM )
                );

            std::size_t connectionErrors = 0U;
            std::size_t streamsClosed = 0U;

            for( std::size_t i = 0U; i < events.size(); ++i )
            {
                if( events[ i ].type == SessionEventType::ConnectionError )
                {
                    ++connectionErrors;

                    UTF_REQUIRE_EQUAL(
                        events[ i ].errorCode.value(),
                        static_cast< std::uint32_t >( Globals::ERROR_CODE_ENHANCE_YOUR_CALM )
                        );

                    if( ! bl::cpp::contains( events[ i ].reason, capReason( limit ) ) )
                    {
                        UTF_FAIL(
                            BL_MSG()
                                << "The connection error reads '"
                                << events[ i ].reason
                                << "' and does not name '"
                                << capReason( limit )
                                << "'"
                            );
                    }
                }
                else if( events[ i ].type == SessionEventType::StreamClosed )
                {
                    ++streamsClosed;

                    UTF_REQUIRE_EQUAL( events[ i ].streamId.value(), streamId );
                    UTF_REQUIRE_EQUAL(
                        events[ i ].errorCode.value(),
                        static_cast< std::uint32_t >( Globals::ERROR_CODE_ENHANCE_YOUR_CALM )
                        );
                }
            }

            UTF_REQUIRE_EQUAL( connectionErrors, static_cast< std::size_t >( 1U ) );
            UTF_REQUIRE_EQUAL( streamsClosed, static_cast< std::size_t >( 1U ) );

            UTF_REQUIRE_EQUAL(
                goAwayErrorCode( out ),
                static_cast< std::uint32_t >( Globals::ERROR_CODE_ENHANCE_YOUR_CALM )
                );

            UTF_REQUIRE_EQUAL( countFrames( out, Globals::FRAME_TYPE_RST_STREAM ), 0U );
        }

    } // hpackbounds

} // utest

/**
 * @brief The cap at each of its edges, on the decoder alone (section 7.3, item 1)
 *
 * Each limit is tested at the limit, which is not refused, and at the limit plus one, which raises
 * Http2ProtocolException with ENHANCE_YOUR_CALM. Before the cap the second block of each pair
 * decodes, so each pair is red against the unfixed code
 */

UTF_AUTO_TEST_CASE( HpackBlockBounds_InsertionCapEdgesTests )
{
    using namespace bl::http2;
    using namespace utest::hpackbounds;

    /*
     * The decoded-bound term: capacity 4096 and a decoded bound of 65536, so a limit of 65536. At
     * the limit the block emits exactly its bound and is Complete
     */

    {
        HpackDecoder decoder;

        std::vector< HpackField > entries;
        HpackFieldList fields;

        UTF_REQUIRE(
            decodeText( decoder, insertingEntries( 16U, 65536U, entries ), 65536U, fields ) ==
                HpackDecoder::Outcome::Complete
            );

        UTF_REQUIRE_EQUAL( fields.size(), static_cast< std::size_t >( 16U ) );

        requireCapRefusal( decoder, insertingEntries( 16U, 65537U, entries ), 65536U, 65536U );
    }

    /*
     * The capacity term: capacity 4096 and a decoded bound of 1000, so a limit of 8192. At the
     * limit the block is over its decoded bound and is consumed to its end
     */

    {
        HpackDecoder decoder;

        std::vector< HpackField > entries;
        HpackFieldList fields;

        UTF_REQUIRE(
            decodeText( decoder, insertingEntries( 2U, 8192U, entries ), 1000U, fields ) ==
                HpackDecoder::Outcome::ExceededDecodedSizeLimit
            );

        requireCapRefusal( decoder, insertingEntries( 2U, 8193U, entries ), 1000U, 8192U );
    }

    /*
     * A size update inside the block moves the capacity, and the limit follows. Down: an update to
     * 1024 gives a limit of 2048 against a decoded bound of 100
     */

    {
        HpackDecoder decoder;

        std::vector< HpackField > entries;
        HpackFieldList fields;

        UTF_REQUIRE(
            decodeText(
                decoder,
                utest::h2fingerprint::sizeUpdate( 1024U ) + insertingEntries( 2U, 2048U, entries ),
                100U,
                fields
                ) ==
                HpackDecoder::Outcome::ExceededDecodedSizeLimit
            );

        requireCapRefusal(
            decoder,
            utest::h2fingerprint::sizeUpdate( 1024U ) + insertingEntries( 2U, 2049U, entries ),
            100U,
            2048U
            );
    }

    /*
     * And up: after a block which lowered the capacity to 512, an update back to 4096 gives 8192 -
     * not the 1024 that the capacity at the block's start would give
     */

    {
        HpackDecoder decoder;

        std::vector< HpackField > entries;
        HpackFieldList fields;

        UTF_REQUIRE(
            decodeText( decoder, utest::h2fingerprint::sizeUpdate( 512U ), 100U, fields ) ==
                HpackDecoder::Outcome::Complete
            );

        UTF_REQUIRE_EQUAL( decoder.dynamicTable().capacity(), static_cast< std::size_t >( 512U ) );

        UTF_REQUIRE(
            decodeText(
                decoder,
                utest::h2fingerprint::sizeUpdate( 4096U ) + insertingEntries( 2U, 8192U, entries ),
                100U,
                fields
                ) ==
                HpackDecoder::Outcome::ExceededDecodedSizeLimit
            );

        UTF_REQUIRE(
            decodeText( decoder, utest::h2fingerprint::sizeUpdate( 512U ), 100U, fields ) ==
                HpackDecoder::Outcome::Complete
            );

        requireCapRefusal(
            decoder,
            utest::h2fingerprint::sizeUpdate( 4096U ) + insertingEntries( 2U, 8193U, entries ),
            100U,
            8192U
            );
    }

    /*
     * An entry larger than the capacity counts at its full size, though nothing of it is kept:
     * capacity 256 and a decoded bound of 0, so a limit of 512. 300 and 212 are not refused, and
     * 300 and 213 are - counting the 300 as nothing would leave 213, which would not be
     */

    {
        HpackDecoder decoder( 256U );

        std::vector< HpackField > large;
        std::vector< HpackField > small;
        HpackFieldList fields;

        const auto oversize = insertingEntries( 1U, 300U, large );

        UTF_REQUIRE_EQUAL( large[ 0 ].hpackSize(), static_cast< std::size_t >( 300U ) );

        UTF_REQUIRE(
            decodeText( decoder, oversize + insertingEntries( 1U, 212U, small, 2U ), 0U, fields ) ==
                HpackDecoder::Outcome::ExceededDecodedSizeLimit
            );

        requireCapRefusal( decoder, oversize + insertingEntries( 1U, 213U, small, 2U ), 0U, 512U );
    }
}

/**
 * @brief A refused block leaves the dynamic table exactly as the block found it (section 7.3,
 * item 2)
 *
 * The refused block opens with a size update and inserts past its limit. Its transaction rolls it
 * back: every entry, the size, and the capacity before the update. Before the cap the block
 * decoded, and the table it left was not the primed one
 */

UTF_AUTO_TEST_CASE( HpackBlockBounds_RollbackOnRefusalTests )
{
    using namespace bl::http2;
    using namespace utest::hpackbounds;

    HpackDecoder decoder;

    std::vector< HpackField > primed;
    HpackFieldList fields;

    UTF_REQUIRE(
        decodeText( decoder, insertingEntries( 4U, 4096U, primed, 301U ), 8192U, fields ) ==
            HpackDecoder::Outcome::Complete
        );

    std::vector< HpackField > newestFirst( primed.rbegin(), primed.rend() );

    requireTableHolds( decoder, newestFirst );

    /*
     * An update to 2048, then insertions of 4097 octets against a decoded bound of 100: the limit
     * is twice the new capacity, 4096
     */

    std::vector< HpackField > refused;

    requireCapRefusal(
        decoder,
        utest::h2fingerprint::sizeUpdate( 2048U ) + insertingEntries( 4U, 4097U, refused, 311U ),
        100U,
        4096U
        );

    requireTableHolds( decoder, newestFirst );

    UTF_REQUIRE_EQUAL( decoder.dynamicTable().capacity(), static_cast< std::size_t >( 4096U ) );

    /*
     * And the primed entries are still where the peer's encoder expects them
     */

    std::string block;

    for( std::uint32_t index = 62U; index < 66U; ++index )
    {
        block += utest::h2fingerprint::indexedField( index );
    }

    UTF_REQUIRE( decodeText( decoder, block, 8192U, fields ) == HpackDecoder::Outcome::Complete );

    UTF_REQUIRE_EQUAL( fields.size(), newestFirst.size() );

    for( std::size_t i = 0U; i < fields.size(); ++i )
    {
        UTF_REQUIRE( fields[ i ] == newestFirst[ i ] );
    }
}

/**
 * @brief The cap ends the session's connection, the way the session's other per-block caps do
 * (section 7.3, item 3)
 *
 * Each profile at its limit, which resets the stream and keeps the connection, and at the limit
 * plus one, which ends the connection: the session closed with ENHANCE_YOUR_CALM, one
 * ConnectionError event naming the cap, the stream's StreamClosed, and a GOAWAY written with no
 * RST_STREAM. Before the cap, the second block of each pair only reset its stream
 */

UTF_AUTO_TEST_CASE( HpackBlockBounds_SessionConnectionErrorTests )
{
    using namespace bl::http2;
    using namespace utest::hpackbounds;

    /*
     * The default profile: a decoded bound of 65536 and a table of 4096, so a limit of 65536 -
     * sixteen entries of 4096 octets, and then one octet more
     */

    requireSessionAtTheEdge( Http2Profile(), SessionLimits(), 16U, 65536U, 65536U );
    requireSessionAtTheEdge( Http2Profile(), SessionLimits(), 16U, 65537U, 65536U );

    /*
     * The Chrome-shaped profile: a table of 65536 and a decoded bound of 262144, so a limit of
     * 262144 - sixteen entries of 16384 octets, which the 256 KB block bound carries, since each
     * is 27 octets fewer in the block than it counts
     */

    {
        Http2Profile chrome;

        chrome.settings.push_back(
            utest::h2fingerprint::setting( Globals::SETTINGS_HEADER_TABLE_SIZE, 65536U )
            );

        chrome.settings.push_back(
            utest::h2fingerprint::setting( Globals::SETTINGS_MAX_HEADER_LIST_SIZE, 262144U )
            );

        requireSessionAtTheEdge( chrome, SessionLimits(), 16U, 262144U, 262144U );
        requireSessionAtTheEdge( chrome, SessionLimits(), 16U, 262145U, 262144U );
    }

    /*
     * The capacity term at the session: SessionLimits::maxDecodedHeaderListSize of 1000 at the
     * default table, so a limit of 8192, twice the capacity
     */

    {
        SessionLimits limits;

        limits.maxDecodedHeaderListSize = 1000U;

        requireSessionAtTheEdge( Http2Profile(), limits, 2U, 8192U, 8192U );
        requireSessionAtTheEdge( Http2Profile(), limits, 2U, 8193U, 8192U );
    }
}

/**
 * @brief Fingerprint.h inherits the cap, and keeps its code (section 7.3, item 4)
 *
 * Each first block carries the request's pseudo-headers ahead of its insertions, so that it is
 * over its decoded bound at its edge. Checked whole, where the code must be ENHANCE_YOUR_CALM,
 * and an octet at a time, where the reason is checked - the cap's reason is its own, so both tell
 * its refusal from the decoded-size one. Before the cap each was refused for its decoded size,
 * with no code
 */

UTF_AUTO_TEST_CASE( HpackBlockBounds_FingerprintRefusalTests )
{
    using namespace bl::http2;
    using namespace utest::hpackbounds;

    const auto head =
        utest::h2fingerprint::preface() +
        utest::h2fingerprint::settingsFrame( std::vector< Http2Setting >() );

    /*
     * A fresh table of 65536 and a decoded bound of 65536, so a limit of 131072: one octet more
     */

    {
        std::vector< HpackField > entries;

        const auto block =
            utest::h2fingerprint::requestBlock( "masp" ) + insertingEntries( 2U, 131073U, entries );

        utest::h2fingerprint::requireRefused(
            head + utest::h2fingerprint::headersFrame( 1U, block, true ),
            capReason( 131072U ),
            Globals::ERROR_CODE_ENHANCE_YOUR_CALM
            );
    }

    /*
     * A first block opening with a size update to 16384, so a limit of 65536, the decoded bound:
     * 65537 octets inserted are refused by the cap, and 65536 for the decoded size, with no code
     */

    {
        std::vector< HpackField > entries;

        const auto opening =
            utest::h2fingerprint::sizeUpdate( 16384U ) + utest::h2fingerprint::requestBlock( "masp" );

        utest::h2fingerprint::requireRefused(
            head +
                utest::h2fingerprint::headersFrame(
                    1U,
                    opening + insertingEntries( 4U, 65537U, entries ),
                    true
                    ),
            capReason( 65536U ),
            Globals::ERROR_CODE_ENHANCE_YOUR_CALM
            );

        utest::h2fingerprint::requireRefused(
            head +
                utest::h2fingerprint::headersFrame(
                    1U,
                    opening + insertingEntries( 4U, 65536U, entries ),
                    true
                    ),
            "the opening's first header block decodes to more than 65536 octets",
            utest::h2fingerprint::NO_ERROR_CODE
            );
    }
}

namespace utest
{
    namespace hpackbounds
    {
        /**
         * @brief The block must be refused as RFC 9113 4.3's COMPRESSION_ERROR
         */

        inline void requireCompressionError(
            SAA_inout       bl::http2::HpackDecoder&             decoder,
            SAA_in          const std::string&                   block,
            SAA_in          const std::size_t                    maxDecodedSize
            )
        {
            bool caught = false;

            try
            {
                bl::http2::HpackFieldList fields;

                ( void ) decodeText( decoder, block, maxDecodedSize, fields );
            }
            catch( bl::Http2ProtocolException& e )
            {
                caught = true;

                const auto* const code =
                    bl::eh::get_error_info< bl::eh::errinfo_http2_error_code >( e );

                UTF_REQUIRE( code != nullptr );

                UTF_REQUIRE_EQUAL(
                    *code,
                    static_cast< std::uint32_t >( bl::http2::Globals::ERROR_CODE_COMPRESSION_ERROR )
                    );
            }

            UTF_REQUIRE( caught );
        }

        /**
         * @brief Two entries of 200 octets, so that both tables have something to name, and the
         * first combined index beyond both is 64
         */

        inline std::vector< bl::http2::HpackField > prime( SAA_inout bl::http2::HpackDecoder& decoder )
        {
            std::vector< bl::http2::HpackField > entries;
            bl::http2::HpackFieldList fields;

            UTF_REQUIRE(
                decodeText( decoder, insertingEntries( 2U, 400U, entries, 401U ), 8192U, fields ) ==
                    bl::http2::HpackDecoder::Outcome::Complete
                );

            UTF_REQUIRE_EQUAL( decoder.dynamicTable().entryCount(), static_cast< std::size_t >( 2U ) );

            return entries;
        }

    } // hpackbounds

} // utest

/**
 * @brief Past its decoded bound a block is still validated, decoded and inserted exactly as before
 * (section 7.2, item 4)
 *
 * Every block here passes its bound of 100 at its first field, a literal of 238 octets which
 * inserts nothing, and then carries what follows. Each bad index, each bad string and a size
 * update out of place is still COMPRESSION_ERROR; inserting literals still insert, so the table
 * ends where the peer's encoder ended it; and the outcome is still ExceededDecodedSizeLimit, with
 * nothing kept. Green before the decoder stops building the fields it drops, and after it
 */

UTF_AUTO_TEST_CASE( HpackBlockBounds_PastTheBoundBehaviourTests )
{
    using namespace bl::http2;
    using namespace utest::hpackbounds;

    const std::size_t bound = 100U;

    const auto over = utest::h2fingerprint::literalWithNewName( "x-over", std::string( 200U, 'o' ) );

    UTF_REQUIRE_EQUAL(
        entrySize( "x-over", std::string( 200U, 'o' ) ),
        static_cast< std::size_t >( 238U )
        );

    std::vector< std::string > bad;

    /*
     * The bad indices: 0, and beyond both tables, in an indexed field; and a name index beyond both
     * tables in each of the three literals - with incremental indexing, without indexing, and
     * never indexed
     */

    bad.push_back( over + utest::h2fingerprint::octet( 0x80U ) );
    bad.push_back( over + utest::h2fingerprint::indexedField( 64U ) );
    bad.push_back( over + insertingLiteralWithIndexedName( 64U, "v" ) );
    bad.push_back( over + utest::h2fingerprint::literalWithIndexedName( 64U, "v" ) );
    bad.push_back(
        over +
        utest::h2fingerprint::hpackInteger( 64U, 4U, 0x10U ) +
        utest::h2fingerprint::hpackString( "v" )
        );

    /*
     * The bad strings: a Huffman coded name of one octet, 00000 then 000, whose padding is not the
     * most significant bits of EOS; and a string which runs past the end of the block
     */

    bad.push_back(
        over +
        utest::h2fingerprint::octet( 0x00U ) +
        utest::h2fingerprint::octet( 0x81U ) +
        utest::h2fingerprint::octet( 0x00U ) +
        utest::h2fingerprint::hpackString( "v" )
        );

    bad.push_back(
        over +
        utest::h2fingerprint::octet( 0x00U ) +
        utest::h2fingerprint::hpackInteger( 100U, 7U, 0x00U ) +
        "abc"
        );

    /*
     * A size update after a field - here after an indexed field past the bound, which is the
     * representation the decoder stops building
     */

    bad.push_back(
        over + utest::h2fingerprint::indexedField( 62U ) + utest::h2fingerprint::sizeUpdate( 0U )
        );

    for( std::size_t i = 0U; i < bad.size(); ++i )
    {
        HpackDecoder decoder;

        const auto primed = prime( decoder );

        requireCompressionError( decoder, bad[ i ], bound );

        std::vector< HpackField > newestFirst( primed.rbegin(), primed.rend() );

        requireTableHolds( decoder, newestFirst );
    }

    /*
     * Inserting literals still insert past the bound: the table after the block is the table
     * after the same block decoded with no bound at all, entry for entry. The block mixes every
     * representation, naming entries the block itself inserted
     */

    {
        const auto block =
            over +
            insertingLiteral( "x-after", std::string( 300U, 'a' ) ) +
            utest::h2fingerprint::indexedField( 62U ) +
            insertingLiteralWithIndexedName( 62U, std::string( 100U, 'b' ) ) +
            utest::h2fingerprint::literalWithIndexedName( 62U, "c" ) +
            utest::h2fingerprint::indexedField( 63U ) +
            insertingLiteralWithIndexedName( 64U, std::string( 50U, 'd' ) );

        HpackDecoder bounded;
        HpackDecoder unbounded;

        ( void ) prime( bounded );
        ( void ) prime( unbounded );

        HpackFieldList fields;

        UTF_REQUIRE(
            decodeText( bounded, block, bound, fields ) ==
                HpackDecoder::Outcome::ExceededDecodedSizeLimit
            );

        UTF_REQUIRE( fields.empty() );

        HpackFieldList all;

        UTF_REQUIRE(
            decodeText( unbounded, block, std::numeric_limits< std::size_t >::max(), all ) ==
                HpackDecoder::Outcome::Complete
            );

        UTF_REQUIRE_EQUAL( all.size(), static_cast< std::size_t >( 7U ) );

        const auto& expected = unbounded.dynamicTable();

        UTF_REQUIRE_EQUAL( expected.entryCount(), static_cast< std::size_t >( 5U ) );

        std::vector< HpackField > newestFirst;

        for( std::size_t i = 0U; i < expected.entryCount(); ++i )
        {
            newestFirst.push_back( expected.at( i ) );
        }

        requireTableHolds( bounded, newestFirst );

        UTF_REQUIRE_EQUAL( bounded.dynamicTable().capacity(), expected.capacity() );
    }
}

namespace utest
{
    namespace hpackbounds
    {
        /*
         * The allocation counter's entry points - AllocationCounter.cpp, a translation unit of
         * its own, defines them and the replaced allocation functions they read
         */

        /**
         * @brief Whether this build replaced the allocation functions at all - it does not under
         * a sanitizer, whose runtime defines them itself
         */

        bool isAllocationCountAvailable() NOEXCEPT;

        /**
         * @brief Zeroes the count of octets requested of operator new on the calling thread, and
         * starts it
         */

        void armAllocationCount() NOEXCEPT;

        /**
         * @brief Stops the calling thread's count and returns it
         */

        std::size_t disarmAllocationCount() NOEXCEPT;

        /**
         * @brief Disarms the count on every path out of the scope it is declared in
         */

        class AllocationCountGuard FINAL
        {
            BL_NO_COPY_OR_MOVE( AllocationCountGuard )

        public:

            AllocationCountGuard() NOEXCEPT
            {
                armAllocationCount();
            }

            ~AllocationCountGuard() NOEXCEPT
            {
                ( void ) disarmAllocationCount();
            }
        };

        /**
         * @brief The octets one decode( ) requested of operator new on this thread - 'fields' is
         * reserved before the count is armed, so that the list's own growth is not counted, and
         * nothing else runs while it is armed
         */

        inline std::size_t countedDecode(
            SAA_inout       bl::http2::HpackDecoder&             decoder,
            SAA_in          const std::string&                   block,
            SAA_in          const std::size_t                    maxDecodedSize,
            SAA_out         bl::http2::HpackFieldList&           fields,
            SAA_out         bl::http2::HpackDecoder::Outcome&    outcome
            )
        {
            fields.clear();
            fields.reserve( 16U );

            std::size_t count = 0U;

            {
                AllocationCountGuard guard;

                outcome = decoder.decode( block.data(), block.size(), maxDecodedSize, fields );

                count = disarmAllocationCount();
            }

            return count;
        }

    } // hpackbounds

} // utest

/**
 * @brief Past its decoded bound the decoder builds nothing for a field it then drops (section 7.3,
 * item 5)
 *
 * Two decoders primed alike with one entry, whose 100-octet name and 900-octet value are both past
 * any library's inline string capacity - 22 characters on libc++, 15 on libstdc++ and MSVC. One is
 * given a block which passes its bound; the other the same block with 64 indexed fields and 64
 * literals without indexing appended, each naming that entry, the literals with an empty value,
 * not Huffman coded. The decoder still decodes every value past the bound, so a longer one would
 * still be allocated. Before the fix the appended representations copied the entry out of the
 * table - more than 64 x 1000 octets - and after it they cost nothing at all
 *
 * The count is AllocationCounter.cpp's, of what this thread requests of operator new. Under a
 * sanitizer the build replaces nothing, and the case skips itself
 */

UTF_AUTO_TEST_CASE( HpackBlockBounds_DroppedFieldsAreNotBuiltTests )
{
    using namespace bl::http2;
    using namespace utest::hpackbounds;

    UTF_SKIP_UNLESS(
        isAllocationCountAvailable(),
        "this build's sanitizer defines the allocation functions itself, so nothing counts them"
        );

    const std::string name( 100U, 'n' );
    const std::string value( 900U, 'v' );

    const auto entry = HpackField( std::string( name ), std::string( value ) );

    UTF_REQUIRE_EQUAL( entry.hpackSize(), static_cast< std::size_t >( 1032U ) );

    const auto prime = [ & ]( SAA_inout HpackDecoder& decoder ) -> void
    {
        HpackFieldList fields;

        UTF_REQUIRE(
            decodeText(
                decoder,
                insertingLiteral( name, value ),
                std::numeric_limits< std::size_t >::max(),
                fields
                ) ==
                HpackDecoder::Outcome::Complete
            );

        requireTableHolds( decoder, std::vector< HpackField >( 1U, entry ) );
    };

    HpackFieldList fields;
    HpackDecoder::Outcome outcome = HpackDecoder::Outcome::Complete;

    /*
     * The positive control first: a field the decoder keeps is counted, at least its name and its
     * value, since a string past the inline capacity costs at least its length plus one
     */

    {
        HpackDecoder decoder;

        prime( decoder );

        const auto count =
            countedDecode( decoder, utest::h2fingerprint::indexedField( 62U ), 8192U, fields, outcome );

        UTF_REQUIRE( outcome == HpackDecoder::Outcome::Complete );
        UTF_REQUIRE_EQUAL( fields.size(), static_cast< std::size_t >( 1U ) );
        UTF_REQUIRE( fields[ 0 ] == entry );

        UTF_REQUIRE( count >= name.size() + value.size() );
    }

    /*
     * Then the two decodes. The block keeps the entry, 1032 octets, and then passes its bound of
     * 2000 with a literal of 1238 which inserts nothing - its value is decoded in both, so it
     * cancels out
     */

    const auto block =
        utest::h2fingerprint::indexedField( 62U ) +
        utest::h2fingerprint::literalWithNewName( "x-over", std::string( 1200U, 'o' ) );

    std::string appended;

    for( std::size_t i = 0U; i < 64U; ++i )
    {
        appended += utest::h2fingerprint::indexedField( 62U );
    }

    for( std::size_t i = 0U; i < 64U; ++i )
    {
        appended += utest::h2fingerprint::literalWithIndexedName( 62U, std::string() );
    }

    HpackDecoder alone;
    HpackDecoder withAppended;

    prime( alone );
    prime( withAppended );

    const auto countAlone = countedDecode( alone, block, 2000U, fields, outcome );

    UTF_REQUIRE( outcome == HpackDecoder::Outcome::ExceededDecodedSizeLimit );
    UTF_REQUIRE( fields.empty() );

    const auto countWithAppended =
        countedDecode( withAppended, block + appended, 2000U, fields, outcome );

    UTF_REQUIRE( outcome == HpackDecoder::Outcome::ExceededDecodedSizeLimit );
    UTF_REQUIRE( fields.empty() );

    UTF_REQUIRE( countWithAppended >= countAlone );

    UTF_MESSAGE(
        BL_MSG()
            << "HPACK past the bound: the block alone requested "
            << countAlone
            << " octets, and with the 128 representations appended "
            << countWithAppended
        );

    UTF_REQUIRE_EQUAL( countWithAppended - countAlone, static_cast< std::size_t >( 0U ) );

    /*
     * And the outcome and the table are the same for the two blocks
     */

    requireTableHolds( alone, std::vector< HpackField >( 1U, entry ) );
    requireTableHolds( withAppended, std::vector< HpackField >( 1U, entry ) );
}

#endif /* __UTEST_TESTHPACKBLOCKBOUNDS_H_ */
