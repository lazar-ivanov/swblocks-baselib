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

#ifndef __UTEST_HTTP2BLOCKEDWRITETESTUTILS_H_
#define __UTEST_HTTP2BLOCKEDWRITETESTUTILS_H_

#include <baselib/tasks/Task.h>

#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <vector>

#include <utests/baselib/Http2DirectedPeer.h>
#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * How a case holds a write of the HTTP/2 driver open: a peer which does not read, a driver whose
 * send buffer is shrunk, and what waits for either
 *
 * They were written for the teardown cases of utf_baselib_h2client6, whose
 * TestHttp2DriverWriteBarrier.h says why each lever is there, and live here because
 * utf_baselib_h2client16 needs them too and a test header may never be included across module
 * directories (src/utests/AGENTS.md)
 */

namespace utest
{
    namespace h2driver
    {
        enum : std::size_t
        {
            /**
             * @brief The request body, far above the initial flow-control window
             *
             * A peer that sends no SETTINGS leaves the window at its RFC 9113 default of 65535,
             * so no more DATA than that can be sent however large the body is - and produce( )
             * sends it one frame per write, not in one write ( BIG_WRITE_THRESHOLD ). The body is
             * bigger than the window on purpose: what it has to guarantee is that the window is
             * FULL, not that the body fits
             */

            BLOCKED_BODY_SIZE                   = 1U * 1024U * 1024U,

            /**
             * @brief What the peer asks for as its receive buffer, and the driver as its send one
             *
             * The stack rounds both up to its own minimum, which is the point - the request is
             * for "as small as you will give me" and no assertion depends on the number
             */

            TINY_SOCKET_BUFFER_SIZE             = 2048U,

            /**
             * @brief The write size that tells the probe a DATA frame is the one going out
             *
             * produce( ) places ONE DATA frame per write - SETTINGS_MAX_FRAME_SIZE is 16384 and
             * bodyBytesWanted( ) never offers more than one frame's worth - so the writes are
             * about 16.4KB each and not one window-sized buffer. Measured: 16467, 16393, 16393.
             * This sits above the control frames and below one DATA frame, so the first write
             * that carries a body reaches it - and with the pipe below shrunk at BOTH ends, that
             * write cannot complete
             */

            BIG_WRITE_THRESHOLD                 = 8U * 1024U,

            /**
             * @brief How long the driver is given to end the exchange WITHOUT outside help
             *
             * The whole exchange takes a few milliseconds when the driver frees its own write.
             * It is deliberately shorter than the session's own 10s SETTINGS acknowledgement
             * deadline, so that a task which ends within it ended because the teardown freed the
             * write and not because some other timer fired
             */

            UNAIDED_END_IN_MILLISECONDS         = 5000U,
        };

        /**
         * @brief Waits, BOUNDED, for a task to reach its terminal path on its own
         *
         * ExecutionQueue::wait( ) is the rendezvous everywhere a case knows the task will end, and
         * it is unbounded. What this is for is the opposite question - whether the task ends at
         * all when nothing outside it helps - and the ABSENCE of an event cannot be waited for,
         * only bounded. It is not a substitute for a rendezvous before an assertion about what was
         * delivered, and it is not used as one here
         */

        inline bool waitForTaskEnd(
            SAA_in          const bl::om::ObjPtr< bl::tasks::Task >&            task,
            SAA_in          const std::size_t                                  timeoutInMilliseconds
            )
        {
            enum : std::size_t
            {
                POLL_INTERVAL_IN_MILLISECONDS = 20U,
            };

            /*
             * ELAPSED TIME, AGAINST A STEADY CLOCK, AND AN ANSWER COUNTS ONLY IF IT WAS SEEN INSIDE
             * THE WINDOW - the same rule, and the same reason, as the HTTP/1.1 twin of this helper,
             * utests/baselib/Http1DriverTestUtils.h's waitForTaskEnd( ). Counting the
             * interval the loop asked to sleep let the window grow under load, which a caller asking
             * whether a task SURVIVED a bound pays for with a false red; the state is read before
             * the clock, so a completion counts only when the clock read after it still says inside
             *
             * It is a loop, since ExecutionQueue::wait( ) has no bound
             */

            const auto deadline =
                bl::os::chrono::steady_clock::now() +
                bl::os::chrono::milliseconds( timeoutInMilliseconds );

            for( ;; )
            {
                const bool isCompleted = bl::tasks::Task::Completed == task -> getState();

                if( bl::os::chrono::steady_clock::now() >= deadline )
                {
                    return false;
                }

                if( isCompleted )
                {
                    return true;
                }

                bl::os::sleep(
                    bl::time::milliseconds(
                        static_cast< long >( POLL_INTERVAL_IN_MILLISECONDS )
                        )
                    );
            }
        }

