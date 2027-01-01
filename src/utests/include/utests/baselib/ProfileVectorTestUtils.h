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

#ifndef __UTEST_PROFILEVECTORTESTUTILS_H_
#define __UTEST_PROFILEVECTORTESTUTILS_H_

#include <baselib/httpclient/ClientTypes.h>

#include <baselib/http2/HpackDecoder.h>
#include <baselib/http2/Globals.h>

#include <baselib/core/FileEncoding.h>
#include <baselib/core/StringUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/TestUtils.h>
#include <utests/baselib/TlsWirePeer.h>
#include <utests/baselib/UtfArgsParser.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * The readers of what a wire peer received, and the format of the files which pin it
 *
 * They live here and not in a module directory because two modules pin what a built-in profile
 * sends - utf_baselib_h2profiles5, whose fidelity report and vectors they were written for, and
 * utf_baselib_h2profiles6, which pins the ordinary requests - and a test header may never be
 * included across module directories (src/utests/AGENTS.md)
 *
 * A data file is a comment, whose lines begin '#', and then its sections: a blank line, a line
 * "[name]" and a line per value. holdToFile( ) compares it with what a run sent, or writes it when
 * the run is given --output-path (scripts/impersonation/refreshing-the-builtin-profiles.md)
 */

namespace utest
{
    namespace fidelityreport
    {
        typedef std::vector< std::pair< std::string, std::string > >        fields_t;

        inline auto joined(
            SAA_in      const std::vector< std::string >&                       items,
            SAA_in_opt  const std::string&                                      separator = ", "
            )
            -> std::string
        {
            std::string result;

            for( std::size_t i = 0U; i < items.size(); ++i )
            {
                result += ( i == 0U ? std::string() : separator ) + items[ i ];
            }

            return result;
        }

        /**
         * @brief The opening as the peer received it: the preface, then every frame up to the one
         * which ends the first header block - the bytes L7-D's reader is given by the report
         */

        inline auto openingOf( SAA_in const sessionprofile::WireConnection& connection )
            -> std::vector< std::uint8_t >
        {
            enum : std::uint8_t
            {
                FRAME_CONTINUATION              = 0x09U,
            };

            const auto& preface = bl::http2::Globals::g_connectionPreface;

            std::vector< std::uint8_t > bytes( preface.begin(), preface.end() );

            for( const auto& frame : connection.frames )
            {
                const auto length = static_cast< std::uint32_t >( frame.payload.size() );
                const auto streamId = frame.streamId.value();

                const std::uint8_t header[ 9 ] =
                {
                    static_cast< std::uint8_t >( ( length >> 16 ) & 0xFFU ),
                    static_cast< std::uint8_t >( ( length >> 8 ) & 0xFFU ),
                    static_cast< std::uint8_t >( length & 0xFFU ),
                    frame.type.value(),
                    frame.flags.value(),
                    static_cast< std::uint8_t >( ( streamId >> 24 ) & 0x7FU ),
                    static_cast< std::uint8_t >( ( streamId >> 16 ) & 0xFFU ),
                    static_cast< std::uint8_t >( ( streamId >> 8 ) & 0xFFU ),
                    static_cast< std::uint8_t >( streamId & 0xFFU ),
                };

                bytes.insert( bytes.end(), header, header + sizeof( header ) );
                bytes.insert( bytes.end(), frame.payload.begin(), frame.payload.end() );

                const bool isHeaderBlock =
                    sessionprofile::WirePeer::FRAME_HEADERS == frame.type.value() ||
                    FRAME_CONTINUATION == frame.type.value();

                if( isHeaderBlock && 0U != ( frame.flags.value() & sessionprofile::WirePeer::FLAG_END_HEADERS ) )
                {
                    break;
                }
            }

            return bytes;
        }

        /**
         * @brief Each request's fields, decoded from the HEADERS frames the peer read, with the one
         * decoder a connection's blocks share (RFC 7541 2.2) - a block a frame, as this client sends
         */

