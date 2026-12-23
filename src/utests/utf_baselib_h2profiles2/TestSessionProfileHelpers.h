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

#ifndef __UTEST_TESTSESSIONPROFILEHELPERS_H_
#define __UTEST_TESTSESSIONPROFILEHELPERS_H_

#include <baselib/httpclient/impersonation/TlsClientHello.h>
#include <baselib/httpclient/impersonation/BrowserProfile.h>
#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/HeaderProfile.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/http2/Http2Profile.h>
#include <baselib/http2/Globals.h>

#include <baselib/crypto/CryptoBase.h>

#include <baselib/core/AsioSSL.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/HttpClientSessionTlsTestUtils.h>
#include <utests/baselib/Http2TlsTestServer.h>
#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/RawFrameScriptPeer.h>
#include <utests/baselib/UtfCrypto.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * What the cases of a browser profile on a session share - the L7-F note
 * (notes/plans/issues/l7-f-wiring-design.md), its section 5
 *
 * THE WIRE PEER is what lets a case see a profile's layers where a server sees them. The TLS layer
 * and the ALPN offer are in the ClientHello, which the peer captures through OpenSSL's message
 * callback and the library's own parser reads (TlsClientHello.h). The HTTP/2 layer is in the
 * connection's first frames - the SETTINGS, the connection's WINDOW_UPDATE - which the peer reads
 * raw: utests/baselib/Http2TestServer.h is a conforming peer whose engine consumes the SETTINGS
 * without recording them, deliberately (its drainEvents( )), and a raw reader is what records them
 * byte for byte without changing a peer every HTTP/2 module runs. Over HTTP/1.1 the peer records
 * each request head as the bytes it read, which is where casing and order are observable.
 *
 * It answers every request it reads, and nothing else is scripted: over HTTP/2 a HEADERS frame of
 * ":status 200" ending the stream, once the request's own stream has ended; over HTTP/1.1 what the
 * case's responder returns for the head, by default an empty 200. It is the only one of its kind,
 * and it lives in this module because no other module needs it.
 *
 * The host is "localhost" because the client verifies the peer name: UtfMain registers the dev root
 * CA for every test binary, the test server certificate is issued for that name, and a profile's
 * context shares the trust anchors of the process global context (TlsProfileContext::create( )).
 */

namespace utest
{
    namespace sessionprofile
    {
        enum : std::size_t
        {
            /**
             * @brief How long anything here waits for something that IS coming
             */

            WAIT_IN_MILLISECONDS                = 30000U,
        };

        /**
         * @brief One frame the wire peer read from a client, its payload as it arrived
         */

        struct WireFrame
        {
            bl::cpp::ScalarTypeIniter< std::uint8_t >                           type;
            bl::cpp::ScalarTypeIniter< std::uint8_t >                           flags;
            bl::cpp::ScalarTypeIniter< std::uint32_t >                          streamId;

            std::string                                                         payload;
        };

        /**
         * @brief What the wire peer saw of one connection
         */

        struct WireConnection
        {
            /*
             * The first ClientHello, as the handshake message OpenSSL handed the message callback
             */

            std::vector< unsigned char >                                        clientHello;

            /*
             * What the peer selected - empty when the client offered nothing it prefers
             */

            std::string                                                         alpn;

            /*
             * HTTP/2: every frame after the preface, in order; HTTP/1.1: every request head
             */

            std::vector< WireFrame >                                            frames;
            std::vector< std::string >                                          heads;
        };

        typedef bl::cpp::function
            <
                std::string ( SAA_in const std::string& head )
            >
            head_responder_t;

        /**
         * @brief class WirePeer - a loopback TLS server which records a client's ClientHello, its
         * HTTP/2 frames or its HTTP/1.1 request heads, and answers each request
         *
         * Everything runs synchronously, each connection on a thread of its own, since a pool may
         * hold one connection open while it opens the next. A case reads what it saw after
         * waitForAnswered( ), which is signalled inside the record lock, so the case has a
         * happens-before with every record made before the answer it waits for
         *
         * THE TEARDOWN NEVER WAITS ON THE CLIENT. A connection's socket is shut down by the
         * destructor if the client still holds it, so a case which fails before its session lets
         * go of its connections fails rather than hangs; the ordinary order is the session's
         * dispose( ) first, which closes them
         */

