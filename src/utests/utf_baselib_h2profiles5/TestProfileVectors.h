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

#ifndef __UTEST_TESTPROFILEVECTORS_H_
#define __UTEST_TESTPROFILEVECTORS_H_

#include <baselib/httpclient/impersonation/BrowserProfiles.h>
#include <baselib/httpclient/impersonation/TlsClientHello.h>
#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/ContentDecoder.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/http2/Fingerprint.h>
#include <baselib/http2/HpackDecoder.h>
#include <baselib/http2/Http2Profile.h>
#include <baselib/http2/Globals.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/FileEncoding.h>
#include <baselib/core/Logging.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/StringUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/HttpClientSessionTlsTestUtils.h>
#include <utests/baselib/TestUtils.h>
#include <utests/baselib/TlsWirePeer.h>
#include <utests/baselib/UtfArgsParser.h>
#include <utests/baselib/Utf.h>

/*
 * THE WIRE READERS THESE CASES SHARE WITH L7-G'S LIVE IN THE FIDELITY REPORT'S HEADER - each
 * request's fields decoded from the HEADERS frames the peer read, and the opening L7-D's reader is
 * given - and are included rather than relied on to have been included first
 */

#include "TestFidelityReport.h"

/*
 * L7-H - the vectors of each built-in browser profile
 * (notes/plans/issues/l7-h-vectors-and-refresh-design.md 3.1 to 3.3, and 6)
 *
 * A VECTOR IS A VALUE THE LIBRARY SENDS, WRITTEN OUT LITERALLY AND COMMITTED, so that any change to
 * what goes on the wire is a diff which someone reads. Each case puts one built-in profile through
 * four sessions at a loopback wire peer - over HTTP/2 and over HTTP/1.1, each with no content
 * decoder registered and with one for every coding the profile names - and sends the three request
 * kinds on each. From what the peer received it builds the family's file, data/vectors-<family>.txt:
 *
 *  - profile: the profile's id, so that the file says which version of the profile it pins
 *  - tls.*: the JA3 string, its hash and the JA4 of the ClientHello
 *  - http2.*: the fingerprint string; the opening's bytes before the first HEADERS frame, as hex;
 *    and that frame's flags, its priority and its header block's representation, field by field
 *    and without the values, in each decoder state
 *  - headers.*: each request's fields as the peer received them, in order, per protocol, decoder
 *    state and kind, the peer's port written {port}
 *
 * and holds the committed file to it, failing with every section which moved, ours beside the
 * committed one. Given --output-path, after the -- which Boost.Test needs to leave it alone, it
 * writes the file to that directory instead, and fails: the pin mode a refresh runs, which can
 * never look like a pass (scripts/impersonation/refreshing-the-builtin-profiles.md)
 *
 * BESIDE THEM, THE BROWSER'S OWN VALUES: data/browser-<family>.txt, which builtin_profiles.py
 * generate writes from the recording the profile was derived from. The case computes from its
 * fields the browser's JA4, its JA3N, its JA3 where the recording does not permute its extensions,
 * and its HTTP/2 fingerprint, and writes them beside ours in the log and in any failure. Nothing of
 * ours is compared with them: the gap is what they show. Where the recording states a value as
 * well, the one computed must equal it (the note's P1)
 *
 * THE DECODER STATES (D-L7-3, F17). With none registered, accept-encoding is not sent (D9); with one
 * for each of the profile's codings, registered in the reverse of the profile's order, it goes out
 * in the profile's order. Neither session is strict, since a strict one sends the profile's list
 * whatever is registered, and neither is set up further - no caller languages, initiator or caller
 * header - so that the vectors are what a caller gets by default (the note's 3.1)
 */

namespace utest
{
    namespace profilevectors
    {
        using bl::httpclient::HttpRequestKind;

        typedef std::vector< std::string >                                      lines_t;
        typedef std::pair< std::string, lines_t >                               section_t;
        typedef std::vector< section_t >                                        sections_t;

        /**
         * @brief A content decoder for one coding, so that the session advertises it; no case here
         * gets a body coded in it, so it is never made
         */

        template
        <
            typename E = void
        >
        class AdvertisedDecoderT : public bl::httpclient::ContentDecoder
        {
            BL_DECLARE_OBJECT_IMPL_ONEIFACE( AdvertisedDecoderT, bl::httpclient::ContentDecoder )

        protected:

            const std::string                                                   m_coding;

            AdvertisedDecoderT( SAA_in std::string coding )
                :
                m_coding( BL_PARAM_FWD( coding ) )
            {
            }

        public:

            virtual const std::string& contentCoding() const NOEXCEPT OVERRIDE
            {
                return m_coding;
            }

            virtual void write(
                SAA_in          const bl::om::ObjPtr< bl::data::DataBlock >&    /* input */,
                SAA_in          const bl::httpclient::decoder_output_callback_t& /* output */
                ) OVERRIDE
            {
                BL_THROW( bl::UnexpectedException(), BL_MSG() << "No vector case gets a coded body" );
            }

            virtual void finish( SAA_in const bl::httpclient::decoder_output_callback_t& /* output */ ) OVERRIDE
            {
                BL_THROW( bl::UnexpectedException(), BL_MSG() << "No vector case gets a coded body" );
            }
        };

        typedef bl::om::ObjectImpl< AdvertisedDecoderT<> >                      AdvertisedDecoder;

        /**
         * @brief State B's registration: a decoder for each of the profile's codings, in the
         * reverse of the profile's order, so that a session which advertised the registry's order
         * rather than the profile's would show it (F17)
         */

        inline void registerInReverse(
            SAA_in      const bl::om::ObjPtr< sessiontls::TlsSessionImpl >&    session,
            SAA_in      const std::vector< std::string >&                       codings
            )
        {
            const std::vector< std::string > reversed( codings.rbegin(), codings.rend() );

            for( const auto& coding : reversed )
            {
                session -> decoders().registerDecoder(
                    coding,
                    [ coding ]() -> bl::om::ObjPtr< bl::httpclient::ContentDecoder >
                    {
                        return bl::om::qi< bl::httpclient::ContentDecoder >(
                            AdvertisedDecoder::createInstance( bl::cpp::copy( coding ) )
                            );
                    }
                    );
            }

            UTF_REQUIRE( reversed != codings );
            UTF_REQUIRE( session -> decoders().registeredCodings() == reversed );
        }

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
         * @brief What a peer received from one session which sent the three kinds, and the port it
         * listened on
         */

        struct Seen
        {
            std::vector< sessionprofile::WireConnection >                       connections;
            std::string                                                         port;
        };

        /**
         * @brief One session under the profile, over HTTP/2 or over HTTP/1.1, with decoders
         * registered or not, sending the three kinds in turn
         *
         * Over HTTP/1.1 the session offers http/1.1 alone, as utf_baselib_h2profiles4's case does,
         * so that the HTTP/2 sessions' hello is the one the TLS vectors are of
         */

        inline auto runSession(
            SAA_in      const bl::httpclient::impersonation::BrowserProfile&    profile,
            SAA_in      const bool                                              isHttp2,
            SAA_in      const bool                                              isRegistered
            )
            -> Seen
        {
            using namespace bl;
            using namespace utest::sessionprofile;

            WirePeer peer(
                isHttp2 ?
                    std::vector< std::string >{ "h2", "http/1.1" } :
                    std::vector< std::string >{ "http/1.1" }
                );

            httpclient::ClientSessionConfig config;

            if( ! isHttp2 )
            {
                config.connectionConfig.alpnOffer = std::vector< std::string >{ "http/1.1" };
            }

            const auto session = sessiontls::makeSession( config );

            BL_SCOPE_EXIT_WARN_ON_FAILURE(
                {
                    session -> dispose();
                },
                "utest::profilevectors::runSession"
                );

            session -> profile( profile );

            if( isRegistered )
            {
                registerInReverse( session, profile.headers.acceptEncoding );
            }

            const auto all = kinds();

            for( const auto& kind : all )
            {
                auto request = sessiontls::makeRequest( peer.port(), "/" + kind.name );

                request.kind( kind.kind );

                const auto task = sessiontls::runRequest( session, request );

                UTF_REQUIRE_EQUAL( task -> response().status(), 200U );
                UTF_REQUIRE_EQUAL( task -> response().negotiatedAlpn(), std::string( isHttp2 ? "h2" : "http/1.1" ) );
            }

            waitForAnsweredOf( peer, all.size() );

            UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

            Seen seen;

            seen.connections = peer.connections();
            seen.port = utils::lexical_cast< std::string >( peer.port() );

            return seen;
        }

