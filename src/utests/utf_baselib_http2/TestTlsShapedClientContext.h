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

#include <baselib/crypto/CryptoBase.h>
#include <baselib/crypto/ErrorHandling.h>

#include <baselib/core/BaseIncludes.h>

#include <utests/baselib/Utf.h>

/*
 * Tests for the shaped client contexts of crypto::CryptoBase::createShapedAsioSslClientContext:
 * what a shaper is handed, the floor which is re-checked after it, and the three option bits a
 * shaper may move; see notes/plans/issues/tls-impersonation-isolation-design.md 4 and 6.2
 *
 * The hook is declared from OpenSSL 1.1.1 onwards and this module is built on every devenv, so the
 * cases are compiled under the same condition
 */

#if OPENSSL_VERSION_NUMBER >= 0x10101000L

namespace utest
{
    namespace tlsshapedctx
    {
        /**
         * @brief The names of the suites a context has configured, both halves, in the order
         * OpenSSL keeps them
         *
         * Note that sk_SSL_CIPHER_num and sk_SSL_CIPHER_value are macros and therefore they must
         * not be qualified with the global namespace operator
         */

        inline auto getCipherNames( SAA_in ::SSL_CTX* nativeSslContext ) -> std::vector< std::string >
        {
            const auto* const ciphers = ::SSL_CTX_get_ciphers( nativeSslContext );

            BL_CHK_CRYPTO_API_NM( ciphers );

            std::vector< std::string > names;

            for( int i = 0, count = sk_SSL_CIPHER_num( ciphers ); i < count; ++i )
            {
                names.push_back( ::SSL_CIPHER_get_name( sk_SSL_CIPHER_value( ciphers, i ) ) );
            }

            return names;
        }

        /**
         * @brief A context carrying step 1 alone, or step 1 and step 2's default, made the way the
         * hook makes its own - what a shaped context is compared against
         */

        inline auto createReferenceContext( SAA_in const bool withDefaultCipherPolicy )
            -> bl::cpp::SafeUniquePtr< bl::asio::ssl::context >
        {
            auto context = bl::cpp::SafeUniquePtr< bl::asio::ssl::context >::attach(
                new bl::asio::ssl::context( bl::asio::ssl::context::sslv23 )
                );

            bl::crypto::detail::CryptoInit::initNativeSslProtocolPolicy( context -> native_handle() );

            if( withDefaultCipherPolicy )
            {
                bl::crypto::detail::CryptoInit::initNativeSslDefaultCipherPolicy( context -> native_handle() );
            }

            return context;
        }

        /**
         * @brief Leaves an error on this thread's OpenSSL error queue, as a failed call does, by
         * failing one on a context of its own
         */

        inline void queueAnOpenSslError()
        {
            bl::asio::ssl::context scratch( bl::asio::ssl::context::sslv23 );

            UTF_REQUIRE( 0 == ::SSL_CTX_set_cipher_list( scratch.native_handle(), "NoSuchCipherSuite" ) );

            UTF_REQUIRE( 0 != ::ERR_peek_error() );
        }

    } // tlsshapedctx

} // utest

/**
 * @brief A shaper which does nothing gets the library policy whole: step 1, step 2's default, the
 * shared trust anchors and the session cache off
 *
 * Note that SSL_CTX_get_min_proto_version and SSL_CTX_get_session_cache_mode are macros and
 * therefore they must not be qualified with the global namespace operator
 */

UTF_AUTO_TEST_CASE( TlsShapedClientContext_UnshapedContextKeepsTheLibraryPolicyTests )
{
    using namespace bl;
    using namespace utest::tlsshapedctx;

    const auto context = crypto::CryptoBase::createShapedAsioSslClientContext(
        []( SAA_inout ::SSL_CTX* /* nativeSslContext */ ) -> void
        {
        }
        );

    ::SSL_CTX* const native = context -> native_handle();

    const auto reference = createReferenceContext( true /* withDefaultCipherPolicy */ );

    UTF_REQUIRE_EQUAL( ::SSL_CTX_get_security_level( native ), 2 );

    UTF_REQUIRE_EQUAL( static_cast< int >( SSL_CTX_get_min_proto_version( native ) ), TLS1_2_VERSION );

    UTF_REQUIRE( ::SSL_CTX_get_options( reference -> native_handle() ) == ::SSL_CTX_get_options( native ) );

    UTF_REQUIRE( getCipherNames( reference -> native_handle() ) == getCipherNames( native ) );

    UTF_REQUIRE(
        ::SSL_CTX_get_cert_store( crypto::CryptoBase::getAsioSslContext().native_handle() ) ==
            ::SSL_CTX_get_cert_store( native )
        );

    UTF_REQUIRE_EQUAL( SSL_CTX_get_session_cache_mode( native ), static_cast< long >( SSL_SESS_CACHE_OFF ) );

    UTF_CHECK( 0 == crypto::detail::getFirstError().value() );
}

