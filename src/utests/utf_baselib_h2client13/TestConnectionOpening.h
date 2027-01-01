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

#ifndef __UTEST_TESTCONNECTIONOPENING_H_
#define __UTEST_TESTCONNECTIONOPENING_H_

#include <baselib/http2/Http2ConnectionTask.h>
#include <baselib/http2/FrameCodec.h>
#include <baselib/http2/Globals.h>

#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/ConnectionPool.h>
#include <baselib/httpclient/HttpClientRequestTask.h>
#include <baselib/httpclient/Http1ConnectionTask.h>
#include <baselib/httpclient/ClientConnectionTaskBase.h>
#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/crypto/CryptoBase.h>

#include <baselib/tasks/TcpSslStrandedStreams.h>
#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/ThreadPool.h>
#include <baselib/core/Uri.h>
#include <baselib/core/BaseIncludes.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <utests/baselib/Http1DriverTestUtils.h>
#include <utests/baselib/TlsTeardownTestUtils.h>
#include <utests/baselib/TlsWirePeer.h>
#include <utests/baselib/UtfCrypto.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * WHAT A CONNECTION CAPTURES OF ITS OWN OPENING, AND HOW IT PUBLISHES IT - CS-16, L7-G's core
 * change-set (notes/plans/issues/l7-g-fidelity-report-design.md, 3.2 and 6). A connection whose
 * configuration asks records the ClientHello its stream wrote, the version and cipher its handshake
 * settled, and its HTTP/2 opening up to the frame which ends the first request's header block; it
 * publishes that record once, the way negotiated( ) is published, and both drivers answer it through
 * a second, queried interface (ClientConnection.h, ConnectionOpeningSource).
 *
 * The cases see the record where a server sees what it describes: the wire peer
 * (utests/baselib/TlsWirePeer.h) keeps the ClientHello it received and every frame it read, so each
 * comparison is with what reached the far end, byte for byte - not with what the profile asked for.
 * The capture is new API, so no case can run red at the parent; each is shown red against a control
 * which breaks the property it pins (the note's 6).
 */

namespace utest
{
    namespace connectionopening
    {
        using tlsteardown::WAIT_IN_MILLISECONDS;
        using tlsteardown::OneShotSignal;
        using tlsteardown::chkOrFail;
        using tlsteardown::makeTlsKey;

        using sessionprofile::WirePeer;
        using sessionprofile::WireFrame;
        using sessionprofile::WireConnection;

        using http1driver::RecordingSink;
        using http1driver::RecordingSinkImpl;

        typedef bl::tasks::TcpSslSocketAsyncStrandedBase                        tls_stream_t;
        typedef bl::httpclient::ClientDriverFactoryT< tls_stream_t >            factory_t;
        typedef bl::httpclient::ConnectionOpening                               ConnectionOpening;
        typedef ConnectionOpening::Http2Opening                                 Http2Opening;

        enum : std::uint8_t
        {
            FRAME_CONTINUATION                  = 0x09U,
        };

        /*************************************************************************************
         * The driver, and what a case asks of it
         */

        /**
         * @brief The HTTP/2 driver over the stranded TLS policy, capturing its opening or not, with its
         * first write, its publication and its stop made observable
         *
         * onWriteScheduled( ) runs on the strand immediately before each write is issued - after the
         * driver has added that write to the opening's record (captureOpening( )) - so a record which
         * that write completed is published by the time it signals
         */

        class OpeningDriver : public bl::tasks::Http2ConnectionTaskT< tls_stream_t >
        {
            BL_DECLARE_OBJECT_IMPL( OpeningDriver )

        public:

            typedef bl::tasks::Http2ConnectionTaskT< tls_stream_t >             base_type;

        protected:

            OneShotSignal                                                       m_firstWrite;
            OneShotSignal                                                       m_published;
            OneShotSignal                                                       m_stop;

            /*
             * Touched only on the strand, then read after a wait on m_firstWrite
             */

            std::size_t                                                         m_firstWriteSize;

            OpeningDriver(
                SAA_in          bl::httpclient::ConnectionKey                   key,
                SAA_in          base_type::factory_ptr_t                        driverFactory,
                SAA_in          const bool                                      isOpeningCaptured
                )
                :
                base_type(
                    BL_PARAM_FWD( key ),
                    BL_PARAM_FWD( driverFactory ),
                    bl::tasks::Http2ConnectionConfig(),
                    bl::tasks::ProxyConfig::none(),
                    configOf( isOpeningCaptured ),
                    false /* logExceptions */
                    ),
                m_firstWriteSize( 0U )
            {
            }

            static auto configOf( SAA_in const bool isOpeningCaptured ) -> bl::tasks::ClientConnectionConfig
            {
                bl::tasks::ClientConnectionConfig config;

                config.isOpeningCaptured = isOpeningCaptured;

                return config;
            }

            virtual void onWriteScheduled( SAA_in const bl::http2::Session::wire_buffer_t& buffer ) OVERRIDE
            {
                base_type::onWriteScheduled( buffer );

                if( 0U == m_firstWriteSize )
                {
                    m_firstWriteSize = buffer.size();

                    m_firstWrite.signal();
                }

                if( base_type::opening() )
                {
                    m_published.signal();
                }
            }

            virtual auto onTaskStoppedNothrow(
                SAA_in_opt          const std::exception_ptr&                   eptrIn = nullptr,
                SAA_inout_opt       bool*                                       isExpectedException = nullptr
                ) NOEXCEPT
                -> std::exception_ptr OVERRIDE
            {
                auto result = base_type::onTaskStoppedNothrow( eptrIn, isExpectedException );

                BL_NOEXCEPT_BEGIN()

                m_stop.signal();

                BL_NOEXCEPT_END()

                return result;
            }

        public:

            bool waitForFirstWrite() const
            {
                return m_firstWrite.waitFor( static_cast< std::size_t >( WAIT_IN_MILLISECONDS ) );
            }

            /**
             * @brief The size of the first write, valid once waitForFirstWrite( ) returned true
             */

            std::size_t firstWriteSize() const NOEXCEPT
            {
                return m_firstWriteSize;
            }

            bool waitForPublished() const
            {
                return m_published.waitFor( static_cast< std::size_t >( WAIT_IN_MILLISECONDS ) );
            }

            bool waitForStop() const
            {
                return m_stop.waitFor( static_cast< std::size_t >( WAIT_IN_MILLISECONDS ) );
            }
        };

        typedef bl::om::ObjectImpl< OpeningDriver >                             OpeningDriverImpl;

        /**
         * @brief The driver, never started, with a record written the way the strand writes it and not
         * published - the contract case's type
         */

        class UnpublishedOpeningDriver : public bl::tasks::Http2ConnectionTaskT< tls_stream_t >
        {
            BL_DECLARE_OBJECT_IMPL( UnpublishedOpeningDriver )

        public:

            typedef bl::tasks::Http2ConnectionTaskT< tls_stream_t >             base_type;

        protected:

            UnpublishedOpeningDriver( SAA_in base_type::factory_ptr_t driverFactory )
                :
                base_type(
                    makeTlsKey( 443U ),
                    BL_PARAM_FWD( driverFactory )
                    )
            {
            }

        public:

            void writeUnpublished( SAA_in const ConnectionOpening& opening )
            {
                base_type::m_openingUnderway = std::make_shared< ConnectionOpening >( opening );
            }

            void publish()
            {
                base_type::publishOpening();
            }
        };

        typedef bl::om::ObjectImpl< UnpublishedOpeningDriver >                  UnpublishedOpeningDriverImpl;

        /**
         * @brief A driver factory with the HTTP/1.1 driver registered - what the fallback hands the
         * connected stream to, as the session's own factory does (ClientSession.h, makeDriverFactory( ))
         */

        inline auto makeFallbackFactory() -> std::shared_ptr< factory_t >
        {
            using namespace bl;
            using namespace bl::httpclient;

            const auto factory = std::make_shared< factory_t >();

            factory -> registerDriver(
                HttpProtocol::Http11,
                [](
                    SAA_in          const NegotiatedProtocol&                   negotiated,
                    SAA_inout       tls_stream_t::stream_ref&&                  connectedStream,
                    SAA_in          const ConnectionKey&                        key
                    )
                    -> om::ObjPtr< ClientConnection >
                {
                    return om::qi< ClientConnection >(
                        tasks::Http1ConnectionTaskImpl< tls_stream_t >::createInstance(
                            cpp::copy( negotiated ),
                            BL_PARAM_FWD( connectedStream ),
                            cpp::copy( key )
                            )
                        );
                }
                );

            return factory;
        }

        inline auto makeRequest(
            SAA_in          const bl::os::port_t                                port,
            SAA_in_opt      const std::string&                                  method = "GET"
            )
            -> bl::httpclient::ClientRequest
        {
            bl::httpclient::ClientRequest request;

            request.method( bl::cpp::copy( method ) );

            request.url(
                bl::net::Uri::parse(
                    "https://localhost:" + bl::utils::lexical_cast< std::string >( port ) + "/opening"
                    )
                );

            return request;
        }

        /**
         * @brief Letters and digits from a fixed seed - a value HPACK cannot shrink below a bound which
         * a case picks it to pass
         */

        inline auto fillerOf( SAA_in const std::size_t size ) -> std::string
        {
            static const char alphabet[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

            std::string value( size, 'a' );

            std::uint32_t state = 0x12345678U;

            for( std::size_t i = 0U; i < size; ++i )
            {
                state = state * 1664525U + 1013904223U;

                value[ i ] = alphabet[ ( state >> 16 ) % ( sizeof( alphabet ) - 1U ) ];
            }

            return value;
        }

        /*************************************************************************************
         * Reading an opening back, and the peer's frames beside it
         */

        inline bool isHeaderBlockEnd( SAA_in const WireFrame& frame ) NOEXCEPT
        {
            return
                ( WirePeer::FRAME_HEADERS == frame.type.value() || FRAME_CONTINUATION == frame.type.value() ) &&
                0U != ( frame.flags.value() & WirePeer::FLAG_END_HEADERS );
        }

        /**
         * @brief The frames of a captured HTTP/2 opening, after its client preface - or a failure
         */

        inline auto framesOf(
            SAA_in          const std::vector< std::uint8_t >&                  bytes,
            SAA_inout       std::string&                                        failure
            )
            -> std::vector< WireFrame >
        {
            const auto& preface = bl::http2::Globals::g_connectionPreface;

            std::vector< WireFrame > frames;

            if( bytes.size() < preface.size() || ! std::equal( preface.begin(), preface.end(), bytes.begin() ) )
            {
                failure = "the captured opening does not begin with the client preface";

                return frames;
            }

            std::size_t pos = preface.size();

            while( pos < bytes.size() )
            {
                if( pos + bl::http2::Globals::FRAME_HEADER_SIZE > bytes.size() )
                {
                    failure = "the captured opening ends inside a frame header";

                    return frames;
                }

                const auto header = bl::http2::FrameCodec::parseFrameHeader( bytes.data() + pos );

                const std::size_t payloadAt = pos + bl::http2::Globals::FRAME_HEADER_SIZE;
                const std::size_t end = payloadAt + header.length.value();

                if( end > bytes.size() )
                {
                    failure = "the captured opening ends inside a frame's payload";

                    return frames;
                }

                WireFrame frame;

                frame.type = header.type.value();
                frame.flags = header.flags.value();
                frame.streamId = header.streamId.value();

                frame.payload.assign(
                    reinterpret_cast< const char* >( bytes.data() + payloadAt ),
                    header.length.value()
                    );

                frames.push_back( frame );

                pos = end;
            }

            return frames;
        }

        /**
         * @brief The peer's frames up to and including the one which ends the first header block, or
         * none if no header block ended
         */

        inline auto upToTheFirstHeaderBlock( SAA_in const std::vector< WireFrame >& frames )
            -> std::vector< WireFrame >
        {
            std::vector< WireFrame > result;

            for( const auto& frame : frames )
            {
                result.push_back( frame );

                if( isHeaderBlockEnd( frame ) )
                {
                    return result;
                }
            }

            return std::vector< WireFrame >();
        }

        inline bool isSameFrame( SAA_in const WireFrame& lhs, SAA_in const WireFrame& rhs ) NOEXCEPT
        {
            return
                lhs.type.value() == rhs.type.value() &&
                lhs.flags.value() == rhs.flags.value() &&
                lhs.streamId.value() == rhs.streamId.value() &&
                lhs.payload == rhs.payload;
        }

        inline bool isSameFrames(
            SAA_in          const std::vector< WireFrame >&                     lhs,
            SAA_in          const std::vector< WireFrame >&                     rhs
            )
        {
            return lhs.size() == rhs.size() && std::equal( lhs.begin(), lhs.end(), rhs.begin(), isSameFrame );
        }

        inline auto describeFrames( SAA_in const std::vector< WireFrame >& frames ) -> std::string
        {
            std::string text;

            for( const auto& frame : frames )
            {
                if( ! text.empty() )
                {
                    text += " ";
                }

                text +=
                    "[type " + bl::utils::lexical_cast< std::string >( unsigned( frame.type.value() ) ) +
                    " flags " + bl::utils::lexical_cast< std::string >( unsigned( frame.flags.value() ) ) +
                    " stream " + bl::utils::lexical_cast< std::string >( frame.streamId.value() ) +
                    " length " + bl::utils::lexical_cast< std::string >( frame.payload.size() ) + "]";
            }

            return text.empty() ? std::string( "(none)" ) : text;
        }

        inline auto describeState( SAA_in const std::shared_ptr< const ConnectionOpening >& opening )
            -> std::string
        {
            if( ! opening )
            {
                return "no record";
            }

            std::string state;

            switch( opening -> http2State.value() )
            {
                case Http2Opening::NotSpoken:
                    state = "NotSpoken";
                    break;

                case Http2Opening::Captured:
                    state = "Captured";
                    break;

                case Http2Opening::OverBound:
                    state = "OverBound";
                    break;
            }

            return
                "a record: hello " + bl::utils::lexical_cast< std::string >( opening -> clientHello.size() ) +
                " bytes, '" + opening -> tlsVersion + "', '" + opening -> tlsCipher + "', HTTP/2 " + state +
                " with " + bl::utils::lexical_cast< std::string >( opening -> http2Opening.size() ) + " bytes";
        }

        /*************************************************************************************
         * One request on one driver
         */

        /**
         * @brief What a run of one request on one driver saw
         */

        struct OneRun
        {
            bool                                                                isFirstWrite;
            bool                                                                isClosed;
            bool                                                                isStopped;
            unsigned                                                            status;
            std::size_t                                                         firstWriteSize;

            std::shared_ptr< const ConnectionOpening >                          opening;

            OneRun()
                :
                isFirstWrite( false ),
                isClosed( false ),
                isStopped( false ),
                status( 0U ),
                firstWriteSize( 0U )
            {
            }

            auto describe() const -> std::string
            {
                return
                    std::string( "closed " ) + ( isClosed ? "yes" : "no" ) +
                    ", status " + bl::utils::lexical_cast< std::string >( status ) +
                    ", stopped " + ( isStopped ? "yes" : "no" ) +
                    ", " + describeState( opening );
            }
        };

        /**
         * @brief Runs one request through a driver to the peer and reads the record once the response
         * is in
         *
         * THE RESPONSE IS THE RENDEZVOUS. A record is published before the write which completes it is
         * issued, and the response to a request comes after that request's HEADERS went out; the sink is
         * signalled under its own lock, so the read after waitForClosed( ) is ordered after the
         * publication. 'isSubmittedLate' holds the request back until the first write was scheduled,
         * so that write carries no HEADERS and the opening ends in a later one. 'behind' is one more
         * request, submitted right behind the first one and so opened with it
         */

        inline auto runOneRequest(
            SAA_in          const WirePeer&                                     peer,
            SAA_in          const bool                                          isOpeningCaptured,
            SAA_in          const bl::httpclient::ClientRequest&                request,
            SAA_in_opt      const bool                                          isSubmittedLate = false,
            SAA_in_opt      const bl::httpclient::ClientRequest*                behind = nullptr
            )
            -> OneRun
        {
            using namespace bl;
            using namespace bl::tasks;
            using namespace bl::httpclient;

            OneRun run;

            const auto driver = OpeningDriverImpl::createInstance(
                makeTlsKey( peer.port() ),
                std::make_shared< factory_t >(),
                isOpeningCaptured
                );

            const auto connection = om::qi< ClientConnection >( driver );
            const auto source = om::qi< ConnectionOpeningSource >( driver );
            const auto task = om::qi< Task >( driver );
            const auto sink = RecordingSinkImpl::createInstance();
            const auto sinkBehind = RecordingSinkImpl::createInstance();

            scheduleAndExecuteInParallel(
                [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepAll );

                    if( ! isSubmittedLate )
                    {
                        ( void ) connection -> submit( request, om::qi< ClientStreamEventSink >( sink ) );
                    }

                    if( behind )
                    {
                        ( void ) connection -> submit( *behind, om::qi< ClientStreamEventSink >( sinkBehind ) );
                    }

                    eq -> push_back( task );

                    run.isFirstWrite = driver -> waitForFirstWrite();

                    if( run.isFirstWrite )
                    {
                        run.firstWriteSize = driver -> firstWriteSize();
                    }

                    if( isSubmittedLate && run.isFirstWrite )
                    {
                        ( void ) connection -> submit( request, om::qi< ClientStreamEventSink >( sink ) );
                    }

                    run.isClosed = sink -> waitForClosed() && ( ! behind || sinkBehind -> waitForClosed() );

                    if( run.isClosed )
                    {
                        run.opening = source -> opening();

                        const auto blocks = sink -> blocks();

                        if( ! blocks.empty() )
                        {
                            run.status = blocks.back().status;
                        }
                    }

                    task -> requestCancel();

                    run.isStopped = driver -> waitForStop();

                    eq -> wait( task );
                }
                );

            return run;
        }

        /*************************************************************************************
         * A peer which makes the client retry
         */

        /**
         * @brief A loopback TLS peer which drops the client's first connection in the middle of its
         * handshake and completes the second, keeping the ClientHello of each
         *
         * The first connection's hello is read whole and the stream ended in order - an orderly end of
         * the stream before the ServerHello, which the establisher answers by restarting the whole
         * resolve / connect / handshake transaction (utf_baselib_http2's TcpPreHandshakeStageTls cases
         * pin that). The second hello is the one its message callback sees. Everything runs on the
         * case's thread, each wait under a deadline
         */

        class RetryPeer
        {
            BL_NO_COPY_OR_MOVE( RetryPeer )

        public:

            typedef bl::asio::ssl::stream< bl::asio::ip::tcp::socket >          sslstream_t;

            RetryPeer()
                :
                m_serverContext(
                    bl::crypto::CryptoBase::createAsioSslServerContext(
                        test::UtfCrypto::getDefaultServerKey(),
                        test::UtfCrypto::getDefaultServerCertificate()
                        )
                    ),
                m_acceptor( m_ioService ),
                m_timer( m_ioService )
            {
                bl::crypto::CryptoBase::setAlpnServerPreference(
                    *m_serverContext,
                    std::vector< std::string >( 1U, "h2" )
                    );

                ::SSL_CTX_set_msg_callback( m_serverContext -> native_handle(), &RetryPeer::onMessage );
                ::SSL_CTX_set_msg_callback_arg( m_serverContext -> native_handle(), this );

                const bl::asio::ip::tcp::endpoint endpoint( bl::asio::ip::address_v4::loopback(), 0U );

                m_acceptor.open( endpoint.protocol() );
                m_acceptor.bind( endpoint );
                m_acceptor.listen();
            }

            ~RetryPeer() NOEXCEPT
            {
                if( m_stream )
                {
                    bl::eh::error_code ec;

                    m_stream -> next_layer().close( ec );
                }
            }

            auto port() const -> bl::os::port_t
            {
                return m_acceptor.local_endpoint().port();
            }

            /**
             * @brief Accepts the first attempt, reads its ClientHello whole and ends the stream
             *
             * Whole, from the record's own length, so that no byte of it is left in the receive queue:
             * a close with bytes unread is an abortive one, and would make this a different case
             */

            void acceptAndDrop()
            {
                bl::asio::ip::tcp::socket socket( m_ioService );

                acceptOne( socket );

                std::vector< unsigned char > header( SSL3_RT_HEADER_LENGTH );

                readExactly( socket, header );

                UTF_REQUIRE_EQUAL( unsigned( header[ 0 ] ), unsigned( SSL3_RT_HANDSHAKE ) );

                const std::size_t bodySize = ( std::size_t( header[ 3 ] ) << 8 ) + header[ 4 ];

                std::vector< unsigned char > body( bodySize );

                readExactly( socket, body );

                UTF_REQUIRE( bodySize > SSL3_HM_HEADER_LENGTH );
                UTF_REQUIRE_EQUAL( unsigned( body[ 0 ] ), unsigned( SSL3_MT_CLIENT_HELLO ) );

                m_firstHello = body;

                bl::eh::error_code ec;

                socket.shutdown( bl::asio::ip::tcp::socket::shutdown_send, ec );
                socket.close( ec );
            }

            /**
             * @brief Accepts the retry and completes the server side of its handshake, so that the
             * client goes on to its opening; the stream stays open until this peer goes
             */

            void acceptAndHandshake()
            {
                m_stream = bl::cpp::SafeUniquePtr< sslstream_t >::attach(
                    new sslstream_t( m_ioService, *m_serverContext )
                    );

                acceptOne( m_stream -> next_layer() );

                bl::eh::error_code ec;

                m_stream -> handshake( bl::asio::ssl::stream_base::server, ec );

                UTF_REQUIRE_EQUAL( bl::eh::error_code(), ec );
            }

            /**
             * @brief Ends the second connection: its socket is closed, so the client's read and its
             * protocol shutdown see the end of the stream instead of waiting on a peer which reads
             * nothing
             */

            void release()
            {
                if( m_stream )
                {
                    bl::eh::error_code ec;

                    m_stream -> next_layer().shutdown( bl::asio::ip::tcp::socket::shutdown_both, ec );
                    m_stream -> next_layer().close( ec );
                }
            }

            auto firstHello() const -> std::vector< unsigned char >
            {
                return m_firstHello;
            }

            auto secondHello() const -> std::vector< unsigned char >
            {
                BL_MUTEX_GUARD( m_lock );

                return m_secondHello;
            }

        private:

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
                BL_UNUSED( ssl );

                if( 0 != isWritten || SSL3_RT_HANDSHAKE != contentType || 0U == length )
                {
                    return;
                }

                const auto* const bytes = static_cast< const unsigned char* >( buffer );

                if( SSL3_MT_CLIENT_HELLO != bytes[ 0 ] )
                {
                    return;
                }

                auto* const self = static_cast< RetryPeer* >( arg );

                BL_MUTEX_GUARD( self -> m_lock );

                if( self -> m_secondHello.empty() )
                {
                    self -> m_secondHello.assign( bytes, bytes + length );
                }
            }

            template
            <
                typename CANCELABLE
            >
            void armDeadline( SAA_inout CANCELABLE& cancelable )
            {
                m_timer.expires_from_now( bl::time::milliseconds( static_cast< long >( WAIT_IN_MILLISECONDS ) ) );

                m_timer.async_wait(
                    [ &cancelable ]( SAA_in const bl::eh::error_code& ec ) -> void
                    {
                        if( bl::asio::error::operation_aborted != ec )
                        {
                            bl::eh::error_code cancelEc;

                            cancelable.cancel( cancelEc );
                        }
                    }
                    );
            }

            void runService()
            {
                #if ( ( BOOST_VERSION / 100 ) >= 1066 )
                m_ioService.restart();
                #else
                m_ioService.reset();
                #endif

                m_ioService.run();
            }

            void acceptOne( SAA_inout bl::asio::ip::tcp::socket& socket )
            {
                bl::eh::error_code acceptEc;
                bool isAccepted = false;

                m_acceptor.async_accept(
                    socket,
                    [ this, &acceptEc, &isAccepted ]( SAA_in const bl::eh::error_code& ec ) -> void
                    {
                        acceptEc = ec;
                        isAccepted = true;

                        m_timer.cancel();
                    }
                    );

                armDeadline( m_acceptor );

                runService();

                UTF_REQUIRE( isAccepted );
                UTF_REQUIRE_EQUAL( bl::eh::error_code(), acceptEc );
            }

            void readExactly(
                SAA_inout       bl::asio::ip::tcp::socket&                      socket,
                SAA_inout       std::vector< unsigned char >&                   buffer
                )
            {
                bl::eh::error_code readEc;
                std::size_t transferred = 0U;
                bool isRead = false;

                bl::asio::async_read(
                    socket,
                    bl::asio::buffer( buffer ),
                    [ this, &readEc, &transferred, &isRead ](
                        SAA_in      const bl::eh::error_code&                   ec,
                        SAA_in      const std::size_t                           bytes
                        ) -> void
                    {
                        readEc = ec;
                        transferred = bytes;
                        isRead = true;

                        m_timer.cancel();
                    }
                    );

                armDeadline( socket );

                runService();

                UTF_REQUIRE( isRead );
                UTF_REQUIRE_EQUAL( bl::eh::error_code(), readEc );
                UTF_REQUIRE_EQUAL( transferred, buffer.size() );
            }

            bl::cpp::SafeUniquePtr< bl::asio::ssl::context >                    m_serverContext;

            bl::asio::io_service                                                m_ioService;
            bl::asio::ip::tcp::acceptor                                         m_acceptor;
            bl::asio::deadline_timer                                            m_timer;

            bl::cpp::SafeUniquePtr< sslstream_t >                               m_stream;

            std::vector< unsigned char >                                        m_firstHello;

            mutable bl::os::mutex                                               m_lock;
            std::vector< unsigned char >                                        m_secondHello;
        };

        /*************************************************************************************
         * A pool of one connection, for the request task
         */

        class OneDriverPool : public bl::httpclient::ConnectionPool
        {
            BL_DECLARE_OBJECT_IMPL_ONEIFACE( OneDriverPool, bl::httpclient::ConnectionPool )

        protected:

            const bl::om::ObjPtrCopyable< bl::httpclient::ClientConnection >    m_connection;

            OneDriverPool( SAA_in const bl::om::ObjPtr< bl::httpclient::ClientConnection >& connection )
                :
                m_connection( connection )
            {
            }

        public:

            virtual void acquire(
                SAA_in          const bl::httpclient::ConnectionKey&            key,
                SAA_in          const bl::httpclient::ClientRequest&            request,
                SAA_in          on_ready_callback_t&&                           onReady,
                SAA_in_opt      const bl::om::ObjPtrCopyable< bl::tasks::TaskControlToken >&
                                                                                controlToken = nullptr
                ) OVERRIDE
            {
                BL_UNUSED( controlToken );
                BL_UNUSED( key );
                BL_UNUSED( request );

                const auto connection = m_connection;
                const on_ready_callback_t callback( BL_PARAM_FWD( onReady ) );

                bl::ThreadPoolDefault::getDefault( bl::ThreadPoolId::GeneralPurpose ) ->
                    aioService().post(
                        [ connection, callback ]() -> void
                        {
                            callback( connection, nullptr );
                        }
                        );
            }

            virtual void releaseStream(
                SAA_in          const bl::om::ObjPtr< bl::httpclient::ClientConnection >& connection,
                SAA_in          const bl::httpclient::stream_handle_t           handle,
                SAA_in          const bl::httpclient::RequestOutcome            outcome
                ) NOEXCEPT OVERRIDE
            {
                BL_UNUSED( connection );
                BL_UNUSED( handle );
                BL_UNUSED( outcome );
            }
        };

        typedef bl::om::ObjectImpl< OneDriverPool >                             OneDriverPoolImpl;

    } // connectionopening

} // utest

