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

#ifndef __BL_TASKS_TCPSSLBASETASKS_H_
#define __BL_TASKS_TCPSSLBASETASKS_H_

#include <baselib/tasks/TcpBaseTasks.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/ExecutionQueueNotifyBase.h>
#include <baselib/tasks/ExecutionQueueImpl.h>
#include <baselib/tasks/TimerArming.h>
#include <baselib/tasks/TasksIncludes.h>

#include <baselib/tasks/AsioSslStreamWrapper.h>

#include <baselib/core/HostSpelling.h>

namespace bl
{
    namespace tasks
    {
        /******************************************************************************************
         * ================================ TcpSslSocketAsyncBase =================================
         */

        /**
         * @brief TcpSslSocketAsyncBase
         */

        template
        <
            typename E = void
        >
        class TcpSslSocketAsyncBaseT :
            public TcpSocketCommonBase
        {
            BL_DECLARE_OBJECT_IMPL( TcpSslSocketAsyncBaseT )

        public:

            typedef TcpSslSocketAsyncBaseT< E >                                         this_type;
            typedef TcpSocketCommonBase                                                 base_type;

            using base_type::m_isCloseStreamOnTaskFinish;

            typedef AsioSslStreamWrapper                                                stream_t;
            typedef typename stream_t::lowest_layer_type                                socket_t;
            typedef typename stream_t::completion_callback_t                            completion_callback_t;
            typedef cpp::SafeUniquePtr< socket_t >                                      socket_ref;
            typedef cpp::SafeUniquePtr< AsioSslStreamWrapper >                          stream_ref;

            enum : bool
            {
                isProtocolHandshakeNeeded = true
            };

            enum : long
            {
                /*
                 * The default deadline for the TLS handshake and for the TLS shutdown
                 */

                DEFAULT_PROTOCOL_TIMEOUT_IN_SECONDS = 60L,
            };

        protected:

            static const eh::error_code                                                 g_sslErrorShortRead;

            stream_ref                                                                  m_sslStream;
            std::exception_ptr                                                          m_originalException;
            cpp::ScalarTypeIniter< bool >                                               m_scheduledForShutdown;
            cpp::SafeUniquePtr< asio::ssl::context >                                    m_serverContext;
            cpp::ScalarTypeIniter< bool >                                               m_isHandshakeCompleted;

            /*
             * Set while this task's own TLS handshake is running on the stream it holds - from
             * beginProtocolHandshake( ) until onHandshakeCompleted( ) - and read by the forced
             * shutdown of a cancel, shutdownSocketOnCancel( ). While the task runs it is written
             * only under the task lock, and for a stranded policy which built its own stream on its
             * strand too, which is where that policy reads it. It is cleared wherever the stream is
             * replaced: resetStreamState( ) under the lock; attachStream( ) and detachStream( )
             * wherever their caller calls them - under the lock while the task runs, and otherwise
             * before it runs or after it stops, when only a stranded policy's posted shutdown can
             * still read it, which is why such a stream is detached on its strand
             * (TcpSslStrandedStreams.h)
             */

            cpp::ScalarTypeIniter< bool >                                               m_isOwnHandshakeRunning;

            /*
             * The deadline for the TLS handshake and for the TLS shutdown; a peer which
             * never sends its ClientHello (or never answers with close_notify) would
             * otherwise hold the connection task forever
             *
             * One timer for both, armed again for the shutdown, so an expiry of the handshake's
             * deadline can come when the shutdown runs already - the arming tells the two apart
             */

            cpp::SafeUniquePtr< asio::deadline_timer >                                  m_protocolTimer;
            TimerArming                                                                 m_protocolTimerArming;
            time::time_duration                                                         m_protocolTimeout;

            TcpSslSocketAsyncBaseT( SAA_in_opt std::string&& taskName = std::string() )
                :
                m_protocolTimeout( time::seconds( DEFAULT_PROTOCOL_TIMEOUT_IN_SECONDS ) )
            {
                if( base_type::m_name.empty() )
                {
                    base_type::m_name = BL_PARAM_FWD( taskName );
                }
            }

            /**
             * @brief Arms the deadline for the protocol operation which is about to start
             */

            void scheduleProtocolTimer()
            {
                if( m_protocolTimeout.is_special() || m_protocolTimeout.total_milliseconds() <= 0 )
                {
                    return;
                }

                if( ! m_protocolTimer )
                {
                    m_protocolTimer.reset(
                        new asio::deadline_timer(
                            ThreadPoolDefault::getDefault( getThreadPoolId() ) -> aioService()
                            )
                        );
                }

                m_protocolTimer -> expires_from_now( m_protocolTimeout );

                m_protocolTimer -> async_wait(
                    cpp::bind(
                        &this_type::onProtocolTimer,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        m_protocolTimerArming.arm(),
                        asio::placeholders::error
                        )
                    );
            }

            void onProtocolTimer(
                SAA_in                  const TimerArming::number_t                 number,
                SAA_in                  const eh::error_code&                       ec
                ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                BL_MUTEX_GUARD( base_type::m_lock );

                if( asio::error::operation_aborted == ec || ! m_protocolTimerArming.isCurrent( number ) )
                {
                    /*
                     * The timer was cancelled or armed again, before it expired or after
                     */

                    return;
                }

                BL_CHK_EC( ec, BL_MSG() << "The timer of a TLS handshake or shutdown failed" );

                if( Task::Running == base_type::m_state )
                {
                    BL_LOG(
                        Logging::debug(),
                        BL_MSG()
                            << "Cancelling a TLS connection which did not complete its handshake "
                            << "or its shutdown within "
                            << m_protocolTimeout
                        );

                    /*
                     * Or, on a task cancelled already, the cancel again: one which landed between
                     * two steps of the handshake or of the shutdown reaped nothing
                     */

                    base_type::requestCancelOrReissueInternal();
                }

                BL_NOEXCEPT_END()
            }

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
             * isStreamTruncationError( const eh::error_code& ) NOEXCEPT - records a truncation on the stream
             * scheduleProtocolOperations( const std::shared_ptr< ExecutionQueue >& )
             */

            void resetStreamState() NOEXCEPT
            {
                m_sslStream.reset();
                m_originalException = std::exception_ptr();
                m_scheduledForShutdown = false;
                m_isOwnHandshakeRunning = false;
            }

            bool isChannelOpen() const NOEXCEPT
            {
                return m_sslStream && m_sslStream -> isChannelOpen();
            }

            bool isSocketCreated() const NOEXCEPT
            {
                return nullptr != m_sslStream;
            }

            void ensureChannelIsOpen() const
            {
                BL_CHK(
                    false,
                    isChannelOpen(),
                    BL_MSG()
                        << "SSL socket was closed unexpectedly"
                    );
            }

            void initServerContext(
                SAA_in          const std::string&                                  privateKeyPem,
                SAA_in          const std::string&                                  certificatePem
                )
            {
                m_serverContext =
                    crypto::CryptoBase::createAsioSslServerContext( privateKeyPem, certificatePem );
            }

            void createSocket(
                SAA_inout       asio::io_service&                                   aioService,
                SAA_in          const std::string&                                  hostName,
                SAA_in          const std::string&                                  serviceName
                )
            {
                m_sslStream.reset(
                    new stream_t(
                        aioService,
                        hostName,
                        serviceName,
                        m_serverContext ? m_serverContext.get() : nullptr
                        )
                    );

                configureClientStream( hostName, false /* isNameSentAsWritten */ );
            }

            /**
             * @brief Says which server name goes into the ClientHello, if any
             *
             * RFC 6066 section 3 wants the name without the dot at the end of one which is written in full.
             * A browser may send it as it was written all the same, so the connection which copies one does
             */

            void configureClientStream(
                SAA_in          const std::string&                                  hostName,
                SAA_in          const bool                                          isNameSentAsWritten
                )
            {
                if( ! m_serverContext )
                {
                    /*
                     * The server name indication is sent for a DNS name only. RFC 6066 section 3
                     * forbids an address literal in the extension; OpenSSL does not check that,
                     * and a strict peer may abort the handshake, so an address gets no SNI, in
                     * whatever way it is spelled (which addresses the certificate is good for is
                     * asked separately, see TlsPeerVerification). Nor does a lone dot, which leaves
                     * no name
                     */

                    if( ! net::isAddressLiteral( hostName ) && "." != hostName )
                    {
                        const auto name =
                            ! hostName.empty() && '.' == hostName.back() ?
                                hostName.substr( 0U, hostName.size() - 1U ) :
                                hostName;

                        /*
                         * An empty name is OpenSSL's error. The resolver takes it for this machine, and
                         * that is not whom the caller meant
                         */

                        BL_CHK_CRYPTO_API_NM(
                            ::SSL_set_tlsext_host_name(
                                m_sslStream -> getStream().native_handle(),
                                ( isNameSentAsWritten ? hostName : name ).c_str()
                                )
                            );
                    }
                }
            }

            socket_t& getSocket() const NOEXCEPT
            {
                BL_ASSERT( m_sslStream );

                return m_sslStream -> getSocket();
            }

            stream_t& getStream() NOEXCEPT
            {
                BL_ASSERT( m_sslStream );

                return *m_sslStream;
            }

            bool beginProtocolHandshake( SAA_in const cpp::bool_callback_t& continueCallback )
            {
                m_isOwnHandshakeRunning = true;

                getStream().beginProtocolHandshake(
                    cpp::bind(
                        &this_type::onHandshakeCompleted,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        continueCallback,
                        asio::placeholders::error
                        )
                    );

                return true;
            }

            bool isProtocolHandshakeRetryableError( SAA_in const std::exception_ptr& eptr )
            {
                try
                {
                    cpp::safeRethrowException( eptr );
                }
                catch( eh::system_error& e )
                {
                    /*
                     * A handshake which ended because the peer went away is retried; anything
                     * else is not
                     *
                     * The truncation is asked of isStreamTruncationError() below rather than
                     * compared here, because which codes mean a truncated stream is knowledge
                     * the stream policy already owns and it depends on the ASIO and OpenSSL
                     * versions baselib was built against - g_sslErrorShortRead alone recognizes
                     * only the legacy form, so on a recent stack the peer's truncation was
                     * reported as asio.ssl.stream:1, this returned false and the retry of
                     * TcpConnectionEstablisherConnector::scheduleTaskFinishContinuation was
                     * unreachable
                     *
                     * The transport codes are net::isOrderlyPeerCloseErrorCode()'s to know, and
                     * deliberately not compared here. That is the ORDERLY variant and not
                     * net::isPeerClosedErrorCode(), which is the distinction this predicate turns
                     * on: a peer which closed cleanly mid-handshake is transient and worth another
                     * attempt, while a peer which genuinely reset is refusing and retrying it would
                     * turn a refusal into an attempt storm. A reset therefore stays non-retryable
                     *
                     * ON EVERY PLATFORM, SINCE 2026-09-25. The orderly predicate used to admit the
                     * reset spellings on Windows, on the premise that the stack collapses an orderly
                     * close into them there; that premise was withdrawn on 2026-09-23, and the
                     * re-run which followed found an orderly peer's close arriving as a truncation -
                     * asio.ssl.stream:1 - which the line below still retries. See core/NetUtils.h and
                     * notes/plans/issues/windows-peer-close-error-codes-record.md
                     *
                     * The cost is bounded and unchanged in kind: this runs only while a handshake
                     * is incomplete and only while m_retries < m_maxRetryCount (the connector's
                     * retry, TcpBaseTasks.h), so a peer which ends every attempt this way costs
                     * maxRetryCount + 1 attempts and no more - the same bound already accepted for
                     * a peer which truncates every time
                     */

                    return ( isStreamTruncationError( e.code() ) || net::isOrderlyPeerCloseErrorCode( e.code() ) );
                }
                catch( std::exception& )
                {
                    /*
                     * A failure which is no system error does not say that the peer went away, so it is
                     * not retried. The caller still holds it
                     */
                }

                return false;
            }

            bool isStreamTruncationError( const eh::error_code& errorCode ) NOEXCEPT
            {
                const bool isTruncation = isExpectedSslErrorCode( errorCode );

                if( isTruncation && m_sslStream )
                {
                    /*
                     * Recorded on the stream, so that its shutdown does not wait for a close_notify
                     * which is never coming - see AsioSslStreamWrapper::beginProtocolShutdown( )
                     */

                    m_sslStream -> recordTruncation();
                }

                return isTruncation;
            }

            void scheduleProtocolOperations( SAA_in const std::shared_ptr< ExecutionQueue >& eq )
            {
                BL_UNUSED( eq );

                /*
                 * This task can be scheduled directly only to cover two cases:
                 * 1) Perform SSL handshake only (if needed)
                 * 2) Perform SSL shutdown only (if needed & not invoked already)
                 * All other cases are invalid and the method will throw
                 */

                if( ! hasHandshakeCompletedSuccessfully() )
                {
                    scheduleProtocolTimer();

                    beginProtocolHandshake(
                        []() NOEXCEPT -> bool
                        {
                            /*
                             * Returning false means task should complete once handshake is done
                             */

                            return false;
                        }
                        );

                    return;
                }

                if( isShutdownNeeded() && ! wasShutdownInvoked() )
                {
                    scheduleProtocolTimer();

                    beginProtocolShutdown( nullptr /* eptrIn */ );

                    return;
                }

                BL_THROW(
                    UnexpectedException(),
                    BL_MSG()
                        << "TcpSslSocketAsyncBase task can only be scheduled directly to do handshake or shutdown"
                    );
            }

            /**
             * @brief The forced shutdown of a cancel: TcpSocketCommonBase::shutdownSocket( ) with
             * force - the send side, then a cancel of what is registered - and, while this task's
             * own handshake is running, the receive side too, after the cancel
             *
             * A TLS handshake is a chain of socket operations inside asio, and between one step's
             * completion and the next step's start nothing of it is registered with the reactor: a
             * cancel which lands there reaps nothing, and the next step's read waits for the peer.
             * Once the receive side is shut down that read cannot wait - on Linux the shutdown
             * raises a read event of its own, and a read started after it returns end of stream -
             * so the handshake fails at once and the cancel is not lost. Shut after the cancel, so
             * that a read which is registered is reaped as operation_aborted, as it always was
             *
             * Only during this task's own handshake. Before any application data has passed a
             * receive shutdown loses nothing of value: a peer which sends after it is reset, and
             * what is lost to that is the records of a handshake being abandoned. Past it the
             * receive side stays open, because a consumer's own read would report end of stream,
             * which it takes for the peer's orderly close. See
             * notes/plans/issues/astra2-cs6-lost-forced-cancel-design.md
             *
             * Best effort, as the rest of the forced path: the receive shutdown's error is ignored
             */

            void shutdownSocketOnCancel() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                TcpSocketCommonBase::shutdownSocket( getSocket(), true /* force */ );

                if( m_isOwnHandshakeRunning )
                {
                    eh::error_code ec;

                    getSocket().shutdown( asio::socket_base::shutdown_receive, ec );
                }

                BL_NOEXCEPT_END()
            }

