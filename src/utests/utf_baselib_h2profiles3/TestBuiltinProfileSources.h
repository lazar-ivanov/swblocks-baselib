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

#ifndef __UTEST_TESTBUILTINPROFILESOURCES_H_
#define __UTEST_TESTBUILTINPROFILESOURCES_H_

#include <baselib/httpclient/impersonation/BrowserProfiles.h>

#include <baselib/core/StringUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <utests/baselib/TestUtils.h>
#include <utests/baselib/TlsRegistryNames.h>
#include <utests/baselib/Utf.h>

#include <openssl/evp.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

/*
 * L7-E - the built-in browser profiles held to their stored sources
 * (notes/plans/issues/l7-e-builtin-profiles-design.md 3.2 and 3.8)
 *
 * THE MATCH CHECK applies the note's 3.2 table to each family's stored sources: every value a
 * source supplies is the loaded profile's, and every value it does not is named among the
 * profile's deviations, by its prefix and its subject. It reads the recordings and the target
 * table's excerpt with readers of its own, below, and its code-point-to-name tables are its own,
 * written from IANA's TLS registries for the code points the three recordings use - so it is a
 * derivation independent of scripts/impersonation/builtin_profiles.py's, which generated the
 * profiles from the same files. It does not read Edge's two recordings: they are the evidence for
 * the note's 3.3 rule, which that script checks the pair against, and the check here asserts what
 * the rule gives
 *
 * A READER WHICH IS WRONG MAKES THE CHECK WORTHLESS, so the reader has a case of its own, which
 * shows what it reads and what it refuses
 */

namespace utest
{
    namespace builtinprofiles
    {
        using bl::InvalidDataFormatException;

        /*
         * The three cited recordings, and every file the module stores
         */

        const std::string g_chrome = "chrome_150.0.7871.127_macOS.yaml";
        const std::string g_firefox = "firefox_144.0.0_linux.yaml";
        const std::string g_safari = "safari_26.0.1_macOS.yaml";

        inline auto storedFiles() -> std::vector< std::string >
        {
            std::vector< std::string > files;

            files.push_back( g_chrome );
            files.push_back( g_firefox );
            files.push_back( g_safari );
            files.push_back( "edge_120.0.2210.61_linux.yaml" );
            files.push_back( "chrome_120.0.6099.71_linux.yaml" );
            files.push_back( "LICENSE" );
            files.push_back( "LICENSE.original" );
            files.push_back( "curl.patch.excerpt" );

            return files;
        }

        inline void refuse(
            SAA_in      const std::size_t                   line,
            SAA_in      const std::string&                  what
            )
        {
            BL_THROW(
                InvalidDataFormatException(),
                BL_MSG()
                    << "Line "
                    << line
                    << " of a recording: "
                    << what
                );
        }

