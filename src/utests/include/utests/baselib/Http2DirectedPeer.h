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

#ifndef __UTEST_HTTP2DIRECTEDPEER_H_
#define __UTEST_HTTP2DIRECTEDPEER_H_

#include <baselib/http2/HpackDecoder.h>
#include <baselib/http2/Globals.h>

#include <baselib/tasks/TcpStrandedStreams.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/NetUtils.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/Utils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/RawFrameScriptPeer.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * THE DIRECTED PEER is a raw HTTP/2 peer over cleartext which does what its case tells it, when its
 * case tells it. It fills the gap between the two peers which exist. Http2TestServer.h is a
 * conforming peer whose engine decides what goes out, so it cannot be silent, late or wrong; and
 * RawFrameScriptPeer.h plays a list of steps fixed in advance, so it cannot follow a client whose
 * next frame depends on what the case did. Here the case waits for what the peer has read, and then
 * says what the peer does next: answer one stream, change its limit, say GOAWAY, write any octets,
 * close or reset.
 *
 * It records every frame the client sent, and each request by its stream, method and path. By itself
 * it acknowledges SETTINGS, answers PING until it is told not to, and gives the flow control credit
 * back for each DATA frame.
 *
 * IT COUNTS WHAT A SERVER COUNTS: a stream is open from its HEADERS until both sides have ended it or
 * the client has reset it (RFC 9113 5.1.2), so one which was answered while its request was still under
 * way counts until the request is over. A HEADERS frame which opens one more than the limit allows is
 * recorded in 'openedOverTheLimit'. A limit counts from the client's acknowledgement of the SETTINGS
 * frame which carried it, as RFC 9113 6.5.3 has it. What ends the peer's side is answer( ), not octets
 * which a case writes with send( ).
 *
 * EVERYTHING ON THE SOCKET HAPPENS ON THE PEER'S OWN THREAD. What a case asks for is posted there, so
 * no two threads touch the socket, and what a case asks for happens in the order it asked. It waits for
 * the connection, since a case can be quicker than the accept: the client's end is up before it, and a
 * request which is cancelled in time ends without a word from the peer. Nothing is asserted on that
 * thread, since the Boost.Test macros are not safe there: the case asserts on what waitFor( ) and
 * seen( ) return.
 */

namespace utest
{
    namespace h2driver
    {
        /**
         * @brief One frame the peer read, its payload as it arrived
         */

        struct PeerFrame
        {
            bl::cpp::ScalarTypeIniter< std::uint8_t >                           type;
            bl::cpp::ScalarTypeIniter< std::uint8_t >                           flags;
            bl::cpp::ScalarTypeIniter< std::uint32_t >                          streamId;

            std::string                                                         payload;

            bool has( SAA_in const std::uint32_t flag ) const NOEXCEPT
            {
                return 0U != ( flags.value() & flag );
            }
        };

        struct PeerRequest
        {
            bl::cpp::ScalarTypeIniter< std::uint32_t >                          streamId;

            std::string                                                         method;
            std::string                                                         path;

            /*
             * All of its fields, the pseudo-headers too, in the order in which they came
             */

            bl::http2::HpackFieldList                                           fields;
        };

        /**
         * @brief Everything the peer saw of its one connection
         */

        struct PeerSeen
        {
            std::vector< PeerFrame >                                            frames;
            std::vector< PeerRequest >                                          requests;

            bl::cpp::ScalarTypeIniter< std::size_t >                            settingsAcknowledged;
            bl::cpp::ScalarTypeIniter< std::size_t >                            pingsAcknowledged;
            bl::cpp::ScalarTypeIniter< std::size_t >                            openStreams;
            bl::cpp::ScalarTypeIniter< std::size_t >                            openedOverTheLimit;

            /*
             * Once the client has ended the connection, or the peer has
             */

            bl::cpp::ScalarTypeIniter< bool >                                   isEnded;