        /**
         * @brief The sizes of the writes the driver handed over, so a failure says what it saw
         */

        inline auto describeWrites( SAA_in const std::vector< std::string >& writes ) -> std::string
        {
            std::string result;

            for( std::size_t i = 0U; i < writes.size(); ++i )
            {
                if( ! result.empty() )
                {
                    result += ", ";
                }

                result += bl::utils::lexical_cast< std::string >( writes[ i ].size() );
            }

            return result.empty() ? std::string( "none" ) : result;
        }

        /**
         * @brief A loopback peer which accepts, never reads, and half closes when it is told to
         *
         * IT IS NOT AN HTTP/2 PEER AND MUST NOT BECOME ONE. Everything this case needs is below
         * the protocol: a socket which will not take what the driver is sending, and a FIN that
         * arrives while it will not. Http2TestServerT reads its socket continuously - which is
         * correct of a peer and fatal to this case, because a peer which reads is a second waker
         * for the very write under test
         *
         * HALF CLOSE AND NOT CLOSE, and that is the whole instrument. close( ) with an unread
         * receive queue puts a RST on the wire (RFC 2525 section 2.17, and Linux does this too),
         * and a RST completes the blocked write with broken_pipe - which would free it without the
         * driver's teardown having anything to do with it, and the case would assert on whichever
         * waker got there first. shutdown( shutdown_send ) puts FIN out and leaves the receive
         * queue exactly as it is, so the driver's own initiateClose( ) stays the only thing that
         * can free the write
         */

        class HalfClosingPeer
        {
            BL_NO_COPY_OR_MOVE( HalfClosingPeer )

        public:

            HalfClosingPeer()
                :
                m_acceptor(
                    m_ioService,
                    bl::asio::ip::tcp::endpoint( bl::asio::ip::address_v4::loopback(), 0 /* ephemeral */ )
                    ),
                m_port( m_acceptor.local_endpoint().port() ),
                m_halfClose( false ),
                m_isHalfClosed( false ),
                m_released( false )
            {
                /*
                 * SET ON THE ACCEPTOR, AND NOT ONLY ON THE ACCEPTED SOCKET. An accepted socket
                 * inherits the listening socket's buffer sizes, and the receive window is
                 * advertised during the handshake - so a shrink applied after accept( ) clamps the
                 * buffer but arrives after the peer has already been told it may send more.
                 * Measured: with the post-accept set alone the driver got three 16.4KB frames away
                 * before it blocked; with this one it blocks on the first
                 */

                m_acceptor.set_option(
                    bl::asio::socket_base::receive_buffer_size(
                        static_cast< int >( TINY_SOCKET_BUFFER_SIZE )
                        )
                    );

                m_thread.reset( new bl::os::thread( bl::cpp::bind( &HalfClosingPeer::run, this ) ) );
            }

            ~HalfClosingPeer() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                requestHalfClose();

                release();

                {
                    /*
                     * Closing the acceptor does not reliably wake a worker already blocked in
                     * accept( ), so one throwaway connection does it - harmless when the peer has
                     * already accepted the driver's. The overload which throws, since the join below
                     * would wait for good without this connection
                     */

                    bl::asio::io_service ioService;
                    bl::asio::ip::tcp::socket probe( ioService );

                    probe.connect(
                        bl::asio::ip::tcp::endpoint( bl::asio::ip::address_v4::loopback(), m_port )
                        );
                }

                bl::os::safeThreadJoin( *m_thread );

                BL_NOEXCEPT_END()
            }

