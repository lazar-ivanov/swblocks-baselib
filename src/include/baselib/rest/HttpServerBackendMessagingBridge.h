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

#ifndef __BL_REST_HTTPSERVERBACKENDMESSAGINGBRIDGE_H_
#define __BL_REST_HTTPSERVERBACKENDMESSAGINGBRIDGE_H_

#include <baselib/rest/RestUtils.h>

#include <baselib/messaging/ForwardingBackendProcessingFactory.h>
#include <baselib/messaging/ForwardingBackendSharedState.h>
#include <baselib/messaging/MessagingUtils.h>
#include <baselib/messaging/MessagingClientObject.h>
#include <baselib/messaging/BackendProcessingBase.h>
#include <baselib/messaging/BrokerErrorCodes.h>
#include <baselib/messaging/AsyncBlockDispatcher.h>
#include <baselib/messaging/MessagingClientBlockDispatch.h>
#include <baselib/messaging/MessagingClientFactory.h>

#include <baselib/httpserver/ServerBackendProcessing.h>
#include <baselib/httpserver/Request.h>
#include <baselib/httpserver/Response.h>

#include <baselib/tasks/Task.h>
#include <baselib/tasks/TaskBase.h>
#include <baselib/tasks/TasksUtils.h>

#include <baselib/data/eh/ServerErrorHelpers.h>
#include <baselib/data/models/JsonMessaging.h>
#include <baselib/data/models/Http.h>
#include <baselib/data/DataBlock.h>

#include <baselib/http/HeaderList.h>
#include <baselib/http/Globals.h>

#include <baselib/core/StringUtils.h>
#include <baselib/core/Uuid.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