            std::size_t count(
                SAA_in          const std::uint8_t                              type,
                SAA_in_opt      const std::uint32_t                             streamId = ANY_STREAM
                ) const NOEXCEPT
            {
                std::size_t result = 0U;

                for( const auto& frame : frames )
                {
                    if( type == frame.type.value() && ( ANY_STREAM == streamId || streamId == frame.streamId.value() ) )
                    {
                        ++result;
                    }
                }

                return result;
            }

            /**
             * @brief The stream a request with this path came on, or 0
             */

            std::uint32_t streamOf( SAA_in const std::string& path ) const NOEXCEPT
            {
                for( const auto& request : requests )
                {
                    if( path == request.path )
                    {
                        return request.streamId;
                    }
                }

                return 0U;
            }

            /**
             * @brief The body octets which arrived on a stream
             */

            auto bodyOf( SAA_in const std::uint32_t streamId ) const -> std::string
            {
                std::string body;

                for( const auto& frame : frames )
                {
                    if(
                        bl::http2::Globals::FRAME_TYPE_DATA == frame.type.value() &&
                        streamId == frame.streamId.value()
                        )
                    {
                        body += frame.payload;
                    }
                }

                return body;
            }

            auto paths() const -> std::vector< std::string >
            {
                std::vector< std::string > result;

                for( const auto& request : requests )
                {
                    result.push_back( request.path );
                }

                return result;
            }

            enum : std::uint32_t
            {
                ANY_STREAM                      = 0xFFFFFFFFU,
            };
        };

        class DirectedPeer
        {
            BL_NO_COPY_OR_MOVE( DirectedPeer )

        public:

            typedef bl::cpp::function< bool ( SAA_in const PeerSeen& seen ) >   predicate_t;

            enum : std::uint32_t
            {
                NO_LIMIT                        = 0xFFFFFFFFU,
            };

            enum : std::size_t
            {
                /*
                 * Generous, because every wait here is satisfied in milliseconds when the code under
                 * test is behaving
                 */

                PEER_WAIT_IN_MILLISECONDS       = 15U * 1000U,
            };

            struct Options
            {
                /*
                 * Reads nothing until release( ); answers each request read to its end with an empty
                 * 200
                 */

                bl::cpp::ScalarTypeIniter< bool >                               isStalled;
                bl::cpp::ScalarTypeIniter< bool >                               isAnswering;

                /*
                 * 0 leaves the socket as it is
                 */

                bl::cpp::ScalarTypeIniter< std::size_t >                        receiveBufferSize;

                /*
                 * 0 takes a free port. That of a peer which has its connection already is free again
                 */

                bl::cpp::ScalarTypeIniter< bl::os::port_t >                     port;

                /*
                 * The first SETTINGS frame: the limit, or none, and any other settings as octets
                 * ( settingOctets( ) )
                 */

                std::uint32_t                                                   maxConcurrentStreams;
                std::string                                                     settings;

                Options()
                    :
                    maxConcurrentStreams( NO_LIMIT )
                {
                }
            };

            explicit DirectedPeer( SAA_in_opt const Options& options = Options() )
                :
                m_options( options ),
                m_work(
                    bl::cpp::SafeUniquePtr< bl::asio::io_service::work >::attach(
                        new bl::asio::io_service::work( m_ioService )
                        )
                    ),
                m_acceptor(
                    m_ioService,
                    bl::asio::ip::tcp::endpoint( bl::asio::ip::address_v4::loopback(), options.port )
                    ),
                m_socket( m_ioService ),
                m_port( m_acceptor.local_endpoint().port() ),
                m_isConnected( false ),
                m_isReading( false ),
                m_isAnsweringPings( true ),
                m_limit( NO_LIMIT )
            {
                /*
                 * On the acceptor, since an accepted socket inherits it and the receive window is
                 * advertised during the handshake ( HalfClosingPeer says the same )
                 */

                shrinkReceiveBuffer( m_acceptor );

                m_acceptor.async_accept( m_socket, bl::cpp::bind( &DirectedPeer::onAccepted, this, _1 ) );

                m_thread.reset( new bl::os::thread( bl::cpp::bind( &DirectedPeer::run, this ) ) );
            }

