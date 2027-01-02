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

#ifndef __BL_TASKS_TCPBASETASKS_H_
#define __BL_TASKS_TCPBASETASKS_H_

#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/ExecutionQueueNotifyBase.h>
#include <baselib/tasks/ExecutionQueueImpl.h>
#include <baselib/tasks/TaskControlToken.h>
#include <baselib/tasks/TaskBase.h>
#include <baselib/tasks/TasksIncludes.h>

#include <atomic>
#include <vector>
#include <unordered_map>
#include <unordered_set>

namespace bl
{
    namespace tasks
    {
        using asio::ip::tcp;

        /******************************************************************************************
         * ================================== TcpSocketCommonBase =================================
         */

        /**
         * @brief TcpSocketCommonBase
         */

        template
        <
            typename E = void
        >
        class TcpSocketCommonBaseT :
            public cpp::noncopyable,
            public TaskBase
        {
            BL_DECLARE_OBJECT_IMPL( TcpSocketCommonBaseT )

        protected:

            typedef TcpSocketCommonBaseT< E >                                           this_type;
            typedef TaskBase                                                            base_type;

            typedef decltype( asio::transfer_all() )                                    completion_t;

            enum : long
            {
                SET_OPTION_RETRY_TIMEOUT_IN_MILLISECONDS = 500,
            };

            cpp::ScalarTypeIniter< bool >                                               m_isCloseStreamOnTaskFinish;

            /*
             * Written by two threads without a common lock: by whoever cancels the task, under the task lock, and by
             * the strand of a connection which closes itself ( initiateClose( ) ). Both write true
             */

            std::atomic< bool >                                                         m_wasSocketShutdownForcefully;

            /*
             * Why the task was cancelled, where whoever cancelled it has said so, for the failure of the task to
             * carry. Under the task lock, wherever it is used
             */

            std::exception_ptr                                                          m_cancelReason;

            TcpSocketCommonBaseT()
                :
                m_wasSocketShutdownForcefully( false )
            {
            }

            /**
             * @brief What a deadline does with its task: it cancels it, as requestCancelOrReissueInternal( ) does, and
             * the failure of the task has a TimeoutException with this text as its nested cause, unless it has a cause
             * already
             *
             * A deadline which comes on a task which somebody has cancelled before gives no reason, since that cancel
             * is not its own: it only issues it again. That does no harm where that cancel is still on its way, and
             * ends the task where it has landed between two steps of an operation and reaped nothing
             *
             * Called with the task lock held. So the reason can be set behind the cancel: the end of the task needs
             * the lock too
             */

            void cancelOnDeadlineInternal( SAA_in const std::string& message )
            {
                BL_LOG(
                    Logging::debug(),
                    BL_MSG()
                        << message
                    );

                const bool isOwnCancel = ! base_type::isCanceled();

                base_type::requestCancelOrReissueInternal();

                if( isOwnCancel )
                {
                    giveCancelReasonInternal(
                        std::make_exception_ptr( BL_EXCEPTION( TimeoutException(), message ) )
                        );
                }
            }

            /**
             * @brief Keeps the reason for a cancel, unless there is one already: the first one counts
             *
             * Called with the task lock held
             */

            void giveCancelReasonInternal( SAA_in const std::exception_ptr& reason ) NOEXCEPT
            {
                if( ! m_cancelReason )
                {
                    m_cancelReason = reason;
                }
            }

            /**
             * @brief Chains the reason for a cancel onto the failure which the cancel has produced
             *
             * ONLY FOR A CANCELLED TASK WHICH FAILED AND WAS GIVEN A REASON. The failure is the task's own, such as
             * the operation_aborted of the cancel with the endpoint in it, and it is kept: the reason goes on it as its
             * nested cause, in place, before TaskBase records it. So whoever reads exception( ) of the task is told
             * both. A failure which has a nested cause already keeps that one. A task which ended by itself before the
             * cancel came was never cancelled
             *
             * WITH ONE EXCEPTION: a task which failed by itself after its TLS handshake still shuts its TLS session
             * down, and a deadline or the pool's bound can come during that. The reason then goes onto the task's own
             * failure, where it reads as what happened on the way and not as the cause. The one of the deadline names
             * the shutdown
             *
             * IN PLACE IS WHAT REACHES THE RECORDED EXCEPTION, on every platform: where std::rethrow_exception( )
             * hands the catch a copy ( MSVC ), the copy shares boost::exception's error-info container with the
             * original by reference count, so the cause added here is what the recorded failure carries - the property
             * InputConnector.h's copyForTarget( ) relies on. It needs a container to share, and a failure which
             * reaches here already carries error info. And it is safe here only, where nobody has the failure yet
             *
             * Called with the task lock held
             */

            void chainCancelReasonInternal( SAA_in_opt const std::exception_ptr& eptr ) NOEXCEPT
            {
                if( ! eptr || ! m_cancelReason || ! base_type::isCanceled() )
                {
                    return;
                }

                try
                {
                    std::rethrow_exception( eptr );
                }
                catch( eh::exception& e )
                {
                    if( ! eh::get_error_info< eh::errinfo_nested_exception_ptr >( e ) )
                    {
                        e << eh::errinfo_nested_exception_ptr( m_cancelReason );
                    }
                }
                catch( std::exception& )
                {
                    /*
                     * A failure which carries no error info, so there is nothing to chain the reason to.
                     * The task still holds the failure and records it as it is
                     */
                }
            }

            std::size_t untilCanceledImpl(
                SAA_in                  completion_t                                    completionDefault,
                SAA_in                  const eh::error_code&                           ec,
                SAA_in                  const std::size_t                               bytesTransferred
                )
            {
                if( base_type::isCanceled() )
                {
                    /*
                     * Return zero to indicate the operation should be canceled
                     */

                    return 0U;
                }

                return completionDefault( ec, bytesTransferred );
            }

            typedef cpp::function
                <
                    std::size_t
                    (
                        SAA_in          const eh::error_code&                           ec,
                        SAA_in          const std::size_t                               bytesTransferred
                    )
                    NOEXCEPT
                >
                completion_handler_t;

            completion_handler_t untilCanceled()
            {
                return cpp::bind(
                    &this_type::untilCanceledImpl,
                    om::ObjPtrCopyable< this_type >::acquireRef( this ),
                    asio::transfer_all(),
                    asio::placeholders::error,
                    asio::placeholders::bytes_transferred
                    );
            }

            virtual auto onTaskStoppedNothrow(
                SAA_in_opt              const std::exception_ptr&                   eptrIn = nullptr,
                SAA_inout_opt           bool*                                       isExpectedException = nullptr
                ) NOEXCEPT
                -> std::exception_ptr OVERRIDE
            {
                std::exception_ptr eptr;

                BL_NOEXCEPT_BEGIN()

                chainCancelReasonInternal( eptrIn );

                eptr = base_type::onTaskStoppedNothrow( eptrIn, isExpectedException );

                if( base_type::isCanceled() && m_wasSocketShutdownForcefully )
                {
                    const auto exception = SystemException::create(
                        asio::error::operation_aborted,
                        BL_SYSTEM_ERROR_DEFAULT_MSG
                        );

                    if( eptr )
                    {
                        exception
                            << eh::errinfo_nested_exception_ptr( eptr );
                    }
                    else if( m_cancelReason )
                    {
                        exception
                            << eh::errinfo_nested_exception_ptr( m_cancelReason );
                    }

                    eptr  = std::make_exception_ptr( exception );

                    if( isExpectedException )
                    {
                        const auto& ec = exception.code();
                        *isExpectedException = this -> isExpectedException( eptr, exception, &ec );
                    }
                }

                /*
                 * The reason is of this run. A task which runs again begins without one
                 */

                m_cancelReason = nullptr;

                BL_NOEXCEPT_END()

                return eptr;
            }

        public:

            static bool isExpectedSocketException(
                SAA_in                  const bool                                      isCancelExpected,
                SAA_in_opt              const eh::error_code*                           ec
                ) NOEXCEPT
            {
                if( ec )
                {
                    if( isCancelExpected && asio::error::operation_aborted == *ec )
                    {
                        /*
                         * If the task was cancelled explicitly then
                         * asio::error::operation_aborted is normally expected
                         */

                        return true;
                    }

                    if( asio::error::eof == *ec )
                    {
                        /*
                         * EOF is an expected error condition which can occur on both sides
                         * if one of then decides to disconnect first, so it doesn't need
                         * to be reported normally
                         */

                        return true;
                    }

                    /*
                     * Some exceptions are very common and 100% expected due to the client
                     * closing the sockets or some other expected situations (e.g. timed out)
                     *
                     * This is always handled and does not need to be dumped in the server
                     * logs as the exceptions will happen often and are expected
                     */

                    if(
                        eh::isErrorCondition( eh::errc::not_connected, *ec ) ||
                        eh::isErrorCondition( eh::errc::connection_aborted, *ec ) ||
                        eh::isErrorCondition( eh::errc::connection_reset, *ec ) ||
                        eh::isErrorCondition( eh::errc::connection_already_in_progress, *ec ) ||
                        eh::isErrorCondition( eh::errc::connection_refused, *ec ) ||
                        eh::isErrorCondition( eh::errc::broken_pipe, *ec ) ||
                        eh::isErrorCondition( eh::errc::timed_out, *ec ) ||
                        eh::isErrorCondition( eh::errc::host_unreachable, *ec )
                        )
                    {
                        return true;
                    }

                    if( os::onWindows() )
                    {
                        /*
                         * On Windows the error codes above are different and we need to handle these separately
                         *
                         * The values for the WSA* error codes are from here:
                         * http://msdn.microsoft.com/en-us/library/windows/desktop/ms740668%28v=vs.85%29.aspx
                         */

                        const int errorValueWsaENOTCONN = 10057;
                        const int errorValueWsaECONNABORTED = 10053;
                        const int errorValueWsaECONNRESET = 10054;
                        const int errorValueWsaEALREADY = 10037;
                        const int errorValueWsaECONNREFUSED = 10061;
                        const int errorValueWsaETIMEDOUT = 10060;
                        const int errorValueWsaEHOSTUNREACH = 10065;

                        if(
                            eh::error_code( errorValueWsaENOTCONN, eh::system_category() ) == *ec ||
                            eh::error_code( errorValueWsaECONNABORTED, eh::system_category() ) == *ec ||
                            eh::error_code( errorValueWsaECONNRESET, eh::system_category() ) == *ec ||
                            eh::error_code( errorValueWsaEALREADY, eh::system_category() ) == *ec ||
                            eh::error_code( errorValueWsaECONNREFUSED, eh::system_category() ) == *ec ||
                            eh::error_code( errorValueWsaETIMEDOUT, eh::system_category() ) == *ec ||
                            eh::error_code( errorValueWsaEHOSTUNREACH, eh::system_category() ) == *ec
                            )
                        {
                            return true;
                        }
                    }
                }

                return false;
            }

            /**
             * @brief Cancels what runs on the socket. Where the system refuses that, the log has a line at level error,
             * and the answer is false. The task goes on then, since it may still end by itself. Only Windows can refuse
             * a cancel. Decided by the maintainer on 2027-01-01 (D5 of
             * notes/plans/http2-branch-review-implementation-plan.md)
             */

            template
            <
                typename T
            >
            static bool tryCancel( SAA_inout T& socket ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                if( ! socket.is_open() )
                {
                    /*
                     * Nothing runs on it, and asio would answer bad_descriptor
                     */

                    return true;
                }

                eh::error_code ec;

                socket.cancel( ec );

                if( ! ec )
                {
                    return true;
                }

                BL_LOG(
                    Logging::error(),
                    BL_MSG()
                        << "The cancel of a socket was refused, so what runs on it may go on waiting: "
                        << eh::errorCodeToString( ec )
                        << " "
                        << str::quoteString( ec.message() )
                    );

                BL_NOEXCEPT_END()

                return false;
            }

            template
            <
                typename T
            >
            static void shutdownSocket(
                SAA_inout                   T&                              socket,
                SAA_in_opt                  const bool                      force = false
                ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                if( ! socket.is_open() )
                {
                    return;
                }

                const auto checkSocketError = []( SAA_in const eh::error_code& ec ) -> void
                {
                    if( ! ec )
                    {
                        return;
                    }

                    bool isBadSocket = false;

                    if( eh::isErrorCondition( eh::errc::bad_file_descriptor, ec ) )
                    {
                        isBadSocket = true;
                    }
                    else if( os::onWindows() )
                    {
                        /*
                         * On Windows the error codes above are different and we need to handle these separately
                         *
                         * The values for the WSA* error codes are from here:
                         * http://msdn.microsoft.com/en-us/library/windows/desktop/ms740668%28v=vs.85%29.aspx
                         */

                        const int errorValueWsaEBADF = 10009;

                        if( eh::error_code( errorValueWsaEBADF, eh::system_category() ) == ec )
                        {
                            isBadSocket = true;
                        }
                    }

                    if( isBadSocket )
                    {
                        BL_RIP_MSG( "Fatal error (bad_file_descriptor) during socket shutdown" );
                    }
                    else
                    {
                        if( ! isExpectedSocketException( false /* isCancelExpected */, &ec ) )
                        {
                            BL_LOG(
                                Logging::debug(),
                                BL_MSG()
                                    << "Non-fatal error during socket shutdown: "
                                    << eh::errorCodeToString( ec )
                                    << " "
                                    << str::quoteString( ec.message() )
                                );
                        }
                    }
                };

                /*
                 * shutdown() will prevent new read/write requests
                 * and cancel() will stop existing such requests
                 */

                /*
                 * FORCE DOES NOT WRITE THE LINGER OPTION, AND MUST NOT. It used to set
                 * linger( false, 0 ) here. asio records a linger the application sets in the
                 * socket's own state byte, which every operation reads as it is built, so on the
                 * plain policies - which cancel from whichever thread asks - the write raced an
                 * operation an I/O thread was starting on the same socket: ThreadSanitizer caught a
                 * TLS handshake's next read doing exactly that (row I13 of
                 * notes/plans/issues/astra-remediation-owed-work.md). It bought nothing: linger is
                 * off by default, the acceptor below sets it off explicitly, and asio consults the
                 * option it recorded only when a socket is destroyed. What is left touches no socket
                 * state - shutdown( ) and cancel( ) read the descriptor - and a linger the socket's
                 * owner set is left as it was
                 */

                BL_UNUSED( force );

                {
                    /*
                     * shutdown_send and NOT shutdown_both, because shutting down the RECEIVE side
                     * makes this an abortive close which destroys data we have already delivered
                     * to the peer
                     *
                     * Windows resets the connection if anything arrives after the receive side is
                     * shut down, and a reset DISCARDS the peer's unread receive buffer - including
                     * whatever we sent it moments earlier. Measured with
                     * PeerCloseErrorCodes_* in utf_baselib_http2, on win-x64, with the peer torn
                     * down through this very function:
                     *
                     *     shutdown_both   the reader saw 10054 / 10053 and 0 of 16384 bytes
                     *     shutdown_send   the reader saw eof and 16384 of 16384 bytes
                     *
                     * So a server which answered and then ended its task could have its response
                     * thrown away by its own teardown, and the client would report success because
                     * a reset after a complete exchange is indistinguishable from a peer close.
                     * That is what H2Driver_OpeningWriteIsOneWriteTests caught on the slowest
                     * combination in the matrix - status( ) was 0 where 204 had been sent - and it
                     * is why the WSAECONNRESET and WSAECONNABORTED rows exist in net:: at all
                     *
                     * FIN still goes out, so the peer still sees an orderly end of stream; what is
                     * given up is refusing data after this point, which nothing here wanted - the
                     * cancel below stops the reads, and anything that arrives is simply dropped
                     * when the socket closes
                     *
                     * This NARROWS the window rather than closing it: our own close( ) with unread
                     * data can still reset, and a peer which is slow to read could in principle
                     * lose something that way. It cannot happen for data which preceded our FIN,
                     * which is the case that was losing responses
                     *
                     * AND A SECOND ROUTE, THROUGH THE PEER, IS NOT NARROWED AT ALL. Once our socket
                     * is closed, a segment the peer still sends - an HTTP/2 client's SETTINGS ACK -
                     * is answered with a reset, and on Windows that reset discards what the peer
                     * has not read yet, data which preceded our FIN included: measured, and the
                     * same status( ) of 0 in H2Driver_OpeningWriteIsOneWriteTests on x86 under
                     * load. Only a lingering close - reading until the peer's own end - closes it.
                     * The utests' HTTP/2 test peer does that now; this teardown does not, which is
                     * row W17 of notes/plans/issues/astra-remediation-owed-work.md
                     */

                    eh::error_code ec;
                    socket.shutdown( tcp::socket::shutdown_send, ec );
                    checkSocketError( ec );
                }

                ( void ) tryCancel( socket );

                BL_NOEXCEPT_END()
            }

            template
            <
                typename STREAM
            >
            static bool tryConfigureConnectedStream( SAA_inout STREAM& stream )
            {
                return utils::tryCatchLog< bool, eh::system_error >(
                    "tcp::socket::set_option failed with an exception",
                    [ & ]() -> bool
                    {
                        utils::retryOnError< eh::system_error >(
                            [ & ]() -> void
                            {
                                /*
                                 * Disable Nagle's algorithm which buffers small packages before sending
                                 * them over the network. We want to avoid potential delays introduced by the
                                 * algorithm as in general the code doesn't send small packages frequently.
                                 * Also the introduced delay could break handshake in case SSL is used.
                                 */

                                stream.lowest_layer().set_option( tcp::no_delay( true ) );

                                /*
                                 * In some cases connections may be held idle for a longer period of time and
                                 * we want to ensure that they won't be discarded without having to rely
                                 * on how the kernel is configured by default
                                 *
                                 * Not being able to set the keep-alive option is not considered a fatal
                                 * issue since it might fail in a number of expected cases
                                 *
                                 * Also note that occasionally we encounter some weird one-off failures
                                 * with invalid parameter which seem to be timing-related and somewhat
                                 * transient, so to avoid these errors we will do several retries
                                 */

                                stream.lowest_layer().set_option( tcp::socket::keep_alive( true ) );
                            },
                            5U /* retryCount */,
                            time::milliseconds( SET_OPTION_RETRY_TIMEOUT_IN_MILLISECONDS ) /* retryTimeout */
                            );

                            return true;
                    },
                    [ & ]() -> bool
                    {
                        return false;
                    },
                    utils::LogFlags::DEBUG_ONLY
                    );
            }

            bool isCloseStreamOnTaskFinish() const NOEXCEPT
            {
                return m_isCloseStreamOnTaskFinish;
            }

            void isCloseStreamOnTaskFinish( SAA_in const bool isCloseStreamOnTaskFinish ) NOEXCEPT
            {
                m_isCloseStreamOnTaskFinish = isCloseStreamOnTaskFinish;
            }

            bool wasSocketShutdownForcefully() const NOEXCEPT
            {
                return m_wasSocketShutdownForcefully;
            }
        };

