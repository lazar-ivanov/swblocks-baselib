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

#ifndef __UTEST_TESTBUILTINPROFILECOMPOSITION_H_
#define __UTEST_TESTBUILTINPROFILECOMPOSITION_H_

#include <baselib/httpclient/impersonation/BrowserProfiles.h>
#include <baselib/httpclient/impersonation/TlsClientHello.h>
#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/HeaderProfile.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/http2/HpackDecoder.h>
#include <baselib/http2/Http2Profile.h>

#include <baselib/core/Utils.h>
#include <baselib/core/BaseIncludes.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/HttpClientSessionTlsTestUtils.h>
#include <utests/baselib/TlsRegistryNames.h>
#include <utests/baselib/TlsWirePeer.h>
#include <utests/baselib/Utf.h>

/*
 * L7-E - each built-in browser profile composed with the session
 * (notes/plans/issues/l7-e-builtin-profiles-design.md 3.9; L7-F's CP1-2)
 *
 * The first case to put load( )'s output through the session: until it, the session's rules for
 * the computed names and the ladder agreed with the loader's only by reading. Each profile is
 * applied to a TLS session, and a wire peer records what arrives - over HTTP/2 the ClientHello, the
 * SETTINGS, the WINDOW_UPDATE and each request's HEADERS, its priority and its fields, and over
 * HTTP/1.1 each request head - and the case asserts all of it against the profile: the TLS lists,
 * by IANA name; the opening; and each kind's fields in order, with the four computed names' values
 *
 * WHAT IS EXPECTED IS WORKED OUT HERE, from the profile and from the rules the notes state - the
 * accept-language ladder (L7-F 3.8), sec-fetch-site's walk (L7-F 3.10), Host and Connection kept
 * off HTTP/2 (RFC 9113 8.2.2 and 8.3.1), a TE no Connection field names kept off HTTP/1.1 (CS-14),
 * SHA-1 kept out by security level 2 (design D4) - and never by calling the session's own helpers,
 * which are what is under test
 *
 * THE CALLER'S LANGUAGES are more than any ladder has steps, so that the last step is sent again
 * past the ladder's end; and the three kinds carry three initiators - none, the peer's own origin
 * and another site - so that sec-fetch-site is the profile's literal once and computed twice. The
 * session's content-encoding is strict, so that accept-encoding goes out as the profile writes it:
 * with no decoder registered (D9), a session which is not strict leaves it out
 */

namespace utest
{
    namespace builtincomposition
    {
        using bl::httpclient::HttpRequestKind;

        typedef std::vector< std::pair< std::string, std::string > >        fields_t;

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

        /**
         * @brief Fields as the text a failure shows, a "name: value" line each
         */

        inline auto textOf( SAA_in const fields_t& fields ) -> std::string
        {
            std::string text;

            for( const auto& field : fields )
            {
                text += field.first + ": " + field.second + "\n";
            }

            return text;
        }

        /**
         * @brief The caller's languages: eleven, so ten after the first, against Chromium's nine
         * steps and the others' one
         */

        inline auto languages() -> std::vector< std::string >
        {
            return std::vector< std::string >
            {
                "fr-CA", "fr", "en-US", "en", "de", "it", "es", "pt", "nl", "sv", "da"
            };
        }

        /**
         * @brief The L7-F note's 3.8: the first language bare, each later one with the ladder's next
         * step, and past the ladder's end its last step again
         */

        inline auto acceptLanguageOf( SAA_in const std::vector< std::string >& ladder ) -> std::string
        {
            UTF_REQUIRE( ! ladder.empty() );

            const auto all = languages();

            std::string value = all[ 0U ];

            for( std::size_t i = 1U; i < all.size(); ++i )
            {
                value += "," + all[ i ] + ";q=" + ( i - 1U < ladder.size() ? ladder[ i - 1U ] : ladder.back() );
            }

            return value;
        }

        /**
         * @brief One request of a case: its kind and path, its initiator, and the sec-fetch-site the
         * initiator gives (L7-F 3.10) - empty, so the profile's literal, when it has none
         */