        inline auto fieldsOf( SAA_in const sessionprofile::WireConnection& connection ) -> std::vector< fields_t >
        {
            enum : std::uint8_t
            {
                FLAG_PADDED                     = 0x08U,
                FLAG_PRIORITY                   = 0x20U,
            };

            bl::http2::HpackDecoder decoder;

            std::vector< fields_t > result;

            for( const auto& frame : connection.frames )
            {
                if( frame.type.value() != sessionprofile::WirePeer::FRAME_HEADERS )
                {
                    continue;
                }

                UTF_REQUIRE( 0U != ( frame.flags.value() & sessionprofile::WirePeer::FLAG_END_HEADERS ) );
                UTF_REQUIRE( 0U == ( frame.flags.value() & FLAG_PADDED ) );

                const std::size_t offset = 0U != ( frame.flags.value() & FLAG_PRIORITY ) ? 5U : 0U;

                UTF_REQUIRE( frame.payload.size() >= offset );

                bl::http2::HpackFieldList decoded;

                UTF_REQUIRE(
                    bl::http2::HpackDecoder::Outcome::Complete ==
                    decoder.decode(
                        frame.payload.data() + offset,
                        frame.payload.size() - offset,
                        std::numeric_limits< std::size_t >::max(),
                        decoded
                        )
                    );

                fields_t fields;

                for( const auto& field : decoded )
                {
                    fields.push_back( std::make_pair( field.name(), field.value() ) );
                }

                result.push_back( std::move( fields ) );
            }

            return result;
        }

        inline bool hasField(
            SAA_in      const fields_t&                                         fields,
            SAA_in      const std::string&                                      name,
            SAA_in_opt  const std::string&                                      value = std::string()
            )
        {
            for( const auto& field : fields )
            {
                if( field.first == name && ( value.empty() || field.second == value ) )
                {
                    return true;
                }
            }

            return false;
        }

        inline auto valueOf(
            SAA_in      const fields_t&                                         fields,
            SAA_in      const std::string&                                      name
            )
            -> std::string
        {
            for( const auto& field : fields )
            {
                if( field.first == name )
                {
                    return field.second;
                }
            }

            UTF_FAIL( "the request carried no field " + name );

            return std::string();
        }

    } // fidelityreport

    namespace profilevectors
    {
        using bl::httpclient::HttpRequestKind;

        typedef std::vector< std::string >                                      lines_t;
        typedef std::pair< std::string, lines_t >                               section_t;
        typedef std::vector< section_t >                                        sections_t;

        /**
         * @brief The three request kinds, each with the path it is sent to
         */

        struct Kind
        {
            HttpRequestKind                                                     kind;
            std::string                                                         name;
        };

        inline auto kinds() -> std::vector< Kind >
        {
            std::vector< Kind > all;

            all.push_back( Kind{ HttpRequestKind::Navigation, "navigation" } );
            all.push_back( Kind{ HttpRequestKind::Fetch, "fetch" } );
            all.push_back( Kind{ HttpRequestKind::Subresource, "subresource" } );

            return all;
        }

        /**
         * @brief A line with the peer's ephemeral port written {port}, so that the vectors do not
         * move from run to run (the L7-H note's LH1-2)
         */

        inline auto withPortWritten(
            SAA_in      std::string                                             line,
            SAA_in      const std::string&                                      port
            )
            -> std::string
        {
            bl::str::replace_all( line, "localhost:" + port, "localhost:{port}" );

            return line;
        }

        inline auto hexOf( SAA_in const std::string& bytes ) -> std::string
        {
            static const char* const digits = "0123456789abcdef";

            std::string text;

            for( const char c : bytes )
            {
                const auto octet = static_cast< unsigned char >( c );

                text += digits[ octet >> 4 ];
                text += digits[ octet & 0x0FU ];
            }

            return text;
        }

        /**
         * @brief A value's 'count' low octets, most significant first, as the frame header holds them
         */