/************************************************************************
 * The record of a connection whose configuration asks, and of one whose does not
 */

/**
 * @brief A connection whose configuration asks records the ClientHello the peer received, byte for
 * byte, with the version and the cipher its handshake settled, and an HTTP/2 opening it captured
 */

UTF_AUTO_TEST_CASE( ConnectionOpening_ACapturingConnectionRecordsTheClientHelloItSentTests )
{
    using namespace bl;
    using namespace utest::connectionopening;

    WirePeer peer( std::vector< std::string >( 1U, "h2" ) );

    const auto run = runOneRequest( peer, true /* isOpeningCaptured */, makeRequest( peer.port() ) );

    chkOrFail( run.isClosed && 200U == run.status, "the request was not answered; " + run.describe() );
    chkOrFail( nullptr != run.opening, "the capturing connection published no record; " + run.describe() );

    const auto connections = peer.connections();

    UTF_REQUIRE_EQUAL( connections.size(), 1U );
    UTF_REQUIRE( ! connections[ 0 ].clientHello.empty() );

    UTF_REQUIRE( run.opening -> clientHello == connections[ 0 ].clientHello );
    UTF_REQUIRE_EQUAL( run.opening -> tlsVersion, std::string( "TLSv1.3" ) );
    UTF_REQUIRE( ! run.opening -> tlsCipher.empty() );
    UTF_REQUIRE( Http2Opening::Captured == run.opening -> http2State.value() );
    UTF_REQUIRE( ! run.opening -> http2Opening.empty() );
    UTF_REQUIRE_EQUAL( 0U, static_cast< unsigned >( run.opening -> askedHeadersWeight.value() ) );

    UTF_REQUIRE( run.isStopped );

    /*
     * The weight which the first request asked for is in the record, also when another one was opened with it
     */

    {
        WirePeer another( std::vector< std::string >( 1U, "h2" ) );

        auto first = makeRequest( another.port() );
        auto second = first;

        first.http2HeadersWeight( 219U );
        second.http2HeadersWeight( 146U );

        const auto both =
            runOneRequest( another, true /* isOpeningCaptured */, first, false /* isSubmittedLate */, &second );

        chkOrFail( both.isClosed && 200U == both.status, "the requests were not answered; " + both.describe() );
        chkOrFail( nullptr != both.opening, "the capturing connection published no record; " + both.describe() );

        UTF_REQUIRE_EQUAL( another.connections().size(), 1U );
        UTF_REQUIRE_EQUAL( 219U, static_cast< unsigned >( both.opening -> askedHeadersWeight.value() ) );
    }
}