            ~DirectedPeer() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                m_ioService.post( bl::cpp::bind( &DirectedPeer::closeAll, this ) );

                bl::os::safeThreadJoin( *m_thread );

                BL_NOEXCEPT_END()
            }

            bl::os::port_t port() const NOEXCEPT
            {
                return m_port;
            }

            auto failure() const -> std::string
            {
                BL_MUTEX_GUARD( m_lock );

                return m_failure;
            }

            auto seen() const -> PeerSeen
            {
                BL_MUTEX_GUARD( m_lock );

                return m_seen;
            }

            /**
             * @brief Blocks until what the peer has seen satisfies the predicate, or the bound expires
             */

            bool waitFor(
                SAA_in          const predicate_t&                              predicate,
                SAA_in_opt      const std::size_t                               timeoutInMilliseconds =
                                    PEER_WAIT_IN_MILLISECONDS
                ) const
            {
                bl::os::mutex_unique_lock guard( m_lock );

                return m_cv.wait_for(
                    guard,
                    bl::os::chrono::milliseconds( timeoutInMilliseconds ),
                    [ this, &predicate ]() -> bool
                    {
                        return predicate( m_seen );
                    }
                    );
            }

            bool waitForRequests( SAA_in const std::size_t count ) const
            {
                return waitFor(
                    [ count ]( SAA_in const PeerSeen& seen ) -> bool
                    {
                        return seen.requests.size() >= count;
                    }
                    );
            }

            /**
             * @brief Blocks until the client has acknowledged 'count' SETTINGS frames of this peer's;
             * the first one is the frame its connection begins with
             */

            bool waitForSettingsAcknowledged( SAA_in const std::size_t count ) const
            {
                return waitFor(
                    [ count ]( SAA_in const PeerSeen& seen ) -> bool
                    {
                        return seen.settingsAcknowledged.value() >= count;
                    }
                    );
            }

            /**
             * @brief Sends a PING and waits for its acknowledgement
             *
             * What the client had decided to send by the time it read the PING has arrived when this
             * returns, and so has the effect of everything this peer sent before it. It is what a case
             * waits for before it asserts that something was NOT sent
             */

            bool roundTrip()
            {
                const auto expected = seen().pingsAcknowledged.value() + 1U;

                send( h2peer::frameOctets( bl::http2::Globals::FRAME_TYPE_PING, 0U, 0U, std::string( 8U, 'r' ) ) );

                return waitFor(
                    [ expected ]( SAA_in const PeerSeen& seen ) -> bool
                    {
                        return seen.pingsAcknowledged.value() >= expected;
                    }
                    );
            }

            /*
             * What a case tells the peer to do. Each is posted, and they happen in the order given
             */

            void release()
            {
                whenConnected( bl::cpp::bind( &DirectedPeer::startReading, this ) );
            }

            void send( SAA_in const std::string& octets )
            {
                whenConnected( bl::cpp::bind( &DirectedPeer::write, this, octets ) );
            }

            /**
             * @brief Ends a stream with an empty 200, its only frame
             */

            void answer( SAA_in const std::uint32_t streamId )
            {
                whenConnected( bl::cpp::bind( &DirectedPeer::writeAnswer, this, streamId ) );
            }

            void changeLimit( SAA_in const std::uint32_t maxConcurrentStreams )
            {
                whenConnected(
                    bl::cpp::bind( &DirectedPeer::writeSettings, this, maxConcurrentStreams, std::string() )
                    );
            }

            void answerPings( SAA_in const bool isAnsweringPings )
            {
                whenConnected(
                    [ this, isAnsweringPings ]() -> void
                    {
                        m_isAnsweringPings = isAnsweringPings;
                    }
                    );
            }

            /**
             * @brief Closes in order: FIN, behind everything sent so far
             */