        class WirePeer
        {
            BL_NO_COPY_OR_MOVE( WirePeer )

        public:

            typedef bl::asio::ssl::stream< bl::asio::ip::tcp::socket >          sslstream_t;
            typedef bl::asio::ip::tcp::socket::native_handle_type               handle_t;

            enum : std::uint8_t
            {
                FRAME_DATA                      = 0x00U,
                FRAME_HEADERS                   = 0x01U,
                FRAME_PRIORITY                  = 0x02U,
                FRAME_SETTINGS                  = 0x04U,
                FRAME_PING                      = 0x06U,
                FRAME_WINDOW_UPDATE             = 0x08U,

                FLAG_END_STREAM                 = 0x01U,
                FLAG_ACK                        = 0x01U,
                FLAG_END_HEADERS                = 0x04U,
            };

            WirePeer(
                SAA_in          const std::vector< std::string >&               preference,
                SAA_in_opt      head_responder_t                                headResponder = head_responder_t()
                )
                :
                m_serverContext(
                    bl::crypto::CryptoBase::createAsioSslServerContext(
                        test::UtfCrypto::getDefaultServerKey(),
                        test::UtfCrypto::getDefaultServerCertificate()
                        )
                    ),
                m_acceptor( m_ioService ),
                m_port( 0U ),
                m_headResponder( BL_PARAM_FWD( headResponder ) ),
                m_isStopRequested( false ),
                m_answered( 0U )
            {
                bl::crypto::CryptoBase::setAlpnServerPreference( *m_serverContext, preference );

                ::SSL_CTX_set_msg_callback( m_serverContext -> native_handle(), &WirePeer::onMessage );
                ::SSL_CTX_set_msg_callback_arg( m_serverContext -> native_handle(), this );

                const bl::asio::ip::tcp::endpoint endpoint(
                    bl::asio::ip::address_v4::loopback(),
                    0 /* ephemeral */
                    );

                m_acceptor.open( endpoint.protocol() );
                m_acceptor.bind( endpoint );
                m_acceptor.listen();

                m_port = m_acceptor.local_endpoint().port();

                m_acceptThread.reset( new bl::os::thread( bl::cpp::bind( &WirePeer::acceptAll, this ) ) );
            }

            ~WirePeer() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                {
                    BL_MUTEX_GUARD( m_lock );

                    m_isStopRequested = true;

                    for( std::size_t i = 0U; i < m_live.size(); ++i )
                    {
                        if( m_live[ i ].isOpen )
                        {
                            /*
                             * asio's shutdown_both is the platform's own constant, SHUT_RDWR or
                             * SD_BOTH. Under the lock, so the connection's thread cannot have
                             * closed the socket in between
                             */

                            ( void ) ::shutdown(
                                m_live[ i ].handle,
                                static_cast< int >( bl::asio::socket_base::shutdown_both )
                                );
                        }
                    }
                }

                {
                    /*
                     * Closing the acceptor does not reliably wake a worker already blocked in
                     * accept( ), so one throwaway connection does it; the flag above makes the
                     * worker drop it rather than serve it
                     */

                    bl::eh::error_code ec;

                    bl::asio::io_service ioService;
                    bl::asio::ip::tcp::socket socket( ioService );

                    socket.connect(
                        bl::asio::ip::tcp::endpoint( bl::asio::ip::address_v4::loopback(), m_port ),
                        ec
                        );

                    socket.close( ec );
                }

                bl::os::safeThreadJoin( *m_acceptThread );

                /*
                 * The accept thread has stopped, so nothing adds to m_live now
                 */

                for( std::size_t i = 0U; i < m_live.size(); ++i )
                {
                    bl::os::safeThreadJoin( *m_live[ i ].thread );
                }

                BL_NOEXCEPT_END()
            }

            bl::os::port_t port() const NOEXCEPT
            {
                return m_port;
            }

            /**
             * @brief Blocks until the peer has answered 'count' requests, over all its connections,
             * or the bound expires
             */

