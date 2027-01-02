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

#ifndef __BL_HTTPCLIENT_IMPERSONATION_FIDELITYREPORT_H_
#define __BL_HTTPCLIENT_IMPERSONATION_FIDELITYREPORT_H_

#include <baselib/httpclient/impersonation/BrowserProfile.h>
#include <baselib/httpclient/impersonation/TlsClientHello.h>

#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/http2/Fingerprint.h>
#include <baselib/http2/Http2Profile.h>
#include <baselib/http2/Globals.h>

#include <baselib/http/HeaderList.h>

#include <baselib/crypto/ErrorHandling.h>

#include <baselib/core/Logging.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <openssl/crypto.h>
#include <openssl/opensslv.h>
#include <openssl/ssl.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

/*
 * The read-back names suites through SSL_CIPHER_standard_name( ), which OpenSSL has from 1.1.1, the
 * floor TlsProfileContext.h already holds every module which compiles the session to
 */

#if ( OPENSSL_VERSION_NUMBER < 0x10101000L )
#error FidelityReport.h requires OpenSSL 1.1.1 or later for SSL_CIPHER_standard_name
#endif

BL_IID_DECLARE( FidelityReport, "8d782bed-6514-4ba0-94d0-f53a1ad738b2" )

namespace bl
{
    namespace httpclient
    {
        namespace impersonation
        {
            /*
             * THE FIDELITY REPORT of design 6.6, on each response of a session with a browser profile
             * (notes/plans/issues/l7-g-fidelity-report-design.md, 3.3 to 3.7)
             *
             * IT STATES WHAT WAS SENT, NOT WHAT WAS ASKED FOR. The connection records what it sent at
             * its opening (httpclient::ConnectionOpening), and the report reads that record back: the
             * JA3 and JA4 of the ClientHello the stream wrote, the HTTP/2 fingerprint of the frames it
             * wrote, and each knob compared with what the hello and the opening carry. Only what no
             * byte on the wire shows is stated by a rule, and the report says which is which
             *
             * THE OPENING'S BYTES NEVER LEAVE IT. They carry the first request's header block - its
             * cookie, its credentials and its URL - and the report is on every response the
             * connection carries, so no accessor returns them, render( ) prints only what was read
             * from them, and the report drops them once its parts are computed (the note's 3.7)
             */

            /**
             * @brief How faithfully a knob reached the wire
             */

            enum class KnobStatus : std::uint8_t
            {
                /**
                 * What was sent is what the profile asks for
                 */

                Honored,

                /**
                 * What was sent differs from what the profile asks for, in the way the knob's detail
                 * says
                 */

                Approximated,

                /**
                 * The build cannot do it at all
                 */

                Unsupported,
            };

            /**
             * @brief What a knob's status rests on
             */

            enum class KnobSource : std::uint8_t
            {
                /**
                 * Read back from what the connection sent
                 */

                ReadBack,

                /**
                 * Stated by a rule, because no byte on the wire shows it
                 */

                Rule,
            };

            /**
             * @brief One knob's line in the report
             */

            struct FidelityKnob
            {
                std::string                                                     layer;
                std::string                                                     name;
                cpp::ScalarTypeIniter< KnobStatus >                             status;
                cpp::ScalarTypeIniter< KnobSource >                             source;

                /*
                 * The difference, for an Approximated knob read back; the rule's reason for one
                 * stated by a rule or Unsupported; empty when there is nothing to add
                 */

                std::string                                                     detail;
            };

            /**
             * @brief What the report states, once computed
             */

            struct FidelityReportParts
            {
                std::string                                                     profileId;
                std::string                                                     profileFamily;
                cpp::ScalarTypeIniter< BrowserProfileGrade >                    grade;

                /*
                 * The TLS backend and its version, read at run time: the library which built the
                 * ClientHello
                 */

                std::string                                                     backend;

                std::string                                                     tlsVersion;
                std::string                                                     tlsCipher;

                /*
                 * JA3, its hash and JA4, of the ClientHello actually sent - or, when there is none
                 * to read, why (tlsUnread). The hello's own lists are kept beside them, as code
                 * points, so a reader can check any knob by hand
                 */

                cpp::ScalarTypeIniter< bool >                                   isTlsFingerprintRead;
                std::string                                                     ja3;
                std::string                                                     ja3Hash;
                std::string                                                     ja4;
                std::string                                                     tlsUnread;
                TlsClientHelloInfo                                              hello;

                /*
                 * The HTTP/2 fingerprint of the frames actually sent, rendered as L7-D renders it -
                 * or why there is none (http2Unread)
                 */

                cpp::ScalarTypeIniter< bool >                                   isHttp2FingerprintRead;
                std::string                                                     http2Fingerprint;
                std::string                                                     http2Unread;

                std::vector< FidelityKnob >                                     knobs;

                /*
                 * The accept-encoding the request carried, computed per request from what was sent
                 * (F17)
                 */

                cpp::ScalarTypeIniter< bool >                                   isAcceptEncodingSent;
                std::string                                                     acceptEncoding;

                std::vector< std::string >                                      deviations;
            };

            /**
             * @brief The fidelity report, as a caller reads it off a response:
             * om::qi< FidelityReport >( response.impersonationReport( ) )
             */

            class FidelityReport : public om::Object
            {
                BL_DECLARE_INTERFACE( FidelityReport )

            public:

                /**
                 * @brief The report's parts, computed on the first call and the same afterwards
                 *
                 * Safe from any thread. The first call computes them - the two fingerprints and the
                 * read-back - which is why it is lazy: most callers never read the report
                 *
                 * @throw what the computation cannot read past - a failure of OpenSSL or of memory. A
                 * refusal by either reader is not one: it reads "not available"
                 */

                virtual auto parts() const -> const FidelityReportParts& = 0;

                /**
                 * @brief The report as text, for the log and for a caller who wants text - the parts
                 * only, never the opening's bytes
                 *
                 * @throw as parts( ) does
                 */

                virtual auto render() const -> std::string = 0;
            };

            /**
             * @brief What the session knows of the request it sent, for the deviations only it can
             * see (the note's 3.5, per request)
             *
             * Facts about the request and never its fields, which carry its credentials. The one
             * value held is the accept-encoding sent: the session's own wherever the kind's
             * defaults name it, and otherwise the caller's
             */

            struct FidelityRequestFacts
            {
                /*
                 * Whether the kind's defaults name accept-encoding at all; and, if they do, what
                 * went out, against the header layer's list (F17)
                 */

                cpp::ScalarTypeIniter< bool >                                   isAcceptEncodingNamed;
                cpp::ScalarTypeIniter< bool >                                   isAcceptEncodingSent;
                std::string                                                     acceptEncoding;
                std::vector< std::string >                                      profileCodings;

                /*
                 * The caller's languages, counted, when the accept-language sent was rendered from
                 * them under the header layer's ladder - zero otherwise - and the ladder's steps
                 */

                cpp::ScalarTypeIniter< std::size_t >                            renderedLanguages;
                cpp::ScalarTypeIniter< std::size_t >                            ladderSteps;

                /*
                 * What a driver places itself (the L7-F note, 3.5, its Q8): over HTTP/1.1 a request with
                 * no host field gets a Host, put first
                 */

