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

#ifndef __UTEST_TESTFIDELITYREPORT_H_
#define __UTEST_TESTFIDELITYREPORT_H_

#include <baselib/httpclient/impersonation/FidelityReport.h>
#include <baselib/httpclient/impersonation/BrowserProfiles.h>
#include <baselib/httpclient/impersonation/TlsClientHello.h>
#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/ContentDecoder.h>
#include <baselib/httpclient/HeaderProfile.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/http2/Fingerprint.h>
#include <baselib/http2/Http2Profile.h>
#include <baselib/http2/Globals.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/Logging.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <openssl/crypto.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/HttpClientSessionTlsTestUtils.h>
#include <utests/baselib/ProfileVectorTestUtils.h>
#include <utests/baselib/TlsRegistryNames.h>
#include <utests/baselib/TlsWirePeer.h>
#include <utests/baselib/Utf.h>

/*
 * L7-G - the fidelity report on each response of a session with a browser profile
 * (notes/plans/issues/l7-g-fidelity-report-design.md 3.3 to 3.7, and 6's step 2)
 *
 * THE REPORT STATES WHAT WAS SENT, so every case holds it to what a loopback wire peer received:
 * the JA3 and JA4 the peer computes from the ClientHello it read, the HTTP/2 fingerprint L7-D's
 * reader takes of the frames it read, and each knob against the profile and that hello. One case
 * has no peer: it feeds the report records a connection can publish but a peer cannot provoke
 *
 * WHAT IS EXPECTED IS WORKED OUT HERE, from the profile, from the wire and from the rules the notes
 * state - and the deviations' text is this file's own copy of the wording, since the text is what
 * a reader of the report or of its log line sees
 *
 * The secrets, the log's ids and the supplied profiles are this file's own, so that no case here
 * depends on another having run, or not run, before it: the log is once per profile id and backend
 * for the whole process
 */

namespace utest
{
    namespace fidelityreport
    {
        using bl::httpclient::impersonation::FidelityKnob;
        using bl::httpclient::impersonation::FidelityReport;
        using bl::httpclient::impersonation::FidelityReportParts;
        using bl::httpclient::impersonation::KnobSource;
        using bl::httpclient::impersonation::KnobStatus;

        /*
         * The deviations whose text the session or the connection adds, as the report words them
         */

        inline auto fallbackDeviation() -> std::string
        {
            return "http2: the connection fell back to HTTP/1.1, so the profile's HTTP/2 layer was not used";
        }

        inline auto replacedLayerDeviation() -> std::string
        {
            return
                "headers: the header layer is not the profile's, which profile( HeaderProfile ) replaced, so the "
                "profile's own header deviations are not listed";
        }

        inline auto contentLengthDeviation() -> std::string
        {
            return
                "headers: content-length goes where the driver sets it - in the caller's own field, or last - since "
                "the header layer does not place it (the L7-F note's Q8)";
        }

        inline auto missingZeroDeviation() -> std::string
        {
            return
                "headers: a POST or PUT without a body goes out without content-length: 0, which browsers send, since "
                "the header layer has no place for it";
        }

        /**
         * @brief A streamed body goes over HTTP/2 alone, on a connection of its own, which offers nothing else
         */

        inline auto streamingKeyDeviation() -> std::string
        {
            return
                "tls: the ALPN offer left out http/1.1, which the profile lists: the session narrows a profile's offer "
                "to its own (the L7-F note's Q3 (B)), and to h2 alone on the key a streaming body takes (F11)";
        }

        inline auto hostDeviation() -> std::string
        {
            return
                "headers: over HTTP/1.1, Host goes first, where the driver puts it, since the header layer has no "
                "host marker (the L7-F note, 3.5)";
        }

        inline auto fetchSiteDeviation() -> std::string
        {
            return
                "headers: sec-fetch-site is the session's, computed from the request's initiator over its redirect "
                "chain as Fetch Metadata 2.3 computes it, and same-site only where the caller declared it, since "
                "without a public suffix list same-site cannot be told from cross-site (the L7-F note, 3.10)";
        }

        inline auto languagesDeviation(
            SAA_in      const std::size_t                                       languages,
            SAA_in      const std::size_t                                       steps
            )
            -> std::string
        {
            return
                "headers: accept-language renders " + std::to_string( languages ) + " languages on a ladder of " +
                std::to_string( steps ) + ", and each past its end gets its last step again, which is Chromium's "
                "rule and not necessarily this family's: the ladder is exact only at the counts its source "
                "recorded (the L7-F note, 3.8)";
        }

        inline auto pushDeviation() -> std::string
        {
            return
                "http2: SETTINGS_ENABLE_PUSH = 0 goes out after the profile's SETTINGS, which leave it out: the "
                "session always says it accepts no push (D11)";
        }

        inline auto alpnDeviation( SAA_in const std::string& dropped ) -> std::string
        {
            return
                "tls: the ALPN offer left out " + dropped + ", which the profile lists: the session narrows a "
                "profile's offer to its own (the L7-F note's Q3 (B)), and to h2 alone on the key a streaming body "
                "takes (F11)";
        }

        inline bool contains(
            SAA_in      const std::string&                                      text,
            SAA_in      const std::string&                                      part
            )
        {
            return std::string::npos != text.find( part );
        }

        inline auto withAppended(
            SAA_in      std::vector< std::string >                              items,
            SAA_in      const std::vector< std::string >&                       more
            )
            -> std::vector< std::string >
        {
            items.insert( items.end(), more.begin(), more.end() );

            return items;
        }

        /**
         * @brief The report a response carries, or null
         */

        inline auto reportOf( SAA_in const bl::httpclient::ClientResponse& response )
            -> bl::om::ObjPtr< FidelityReport >
        {
            bl::om::ObjPtr< FidelityReport > report;

            if( response.impersonationReport() )
            {
                report = bl::om::tryQI< FidelityReport >( response.impersonationReport() );
            }

            return report;
        }

        inline auto requireReportOf( SAA_in const bl::om::ObjPtr< bl::httpclient::ClientRequestTask >& task )
            -> bl::om::ObjPtr< FidelityReport >
        {
            UTF_REQUIRE_EQUAL( task -> response().status(), 200U );

            auto report = reportOf( task -> response() );

            UTF_REQUIRE( report );

            return report;
        }

        /**
         * @brief A knob as this file writes it: its layer and name, its status and its source
         */

        inline auto knobLine( SAA_in const FidelityKnob& knob ) -> std::string
        {
            std::string status;

            switch( knob.status.value() )
            {
                case KnobStatus::Honored:
                    status = "Honored";
                    break;

                case KnobStatus::Approximated:
                    status = "Approximated";
                    break;

                case KnobStatus::Unsupported:
                    status = "Unsupported";
                    break;
            }

            return
                knob.layer + "." + knob.name + ": " + status + ", " +
                ( KnobSource::ReadBack == knob.source.value() ? "read back" : "by rule" ) + "\n";
        }

        inline auto knobsText( SAA_in const std::vector< FidelityKnob >& knobs ) -> std::string
        {
            std::string text;

            for( const auto& knob : knobs )
            {
                text += knobLine( knob );
            }

            return text;
        }

        inline auto knobOf(
            SAA_in      const FidelityReportParts&                              parts,
            SAA_in      const std::string&                                      layerAndName
            )
            -> FidelityKnob
        {
            for( const auto& knob : parts.knobs )
            {
                if( knob.layer + "." + knob.name == layerAndName )
                {
                    return knob;
                }
            }

            UTF_FAIL( "the report has no knob " + layerAndName );

            return FidelityKnob();
        }

        inline bool hasExtension(
            SAA_in      const bl::httpclient::impersonation::TlsClientHelloInfo& hello,
            SAA_in      const std::uint16_t                                     code
            )
        {
            return hello.extensions.end() != std::find( hello.extensions.begin(), hello.extensions.end(), code );
        }

        /**
         * @brief The SHA-1 schemes a profile names, which security level 2 keeps off the wire (D4)
         */

        inline auto sha1SchemesOf( SAA_in const bl::httpclient::impersonation::BrowserProfile& profile )
            -> std::vector< std::string >
        {
            std::vector< std::string > names;

            for( const auto& name : profile.tls.signatureAlgorithms )
            {
                if( "ecdsa_sha1" == name || "rsa_pkcs1_sha1" == name )
                {
                    names.push_back( name );
                }
            }

            return names;
        }

        /**
         * @brief Code points by the oracle table's names (utests/baselib/TlsRegistryNames.h) - GREASE
         * left out, as it carries no knob, and a code point the table does not know kept as its
         * number, so that a comparison fails naming it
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
                const bool isGrease = ( code & 0x0F0FU ) == 0x0A0AU && ( code >> 8 ) == ( code & 0xFFU );

                if( isGrease )
                {
                    continue;
                }

                const auto name = nameOf( code );

                names.push_back( name.empty() ? "code " + std::to_string( code ) : name );
            }

            return names;
        }

        /**
         * @brief The hello's TLS 1.3 suites or its others, by name - the two signalling suites,
         * 0x00ff and 0x5600, left out, as they carry no knob
         */