        struct Request
        {
            HttpRequestKind                                                     kind;
            std::string                                                         path;
            std::string                                                         initiator;
            std::string                                                         fetchSite;
        };

        inline auto requestsFor( SAA_in const std::string& origin ) -> std::vector< Request >
        {
            std::vector< Request > requests;

            requests.push_back( Request{ HttpRequestKind::Navigation, "/navigation", std::string(), std::string() } );
            requests.push_back( Request{ HttpRequestKind::Fetch, "/fetch", origin, "same-origin" } );
            requests.push_back( Request{ HttpRequestKind::Subresource, "/subresource", "https://example.com", "cross-site" } );

            return requests;
        }

        /**
         * @brief The fields a profile's kind sends for a request, in order, as they go on the wire
         */

        inline auto expectedFields(
            SAA_in      const bl::httpclient::impersonation::BrowserProfile&    profile,
            SAA_in      const Request&                                          request,
            SAA_in      const bool                                              isHttp2,
            SAA_in      const std::string&                                      authority
            )
            -> fields_t
        {
            const auto pos = profile.headers.byRequestKind.find( request.kind );

            UTF_REQUIRE( pos != profile.headers.byRequestKind.end() );

            const auto& kind = pos -> second;

            fields_t fields;

            for( const auto& header : kind.defaultHeaders )
            {
                const auto& name = header.name;

                /*
                 * The requests of this module have no body and no field of their own, so nothing goes to a
                 * mark ( ProfileHeaderPlace )
                 */

                if( bl::httpclient::ProfileHeaderPlace::None != header.place )
                {
                    continue;
                }

                /*
                 * Over HTTP/2 the driver removes Connection, and a Host which agrees with :authority
                 * (RFC 9113 8.2.2 and 8.3.1); over HTTP/1.1 it drops a TE that no Connection field
                 * names (CS-14)
                 */

                if( isHttp2 ? ( name == "host" || name == "connection" ) : name == "te" )
                {
                    continue;
                }

                auto value = header.value;

                if( name == "host" )
                {
                    value = authority;
                }
                else if( name == "accept-encoding" )
                {
                    value = joined( profile.headers.acceptEncoding, ", " );
                }
                else if( name == "accept-language" )
                {
                    value = acceptLanguageOf( profile.headers.acceptLanguageQValues );
                }
                else if( name == "sec-fetch-site" && ! request.fetchSite.empty() )
                {
                    value = request.fetchSite;
                }

                const auto spelled = kind.http1CaseMap.find( name );

                fields.push_back(
                    std::make_pair(
                        isHttp2 || spelled == kind.http1CaseMap.end() ? name : spelled -> second,
                        value
                        )
                    );
            }

            return fields;
        }

        /**
         * @brief Code points by their IANA names - a code point the registry does not know keeps its
         * number, so that the comparison fails naming it
         */