/**
 * @brief What a shaper is handed: step 1 and step 2's default, already applied
 *
 * That is the order the shaper of a TLS client profile relies on - a profile which names no TLS 1.2
 * suites keeps the hardened list - so a hook which called the shaper before either step fails here
 */

UTF_AUTO_TEST_CASE( TlsShapedClientContext_ShaperIsHandedTheLibraryPolicyTests )
{
    using namespace bl;
    using namespace utest::tlsshapedctx;

    struct Handed
    {
        bool                            called;
        int                             securityLevel;
        long                            minimumVersion;
        std::uint64_t                   options;
        std::vector< std::string >      cipherNames;
    };

    Handed handed = { false, -1, 0, 0U, std::vector< std::string >() };

    ( void ) crypto::CryptoBase::createShapedAsioSslClientContext(
        [ &handed ]( SAA_inout ::SSL_CTX* nativeSslContext ) -> void
        {
            handed.called = true;
            handed.securityLevel = ::SSL_CTX_get_security_level( nativeSslContext );
            handed.minimumVersion = SSL_CTX_get_min_proto_version( nativeSslContext );
            handed.options = ::SSL_CTX_get_options( nativeSslContext );
            handed.cipherNames = getCipherNames( nativeSslContext );
        }
        );

    const auto reference = createReferenceContext( true /* withDefaultCipherPolicy */ );

    UTF_REQUIRE( handed.called );

    UTF_REQUIRE_EQUAL( handed.securityLevel, 2 );

    UTF_REQUIRE_EQUAL( static_cast< int >( handed.minimumVersion ), TLS1_2_VERSION );

    UTF_REQUIRE( static_cast< std::uint64_t >( ::SSL_CTX_get_options( reference -> native_handle() ) ) == handed.options );

    UTF_REQUIRE( getCipherNames( reference -> native_handle() ) == handed.cipherNames );
}

/**
 * @brief A shaper which moves the floor is refused, each way a shape could move it, and every
 * refusal leaves the error queue empty
 *
 * An error queued before the call is someone else's and refuses nothing: the queue is cleared before the
 * context is built - by the hook, and by Boost.Asio's context constructor too - which the last pair shows
 */

UTF_AUTO_TEST_CASE( TlsShapedClientContext_ShaperThatMovesTheFloorIsRefusedTests )
{
    using namespace bl;
    using namespace utest::tlsshapedctx;

    UTF_CHECK_THROW_MESSAGE(
        crypto::CryptoBase::createShapedAsioSslClientContext(
            []( SAA_inout ::SSL_CTX* nativeSslContext ) -> void
            {
                BL_CHK_CRYPTO_API_NM( ::SSL_CTX_set_cipher_list( nativeSslContext, "DEFAULT:@SECLEVEL=0" ) );
            }
            ),
        SystemException,
        "moved the OpenSSL security level"
        );

    UTF_CHECK( 0 == ::ERR_peek_error() );

    UTF_CHECK_THROW_MESSAGE(
        crypto::CryptoBase::createShapedAsioSslClientContext(
            []( SAA_inout ::SSL_CTX* nativeSslContext ) -> void
            {
                BL_CHK_CRYPTO_API_NM( ::SSL_CTX_set_min_proto_version( nativeSslContext, TLS1_VERSION ) );
            }
            ),
        SystemException,
        "moved the minimum protocol version"
        );

    UTF_CHECK( 0 == ::ERR_peek_error() );

    UTF_CHECK_THROW_MESSAGE(
        crypto::CryptoBase::createShapedAsioSslClientContext(
            []( SAA_inout ::SSL_CTX* nativeSslContext ) -> void
            {
                ( void ) ::SSL_CTX_clear_options( nativeSslContext, SSL_OP_NO_TLSv1 );
            }
            ),
        SystemException,
        "moved an option bit"
        );

    UTF_CHECK( 0 == ::ERR_peek_error() );

    UTF_CHECK_THROW_MESSAGE(
        crypto::CryptoBase::createShapedAsioSslClientContext(
            []( SAA_inout ::SSL_CTX* /* nativeSslContext */ ) -> void
            {
                queueAnOpenSslError();
            }
            ),
        SystemException,
        "left an error on the OpenSSL error queue"
        );

    UTF_CHECK( 0 == ::ERR_peek_error() );

    queueAnOpenSslError();

    UTF_CHECK_NO_THROW(
        crypto::CryptoBase::createShapedAsioSslClientContext(
            []( SAA_inout ::SSL_CTX* /* nativeSslContext */ ) -> void
            {
            }
            )
        );

    UTF_CHECK( 0 == ::ERR_peek_error() );
}