        inline auto suitesOf(
            SAA_in      const bl::httpclient::impersonation::TlsClientHelloInfo& hello,
            SAA_in      const bool                                              isTls13
            )
            -> std::vector< std::string >
        {
            std::vector< std::uint16_t > codes;

            for( const auto code : hello.cipherSuites )
            {
                if( 0x00FFU == code || 0x5600U == code )
                {
                    continue;
                }

                if( ( 0x1300U == ( code & 0xFF00U ) ) == isTls13 )
                {
                    codes.push_back( code );
                }
            }

            return namedAs( codes, &tlsregistry::cipherSuiteName );
        }

        /**
         * @brief Design 6.3's rows the build cannot do, in every report - and ECH
         */

        inline auto unsupportedKnobs() -> std::string
        {
            return
                "tls.ecPointFormats: Unsupported, by rule\n"
                "tls.certificateCompression: Unsupported, by rule\n"
                "tls.grease: Unsupported, by rule\n"
                "tls.extensionOrder: Unsupported, by rule\n"
                "tls.alps: Unsupported, by rule\n"
                "tls.delegatedCredentials: Unsupported, by rule\n"
                "tls.recordSizeLimit: Unsupported, by rule\n"
                "tls.encryptedClientHello: Unsupported, by rule\n";
        }

        /**
         * @brief The HTTP/2 knobs the fingerprint's parts do not carry, stated by the session's rule
         */

        inline auto ruleHttp2Knobs() -> std::string
        {
            return
                "http2.windowUpdateThreshold: Honored, by rule\n"
                "http2.hpackEncoderTableSize: Honored, by rule\n"
                "http2.hpackIndexingPolicy: Honored, by rule\n"
                "http2.hpackSensitiveFields: Honored, by rule\n"
                "http2.hpackPseudoHeaders: Honored, by rule\n"
                "http2.cookieCrumbling: Honored, by rule\n"
                "http2.livenessCheck: Honored, by rule\n";
        }

        /**
         * @brief The knob table a report should carry for a profile, over HTTP/2 or not - each list
         * and each switch read against the hello the peer received
         *
         * A list is Honored where the oracle table's names for the hello's code points are the
         * profile's names, in its order. A ticket sent as asked rests on D22, advertised and never
         * resumed, which no byte shows; every other switch is Honored where the hello carries it
         * as asked
         */

        inline auto expectedKnobs(
            SAA_in      const bl::httpclient::impersonation::BrowserProfile&    profile,
            SAA_in      const bl::httpclient::impersonation::TlsClientHelloInfo& hello,
            SAA_in      const bool                                              isHttp2
            )
            -> std::string
        {
            const auto listLine = [](
                SAA_in  const std::string&                                      name,
                SAA_in  const std::vector< std::string >&                       asked,
                SAA_in  const std::vector< std::string >&                       sent
                )
                -> std::string
            {
                return "tls." + name + ": " + ( asked == sent ? "Honored" : "Approximated" ) + ", read back\n";
            };

            const auto switchLine = [ &hello ](
                SAA_in  const std::string&                                      name,
                SAA_in  const bool                                              isAsked,
                SAA_in  const std::uint16_t                                     extension
                )
                -> std::string
            {
                const bool isSent = hasExtension( hello, extension );

                return "tls." + name + ": " + ( isAsked == isSent ? "Honored" : "Approximated" ) + ", read back\n";
            };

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

            std::string text;

            text += listLine( "cipherSuitesTls13", profile.tls.cipherSuitesTls13, suitesOf( hello, true /* isTls13 */ ) );
            text += listLine( "cipherSuitesTls12", profile.tls.cipherSuitesTls12, suitesOf( hello, false /* isTls13 */ ) );
            text += listLine( "groups", groups, namedAs( hello.supportedGroups, &tlsregistry::groupName ) );
            text += listLine( "keyShares", shares, namedAs( hello.keyShareGroups, &tlsregistry::groupName ) );
            text += listLine(
                "signatureAlgorithms",
                profile.tls.signatureAlgorithms,
                namedAs( hello.signatureAlgorithms, &tlsregistry::signatureAlgorithmName )
                );

            /*
             * A profile which names no ALPN list keeps the session's offer (the L7-F note, 3.4)
             */

            text +=
                profile.tls.alpnProtocols.empty() ?
                    std::string( "tls.alpnProtocols: Honored, read back\n" ) :
                    listLine( "alpnProtocols", profile.tls.alpnProtocols, hello.alpnProtocols );

            if( profile.tls.sessionTicket.value() && hasExtension( hello, 0x0023U ) )
            {
                text += "tls.sessionTicket: Approximated, by rule\n";
            }
            else
            {
                text += switchLine( "sessionTicket", profile.tls.sessionTicket.value(), 0x0023U );
            }

            text += switchLine( "statusRequest", profile.tls.statusRequest.value(), 0x0005U );
            text += switchLine( "signedCertificateTimestamp", profile.tls.signedCertificateTimestamp.value(), 0x0012U );
            text += switchLine( "padding", profile.tls.padding.value(), 0x0015U );
            text += switchLine( "encryptThenMac", profile.tls.encryptThenMac.value(), 0x0016U );

            text += unsupportedKnobs();

            if( isHttp2 )
            {
                text += "http2.settings: Honored, read back\n";
                text += "http2.connectionWindowUpdateIncrement: Honored, read back\n";
                text += "http2.idleStreamPriorities: Honored, read back\n";
                text += "http2.headersPriority: Honored, read back\n";
                text += "http2.pseudoHeaderOrder: Honored, read back\n";
                text += ruleHttp2Knobs();
            }

            text += "headers.layer: Honored, by rule\n";

            return text;
        }

        /**
         * @brief Everything a report's parts say as text, for a search across all of it
         */

        inline auto allTextOf( SAA_in const FidelityReportParts& parts ) -> std::string
        {
            std::string text;

            text += parts.profileId + "\n" + parts.profileFamily + "\n" + parts.backend + "\n";
            text += parts.tlsVersion + "\n" + parts.tlsCipher + "\n" + parts.tlsUnread + "\n";
            text += parts.ja3 + "\n" + parts.ja3Hash + "\n" + parts.ja4 + "\n";
            text += parts.http2Fingerprint + "\n" + parts.http2Unread + "\n" + parts.acceptEncoding + "\n";
            text += joined( parts.hello.alpnProtocols, "\n" ) + "\n";

            for( const auto& knob : parts.knobs )
            {
                text += knob.layer + "\n" + knob.name + "\n" + knob.detail + "\n";
            }

            return text + joined( parts.deviations, "\n" );
        }

        /**
         * @brief A content decoder for a coding the profile names, so that the session advertises
         * it; no case here ever gets a body coded in it, so it is never made
         */

        template
        <
            typename E = void
        >
        class UnusedDecoderT : public bl::httpclient::ContentDecoder
        {
            BL_DECLARE_OBJECT_IMPL_ONEIFACE( UnusedDecoderT, bl::httpclient::ContentDecoder )
            BL_CTR_DEFAULT( UnusedDecoderT, protected )

        public:

            virtual const std::string& contentCoding() const NOEXCEPT OVERRIDE
            {
                return g_coding;
            }

            virtual void write(
                SAA_in          const bl::om::ObjPtr< bl::data::DataBlock >&    /* input */,
                SAA_in          const bl::httpclient::decoder_output_callback_t& /* output */
                ) OVERRIDE
            {
                BL_THROW( bl::UnexpectedException(), BL_MSG() << "No case here gets a body coded in br" );
            }

            virtual void finish( SAA_in const bl::httpclient::decoder_output_callback_t& /* output */ ) OVERRIDE
            {
                BL_THROW( bl::UnexpectedException(), BL_MSG() << "No case here gets a body coded in br" );
            }

            static const std::string                                            g_coding;
        };

        BL_DEFINE_STATIC_CONST_STRING( UnusedDecoderT, g_coding ) = "br";

        typedef bl::om::ObjectImpl< UnusedDecoderT<> >                          UnusedDecoder;

        /**
         * @brief What the line logger saw: each line's text, from any thread
         */

        class LogLines
        {
            BL_NO_COPY_OR_MOVE( LogLines )

        public:

            LogLines()
            {
            }

            auto logger() -> bl::Logging::line_logger_t
            {
                return [ this ](
                    SAA_in      const std::string&                              /* prefix */,
                    SAA_in      const std::string&                              text,
                    SAA_in      const bool                                      /* enableTimestamp */,
                    SAA_in      const bl::Logging::Level                        /* level */
                    )
                    -> void
                {
                    BL_MUTEX_GUARD( m_lock );

                    m_lines.push_back( text );
                };
            }

            auto lines() const -> std::vector< std::string >
            {
                BL_MUTEX_GUARD( m_lock );

                return m_lines;
            }

            /**
             * @brief The report lines the log has written for a profile id
             */

