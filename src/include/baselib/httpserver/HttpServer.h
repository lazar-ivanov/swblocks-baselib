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

#ifndef __BL_HTTPSERVER_HTTPSERVER_H_
#define __BL_HTTPSERVER_HTTPSERVER_H_

#include <baselib/tasks/TcpBaseTasks.h>
#include <baselib/tasks/TcpSslBaseTasks.h>
#include <baselib/tasks/TimerArming.h>

#include <baselib/httpserver/Parser.h>
#include <baselib/httpserver/Response.h>
#include <baselib/httpserver/ServerBackendProcessing.h>
#include <baselib/httpserver/detail/ParserHelpers.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/ObjModelDefs.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

namespace bl
{
    namespace httpserver
    {
        /********************************************************
         * The receive request task
         */

        template
        <
            typename STREAM
        >
        class HttpServerReceiveRequestTask:
            public STREAM
        {
            BL_DECLARE_OBJECT_IMPL_NO_DESTRUCTOR( HttpServerReceiveRequestTask )

        protected:

            typedef HttpServerReceiveRequestTask< STREAM >                                      this_type;
            typedef STREAM                                                                      base_type;

            typedef httpserver::detail::ServerResult                                            ServerResult;
            typedef httpserver::detail::ParserHelpers                                           ParserHelpers;
            typedef httpserver::detail::HttpParserResult                                        HttpParserResult;

            om::ObjPtr< data::DataBlock >                                                       m_buffer;
            const om::ObjPtr< Parser >                                                          m_parser;
            om::ObjPtr< Request >                                                               m_request;

            ServerResult                                                                        m_parsingStatus;
            cpp::ScalarTypeIniter< bool >                                                       m_isStreamTruncationError;

            cpp::SafeUniquePtr< asio::deadline_timer >                                          m_timer;
            tasks::TimerArming                                                                  m_timerArming;
            time::time_duration                                                                 m_timeout;

        protected:

            HttpServerReceiveRequestTask(
                SAA_in          typename base_type::stream_ref&&                                connectedStream,
                SAA_in_opt      time::time_duration&&                                           timeout = time::time_duration()
                )
                :
                m_buffer( data::DataBlock::createInstance( 512U ) ),
                m_parser( Parser::createInstance() ),
                m_parsingStatus( ParserHelpers::serverResult( HttpParserResult::MORE_DATA_REQUIRED ) ),
                m_timeout( BL_PARAM_FWD( timeout ) )
            {
                base_type::attachStream( BL_PARAM_FWD( connectedStream ) );
            }

            /**
             * @brief Arms the inactivity deadline of the connection
             *
             * The timer is re-armed before every read, so a client which keeps sending data
             * is never interrupted while a client which stops sending is cancelled. An expiry
             * which comes when the next read has begun already is told by its number
             */

            void scheduleTimer()
            {
                if( m_timeout.is_special() || m_timeout.total_milliseconds() <= 0 )
                {
                    return;
                }

                if( ! m_timer )
                {
                    m_timer.reset(
                        new asio::deadline_timer(
                            ThreadPoolDefault::getDefault( tasks::TaskBase::getThreadPoolId() ) -> aioService()
                            )
                        );
                }

                m_timer -> expires_from_now( m_timeout );

                m_timer -> async_wait(
                    cpp::bind(
                        &this_type::onTimer,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        m_timerArming.arm(),
                        asio::placeholders::error
                        )
                    );
            }

            void onTimer(
                SAA_in      const tasks::TimerArming::number_t                                  number,
                SAA_in      const eh::error_code&                                               ec
                ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                BL_MUTEX_GUARD( tasks::TaskBase::m_lock );

                /*
                 * Another code ends the process, on purpose - see isTimerExpired( )
                 */

                if( ! tasks::isTimerExpired( ec ) || ! m_timerArming.isCurrent( number ) )
                {
                    /*
                     * The timer was cancelled or armed again, before it expired or after
                     */

                    return;
                }

                if( tasks::Task::Running == tasks::TaskBase::m_state )
                {
                    base_type::cancelOnDeadlineInternal(
                        resolveMessage(
                            BL_MSG()
                                << "An HTTP connection was idle for longer than "
                                << m_timeout
                            )
                        );
                }

                BL_NOEXCEPT_END()
            }

            virtual auto onTaskStoppedNothrow(
                SAA_in_opt              const std::exception_ptr&                               eptrIn = nullptr,
                SAA_inout_opt           bool*                                                   isExpectedException = nullptr
                ) NOEXCEPT
                -> std::exception_ptr OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                if( m_timer )
                {
                    m_timerArming.retire();

                    m_timer -> cancel();
                }

                BL_NOEXCEPT_END()

                return base_type::onTaskStoppedNothrow( eptrIn, isExpectedException );
            }

