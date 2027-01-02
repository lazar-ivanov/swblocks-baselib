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

#ifndef __UTEST_TESTCONNECTIONCLIENTCONTEXT_H_
#define __UTEST_TESTCONNECTIONCLIENTCONTEXT_H_

#include <baselib/httpclient/ClientConnectionTaskBase.h>

#include <baselib/tasks/AsioSslStreamWrapper.h>
#include <baselib/tasks/TcpSslStrandedStreams.h>

#include <baselib/crypto/CryptoBase.h>

#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Http2TlsTestServer.h>
#include <utests/baselib/UtfCrypto.h>
#include <utests/baselib/Utf.h>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

/*
 * A connection's TLS client context, and the one fallback a connection refuses - CS-12
 * (notes/plans/issues/l7-f-wiring-design.md 3.1, 3.4 and 7, step 1)
 *
 * THE CONTEXT. ClientConnectionConfig::clientContext reaches the stranded TLS policy, which builds
 * every stream of the connection on it; empty is the process global context, as before. It is what
 * a browser profile's TLS layer rides on in L7-F. The stream takes its own share of the context,
 * because a connected stream outlives the task which built it: the task hands it on to a driver
 *
 * THE FALLBACK. A peer which selects no ALPN protocol leaves a connection to HTTP/1.1 (design 5.5),
 * except where the connection offered protocols without http/1.1 - the h2-only key's offer, or a
 * session's configured for h2 alone - since the request it was opened for may be a streaming upload,
 * which HTTP/1.1 cannot carry. Such a connection now fails, naming why. No case before this one
 * offered such a list to such a peer
 *
 * The task under test is the connection task itself, ClientConnectionTaskBaseT over the stranded TLS
 * policy, with utests/baselib/Http2DriverTestUtils.h's fallback factory as its only driver: every
 * case here that connects either ends on HTTP/1.1 or fails before a driver exists, so no HTTP/2
 * driver is built. The peer is utests/baselib/Http2TlsTestServer.h's, with the ALPN preference each
 * case gives it
 */

namespace utest
{
    namespace h2connectcontext
    {
        typedef bl::om::ObjectImpl
            <
                bl::tasks::ClientConnectionTaskBaseT< bl::tasks::TcpSslSocketAsyncStrandedBase >
            >
            TlsConnectTaskImpl;

        /**
         * @brief How many TLS handshakes have started on a context makeCountingContext( ) built
         *
         * SSL_CB_HANDSHAKE_START is reported for the handshake and, on TLS 1.3, for a post-handshake
         * message exchange as well, so a connection made on the context moves this by one or more,
         * and a connection made on any other context does not move it at all
         */

        inline std::atomic< int >& handshakeStarts()
        {
            static std::atomic< int > g_handshakeStarts( 0 );

            return g_handshakeStarts;
        }

        inline void countHandshakeStarts(
            SAA_in          const ::SSL*                                        ssl,
            SAA_in          const int                                           where,
            SAA_in          const int                                           ret
            )
        {
            BL_UNUSED( ssl );
            BL_UNUSED( ret );

            if( 0 != ( where & SSL_CB_HANDSHAKE_START ) )
            {
                ++handshakeStarts();
            }
        }

        /**
         * @brief A client context of a connection's own, built the way a browser profile's is -
         * through the shaped-context hook, on the library's floor - and told apart from the global
         * context by nothing but its info callback
         */

        inline auto makeCountingContext() -> std::shared_ptr< bl::asio::ssl::context >
        {
            auto context = bl::crypto::CryptoBase::createShapedAsioSslClientContext(
                []( SAA_inout ::SSL_CTX* nativeSslContext ) -> void
                {
                    ::SSL_CTX_set_info_callback( nativeSslContext, &countHandshakeStarts );
                }
                );

            return std::shared_ptr< bl::asio::ssl::context >( context.release() );
        }

        /**
         * @brief A stream policy which is given a server's context and a client's
         */

        template
        <
            typename E = void
        >
        class TwoContextsProbeT : public bl::tasks::TcpSslSocketAsyncStrandedBase
        {
            BL_CTR_DEFAULT( TwoContextsProbeT, protected )
            BL_DECLARE_OBJECT_IMPL( TwoContextsProbeT )