/**
 * @brief A connection whose configuration does not ask records nothing, and answers the query with
 * nothing - the default every connection but a shaped one keeps
 */

UTF_AUTO_TEST_CASE( ConnectionOpening_AConnectionNotAskedRecordsNothingTests )
{
    using namespace bl;
    using namespace utest::connectionopening;

    WirePeer peer( std::vector< std::string >( 1U, "h2" ) );

    const auto run = runOneRequest( peer, false /* isOpeningCaptured */, makeRequest( peer.port() ) );

    chkOrFail( run.isClosed && 200U == run.status, "the request was not answered; " + run.describe() );
    chkOrFail( nullptr == run.opening, "a connection not asked to capture published a record; " + run.describe() );

    UTF_REQUIRE( run.isStopped );
}

/************************************************************************
 * Where the HTTP/2 opening ends
 */

/**
 * @brief The opening is the client preface and every frame the peer read up to and including the one
 * which ends the first header block - and nothing after it, though the request's DATA left in the same
 * write
 */

UTF_AUTO_TEST_CASE( ConnectionOpening_TheOpeningEndsWithTheFirstHeaderBlockTests )
{
    using namespace bl;
    using namespace bl::http2;
    using namespace utest::connectionopening;

    WirePeer peer( std::vector< std::string >( 1U, "h2" ) );

    auto request = makeRequest( peer.port(), "POST" );

    const std::string body( 4096U, 'b' );

    request.body( data::DataBlock::copy( body.c_str(), body.size() ) );

    const auto run = runOneRequest( peer, true /* isOpeningCaptured */, request );

    chkOrFail( run.isClosed && 200U == run.status, "the request was not answered; " + run.describe() );
    chkOrFail(
        nullptr != run.opening && Http2Opening::Captured == run.opening -> http2State.value(),
        "no HTTP/2 opening was captured; " + run.describe()
        );

    std::string failure;

    const auto captured = framesOf( run.opening -> http2Opening, failure );

    chkOrFail( failure.empty(), failure );

    const auto connections = peer.connections();

    UTF_REQUIRE_EQUAL( connections.size(), 1U );

    const auto& received = connections[ 0 ].frames;
    const auto expected = upToTheFirstHeaderBlock( received );

    chkOrFail(
        ! expected.empty() && isSameFrames( captured, expected ),
        "the captured opening is not what the peer read up to the first header block; captured " +
            describeFrames( captured ) + ", read " + describeFrames( received )
        );

    /*
     * The request's DATA came after that frame on the wire, and none of it is in the record
     */

    UTF_REQUIRE( received.size() > expected.size() );

    UTF_REQUIRE(
        std::any_of(
            received.begin() + static_cast< std::ptrdiff_t >( expected.size() ),
            received.end(),
            []( SAA_in const WireFrame& frame ) -> bool
            {
                return WirePeer::FRAME_DATA == frame.type.value();
            }
            )
        );

    UTF_REQUIRE(
        std::none_of(
            captured.begin(),
            captured.end(),
            []( SAA_in const WireFrame& frame ) -> bool
            {
                return WirePeer::FRAME_DATA == frame.type.value();
            }
            )
        );

    UTF_REQUIRE( run.isStopped );
}

