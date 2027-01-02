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

#ifndef __UTEST_HTTP1DRIVERTLSTESTUTILS_H_
#define __UTEST_HTTP1DRIVERTLSTESTUTILS_H_

#include <baselib/httpclient/Http1ConnectionTask.h>
#include <baselib/httpclient/ClientConnectionTaskBase.h>
#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/tasks/TcpSslStrandedStreams.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>

#include <baselib/crypto/CryptoBase.h>

#include <baselib/core/AsioSSL.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <utests/baselib/Http1DriverTestUtils.h>
#include <utests/baselib/UtfCrypto.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * The TLS side of the HTTP/1.1 suites - lifted here by CS-1 of astra's second review from
 * utf_baselib_httpclient8/TestHttp1DriverTlsTruncation.h, where its peer was written
 *
 * It lives here and not in a module directory because several modules need it, and a test header
 * may never be included across module directories (src/utests/AGENTS.md): utf_baselib_httpclient8
 * carries D1's cases and utf_baselib_httpclient12 D2's TLS pair, and utf_baselib_httpclient5 and
 * utf_baselib_httpclient10 run the peer in their session and driver cases over TLS.
 *
 * The peer is the tree's ONE TLS HTTP/1.1 peer: CS-5 (owed-list row I3) made it the union of the
 * three copies parallel lanes had written - this one, utf_baselib_httpclient5's and 10's
 */

namespace utest
{
    namespace http1drivertls
    {
        enum : std::size_t
        {
            /**
             * @brief How long the peer waits for something that IS coming
             */

            WAIT_IN_MILLISECONDS                = 30000U,
        };

        /**
         * @brief class TlsPeer - a loopback HTTP/1.1 peer over TLS which runs a canned script on
         * one connection and records HOW its stream ended
         *
         * The shape every copy had - ephemeral IPv4 loopback port, the script on a worker thread,
         * the client connecting to "localhost" so that the test server certificate's name
         * verifies, and "http/1.1" alone as the ALPN preference - and the UNION of what their cases
         * use: the two ways a SERVER ends a TLS stream and the script-end rendezvous (httpclient8's
         * and 12's), the recorded ending and the octet count (httpclient5's). observeStreamEnd( )
         * therefore records the ending AND returns it, and readRequestHead( ) counts what it reads:
         * each case reads only the half it needs
         */

        class TlsPeer
        {
            BL_NO_COPY_OR_MOVE( TlsPeer )

        public:

            typedef bl::asio::ssl::stream< bl::asio::ip::tcp::socket >          sslstream_t;

            typedef bl::cpp::function
            <
                void (
                    SAA_inout       TlsPeer&                                    peer,
                    SAA_inout       sslstream_t&                                stream
                    )
            >
            script_t;

            TlsPeer( SAA_in script_t&& script )
                :
                m_serverContext(
                    bl::crypto::CryptoBase::createAsioSslServerContext(
                        test::UtfCrypto::getDefaultServerKey(),
                        test::UtfCrypto::getDefaultServerCertificate()
                        )
                    ),
                m_acceptor( m_ioService ),
                m_port( 0U ),
                m_script( BL_PARAM_FWD( script ) ),
                m_released( false ),
                m_hasScriptEnded( false ),
                m_hasStreamEnded( false ),
                m_octetsRead( 0U )
            {
                std::vector< std::string > preference;

                preference.push_back( "http/1.1" );

                bl::crypto::CryptoBase::setAlpnServerPreference( *m_serverContext, preference );

                const bl::asio::ip::tcp::endpoint endpoint(
                    bl::asio::ip::address_v4::loopback(),
                    0 /* ephemeral */
                    );

                m_acceptor.open( endpoint.protocol() );
                m_acceptor.bind( endpoint );
                m_acceptor.listen();

                m_port = m_acceptor.local_endpoint().port();

                m_thread.reset( new bl::os::thread( bl::cpp::bind( &TlsPeer::run, this ) ) );
            }

            ~TlsPeer() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                release();

                {
                    /*
                     * Closing the acceptor does not reliably wake a worker already blocked in
                     * accept( ), so one throwaway connection does it - harmless when the script
                     * has already run
                     */

                    bl::eh::error_code ec;

                    bl::asio::io_service ioService;
                    bl::asio::ip::tcp::socket socket( ioService );

                    socket.connect(
                        bl::asio::ip::tcp::endpoint(
                            bl::asio::ip::address_v4::loopback(),
                            m_port
                            ),
                        ec
                        );

                    socket.close( ec );
                }