            void scheduleRead()
            {
                scheduleTimer();

                base_type::getStream().async_read_some(
                    asio::buffer( m_buffer -> pv(), m_buffer -> size() ),
                    cpp::bind(
                        &this_type::handleRead,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        asio::placeholders::error,
                        asio::placeholders::bytes_transferred
                        )
                    );
            }

            void handleRead(
                SAA_in      const eh::error_code&                                               ec,
                SAA_in      const std::size_t                                                   bytesTransferred
                ) NOEXCEPT
            {
                if( base_type::isStreamTruncationError( ec ) )
                {
                    m_isStreamTruncationError = true;
                }

                BL_TASKS_HANDLER_BEGIN_CHK_EC()

                m_parsingStatus = m_parser -> parse(
                    reinterpret_cast< char* >( m_buffer -> pv() ),
                    reinterpret_cast< char* >( m_buffer -> pv() ) + bytesTransferred
                    );

                const auto parserResult = m_parsingStatus.first;

                if( HttpParserResult::MORE_DATA_REQUIRED == parserResult )
                {
                    scheduleRead();

                    return;
                }

                if( HttpParserResult::PARSED == parserResult )
                {
                    m_request = m_parser -> buildRequest();

                    BL_CHK(
                        false,
                        nullptr != m_request,
                        BL_MSG()
                            << "Parser::buildRequest() should not return nullptr if parse status is PARSED"
                        );
                }
                else
                {
                    /*
                     * If we are here the result can only be HttpParserResult::PARSING_ERROR and
                     * in this case we check to throw the exception or if exception was not
                     * provided by the parser then we throw UnexpectedException
                     */

                    BL_ASSERT( HttpParserResult::PARSING_ERROR == parserResult );

                    if( m_parsingStatus.second /* exception */ )
                    {
                        cpp::safeRethrowException( m_parsingStatus.second /* exception */ );
                    }

                    BL_THROW(
                        UnexpectedException(),
                        BL_MSG()
                            << "HTTP request parser returned unexpected parsing error "
                            << static_cast< std::size_t >( parserResult )
                            << " and no error details"
                        );
                }

                BL_TASKS_HANDLER_END()
            }

            virtual void scheduleTask( SAA_in const std::shared_ptr< tasks::ExecutionQueue >& eq ) OVERRIDE
            {
                /*
                 * Save the thread pool, create the timer and schedule it immediately
                 */

                BL_ASSERT( eq );

                base_type::ensureChannelIsOpen();

                BL_UNUSED( eq );

                scheduleRead();
            }

        public:

            auto request() NOEXCEPT -> const om::ObjPtr< Request >&
            {
                return m_request;
            }

            auto parsingStatus() const NOEXCEPT -> const ServerResult&
            {
                return m_parsingStatus;
            }

            auto isStreamTruncationError() const NOEXCEPT -> bool
            {
                return m_isStreamTruncationError;
            }
        };

        template
        <
            typename STREAM
        >
        using HttpServerReceiveRequestTaskImpl = om::ObjectImpl< HttpServerReceiveRequestTask< STREAM > >;

        /********************************************************
         * The send response task
         */