/**
 * @brief The three option bits a shaper may move are accepted, moved the way a profile moves them,
 * and every other bit stays as step 1 left it
 */

UTF_AUTO_TEST_CASE( TlsShapedClientContext_MovableOptionBitsAreAcceptedTests )
{
    using namespace bl;
    using namespace utest::tlsshapedctx;

    const auto context = crypto::CryptoBase::createShapedAsioSslClientContext(
        []( SAA_inout ::SSL_CTX* nativeSslContext ) -> void
        {
            ( void ) ::SSL_CTX_clear_options( nativeSslContext, SSL_OP_NO_TICKET | SSL_OP_TLSEXT_PADDING );
            ( void ) ::SSL_CTX_set_options( nativeSslContext, SSL_OP_NO_ENCRYPT_THEN_MAC );
        }
        );

    const auto reference = createReferenceContext( false /* withDefaultCipherPolicy */ );

    const std::uint64_t before = ::SSL_CTX_get_options( reference -> native_handle() );
    const std::uint64_t after = ::SSL_CTX_get_options( context -> native_handle() );

    /*
     * Step 1 sets the ticket and the padding bits and leaves encrypt_then_mac on, so each of the
     * three really moved
     */

    UTF_REQUIRE( 0U != ( before & SSL_OP_NO_TICKET ) );
    UTF_REQUIRE( 0U != ( before & SSL_OP_TLSEXT_PADDING ) );
    UTF_REQUIRE( 0U == ( before & SSL_OP_NO_ENCRYPT_THEN_MAC ) );

    const std::uint64_t cleared = SSL_OP_NO_TICKET | SSL_OP_TLSEXT_PADDING;

    UTF_REQUIRE( ( ( before & ~cleared ) | SSL_OP_NO_ENCRYPT_THEN_MAC ) == after );

    UTF_CHECK( 0 == crypto::detail::getFirstError().value() );
}

/**
 * @brief A shaper which leaves no TLS 1.2 suite configured is refused
 *
 * A cipher list which selects nothing fails, and leaves the context holding the TLS 1.3 suites
 * alone - which is the state this refusal exists for. The shaper ignores the failure and clears the
 * error it queued, so that the refusal is this one rather than the error queue's
 */

UTF_AUTO_TEST_CASE( TlsShapedClientContext_ShaperThatLeavesNoTls12SuiteIsRefusedTests )
{
    using namespace bl;
    using namespace utest::tlsshapedctx;

    UTF_CHECK_THROW_MESSAGE(
        crypto::CryptoBase::createShapedAsioSslClientContext(
            []( SAA_inout ::SSL_CTX* nativeSslContext ) -> void
            {
                ( void ) ::SSL_CTX_set_cipher_list( nativeSslContext, "NoSuchCipherSuite" );

                ( void ) ::ERR_clear_error();
            }
            ),
        SystemException,
        "No usable TLS cipher suites are configured"
        );

    UTF_CHECK( 0 == ::ERR_peek_error() );
}

#endif // OPENSSL_VERSION_NUMBER >= 0x10101000L