        public:

            typedef bl::tasks::TcpSslSocketAsyncStrandedBase                    base_type;

            void buildStream(
                SAA_inout       bl::asio::io_service&                           aioService,
                SAA_in          const std::shared_ptr< bl::asio::ssl::context >& clientContext
                )
            {
                base_type::initServerContext(
                    test::UtfCrypto::getDefaultServerKey(),
                    test::UtfCrypto::getDefaultServerCertificate()
                    );

                base_type::setClientContext( bl::cpp::copy( clientContext ) );

                base_type::createSocket( aioService, "localhost", "443" );
            }
        };

        typedef bl::om::ObjectImpl< TwoContextsProbeT<> >                       TwoContextsProbe;

        inline auto preferenceOf( SAA_in const std::string& identifier ) -> std::vector< std::string >
        {
            std::vector< std::string > preference;

            preference.push_back( identifier );

            return preference;
        }

        /**
         * @brief One connection to a TLS peer with the given ALPN preference, run to its end; the
         * check gets the finished task and what the fallback factory was asked for
         */

        template
        <
            typename CALLABLE
        >
        inline void connectOnce(
            SAA_in          const std::string&                                  peerPreference,
            SAA_in          const bl::tasks::ClientConnectionConfig&            config,
            SAA_in          const CALLABLE&                                     check
            )
        {
            using namespace bl;
            using namespace bl::tasks;
            using namespace utest::h2driver;

            const auto peer = utest::h2peer::makeTlsPeer( preferenceOf( peerPreference ) );

            withPeer(
                peer,
                [ & ]( SAA_in const unsigned short port ) -> void
                {
                    const auto record = std::make_shared< FallbackRecord >();

                    const auto connectTask = TlsConnectTaskImpl::createInstance(
                        makeKey( "https", "localhost", port ),
                        makeFallbackFactory< TcpSslSocketAsyncStrandedBase >( record ),
                        ProxyConfig::none(),
                        cpp::copy( config ),
                        false /* logExceptions */
                        );

                    runDriver( connectTask, []() -> void {} );

                    check( om::qi< Task >( connectTask ), *record );
                }
                );
        }

        inline auto offerOf( SAA_in const std::vector< std::string >& identifiers )
            -> bl::tasks::ClientConnectionConfig
        {
            bl::tasks::ClientConnectionConfig config;

            config.alpnOffer = identifiers;

            return config;
        }

    } // h2connectcontext

} // utest

/**
 * @brief A stream built on a client context of its own keeps that context alive for as long as it
 * exists, and no longer; one built without it is refused, and so is one with a server's context beside it
 */

UTF_AUTO_TEST_CASE( H2Connect_StreamKeepsItsOwnClientContextTests )
{
    using namespace bl;
    using namespace utest::h2connectcontext;

    asio::io_service aioService;

    const asio::strand_t strand( asio::make_strand( aioService ) );

    auto context = makeCountingContext();

    const std::weak_ptr< asio::ssl::context > watch( context );

    {
        const tasks::AsioSslStreamWrapper stream( strand, "localhost", "443", context );

        context.reset();

        /*
         * The stream's share is now the only one, and it is what keeps the context
         */

        UTF_REQUIRE( ! watch.expired() );
        UTF_REQUIRE_EQUAL( watch.use_count(), 1L );
    }

    UTF_REQUIRE( watch.expired() );

    UTF_REQUIRE_THROW_MESSAGE(
        tasks::AsioSslStreamWrapper( strand, "localhost", "443", std::shared_ptr< asio::ssl::context >() ),
        ArgumentException,
        "A stream built on a client context of its own requires that context"
        );

    UTF_REQUIRE_THROW_MESSAGE(
        TwoContextsProbe::createInstance() -> buildStream( aioService, makeCountingContext() ),
        ArgumentException,
        "A TLS stream cannot be built on a server context and a client context of its own at once"
        );
}

/**
 * @brief A connection given a client context handshakes on it, and one given none handshakes on the
 * global context, as every connection did before
 */