        template
        <
            typename STREAM
        >
        class HttpServerSendResponseTask:
            public STREAM
        {
            BL_DECLARE_OBJECT_IMPL_NO_DESTRUCTOR( HttpServerSendResponseTask )

        protected:

            typedef HttpServerSendResponseTask< STREAM >                                        this_type;
            typedef STREAM                                                                      base_type;

            const om::ObjPtr< Response >                                                        m_response;
            const bool                                                                          m_isHeadOnly;

            cpp::SafeUniquePtr< asio::deadline_timer >                                          m_timer;
            tasks::TimerArming                                                                  m_timerArming;
            time::time_duration                                                                 m_timeout;

        protected:

            HttpServerSendResponseTask(
                SAA_in          typename base_type::stream_ref&&                                connectedStream,
                SAA_in          om::ObjPtr< Response >&&                                        response,
                SAA_in_opt      time::time_duration&&                                           timeout = time::time_duration(),
                SAA_in_opt      const bool                                                      isHeadOnly = false
                )
                :
                m_response( BL_PARAM_FWD( response ) ),
                m_isHeadOnly( isHeadOnly ),
                m_timeout( BL_PARAM_FWD( timeout ) )
            {
                base_type::attachStream( BL_PARAM_FWD( connectedStream ) );
                base_type::isCloseStreamOnTaskFinish( true );
            }

            /**
             * @brief Arms the deadline for writing the response out
             */

            void scheduleTimer()
            {
                if( m_timeout.is_special() || m_timeout.total_milliseconds() <= 0 )
                {
                    return;
                }

                if( ! m_timer )
                {
                    m_timer.reset(
                        new asio::deadline_timer(
                            ThreadPoolDefault::getDefault( tasks::TaskBase::getThreadPoolId() ) -> aioService()
                            )
                        );
                }

                m_timer -> expires_from_now( m_timeout );

                m_timer -> async_wait(
                    cpp::bind(
                        &this_type::onTimer,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        m_timerArming.arm(),
                        asio::placeholders::error
                        )
                    );
            }

            /**
             * @brief Disarms the deadline
             *
             * A handler which is already due still runs, and finds that its number is over
             */

            void cancelTimer() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                m_timerArming.retire();

                if( m_timer )
                {
                    m_timer -> cancel();
                }

                BL_NOEXCEPT_END()
            }

            void onTimer(
                SAA_in      const tasks::TimerArming::number_t                                  number,
                SAA_in      const eh::error_code&                                               ec
                ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                BL_MUTEX_GUARD( tasks::TaskBase::m_lock );

                /*
                 * Another code ends the process, on purpose - see isTimerExpired( )
                 */

                if( ! tasks::isTimerExpired( ec ) || ! m_timerArming.isCurrent( number ) )
                {
                    /*
                     * The write is over, and the timer was cancelled, before it expired or after
                     */

                    return;
                }

                if( tasks::Task::Running == tasks::TaskBase::m_state )
                {
                    base_type::cancelOnDeadlineInternal(
                        resolveMessage(
                            BL_MSG()
                                << "An HTTP connection did not accept the response within "
                                << m_timeout
                            )
                        );
                }

                BL_NOEXCEPT_END()
            }

            /**
             * @brief The end of the write, whichever way it ended: its deadline ends with it
             *
             * Over TLS the stream's shutdown follows while the task is still Running, and that has the
             * protocol timer of TcpSslBaseTasks.h. Both are 60 seconds by default, so the send timer, which
             * was armed first, would come first, and say that the client did not accept a response which it
             * has
             */

            virtual bool scheduleTaskFinishContinuation( SAA_in_opt const std::exception_ptr& eptrIn = nullptr ) OVERRIDE
            {
                cancelTimer();

                return base_type::scheduleTaskFinishContinuation( eptrIn );
            }

            virtual auto onTaskStoppedNothrow(
                SAA_in_opt              const std::exception_ptr&                               eptrIn = nullptr,
                SAA_inout_opt           bool*                                                   isExpectedException = nullptr
                ) NOEXCEPT
                -> std::exception_ptr OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                /*
                 * Disarmed already, except where a task ends without its finish continuation
                 */

                cancelTimer();

                BL_NOEXCEPT_END()