namespace bl
{
    namespace rest
    {
        template
        <
            typename E = void
        >
        class HttpServerBackendMessagingBridgeT :
            public httpserver::ServerBackendProcessing,
            public messaging::AsyncBlockDispatcher,
            public om::Disposable
        {
            BL_DECLARE_OBJECT_IMPL_NO_DESTRUCTOR( HttpServerBackendMessagingBridgeT )

            BL_QITBL_BEGIN()
                BL_QITBL_ENTRY( httpserver::ServerBackendProcessing )
                BL_QITBL_ENTRY( messaging::AsyncBlockDispatcher )
                BL_QITBL_ENTRY( om::Disposable )
            BL_QITBL_END( httpserver::ServerBackendProcessing )

        protected:

            enum : long
            {
                TIMEOUT_PRUNE_TIMER_IN_SECONDS = 5L,
            };

            enum : long
            {
                TIMEOUT_CANCEL_REQUESTS_TIMER_IN_MILLISECONDS = 200L,
            };

            enum : std::size_t
            {
                /*
                 * The maximum number of requests which can be in progress at once. One more is
                 * answered with a 503
                 */

                MAX_REQUESTS_IN_FLIGHT = 16384U,
            };

            enum : int
            {
                /*
                 * The status of a request which is too large (RFC 9110 15.5.14). It has no name in
                 * http/Globals.h
                 */

                HTTP_CLIENT_ERROR_CONTENT_TOO_LARGE = 413,
            };

            static const std::string                                            g_healthCheckUri;
            static const std::string                                            g_healthCheckTaskName;

            template
            <
                typename E2 = void
            >
            class SharedStateT : public om::DisposableObjectBase
            {
            protected:

                class Info
                {
                    BL_CTR_DEFAULT( Info, public )

                public:

                    tasks::CompletionCallback                                   callback;
                    om::ObjPtr< data::DataBlock >                               response;
                    time::ptime                                                 utcRegisteredAt;

                    /*
                     * Set when the wait task has registered for this conversation id. Until then
                     * the entry only holds the place which the request got before it was sent
                     */

                    cpp::ScalarTypeIniter< bool >                               isRegistered;

                    /*
                     * Set by the first reply, or by a cancel if that comes first. What comes behind
                     * it is ignored
                     */

                    cpp::ScalarTypeIniter< bool >                               isCompleted;

                    Info( SAA_inout Info&& other ) NOEXCEPT
                    {
                        swap( BL_PARAM_FWD( other ) );
                    }

                    Info& operator=( SAA_inout Info&& other ) NOEXCEPT
                    {
                        swap( BL_PARAM_FWD( other ) );

                        return *this;
                    }

                    void swap( SAA_inout Info&& other ) NOEXCEPT
                    {
                        callback.swap( other.callback );
                        response.swap( other.response );
                        std::swap( utcRegisteredAt, other.utcRegisteredAt );
                        std::swap( isRegistered.lvalue(), other.isRegistered.lvalue() );
                        std::swap( isCompleted.lvalue(), other.isCompleted.lvalue() );
                    }

                };

                typedef std::unordered_map
                <
                    uuid_t                          /* conversationId */,
                    Info                            /* info */
                >
                requests_map_t;

                typedef om::ObjPtrCopyable< data::DataBlock >                   data_ptr_t;
                typedef om::ObjPtrCopyable< httpserver::Request >               request_ptr_t;
                typedef SharedStateT< E2 >                                      this_type;

                /**
                 * LocalDispatchingTask - task to implement the message dispatching and
                 * waiting for a response
                 */

                template
                <
                    typename E3 = void
                >
                class LocalDispatchingTaskT : public tasks::WrapperTaskBase
                {
                    BL_DECLARE_OBJECT_IMPL_NO_DESTRUCTOR( LocalDispatchingTaskT )

                protected:

                    typedef tasks::WrapperTaskBase                                  base_type;
                    typedef SharedStateT< E2 >                                      shared_state_t;

                    const uuid_t                                                    m_conversationId;
                    const om::ObjPtr< data::DataBlock >                             m_dataBlock;
                    const om::ObjPtr< shared_state_t >                              m_sharedState;
                    const om::ObjPtr< tasks::Task >                                 m_prepareMessageTask;
                    const om::ObjPtr< tasks::Task >                                 m_sendMessageTask;
                    const om::ObjPtr< tasks::Task >                                 m_waitingResponse;

                    LocalDispatchingTaskT(
                        SAA_in              const uuid_t&                           conversationId,
                        SAA_in              om::ObjPtr< data::DataBlock >&&         dataBlock,
                        SAA_in              om::ObjPtr< shared_state_t >&&          sharedState,
                        SAA_in              om::ObjPtr< tasks::Task >&&             prepareMessageTask,
                        SAA_in              om::ObjPtr< tasks::Task >&&             sendMessageTask,
                        SAA_in              om::ObjPtr< tasks::Task >&&             waitingResponse
                        )
                        :
                        m_conversationId( conversationId ),
                        m_dataBlock( BL_PARAM_FWD( dataBlock ) ),
                        m_sharedState( BL_PARAM_FWD( sharedState ) ),
                        m_prepareMessageTask( BL_PARAM_FWD( prepareMessageTask ) ),
                        m_sendMessageTask( BL_PARAM_FWD( sendMessageTask ) ),
                        m_waitingResponse( BL_PARAM_FWD( waitingResponse ) )
                    {
                        m_wrappedTask = om::copy( m_prepareMessageTask );
                    }

                    ~LocalDispatchingTaskT() NOEXCEPT
                    {
                        BL_NOEXCEPT_BEGIN()

                        /*
                         * The returned data block, if not already consumed, is simply discarded
                         */

                        ( void ) m_sharedState -> closeRequest( m_conversationId );

                        BL_NOEXCEPT_END()
                    }

                    virtual om::ObjPtr< tasks::Task > continuationTask() OVERRIDE
                    {
                        auto task = base_type::handleContinuationForward();

                        if( task )
                        {
                            return task;
                        }

                        const auto eptr = exception();

                        /*
                         * A cancel can come on another thread at any time, and it reads the wrapped task
                         */

                        BL_MUTEX_GUARD( m_lock );

                        if( eptr || om::areEqual( m_wrappedTask, m_waitingResponse ) )
                        {
                            return nullptr;
                        }

                        /*
                         * If we are here that means we have to execute either the send message
                         * task or the wait for response task
                         */

                        m_wrappedTask = om::areEqual( m_wrappedTask, m_prepareMessageTask ) ?
                            om::copy( m_sendMessageTask ) : om::copy( m_waitingResponse );

                        return om::copyAs< tasks::Task >( this );
                    }

                public:

                    auto conversationId() const NOEXCEPT -> const uuid_t&
                    {
                        return m_conversationId;
                    }
                };

                typedef om::ObjectImpl< LocalDispatchingTaskT<> >               task_t;

                const om::ObjPtr< tasks::TaskControlTokenRW >                   m_controlToken;
                const om::ObjPtr< messaging::BackendProcessing >                m_messagingBackend;

                const uuid_t                                                    m_sourcePeerId;
                const uuid_t                                                    m_targetPeerId;
                const om::ObjPtr< data::datablocks_pool_type >                  m_dataBlocksPool;
                const std::unordered_set< std::string >                         m_tokenCookieNames;
                const std::string                                               m_tokenTypeDefault;
                const std::string                                               m_tokenDataDefault;

                const time::time_duration                                       m_requestTimeout;
                const bool                                                      m_serverAuthenticationRequired;
                const std::string                                               m_expectedSecurityId;
                const bool                                                      m_logUnauthorizedMessages;

                std::vector< uuid_t /* conversationId */ >                      m_scheduledForCancel;

                /*
                 * The gateway's own requests, each from before it is sent until its task is gone, or
                 * until it has timed out, and nothing else
                 */

                requests_map_t                                                  m_requestsInFlight;
                os::mutex                                                       m_lock;
                /*
                 * Note that the flag is read without the lock from the health check and from
                 * the completion paths, so it must be atomic
                 */

                std::atomic< bool >                                             m_isDisposed;

                void chkIfDisposed()
                {
                    BL_CHK_T(
                        true,
                        m_isDisposed.load(),
                        UnexpectedException(),
                        BL_MSG()
                            << "The backend shared state was disposed already"
                        );
                }

                /**
                 * @brief What a request which is cancelled fails with
                 *
                 * It is made here, and not among the arguments of the call which hands it on. The exception which
                 * it is copied from shares the error infos with it and counts them with a plain int, so that one
                 * has to be gone before another thread gets the copy. And each request gets one of its own: the
                 * connection which it came on writes into the error infos when it reports the failure
                 */

                static auto makeCancelFailure() -> std::exception_ptr
                {
                    return std::make_exception_ptr(
                        SystemException::create( asio::error::operation_aborted, BL_SYSTEM_ERROR_DEFAULT_MSG )
                        );
                }

                /**
                 * @brief What a request fails with whose time is over. The server answers a 504 to it, as to one which
                 * is cancelled. It is a function for the reason which makeCancelFailure( ) gives
                 */

                auto makeTimeoutFailure() const -> std::exception_ptr
                {
                    const auto message = resolveMessage(
                        BL_MSG()
                            << "The backend did not answer within "
                            << m_requestTimeout
                        );

                    return std::make_exception_ptr( SystemException::create( asio::error::timed_out, message ) );
                }

                /**
                 * @brief Ends the requests, each with a failure of its own, which makeFailure makes
                 */

                static void cancelRequestsNoThrow(
                    SAA_inout           requests_map_t&&                                        requests,
                    SAA_in              const cpp::function< std::exception_ptr () >&           makeFailure
                    ) NOEXCEPT
                {
                    BL_NOEXCEPT_BEGIN()

                    if( requests.empty() )
                    {
                        return;
                    }

                    for( auto& pair : requests )
                    {
                        auto& info = pair.second;

                        if( info.callback )
                        {
                            info.callback( makeFailure() );
                        }

                        info.response.reset();
                        info.utcRegisteredAt = time::neg_infin;
                    }

                    BL_NOEXCEPT_END()
                }

                auto getRequestsToDisposeInternal() NOEXCEPT -> requests_map_t
                {
                    requests_map_t requestsInFlight;

                    if( ! m_isDisposed )
                    {
                        m_requestsInFlight.swap( requestsInFlight );

                        m_isDisposed = true;
                    }

                    return requestsInFlight;
                }

                auto getExpiredRequestsInternal() -> requests_map_t
                {
                    requests_map_t expiredRequests;

                    BL_MUTEX_GUARD( m_lock );

                    const auto now = time::microsec_clock::universal_time();

                    for( auto& pair : m_requestsInFlight )
                    {
                        /*
                         * A request which has its answer already, or is not sent yet, waits for nothing.
                         * Its task gives the place back
                         */

                        const auto& info = pair.second;

                        if( info.isRegistered && ! info.isCompleted && now - info.utcRegisteredAt > m_requestTimeout )
                        {
                            expiredRequests.emplace( pair.first, std::move( pair.second ) );
                        }
                    }

                    if( ! expiredRequests.empty() )
                    {
                        for( const auto& pair : expiredRequests )
                        {
                            m_requestsInFlight.erase( pair.first );
                        }
                    }

                    return expiredRequests;
                }

                /**
                 * @brief Refuses a request with an answer of the gateway's own
                 */

                static void refuseRequest(
                    SAA_in              const int                                               httpStatusCode,
                    SAA_in              const MessageBuffer&                                    message
                    )
                {
                    BL_THROW(
                        BL_MAKE_USER_FRIENDLY( HttpServerException() )
                            << eh::errinfo_http_status_code( httpStatusCode ),
                        message
                        );
                }

                SharedStateT(
                    SAA_in_opt          om::ObjPtr< tasks::TaskControlTokenRW >&&               controlToken,
                    SAA_in              om::ObjPtr< messaging::BackendProcessing >&&            messagingBackend,
                    SAA_in              const uuid_t&                                           sourcePeerId,
                    SAA_in              const uuid_t&                                           targetPeerId,
                    SAA_in              om::ObjPtr< data::datablocks_pool_type >&&              dataBlocksPool,
                    SAA_in              std::unordered_set< std::string >&&                     tokenCookieNames,
                    SAA_in_opt          std::string&&                                           tokenTypeDefault,
                    SAA_in_opt          std::string&&                                           tokenDataDefault,
                    SAA_in              const time::time_duration&                              requestTimeout,
                    SAA_in              const bool                                              serverAuthenticationRequired,
                    SAA_in_opt          std::string&&                                           expectedSecurityId,
                    SAA_in_opt          const bool                                              logUnauthorizedMessages = false
                    )
                    :
                    m_controlToken( BL_PARAM_FWD( controlToken ) ),
                    m_messagingBackend( BL_PARAM_FWD( messagingBackend ) ),
                    m_sourcePeerId( sourcePeerId ),
                    m_targetPeerId( targetPeerId ),
                    m_dataBlocksPool( BL_PARAM_FWD( dataBlocksPool ) ),
                    m_tokenCookieNames( BL_PARAM_FWD( tokenCookieNames ) ),
                    m_tokenTypeDefault( BL_PARAM_FWD( tokenTypeDefault ) ),
                    m_tokenDataDefault( BL_PARAM_FWD( tokenDataDefault ) ),
                    m_requestTimeout( requestTimeout ),
                    m_serverAuthenticationRequired( serverAuthenticationRequired ),
                    m_expectedSecurityId( str::to_lower_copy( expectedSecurityId ) ),
                    m_logUnauthorizedMessages( logUnauthorizedMessages ),
                    m_isDisposed( false )
                {
                    BL_LOG(
                        Logging::debug(),
                        BL_MSG()
                            << "HTTP gateway health check URI: "
                            << g_healthCheckUri
                        );
                }

                ~SharedStateT() NOEXCEPT
                {
                    BL_NOEXCEPT_BEGIN()

                    if( ! m_isDisposed )
                    {
                        BL_LOG(
                            Logging::warning(),
                            BL_MSG()
                                << "HttpServerBackendMessagingBridgeT::~SharedStateT() is being "
                                << "called without the object being disposed"
                            );
                    }

                    cancelRequestsNoThrow( getRequestsToDisposeInternal(), &this_type::makeCancelFailure );

                    BL_NOEXCEPT_END()
                }

            public:

                auto messagingBackend() const NOEXCEPT -> const om::ObjPtr< messaging::BackendProcessing >&
                {
                    return m_messagingBackend;
                }

                auto sourcePeerId() const NOEXCEPT -> const uuid_t&
                {
                    return m_sourcePeerId;
                }

                /*
                 * om::Disposable
                 */

                virtual void dispose() NOEXCEPT OVERRIDE
                {
                    BL_NOEXCEPT_BEGIN()

                    requests_map_t requestsInFlight;

                    {
                        BL_MUTEX_GUARD( m_lock );

                        getRequestsToDisposeInternal().swap( requestsInFlight );
                    }

                    /*
                     * m_lock must NOT be held across the backend dispose below; it blocks until
                     * the messaging client's execution queue drains, and tasks in that queue
                     * complete requests via closeRequest() and completeRequest(), which acquire
                     * m_lock. Holding it here deadlocks: the queue cannot drain until the lock
                     * is released, and the lock is not released until the queue drains.
                     *
                     * The map swap above is what makes releasing the lock safe -- it sets
                     * m_isDisposed and leaves the table empty, so those completions find nothing
                     * to do and unwind immediately.
                     */

                    m_messagingBackend -> dispose();

                    cancelRequestsNoThrow( std::move( requestsInFlight ), &this_type::makeCancelFailure );

                    BL_NOEXCEPT_END()
                }

                /**
                 * @brief Takes a place in the table, before the request is sent. So the limit is exact, and a
                 * request which is refused never reaches a backend
                 */

                void reserveRequest( SAA_in const uuid_t& conversationId )
                {
                    BL_MUTEX_GUARD( m_lock );

                    /*
                     * Under the lock, so that nothing comes into the table of a state which was disposed
                     */

                    chkIfDisposed();

                    if( m_requestsInFlight.size() >= MAX_REQUESTS_IN_FLIGHT )
                    {
                        refuseRequest(
                            http::Parameters::HTTP_SERVER_ERROR_SERVICE_UNAVAILABLE,
                            BL_MSG()
                                << "The server has too many requests in progress"
                            );
                    }

                    m_requestsInFlight.emplace( conversationId, Info() );
                }

                bool registerRequest(
                    SAA_in              const uuid_t&                                           conversationId,
                    SAA_in              const tasks::CompletionCallback&                        onReady
                    )
                {
                    BL_MUTEX_GUARD( m_lock );

                    chkIfDisposed();

                    const auto pos = m_requestsInFlight.find( conversationId );

                    BL_CHK(
                        true,
                        pos == m_requestsInFlight.end(),
                        BL_MSG()
                            << "A request waits for its reply and has no place in the table"
                        );

                    auto& info = pos -> second;

                    if( info.isCompleted )
                    {
                        /*
                         * The data was already received and completeRequest has been
                         * called already
                         *
                         * Return false to let the wait task complete synchronously
                         */

                        return false;
                    }

                    info.callback = onReady;
                    info.utcRegisteredAt = time::microsec_clock::universal_time();
                    info.isRegistered = true;

                    return true;
                }

                /**
                 * @brief The reply to a request, or its cancel. The first one counts, and one for a request which is
                 * not in the table is dropped: it is late, or it is not for this gateway
                 *
                 * A reply can come before the request has registered itself. It is kept for that
                 *
                 * And one can come while dispose( ) is draining the messaging backend (see the note there), after the
                 * table has been taken over. It must unwind quietly, as closeRequest( ) does, rather than fail the
                 * dispatch task with an exception
                 */

                void completeRequest(
                    SAA_in              const uuid_t&                           conversationId,
                    SAA_in_opt          const data_ptr_t&                       dataBlock,
                    SAA_in_opt          const std::exception_ptr&               eptr
                    )
                {
                    tasks::CompletionCallback onReady;

                    {
                        BL_MUTEX_GUARD( m_lock );

                        if( m_isDisposed )
                        {
                            return;
                        }

                        const auto pos = m_requestsInFlight.find( conversationId );

                        if( pos == m_requestsInFlight.end() || pos -> second.isCompleted )
                        {
                            BL_LOG(
                                Logging::debug(),
                                BL_MSG()
                                    << "Dropping what came for conversation id "
                                    << conversationId
                                    << ", which "
                                    << ( pos == m_requestsInFlight.end() ? "is not in progress" : "has its reply" )
                                );

                            return;
                        }

                        auto& info = pos -> second;

                        info.response = om::copy( dataBlock );
                        info.isCompleted = true;

                        onReady = std::move( info.callback );
                    }

                    if( onReady )
                    {
                        onReady( eptr );
                    }
                }

                void scheduleForCancel( SAA_in const uuid_t& conversationId ) NOEXCEPT
                {
                    BL_NOEXCEPT_BEGIN()

                    BL_MUTEX_GUARD( m_lock );

                    m_scheduledForCancel.push_back( conversationId );

                    BL_NOEXCEPT_END()
                }

                /**
                 * @brief Takes a request out of the table, with its reply if there is one
                 */

                auto closeRequest( SAA_in const uuid_t& conversationId ) NOEXCEPT
                    -> om::ObjPtr< data::DataBlock >
                {
                    /*
                     * The task of a request whose reply was fetched calls it once more, and then there is
                     * nothing left to do
                     */

                    om::ObjPtr< data::DataBlock > result;

                    BL_NOEXCEPT_BEGIN()

                    tasks::CompletionCallback onReady;

                    {
                        BL_MUTEX_GUARD( m_lock );

                        const auto pos = m_requestsInFlight.find( conversationId );

                        if( pos != m_requestsInFlight.end() )
                        {
                            result = std::move( pos -> second.response );
                            onReady = std::move( pos -> second.callback );

                            m_requestsInFlight.erase( pos );
                        }
                    }

                    if( onReady )
                    {
                        onReady( makeCancelFailure() );
                    }

                    BL_NOEXCEPT_END()

                    return result;
                }

                auto onTimer() -> time::time_duration
                {
                    cancelRequestsNoThrow(
                        getExpiredRequestsInternal(),
                        [ this ]() -> std::exception_ptr
                        {
                            return makeTimeoutFailure();
                        }
                        );

                    /*
                     * If the messaging backend gets disconnected we should
                     * request shutdown of the server
                     */

                    if( m_controlToken && ! m_messagingBackend -> isConnected() )
                    {
                        m_controlToken -> requestCancel();
                    }

                    return time::seconds( TIMEOUT_PRUNE_TIMER_IN_SECONDS );
                }

                auto onCheckCancelRequestsTimer() -> time::time_duration
                {
                    std::vector< uuid_t /* conversationId */ > scheduledForCancel;

                    {
                        BL_MUTEX_GUARD( m_lock );

                        if( ! m_scheduledForCancel.empty() )
                        {
                            m_scheduledForCancel.swap( scheduledForCancel );
                        }
                    }

                    if( ! scheduledForCancel.empty() )
                    {
                        for( const auto& conversationId : scheduledForCancel )
                        {
                            completeRequest( conversationId, nullptr /* dataBlock */, makeCancelFailure() );
                        }
                    }

                    return time::milliseconds( TIMEOUT_CANCEL_REQUESTS_TIMER_IN_MILLISECONDS );
                }

                /**
                 * @brief What the log shows of a message which is refused: who has sent it, and what for
                 *
                 * The fields are named one by one and go into a message of their own. A copy with something taken out
                 * would not do: the data model keeps each property which it does not know and writes it out again, and
                 * anybody can send such a message. What is left out can have credentials in it, such as the cookies of
                 * a reply and the token of its sender (point 32 of
                 * notes/plans/issues/http2-branch-review-2026-12-31-record.md)
                 */

                static auto brokerProtocolForLog(
                    SAA_in              const om::ObjPtr< dm::messaging::BrokerProtocol >&      brokerProtocol
                    )
                    -> std::string
                {
                    const auto shown = dm::messaging::BrokerProtocol::createInstance();

                    shown -> messageType( cpp::copy( brokerProtocol -> messageType() ) );
                    shown -> messageId( cpp::copy( brokerProtocol -> messageId() ) );
                    shown -> conversationId( cpp::copy( brokerProtocol -> conversationId() ) );
                    shown -> sourcePeerId( cpp::copy( brokerProtocol -> sourcePeerId() ) );
                    shown -> targetPeerId( cpp::copy( brokerProtocol -> targetPeerId() ) );

                    const auto& identity = brokerProtocol -> principalIdentityInfo();

                    if( identity && identity -> securityPrincipal() )
                    {
                        auto shownPrincipal = dm::messaging::SecurityPrincipal::createInstance();

                        shownPrincipal -> sid( cpp::copy( identity -> securityPrincipal() -> sid() ) );

                        auto shownIdentity = dm::messaging::PrincipalIdentityInfo::createInstance();

                        shownIdentity -> securityPrincipal( std::move( shownPrincipal ) );
                        shown -> principalIdentityInfo( std::move( shownIdentity ) );
                    }

                    return dm::DataModelUtils::getDocAsPrettyJsonString( shown );
                }

                void processIncomingMessage( SAA_in const om::ObjPtrCopyable< data::DataBlock >& data )
                {
                    const auto pair =
                        messaging::MessagingUtils::deserializeBlockToObjects( data, true /* brokerProtocolOnly */ );

                    const auto& brokerProtocol = pair.first;

                    const auto conversationId = uuids::string2uuid( brokerProtocol -> conversationId() );

                    if( m_serverAuthenticationRequired )
                    {
                        if(
                            nullptr == brokerProtocol -> principalIdentityInfo() ||
                            nullptr == brokerProtocol -> principalIdentityInfo() -> securityPrincipal()
                            )
                        {
                            if( m_logUnauthorizedMessages )
                            {
                                BL_LOG_MULTILINE(
                                    Logging::debug(),
                                    BL_MSG()
                                        << "\n**********************************************\n\n"
                                        << "Unauthenticated message received from peer"
                                        << "\n\nBroker protocol message, without what may be secret:\n"
                                        << brokerProtocolForLog( brokerProtocol )
                                        << "\n\nPayload message size is: "
                                        << data -> offset1()
                                        << "\n\n"
                                    );
                            }

                            /*
                             * Unauthenticated message, but server authentication is required
                             * - simply ignore it
                             */

                            return;
                        }

                        const auto& principal = brokerProtocol -> principalIdentityInfo() -> securityPrincipal();

                        if(
                            ! m_expectedSecurityId.empty() &&
                            m_expectedSecurityId != str::to_lower_copy( principal -> sid() )
                            )
                        {
                            if( m_logUnauthorizedMessages )
                            {
                                BL_LOG_MULTILINE(
                                    Logging::debug(),
                                    BL_MSG()
                                        << "\n**********************************************\n\n"
                                        << "Authenticated message received from peer but not match the expected security id "
                                        << str::quoteString( m_expectedSecurityId )
                                        << "\n\nBroker protocol message, without what may be secret:\n"
                                        << brokerProtocolForLog( brokerProtocol )
                                        << "\n\nPayload message size is: "
                                        << data -> offset1()
                                        << "\n\n"
                                    );
                            }

                            /*
                             * Authenticated message, but does not match the expected security id
                             * - simply ignore it
                             */

                            return;
                        }
                    }

                    completeRequest( conversationId, data, std::exception_ptr() );
                }

                void prepareMessageDataBlock(
                    SAA_in              const uuid_t&                                           conversationId,
                    SAA_in              const data_ptr_t&                                       dataBlock,
                    SAA_in              const request_ptr_t&                                    request
                    )
                {
                    using namespace bl::messaging;
                    using namespace bl::tasks;

                    reserveRequest( conversationId );

                    std::string tokenData;

                    const auto& requestHeaders = request -> headers();

                    const auto pos = std::find_if(
                        requestHeaders.begin(),
                        requestHeaders.end(),
                        []( SAA_in const std::pair<std::string, std::string>& pair ) -> bool
                        {
                            return http::HeaderList::equalsIgnoreCase( pair.first, http::HttpHeader::g_cookie );
                        }
                        );

                    if( pos != std::end( requestHeaders ) )
                    {
                        /*
                         * Cookies are a list of semicolon separated tokens where each
                         * token is typically in 'name=value' format, but it could simply
                         * be anything / just value
                         *
                         * We are only interested to get the cookies which are in the
                         * name=value format and where the name is one of the values in
                         * m_tokenCookieNames set
                         */

                        std::vector< std::string > cookies;
                        str::split( cookies, pos -> second /* The 'Cookie' header */, str::is_equal_to( ';' ) );

                        std::vector< std::string > tokenElements;

                        for( auto& cookie : cookies )
                        {
                            /*
                             * Not by the global locale, which may take the last octet of a character for
                             * white space
                             */

                            cookie = str::ascii::trim_ws_copy( cookie );

                            if( cookie.empty() )
                            {
                                continue;
                            }

                            if( m_tokenCookieNames.find( cookie ) != std::end( m_tokenCookieNames ) )
                            {
                                tokenElements.emplace_back( std::move( cookie ) );
                                continue;
                            }

                            const auto pos = cookie.find( '=' );

                            if( std::string::npos != pos && 0U != pos )
                            {
                                const auto name = cookie.substr( 0, pos );

                                if( m_tokenCookieNames.find( name ) != std::end( m_tokenCookieNames ) )
                                {
                                    tokenElements.emplace_back( std::move( cookie ) );
                                }
                            }
                        }

                        if( tokenElements.empty() )
                        {
                            tokenData = m_tokenDataDefault;
                        }
                        else
                        {
                            tokenData = str::joinFormatted(
                                tokenElements,
                                ";"             /* separator */,
                                ";"             /* lastSeparator */
                                );
                        }
                    }
                    else
                    {
                        tokenData = m_tokenDataDefault;
                    }

                    const auto brokerProtocol = MessagingUtils::createBrokerProtocolMessage(
                        MessageType::AsyncRpcDispatch,
                        conversationId,
                        m_tokenTypeDefault,
                        tokenData
                        );

                    /*
                     * Prepare the HTTP request metadata and send it as pass through data in the
                     * broker protocol part of the message
                     */

                    const auto requestMetadata = dm::http::HttpRequestMetadata::createInstance();

                    requestMetadata -> method( request -> method() );
                    requestMetadata -> urlPath( request -> uri() );

                    for( const auto& header : requestHeaders )
                    {
                        /*
                         * The metadata goes out as JSON, which is UTF-8. A header can hold any octets
                         * above 127, and a backend refuses the whole document for one which is not
                         */

                        if( ! RestUtils::isUtf8( header.second ) )
                        {
                            refuseRequest(
                                http::Parameters::HTTP_CLIENT_ERROR_BAD_REQUEST,
                                BL_MSG()
                                    << "The value of header '"
                                    << header.first
                                    << "' is not valid UTF-8"
                                );
                        }

                        requestMetadata -> headersLvalue().emplace(
                            header.first        /* name */,
                            header.second       /* value */
                            );
                    }

                    const auto requestMetadataPayload =
                        dm::http::HttpRequestMetadataPayload::createInstance();

                    requestMetadataPayload -> httpRequestMetadata( std::move( requestMetadata ) );

                    brokerProtocol -> passThroughUserData(
                        dm::DataModelUtils::castTo< bl::dm::Payload >( requestMetadataPayload )
                        );

                    const auto protocolDataString =
                        dm::DataModelUtils::getDocAsPackedJsonString( brokerProtocol );

                    /*
                     * The body goes first, and what describes the request behind it. Both have to fit
                     */

                    const auto& requestBody = request -> body();

                    if( ! RestUtils::fitsBlock( dataBlock, requestBody.size(), protocolDataString ) )
                    {
                        refuseRequest(
                            HTTP_CLIENT_ERROR_CONTENT_TOO_LARGE,
                            BL_MSG()
                                << "The request is too large"
                            );
                    }

                    if( requestBody.size() )
                    {
                        dataBlock -> write( requestBody.c_str(), requestBody.size() );
                        dataBlock -> setOffset1( dataBlock -> size() );
                    }

                    dataBlock -> write( protocolDataString.c_str(), protocolDataString.size() );
                }

                auto createProcessingTask( SAA_in const om::ObjPtr< httpserver::Request >& request )
                    -> om::ObjPtr< tasks::Task >
                {
                    using namespace bl::messaging;
                    using namespace bl::tasks;

                    chkIfDisposed();

                    const auto dataBlock = data::DataBlock::get( m_dataBlocksPool );

                    if( bl::str::iequals( request -> uri(), g_healthCheckUri ) )
                    {
                        /*
                         * Support for non-authenticated client health check request at predefined URI.
                         * Note that this check doesn't verify if messaging broker connections
                         * are successful neither if target peer service(s) are healthy.
                         * It simply guarantees that HTTP gateway can accept client connections.
                         */

                        return tasks::SimpleTaskImpl::createInstance< tasks::Task >(
                            cpp::void_callback_t(),
                            cpp::copy( g_healthCheckTaskName )
                            );
                    }

                    const auto conversationId = uuids::create();

                    auto prepareMessageTask = SimpleTaskImpl::createInstance< Task >(
                        cpp::bind(
                            &this_type::prepareMessageDataBlock,
                            om::ObjPtrCopyable< this_type >::acquireRef( this ),
                            conversationId,
                            data_ptr_t( dataBlock ),
                            request_ptr_t( request )
                            )
                        );

                    auto sendMessageTask = m_messagingBackend -> createBackendProcessingTask(
                        BackendProcessing::OperationId::Put,
                        BackendProcessing::CommandId::None,
                        uuids::nil()                                    /* sessionId */,
                        BlockTransferDefs::chunkIdDefault(),
                        m_sourcePeerId,
                        m_targetPeerId,
                        dataBlock
                        );

                    return task_t::template createInstance< Task >(
                        conversationId,
                        om::copy( dataBlock ),
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        std::move( prepareMessageTask ),
                        std::move( sendMessageTask ),
                        ExternalCompletionTaskIfImpl::createInstance< Task >(
                            cpp::bind(
                                &this_type::registerRequest,
                                om::ObjPtrCopyable< this_type >::acquireRef( this ),
                                conversationId,
                                _1 /* onReady */
                                ),
                            cpp::bind(
                                &this_type::scheduleForCancel,
                                om::ObjPtrCopyable< this_type >::acquireRef( this ),
                                conversationId
                                )
                            )
                        );
                }

            static bool isContentType( SAA_in const std::string& name ) NOEXCEPT
            {
                return http::HeaderList::equalsIgnoreCase( name, http::HttpHeader::g_contentType );
            }

            /**
             * @brief What is wrong with the metadata of a reply, or an empty text. It comes from a remote peer
             */

            static std::string faultOf( SAA_in const om::ObjPtr< dm::http::HttpResponseMetadata >& metadata )
            {
                /*
                 * Zero says that the peer has set none. One below 200 is no final answer
                 */

                const auto status = metadata -> httpStatusCode();

                if( 0 != status && ( status < 200 || status > 599 ) )
                {
                    return resolveMessage(
                        BL_MSG()
                            << "Its status is "
                            << status
                        );
                }

                if( ! httpserver::Response::isValidContentType( metadata -> contentType() ) )
                {
                    return "Its content type has a character which may not be sent";
                }

                for( const auto& header : metadata -> headers() )
                {
                    if( isContentType( header.first /* name */ ) )
                    {
                        if( header.second /* value */ != metadata -> contentType() )
                        {
                            return "It has two content types";
                        }
                    }
                    else if(
                        ! httpserver::Response::isValidCustomHeader(
                            header.first                                    /* name */,
                            header.second                                   /* value */
                            )
                        )
                    {
                        return resolveMessage(
                            BL_MSG()
                                << "It has a header which may not be sent: "
                                << str::quoteString( header.first /* name */ )
                            );
                    }
                }

                return std::string();
            }

            auto getHttpResponse( SAA_in const om::ObjPtr< Task >& task )
                -> om::ObjPtr< httpserver::Response >
            {
                chkIfDisposed();

                if( task -> name() == g_healthCheckTaskName )
                {
                    return httpserver::Response::createInstance( http::Parameters::HTTP_SUCCESS_OK );
                }

                const auto taskImpl = om::qi< task_t >( task );

                const auto dataBlock = closeRequest( taskImpl -> conversationId() );

                /*
                 * If the processing task has completed successfully a data block must be available
                 */

                BL_CHK(
                    nullptr,
                    dataBlock.get(),
                    BL_MSG()
                        << "HttpServerBackendMessagingBridgeT::SharedStateT::getResponse(): data block not available"
                    );

                om::ObjPtr< dm::http::HttpResponseMetadata > responseMetadata;
                std::string fault;

                try
                {
                    /*
                     * Check to parse and consume the HTTP response metadata if provided by the server
                     */

                    const auto pair = messaging::MessagingUtils::deserializeBlockToObjects(
                        dataBlock,
                        true /* brokerProtocolOnly */
                        );

                    const auto& passThroughUserData = pair.first /* brokerProtocol */ -> passThroughUserData();

                    if( passThroughUserData )
                    {
                        responseMetadata = om::copy(
                            dm::DataModelUtils::castTo< dm::http::HttpResponseMetadataPayload >( passThroughUserData )
                                -> httpResponseMetadata()
                            );
                    }
                }
                catch( JsonException& e )
                {
                    fault = eh::diagnostic_information( e );
                }
                catch( UserMessageException& e )
                {
                    /*
                     * A required property is missing
                     */

                    fault = eh::diagnostic_information( e );
                }

                if( fault.empty() && responseMetadata )
                {
                    fault = faultOf( responseMetadata );
                }

                if( ! fault.empty() )
                {
                    /*
                     * The client hears only that there is a fault behind the gateway, so whoever runs it has to find
                     * the reason in the log - see the HTTP server's scheduleStdErrorResponse( ), which names the
                     * decision
                     */

                    BL_LOG_MULTILINE(
                        Logging::error(),
                        BL_MSG()
                            << "The reply for conversation id "
                            << taskImpl -> conversationId()
                            << " cannot be used:\n"
                            << fault
                        );

                    return httpserver::Response::createInstance( http::Parameters::HTTP_SERVER_ERROR_BAD_GATEWAY );
                }

                std::string contentResponse(
                    dataBlock -> begin(),
                    dataBlock -> begin() + dataBlock -> offset1()
                    );

                HttpStatusCode httpStatusCode = http::Parameters::HTTP_SUCCESS_OK;
                std::string contentType = bl::http::HttpHeader::g_contentTypeDefault;
                http::HeadersMap responseHeaders;

                if( responseMetadata )
                {
                    if( responseMetadata -> httpStatusCode() )
                    {
                        httpStatusCode = static_cast< HttpStatusCode >( responseMetadata -> httpStatusCode() );
                    }

                    contentType = responseMetadata -> contentType();

                    for( const auto& header : responseMetadata -> headers() )
                    {
                        /*
                         * The content type is not a custom header, and says the same as the one above
                         */

                        if( ! isContentType( header.first /* name */ ) )
                        {
                            responseHeaders.emplace( header.first /* name */, header.second /* value */ );
                        }
                    }
                }

                return httpserver::Response::createInstance(
                    httpStatusCode                                  /* httpStatusCode */,
                    std::move( contentResponse )                    /* content */,
                    std::move( contentType )                        /* contentType */,
                    std::move( responseHeaders )                    /* customHeaders */
                    );
            }
            };

            typedef om::ObjectImpl< SharedStateT<> >                            shared_state_t;

            typedef ServerBackendProcessing::format_eh_response_callback_t      format_eh_response_callback_t;

            enum : long
            {
                DEFAULT_REQUEST_TIMEOUT_IN_SECONDS = 2L * 60L,
            };

            const om::ObjPtr< om::Proxy >                                       m_hostServices;
            const om::ObjPtr< data::datablocks_pool_type >                      m_dataBlocksPool;
            const om::ObjPtr< shared_state_t >                                  m_sharedState;
            const format_eh_response_callback_t                                 m_ehFormatCallback;

            os::mutex                                                           m_lock;
            std::atomic< bool >                                                 m_isDisposed;
            tasks::SimpleTimer                                                  m_timer;
            tasks::SimpleTimer                                                  m_cancelRequestsTimer;

            HttpServerBackendMessagingBridgeT(
                SAA_in_opt      om::ObjPtr< tasks::TaskControlTokenRW >&&       controlToken,
                SAA_in          om::ObjPtr< messaging::BackendProcessing >&&    messagingBackend,
                SAA_in          const uuid_t&                                   sourcePeerId,
                SAA_in          const uuid_t&                                   targetPeerId,
                SAA_in          om::ObjPtr< data::datablocks_pool_type >&&      dataBlocksPool,
                SAA_in          std::unordered_set< std::string >&&             tokenCookieNames,
                SAA_in          const bool                                      serverAuthenticationRequired,
                SAA_in_opt      std::string&&                                   expectedSecurityId,
                SAA_in_opt      const bool                                      logUnauthorizedMessages = false,
                SAA_in_opt      std::string&&                                   tokenTypeDefault = std::string(),
                SAA_in_opt      std::string&&                                   tokenDataDefault = std::string(),
                SAA_in_opt      const time::time_duration&                      requestTimeout = time::neg_infin,
                SAA_in_opt      format_eh_response_callback_t&&                 ehFormatCallback = ehFormatDefault()
                )
                :
                m_hostServices( om::ProxyImpl::createInstance< om::Proxy >( false /* strongRef */ ) ),
                m_dataBlocksPool( om::copy( dataBlocksPool ) ),
                m_sharedState(
                    shared_state_t::createInstance(
                        BL_PARAM_FWD( controlToken ),
                        BL_PARAM_FWD( messagingBackend ),
                        sourcePeerId,
                        targetPeerId,
                        BL_PARAM_FWD( dataBlocksPool ),
                        BL_PARAM_FWD( tokenCookieNames ),
                        BL_PARAM_FWD( tokenTypeDefault ),
                        BL_PARAM_FWD( tokenDataDefault ),
                        requestTimeout.is_special() ?
                            time::seconds( DEFAULT_REQUEST_TIMEOUT_IN_SECONDS ) : requestTimeout,
                        serverAuthenticationRequired,
                        BL_PARAM_FWD( expectedSecurityId ),
                        logUnauthorizedMessages
                        )
                    ),
                m_ehFormatCallback( BL_PARAM_FWD( ehFormatCallback ) ),
                m_isDisposed( false ),
                m_timer(
                    cpp::bind(
                        &shared_state_t::onTimer,
                        om::ObjPtrCopyable< shared_state_t >::acquireRef( m_sharedState.get() )
                        ),
                    time::seconds( TIMEOUT_PRUNE_TIMER_IN_SECONDS )                         /* defaultDuration */,
                    time::seconds( 0L )                                                     /* initDelay */
                    ),
                m_cancelRequestsTimer(
                    cpp::bind(
                        &shared_state_t::onCheckCancelRequestsTimer,
                        om::ObjPtrCopyable< shared_state_t >::acquireRef( m_sharedState.get() )
                        ),
                    time::milliseconds( TIMEOUT_CANCEL_REQUESTS_TIMER_IN_MILLISECONDS )     /* defaultDuration */,
                    time::seconds( 0L )                                                     /* initDelay */
                    )
            {
                m_sharedState -> messagingBackend() -> setHostServices( om::copy( m_hostServices ) );
                m_hostServices -> connect( static_cast< httpserver::ServerBackendProcessing* >( this ) );
            }

            ~HttpServerBackendMessagingBridgeT() NOEXCEPT
            {
                if( ! m_isDisposed )
                {
                    BL_LOG(
                        Logging::warning(),
                        BL_MSG()
                            << "~HttpServerBackendMessagingBridgeT() is being called without"
                            << " the object being disposed"
                        );
                }

                disposeInternal();
            }

            static auto ehFormatDefault() -> format_eh_response_callback_t
            {
                return format_eh_response_callback_t();
            }

            void disposeInternal() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                if( m_isDisposed )
                {
                    return;
                }

                m_timer.stop();
                m_cancelRequestsTimer.stop();
                m_hostServices -> disconnect();
                m_sharedState -> dispose();

                m_isDisposed = true;

                BL_NOEXCEPT_END()
            }