                cpp::ScalarTypeIniter< bool >                                   isHostPutByTheDriver;

                /*
                 * Whether a content-length went out, which a streamed body may not have, and whether the kind has
                 * the place for it: one for the length of a body, and one for the zero ( ProfileHeaderPlace )
                 */

                cpp::ScalarTypeIniter< bool >                                   isLengthSent;
                cpp::ScalarTypeIniter< bool >                                   isContentLengthPlaced;

                /*
                 * Whether a POST or a PUT without a body went out without the zero which browsers send then
                 */

                cpp::ScalarTypeIniter< bool >                                   isEmptyBodyLengthMissing;

                /*
                 * Whether the sec-fetch-site sent was the one the session computes from the
                 * request's initiator (the L7-F note, 3.10)
                 */

                cpp::ScalarTypeIniter< bool >                                   isFetchSiteComputed;

                /*
                 * The names of the kind's defaults which the caller's own fields replaced with something
                 * else, in the profile's order. Those of the session, which the caller cannot replace,
                 * are not here
                 */

                std::vector< std::string >                                      replacedDefaults;
            };

            /**
             * @brief What the session hands the report, for one response
             */

            struct FidelityReportInputs
            {
                /*
                 * The request's snapshot of the profile, taken when the request was planned, and
                 * never the session's member, which the setter may change between requests
                 */

                std::shared_ptr< const BrowserProfile >                         profile;

                /*
                 * What the connection the response came over sent at its opening, or null
                 */

                std::shared_ptr< const ConnectionOpening >                      opening;

                cpp::ScalarTypeIniter< HttpProtocol >                           protocol;

                /*
                 * Whether the request's header layer was the profile's, or replaced by
                 * profile( HeaderProfile )
                 */

                cpp::ScalarTypeIniter< bool >                                   isHeaderLayerTheProfiles;

                FidelityRequestFacts                                            request;
            };

            /**
             * @brief How a report's parts are computed from its inputs, and rendered
             */

            template
            <
                typename E = void
            >
            class FidelityReportComputeT
            {
                BL_DECLARE_STATIC( FidelityReportComputeT )

            public:

                enum : std::uint16_t
                {
                    EXTENSION_STATUS_REQUEST                = 0x0005,
                    EXTENSION_SIGNED_CERTIFICATE_TIMESTAMP  = 0x0012,
                    EXTENSION_PADDING                       = 0x0015,
                    EXTENSION_ENCRYPT_THEN_MAC              = 0x0016,
                    EXTENSION_SESSION_TICKET                = 0x0023,

                    SUITE_RENEGOTIATION_SCSV                = 0x00FF,
                    SUITE_FALLBACK_SCSV                     = 0x5600,
                };

                enum : std::size_t
                {
                    /*
                     * OpenSSL pads only a hello of 256 to 511 bytes (RFC 7685's F5 workaround; the
                     * L7-B note's spike record, 1)
                     */

                    PADDING_LOWER_BOUND                     = 256U,
                    PADDING_UPPER_BOUND                     = 511U,
                };

                /**
                 * @brief The TLS backend and its version, read at run time: the library which built
                 * the ClientHello
                 */

                static auto backendVersion() -> std::string
                {
                    const char* const version = ::OpenSSL_version( OPENSSL_VERSION );

                    return nullptr == version ? std::string( "OpenSSL" ) : std::string( version );
                }

                /**
                 * @brief The report's parts, from its inputs - the one computation, which the report
                 * makes on its first read
                 */

                static auto compute( SAA_in const FidelityReportInputs& inputs ) -> FidelityReportParts
                {
                    BL_ASSERT( inputs.profile );

                    const auto& profile = *inputs.profile;
                    const auto& opening = inputs.opening;
                    const bool isHttp11 = HttpProtocol::Http11 == inputs.protocol.value();

                    const std::string capturedNothing(
                        "the connection captured nothing: it was not one the profile shaped"
                        );

                    FidelityReportParts parts;

                    parts.profileId = profile.id;
                    parts.profileFamily = profile.family;
                    parts.grade = profile.grade.value();
                    parts.backend = backendVersion();

                    std::vector< std::string > connectionDeviations;

                    /*
                     * The TLS half
                     */

                    if( ! opening )
                    {
                        parts.tlsUnread = capturedNothing;
                    }
                    else
                    {
                        parts.tlsVersion = opening -> tlsVersion;
                        parts.tlsCipher = opening -> tlsCipher;

                        if( opening -> clientHello.empty() )
                        {
                            parts.tlsUnread = "the connection captured no ClientHello";
                        }
                        else
                        {
                            try
                            {
                                auto hello = TlsClientHello::parse( opening -> clientHello );
                                const auto fingerprint = TlsClientHello::computeFingerprint( opening -> clientHello );

                                parts.hello = std::move( hello );
                                parts.ja3 = fingerprint.ja3;
                                parts.ja3Hash = fingerprint.ja3Hash;
                                parts.ja4 = fingerprint.ja4;
                                parts.isTlsFingerprintRead = true;
                            }
                            catch( InvalidDataFormatException& e )
                            {
                                parts.tlsUnread = std::string( "the ClientHello was refused: " ) + e.what();
                            }
                        }
                    }

                    if( parts.isTlsFingerprintRead.value() )
                    {
                        readBackTls(
                            profile.tls,
                            parts.hello,
                            opening -> clientHello.size(),
                            parts.knobs,
                            connectionDeviations
                            );
                    }

                    unsupportedTls( parts.knobs );

                    /*
                     * The HTTP/2 half, which a connection that fell back to HTTP/1.1 does not have
                     */

                    if( isHttp11 )
                    {
                        parts.http2Unread = "the connection fell back to HTTP/1.1, so there was no HTTP/2 opening";

                        connectionDeviations.push_back(
                            "http2: the connection fell back to HTTP/1.1, so the profile's HTTP/2 layer was not used"
                            );
                    }
                    else if( ! opening )
                    {
                        parts.http2Unread = capturedNothing;
                    }
                    else if( ConnectionOpening::Http2Opening::OverBound == opening -> http2State.value() )
                    {
                        parts.http2Unread =
                            "the opening grew past the capture's bound of " +
                            std::to_string( static_cast< std::size_t >( ConnectionOpening::MAX_HTTP2_OPENING_SIZE ) ) +
                            " bytes";
                    }
                    else if( ConnectionOpening::Http2Opening::Captured != opening -> http2State.value() )
                    {
                        parts.http2Unread = "the connection captured no HTTP/2 opening";
                    }
                    else
                    {
                        http2::Http2FingerprintParts sent;

                        try
                        {
                            sent = http2::Http2Fingerprint::parse( opening -> http2Opening );

                            parts.isHttp2FingerprintRead = true;
                        }
                        catch( InvalidDataFormatException& e )
                        {
                            parts.http2Unread = e.what();
                        }

                        if( parts.isHttp2FingerprintRead.value() )
                        {
                            parts.http2Fingerprint = http2::Http2Fingerprint::render( sent );

                            readBackHttp2(
                                profile.http2,
                                opening -> askedHeadersWeight,
                                sent,
                                parts.knobs,
                                connectionDeviations
                                );
                        }
                    }

                    if( ! isHttp11 )
                    {
                        ruleHttp2( parts.knobs );
                    }

                    /*
                     * The header layer, by the session's rule (design 6.1), and the accept-encoding
                     * the request carried
                     */

                    parts.knobs.push_back( headerLayerKnob( inputs.isHeaderLayerTheProfiles.value() ) );

                    parts.isAcceptEncodingSent = inputs.request.isAcceptEncodingSent.value();
                    parts.acceptEncoding = inputs.request.acceptEncoding;

                    /*
                     * The deviations: the profile's own, then the connection's, then the request's.
                     * A header layer which was replaced takes the profile's own header deviations
                     * with it, since they describe headers which were not sent
                     */

                    for( const auto& deviation : profile.deviations )
                    {
                        if( inputs.isHeaderLayerTheProfiles.value() || ! isHeaderDeviation( deviation ) )
                        {
                            parts.deviations.push_back( deviation );
                        }
                    }

                    if( ! inputs.isHeaderLayerTheProfiles.value() )
                    {
                        parts.deviations.push_back(
                            "headers: the header layer is not the profile's, which profile( HeaderProfile ) replaced, "
                                "so the profile's own header deviations are not listed"
                            );
                    }

                    parts.deviations.insert(
                        parts.deviations.end(),
                        connectionDeviations.begin(),
                        connectionDeviations.end()
                        );

                    requestDeviations( inputs, parts.deviations );

                    return parts;
                }