            bool waitForAnswered( SAA_in const std::size_t count ) const
            {
                bl::os::mutex_unique_lock guard( m_lock );

                return m_cv.wait_for(
                    guard,
                    bl::os::chrono::milliseconds( static_cast< std::size_t >( WAIT_IN_MILLISECONDS ) ),
                    [ this, count ]() -> bool
                    {
                        return m_answered >= count || ! m_failure.empty();
                    }
                    );
            }

            auto connections() const -> std::vector< WireConnection >
            {
                BL_MUTEX_GUARD( m_lock );

                return m_connections;
            }

            auto failure() const -> std::string
            {
                BL_MUTEX_GUARD( m_lock );

                return m_failure;
            }

            static auto okResponse() -> std::string
            {
                return "HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n";
            }

        private:

            /**
             * @brief One connection being served, on a thread of its own: the pool may hold one
             * connection open while it opens another, so they are served side by side
             */

            struct Live
            {
                std::shared_ptr< sslstream_t >                                  stream;
                bl::cpp::SafeUniquePtr< bl::os::thread >                        thread;

                handle_t                                                        handle;
                bool                                                            isOpen;
            };

            /**
             * @brief OpenSSL's message callback - keeps the first ClientHello of each connection
             *
             * Runs on a connection's thread, inside its handshake; the SSL object says which
             * connection it is
             */

            static void onMessage(
                SAA_in          const int                                       isWritten,
                SAA_in          const int                                       version,
                SAA_in          const int                                       contentType,
                SAA_in          const void*                                     buffer,
                SAA_in          const std::size_t                               length,
                SAA_in          ::SSL*                                          ssl,
                SAA_in          void*                                           arg
                )
            {
                BL_UNUSED( version );

                if( 0 != isWritten || SSL3_RT_HANDSHAKE != contentType || 0U == length )
                {
                    return;
                }

                const auto* const bytes = static_cast< const unsigned char* >( buffer );

                if( 0x01U != bytes[ 0 ] )
                {
                    return;
                }

                auto* const self = static_cast< WirePeer* >( arg );

                BL_MUTEX_GUARD( self -> m_lock );

                const auto pos = self -> m_indexBySsl.find( ssl );

                if( pos == self -> m_indexBySsl.end() )
                {
                    return;
                }

                auto& connection = self -> m_connections[ pos -> second ];

                if( connection.clientHello.empty() )
                {
                    connection.clientHello.assign( bytes, bytes + length );
                }
            }

            static auto readExactly(
                SAA_inout       sslstream_t&                                    stream,
                SAA_in          const std::size_t                               count
                )
                -> std::string
            {
                std::string buffer( count, '\0' );

                if( 0U == count )
                {
                    return buffer;
                }

                bl::eh::error_code ec;

                const auto transferred =
                    bl::asio::read( stream, bl::asio::buffer( &buffer[ 0 ], count ), ec );

                buffer.resize( transferred );

                return buffer;
            }

            static void send(
                SAA_inout       sslstream_t&                                    stream,
                SAA_in          const std::string&                              data
                )
            {
                bl::eh::error_code ec;

                ( void ) bl::asio::write( stream, bl::asio::buffer( data ), ec );
            }

            void recordFailure( SAA_in std::string&& what )
            {
                BL_MUTEX_GUARD( m_lock );

                if( m_failure.empty() )
                {
                    m_failure = BL_PARAM_FWD( what );
                }

                m_cv.notify_all();
            }

            void countAnswered()
            {
                BL_MUTEX_GUARD( m_lock );

                ++m_answered;

                m_cv.notify_all();
            }

            void acceptAll()
            {
                for( ;; )
                {
                    const auto stream = std::make_shared< sslstream_t >( m_ioService, *m_serverContext );

                    bl::eh::error_code ec;

                    m_acceptor.accept( stream -> next_layer(), ec );

                    BL_MUTEX_GUARD( m_lock );

                    if( m_isStopRequested )
                    {
                        return;
                    }

                    if( ec )
                    {
                        m_failure = "the wire peer's accept failed";

                        m_cv.notify_all();

                        return;
                    }

                    const auto index = m_connections.size();

                    m_connections.push_back( WireConnection() );
                    m_indexBySsl[ stream -> native_handle() ] = index;

                    Live live;

                    live.stream = stream;
                    live.handle = stream -> next_layer().native_handle();
                    live.isOpen = true;

                    m_live.push_back( std::move( live ) );

                    m_live.back().thread.reset(
                        new bl::os::thread( bl::cpp::bind( &WirePeer::serveConnection, this, index ) )
                        );
                }
            }