            auto reportLinesOf( SAA_in const std::string& profileId ) const -> std::vector< std::string >
            {
                std::vector< std::string > found;

                for( const auto& line : lines() )
                {
                    if(
                        0U == line.find( "The first fidelity report of a browser profile on this TLS backend:\n" ) &&
                        contains( line, "\nbrowser profile " + profileId + ", family " )
                        )
                    {
                        found.push_back( line );
                    }
                }

                return found;
            }

        private:

            mutable bl::os::mutex                                               m_lock;
            std::vector< std::string >                                          m_lines;
        };

        inline bool isInAny(
            SAA_in      const std::vector< std::string >&                       lines,
            SAA_in      const std::string&                                      part
            )
        {
            for( const auto& line : lines )
            {
                if( contains( line, part ) )
                {
                    return true;
                }
            }

            return false;
        }

        /**
         * @brief A built-in profile under an id of the case's own, so that its line at trace level is
         * the case's to see: the log is once per profile id and backend, process wide
         */

        inline auto suppliedProfile(
            SAA_in      const std::string&                                      family,
            SAA_in      const std::string&                                      id
            )
            -> bl::httpclient::impersonation::BrowserProfile
        {
            auto profile = bl::httpclient::impersonation::BrowserProfiles::get( family );

            profile.id = id;

            return profile;
        }

        inline auto makeTask(
            SAA_in      const bl::om::ObjPtr< sessiontls::TlsSessionImpl >&    session,
            SAA_in      const bl::httpclient::ClientRequest&                    request
            )
            -> bl::om::ObjPtr< bl::httpclient::ClientRequestTask >
        {
            return session -> createRequestTask( request );
        }

        inline void runTask( SAA_in const bl::om::ObjPtr< bl::httpclient::ClientRequestTask >& task )
        {
            const auto asTask = bl::om::qi< bl::tasks::Task >( task );

            sessiontls::runSessionTask( asTask );
            sessiontls::requireTaskSucceeded( asTask );
        }

        /**
         * @brief Each built-in profile's report, at a peer which received what it describes
         */

        inline void requireReportsWhatWasSent( SAA_in const std::string& family )
        {
            using namespace bl;
            using namespace utest::sessionprofile;

            const auto profile = httpclient::impersonation::BrowserProfiles::get( family );

            httpclient::ClientSessionConfig config;

            /*
             * Strict, so that accept-encoding goes out as the profile writes it and the request
             * adds no deviation of its own (the next case is the one about it)
             */

            config.isStrictContentEncoding = true;

            WirePeer peer( std::vector< std::string >{ "h2", "http/1.1" } );

            const auto session = sessiontls::makeSession( config );

            BL_SCOPE_EXIT_WARN_ON_FAILURE(
                {
                    session -> dispose();
                },
                "utest::fidelityreport::requireReportsWhatWasSent"
                );

            session -> profile( profile );

            const auto task = sessiontls::runRequest( session, sessiontls::makeRequest( peer.port(), "/report" ) );

            UTF_REQUIRE_EQUAL( task -> response().negotiatedAlpn(), "h2" );

            waitForAnsweredOf( peer, 1U );

            const auto connections = peer.connections();

            UTF_REQUIRE_EQUAL( connections.size(), 1U );

            const auto& connection = connections[ 0U ];
            const auto hello = parseHello( connection );

            const auto report = requireReportOf( task );
            const auto& parts = report -> parts();

            /*
             * WHO SENT IT: the profile and the backend which built the ClientHello
             */

            UTF_REQUIRE_EQUAL( parts.profileId, profile.id );
            UTF_REQUIRE_EQUAL( parts.profileFamily, profile.family );
            UTF_REQUIRE( parts.grade.value() == profile.grade.value() );
            UTF_REQUIRE_EQUAL( parts.backend, std::string( ::OpenSSL_version( OPENSSL_VERSION ) ) );
            UTF_REQUIRE_EQUAL( parts.tlsVersion, "TLSv1.3" );
            UTF_REQUIRE( ! parts.tlsCipher.empty() );

            /*
             * THE TLS FINGERPRINTS, as the peer computes them from the hello it read
             */

            const auto atPeer = httpclient::impersonation::TlsClientHello::computeFingerprint( connection.clientHello );

            UTF_REQUIRE( parts.isTlsFingerprintRead.value() );
            UTF_REQUIRE_EQUAL( parts.tlsUnread, "" );
            UTF_REQUIRE_EQUAL( parts.ja3, atPeer.ja3 );
            UTF_REQUIRE_EQUAL( parts.ja3Hash, atPeer.ja3Hash );
            UTF_REQUIRE_EQUAL( parts.ja4, atPeer.ja4 );
            UTF_REQUIRE_EQUAL( joined( parts.hello.alpnProtocols ), joined( hello.alpnProtocols ) );

            /*
             * THE HTTP/2 FINGERPRINT, as L7-D's reader takes it of the opening the peer read
             */

            UTF_REQUIRE( parts.isHttp2FingerprintRead.value() );
            UTF_REQUIRE_EQUAL( parts.http2Unread, "" );
            UTF_REQUIRE_EQUAL(
                parts.http2Fingerprint,
                http2::Http2Fingerprint::render( http2::Http2Fingerprint::parse( openingOf( connection ) ) )
                );

            /*
             * THE KNOB TABLE, its TLS lists read back. Firefox and Safari name SHA-1 schemes, which
             * security level 2 keeps off the wire - two and one - and their own deviations call
             * them named but not sent
             */

            UTF_REQUIRE_EQUAL( knobsText( parts.knobs ), expectedKnobs( profile, hello, true /* isHttp2 */ ) );

            const auto sha1 = sha1SchemesOf( profile );

            UTF_REQUIRE_EQUAL( sha1.size(), "firefox" == family ? 2U : ( "safari" == family ? 1U : 0U ) );

            for( const auto code : hello.signatureAlgorithms )
            {
                const auto name = tlsregistry::signatureAlgorithmName( code );

                UTF_REQUIRE( sha1.end() == std::find( sha1.begin(), sha1.end(), name ) );
            }

            if( ! sha1.empty() )
            {
                UTF_REQUIRE_EQUAL(
                    knobOf( parts, "tls.signatureAlgorithms" ).detail,
                    "named but not sent: " + joined( sha1 ) + ": security level 2 keeps SHA-1 out (D4)"
                    );

                bool isNamedByTheProfile = false;

                for( const auto& deviation : profile.deviations )
                {
                    if( contains( deviation, "named but not sent" ) && contains( deviation, sha1.back() ) )
                    {
                        isNamedByTheProfile = true;
                    }
                }

                UTF_REQUIRE( isNamedByTheProfile );
            }

            /*
             * THE DEVIATIONS: the profile's own, and nothing else on this connection and request
             */

            UTF_REQUIRE_EQUAL( joined( parts.deviations, "\n" ), joined( profile.deviations, "\n" ) );

            UTF_REQUIRE( parts.isAcceptEncodingSent.value() );
            UTF_REQUIRE_EQUAL( parts.acceptEncoding, joined( profile.headers.acceptEncoding ) );

            /*
             * THE TEXT names the fingerprints' parts
             */

            const auto text = report -> render();

            UTF_REQUIRE( contains( text, "ja4 " + parts.ja4 ) );
            UTF_REQUIRE( contains( text, "http2: " + parts.http2Fingerprint + " " ) );

            /*
             * Computed once, and the same on every read
             */

            UTF_REQUIRE( &report -> parts() == &parts );

            UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
        }

    } // fidelityreport

} // utest

UTF_AUTO_TEST_CASE( FidelityReport_ChromeReportsWhatWasSentTests )
{
    utest::fidelityreport::requireReportsWhatWasSent( "chrome" );
}

UTF_AUTO_TEST_CASE( FidelityReport_EdgeReportsWhatWasSentTests )
{
    utest::fidelityreport::requireReportsWhatWasSent( "edge" );
}

UTF_AUTO_TEST_CASE( FidelityReport_FirefoxReportsWhatWasSentTests )
{
    utest::fidelityreport::requireReportsWhatWasSent( "firefox" );
}

UTF_AUTO_TEST_CASE( FidelityReport_SafariReportsWhatWasSentTests )
{
    utest::fidelityreport::requireReportsWhatWasSent( "safari" );
}

/************************************************************************
 * The accept-encoding sent, with no decoder registered and with one (F17)
 */