                /**
                 * @brief The parts as text: what was read from the opening, and never its bytes
                 *
                 * The HTTP/2 fingerprint is written as L7-D renders it, which is the paper's and
                 * TrackMe's convention. fingerproxy and the nginx module put HEADERS priority fields
                 * into the P part as well, so their strings differ from this one on Chrome-like
                 * profiles (http2/Fingerprint.h)
                 */

                static auto render( SAA_in const FidelityReportParts& parts ) -> std::string
                {
                    std::string text;

                    text +=
                        "browser profile " + parts.profileId + ", family " + parts.profileFamily + ", grade " +
                        gradeText( parts.grade.value() ) + ", on " + parts.backend + "\n";

                    text += "tls: ";

                    if( ! parts.tlsVersion.empty() )
                    {
                        text += parts.tlsVersion + " with " + parts.tlsCipher + "; ";
                    }

                    if( parts.isTlsFingerprintRead.value() )
                    {
                        text += "ja3 " + parts.ja3 + "; ja3 hash " + parts.ja3Hash + "; ja4 " + parts.ja4 + "\n";
                    }
                    else
                    {
                        text += "fingerprint not available - " + parts.tlsUnread + "\n";
                    }

                    if( parts.isHttp2FingerprintRead.value() )
                    {
                        text +=
                            "http2: " + parts.http2Fingerprint + " (S|WU|P|PS as the paper and TrackMe write it; "
                            "fingerproxy and the nginx module also put HEADERS priority fields into P)\n";
                    }
                    else
                    {
                        text += "http2: fingerprint not available - " + parts.http2Unread + "\n";
                    }

                    for( const auto& knob : parts.knobs )
                    {
                        text +=
                            "knob " + knob.layer + "." + knob.name + ": " + statusText( knob.status.value() ) +
                            ", " + sourceText( knob.source.value() ) +
                            ( knob.detail.empty() ? std::string() : " - " + knob.detail ) + "\n";
                    }

                    text +=
                        "accept-encoding: " +
                        ( parts.isAcceptEncodingSent.value() ? parts.acceptEncoding : std::string( "not sent" ) ) +
                        "\n";

                    for( const auto& deviation : parts.deviations )
                    {
                        text += "deviation: " + deviation + "\n";
                    }

                    return text;
                }

            private:

                /*************************************************************************************
                 * The names: OpenSSL's lookups for suites and groups, a table for the schemes
                 */

                /**
                 * @brief An SSL object for the two name lookups below
                 *
                 * Any one will do: the lookups read OpenSSL's own tables, whatever the context was
                 * configured with (probed on 3.5.4, a default context against one configured narrow:
                 * the L7-G note's 3.4), so the report needs nothing of the connection's. It lives as
                 * long as one computation
                 */

                class LookupSsl
                {
                    BL_NO_COPY_OR_MOVE( LookupSsl )

                public:

                    ::SSL_CTX* const                                            context;
                    ::SSL* const                                                ssl;

                    LookupSsl()
                        :
                        context( ::SSL_CTX_new( ::TLS_client_method() ) ),
                        ssl( nullptr == context ? nullptr : ::SSL_new( context ) )
                    {
                    }

                    ~LookupSsl() NOEXCEPT
                    {
                        if( nullptr != ssl )
                        {
                            ::SSL_free( ssl );
                        }

                        if( nullptr != context )
                        {
                            ::SSL_CTX_free( context );
                        }
                    }

                    /**
                     * @brief Throws when OpenSSL could not make the object: with nothing to name
                     * the code points by, every list would read Approximated, which would be a
                     * wrong answer rather than a missing one
                     */

                    void chk() const
                    {
                        BL_CHK_CRYPTO_API_NM( ssl );
                    }
                };

                static auto hex4( SAA_in const std::uint16_t value ) -> std::string
                {
                    static const char digits[] = "0123456789abcdef";

                    std::string text( "0x0000" );

                    text[ 2 ] = digits[ ( value >> 12 ) & 0xFU ];
                    text[ 3 ] = digits[ ( value >> 8 ) & 0xFU ];
                    text[ 4 ] = digits[ ( value >> 4 ) & 0xFU ];
                    text[ 5 ] = digits[ value & 0xFU ];

                    return text;
                }

                static bool isGrease( SAA_in const std::uint16_t value ) NOEXCEPT
                {
                    return ( value & 0x0F0FU ) == 0x0A0AU && ( value >> 8 ) == ( value & 0xFFU );
                }

                /**
                 * @brief A cipher suite's IANA name, from OpenSSL's own table; its code point when
                 * OpenSSL does not know it
                 */

                static auto cipherSuiteName(
                    SAA_in          ::SSL* const                                ssl,
                    SAA_in          const std::uint16_t                         code
                    )
                    -> std::string
                {
                    const unsigned char bytes[ 2 ] =
                    {
                        static_cast< unsigned char >( code >> 8 ),
                        static_cast< unsigned char >( code & 0xFFU )
                    };

                    const ::SSL_CIPHER* const cipher = ::SSL_CIPHER_find( ssl, bytes );
                    const char* const name = nullptr == cipher ? nullptr : ::SSL_CIPHER_standard_name( cipher );

                    return nullptr == name ? hex4( code ) : std::string( name );
                }

                /**
                 * @brief A group's name, from OpenSSL's own table; its code point when OpenSSL does not
                 * know it, or is older than 3.0, which has no such lookup
                 *
                 * The TLS group id is ORed with TLSEXT_nid_unknown: SSL_group_to_name( ) reads a bare
                 * value as a NID (ssl/s3_lib.c of 3.5.4). No report is built below 3.5, since no
                 * profile can be applied there (D2), but every module which compiles the session
                 * compiles this
                 */