            void serveConnection( SAA_in const std::size_t index )
            {
                std::shared_ptr< sslstream_t > stream;

                {
                    BL_MUTEX_GUARD( m_lock );

                    stream = m_live[ index ].stream;
                }

                try
                {
                    serve( *stream, index );
                }
                catch( std::exception& e )
                {
                    recordFailure( std::string( e.what() ) );
                }

                BL_MUTEX_GUARD( m_lock );

                m_live[ index ].isOpen = false;

                bl::eh::error_code ec;

                stream -> next_layer().close( ec );
            }

            void serve(
                SAA_inout       sslstream_t&                                    stream,
                SAA_in          const std::size_t                               index
                )
            {
                bl::eh::error_code ec;

                stream.handshake( bl::asio::ssl::stream_base::server, ec );

                if( ec )
                {
                    /*
                     * Not a failure of the peer: a case which expects a connection to fail can
                     * end it here. One which expects it to succeed fails on its own assertions
                     */

                    return;
                }

                const unsigned char* selected = nullptr;
                unsigned int selectedLength = 0U;

                ::SSL_get0_alpn_selected( stream.native_handle(), &selected, &selectedLength );

                const std::string alpn =
                    nullptr == selected ?
                        std::string() :
                        std::string( reinterpret_cast< const char* >( selected ), selectedLength );

                {
                    BL_MUTEX_GUARD( m_lock );

                    m_connections[ index ].alpn = alpn;
                }

                if( "h2" == alpn )
                {
                    serveHttp2( stream, index );
                }
                else
                {
                    serveHttp1( stream, index );
                }
            }

            void serveHttp2(
                SAA_inout       sslstream_t&                                    stream,
                SAA_in          const std::size_t                               index
                )
            {
                using namespace bl;

                const auto preface = readExactly( stream, http2::Globals::g_connectionPreface.size() );

                if( preface != http2::Globals::g_connectionPreface )
                {
                    recordFailure( "the client sent something other than the HTTP/2 preface" );

                    return;
                }

                send( stream, h2peer::frameOctets( FRAME_SETTINGS, 0U, 0U ) );

                for( ;; )
                {
                    const auto header = readExactly( stream, 9U );

                    if( header.size() != 9U )
                    {
                        return;
                    }

                    const auto octet = [ &header ]( SAA_in const std::size_t i ) -> std::uint32_t
                    {
                        return static_cast< std::uint32_t >( static_cast< unsigned char >( header[ i ] ) );
                    };

                    const auto length = ( octet( 0U ) << 16 ) | ( octet( 1U ) << 8 ) | octet( 2U );

                    WireFrame frame;

                    frame.type = static_cast< std::uint8_t >( octet( 3U ) );
                    frame.flags = static_cast< std::uint8_t >( octet( 4U ) );
                    frame.streamId =
                        ( ( octet( 5U ) << 24 ) | ( octet( 6U ) << 16 ) | ( octet( 7U ) << 8 ) | octet( 8U ) ) &
                        0x7FFFFFFFU;

                    frame.payload = readExactly( stream, length );

                    if( frame.payload.size() != length )
                    {
                        return;
                    }

                    {
                        BL_MUTEX_GUARD( m_lock );

                        m_connections[ index ].frames.push_back( frame );
                    }

                    const bool isAck = 0U != ( frame.flags & FLAG_ACK );

                    if( FRAME_SETTINGS == frame.type && ! isAck )
                    {
                        send( stream, h2peer::frameOctets( FRAME_SETTINGS, FLAG_ACK, 0U ) );
                    }
                    else if( FRAME_PING == frame.type && ! isAck )
                    {
                        send( stream, h2peer::frameOctets( FRAME_PING, FLAG_ACK, 0U, frame.payload ) );
                    }
                    else if(
                        ( FRAME_HEADERS == frame.type || FRAME_DATA == frame.type ) &&
                        0U != ( frame.flags & FLAG_END_STREAM )
                        )
                    {
                        /*
                         * ":status 200" is entry 8 of HPACK's static table (RFC 7541 appendix A),
                         * so the whole header block is the one octet of an indexed field
                         */

                        send(
                            stream,
                            h2peer::frameOctets(
                                FRAME_HEADERS,
                                static_cast< std::uint8_t >( FLAG_END_STREAM | FLAG_END_HEADERS ),
                                frame.streamId,
                                h2peer::rawOctets( { 0x88 } )
                                )
                            );

                        countAnswered();
                    }
                }
            }