UTF_AUTO_TEST_CASE( FidelityReport_TheAcceptEncodingIsTheOneSentTests )
{
    using namespace bl;
    using namespace utest::fidelityreport;
    using namespace utest::sessionprofile;

    const auto profile = httpclient::impersonation::BrowserProfiles::get( "chrome" );
    const auto listed = joined( profile.headers.acceptEncoding );

    UTF_REQUIRE_EQUAL( listed, "gzip, deflate, br, zstd" );

    WirePeer peer( std::vector< std::string >{ "h2", "http/1.1" } );

    /*
     * Not strict: the session advertises the profile's codings it has a decoder for (design 6.5)
     */

    const auto session = utest::sessiontls::makeSession();

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "FidelityReport_TheAcceptEncodingIsTheOneSentTests"
        );

    session -> profile( profile );

    const auto noDecoder = utest::sessiontls::runRequest(
        session,
        utest::sessiontls::makeRequest( peer.port(), "/no-decoder" )
        );

    session -> decoders().registerDecoder(
        UnusedDecoderT<>::g_coding,
        []() -> om::ObjPtr< httpclient::ContentDecoder >
        {
            return om::qi< httpclient::ContentDecoder >( UnusedDecoder::createInstance() );
        }
        );

    const auto oneDecoder = utest::sessiontls::runRequest(
        session,
        utest::sessiontls::makeRequest( peer.port(), "/one-decoder" )
        );

    waitForAnsweredOf( peer, 2U );

    const auto connections = peer.connections();

    UTF_REQUIRE_EQUAL( connections.size(), 1U );

    const auto fields = fieldsOf( connections[ 0U ] );

    UTF_REQUIRE_EQUAL( fields.size(), 2U );

    /*
     * With none registered the field is left out (D9), and the report says it was not sent
     */

    UTF_REQUIRE( ! hasField( fields[ 0U ], "accept-encoding" ) );

    {
        const auto& parts = requireReportOf( noDecoder ) -> parts();

        UTF_REQUIRE( ! parts.isAcceptEncodingSent.value() );
        UTF_REQUIRE_EQUAL( parts.acceptEncoding, "" );

        UTF_REQUIRE_EQUAL(
            joined( parts.deviations, "\n" ),
            joined(
                withAppended(
                    profile.deviations,
                    std::vector< std::string >
                    {
                        "headers: accept-encoding is not sent, where the header layer lists " + listed + ": the "
                        "session advertises only the codings it has a decoder for, and it has none of these "
                        "(design 6.5, D9)"
                    }
                    ),
                "\n"
                )
            );
    }

    /*
     * With one registered it is that one, as sent
     */

    UTF_REQUIRE_EQUAL( valueOf( fields[ 1U ], "accept-encoding" ), "br" );

    {
        const auto& parts = requireReportOf( oneDecoder ) -> parts();

        UTF_REQUIRE( parts.isAcceptEncodingSent.value() );
        UTF_REQUIRE_EQUAL( parts.acceptEncoding, "br" );

        UTF_REQUIRE_EQUAL(
            joined( parts.deviations, "\n" ),
            joined(
                withAppended(
                    profile.deviations,
                    std::vector< std::string >
                    {
                        "headers: accept-encoding is br, where the header layer lists " + listed + ": the "
                        "session advertises only the codings it has a decoder for (design 6.5)"
                    }
                    ),
                "\n"
                )
            );
    }

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
}

/************************************************************************
 * The HTTP/1.1 fallback: the TLS half alone, and the HTTP/1.1 driver's own positions
 */

UTF_AUTO_TEST_CASE( FidelityReport_TheHttp11FallbackHasNoHttp2LayerTests )
{
    using namespace bl;
    using namespace utest::fidelityreport;
    using namespace utest::sessionprofile;

    const auto profile = httpclient::impersonation::BrowserProfiles::get( "chrome" );

    /*
     * A profile whose navigation kind has no host marker and no place for the length of a body, so that
     * over HTTP/1.1 the driver puts both where it does without a profile
     */

    auto unmarked = suppliedProfile( "chrome", "fidelity-report-no-host-marker" );

    {
        auto& defaults = unmarked.headers.byRequestKind[ httpclient::HttpRequestKind::Navigation ].defaultHeaders;

        const auto before = defaults.size();

        defaults.erase(
            std::remove_if(
                defaults.begin(),
                defaults.end(),
                []( SAA_in const httpclient::ProfileHeader& header ) -> bool
                {
                    return "host" == header.name || "content-length" == header.name;
                }
                ),
            defaults.end()
            );

        UTF_REQUIRE_EQUAL( defaults.size() + 3U, before );
    }

    httpclient::ClientSessionConfig config;

    config.isStrictContentEncoding = true;

    /*
     * The peer selects http/1.1 from the profile's h2 and http/1.1, so the connection falls back
     */

    WirePeer peer( std::vector< std::string >{ "http/1.1" } );

    const auto session = utest::sessiontls::makeSession( config );

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "FidelityReport_TheHttp11FallbackHasNoHttp2LayerTests"
        );

    session -> profile( profile );

    const auto get = utest::sessiontls::runRequest( session, utest::sessiontls::makeRequest( peer.port(), "/get" ) );

    UTF_REQUIRE_EQUAL( get -> response().negotiatedAlpn(), "http/1.1" );

    waitForAnsweredOf( peer, 1U );

    const auto connections = peer.connections();

    UTF_REQUIRE( ! connections.empty() );

    {
        const auto& parts = requireReportOf( get ) -> parts();

        /*
         * The TLS half is the HTTP/1.1 driver's record of its stream, and it is read back
         */

        UTF_REQUIRE( parts.isTlsFingerprintRead.value() );
        UTF_REQUIRE_EQUAL(
            parts.ja4,
            httpclient::impersonation::TlsClientHello::computeFingerprint( connections.back().clientHello ).ja4
            );

        UTF_REQUIRE( ! parts.isHttp2FingerprintRead.value() );
        UTF_REQUIRE_EQUAL( parts.http2Unread, "the connection fell back to HTTP/1.1, so there was no HTTP/2 opening" );

        UTF_REQUIRE_EQUAL(
            knobsText( parts.knobs ),
            expectedKnobs( profile, parseHello( connections.back() ), false /* isHttp2 */ )
            );

        UTF_REQUIRE_EQUAL(
            joined( parts.deviations, "\n" ),
            joined( withAppended( profile.deviations, std::vector< std::string >{ fallbackDeviation() } ), "\n" )
            );

        UTF_REQUIRE( contains( requireReportOf( get ) -> render(), "http2: fingerprint not available - " ) );
    }

    /*
     * A header layer with no host marker: the driver's Host, last
     */

    session -> profile( unmarked );

    auto unmarkedRequest = utest::sessiontls::makeRequest( peer.port(), "/get-unmarked" );

    unmarkedRequest.kind( httpclient::HttpRequestKind::Navigation );

    const auto unmarkedGet = utest::sessiontls::runRequest( session, unmarkedRequest );

    {
        const auto& parts = requireReportOf( unmarkedGet ) -> parts();

        UTF_REQUIRE_EQUAL( parts.profileId, "fidelity-report-no-host-marker" );

        UTF_REQUIRE_EQUAL(
            joined( parts.deviations, "\n" ),
            joined(
                withAppended( unmarked.deviations, std::vector< std::string >{ fallbackDeviation(), hostDeviation() } ),
                "\n"
                )
            );
    }

    /*
     * A body, and so a Content-Length: at the driver's position where the profile has no place for it, and
     * at the browser's where it has one, which is no deviation
     */

    const auto block = data::DataBlock::createInstance( 5U );

    std::memcpy( block -> pv(), "fives", 5U );

    block -> setSize( 5U );

    const auto deviationsOfAPost = [ & ]( SAA_in const httpclient::HttpRequestKind kind ) -> std::string
    {
        auto post = utest::sessiontls::makeRequest( peer.port(), "/post", "POST" );

        post.kind( kind );
        post.body( om::ObjPtrCopyable< data::DataBlock >( block ) );

        const auto posted = utest::sessiontls::runRequest( session, post );

        return joined( requireReportOf( posted ) -> parts().deviations, "\n" );
    };

    UTF_REQUIRE_EQUAL(
        deviationsOfAPost( httpclient::HttpRequestKind::Navigation ),
        joined(
            withAppended(
                unmarked.deviations,
                std::vector< std::string >{ fallbackDeviation(), contentLengthDeviation(), hostDeviation() }
                ),
            "\n"
            )
        );

    session -> profile( profile );

    for( const auto kind : { httpclient::HttpRequestKind::Navigation, httpclient::HttpRequestKind::Fetch } )
    {
        UTF_REQUIRE_EQUAL(
            deviationsOfAPost( kind ),
            joined( withAppended( profile.deviations, std::vector< std::string >{ fallbackDeviation() } ), "\n" )
            );
    }

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
}

/************************************************************************
 * A refusal by the reader reads "not available", and the response is untouched
 */