            auto port() const NOEXCEPT -> bl::os::port_t
            {
                return m_port;
            }

            auto failure() const -> std::string
            {
                BL_MUTEX_GUARD( m_lock );

                return m_failure;
            }

            /**
             * @brief Puts FIN on the wire without taking anything the driver has queued
             */

            void requestHalfClose()
            {
                BL_MUTEX_GUARD( m_lock );

                m_halfClose = true;

                m_cv.notify_all();
            }

            bool waitForHalfClosed(
                SAA_in          const std::size_t                               timeoutInMilliseconds
                ) const
            {
                bl::os::mutex_unique_lock guard( m_lock );

                return m_cv.wait_for(
                    guard,
                    bl::os::chrono::milliseconds( timeoutInMilliseconds ),
                    [ this ]() -> bool
                    {
                        return m_isHalfClosed;
                    }
                    );
            }

            /**
             * @brief Lets the peer let go of its end, once the case has taken its answer
             */

            void release()
            {
                BL_MUTEX_GUARD( m_lock );

                m_released = true;

                m_cv.notify_all();
            }

        private:

            void run()
            {
                bl::asio::ip::tcp::socket socket( m_ioService );

                try
                {
                    m_acceptor.accept( socket );

                    /*
                     * AGAIN, ON THE ACCEPTED SOCKET - the acceptor's value is inherited on the
                     * platforms that inherit it, and this covers the ones that do not. Nothing is
                     * ever read from this socket either way
                     */

                    socket.set_option(
                        bl::asio::socket_base::receive_buffer_size(
                            static_cast< int >( TINY_SOCKET_BUFFER_SIZE )
                            )
                        );

                    waitFor(
                        [ this ]() -> bool
                        {
                            return m_halfClose;
                        }
                        );

                    socket.shutdown( bl::asio::ip::tcp::socket::shutdown_send );

                    {
                        BL_MUTEX_GUARD( m_lock );

                        m_isHalfClosed = true;

                        m_cv.notify_all();
                    }

                    waitFor(
                        [ this ]() -> bool
                        {
                            return m_released;
                        }
                        );
                }
                catch( std::exception& e )
                {
                    BL_MUTEX_GUARD( m_lock );

                    m_failure = bl::eh::diagnostic_information( e );

                    m_cv.notify_all();
                }

                {
                    bl::eh::error_code ec;

                    socket.close( ec );
                }
            }

            template
            <
                typename PREDICATE
            >
            void waitFor( SAA_in const PREDICATE& predicate )
            {
                enum : std::size_t
                {
                    PEER_WAIT_TIMEOUT_IN_MILLISECONDS = 30000U,
                };

                bl::os::mutex_unique_lock guard( m_lock );

                BL_CHK(
                    false,
                    m_cv.wait_for(
                        guard,
                        bl::os::chrono::milliseconds(
                            static_cast< std::size_t >( PEER_WAIT_TIMEOUT_IN_MILLISECONDS )
                            ),
                        predicate
                        ),
                    BL_MSG()
                        << "The half-closing peer has waited in vain for its case"
                    );
            }

            bl::asio::io_service                                                m_ioService;
            bl::asio::ip::tcp::acceptor                                         m_acceptor;
            const bl::os::port_t                                                m_port;

            mutable bl::os::mutex                                               m_lock;
            mutable bl::os::condition_variable                                  m_cv;
            std::string                                                         m_failure;
            bool                                                                m_halfClose;
            bool                                                                m_isHalfClosed;
            bool                                                                m_released;

            bl::cpp::SafeUniquePtr< bl::os::thread >                            m_thread;
        };

        /**
         * @brief The driver, with its send buffer shrunk and its big write announced
         *
         * BOTH THINGS HAPPEN IN onWriteScheduled( ), which the driver calls on the strand
         * immediately before each async_write( ) - so the socket option is set before any write
         * has been issued, and the announcement is made while the strand still holds the handler
         * that is about to issue the one the case is waiting for
         */