            void serveHttp1(
                SAA_inout       sslstream_t&                                    stream,
                SAA_in          const std::size_t                               index
                )
            {
                for( ;; )
                {
                    std::string head;

                    char buffer[ 1024 ];

                    while( std::string::npos == head.find( "\r\n\r\n" ) )
                    {
                        bl::eh::error_code ec;

                        const auto transferred =
                            stream.read_some( bl::asio::buffer( buffer, sizeof( buffer ) ), ec );

                        if( ec || 0U == transferred )
                        {
                            return;
                        }

                        head.append( buffer, transferred );
                    }

                    {
                        BL_MUTEX_GUARD( m_lock );

                        m_connections[ index ].heads.push_back( head );
                    }

                    send( stream, m_headResponder ? m_headResponder( head ) : okResponse() );

                    countAnswered();
                }
            }

            bl::cpp::SafeUniquePtr< bl::asio::ssl::context >                    m_serverContext;

            bl::asio::io_service                                                m_ioService;
            bl::asio::ip::tcp::acceptor                                         m_acceptor;
            bl::os::port_t                                                      m_port;
            const head_responder_t                                              m_headResponder;

            mutable bl::os::mutex                                               m_lock;
            mutable bl::os::condition_variable                                  m_cv;

            bool                                                                m_isStopRequested;
            std::size_t                                                         m_answered;
            std::vector< WireConnection >                                       m_connections;
            std::map< const ::SSL*, std::size_t >                               m_indexBySsl;
            std::vector< Live >                                                 m_live;
            std::string                                                         m_failure;

            bl::cpp::SafeUniquePtr< bl::os::thread >                            m_acceptThread;
        };

        /**
         * @brief Waits for the peer to have answered 'count' requests, failing with what it saw
         * when it has not
         */

        inline void waitForAnsweredOf(
            SAA_in          const WirePeer&                                     peer,
            SAA_in          const std::size_t                                   count
            )
        {
            if( peer.waitForAnswered( count ) && peer.failure().empty() )
            {
                return;
            }

            UTF_FAIL(
                BL_MSG()
                    << "The wire peer did not answer "
                    << count
                    << " requests in time: "
                    << ( peer.failure().empty() ? std::string( "no failure recorded" ) : peer.failure() )
                    << "; connections seen "
                    << peer.connections().size()
                );
        }

        inline auto parseHello( SAA_in const WireConnection& connection )
            -> bl::httpclient::impersonation::TlsClientHelloInfo
        {
            UTF_REQUIRE( ! connection.clientHello.empty() );

            return bl::httpclient::impersonation::TlsClientHello::parse( connection.clientHello );
        }

        inline std::uint32_t uint32At(
            SAA_in          const std::string&                                  payload,
            SAA_in          const std::size_t                                   pos
            )
        {
            UTF_REQUIRE( pos + 4U <= payload.size() );

            const auto octet = [ &payload, pos ]( SAA_in const std::size_t i ) -> std::uint32_t
            {
                return static_cast< std::uint32_t >( static_cast< unsigned char >( payload[ pos + i ] ) );
            };

            return ( octet( 0U ) << 24 ) | ( octet( 1U ) << 16 ) | ( octet( 2U ) << 8 ) | octet( 3U );
        }

        /**
         * @brief The first frame of a type on a connection, or null - SETTINGS acknowledgements
         * excluded, since a case asks for the client's own SETTINGS
         */