UTF_AUTO_TEST_CASE( FidelityReport_ARefusedOpeningReadsNotAvailableTests )
{
    using namespace bl;
    using namespace utest::fidelityreport;
    using namespace utest::sessionprofile;

    const auto profile = httpclient::impersonation::BrowserProfiles::get( "chrome" );

    httpclient::ClientSessionConfig config;

    config.isStrictContentEncoding = true;

    WirePeer peer( std::vector< std::string >{ "h2", "http/1.1" } );

    const auto session = utest::sessiontls::makeSession( config );

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "FidelityReport_ARefusedOpeningReadsNotAvailableTests"
        );

    session -> profile( profile );

    /*
     * A first header block which decodes to more than the reader's 64 KB while its bytes stay
     * under the capture's bound, in one frame, which is what the note's 6 asks of this case. Both
     * sizes are checked at the wire below
     */

    auto request = utest::sessiontls::makeRequest( peer.port(), "/refused" );

    /*
     * A page load, whose list keeps repeated fields apart. A fetch joins them, as Chromium does, and then
     * the block would take more than one frame
     */

    request.kind( httpclient::HttpRequestKind::Navigation );

    const std::string filler( 3000U, 'a' );

    for( std::size_t i = 0U; i < 30U; ++i )
    {
        request.headers().append( std::string( "x-fidelity-filler" ), cpp::copy( filler ) );
    }

    const auto task = utest::sessiontls::runRequest( session, request );

    UTF_REQUIRE_EQUAL( task -> response().negotiatedAlpn(), "h2" );

    waitForAnsweredOf( peer, 1U );

    const auto connections = peer.connections();

    UTF_REQUIRE_EQUAL( connections.size(), 1U );

    const auto opening = openingOf( connections[ 0U ] );

    UTF_REQUIRE( opening.size() < static_cast< std::size_t >( httpclient::ConnectionOpening::MAX_HTTP2_OPENING_SIZE ) );

    const auto fields = fieldsOf( connections[ 0U ] );

    UTF_REQUIRE_EQUAL( fields.size(), 1U );

    std::size_t decoded = 0U;

    for( const auto& field : fields[ 0U ] )
    {
        decoded += field.first.size() + field.second.size();
    }

    UTF_REQUIRE( decoded > 64U * 1024U );

    const auto report = requireReportOf( task );
    const auto& parts = report -> parts();

    UTF_REQUIRE( parts.isTlsFingerprintRead.value() );
    UTF_REQUIRE( ! parts.isHttp2FingerprintRead.value() );
    UTF_REQUIRE_EQUAL( parts.http2Fingerprint, "" );
    UTF_REQUIRE_EQUAL(
        parts.http2Unread,
        "The HTTP/2 fingerprint cannot be taken - the opening's first header block decodes to more than 65536 "
        "octets"
        );

    /*
     * No knob is read back from an opening the reader refused; what the parts do not carry is
     * stated by rule all the same
     */

    std::string http2Knobs;

    for( const auto& knob : parts.knobs )
    {
        if( "http2" == knob.layer )
        {
            http2Knobs += knobLine( knob );
        }
    }

    UTF_REQUIRE_EQUAL( http2Knobs, ruleHttp2Knobs() );

    UTF_REQUIRE( contains( report -> render(), "http2: fingerprint not available - The HTTP/2 fingerprint cannot be taken" ) );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
}

/************************************************************************
 * The profile is the request's: a request reports the profile it was planned under, and a header
 * layer replaced by profile( HeaderProfile ) is reported as replaced
 */

UTF_AUTO_TEST_CASE( FidelityReport_TheProfileIsTheRequestsOwnTests )
{
    using namespace bl;
    using namespace utest::fidelityreport;
    using namespace utest::sessionprofile;

    const auto chrome = httpclient::impersonation::BrowserProfiles::get( "chrome" );
    const auto firefox = httpclient::impersonation::BrowserProfiles::get( "firefox" );

    httpclient::ClientSessionConfig config;

    config.isStrictContentEncoding = true;

    WirePeer peer( std::vector< std::string >{ "h2", "http/1.1" } );

    const auto session = utest::sessiontls::makeSession( config );

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "FidelityReport_TheProfileIsTheRequestsOwnTests"
        );

    /*
     * Both requests are planned before either runs, the first under Chrome and the second under
     * Firefox: the first runs after the session has moved on, and still reports Chrome
     */

    session -> profile( chrome );

    const auto underChrome = makeTask( session, utest::sessiontls::makeRequest( peer.port(), "/under-chrome" ) );

    session -> profile( firefox );

    const auto underFirefox = makeTask( session, utest::sessiontls::makeRequest( peer.port(), "/under-firefox" ) );

    runTask( underChrome );
    runTask( underFirefox );

    waitForAnsweredOf( peer, 2U );

    const auto connections = peer.connections();

    UTF_REQUIRE_EQUAL( connections.size(), 2U );

    std::vector< std::string > ja4s;

    for( const auto& connection : connections )
    {
        ja4s.push_back( httpclient::impersonation::TlsClientHello::computeFingerprint( connection.clientHello ).ja4 );
    }

    UTF_REQUIRE( ja4s[ 0U ] != ja4s[ 1U ] );

    const auto& chromeParts = requireReportOf( underChrome ) -> parts();
    const auto& firefoxParts = requireReportOf( underFirefox ) -> parts();

    UTF_REQUIRE_EQUAL( chromeParts.profileId, chrome.id );
    UTF_REQUIRE_EQUAL( firefoxParts.profileId, firefox.id );

    UTF_REQUIRE( ja4s.end() != std::find( ja4s.begin(), ja4s.end(), chromeParts.ja4 ) );
    UTF_REQUIRE( ja4s.end() != std::find( ja4s.begin(), ja4s.end(), firefoxParts.ja4 ) );
    UTF_REQUIRE( chromeParts.ja4 != firefoxParts.ja4 );

    UTF_REQUIRE_EQUAL( joined( chromeParts.deviations, "\n" ), joined( chrome.deviations, "\n" ) );
    UTF_REQUIRE_EQUAL( joined( firefoxParts.deviations, "\n" ), joined( firefox.deviations, "\n" ) );

    /*
     * Firefox's TLS and HTTP/2 layers stay when the header layer is replaced - here by Chrome's -
     * and its own header deviations go with its header layer
     */

    session -> profile( chrome.headers );

    const auto replaced = utest::sessiontls::runRequest(
        session,
        utest::sessiontls::makeRequest( peer.port(), "/replaced" )
        );

    const auto& replacedParts = requireReportOf( replaced ) -> parts();

    UTF_REQUIRE_EQUAL( replacedParts.profileId, firefox.id );
    UTF_REQUIRE_EQUAL( replacedParts.ja4, firefoxParts.ja4 );
    UTF_REQUIRE_EQUAL( knobLine( knobOf( replacedParts, "headers.layer" ) ), "headers.layer: Approximated, by rule\n" );

    std::vector< std::string > expected;

    for( const auto& deviation : firefox.deviations )
    {
        if( 0U != deviation.find( "headers:" ) )
        {
            expected.push_back( deviation );
        }
    }

    UTF_REQUIRE( expected.size() < firefox.deviations.size() );

    expected.push_back( replacedLayerDeviation() );

    UTF_REQUIRE_EQUAL( joined( replacedParts.deviations, "\n" ), joined( expected, "\n" ) );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
}

/************************************************************************
 * render( ) and the log print the fingerprints' parts, and never the opening's bytes - which carry
 * the first request's header block, credentials and all, on every response the connection carries
 */

UTF_AUTO_TEST_CASE( FidelityReport_NeverShowsTheOpeningsBytesTests )
{
    using namespace bl;
    using namespace utest::fidelityreport;
    using namespace utest::sessionprofile;

    /*
     * HPACK Huffman-codes a string only when that is not longer, so a cookie and a token padded
     * with characters whose codes are long go out as their own octets: a leak of the opening's raw
     * bytes then shows them as plainly as a leak of its decoded fields would, and as hex too. The
     * path is Huffman-coded, so its marker catches a decoded leak only
     */

    const std::string padding( "~^{}<>`|~^{}<>`|~^{}<>`|" );

    const std::string cookie( "fidelity=" + padding + "SECRET7c1f" );
    const std::string token( "Bearer " + padding + "SECRET5e2a" );
    const std::string path( "/SECRET-PATH-91d0" );

    const std::vector< std::string > secrets
    {
        "SECRET7c1f", "SECRET5e2a", "SECRET-PATH-91d0",
        "534543524554376331", "534543524554356532"
    };

    const auto profile = suppliedProfile( "chrome", "fidelity-report-secrets" );

    httpclient::ClientSessionConfig config;

    config.isStrictContentEncoding = true;

    LogLines log;

    WirePeer peer( std::vector< std::string >{ "h2", "http/1.1" } );

    std::vector< std::string > rendered;
    std::vector< std::string > reportLines;

    {
        const Logging::LineLoggerPusher pushLogger( log.logger() );
        const Logging::LevelPusher pushLevel( Logging::LL_TRACE, true /* global */ );

        const auto session = utest::sessiontls::makeSession( config );

        BL_SCOPE_EXIT_WARN_ON_FAILURE(
            {
                session -> dispose();
            },
            "FidelityReport_NeverShowsTheOpeningsBytesTests"
            );

        session -> profile( profile );

        auto first = utest::sessiontls::makeRequest( peer.port(), path );

        first.headers().append( std::string( "cookie" ), cpp::copy( cookie ) );
        first.headers().append( std::string( "authorization" ), cpp::copy( token ) );

        const auto firstTask = utest::sessiontls::runRequest( session, first );
        const auto laterTask = utest::sessiontls::runRequest( session, utest::sessiontls::makeRequest( peer.port(), "/later" ) );

        waitForAnsweredOf( peer, 2U );

        const auto connections = peer.connections();

        UTF_REQUIRE_EQUAL( connections.size(), 1U );

        /*
         * The secrets did go out, in the first request's header block, which is the opening
         */

        const auto fields = fieldsOf( connections[ 0U ] );

        UTF_REQUIRE_EQUAL( fields.size(), 2U );
        UTF_REQUIRE( hasField( fields[ 0U ], "authorization", token ) );
        UTF_REQUIRE( hasField( fields[ 0U ], ":path", path ) );
        UTF_REQUIRE_EQUAL( valueOf( fields[ 0U ], "cookie" ), cookie );

        const auto* const headers = firstFrameOf( connections[ 0U ], WirePeer::FRAME_HEADERS );

        UTF_REQUIRE( headers );
        UTF_REQUIRE( contains( headers -> payload, "SECRET7c1f" ) );
        UTF_REQUIRE( contains( headers -> payload, "SECRET5e2a" ) );

        const auto collect = [ &rendered ]( SAA_in const om::ObjPtr< httpclient::ClientRequestTask >& task ) -> void
        {
            const auto report = requireReportOf( task );

            UTF_REQUIRE( report -> parts().isHttp2FingerprintRead.value() );

            rendered.push_back( report -> render() );
            rendered.push_back( allTextOf( report -> parts() ) );
        };

        collect( firstTask );
        collect( laterTask );

        reportLines = log.reportLinesOf( profile.id );
    }

    /*
     * The log wrote this profile's report once, and the search below can see a secret in it: the
     * same secret, logged through the same mechanism into a capture of its own, is found
     */

    UTF_REQUIRE_EQUAL( reportLines.size(), 1U );

    LogLines canary;

    {
        const Logging::LineLoggerPusher pushLogger( canary.logger() );
        const Logging::LevelPusher pushLevel( Logging::LL_DEBUG, true /* global */ );

        BL_LOG(
            Logging::debug(),
            BL_MSG()
                << "canary "
                << secrets[ 0U ]
            );
    }

    UTF_REQUIRE( isInAny( canary.lines(), secrets[ 0U ] ) );

    for( const auto& secret : secrets )
    {
        if( isInAny( rendered, secret ) )
        {
            UTF_FAIL( "a report shows " + secret );
        }

        if( isInAny( reportLines, secret ) )
        {
            UTF_FAIL( "the log shows " + secret );
        }
    }

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
}

