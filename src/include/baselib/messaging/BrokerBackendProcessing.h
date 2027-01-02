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

#ifndef __BL_MESSAGING_BROKERBACKENDPROCESSING_H_
#define __BL_MESSAGING_BROKERBACKENDPROCESSING_H_

#include <baselib/messaging/AcceptorNotify.h>
#include <baselib/messaging/BackendProcessingBase.h>
#include <baselib/messaging/BrokerErrorCodes.h>
#include <baselib/messaging/AsyncBlockDispatcher.h>
#include <baselib/messaging/MessagingUtils.h>

#include <baselib/data/models/JsonMessaging.h>

#include <baselib/security/SecurityInterfaces.h>

#include <baselib/core/NetUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <atomic>

namespace bl
{
    namespace messaging
    {
        /**
         * @brief Says in the log that no sender can be checked: whole, at level error, and once for each outage
         *
         * Every sender is refused then, and only the broker can say that they are not at fault. Decided by the
         * maintainer on 2027-01-01 (D8 of notes/plans/http2-branch-review-implementation-plan.md)
         *
         * One object serves all the tasks of a broker. An outage is over when a sender was let in. A refusal does not
         * end it, although the service has answered then: a client with a bad token could bring the line back again and
         * again, while the service answers only now and then
         */

        template
        <
            typename E = void
        >
        class AuthorizationOutageLogT : public om::ObjectDefaultBase
        {
        private:

            std::atomic< bool >                                                     m_isServiceLogged;
            std::atomic< bool >                                                     m_isCacheLogged;

            static void logOnce(
                SAA_inout           std::atomic< bool >&                            isLogged,
                SAA_in              const std::exception&                           exception,
                SAA_in              const char*                                     message
                )
            {
                if( ! isLogged.exchange( true ) )
                {
                    BL_LOG_MULTILINE(
                        Logging::error(),
                        BL_MSG()
                            << message
                            << ". Every sender who is not known yet is refused until that changes:\n"
                            << eh::diagnostic_information( exception )
                        );
                }
            }

        protected:

            AuthorizationOutageLogT()
                :
                m_isServiceLogged( false ),
                m_isCacheLogged( false )
            {
            }

        public:

            void onServiceFailed( SAA_in const std::exception& exception )
            {
                logOnce( m_isServiceLogged, exception, "The authorization service cannot be asked" );
            }

            void onCacheFailed( SAA_in const std::exception& exception )
            {
                logOnce( m_isCacheLogged, exception, "The authorization cache has failed" );
            }

            void onSenderLetIn() NOEXCEPT
            {
                m_isServiceLogged = false;
                m_isCacheLogged = false;
            }
        };

        typedef om::ObjectImpl< AuthorizationOutageLogT<> > AuthorizationOutageLog;

        /**
         * @brief The peer id routing cache
         *
         * It is a simple map which maps the "logical target peer id" to "physical" such
         *
         * The "logical target peer id" is the target peer id of a client which is behind
         * proxy / multiplexer while the "physical peer id" is the peer id of the proxy /
         * multiplexer client connection
         */

        template
        <
            typename E = void
        >
        class PeerIdRoutingCacheT : public om::ObjectDefaultBase
        {
            BL_CTR_DEFAULT( PeerIdRoutingCacheT, protected )

        protected:

            std::unordered_map< uuid_t, uuid_t >                                    m_routingTable;
            mutable os::shared_mutex                                                m_lock;

        public:

            void associateTargetPeerId(
                SAA_in_opt          const uuid_t&                                   sourcePeerId,
                SAA_in_opt          const uuid_t&                                   targetPeerId
                )
            {
                os::unique_lock< decltype( m_lock ) > exclusiveLock( m_lock );

                m_routingTable[ targetPeerId ] = sourcePeerId;
            }

            bool dissociateTargetPeerId( SAA_in const uuid_t& targetPeerId )
            {
                os::unique_lock< decltype( m_lock ) > exclusiveLock( m_lock );

                return 0U != m_routingTable.erase( targetPeerId );
            }