/**
 * @brief When no request is waiting at the negotiation, the first write carries no HEADERS, and the
 * opening runs on over the writes which follow, to the frame which ends the first header block
 */

UTF_AUTO_TEST_CASE( ConnectionOpening_AnOpeningOverSeveralWritesEndsWithTheFirstHeaderBlockTests )
{
    using namespace bl;
    using namespace utest::connectionopening;

    WirePeer peer( std::vector< std::string >( 1U, "h2" ) );

    const auto run = runOneRequest(
        peer,
        true /* isOpeningCaptured */,
        makeRequest( peer.port() ),
        true /* isSubmittedLate */
        );

    chkOrFail( run.isFirstWrite, "the driver never wrote; " + run.describe() );
    chkOrFail( run.isClosed && 200U == run.status, "the request was not answered; " + run.describe() );
    chkOrFail(
        nullptr != run.opening && Http2Opening::Captured == run.opening -> http2State.value(),
        "no HTTP/2 opening was captured; " + run.describe()
        );

    /*
     * The record is longer than the first write: it ran on into a later one
     */

    UTF_REQUIRE( run.opening -> http2Opening.size() > run.firstWriteSize );

    std::string failure;

    const auto captured = framesOf( run.opening -> http2Opening, failure );

    chkOrFail( failure.empty(), failure );

    const auto connections = peer.connections();

    UTF_REQUIRE_EQUAL( connections.size(), 1U );

    const auto expected = upToTheFirstHeaderBlock( connections[ 0 ].frames );

    chkOrFail(
        ! expected.empty() && isSameFrames( captured, expected ),
        "the captured opening is not what the peer read up to the first header block; captured " +
            describeFrames( captured ) + ", read " + describeFrames( connections[ 0 ].frames )
        );

    UTF_REQUIRE( run.isStopped );
}

