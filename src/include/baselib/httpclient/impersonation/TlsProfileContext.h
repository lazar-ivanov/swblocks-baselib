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

#ifndef __BL_HTTPCLIENT_IMPERSONATION_TLSPROFILECONTEXT_H_
#define __BL_HTTPCLIENT_IMPERSONATION_TLSPROFILECONTEXT_H_

#include <baselib/httpclient/impersonation/TlsClientProfile.h>
#include <baselib/httpclient/impersonation/TlsNameRules.h>

#include <baselib/crypto/CryptoBase.h>
#include <baselib/crypto/ErrorHandling.h>

#include <baselib/core/StringUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <openssl/ssl.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

/*
 * A profile context is built on crypto::CryptoBase::createShapedAsioSslClientContext, which
 * crypto/CryptoBase.h declares only from OpenSSL 1.1.1 onwards. The guard is on the capability
 * rather than on a devenv version, as ClientConnectionTaskBase.h's is
 */

#if ( OPENSSL_VERSION_NUMBER < 0x10101000L )
#error TlsProfileContext.h requires OpenSSL 1.1.1 or later for the shaped client contexts of crypto/CryptoBase.h
#endif

namespace bl
{
    namespace httpclient
    {
        namespace impersonation
        {
            /**
             * @brief The client contexts of TLS client profiles (design 3.3; D2, D4, D22)
             *
             * A profile context is core's shaped client context,
             * crypto::CryptoBase::createShapedAsioSslClientContext, with a TLS client profile as its
             * shaper: the profile's suites, its groups and key shares, its signature algorithms and
             * its extension switches. Core knows nothing of profiles - it applies its own policy
             * before the shaper and re-checks its floor after it - and everything which does is here
             *
             * Every member is static, of a class template, so a translation unit which builds no
             * profile context compiles none of them
             */

            template
            <
                typename E = void
            >
            class TlsProfileContextT FINAL
            {
                BL_DECLARE_STATIC( TlsProfileContextT )

            public:

                /**
                 * @brief The OpenSSL version from which a TLS client profile is honored (D2)
                 *
                 * Below it a profile is refused rather than approximated. The knobs which shape a
                 * current browser's ClientHello - the hybrid key exchange group and more than one
                 * key share in particular - do not exist on the older branch, so a context built
                 * there would be a materially different client rather than a slightly different
                 * one; see notes/plans/http2-design.md 6.3, which tabulates what each branch has
                 *
                 * The rule is a function of a version number rather than a bare #if so that both
                 * of its answers can be asserted on whichever flavor happens to be linked; the
                 * entry point below is what applies it to OPENSSL_VERSION_NUMBER
                 */

                static bool isSupportedOnOpenSslVersion(
                    SAA_in              const unsigned long                     openSslVersionNumber
                    ) NOEXCEPT
                {
                    return openSslVersionNumber >= 0x30500000UL;
                }

                static void chkSupportedOnOpenSslVersion(
                    SAA_in              const unsigned long                     openSslVersionNumber
                    )
                {
                    if( isSupportedOnOpenSslVersion( openSslVersionNumber ) )
                    {
                        return;
                    }

                    BL_THROW(
                        NotSupportedException(),
                        BL_MSG()
                            << "A TLS client profile requires OpenSSL 3.5 or later"
                        );
                }

                /**
                 * @brief Validates every name and joins them into an OpenSSL cipher list
                 *
                 * The empty list is a valid answer and means the profile named no suites for that
                 * protocol, which the caller reads as "keep the library default"
                 *
                 * Each name must pass the cipher suite rule of TlsNameRules, as the browser profile
                 * loader's names must: a plain name, and neither an anonymous nor a NULL suite,
                 * each refused with its own reason
                 *
                 * appendExclusions asks for the library's own exclusion tokens to be appended
                 * after the profile's names, so a profile cannot offer an unauthenticated or a
                 * NULL suite in the first place - the same '!aNULL:!eNULL' core's hardened default
                 * list already carries. They are the builder's own text rather than a profile's, so
                 * the name allowlist is untouched by them; and with the name rule they are the outer
                 * layers which keep an anonymous suite out, the inner being the authentication axis
                 * of core's floor check after the handshake (D4)
                 *
                 * Only the TLS 1.2 list asks for them. ::SSL_CTX_set_ciphersuites does not speak
                 * the cipher list language at all - it splits the string on ':' and looks up each
                 * element as a suite name, silently ignoring one it does not know - so the tokens
                 * would be dead text in the TLS 1.3 list, and there is nothing there for them to
                 * remove either, every TLS 1.3 suite reporting NID_auth_any
                 *
                 * Note that the tokens are appended only to a non-empty list, because an empty
                 * one is what tells the caller to keep the library default, and a list of nothing
                 * but exclusions would not be empty
                 */