            auto tryResolveTargetPeerId( SAA_in_opt const uuid_t& targetPeerId ) const -> uuid_t
            {
                os::shared_lock< decltype( m_lock ) > sharedLock( m_lock );

                const auto pos = m_routingTable.find( targetPeerId );

                if( pos != m_routingTable.end() )
                {
                    return pos -> second;
                }

                return uuids::nil();
            }
        };

        typedef om::ObjectImpl< PeerIdRoutingCacheT<> > PeerIdRoutingCache;

        /**
         * @brief class BrokerBackendTask - A wrapper task that uses authorization cache and
         * performs an authentication if a token was not cached previously or already expired.
         * On success updates the protocol data with the authenticated SID.
         */

        template
        <
            typename E = void
        >
        class BrokerBackendTaskT : public tasks::WrapperTaskBase
        {
            BL_DECLARE_OBJECT_IMPL( BrokerBackendTaskT )

        private:

            typedef BrokerBackendTaskT< E >                                         this_type;
            typedef tasks::WrapperTaskBase                                          base_type;

            typedef tasks::SimpleTaskImpl                                           SimpleTaskImpl;
            typedef security::AuthorizationCache                                    AuthorizationCache;
            typedef security::SecurityPrincipal                                     SecurityPrincipal;

            typedef AsyncBlockDispatcher                                            dispatcher_t;

            const om::ObjPtr< om::Proxy >                                           m_hostServices;
            const om::ObjPtr< PeerIdRoutingCache >                                  m_peerIdRoutingCache;
            const om::ObjPtr< AuthorizationCache >                                  m_authorizationCache;
            const om::ObjPtr< AuthorizationOutageLog >                              m_outageLog;

            const om::ObjPtr< data::DataBlock >                                     m_data;
            const uuid_t                                                            m_sourcePeerId;
            uuid_t                                                                  m_targetPeerId;

            om::ObjPtr< BrokerProtocol >                                            m_brokerProtocol;

            om::ObjPtr< SecurityPrincipal >                                         m_principal;
            om::ObjPtr< data::DataBlock >                                           m_authenticationToken;

            om::ObjPtr< tasks::Task >                                               m_authorizationTask;

            cpp::ScalarTypeIniter< bool >                                           m_isBackendOnlyMessage;
            uuid_t                                                                  m_resolvedTargetPeerId;

            cpp::ScalarTypeIniter< bool >                                           m_isCancelRequested;

        protected:

            enum State : std::size_t
            {
                Preparation,
                Authorization,
                Dispatch,
                Process,
            };

            State                                                                   m_state;

            BrokerBackendTaskT(
                SAA_in_opt          const om::ObjPtr< om::Proxy >&                  hostServices,
                SAA_in_opt          const om::ObjPtr< PeerIdRoutingCache >&         peerIdRoutingCache,
                SAA_in              const om::ObjPtr< AuthorizationCache >&         authorizationCache,
                SAA_in              const om::ObjPtr< AuthorizationOutageLog >&     outageLog,
                SAA_in              const om::ObjPtr< data::DataBlock >&            data,
                SAA_in_opt          const uuid_t&                                   sourcePeerId,
                SAA_in_opt          const uuid_t&                                   targetPeerId
                )
                :
                m_hostServices( om::copy( hostServices ) ),
                m_peerIdRoutingCache( om::copy( peerIdRoutingCache ) ),
                m_authorizationCache( om::copy( authorizationCache ) ),
                m_outageLog( om::copy( outageLog ) ),
                m_data( om::copy( data ) ),
                m_sourcePeerId( sourcePeerId ),
                m_targetPeerId( targetPeerId ),
                m_resolvedTargetPeerId( uuids::nil() ),
                m_state( Preparation )
            {
                BL_ASSERT( m_peerIdRoutingCache );

                m_wrappedTask =
                    SimpleTaskImpl::createInstance< Task >(
                        cpp::bind( &this_type::parseAndProcessProtocolData, this )
                        );
            }

            void serializeBrokerProtocolMessage()
            {
                try
                {
                    MessagingUtils::updateBrokerProtocolMessageInBlock(
                        m_brokerProtocol,
                        m_data,
                        m_sourcePeerId,
                        m_targetPeerId
                        );
                }
                catch( JsonException& )
                {
                    /*
                     * The message could be read, and cannot be written again: it has a number which no double can hold,
                     * such as 1e999. So the sender is at fault
                     */

                    throwNotInTheExpectedFormat( std::current_exception() );
                }
            }