        /**
         * @brief A line with the peer's ephemeral port written {port}, so that the vectors do not
         * move from run to run (the note's LH1-2)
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

        /**
         * @brief A request's fields over HTTP/2, as decoded from the HEADERS the peer read - the
         * pseudo-header fields included, so that their order is pinned with the rest
         */

        inline auto http2FieldLines(
            SAA_in      const Seen&                                             seen,
            SAA_in      const std::string&                                      path
            )
            -> lines_t
        {
            UTF_REQUIRE_EQUAL( seen.connections.size(), 1U );

            lines_t lines;
            std::size_t found = 0U;

            for( const auto& fields : fidelityreport::fieldsOf( seen.connections[ 0U ] ) )
            {
                if( ! fidelityreport::hasField( fields, ":path", path ) )
                {
                    continue;
                }

                ++found;

                for( const auto& field : fields )
                {
                    lines.push_back( withPortWritten( field.first + ": " + field.second, seen.port ) );
                }
            }

            UTF_REQUIRE_EQUAL( found, 1U );

            return lines;
        }

        /**
         * @brief A request's field lines over HTTP/1.1, as the head the peer read writes them, with
         * their casing
         */

        inline auto http11FieldLines(
            SAA_in      const Seen&                                             seen,
            SAA_in      const std::string&                                      path
            )
            -> lines_t
        {
            lines_t lines;
            std::size_t found = 0U;

            for( const auto& connection : seen.connections )
            {
                for( const auto& head : connection.heads )
                {
                    if( 0U != head.find( "GET " + path + " HTTP/1.1\r\n" ) )
                    {
                        continue;
                    }

                    ++found;

                    for( const auto& line : sessionprofile::fieldLinesOf( head ) )
                    {
                        lines.push_back( withPortWritten( line, seen.port ) );
                    }
                }
            }

            UTF_REQUIRE_EQUAL( found, 1U );

            return lines;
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
         * @brief The opening before the first HEADERS frame, as hex: the preface's line, then a line
         * per frame - its length, type, flags and stream, then its payload - every frame as sent
         *
         * No acknowledgement of the peer's SETTINGS can be among them: the first request's HEADERS
         * rides the opening's own write, which the connection makes before it schedules its first
         * read, and the peer sends its SETTINGS only once it has read the preface. One there would
         * be a change in what is sent, and this shows it (the note's 3.1, LH7-1)
         */

        inline auto openingLines( SAA_in const sessionprofile::WireConnection& connection ) -> lines_t
        {
            lines_t lines;

            lines.push_back( hexOf( bl::http2::Globals::g_connectionPreface ) );

            bool isHeadersFound = false;

            for( const auto& frame : connection.frames )
            {
                if( sessionprofile::WirePeer::FRAME_HEADERS == frame.type.value() )
                {
                    isHeadersFound = true;

                    break;
                }

                std::string line =
                    hexOf( octetsOf( static_cast< std::uint32_t >( frame.payload.size() ), 3U ) ) + " " +
                    hexOf( octetsOf( frame.type.value(), 1U ) ) + " " +
                    hexOf( octetsOf( frame.flags.value(), 1U ) ) + " " +
                    hexOf( octetsOf( frame.streamId.value() & 0x7FFFFFFFU, 4U ) );

                if( ! frame.payload.empty() )
                {
                    line += " " + hexOf( frame.payload );
                }

                lines.push_back( line );
            }

            UTF_REQUIRE( isHeadersFound );

            return lines;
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
         * @brief The first HEADERS frame as the HTTP/2 vector pins it: its flags, its priority
         * fields, and its header block's representation, a line per field and without the values -
         * each field's kind, the index its name or field takes, and whether its strings are
         * Huffman coded (RFC 7541 section 6; the note's 3.1, LH1-1)
         */

        inline auto firstHeadersLines( SAA_in const sessionprofile::WireConnection& connection ) -> lines_t
        {
            enum : std::uint8_t
            {
                FLAG_END_STREAM                 = 0x01U,
                FLAG_END_HEADERS                = 0x04U,
                FLAG_PADDED                     = 0x08U,
                FLAG_PRIORITY                   = 0x20U,
            };

            const auto* const frame = sessionprofile::firstFrameOf( connection, sessionprofile::WirePeer::FRAME_HEADERS );

            UTF_REQUIRE( frame );

            const auto flags = frame -> flags.value();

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

            const auto& block = frame -> payload;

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

            /*
             * A line for each field the decoder reads from the same block, so that this reading has
             * stepped over the block as HPACK does
             */

            const auto decoded = fidelityreport::fieldsOf( connection );

            UTF_REQUIRE( ! decoded.empty() );
            UTF_REQUIRE_EQUAL( fields, decoded.front().size() );

            return lines;
        }

        /**
         * @brief Our fingerprints, as the log and a failure show them beside the browser's
         */

        struct Ours
        {
            std::string                                                         ja3;
            std::string                                                         ja3Hash;
            std::string                                                         ja3n;
            std::string                                                         ja3nHash;
            std::string                                                         ja4;
            std::string                                                         http2;
        };

        /**
         * @brief A family's vectors, from the four sessions, in the file's order of sections
         */

        inline auto vectorsOf(
            SAA_in      const bl::httpclient::impersonation::BrowserProfile&    profile,
            SAA_out     Ours&                                                   ours
            )
            -> sections_t
        {
            using bl::httpclient::impersonation::TlsClientHello;

            const auto http2None = runSession( profile, true /* isHttp2 */, false /* isRegistered */ );
            const auto http2Registered = runSession( profile, true /* isHttp2 */, true /* isRegistered */ );
            const auto http11None = runSession( profile, false /* isHttp2 */, false /* isRegistered */ );
            const auto http11Registered = runSession( profile, false /* isHttp2 */, true /* isRegistered */ );

            UTF_REQUIRE_EQUAL( http2None.connections.size(), 1U );
            UTF_REQUIRE_EQUAL( http2Registered.connections.size(), 1U );

            const auto& connection = http2None.connections[ 0U ];
            const auto& registered = http2Registered.connections[ 0U ];

            UTF_REQUIRE( ! connection.clientHello.empty() );
            UTF_REQUIRE( ! registered.clientHello.empty() );

            const auto fingerprint = TlsClientHello::computeFingerprint( connection.clientHello );

            /*
             * A decoder changes nothing below the header layer, so the session with decoders sent
             * the same hello and the same opening (the note's 3.1)
             */

            {
                const auto other = TlsClientHello::computeFingerprint( registered.clientHello );

                UTF_REQUIRE_EQUAL( other.ja3, fingerprint.ja3 );
                UTF_REQUIRE_EQUAL( other.ja4, fingerprint.ja4 );
                UTF_REQUIRE_EQUAL(
                    fidelityreport::joined( openingLines( registered ), "\n" ),
                    fidelityreport::joined( openingLines( connection ), "\n" )
                    );
            }

            ours.ja3 = fingerprint.ja3;
            ours.ja3Hash = fingerprint.ja3Hash;
            ours.ja4 = fingerprint.ja4;

            {
                auto hello = sessionprofile::parseHello( connection );

                std::sort( hello.extensions.begin(), hello.extensions.end() );

                ours.ja3n = TlsClientHello::computeJa3String( hello );
                ours.ja3nHash = TlsClientHello::computeJa3Hash( ours.ja3n );
            }

            ours.http2 = bl::http2::Http2Fingerprint::render(
                bl::http2::Http2Fingerprint::parse( fidelityreport::openingOf( connection ) )
                );

            sections_t sections;

            sections.push_back( section_t( "profile", lines_t( 1U, profile.id ) ) );
            sections.push_back( section_t( "tls.ja3", lines_t( 1U, fingerprint.ja3 ) ) );
            sections.push_back( section_t( "tls.ja3-hash", lines_t( 1U, fingerprint.ja3Hash ) ) );
            sections.push_back( section_t( "tls.ja4", lines_t( 1U, fingerprint.ja4 ) ) );
            sections.push_back( section_t( "http2.fingerprint", lines_t( 1U, ours.http2 ) ) );
            sections.push_back( section_t( "http2.opening", openingLines( connection ) ) );
            sections.push_back( section_t( "http2.first-headers.no-decoders", firstHeadersLines( connection ) ) );
            sections.push_back( section_t( "http2.first-headers.decoders", firstHeadersLines( registered ) ) );

            const auto all = kinds();

            const std::pair< const Seen*, std::string > http2Runs[] =
            {
                std::make_pair( &http2None, std::string( "no-decoders" ) ),
                std::make_pair( &http2Registered, std::string( "decoders" ) ),
            };

            for( const auto& run : http2Runs )
            {
                for( const auto& kind : all )
                {
                    sections.push_back(
                        section_t(
                            "headers.http2." + kind.name + "." + run.second,
                            http2FieldLines( *run.first, "/" + kind.name )
                            )
                        );
                }
            }

            const std::pair< const Seen*, std::string > http11Runs[] =
            {
                std::make_pair( &http11None, std::string( "no-decoders" ) ),
                std::make_pair( &http11Registered, std::string( "decoders" ) ),
            };

            for( const auto& run : http11Runs )
            {
                for( const auto& kind : all )
                {
                    sections.push_back(
                        section_t(
                            "headers.http11." + kind.name + "." + run.second,
                            http11FieldLines( *run.first, "/" + kind.name )
                            )
                        );
                }
            }

            return sections;
        }

        /**
         * @brief A vector file's text: its comment, then for each section a blank line, a line
         * "[name]" and a line per value - the format the browser files share
         */

        inline auto vectorFileText(
            SAA_in      const std::string&                                      family,
            SAA_in      const sections_t&                                       sections
            )
            -> std::string
        {
            std::string text =
                "# The vectors of the built-in " + family + " profile: what the library sends for it, read off the "
                "wire by\n"
                "# utf_baselib_h2profiles5's ProfileVectors_ cases, which hold every run to this file. Written by "
                "their pin mode,\n"
                "# never by hand (scripts/impersonation/refreshing-the-builtin-profiles.md); {port} is the wire "
                "peer's port\n";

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

        inline auto requireLines(
            SAA_in      const sections_t&                                       sections,
            SAA_in      const std::string&                                      name,
            SAA_in      const std::string&                                      file
            )
            -> lines_t
        {
            const auto* const lines = findSection( sections, name );

            if( ! lines )
            {
                UTF_FAIL( file + " has no section [" + name + "]" );
            }

            return *lines;
        }

        inline auto requireOneLine(
            SAA_in      const sections_t&                                       sections,
            SAA_in      const std::string&                                      name,
            SAA_in      const std::string&                                      file
            )
            -> std::string
        {
            const auto lines = requireLines( sections, name, file );

            if( 1U != lines.size() )
            {
                UTF_FAIL( file + ": [" + name + "] holds " + std::to_string( lines.size() ) + " values, not one" );
            }

            return lines.front();
        }

        /**
         * @brief A code point as the browser files write it: 0x, then 'digits' lower case hex digits
         */

        inline auto codeOf(
            SAA_in      const std::string&                                      text,
            SAA_in      const std::size_t                                       digits,
            SAA_in      const std::string&                                      where
            )
            -> std::uint16_t
        {
            bool isWellFormed = text.size() == 2U + digits && 0U == text.find( "0x" );

            unsigned value = 0U;

            for( std::size_t i = 2U; isWellFormed && i < text.size(); ++i )
            {
                const char c = text[ i ];

                if( c >= '0' && c <= '9' )
                {
                    value = ( value << 4 ) | static_cast< unsigned >( c - '0' );
                }
                else if( c >= 'a' && c <= 'f' )
                {
                    value = ( value << 4 ) | static_cast< unsigned >( c - 'a' + 10 );
                }
                else
                {
                    isWellFormed = false;
                }
            }

            if( ! isWellFormed )
            {
                UTF_FAIL( where + ": '" + text + "' is not a code point" );
            }

            return static_cast< std::uint16_t >( value );
        }

        inline auto codesOf(
            SAA_in      const sections_t&                                       sections,
            SAA_in      const std::string&                                      name,
            SAA_in      const std::string&                                      file
            )
            -> std::vector< std::uint16_t >
        {
            std::vector< std::uint16_t > codes;

            for( const auto& line : requireLines( sections, name, file ) )
            {
                codes.push_back( codeOf( line, 4U, file + ": [" + name + "]" ) );
            }

            return codes;
        }

        /**
         * @brief A decimal number of at most 32 bits, as the browser files write SETTINGS and the
         * WINDOW_UPDATE
         */

        inline auto numberOf(
            SAA_in      const std::string&                                      text,
            SAA_in      const std::string&                                      where
            )
            -> std::uint32_t
        {
            bool isWellFormed = ! text.empty() && text.size() <= 10U;

            std::uint64_t value = 0U;

            for( std::size_t i = 0U; isWellFormed && i < text.size(); ++i )
            {
                if( text[ i ] < '0' || text[ i ] > '9' )
                {
                    isWellFormed = false;
                }
                else
                {
                    value = 10U * value + static_cast< std::uint64_t >( text[ i ] - '0' );
                }
            }

            if( ! isWellFormed || value > 0xFFFFFFFFU )
            {
                UTF_FAIL( where + ": '" + text + "' is not a number" );
            }

            return static_cast< std::uint32_t >( value );
        }

        /**
         * @brief The browser's own values: what the recording states, and the fingerprints computed
         * from its fields - each by the function which computes ours
         */

        struct Browser
        {
            std::string                                                         recording;
            bl::cpp::ScalarTypeIniter< bool >                                   isPermuting;
            sections_t                                                          stated;

            /*
             * Empty where the recording permutes its extensions, whose order is then one sample
             */

            std::string                                                         ja3;
            std::string                                                         ja3Hash;

            std::string                                                         ja3n;
            std::string                                                         ja3nHash;
            std::string                                                         ja4;
            std::string                                                         http2;
            std::string                                                         http2Hash;
        };

        inline auto browserOf( SAA_in const std::string& file ) -> Browser
        {
            using bl::httpclient::impersonation::TlsClientHello;

            if( ! bl::fs::exists( utest::TestUtils::resolveDataFilePath( file ) ) )
            {
                UTF_FAIL( "No " + file + " beside the module: builtin_profiles.py generate writes it" );
            }

            const auto sections = sectionsOf( utest::TestUtils::loadDataFile( file, true /* normalizeLineBreaks */ ), file );

            Browser browser;

            browser.recording = requireOneLine( sections, "recording", file );

            {
                const auto permutes = requireOneLine( sections, "permutes-extensions", file );

                UTF_REQUIRE( "true" == permutes || "false" == permutes );

                browser.isPermuting = "true" == permutes;
            }

            for( const auto& section : sections )
            {
                if( 0U == section.first.find( "stated." ) )
                {
                    browser.stated.push_back( section );
                }
            }

            bl::httpclient::impersonation::TlsClientHelloInfo hello;

            hello.legacyVersion = codeOf(
                requireOneLine( sections, "hello.legacy-version", file ),
                4U,
                file + ": [hello.legacy-version]"
                );

            hello.cipherSuites = codesOf( sections, "hello.cipher-suites", file );
            hello.extensions = codesOf( sections, "hello.extensions", file );
            hello.supportedGroups = codesOf( sections, "hello.supported-groups", file );

            for( const auto& line : requireLines( sections, "hello.ec-point-formats", file ) )
            {
                hello.ecPointFormats.push_back(
                    static_cast< std::uint8_t >( codeOf( line, 2U, file + ": [hello.ec-point-formats]" ) )
                    );
            }

            hello.signatureAlgorithms = codesOf( sections, "hello.signature-algorithms", file );
            hello.alpnProtocols = requireLines( sections, "hello.alpn-protocols", file );
            hello.keyShareGroups = codesOf( sections, "hello.key-share-groups", file );

            /*
             * As TlsClientHello::parse( ) sets them: whether a server name was sent, and the highest
             * version supported_versions offers, GREASE aside, or the hello's own where it offers none
             */

            hello.hasServerName =
                hello.extensions.end() != std::find( hello.extensions.begin(), hello.extensions.end(), 0x0000U );

            {
                std::uint16_t highest = 0U;

                for( const auto code : codesOf( sections, "hello.supported-versions", file ) )
                {
                    if( ! TlsClientHello::isGreaseValue( code ) && code > highest )
                    {
                        highest = code;
                    }
                }

                hello.highestSupportedVersion = 0U == highest ? hello.legacyVersion.value() : highest;
            }

            browser.ja4 = TlsClientHello::computeJa4( hello );

            {
                auto sorted = hello;

                std::sort( sorted.extensions.begin(), sorted.extensions.end() );

                browser.ja3n = TlsClientHello::computeJa3String( sorted );
                browser.ja3nHash = TlsClientHello::computeJa3Hash( browser.ja3n );
            }

            if( ! browser.isPermuting.value() )
            {
                browser.ja3 = TlsClientHello::computeJa3String( hello );
                browser.ja3Hash = TlsClientHello::computeJa3Hash( browser.ja3 );
            }

            bl::http2::Http2FingerprintParts parts;

            for( const auto& line : requireLines( sections, "http2.settings", file ) )
            {
                const auto colon = line.find( ':' );

                if( std::string::npos == colon )
                {
                    UTF_FAIL( file + ": [http2.settings]: '" + line + "' is not id:value" );
                }

                const auto id = numberOf( line.substr( 0U, colon ), file + ": [http2.settings]" );

                UTF_REQUIRE( id <= 0xFFFFU );

                bl::http2::Http2Setting setting;

                setting.id = static_cast< std::uint16_t >( id );
                setting.value = numberOf( line.substr( colon + 1U ), file + ": [http2.settings]" );

                parts.settings.push_back( setting );
            }

            parts.connectionWindowUpdateIncrement = numberOf(
                requireOneLine( sections, "http2.window-update", file ),
                file + ": [http2.window-update]"
                );

            for( const auto& name : requireLines( sections, "http2.pseudo-header-order", file ) )
            {
                if( "method" == name )
                {
                    parts.pseudoHeaderOrder.push_back( bl::http2::Http2PseudoHeader::Method );
                }
                else if( "authority" == name )
                {
                    parts.pseudoHeaderOrder.push_back( bl::http2::Http2PseudoHeader::Authority );
                }
                else if( "scheme" == name )
                {
                    parts.pseudoHeaderOrder.push_back( bl::http2::Http2PseudoHeader::Scheme );
                }
                else if( "path" == name )
                {
                    parts.pseudoHeaderOrder.push_back( bl::http2::Http2PseudoHeader::Path );
                }
                else
                {
                    UTF_FAIL( file + ": [http2.pseudo-header-order]: '" + name + "' is not a pseudo-header" );
                }
            }

            browser.http2 = bl::http2::Http2Fingerprint::render( parts );

            /*
             * computeJa3Hash( ) is the MD5 of a string, which is what the stated akamai_hash is of
             * its text
             */

            browser.http2Hash = TlsClientHello::computeJa3Hash( browser.http2 );

            return browser;
        }

        /**
         * @brief The note's P1: where the recording states a fingerprint, the one computed from its
         * fields must be that one, so that a wrong transcription cannot sit beside the vectors
         * unseen. Empty when every stated value holds
         */

        inline auto statedMismatches(
            SAA_in      const Browser&                                          browser,
            SAA_in      const std::string&                                      file
            )
            -> std::string
        {
            std::string text;

            for( const auto& section : browser.stated )
            {
                const auto& name = section.first;
                const auto stated = 1U == section.second.size() ? section.second.front() : std::string();

                std::string computed;

                if( "stated.ja3" == name )
                {
                    computed = browser.ja3;
                }
                else if( "stated.ja3-hash" == name )
                {
                    computed = browser.ja3Hash;
                }
                else if( "stated.ja3n" == name )
                {
                    computed = browser.ja3n;
                }
                else if( "stated.ja3n-hash" == name )
                {
                    computed = browser.ja3nHash;
                }
                else if( "stated.akamai" == name )
                {
                    computed = browser.http2;
                }
                else if( "stated.akamai-hash" == name )
                {
                    computed = browser.http2Hash;
                }
                else
                {
                    text += file + ": [" + name + "] is a stated value this case does not know\n";

                    continue;
                }

                /*
                 * Nothing is computed of a permuted order's JA3, so a stated one stands alone
                 */

                if( ! computed.empty() && computed != stated )
                {
                    text +=
                        file + ": [" + name + "] states " + stated + ", where the value computed from the "
                        "recording's fields is " + computed + " (the L7-H note's P1)\n";
                }
            }

            return text;
        }

        /**
         * @brief Our fingerprints beside the browser's, as the log and a failure show them
         */

        inline auto besideText(
            SAA_in      const std::string&                                      profileId,
            SAA_in      const Ours&                                             ours,
            SAA_in      const Browser&                                          browser,
            SAA_in      const std::string&                                      file
            )
            -> std::string
        {
            const auto statedOf = [ &browser ]( SAA_in const std::string& name ) -> std::string
            {
                const auto* const lines = findSection( browser.stated, name );

                return lines && 1U == lines -> size() ? lines -> front() : std::string();
            };

            const auto row = [ &statedOf ](
                SAA_in  const std::string&                                      name,
                SAA_in  const std::string&                                      oursValue,
                SAA_in  const std::string&                                      computed,
                SAA_in  const std::string&                                      statedName
                )
                -> std::string
            {
                std::string text = "  " + name + "\n";

                text += "    ours:              " + oursValue + "\n";
                text +=
                    "    browser, computed: " +
                    ( computed.empty() ? std::string( "none, since the recording permutes its extensions" ) : computed ) +
                    "\n";

                const auto stated = statedOf( statedName );

                if( ! stated.empty() )
                {
                    text += "    browser, stated:   " + stated + "\n";
                }

                return text;
            };

            std::string text =
                "The fingerprints of " + profileId + ", ours beside the browser's from " + file + " - its recording " +
                browser.recording + ", the browser's computed from its fields, and stated where it states them:\n";

            text += row( "ja4", ours.ja4, browser.ja4, std::string() );
            text += row( "ja3n", ours.ja3n, browser.ja3n, "stated.ja3n" );
            text += row( "ja3n hash", ours.ja3nHash, browser.ja3nHash, "stated.ja3n-hash" );
            text += row( "ja3", ours.ja3, browser.ja3, "stated.ja3" );
            text += row( "ja3 hash", ours.ja3Hash, browser.ja3Hash, "stated.ja3-hash" );
            text += row( "http2", ours.http2, browser.http2, "stated.akamai" );

            return text;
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
         * @brief The case for one built-in profile, by its family's name, with its two data files
         * named whole by the caller, as tier 1's C7 knows a data file only by its quoted name
         */

        inline void requireVectors(
            SAA_in      const std::string&                                      family,
            SAA_in      const std::string&                                      vectorFile,
            SAA_in      const std::string&                                      browserFile
            )
        {
            const auto profile = bl::httpclient::impersonation::BrowserProfiles::get( family );

            Ours ours;

            const auto sections = vectorsOf( profile, ours );
            const auto text = vectorFileText( family, sections );

            const auto browser = browserOf( browserFile );
            const auto beside = besideText( profile.id, ours, browser, browserFile );

            BL_LOG_MULTILINE( bl::Logging::debug(), BL_MSG() << beside );

            const auto mismatches = statedMismatches( browser, browserFile );

            /*
             * THE PIN MODE: given --output-path, the file goes there and the case fails, so that a
             * run given the option for another module's sake can never pass it unseen (LH1-7)
             */

            const auto& outputPath = test::UtfArgsParser::outputPath();

            if( ! outputPath.empty() )
            {
                const auto path = bl::fs::path( outputPath ) / vectorFile;

                bl::encoding::writeTextFile( path, text, bl::encoding::TextFileEncoding::Utf8_NoPreamble );

                UTF_FAIL(
                    "Wrote " + path.string() + ", the vectors of " + profile.id + ". A run given --output-path "
                    "always fails: build the module, which copies data/ beside it, and run it again without "
                    "--output-path to compare\n" + mismatches + beside
                    );
            }

            std::string failures = mismatches;

            if( ! bl::fs::exists( utest::TestUtils::resolveDataFilePath( vectorFile ) ) )
            {
                failures += "No committed " + vectorFile + " beside the module: pin the vectors with --output-path\n";
            }
            else
            {
                const auto committed = utest::TestUtils::loadDataFile( vectorFile, true /* normalizeLineBreaks */ );

                if( committed != text )
                {
                    failures += differencesOf( sections, sectionsOf( committed, vectorFile ), vectorFile );
                }
            }

            if( ! failures.empty() )
            {
                UTF_FAIL( failures + beside );
            }
        }

    } // profilevectors

} // utest

UTF_AUTO_TEST_CASE( ProfileVectors_ChromeTests )
{
    utest::profilevectors::requireVectors( "chrome", "vectors-chrome.txt", "browser-chrome.txt" );
}

UTF_AUTO_TEST_CASE( ProfileVectors_EdgeTests )
{
    utest::profilevectors::requireVectors( "edge", "vectors-edge.txt", "browser-edge.txt" );
}

UTF_AUTO_TEST_CASE( ProfileVectors_FirefoxTests )
{
    utest::profilevectors::requireVectors( "firefox", "vectors-firefox.txt", "browser-firefox.txt" );
}

UTF_AUTO_TEST_CASE( ProfileVectors_SafariTests )
{
    utest::profilevectors::requireVectors( "safari", "vectors-safari.txt", "browser-safari.txt" );
}

#endif /* __UTEST_TESTPROFILEVECTORS_H_ */
