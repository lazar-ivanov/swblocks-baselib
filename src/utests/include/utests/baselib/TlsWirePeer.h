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

#ifndef __UTEST_TLSWIREPEER_H_
#define __UTEST_TLSWIREPEER_H_

#include <baselib/httpclient/impersonation/TlsClientHello.h>

#include <baselib/http2/HpackDecoder.h>
#include <baselib/http2/Http2Profile.h>
#include <baselib/http2/Globals.h>

#include <baselib/tasks/TcpSslBaseTasks.h>

#include <baselib/crypto/CryptoBase.h>

#include <baselib/core/AsioSSL.h>
#include <baselib/core/NetUtils.h>
#include <baselib/core/OS.h>
#include <baselib/core/StringUtils.h>
#include <baselib/core/Utils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/RawFrameScriptPeer.h>
#include <utests/baselib/UtfCrypto.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * THE WIRE PEER is what lets a case see a profile's layers where a server sees them. The TLS layer
 * and the ALPN offer are in the ClientHello, which the peer captures through OpenSSL's message
 * callback and the library's own parser reads (TlsClientHello.h). The HTTP/2 layer is in the
 * connection's first frames - the SETTINGS, the connection's WINDOW_UPDATE - which the peer reads
 * raw: utests/baselib/Http2TestServer.h is a conforming peer whose engine consumes the SETTINGS
 * without recording them, deliberately (its drainEvents( )), and a raw reader is what records them
 * byte for byte without changing a peer every HTTP/2 module runs. Over HTTP/1.1 the peer records
 * each request head as the bytes it read, which is where casing and order are observable.
 *
 * It answers every request it reads to its end, and nothing else is scripted: over HTTP/2 a HEADERS
 * frame of ":status 200" ending the stream; over HTTP/1.1 what the case's head responder returns for
 * the head, by default an empty 200. A case which needs more gives a request responder, which is
 * asked on both protocols and by a request's method and path: an empty 200, a 303, or no answer at
 * all. The peer also says how each connection ended, as far as our side said goodbye.
 *
 * It is the only one of its kind, and it lives in the shared tree because several modules use it:
 * utf_baselib_h2profiles2, whose cases see a profile's layers through it; utf_baselib_h2profiles4,
 * whose composing case puts each built-in profile through a session
 * (notes/plans/issues/l7-e-builtin-profiles-design.md 3.9); utf_baselib_h2profiles5 and 6, which hold
 * what each profile sends to committed files; and utf_baselib_h2client13, for a connection's opening.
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
             * The server name which it carried, or empty
             */

            std::string                                                         serverName;

            /*
             * What the peer selected - empty when the client offered nothing it prefers
             */

            std::string                                                         alpn;

            /*
             * HTTP/2: every frame after the preface, in order; HTTP/1.1: every request head, and
             * for each head the body its Content-Length announced, empty where it announced none
             */

            std::vector< WireFrame >                                            frames;
            std::vector< std::string >                                          heads;
            std::vector< std::string >                                          bodies;

            /*
             * Once the connection has ended: what endingOf( ) says of the code its last read ended
             * with, and that code
             */

            bl::cpp::ScalarTypeIniter< bool >                                   isEnded;
            std::string                                                         ending;
            bl::eh::error_code                                                  endCode;
        };

        /**
         * @brief Whether our side said goodbye before the connection ended, from the code with
         * which a peer's last read ended: "close_notify" when it did, "none" when it did not, and
         * empty for a code which is no ending of a connection by our side
         *
         * Nothing more is told apart, because a data file holds the two values and which of the
         * codes behind "none" arrives depends on the platform and on timing. The clean end is asked
         * about first, since net::isPeerClosedErrorCode( ) says yes to it too. Which code is a
         * truncated TLS stream is the stream policy's to say
         *
         * On Windows "none" is no proof when it stands for a reset: a reset discards there what the
         * reader has not read yet, which can be a close_notify (core/NetUtils.h)
         */

        inline auto endingOf( SAA_in const bl::eh::error_code& ec ) -> std::string
        {
            if( bl::net::isCleanEndOfStreamErrorCode( ec ) )
            {
                return "close_notify";
            }

            const bool isTruncated = bl::tasks::TcpSslSocketAsyncBase::isExpectedSslErrorCode( ec );

            return isTruncated || bl::net::isPeerClosedErrorCode( ec ) ? "none" : "";
        }

        /**
         * @brief What the wire peer answers a request with: an empty 200, a 303 to 'location', or
         * nothing at all
         */

        enum class WireAnswerKind : std::uint8_t
        {
            Ok,
            SeeOther,
            None,
        };

        struct WireAnswer
        {
            bl::cpp::ScalarTypeIniter< WireAnswerKind >                         kind;

            std::string                                                         location;
        };

        typedef bl::cpp::function
            <
                WireAnswer (
                    SAA_in          const std::string&                          method,
                    SAA_in          const std::string&                          path
                    )
            >
            request_responder_t;

        typedef bl::cpp::function
            <
                std::string ( SAA_in const std::string& head )
            >
            head_responder_t;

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
                FLAG_PADDED                     = 0x08U,
                FLAG_PRIORITY                   = 0x20U,
            };

            /**
             * @param requestResponder asked for each request on either protocol, in place of the
             * head responder, once the request has been read to its end
             */

            WirePeer(
                SAA_in          const std::vector< std::string >&               preference,
                SAA_in_opt      head_responder_t                                headResponder = head_responder_t(),
                SAA_in_opt      request_responder_t                             requestResponder = request_responder_t()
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
                m_requestResponder( BL_PARAM_FWD( requestResponder ) ),
                m_isStopRequested( false ),
                m_read( 0U ),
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

            /**
             * @brief Blocks until the peer has read 'count' requests to their end, over all its
             * connections, or the bound expires. Signalled before the last of them is answered, so
             * it is what a case waits for when a request gets no answer
             */

            bool waitForRead( SAA_in const std::size_t count ) const
            {
                bl::os::mutex_unique_lock guard( m_lock );

                return m_cv.wait_for(
                    guard,
                    bl::os::chrono::milliseconds( static_cast< std::size_t >( WAIT_IN_MILLISECONDS ) ),
                    [ this, count ]() -> bool
                    {
                        return m_read >= count || ! m_failure.empty();
                    }
                    );
            }

            /**
             * @brief Blocks until the connection 'index' has ended, or the bound expires. How it
             * ended is in its WireConnection
             */

            bool waitForEnded( SAA_in const std::size_t index ) const
            {
                bl::os::mutex_unique_lock guard( m_lock );

                return m_cv.wait_for(
                    guard,
                    bl::os::chrono::milliseconds( static_cast< std::size_t >( WAIT_IN_MILLISECONDS ) ),
                    [ this, index ]() -> bool
                    {
                        return index < m_connections.size() && m_connections[ index ].isEnded.value();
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
             * @brief A request's method and its path
             */

            typedef std::pair< std::string, std::string >                       request_line_t;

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
                SAA_in          const std::size_t                               count,
                SAA_inout       bl::eh::error_code&                             ec
                )
                -> std::string
            {
                std::string buffer( count, '\0' );

                if( 0U == count )
                {
                    return buffer;
                }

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

            void countRead()
            {
                BL_MUTEX_GUARD( m_lock );

                ++m_read;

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

                bl::eh::error_code endCode;

                try
                {
                    serve( *stream, index, endCode );
                }
                catch( std::exception& e )
                {
                    recordFailure( bl::eh::diagnostic_information( e ) );
                }

                BL_MUTEX_GUARD( m_lock );

                m_live[ index ].isOpen = false;

                bl::eh::error_code ec;

                stream -> next_layer().close( ec );

                auto& connection = m_connections[ index ];

                connection.isEnded = true;
                connection.ending = endingOf( endCode );
                connection.endCode = endCode;

                m_cv.notify_all();
            }

            /**
             * @brief Serves one connection until it ends, leaving in 'ec' the code with which its
             * handshake or its last read ended
             */

            void serve(
                SAA_inout       sslstream_t&                                    stream,
                SAA_in          const std::size_t                               index,
                SAA_inout       bl::eh::error_code&                             ec
                )
            {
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

                const auto* const serverName =
                    ::SSL_get_servername( stream.native_handle(), TLSEXT_NAMETYPE_host_name );

                {
                    BL_MUTEX_GUARD( m_lock );

                    m_connections[ index ].alpn = alpn;
                    m_connections[ index ].serverName = nullptr == serverName ? "" : serverName;
                }

                if( "h2" == alpn )
                {
                    serveHttp2( stream, index, ec );
                }
                else
                {
                    serveHttp1( stream, index, ec );
                }
            }

            /**
             * @brief The method and the path of the request whose HEADERS frame this is
             */

            static auto readRequestLine(
                SAA_inout       bl::http2::HpackDecoder&                        decoder,
                SAA_in          const WireFrame&                                frame
                )
                -> request_line_t
            {
                using namespace bl;

                /*
                 * One block a frame, and no padding: what this client sends
                 */

                BL_CHK_T(
                    false,
                    0U != ( frame.flags & FLAG_END_HEADERS ) && 0U == ( frame.flags & FLAG_PADDED ),
                    UnexpectedException(),
                    BL_MSG()
                        << "The wire peer reads a header block of one frame, without padding"
                    );

                const std::size_t offset = 0U != ( frame.flags & FLAG_PRIORITY ) ? 5U : 0U;

                BL_CHK_T(
                    false,
                    frame.payload.size() >= offset,
                    UnexpectedException(),
                    BL_MSG()
                        << "The client sent a HEADERS frame shorter than its priority fields"
                    );

                http2::HpackFieldList fields;

                ( void ) decoder.decode(
                    frame.payload.data() + offset,
                    frame.payload.size() - offset,
                    std::numeric_limits< std::size_t >::max(),
                    fields
                    );

                request_line_t line;

                for( const auto& field : fields )
                {
                    if( ":method" == field.name() )
                    {
                        line.first = field.value();
                    }
                    else if( ":path" == field.name() )
                    {
                        line.second = field.value();
                    }
                }

                return line;
            }

            /**
             * @brief The header block of an answer, written by hand
             *
             * ":status 200" is entry 8 of HPACK's static table (RFC 7541 appendix A), so the whole
             * block of a 200 is the one octet of an indexed field. A 303 is two literals without
             * indexing, their names by the static table's index: ":status" by 8 and "location" by
             * 46, which is 15 in the prefix of four bits and 31 in the octet behind it
             */

            static auto http2AnswerBlock( SAA_in const WireAnswer& answer ) -> std::string
            {
                using namespace bl;

                if( WireAnswerKind::Ok == answer.kind.value() )
                {
                    return h2peer::rawOctets( { 0x88 } );
                }

                BL_CHK_T(
                    false,
                    answer.location.size() < 127U,
                    UnexpectedException(),
                    BL_MSG()
                        << "The wire peer writes a location whose length fits one octet"
                    );

                return
                    h2peer::rawOctets( { 0x08, 0x03, '3', '0', '3', 0x0F, 0x1F } ) +
                    h2peer::rawOctets( { static_cast< int >( answer.location.size() ) } ) +
                    answer.location;
            }

            void serveHttp2(
                SAA_inout       sslstream_t&                                    stream,
                SAA_in          const std::size_t                               index,
                SAA_inout       bl::eh::error_code&                             ec
                )
            {
                using namespace bl;

                /*
                 * For a request responder: the one decoder a connection's blocks share (RFC 7541
                 * 2.2), and the request line of each stream which has not ended yet
                 */

                http2::HpackDecoder decoder;

                std::map< std::uint32_t, request_line_t > requestLines;

                const auto preface = readExactly( stream, http2::Globals::g_connectionPreface.size(), ec );

                if( preface != http2::Globals::g_connectionPreface )
                {
                    recordFailure( "the client sent something other than the HTTP/2 preface" );

                    return;
                }

                send( stream, h2peer::frameOctets( FRAME_SETTINGS, 0U, 0U ) );

                for( ;; )
                {
                    const auto header = readExactly( stream, 9U, ec );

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

                    frame.payload = readExactly( stream, length, ec );

                    if( frame.payload.size() != length )
                    {
                        return;
                    }

                    {
                        BL_MUTEX_GUARD( m_lock );

                        m_connections[ index ].frames.push_back( frame );
                    }

                    if( m_requestResponder && FRAME_HEADERS == frame.type )
                    {
                        requestLines[ frame.streamId ] = readRequestLine( decoder, frame );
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
                        countRead();

                        WireAnswer answer;

                        if( m_requestResponder )
                        {
                            const auto& line = requestLines[ frame.streamId ];

                            answer = m_requestResponder( line.first, line.second );

                            requestLines.erase( frame.streamId );
                        }

                        if( WireAnswerKind::None == answer.kind.value() )
                        {
                            continue;
                        }

                        send(
                            stream,
                            h2peer::frameOctets(
                                FRAME_HEADERS,
                                static_cast< std::uint8_t >( FLAG_END_STREAM | FLAG_END_HEADERS ),
                                frame.streamId,
                                http2AnswerBlock( answer )
                                )
                            );

                        countAnswered();
                    }
                }
            }

            /**
             * @brief The length of the body a request head announces, 0 where it announces none
             */

            static std::size_t contentLengthOf( SAA_in const std::string& head )
            {
                static const std::string name( "content-length:" );

                for( const auto& line : fieldLinesOf( head ) )
                {
                    if( 0U == bl::str::ascii::to_lower_copy( line ).find( name ) )
                    {
                        return bl::utils::lexical_cast< std::size_t >(
                            bl::str::ascii::trim_ws_copy( line.substr( name.size() ) )
                            );
                    }
                }

                return 0U;
            }

            /**
             * @brief The answer to a request head: the request responder's, asked by the method and
             * the path of the request line, or else the head responder's. Empty when the request
             * responder gives no answer
             */

            auto http1Answer( SAA_in const std::string& head ) const -> std::string
            {
                if( ! m_requestResponder )
                {
                    return m_headResponder ? m_headResponder( head ) : okResponse();
                }

                const auto methodEnd = head.find( ' ' );
                const auto pathEnd = head.find( ' ', methodEnd + 1U );

                const auto answer = m_requestResponder(
                    head.substr( 0U, methodEnd ),
                    head.substr( methodEnd + 1U, pathEnd - methodEnd - 1U )
                    );

                switch( answer.kind.value() )
                {
                    case WireAnswerKind::Ok:
                        return okResponse();

                    case WireAnswerKind::SeeOther:
                        return
                            "HTTP/1.1 303 See Other\r\nLocation: " + answer.location +
                            "\r\nContent-Length: 0\r\n\r\n";

                    case WireAnswerKind::None:
                        break;
                }

                return std::string();
            }

            void serveHttp1(
                SAA_inout       sslstream_t&                                    stream,
                SAA_in          const std::size_t                               index,
                SAA_inout       bl::eh::error_code&                             ec
                )
            {
                /*
                 * What has been read and not yet taken: a request's body may come with its head, and
                 * the next request with either
                 */

                std::string unread;

                const auto readSome = [ &stream, &ec, &unread ]() -> bool
                {
                    char buffer[ 1024 ];

                    const auto transferred =
                        stream.read_some( bl::asio::buffer( buffer, sizeof( buffer ) ), ec );

                    unread.append( buffer, transferred );

                    return ! ec && 0U != transferred;
                };

                for( ;; )
                {
                    static const std::string headEnd( "\r\n\r\n" );

                    while( std::string::npos == unread.find( headEnd ) )
                    {
                        if( ! readSome() )
                        {
                            return;
                        }
                    }

                    const auto headSize = unread.find( headEnd ) + headEnd.size();
                    const auto head = unread.substr( 0U, headSize );
                    const auto bodySize = contentLengthOf( head );

                    while( unread.size() - headSize < bodySize )
                    {
                        if( ! readSome() )
                        {
                            return;
                        }
                    }

                    {
                        BL_MUTEX_GUARD( m_lock );

                        m_connections[ index ].heads.push_back( head );
                        m_connections[ index ].bodies.push_back( unread.substr( headSize, bodySize ) );
                    }

                    unread.erase( 0U, headSize + bodySize );

                    countRead();

                    const auto answer = http1Answer( head );

                    if( m_requestResponder && answer.empty() )
                    {
                        continue;
                    }

                    send( stream, answer );

                    countAnswered();
                }
            }

            bl::cpp::SafeUniquePtr< bl::asio::ssl::context >                    m_serverContext;

            bl::asio::io_service                                                m_ioService;
            bl::asio::ip::tcp::acceptor                                         m_acceptor;
            bl::os::port_t                                                      m_port;
            const head_responder_t                                              m_headResponder;
            const request_responder_t                                           m_requestResponder;

            mutable bl::os::mutex                                               m_lock;
            mutable bl::os::condition_variable                                  m_cv;

            bool                                                                m_isStopRequested;
            std::size_t                                                         m_read;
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

    } // sessionprofile

} // utest

#endif /* __UTEST_TLSWIREPEER_H_ */