            void parseAndProcessProtocolData()
            {
                using namespace dm::messaging;

                const auto protocolDataOffset = m_data -> offset1();

                /*
                 * The offset comes from the wire; it must never be past the end of the block
                 * as the size computation below would then wrap
                 */

                BL_CHK_T(
                    false,
                    protocolDataOffset <= m_data -> size(),
                    BufferTooSmallException(),
                    BL_MSG()
                        << "The protocol data offset "
                        << protocolDataOffset
                        << " is past the end of a data block of size "
                        << m_data -> size()
                    );

                const std::string protocolData(
                    m_data -> begin() + protocolDataOffset,
                    m_data -> size() - protocolDataOffset
                    );

                /*
                 * First we validate the message is in the expected JSON format
                 */

                m_brokerProtocol =  BrokerProtocol::createInstance();

                try
                {
                    m_brokerProtocol = dm::DataModelUtils::loadFromJsonText< BrokerProtocol >( protocolData );
                }
                catch( JsonException& )
                {
                    throwNotInTheExpectedFormat( std::current_exception() );
                }
                catch( UserMessageException& )
                {
                    /*
                     * A required property is not there
                     */

                    throwNotInTheExpectedFormat( std::current_exception() );
                }

                /*
                 * Then we copy parameters which will be pass-through (e.g. sourcePeerId & sourcePeerId)
                 * and then validate and process the other parameters and important properties:
                 *
                 * -- messageType
                 * -- messageId
                 * -- conversationId
                 * -- principalIdentityInfo
                 */

                const auto& messageTypeAsString = m_brokerProtocol -> messageType();

                MessageType::Enum messageType;

                BL_CHK_SERVER_ERROR(
                    false,
                    MessageType::tryToEnum( messageTypeAsString, messageType ),
                    BrokerErrorCodes::ProtocolValidationFailed,
                    BL_MSG()
                        << "The message type specified is invalid "
                        << str::quoteString( messageTypeAsString )
                    );

                const auto validateAsUuid = []( SAA_in const std::string& id ) -> uuid_t
                {
                    BL_CHK_SERVER_ERROR(
                        false,
                        uuids::isUuid( id ),
                        BrokerErrorCodes::ProtocolValidationFailed,
                        BL_MSG()
                            << "Property is not in the expected UUID format"
                        );

                    return uuids::string2uuid( id );
                };

                ( void ) validateAsUuid( m_brokerProtocol -> conversationId() );
                ( void ) validateAsUuid( m_brokerProtocol -> messageId() );

                /*
                 * The sourcePreeId and targetPeerId parameters in the brokerProtocol message
                 * are generally optional and can be both IN and OUT
                 *
                 * However if they are provided they must be validated as UUIDs
                 */

                uuid_t sourcePeerId = uuids::nil();
                uuid_t targetPeerId = uuids::nil();

                const auto& sourcePeerIdAsString = m_brokerProtocol -> sourcePeerId();
                const auto& targetPeerIdAsString = m_brokerProtocol -> targetPeerId();

                if( ! sourcePeerIdAsString.empty() )
                {
                    sourcePeerId = validateAsUuid( sourcePeerIdAsString );
                }

                if( ! targetPeerIdAsString.empty() )
                {
                    targetPeerId = validateAsUuid( targetPeerIdAsString );
                }

                /*
                 * Check if this is an associate / dissociate target peer id message which
                 * are meant for broker processing
                 */

                m_isBackendOnlyMessage = true;

                switch( messageType )
                {
                    default:
                        m_isBackendOnlyMessage = false;
                        break;

                    case MessageType::BackendAssociateTargetPeerId:
                    {
                        BL_CHK_SERVER_ERROR(
                            true,
                            sourcePeerIdAsString.empty() || targetPeerIdAsString.empty(),
                            BrokerErrorCodes::ProtocolValidationFailed,
                            BL_MSG()
                                << "The sourcePeerId and targetPeerId properties cannot be empty"
                            );

                        /*
                         * Note that we want to allow target peer id routing *only* for target
                         * peer ids which have not already connected directly to this backend
                         *
                         * Otherwise the proxy might try to keep trying to associate stale peer id
                         * which has disconnected and connected directly to the broker
                         *
                         * Note also that for these cases we don't want to fail the message as it
                         * is an expected situation (since the proxy can keep trying to associate
                         * stale peer ids after they have disconnected)
                         */

                        BL_ASSERT( m_hostServices );

                        os::mutex_unique_lock guard;

                        const auto blockDispatcher =
                            m_hostServices -> tryAcquireRef< dispatcher_t >( dispatcher_t::iid(), &guard );

                        BL_CHK(
                            false,
                            nullptr != blockDispatcher,
                            BL_MSG()
                                << "Host services do not provide block dispatching service"
                            );

                        const auto targetQueue =
                            blockDispatcher -> tryGetMessageBlockCompletionQueue( targetPeerId );

                        if( targetQueue )
                        {
                            BL_LOG(
                                Logging::trace(),
                                BL_MSG()
                                    << "Associate message for peer id "
                                    << str::quoteString( uuids::uuid2string( targetPeerId ) )
                                    << " was ignored as it is directly connected to the backend"
                                );
                        }
                        else
                        {
                            m_peerIdRoutingCache -> associateTargetPeerId( sourcePeerId, targetPeerId );
                        }
                    }
                    break;

                    case MessageType::BackendDissociateTargetPeerId:
                    {
                        BL_CHK_SERVER_ERROR(
                            true,
                            targetPeerIdAsString.empty(),
                            BrokerErrorCodes::ProtocolValidationFailed,
                            BL_MSG()
                                << "The targetPeerId property cannot be empty"
                            );

                        ( void ) m_peerIdRoutingCache -> dissociateTargetPeerId( targetPeerId );
                    }
                    break;
                }

                if( ! m_isBackendOnlyMessage )
                {
                    m_resolvedTargetPeerId = m_peerIdRoutingCache -> tryResolveTargetPeerId( m_targetPeerId );
                }

                const auto& principalIdentityInfo = m_brokerProtocol -> principalIdentityInfo();

                if( m_isBackendOnlyMessage || ! principalIdentityInfo )
                {
                    /*
                     * This message is broker only message or it does not carry authentication info -
                     * we are done with the broker processing
                     *
                     * Note that we only serialize back the broker protocol message if it is not
                     * meant for the broker backend
                     *
                     * If the message is for the broker backend (i.e. isBackendOnlyMessage=true) then
                     * the message is IN only and there is no output data to be passed back to the
                     * block dispatcher
                     */

                    if( m_isBackendOnlyMessage )
                    {
                        m_state = Process;
                    }
                    else
                    {
                        m_state = Dispatch;
                        serializeBrokerProtocolMessage();
                    }

                    return;
                }

                const auto& securityPrincipal = principalIdentityInfo -> securityPrincipal();

                BL_CHK_SERVER_ERROR(
                    false,
                    nullptr == securityPrincipal,
                    BrokerErrorCodes::ProtocolValidationFailed,
                    BL_MSG()
                        << "Security principal info cannot be provided as input"
                    );

                const auto& authenticationToken = principalIdentityInfo -> authenticationToken();

                BL_CHK_SERVER_ERROR(
                    false,
                    nullptr != authenticationToken,
                    BrokerErrorCodes::ProtocolValidationFailed,
                    BL_MSG()
                        << "Authentication token information is required"
                    );

                const auto& tokenType = authenticationToken -> type();

                BL_CHK_SERVER_ERROR(
                    false,
                    m_authorizationCache -> tokenType() == tokenType,
                    BrokerErrorCodes::ProtocolValidationFailed,
                    BL_MSG()
                        << "The specified authentication token type "
                        << str::quoteString( tokenType )
                        << " is invalid or not supported"
                    );

                const auto& cookiesText = authenticationToken -> data();

                checkSender(
                    [ & ]() -> void
                    {
                        m_authenticationToken = AuthorizationCache::createAuthenticationToken( cookiesText );

                        m_principal = m_authorizationCache -> tryGetAuthorizedPrinciplal( m_authenticationToken );

                        if( ! m_principal )
                        {
                            /*
                             * The cache is not populated for this credential, so we need to do actual authorization
                             * with the authorization service
                             */

                            m_authorizationTask =
                                m_authorizationCache -> createAuthorizationTask( m_authenticationToken );
                        }
                    }
                    );
            }