/**
 * @brief An opening which grows past the bound keeps nothing and says so - and the connection carries
 * on: the request is answered, and the TLS half is still recorded
 */

UTF_AUTO_TEST_CASE( ConnectionOpening_AnOpeningPastTheBoundKeepsNothingTests )
{
    using namespace bl;
    using namespace utest::connectionopening;

    WirePeer peer( std::vector< std::string >( 1U, "h2" ) );

    auto request = makeRequest( peer.port() );

    /*
     * Letters and digits take at least five bits each even in HPACK's Huffman code, so twice the bound
     * cannot compress under it
     */

    request.headers().append(
        "x-filler",
        fillerOf( 2U * static_cast< std::size_t >( ConnectionOpening::MAX_HTTP2_OPENING_SIZE ) )
        );

    const auto run = runOneRequest( peer, true /* isOpeningCaptured */, request );

    chkOrFail( run.isClosed && 200U == run.status, "the request was not answered; " + run.describe() );
    chkOrFail(
        nullptr != run.opening && Http2Opening::OverBound == run.opening -> http2State.value(),
        "an opening past the bound was not recorded as such; " + run.describe()
        );

    UTF_REQUIRE( run.opening -> http2Opening.empty() );
    UTF_REQUIRE( ! run.opening -> clientHello.empty() );

    UTF_REQUIRE( run.isStopped );
}