        inline auto octetsOf(
            SAA_in      const std::uint32_t                                     value,
            SAA_in      const std::size_t                                       count
            )
            -> std::string
        {
            std::string bytes;

            for( std::size_t i = count; i > 0U; --i )
            {
                bytes += static_cast< char >( ( value >> ( 8U * ( i - 1U ) ) ) & 0xFFU );
            }

            return bytes;
        }

        /**
         * @brief Whether the string literal at 'pos' is Huffman coded, stepping over it - RFC 7541
         * section 5.2
         */

        inline auto stringCodingAt(
            SAA_in      const std::string&                                      block,
            SAA_inout   std::size_t&                                            pos
            )
            -> std::string
        {
            UTF_REQUIRE( pos < block.size() );

            const bool isHuffman = 0U != ( static_cast< unsigned char >( block[ pos ] ) & 0x80U );

            const auto length = bl::http2::HpackDecoder::decodeInteger( block.data(), block.size(), pos, 7U );

            UTF_REQUIRE( length <= block.size() - pos );

            pos += length;

            return isHuffman ? "huffman" : "raw";
        }

        /**
         * @brief Each HEADERS frame as the HTTP/2 vectors pin it: its flags, its priority fields,
         * and its header block's representation, a line per field and without the values - each
         * field's kind, the index its name or field takes, and whether its strings are Huffman
         * coded (RFC 7541 section 6; the L7-H note's 3.1, LH1-1)
         */

        inline auto headersLinesOf( SAA_in const sessionprofile::WireConnection& connection ) -> std::vector< lines_t >
        {
            enum : std::uint8_t
            {
                FLAG_END_STREAM                 = 0x01U,
                FLAG_END_HEADERS                = 0x04U,
                FLAG_PADDED                     = 0x08U,
                FLAG_PRIORITY                   = 0x20U,
            };

            /*
             * A line for each field the decoder reads from the same block, so that this reading has
             * stepped over the block as HPACK does
             */

            const auto decoded = fidelityreport::fieldsOf( connection );

            std::vector< lines_t > result;

            for( const auto& frame : connection.frames )
            {
                if( sessionprofile::WirePeer::FRAME_HEADERS != frame.type.value() )
                {
                    continue;
                }

                const auto flags = frame.flags.value();

                /*
                 * One block a frame, and no padding: what this client sends, and what the reading below
                 * takes as given
                 */

                UTF_REQUIRE( 0U != ( flags & FLAG_END_HEADERS ) );
                UTF_REQUIRE( 0U == ( flags & FLAG_PADDED ) );

                lines_t lines;

                {
                    std::vector< std::string > named;

                    if( 0U != ( flags & FLAG_END_STREAM ) )
                    {
                        named.push_back( "END_STREAM" );
                    }

                    named.push_back( "END_HEADERS" );

                    if( 0U != ( flags & FLAG_PRIORITY ) )
                    {
                        named.push_back( "PRIORITY" );
                    }

                    const auto others =
                        static_cast< std::uint32_t >( flags & ~( FLAG_END_STREAM | FLAG_END_HEADERS | FLAG_PRIORITY ) & 0xFFU );

                    if( 0U != others )
                    {
                        named.push_back( "the other bits 0x" + hexOf( octetsOf( others, 1U ) ) );
                    }

                    lines.push_back( "flags: " + fidelityreport::joined( named ) );
                }

                const auto& block = frame.payload;

                std::size_t pos = 0U;

                if( 0U != ( flags & FLAG_PRIORITY ) )
                {
                    UTF_REQUIRE( block.size() >= 5U );

                    const auto word = sessionprofile::uint32At( block, 0U );
                    const auto weight = static_cast< unsigned >( static_cast< unsigned char >( block[ 4U ] ) );

                    lines.push_back(
                        "priority: " + std::string( 0U != ( word & 0x80000000U ) ? "exclusive" : "not exclusive" ) +
                        ", stream dependency " + std::to_string( word & 0x7FFFFFFFU ) +
                        ", weight octet " + std::to_string( weight )
                        );

                    pos = 5U;
                }
                else
                {
                    lines.push_back( "priority: none" );
                }

                std::size_t fields = 0U;

                while( pos < block.size() )
                {
                    const auto octet = static_cast< unsigned char >( block[ pos ] );

                    if( 0U != ( octet & 0x80U ) )
                    {
                        const auto index = bl::http2::HpackDecoder::decodeInteger( block.data(), block.size(), pos, 7U );

                        lines.push_back( "indexed field, index " + std::to_string( index ) );

                        ++fields;

                        continue;
                    }

                    if( 0x20U == ( octet & 0xE0U ) )
                    {
                        const auto size = bl::http2::HpackDecoder::decodeInteger( block.data(), block.size(), pos, 5U );

                        lines.push_back( "dynamic table size update to " + std::to_string( size ) );

                        continue;
                    }

                    const bool isIncremental = 0x40U == ( octet & 0xC0U );
                    const bool isNeverIndexed = ! isIncremental && 0x10U == ( octet & 0xF0U );

                    const auto nameIndex = bl::http2::HpackDecoder::decodeInteger(
                        block.data(),
                        block.size(),
                        pos,
                        isIncremental ? 6U : 4U
                        );

                    std::string line =
                        isIncremental ?
                            "literal with incremental indexing" :
                            ( isNeverIndexed ? "literal never indexed" : "literal without indexing" );

                    line +=
                        0U == nameIndex ?
                            ": name literal " + stringCodingAt( block, pos ) :
                            ": name index " + std::to_string( nameIndex );

                    line += ", value " + stringCodingAt( block, pos );

                    lines.push_back( line );

                    ++fields;
                }

                UTF_REQUIRE( result.size() < decoded.size() );
                UTF_REQUIRE_EQUAL( fields, decoded[ result.size() ].size() );

                result.push_back( std::move( lines ) );
            }

            return result;
        }