                static auto buildCipherListFromNames(
                    SAA_in              const std::vector< std::string >&       names,
                    SAA_in              const bool                              appendExclusions
                    )
                    -> std::string
                {
                    std::string result;

                    for( const auto& name : names )
                    {
                        if( ! TlsNameRules::isNameSafe( name ) )
                        {
                            BL_THROW(
                                SecurityException()
                                    << eh::errinfo_string_value( name ),
                                BL_MSG()
                                    << "A TLS client profile carries a cipher suite name which is not a plain suite name"
                                );
                        }

                        if( TlsNameRules::isAnonymousCipherSuiteName( name ) )
                        {
                            BL_THROW(
                                SecurityException()
                                    << eh::errinfo_string_value( name ),
                                BL_MSG()
                                    << "A TLS client profile carries a cipher suite name which names an anonymous cipher suite"
                                );
                        }

                        if( TlsNameRules::isNullCipherSuiteName( name ) )
                        {
                            BL_THROW(
                                SecurityException()
                                    << eh::errinfo_string_value( name ),
                                BL_MSG()
                                    << "A TLS client profile carries a cipher suite name which names a NULL cipher suite"
                                );
                        }

                        BL_ASSERT( TlsNameRules::isCipherSuiteNameAllowed( name ) );

                        if( ! result.empty() )
                        {
                            result += ':';
                        }

                        result += name;
                    }

                    if( appendExclusions && ! result.empty() )
                    {
                        result += ":!aNULL:!eNULL";
                    }

                    return result;
                }

            private:

#if OPENSSL_VERSION_NUMBER >= 0x30500000L

                /*
                 * The members below check that every name a TLS client profile carries resolves on
                 * the linked OpenSSL, and apply the profile - its suites, its groups with their key
                 * share marks, its signature algorithms and its extension switches; see
                 * notes/plans/issues/l7-b-tls-spike-design.md 3. applyProfile( ) is their only caller
                 *
                 * They are declared only from OpenSSL 3.5, the threshold create( ) applies (D2), so no
                 * older flavor parses any of them
                 */

                /**
                 * @brief Refuses a TLS client profile, naming the name which is refused
                 *
                 * The OpenSSL error queue is cleared first: a failed probe may have left an error on
                 * it, and a refusal must not leave one for the next handshake on this thread
                 */

                SAA_noreturn
                static void refuseTlsClientProfileName(
                    SAA_in              const std::string&                      name,
                    SAA_in              const char*                             reason
                    )
                {
                    ( void ) crypto::detail::getAndClearErrorQueue();

                    BL_THROW(
                        SecurityException()
                            << eh::errinfo_string_value( name ),
                        BL_MSG()
                            << "A TLS client profile names "
                            << reason
                        );
                }

                /**
                 * @brief The suites a context has configured for one of its two lists, in order
                 *
                 * The two halves are told apart as core's chkUsableCipherSuitesAvailable( ) tells
                 * them apart, by the lowest version a suite can be negotiated in
                 *
                 * Note that sk_SSL_CIPHER_num and sk_SSL_CIPHER_value are macros and therefore
                 * they must not be qualified with the global namespace operator
                 */