        typedef TcpSocketCommonBaseT<> TcpSocketCommonBase;

        /******************************************************************************************
         * ================================== TcpSocketAsyncBase ==================================
         */

        /**
         * @brief TcpSocketAsyncBase
         */

        template
        <
            typename E = void
        >
        class TcpSocketAsyncBaseT :
            public TcpSocketCommonBase
        {
            BL_CTR_DEFAULT( TcpSocketAsyncBaseT, protected )
            BL_DECLARE_OBJECT_IMPL( TcpSocketAsyncBaseT )

        public:

            using TcpSocketCommonBase::m_isCloseStreamOnTaskFinish;

            typedef TcpSocketCommonBase                                                 base_type;

            typedef tcp::socket                                                         socket_t;
            typedef tcp::socket                                                         stream_t;
            typedef cpp::SafeUniquePtr< socket_t >                                      socket_ref;
            typedef cpp::SafeUniquePtr< stream_t >                                      stream_ref;

            enum : bool
            {
                isProtocolHandshakeNeeded = false
            };

        private:

            socket_ref                                                                  m_socket;

        protected:

            /*
             * The following functions below are the static interface:
             *
             * isProtocolHandshakeNeeded: public bool const as it is used in template class specialization
             * resetStreamState() NOEXCEPT
             * isChannelOpen() const NOEXCEPT
             * isSocketCreated() const NOEXCEPT
             * ensureChannelIsOpen() const
             * initServerContext( ... )
             * createSocket( ... )
             * getSocket() NOEXCEPT
             * getStream() NOEXCEPT
             * beginProtocolHandshake( ... )
             * isProtocolHandshakeRetryableError( const std::exception_ptr& ) NOEXCEPT
             * isStreamTruncationError( const eh::error_code& errorCode )
             * scheduleProtocolOperations( const std::shared_ptr< ExecutionQueue >& )
             */

            void resetStreamState() NOEXCEPT
            {
                m_socket.reset();
            }

            bool isChannelOpen() const NOEXCEPT
            {
                return m_socket && m_socket -> is_open();
            }

            bool isSocketCreated() const NOEXCEPT
            {
                return nullptr != m_socket;
            }

            void ensureChannelIsOpen() const
            {
                BL_CHK(
                    false,
                    isChannelOpen(),
                    BL_MSG()
                        << "Socket was closed unexpectedly"
                    );
            }

            void initServerContext(
                SAA_in          const std::string&                                  privateKeyPem,
                SAA_in          const std::string&                                  certificatePem
                )
            {
                BL_UNUSED( privateKeyPem );
                BL_UNUSED( certificatePem );

                /*
                 * No specific server context required for non-secure connection
                 */
            }

            void createSocket(
                SAA_inout       asio::io_service&                                   aioService,
                SAA_in          const std::string&                                  hostName,
                SAA_in          const std::string&                                  serviceName
                )
            {
                BL_UNUSED( hostName );
                BL_UNUSED( serviceName );

                m_socket.reset( new tcp::socket( aioService ) );
            }

            socket_t& getSocket() const NOEXCEPT
            {
                BL_ASSERT( m_socket );

                return *m_socket;
            }

            stream_t& getStream() NOEXCEPT
            {
                BL_ASSERT( m_socket );

                return *m_socket;
            }

            bool beginProtocolHandshake( SAA_in const cpp::bool_callback_t& continueCallback )
            {
                /*
                 * There is no protocol handshake here - we simply invoke the continuation callback
                 */

                return continueCallback();
            }

            bool isProtocolHandshakeRetryableError( SAA_in const std::exception_ptr& eptr )
            {
                BL_UNUSED( eptr );

                return false;
            }

            bool isStreamTruncationError( const eh::error_code& errorCode ) NOEXCEPT
            {
                BL_UNUSED( errorCode );

                return false;
            }

            void scheduleProtocolOperations( SAA_in const std::shared_ptr< ExecutionQueue >& eq )
            {
                BL_UNUSED( eq );

                BL_THROW(
                    UnexpectedException(),
                    BL_MSG()
                        << "TcpSocketAsyncBase::scheduleProtocolOperations( ... ) is not supported"
                    );
            }

            virtual void cancelTask() OVERRIDE
            {
                if( isChannelOpen() )
                {
                    TcpSocketCommonBase::shutdownSocket( *m_socket, true /* force */ );

                    base_type::m_wasSocketShutdownForcefully = true;
                }
            }

            virtual ThreadPoolId getThreadPoolId() const NOEXCEPT OVERRIDE
            {
                /*
                 * By default all TCP tasks use the I/O only thread pool
                 */

                return ThreadPoolId::NonBlocking;
            }


            /**
             * @brief To be called when the stream is about to change
             *
             * This allows the derived class to reset session state associated with the stream
             */

            virtual void onStreamChanging( SAA_in const stream_ref& /* streamNew */ ) NOEXCEPT
            {
                /*
                 * NOP by default
                 */
            }

            virtual auto onTaskStoppedNothrow(
                SAA_in_opt              const std::exception_ptr&                   eptrIn = nullptr,
                SAA_inout_opt           bool*                                       isExpectedException = nullptr
                ) NOEXCEPT
                -> std::exception_ptr OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                if( m_isCloseStreamOnTaskFinish && m_socket )
                {
                    TcpSocketCommonBase::shutdownSocket( getSocket() );
                }

                BL_NOEXCEPT_END()

                return base_type::onTaskStoppedNothrow( eptrIn, isExpectedException );
            }