        /**
         * @brief A vector file's text: its comment, whose lines each begin '#', then for each section
         * a blank line, a line "[name]" and a line per value - the format the browser files share
         */

        inline auto vectorFileText(
            SAA_in      const std::string&                                      comment,
            SAA_in      const sections_t&                                       sections
            )
            -> std::string
        {
            std::string text = comment;

            for( const auto& section : sections )
            {
                text += "\n[" + section.first + "]\n";

                for( const auto& line : section.second )
                {
                    /*
                     * A blank line ends a section, so a value which is one could not be read back
                     */

                    UTF_REQUIRE( ! line.empty() );
                    UTF_REQUIRE( std::string::npos == line.find( '\n' ) );

                    text += line + "\n";
                }
            }

            return text;
        }

        /**
         * @brief A file's sections, in order: its comment lines, each beginning '#', and then for
         * each section a blank line, a line "[name]" and its values
         */

        inline auto sectionsOf(
            SAA_in      const std::string&                                      text,
            SAA_in      const std::string&                                      file
            )
            -> sections_t
        {
            lines_t lines;

            for( std::size_t start = 0U; start < text.size(); )
            {
                const auto end = text.find( '\n', start );

                if( std::string::npos == end )
                {
                    UTF_FAIL( file + " does not end its last line" );
                }

                lines.push_back( text.substr( start, end - start ) );

                start = end + 1U;
            }

            std::size_t i = 0U;

            while( i < lines.size() && ! lines[ i ].empty() && '#' == lines[ i ][ 0U ] )
            {
                ++i;
            }

            sections_t sections;

            while( i < lines.size() )
            {
                const bool isSection =
                    lines[ i ].empty() &&
                    i + 1U < lines.size() &&
                    lines[ i + 1U ].size() > 2U &&
                    '[' == lines[ i + 1U ].front() &&
                    ']' == lines[ i + 1U ].back();

                if( ! isSection )
                {
                    UTF_FAIL( file + ": line " + std::to_string( i + 1U ) + " is not where a section begins" );
                }

                section_t section( lines[ i + 1U ].substr( 1U, lines[ i + 1U ].size() - 2U ), lines_t() );

                for( i += 2U; i < lines.size() && ! lines[ i ].empty(); ++i )
                {
                    section.second.push_back( lines[ i ] );
                }

                sections.push_back( std::move( section ) );
            }

            return sections;
        }