                static auto groupName(
                    SAA_in          ::SSL* const                                ssl,
                    SAA_in          const std::uint16_t                         code
                    )
                    -> std::string
                {
#if OPENSSL_VERSION_NUMBER >= 0x30000000L
                    const char* const name =
                        ::SSL_group_to_name( ssl, static_cast< int >( code ) | TLSEXT_nid_unknown );

                    if( nullptr != name )
                    {
                        return std::string( name );
                    }
#else
                    BL_UNUSED( ssl );
#endif

                    return hex4( code );
                }

                static auto groupNames(
                    SAA_in          ::SSL* const                                ssl,
                    SAA_in          const std::vector< std::uint16_t >&         codes
                    )
                    -> std::vector< std::string >
                {
                    std::vector< std::string > names;

                    for( const auto code : codes )
                    {
                        if( ! isGrease( code ) )
                        {
                            names.push_back( groupName( ssl, code ) );
                        }
                    }

                    return names;
                }

                /**
                 * @brief A signature scheme's name - OpenSSL has no public lookup from a code point, so
                 * these are the 14 the built-in profiles name; any other reads as its code point
                 *
                 * The tests keep a table of their own (utests/baselib/TlsRegistryNames.h), so that
                 * their oracle stays independent of the code it checks
                 */

                static auto signatureSchemeName( SAA_in const std::uint16_t code ) -> std::string
                {
                    struct SchemeName
                    {
                        std::uint16_t                                           code;
                        const char*                                             name;
                    };

                    static const SchemeName names[] =
                    {
                        { 0x0904U, "mldsa44" },
                        { 0x0905U, "mldsa65" },
                        { 0x0906U, "mldsa87" },
                        { 0x0403U, "ecdsa_secp256r1_sha256" },
                        { 0x0503U, "ecdsa_secp384r1_sha384" },
                        { 0x0603U, "ecdsa_secp521r1_sha512" },
                        { 0x0804U, "rsa_pss_rsae_sha256" },
                        { 0x0805U, "rsa_pss_rsae_sha384" },
                        { 0x0806U, "rsa_pss_rsae_sha512" },
                        { 0x0401U, "rsa_pkcs1_sha256" },
                        { 0x0501U, "rsa_pkcs1_sha384" },
                        { 0x0601U, "rsa_pkcs1_sha512" },
                        { 0x0203U, "ecdsa_sha1" },
                        { 0x0201U, "rsa_pkcs1_sha1" },
                    };

                    for( const auto& entry : names )
                    {
                        if( entry.code == code )
                        {
                            return entry.name;
                        }
                    }

                    return hex4( code );
                }

                /*************************************************************************************
                 * The knobs
                 */

                static bool contains(
                    SAA_in          const std::vector< std::string >&           items,
                    SAA_in          const std::string&                          item
                    )
                {
                    return items.end() != std::find( items.begin(), items.end(), item );
                }

                static auto joinedWith(
                    SAA_in          const std::vector< std::string >&           items,
                    SAA_in          const char*                                 separator
                    )
                    -> std::string
                {
                    std::string text;

                    for( std::size_t i = 0U; i < items.size(); ++i )
                    {
                        if( 0U != i )
                        {
                            text += separator;
                        }

                        text += items[ i ];
                    }

                    return text;
                }

                static auto joined( SAA_in const std::vector< std::string >& items ) -> std::string
                {
                    return items.empty() ? std::string( "(none)" ) : joinedWith( items, ", " );
                }

                static auto ruleKnob(
                    SAA_in          const std::string&                          layer,
                    SAA_in          const std::string&                          name,
                    SAA_in          const KnobStatus                            status,
                    SAA_in          const std::string&                          detail
                    )
                    -> FidelityKnob
                {
                    FidelityKnob knob;

                    knob.layer = layer;
                    knob.name = name;
                    knob.status = status;
                    knob.source = KnobSource::Rule;
                    knob.detail = detail;

                    return knob;
                }

                /**
                 * @brief A knob whose list was read back: Honored where what was sent is what the
                 * profile names, in its order, and otherwise Approximated with the difference
                 *
                 * The difference names what was named and not sent, what was sent and not named,
                 * and whether the rest went out in another order. A code point the lookups could
                 * not name is sent and not named, as its number, rather than guessed
                 */

                static auto listKnob(
                    SAA_in          const std::string&                          layer,
                    SAA_in          const std::string&                          name,
                    SAA_in          const std::vector< std::string >&           asked,
                    SAA_in          const std::vector< std::string >&           sent
                    )
                    -> FidelityKnob
                {
                    FidelityKnob knob;

                    knob.layer = layer;
                    knob.name = name;
                    knob.source = KnobSource::ReadBack;

                    if( asked == sent )
                    {
                        knob.status = KnobStatus::Honored;

                        return knob;
                    }

                    knob.status = KnobStatus::Approximated;

                    std::vector< std::string > notSent;
                    std::vector< std::string > askedKept;

                    for( const auto& item : asked )
                    {
                        ( contains( sent, item ) ? askedKept : notSent ).push_back( item );
                    }

                    std::vector< std::string > notNamed;
                    std::vector< std::string > sentKept;

                    for( const auto& item : sent )
                    {
                        ( contains( asked, item ) ? sentKept : notNamed ).push_back( item );
                    }

                    std::vector< std::string > clauses;

                    if( ! notSent.empty() )
                    {
                        clauses.push_back( "named but not sent: " + joined( notSent ) );
                    }

                    if( ! notNamed.empty() )
                    {
                        clauses.push_back( "sent but not named: " + joined( notNamed ) );
                    }

                    if( askedKept != sentKept )
                    {
                        clauses.push_back( "the rest sent in another order: " + joined( sentKept ) );
                    }

                    knob.detail = joinedWith( clauses, "; " );

                    return knob;
                }

                /**
                 * @brief Whether the only difference between the schemes named and those sent is
                 * that SHA-1 ones were left out - the difference security level 2 makes (D4)
                 *
                 * That is: at least one scheme was named and not sent, every such scheme is a
                 * SHA-1 one, and what was sent is the rest, in the order named
                 */

                static bool isOnlySha1KeptOut(
                    SAA_in          const std::vector< std::string >&           asked,
                    SAA_in          const std::vector< std::string >&           sent
                    )
                {
                    static const std::string suffix( "_sha1" );

                    std::vector< std::string > askedKept;

                    bool isAnyKeptOut = false;

                    for( const auto& item : asked )
                    {
                        if( contains( sent, item ) )
                        {
                            askedKept.push_back( item );

                            continue;
                        }

                        if(
                            item.size() < suffix.size() ||
                            0 != item.compare( item.size() - suffix.size(), suffix.size(), suffix )
                            )
                        {
                            return false;
                        }

                        isAnyKeptOut = true;
                    }

                    return isAnyKeptOut && askedKept == sent;
                }

                /**
                 * @brief An extension switch, read back from the hello's extension list
                 */