        public:

            std::string safeRemoteEndpointId() const
            {
                return net::safeRemoteEndpointId( *m_socket );
            }

            /**
             * @brief Same as safeRemoteEndpointId() above, but it never retries and never blocks
             */

            std::string remoteEndpointIdNoWait() const
            {
                if( ! m_socket )
                {
                    return "<unknown>";
                }

                return net::remoteEndpointIdNoWait( *m_socket );
            }

            void attachStream( SAA_in stream_ref&& stream ) NOEXCEPT
            {
                onStreamChanging( stream );

                m_socket = BL_PARAM_FWD( stream );
            }

            stream_ref detachStream() NOEXCEPT
            {
                onStreamChanging( nullptr );

                return std::move( m_socket );
            }

            void chkToCloseSocket()
            {
                if( isChannelOpen() )
                {
                    TcpSocketCommonBase::shutdownSocket( getSocket() );
                }
            }

            bool hasHandshakeCompletedSuccessfully() const NOEXCEPT
            {
                return false;
            }

            bool hasShutdownCompletedSuccessfully() const NOEXCEPT
            {
                return false;
            }

            bool isShutdownNeeded() const NOEXCEPT
            {
                return false;
            }

            static bool isExpectedProtocolException(
                SAA_in                  const std::exception_ptr&                       eptr,
                SAA_in                  const std::exception&                           exception,
                SAA_in_opt              const eh::error_code*                           ec
                ) NOEXCEPT
            {
                BL_UNUSED( eptr );
                BL_UNUSED( exception );
                BL_UNUSED( ec );

                return false;
            }
        };

        typedef TcpSocketAsyncBaseT<> TcpSocketAsyncBase;

        /******************************************************************************************
         * ============================= TcpConnectionEstablisherBase =============================
         */

        /**
         * @brief TcpConnectionEstablisherBase class
         */

        template
        <
            typename STREAM
        >
        class TcpConnectionEstablisherBase :
            public STREAM
        {
            BL_DECLARE_OBJECT_IMPL( TcpConnectionEstablisherBase )

        protected:

            typedef STREAM                                                              base_type;
            typedef TcpConnectionEstablisherBase< STREAM >                              this_type;
            typedef asio::ip::tcp_resolver                                              tcp_resolver_type;

            tcp_resolver_type::query                                                    m_query;
            cpp::SafeUniquePtr< tcp_resolver_type >                                     m_resolver;
            tcp_resolver_type::endpoint_type                                            m_endpoint;

            TcpConnectionEstablisherBase(
                SAA_in                              std::string&&                       host,
                SAA_in                              const unsigned short                port
                )
                :
                m_query(
                    host,
                    std::to_string( port ) /* not a lexical_cast, which groups digits as the global locale does */,
                    asio::ip::resolver_query_base::all_matching
                    )
            {
            }

            virtual void enhanceException( SAA_in eh::exception& exception ) const OVERRIDE
            {
                base_type::enhanceException( exception );

                exception << eh::errinfo_host_name( m_query.host_name() );
                exception << eh::errinfo_service_name( m_query.service_name() );
                exception << eh::errinfo_endpoint_address( m_endpoint.address().to_string() );
                exception << eh::errinfo_endpoint_port( m_endpoint.port() );
            }

            virtual void cancelTask() OVERRIDE
            {
                if( m_resolver )
                {
                    m_resolver -> cancel();
                }

                base_type::cancelTask();
            }

            static auto getEndpoint( SAA_in tcp_resolver_type::iterator endpoints ) -> decltype( endpoints -> endpoint() )
            {
                const decltype( endpoints ) end;
                BL_ASSERT( end != endpoints );

                return endpoints -> endpoint();
            }

            void onResolved(
                SAA_in                  const eh::error_code&                           ec,
                SAA_in                  tcp_resolver_type::iterator                     endpoints
                ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN_CHK_EC()

                /*
                 * Note: If resolve has succeeded we still need to check if the task was
                 * cancelled because if the task was cancelled, but the cancellation was
                 * not fast enough and the resolve has succeeded already then we still do
                 * not want to potentially continue the task by invoking
                 * continueAfterResolved since from user's perspective the async_resolve
                 * / async_connect (or alternatively async_resolve / async_accept if the
                 * derived class is acceptor) is considered a single transaction / task
                 * and if the task was cancelled the user is expecting it to terminate as
                 * soon as possible
                 *
                 * If we don't do this then if someone calls requestCancel() on an acceptor
                 * task and waits for it to terminate it may never terminate and cause a hang
                 * (as the acceptor will continue accepting and there won't be way to cancel
                 * it since it was already marked as cancelled and thus cancelTask() will
                 * never be called to trigger the cancellation)
                 */

                if( base_type::isCanceled() )
                {
                    BL_THROW_EC( asio::error::operation_aborted, BL_SYSTEM_ERROR_DEFAULT_MSG );
                }

                m_endpoint = getEndpoint( endpoints );

                BL_LOG(
                    Logging::trace(),
                    BL_MSG()
                        << "Endpoint resolved: [ host_name='"
                        << m_query.host_name()
                        << "', endpoint_address: '"
                        << net::formatEndpointId( m_endpoint )
                        << "' ]"
                    );

                if( continueAfterResolved( endpoints ) )
                {
                    /*
                     * If connection establishing has commenced we must
                     * return to ensure we don't mark the ask as completed
                     */

                    return;
                }

                BL_TASKS_HANDLER_END()
            }

            void startConnectionEstablishingInternal()
            {
                BL_CHK(
                    false,
                    nullptr == m_resolver,
                    BL_MSG()
                        << "Connection establisher task can be executed only once"
                    );

                /*
                 * We need to initialize the resolver and do async_resolve first
                 *
                 * All TCP tasks should always be scheduled on the I/O thread pool
                 */

                const auto threadPool = ThreadPoolDefault::getDefault( base_type::getThreadPoolId() );
                BL_ASSERT( threadPool );

                m_resolver.reset( new tcp_resolver_type( threadPool -> aioService() ) );

                m_resolver -> async_resolve(
                    m_query,
                    cpp::bind(
                        &this_type::onResolved,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        asio::placeholders::error,
                        asio::placeholders::iterator
                        )
                    );
            }

            virtual void scheduleTask( SAA_in const std::shared_ptr< ExecutionQueue >& eq ) OVERRIDE
            {
                BL_ASSERT( eq );
                BL_UNUSED( eq );

                startConnectionEstablishingInternal();
            }

            /**
             * @brief This will commence establishing the connection in the derived class -
             * either via async_connect or via async_accept call
             */

            virtual bool continueAfterResolved( SAA_in tcp_resolver_type::iterator /* endpoints */ )
            {
                return false;
            }
        };

        /******************************************************************************************
         * =========================== TcpConnectionEstablisherAcceptor ===========================
         */

        /**
         * @brief TcpConnectionEstablisherAcceptor class
         */

        template
        <
            typename STREAM
        >
        class TcpConnectionEstablisherAcceptor :
            public TcpConnectionEstablisherBase< STREAM >
        {
            BL_DECLARE_OBJECT_IMPL( TcpConnectionEstablisherAcceptor )

        protected:

            typedef TcpConnectionEstablisherBase< STREAM >                              base_type;
            typedef TcpConnectionEstablisherAcceptor< STREAM >                          this_type;
            typedef typename STREAM::stream_ref                                         stream_ref;
            typedef typename base_type::tcp_resolver_type                               tcp_resolver_type;

            enum : long
            {
                /*
                 * How long to wait before the accept operation is re-armed after a
                 * transient failure (e.g. the process has run out of descriptors)
                 */

                ACCEPT_BACK_OFF_IN_MILLISECONDS = 250L,
            };

            cpp::SafeUniquePtr< tcp::acceptor >                                         m_acceptor;
            tcp::endpoint                                                               m_localEndpoint;
            eh::error_code                                                              m_errorCode;
            cpp::SafeUniquePtr< asio::deadline_timer >                                  m_acceptBackOffTimer;

            TcpConnectionEstablisherAcceptor(
                SAA_in                              std::string&&                       host,
                SAA_in                              const unsigned short                port
                )
                :
                base_type( std::forward< std::string >( host ), port )
            {
                TaskBase::m_name = "success:TcpTask_Acceptor";
            }

            virtual auto onTaskStoppedNothrow(
                SAA_in_opt              const std::exception_ptr&                   eptrIn = nullptr,
                SAA_inout_opt           bool*                                       isExpectedException = nullptr
                ) NOEXCEPT
                -> std::exception_ptr OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                if( base_type::isSocketCreated() )
                {
                    TcpSocketCommonBase::shutdownSocket( base_type::getSocket() );
                }

                m_acceptor.reset();
                m_acceptBackOffTimer.reset();

                BL_NOEXCEPT_END()

                return base_type::onTaskStoppedNothrow( eptrIn, isExpectedException );
            }