            virtual void cancelTask() OVERRIDE
            {
                if( isChannelOpen() )
                {
                    shutdownSocketOnCancel();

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

            virtual void enhanceException( SAA_in eh::exception& exception ) const OVERRIDE
            {
                base_type::enhanceException( exception );

                /*
                 * Check to enhance the exception with the SSL verify error info if
                 * such is available
                 */

                if( m_sslStream )
                {
                    m_sslStream -> enhanceException( exception );
                }
            }

            virtual bool isExpectedException(
                SAA_in                  const std::exception_ptr&                       eptr,
                SAA_in                  const std::exception&                           exception,
                SAA_in_opt              const eh::error_code*                           ec
                ) NOEXCEPT OVERRIDE
            {
                if( isExpectedSslException( eptr, exception, ec ) )
                {
                    if( m_sslStream )
                    {
                        /*
                         * The code is a truncation, recorded as isStreamTruncationError( ) records it
                         */

                        m_sslStream -> recordTruncation();
                    }

                    return true;
                }

                if(
                    ! m_isHandshakeCompleted &&
                    base_type::isExpectedSocketException( true /* isCancelExpected */, ec )
                    )
                {
                    /*
                     * Any socket exception during the handshake is generally
                     * considered expected
                     */

                    return true;
                }

                return base_type::isExpectedException( eptr, exception, ec );
            }

            virtual void scheduleTask( SAA_in const std::shared_ptr< ExecutionQueue >& eq ) OVERRIDE
            {
                scheduleProtocolOperations( eq );
            }

            virtual bool scheduleTaskFinishContinuation( SAA_in_opt const std::exception_ptr& eptrIn = nullptr ) OVERRIDE
            {
                BL_UNUSED( eptrIn );

                const auto isShutdownCompletedOrNotNeeded =
                    base_type::m_wasSocketShutdownForcefully ||
                    m_scheduledForShutdown ||
                    ! m_isCloseStreamOnTaskFinish ||
                    ! isShutdownNeeded();

                if( isShutdownCompletedOrNotNeeded )
                {
                    if( m_scheduledForShutdown )
                    {
                        /*
                         * If we were invoked after the completion of the shutdown task then
                         * check to (re-)throw the original exception (if any)
                         *
                         * If the shutdown continuation part of the task has generated an exception
                         * then this exception will be chained in the original exception and if not
                         * then it will be logged as a warning and then discarded -- this will be
                         * done by the core task code in notifyReady()
                         */

                        if( m_originalException )
                        {
                            cpp::safeRethrowException( m_originalException );
                        }
                    }

                    return false;
                }

                /*
                 * If we are here that means shutdown of the stream is needed
                 * and m_isCloseStreamOnTaskFinish is set to true, so we must
                 * perform the shutdown
                 *
                 * We also save the original exception, so we can propagate it
                 * later on when the protocol shutdown has completed
                 */

                scheduleProtocolTimer();

                beginProtocolShutdown( eptrIn );

                return true;
            }

            virtual auto onTaskStoppedNothrow(
                SAA_in_opt              const std::exception_ptr&                   eptrIn = nullptr,
                SAA_inout_opt           bool*                                       isExpectedException = nullptr
                ) NOEXCEPT
                -> std::exception_ptr OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                if( m_protocolTimer )
                {
                    /*
                     * Note that the timer must be cancelled here and not when a protocol
                     * operation completes - the shutdown runs as the finish continuation of
                     * the task, i.e. while the task is still Running
                     */

                    m_protocolTimerArming.retire();

                    m_protocolTimer -> cancel();
                }

                if( m_isCloseStreamOnTaskFinish && m_sslStream )
                {
                    TcpSocketCommonBase::shutdownSocket( getSocket() );
                }

                BL_NOEXCEPT_END()

                return base_type::onTaskStoppedNothrow( eptrIn, isExpectedException );
            }

            void beginProtocolShutdown( SAA_in_opt const std::exception_ptr& eptrIn )
            {
                /*
                 * We need to shutdown the SSL stream first
                 * and then the doShutdown handler will end
                 * the task
                 */

                getStream().beginProtocolShutdown(
                    cpp::bind(
                        &this_type::onShutdownCompleted,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        asio::placeholders::error
                        )
                    );

                m_originalException = eptrIn ? eptrIn : m_exception;

                m_scheduledForShutdown = true;
            }

            void onHandshakeCompleted(
                SAA_in          const cpp::bool_callback_t&                         continueCallback,
                SAA_in          const eh::error_code&                               ec
                ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN_CHK_EC()

                m_isHandshakeCompleted = true;

                /*
                 * Cleared BEFORE the continuation, which starts the application phase - a cancel
                 * from there on must leave the receive side open (shutdownSocketOnCancel( ))
                 */

                m_isOwnHandshakeRunning = false;

                getStream().notifyOnSuccessfulHandshakeOrShutdown( true /* isHandshake */ );

                if( continueCallback() )
                {
                    /*
                     * If continueCallback returns true it means the task should not terminate
                     */

                    return;
                }

                BL_TASKS_HANDLER_END()
            }

            void onShutdownCompleted( SAA_in const eh::error_code& ec ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN()

                /*
                 * Check to see if we are doing SSL shutdown from a failure position
                 * (i.e. we already have original exception)
                 *
                 * In that case the SSL shutdown is really best effort and very
                 * likely to fail since the socket is in unknown state and in this
                 * case we should simply ignore any errors coming from SSL shutdown
                 *
                 * i.e. we basically only check to throw the respective error code
                 * exception if there is no original exception already
                 */

                /*
                 * "eof" is expected error during SSL shutdown as explained at
                 * http://stackoverflow.com/questions/25587403/boost-asio-ssl-async-shutdown-always-finishes-with-an-error
                 */

                if( ec && asio::error::eof != ec )
                {
                    auto exception = BL_EXCEPTION(
                        SystemException::create( ec, BL_SYSTEM_ERROR_DEFAULT_MSG ),
                        BL_SYSTEM_ERROR_DEFAULT_MSG
                        );

                    this -> enhanceException( exception );

                    if( ! isExpectedException( nullptr /* eptr */, exception, &ec ) )
                    {
                        if( m_originalException )
                        {
                            /*
                             * Just log the extra exception as we want to propagate the original one
                             */

                            BL_LOG_MULTILINE(
                                Logging::debug(),
                                BL_MSG()
                                    << "Unexpected exception during SSL shutdown; exception details:\n"
                                    << eh::diagnostic_information( exception )
                                );
                        }
                        else
                        {
                            BL_TASKS_HANDLER_CHK_EC( ec )
                        }
                    }
                }

                getStream().notifyOnSuccessfulHandshakeOrShutdown( false /* isHandshake */ );

                BL_TASKS_HANDLER_END()
            }

        public:

            bool hasHandshakeCompletedSuccessfully() const NOEXCEPT
            {
                return m_sslStream && m_sslStream -> hasHandshakeCompletedSuccessfully();
            }

            bool hasShutdownCompletedSuccessfully() const NOEXCEPT
            {
                return m_sslStream && m_sslStream -> hasShutdownCompletedSuccessfully();
            }

            bool wasShutdownInvoked() const NOEXCEPT
            {
                return m_sslStream && m_sslStream -> wasShutdownInvoked();
            }

            bool isShutdownNeeded() const NOEXCEPT
            {
                if( base_type::m_wasSocketShutdownForcefully )
                {
                    return false;
                }

                return hasHandshakeCompletedSuccessfully() && ! wasShutdownInvoked();
            }

            /**
             * @brief Sets the deadline for the TLS handshake and for the TLS shutdown
             *
             * A zero or special duration disables it
             */

            void setProtocolTimeout( SAA_in const time::time_duration& protocolTimeout ) NOEXCEPT
            {
                m_protocolTimeout = protocolTimeout;
            }

            const time::time_duration& getProtocolTimeout() const NOEXCEPT
            {
                return m_protocolTimeout;
            }

            std::string safeRemoteEndpointId() const
            {
                return net::safeRemoteEndpointId( getSocket() );
            }

            /**
             * @brief Same as safeRemoteEndpointId() above, but it never retries and never blocks
             */

            std::string remoteEndpointIdNoWait() const
            {
                if( ! isSocketCreated() )
                {
                    return "<unknown>";
                }

                return net::remoteEndpointIdNoWait( getSocket() );
            }

            void attachStream( SAA_in stream_ref&& stream ) NOEXCEPT
            {
                onStreamChanging( stream );

                m_sslStream = BL_PARAM_FWD( stream );

                m_isOwnHandshakeRunning = false;
            }

            stream_ref detachStream() NOEXCEPT
            {
                onStreamChanging( nullptr );

                auto stream = std::move( m_sslStream );

                m_isOwnHandshakeRunning = false;

                return stream;
            }

            void chkToCloseSocket()
            {
                if( isChannelOpen() )
                {
                    TcpSocketCommonBase::shutdownSocket( getSocket() );
                }
            }

            static bool isExpectedSslErrorCode( SAA_in_opt const eh::error_code& ec ) NOEXCEPT
            {
                /*
                 * A new SSL error category and a new error code were defined in the latest ASIO
                 * (asio::ssl::error::stream_category and asio::ssl::error::stream_truncated),
                 * but only when compiled with more recent SSL library which allows to better
                 * deal with and better handle SSL stream truncation errors, but we don't want
                 * to use these directly yet as that would make baselib incompatible with older
                 * versions of SSL and ASIO thus the hard-coding below
                 *
                 * TODO: at some point when we no longer want to support older versions of
                 * SSL and ASIO this hard-coded check can be removed
                 */

                if(
                    std::string( "asio.ssl.stream" ) == ec.category().name() &&
                    ec.value() == 1
                    )
                {
                    return true;
                }

                return ec == g_sslErrorShortRead;
            }

            static bool isExpectedSslException(
                SAA_in                  const std::exception_ptr&                       eptr,
                SAA_in                  const std::exception&                           exception,
                SAA_in_opt              const eh::error_code*                           ec
                ) NOEXCEPT
            {
                BL_UNUSED( eptr );
                BL_UNUSED( exception );

                return ec && isExpectedSslErrorCode( *ec );
            }

            static bool isExpectedProtocolException(
                SAA_in                  const std::exception_ptr&                       eptr,
                SAA_in                  const std::exception&                           exception,
                SAA_in_opt              const eh::error_code*                           ec
                ) NOEXCEPT
            {
                return isExpectedSslException( eptr, exception, ec );
            }
        };

        typedef TcpSslSocketAsyncBaseT<> TcpSslSocketAsyncBase;


        /*
         * Newer versions of OpenSSL do not define this value (as it is not used there) and
         * thus we need to check and define it ourselves to make the work uniformly and keep
         * it backward compatible with the older versions of OpenSSL
         */

        #ifndef SSL_R_SHORT_READ
        #define SSL_R_SHORT_READ 219
        #endif

        BL_DEFINE_STATIC_MEMBER( TcpSslSocketAsyncBaseT, const eh::error_code, g_sslErrorShortRead ) =
            eh::error_code( ERR_PACK( ERR_LIB_SSL, 0, SSL_R_SHORT_READ ), asio::error::get_ssl_category() );

    } // tasks

} // bl

#endif /* __BL_TASKS_TCPSSLBASETASKS_H_ */