            SAA_noreturn
            static void throwNotInTheExpectedFormat( SAA_in const std::exception_ptr& cause )
            {
                BL_THROW(
                    ServerErrorException()
                        << eh::errinfo_error_code(
                            eh::errc::make_error_code( BrokerErrorCodes::ProtocolValidationFailed )
                            )
                        << eh::errinfo_nested_exception_ptr( cause ),
                    BL_MSG()
                        << "Input is not in the expected JSON format"
                    );
            }

            /**
             * @brief Runs a part of the check of the sender. What it throws refuses the sender
             *
             * The cache says by three types that a token is no good (see security::AuthorizationCache). Anything else
             * which has no code is a failure of the cache itself, and then nobody can be checked
             */

            void checkSender( SAA_in const cpp::void_callback_t& callback )
            {
                BackendProcessingBase::chkToWrapInServerErrorAndThrow(
                    [ & ]() -> void
                    {
                        try
                        {
                            callback();
                        }
                        catch( SecurityException& )
                        {
                            throw;
                        }
                        catch( ArgumentException& )
                        {
                            throw;
                        }
                        catch( InvalidDataFormatException& )
                        {
                            throw;
                        }
                        catch( std::exception& e )
                        {
                            if(
                                ! eh::get_error_info< eh::errinfo_errno >( e ) &&
                                ! eh::get_error_info< eh::errinfo_error_code >( e )
                                )
                            {
                                m_outageLog -> onCacheFailed( e );
                            }

                            throw;
                        }
                    },
                    "Broker backend operation" /* messagePrefix */,
                    BrokerErrorCodes::AuthorizationFailed
                    );
            }