                static auto getConfiguredCipherSuites(
                    SAA_in              ::SSL_CTX*                              nativeSslContext,
                    SAA_in              const bool                              isTls13
                    )
                    -> std::vector< const ::SSL_CIPHER* >
                {
                    const auto* const ciphers = ::SSL_CTX_get_ciphers( nativeSslContext );

                    BL_CHK_CRYPTO_API_NM( ciphers );

                    std::vector< const ::SSL_CIPHER* > result;

                    for( int i = 0, count = sk_SSL_CIPHER_num( ciphers ); i < count; ++i )
                    {
                        const auto* const cipher = sk_SSL_CIPHER_value( ciphers, i );

                        const char* const version = ::SSL_CIPHER_get_version( cipher );

                        const bool isTls13Suite = version && std::string( "TLSv1.3" ) == version;

                        if( isTls13Suite == isTls13 )
                        {
                            result.push_back( cipher );
                        }
                    }

                    return result;
                }

                /**
                 * @brief Whether a name is the suite's own: its OpenSSL name or its standard name,
                 * compared exactly, as OpenSSL matches them; a missing name matches nothing
                 */

                static bool isCipherSuiteNamed(
                    SAA_in              const ::SSL_CIPHER*                     cipher,
                    SAA_in              const std::string&                      name
                    ) NOEXCEPT
                {
                    const char* const openSslName = ::SSL_CIPHER_get_name( cipher );
                    const char* const standardName = ::SSL_CIPHER_standard_name( cipher );

                    return
                        ( openSslName && name == openSslName ) ||
                        ( standardName && name == standardName );
                }

                /**
                 * @brief Refuses a profile unless each name of one of its suite lists resolves, on
                 * its own, to exactly one suite of that list's version which it names, and unless
                 * no two names resolve to one suite
                 *
                 * Each name is applied alone to the context being built - a TLS 1.2 name with the
                 * builder's exclusion tokens, as the whole list carries them - and the list's half
                 * of what the context then holds must be one suite whose own name it is. That
                 * refuses an alias and a DEFAULT first token, which select more than one; a typo,
                 * a compiled-out suite and a name of the other version, which select none; and a
                 * Suite B keyword, which selects one suite it does not name and as a first token
                 * would also have left the context in Suite B mode, which every later list keeps.
                 * The context goes with the exception, so nothing is left in that mode
                 *
                 * A repeat is caught by the suite resolved rather than by spelling, so a TLS 1.2
                 * suite named in both of its spellings is a repeat as well, and the refusal names
                 * the later name
                 *
                 * Every name has passed the name rule before it gets here, so no list language
                 * reaches OpenSSL; and each probe replaces what the one before it set, which the
                 * whole lists replace in turn
                 */

                static void chkCipherSuiteNamesResolve(
                    SAA_in              ::SSL_CTX*                              nativeSslContext,
                    SAA_in              const std::vector< std::string >&       names,
                    SAA_in              const bool                              isTls13
                    )
                {
                    std::vector< std::uint32_t > resolved;

                    for( const auto& name : names )
                    {
                        const int rc = isTls13 ?
                            ::SSL_CTX_set_ciphersuites( nativeSslContext, name.c_str() )
                            :
                            ::SSL_CTX_set_cipher_list(
                                nativeSslContext,
                                buildCipherListFromNames(
                                    std::vector< std::string >( 1U, name ),
                                    true /* appendExclusions */
                                    ).c_str()
                                );

                        const ::SSL_CIPHER* suite = nullptr;

                        if( 1 == rc )
                        {
                            const auto configured = getConfiguredCipherSuites( nativeSslContext, isTls13 );

                            if( 1U == configured.size() && isCipherSuiteNamed( configured[ 0 ], name ) )
                            {
                                suite = configured[ 0 ];
                            }
                        }

                        if( ! suite )
                        {
                            refuseTlsClientProfileName(
                                name,
                                isTls13 ?
                                    "a TLS 1.3 cipher suite which does not resolve to exactly one TLS 1.3 suite of the linked OpenSSL"
                                    :
                                    "a TLS 1.2 cipher suite which does not resolve to exactly one TLS 1.2 suite of the linked OpenSSL"
                                );
                        }

                        const auto id = ::SSL_CIPHER_get_id( suite );

                        if( resolved.end() != std::find( resolved.begin(), resolved.end(), id ) )
                        {
                            refuseTlsClientProfileName(
                                name,
                                isTls13 ?
                                    "a TLS 1.3 cipher suite which repeats an earlier one"
                                    :
                                    "a TLS 1.2 cipher suite which repeats an earlier one"
                                );
                        }

                        resolved.push_back( id );
                    }
                }