            void endInOrder()
            {
                whenConnected( bl::cpp::bind( &DirectedPeer::shutdownSend, this ) );
            }

            /**
             * @brief Resets the connection: RST, and no FIN before it
             */

            void reset()
            {
                whenConnected(
                    [ this ]() -> void
                    {
                        m_socket.set_option( bl::asio::socket_base::linger( true, 0 ) );
                        m_socket.close();
                    }
                    );
            }

            /*
             * Frames a case sends
             */

            static auto settingOctets(
                SAA_in          const std::uint16_t                             id,
                SAA_in          const std::uint32_t                             value
                )
                -> std::string
            {
                return
                    h2peer::rawOctets( { ( id >> 8 ) & 0xFF, id & 0xFF } ) +
                    h2peer::uint32Octets( value );
            }

            /**
             * @brief ":status 200" is entry 8 of HPACK's static table (RFC 7541 appendix A), so the
             * whole header block is the one octet of an indexed field
             */

            static auto okHeaders(
                SAA_in          const std::uint32_t                             streamId,
                SAA_in          const bool                                      isLast
                )
                -> std::string
            {
                return h2peer::frameOctets(
                    bl::http2::Globals::FRAME_TYPE_HEADERS,
                    static_cast< std::uint8_t >(
                        bl::http2::Globals::FRAME_FLAG_END_HEADERS |
                        ( isLast ? bl::http2::Globals::FRAME_FLAG_END_STREAM : bl::http2::Globals::FRAME_FLAG_NONE )
                        ),
                    streamId,
                    h2peer::rawOctets( { 0x88 } )
                    );
            }

            static auto dataFrame(
                SAA_in          const std::uint32_t                             streamId,
                SAA_in          const std::string&                              payload,
                SAA_in          const bool                                      isLast
                )
                -> std::string
            {
                return h2peer::frameOctets(
                    bl::http2::Globals::FRAME_TYPE_DATA,
                    static_cast< std::uint8_t >(
                        isLast ? bl::http2::Globals::FRAME_FLAG_END_STREAM : bl::http2::Globals::FRAME_FLAG_NONE
                        ),
                    streamId,
                    payload
                    );
            }

            static auto goAway(
                SAA_in          const std::uint32_t                             lastStreamId,
                SAA_in          const std::uint32_t                             errorCode,
                SAA_in_opt      const std::string&                              debugData = std::string()
                )
                -> std::string
            {
                return h2peer::frameOctets(
                    bl::http2::Globals::FRAME_TYPE_GOAWAY,
                    0U,
                    0U,
                    h2peer::uint32Octets( lastStreamId ) + h2peer::uint32Octets( errorCode ) + debugData
                    );
            }

        private:

            enum : std::size_t
            {
                FRAME_HEADER_SIZE               = 9U,
            };

            /**
             * @brief Does on the peer's thread what a case asks for, at once or as soon as the client's
             * connection has been accepted
             */

            void whenConnected( SAA_in const bl::cpp::void_callback_t& what )
            {
                m_ioService.post( bl::cpp::bind( &DirectedPeer::perform, this, what ) );
            }

            void perform( SAA_in const bl::cpp::void_callback_t& what )
            {
                if( m_isConnected )
                {
                    what();
                }
                else
                {
                    m_asked.push_back( what );
                }
            }

            void run()
            {
                try
                {
                    m_ioService.run();
                }
                catch( std::exception& e )
                {
                    /*
                     * The thread ends here, so nobody else could see it: it is kept whole, and every case
                     * looks at failure( )
                     */

                    fail( "the directed peer failed: " + bl::eh::diagnostic_information( e ) );

                    /*
                     * Nothing which is asked for from here on is done any more, so the connection ends
                     * here, or the driver's task would never end and the case would hang
                     */

                    closeAll();
                }
            }

            void fail( SAA_in const std::string& what )
            {
                BL_MUTEX_GUARD( m_lock );

                if( m_failure.empty() )
                {
                    m_failure = what;
                }
            }