/************************************************************************
 * The log: once per profile id and backend, process wide, and only when it is written
 */

UTF_AUTO_TEST_CASE( FidelityReport_TheLogIsOncePerProfileAndBackendTests )
{
    using namespace bl;
    using namespace utest::fidelityreport;
    using namespace utest::sessionprofile;

    const auto first = suppliedProfile( "chrome", "fidelity-report-log-once-a" );
    const auto second = suppliedProfile( "chrome", "fidelity-report-log-once-b" );

    httpclient::ClientSessionConfig config;

    config.isStrictContentEncoding = true;

    LogLines log;

    WirePeer peer( std::vector< std::string >{ "h2", "http/1.1" } );

    const Logging::LineLoggerPusher pushLogger( log.logger() );

    const auto request = [ & ]( SAA_in const om::ObjPtr< utest::sessiontls::TlsSessionImpl >& session ) -> void
    {
        ( void ) requireReportOf( utest::sessiontls::runRequest( session, utest::sessiontls::makeRequest( peer.port() ) ) );
    };

    const auto session = utest::sessiontls::makeSession( config );

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "FidelityReport_TheLogIsOncePerProfileAndBackendTests"
        );

    session -> profile( first );

    /*
     * While trace logging is off nothing is written or marked, so that turning it on later still
     * logs the pair once
     */

    {
        const Logging::LevelPusher pushLevel( Logging::LL_DEBUG, true /* global */ );

        request( session );
    }

    UTF_REQUIRE_EQUAL( log.reportLinesOf( first.id ).size(), 0U );

    {
        const Logging::LevelPusher pushLevel( Logging::LL_TRACE, true /* global */ );

        request( session );
        request( session );

        UTF_REQUIRE_EQUAL( log.reportLinesOf( first.id ).size(), 1U );

        /*
         * Process wide: another session with the same profile id writes no second line
         */

        const auto another = utest::sessiontls::makeSession( config );

        BL_SCOPE_EXIT_WARN_ON_FAILURE(
            {
                another -> dispose();
            },
            "FidelityReport_TheLogIsOncePerProfileAndBackendTests"
            );

        another -> profile( first );

        request( another );

        UTF_REQUIRE_EQUAL( log.reportLinesOf( first.id ).size(), 1U );

        /*
         * Another id is another pair
         */

        session -> profile( second );

        request( session );
        request( session );

        UTF_REQUIRE_EQUAL( log.reportLinesOf( second.id ).size(), 1U );
        UTF_REQUIRE_EQUAL( log.reportLinesOf( first.id ).size(), 1U );
    }

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
}

/************************************************************************
 * A session with no profile sets no report
 */

UTF_AUTO_TEST_CASE( FidelityReport_ASessionWithNoProfileSetsNoReportTests )
{
    using namespace bl;
    using namespace utest::fidelityreport;
    using namespace utest::sessionprofile;

    WirePeer peer( std::vector< std::string >{ "h2", "http/1.1" } );

    const auto session = utest::sessiontls::makeSession();

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "FidelityReport_ASessionWithNoProfileSetsNoReportTests"
        );

    const auto task = utest::sessiontls::runRequest( session, utest::sessiontls::makeRequest( peer.port() ) );

    UTF_REQUIRE_EQUAL( task -> response().status(), 200U );
    UTF_REQUIRE_EQUAL( task -> response().negotiatedAlpn(), "h2" );
    UTF_REQUIRE( ! task -> response().impersonationReport() );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
}

/************************************************************************
 * What the session itself changes is reported: the ALPN offer it narrowed, the SETTINGS entry it
 * appended, padding outside its window, and the stapling an SCT request brings with it
 */

UTF_AUTO_TEST_CASE( FidelityReport_WhatTheSessionChangesIsReportedTests )
{
    using namespace bl;
    using namespace utest::fidelityreport;
    using namespace utest::sessionprofile;

    auto profile = suppliedProfile( "chrome", "fidelity-report-session-changes" );

    {
        auto& settings = profile.http2.settings;

        const auto before = settings.size();

        settings.erase(
            std::remove_if(
                settings.begin(),
                settings.end(),
                []( SAA_in const http2::Http2Setting& setting ) -> bool
                {
                    return http2::Globals::SETTINGS_ENABLE_PUSH == setting.id.value();
                }
                ),
            settings.end()
            );

        UTF_REQUIRE_EQUAL( settings.size() + 1U, before );
    }

    profile.tls.padding = true;
    profile.tls.statusRequest = false;

    UTF_REQUIRE( profile.tls.signedCertificateTimestamp.value() );
    UTF_REQUIRE_EQUAL( joined( profile.tls.alpnProtocols ), "h2, http/1.1" );

    httpclient::ClientSessionConfig config;

    config.isStrictContentEncoding = true;
    config.connectionConfig.alpnOffer = std::vector< std::string >{ "h2" };

    WirePeer peer( std::vector< std::string >{ "h2", "http/1.1" } );

    const auto session = utest::sessiontls::makeSession( config );

    BL_SCOPE_EXIT_WARN_ON_FAILURE(
        {
            session -> dispose();
        },
        "FidelityReport_WhatTheSessionChangesIsReportedTests"
        );

    session -> profile( profile );

    const auto task = utest::sessiontls::runRequest( session, utest::sessiontls::makeRequest( peer.port(), "/changes" ) );

    waitForAnsweredOf( peer, 1U );

    const auto connections = peer.connections();

    UTF_REQUIRE_EQUAL( connections.size(), 1U );

    const auto& connection = connections[ 0U ];
    const auto hello = parseHello( connection );

    /*
     * What the wire shows, first
     */

    UTF_REQUIRE_EQUAL( joined( hello.alpnProtocols ), "h2" );
    UTF_REQUIRE( hasExtension( hello, 0x0005U ) );
    UTF_REQUIRE( ! hasExtension( hello, 0x0015U ) );
    UTF_REQUIRE( connection.clientHello.size() > 511U );

    const auto* const settingsFrame = firstFrameOf( connection, WirePeer::FRAME_SETTINGS );

    UTF_REQUIRE( settingsFrame );

    auto withPush = profile.http2.settings;

    http2::Http2Setting push;

    push.id = static_cast< std::uint16_t >( http2::Globals::SETTINGS_ENABLE_PUSH );
    push.value = 0U;

    withPush.push_back( push );

    UTF_REQUIRE_EQUAL( settingsText( *settingsFrame ), settingsText( withPush ) );

    /*
     * And what the report says of it - the fingerprint first, which is the wire's, and so not the
     * profile's: the SETTINGS entry the session appended is in it
     */

    const auto& parts = requireReportOf( task ) -> parts();

    UTF_REQUIRE_EQUAL(
        parts.http2Fingerprint,
        http2::Http2Fingerprint::render( http2::Http2Fingerprint::parse( openingOf( connection ) ) )
        );

    UTF_REQUIRE( contains( parts.http2Fingerprint, ";2:0|" ) );

    const auto alpn = knobOf( parts, "tls.alpnProtocols" );

    UTF_REQUIRE_EQUAL( knobLine( alpn ), "tls.alpnProtocols: Approximated, read back\n" );
    UTF_REQUIRE_EQUAL( alpn.detail, "named but not sent: http/1.1" );

    const auto status = knobOf( parts, "tls.statusRequest" );

    UTF_REQUIRE_EQUAL( knobLine( status ), "tls.statusRequest: Approximated, read back\n" );
    UTF_REQUIRE_EQUAL( status.detail, "sent, and not asked for: requesting SCTs makes OpenSSL request stapling as well" );

    const auto padding = knobOf( parts, "tls.padding" );

    UTF_REQUIRE_EQUAL( knobLine( padding ), "tls.padding: Approximated, read back\n" );
    UTF_REQUIRE_EQUAL(
        padding.detail,
        "asked for, and not sent: OpenSSL pads only a hello of 256 to 511 bytes, and this one is " +
            std::to_string( connection.clientHello.size() )
        );

    std::vector< std::string > asked;
    std::vector< std::string > sent;

    for( const auto& setting : profile.http2.settings )
    {
        asked.push_back( std::to_string( setting.id.value() ) + ":" + std::to_string( setting.value.value() ) );
    }

    sent = asked;
    sent.push_back( "2:0" );

    const auto settings = knobOf( parts, "http2.settings" );

    UTF_REQUIRE_EQUAL( knobLine( settings ), "http2.settings: Approximated, read back\n" );
    UTF_REQUIRE_EQUAL(
        settings.detail,
        "sent " + joined( sent, ";" ) + ", where the profile asks for " + joined( asked, ";" ) +
            ": SETTINGS_ENABLE_PUSH = 0 is appended by the session (D11)"
        );

    UTF_REQUIRE_EQUAL(
        joined( parts.deviations, "\n" ),
        joined( withAppended( profile.deviations, std::vector< std::string >{ alpnDeviation( "http/1.1" ), pushDeviation() } ), "\n" )
        );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
}