        inline auto namedAs(
            SAA_in      const std::vector< std::uint16_t >&                     codes,
            SAA_in      std::string ( *nameOf )( unsigned long )
            )
            -> std::vector< std::string >
        {
            std::vector< std::string > names;

            for( const auto code : codes )
            {
                const auto name = nameOf( code );

                names.push_back( name.empty() ? "code " + bl::utils::lexical_cast< std::string >( code ) : name );
            }

            return names;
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

        /**
         * @brief One HEADERS frame as the peer read it: its priority's octets, and its block decoded
         */

        struct HeadersSeen
        {
            bool                                                                hasPriority;
            bool                                                                isExclusive;
            std::uint32_t                                                       dependency;
            std::uint32_t                                                       weight;
            std::vector< std::string >                                          pseudoHeaders;
            fields_t                                                            fields;
        };

        /**
         * @brief Every HEADERS frame of a connection, in order, each block decoded with the one
         * decoder the connection's blocks share (RFC 7541 2.2)
         */

        inline auto headersOf( SAA_in const sessionprofile::WireConnection& connection ) -> std::vector< HeadersSeen >
        {
            enum : std::uint8_t
            {
                FLAG_PADDED                     = 0x08U,
                FLAG_PRIORITY                   = 0x20U,
            };

            bl::http2::HpackDecoder decoder;

            std::vector< HeadersSeen > result;

            for( const auto& frame : connection.frames )
            {
                if( frame.type.value() != sessionprofile::WirePeer::FRAME_HEADERS )
                {
                    continue;
                }

                /*
                 * One block a frame, so END_HEADERS and no CONTINUATION, and no padding: what this
                 * client sends
                 */

                UTF_REQUIRE( 0U != ( frame.flags.value() & sessionprofile::WirePeer::FLAG_END_HEADERS ) );
                UTF_REQUIRE( 0U == ( frame.flags.value() & FLAG_PADDED ) );

                HeadersSeen seen;

                seen.hasPriority = 0U != ( frame.flags.value() & FLAG_PRIORITY );
                seen.isExclusive = false;
                seen.dependency = 0U;
                seen.weight = 0U;

                std::size_t offset = 0U;

                if( seen.hasPriority )
                {
                    UTF_REQUIRE( frame.payload.size() >= 5U );

                    const auto word = sessionprofile::uint32At( frame.payload, 0U );

                    seen.isExclusive = 0U != ( word & 0x80000000U );
                    seen.dependency = word & 0x7FFFFFFFU;
                    seen.weight = static_cast< unsigned char >( frame.payload[ 4U ] );

                    offset = 5U;
                }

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

                for( const auto& field : decoded )
                {
                    if( ! field.name().empty() && ':' == field.name()[ 0U ] )
                    {
                        seen.pseudoHeaders.push_back( field.name().substr( 1U ) );
                    }
                    else
                    {
                        seen.fields.push_back( std::make_pair( field.name(), field.value() ) );
                    }
                }

                result.push_back( std::move( seen ) );
            }

            return result;
        }

        /**
         * @brief Runs the three requests through a session under the profile, against the peer
         */

        inline void runRequests(
            SAA_in      const bl::om::ObjPtr< sessiontls::TlsSessionImpl >&    session,
            SAA_in      const std::vector< Request >&                           requests,
            SAA_in      const sessionprofile::WirePeer&                         peer,
            SAA_in      const std::string&                                      alpn
            )
        {
            for( const auto& request : requests )
            {
                auto clientRequest = sessiontls::makeRequest( peer.port(), request.path );

                clientRequest.kind( request.kind );

                if( ! request.initiator.empty() )
                {
                    clientRequest.initiatorOrigin( bl::cpp::copy( request.initiator ) );
                }

                const auto task = sessiontls::runRequest( session, clientRequest );

                UTF_REQUIRE_EQUAL( task -> response().status(), 200U );
                UTF_REQUIRE_EQUAL( task -> response().negotiatedAlpn(), alpn );
            }

            sessionprofile::waitForAnsweredOf( peer, requests.size() );
        }

        /**
         * @brief The composing case for one built-in profile, by its family's name
         */

        inline void requireComposes( SAA_in const std::string& family )
        {
            using namespace bl;
            using namespace utest::sessionprofile;

            const auto profile = httpclient::impersonation::BrowserProfiles::get( family );

            httpclient::ClientSessionConfig config;

            config.isStrictContentEncoding = true;

            /*
             * OVER HTTP/2, on one connection
             */

            {
                WirePeer peer( std::vector< std::string >{ "h2", "http/1.1" } );

                const auto session = sessiontls::makeSession( config );

                BL_SCOPE_EXIT_WARN_ON_FAILURE(
                    {
                        session -> dispose();
                    },
                    "utest::builtincomposition::requireComposes"
                    );

                session -> profile( profile );
                session -> acceptLanguages( languages() );

                const auto port = utils::lexical_cast< std::string >( peer.port() );
                const auto requests = requestsFor( "https://localhost:" + port );

                runRequests( session, requests, peer, "h2" );

                const auto connections = peer.connections();

                UTF_REQUIRE_EQUAL( connections.size(), 1U );

                const auto& connection = connections[ 0U ];

                /*
                 * THE TLS LAYER, by IANA name: the suites, TLS 1.3's first as OpenSSL sends them; the
                 * groups and the key shares; the signature algorithms but SHA-1; the ALPN list; and
                 * no extension 41, since the session resumes nothing
                 */

                const auto hello = parseHello( connection );

                auto suites = profile.tls.cipherSuitesTls13;

                suites.insert( suites.end(), profile.tls.cipherSuitesTls12.begin(), profile.tls.cipherSuitesTls12.end() );

                UTF_REQUIRE_EQUAL( joined( namedAs( hello.cipherSuites, &tlsregistry::cipherSuiteName ) ), joined( suites ) );

                std::vector< std::string > groups;
                std::vector< std::string > shares;

                for( const auto& group : profile.tls.groups )
                {
                    groups.push_back( group.name );

                    if( group.keyShare.value() )
                    {
                        shares.push_back( group.name );
                    }
                }

                UTF_REQUIRE_EQUAL( joined( namedAs( hello.supportedGroups, &tlsregistry::groupName ) ), joined( groups ) );
                UTF_REQUIRE_EQUAL( joined( namedAs( hello.keyShareGroups, &tlsregistry::groupName ) ), joined( shares ) );

                std::vector< std::string > algorithms;

                for( const auto& name : profile.tls.signatureAlgorithms )
                {
                    if( name != "ecdsa_sha1" && name != "rsa_pkcs1_sha1" )
                    {
                        algorithms.push_back( name );
                    }
                }

                UTF_REQUIRE_EQUAL(
                    joined( namedAs( hello.signatureAlgorithms, &tlsregistry::signatureAlgorithmName ) ),
                    joined( algorithms )
                    );

                UTF_REQUIRE_EQUAL( joined( hello.alpnProtocols ), joined( profile.tls.alpnProtocols ) );
                UTF_REQUIRE( std::find( hello.extensions.begin(), hello.extensions.end(), 41U ) == hello.extensions.end() );

                /*
                 * The hello-side deviations, held on the wire on every flavor this runs on: none of the
                 * extensions the deviations say this build does not send - compress_certificate,
                 * record_size_limit, delegated_credentials, both ALPS code points and ECH - and OpenSSL's
                 * own point formats
                 */

                const std::uint16_t unsent[] = { 27U, 28U, 34U, 17513U, 17613U, 65037U };

                std::string sent;

                for( const auto code : unsent )
                {
                    if( std::find( hello.extensions.begin(), hello.extensions.end(), code ) != hello.extensions.end() )
                    {
                        sent += utils::lexical_cast< std::string >( code ) + " ";
                    }
                }

                UTF_REQUIRE_EQUAL( sent, "" );

                std::string formats;

                for( const auto format : hello.ecPointFormats )
                {
                    formats += utils::lexical_cast< std::string >( static_cast< unsigned >( format ) ) + ",";
                }

                UTF_REQUIRE_EQUAL( formats, "0,1,2," );

                /*
                 * THE HTTP/2 LAYER: the SETTINGS in the profile's order, the connection's
                 * WINDOW_UPDATE, and each request's HEADERS - its priority as the octets on the
                 * wire, its pseudo-header order, and its fields
                 */

                const auto* const settings = firstFrameOf( connection, WirePeer::FRAME_SETTINGS );

                UTF_REQUIRE( settings );
                UTF_REQUIRE_EQUAL( settingsText( *settings ), settingsText( profile.http2.settings ) );

                const auto* const update = firstFrameOf( connection, WirePeer::FRAME_WINDOW_UPDATE );

                UTF_REQUIRE( update );
                UTF_REQUIRE_EQUAL( update -> streamId.value(), 0U );
                UTF_REQUIRE_EQUAL(
                    uint32At( update -> payload, 0U ) & 0x7FFFFFFFU,
                    profile.http2.connectionWindowUpdateIncrement.value()
                    );

                std::vector< std::string > pseudoHeaders;

                for( const auto header : profile.http2.pseudoHeaderOrder )
                {
                    pseudoHeaders.push_back( pseudoHeaderName( header ) );
                }

                const auto& priority = profile.http2.headersPriority;
                const auto seen = headersOf( connection );

                UTF_REQUIRE_EQUAL( seen.size(), requests.size() );

                for( std::size_t i = 0U; i < seen.size(); ++i )
                {
                    UTF_REQUIRE_EQUAL( seen[ i ].hasPriority, priority.isSet.value() );

                    if( priority.isSet.value() )
                    {
                        UTF_REQUIRE_EQUAL( seen[ i ].isExclusive, priority.exclusive.value() );
                        UTF_REQUIRE_EQUAL( seen[ i ].dependency, priority.streamDependency.value() );

                        /*
                         * The weight is the kind's, where the kind has one of its own
                         */

                        const std::uint8_t ofTheKind =
                            profile.headers.byRequestKind.at( requests[ i ].kind ).http2HeadersWeight;

                        UTF_REQUIRE_EQUAL(
                            seen[ i ].weight,
                            static_cast< std::uint32_t >( 0U != ofTheKind ? ofTheKind : priority.weight.value() )
                            );
                    }

                    UTF_REQUIRE_EQUAL( joined( seen[ i ].pseudoHeaders ), joined( pseudoHeaders ) );
                    UTF_REQUIRE_EQUAL(
                        textOf( seen[ i ].fields ),
                        textOf( expectedFields( profile, requests[ i ], true /* isHttp2 */, "localhost:" + port ) )
                        );
                }

                UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
            }

            /*
             * OVER HTTP/1.1, on a session which offers http/1.1 alone, so that nothing rides the
             * preface: the case map's spelling, Host first, and no TE
             */

            {
                WirePeer peer( std::vector< std::string >{ "http/1.1" } );

                auto http1Config = config;

                http1Config.connectionConfig.alpnOffer = std::vector< std::string >{ "http/1.1" };

                const auto session = sessiontls::makeSession( http1Config );

                BL_SCOPE_EXIT_WARN_ON_FAILURE(
                    {
                        session -> dispose();
                    },
                    "utest::builtincomposition::requireComposes"
                    );

                session -> profile( profile );
                session -> acceptLanguages( languages() );

                const auto port = utils::lexical_cast< std::string >( peer.port() );
                const auto requests = requestsFor( "https://localhost:" + port );

                runRequests( session, requests, peer, "http/1.1" );

                std::vector< std::string > heads;

                for( const auto& connection : peer.connections() )
                {
                    heads.insert( heads.end(), connection.heads.begin(), connection.heads.end() );
                }

                UTF_REQUIRE_EQUAL( heads.size(), requests.size() );

                for( std::size_t i = 0U; i < heads.size(); ++i )
                {
                    UTF_REQUIRE_EQUAL(
                        heads[ i ].substr( 0U, heads[ i ].find( "\r\n" ) ),
                        "GET " + requests[ i ].path + " HTTP/1.1"
                        );

                    std::string lines;

                    for( const auto& line : fieldLinesOf( heads[ i ] ) )
                    {
                        lines += line + "\n";
                    }

                    UTF_REQUIRE_EQUAL(
                        lines,
                        textOf( expectedFields( profile, requests[ i ], false /* isHttp2 */, "localhost:" + port ) )
                        );
                }

                UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
            }
        }

    } // builtincomposition

} // utest

UTF_AUTO_TEST_CASE( BuiltinProfiles_ChromeComposesWithTheSessionTests )
{
    utest::builtincomposition::requireComposes( "chrome" );
}

UTF_AUTO_TEST_CASE( BuiltinProfiles_EdgeComposesWithTheSessionTests )
{
    utest::builtincomposition::requireComposes( "edge" );
}

UTF_AUTO_TEST_CASE( BuiltinProfiles_FirefoxComposesWithTheSessionTests )
{
    utest::builtincomposition::requireComposes( "firefox" );
}

UTF_AUTO_TEST_CASE( BuiltinProfiles_SafariComposesWithTheSessionTests )
{
    utest::builtincomposition::requireComposes( "safari" );
}

#endif /* __UTEST_TESTBUILTINPROFILECOMPOSITION_H_ */