        template
        <
            typename E = void
        >
        class BlockedWriteProbeT :
            public DriverProbeT< bl::tasks::TcpSocketAsyncStrandedBase >
        {
            BL_DECLARE_OBJECT_IMPL( BlockedWriteProbeT )

        public:

            typedef BlockedWriteProbeT< E >                                     this_type;
            typedef DriverProbeT< bl::tasks::TcpSocketAsyncStrandedBase >       base_type;

        protected:

            mutable bl::os::mutex                                               m_probeLock;
            mutable bl::os::condition_variable                                  m_probeCv;

            bool                                                                m_isBufferShrunk;
            bool                                                                m_isBigWriteScheduled;
            std::size_t                                                         m_biggestWrite;

            BlockedWriteProbeT(
                SAA_in          ConnectionKey                                   key,
                SAA_in          typename base_type::factory_ptr_t               driverFactory,
                SAA_in          Http2ConnectionConfig                           h2config,
                SAA_in          ClientConnectionConfig                          config
                )
                :
                base_type(
                    BL_PARAM_FWD( key ),
                    BL_PARAM_FWD( driverFactory ),
                    BL_PARAM_FWD( h2config ),
                    BL_PARAM_FWD( config )
                    ),
                m_isBufferShrunk( false ),
                m_isBigWriteScheduled( false ),
                m_biggestWrite( 0U )
            {
            }

            virtual void onWriteScheduled(
                SAA_in          const bl::http2::Session::wire_buffer_t&        buffer
                ) OVERRIDE
            {
                base_type::onWriteScheduled( buffer );

                if( ! m_isBufferShrunk )
                {
                    m_isBufferShrunk = true;

                    base_type::getSocket().set_option(
                        bl::asio::socket_base::send_buffer_size(
                            static_cast< int >( TINY_SOCKET_BUFFER_SIZE )
                            )
                        );
                }

                {
                    BL_MUTEX_GUARD( m_probeLock );

                    if( buffer.size() > m_biggestWrite )
                    {
                        m_biggestWrite = buffer.size();
                    }

                    if( buffer.size() >= static_cast< std::size_t >( BIG_WRITE_THRESHOLD ) )
                    {
                        m_isBigWriteScheduled = true;

                        m_probeCv.notify_all();
                    }
                }
            }

        public:

            bool waitForBigWrite( SAA_in const std::size_t timeoutInMilliseconds ) const
            {
                bl::os::mutex_unique_lock guard( m_probeLock );

                return m_probeCv.wait_for(
                    guard,
                    bl::os::chrono::milliseconds( timeoutInMilliseconds ),
                    [ this ]() -> bool
                    {
                        return m_isBigWriteScheduled;
                    }
                    );
            }

            auto biggestWrite() const NOEXCEPT -> std::size_t
            {
                BL_MUTEX_GUARD( m_probeLock );

                return m_biggestWrite;
            }
        };

        typedef bl::om::ObjectImpl< BlockedWriteProbeT<> > BlockedWriteProbe;

        /**
         * @brief A peer which reads nothing until the case releases it, and then serves: it records
         * every frame, gives the credit back for what it reads, and answers each request which it has
         * read to its end with an empty 200
         *
         * It keeps the small receive buffer of the peer above, so a driver which has shrunk its send
         * buffer ( BlockedWriteProbe ) is stuck in the first write which carries a DATA frame. Its
         * SETTINGS go out as soon as the connection is up, since what it does not do is read.
         *
         * WHILE IT IS STALLED IT CANNOT ACKNOWLEDGE THE DRIVER'S SETTINGS, and the engine gives a peer
         * SessionLimits::settingsTimeoutInSeconds for that, 10 seconds. A case which waits longer than
         * that before release( ) raises the limit
         */

        class StalledPeer : public DirectedPeer
        {
        public:

            StalledPeer()
                :
                DirectedPeer( stalledOptions() )
            {
            }

        private:

            static auto stalledOptions() -> Options
            {
                Options options;

                options.isStalled = true;
                options.isAnswering = true;
                options.receiveBufferSize = TINY_SOCKET_BUFFER_SIZE;

                return options;
            }
        };

    } // h2driver

} // utest

#endif /* __UTEST_HTTP2BLOCKEDWRITETESTUTILS_H_ */