            void chkIfDisposed()
            {
                BL_CHK_T(
                    true,
                    m_isDisposed.load(),
                    UnexpectedException(),
                    BL_MSG()
                        << "The backend was disposed already"
                    );
            }

        public:

            /*
             * om::Disposable
             */

            virtual void dispose() NOEXCEPT OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                BL_MUTEX_GUARD( m_lock );

                disposeInternal();

                BL_NOEXCEPT_END()
            }

            /*
             * httpserver::ServerBackendProcessing
             */

            virtual auto getProcessingTask( SAA_in om::ObjPtr< httpserver::Request >&& request )
                -> om::ObjPtr< tasks::Task > OVERRIDE
            {
                chkIfDisposed();

                return m_sharedState -> createProcessingTask( request );
            }

            virtual auto getResponse( SAA_in const om::ObjPtr< Task >& task )
                -> om::ObjPtr< httpserver::Response > OVERRIDE
            {
                chkIfDisposed();

                return m_sharedState -> getHttpResponse( task );
            }

            virtual auto getStdErrorResponse(
                SAA_in const HttpStatusCode                                     httpStatusCode,
                SAA_in const std::exception_ptr&                                eptr
                )
                -> om::ObjPtr< httpserver::Response > OVERRIDE
            {
                if( m_ehFormatCallback )
                {
                    return m_ehFormatCallback( httpStatusCode, eptr );
                }

                return RestUtils::formatEhResponseSimpleJson( httpStatusCode, eptr );
            }