                bl::os::safeThreadJoin( *m_thread );

                BL_NOEXCEPT_END()
            }

            bl::os::port_t port() const NOEXCEPT
            {
                return m_port;
            }

            void record( SAA_in std::string&& what )
            {
                BL_MUTEX_GUARD( m_lock );

                m_records.push_back( BL_PARAM_FWD( what ) );

                m_cv.notify_all();
            }

            auto records() const -> std::vector< std::string >
            {
                BL_MUTEX_GUARD( m_lock );

                return m_records;
            }

            auto failure() const -> std::string
            {
                BL_MUTEX_GUARD( m_lock );

                return m_failure;
            }

            void release()
            {
                BL_MUTEX_GUARD( m_lock );

                m_released = true;

                m_cv.notify_all();
            }

            void waitForRelease()
            {
                bl::os::mutex_unique_lock guard( m_lock );

                ( void ) m_cv.wait_for(
                    guard,
                    bl::os::chrono::milliseconds( static_cast< std::size_t >( WAIT_IN_MILLISECONDS ) ),
                    [ this ]() -> bool
                    {
                        return m_released;
                    }
                    );
            }

            /**
             * @brief Blocks until the script has returned, or the bound expires
             *
             * THE RENDEZVOUS THE CASES TEAR DOWN ON. Every script here ends by waiting for the
             * client's answer to the ending it chose, so a script which has returned is a peer
             * which has seen the driver observe that ending and close - signalled inside the
             * record lock, so the case has a happens-before with everything the script recorded
             */

            bool waitForScriptEnd() const
            {
                bl::os::mutex_unique_lock guard( m_lock );

                return m_cv.wait_for(
                    guard,
                    bl::os::chrono::milliseconds( static_cast< std::size_t >( WAIT_IN_MILLISECONDS ) ),
                    [ this ]() -> bool
                    {
                        return m_hasScriptEnded;
                    }
                    );
            }

            /**
             * @brief Blocks until observeStreamEnd( ) has settled how this stream ended
             */

            bool waitForStreamEnd() const
            {
                bl::os::mutex_unique_lock guard( m_lock );

                return m_cv.wait_for(
                    guard,
                    bl::os::chrono::milliseconds( static_cast< std::size_t >( WAIT_IN_MILLISECONDS ) ),
                    [ this ]() -> bool
                    {
                        return m_hasStreamEnded;
                    }
                    );
            }

            auto streamEndCode() const -> bl::eh::error_code
            {
                BL_MUTEX_GUARD( m_lock );

                return m_streamEndCode;
            }

            /**
             * @brief Every octet this peer took off the TLS stream after the handshake
             */

            std::size_t octetsRead() const NOEXCEPT
            {
                BL_MUTEX_GUARD( m_lock );

                return m_octetsRead;
            }

            /*
             * The script vocabulary - all synchronous, all on the worker thread
             */

            /**
             * @brief Reads to the end of the request head and stops there
             */

            auto readRequestHead( SAA_inout sslstream_t& stream ) -> std::string
            {
                std::string data;

                char buffer[ 1024 ];

                while( std::string::npos == data.find( "\r\n\r\n" ) )
                {
                    bl::eh::error_code ec;

                    const auto transferred =
                        stream.read_some( bl::asio::buffer( buffer, sizeof( buffer ) ), ec );

                    countOctets( transferred );

                    if( ec || 0U == transferred )
                    {
                        break;
                    }

                    data.append( buffer, transferred );
                }

                return data;
            }

            static void send(
                SAA_inout       sslstream_t&                                    stream,
                SAA_in          const std::string&                              data
                )
            {
                bl::eh::error_code ec;

                ( void ) bl::asio::write( stream, bl::asio::buffer( data ), ec );
            }

            /**
             * @brief ENDS THE STREAM WITHOUT A close_notify - the transport's FIN and nothing else
             *
             * The send side of the TRANSPORT is shut down under the TLS session, so the client's
             * next read finds the byte stream over with no closure alert before it, which is the
             * truncation of RFC 9112 section 9.8. The receive side stays open, and that is what
             * lets observeStreamEnd( ) take the client's own answer afterwards instead of closing
             * on it - a close with the client's close_notify unread would put a reset on the wire
             */

            static void endWithoutCloseNotify( SAA_inout sslstream_t& stream )
            {
                bl::eh::error_code ec;

                stream.next_layer().shutdown( bl::asio::ip::tcp::socket::shutdown_send, ec );
            }

