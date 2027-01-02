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

#ifndef __UTEST_TESTHTTPSERVERRECEIVETIMER_H_
#define __UTEST_TESTHTTPSERVERRECEIVETIMER_H_

#include <baselib/httpserver/HttpServer.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TcpBaseTasks.h>
#include <baselib/tasks/TimerArming.h>

#include <baselib/core/NetUtils.h>
#include <baselib/core/ThreadPool.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <memory>
#include <string>
#include <utility>

#include <utests/baselib/DeadlineTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * An expiry of the HTTP server's receive timer which comes late - finding 29 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-27 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * The timer is armed again before every read, so an expiry which is queued already when a read
 * completes comes when the next read has begun
 */

namespace utest
{
    namespace httpreceivetimer
    {
        typedef bl::tasks::TcpSocketAsyncBase                                   plain_policy_t;

        enum : long
        {
            /**
             * @brief Far above what a case takes, so the timer never expires by itself
             */

            RECEIVE_TIMEOUT_IN_SECONDS          = 60L,

            /**
             * @brief The bound on a wait for the task's next read
             */

            WAIT_IN_MILLISECONDS                = 30000L,
        };

        /**
         * @brief The client's end of a connection over loopback, driven by the case, synchronously; the
         * server's end is on the I/O thread pool, for the task under test
         */

        class LoopbackClient
        {
            BL_NO_COPY_OR_MOVE( LoopbackClient )

        public:

            LoopbackClient()
                :
                m_socket( m_ioService )
            {
                using bl::asio::ip::tcp;

                tcp::acceptor acceptor(
                    m_ioService,
                    tcp::endpoint( bl::asio::ip::address_v4::loopback(), 0 /* ephemeral */ )
                    );

                m_socket.connect( acceptor.local_endpoint() );

                m_server = plain_policy_t::stream_ref::attach(
                    new tcp::socket(
                        bl::ThreadPoolDefault::getDefault( bl::ThreadPoolId::NonBlocking ) -> aioService()
                        )
                    );

                acceptor.accept( *m_server );
            }

            auto takeServerStream() -> plain_policy_t::stream_ref
            {
                return std::move( m_server );
            }

            void send( SAA_in const std::string& octets )
            {
                bl::asio::write( m_socket, bl::asio::buffer( octets ) );
            }

            /**
             * @brief Ends the client's own side of the connection. The server can go on sending
             */

            void endSending()
            {
                m_socket.shutdown( bl::asio::socket_base::shutdown_send );
            }

            /**
             * @brief Waits until something of the answer is there
             */

            void receiveSome()
            {
                char buffer[ 1 ];

                bl::asio::read( m_socket, bl::asio::buffer( buffer ) );
            }

            /**
             * @brief What the server sends until it ends the connection
             */

            auto receiveAll() -> std::string
            {
                std::string received;

                char buffer[ 4096 ];

                for( ;; )
                {
                    bl::eh::error_code ec;

                    const auto size = m_socket.read_some( bl::asio::buffer( buffer, sizeof( buffer ) ), ec );

                    received.append( buffer, size );

                    if( bl::net::isPeerClosedErrorCode( ec ) )
                    {
                        return received;
                    }

                    BL_CHK_EC_NM( ec );
                }
            }

        private:

            bl::asio::io_service                                                m_ioService;
            bl::asio::ip::tcp::socket                                           m_socket;
            plain_policy_t::stream_ref                                          m_server;
        };

        /**
         * @brief The server's receive task, with the number of its first read's deadline, and with its
         * timer handler for the case to call
         */

        template
        <
            typename E = void
        >
        class ReceiveTimerProbeT : public bl::httpserver::HttpServerReceiveRequestTask< plain_policy_t >
        {
            BL_DECLARE_OBJECT_IMPL( ReceiveTimerProbeT )

        public:

            typedef bl::httpserver::HttpServerReceiveRequestTask< plain_policy_t >  base_type;
            typedef bl::tasks::TimerArming::number_t                            number_t;