            /*
             * messaging::AsyncBlockDispatcher
             */

            virtual auto getAllActiveQueuesIds() -> std::unordered_set< uuid_t > OVERRIDE
            {
                return std::unordered_set< uuid_t >();
            }

            virtual auto tryGetMessageBlockCompletionQueue( SAA_in const uuid_t& targetPeerId )
                -> om::ObjPtr< messaging::MessageBlockCompletionQueue > OVERRIDE
            {
                BL_UNUSED( targetPeerId );

                return nullptr;
            }

            virtual auto createDispatchTask(
                SAA_in                  const uuid_t&                           targetPeerId,
                SAA_in                  const om::ObjPtr< data::DataBlock >&    data
                )
                -> om::ObjPtr< tasks::Task > OVERRIDE
            {
                BL_UNUSED( targetPeerId );

                BL_ASSERT( m_sharedState -> sourcePeerId() == targetPeerId );

                const auto dataCopy = data::DataBlock::copy( data, m_dataBlocksPool );

                return tasks::SimpleTaskImpl::createInstance< tasks::Task >(
                    cpp::bind(
                        &shared_state_t::processIncomingMessage,
                        om::ObjPtrCopyable< shared_state_t >::acquireRef( m_sharedState.get() ),
                        om::ObjPtrCopyable< data::DataBlock >( dataCopy )
                        )
                    );
            }
        };

        BL_DEFINE_STATIC_CONST_STRING( HttpServerBackendMessagingBridgeT, g_healthCheckUri )        = "/health";
        BL_DEFINE_STATIC_CONST_STRING( HttpServerBackendMessagingBridgeT, g_healthCheckTaskName )   = "HealthCheckTask";

        typedef om::ObjectImpl< HttpServerBackendMessagingBridgeT<> > HttpServerBackendMessagingBridge;

    } // rest

} // bl

#endif /* __BL_REST_HTTPSERVERBACKENDMESSAGINGBRIDGE_H_ */