                /**
                 * @brief The names of the groups the linked OpenSSL implements for this context's
                 * versions, one per group and folded to lowercase
                 */

                static auto getImplementedGroupNames( SAA_in ::SSL_CTX* nativeSslContext )
                    -> std::vector< std::string >
                {
                    /*
                     * The names are references to OpenSSL's own constants and are not freed; the
                     * stack which holds them is the caller's
                     *
                     * Note that the sk_OPENSSL_CSTRING_* functions and
                     * SSL_CTX_get0_implemented_groups are macros and therefore they must not be
                     * qualified with the global namespace operator
                     */

                    class NamesDeleter
                    {
                    public:

                        void operator ()( SAA_in STACK_OF( OPENSSL_CSTRING )* names ) const NOEXCEPT
                        {
                            sk_OPENSSL_CSTRING_free( names );
                        }
                    };

                    const auto names = cpp::SafeUniquePtr< STACK_OF( OPENSSL_CSTRING ), NamesDeleter >::attach(
                        sk_OPENSSL_CSTRING_new_null()
                        );

                    BL_CHK_CRYPTO_API_NM( names );

                    BL_CHK_CRYPTO_API_NM(
                        SSL_CTX_get0_implemented_groups( nativeSslContext, 0 /* all */, names.get() )
                        );

                    std::vector< std::string > result;

                    for( int i = 0, count = sk_OPENSSL_CSTRING_num( names.get() ); i < count; ++i )
                    {
                        result.push_back(
                            str::ascii::to_lower_copy( std::string( sk_OPENSSL_CSTRING_value( names.get(), i ) ) )
                            );
                    }

                    return result;
                }

                /**
                 * @brief Refuses a profile unless each of its groups is one the linked OpenSSL
                 * implements, under the name it lists it by, unless none repeats, and unless at
                 * most four carry a key share mark
                 *
                 * There is no getter which returns a client's own group list, so this is
                 * membership rather than a probe. Names compare without regard to case, as OpenSSL
                 * compares them from 3.5; and only one spelling per group is a member, so an alias
                 * such as P-256 is refused and a repeat is a repeat of spelling - which matters,
                 * because OpenSSL drops a repeated group and the key share mark with it. The
                 * pseudo-names which select one of OpenSSL's own lists are not members either
                 *
                 * The four is OPENSSL_CLIENT_MAX_KEY_SHARES, which OpenSSL keeps internal
                 * (ssl/ssl_local.h on the 3.5 branch), hence stated here
                 */

                static void chkGroupNamesResolve(
                    SAA_in              ::SSL_CTX*                              nativeSslContext,
                    SAA_in              const std::vector< TlsGroup >&          groups
                    )
                {
                    if( groups.empty() )
                    {
                        return;
                    }

                    const auto implemented = getImplementedGroupNames( nativeSslContext );

                    std::vector< std::string > seen;

                    std::size_t keyShareCount = 0U;

                    for( const auto& group : groups )
                    {
                        const auto folded = str::ascii::to_lower_copy( group.name );

                        if( implemented.end() == std::find( implemented.begin(), implemented.end(), folded ) )
                        {
                            refuseTlsClientProfileName(
                                group.name,
                                "a group which the linked OpenSSL does not implement under that name"
                                );
                        }

                        if( seen.end() != std::find( seen.begin(), seen.end(), folded ) )
                        {
                            refuseTlsClientProfileName( group.name, "a group which repeats an earlier one" );
                        }

                        seen.push_back( folded );

                        if( group.keyShare && ++keyShareCount > 4U )
                        {
                            refuseTlsClientProfileName(
                                group.name,
                                "a fifth group for a key share, where OpenSSL sends at most four"
                                );
                        }
                    }
                }

                /**
                 * @brief Refuses a profile unless each of its signature algorithms resolves, on its
                 * own, to one algorithm the linked OpenSSL has, and unless none repeats
                 *
                 * ::SSL_CTX_set1_sigalgs_list returns 1 for one name exactly when it resolves to an
                 * available algorithm, so each name is applied alone, and the whole list replaces
                 * it afterwards. A repeat compares without regard to case, as OpenSSL compares;
                 * a repeat by an algorithm's second spelling is not caught, and OpenSSL keeps the
                 * first of the two (the note's 3.4 states that residual)
                 */