            /**
             * @brief ENDS THE STREAM WITH A close_notify, and waits for the client's in answer
             *
             * asio's synchronous shutdown( ) sends the alert and then reads until the client's own
             * arrives, which it does when the client closes the connection on the ending - so what
             * it returns is how the client answered: nothing, when its close_notify came back, and
             * the truncation, when it did not
             */

            static auto endWithCloseNotify( SAA_inout sslstream_t& stream ) -> bl::eh::error_code
            {
                bl::eh::error_code ec;

                stream.shutdown( ec );

                return ec;
            }

            /**
             * @brief Reads until the stream ends, records the code it ended with and returns it
             *
             * asio::error::eof means the client sent a close_notify and this peer processed it;
             * asio.ssl.stream:1 means the client's transport ended without one - the same mapping
             * the endings above rely on, from this side
             */

            auto observeStreamEnd( SAA_inout sslstream_t& stream ) -> bl::eh::error_code
            {
                char buffer[ 16U * 1024U ];

                for( ;; )
                {
                    bl::eh::error_code ec;

                    const auto transferred =
                        stream.read_some( bl::asio::buffer( buffer, sizeof( buffer ) ), ec );

                    countOctets( transferred );

                    if( ec )
                    {
                        BL_MUTEX_GUARD( m_lock );

                        m_streamEndCode = ec;
                        m_hasStreamEnded = true;

                        m_cv.notify_all();

                        return ec;
                    }
                }
            }

            /**
             * @brief Whether the peer received a TLS close_notify before the stream ended
             */

            static bool isCloseNotify( SAA_in const bl::eh::error_code& ec ) NOEXCEPT
            {
                return ec == bl::asio::error::eof;
            }

            /**
             * @brief Whether a code is the truncated TLS stream - spelled the way TcpSslBaseTasks.h's
             * isExpectedSslErrorCode( ) spells it, so that an assertion reads the same as the
             * library's own predicate for the same ending
             */

            static bool isTruncated( SAA_in const bl::eh::error_code& ec ) NOEXCEPT
            {
                return std::string( "asio.ssl.stream" ) == ec.category().name() && 1 == ec.value();
            }

            static auto describe( SAA_in const bl::eh::error_code& ec ) -> std::string
            {
                if( ! ec )
                {
                    return "success";
                }

                return std::string( ec.category().name() ) +
                    ":" +
                    bl::utils::lexical_cast< std::string >( ec.value() ) +
                    " (" +
                    ec.message() +
                    ")";
            }

            static auto requestLineOf( SAA_in const std::string& request ) -> std::string
            {
                const auto pos = request.find( "\r\n" );

                return std::string::npos == pos ? request : request.substr( 0U, pos );
            }

        private:

            void countOctets( SAA_in const std::size_t transferred )
            {
                BL_MUTEX_GUARD( m_lock );

                m_octetsRead += transferred;
            }

            void run()
            {
                sslstream_t stream( m_ioService, *m_serverContext );

                try
                {
                    bl::eh::error_code ec;

                    m_acceptor.accept( stream.next_layer(), ec );

                    if( ec )
                    {
                        record( "accept-failed" );

                        return;
                    }

                    stream.handshake( bl::asio::ssl::stream_base::server, ec );

                    if( ec )
                    {
                        record( "handshake-failed:" + describe( ec ) );

                        return;
                    }

                    m_script( *this, stream );
                }
                catch( std::exception& e )
                {
                    BL_MUTEX_GUARD( m_lock );

                    m_failure = bl::eh::diagnostic_information( e );

                    m_cv.notify_all();
                }

                {
                    BL_MUTEX_GUARD( m_lock );

                    m_hasScriptEnded = true;

                    m_cv.notify_all();
                }

                bl::eh::error_code ec;

                stream.next_layer().close( ec );
            }

            bl::cpp::SafeUniquePtr< bl::asio::ssl::context >                    m_serverContext;

            bl::asio::io_service                                                m_ioService;
            bl::asio::ip::tcp::acceptor                                         m_acceptor;
            bl::os::port_t                                                      m_port;
            const script_t                                                      m_script;

            mutable bl::os::mutex                                               m_lock;
            mutable bl::os::condition_variable                                  m_cv;
            std::vector< std::string >                                          m_records;
            std::string                                                         m_failure;
            bool                                                                m_released;
            bool                                                                m_hasScriptEnded;
            bool                                                                m_hasStreamEnded;
            bl::eh::error_code                                                  m_streamEndCode;
            std::size_t                                                         m_octetsRead;