/************************************************************************
 * The fallback, and a retry
 */

/**
 * @brief On the HTTP/1.1 fallback the connection is the HTTP/1.1 driver, and it records the TLS half of
 * the handshake which the establishing task armed - with no HTTP/2 opening, since it speaks none
 */

UTF_AUTO_TEST_CASE( ConnectionOpening_TheFallbackRecordsItsTlsHalfTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace bl::httpclient;
    using namespace utest::connectionopening;

    WirePeer peer( std::vector< std::string >( 1U, "http/1.1" ) );

    const auto driver = OpeningDriverImpl::createInstance(
        makeTlsKey( peer.port() ),
        makeFallbackFactory(),
        true /* isOpeningCaptured */
        );

    const auto task = om::qi< Task >( driver );

    bool isStopped = false;

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            eq -> push_back( task );

            /*
             * The establishing task completes on the fallback: handing the stream over is all it does
             */

            isStopped = driver -> waitForStop();

            eq -> wait( task );
        }
        );

    chkOrFail( isStopped && ! task -> isFailed(), "the establishing task did not hand over" );

    const auto& fallback = driver -> connection();

    chkOrFail( nullptr != fallback, "no HTTP/1.1 driver was built" );
    UTF_REQUIRE( HttpProtocol::Http11 == fallback -> negotiated().protocol() );

    const auto source = om::tryQI< ConnectionOpeningSource >( fallback );

    chkOrFail( nullptr != source, "the HTTP/1.1 driver does not answer the opening's query" );

    const auto opening = source -> opening();

    chkOrFail( nullptr != opening, "the HTTP/1.1 driver recorded nothing" );

    const auto connections = peer.connections();

    UTF_REQUIRE_EQUAL( connections.size(), 1U );
    UTF_REQUIRE( ! connections[ 0 ].clientHello.empty() );

    UTF_REQUIRE( opening -> clientHello == connections[ 0 ].clientHello );
    UTF_REQUIRE( ! opening -> tlsVersion.empty() );
    UTF_REQUIRE( ! opening -> tlsCipher.empty() );
    UTF_REQUIRE( Http2Opening::NotSpoken == opening -> http2State.value() );
    UTF_REQUIRE( opening -> http2Opening.empty() );

    /*
     * The establishing task captured no HTTP/2 half, so it published nothing of its own
     */

    UTF_REQUIRE( nullptr == om::qi< ConnectionOpeningSource >( driver ) -> opening() );
}