            void postAuthorization()
            {
                if( m_authorizationTask )
                {
                    /*
                     * If we have performed authorization successfully let's update the authorization
                     * cache and obtain the security principal
                     */

                    checkSender(
                        [ & ]() -> void
                        {
                            m_principal = m_authorizationCache -> update( m_authenticationToken, m_authorizationTask );
                        }
                        );

                    m_outageLog -> onSenderLetIn();
                }

                BL_ASSERT( m_principal );

                authorizeProtocolMessage( m_brokerProtocol, m_principal );

                serializeBrokerProtocolMessage();
            }

            /**
             * @brief Whether the service refuses the sender with this status. Three of the 4xx say nothing about the
             * sender, and while they last nobody can be checked: a proxy on the way asks who the broker is, the service
             * has not got the request in time, or it gets too many of them
             */

            static bool isRefusalStatus( SAA_in const int status ) NOEXCEPT
            {
                switch( status )
                {
                    case 407 /* Proxy Authentication Required */:
                    case 408 /* Request Timeout */:
                    case 429 /* Too Many Requests */:

                        return false;
                }

                return status >= 400 && status <= 499;
            }

            /**
             * @brief Whether the failure of an authorization task means that nobody can be checked, and not that the
             * service has refused this sender
             *
             * A cancel is neither. It is asked for by the code of the outermost exception, since a cancel of a TLS
             * handshake can have a truncated stream behind it. But where a TimeoutException stands behind it, a
             * deadline has cancelled the task, and so there was no answer in time
             */

            static bool isOutageOfTheService( SAA_in const std::exception_ptr& eptr )
            {
                try
                {
                    cpp::safeRethrowException( eptr );
                }
                catch( SecurityException& )
                {
                    return false;
                }
                catch( HttpException& e )
                {
                    const auto* const status = e.httpStatusCode();

                    if( status && isRefusalStatus( *status ) )
                    {
                        return false;
                    }

                    /*
                     * One without a status can be a cancel as well: a request whose connection was cancelled has this
                     * type (see httpclient/HttpClientRequestTask.h)
                     */
                }
                catch( std::exception& )
                {
                    /*
                     * Every other one says that nobody has answered, but for a cancel
                     */
                }

                return
                    asio::error::operation_aborted != eh::errorCodeFromExceptionPtr( eptr ) ||
                    isTimeoutBehind( eptr );
            }