        inline auto firstFrameOf(
            SAA_in          const WireConnection&                               connection,
            SAA_in          const std::uint8_t                                  type
            )
            -> const WireFrame*
        {
            for( std::size_t i = 0U; i < connection.frames.size(); ++i )
            {
                const auto& frame = connection.frames[ i ];

                if( frame.type != type )
                {
                    continue;
                }

                if( WirePeer::FRAME_SETTINGS == type && 0U != ( frame.flags & WirePeer::FLAG_ACK ) )
                {
                    continue;
                }

                return &frame;
            }

            return nullptr;
        }

        /**
         * @brief A SETTINGS payload as "id=value,..." - the order is the fingerprint, so it is kept
         */

        inline auto settingsText( SAA_in const WireFrame& frame ) -> std::string
        {
            UTF_REQUIRE_EQUAL( frame.payload.size() % 6U, 0U );

            std::string text;

            for( std::size_t pos = 0U; pos < frame.payload.size(); pos += 6U )
            {
                const auto id =
                    ( static_cast< unsigned >( static_cast< unsigned char >( frame.payload[ pos ] ) ) << 8 ) |
                    static_cast< unsigned >( static_cast< unsigned char >( frame.payload[ pos + 1U ] ) );

                if( ! text.empty() )
                {
                    text += ",";
                }

                text += bl::utils::lexical_cast< std::string >( id );
                text += "=";
                text += bl::utils::lexical_cast< std::string >( uint32At( frame.payload, pos + 2U ) );
            }

            return text;
        }

        /**
         * @brief The same text for the settings a profile names
         */

        inline auto settingsText( SAA_in const std::vector< bl::http2::Http2Setting >& settings ) -> std::string
        {
            std::string text;

            for( std::size_t i = 0U; i < settings.size(); ++i )
            {
                if( ! text.empty() )
                {
                    text += ",";
                }

                text += bl::utils::lexical_cast< std::string >( static_cast< unsigned >( settings[ i ].id.value() ) );
                text += "=";
                text += bl::utils::lexical_cast< std::string >( settings[ i ].value.value() );
            }

            return text;
        }

        inline auto makeSetting(
            SAA_in          const std::uint16_t                                 id,
            SAA_in          const std::uint32_t                                 value
            )
            -> bl::http2::Http2Setting
        {
            bl::http2::Http2Setting setting;

            setting.id = id;
            setting.value = value;

            return setting;
        }

        inline auto listOf( SAA_in const std::string& value ) -> std::vector< std::string >
        {
            std::vector< std::string > list;

            list.push_back( value );

            return list;
        }

        inline auto listOf(
            SAA_in          const std::string&                                  first,
            SAA_in          const std::string&                                  second
            )
            -> std::vector< std::string >
        {
            auto list = listOf( first );

            list.push_back( second );

            return list;
        }

        /**
         * @brief The TLS 1.3 suites of a ClientHello, in the order sent - OpenSSL sends them
         * ahead of its TLS 1.2 ones
         */

        inline auto tls13SuitesOf( SAA_in const bl::httpclient::impersonation::TlsClientHelloInfo& info )
            -> std::vector< std::uint16_t >
        {
            std::vector< std::uint16_t > suites;

            for( std::size_t i = 0U; i < info.cipherSuites.size(); ++i )
            {
                if( 0x13U == ( info.cipherSuites[ i ] >> 8 ) )
                {
                    suites.push_back( info.cipherSuites[ i ] );
                }
            }

            return suites;
        }

        /**
         * @brief A browser profile built in code, as a caller may build one: each layer set apart
         * from the defaults by something a peer observes, and the rest left to the defaults
         *
         * The TLS 1.3 suites in an order OpenSSL does not use (it sends 1302, 1303, 1301), the
         * ALPN list of a browser, SETTINGS a browser sends, with ENABLE_PUSH in its own position,
         * and a connection WINDOW_UPDATE. The header layer is empty: a case which reads headers
         * gives it its own
         */

