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

#ifndef __BL_CRYPTO_TLSPEERVERIFICATION_H_
#define __BL_CRYPTO_TLSPEERVERIFICATION_H_

#include <baselib/crypto/ErrorHandling.h>

#include <baselib/core/AsioSSL.h>
#include <baselib/core/HostSpelling.h>
#include <baselib/core/BaseIncludes.h>

#include <openssl/x509v3.h>

#include <cstddef>
#include <string>

namespace bl
{
    namespace crypto
    {
        namespace detail
        {
            /**
             * @brief class TlsPeerVerification - matches a peer name against the certificate it
             * presented, for both DNS names and IP address literals
             *
             * WHY THIS EXISTS
             *
             * Boost 1.89 removed asio::ssl::rfc2818_verification and replaced it with
             * asio::ssl::host_name_verification, and baselib::core::detail::AsioSslCompat.h
             * typedefs the old name to the new one so existing code keeps compiling.
             *
             * The two are NOT the same implementation. host_name_verification delegates to
             * OpenSSL's ::X509_check_host() and ::X509_check_ip_asc(), which is a genuine
             * improvement - it handles subjectAltName correctly, ignores the common name when a
             * SAN is present as RFC 6125 requires, and rejects embedded NUL bytes in names.
             *
             * ::X509_check_host() itself does NOT match IP addresses; that needs
             * ::X509_check_ip(). Boost's host_name_verification (1.89 and later, verified on
             * 1.90) recognizes an address literal with ip::make_address and dispatches to
             * ::X509_check_ip_asc() for it, so on the Boost versions where the typedef above is
             * active a peer addressed by IP literal does verify through Boost as well. This class
             * exists so that the dispatch, the matching flags and the RFC 6125 rule below are
             * owned by this library and identical across every supported Boost (devenv2 to 7)
             * rather than being a property of whichever Asio matcher a build happens to pick up,
             * and so that they can be asserted by the tests in utf_baselib_http2.
             *
             * HOW THE DISPATCH WORKS
             *
             * Whether a name is an address is decided by net::isAddressLiteral( ), and neither by a
             * Boost address parser nor by OpenSSL's, which depends on the version: up to 1.1.1l it
             * takes 10.0.0.1.example.com for 10.0.0.1. It would accept the certificate of that address
             * for this host, and refuse the host's own.
             *
             * Note that when the peer name IS an address literal the IP result is FINAL: a literal
             * which does not match the certificate's iPAddress entries must not then be matched
             * against its DNS names. RFC 6125 section 6.4 is explicit that an address literal is
             * not a domain name, and falling through would let a certificate for the DNS name
             * "10.0.0.1" authenticate the host at 10.0.0.1.
             *
             * WHAT IS DECIDED BEFORE OPENSSL SEES THE NAME
             *
             * A name with a zero octet in it matches nothing. OpenSSL reads an address up to the
             * first one, and passes over one at the end of a DNS name.
             *
             * An IPv4 address which is not written in the usual way ( net::IPv4Spelling ) matches
             * nothing either. Not every reader takes it for the same address: OpenSSL 3.0 and older
             * read 010.0.0.1 as 10.0.0.1, where the resolver connects to 8.0.0.1.
             *
             * A name which begins with a dot is no host's, and matches nothing. OpenSSL takes it for a
             * pattern, which every name below it fits: .com would match the certificate of
             * www.example.com.
             *
             * One dot at the end of a DNS name is not compared: with it the name is written in full,
             * and a certificate never has it. A second dot is no part of any name, and is refused.
             */

            template
            <
                typename E = void
            >
            class TlsPeerVerificationT
            {
                BL_DECLARE_STATIC( TlsPeerVerificationT )

            public:

                /**
                 * @brief Does 'peerName' identify the peer which presented 'certificate'?
                 *
                 * Dispatches to ::X509_check_ip_asc() for an address literal and to
                 * ::X509_check_host() for everything else. This is the whole matching decision and
                 * it is deliberately free of any Asio or handshake state so it can be tested
                 * directly against a certificate.
                 */