/************************************************************************
 * What the request's own rules make is reported: accept-language past the ladder's end for a
 * family whose rule is not Chromium's, and sec-fetch-site computed from an initiator
 */

UTF_AUTO_TEST_CASE( FidelityReport_TheRequestsRulesAreReportedTests )
{
    using namespace bl;
    using namespace utest::fidelityreport;
    using namespace utest::sessionprofile;

    httpclient::ClientSessionConfig config;

    config.isStrictContentEncoding = true;

    WirePeer peer( std::vector< std::string >{ "h2", "http/1.1" } );

    const auto navigation = [ &peer ]() -> httpclient::ClientRequest
    {
        auto request = utest::sessiontls::makeRequest( peer.port(), "/navigation" );

        request.kind( httpclient::HttpRequestKind::Navigation );

        return request;
    };

    const auto crossSiteFetch = [ &peer ]() -> httpclient::ClientRequest
    {
        auto request = utest::sessiontls::makeRequest( peer.port(), "/fetch" );

        request.kind( httpclient::HttpRequestKind::Fetch );
        request.initiatorOrigin( std::string( "https://example.com" ) );

        return request;
    };

    /*
     * Firefox's ladder has one step, recorded at two languages; three go past its end
     */

    {
        const auto firefox = httpclient::impersonation::BrowserProfiles::get( "firefox" );

        UTF_REQUIRE_EQUAL( firefox.headers.acceptLanguageQValues.size(), 1U );

        const auto session = utest::sessiontls::makeSession( config );

        BL_SCOPE_EXIT_WARN_ON_FAILURE(
            {
                session -> dispose();
            },
            "FidelityReport_TheRequestsRulesAreReportedTests"
            );

        session -> profile( firefox );
        session -> acceptLanguages( std::vector< std::string >{ "fr-CA", "fr", "en" } );

        const auto first = utest::sessiontls::runRequest( session, navigation() );
        const auto second = utest::sessiontls::runRequest( session, crossSiteFetch() );

        UTF_REQUIRE_EQUAL(
            joined( requireReportOf( first ) -> parts().deviations, "\n" ),
            joined( withAppended( firefox.deviations, std::vector< std::string >{ languagesDeviation( 3U, 1U ) } ), "\n" )
            );

        UTF_REQUIRE_EQUAL(
            joined( requireReportOf( second ) -> parts().deviations, "\n" ),
            joined(
                withAppended(
                    firefox.deviations,
                    std::vector< std::string >{ languagesDeviation( 3U, 1U ), fetchSiteDeviation() }
                    ),
                "\n"
                )
            );

        /*
         * Two languages are what the ladder was recorded at, and a caller's own accept-language
         * renders nothing: it is reported as what it is, a field in the place of the profile's
         */

        session -> acceptLanguages( std::vector< std::string >{ "fr-CA", "fr" } );

        const auto recorded = utest::sessiontls::runRequest( session, navigation() );

        UTF_REQUIRE_EQUAL( joined( requireReportOf( recorded ) -> parts().deviations, "\n" ), joined( firefox.deviations, "\n" ) );

        session -> acceptLanguages( std::vector< std::string >{ "fr-CA", "fr", "en" } );

        auto callers = navigation();

        callers.headers().append( std::string( "accept-language" ), std::string( "de" ) );

        const auto own = utest::sessiontls::runRequest( session, callers );

        UTF_REQUIRE_EQUAL(
            joined( requireReportOf( own ) -> parts().deviations, "\n" ),
            joined(
                withAppended(
                    firefox.deviations,
                    std::vector< std::string >
                    {
                        "headers: the caller's own accept-language replaced the profile's",
                    }
                    ),
                "\n"
                )
            );
    }

    /*
     * Chrome's rule is Chromium's, whose nine steps are exact at any count: past them is its own
     * rule, so only the initiator's sec-fetch-site is listed
     */

    {
        const auto chrome = httpclient::impersonation::BrowserProfiles::get( "chrome" );

        const auto session = utest::sessiontls::makeSession( config );

        BL_SCOPE_EXIT_WARN_ON_FAILURE(
            {
                session -> dispose();
            },
            "FidelityReport_TheRequestsRulesAreReportedTests"
            );

        session -> profile( chrome );
        session -> acceptLanguages(
            std::vector< std::string >{ "fr-CA", "fr", "en-US", "en", "de", "it", "es", "pt", "nl", "sv", "da" }
            );

        const auto first = utest::sessiontls::runRequest( session, navigation() );
        const auto second = utest::sessiontls::runRequest( session, crossSiteFetch() );

        UTF_REQUIRE_EQUAL( joined( requireReportOf( first ) -> parts().deviations, "\n" ), joined( chrome.deviations, "\n" ) );

        UTF_REQUIRE_EQUAL(
            joined( requireReportOf( second ) -> parts().deviations, "\n" ),
            joined( withAppended( chrome.deviations, std::vector< std::string >{ fetchSiteDeviation() } ), "\n" )
            );
    }

    const auto fiveOctets = []() -> om::ObjPtr< data::DataBlock >
    {
        auto block = data::DataBlock::createInstance( 5U );

        std::memcpy( block -> pv(), "fives", 5U );

        block -> setSize( 5U );

        return block;
    };

    /*
     * Where Safari puts the length of a body is not known, so the driver puts it where it does without a
     * profile, over HTTP/2 as well. Chrome's place is known
     */

    for( const std::string family : { "safari", "chrome" } )
    {
        const auto profile = httpclient::impersonation::BrowserProfiles::get( family );

        const auto session = utest::sessiontls::makeSession( config );

        BL_SCOPE_EXIT_WARN_ON_FAILURE(
            {
                session -> dispose();
            },
            "FidelityReport_TheRequestsRulesAreReportedTests"
            );

        session -> profile( profile );

        auto post = utest::sessiontls::makeRequest( peer.port(), "/post", "POST" );

        post.body( om::ObjPtrCopyable< data::DataBlock >( fiveOctets() ) );

        const auto chkDeviations = [ & ](
            SAA_in      const std::string&                                      what,
            SAA_in      const httpclient::ClientRequest&                        request,
            SAA_in_opt  const std::string&                                      deviationOfSafari
            )
            -> void
        {
            const auto task = utest::sessiontls::runRequest( session, request );

            auto expected = profile.deviations;

            if( request.bodySource() )
            {
                expected.push_back( streamingKeyDeviation() );
            }

            if( "safari" == family && ! deviationOfSafari.empty() )
            {
                expected.push_back( deviationOfSafari );
            }

            UTF_REQUIRE_EQUAL(
                family + ", " + what + ":\n" + joined( requireReportOf( task ) -> parts().deviations, "\n" ),
                family + ", " + what + ":\n" + joined( expected, "\n" )
                );
        };

        chkDeviations( "a body", post, contentLengthDeviation() );

        /*
         * A streamed body has a length only where the caller gives one. Each request has a source of its own, since
         * nobody rewinds one for the next request
         */

        const auto streamed = [ &peer ]() -> httpclient::ClientRequest
        {
            auto request = utest::sessiontls::makeRequest( peer.port(), "/streamed", "POST" );

            const auto source =
                utest::sessiontls::StringBodySource::createInstance< httpclient::BodySource >( std::string( "fives" ) );

            request.bodySource( om::ObjPtrCopyable< httpclient::BodySource >( source ) );

            return request;
        };

        chkDeviations( "a streamed body without a length", streamed(), std::string() );

        auto withLength = streamed();

        withLength.headers().append( std::string( "content-length" ), std::string( "5" ) );

        chkDeviations( "a streamed body with a length", withLength, contentLengthDeviation() );

        /*
         * Nor is it known where Safari puts the zero of an empty body, so none goes out. Without a body a GET
         * and a PATCH have none in any browser
         */

        for( const std::string method : { "POST", "PUT" } )
        {
            chkDeviations(
                "a " + method + " without a body",
                utest::sessiontls::makeRequest( peer.port(), "/empty", cpp::copy( method ) ),
                missingZeroDeviation()
                );
        }

        for( const std::string method : { "GET", "PATCH" } )
        {
            chkDeviations(
                "a " + method,
                utest::sessiontls::makeRequest( peer.port(), "/none", cpp::copy( method ) ),
                std::string()
                );
        }

        /*
         * Of what a caller writes there without a body only a zero goes out. Chrome's own is in its place
         */

        for( const std::string length : { "0", "5" } )
        {
            auto own = utest::sessiontls::makeRequest( peer.port(), "/own", "POST" );

            own.headers().append( std::string( "content-length" ), cpp::copy( length ) );

            chkDeviations(
                "a POST without a body whose caller wrote " + length,
                own,
                "0" == length ? contentLengthDeviation() : missingZeroDeviation()
                );
        }
    }

    /*
     * A program's own profile can have one of the two places alone. The zero has its own one, also where the session
     * sends an empty body in place of none, as for Firefox
     */

    for( const auto place : { httpclient::ProfileHeaderPlace::Body, httpclient::ProfileHeaderPlace::EmptyBody } )
    {
        auto profile = suppliedProfile( "firefox", "fidelity-report-one-place" );

        auto& kind = profile.headers.byRequestKind[ httpclient::HttpRequestKind::Fetch ];

        UTF_REQUIRE( kind.isEmptyBodySentAsData );

        kind.defaultHeaders.erase(
            std::remove_if(
                kind.defaultHeaders.begin(),
                kind.defaultHeaders.end(),
                [ place ]( SAA_in const httpclient::ProfileHeader& header ) -> bool
                {
                    return "content-length" == header.name && place != header.place;
                }
                ),
            kind.defaultHeaders.end()
            );

        const auto session = utest::sessiontls::makeSession( config );

        BL_SCOPE_EXIT_WARN_ON_FAILURE(
            {
                session -> dispose();
            },
            "FidelityReport_TheRequestsRulesAreReportedTests"
            );

        session -> profile( profile );

        for( const bool hasBody : { true, false } )
        {
            auto request = utest::sessiontls::makeRequest( peer.port(), "/one-place", "POST" );

            if( hasBody )
            {
                request.body( om::ObjPtrCopyable< data::DataBlock >( fiveOctets() ) );
            }

            auto expected = profile.deviations;

            if( hasBody != ( httpclient::ProfileHeaderPlace::Body == place ) )
            {
                expected.push_back( contentLengthDeviation() );
            }

            const auto task = utest::sessiontls::runRequest( session, request );

            UTF_REQUIRE_EQUAL(
                joined( requireReportOf( task ) -> parts().deviations, "\n" ),
                joined( expected, "\n" )
                );
        }
    }

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
}