                static void chkSignatureAlgorithmNamesResolve(
                    SAA_in              ::SSL_CTX*                              nativeSslContext,
                    SAA_in              const std::vector< std::string >&       names
                    )
                {
                    std::vector< std::string > seen;

                    for( const auto& name : names )
                    {
                        if( 1 != SSL_CTX_set1_sigalgs_list( nativeSslContext, name.c_str() ) )
                        {
                            refuseTlsClientProfileName(
                                name,
                                "a signature algorithm which does not resolve to one the linked OpenSSL has"
                                );
                        }

                        const auto folded = str::ascii::to_lower_copy( name );

                        if( seen.end() != std::find( seen.begin(), seen.end(), folded ) )
                        {
                            refuseTlsClientProfileName( name, "a signature algorithm which repeats an earlier one" );
                        }

                        seen.push_back( folded );
                    }
                }

                /**
                 * @brief Validates every group name and joins the groups into an OpenSSL group
                 * list, a key share mark being the '*' prefix; an empty list means "keep OpenSSL's
                 * default"
                 */

                static auto buildGroupListFromProfile( SAA_in const std::vector< TlsGroup >& groups )
                    -> std::string
                {
                    std::string result;

                    for( const auto& group : groups )
                    {
                        if( ! TlsNameRules::isGroupNameAllowed( group.name ) )
                        {
                            refuseTlsClientProfileName( group.name, "a group by a name which is not a plain name" );
                        }

                        if( ! result.empty() )
                        {
                            result += ':';
                        }

                        if( group.keyShare )
                        {
                            result += '*';
                        }

                        result += group.name;
                    }

                    return result;
                }

                /**
                 * @brief Validates every signature algorithm name and joins them into an OpenSSL
                 * signature algorithm list; an empty list means "keep OpenSSL's default"
                 */

                static auto buildSignatureAlgorithmListFromNames( SAA_in const std::vector< std::string >& names )
                    -> std::string
                {
                    std::string result;

                    for( const auto& name : names )
                    {
                        if( ! TlsNameRules::isSignatureAlgorithmNameAllowed( name ) )
                        {
                            refuseTlsClientProfileName( name, "a signature algorithm by a name which is not a plain name" );
                        }

                        if( ! result.empty() )
                        {
                            result += ':';
                        }

                        result += name;
                    }

                    return result;
                }

                /**
                 * @brief Applies the ClientHello extension switches of a profile, each of which
                 * means "the extension is sent" when it is true
                 *
                 * Padding is in SSL_OP_ALL, which core's step 1 sets, and encrypt_then_mac is sent
                 * unless SSL_OP_NO_ENCRYPT_THEN_MAC is set, so both bits are set or cleared explicitly
                 * in both directions, and neither rests on how SSL_OP_ALL is composed or on a later
                 * change to step 1. Neither is a hardening bit: padding works around a bug
                 * (RFC 7685), and encrypt_then_mac applies only to the CBC suites, which the floor
                 * refuses (RFC 7366). They and the ticket bit are the three option bits core lets a
                 * shaper move
                 *
                 * status_request is fidelity only - no status callback is installed, so a stapled
                 * response is received and never evaluated. Requesting SCTs installs the
                 * permissive callback, which never fails a handshake, and makes OpenSSL request
                 * stapling as well on each connection. The ticket switch is the one D22 describes
                 */