        inline auto makeBrowserProfile( SAA_in const std::string& id )
            -> bl::httpclient::impersonation::BrowserProfile
        {
            using namespace bl;

            httpclient::impersonation::BrowserProfile profile;

            profile.id = id;
            profile.family = "test";

            profile.tls.cipherSuitesTls13.push_back( "TLS_CHACHA20_POLY1305_SHA256" );
            profile.tls.cipherSuitesTls13.push_back( "TLS_AES_128_GCM_SHA256" );
            profile.tls.cipherSuitesTls13.push_back( "TLS_AES_256_GCM_SHA384" );

            profile.tls.alpnProtocols = listOf( "h2", "http/1.1" );

            profile.http2.settings.push_back( makeSetting( http2::Globals::SETTINGS_HEADER_TABLE_SIZE, 65536U ) );
            profile.http2.settings.push_back( makeSetting( http2::Globals::SETTINGS_ENABLE_PUSH, 0U ) );
            profile.http2.settings.push_back( makeSetting( http2::Globals::SETTINGS_INITIAL_WINDOW_SIZE, 6291456U ) );
            profile.http2.settings.push_back( makeSetting( http2::Globals::SETTINGS_MAX_HEADER_LIST_SIZE, 262144U ) );

            profile.http2.connectionWindowUpdateIncrement = 15663105U;

            return profile;
        }

        /**
         * @brief A session configuration whose own ALPN offer is the one given
         */

        inline auto configOffering( SAA_in const std::vector< std::string >& offer )
            -> bl::httpclient::ClientSessionConfig
        {
            bl::httpclient::ClientSessionConfig config;

            config.connectionConfig.alpnOffer = offer;

            return config;
        }

        /**
         * @brief A header profile with one kind, Fetch - ClientRequest's default kind
         */

        inline auto fetchProfileOf( SAA_in bl::httpclient::HeaderProfileForKind kindProfile )
            -> bl::httpclient::HeaderProfile
        {
            bl::httpclient::HeaderProfile profile;

            profile.byRequestKind[ bl::httpclient::HttpRequestKind::Fetch ] = BL_PARAM_FWD( kindProfile );

            return profile;
        }

        inline auto profileHeader(
            SAA_in          const std::string&                                  name,
            SAA_in          const std::string&                                  value,
            SAA_in_opt      const bool                                          isComputed = false
            )
            -> bl::httpclient::ProfileHeader
        {
            bl::httpclient::ProfileHeader header;

            header.name = name;
            header.value = value;
            header.isComputed = isComputed;

            return header;
        }

        inline auto urlFor(
            SAA_in          const bl::os::port_t                                port,
            SAA_in          const std::string&                                  path
            )
            -> std::string
        {
            return "https://localhost:" + bl::utils::lexical_cast< std::string >( port ) + path;
        }

        inline auto originOf( SAA_in const bl::os::port_t port ) -> std::string
        {
            return "https://localhost:" + bl::utils::lexical_cast< std::string >( port );
        }

        /**
         * @brief An HTTP/1.1 redirect to a URL, for a head responder
         */

        inline auto redirectTo( SAA_in const std::string& url ) -> std::string
        {
            return "HTTP/1.1 302 Found\r\nLocation: " + url + "\r\nContent-Length: 0\r\n\r\n";
        }

        /**
         * @brief The field lines of an HTTP/1.1 request head - the request line and the blank
         * line left out
         */

        inline auto fieldLinesOf( SAA_in const std::string& head ) -> std::vector< std::string >
        {
            std::vector< std::string > lines;

            auto pos = head.find( "\r\n" );

            while( std::string::npos != pos )
            {
                const auto start = pos + 2U;
                const auto end = head.find( "\r\n", start );

                if( std::string::npos == end || end == start )
                {
                    break;
                }

                lines.push_back( head.substr( start, end - start ) );

                pos = end;
            }

            return lines;
        }

        /**
         * @brief What an HTTP/2 peer's responder saw of one request, kept for the case to read
         */

        struct SeenRequest
        {
            std::string                                                         where;
            std::string                                                         path;
            std::string                                                         authority;

            bl::http2::HpackFieldList                                           fields;
        };

        /**
         * @brief The requests the HTTP/2 peers of one case saw, in the order their responders ran
         *
         * A responder runs on an I/O thread and must not assert, so it records here, under a lock,
         * and the case reads after its request task has finished - every responder had run by
         * then, because each one's answer is what the next hop or the task's end waited for
         */

        class SeenRequests
        {
            BL_NO_COPY_OR_MOVE( SeenRequests )