            void startAccept()
            {
                BL_ASSERT( m_acceptor );

                /*
                 * All TCP tasks should always be scheduled on the I/O thread pool
                 */

                const auto threadPool = ThreadPoolDefault::getDefault( base_type::getThreadPoolId() );
                BL_ASSERT( threadPool );

                base_type::createSocket(
                    threadPool -> aioService(),
                    base_type::m_query.host_name(),
                    base_type::m_query.service_name()
                    );

                m_acceptor -> async_accept(
                    base_type::getSocket(),
                    cpp::bind(
                        &this_type::onConnectionAccepted,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        asio::placeholders::error
                        )
                    );
            }

            /**
             * @brief This will allow the derived class to continue the shutdown
             * process after the acceptor has stopped accepting connections
             * (e.g. shutdown outstanding connections, etc)
             */

            virtual bool continueAfterStoppedAccepting()
            {
                return false;
            }

            virtual void processIncomingConnection( SAA_inout stream_ref&& /* connectedStream */ )
            {
                /*
                 * NOP; to be overridden in the derived class
                 */
            }

            /**
             * @brief Re-arms the accept operation after a short back-off
             *
             * A transient accept failure (e.g. the process running out of descriptors) must
             * never take the server down; the back-off is there so an error which persists
             * doesn't turn into a busy loop
             */

            void scheduleAcceptAfterBackOff()
            {
                if( ! m_acceptBackOffTimer )
                {
                    const auto threadPool = ThreadPoolDefault::getDefault( base_type::getThreadPoolId() );
                    BL_ASSERT( threadPool );

                    m_acceptBackOffTimer.reset(
                        new asio::deadline_timer( threadPool -> aioService() )
                        );
                }

                m_acceptBackOffTimer -> expires_from_now(
                    time::milliseconds( ACCEPT_BACK_OFF_IN_MILLISECONDS )
                    );

                m_acceptBackOffTimer -> async_wait(
                    cpp::bind(
                        &this_type::onAcceptBackOffExpired,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        asio::placeholders::error
                        )
                    );
            }

            void onAcceptBackOffExpired( SAA_in const eh::error_code& ec ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN_CHK_EC()

                startAccept();

                BL_TASKS_HANDLER_END_NOTREADY()
            }

            void onConnectionAccepted( SAA_in const eh::error_code& ec ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN()

                BL_ASSERT( m_acceptor );

                /*
                 * Note that the state of the peer socket must not be part of the shutdown
                 * decision below - asio only assigns the peer socket on a successful accept,
                 * so it is closed on *every* accept failure, including the transient ones
                 */

                const bool isAcceptorClosed = ! m_acceptor -> is_open();

                if( ec && asio::error::operation_aborted != ec )
                {
                    BL_LOG_MULTILINE(
                        Logging::debug(),
                        BL_MSG()
                            << "Error while accepting connections in task '"
                            << TaskBase::m_name
                            << "'\n[error_code] = "
                            << ec.value()
                            << "\n[error_code_message] = "
                            << ec.message()
                            << "\n[category_name] = "
                            << ec.category().name()
                            << "\n"
                        );

                    m_errorCode = ec;
                }

                /*
                 * Note: It is very important to check for base_type::isCanceled() here as
                 * the acceptor is cancelled externally, but the request cancel happened
                 * to be called while we were not waiting on async_accept then the
                 * onConnectionAccepted( ... ) callback will be called without the
                 * asio::error::operation_aborted error code (and without the socket or
                 * the acceptor being closed) which is the state that is expected to
                 * initiate the shutdown process
                 */

                if(
                    ! base_type::isCanceled() &&
                    asio::error::operation_aborted != ec &&
                    ! isAcceptorClosed &&
                    ec
                    )
                {
                    /*
                     * A transient failure of the accept operation itself (the peer socket was
                     * never assigned) - the error was logged above; back off shortly and then
                     * continue accepting connections
                     */

                    m_errorCode = eh::error_code();

                    scheduleAcceptAfterBackOff();

                    return;
                }

                if(
                    base_type::isCanceled() ||
                    asio::error::operation_aborted == ec ||
                    isAcceptorClosed
                    )
                {
                    /*
                     * The acceptor stopped accepting connections or either the acceptor or the
                     * socket was closed (likely because cancel was requested)
                     */

                    if( continueAfterStoppedAccepting() )
                    {
                        /*
                         * Close the acceptor, so we no longer listen on the port and confuse
                         * clients while waiting for connections to be canceled
                         */

                        m_acceptor.reset();

                        return;
                    }

                    /*
                     * No further cancellation / shutdown processing
                     * is necessary. The task is done.
                     */

                    BL_LOG(
                        Logging::debug(),
                        BL_MSG()
                            << "Stopped accepting connections at the following endpoint: "
                            << net::formatEndpointId( m_localEndpoint )
                        );

                    BL_TASKS_HANDLER_CHK_EC( m_errorCode );
                }
                else
                {
                    /*
                     * We don't want failures when establishing individual connections to take down
                     * the server, so we catch and dump the exception here, but we continue accepting
                     * connections
                     */

                    utils::tryCatchLog(
                        "Failed to establish a connection with endpoint; exception details",
                        [ & ]() -> void
                        {
                            processIncomingConnection( base_type::detachStream() );
                        }
                        );

                    /*
                     * Continue accepting incoming connections
                     */

                    startAccept();

                    return;
                }

                BL_TASKS_HANDLER_END()
            }

            virtual void cancelTask() OVERRIDE
            {
                if( m_acceptor && ! TcpSocketCommonBase::tryCancel( *m_acceptor ) )
                {
                    /*
                     * A close ends what runs on it on every platform, and the handle is gone whatever the code says.
                     * It is safe here, since each use of the acceptor is under the lock of the task, and the server
                     * closes it a moment later in any case. That is not so for the socket of a connection, which is
                     * why nobody else does this (P27 of notes/plans/http2-branch-review-implementation-plan.md)
                     */

                    eh::error_code ec;

                    m_acceptor -> close( ec );
                }

                if( m_acceptBackOffTimer )
                {
                    m_acceptBackOffTimer -> cancel();
                }

                base_type::cancelTask();
            }

            virtual void scheduleTask( SAA_in const std::shared_ptr< ExecutionQueue >& eq ) OVERRIDE
            {
                if( m_acceptor )
                {
                    /*
                     * Acceptor is ready; just continue accepting connections
                     */

                    startAccept();

                    return;
                }

                /*
                 * If we're here that means the acceptor needs to be resolved and
                 * initialized via the base class implementation of scheduleTask()
                 */

                base_type::scheduleTask( eq );
            }