                static void applyExtensionSwitches(
                    SAA_in              ::SSL_CTX*                              nativeSslContext,
                    SAA_in              const TlsClientProfile&                 profile
                    )
                {
                    if( profile.statusRequest )
                    {
#ifndef OPENSSL_NO_OCSP
                        BL_CHK_CRYPTO_API_NM(
                            SSL_CTX_set_tlsext_status_type( nativeSslContext, TLSEXT_STATUSTYPE_ocsp )
                            );
#else
                        BL_THROW(
                            NotSupportedException(),
                            BL_MSG()
                                << "A TLS client profile asks for status_request and the linked OpenSSL has no OCSP"
                            );
#endif
                    }

                    if( profile.signedCertificateTimestamp )
                    {
#ifndef OPENSSL_NO_CT
                        BL_CHK_CRYPTO_API_NM(
                            ::SSL_CTX_enable_ct( nativeSslContext, SSL_CT_VALIDATION_PERMISSIVE )
                            );
#else
                        BL_THROW(
                            NotSupportedException(),
                            BL_MSG()
                                << "A TLS client profile asks for SCTs and the linked OpenSSL has no certificate transparency"
                            );
#endif
                    }

                    if( profile.padding )
                    {
                        ( void ) ::SSL_CTX_set_options( nativeSslContext, SSL_OP_TLSEXT_PADDING );
                    }
                    else
                    {
                        ( void ) ::SSL_CTX_clear_options( nativeSslContext, SSL_OP_TLSEXT_PADDING );
                    }

                    if( profile.encryptThenMac )
                    {
                        ( void ) ::SSL_CTX_clear_options( nativeSslContext, SSL_OP_NO_ENCRYPT_THEN_MAC );
                    }
                    else
                    {
                        ( void ) ::SSL_CTX_set_options( nativeSslContext, SSL_OP_NO_ENCRYPT_THEN_MAC );
                    }

                    if( profile.sessionTicket )
                    {
                        ( void ) ::SSL_CTX_clear_options( nativeSslContext, SSL_OP_NO_TICKET );
                    }
                }

                /**
                 * @brief The shaper of a profile context: applies a TLS client profile to the context
                 * core has prepared
                 *
                 * Every name a profile carries must resolve on the linked OpenSSL to exactly one
                 * item of its kind, or the profile is refused naming it; then the lists, the group
                 * list with its key share marks, the signature algorithms and the status_request,
                 * SCT, padding and encrypt_then_mac switches are all applied. What each knob does on
                 * this OpenSSL is notes/plans/issues/l7-b-tls-spike-design.md 2 and 3
                 */

                static void applyProfile(
                    SAA_inout           ::SSL_CTX*                              nativeSslContext,
                    SAA_in              const TlsClientProfile&                 profile
                    )
                {
                    /*
                     * Every name is checked before any whole list is applied, so a bad name
                     * anywhere cannot leave a half configured context behind: first each by the
                     * name rule of its kind, which keeps the list languages away from OpenSSL and
                     * composes the four lists, then each by resolving it on this context - the
                     * members above say how. The probes leave this context's lists as the last of
                     * them set them, and the whole lists below replace that; a refusal takes the
                     * context with it
                     *
                     * The TLS 1.2 list carries the library's exclusion tokens after the profile's
                     * names and the TLS 1.3 one does not; buildCipherListFromNames says why
                     */

                    const auto cipherListTls12 =
                        buildCipherListFromNames( profile.cipherSuitesTls12, true /* appendExclusions */ );

                    const auto cipherListTls13 =
                        buildCipherListFromNames( profile.cipherSuitesTls13, false /* appendExclusions */ );

                    const auto groupList = buildGroupListFromProfile( profile.groups );

                    const auto signatureAlgorithmList =
                        buildSignatureAlgorithmListFromNames( profile.signatureAlgorithms );

                    chkCipherSuiteNamesResolve( nativeSslContext, profile.cipherSuitesTls12, false /* isTls13 */ );

                    chkCipherSuiteNamesResolve( nativeSslContext, profile.cipherSuitesTls13, true /* isTls13 */ );

                    chkGroupNamesResolve( nativeSslContext, profile.groups );

                    chkSignatureAlgorithmNamesResolve( nativeSslContext, profile.signatureAlgorithms );

                    /*
                     * The profile's cipher policy. Core has applied the hardened library default
                     * already, which stays when the profile names no TLS 1.2 suites, and core checks
                     * after the shaper that at least one TLS 1.2 suite is configured
                     */

                    if( ! cipherListTls12.empty() )
                    {
                        BL_CHK_CRYPTO_API_NM(
                            ::SSL_CTX_set_cipher_list( nativeSslContext, cipherListTls12.c_str() )
                            );
                    }

                    if( ! cipherListTls13.empty() )
                    {
                        BL_CHK_CRYPTO_API_NM(
                            ::SSL_CTX_set_ciphersuites( nativeSslContext, cipherListTls13.c_str() )
                            );
                    }

                    /*
                     * Each TLS 1.2 name passed its probe as its own suite's name, so on this
                     * OpenSSL the whole list configures each suite once and drops none. This stays
                     * so that a later OpenSSL which configured fewer is refused rather than trusted
                     */

                    if( ! profile.cipherSuitesTls12.empty() )
                    {
                        BL_CHK_CRYPTO_API(
                            profile.cipherSuitesTls12.size() ==
                                getConfiguredCipherSuites( nativeSslContext, false /* isTls13 */ ).size(),
                            "The TLS 1.2 cipher suites of a TLS client profile were not all configured"
                            );
                    }

                    /*
                     * The groups with their key share marks, and the signature algorithms. An
                     * empty list makes no call and keeps OpenSSL's default, as an empty suite list
                     * keeps the library's
                     *
                     * Note that SSL_CTX_set1_groups_list and SSL_CTX_set1_sigalgs_list are macros
                     * and therefore they must not be qualified with the global namespace operator
                     */

                    if( ! groupList.empty() )
                    {
                        BL_CHK_CRYPTO_API_NM( SSL_CTX_set1_groups_list( nativeSslContext, groupList.c_str() ) );
                    }

                    if( ! signatureAlgorithmList.empty() )
                    {
                        BL_CHK_CRYPTO_API_NM(
                            SSL_CTX_set1_sigalgs_list( nativeSslContext, signatureAlgorithmList.c_str() )
                            );
                    }

                    applyExtensionSwitches( nativeSslContext, profile );
                }

#endif // OPENSSL_VERSION_NUMBER >= 0x30500000L