                static auto switchKnob(
                    SAA_in          const std::string&                          name,
                    SAA_in          const bool                                  isAsked,
                    SAA_in          const bool                                  isSent,
                    SAA_in          const std::string&                          whenSentAsAsked,
                    SAA_in          const std::string&                          whenAskedNotSent
                    )
                    -> FidelityKnob
                {
                    FidelityKnob knob;

                    knob.layer = "tls";
                    knob.name = name;
                    knob.source = KnobSource::ReadBack;

                    if( isAsked == isSent )
                    {
                        knob.status = KnobStatus::Honored;

                        if( isSent )
                        {
                            knob.detail = whenSentAsAsked;
                        }

                        return knob;
                    }

                    knob.status = KnobStatus::Approximated;

                    if( ! isAsked )
                    {
                        knob.detail = "sent, and not asked for";
                    }
                    else
                    {
                        knob.detail = whenAskedNotSent.empty() ? std::string( "asked for, and not sent" ) : whenAskedNotSent;
                    }

                    return knob;
                }

                static bool hasExtension(
                    SAA_in          const TlsClientHelloInfo&                   hello,
                    SAA_in          const std::uint16_t                         extension
                    )
                {
                    return hello.extensions.end() != std::find( hello.extensions.begin(), hello.extensions.end(), extension );
                }

                /**
                 * @brief The ALPN list, read back, and the deviation where the session narrowed it
                 * (the note's 3.5)
                 *
                 * A profile's list goes out narrowed to the session's own offer (the L7-F note's
                 * Q3 (B)), and as h2 alone on the key a streaming body takes (F11). A profile which
                 * names no list keeps the session's offer, as the L7-F note's 3.4 has it
                 */

                static void alpnKnob(
                    SAA_in          const std::vector< std::string >&           asked,
                    SAA_in          const std::vector< std::string >&           sent,
                    SAA_inout       std::vector< FidelityKnob >&                knobs,
                    SAA_inout       std::vector< std::string >&                 deviations
                    )
                {
                    if( asked.empty() )
                    {
                        FidelityKnob knob;

                        knob.layer = "tls";
                        knob.name = "alpnProtocols";
                        knob.status = KnobStatus::Honored;
                        knob.source = KnobSource::ReadBack;
                        knob.detail = "the profile names no list, so the session's own offer went out: " + joined( sent );

                        knobs.push_back( std::move( knob ) );

                        return;
                    }

                    knobs.push_back( listKnob( "tls", "alpnProtocols", asked, sent ) );

                    std::vector< std::string > kept;
                    std::vector< std::string > dropped;
                    std::vector< std::string > added;

                    for( const auto& id : asked )
                    {
                        ( contains( sent, id ) ? kept : dropped ).push_back( id );
                    }

                    for( const auto& id : sent )
                    {
                        if( ! contains( asked, id ) )
                        {
                            added.push_back( id );
                        }
                    }

                    if( ! added.empty() )
                    {
                        deviations.push_back(
                            "tls: the ALPN offer was " + joined( sent ) + ", which the profile does not list: the "
                                "session offers h2 alone for a streaming body (F11)"
                            );
                    }

                    if( ! dropped.empty() && kept == sent )
                    {
                        deviations.push_back(
                            "tls: the ALPN offer left out " + joined( dropped ) + ", which the profile lists: the "
                                "session narrows a profile's offer to its own (the L7-F note's Q3 (B)), and to h2 "
                                "alone on the key a streaming body takes (F11)"
                            );
                    }
                }

                /**
                 * @brief The TLS knobs, read back from the hello (the note's 3.4, its Q2)
                 *
                 * Suites and groups are named through OpenSSL's own lookups, the signature schemes
                 * through the table above, and the ALPN ids are compared as sent. GREASE and the two
                 * signalling suites carry no knob, so they are left out of the comparison
                 */

                static void readBackTls(
                    SAA_in          const TlsClientProfile&                     profile,
                    SAA_in          const TlsClientHelloInfo&                   hello,
                    SAA_in          const std::size_t                           helloSize,
                    SAA_inout       std::vector< FidelityKnob >&                knobs,
                    SAA_inout       std::vector< std::string >&                 deviations
                    )
                {
                    LookupSsl lookup;

                    lookup.chk();

                    std::vector< std::string > sent13;
                    std::vector< std::string > sent12;

                    for( const auto code : hello.cipherSuites )
                    {
                        if( isGrease( code ) || SUITE_RENEGOTIATION_SCSV == code || SUITE_FALLBACK_SCSV == code )
                        {
                            continue;
                        }

                        ( 0x1300U == ( code & 0xFF00U ) ? sent13 : sent12 ).push_back( cipherSuiteName( lookup.ssl, code ) );
                    }

                    knobs.push_back( listKnob( "tls", "cipherSuitesTls13", profile.cipherSuitesTls13, sent13 ) );
                    knobs.push_back( listKnob( "tls", "cipherSuitesTls12", profile.cipherSuitesTls12, sent12 ) );

                    std::vector< std::string > askedGroups;
                    std::vector< std::string > askedShares;

                    for( const auto& group : profile.groups )
                    {
                        askedGroups.push_back( group.name );

                        if( group.keyShare )
                        {
                            askedShares.push_back( group.name );
                        }
                    }

                    knobs.push_back(
                        listKnob( "tls", "groups", askedGroups, groupNames( lookup.ssl, hello.supportedGroups ) )
                        );

                    knobs.push_back(
                        listKnob( "tls", "keyShares", askedShares, groupNames( lookup.ssl, hello.keyShareGroups ) )
                        );

                    std::vector< std::string > sentSchemes;

                    for( const auto code : hello.signatureAlgorithms )
                    {
                        if( ! isGrease( code ) )
                        {
                            sentSchemes.push_back( signatureSchemeName( code ) );
                        }
                    }

                    knobs.push_back( listKnob( "tls", "signatureAlgorithms", profile.signatureAlgorithms, sentSchemes ) );

                    if( isOnlySha1KeptOut( profile.signatureAlgorithms, sentSchemes ) )
                    {
                        knobs.back().detail += ": security level 2 keeps SHA-1 out (D4)";
                    }

                    alpnKnob( profile.alpnProtocols, hello.alpnProtocols, knobs, deviations );

                    knobs.push_back(
                        switchKnob(
                            "sessionTicket",
                            profile.sessionTicket,
                            hasExtension( hello, EXTENSION_SESSION_TICKET ),
                            std::string(),
                            std::string()
                            )
                        );

                    if( profile.sessionTicket && KnobStatus::Honored == knobs.back().status.value() )
                    {
                        /*
                         * What the wire cannot show: the ticket is advertised and never resumed, so
                         * this status rests on D22 and not on the hello
                         */

                        knobs.back().status = KnobStatus::Approximated;
                        knobs.back().source = KnobSource::Rule;
                        knobs.back().detail = "advertised and never resumed: the session cache stays off (D22)";
                    }

                    knobs.push_back(
                        switchKnob(
                            "statusRequest",
                            profile.statusRequest,
                            hasExtension( hello, EXTENSION_STATUS_REQUEST ),
                            "a stapled response is received and not evaluated",
                            std::string()
                            )
                        );

                    if(
                        ! profile.statusRequest &&
                        profile.signedCertificateTimestamp &&
                        KnobStatus::Approximated == knobs.back().status.value()
                        )
                    {
                        knobs.back().detail =
                            "sent, and not asked for: requesting SCTs makes OpenSSL request stapling as well";
                    }

                    knobs.push_back(
                        switchKnob(
                            "signedCertificateTimestamp",
                            profile.signedCertificateTimestamp,
                            hasExtension( hello, EXTENSION_SIGNED_CERTIFICATE_TIMESTAMP ),
                            std::string(),
                            std::string()
                            )
                        );

                    const bool isPaddable = helloSize >= PADDING_LOWER_BOUND && helloSize <= PADDING_UPPER_BOUND;

                    knobs.push_back(
                        switchKnob(
                            "padding",
                            profile.padding,
                            hasExtension( hello, EXTENSION_PADDING ),
                            std::string(),
                            isPaddable ?
                                std::string() :
                                "asked for, and not sent: OpenSSL pads only a hello of 256 to 511 bytes, and this "
                                    "one is " + std::to_string( helloSize )
                            )
                        );

                    knobs.push_back(
                        switchKnob(
                            "encryptThenMac",
                            profile.encryptThenMac,
                            hasExtension( hello, EXTENSION_ENCRYPT_THEN_MAC ),
                            std::string(),
                            std::string()
                            )
                        );
                }