            virtual bool continueAfterResolved( SAA_in typename tcp_resolver_type::iterator endpoints ) OVERRIDE
            {
                BL_ASSERT( ! m_acceptor );

                /*
                 * All TCP tasks should always be scheduled on the I/O thread pool
                 */

                const auto threadPool = ThreadPoolDefault::getDefault( base_type::getThreadPoolId() );
                BL_ASSERT( threadPool );

                m_acceptor.reset( new tcp::acceptor( threadPool -> aioService() ) );

                const auto endpoint = base_type::getEndpoint( endpoints );

                /*
                 * Open the acceptor with the option to reuse the address (i.e. SO_REUSEADDR)
                 *
                 * The linger option is set to disabled (l_onoff = 0), which is the default
                 * graceful close: close() returns at once and the stack completes the shutdown
                 * in the background. This is not the abortive close - that would be
                 * linger( true, 0 ) and it would reset the peer. On Windows the accepted sockets
                 * inherit this setting from the acceptor
                 */

                m_acceptor -> open( endpoint.protocol() );
                m_acceptor -> set_option( tcp::acceptor::reuse_address( true ) );
                m_acceptor -> set_option( asio::socket_base::linger( false, 0 ) );
                m_acceptor -> bind( endpoint );
                m_acceptor -> listen();

                /*
                 * We're ready to start accepting connections now (async)
                 */

                m_localEndpoint = endpoint;

                BL_LOG(
                    Logging::debug(),
                    BL_MSG()
                        << "Begin accepting connections at the following endpoint: "
                        << net::formatEndpointId( m_localEndpoint )
                    );

                /*
                 * Just dump the alternative endpoints returned by
                 * resolve for this query
                 */

                ++endpoints;

                const decltype( endpoints ) end;

                while( end != endpoints )
                {
                    const auto altEndpoint = endpoints -> endpoint();

                    BL_LOG(
                        Logging::debug(),
                        BL_MSG()
                            << "Acceptor: alternative endpoint: "
                            << net::formatEndpointId( altEndpoint )
                        );

                    ++endpoints;
                }

                startAccept();

                return true;
            }
        };

        /******************************************************************************************
         * =========================== TcpConnectionEstablisherConnector ==========================
         */

        /**
         * @brief TcpConnectionEstablisherConnector class
         */

        template
        <
            typename STREAM
        >
        class TcpConnectionEstablisherConnector :
            public TcpConnectionEstablisherBase< STREAM >
        {
            BL_DECLARE_OBJECT_IMPL( TcpConnectionEstablisherConnector )

        protected:

            enum : std::size_t
            {
                MAX_RETRY_COUNT = 5,
            };

            typedef TcpConnectionEstablisherBase< STREAM >                              base_type;
            typedef TcpConnectionEstablisherConnector< STREAM >                         this_type;
            typedef typename base_type::tcp_resolver_type                               tcp_resolver_type;

            cpp::ScalarTypeIniter< std::size_t >                                        m_maxRetryCount;
            cpp::ScalarTypeIniter< std::size_t >                                        m_retries;
            cpp::ScalarTypeIniter< bool >                                               m_isSocketConnected;

            TcpConnectionEstablisherConnector(
                SAA_in                              std::string&&                       host,
                SAA_in                              const unsigned short                port,
                SAA_in                              const bool                          logExceptions = true
                )
                :
                base_type( BL_PARAM_FWD( host ), port ),
                m_maxRetryCount( MAX_RETRY_COUNT )
            {
                if( logExceptions )
                {
                    /*
                     * Setting task name will cause exceptions to be logged (see TaskBase::notifyReady)
                     */

                    TaskBase::m_name = "TcpTask_Connector";
                }
            }

            /**
             * @brief This will commence the async operations on the socket (if any)
             */

            virtual bool continueAfterConnected()
            {
                return false;
            }

            /**
             * @brief Starts the protocol handshake; this is the continuation the pre-handshake
             * stage below is given
             */

            bool continueAfterPreHandshakeStage()
            {
                return base_type::beginProtocolHandshake(
                    cpp::bind(
                        &this_type::continueAfterConnected,
                        om::ObjPtrCopyable< this_type >::acquireRef( this )
                        )
                    );
            }

            /**
             * @brief A stage which runs after the connection is established and before the
             * protocol handshake begins - e.g. a tunnel negotiated in cleartext on the lowest
             * layer of the stream
             *
             * There is no such stage by default and the continuation callback is simply invoked,
             * which makes the default behavior preserving: the handshake is started synchronously,
             * from the same connect handler and under the same lock, exactly as it was before this
             * hook existed
             *
             * An override returns true if it has started async operations, and must then invoke
             * the continuation callback later from its own handler - inside the task handler
             * macros, the way TcpSslSocketAsyncBase::onHandshakeCompleted does; if it completes
             * synchronously it returns the continuation's result. It fails the stage by throwing,
             * which fails the task before any handshake is attempted
             *
             * The continuation holds a reference to this task, so an override which keeps it
             * across an async operation must release it when the task stops, or the two are a
             * reference cycle and neither is ever destroyed. The same goes for any async object
             * the stage owns, which it must also cancel from cancelTask() - the base only knows
             * about the socket, and a stage with no socket I/O in flight would otherwise never
             * be woken by a cancel
             *
             * Note that scheduleTaskFinishContinuation below restarts the whole resolve and
             * connect transaction on a retryable handshake error, so the stage runs once per
             * attempt and must carry no state from one attempt to the next
             */

            virtual bool beginPreHandshakeStage( SAA_in const cpp::bool_callback_t& continueCallback )
            {
                return continueCallback();
            }

            /**
             * @brief Connects the socket to the resolved endpoints one at a time, in the resolver's
             * order - the loop asio::async_connect( ) runs over a range, with each attempt
             * completing in onConnectionEstablished( ) below
             *
             * NOT asio::async_connect( ). Between two attempts its iterator_connect_op closes the
             * socket and opens it again for the next endpoint - on an I/O thread, in its own
             * intermediate handler, under no lock of ours - while a cancel reads that socket under
             * the task lock: ThreadSanitizer reports the race on all four stream policies
             * (utf_baselib_tasks4). And a cancel which ends one attempt does not stop that loop,
             * which goes on to the next. Here the switch to the next endpoint is made in a task
             * handler - under the task lock and, for a stranded policy, on the strand - so it is
             * ordered with every cancelTask( ), which runs under that lock, and with a stranded
             * policy's posted shutdown, which runs on that strand; and the cancel is checked before it
             *
             * What asio's loop does is kept: the endpoints in order; the socket closed before each
             * attempt, and opened by async_connect( ) for that endpoint's protocol; an attempt which
             * connects ends the loop with no error at that endpoint; when none is left the loop ends
             * with the LAST attempt's error and the end iterator; and an empty list ends with
             * not_found and the end iterator, posted rather than inline
             * (notes/plans/issues/astra2-cs6-lost-forced-cancel-design.md, section 9)
             *
             * One branch of asio's loop is not kept, deliberately: when an attempt leaves the socket
             * closed - its open for that endpoint's protocol failed, and async_connect( ) posted the
             * open's error - asio ended the whole connect with operation_aborted, which a task nobody
             * had cancelled then reported as a cancel. Here that attempt fails like any other: the
             * loop moves to the next endpoint, and after the last it ends with the open's own error
             */

            void beginConnect( SAA_in typename tcp_resolver_type::iterator endpoints )
            {
                const decltype( endpoints ) end;

                if( end == endpoints )
                {
                    /*
                     * Posted, as asio's loop posts it - through the socket's executor where Boost has
                     * executors, and through its io_service before that (devenv2-3 are Boost 1.58 and
                     * 1.63, which have neither asio::post( ) nor get_executor( ))
                     */

                    auto handler = cpp::bind(
                        &this_type::onConnectionEstablished,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        asio::error::make_error_code( asio::error::not_found ),
                        end
                        );

                    #if ( ( BOOST_VERSION / 100 ) >= 1072 )
                    asio::post( base_type::getSocket().get_executor(), std::move( handler ) );
                    #else
                    base_type::getSocket().get_io_service().post( std::move( handler ) );
                    #endif

                    return;
                }

                beginConnectAttempt( endpoints );
            }

            /**
             * @brief One attempt of beginConnect( )'s loop, to the endpoint the iterator is at
             */

            void beginConnectAttempt( SAA_in typename tcp_resolver_type::iterator endpoint )
            {
                eh::error_code ec;

                base_type::getSocket().close( ec );

                base_type::getSocket().async_connect(
                    endpoint -> endpoint(),
                    cpp::bind(
                        &this_type::onConnectionEstablished,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        asio::placeholders::error,
                        endpoint
                        )
                    );
            }

            /**
             * @brief The completion of one attempt of beginConnect( )'s loop, with the endpoint it
             * was made to - or of the whole connect, as asio::async_connect( ) completes it: with no
             * error at the endpoint connected to, or with an error and the end iterator
             *
             * BL_TASKS_HANDLER_BEGIN( ), not the CHK_EC variant: one attempt which fails is not the
             * task's failure, and the next endpoint is tried - unless the task was cancelled. When
             * none is left, the last attempt's error is the task's. When one connects, the cancel is
             * checked as the CHK_EC prolog checks it, and the task goes on inside this handler,
             * since the task lock is not recursive
             */

            void onConnectionEstablished(
                SAA_in                              const eh::error_code&               ec,
                SAA_in                              typename tcp_resolver_type::iterator endpoints
                ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN()

                const decltype( endpoints ) end;

                if( ec )
                {
                    auto next = endpoints;

                    if( end != next )
                    {
                        ++next;
                    }

                    if( end != next )
                    {
                        BL_TASKS_HANDLER_CHK_CANCEL_IMPL()

                        beginConnectAttempt( next );

                        return;
                    }

                    BL_TASKS_HANDLER_CHK_EC( ec )
                }

                BL_TASKS_HANDLER_CHK_CANCEL_IMPL()

                if( endpoints != end && false == TaskBase::isCanceled() )
                {
                    m_isSocketConnected = true;

                    base_type::ensureChannelIsOpen();

                    ( void ) base_type::tryConfigureConnectedStream( base_type::getStream() );

                    const bool continueTask =
                        beginPreHandshakeStage(
                            cpp::bind(
                                &this_type::continueAfterPreHandshakeStage,
                                om::ObjPtrCopyable< this_type >::acquireRef( this )
                                )
                            );

                    if( continueTask )
                    {
                        /*
                         * The task has started has started async operations on
                         * the socket; we're not ready to finish yet
                         */

                        return;
                    }
                }

                /*
                 * Just fall through which will mark the task as completed
                 */

                BL_TASKS_HANDLER_END()
            }

            virtual bool continueAfterResolved( SAA_in typename tcp_resolver_type::iterator endpoints ) OVERRIDE
            {
                /*
                 * We're ready to start connecting now
                 *
                 * All TCP tasks should always be scheduled on the I/O thread pool
                 */

                const auto threadPool = ThreadPoolDefault::getDefault( base_type::getThreadPoolId() );
                BL_ASSERT( threadPool );

                base_type::createSocket(
                    threadPool -> aioService(),
                    base_type::m_query.host_name(),
                    base_type::m_query.service_name()
                    );

                beginConnect( endpoints );

                return true;
            }

            virtual bool scheduleTaskFinishContinuation( SAA_in_opt const std::exception_ptr& eptrIn = nullptr ) OVERRIDE
            {
                /*
                 * A CANCELLED ESTABLISHMENT IS NOT RETRIED. A cancel can fail the handshake with a
                 * truncation, which is retryable - through the receive shutdown of a forced cancel
                 * during the handshake (TcpSslSocketAsyncBase::shutdownSocketOnCancel( )), or through
                 * a lost cancel followed by the peer's orderly close - and the task would then start
                 * over, to be stopped only by the restart's own cancel checks. Tested before
                 * isProtocolHandshakeRetryableError( ), which records a truncation on the stream, so
                 * that a cancelled establishment is not classified at all
                 * (notes/plans/issues/astra2-cs6-lost-forced-cancel-design.md)
                 */

                if(
                    eptrIn &&
                    ! base_type::isCanceled() &&
                    m_retries < m_maxRetryCount &&
                    base_type::isChannelOpen() &&
                    base_type::isProtocolHandshakeNeeded &&
                    ! base_type::hasHandshakeCompletedSuccessfully() &&
                    base_type::isProtocolHandshakeRetryableError( eptrIn )
                    )
                {
                    /*
                     * This is a transient error encountered as part of the protocol handshake
                     * and we should do a few retries to see if it will get resolved (i.e. start
                     * over the full resolve/connect/handshake transaction)
                     */

                    base_type::resetStreamState();
                    base_type::m_resolver.reset();

                    base_type::startConnectionEstablishingInternal();

                    ++m_retries.lvalue();

                    return true;
                }

                /*
                 * It is important to invoke the base class implementation because
                 * it is normally expected to handle the protocol shutdown part
                 */

                return base_type::scheduleTaskFinishContinuation( eptrIn );
            }

            virtual bool isExpectedException(
                SAA_in                  const std::exception_ptr&                       eptr,
                SAA_in                  const std::exception&                           exception,
                SAA_in_opt              const eh::error_code*                           ec
                ) NOEXCEPT OVERRIDE
            {
                if( ec )
                {
                    if( base_type::isCanceled() && asio::error::operation_aborted == *ec )
                    {
                        /*
                         * If the task was cancelled explicitly then
                         * asio::error::operation_aborted is normally expected
                         */

                        return true;
                    }
                }

                return base_type::isExpectedException( eptr, exception, ec );
            }

        public:

            auto endpointId() const -> std::string
            {
                return resolveMessage(
                    BL_MSG()
                        << base_type::m_query.host_name()
                        << ":"
                        << base_type::m_query.service_name()
                        );
            }

            auto endpointHost() const -> std::string
            {
                return base_type::m_query.host_name();
            }

            auto endpointPort() const -> unsigned short
            {
                return utils::lexical_cast< unsigned short >( base_type::m_query.service_name() );
            }
        };

        template
        <
            typename STREAM
        >
        using TcpConnectionEstablisherConnectorImpl = om::ObjectImpl< TcpConnectionEstablisherConnector< STREAM > >;

        /******************************************************************************************
         * =============================== TcpServerPolicyFixedT ==================================
         */

        template
        <
            bool ParamIsLogOnConnectAndDisconnect
        >
        class TcpServerPolicyFixedT
        {
            BL_CTR_DEFAULT( TcpServerPolicyFixedT, protected )
            BL_NO_COPY_OR_MOVE( TcpServerPolicyFixedT )

        public:

            static bool isLogOnConnect( SAA_in const std::size_t noOfConnections ) NOEXCEPT
            {
                BL_UNUSED( noOfConnections );

                return ParamIsLogOnConnectAndDisconnect;
            }

            static bool isLogOnDisconnect( SAA_in const std::size_t noOfConnections ) NOEXCEPT
            {
                BL_UNUSED( noOfConnections );

                return ParamIsLogOnConnectAndDisconnect;
            }

            static bool isLogNoConnections() NOEXCEPT
            {
                return ParamIsLogOnConnectAndDisconnect;
            }
        };

        /******************************************************************************************
         * =============================== TcpServerPolicySmoothT =================================
         */

        template
        <
            typename E = void
        >
        class TcpServerPolicySmoothT
        {
            BL_NO_COPY_OR_MOVE( TcpServerPolicySmoothT )

        protected:

            enum : std::size_t
            {
                NO_OF_CONNECTIONS_MIN_DELTA_DEFAULT = 100U,
            };

            const std::size_t                                       m_noOfConnectionsMinDelta;
            std::atomic< std::size_t >                              m_noOfConnectionsLastLogged;

            TcpServerPolicySmoothT(
                SAA_in_opt const std::size_t noOfConnectionsMinDelta = NO_OF_CONNECTIONS_MIN_DELTA_DEFAULT
                ) NOEXCEPT
                :
                m_noOfConnectionsMinDelta( noOfConnectionsMinDelta ),
                m_noOfConnectionsLastLogged( 0U )
            {
            }

            bool isLogInternal( SAA_in const std::size_t noOfConnections ) NOEXCEPT
            {
                auto noOfConnectionsLastLoggedCurrent = m_noOfConnectionsLastLogged.load();

                /*
                 * We need to calculate the delta this way as we are dealing with unsigned
                 * values and we can't just subtract and get the absolute value
                 */

                const auto newDelta =
                    noOfConnections > noOfConnectionsLastLoggedCurrent ?
                        noOfConnections - noOfConnectionsLastLoggedCurrent
                        :
                        noOfConnectionsLastLoggedCurrent - noOfConnections;

                if(
                    0U == noOfConnectionsLastLoggedCurrent ||
                    0U == noOfConnections ||
                    newDelta >= m_noOfConnectionsMinDelta
                    )
                {
                    return m_noOfConnectionsLastLogged.compare_exchange_strong(
                        noOfConnectionsLastLoggedCurrent,
                        noOfConnections
                        );
                }

                return false;
            }

        public:

            bool isLogOnConnect( SAA_in const std::size_t noOfConnections ) NOEXCEPT
            {
                return isLogInternal( noOfConnections );
            }

            bool isLogOnDisconnect( SAA_in const std::size_t noOfConnections ) NOEXCEPT
            {
                return isLogInternal( noOfConnections );
            }

            static bool isLogNoConnections() NOEXCEPT
            {
                /*
                 * It is assumed that servers using smooth policy are under some load most
                 * of the time and getting to 0 connections is something worth logging.
                 */

                return true;
            }
        };

        /******************************************************************************************
         * ============================ TcpServerPolicy* definitions ==============================
         */

        typedef TcpServerPolicyFixedT
        <
            true        /* ParamIsLogOnConnectAndDisconnect */
        >
        TcpServerPolicyVerbose;

        typedef TcpServerPolicyFixedT
        <
            false       /* ParamIsLogOnConnectAndDisconnect */
        >
        TcpServerPolicyQuiet;

        typedef TcpServerPolicySmoothT<> TcpServerPolicySmooth;

        typedef TcpServerPolicySmooth TcpServerPolicyDefault;

        namespace detail
        {
            template
            <
                typename STREAM,
                bool ProtocolHandshakeNeeded = STREAM::isProtocolHandshakeNeeded
            >
            class HandshakeTaskHelper;

            template
            <
                typename STREAM
            >
            class HandshakeTaskHelper< STREAM, true >
            {
                typedef om::ObjectImpl< STREAM >                        task_impl;

            public:

                static auto createTask( SAA_inout typename STREAM::stream_ref&& connectedStream ) -> om::ObjPtr< Task >
                {
                    auto task = task_impl::createInstance( "SSL_Handshake_Task" /* taskName */ );

                    task -> attachStream( BL_PARAM_FWD( connectedStream ) );

                    return om::qi< Task >( task );
                }

                static auto getStream( const om::ObjPtr< Task >& task ) -> typename STREAM::stream_ref
                {
                    return om::qi< task_impl >( task ) -> detachStream();
                }
            };

            template
            <
                typename STREAM
            >
            class HandshakeTaskHelper< STREAM, false >
            {
            public:

                static auto createTask( SAA_inout typename STREAM::stream_ref&& connectedStream ) -> om::ObjPtr< Task >
                {
                    BL_UNUSED( connectedStream );

                    BL_THROW(
                        NotSupportedException(),
                        BL_MSG()
                            << "HandshakeTaskHelper::createTask not supported for the supplied STREAM type"
                        );
                }

                static auto getStream( const om::ObjPtr< Task >& task ) -> typename STREAM::stream_ref
                {
                    BL_UNUSED( task );

                    BL_THROW(
                        NotSupportedException(),
                        BL_MSG()
                            << "HandshakeTaskHelper::getStream not supported for the supplied STREAM type"
                        );
                }
            };
        }

        /******************************************************************************************
         * ==================================== TcpServerBase =====================================
         */

        /**
         * @brief class TcpServerBase
         */

        template
        <
            typename STREAM,
            typename SERVERPOLICY = TcpServerPolicyDefault
        >
        class TcpServerBase :
            public TcpConnectionEstablisherAcceptor< STREAM >,
            public ExecutionQueueNotifyBase,
            public SERVERPOLICY
        {
        public:

            typedef TcpServerBase< STREAM, SERVERPOLICY >                                       this_type;
            typedef TcpConnectionEstablisherAcceptor< STREAM >                                  base_type;
            typedef typename STREAM::stream_ref                                                 stream_ref;
            typedef SERVERPOLICY                                                                server_policy_t;

        private:

            BL_DECLARE_OBJECT_IMPL_NO_DESTRUCTOR( TcpServerBase )

            BL_QITBL_BEGIN()
                BL_QITBL_ENTRY_CHAIN_BASE( base_type )
                BL_QITBL_ENTRY_CHAIN_BASE( ExecutionQueueNotifyBase )
            BL_QITBL_END( Task )

        protected:

            enum : std::uint64_t
            {
                /*
                 * The fixed ceiling of the derived connection cap
                 */

                MAX_CONNECTIONS_CEILING = 4096U,

                /*
                 * The worst case memory footprint assumed for a connection when the derived
                 * server does not provide one
                 */

                DEFAULT_CONNECTION_FOOTPRINT_IN_BYTES = 1024U * 1024U,
            };

            const om::ObjPtr< TaskControlTokenRW >                                              m_controlToken;
            om::ObjPtrDisposable< ExecutionQueue >                                              m_eqConnections;
            bool                                                                                m_forceShutdown;
            cpp::SafeUniquePtr< asio::deadline_timer >                                          m_timer;
            cpp::SafeUniquePtr< asio::strand_t >                                                m_strand;
            om::ObjPtr< om::Proxy >                                                             m_notifyCB;
            std::unordered_map< Task*, std::string >                                            m_activeEndpoints;

            /*
             * The protocol handshake tasks which are currently in flight
             *
             * A notification arrives with the task only, so the handshake tasks must be
             * tracked separately - the map of the active endpoints can't be used to tell
             * them apart from the connection tasks because it is cleared when the server
             * starts shutting down
             */

            std::unordered_set< Task* >                                                         m_handshakeTasks;
            cpp::ScalarTypeIniter< bool >                                                       m_shuttingDown;

            om::ObjPtr< om::Proxy >                                                             m_hostServices;
            om::ObjPtr< om::Proxy >                                                             m_executionServices;
            om::ObjPtrDisposable< ExecutionQueue >                                              m_eqSupportingTasks;

            /*
             * The maximum number of connections which will be accepted concurrently
             *
             * Zero means unbounded; when it is not set explicitly the effective value is
             * derived from the resources of the host (see getDerivedMaxConnections below)
             * and logged once when the server starts
             */

            cpp::ScalarTypeIniter< std::size_t >                                                m_maxConnections;
            cpp::ScalarTypeIniter< bool >                                                       m_maxConnectionsIsSet;
            cpp::ScalarTypeIniter< std::size_t >                                                m_effectiveMaxConnections;
            cpp::ScalarTypeIniter< std::uint64_t >                                              m_connectionMemoryFootprint;

            TcpServerBase(
                SAA_in                  const om::ObjPtr< TaskControlTokenRW >&                 controlToken,
                SAA_in                  std::string&&                                           host,
                SAA_in                  const unsigned short                                    port,
                SAA_in                  const std::string&                                      privateKeyPem,
                SAA_in                  const std::string&                                      certificatePem
                )
                :
                base_type( std::forward< std::string >( host ), port ),
                m_controlToken( om::copy( controlToken ) ),
                m_forceShutdown( true )
            {
                if( base_type::isProtocolHandshakeNeeded )
                {
                    BL_ASSERT( ! privateKeyPem.empty() && ! certificatePem.empty() );

                    base_type::initServerContext( privateKeyPem, certificatePem );
                }
            }

            ~TcpServerBase() NOEXCEPT
            {
                /*
                 * Last ditch to disconnect all callbacks
                 */

                BL_NOEXCEPT_BEGIN()

                if( m_hostServices )
                {
                    m_hostServices -> disconnect();
                }

                if( m_executionServices )
                {
                    m_executionServices -> disconnect();
                }

                if( m_notifyCB )
                {
                    m_notifyCB -> disconnect();
                }

                BL_NOEXCEPT_END()
            }

            /**
             * @brief The derived classes will override this to create the server connection task
             */

            virtual om::ObjPtr< Task > createConnection( SAA_inout stream_ref&& connectedStream ) = 0;

            /**
             * @brief The derived classes could override this method if they want to control that aspect
             *
             * By default we simply use the HandshakeTaskHelper< ... > template to create a handshake task
             */

            virtual om::ObjPtr< Task > createProtocolHandshakeTask( SAA_inout stream_ref&& connectedStream )
            {
                return detail::HandshakeTaskHelper< STREAM >::createTask( BL_PARAM_FWD( connectedStream ) );
            }

            virtual auto onTaskStoppedNothrow(
                SAA_in_opt              const std::exception_ptr&                   eptrIn = nullptr,
                SAA_inout_opt           bool*                                       isExpectedException = nullptr
                ) NOEXCEPT
                -> std::exception_ptr OVERRIDE
            {
                if( eptrIn )
                {
                    /*
                     * Note that this callback is called while the task lock is held, so we
                     * can't wait for the queues to be flushed here - the connection tasks
                     * deliver their notifications on the non-blocking thread pool and would
                     * block on the very same lock in onEvent(), which can deadlock all the
                     * threads in that pool
                     *
                     * The notification callback is disconnected first, so the connections
                     * completing after the cancellation don't call back into the server task,
                     * and then the queues are simply cancelled without waiting
                     *
                     * Note also that the queues and the callback below may be null if the task
                     * was cancelled before it has started executing (i.e. scheduleTask was
                     * never called)
                     */

                    if( m_hostServices )
                    {
                        m_hostServices -> disconnect();
                    }

                    if( m_executionServices )
                    {
                        m_executionServices -> disconnect();
                    }

                    if( m_notifyCB )
                    {
                        m_notifyCB -> disconnect();
                    }

                    if( m_eqSupportingTasks )
                    {
                        m_eqSupportingTasks -> forceFlushNoThrow( false /* wait */ );
                    }

                    if( m_eqConnections )
                    {
                        m_eqConnections -> forceFlushNoThrow( false /* wait */ );
                    }
                }
                else
                {
                    /*
                     * If we're terminating without an error everything is
                     * expected to be shutdown already (i.e. no outstanding connections)
                     */

                    if(
                        ( m_eqConnections && ! m_eqConnections -> isEmpty() ) ||
                        ( m_eqSupportingTasks && ! m_eqSupportingTasks -> isEmpty() )
                        )
                    {
                        BL_RIP_MSG(
                            "Forcefully terminating a server task while there are "
                            "outstanding connections or supporting tasks"
                            );
                    }
                }

                if( m_controlToken )
                {
                    m_controlToken -> unregisterCancelableTask( om::ObjPtrCopyable< Task >::acquireRef( this ) );
                }

                return base_type::onTaskStoppedNothrow( eptrIn, isExpectedException );
            }

            virtual void onEvent(
                SAA_in                      const ExecutionQueueNotify::EventId     eventId,
                SAA_in_opt                  const om::ObjPtrCopyable< Task >&       task
                ) NOEXCEPT OVERRIDE
            {
                BL_ASSERT( ExecutionQueueNotify::TaskDiscarded == eventId || ExecutionQueueNotify::AllTasksCompleted == eventId );

                if( ExecutionQueueNotify::AllTasksCompleted == eventId )
                {
                    BL_LOG(
                        server_policy_t::isLogNoConnections() ? Logging::debug() : Logging::trace(),
                        BL_MSG()
                            << "No outstanding connections currently open for "
                            << net::formatEndpointId( base_type::m_localEndpoint )
                        );

                    return;
                }

                BL_ASSERT( task );

                BL_MUTEX_GUARD( base_type::m_lock );

                const auto pos = m_activeEndpoints.find( task.get() );

                if( pos == m_activeEndpoints.end() )
                {
                    /*
                     * Handshake task has completed, schedule the actual processing now
                     *
                     * If the handshake task has failed we simply ignore as nothing much
                     * can be done in this case - the task itself would report the error
                     * information in the server logs
                     */

                    const auto handshakePos = m_handshakeTasks.find( task.get() );

                    if( handshakePos == m_handshakeTasks.end() )
                    {
                        /*
                         * This is a late notification of a connection task which was already
                         * removed from the map of the active endpoints (the map is cleared
                         * when the server disconnects its notification callback)
                         *
                         * There is nothing to be done for it here and, most importantly, it
                         * must not be handled as a handshake task below
                         */

                        return;
                    }

                    m_handshakeTasks.erase( handshakePos );

                    if( m_shuttingDown )
                    {
                        /*
                         * The server has stopped accepting and may have observed the queues as
                         * drained already, so a connection must not be pushed any more - a
                         * handshake which completed too late has its stream closed instead
                         */

                        if( base_type::isProtocolHandshakeNeeded && ! task -> isFailed() )
                        {
                            BL_WARN_NOEXCEPT_BEGIN()

                            auto connectedStream = detail::HandshakeTaskHelper< STREAM >::getStream( task );

                            if( connectedStream )
                            {
                                TcpSocketCommonBase::shutdownSocket( connectedStream -> lowest_layer() );
                            }

                            BL_WARN_NOEXCEPT_END( "TcpServerBase::onEvent() - closing a late handshake" )
                        }

                        return;
                    }

                    if( task -> isFailed() )
                    {
                        return;
                    }

                    BL_WARN_NOEXCEPT_BEGIN()

                    processConfiguredConnection(
                        detail::HandshakeTaskHelper< STREAM >::getStream( task )
                        );

                    BL_WARN_NOEXCEPT_END( "TcpServerBase::onEvent() - processConfiguredConnection" )

                    return;
                }

                /*
                 * We need to be very careful what code we execute here because the task maybe in shutdown
                 * already disconnected, completed, disposed, etc.
                 */

                const auto& remoteEndpointId = pos -> second;

                /*
                 * Note: size() is only used to pick a logging channel and to report a count, so
                 * the fact that it is a point-in-time snapshot taken outside any queue lock is
                 * immaterial here -- a slightly stale connection count is cosmetic
                 */

                auto& loggingChannel =
                    server_policy_t::isLogOnDisconnect( m_eqConnections -> size() ) ?
                        Logging::debug() : Logging::trace();

                BL_LOG(
                    loggingChannel,
                    BL_MSG()
                        << "Connection terminated with: "
                        << remoteEndpointId
                        << "; total # of connections for "
                        << net::formatEndpointId( base_type::m_localEndpoint )
                        << " is "
                        << m_eqConnections -> size()
                    );

                m_activeEndpoints.erase( pos );

                BL_WARN_NOEXCEPT_BEGIN()

                onTaskTerminated( task );

                BL_WARN_NOEXCEPT_END( "TcpServerBase::onEvent() - onTaskTerminated" )
            }

            /**
             * @brief The derived classes can override this to take action upon tearing down a
             * connection
             */

            virtual void onTaskTerminated( const om::ObjPtrCopyable< Task >& task )
            {
                BL_UNUSED( task );

                /*
                 * NOP by default
                 */
            }

            /**
             * @brief The worst case memory footprint of a single connection of this server
             *
             * It is only used to derive the default connection cap; the derived classes are
             * expected to override it with a value which matches what a connection of theirs
             * can hold (e.g. the maximum request size for an HTTP server or the capacity of
             * a data block for a blob server)
             */

            virtual std::uint64_t connectionMemoryFootprint() const NOEXCEPT
            {
                return m_connectionMemoryFootprint ?
                    m_connectionMemoryFootprint.value() : DEFAULT_CONNECTION_FOOTPRINT_IN_BYTES;
            }

        public:

            /**
             * @brief Derives the default maximum number of concurrent connections
             *
             * The value is the minimum of a fixed ceiling, half of the descriptor soft limit
             * (each connection holds at least one descriptor and the rest of the process needs
             * descriptors too) and the number of connections which fit in 80% of the physical
             * memory of the host; the terms for which the value is unknown are skipped
             */

            static std::size_t getDerivedMaxConnections(
                SAA_in              const std::uint64_t                                         memoryFootprint,
                SAA_in              const std::uint64_t                                         physicalMemorySize,
                SAA_in              const std::uint64_t                                         fileDescriptorSoftLimit
                ) NOEXCEPT
            {
                std::uint64_t result = MAX_CONNECTIONS_CEILING;

                if( fileDescriptorSoftLimit )
                {
                    result = std::min( result, fileDescriptorSoftLimit / 2U );
                }

                if( physicalMemorySize && memoryFootprint )
                {
                    result = std::min( result, ( physicalMemorySize / 10U * 8U ) / memoryFootprint );
                }

                if( 0U == result )
                {
                    result = 1U;
                }

                return static_cast< std::size_t >( result );
            }

        protected:

            void initMaxConnections()
            {
                if( m_maxConnectionsIsSet )
                {
                    m_effectiveMaxConnections = m_maxConnections.value();
                }
                else
                {
                    m_effectiveMaxConnections = getDerivedMaxConnections(
                        connectionMemoryFootprint(),
                        os::getPhysicalMemorySize(),
                        os::getFileDescriptorSoftLimit()
                        );
                }

                BL_LOG(
                    Logging::debug(),
                    BL_MSG()
                        << "The maximum number of concurrent connections for server "
                        << this
                        << " is "
                        << m_effectiveMaxConnections.value()
                        << ( m_effectiveMaxConnections ? "" : " (unbounded)" )
                    );
            }

            virtual void scheduleTask( SAA_in const std::shared_ptr< ExecutionQueue >& eq ) OVERRIDE
            {
                if( ! m_eqConnections )
                {
                    /*
                     * The execution queue has ExecutionQueue::OptionKeepNone to ensure that
                     * the connections are discarded automatically as they're closed
                     */

                    m_eqConnections =
                        ExecutionQueueImpl::createInstance< ExecutionQueue >( ExecutionQueue::OptionKeepNone );
                }

                if( ! m_eqSupportingTasks )
                {
                    /*
                     * The execution queue has ExecutionQueue::OptionKeepNone to ensure that
                     * the supporting tasks are discarded automatically as they're completed
                     */

                    m_eqSupportingTasks =
                        ExecutionQueueImpl::createInstance< ExecutionQueue >( ExecutionQueue::OptionKeepNone );

                    m_executionServices = om::ProxyImpl::createInstance< om::Proxy >();
                    m_executionServices -> connect( m_eqSupportingTasks.get() );
                }

                initMaxConnections();

                m_notifyCB = om::ProxyImpl::createInstance< om::Proxy >();
                m_notifyCB -> connect( static_cast< Task* >( this ) );

                m_eqConnections -> setNotifyCallback(
                    om::copy( m_notifyCB ),
                    tasks::ExecutionQueueNotify::DeliveryConcurrent /* delivery */,
                    tasks::ExecutionQueueNotify::AllEvents /* eventsMask */
                    );

                base_type::scheduleTask( eq );

                if( m_controlToken )
                {
                    m_controlToken -> registerCancelableTask( om::ObjPtrCopyable< Task >::acquireRef( this ) );

                    if( m_controlToken -> isCanceled() )
                    {
                        /*
                         * It was cancelled before the server was on its list, and a token does not cancel what comes
                         * later
                         */

                        TaskBase::requestCancelInternal();
                    }
                }
            }

            void onTimer( SAA_in const eh::error_code& ec ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN()

                if( asio::error::operation_aborted != ec )
                {
                    /*
                     * Note: these are two independent snapshots and neither is stable, but this
                     * is a shutdown progress check driven from a timer -- if we observe them as
                     * not yet quiescent we simply poll again, so staleness costs one more timer
                     * iteration and nothing else
                     */

                    if( m_eqConnections -> isEmpty() && m_eqSupportingTasks -> isEmpty() )
                    {
                        BL_LOG(
                            Logging::debug(),
                            BL_MSG()
                                << "All outstanding connections and supporting tasks for server "
                                << this
                                << " were closed / completed successfully"
                            );

                        m_shuttingDown = true;

                        m_notifyCB -> disconnect();

                        /*
                         * The maps hold raw pointers of tasks which are being destroyed, so they
                         * must not outlive the notifications which populate them
                         */

                        m_activeEndpoints.clear();
                        m_handshakeTasks.clear();
                    }
                    else
                    {
                        /*
                         * There are still outstanding connections; we should continue waiting,
                         * but we should try to cancel connections again
                         */

                        if( m_forceShutdown )
                        {
                            m_eqConnections -> cancelAll( false /* wait */ );

                            m_eqSupportingTasks -> cancelAll( false /* wait */ );
                        }

                        scheduleTimer();

                        return;
                    }
                }

                BL_TASKS_HANDLER_CHK_EC( base_type::m_errorCode );

                BL_TASKS_HANDLER_END()
            }

            void scheduleTimer()
            {
                m_timer -> expires_from_now( time::milliseconds( 50 ) );

                #if ( ( BOOST_VERSION / 100 ) >= 1072 )
                m_timer -> async_wait(
                    asio::bind_executor(
                        *m_strand,
                        cpp::bind(
                            &this_type::onTimer,
                            om::ObjPtrCopyable< this_type, Task >::acquireRef( this ),
                            asio::placeholders::error
                            )
                        )
                    );
                #else
                m_timer -> async_wait(
                    m_strand -> wrap(
                        cpp::bind(
                            &this_type::onTimer,
                            om::ObjPtrCopyable< this_type, Task >::acquireRef( this ),
                            asio::placeholders::error
                            )
                        )
                    );
                #endif
            }

            virtual bool continueAfterStoppedAccepting() OVERRIDE
            {
                /*
                 * Close the acceptor to stop accepting connections immediately
                 *
                 * Then also notify the control token to cancel anything that is
                 * pending and disconnect the host services immediately
                 */

                base_type::m_acceptor -> close();

                /*
                 * Note that this runs while the task lock is held; from this point on a
                 * handshake which completes late must not push a new connection (see onEvent)
                 */

                m_shuttingDown = true;

                if( m_controlToken )
                {
                    /*
                     * Invoke unregisterCancelableTask( ... ) here to ensure that we are not going to call
                     * requestCancel() on ourselves otherwise we can have an exception from trying to
                     * re-acquire the non-recursive lock (because we are holding the task lock already)
                     */

                    m_controlToken -> unregisterCancelableTask( om::ObjPtrCopyable< Task >::acquireRef( this ) );

                    m_controlToken -> requestCancel();
                }

                /*
                 * Note that each proxy is disconnected under its own guard - passing the same
                 * guard to both would swap the first proxy's lock out (releasing it) while the
                 * second one is being held, which both loses the protection the hand-off is
                 * there for and holds an unrelated proxy lock across the calls below
                 */

                {
                    os::mutex_unique_lock guard;

                    if( m_hostServices )
                    {
                        m_hostServices -> disconnect( &guard );
                    }
                }

                {
                    os::mutex_unique_lock guard;

                    if( m_executionServices )
                    {
                        m_executionServices -> disconnect( &guard );
                    }
                }

                /*
                 * Note: as above these are point-in-time snapshots used to decide whether to keep
                 * waiting for shutdown; the size() calls further down only supply numbers for the
                 * log messages and need not agree with the isEmpty() checks made here
                 */

                const bool areConnectionsPending =
                    m_eqConnections && false == m_eqConnections -> isEmpty();

                const bool areSupportingTasksPending =
                    m_eqSupportingTasks && false == m_eqSupportingTasks -> isEmpty();

                if( areConnectionsPending )
                {
                    BL_LOG(
                        Logging::debug(),
                        BL_MSG()
                            << "Stopped accepting from server "
                            << this
                            << " and waiting for "
                            << m_eqConnections -> size()
                            << " outstanding connections to shutdown [forceShutdown="
                            << m_forceShutdown
                            << "]"
                        );
                }

                if( areSupportingTasksPending )
                {
                    BL_LOG(
                        Logging::debug(),
                        BL_MSG()
                            << "Stopped accepting from server "
                            << this
                            << " and waiting for "
                            << m_eqSupportingTasks -> size()
                            << " outstanding supporting tasks to complete [forceShutdown="
                            << m_forceShutdown
                            << "]"
                        );
                }

                if( areConnectionsPending || areSupportingTasksPending )
                {
                    if( m_forceShutdown )
                    {
                        m_eqConnections -> cancelAll( false /* wait */ );

                        m_eqSupportingTasks -> cancelAll( false /* wait */ );
                    }

                    const auto threadPool = ThreadPoolDefault::getDefault( base_type::getThreadPoolId() );
                    BL_ASSERT( threadPool );

                    m_timer.reset( new asio::deadline_timer( threadPool -> aioService() ) );

                    #if ( ( BOOST_VERSION / 100 ) >= 1072 )
                    m_strand.reset( new asio::strand_t( asio::make_strand( threadPool -> aioService() ) ) );
                    #else
                    m_strand.reset( new asio::strand_t( threadPool -> aioService() ) );
                    #endif

                    scheduleTimer();

                    return true;
                }

                BL_LOG(
                    Logging::debug(),
                    BL_MSG()
                        << "Stopped accepting from server "
                        << this
                        << "; no outstanding connections or supporting tasks pending [forceShutdown="
                        << m_forceShutdown
                        << "]"
                    );

                m_notifyCB -> disconnect();

                /*
                 * The maps hold raw pointers of tasks which are being destroyed, so they must
                 * not outlive the notifications which populate them
                 */

                m_activeEndpoints.clear();
                m_handshakeTasks.clear();

                return false;
            }

            virtual void processIncomingConnection( SAA_inout stream_ref&& connectedStream ) OVERRIDE
            {
                if(
                    m_effectiveMaxConnections &&
                    m_eqConnections -> size() >= m_effectiveMaxConnections.value()
                    )
                {
                    /*
                     * The server is at its connection cap - the new connection is closed
                     * immediately instead of being parked, so a client which never completes
                     * its request can't keep resources of the server tied up indefinitely
                     */

                    BL_LOG(
                        server_policy_t::isLogOnConnect( m_eqConnections -> size() ) ?
                            Logging::debug() : Logging::trace(),
                        BL_MSG()
                            << "Refusing a connection for "
                            << net::formatEndpointId( base_type::m_localEndpoint )
                            << " - the maximum number of concurrent connections ("
                            << m_effectiveMaxConnections.value()
                            << ") has been reached"
                        );

                    if( connectedStream )
                    {
                        TcpSocketCommonBase::shutdownSocket( connectedStream -> lowest_layer() );
                    }

                    return;
                }

                ( void ) base_type::tryConfigureConnectedStream( *connectedStream );

                if( base_type::isProtocolHandshakeNeeded )
                {
                    /*
                     * Schedule the handshake task
                     */

                    const auto handshakeTask =
                        createProtocolHandshakeTask( BL_PARAM_FWD( connectedStream ) );

                    m_handshakeTasks.insert( handshakeTask.get() );

                    try
                    {
                        m_eqConnections -> push_back( handshakeTask );
                    }
                    catch( std::exception& )
                    {
                        m_handshakeTasks.erase( handshakeTask.get() );

                        throw;
                    }
                }
                else
                {
                    /*
                     * No handshake required, schedule the actual processing
                     */

                    processConfiguredConnection( BL_PARAM_FWD( connectedStream ) );
                }
            }

            void processConfiguredConnection( SAA_inout stream_ref&& connectedStream )
            {
                /*
                 * Connection was established. Let's move the connected socket
                 * into a connection task object implemented by the server (via createConnection)
                 * and then move the connection task into m_eqConnections
                 */

                BL_ASSERT( m_eqConnections );

                std::string remoteEndpointId;

                try
                {
                    /*
                     * net::safeRemoteEndpointId isn't used below to avoid retries leading to server log
                     * clutter and processing delays in case the client has closed the socket prematurely
                     */

                    remoteEndpointId = net::formatEndpointId( connectedStream -> lowest_layer().remote_endpoint() );
                }
                catch( eh::system_error& e )
                {
                    if(
                        asio::error::not_connected == e.code() ||
                        asio::error::invalid_argument == e.code()
                        )
                    {
                        /*
                         * Expected error in case other side closed the socket,
                         * just return here to avoid logging the exception
                         *
                         * Both codes mean the same thing here: getpeername reports ENOTCONN on
                         * Linux for a socket whose connection is already gone, but EINVAL on
                         * macOS and the other BSDs
                         */

                        return;
                    }

                    throw;
                }

                const auto connection = createConnection( BL_PARAM_FWD( connectedStream ) );

                if( connection )
                {
                    m_activeEndpoints[ connection.get() ] = remoteEndpointId;

                    try
                    {
                        /*
                         * Start the connection task
                         */

                        m_eqConnections -> push_back( om::qi< Task >( connection ) );
                    }
                    catch( std::exception& )
                    {
                        const auto pos = m_activeEndpoints.find( connection.get() );

                        if( pos != m_activeEndpoints.end() )
                        {
                            m_activeEndpoints.erase( pos );
                        }

                        throw;
                    }

                    auto& loggingChannel =
                        server_policy_t::isLogOnConnect( m_eqConnections -> size() ) ?
                            Logging::debug() : Logging::trace();

                    BL_LOG(
                        loggingChannel,
                        BL_MSG()
                            << "Connection established from: "
                            << remoteEndpointId
                            << "; total # of connections for "
                            << net::formatEndpointId( base_type::m_localEndpoint )
                            << " is "
                            << m_eqConnections -> size()
                        );
                }
            }

        public:

            /**
             * @brief Sets the maximum number of connections which will be accepted concurrently
             *
             * Zero means unbounded; when it is not set the effective value is derived from the
             * resources of the host. It must be called before the server task is scheduled
             */

            void setMaxConnections( SAA_in const std::size_t maxConnections ) NOEXCEPT
            {
                m_maxConnections = maxConnections;
                m_maxConnectionsIsSet = true;
            }

            std::size_t getMaxConnections() const NOEXCEPT
            {
                return m_effectiveMaxConnections;
            }

            /**
             * @brief Sets the worst case memory footprint of a single connection which is used
             * to derive the default connection cap; it must be called before the server task is
             * scheduled
             */

            void setConnectionMemoryFootprint( SAA_in const std::uint64_t memoryFootprint ) NOEXCEPT
            {
                m_connectionMemoryFootprint = memoryFootprint;
            }

            void setHostServices( SAA_in om::ObjPtr< om::Proxy >&& hostServices ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                BL_MUTEX_GUARD( base_type::m_lock );

                m_hostServices = BL_PARAM_FWD( hostServices );

                BL_NOEXCEPT_END()
            }

            auto executionQueue() const NOEXCEPT -> const om::ObjPtr< ExecutionQueue >&
            {
                return m_eqConnections;
            }

            auto activeEndpoints() -> std::vector< om::ObjPtr< Task > >
            {
                std::vector< om::ObjPtr< Task > > result;

                BL_MUTEX_GUARD( base_type::m_lock );

                result.reserve( m_activeEndpoints.size() );

                for( const auto& pair : m_activeEndpoints )
                {
                    result.push_back( om::copy( pair.first ) /* endpoint task */ );
                }

                return result;
            }
        };

    } // tasks

} // bl

#endif /* __BL_TASKS_TCPBASETASKS_H_ */