                return base_type::onTaskStoppedNothrow( eptrIn, isExpectedException );
            }

            void scheduleWrite()
            {
                scheduleTimer();

                const auto& serialized = m_response -> getSerialized();

                asio::async_write(
                    base_type::getStream(),
                    asio::buffer( serialized.c_str(), m_isHeadOnly ? m_response -> headSize() : serialized.size() ),
                    boost::bind(
                        &this_type::handleWrite,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        asio::placeholders::error,
                        asio::placeholders::bytes_transferred
                        )
                    );
            }

            void handleWrite(
                SAA_in      const eh::error_code&                                               ec,
                SAA_in      const std::size_t                                                   bytesTransferred
                ) NOEXCEPT
            {
                BL_UNUSED( bytesTransferred );

                BL_TASKS_HANDLER_BEGIN_CHK_EC()

                BL_TASKS_HANDLER_END()
            }

            virtual void scheduleTask( SAA_in const std::shared_ptr< tasks::ExecutionQueue >& eq ) OVERRIDE
            {
                /*
                 * Save the thread pool, create the timer and schedule it immediately
                 */

                BL_ASSERT( eq );

                base_type::ensureChannelIsOpen();

                BL_UNUSED( eq );

                scheduleWrite();
            }
        };

        template
        <
            typename STREAM
        >
        using HttpServerSendResponseTaskImpl = om::ObjectImpl< HttpServerSendResponseTask< STREAM > >;

        /********************************************************
         * The main connection task (wrapper with continuations)
         */

        /**
         * @brief class HttpServerConnection
         */

        template
        <
            typename STREAM
        >
        class HttpServerConnection : public tasks::WrapperTaskBase
        {
            BL_DECLARE_OBJECT_IMPL( HttpServerConnection )

        public:

            typedef HttpServerConnection< STREAM >                                              this_type;
            typedef tasks::WrapperTaskBase                                                      base_type;

            typedef httpserver::detail::HttpParserResult                                        HttpParserResult;

        protected:

            typedef HttpServerReceiveRequestTaskImpl< STREAM >                                  receive_task_t;
            typedef HttpServerSendResponseTaskImpl< STREAM >                                    send_task_t;

            enum State : std::size_t
            {
                RECEIVE,
                PROCESS,
                RESPOND,
            };

            om::ObjPtr< receive_task_t >                                                        m_receiveRequestTask;
            om::ObjPtr< tasks::Task >                                                           m_processingTask;
            om::ObjPtr< send_task_t >                                                           m_sendResponseTask;

            const om::ObjPtr< ServerBackendProcessing >                                         m_backend;
            State                                                                               m_state;

            /*
             * The inactivity timeout of the receive and of the send tasks of this connection
             */

            const time::time_duration                                                          m_connectionTimeout;

            HttpServerConnection(
                SAA_in          om::ObjPtr< ServerBackendProcessing >&&                         backend,
                SAA_in          typename STREAM::stream_ref&&                                   connectedStream,
                SAA_in_opt      time::time_duration&&                                           connectionTimeout
                    = time::time_duration()
                )
                :
                m_backend( BL_PARAM_FWD( backend ) ),
                m_state( RECEIVE ),
                m_connectionTimeout( BL_PARAM_FWD( connectionTimeout ) )
            {
                m_receiveRequestTask = receive_task_t::createInstance(
                    BL_PARAM_FWD( connectedStream ),
                    cpp::copy( m_connectionTimeout )
                    );

                m_wrappedTask = om::qi< tasks::Task >( m_receiveRequestTask );
            }

            /**
             * @brief Maps a failure of the backend processing task to an HTTP status code
             *
             * A failure of the processing stage is a failure of the server or of the backend
             * behind it, not a bad request; a request whose time is over at the backend bridge,
             * or which is cancelled, is reported as a gateway timeout
             *
             * An HttpServerException which carries a status from 400 to 599 says itself what the
             * answer is. Any other exception with a status got it from a server which the backend
             * asked, and that says nothing to this client
             */

            static auto getProcessingErrorStatusCode( SAA_in const std::exception_ptr& eptr )
                -> http::Parameters::HttpStatusCode
            {
                try
                {
                    cpp::safeRethrowException( eptr );
                }
                catch( eh::system_error& e )
                {
                    if(
                        asio::error::operation_aborted == e.code() ||
                        asio::error::timed_out == e.code()
                        )
                    {
                        return http::Parameters::HTTP_SERVER_ERROR_GATEWAY_TIMEOUT;
                    }
                }
                catch( HttpServerException& e )
                {
                    const auto* const status = e.httpStatusCode();

                    if( status && *status >= 400 && *status <= 599 )
                    {
                        return static_cast< http::Parameters::HttpStatusCode >( *status );
                    }
                }
                catch( std::exception& )
                {
                    /*
                     * Any other failure is reported as an internal server error below
                     */
                }

                return http::Parameters::HTTP_SERVER_ERROR_INTERNAL;
            }

            /**
             * @brief A backend which returns nothing has failed, as one which throws has
             */

            template
            <
                typename T
            >
            static void chkReturned( SAA_in const om::ObjPtr< T >& object )
            {
                BL_CHK(
                    nullptr,
                    object.get(),
                    BL_MSG()
                        << "The backend of the HTTP server returned nothing"
                    );
            }

            void scheduleStdErrorResponse(
                SAA_in          const std::exception_ptr&                                       eptr,
                SAA_in_opt      const http::Parameters::HttpStatusCode                          httpStatusCode
                    = http::Parameters::HTTP_CLIENT_ERROR_BAD_REQUEST
                )
            {
                /*
                 * Note that the endpoint id must be obtained without retrying here - this code
                 * runs from continuationTask() which is invoked while the execution queue lock
                 * is held and it must never block (a client which resets the connection makes
                 * getpeername fail with ENOTCONN, which the retrying helper answers with a 3
                 * seconds sleep - and that would stall every other connection of the server)
                 */

                const auto remoteEndpointId = m_receiveRequestTask -> remoteEndpointIdNoWait();

                /*
                 * The failure ends here, and the answer tells the client little of it, so the log keeps it
                 * whole
                 */

                const auto logFailure = [ & ]( SAA_in Logging::Channel& channel ) -> void
                {
                    BL_LOG_MULTILINE(
                        channel,
                        BL_MSG()
                            << "An HTTP request failed from the following endpoint: "
                            << remoteEndpointId
                            << "; the failure is:\n"
                            << eh::diagnostic_information( eptr )
                        );
                };

                /*
                 * The answer is made by the backend's code, which may fail too
                 */

                auto guard = BL_SCOPE_GUARD(
                    {
                        logFailure( Logging::error() );
                    }
                    );

                auto response = m_backend -> getStdErrorResponse(
                    httpStatusCode,
                    eptr
                    );

                chkReturned( response );

                guard.dismiss();

                /*
                 * A 500 says that the server has failed and nobody knows why, so whoever runs it has to find the
                 * reason in the log as it is by default. Any other answer is ordinary: the request is at fault,
                 * or something behind the server is slow or busy. What counts is the status which goes out, since
                 * the backend may have chosen another one than it was given. That is decision D1 in
                 * notes/plans/issues/http2-branch-review-2026-12-31-record.md
                 */

                logFailure(
                    http::Parameters::HTTP_SERVER_ERROR_INTERNAL == response -> status() ?
                        Logging::error() : Logging::debug()
                    );

                BL_LOG_MULTILINE(
                    Logging::debug(),
                    BL_MSG()
                        << "The answer to the failed HTTP request from the following endpoint: "
                        << remoteEndpointId
                        << "; error response details:\n"
                        << response -> getSerialized()
                    );

                scheduleResponse( std::move( response ) );
            }

            /**
             * @brief Sends a response. One to HEAD goes out without its content (RFC 9110 9.3.2). A request which
             * could not be read has no method, so the answer to it has its content
             */

            void scheduleResponse( SAA_in om::ObjPtr< Response >&& response )
            {
                const auto& request = m_receiveRequestTask -> request();

                const bool isHeadOnly = request && "HEAD" == request -> method();

                m_sendResponseTask = send_task_t::createInstance(
                    m_receiveRequestTask -> detachStream(),
                    BL_PARAM_FWD( response ),
                    cpp::copy( m_connectionTimeout ),
                    isHeadOnly
                    );

                m_wrappedTask = om::qi< tasks::Task >( m_sendResponseTask );
                m_state = RESPOND;
            }

        public:

            virtual om::ObjPtr< Task > continuationTask() OVERRIDE
            {
                om::ObjPtr< Task > task;
                std::exception_ptr eptr;

                try
                {
                    task = base_type::handleContinuationForward();
                }
                catch( std::exception& )
                {
                    /*
                     * What follows the processing task is the backend's code too, and a failure of it is one of
                     * the request. The tasks which receive and send are the server's own
                     */

                    if( PROCESS != m_state )
                    {
                        throw;
                    }

                    eptr = std::current_exception();

                    if( exception() != eptr )
                    {
                        tasks::logLostFailure(
                            exception(),
                            "The processing of a request has failed, and then its continuation"
                            );
                    }
                }

                if( task )
                {
                    return task;
                }

                if( ! eptr )
                {
                    eptr = exception();
                }

                BL_MUTEX_GUARD( m_lock );

                if( eptr )
                {
                    if( RESPOND == m_state )
                    {
                        /*
                         * The task which sends has no name, and the server looks at no connection which has ended. That
                         * the client has gone is no failure, and a write can tell it by a broken pipe as well. What has
                         * failed need not be the write: behind it stands the shutdown of TLS
                         */

                        if( ! net::isPeerClosedOnWriteErrorCode( eh::errorCodeFromExceptionPtr( eptr ) ) )
                        {
                            tasks::logLostFailure(
                                eptr,
                                "The task which sends the response to an HTTP request has failed"
                                );
                        }

                        return nullptr;
                    }

                    if( RECEIVE == m_state && m_receiveRequestTask -> isStreamTruncationError() )
                    {
                        /*
                         * Some browsers (e.g. Chrome) create empty requests for SSL connection
                         * and then terminate them abruptly, so they can get the server certificate
                         * and check it separately which can be slow (as it may require user input)
                         * and they don't want to keep the connection open
                         *
                         * We should simply ignore these requests and don't return anything
                         *
                         * For more details see the following post:
                         * https://security.stackexchange.com/questions/35833/multiple-ssl-connections-in-a-single-https-web-request
                         */

                        return nullptr;
                    }

                    scheduleStdErrorResponse(
                        eptr,
                        PROCESS == m_state ?
                            getProcessingErrorStatusCode( eptr )
                            :
                            http::Parameters::HTTP_CLIENT_ERROR_BAD_REQUEST
                        );

                    return om::copyAs< Task >( this );
                }

                switch( m_state )
                {
                    case RECEIVE:
                        {
                            const auto parsingStatus = m_receiveRequestTask -> parsingStatus();

                            if( parsingStatus.first != HttpParserResult::PARSED )
                            {
                                scheduleStdErrorResponse( parsingStatus.second /* exception */ );
                            }
                            else
                            {
                                /*
                                 * This runs the backend's code, and so do the continuation above and
                                 * getResponse( ) below. Whatever they throw is a failed request, which gets an
                                 * answer like any other
                                 */

                                std::exception_ptr failure;

                                try
                                {
                                    m_processingTask = m_backend -> getProcessingTask(
                                        om::copy( m_receiveRequestTask -> request() )
                                        );

                                    chkReturned( m_processingTask );
                                }
                                catch( std::exception& )
                                {
                                    failure = std::current_exception();
                                }

                                if( failure )
                                {
                                    scheduleStdErrorResponse( failure, getProcessingErrorStatusCode( failure ) );

                                    break;
                                }

                                m_wrappedTask = om::qi< tasks::Task >( m_processingTask );
                                m_state = PROCESS;
                            }
                        }
                        break;

                    case PROCESS:
                        {
                            om::ObjPtr< Response > response;
                            std::exception_ptr failure;

                            try
                            {
                                response = m_backend -> getResponse( m_processingTask );

                                chkReturned( response );
                            }
                            catch( std::exception& )
                            {
                                failure = std::current_exception();
                            }

                            if( failure )
                            {
                                scheduleStdErrorResponse( failure, getProcessingErrorStatusCode( failure ) );
                            }
                            else
                            {
                                scheduleResponse( std::move( response ) );
                            }
                        }
                        break;

                    case RESPOND:

                        /*
                         * We are done
                         */

                        return nullptr;

                    default:

                        BL_ASSERT( false );
                }

                return om::copyAs< Task >( this );
            }
        };

        template
        <
            class STREAM
        >
        using HttpServerConnectionImpl = om::ObjectImpl< HttpServerConnection< STREAM > >;

        /********************************************************
         * The Server (acceptor)
         */

        template
        <
            typename STREAM,
            typename SERVERPOLICY = tasks::TcpServerPolicyVerbose
        >
        class HttpServerT:
            public tasks::TcpServerBase< STREAM, SERVERPOLICY >
        {
            BL_DECLARE_OBJECT_IMPL( HttpServerT )

        public:

            typedef tasks::TcpServerBase< STREAM, SERVERPOLICY >                                base_type;
            typedef typename STREAM::stream_ref                                                 stream_ref;

            const om::ObjPtr< ServerBackendProcessing >                                         m_backend;

            enum : long
            {
                /*
                 * The default inactivity timeout of a connection - a client which stops
                 * sending its request (or stops reading the response) for longer than this
                 * has its connection cancelled
                 */

                DEFAULT_CONNECTION_TIMEOUT_IN_SECONDS = 60L,
            };

        protected:

            time::time_duration                                                                m_connectionTimeout;

            HttpServerT(
                SAA_in      om::ObjPtr< ServerBackendProcessing >&&                             backend,
                SAA_in      const om::ObjPtr< tasks::TaskControlTokenRW >&                      controlToken,
                SAA_in      std::string&&                                                       host,
                SAA_in      const unsigned short                                                port,
                SAA_in      const std::string&                                                  privateKeyPem,
                SAA_in      const std::string&                                                  certificatePem
                )
                :
                base_type( controlToken, BL_PARAM_FWD( host ), port, privateKeyPem, certificatePem ),
                m_backend( BL_PARAM_FWD( backend ) ),
                m_connectionTimeout( time::seconds( DEFAULT_CONNECTION_TIMEOUT_IN_SECONDS ) )
            {
            }

            virtual om::ObjPtr< tasks::Task > createConnection( SAA_inout stream_ref&& connectedStream ) OVERRIDE
            {
                const auto connection = HttpServerConnectionImpl< STREAM >::createInstance(
                    om::copy( m_backend ),
                    BL_PARAM_FWD( connectedStream ),
                    cpp::copy( m_connectionTimeout )
                    );

                return om::qi< tasks::Task >( connection );
            }

            virtual std::uint64_t connectionMemoryFootprint() const NOEXCEPT OVERRIDE
            {
                /*
                 * A connection can hold a full request (the headers plus the content) and
                 * the response which is built out of it
                 */

                return Parser::g_maxHeadersSize + Parser::g_maxContentSize + ( 64U * 1024U );
            }

        public:

            /**
             * @brief Sets the inactivity timeout of the connections of this server
             *
             * A zero or special duration disables the timeout; it must be set before the
             * server task is scheduled
             */

            void setConnectionTimeout( SAA_in const time::time_duration& connectionTimeout ) NOEXCEPT
            {
                m_connectionTimeout = connectionTimeout;
            }

            const time::time_duration& getConnectionTimeout() const NOEXCEPT
            {
                return m_connectionTimeout;
            }
        };

        typedef om::ObjectImpl< HttpServerT< tasks::TcpSocketAsyncBase > >                                  HttpServer;
        typedef om::ObjectImpl< HttpServerT< tasks::TcpSocketAsyncBase, tasks::TcpServerPolicyQuiet > >     HttpServerQuiet;
        typedef om::ObjectImpl< HttpServerT< tasks::TcpSslSocketAsyncBase > >                               HttpSslServer;
        typedef om::ObjectImpl< HttpServerT< tasks::TcpSslSocketAsyncBase, tasks::TcpServerPolicyQuiet > >  HttpSslServerQuiet;

    } // httpserver

} // bl

#endif /* __BL_HTTPSERVER_HTTPSERVER_H_ */
