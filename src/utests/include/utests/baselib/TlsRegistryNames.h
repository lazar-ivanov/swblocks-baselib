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

#ifndef __UTEST_TLSREGISTRYNAMES_H_
#define __UTEST_TLSREGISTRYNAMES_H_

#include <baselib/core/BaseIncludes.h>

#include <string>

/*
 * IANA's TLS registries - TLS Cipher Suites, TLS Supported Groups, TLS SignatureScheme - by name, for
 * the code points curl-impersonate's recordings of the built-in browser profiles use (the L7-E note,
 * notes/plans/issues/l7-e-builtin-profiles-design.md 3.8): the tests' own, since no library header
 * has one. It is shared by utf_baselib_h2profiles3, whose match check derives each profile's TLS
 * layer from a recording with it, and utf_baselib_h2profiles4, whose composing case reads a
 * ClientHello on the wire with it. An empty name is a code point it does not know, which a case
 * treats as a failure
 */

namespace utest
{
    namespace tlsregistry
    {
        inline auto cipherSuiteName( SAA_in const unsigned long code ) -> std::string
        {
            switch( code )
            {
                case 0x1301U: return "TLS_AES_128_GCM_SHA256";
                case 0x1302U: return "TLS_AES_256_GCM_SHA384";
                case 0x1303U: return "TLS_CHACHA20_POLY1305_SHA256";
                case 0xc02bU: return "TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256";
                case 0xc02fU: return "TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256";
                case 0xc02cU: return "TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384";
                case 0xc030U: return "TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384";
                case 0xcca9U: return "TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256";
                case 0xcca8U: return "TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256";
                case 0xc009U: return "TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA";
                case 0xc00aU: return "TLS_ECDHE_ECDSA_WITH_AES_256_CBC_SHA";
                case 0xc013U: return "TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA";
                case 0xc014U: return "TLS_ECDHE_RSA_WITH_AES_256_CBC_SHA";
                case 0x009cU: return "TLS_RSA_WITH_AES_128_GCM_SHA256";
                case 0x009dU: return "TLS_RSA_WITH_AES_256_GCM_SHA384";
                case 0x002fU: return "TLS_RSA_WITH_AES_128_CBC_SHA";
                case 0x0035U: return "TLS_RSA_WITH_AES_256_CBC_SHA";
                case 0xc008U: return "TLS_ECDHE_ECDSA_WITH_3DES_EDE_CBC_SHA";
                case 0xc012U: return "TLS_ECDHE_RSA_WITH_3DES_EDE_CBC_SHA";
                case 0x000aU: return "TLS_RSA_WITH_3DES_EDE_CBC_SHA";
                default: return std::string();
            }
        }

        inline auto groupName( SAA_in const unsigned long code ) -> std::string
        {
            switch( code )
            {
                case 0x11ecU: return "X25519MLKEM768";
                case 0x001dU: return "x25519";
                case 0x0017U: return "secp256r1";
                case 0x0018U: return "secp384r1";
                case 0x0019U: return "secp521r1";
                case 0x0100U: return "ffdhe2048";
                case 0x0101U: return "ffdhe3072";
                default: return std::string();
            }
        }

        inline auto signatureAlgorithmName( SAA_in const unsigned long code ) -> std::string
        {
            switch( code )
            {
                case 0x0904U: return "mldsa44";
                case 0x0905U: return "mldsa65";
                case 0x0906U: return "mldsa87";
                case 0x0403U: return "ecdsa_secp256r1_sha256";
                case 0x0503U: return "ecdsa_secp384r1_sha384";
                case 0x0603U: return "ecdsa_secp521r1_sha512";
                case 0x0804U: return "rsa_pss_rsae_sha256";
                case 0x0805U: return "rsa_pss_rsae_sha384";
                case 0x0806U: return "rsa_pss_rsae_sha512";
                case 0x0401U: return "rsa_pkcs1_sha256";
                case 0x0501U: return "rsa_pkcs1_sha384";
                case 0x0601U: return "rsa_pkcs1_sha512";
                case 0x0203U: return "ecdsa_sha1";
                case 0x0201U: return "rsa_pkcs1_sha1";
                default: return std::string();
            }
        }

    } // tlsregistry

} // utest

#endif /* __UTEST_TLSREGISTRYNAMES_H_ */