/************************************************************************
 * A missing fingerprint says why, in its own field - for the records a connection can publish and
 * a peer cannot provoke - and the report keeps the record only until its parts are computed
 */

UTF_AUTO_TEST_CASE( FidelityReport_AMissingFingerprintSaysWhyTests )
{
    using namespace bl;
    using namespace utest::fidelityreport;

    typedef httpclient::ConnectionOpening ConnectionOpening;

    const auto profile = std::make_shared< const httpclient::impersonation::BrowserProfile >(
        httpclient::impersonation::BrowserProfiles::get( "chrome" )
        );

    const auto partsOf = [ &profile ](
        SAA_in      std::shared_ptr< const ConnectionOpening >                  opening,
        SAA_in      const httpclient::HttpProtocol                              protocol
        )
        -> FidelityReportParts
    {
        httpclient::impersonation::FidelityReportInputs inputs;

        inputs.profile = profile;
        inputs.opening = std::move( opening );
        inputs.protocol = protocol;
        inputs.isHeaderLayerTheProfiles = true;

        return httpclient::impersonation::FidelityReports::create( std::move( inputs ) ) -> parts();
    };

    const auto unreadKnobs = []( SAA_in const bool isHttp2 ) -> std::string
    {
        return unsupportedKnobs() + ( isHttp2 ? ruleHttp2Knobs() : std::string() ) + "headers.layer: Honored, by rule\n";
    };

    const std::string capturedNothing( "the connection captured nothing: it was not one the profile shaped" );

    /*
     * No record: the connection was not one the profile shaped
     */

    {
        const auto parts = partsOf( nullptr, httpclient::HttpProtocol::Http2 );

        UTF_REQUIRE( ! parts.isTlsFingerprintRead.value() );
        UTF_REQUIRE( ! parts.isHttp2FingerprintRead.value() );
        UTF_REQUIRE_EQUAL( parts.tlsUnread, capturedNothing );
        UTF_REQUIRE_EQUAL( parts.http2Unread, capturedNothing );
        UTF_REQUIRE_EQUAL( knobsText( parts.knobs ), unreadKnobs( true ) );
        UTF_REQUIRE_EQUAL( joined( parts.deviations, "\n" ), joined( profile -> deviations, "\n" ) );
    }

    /*
     * A record with no ClientHello and no HTTP/2 opening
     */

    {
        const auto parts = partsOf( std::make_shared< const ConnectionOpening >(), httpclient::HttpProtocol::Http2 );

        UTF_REQUIRE_EQUAL( parts.tlsUnread, "the connection captured no ClientHello" );
        UTF_REQUIRE_EQUAL( parts.http2Unread, "the connection captured no HTTP/2 opening" );
        UTF_REQUIRE_EQUAL( knobsText( parts.knobs ), unreadKnobs( true ) );
    }

    /*
     * A ClientHello the parser refuses, and an opening past the capture's bound
     */

    {
        auto opening = std::make_shared< ConnectionOpening >();

        opening -> clientHello = std::vector< unsigned char >{ 0x02U, 0x00U, 0x00U, 0x00U };
        opening -> tlsVersion = "TLSv1.3";
        opening -> tlsCipher = "TLS_AES_128_GCM_SHA256";
        opening -> http2State = ConnectionOpening::Http2Opening::OverBound;

        const auto parts = partsOf( opening, httpclient::HttpProtocol::Http2 );

        UTF_REQUIRE_EQUAL( parts.tlsVersion, "TLSv1.3" );
        UTF_REQUIRE_EQUAL( parts.tlsUnread, "the ClientHello was refused: The captured handshake message is not a ClientHello" );
        UTF_REQUIRE_EQUAL( parts.http2Unread, "the opening grew past the capture's bound of 65536 bytes" );
        UTF_REQUIRE_EQUAL( knobsText( parts.knobs ), unreadKnobs( true ) );
    }

    /*
     * A response over HTTP/1.1 has no HTTP/2 layer at all
     */

    {
        const auto parts = partsOf( nullptr, httpclient::HttpProtocol::Http11 );

        UTF_REQUIRE_EQUAL( parts.http2Unread, "the connection fell back to HTTP/1.1, so there was no HTTP/2 opening" );
        UTF_REQUIRE_EQUAL( knobsText( parts.knobs ), unreadKnobs( false ) );
        UTF_REQUIRE_EQUAL(
            joined( parts.deviations, "\n" ),
            joined( withAppended( profile -> deviations, std::vector< std::string >{ fallbackDeviation() } ), "\n" )
            );
    }

    /*
     * The record - its HTTP/2 bytes carry the first request's header block - is held until the
     * parts are computed, and dropped then (the note's 3.7)
     */

    {
        auto opening = std::make_shared< ConnectionOpening >();

        const std::weak_ptr< const ConnectionOpening > watch( opening );

        httpclient::impersonation::FidelityReportInputs inputs;

        inputs.profile = profile;
        inputs.opening = std::move( opening );
        inputs.protocol = httpclient::HttpProtocol::Http2;
        inputs.isHeaderLayerTheProfiles = true;

        const auto report = httpclient::impersonation::FidelityReports::create( std::move( inputs ) );

        UTF_REQUIRE( ! watch.expired() );

        const auto& parts = report -> parts();

        UTF_REQUIRE( watch.expired() );
        UTF_REQUIRE( &report -> parts() == &parts );
    }
}

#endif /* __UTEST_TESTFIDELITYREPORT_H_ */