            static bool isTimeoutBehind( SAA_in const std::exception_ptr& eptr )
            {
                enum : std::size_t
                {
                    MAX_LINKS = 32U,
                };

                auto link = eh::nestedExceptionFromExceptionPtr( eptr );

                for( std::size_t i = 1U; link && i < MAX_LINKS; ++i )
                {
                    try
                    {
                        cpp::safeRethrowException( link );
                    }
                    catch( TimeoutException& )
                    {
                        return true;
                    }
                    catch( std::exception& )
                    {
                        /*
                         * This one is something else. The next one stands behind it
                         */
                    }

                    link = eh::nestedExceptionFromExceptionPtr( link );
                }

                return false;
            }

            void chkToLogOutageOfTheService( SAA_in const std::exception_ptr& eptr )
            {
                if( ! isOutageOfTheService( eptr ) )
                {
                    return;
                }

                try
                {
                    cpp::safeRethrowException( eptr );
                }
                catch( std::exception& e )
                {
                    m_outageLog -> onServiceFailed( e );
                }
            }

            virtual om::ObjPtr< tasks::Task > continuationTask() OVERRIDE
            {
                /*
                 * What is thrown here is a failure of the broker's own, and the client is told of it as of any other.
                 * It would lose its connection otherwise, with the messages of others on it
                 */

                return BackendProcessingBase::chkToWrapInServerErrorAndThrowT< om::ObjPtr< tasks::Task > >(
                    [ this ]() -> om::ObjPtr< tasks::Task >
                    {
                        return continueWithTheNextTask();
                    },
                    "Broker backend operation" /* messagePrefix */,
                    BrokerErrorCodes::AuthorizationFailed,
                    true /* isOwnFailureLogged */
                    );
            }

            om::ObjPtr< tasks::Task > continueWithTheNextTask()
            {
                std::exception_ptr eptr;

                try
                {
                    auto task = base_type::handleContinuationForward();

                    if( task )
                    {
                        return task;
                    }

                    eptr = exception();
                }
                catch( std::exception& )
                {
                    /*
                     * What the continuation of a task throws is the failure of that task, as a queue has it. Each
                     * request of a program's own client may say in this way how it has failed, a 401 as well
                     */

                    eptr = std::current_exception();

                    if( exception() != eptr )
                    {
                        tasks::logLostFailure(
                            exception(),
                            "A task of the broker has failed, and then its continuation"
                            );
                    }
                }

                if( eptr )
                {
                    const bool isAuthorization = ( Authorization == state() );

                    /*
                     * Ahead of the remapping, behind which the type and the status are in the nested cause only
                     */

                    if( isAuthorization )
                    {
                        chkToLogOutageOfTheService( eptr );
                    }

                    /*
                     * The code is AuthorizationFailed whatever has failed, since every client survives that one.
                     * Decided by the maintainer on 2027-01-01 (D10 of
                     * notes/plans/http2-branch-review-implementation-plan.md). The log says what it was: here for a
                     * failure of the broker's own, and the one of the check of a sender has its line where it failed
                     */

                    tasks::WrapperTaskBase::exception(
                        BackendProcessingBase::chkToRemapToServerError(
                            eptr,
                            "Broker backend operation" /* messagePrefix */,
                            BrokerErrorCodes::AuthorizationFailed,
                            ! isAuthorization /* isOwnFailureLogged */
                            )
                        );

                    return nullptr;
                }

                BL_MUTEX_GUARD( m_lock );

                const auto requestDispatch = [ this ]() -> void
                {
                    m_wrappedTask = SimpleTaskImpl::createInstance< tasks::Task >(
                        cpp::bind( &this_type::postAuthorization, this )
                        );

                    m_state = Dispatch;
                };

                switch( m_state )
                {
                    case Preparation:

                        /*
                         * If we have the security principal that means we have obtained it
                         * from the cache, so we just proceed to the process step
                         *
                         * If principal is nullptr that means we need to do authorization
                         */

                        if( m_principal )
                        {
                            BL_ASSERT( ! m_authorizationTask );
                            requestDispatch();
                        }
                        else
                        {
                            BL_ASSERT( m_authorizationTask );
                            m_wrappedTask = om::copy( m_authorizationTask );
                            m_state = Authorization;
                        }
                        break;

                    case Authorization:
                        requestDispatch();
                        break;

                    case Dispatch:
                        {
                            /*
                             * The backend processing is done and it is time to chain
                             * in the final block dispatch task
                             */

                            BL_ASSERT( m_hostServices );

                            os::mutex_unique_lock guard;

                            const auto blockDispatcher =
                                m_hostServices -> tryAcquireRef< dispatcher_t >( dispatcher_t::iid(), &guard );

                            BL_CHK(
                                false,
                                nullptr != blockDispatcher,
                                BL_MSG()
                                    << "Host services do not provide block dispatching service"
                                );

                            auto dispatchTask = blockDispatcher -> createDispatchTask(
                                m_resolvedTargetPeerId != uuids::nil() ? m_resolvedTargetPeerId : m_targetPeerId,
                                m_data
                                );

                            BL_CHK(
                                false,
                                nullptr != dispatchTask,
                                BL_MSG()
                                    << "The block dispatching service did not create a dispatching task"
                                );

                            m_wrappedTask = std::move( dispatchTask );

                            m_state = Process;
                        }
                        break;

                    case Process:

                        /*
                         * We are done
                         */

                        return nullptr;

                    default:

                        BL_ASSERT( false );
                }

                return om::copyAs< Task >( this );
            }