        protected:

            bl::cpp::ScalarTypeIniter< number_t >                               m_firstRead;

            ReceiveTimerProbeT( SAA_in plain_policy_t::stream_ref&& connectedStream )
                :
                base_type(
                    BL_PARAM_FWD( connectedStream ),
                    bl::time::seconds( static_cast< long >( RECEIVE_TIMEOUT_IN_SECONDS ) )
                    )
            {
            }

            virtual void scheduleTask( SAA_in const std::shared_ptr< bl::tasks::ExecutionQueue >& eq ) OVERRIDE
            {
                base_type::scheduleTask( eq );

                m_firstRead = base_type::m_timerArming.current();
            }

        public:

            number_t firstRead() const
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                return m_firstRead;
            }

            /**
             * @brief Waits, BOUNDED, until the read after the first one has begun. There is no event for
             * it, so it is polled
             */

            bool waitForSecondRead() const
            {
                const auto deadline =
                    bl::os::chrono::steady_clock::now() + bl::os::chrono::milliseconds( WAIT_IN_MILLISECONDS );

                for( ;; )
                {
                    {
                        BL_MUTEX_GUARD( base_type::m_lock );

                        if( ! base_type::m_timerArming.isCurrent( m_firstRead ) )
                        {
                            return true;
                        }
                    }

                    if( bl::os::chrono::steady_clock::now() >= deadline )
                    {
                        return false;
                    }

                    bl::os::sleep( bl::time::milliseconds( 5 ) );
                }
            }

            void expire( SAA_in const number_t number ) NOEXCEPT
            {
                base_type::onTimer( number, bl::eh::error_code() );
            }
        };

        typedef bl::om::ObjectImpl< ReceiveTimerProbeT<> >                      ReceiveTimerProbe;

    } // httpreceivetimer

} // utest

/**
 * @brief The deadline of a read which has completed does not end the read after it, and the request is
 * received
 */

UTF_AUTO_TEST_CASE( HttpServer_ALateReceiveExpiryIsIgnoredTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::httpreceivetimer;

    LoopbackClient client;

    const auto probe = ReceiveTimerProbe::createInstance( client.takeServerStream() );
    const auto task = om::qi< Task >( probe );

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            eq -> push_back( task );

            client.send( "GET /late HTTP/1.1\r\n" );

            UTF_REQUIRE( probe -> waitForSecondRead() );

            probe -> expire( probe -> firstRead() );

            UTF_CHECK( ! probe -> isCanceled() );

            client.send( "Host: localhost\r\n\r\n" );

            eq -> wait( task );
        }
        );

    UTF_REQUIRE( ! task -> isFailed() );
    UTF_REQUIRE( probe -> request() );

    UTF_CHECK_EQUAL( probe -> request() -> method(), std::string( "GET" ) );
    UTF_CHECK_EQUAL( probe -> request() -> uri(), std::string( "/late" ) );
}

/**
 * @brief A connection which the server gives up since nothing comes says so in the failure of its task
 */

UTF_AUTO_TEST_CASE( HttpServer_TheReadsDeadlineSaysSoTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::httpreceivetimer;

    LoopbackClient client;

    const auto probe = ReceiveTimerProbe::createInstance( client.takeServerStream() );
    const auto task = om::qi< Task >( probe );

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            eq -> push_back( task );

            probe -> expire( probe -> firstRead() );

            eq -> wait( task );
        }
        );

    UTF_REQUIRE( task -> isFailed() );

    /*
     * Whoever asks for the code sees the cancel, as before
     */

    UTF_CHECK_EQUAL(
        eh::errorCodeFromExceptionPtr( task -> exception() ),
        eh::error_code( asio::error::operation_aborted )
        );

    UTF_CHECK_EQUAL(
        utest::deadlineTextOf( task -> exception() ),
        std::string( "An HTTP connection was idle for longer than 00:01:00" )
        );
}

#endif /* __UTEST_TESTHTTPSERVERRECEIVETIMER_H_ */