            /**
             * @brief The end of everything, after which nothing depends on the sockets any more
             */

            void closeAll()
            {
                bl::eh::error_code ec;

                m_acceptor.close( ec );
                m_socket.close( ec );

                m_work.reset();
            }

            template
            <
                typename SOCKET
            >
            void shrinkReceiveBuffer( SAA_inout SOCKET& socket )
            {
                if( 0U == m_options.receiveBufferSize )
                {
                    return;
                }

                socket.set_option(
                    bl::asio::socket_base::receive_buffer_size(
                        static_cast< int >( m_options.receiveBufferSize.value() )
                        )
                    );
            }

            void onAccepted( SAA_in const bl::eh::error_code& ec )
            {
                if( bl::asio::error::operation_aborted == ec )
                {
                    /*
                     * The peer goes, and nobody has connected
                     */

                    return;
                }

                BL_CHK_EC( ec, BL_MSG() << "The directed peer could not accept a connection" );

                /*
                 * It has the one connection which it takes, so another peer may have the port
                 */

                m_acceptor.close();

                shrinkReceiveBuffer( m_socket );

                writeSettings( m_options.maxConcurrentStreams, m_options.settings );

                if( ! m_options.isStalled )
                {
                    startReading();
                }

                m_isConnected = true;

                for( const auto& what : m_asked )
                {
                    what();
                }

                m_asked.clear();
            }

            void startReading()
            {
                if( m_isReading || ! m_socket.is_open() )
                {
                    return;
                }

                m_isReading = true;

                read( bl::http2::Globals::g_connectionPreface.size(), &DirectedPeer::onPreface );
            }

            void read(
                SAA_in          const std::size_t                               count,
                SAA_in          void ( DirectedPeer::*handler )()
                )
            {
                m_buffer.assign( count, '\0' );

                if( 0U == count )
                {
                    ( this ->* handler )();

                    return;
                }

                bl::asio::async_read(
                    m_socket,
                    bl::asio::buffer( &m_buffer[ 0 ], count ),
                    [ this, handler ](
                        SAA_in      const bl::eh::error_code&                   ec,
                        SAA_in      const std::size_t                           /* transferred */
                        ) -> void
                    {
                        if( ec && ( ! m_socket.is_open() || bl::net::isPeerClosedErrorCode( ec ) ) )
                        {
                            /*
                             * This peer has closed the connection, whatever the read says of it then, or
                             * the client has closed or reset it
                             */

                            BL_MUTEX_GUARD( m_lock );

                            m_seen.isEnded = true;

                            m_cv.notify_all();

                            return;
                        }

                        BL_CHK_EC( ec, BL_MSG() << "The directed peer could not read" );

                        ( this ->* handler )();
                    }
                    );
            }

            void onPreface()
            {
                if( m_buffer != bl::http2::Globals::g_connectionPreface )
                {
                    fail( "the client sent something other than the HTTP/2 preface" );

                    return;
                }

                read( FRAME_HEADER_SIZE, &DirectedPeer::onFrameHeader );
            }

            void onFrameHeader()
            {
                const auto octet = [ this ]( SAA_in const std::size_t i ) -> std::uint32_t
                {
                    return static_cast< std::uint32_t >( static_cast< unsigned char >( m_buffer[ i ] ) );
                };

                m_frame = PeerFrame();

                m_frame.type = static_cast< std::uint8_t >( octet( 3U ) );
                m_frame.flags = static_cast< std::uint8_t >( octet( 4U ) );
                m_frame.streamId =
                    ( ( octet( 5U ) << 24 ) | ( octet( 6U ) << 16 ) | ( octet( 7U ) << 8 ) | octet( 8U ) ) &
                    0x7FFFFFFFU;

                read( ( octet( 0U ) << 16 ) | ( octet( 1U ) << 8 ) | octet( 2U ), &DirectedPeer::onFramePayload );
            }