                /**
                 * @brief What the build cannot do at all - in every report, each with design 6.3's
                 * reason, and ECH from the spike record's "no" rows
                 */

                static void unsupportedTls( SAA_inout std::vector< FidelityKnob >& knobs )
                {
                    struct Row
                    {
                        const char*                                             name;
                        const char*                                             reason;
                    };

                    static const Row rows[] =
                    {
                        { "ecPointFormats", "no public setter is known, so OpenSSL sends its own list" },
                        { "certificateCompression", "needs an OpenSSL built with a compressor, which this one is not" },
                        { "grease", "OpenSSL sends no GREASE value" },
                        { "extensionOrder", "OpenSSL's fixed internal order, with no shuffle" },
                        { "alps", "OpenSSL has no ALPS" },
                        { "delegatedCredentials", "not in OpenSSL's extension table, and never emulated (D23)" },
                        { "recordSizeLimit", "not in OpenSSL's extension table" },
                        { "encryptedClientHello", "the library offers no ECH" },
                    };

                    for( const auto& row : rows )
                    {
                        knobs.push_back( ruleKnob( "tls", row.name, KnobStatus::Unsupported, row.reason ) );
                    }
                }

                /**
                 * @brief The fields of a rendered HTTP/2 fingerprint - S, WU, P and PS - so that a
                 * knob's difference is written in the fingerprint's own notation
                 *
                 * Each field renders its values whole, so two fields are equal exactly when the
                 * values they render are
                 */

                static auto fingerprintFields( SAA_in const http2::Http2FingerprintParts& parts )
                    -> std::vector< std::string >
                {
                    const auto text = http2::Http2Fingerprint::render( parts );

                    std::vector< std::string > fields;

                    std::size_t pos = 0U;

                    for( ;; )
                    {
                        const auto end = text.find( '|', pos );

                        if( std::string::npos == end )
                        {
                            fields.push_back( text.substr( pos ) );

                            break;
                        }

                        fields.push_back( text.substr( pos, end - pos ) );

                        pos = end + 1U;
                    }

                    BL_CHK(
                        false,
                        4U == fields.size(),
                        BL_MSG()
                            << "An HTTP/2 fingerprint has four fields, S|WU|P|PS"
                        );

                    return fields;
                }

                /**
                 * @brief A profile's HTTP/2 layer as the reader's parts, which are in the profile's
                 * own types
                 */

                static auto profileParts( SAA_in const http2::Http2Profile& profile ) -> http2::Http2FingerprintParts
                {
                    http2::Http2FingerprintParts parts;

                    parts.settings = profile.settings;
                    parts.connectionWindowUpdateIncrement = profile.connectionWindowUpdateIncrement.value();
                    parts.idleStreamPriorities = profile.idleStreamPriorities;
                    parts.pseudoHeaderOrder = profile.pseudoHeaderOrder;
                    parts.headersPriority = profile.headersPriority;

                    return parts;
                }

                /**
                 * @brief A HEADERS frame's priority fields, which the fingerprint does not render, in
                 * P's notation without the stream: exclusive, dependency and weight, the weight being
                 * the octet plus one as P writes it
                 */

                static auto headersPriorityText( SAA_in const http2::Http2HeadersPriority& priority ) -> std::string
                {
                    if( ! priority.isSet.value() )
                    {
                        return "none";
                    }

                    return
                        std::string( priority.exclusive.value() ? "1" : "0" ) + ":" +
                        std::to_string( priority.streamDependency.value() ) + ":" +
                        std::to_string( static_cast< unsigned >( priority.weight.value() ) + 1U );
                }

                static auto http2Knob(
                    SAA_in          const std::string&                          name,
                    SAA_in          const std::string&                          asked,
                    SAA_in          const std::string&                          sent
                    )
                    -> FidelityKnob
                {
                    FidelityKnob knob;

                    knob.layer = "http2";
                    knob.name = name;
                    knob.source = KnobSource::ReadBack;

                    if( asked == sent )
                    {
                        knob.status = KnobStatus::Honored;
                    }
                    else
                    {
                        knob.status = KnobStatus::Approximated;
                        knob.detail = "sent " + sent + ", where the profile asks for " + asked;
                    }

                    return knob;
                }

                /**
                 * @brief The HTTP/2 knobs the opening carries, read back from the reader's parts
                 * (the note's 3.4)
                 *
                 * @param askedHeadersWeight the weight which the first request asked for, or 0 for the
                 * profile's - ConnectionOpening
                 */

                static void readBackHttp2(
                    SAA_in          const http2::Http2Profile&                  profile,
                    SAA_in          const std::uint8_t                          askedHeadersWeight,
                    SAA_in          const http2::Http2FingerprintParts&         sent,
                    SAA_inout       std::vector< FidelityKnob >&                knobs,
                    SAA_inout       std::vector< std::string >&                 deviations
                    )
                {
                    auto asked = profileParts( profile );

                    const auto askedFields = fingerprintFields( asked );
                    const auto sentFields = fingerprintFields( sent );

                    knobs.push_back( http2Knob( "settings", askedFields[ 0 ], sentFields[ 0 ] ) );

                    if( KnobStatus::Approximated == knobs.back().status.value() )
                    {
                        /*
                         * The one difference the session makes on purpose: a profile which leaves
                         * SETTINGS_ENABLE_PUSH out gets it, as zero, after its own (D11; Session.h's
                         * queueOpeningFrames( ))
                         */

                        http2::Http2Setting enablePush;

                        enablePush.id = static_cast< std::uint16_t >( http2::Globals::SETTINGS_ENABLE_PUSH );
                        enablePush.value = 0U;

                        asked.settings.push_back( enablePush );

                        if( fingerprintFields( asked )[ 0 ] == sentFields[ 0 ] )
                        {
                            knobs.back().detail += ": SETTINGS_ENABLE_PUSH = 0 is appended by the session (D11)";

                            deviations.push_back(
                                "http2: SETTINGS_ENABLE_PUSH = 0 goes out after the profile's SETTINGS, which leave it "
                                    "out: the session always says it accepts no push (D11)"
                                );
                        }
                    }

                    knobs.push_back( http2Knob( "connectionWindowUpdateIncrement", askedFields[ 1 ], sentFields[ 1 ] ) );
                    knobs.push_back( http2Knob( "idleStreamPriorities", askedFields[ 2 ], sentFields[ 2 ] ) );

                    if( asked.headersPriority.isSet && 0U != askedHeadersWeight )
                    {
                        asked.headersPriority.weight = askedHeadersWeight;
                    }

                    knobs.push_back(
                        http2Knob(
                            "headersPriority",
                            headersPriorityText( asked.headersPriority ),
                            headersPriorityText( sent.headersPriority )
                            )
                        );

                    knobs.push_back( http2Knob( "pseudoHeaderOrder", askedFields[ 3 ], sentFields[ 3 ] ) );
                }

