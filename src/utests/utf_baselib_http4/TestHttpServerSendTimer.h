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

#ifndef __UTEST_TESTHTTPSERVERSENDTIMER_H_
#define __UTEST_TESTHTTPSERVERSENDTIMER_H_

#include <baselib/httpserver/HttpServer.h>
#include <baselib/httpserver/Response.h>

#include <baselib/http/Globals.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TcpSslBaseTasks.h>
#include <baselib/tasks/TimerArming.h>

#include <baselib/crypto/CryptoBase.h>

#include <baselib/core/AsioSSL.h>
#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/ThreadPool.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <memory>
#include <string>
#include <utility>

#include <utests/baselib/UtfCrypto.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * The deadline of the HTTP server's response ends with the write - CS-27 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * Over TLS the shutdown of the stream follows the write while the send task is still running, and it
 * has a deadline of its own. The send timer, which was armed first, used to cut it off
 */

namespace utest
{
    namespace httpsendtimer
    {
        typedef bl::tasks::TcpSslSocketAsyncBase                                tls_policy_t;

        enum : long
        {
            /**
             * @brief Far above what a case takes, so the timer never expires by itself
             */

            SEND_TIMEOUT_IN_SECONDS             = 60L,
        };

        /**
         * @brief The client's end of a TLS connection over loopback, driven by the case, synchronously;
         * the server's end is on the I/O thread pool, for the tasks under test. Each wait here ends with
         * the server's end of the connection, which the tasks' own timers bound
         */

        class TlsLoopbackClient
        {
            BL_NO_COPY_OR_MOVE( TlsLoopbackClient )

        public:

            TlsLoopbackClient()
                :
                m_serverContext(
                    bl::crypto::CryptoBase::createAsioSslServerContext(
                        test::UtfCrypto::getDefaultServerKey(),
                        test::UtfCrypto::getDefaultServerCertificate()
                        )
                    ),
                m_clientContext( bl::asio::ssl::context::tls_client ),
                m_client( m_ioService, m_clientContext )
            {
                using bl::asio::ip::tcp;

                tcp::acceptor acceptor(
                    m_ioService,
                    tcp::endpoint( bl::asio::ip::address_v4::loopback(), 0 /* ephemeral */ )
                    );

                m_client.next_layer().connect( acceptor.local_endpoint() );

                m_server = tls_policy_t::stream_ref::attach(
                    new tls_policy_t::stream_t(
                        bl::ThreadPoolDefault::getDefault( bl::ThreadPoolId::NonBlocking ) -> aioService(),
                        "localhost"                                             /* hostName */,
                        "0"                                                     /* serviceName */,
                        m_serverContext.get()
                        )
                    );

                acceptor.accept( m_server -> getSocket() );
            }

            auto takeServerStream() -> tls_policy_t::stream_ref
            {
                return std::move( m_server );
            }

            void handshake()
            {
                m_client.handshake( bl::asio::ssl::stream_base::client );
            }

            /**
             * @brief What the server sent until its close_notify, which has to come
             */

            auto readUntilCloseNotify() -> std::string
            {
                std::string received;

                char buffer[ 4096 ];

                bl::eh::error_code ec;

                while( ! ec )
                {
                    received.append( buffer, m_client.read_some( bl::asio::buffer( buffer ), ec ) );
                }

                UTF_REQUIRE_EQUAL( ec, bl::eh::error_code( bl::asio::error::eof ) );

                return received;
            }

            /**
             * @brief Answers the server's close_notify
             */

            void closeNotify()
            {
                m_client.shutdown();
            }

        private:

            bl::asio::io_service                                                m_ioService;
            const bl::cpp::SafeUniquePtr< bl::asio::ssl::context >              m_serverContext;
            bl::asio::ssl::context                                              m_clientContext;
            bl::asio::ssl::stream< bl::asio::ip::tcp::socket >                  m_client;
            tls_policy_t::stream_ref                                            m_server;
        };

        /**
         * @brief The server's send task over TLS, with the number of its deadline, and with its timer
         * handler for the case to call
         */

        template
        <
            typename E = void
        >
        class SendTimerProbeT : public bl::httpserver::HttpServerSendResponseTask< tls_policy_t >
        {
            BL_DECLARE_OBJECT_IMPL( SendTimerProbeT )

        public:

            typedef bl::httpserver::HttpServerSendResponseTask< tls_policy_t >  base_type;
            typedef bl::tasks::TimerArming::number_t                            number_t;

        protected:

            bl::cpp::ScalarTypeIniter< number_t >                               m_deadline;

            SendTimerProbeT(
                SAA_in          tls_policy_t::stream_ref&&                      connectedStream,
                SAA_in          bl::om::ObjPtr< bl::httpserver::Response >&&    response
                )
                :
                base_type(
                    BL_PARAM_FWD( connectedStream ),
                    BL_PARAM_FWD( response ),
                    bl::time::seconds( static_cast< long >( SEND_TIMEOUT_IN_SECONDS ) )
                    )
            {
            }

            virtual void scheduleTask( SAA_in const std::shared_ptr< bl::tasks::ExecutionQueue >& eq ) OVERRIDE
            {
                base_type::scheduleTask( eq );

                m_deadline = base_type::m_timerArming.current();
            }

        public:

            number_t deadline() const
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                return m_deadline;
            }

            void expire( SAA_in const number_t number ) NOEXCEPT
            {
                base_type::onTimer( number, bl::eh::error_code() );
            }
        };

        typedef bl::om::ObjectImpl< SendTimerProbeT<> >                         SendTimerProbe;

    } // httpsendtimer

} // utest

/**
 * @brief The deadline of a response which the client has does not cut the TLS shutdown off, and the task
 * ends well once the client answers it
 */

UTF_AUTO_TEST_CASE( HttpServer_TheResponsesDeadlineEndsWithTheWriteTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::httpsendtimer;

    TlsLoopbackClient client;

    const auto handshake = om::ObjectImpl< TcpSslSocketAsyncBase >::createInstance();

    handshake -> attachStream( client.takeServerStream() );

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            const auto handshakeTask = om::qi< Task >( handshake );

            eq -> push_back( handshakeTask );

            client.handshake();

            eq -> wait( handshakeTask );

            UTF_REQUIRE( ! handshakeTask -> isFailed() );

            const auto probe = SendTimerProbe::createInstance(
                handshake -> detachStream(),
                httpserver::Response::createInstance(
                    http::Parameters::HTTP_SUCCESS_OK,
                    std::string( "the content" )
                    )
                );

            const auto task = om::qi< Task >( probe );

            eq -> push_back( task );

            /*
             * The close_notify comes behind the response, so by then the write is over, and the server's
             * shutdown waits for the client's answer
             */

            const auto received = client.readUntilCloseNotify();

            UTF_CHECK( std::string::npos != received.find( "the content" ) );

            probe -> expire( probe -> deadline() );

            UTF_CHECK( ! probe -> isCanceled() );

            client.closeNotify();

            eq -> wait( task );

            UTF_CHECK( ! task -> isFailed() );
            UTF_CHECK( probe -> hasShutdownCompletedSuccessfully() );
        }
        );
}

#endif /* __UTEST_TESTHTTPSERVERSENDTIMER_H_ */