            State state() const
            {
                BL_MUTEX_GUARD( m_lock );

                return m_state;
            }

        public:

            /*
             * The wrapper hands a cancel to the task which it has at that moment. The first one reads the message, and
             * a cancel only marks such a task. So the cancel is kept, and handed to whichever task starts behind it.
             * Without that the check of the sender would run to its end, and a broker which stops would wait for it
             */

            virtual void scheduleNothrow(
                SAA_in                  const std::shared_ptr< tasks::ExecutionQueue >& eq,
                SAA_in                  cpp::void_callback_noexcept_t&&                 callbackReady
                ) NOEXCEPT OVERRIDE
            {
                base_type::scheduleNothrow( eq, BL_PARAM_FWD( callbackReady ) );

                BL_NOEXCEPT_BEGIN()

                BL_MUTEX_GUARD( m_lock );

                if( m_isCancelRequested )
                {
                    m_wrappedTask -> requestCancel();
                }

                BL_NOEXCEPT_END()
            }

            virtual void requestCancel() NOEXCEPT OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                BL_MUTEX_GUARD( m_lock );

                m_isCancelRequested = true;

                BL_NOEXCEPT_END()

                base_type::requestCancel();
            }

            /*
             * TODO: This is a small helper function currently exposed here to avoid restructuring the
             * code too much, but it should be moved to MessageHelpers in subsequent PRs
             */

            static void authorizeProtocolMessage(
                SAA_in                  const om::ObjPtr< BrokerProtocol >&             brokerProtocol,
                SAA_in                  const om::ObjPtr< SecurityPrincipal >&          principal
                )
            {
                auto securityPrincipal = dm::messaging::SecurityPrincipal::createInstance();

                securityPrincipal -> sid( principal -> secureIdentity() );
                securityPrincipal -> givenName( principal -> givenName() );
                securityPrincipal -> familyName( principal -> familyName() );
                securityPrincipal -> email( principal -> email() );

                if( nullptr == brokerProtocol -> principalIdentityInfo() )
                {
                    brokerProtocol -> principalIdentityInfo( PrincipalIdentityInfo::createInstance() );
                }

                brokerProtocol -> principalIdentityInfo() -> authenticationToken( nullptr );
                brokerProtocol -> principalIdentityInfo() -> securityPrincipal( std::move( securityPrincipal ) );
            }
        };

        typedef om::ObjectImpl< BrokerBackendTaskT<> > BrokerBackendTask;