        inline auto findSection(
            SAA_in      const sections_t&                                       sections,
            SAA_in      const std::string&                                      name
            )
            -> const lines_t*
        {
            for( const auto& section : sections )
            {
                if( section.first == name )
                {
                    return &section.second;
                }
            }

            return nullptr;
        }

        /**
         * @brief Each section which moved between ours and the committed file, both shown
         */

        inline auto differencesOf(
            SAA_in      const sections_t&                                       ours,
            SAA_in      const sections_t&                                       committed,
            SAA_in      const std::string&                                      file
            )
            -> std::string
        {
            const auto valuesOf = []( SAA_in const lines_t& lines ) -> std::string
            {
                std::string values;

                for( const auto& line : lines )
                {
                    values += "    " + line + "\n";
                }

                return values.empty() ? std::string( "    (no values)\n" ) : values;
            };

            std::string text;

            for( const auto& section : ours )
            {
                const auto* const lines = findSection( committed, section.first );

                if( ! lines )
                {
                    text +=
                        file + ": [" + section.first + "] is not in the committed file; ours:\n" +
                        valuesOf( section.second );
                }
                else if( *lines != section.second )
                {
                    text +=
                        file + ": [" + section.first + "] moved\n  ours:\n" + valuesOf( section.second ) +
                        "  committed:\n" + valuesOf( *lines );
                }
            }

            for( const auto& section : committed )
            {
                if( ! findSection( ours, section.first ) )
                {
                    text += file + ": [" + section.first + "] is in the committed file, and this case writes none\n";
                }
            }

            if( text.empty() )
            {
                lines_t oursNames;
                lines_t committedNames;

                for( const auto& section : ours )
                {
                    oursNames.push_back( section.first );
                }

                for( const auto& section : committed )
                {
                    committedNames.push_back( section.first );
                }

                text +=
                    oursNames != committedNames ?
                        file + ": the committed file's sections are this case's in another order or number\n" :
                        file + ": the committed file differs outside its sections, in its comment or its blank lines\n";
            }

            return text;
        }

        /**
         * @brief Holds a committed data file to 'text', which a case has built from 'sections', and
         * fails with every section which moved, ours beside the committed one, and with 'tail'
         * behind them
         *
         * THE PIN MODE: given --output-path, the file goes there and the case fails, so that a run
         * given the option for the sake of another module can never pass it unseen (LH1-7 of the L7-H
         * note)
         */

        inline void holdToFile(
            SAA_in      const std::string&                                      file,
            SAA_in      const std::string&                                      text,
            SAA_in      const sections_t&                                       sections,
            SAA_in_opt  const std::string&                                      tail = std::string()
            )
        {
            const auto& outputPath = test::UtfArgsParser::outputPath();

            if( ! outputPath.empty() )
            {
                const auto path = bl::fs::path( outputPath ) / file;

                bl::encoding::writeTextFile( path, text, bl::encoding::TextFileEncoding::Utf8_NoPreamble );

                UTF_FAIL(
                    "Wrote " + path.string() + ". A run given --output-path always fails: build the module, which "
                    "copies data/ beside it, and run it again without --output-path to compare\n" + tail
                    );
            }

            if( ! bl::fs::exists( utest::TestUtils::resolveDataFilePath( file ) ) )
            {
                UTF_FAIL( "No committed " + file + " beside the module: pin it with --output-path\n" + tail );
            }

            const auto committed = utest::TestUtils::loadDataFile( file, true /* normalizeLineBreaks */ );

            if( committed != text )
            {
                /*
                 * Worked out ahead of the macro, which takes the globals lock before it evaluates
                 * its message: sectionsOf( ) fails with one of its own when the file is malformed,
                 * and that lock is not recursive (Utf.h)
                 */

                const auto differences = differencesOf( sections, sectionsOf( committed, file ), file );

                UTF_FAIL( differences + tail );
            }
        }

    } // profilevectors

} // utest

#endif /* __UTEST_PROFILEVECTORTESTUTILS_H_ */