/**
 * @brief A connection which retried records the ClientHello of the attempt which connected: the
 * capture is armed on each attempt's stream
 */

UTF_AUTO_TEST_CASE( ConnectionOpening_ARetryRecordsTheAttemptWhichConnectedTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace bl::httpclient;
    using namespace utest::connectionopening;

    RetryPeer peer;

    const auto driver = OpeningDriverImpl::createInstance(
        makeTlsKey( peer.port() ),
        std::make_shared< factory_t >(),
        true /* isOpeningCaptured */
        );

    const auto connection = om::qi< ClientConnection >( driver );
    const auto source = om::qi< ConnectionOpeningSource >( driver );
    const auto task = om::qi< Task >( driver );
    const auto sink = RecordingSinkImpl::createInstance();

    bool isPublished = false;
    bool isStopped = false;

    std::shared_ptr< const ConnectionOpening > opening;

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            ( void ) connection -> submit( makeRequest( peer.port() ), om::qi< ClientStreamEventSink >( sink ) );

            eq -> push_back( task );

            peer.acceptAndDrop();
            peer.acceptAndHandshake();

            /*
             * This peer speaks no HTTP/2, so the publication itself is the rendezvous: the driver signals
             * it on the strand, under the signal's lock
             */

            isPublished = driver -> waitForPublished();

            if( isPublished )
            {
                opening = source -> opening();
            }

            task -> requestCancel();

            /*
             * The peer reads nothing after the handshake, so it ends the connection itself: the
             * client's teardown then meets the end of the stream rather than a silent peer
             */

            peer.release();

            isStopped = driver -> waitForStop();

            eq -> wait( task );
        }
        );

    chkOrFail( isPublished, "the retried connection published no record; " + describeState( opening ) );
    chkOrFail( nullptr != opening, "the record vanished after its publication" );

    const auto first = peer.firstHello();
    const auto second = peer.secondHello();

    UTF_REQUIRE( ! first.empty() );
    UTF_REQUIRE( ! second.empty() );

    /*
     * Two hellos from one client differ - in their random, at the least - so the record is the
     * second, and not the first
     */

    UTF_REQUIRE( first != second );
    UTF_REQUIRE( opening -> clientHello == second );
    UTF_REQUIRE( opening -> clientHello != first );

    UTF_REQUIRE( isStopped );
}

/************************************************************************
 * The publication's contract, the request task, and the session's factory
 */

/**
 * @brief A record written and not published is read by no one; once published, a reader on another
 * thread which waited for the publication reads it whole
 */