        /**
         * @brief class BrokerBackendProcessing
         */

        template
        <
            typename E = void
        >
        class BrokerBackendProcessingT :
            public BackendProcessingBase,
            public AcceptorNotify
        {
            BL_DECLARE_OBJECT_IMPL( BrokerBackendProcessingT )

            BL_QITBL_BEGIN()
                BL_QITBL_ENTRY_CHAIN_BASE( BackendProcessingBase )
                BL_QITBL_ENTRY( AcceptorNotify )
            BL_QITBL_END( BackendProcessing )

        private:

            typedef BackendProcessingBase                                               base_type;

            typedef security::AuthorizationCache                                        AuthorizationCache;

            using base_type::m_hostServices;
            using base_type::m_lock;

            const om::ObjPtr< PeerIdRoutingCache >                                      m_peerIdRoutingCache;
            const om::ObjPtr< AuthorizationCache >                                      m_authorizationCache;
            const om::ObjPtr< AuthorizationOutageLog >                                  m_outageLog;

        protected:

            BrokerBackendProcessingT( SAA_in om::ObjPtr< AuthorizationCache >&& authorizationCache )
                :
                m_peerIdRoutingCache( PeerIdRoutingCache::createInstance() ),
                m_authorizationCache( BL_PARAM_FWD( authorizationCache ) ),
                m_outageLog( AuthorizationOutageLog::createInstance() )
            {
            }

        public:

            /*
             * BackendProcessing implementation
             */

            virtual bool autoBlockDispatching() const NOEXCEPT OVERRIDE
            {
                return false;
            }

            virtual auto createBackendProcessingTask(
                SAA_in                  const OperationId                               operationId,
                SAA_in                  const CommandId                                 commandId,
                SAA_in                  const uuid_t&                                   sessionId,
                SAA_in                  const uuid_t&                                   chunkId,
                SAA_in_opt              const uuid_t&                                   sourcePeerId,
                SAA_in_opt              const uuid_t&                                   targetPeerId,
                SAA_in_opt              const om::ObjPtr< data::DataBlock >&            data
                )
                -> om::ObjPtr< tasks::Task > OVERRIDE
                {
                    BL_MUTEX_GUARD( m_lock );

                    base_type::validateParameters( operationId, commandId, sessionId, chunkId );

                    return BrokerBackendTask::createInstance< tasks::Task >(
                        m_hostServices,
                        m_peerIdRoutingCache,
                        m_authorizationCache,
                        m_outageLog,
                        data,
                        sourcePeerId,
                        targetPeerId
                        );
                }

            /*
             * AcceptorNotify implementation
             */

            virtual bool peerConnectedNotify(
                SAA_in                  const uuid_t&                                       peerId,
                SAA_in_opt              CompletionCallback&&                                completionCallback
                )
                OVERRIDE
            {
                BL_UNUSED( completionCallback );

                /*
                 * For peers which are connecting directly to the backend message routing should
                 * be disabled
                 *
                 * Return 'false' to indicate that the call completed synchronously and that the
                 * completion callback won't be invoked
                 */

                if( m_peerIdRoutingCache -> dissociateTargetPeerId( peerId ) )
                {
                    BL_LOG(
                        Logging::trace(),
                        BL_MSG()
                            << "Peer id "
                            << str::quoteString( uuids::uuid2string( peerId ) )
                            << " was removed from the routing table as it has connected directly to the backend"
                        );
                }

                return false;
            }

            virtual bool peerDisconnectedNotify(
                SAA_in                  const uuid_t&                                       peerId,
                SAA_in_opt              CompletionCallback&&                                completionCallback
                )
                OVERRIDE
            {
                BL_UNUSED( peerId );
                BL_UNUSED( completionCallback );

                /*
                 * Nothing to do for this notification - just return 'false' to indicate that the
                 * call completed synchronously and that the completion callback won't be invoked
                 */

                return false;
            }
        };

        typedef om::ObjectImpl< BrokerBackendProcessingT<> > BrokerBackendProcessing;

    } // messaging

} // bl

#endif /* __BL_MESSAGING_BROKERBACKENDPROCESSING_H_ */