            bl::cpp::SafeUniquePtr< bl::os::thread >                            m_thread;
        };

        /*************************************************************************
         * Establishing a driver over TLS the way the session's fallback does
         *
         * The DRIVER TYPE is the caller's - utf_baselib_httpclient8 runs the driver itself, and CS-1's
         * D2 module runs it over a stream policy with a hook in it. What does not vary is the TLS
         * stranded policy the establisher connects and handshakes over, and the one protocol the
         * factory accepts
         */

        typedef bl::tasks::TcpSslSocketAsyncStrandedBase                        tls_stream_t;

        typedef bl::om::ObjectImpl
        <
            bl::tasks::ClientConnectionTaskBaseT< tls_stream_t >
        >
        TlsEstablisherImpl;

        inline auto makeTlsKey( SAA_in const bl::os::port_t port ) -> bl::httpclient::ConnectionKey
        {
            bl::httpclient::ConnectionKey key;

            key.scheme = "https";
            key.host = "localhost";
            key.port = port;

            return key;
        }

        inline auto makeTlsRequest(
            SAA_in          const bl::os::port_t                                port,
            SAA_in          const std::string&                                  target
            )
            -> bl::httpclient::ClientRequest
        {
            bl::httpclient::ClientRequest request;

            request.method( std::string( "GET" ) );

            request.url(
                bl::net::Uri::parse(
                    "https://localhost:" +
                    bl::utils::lexical_cast< std::string >( port ) +
                    target
                    )
                );

            return request;
        }

        template
        <
            typename DRIVER_IMPL
        >
        inline auto makeTlsFactory(
            SAA_in          const std::shared_ptr< bl::om::ObjPtr< bl::httpclient::ClientConnection > >& slot,
            SAA_in          const bl::time::time_duration&                      idleTimeout
            )
            -> std::shared_ptr< bl::httpclient::ClientDriverFactoryT< tls_stream_t > >
        {
            typedef bl::httpclient::ClientDriverFactoryT< tls_stream_t >        factory_t;

            auto factory = std::make_shared< factory_t >();

            /*
             * HTTP/1.1 ALONE, so that a peer which somehow selected "h2" fails loudly in
             * createDriver( ) rather than quietly running a case which is not the one it claims
             */

            factory -> registerDriver(
                bl::httpclient::HttpProtocol::Http11,
                [ slot, idleTimeout ](
                    SAA_in      const bl::httpclient::NegotiatedProtocol&       negotiated,
                    SAA_inout   tls_stream_t::stream_ref&&                      connectedStream,
                    SAA_in      const bl::httpclient::ConnectionKey&            key
                    )
                    -> bl::om::ObjPtr< bl::httpclient::ClientConnection >
                {
                    auto driver = DRIVER_IMPL::createInstance(
                        bl::cpp::copy( negotiated ),
                        BL_PARAM_FWD( connectedStream ),
                        bl::cpp::copy( key ),
                        bl::httpclient::Http1ResponseLimits(),
                        bl::cpp::copy( idleTimeout )
                        );

                    auto result = bl::om::qi< bl::httpclient::ClientConnection >( driver );

                    *slot = bl::om::copy( result );

                    return result;
                }
                );

            return factory;
        }

        template
        <
            typename DRIVER_IMPL
        >
        inline auto establishTlsDriver(
            SAA_in          const bl::om::ObjPtr< bl::tasks::ExecutionQueue >&  eq,
            SAA_in          const bl::os::port_t                                port,
            SAA_in_opt      const bl::time::time_duration&                      idleTimeout =
                                bl::time::neg_infin
            )
            -> bl::om::ObjPtr< bl::httpclient::ClientConnection >
        {
            using namespace bl;
            using namespace bl::tasks;

            const auto slot =
                std::make_shared< om::ObjPtr< httpclient::ClientConnection > >();

            const auto establisher = TlsEstablisherImpl::createInstance(
                makeTlsKey( port ),
                makeTlsFactory< DRIVER_IMPL >( slot, idleTimeout ),
                ProxyConfig::none(),
                ClientConnectionConfig(),
                false /* logExceptions */
                );

            const auto establisherTask = om::qi< Task >( establisher );

            eq -> push_back( establisherTask );
            eq -> wait( establisherTask );

            utest::http1driver::chkTaskSucceeded( establisherTask );

            UTF_REQUIRE( nullptr != slot -> get() );

            return om::copy( *slot );
        }

    } // http1drivertls

} // utest

#endif /* __UTEST_HTTP1DRIVERTLSTESTUTILS_H_ */