        inline auto joined(
            SAA_in      const std::vector< std::string >&   items,
            SAA_in_opt  const std::string&                  separator = ","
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

        inline auto lowered( SAA_in std::string text ) -> std::string
        {
            for( auto& c : text )
            {
                c = static_cast< char >( std::tolower( static_cast< unsigned char >( c ) ) );
            }

            return text;
        }

        inline auto linesOf( SAA_in const std::string& text ) -> std::vector< std::string >
        {
            std::vector< std::string > lines;
            std::size_t begin = 0U;

            while( begin < text.size() )
            {
                auto end = text.find( '\n', begin );

                if( end == std::string::npos )
                {
                    end = text.size();
                }

                lines.push_back( text.substr( begin, end - begin ) );

                begin = end + 1U;
            }

            return lines;
        }

        /**
         * @brief The YAML subset the three recordings use (the note's 9's Q4), one value per path
         *
         * A path is the keys and the sequence indices from the root, as in
         * signature.tls_client_hello.extensions[3].type. What is read: block mappings; block
         * sequences, at their key's indent or under it; plain scalars; single-quoted and
         * double-quoted scalars, a quoted one followed by spaces; the empty flow sequence, []; and
         * !!binary blocks, as their text. Anything else - a tab, a flow collection, an anchor, an
         * alias, a tag but !!binary, a literal or folded block, a scalar over more than one line, an
         * escape in a double-quoted scalar, a key twice - is refused, so that a refreshed recording
         * this reader cannot read fails here rather than being misread
         */

        class FlatYaml FINAL
        {
        public:

            explicit FlatYaml( SAA_in const std::string& text )
                :
                m_next( 0U )
            {
                const auto lines = linesOf( text );

                for( std::size_t i = 0U; i < lines.size(); ++i )
                {
                    const auto& line = lines[ i ];

                    if( line.find( '\t' ) != std::string::npos || line.find( '\r' ) != std::string::npos )
                    {
                        refuse( i + 1U, "a tab or a carriage return" );
                    }

                    const auto indent = line.find_first_not_of( ' ' );

                    if( indent == std::string::npos || line[ indent ] == '#' )
                    {
                        continue;
                    }

                    Line entry;

                    entry.number = i + 1U;
                    entry.indent = indent;
                    entry.text = line.substr( indent );

                    m_lines.push_back( entry );
                }

                if( m_lines.empty() || m_lines[ 0U ].indent != 0U )
                {
                    refuse( m_lines.empty() ? 0U : m_lines[ 0U ].number, "no document at the margin" );
                }

                block( 0U, std::string() );

                if( m_next != m_lines.size() )
                {
                    refuse( m_lines[ m_next ].number, "a line this reader cannot place" );
                }
            }

            auto has( SAA_in const std::string& path ) const -> bool
            {
                return m_keys.count( path ) != 0U || m_values.count( path ) != 0U || m_sizes.count( path ) != 0U;
            }

            auto value( SAA_in const std::string& path ) const -> const std::string&
            {
                const auto pos = m_values.find( path );

                BL_CHK_T(
                    true,
                    pos == m_values.end(),
                    InvalidDataFormatException(),
                    BL_MSG()
                        << "A recording has no value at "
                        << path
                    );

                return pos -> second;
            }

            auto size( SAA_in const std::string& path ) const -> std::size_t
            {
                const auto pos = m_sizes.find( path );

                BL_CHK_T(
                    true,
                    pos == m_sizes.end(),
                    InvalidDataFormatException(),
                    BL_MSG()
                        << "A recording has no sequence at "
                        << path
                    );

                return pos -> second;
            }

            auto values( SAA_in const std::string& path ) const -> std::vector< std::string >
            {
                std::vector< std::string > result;

                for( std::size_t i = 0U; i < size( path ); ++i )
                {
                    result.push_back( value( item( path, i ) ) );
                }

                return result;
            }

            /**
             * @brief The keys directly under a mapping, so that a case can say all that it holds
             */

            auto keysUnder( SAA_in const std::string& path ) const -> std::vector< std::string >
            {
                std::set< std::string > keys;
                const auto prefix = path + ".";

                for( const auto& key : m_keys )
                {
                    if( key.compare( 0U, prefix.size(), prefix ) == 0 )
                    {
                        const auto rest = key.substr( prefix.size() );

                        keys.insert( rest.substr( 0U, rest.find_first_of( ".[" ) ) );
                    }
                }

                return std::vector< std::string >( keys.begin(), keys.end() );
            }

            static auto item(
                SAA_in      const std::string&                  path,
                SAA_in      const std::size_t                   index
                )
                -> std::string
            {
                return path + "[" + std::to_string( index ) + "]";
            }

        private:

            struct Line
            {
                std::size_t                                                     number;
                std::size_t                                                     indent;
                std::string                                                     text;
            };

            static auto isItem( SAA_in const std::string& text ) -> bool
            {
                return text == "-" || text.compare( 0U, 2U, "- " ) == 0;
            }

            /*
             * A key's length: letters, digits and '_', then ':' and the end or a space; 0 if the text
             * does not start with one
             */

            static auto keyLength( SAA_in const std::string& text ) -> std::size_t
            {
                std::size_t i = 0U;

                while( i < text.size() && ( std::isalnum( static_cast< unsigned char >( text[ i ] ) ) || text[ i ] == '_' ) )
                {
                    ++i;
                }

                if( i == 0U || i == text.size() || text[ i ] != ':' || ( i + 1U < text.size() && text[ i + 1U ] != ' ' ) )
                {
                    return 0U;
                }

                return i;
            }

            void block(
                SAA_in      const std::size_t                   indent,
                SAA_in      const std::string&                  prefix
                )
            {
                if( isItem( m_lines[ m_next ].text ) )
                {
                    sequence( indent, prefix );
                }
                else
                {
                    mapping( indent, prefix );
                }
            }

            void mapping(
                SAA_in      const std::size_t                   indent,
                SAA_in      const std::string&                  prefix
                )
            {
                while(
                    m_next < m_lines.size() &&
                    m_lines[ m_next ].indent == indent &&
                    ! isItem( m_lines[ m_next ].text )
                    )
                {
                    const auto line = m_lines[ m_next++ ];
                    const auto length = keyLength( line.text );

                    if( length == 0U )
                    {
                        refuse( line.number, "not a key" );
                    }

                    const auto path = ( prefix.empty() ? std::string() : prefix + "." ) + line.text.substr( 0U, length );

                    if( has( path ) )
                    {
                        refuse( line.number, "a key repeated" );
                    }

                    m_keys.insert( path );

                    if( length + 1U < line.text.size() )
                    {
                        scalar( path, line.text.substr( length + 2U ), line );

                        continue;
                    }

                    /*
                     * The value is a block: deeper, or a sequence at the key's own indent
                     */

                    if(
                        m_next == m_lines.size() ||
                        m_lines[ m_next ].indent < indent ||
                        ( m_lines[ m_next ].indent == indent && ! isItem( m_lines[ m_next ].text ) )
                        )
                    {
                        refuse( line.number, "a key with no value" );
                    }

                    block( m_lines[ m_next ].indent, path );
                }

                if( m_next < m_lines.size() && m_lines[ m_next ].indent > indent )
                {
                    refuse( m_lines[ m_next ].number, "an indent no mapping has" );
                }
            }

            void sequence(
                SAA_in      const std::size_t                   indent,
                SAA_in      const std::string&                  prefix
                )
            {
                std::size_t index = 0U;

                while(
                    m_next < m_lines.size() &&
                    m_lines[ m_next ].indent == indent &&
                    isItem( m_lines[ m_next ].text )
                    )
                {
                    auto& line = m_lines[ m_next ];
                    const auto path = item( prefix, index++ );
                    const auto offset = line.text.find_first_not_of( ' ', 1U );

                    if( offset == std::string::npos )
                    {
                        refuse( line.number, "an empty item" );
                    }

                    if( keyLength( line.text.substr( offset ) ) != 0U )
                    {
                        /*
                         * An item which is a mapping: its first key is on the item's line, which
                         * is read again as that key's line, at the key's indent
                         */

                        line.text = line.text.substr( offset );
                        line.indent += offset;

                        mapping( line.indent, path );
                    }
                    else
                    {
                        const auto copy = line;

                        ++m_next;

                        scalar( path, copy.text.substr( offset ), copy );
                    }
                }

                m_sizes[ prefix ] = index;
            }

            void scalar(
                SAA_in      const std::string&                  path,
                SAA_in      const std::string&                  text,
                SAA_in      const Line&                         line
                )
            {
                std::string result;

                if( text == "[]" )
                {
                    m_sizes[ path ] = 0U;

                    return;
                }

                if( text == "!!binary |" )
                {
                    /*
                     * The block's lines are those indented under its key's, kept as text
                     */

                    while( m_next < m_lines.size() && m_lines[ m_next ].indent > line.indent )
                    {
                        result += m_lines[ m_next++ ].text;
                    }

                    if( result.empty() )
                    {
                        refuse( line.number, "an empty !!binary block" );
                    }
                }
                else if( ! text.empty() && ( text[ 0U ] == '\'' || text[ 0U ] == '"' ) )
                {
                    const auto quote = text[ 0U ];
                    std::size_t i = 1U;

                    for( ;; )
                    {
                        if( i == text.size() )
                        {
                            refuse( line.number, "a quoted scalar which does not end on its line" );
                        }

                        if( text[ i ] == quote )
                        {
                            if( quote == '\'' && i + 1U < text.size() && text[ i + 1U ] == '\'' )
                            {
                                result += '\'';
                                i += 2U;

                                continue;
                            }

                            break;
                        }

                        if( quote == '"' && text[ i ] == '\\' )
                        {
                            refuse( line.number, "an escape" );
                        }

                        result += text[ i ];
                        ++i;
                    }

                    if( text.find_first_not_of( ' ', i + 1U ) != std::string::npos )
                    {
                        refuse( line.number, "text after a quoted scalar" );
                    }
                }
                else
                {
                    const auto end = text.find_last_not_of( ' ' );

                    if(
                        end == std::string::npos ||
                        std::string( "[]{}&*!|>%@`#," ).find( text[ 0U ] ) != std::string::npos ||
                        text.find( " #" ) != std::string::npos ||
                        text.find( ": " ) != std::string::npos ||
                        text[ end ] == ':'
                        )
                    {
                        refuse( line.number, "a plain scalar this reader does not read" );
                    }

                    result = text.substr( 0U, end + 1U );
                }

                m_values[ path ] = result;
            }

            std::vector< Line >                                                 m_lines;
            std::size_t                                                         m_next;
            std::set< std::string >                                             m_keys;
            std::map< std::string, std::string >                                m_values;
            std::map< std::string, std::size_t >                                m_sizes;
        };

        /**
         * @brief What PROVENANCE says: the fork's repository, release and commit, the original
         * project's commit, the files with their sha256s - the original project's licence among them -
         * and each part of the excerpt, by its lines in the patch and in the excerpt
         */

        struct Provenance
        {
            std::string                                                         repository;
            std::string                                                         release;
            std::string                                                         commit;
            std::string                                                         originalCommit;
            std::map< std::string, std::string >                                files;
            std::map< std::string, std::pair< std::string, std::string > >      parts;
        };

        inline auto readProvenance() -> Provenance
        {
            Provenance result;

            for( const auto& line : linesOf( utest::TestUtils::loadDataFile( "PROVENANCE", true /* normalizeLineBreaks */ ) ) )
            {
                if( line.empty() || line[ 0U ] == '#' )
                {
                    continue;
                }

                const auto colon = line.find( ": " );

                UTF_REQUIRE( colon != std::string::npos );

                const auto key = line.substr( 0U, colon );

                std::vector< std::string > fields;

                for( const auto& field : bl::str::splitString( line.substr( colon + 2U ), " " ) )
                {
                    if( ! field.empty() )
                    {
                        fields.push_back( field );
                    }
                }

                if( key == "repository" || key == "release" || key == "commit" || key == "original-commit" )
                {
                    UTF_REQUIRE_EQUAL( fields.size(), 1U );

                    if( key == "repository" )
                    {
                        result.repository = fields[ 0U ];
                    }
                    else if( key == "release" )
                    {
                        result.release = fields[ 0U ];
                    }
                    else
                    {
                        ( key == "commit" ? result.commit : result.originalCommit ) = fields[ 0U ];
                    }
                }
                else if( key == "file" || key == "original-file" || key == "part" )
                {
                    UTF_REQUIRE_EQUAL( fields.size(), 3U );

                    if( key != "part" )
                    {
                        result.files[ fields[ 0U ] ] = fields[ 2U ];
                    }
                    else
                    {
                        result.parts[ fields[ 0U ] ] = std::make_pair( fields[ 1U ], fields[ 2U ] );
                    }
                }
            }

            UTF_REQUIRE( ! result.release.empty() );
            UTF_REQUIRE_EQUAL( result.commit.size(), 40U );
            UTF_REQUIRE_EQUAL( result.originalCommit.size(), 40U );

            return result;
        }

        /**
         * @brief owner/name, from the fork's GitHub URL: what each profile's citation names it by
         */

        inline auto repositoryName( SAA_in const Provenance& provenance ) -> std::string
        {
            const std::string host = "https://github.com/";

            UTF_REQUIRE_EQUAL( provenance.repository.substr( 0U, host.size() ), host );

            return provenance.repository.substr( host.size() );
        }

        /**
         * @brief The fields of one target table entry which the check reads
         *
         * Each is on a line of its own, ".name = value," - but http_headers, a string a line. A field
         * whose value starts on the next line, as the cipher and algorithm lists do, is not read: the
         * recording supplies what it says
         */

        struct TableEntry
        {
            std::map< std::string, std::string >                                fields;
            std::vector< std::string >                                          headers;
        };

        inline auto readEntry(
            SAA_in      const std::string&                  target,
            SAA_in      const Provenance&                   provenance
            )
            -> TableEntry
        {
            const auto lines = linesOf( utest::TestUtils::loadDataFile( "curl.patch.excerpt", true /* normalizeLineBreaks */ ) );

            const auto pos = provenance.parts.find( target );

            UTF_REQUIRE( pos != provenance.parts.end() );

            const auto& span = pos -> second.second;
            const auto dash = span.find( '-' );
            const auto first = std::stoul( span.substr( 0U, dash ) );
            const auto last = std::stoul( span.substr( dash + 1U ) );

            UTF_REQUIRE( first >= 1U && first <= last && last <= lines.size() );

            TableEntry entry;
            bool isInHeaders = false;

            for( auto i = first - 1U; i < last; ++i )
            {
                UTF_REQUIRE( ! lines[ i ].empty() && lines[ i ][ 0U ] == '+' );

                const auto start = lines[ i ].find_first_not_of( ' ', 1U );

                if( start == std::string::npos )
                {
                    continue;
                }

                const auto text = lines[ i ].substr( start );

                if( isInHeaders )
                {
                    if( text == "}," )
                    {
                        isInHeaders = false;

                        continue;
                    }

                    const auto quoted = text[ text.size() - 1U ] == ',' ? text.substr( 0U, text.size() - 1U ) : text;

                    UTF_REQUIRE( quoted.size() >= 2U && quoted[ 0U ] == '"' && quoted[ quoted.size() - 1U ] == '"' );

                    std::string header;

                    for( std::size_t j = 1U; j + 1U < quoted.size(); ++j )
                    {
                        if( quoted[ j ] == '\\' )
                        {
                            ++j;

                            UTF_REQUIRE( j + 1U < quoted.size() && ( quoted[ j ] == '"' || quoted[ j ] == '\\' ) );
                        }

                        header += quoted[ j ];
                    }

                    entry.headers.push_back( header );

                    continue;
                }

                if( text[ 0U ] != '.' )
                {
                    /*
                     * The entry's braces, and the lines of a list this check does not read
                     */

                    continue;
                }

                const auto equals = text.find( " =" );

                UTF_REQUIRE( equals != std::string::npos );

                const auto name = text.substr( 1U, equals - 1U );

                auto value = equals + 3U <= text.size() ? text.substr( equals + 3U ) : std::string();

                if( ! value.empty() && value[ value.size() - 1U ] == ',' )
                {
                    value.resize( value.size() - 1U );
                }

                if( name == "http_headers" )
                {
                    UTF_REQUIRE_EQUAL( value, "{" );

                    isInHeaders = true;

                    continue;
                }

                entry.fields[ name ] = value;
            }

            UTF_REQUIRE( ! isInHeaders );
            UTF_REQUIRE_EQUAL( entry.fields[ "target" ], "\"" + target + "\"" );

            return entry;
        }

        /*
         * IANA's names for the code points, from the shared tree - the check's own, as no library
         * header has one
         */

        using utest::tlsregistry::cipherSuiteName;
        using utest::tlsregistry::groupName;
        using utest::tlsregistry::signatureAlgorithmName;

        /*
         * The suites the linked OpenSSL compiles out, so that a profile cannot name them (the spike
         * record, section 3)
         */

        inline auto isCompiledOut( SAA_in const unsigned long code ) -> bool
        {
            return code == 0xc008U || code == 0xc012U || code == 0x000aU;
        }

        /*
         * The extensions a recording may name, in curl-impersonate's spelling: those this library's
         * hello can carry, and those it cannot, each with the subject its deviation must name
         */

        inline auto isSendableExtension( SAA_in const std::string& type ) -> bool
        {
            static const char* const sendable[] =
            {
                "server_name", "status_request", "supported_groups", "ec_point_formats",
                "signature_algorithms", "application_layer_protocol_negotiation",
                "signed_certificate_timestamp", "padding", "encrypt_then_mac", "extended_master_secret",
                "session_ticket", "supported_versions", "psk_key_exchange_modes", "keyshare",
                "renegotiation_info",
            };

            for( const auto name : sendable )
            {
                if( type == name )
                {
                    return true;
                }
            }

            return false;
        }

        inline auto unsentExtensionSubject( SAA_in const std::string& type ) -> std::string
        {
            if( type == "compress_certificate" )        return "compress_certificate (27)";
            if( type == "record_size_limit" )           return "record_size_limit (28)";
            if( type == "delegated_credentials" )       return "delegated_credentials (34)";
            if( type == "application_settings" )        return "(ALPS, 17513)";
            if( type == "application_settings_new" )    return "(ALPS, 17613)";
            if( type == "encrypted_client_hello" )      return "encrypted_client_hello (65037)";

            return std::string();
        }

        inline auto pseudoHeaderName( SAA_in const bl::http2::Http2PseudoHeader header ) -> std::string
        {
            switch( header )
            {
                case bl::http2::Http2PseudoHeader::Method:      return "method";
                case bl::http2::Http2PseudoHeader::Authority:   return "authority";
                case bl::http2::Http2PseudoHeader::Scheme:      return "scheme";
                case bl::http2::Http2PseudoHeader::Path:        return "path";
            }

            return std::string();
        }

        inline auto number( SAA_in const std::string& text ) -> unsigned long
        {
            UTF_REQUIRE( ! text.empty() && text.find_first_not_of( "0123456789" ) == std::string::npos );

            return std::stoul( text );
        }

        /**
         * @brief One family's sources, as the note's 1 cites them
         */

        struct Family
        {
            const char*                                                         family;
            const std::string*                                                  recording;
            const char*                                                         target;
            bool                                                                isFullVersionInId;
            bool                                                                isBrandDerived;
            const char*                                                         ladder;
        };

        /**
         * @brief The names of a kind's list in its order, a mark with what it is for behind a colon
         */

        inline auto namesOf( SAA_in const bl::httpclient::HeaderProfileForKind& kind ) -> std::string
        {
            using bl::httpclient::ProfileHeaderPlace;

            std::string names;

            for( const auto& header : kind.defaultHeaders )
            {
                names += names.empty() ? "" : " ";
                names += header.name;

                names +=
                    ProfileHeaderPlace::Field == header.place ? ":field" :
                    ProfileHeaderPlace::Body == header.place ? ":body" :
                    ProfileHeaderPlace::EmptyBody == header.place ? ":empty-body" : "";
            }

            return names;
        }

        inline auto valueOf(
            SAA_in          const bl::httpclient::HeaderProfileForKind&         kind,
            SAA_in          const std::string&                                  name
            )
            -> std::string
        {
            for( const auto& header : kind.defaultHeaders )
            {
                if( header.name == name )
                {
                    return header.value;
                }
            }

            UTF_REQUIRE_EQUAL( name, "a name the kind carries" );

            return std::string();
        }

        /**
         * @brief Safari's three kinds, of which only the page load has a source: the other two follow it, with
         * the values of the Fetch standard
         *
         * @param recorded the recording's fields
         * @param requireNamed says that a deviation has to name something
         */

        template
        <
            typename REQUIRENAMED
        >
        inline void requireKindsAreDerived(
            SAA_in          const bl::httpclient::impersonation::BrowserProfile& profile,
            SAA_in          const std::map< std::string, std::string >&         recorded,
            SAA_in          const REQUIRENAMED&                                 requireNamed
            )
        {
            using bl::httpclient::HttpRequestKind;

            /*
             * What no source supplies, each named
             */

            requireNamed( "headers: ", "fetch and subresource follow the navigation's names and order" );
            requireNamed( "headers: ", "fetch's accept is the Fetch Standard's */*" );
            requireNamed( "headers: ", "the subresource kind is an image, with the Fetch Standard's image accept" );
            requireNamed( "headers: ", "sec-fetch-site's literal for fetch and subresource is same-origin" );
            requireNamed( "headers: ", "caller headers are appended in every kind" );
            requireNamed( "headers: ", "Cookie field goes last" );

            /*
             * And the profile holds the values those deviations name
             */

            const auto& kinds = profile.headers.byRequestKind;

            UTF_REQUIRE_EQUAL( valueOf( kinds.at( HttpRequestKind::Fetch ), "accept" ), "*/*" );
            UTF_REQUIRE_EQUAL(
                valueOf( kinds.at( HttpRequestKind::Subresource ), "accept" ),
                "image/png,image/svg+xml,image/*;q=0.8,*/*;q=0.5"
                );

            for( const auto& kind : kinds )
            {
                UTF_REQUIRE(
                    bl::httpclient::CallerHeaderPlacement::Appended == kind.second.callerHeaderPlacement.value()
                    );

                UTF_REQUIRE_EQUAL( 0U, static_cast< unsigned >( kind.second.http2HeadersWeight.value() ) );
                UTF_REQUIRE( ! kind.second.isEmptyBodySentAsData.value() );

                if( HttpRequestKind::Navigation != kind.first )
                {
                    UTF_REQUIRE_EQUAL( valueOf( kind.second, "sec-fetch-site" ), "same-origin" );

                    if( recorded.count( "priority" ) != 0U )
                    {
                        UTF_REQUIRE_EQUAL( valueOf( kind.second, "priority" ), recorded.at( "priority" ) );
                    }
                }
            }

            if( recorded.count( "priority" ) != 0U )
            {
                requireNamed( "headers: ", "priority is the navigation's " + recorded.at( "priority" ) );
                requireNamed( "headers: ", "priority goes out over HTTP/1.1" );
            }

            if( recorded.count( "te" ) != 0U )
            {
                requireNamed( "headers: ", "te: " + recorded.at( "te" ) );
            }
        }

        /**
         * @brief The three kinds of Chrome, Edge and Firefox against what their sources say, which is written out
         * here - Appendix B of notes/plans/http2-full-review-implementation-plan.md, and the section "What the
         * browsers send" of its CS-35
         */

        template
        <
            typename REQUIRENAMED
        >
        inline void requireKindsAreTheBrowsers(
            SAA_in          const bl::httpclient::impersonation::BrowserProfile& profile,
            SAA_in          const REQUIRENAMED&                                 requireNamed
            )
        {
            using bl::httpclient::CallerHeaderPlacement;
            using bl::httpclient::HttpRequestKind;

            const bool isFirefox = "firefox" == profile.family;

            const auto& navigation = profile.headers.byRequestKind.at( HttpRequestKind::Navigation );
            const auto& fetch = profile.headers.byRequestKind.at( HttpRequestKind::Fetch );
            const auto& image = profile.headers.byRequestKind.at( HttpRequestKind::Subresource );

            UTF_REQUIRE_EQUAL(
                namesOf( navigation ),
                isFirefox ?
                    "host user-agent accept accept-language accept-encoding referer:field content-length:body "
                    "origin:field connection cookie:field upgrade-insecure-requests sec-fetch-dest sec-fetch-mode "
                    "sec-fetch-site sec-fetch-user priority content-length:empty-body te" :
                    "host connection content-length:body content-length:empty-body sec-ch-ua sec-ch-ua-mobile "
                    "sec-ch-ua-platform upgrade-insecure-requests user-agent accept sec-fetch-site sec-fetch-mode "
                    "sec-fetch-user sec-fetch-dest referer:field accept-encoding accept-language cookie:field priority"
                );

            UTF_REQUIRE_EQUAL(
                namesOf( fetch ),
                isFirefox ?
                    "host user-agent accept accept-language accept-encoding referer:field content-length:body "
                    "origin:field connection cookie:field sec-fetch-dest sec-fetch-mode sec-fetch-site priority "
                    "content-length:empty-body te" :
                    "host connection content-length:body content-length:empty-body sec-ch-ua-platform user-agent "
                    "sec-ch-ua sec-ch-ua-mobile accept origin:field sec-fetch-site sec-fetch-mode sec-fetch-dest "
                    "referer:field accept-encoding accept-language cookie:field priority"
                );

            UTF_REQUIRE_EQUAL( namesOf( image ), namesOf( fetch ) );

            UTF_REQUIRE_EQUAL( valueOf( fetch, "accept" ), "*/*" );
            UTF_REQUIRE_EQUAL( valueOf( fetch, "sec-fetch-site" ), "same-origin" );
            UTF_REQUIRE_EQUAL( valueOf( fetch, "sec-fetch-mode" ), "cors" );
            UTF_REQUIRE_EQUAL( valueOf( fetch, "sec-fetch-dest" ), "empty" );
            UTF_REQUIRE_EQUAL( valueOf( fetch, "priority" ), isFirefox ? "u=4" : "u=1, i" );

            UTF_REQUIRE_EQUAL(
                valueOf( image, "accept" ),
                isFirefox ?
                    "image/avif,image/webp,image/png,image/svg+xml,image/*;q=0.8,*/*;q=0.5" :
                    "image/avif,image/webp,image/apng,image/svg+xml,image/*,*/*;q=0.8"
                );
            UTF_REQUIRE_EQUAL( valueOf( image, "sec-fetch-site" ), "same-origin" );
            UTF_REQUIRE_EQUAL( valueOf( image, "sec-fetch-mode" ), "no-cors" );
            UTF_REQUIRE_EQUAL( valueOf( image, "sec-fetch-dest" ), "image" );
            UTF_REQUIRE_EQUAL( valueOf( image, "priority" ), isFirefox ? "u=5, i" : "i" );

            /*
             * The weight as the octet on the wire; a page load's is the HTTP/2 layer's
             */

            UTF_REQUIRE_EQUAL( 0U, static_cast< unsigned >( navigation.http2HeadersWeight.value() ) );
            UTF_REQUIRE_EQUAL( isFirefox ? 21U : 219U, static_cast< unsigned >( fetch.http2HeadersWeight.value() ) );
            UTF_REQUIRE_EQUAL( isFirefox ? 11U : 146U, static_cast< unsigned >( image.http2HeadersWeight.value() ) );

            for( const auto& kind : profile.headers.byRequestKind )
            {
                const bool isNavigation = HttpRequestKind::Navigation == kind.first;

                UTF_REQUIRE(
                    kind.second.callerHeaderPlacement.value() == (
                        isFirefox ? CallerHeaderPlacement::BeforeAnchor :
                        isNavigation ? CallerHeaderPlacement::Appended : CallerHeaderPlacement::ChromiumMap
                        )
                    );

                UTF_REQUIRE_EQUAL( kind.second.callerHeaderAnchor, isFirefox ? "content-length" : "" );
                UTF_REQUIRE_EQUAL( kind.second.isEmptyBodySentAsData.value(), isFirefox );

                UTF_REQUIRE_EQUAL(
                    joined( kind.second.headerMap, " " ),
                    isFirefox || isNavigation ? "" : "sec-ch-ua sec-ch-ua-mobile sec-ch-ua-platform user-agent"
                    );
            }

            requireNamed( "headers: ", "not from a recording" );
            requireNamed( "headers: ", "a request's own priority" );
            requireNamed( "headers: ", "the subresource kind is an image" );
            requireNamed( "headers: ", "sec-fetch-site's literal for fetch and subresource is same-origin" );

            if( isFirefox )
            {
                requireNamed( "http2: ", "opens stream 3 first" );
                requireNamed( "http2: ", ":path by 4" );
                requireNamed( "http2: ", "more than half the HPACK table" );
                requireNamed( "headers: ", "a field which a request repeats" );
            }
            else
            {
                requireNamed( "http2: ", "the parent of a new one" );
                requireNamed( "headers: ", "a navigation's own origin and content-type" );
                requireNamed( "headers: ", "sec-fetch-storage-access" );
                requireNamed( "headers: ", "priority goes out over HTTP/1.1" );
            }
        }

        /**
         * @brief The match check for one family: the note's 3.2 table, row by row
         */

        inline void requireMatchesItsSources( SAA_in const Family& family )
        {
            using namespace bl;
            using bl::httpclient::HttpRequestKind;
            using bl::httpclient::ProfileHeader;
            using bl::httpclient::ProfileHeaderPlace;

            const auto provenance = readProvenance();
            const FlatYaml recording( utest::TestUtils::loadDataFile( *family.recording, true /* normalizeLineBreaks */ ) );
            const auto entry = readEntry( family.target, provenance );
            const auto profile = httpclient::impersonation::BrowserProfiles::get( family.family );
            const auto& deviations = profile.deviations;

            /*
             * What the deviations fail to name is gathered, so that a failure names all of it
             */

            std::string unnamed;

            const auto requireNamed = [ & ]( SAA_in const std::string& prefix, SAA_in const std::string& subject ) -> void
            {
                for( const auto& deviation : deviations )
                {
                    if(
                        deviation.compare( 0U, prefix.size(), prefix ) == 0 &&
                        deviation.find( subject, prefix.size() ) != std::string::npos
                        )
                    {
                        return;
                    }
                }

                unnamed += prefix + "... " + subject + "\n";
            };

            /*
             * The identity and the citation
             */

            const auto& version = recording.value( "browser.version" );
            const auto major = version.substr( 0U, version.find( '.' ) );

            UTF_REQUIRE_EQUAL( recording.value( "browser.name" ), family.isBrandDerived ? std::string( "chrome" ) : std::string( family.family ) );
            UTF_REQUIRE_EQUAL(
                profile.id,
                std::string( family.family ) + "-" + ( family.isFullVersionInId ? version : major ) + "-" +
                    lowered( recording.value( "browser.os" ) )
                );
            UTF_REQUIRE_EQUAL( profile.family, family.family );
            UTF_REQUIRE( profile.grade.value() == httpclient::impersonation::BrowserProfileGrade::Approximate );
            UTF_REQUIRE( ! deviations.empty() );
            UTF_REQUIRE_EQUAL(
                deviations[ 0U ],
                "source: " + repositoryName( provenance ) + " " + provenance.release + " " + provenance.commit.substr( 0U, 8U ) +
                    " tests/signatures/" + *family.recording + " patches/curl.patch:" + provenance.parts.at( family.target ).first
                );

            /*
             * The TLS layer: each code point by its IANA name, GREASE dropped, a repeat named once,
             * and a name the linked OpenSSL cannot name left out and listed
             */

            const std::string hello = "signature.tls_client_hello";

            bool isGreased = false;
            std::vector< std::string > tls13;
            std::vector< std::string > tls12;

            for( const auto& code : recording.values( hello + ".ciphersuites" ) )
            {
                if( code == "GREASE" )
                {
                    isGreased = true;

                    continue;
                }

                const auto name = cipherSuiteName( number( code ) );

                UTF_REQUIRE_EQUAL( name.empty() ? code : name, name );

                if( isCompiledOut( number( code ) ) )
                {
                    requireNamed( "tls: ", name );
                }
                else
                {
                    ( ( number( code ) >> 8U ) == 0x13U ? tls13 : tls12 ).push_back( name );
                }
            }

            UTF_REQUIRE_EQUAL( joined( profile.tls.cipherSuitesTls13 ), joined( tls13 ) );
            UTF_REQUIRE_EQUAL( joined( profile.tls.cipherSuitesTls12 ), joined( tls12 ) );

            std::map< std::string, std::string > extensions;

            for( std::size_t i = 0U; i < recording.size( hello + ".extensions" ); ++i )
            {
                const auto path = FlatYaml::item( hello + ".extensions", i );
                const auto& type = recording.value( path + ".type" );

                if( type == "GREASE" )
                {
                    isGreased = true;

                    continue;
                }

                /*
                 * No extension 41: a hello which resumes a session is no source (the plan's F5)
                 */

                UTF_REQUIRE_EQUAL( isSendableExtension( type ) || ! unsentExtensionSubject( type ).empty() ? type : "an extension the check knows", type );
                UTF_REQUIRE( extensions.find( type ) == extensions.end() );

                extensions[ type ] = path;

                if( ! isSendableExtension( type ) )
                {
                    requireNamed( "tls: ", unsentExtensionSubject( type ) );
                }
            }

            const auto extension = [ & ]( SAA_in const std::string& type ) -> std::string
            {
                const auto pos = extensions.find( type );

                UTF_REQUIRE_EQUAL( pos == extensions.end() ? std::string() : type, type );

                return pos -> second;
            };

            std::vector< std::string > groups;

            for( const auto& code : recording.values( extension( "supported_groups" ) + ".supported_groups" ) )
            {
                if( code == "GREASE" )
                {
                    isGreased = true;

                    continue;
                }

                groups.push_back( groupName( number( code ) ) );

                UTF_REQUIRE_EQUAL( groups.back().empty() ? code : groups.back(), groups.back() );
            }

            std::vector< std::string > shares;
            const auto keyShares = extension( "keyshare" ) + ".key_shares";

            for( std::size_t i = 0U; i < recording.size( keyShares ); ++i )
            {
                const auto& code = recording.value( FlatYaml::item( keyShares, i ) + ".group" );

                if( code == "GREASE" )
                {
                    isGreased = true;

                    continue;
                }

                shares.push_back( groupName( number( code ) ) );
            }

            UTF_REQUIRE_EQUAL( profile.tls.groups.size(), groups.size() );

            for( std::size_t i = 0U; i < groups.size(); ++i )
            {
                UTF_REQUIRE_EQUAL( profile.tls.groups[ i ].name, groups[ i ] );
                UTF_REQUIRE_EQUAL(
                    profile.tls.groups[ i ].keyShare.value(),
                    std::find( shares.begin(), shares.end(), groups[ i ] ) != shares.end()
                    );
            }

            std::vector< std::string > algorithms;

            for( const auto& code : recording.values( extension( "signature_algorithms" ) + ".sig_hash_algs" ) )
            {
                if( code == "GREASE" )
                {
                    isGreased = true;

                    continue;
                }

                const auto name = signatureAlgorithmName( number( code ) );

                UTF_REQUIRE_EQUAL( name.empty() ? code : name, name );

                if( std::find( algorithms.begin(), algorithms.end(), name ) != algorithms.end() )
                {
                    requireNamed( "tls: ", name + ", which the recording lists" );

                    continue;
                }

                algorithms.push_back( name );

                if( name == "ecdsa_sha1" || name == "rsa_pkcs1_sha1" )
                {
                    requireNamed( "tls: ", name );
                    requireNamed( "tls: ", "SHA-1" );
                }
            }

            UTF_REQUIRE_EQUAL( joined( profile.tls.signatureAlgorithms ), joined( algorithms ) );
            UTF_REQUIRE_EQUAL(
                joined( profile.tls.alpnProtocols ),
                joined( recording.values( extension( "application_layer_protocol_negotiation" ) + ".alpn_list" ) )
                );

            for( const auto& version : recording.values( extension( "supported_versions" ) + ".supported_versions" ) )
            {
                isGreased = isGreased || version == "GREASE";
            }

            UTF_REQUIRE_EQUAL( profile.tls.sessionTicket.value(), extensions.count( "session_ticket" ) != 0U );
            UTF_REQUIRE_EQUAL( profile.tls.statusRequest.value(), extensions.count( "status_request" ) != 0U );
            UTF_REQUIRE_EQUAL( profile.tls.signedCertificateTimestamp.value(), extensions.count( "signed_certificate_timestamp" ) != 0U );
            UTF_REQUIRE_EQUAL( profile.tls.padding.value(), extensions.count( "padding" ) != 0U );
            UTF_REQUIRE_EQUAL( profile.tls.encryptThenMac.value(), extensions.count( "encrypt_then_mac" ) != 0U );

            const auto formats = extensions.count( "ec_point_formats" ) != 0U ?
                joined( recording.values( extension( "ec_point_formats" ) + ".ec_point_formats" ) ) :
                std::string();

            if( formats != "0,1,2" )
            {
                requireNamed( "tls: ", "ec_point_formats" );
            }

            requireNamed( "tls: ", "OpenSSL's fixed order" );

            if( isGreased )
            {
                requireNamed( "tls: ", "GREASE" );
            }

            /*
             * The HTTP/2 layer: the recording's opening, and from the table the HEADERS priority, as
             * the octet on the wire, and the cookie crumbling
             */

            const std::string frames = "signature.http2.frames";

            std::vector< std::pair< std::string, std::string > > settings;
            std::string window;
            std::string headersFrame;
            bool isSettingsSeen = false;
            bool isEmptySettingsFirst = false;

            for( std::size_t i = 0U; i < recording.size( frames ); ++i )
            {
                const auto frame = FlatYaml::item( frames, i );
                const auto& type = recording.value( frame + ".frame_type" );

                if( type == "SETTINGS" )
                {
                    const auto list = frame + ".settings";

                    if( ! isSettingsSeen )
                    {
                        isSettingsSeen = true;

                        for( std::size_t j = 0U; j < recording.size( list ); ++j )
                        {
                            settings.push_back(
                                std::make_pair(
                                    recording.value( FlatYaml::item( list, j ) + ".key" ),
                                    recording.value( FlatYaml::item( list, j ) + ".value" )
                                    )
                                );
                        }
                    }
                    else
                    {
                        UTF_REQUIRE_EQUAL( recording.size( list ), 0U );

                        isEmptySettingsFirst = isEmptySettingsFirst || headersFrame.empty();
                    }
                }
                else if( type == "WINDOW_UPDATE" )
                {
                    UTF_REQUIRE( window.empty() );
                    UTF_REQUIRE_EQUAL( recording.value( frame + ".stream_id" ), "0" );

                    window = recording.value( frame + ".window_size_increment" );
                }
                else
                {
                    /*
                     * A frame of a type the check does not read fails it, naming the type
                     */

                    UTF_REQUIRE_EQUAL( type == "HEADERS" ? type : "a frame the check reads", type );
                    UTF_REQUIRE( headersFrame.empty() );

                    headersFrame = frame;
                }
            }

            UTF_REQUIRE( isSettingsSeen && ! window.empty() && ! headersFrame.empty() );

            UTF_REQUIRE_EQUAL( profile.http2.settings.size(), settings.size() );

            for( std::size_t i = 0U; i < settings.size(); ++i )
            {
                UTF_REQUIRE_EQUAL( std::to_string( profile.http2.settings[ i ].id.value() ), settings[ i ].first );
                UTF_REQUIRE_EQUAL( std::to_string( profile.http2.settings[ i ].value.value() ), settings[ i ].second );
            }

            UTF_REQUIRE_EQUAL( std::to_string( profile.http2.connectionWindowUpdateIncrement.value() ), window );

            /*
             * The recording has no PRIORITY frame, and the table no http2_streams
             */

            UTF_REQUIRE( profile.http2.idleStreamPriorities.empty() );
            UTF_REQUIRE( entry.fields.find( "http2_streams" ) == entry.fields.end() );

            std::vector< std::string > pseudoHeaders;

            for( const auto& name : recording.values( headersFrame + ".pseudo_headers" ) )
            {
                UTF_REQUIRE( name.size() > 1U && name[ 0U ] == ':' );

                pseudoHeaders.push_back( name.substr( 1U ) );
            }

            std::vector< std::string > order;

            for( const auto header : profile.http2.pseudoHeaderOrder )
            {
                order.push_back( pseudoHeaderName( header ) );
            }

            UTF_REQUIRE_EQUAL( joined( order ), joined( pseudoHeaders ) );

            const auto& stream = recording.value( headersFrame + ".stream_id" );

            if( stream != "1" )
            {
                requireNamed( "http2: ", "stream " + stream );
            }

            if( isEmptySettingsFirst )
            {
                requireNamed( "http2: ", "empty SETTINGS" );
            }

            const auto& priority = profile.http2.headersPriority;
            const auto noPriority = entry.fields.find( "http2_no_priority" );

            if( noPriority != entry.fields.end() && noPriority -> second == "true" )
            {
                UTF_REQUIRE( ! priority.isSet.value() );
            }
            else
            {
                UTF_REQUIRE( priority.isSet.value() );
                UTF_REQUIRE_EQUAL(
                    static_cast< unsigned long >( priority.weight.value() ) + 1UL,
                    number( entry.fields.at( "http2_stream_weight" ) )
                    );
                UTF_REQUIRE_EQUAL( priority.exclusive.value(), entry.fields.at( "http2_stream_exclusive" ) == "1" );
                UTF_REQUIRE_EQUAL( priority.streamDependency.value(), 0U );

                requireNamed( "http2: ", "streamDependency" );
            }

            const auto splitCookies = entry.fields.find( "split_cookies" );

            UTF_REQUIRE_EQUAL(
                profile.http2.cookieCrumbling.value(),
                splitCookies != entry.fields.end() && splitCookies -> second == "true"
                );

            /*
             * The library's defaults, each named with its value, and the profile held to that value
             */

            requireNamed( "http2: ", "hpackIndexingPolicy Incremental and hpackEncoderTableSize 0" );
            requireNamed( "http2: ", "windowUpdateThreshold 0" );

            UTF_REQUIRE( profile.http2.hpackIndexingPolicy.value() == http2::HpackIndexingPolicy::Incremental );

            /*
             * What enters the HPACK tables is read from the source of Chromium and of Firefox, and the entry
             * on the defaults says so. Firefox alone keeps credentials out of them. Chromium puts no
             * pseudo-header but :authority in, and Firefox no :path
             */

            const bool isFirefox = "firefox" == profile.family;
            const bool isSafari = "safari" == profile.family;

            UTF_REQUIRE(
                profile.http2.hpackSensitiveFields.value() == (
                    isFirefox ?
                        http2::HpackSensitiveFields::NeverIndexShortCookies :
                        http2::HpackSensitiveFields::IndexAsAnyOther
                    )
                );

            UTF_REQUIRE(
                profile.http2.hpackPseudoHeaders.value() == (
                    isFirefox ? http2::HpackPseudoHeaders::PathIsLiteral :
                    isSafari ? http2::HpackPseudoHeaders::IndexAsAnyOther : http2::HpackPseudoHeaders::OnlyAuthority
                    )
                );

            requireNamed(
                "http2: ",
                isSafari ?
                    "HPACK representation is not sourced" :
                    "hpackSensitiveFields and hpackPseudoHeaders are sourced"
                );

            /*
             * Chromium's PINGs count up and Firefox's are zeros. Safari's are not known, so it sends none
             */

            UTF_REQUIRE(
                profile.http2.livenessCheck.value() == (
                    isSafari ? http2::LivenessCheck::NoPing :
                    isFirefox ? http2::LivenessCheck::ZeroPing : http2::LivenessCheck::CountingPing
                    )
                );

            if( isSafari )
            {
                requireNamed( "http2: ", "given up without a PING" );
            }

            UTF_REQUIRE_EQUAL( profile.http2.hpackEncoderTableSize.value(), 0U );
            UTF_REQUIRE_EQUAL( profile.http2.windowUpdateThreshold.value(), 0U );

            /*
             * The header layer: the navigation is the recording's HEADERS, with the two HTTP/1.1
             * names first and the computed names marked, and the table spells the names over HTTP/1.1
             */

            std::vector< std::pair< std::string, std::string > > fields;

            for( const auto& field : recording.values( headersFrame + ".headers" ) )
            {
                const auto separator = field.find( ": " );

                UTF_REQUIRE( separator != std::string::npos );

                fields.push_back( std::make_pair( field.substr( 0U, separator ), field.substr( separator + 2U ) ) );
            }

            const auto& navigation = profile.headers.byRequestKind.at( HttpRequestKind::Navigation );

            /*
             * The recording is of a page load over HTTP/2, without a body, a cookie or a referrer. So it has
             * neither the two names which only HTTP/1.1 sends nor anything for the marks, which are looked at
             * below
             */

            std::vector< ProfileHeader > headers;

            for( const auto& header : navigation.defaultHeaders )
            {
                if( ProfileHeaderPlace::None != header.place )
                {
                    UTF_REQUIRE( ! isSafari );

                    continue;
                }

                if( "host" == header.name )
                {
                    UTF_REQUIRE_EQUAL( header.name, navigation.defaultHeaders[ 0U ].name );
                    UTF_REQUIRE( header.isComputed.value() && header.value.empty() );
                }
                else if( "connection" == header.name )
                {
                    UTF_REQUIRE_EQUAL( header.value, "keep-alive" );
                    UTF_REQUIRE( ! header.isComputed.value() );
                }
                else
                {
                    headers.push_back( header );
                }
            }

            UTF_REQUIRE_EQUAL( headers.size(), fields.size() );

            if( isSafari )
            {
                requireNamed( "headers: ", "host marker goes first" );
            }

            std::map< std::string, std::string > recorded;

            for( std::size_t i = 0U; i < fields.size(); ++i )
            {
                const auto& header = headers[ i ];
                const auto& name = fields[ i ].first;
                const auto& value = fields[ i ].second;

                recorded[ name ] = value;

                UTF_REQUIRE_EQUAL( header.name, name );

                if( name == "accept-encoding" )
                {
                    UTF_REQUIRE( header.isComputed.value() && header.value.empty() );
                    UTF_REQUIRE_EQUAL( joined( profile.headers.acceptEncoding, ", " ), value );
                }
                else if( name == "accept-language" || name == "sec-fetch-site" )
                {
                    UTF_REQUIRE( header.isComputed.value() );
                    UTF_REQUIRE_EQUAL( header.value, value );
                }
                else if( family.isBrandDerived && name == "sec-ch-ua" )
                {
                    /*
                     * Edge's brand, by the note's 3.3 rule: Chrome's list with Microsoft Edge for
                     * Google Chrome
                     */

                    auto expected = value;
                    const auto brand = expected.find( "\"Google Chrome\"" );

                    UTF_REQUIRE( brand != std::string::npos );

                    expected.replace( brand, std::string( "\"Google Chrome\"" ).size(), "\"Microsoft Edge\"" );

                    UTF_REQUIRE( ! header.isComputed.value() );
                    UTF_REQUIRE_EQUAL( header.value, expected );
                }
                else if( family.isBrandDerived && name == "user-agent" )
                {
                    UTF_REQUIRE( ! header.isComputed.value() );
                    UTF_REQUIRE_EQUAL( header.value, value + " Edg/" + major + ".0.0.0" );
                }
                else
                {
                    UTF_REQUIRE( ! header.isComputed.value() );
                    UTF_REQUIRE_EQUAL( header.value, value );
                }
            }

            if( family.isBrandDerived )
            {
                requireNamed( "source: ", "Edge's brand headers follow" );
                requireNamed( "headers: ", "Microsoft Edge brand of sec-ch-ua" );
            }

            /*
             * The table's request is the recording's, name for name, and where it spells a name in
             * capitals the case map spells it so
             */

            UTF_REQUIRE_EQUAL( entry.headers.size(), fields.size() );

            bool isSpelled = false;

            for( std::size_t i = 0U; i < fields.size(); ++i )
            {
                const auto spelled = entry.headers[ i ].substr( 0U, entry.headers[ i ].find( ':' ) );

                UTF_REQUIRE_EQUAL( lowered( spelled ), fields[ i ].first );

                if( spelled != fields[ i ].first )
                {
                    isSpelled = true;

                    const auto pos = navigation.http1CaseMap.find( fields[ i ].first );

                    UTF_REQUIRE( pos != navigation.http1CaseMap.end() );
                    UTF_REQUIRE_EQUAL( pos -> second, spelled );
                }
            }

            requireNamed(
                "headers: ",
                isSpelled ?
                    "spelling of host, connection, content-length, origin, referer and cookie is derived" :
                    "whole HTTP/1.1 case map is derived"
                );

            /*
             * The ladder (L7-F 3.8): Chromium's nine steps, or the recording's own
             */

            const auto& ladder = profile.headers.acceptLanguageQValues;

            std::vector< std::string > steps;

            for( const auto& language : bl::str::splitString( recorded.at( "accept-language" ), "," ) )
            {
                const auto quality = language.find( ";q=" );

                if( quality != std::string::npos )
                {
                    steps.push_back( language.substr( quality + 3U ) );
                }
            }

            UTF_REQUIRE( ! steps.empty() && steps.size() <= ladder.size() );

            if( std::string( family.ladder ) == "chromium" )
            {
                /*
                 * Chromium's nine steps, which the recording's own must begin
                 */

                UTF_REQUIRE_EQUAL( joined( ladder ), "0.9,0.8,0.7,0.6,0.5,0.4,0.3,0.2,0.1" );
                UTF_REQUIRE_EQUAL(
                    joined( std::vector< std::string >( ladder.begin(), ladder.begin() + steps.size() ) ),
                    joined( steps )
                    );
            }
            else
            {
                UTF_REQUIRE_EQUAL( joined( ladder ), joined( steps ) );

                if( std::string( family.ladder ) == "recorded, listed" )
                {
                    requireNamed( "headers: ", "accept-language ladder" );
                }
            }

            /*
             * The kinds which the recording does not have, and where a request's own fields go
             */

            if( isSafari )
            {
                requireKindsAreDerived( profile, recorded, requireNamed );
            }
            else
            {
                requireKindsAreTheBrowsers( profile, requireNamed );
            }

            UTF_REQUIRE_EQUAL( unnamed, "" );
        }

    } // builtinprofiles

} // utest

UTF_AUTO_TEST_CASE( BuiltinProfiles_YamlReaderReadsTheSubsetAndRefusesTheRestTests )
{
    using namespace bl;
    using utest::builtinprofiles::FlatYaml;

    /*
     * Both sequence indents, both quote styles, a quoted scalar followed by spaces, an empty flow
     * sequence, a mapping in a sequence and a !!binary block - every shape the three recordings use
     */

    const FlatYaml yaml(
        "a:\n"
        "- x\n"
        "- 'y: \"z\"'\n"
        "- 'it''s'\n"
        "b:\n"
        "  c:\n"
        "    - \"q\" \n"
        "    - :method\n"
        "  d: []\n"
        "# a comment\n"
        "e:\n"
        "- k: 1\n"
        "  v: GREASE\n"
        "- data: !!binary |\n"
        "    AA==\n"
        "  type: GREASE\n"
        );

    UTF_REQUIRE_EQUAL( yaml.size( "a" ), 3U );
    UTF_REQUIRE_EQUAL( yaml.value( "a[0]" ), "x" );
    UTF_REQUIRE_EQUAL( yaml.value( "a[1]" ), "y: \"z\"" );
    UTF_REQUIRE_EQUAL( yaml.value( "a[2]" ), "it's" );
    UTF_REQUIRE_EQUAL( yaml.value( "b.c[0]" ), "q" );
    UTF_REQUIRE_EQUAL( yaml.value( "b.c[1]" ), ":method" );
    UTF_REQUIRE_EQUAL( yaml.size( "b.d" ), 0U );
    UTF_REQUIRE_EQUAL( yaml.size( "e" ), 2U );
    UTF_REQUIRE_EQUAL( yaml.value( "e[0].k" ), "1" );
    UTF_REQUIRE_EQUAL( yaml.value( "e[0].v" ), "GREASE" );
    UTF_REQUIRE_EQUAL( yaml.value( "e[1].data" ), "AA==" );
    UTF_REQUIRE_EQUAL( yaml.value( "e[1].type" ), "GREASE" );
    UTF_REQUIRE_EQUAL( utest::builtinprofiles::joined( yaml.keysUnder( "b" ) ), "c,d" );
    UTF_REQUIRE( ! yaml.has( "b.x" ) );

    UTF_REQUIRE_THROW( yaml.value( "b" ), InvalidDataFormatException );
    UTF_REQUIRE_THROW( yaml.size( "a[0]" ), InvalidDataFormatException );

    /*
     * And what the recordings do not use is refused, never guessed at
     */

    const char* const refused[] =
    {
        "a:\t1\n",
        "a: {b: 1}\n",
        "a: [1, 2]\n",
        "a: &x 1\n",
        "a: *x\n",
        "a: !!str 1\n",
        "a: |\n  text\n",
        "a: 'over\n  two lines'\n",
        "a: \"an \\\" escape\"\n",
        "a: 'quoted' and more\n",
        "a: 1 # a comment\n",
        "a: b: c\n",
        "a: 1\na: 2\n",
        "a:\nb: 1\n",
        "a: 1\n  b: 2\n",
        "  a: 1\n",
        "- \n",
        "a: 1\n- b\n",
    };

    for( const auto text : refused )
    {
        BL_LOG(
            Logging::debug(),
            BL_MSG()
                << "Refused: "
                << text
            );

        UTF_REQUIRE_THROW( ( void ) FlatYaml( text ), InvalidDataFormatException );
    }
}

UTF_AUTO_TEST_CASE( BuiltinProfiles_StoredSourcesAreTheOnesProvenanceRecordsTests )
{
    using namespace bl;
    using namespace utest::builtinprofiles;

    /*
     * The module stores exactly the files PROVENANCE names, each with the sha256 it records - so a
     * stored source edited by hand, or a checkout which converted its line ends, fails here as well
     * as in scripts/tests/test_impersonation_builtin_profiles_unit.py, on every platform the C++
     * suite runs on
     */

    const auto provenance = readProvenance();

    std::vector< std::string > named;

    for( const auto& file : provenance.files )
    {
        named.push_back( file.first );
    }

    auto stored = storedFiles();

    std::sort( stored.begin(), stored.end() );

    UTF_REQUIRE_EQUAL( joined( named ), joined( stored ) );

    /*
     * The licences the stored files are under, which the module stores with them: the fork's MIT
     * notice, and the original project's, which the fork's no longer carries
     */

    UTF_REQUIRE_EQUAL( utest::TestUtils::loadDataFile( "LICENSE" ).substr( 0U, 12U ), "MIT License\n" );
    UTF_REQUIRE_EQUAL(
        utest::TestUtils::loadDataFile( "LICENSE.original" ).substr( 0U, 41U ),
        "MIT License\n\nCopyright (c) 2022 lwthiker\n"
        );

    /*
     * The story beside the files, README.md, must not outlive a refresh: it names the release and
     * both commits in full, and no other full commit
     */

    const auto readme = utest::TestUtils::loadDataFile( "README.md", true /* normalizeLineBreaks */ );

    UTF_REQUIRE( readme.find( provenance.release ) != std::string::npos );

    std::set< std::string > commits;

    for( std::size_t i = 0U; i + 40U <= readme.size(); ++i )
    {
        if(
            readme.find_first_not_of( "0123456789abcdef", i ) >= i + 40U &&
            ( i == 0U || std::isxdigit( static_cast< unsigned char >( readme[ i - 1U ] ) ) == 0 ) &&
            ( i + 40U == readme.size() || std::isxdigit( static_cast< unsigned char >( readme[ i + 40U ] ) ) == 0 )
            )
        {
            commits.insert( readme.substr( i, 40U ) );
        }
    }

    std::set< std::string > expected;

    expected.insert( provenance.commit );
    expected.insert( provenance.originalCommit );

    UTF_REQUIRE( commits == expected );

    for( const auto& file : provenance.files )
    {
        const auto content = utest::TestUtils::loadDataFile( file.first );

        unsigned char digest[ EVP_MAX_MD_SIZE ];
        unsigned int size = 0U;

        UTF_REQUIRE_EQUAL( EVP_Digest( content.data(), content.size(), digest, &size, EVP_sha256(), nullptr ), 1 );

        UTF_REQUIRE_EQUAL( size, 32U );

        static const char* const hex = "0123456789abcdef";

        std::string text;

        for( unsigned int i = 0U; i < size; ++i )
        {
            text += hex[ digest[ i ] >> 4U ];
            text += hex[ digest[ i ] & 0x0fU ];
        }

        UTF_REQUIRE_EQUAL( file.first + " " + text, file.first + " " + file.second );
    }
}

UTF_AUTO_TEST_CASE( BuiltinProfiles_NoSourceRecordsItsHelloAsBytesTests )
{
    using namespace bl;
    using namespace utest::builtinprofiles;

    /*
     * The note's 1: where a source records the ClientHello as bytes, the capture tool's summary must
     * agree with TlsClientHello.h on it. None of the three does - each records its hello as fields
     * only - so the item is vacuous, and this case is what says so: it fails when a refreshed
     * recording carries anything beside those fields, which would then need that comparison
     */

    for( const auto file : { &g_chrome, &g_firefox, &g_safari } )
    {
        const FlatYaml recording( utest::TestUtils::loadDataFile( *file, true /* normalizeLineBreaks */ ) );

        UTF_REQUIRE_EQUAL(
            *file + " " + joined( recording.keysUnder( "signature.tls_client_hello" ) ),
            *file + " ciphersuites,comp_methods,extensions,handshake_version,record_version,session_id_length"
            );
    }
}

UTF_AUTO_TEST_CASE( BuiltinProfiles_ChromeMatchesItsSourcesTests )
{
    const utest::builtinprofiles::Family family =
    {
        "chrome", &utest::builtinprofiles::g_chrome, "chrome150", false /* isFullVersionInId */,
        false /* isBrandDerived */, "chromium"
    };

    utest::builtinprofiles::requireMatchesItsSources( family );
}

UTF_AUTO_TEST_CASE( BuiltinProfiles_EdgeMatchesItsSourcesTests )
{
    /*
     * Chrome 150's sources, with Edge's brand headers derived by the note's 3.3 rule
     */

    const utest::builtinprofiles::Family family =
    {
        "edge", &utest::builtinprofiles::g_chrome, "chrome150", false /* isFullVersionInId */,
        true /* isBrandDerived */, "chromium"
    };

    utest::builtinprofiles::requireMatchesItsSources( family );
}

UTF_AUTO_TEST_CASE( BuiltinProfiles_FirefoxMatchesItsSourcesTests )
{
    const utest::builtinprofiles::Family family =
    {
        "firefox", &utest::builtinprofiles::g_firefox, "firefox144", false /* isFullVersionInId */,
        false /* isBrandDerived */, "recorded"
    };

    utest::builtinprofiles::requireMatchesItsSources( family );
}

UTF_AUTO_TEST_CASE( BuiltinProfiles_SafariMatchesItsSourcesTests )
{
    const utest::builtinprofiles::Family family =
    {
        "safari", &utest::builtinprofiles::g_safari, "safari2601", true /* isFullVersionInId */,
        false /* isBrandDerived */, "recorded, listed"
    };

    utest::builtinprofiles::requireMatchesItsSources( family );
}

#endif /* __UTEST_TESTBUILTINPROFILESOURCES_H_ */