            void onFramePayload()
            {
                using bl::http2::Globals;

                m_frame.payload = m_buffer;

                const auto type = m_frame.type.value();
                const auto streamId = m_frame.streamId.value();
                const bool isAck = m_frame.has( Globals::FRAME_FLAG_ACK );

                const bool isRequestOver =
                    ( Globals::FRAME_TYPE_HEADERS == type || Globals::FRAME_TYPE_DATA == type ) &&
                    m_frame.has( Globals::FRAME_FLAG_END_STREAM );

                PeerRequest request;

                if( Globals::FRAME_TYPE_HEADERS == type )
                {
                    request = readRequest();
                }

                {
                    BL_MUTEX_GUARD( m_lock );

                    if( Globals::FRAME_TYPE_SETTINGS == type && isAck )
                    {
                        if( ! m_limitsUnderway.empty() )
                        {
                            m_limit = m_limitsUnderway.front();

                            m_limitsUnderway.pop_front();
                        }

                        ++m_seen.settingsAcknowledged.lvalue();
                    }
                    else if( Globals::FRAME_TYPE_PING == type && isAck )
                    {
                        ++m_seen.pingsAcknowledged.lvalue();
                    }
                    else if( Globals::FRAME_TYPE_HEADERS == type )
                    {
                        if( m_openStreams.size() >= m_limit )
                        {
                            ++m_seen.openedOverTheLimit.lvalue();
                        }

                        m_openStreams[ streamId ] = 0U;

                        m_seen.requests.push_back( request );
                    }
                    else if( Globals::FRAME_TYPE_RST_STREAM == type )
                    {
                        m_openStreams.erase( streamId );
                    }

                    if( isRequestOver )
                    {
                        endOneSide( streamId );
                    }

                    m_seen.openStreams = m_openStreams.size();
                    m_seen.frames.push_back( m_frame );

                    m_cv.notify_all();
                }

                if( Globals::FRAME_TYPE_SETTINGS == type && ! isAck )
                {
                    write( h2peer::frameOctets( Globals::FRAME_TYPE_SETTINGS, Globals::FRAME_FLAG_ACK, 0U ) );
                }
                else if( Globals::FRAME_TYPE_PING == type && ! isAck && m_isAnsweringPings )
                {
                    write(
                        h2peer::frameOctets( Globals::FRAME_TYPE_PING, Globals::FRAME_FLAG_ACK, 0U, m_frame.payload )
                        );
                }
                else if( Globals::FRAME_TYPE_DATA == type && ! m_frame.payload.empty() )
                {
                    const auto credit = h2peer::uint32Octets( static_cast< std::uint32_t >( m_frame.payload.size() ) );

                    write(
                        h2peer::frameOctets( Globals::FRAME_TYPE_WINDOW_UPDATE, 0U, 0U, credit ) +
                        (
                            m_frame.has( Globals::FRAME_FLAG_END_STREAM ) ?
                                std::string() :
                                h2peer::frameOctets( Globals::FRAME_TYPE_WINDOW_UPDATE, 0U, streamId, credit )
                        )
                        );
                }

                if( isRequestOver && m_options.isAnswering )
                {
                    writeAnswer( streamId );
                }

                read( FRAME_HEADER_SIZE, &DirectedPeer::onFrameHeader );
            }

            /**
             * @brief The request a HEADERS frame opens - one block a frame and no padding, which is what
             * this client sends, read by the one decoder a connection's blocks share (RFC 7541 2.2)
             */

            auto readRequest() -> PeerRequest
            {
                using namespace bl;

                BL_CHK_T(
                    false,
                    m_frame.has( http2::Globals::FRAME_FLAG_END_HEADERS ) &&
                        ! m_frame.has( http2::Globals::FRAME_FLAG_PADDED ),
                    UnexpectedException(),
                    BL_MSG()
                        << "The directed peer reads a header block of one frame, without padding"
                    );

                const std::size_t offset = m_frame.has( http2::Globals::FRAME_FLAG_PRIORITY ) ? 5U : 0U;

                http2::HpackFieldList fields;

                ( void ) m_decoder.decode(
                    m_frame.payload.data() + offset,
                    m_frame.payload.size() - offset,
                    std::numeric_limits< std::size_t >::max(),
                    fields
                    );

                PeerRequest request;

                request.streamId = m_frame.streamId.value();

                for( const auto& field : fields )
                {
                    if( ":method" == field.name() )
                    {
                        request.method = field.value();
                    }
                    else if( ":path" == field.name() )
                    {
                        request.path = field.value();
                    }
                }

                request.fields = std::move( fields );

                return request;
            }