                /**
                 * @brief The HTTP/2 knobs the reader's parts do not carry, stated by the session's
                 * rule (the note's 3.4)
                 */

                static void ruleHttp2( SAA_inout std::vector< FidelityKnob >& knobs )
                {
                    static const char* const names[] =
                    {
                        "windowUpdateThreshold",
                        "hpackEncoderTableSize",
                        "hpackIndexingPolicy",
                        "hpackSensitiveFields",
                        "hpackPseudoHeaders",
                        "cookieCrumbling",
                        "livenessCheck",
                    };

                    for( const auto* const name : names )
                    {
                        knobs.push_back(
                            ruleKnob(
                                "http2",
                                name,
                                KnobStatus::Honored,
                                "stated by the session's rule, not read: the fingerprint's parts do not carry it"
                                )
                            );
                    }
                }

                static auto headerLayerKnob( SAA_in const bool isHeaderLayerTheProfiles ) -> FidelityKnob
                {
                    if( isHeaderLayerTheProfiles )
                    {
                        return ruleKnob(
                            "headers",
                            "layer",
                            KnobStatus::Honored,
                            "each kind's defaults and their order, where the caller's headers go, the HTTP/1.1 case "
                                "map and the accept-language ladder, by the session's rule (design 6.1); the "
                                "deviations are the exceptions"
                            );
                    }

                    return ruleKnob(
                        "headers",
                        "layer",
                        KnobStatus::Approximated,
                        "not the profile's: profile( HeaderProfile ) replaced it"
                        );
                }

                /*************************************************************************************
                 * The deviations
                 */

                static bool isHeaderDeviation( SAA_in const std::string& deviation )
                {
                    static const std::string prefix( "headers:" );

                    return 0 == deviation.compare( 0U, prefix.size(), prefix );
                }

                /**
                 * @brief Whether a family's accept-language rule is Chromium's - Chrome's and Edge's,
                 * whose ladder L7-E derives whole, nine steps (the L7-E note, 3.6)
                 */

                static bool isChromiumFamily( SAA_in const std::string& family )
                {
                    return "chrome" == family || "edge" == family;
                }

                /**
                 * @brief The deviations only the request shows (the note's 3.5, per request), from
                 * the facts the session gathered when it sent it
                 */

                static void requestDeviations(
                    SAA_in          const FidelityReportInputs&                 inputs,
                    SAA_inout       std::vector< std::string >&                 deviations
                    )
                {
                    const auto& facts = inputs.request;

                    if( facts.isAcceptEncodingNamed.value() && ! facts.profileCodings.empty() )
                    {
                        const auto listed = joinedWith( facts.profileCodings, ", " );

                        if( ! facts.isAcceptEncodingSent.value() )
                        {
                            deviations.push_back(
                                "headers: accept-encoding is not sent, where the header layer lists " + listed +
                                    ": the session advertises only the codings it has a decoder for, and it has "
                                    "none of these (design 6.5, D9)"
                                );
                        }
                        else if( facts.acceptEncoding != listed )
                        {
                            deviations.push_back(
                                "headers: accept-encoding is " + facts.acceptEncoding + ", where the header layer "
                                    "lists " + listed + ": the session advertises only the codings it has a "
                                    "decoder for (design 6.5)"
                                );
                        }
                    }

                    if(
                        inputs.isHeaderLayerTheProfiles.value() &&
                        facts.renderedLanguages.value() > facts.ladderSteps.value() + 1U &&
                        ! isChromiumFamily( inputs.profile -> family )
                        )
                    {
                        deviations.push_back(
                            "headers: accept-language renders " + std::to_string( facts.renderedLanguages.value() ) +
                                " languages on a ladder of " + std::to_string( facts.ladderSteps.value() ) +
                                ", and each past its end gets its last step again, which is Chromium's rule and "
                                "not necessarily this family's: the ladder is exact only at the counts its source "
                                "recorded (the L7-F note, 3.8)"
                            );
                    }

                    if( facts.isLengthSent.value() && ! facts.isContentLengthPlaced.value() )
                    {
                        deviations.push_back(
                            "headers: content-length goes where the driver sets it - in the caller's own field, or "
                                "last - since the header layer does not place it (the L7-F note's Q8)"
                            );
                    }

                    if( facts.isEmptyBodyLengthMissing.value() )
                    {
                        deviations.push_back(
                            "headers: a POST or PUT without a body goes out without content-length: 0, which browsers "
                                "send, since the header layer has no place for it"
                            );
                    }

                    if( HttpProtocol::Http11 == inputs.protocol.value() && facts.isHostPutByTheDriver.value() )
                    {
                        deviations.push_back(
                            "headers: over HTTP/1.1, Host goes first, where the driver puts it, since the header "
                                "layer has no host marker (the L7-F note, 3.5)"
                            );
                    }

                    std::vector< std::string > replaced;

                    for( const auto& name : facts.replacedDefaults )
                    {
                        /*
                         * Over HTTP/2 no connection field goes out, whoever wrote it (RFC 9113 8.2.2)
                         */

                        if(
                            HttpProtocol::Http2 != inputs.protocol.value() ||
                            ! http::HeaderList::equalsIgnoreCase( name, "connection" )
                            )
                        {
                            replaced.push_back( name );
                        }
                    }

                    if( ! replaced.empty() )
                    {
                        deviations.push_back(
                            "headers: the caller's own " + joinedWith( replaced, " and " ) + " replaced " +
                                ( inputs.isHeaderLayerTheProfiles.value() ? "the profile's" : "the header layer's" )
                            );
                    }

                    if( facts.isFetchSiteComputed.value() )
                    {
                        deviations.push_back(
                            "headers: sec-fetch-site is the session's, computed from the request's initiator over "
                                "its redirect chain as Fetch Metadata 2.3 computes it, and same-site only where the "
                                "caller declared it, since without a public suffix list same-site cannot be told "
                                "from cross-site (the L7-F note, 3.10)"
                            );
                    }
                }

                /*************************************************************************************
                 * The text
                 */

                static auto statusText( SAA_in const KnobStatus status ) -> std::string
                {
                    switch( status )
                    {
                        case KnobStatus::Honored:
                            return "Honored";

                        case KnobStatus::Approximated:
                            return "Approximated";

                        case KnobStatus::Unsupported:
                            return "Unsupported";
                    }

                    BL_ASSERT( false );

                    return std::string();
                }

                static auto sourceText( SAA_in const KnobSource source ) -> std::string
                {
                    return KnobSource::ReadBack == source ? "read back" : "by rule";
                }