        public:

            SeenRequests()
            {
            }

            void add(
                SAA_in          const std::string&                              where,
                SAA_in          const h2peer::Http2TestRequest&                 request
                )
            {
                SeenRequest seen;

                seen.where = where;
                seen.path = request.path;
                seen.authority = request.authority;
                seen.fields = request.fields;

                BL_MUTEX_GUARD( m_lock );

                m_items.push_back( std::move( seen ) );
            }

            auto items() const -> std::vector< SeenRequest >
            {
                BL_MUTEX_GUARD( m_lock );

                return m_items;
            }

        private:

            mutable bl::os::mutex                                               m_lock;
            std::vector< SeenRequest >                                          m_items;
        };

        /**
         * @brief The value of every field of a name, in order - an HTTP/2 field list's names are
         * lower case on the wire
         */

        inline auto valuesOf(
            SAA_in          const bl::http2::HpackFieldList&                    fields,
            SAA_in          const std::string&                                  name
            )
            -> std::vector< std::string >
        {
            std::vector< std::string > values;

            for( std::size_t i = 0U; i < fields.size(); ++i )
            {
                if( fields[ i ].name() == name )
                {
                    values.push_back( fields[ i ].value() );
                }
            }

            return values;
        }

        /**
         * @brief The regular field names of a request, in order - the pseudo-headers left out
         */

        inline auto regularNamesOf( SAA_in const bl::http2::HpackFieldList& fields ) -> std::string
        {
            std::string names;

            for( std::size_t i = 0U; i < fields.size(); ++i )
            {
                const auto& name = fields[ i ].name();

                if( ! name.empty() && ':' == name[ 0 ] )
                {
                    continue;
                }

                if( ! names.empty() )
                {
                    names += ",";
                }

                names += name;
            }

            return names;
        }

        /**
         * @brief An HTTP/2 peer whose responder records each request and answers it with the
         * response 'respond' gives for its path
         */

        inline auto makeRecordingPeer(
            SAA_in          const std::string&                                  where,
            SAA_in          const std::shared_ptr< SeenRequests >&              seen,
            SAA_in          const bl::cpp::function< h2peer::Http2ResponseScript ( SAA_in const std::string& path ) >& respond
            )
            -> bl::om::ObjPtr< h2peer::TlsHttp2TestServer >
        {
            auto peer = h2peer::makeTlsPeer( listOf( "h2", "http/1.1" ) );

            peer -> setResponder(
                [ where, seen, respond ]( SAA_in const h2peer::Http2TestRequest& request )
                    -> h2peer::Http2ResponseScript
                {
                    seen -> add( where, request );

                    return respond( request.path );
                }
                );

            return peer;
        }

        inline auto okScript() -> h2peer::Http2ResponseScript
        {
            return h2peer::Http2ResponseScript().headers( 200U, bl::http2::HpackFieldList(), true /* endStream */ );
        }

        inline auto redirectScript( SAA_in const std::string& location ) -> h2peer::Http2ResponseScript
        {
            bl::http2::HpackFieldList fields;

            fields.push_back( bl::http2::HpackField( std::string( "location" ), bl::cpp::copy( location ) ) );

            return h2peer::Http2ResponseScript().headers( 302U, fields, true /* endStream */ );
        }

        /**
         * @brief Runs one request through a session and hands back its task, failed or not
         */

        inline auto runToEnd(
            SAA_in          const bl::om::ObjPtr< sessiontls::TlsSessionImpl >& session,
            SAA_in          const bl::httpclient::ClientRequest&                request
            )
            -> bl::om::ObjPtr< bl::httpclient::ClientRequestTask >
        {
            auto requestTask = session -> createRequestTask( request );

            sessiontls::runSessionTask( bl::om::qi< bl::tasks::Task >( requestTask ) );

            return requestTask;
        }

        inline bool isFailed( SAA_in const bl::om::ObjPtr< bl::httpclient::ClientRequestTask >& task )
        {
            return bl::om::qi< bl::tasks::Task >( task ) -> isFailed();
        }

    } // sessionprofile

} // utest

#endif /* __UTEST_TESTSESSIONPROFILEHELPERS_H_ */