            void write( SAA_in const std::string& octets )
            {
                bl::eh::error_code ec;

                ( void ) bl::asio::write( m_socket, bl::asio::buffer( octets ), ec );

                if( bl::net::isPeerClosedOnWriteErrorCode( ec ) )
                {
                    /*
                     * The client has ended the connection, or this peer its half of it, and the frames
                     * which cross that ending are answered to nobody
                     */

                    return;
                }

                BL_CHK_EC( ec, BL_MSG() << "The directed peer could not write" );
            }

            void shutdownSend()
            {
                if( ! m_socket.is_open() )
                {
                    /*
                     * The case has reset the connection
                     */

                    return;
                }

                bl::eh::error_code ec;

                m_socket.shutdown( bl::asio::ip::tcp::socket::shutdown_send, ec );

                if(
                    ec &&
                    bl::tasks::TcpSocketCommonBase::isExpectedSocketException( true /* isCancelExpected */, &ec )
                    )
                {
                    /*
                     * The client has ended the connection already
                     */

                    return;
                }

                BL_CHK_EC( ec, BL_MSG() << "The directed peer could not end the connection" );
            }

            /**
             * @brief A side has said END_STREAM, each at most once: with the second one the stream is over.
             * Called under m_lock
             */

            void endOneSide( SAA_in const std::uint32_t streamId )
            {
                const auto it = m_openStreams.find( streamId );

                if( it != m_openStreams.end() && 2U == ++it -> second )
                {
                    m_openStreams.erase( it );
                }
            }

            void writeAnswer( SAA_in const std::uint32_t streamId )
            {
                {
                    BL_MUTEX_GUARD( m_lock );

                    endOneSide( streamId );

                    m_seen.openStreams = m_openStreams.size();
                }

                write( okHeaders( streamId, true /* isLast */ ) );
            }

            void writeSettings(
                SAA_in          const std::uint32_t                             maxConcurrentStreams,
                SAA_in          const std::string&                              others
                )
            {
                using bl::http2::Globals;

                {
                    BL_MUTEX_GUARD( m_lock );

                    m_limitsUnderway.push_back( maxConcurrentStreams );
                }

                write(
                    h2peer::frameOctets(
                        Globals::FRAME_TYPE_SETTINGS,
                        0U,
                        0U,
                        others +
                        (
                            NO_LIMIT == maxConcurrentStreams ?
                                std::string() :
                                settingOctets(
                                    static_cast< std::uint16_t >( Globals::SETTINGS_MAX_CONCURRENT_STREAMS ),
                                    maxConcurrentStreams
                                    )
                        )
                        )
                    );
            }

            const Options                                                       m_options;

            bl::asio::io_service                                                m_ioService;
            bl::cpp::SafeUniquePtr< bl::asio::io_service::work >                m_work;
            bl::asio::ip::tcp::acceptor                                         m_acceptor;
            bl::asio::ip::tcp::socket                                           m_socket;
            const bl::os::port_t                                                m_port;

            /*
             * The peer's thread alone
             */

            std::string                                                         m_buffer;
            PeerFrame                                                           m_frame;
            bl::http2::HpackDecoder                                             m_decoder;
            std::vector< bl::cpp::void_callback_t >                             m_asked;
            bool                                                                m_isConnected;
            bool                                                                m_isReading;
            bool                                                                m_isAnsweringPings;

            mutable bl::os::mutex                                               m_lock;
            mutable bl::os::condition_variable                                  m_cv;