UTF_AUTO_TEST_CASE( H2Connect_HandshakeRunsOnTheConfiguredClientContextTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::h2driver;
    using namespace utest::h2connectcontext;

    const auto context = makeCountingContext();

    const auto before = handshakeStarts().load();

    auto config = ClientConnectionConfig::forcedHttp11();

    config.clientContext = context;

    connectOnce(
        "http/1.1",
        config,
        [ & ]( SAA_in const om::ObjPtr< Task >& task, SAA_in const FallbackRecord& record ) -> void
        {
            chkTaskSucceeded( task );

            UTF_REQUIRE_EQUAL( record.creations, 1U );
            UTF_REQUIRE_EQUAL( record.alpn, std::string( "http/1.1" ) );
        }
        );

    const auto afterOwn = handshakeStarts().load();

    UTF_REQUIRE( afterOwn > before );

    /*
     * The same connection with no context of its own: the global context's handshake does not
     * reach this context's callback
     */

    connectOnce(
        "http/1.1",
        ClientConnectionConfig::forcedHttp11(),
        [ & ]( SAA_in const om::ObjPtr< Task >& task, SAA_in const FallbackRecord& record ) -> void
        {
            chkTaskSucceeded( task );

            UTF_REQUIRE_EQUAL( record.creations, 1U );
        }
        );

    UTF_REQUIRE_EQUAL( handshakeStarts().load(), afterOwn );
}

/**
 * @brief A connection which offered protocols without http/1.1 fails when its peer selects
 * nothing, naming why, and no driver is built for it
 *
 * Red before CS-12, deterministically: the connection fell back to HTTP/1.1, so the task succeeded
 * and the fallback factory built one driver
 */

UTF_AUTO_TEST_CASE( H2Connect_TlsNoAlpnSelectionWithoutHttp11FailsTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::h2driver;
    using namespace utest::h2connectcontext;

    /*
     * The h2-only key's offer, which is also a session's configured for h2 alone, and an offer
     * naming two protocols, neither of them http/1.1. The peer prefers one the client does not
     * offer, so it selects nothing (SSL_TLSEXT_ERR_NOACK, as H2Driver_TlsAlpnNoOverlapSelectsNothingTests
     * pins in utf_baselib_h2client3)
     */

    std::vector< std::vector< std::string > > offers;

    offers.push_back( preferenceOf( "h2" ) );

    offers.push_back( preferenceOf( "h2" ) );
    offers.back().push_back( "spdy/3.1" );

    for( const auto& offer : offers )
    {
        connectOnce(
            "h3",
            offerOf( offer ),
            []( SAA_in const om::ObjPtr< Task >& task, SAA_in const FallbackRecord& record ) -> void
            {
                UTF_REQUIRE( task -> isFailed() );

                UTF_REQUIRE(
                    cpp::contains(
                        exceptionMessageOf( task ),
                        std::string(
                            "The peer selected no ALPN protocol, and this connection did not offer "
                            "http/1.1, so it cannot fall back to HTTP/1.1"
                            )
                        )
                    );

                UTF_REQUIRE_EQUAL( record.creations, 0U );
            }
            );
    }
}

/**
 * @brief The fallback which stays: an offer which names http/1.1, and an empty offer, which sends no
 * ALPN at all - both end on HTTP/1.1 with no identifier when the peer selects nothing
 *
 * Green on both sides of CS-12: what must not move
 */

UTF_AUTO_TEST_CASE( H2Connect_TlsNoAlpnSelectionStillFallsBackTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::h2driver;
    using namespace utest::h2connectcontext;

    std::vector< std::vector< std::string > > offers;

    offers.push_back( std::vector< std::string >() );

    offers.push_back( preferenceOf( "h2" ) );
    offers.back().push_back( "http/1.1" );

    for( const auto& offer : offers )
    {
        connectOnce(
            "h3",
            offerOf( offer ),
            []( SAA_in const om::ObjPtr< Task >& task, SAA_in const FallbackRecord& record ) -> void
            {
                chkTaskSucceeded( task );

                UTF_REQUIRE_EQUAL( record.creations, 1U );
                UTF_REQUIRE( record.alpn.empty() );
            }
            );
    }
}

#endif /* __UTEST_TESTCONNECTIONCLIENTCONTEXT_H_ */