                static auto gradeText( SAA_in const BrowserProfileGrade grade ) -> std::string
                {
                    switch( grade )
                    {
                        case BrowserProfileGrade::Approximate:
                            return "Approximate";

                        case BrowserProfileGrade::Ja4Candidate:
                            return "Ja4Candidate";
                    }

                    BL_ASSERT( false );

                    return std::string();
                }
            };

            typedef FidelityReportComputeT<> FidelityReportCompute;

            /**
             * @brief The report itself: its inputs, held until its parts are computed on the first read
             */

            template
            <
                typename E = void
            >
            class FidelityReportImplT : public FidelityReport
            {
                BL_DECLARE_OBJECT_IMPL_ONEIFACE( FidelityReportImplT, FidelityReport )

            protected:

                /*
                 * Written under m_lock until m_isComputed is set, and never again after: a caller
                 * holds the parts by reference once a call under the lock has seen them computed
                 */

                mutable os::mutex                                               m_lock;
                mutable FidelityReportInputs                                    m_inputs;
                mutable FidelityReportParts                                     m_parts;
                mutable bool                                                    m_isComputed;

                FidelityReportImplT( SAA_in FidelityReportInputs inputs )
                    :
                    m_inputs( BL_PARAM_FWD( inputs ) ),
                    m_isComputed( false )
                {
                    BL_ASSERT( m_inputs.profile );
                }

            public:

                virtual auto parts() const -> const FidelityReportParts& OVERRIDE
                {
                    BL_MUTEX_GUARD( m_lock );

                    if( ! m_isComputed )
                    {
                        m_parts = FidelityReportComputeT< E >::compute( m_inputs );

                        /*
                         * The opening's bytes carry the first request's header block: once read, the
                         * report keeps only what it read from them (the note's 3.7)
                         */

                        m_inputs.opening.reset();

                        m_isComputed = true;
                    }

                    return m_parts;
                }

                virtual auto render() const -> std::string OVERRIDE
                {
                    return FidelityReportComputeT< E >::render( parts() );
                }
            };

            typedef om::ObjectImpl< FidelityReportImplT<> > FidelityReportImpl;

            /**
             * @brief Makes a response's report, and logs the first one per profile and backend
             */

            template
            <
                typename E = void
            >
            class FidelityReportsT
            {
                BL_DECLARE_STATIC( FidelityReportsT )

            protected:

                /*
                 * The (profile id, backend) pairs already logged, process wide (the note's 3.6). It
                 * grows by one entry per profile and backend a process applies, so it is bounded by
                 * the profiles a process loads and not by its traffic
                 */

                static os::mutex                                                g_loggedLock;
                static std::set< std::pair< std::string, std::string > >        g_logged;

                static std::atomic< int >                                       g_logLevel;

            public:

                /**
                 * @brief At which level the first report of each profile and backend goes to the log, or LL_NONE for
                 * not at all. LL_TRACE by default
                 *
                 * One setting for the process, since what was logged already is remembered for the process too. A
                 * session with the same profile as another one could otherwise want something else (P28 of
                 * notes/plans/http2-branch-review-implementation-plan.md)
                 */

                static Logging::Level logLevel() NOEXCEPT
                {
                    return static_cast< Logging::Level >( g_logLevel.load() );
                }

                /**
                 * @throw ArgumentException for a value which is no level
                 */

                static void logLevel( SAA_in const Logging::Level level )
                {
                    BL_CHK_T(
                        false,
                        level >= Logging::LL_NONE && level < Logging::LL_LAST,
                        ArgumentException(),
                        BL_MSG()
                            << "The level "
                            << static_cast< int >( level )
                            << " for the log of the fidelity reports is no level"
                        );

                    g_logLevel = level;
                }

                static auto create( SAA_in FidelityReportInputs inputs ) -> om::ObjPtr< FidelityReport >
                {
                    return om::qi< FidelityReport >( FidelityReportImpl::createInstance( BL_PARAM_FWD( inputs ) ) );
                }

                /**
                 * @brief Logs a report whole, at the level of logLevel( ), when no report of its
                 * profile and backend has been logged yet
                 *
                 * While that level is off nothing is computed or marked, so turning it on later still
                 * logs each pair once. A pair is marked right ahead of its line. So a line which
                 * nobody takes, because no line logger is set, counts as written. That is on purpose
                 * (P40 of notes/plans/http2-branch-review-implementation-plan.md). The key is the
                 * profile's id, so a supplied profile which reuses a built-in's id shares that line.
                 * Two threads may compute the first report of a pair at once; only the one which marks
                 * it writes the line
                 *
                 * It never throws for a report it cannot compute: the response is the caller's,
                 * whatever the log does. And it is one BL_LOG entry, not BL_LOG_MULTILINE, so that a
                 * line logger, and a reader of the log, takes the report whole
                 */

                static void logOnce(
                    SAA_in          const std::string&                          profileId,
                    SAA_in          const om::ObjPtr< FidelityReport >&         report
                    )
                {
                    const auto level = logLevel();

                    if( ! report || Logging::LL_NONE == level )
                    {
                        return;
                    }

                    auto& channel = Logging::levelToChannel( level );

                    if( ! channel.isEnabled() )
                    {
                        return;
                    }

                    auto key = std::make_pair( profileId, FidelityReportComputeT< E >::backendVersion() );

                    {
                        BL_MUTEX_GUARD( g_loggedLock );

                        if( g_logged.end() != g_logged.find( key ) )
                        {
                            return;
                        }
                    }

                    std::string text;

                    try
                    {
                        text = report -> render();
                    }
                    catch( std::exception& e )
                    {
                        /*
                         * What is expected here is what parts( ) may throw, a failure of OpenSSL or of
                         * memory. By the report's design no exception passes from here into the request:
                         * the log is a diagnostic, and a response which arrived is never failed for it
                         * (notes/plans/issues/l7-g-fidelity-report-design.md, 8, step 2). So the failure
                         * is recorded whole, and the pair stays unmarked, so that a later report tries
                         * again
                         */

                        BL_LOG_MULTILINE(
                            channel,
                            BL_MSG()
                                << "The first fidelity report of a browser profile could not be computed for "
                                << "the log:\n"
                                << eh::diagnostic_information( e )
                            );

                        return;
                    }

                    {
                        BL_MUTEX_GUARD( g_loggedLock );

                        if( ! g_logged.insert( std::move( key ) ).second )
                        {
                            return;
                        }
                    }

                    BL_LOG(
                        channel,
                        BL_MSG()
                            << "The first fidelity report of a browser profile on this TLS backend:\n"
                            << text
                        );
                }
            };

            BL_DEFINE_STATIC_MEMBER( FidelityReportsT, os::mutex, g_loggedLock );

            template
            <
                typename E
            >
            std::set< std::pair< std::string, std::string > > FidelityReportsT< E >::g_logged;

            template
            <
                typename E
            >
            std::atomic< int > FidelityReportsT< E >::g_logLevel( Logging::LL_TRACE );

            typedef FidelityReportsT<> FidelityReports;

        } // impersonation

    } // httpclient

} // bl

#endif /* __BL_HTTPCLIENT_IMPERSONATION_FIDELITYREPORT_H_ */