            /*
             * The open streams, each with the number of its sides which have ended
             */

            std::map< std::uint32_t, unsigned >                                 m_openStreams;

            PeerSeen                                                            m_seen;
            std::string                                                         m_failure;
            std::deque< std::uint32_t >                                         m_limitsUnderway;
            std::uint32_t                                                       m_limit;

            bl::cpp::SafeUniquePtr< bl::os::thread >                            m_thread;
        };

        /*************************************************************************************
         * What the cases which direct a peer share
         */

        typedef bl::tasks::TcpSocketAsyncStrandedBase                           plain_policy_t;

        typedef bl::om::ObjectImpl< DriverProbeT< plain_policy_t > >                  PlainDriver;

        template
        <
            typename DRIVER
        >
        inline auto makeDriver(
            SAA_in          const bl::os::port_t                                port,
            SAA_in_opt      const Http2ConnectionConfig&                        h2config = Http2ConnectionConfig()
            )
            -> bl::om::ObjPtr< DRIVER >
        {
            return DRIVER::createInstance(
                makeKey( "http", "127.0.0.1", port ),
                makeFallbackFactory< plain_policy_t >( std::make_shared< FallbackRecord >() ),
                bl::cpp::copy( h2config ),
                cleartextHttp2Config()
                );
        }

        inline auto requestTo(
            SAA_in          const std::string&                                  path,
            SAA_in_opt      const std::string&                                  method = "GET",
            SAA_in_opt      const std::string&                                  body = std::string()
            )
            -> ClientRequest
        {
            auto request = makeRequest( "http://127.0.0.1" + path, method );

            if( ! body.empty() )
            {
                request.body( bl::om::ObjPtrCopyable< bl::data::DataBlock >( blockOf( body ) ) );
            }

            return request;
        }

        inline auto submitTo(
            SAA_in          const bl::om::ObjPtr< ClientConnection >&           connection,
            SAA_in          const ClientRequest&                                request,
            SAA_in          const bl::om::ObjPtr< RecordingSink >&              sink
            )
            -> stream_handle_t
        {
            const auto handle = connection -> submit( request, bl::om::qi< ClientStreamEventSink >( sink ) );

            UTF_REQUIRE( ClientConnection::INVALID_STREAM_HANDLE != handle );

            return handle;
        }

        /**
         * @brief Ends the peer's side of the connection however the case leaves, so that the driver's
         * task ends as well and a case which fails does so without a hang
         */

        class EndsThePeer
        {
            BL_NO_COPY_OR_MOVE( EndsThePeer )

        public:

            explicit EndsThePeer( SAA_inout DirectedPeer& peer )
                :
                m_peer( peer )
            {
            }

            ~EndsThePeer() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                m_peer.release();
                m_peer.endInOrder();

                BL_NOEXCEPT_END()
            }

        private:

            DirectedPeer&                                                       m_peer;
        };

        /**
         * @brief Waits, BOUNDED, for the driver to offer exactly this many slots
         *
         * There is no event for the number, which a pool reads whenever it likes, so it is polled
         * against a steady clock
         */

        inline bool waitForFreeSlots(
            SAA_in          const bl::om::ObjPtr< ClientConnection >&           connection,
            SAA_in          const std::size_t                                   expected,
            SAA_in_opt      const std::size_t                                   timeoutInMilliseconds =
                                DEFAULT_WAIT_IN_MILLISECONDS
            )
        {
            const auto deadline =
                bl::os::chrono::steady_clock::now() + bl::os::chrono::milliseconds( timeoutInMilliseconds );

            for( ;; )
            {
                if( expected == connection -> freeStreamSlots() )
                {
                    return true;
                }

                if( bl::os::chrono::steady_clock::now() >= deadline )
                {
                    return false;
                }

                bl::os::sleep( bl::time::milliseconds( 2 ) );
            }
        }

    } // h2driver

} // utest

#endif /* __UTEST_HTTP2DIRECTEDPEER_H_ */