UTF_AUTO_TEST_CASE( ConnectionOpening_ARecordWrittenButNotPublishedIsNotReadTests )
{
    using namespace bl;
    using namespace bl::httpclient;
    using namespace utest::connectionopening;

    const auto driver = UnpublishedOpeningDriverImpl::createInstance( std::make_shared< factory_t >() );
    const auto source = om::qi< ConnectionOpeningSource >( driver );

    ConnectionOpening written;

    written.clientHello.assign( 512U, 0x16U );
    written.tlsVersion = "TLSv1.3";
    written.tlsCipher = "TLS_AES_128_GCM_SHA256";
    written.http2State = Http2Opening::Captured;
    written.http2Opening.assign( 1024U, 0x50U );

    UTF_REQUIRE( nullptr == source -> opening() );

    driver -> writeUnpublished( written );

    UTF_REQUIRE( nullptr == source -> opening() );

    OneShotSignal published;

    std::shared_ptr< const ConnectionOpening > seen;

    os::thread reader(
        [ & ]() -> void
        {
            if( published.waitFor( static_cast< std::size_t >( WAIT_IN_MILLISECONDS ) ) )
            {
                seen = source -> opening();
            }
        }
        );

    driver -> publish();

    published.signal();

    reader.join();

    chkOrFail( nullptr != seen, "the reader did not see the published record" );

    UTF_REQUIRE( seen -> clientHello == written.clientHello );
    UTF_REQUIRE_EQUAL( seen -> tlsVersion, written.tlsVersion );
    UTF_REQUIRE_EQUAL( seen -> tlsCipher, written.tlsCipher );
    UTF_REQUIRE( Http2Opening::Captured == seen -> http2State.value() );
    UTF_REQUIRE( seen -> http2Opening == written.http2Opening );
}

/**
 * @brief The request task carries the record of the connection its response came over, read when the
 * response completed
 */

UTF_AUTO_TEST_CASE( ConnectionOpening_TheRequestTaskCarriesTheConnectionsRecordTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace bl::httpclient;
    using namespace utest::connectionopening;

    WirePeer peer( std::vector< std::string >( 1U, "h2" ) );

    const auto key = makeTlsKey( peer.port() );

    const auto driver = OpeningDriverImpl::createInstance(
        cpp::copy( key ),
        std::make_shared< factory_t >(),
        true /* isOpeningCaptured */
        );

    const auto connection = om::qi< ClientConnection >( driver );
    const auto source = om::qi< ConnectionOpeningSource >( driver );
    const auto driverTask = om::qi< Task >( driver );

    const auto pool = OneDriverPoolImpl::createInstance( connection );

    const auto request = HttpClientRequestTaskImpl::createInstance(
        makeRequest( peer.port() ),
        cpp::copy( key ),
        om::qi< ConnectionPool >( pool )
        );

    const auto requestTask = om::qi< Task >( request );

    bool isStopped = false;

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            eq -> push_back( requestTask );
            eq -> push_back( driverTask );

            eq -> wait( requestTask );

            driverTask -> requestCancel();

            isStopped = driver -> waitForStop();

            eq -> wait( driverTask );
        }
        );

    chkOrFail( ! requestTask -> isFailed(), "the request failed" );
    UTF_REQUIRE_EQUAL( request -> response().status(), 200U );

    const auto& carried = request -> connectionOpening();

    chkOrFail( nullptr != carried, "the request task carries no record" );

    /*
     * The very record the connection published, and not a copy of some other
     */

    UTF_REQUIRE( carried == source -> opening() );
    UTF_REQUIRE( Http2Opening::Captured == carried -> http2State.value() );

    UTF_REQUIRE( isStopped );
}

/**
 * @brief The session's connection factory asks for the capture on a key which names a registered TLS
 * profile, and on no other key
 */

UTF_AUTO_TEST_CASE( ConnectionOpening_TheSessionFactoryAsksOnAShapedKeyOnlyTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace bl::httpclient;
    using namespace utest::connectionopening;

    typedef ClientSessionT< tls_stream_t >                                     session_t;

    WirePeer peer( std::vector< std::string >( 1U, "h2" ) );

    /*
     * One registered TLS entry, with the process global context - an entry's context is whatever the
     * profile's builder made, and the factory installs it as it finds it
     */

    const auto registry = std::make_shared< SessionProfileRegistry >();

    SessionProfileRegistry::TlsEntry entry;

    entry.alpnOffer.push_back( "h2" );

    const auto names = registry -> add(
        "opening",
        impersonation::TlsClientProfile(),
        std::move( entry ),
        http2::Http2Profile()
        );

    const auto factory = session_t::makeConnectionFactory(
        std::make_shared< factory_t >(),
        Http2ConnectionConfig(),
        ClientConnectionConfig(),
        ProxyConfig::none(),
        registry
        );

    const auto runOn = [ & ]( SAA_in const ConnectionKey& key ) -> std::shared_ptr< const ConnectionOpening >
    {
        const auto attempt = factory( key, ConnectionPoolPolicy() );

        const auto task = om::qi< Task >( attempt.task );
        const auto connection = om::qi< ClientConnection >( attempt.task );
        const auto source = om::qi< ConnectionOpeningSource >( attempt.task );
        const auto sink = RecordingSinkImpl::createInstance();

        std::shared_ptr< const ConnectionOpening > opening;

        bool isClosed = false;

        scheduleAndExecuteInParallel(
            [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
            {
                eq -> setOptions( ExecutionQueue::OptionKeepAll );

                ( void ) connection -> submit(
                    makeRequest( peer.port() ),
                    om::qi< ClientStreamEventSink >( sink )
                    );

                eq -> push_back( task );

                isClosed = sink -> waitForClosed();

                if( isClosed )
                {
                    opening = source -> opening();
                }

                task -> requestCancel();

                eq -> wait( task );
            }
            );

        chkOrFail( isClosed, "the request on the factory's connection was not answered" );

        return opening;
    };

    auto shaped = makeTlsKey( peer.port() );

    shaped.tlsProfileId = names.first;
    shaped.http2ProfileId = names.second;

    const auto shapedOpening = runOn( shaped );

    chkOrFail(
        nullptr != shapedOpening && ! shapedOpening -> clientHello.empty(),
        "the factory did not ask a shaped key's connection to capture; " + describeState( shapedOpening )
        );

    const auto plainOpening = runOn( makeTlsKey( peer.port() ) );

    chkOrFail(
        nullptr == plainOpening,
        "the factory asked a key with no profile to capture; " + describeState( plainOpening )
        );
}

#endif /* __UTEST_TESTCONNECTIONOPENING_H_ */