                static bool certificateMatchesPeerName(
                    SAA_in          ::X509*                                     certificate,
                    SAA_in          const std::string&                          peerName
                    ) NOEXCEPT
                {
                    if(
                        nullptr == certificate ||
                        peerName.empty() ||
                        '.' == peerName.front() ||
                        std::string::npos != peerName.find( '\0' ) ||
                        net::isUnusualIPv4Spelling( peerName )
                        )
                    {
                        return false;
                    }

                    if( net::isAddressLiteral( peerName ) )
                    {
                        /*
                         * The name is an address literal, so the address comparison is the answer -
                         * see the note on RFC 6125 above for why this does not fall through
                         *
                         * 1 is a match and 0 is none. -2 says that the name is no address, and no certificate can have
                         * that, so all but 1 is "does not match"
                         */

                        return 1 == ::X509_check_ip_asc( certificate, peerName.c_str(), 0U );
                    }

                    /*
                     * The name without the dot of one which is written in full
                     */

                    const std::size_t size = '.' == peerName.back() ? peerName.size() - 1U : peerName.size();

                    /*
                     * X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS refuses the 'f*.example.com' shapes,
                     * where the wildcard is only part of the leftmost label; OpenSSL already
                     * refuses a wildcard which is not in the leftmost label, or which has text on
                     * both sides. RFC 6125 section 6.4.3 tolerates the partial form, but the
                     * CA/Browser Forum baseline requirements define a wildcard as a whole leftmost
                     * label and public CAs do not issue anything else, so nothing legitimate is
                     * lost and the matching rule becomes the same one BoringSSL and Go apply
                     *
                     * X509_CHECK_FLAG_NEVER_CHECK_SUBJECT disables the fallback to the subject
                     * common name for a certificate which carries no dNSName entry at all. The
                     * common name is untyped free text and was never a defined host identity; the
                     * CA/Browser Forum has required a subjectAltName on every server certificate
                     * since 2017 and browsers have ignored the common name since then, so with the
                     * fallback on this library would accept a certificate shape every browser
                     * refuses. The certificate must carry the name it is used for as a SAN; a
                     * privately issued certificate with a common name only needs to be reissued
                     *
                     * 1 is a match and 0 is none. -2 says that the name is no host name, which no certificate can have.
                     * -1 comes only where the name in the certificate is asked for, which is not done here. So all but
                     * 1 is "does not match"
                     */

                    return 1 == ::X509_check_host(
                        certificate,
                        peerName.c_str(),
                        size,
                        X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS | X509_CHECK_FLAG_NEVER_CHECK_SUBJECT,
                        nullptr                                 /* peername */
                        );
                }

                /**
                 * @brief The verify-callback form, for use from an Asio verify callback
                 *
                 * Matches the semantics of asio::ssl::host_name_verification, including its
                 * order of checks: a certificate which failed the chain verification which
                 * produced 'preVerified' is refused before its name is even looked at, so the
                 * name match can never turn an untrusted or expired chain into success. Then,
                 * because only the certificate at the end of the chain carries the peer's
                 * identity, anything above depth zero is passed through.
                 *
                 * This form is safe to install directly as the verify callback (e.g. through
                 * the rfc2818 verify callback hook in AsioSslStreamWrapper.h); a caller which
                 * gates on 'preVerified' itself may still pass it, which changes nothing.
                 */

                static bool verifyPeerName(
                    SAA_in          const bool                                  preVerified,
                    SAA_in          const std::string&                          peerName,
                    SAA_inout       asio::ssl::verify_context&                  verifyContext
                    ) NOEXCEPT
                {
                    if( ! preVerified )
                    {
                        return false;
                    }

                    if( ::X509_STORE_CTX_get_error_depth( verifyContext.native_handle() ) > 0 )
                    {
                        return true;
                    }

                    return certificateMatchesPeerName(
                        ::X509_STORE_CTX_get_current_cert( verifyContext.native_handle() ),
                        peerName
                        );
                }
            };

            typedef TlsPeerVerificationT<> TlsPeerVerification;

        } // detail

        using detail::TlsPeerVerification;

    } // crypto

} // bl

#endif /* __BL_CRYPTO_TLSPEERVERIFICATION_H_ */
