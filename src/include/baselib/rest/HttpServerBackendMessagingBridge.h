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

            enum : long
            {
                /*
                 * How long an entry created by an inbound message alone (i.e. one no wait
                 * task has registered for) is held before it is pruned
                 */

                TIMEOUT_UNREGISTERED_REQUEST_IN_SECONDS = 30L,
            };

            enum : std::size_t
            {
                /*
                 * The maximum number of requests which can be tracked at once
                 */

                MAX_REQUESTS_IN_FLIGHT = 16384U,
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
                     * Set when a wait task has registered for this conversation id; an entry
                     * which was created by an inbound message alone (a message for a
                     * conversation which is not in flight, or a late response to a request
                     * which has timed out already) is only held for a short grace period
                     */

                    cpp::ScalarTypeIniter< bool >                               isRegistered;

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

                static void cancelRequestsNoThrow( SAA_inout requests_map_t&& requests ) NOEXCEPT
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
                            info.callback( makeCancelFailure() );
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

                    const auto unregisteredTimeout = time::seconds( TIMEOUT_UNREGISTERED_REQUEST_IN_SECONDS );

                    for( auto& pair : m_requestsInFlight )
                    {
                        const auto elapsed = time::microsec_clock::universal_time() - pair.second.utcRegisteredAt;

                        /*
                         * An entry which no wait task has registered for was created by an
                         * inbound message alone; holding it for the full request timeout lets
                         * any peer grow the map by one data block per message, so it is only
                         * given a short grace period for the wait task to show up
                         */

                        const auto& timeout =
                            pair.second.isRegistered ? m_requestTimeout : unregisteredTimeout;

                        if( elapsed > timeout )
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

                auto completeRequestInternal(
                    SAA_in              const bool                                              discardInfo,
                    SAA_in              const uuid_t&                                           conversationId,
                    SAA_in_opt          const data_ptr_t&                                       dataBlock,
                    SAA_in_opt          const std::exception_ptr&                               eptr,
                    SAA_in_opt          const bool                                              ignoreIfDisposed = false
                    )
                    -> om::ObjPtr< data::DataBlock >
                {
                    om::ObjPtr< data::DataBlock > result;
                    tasks::CompletionCallback onReady;

                    {
                        BL_MUTEX_GUARD( m_lock );

                        if( m_isDisposed && ignoreIfDisposed )
                        {
                            return result;
                        }

                        chkIfDisposed();

                        if(
                            m_requestsInFlight.size() >= MAX_REQUESTS_IN_FLIGHT &&
                            m_requestsInFlight.find( conversationId ) == m_requestsInFlight.end()
                            )
                        {
                            /*
                             * The map is at its cap and this message would create a new entry -
                             * an unknown conversation id can't be allowed to displace the
                             * requests which are actually in flight
                             */

                            BL_LOG(
                                Logging::debug(),
                                BL_MSG()
                                    << "Discarding a message for conversation id "
                                    << conversationId
                                    << " - the maximum number of tracked requests ("
                                    << static_cast< std::size_t >( MAX_REQUESTS_IN_FLIGHT )
                                    << ") has been reached"
                                );

                            return result;
                        }

                        auto pair = m_requestsInFlight.emplace( conversationId, Info() );

                        auto& info = pair.first -> second;

                        if( pair.second /* bool=true if inserted */ )
                        {
                            /*
                             * The info was inserted successfully and that means the data
                             * has arrived before the wait task had a chance to register
                             * for waiting
                             *
                             * In this case we simply update info.utcRegisteredAt and
                             * save the data, but we won't invoke the completion callback
                             * as none would be available
                             *
                             * In this case the registerRequest method below would return
                             * false to make the wait task to complete immediately /
                             * synchronously
                             */

                            info.utcRegisteredAt = time::microsec_clock::universal_time();
                        }

                        result = std::move( info.response );
                        info.response = om::copy( dataBlock );
                        onReady = std::move( info.callback );

                        if( discardInfo )
                        {
                            m_requestsInFlight.erase( pair.first /* pos */ );
                        }
                    }

                    if( onReady )
                    {
                        onReady( eptr );
                    }

                    return result;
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

                    cancelRequestsNoThrow( getRequestsToDisposeInternal() );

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
                     * complete requests via closeRequest() -> completeRequestInternal(), which
                     * acquires m_lock. Holding it here deadlocks: the queue cannot drain until
                     * the lock is released, and the lock is not released until the queue drains.
                     *
                     * The map swap above is what makes releasing the lock safe -- it sets
                     * m_isDisposed, so those completions now take the ignoreIfDisposed path and
                     * unwind immediately instead of mutating state we have already taken over.
                     */

                    m_messagingBackend -> dispose();

                    cancelRequestsNoThrow( std::move( requestsInFlight ) );

                    BL_NOEXCEPT_END()
                }

                bool registerRequest(
                    SAA_in              const uuid_t&                                           conversationId,
                    SAA_in              const tasks::CompletionCallback&                        onReady
                    )
                {
                    BL_MUTEX_GUARD( m_lock );

                    chkIfDisposed();

                    auto pair = m_requestsInFlight.emplace( conversationId, Info() );

                    if( ! pair.second )
                    {
                        /*
                         * The data was already received and completeRequest has been
                         * called already
                         *
                         * Return false to let the wait task complete synchronously
                         */

                        return false;
                    }

                    auto& info = pair.first -> second;

                    info.callback = onReady;
                    info.utcRegisteredAt = time::microsec_clock::universal_time();
                    info.isRegistered = true;

                    return true;
                }

                void completeRequest(
                    SAA_in              const uuid_t&                           conversationId,
                    SAA_in_opt          const data_ptr_t&                       dataBlock,
                    SAA_in_opt          const std::exception_ptr&               eptr
                    )
                {
                    /*
                     * ignoreIfDisposed: a response can arrive while dispose() is draining the
                     * messaging backend (see the note there), after the requests map has been
                     * taken over; such a completion must unwind quietly, as closeRequest() does,
                     * rather than fail the dispatch task with an exception
                     */

                    ( void ) completeRequestInternal(
                        false /* discardInfo */,
                        conversationId,
                        dataBlock,
                        eptr,
                        true /* ignoreIfDisposed */
                        );
                }

                void scheduleForCancel( SAA_in const uuid_t& conversationId ) NOEXCEPT
                {
                    BL_NOEXCEPT_BEGIN()

                    BL_MUTEX_GUARD( m_lock );

                    m_scheduledForCancel.push_back( conversationId );

                    BL_NOEXCEPT_END()
                }

                auto closeRequest( SAA_in const uuid_t& conversationId ) NOEXCEPT
                    -> om::ObjPtr< data::DataBlock >
                {
                    om::ObjPtr< data::DataBlock > result;

                    BL_NOEXCEPT_BEGIN()

                    result = completeRequestInternal(
                        true                        /* discardInfo */,
                        conversationId,
                        nullptr                     /* dataBlock */,
                        makeCancelFailure(),
                        true /* ignoreIfDisposed */
                        );

                    BL_NOEXCEPT_END()

                    return result;
                }

                auto onTimer() -> time::time_duration
                {
                    cancelRequestsNoThrow( getExpiredRequestsInternal() );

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
                                        << "\n\nBroker protocol message:\n"
                                        << dm::DataModelUtils::getDocAsPrettyJsonString( brokerProtocol )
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
                                        << "\n\nBroker protocol message:\n"
                                        << dm::DataModelUtils::getDocAsPrettyJsonString( brokerProtocol )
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

                /**
                 * @brief Whether a text is valid UTF-8 (RFC 3629 4): whole sequences, none longer than it has to
                 * be, no surrogate and nothing above U+10FFFF
                 */

                static bool isUtf8( SAA_in const std::string& text ) NOEXCEPT
                {
                    const auto octetAt = [ &text ]( SAA_in const std::size_t pos ) -> unsigned
                    {
                        return pos < text.size() ? static_cast< unsigned char >( text[ pos ] ) : 0U;
                    };

                    for( std::size_t pos = 0U; pos < text.size(); )
                    {
                        const auto lead = octetAt( pos );

                        if( lead < 0x80U )
                        {
                            ++pos;

                            continue;
                        }

                        const std::size_t size =
                            lead >= 0xC2U && lead <= 0xDFU ? 2U :
                            lead >= 0xE0U && lead <= 0xEFU ? 3U :
                            lead >= 0xF0U && lead <= 0xF4U ? 4U : 0U;

                        /*
                         * What the second octet may be depends on the first one
                         */

                        const auto second = octetAt( pos + 1U );

                        if(
                            0U == size ||
                            second < ( 0xE0U == lead ? 0xA0U : 0xF0U == lead ? 0x90U : 0x80U ) ||
                            second > ( 0xEDU == lead ? 0x9FU : 0xF4U == lead ? 0x8FU : 0xBFU )
                            )
                        {
                            return false;
                        }

                        for( std::size_t i = 2U; i < size; ++i )
                        {
                            const auto next = octetAt( pos + i );

                            if( next < 0x80U || next > 0xBFU )
                            {
                                return false;
                            }
                        }

                        pos += size;
                    }

                    return true;
                }

                void prepareMessageDataBlock(
                    SAA_in              const uuid_t&                                           conversationId,
                    SAA_in              const data_ptr_t&                                       dataBlock,
                    SAA_in              const request_ptr_t&                                    request
                    )
                {
                    using namespace bl::messaging;
                    using namespace bl::tasks;

                    chkIfDisposed();

                    const auto& requestBody = request -> body();

                    if( requestBody.size() )
                    {
                        dataBlock -> write( requestBody.c_str(), requestBody.size() );
                        dataBlock -> setOffset1( dataBlock -> size() );
                    }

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

                        BL_CHK_T(
                            false,
                            isUtf8( header.second ),
                            BL_MAKE_USER_FRIENDLY( HttpServerException() )
                                << eh::errinfo_http_status_code(
                                    static_cast< int >( http::Parameters::HTTP_CLIENT_ERROR_BAD_REQUEST )
                                    ),
                            BL_MSG()
                                << "The value of header '"
                                << header.first
                                << "' is not valid UTF-8"
                            );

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

                std::string contentResponse(
                    dataBlock -> begin(),
                    dataBlock -> begin() + dataBlock -> offset1()
                    );

                HttpStatusCode httpStatusCode = http::Parameters::HTTP_SUCCESS_OK;
                std::string contentType = bl::http::HttpHeader::g_contentTypeDefault;
                http::HeadersMap responseHeaders;

                /*
                 * Check to parse and consume the HTTP response metadata if provided by the server
                 */

                const auto pair =
                    messaging::MessagingUtils::deserializeBlockToObjects( dataBlock, true /* brokerProtocolOnly */ );

                const auto& brokerProtocol = pair.first;
                const auto& passThroughUserData = brokerProtocol -> passThroughUserData();

                if( passThroughUserData )
                {
                    const auto responseMetadataPayload =
                        dm::DataModelUtils::castTo< dm::http::HttpResponseMetadataPayload >( passThroughUserData );

                    const auto& responseMetadata = responseMetadataPayload -> httpResponseMetadata();

                    if( responseMetadata )
                    {
                        if( responseMetadata -> httpStatusCode() )
                        {
                            const auto remoteStatusCode = responseMetadata -> httpStatusCode();

                            /*
                             * The status code comes from a remote peer, so a value which is
                             * not a valid HTTP status code must not be forwarded verbatim -
                             * it is reported as a bad gateway instead
                             */

                            if( remoteStatusCode < 100 || remoteStatusCode > 599 )
                            {
                                BL_LOG(
                                    Logging::debug(),
                                    BL_MSG()
                                        << "The remote peer returned an invalid HTTP status code "
                                        << remoteStatusCode
                                    );

                                httpStatusCode = http::Parameters::HTTP_SERVER_ERROR_BAD_GATEWAY;
                            }
                            else
                            {
                                httpStatusCode = static_cast< HttpStatusCode >( remoteStatusCode );
                            }
                        }

                        contentType = responseMetadata -> contentType();

                        for( const auto& headerInfo : responseMetadata -> headers() )
                        {
                            if( str::iequals( headerInfo.first /* name */, bl::http::HttpHeader::g_contentType ) )
                            {
                                BL_CHK(
                                    false,
                                    headerInfo.second == contentType,
                                    BL_MSG()
                                        << "The content type returned from the server should match "
                                        << "the value in the headers"
                                    );

                                /*
                                 * Skip this as content type is not expected to be passed as
                                 * a custom header
                                 */

                                continue;
                            }

                            responseHeaders.emplace( headerInfo.first /* name */, headerInfo.second /* value */ );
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