            public:

                /**
                 * @brief Whether this build of OpenSSL can honor a TLS client profile (D2)
                 *
                 * A caller which offers impersonation as an option asks this rather than catching the
                 * NotSupportedException which create( ) below throws
                 */

                static bool isSupported() NOEXCEPT
                {
                    return isSupportedOnOpenSslVersion( OPENSSL_VERSION_NUMBER );
                }

                /**
                 * @brief Creates a client context which advertises a TLS client profile (design 3.3;
                 * D4, D22)
                 *
                 * The context is core's shaped client context: the protocol floor, the hardening
                 * options, security level 2 and the hardened cipher list, then the profile, applied
                 * by applyProfile( ) above, then the floor re-checked, the trust anchors shared with
                 * the process global client context and the session cache off. A profile moves none
                 * of the floor; of the option bits it moves only the three which harden nothing -
                 * padding, encrypt_then_mac and the ticket bit
                 *
                 * Session tickets are advertised when the profile asks for them, because a
                 * browser's first ClientHello carries the extension, and nothing is ever resumed:
                 * the session cache is off, as it is on the global client context. A real
                 * browser's later connections carry pre_shared_key and ours will not - that is a
                 * known and accepted fidelity gap (D22)
                 *
                 * Throws NotSupportedException on an OpenSSL below 3.5, or without the OCSP or CT a
                 * profile asks for, and SecurityException, naming the name, for a name it refuses
                 */

                static auto create( SAA_in const TlsClientProfile& profile )
                    -> cpp::SafeUniquePtr< asio::ssl::context >
                {
                    chkSupportedOnOpenSslVersion( OPENSSL_VERSION_NUMBER );

#if OPENSSL_VERSION_NUMBER >= 0x30500000L
                    return crypto::CryptoBase::createShapedAsioSslClientContext(
                        [ &profile ]( SAA_inout ::SSL_CTX* nativeSslContext ) -> void
                        {
                            applyProfile( nativeSslContext, profile );
                        }
                        );
#else
                    BL_UNUSED( profile );

                    /*
                     * Unreachable - the check above throws on every version below the threshold.
                     * It is spelled out rather than left to fall off the end of the function so
                     * that the compiler on that flavor sees a terminating path
                     */

                    BL_RIP_MSG( "A TLS client profile requires OpenSSL 3.5 or later" );
#endif
                }
            };

            typedef TlsProfileContextT<> TlsProfileContext;

        } // impersonation

    } // httpclient

} // bl

#endif /* __BL_HTTPCLIENT_IMPERSONATION_TLSPROFILECONTEXT_H_ */
