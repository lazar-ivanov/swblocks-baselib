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

#ifndef __UTEST_TESTOUTGOINGCONNECTION_H_
#define __UTEST_TESTOUTGOINGCONNECTION_H_

#include <baselib/messaging/BackendProcessing.h>
#include <baselib/messaging/BackendProcessingBase.h>
#include <baselib/messaging/BrokerDispatchingBackendProcessing.h>
#include <baselib/messaging/BrokerErrorCodes.h>
#include <baselib/messaging/TcpBlockServerMessageDispatcher.h>
#include <baselib/messaging/TcpBlockTransferServer.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/SimpleTaskControlToken.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TaskBase.h>
#include <baselib/tasks/TasksUtils.h>
#include <baselib/tasks/TcpBaseTasks.h>
#include <baselib/tasks/TcpSslBaseTasks.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/Uuid.h>
#include <baselib/core/BaseIncludes.h>

#include <atomic>
#include <cstddef>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>

#include <utests/baselib/DispatchingBackendTestUtils.h>
#include <utests/baselib/MachineGlobalTestLock.h>
#include <utests/baselib/TestTaskUtils.h>
#include <utests/baselib/UtfArgsParser.h>
#include <utests/baselib/UtfCrypto.h>
#include <utests/baselib/Utf.h>

/*
 * The connections which a broker's dispatching backend accepts, and what it sends to them: over TCP and over TLS
 *
 * connector_t is the one of TestIO2.h, which stands ahead of this header in the main
 */

namespace
{
    using namespace bl;

    typedef bl::tasks::TcpConnectionEstablisherConnectorImpl< bl::tasks::TcpSslSocketAsyncBase >    ssl_connector_t;

    /**
     * @brief The outcome of the blocks scheduled on an auto push connection
     *
     * The completion callbacks run on the thread pool thread which executed
     * continuationTask(), so the counters have to be atomic and the state has to outlive
     * the enclosing scope - it is always held by a std::shared_ptr captured by value
     */

    struct BlockCallbackState
    {
        BL_NO_COPY_OR_MOVE( BlockCallbackState )

    public:

        std::atomic< std::size_t >                                                  invocations;
        std::atomic< std::size_t >                                                  withException;
        std::atomic< std::size_t >                                                  badExceptions;

        os::mutex                                                                   lock;
        std::exception_ptr                                                          lastException;

        BlockCallbackState()
            :
            invocations( 0U ),
            withException( 0U ),
            badExceptions( 0U )
        {
        }
    };

    inline void recordBlockCallback(
        SAA_in              const std::shared_ptr< BlockCallbackState >&            state,
        SAA_in              const std::exception_ptr&                               eptr
        ) NOEXCEPT
    {
        BL_NOEXCEPT_BEGIN()

        if( eptr )
        {
            ++state -> withException;

            /*
             * A delivered exception must always be a real one - an empty or a garbage
             * exception_ptr would be counted here
             */

            try
            {
                cpp::safeRethrowException( eptr );

                ++state -> badExceptions;
            }
            catch( std::exception& )
            {
                /*
                 * The expected shape
                 */
            }
            catch( ... )
            {
                ++state -> badExceptions;
            }

            BL_MUTEX_GUARD( state -> lock );

            if( ! state -> lastException )
            {
                state -> lastException = eptr;
            }
        }

        /*
         * The invocation counter is bumped last so a waiter which observes it can rely on
         * the exception having been recorded already
         */

        ++state -> invocations;

        BL_NOEXCEPT_END()
    }

    /**
     * @brief A one-shot rejecting decorator over a messaging backend
     *
     * BrokerErrorCodes classifies an expected broker error by its error code, and the only
     * per chunk failure utest::BackendImplTestT can inject is ENOENT, which is *not* an
     * expected broker error - so the expected-error arm of
     * TcpBlockTransferClientAutoPushConnectionT::continuationTask() needs a rejection of
     * its own. Every call is forwarded to the inner backend while the flag is clear, so the
     * fixture is otherwise unchanged
     */

    class OneShotRejectingBackend : public messaging::BackendProcessingBase
    {
    protected:

        typedef OneShotRejectingBackend                                             this_type;

        const om::ObjPtr< messaging::BackendProcessing >                            m_inner;
        std::atomic< bool >                                                         m_rejectNextBlock;

        OneShotRejectingBackend( SAA_in om::ObjPtr< messaging::BackendProcessing >&& inner )
            :
            m_inner( BL_PARAM_FWD( inner ) ),
            m_rejectNextBlock( false )
        {
        }

        static void rejectTheBlock()
        {
            /*
             * It must be a ServerErrorException carrying a generic category error code,
             * otherwise chk4ServerErrors() records errorValue = 0 and the client sees the
             * generic "Unexpected server error has occurred" instead
             */

            BL_THROW(
                ServerErrorException()
                    << eh::errinfo_error_code(
                        eh::errc::make_error_code( messaging::BrokerErrorCodes::AuthorizationFailed )
                        ),
                BL_MSG()
                    << "Injected authorization failure for the message"
                );
        }

    public:

        void rejectNextBlock() NOEXCEPT
        {
            m_rejectNextBlock = true;
        }

        virtual bool autoBlockDispatching() const NOEXCEPT OVERRIDE
        {
            return m_inner -> autoBlockDispatching();
        }

        virtual void setHostServices( SAA_in om::ObjPtr< om::Proxy >&& hostServices ) NOEXCEPT OVERRIDE
        {
            m_inner -> setHostServices( BL_PARAM_FWD( hostServices ) );
        }

        virtual bool isConnected() const NOEXCEPT OVERRIDE
        {
            return m_inner -> isConnected();
        }

        virtual auto createBackendProcessingTask(
            SAA_in                  const OperationId                               operationId,
            SAA_in                  const CommandId                                 commandId,
            SAA_in                  const bl::uuid_t&                               sessionId,
            SAA_in                  const bl::uuid_t&                               chunkId,
            SAA_in_opt              const bl::uuid_t&                               sourcePeerId,
            SAA_in_opt              const bl::uuid_t&                               targetPeerId,
            SAA_in_opt              const om::ObjPtr< data::DataBlock >&            data
            )
            -> om::ObjPtr< tasks::Task > OVERRIDE
        {
            if( m_rejectNextBlock.exchange( false ) )
            {
                return tasks::SimpleTaskImpl::createInstance< tasks::Task >( &this_type::rejectTheBlock );
            }

            return m_inner -> createBackendProcessingTask(
                operationId,
                commandId,
                sessionId,
                chunkId,
                sourcePeerId,
                targetPeerId,
                data
                );
        }
    };

    typedef om::ObjectImpl< OneShotRejectingBackend > OneShotRejectingBackendImpl;

    template
    <
        typename DispatchingBackend,
        typename Connector,
        typename AsyncWrapper
    >
    void simpleConnectAndTransmitDataOutgoingTest()
    {
        using namespace bl;
        using namespace bl::data;
        using namespace bl::tasks;
        using namespace utest;

        typedef bl::tasks::detail::BlockTransferServerStateImpl< AsyncWrapper >                 BlockTransferServerState;
        typedef typename AsyncWrapper::backend_interface_t                                      backend_interface_t;

        typedef bl::tasks::TcpBlockTransferServerConnectionImpl
        <
            typename DispatchingBackend::acceptor_t::stream_t,
            AsyncWrapper
        >
        server_connection_t;

        typedef messaging::BrokerErrorCodes BrokerErrorCodes;

        test::MachineGlobalTestLock lock;

        tasks::scheduleAndExecuteInParallel(
            [ ]( SAA_in const om::ObjPtr< tasks::ExecutionQueue >& eq ) -> void
            {
                const auto controlToken = SimpleTaskControlTokenImpl::createInstance< TaskControlTokenRW >();
                const auto dataBlocksPool = datablocks_pool_type::createInstance();
                const auto backendImpl = BackendImplTestImpl::createInstance();

                /*
                 * The peer side backend is interposed so that exactly one delivered block can
                 * be made to fail with an *expected* broker error - see the sub-block below
                 * which verifies that such an error does not tear the connection down; while
                 * its flag is clear the decorator is fully transparent
                 */

                const auto rejectingBackend = OneShotRejectingBackendImpl::createInstance(
                    om::qi< messaging::BackendProcessing >( backendImpl )
                    );

                const auto backend = om::lockDisposable(
                    AsyncWrapper::template createInstance<>(
                        om::qi< backend_interface_t >( rejectingBackend ) /* writeBackend */,
                        om::qi< backend_interface_t >( rejectingBackend ) /* readBackend */,
                        test::UtfArgsParser::threadsCount(),
                        om::qi< TaskControlToken >( controlToken ),
                        0U /* maxConcurrentTasks */,
                        dataBlocksPool
                        )
                    );

                const auto serverState = BlockTransferServerState::createInstance( dataBlocksPool, backend );

                {
                    typedef tasks::detail::CommandBlock                                             CommandBlock;

                    typedef messaging::BackendProcessing::OperationId                               OperationId;
                    typedef messaging::BackendProcessing::CommandId                                 CommandId;

                    /*
                     * Define protocol data patterns for valid, invalid and unprocessed
                     */

                    const std::size_t protocolDataSize = 42U;
                    const std::size_t protocolDataOffset = DataBlock::defaultCapacity() - protocolDataSize;
                    const std::string protocolData( protocolDataSize, 'A' );

                    UTF_REQUIRE_EQUAL( protocolData.size(), protocolDataSize );

                    for( std::size_t i = 0U; i < protocolDataSize; ++i )
                    {
                        UTF_REQUIRE_EQUAL( protocolData[ i ], 'A' );
                    }

                    const std::string protocolDataInvalid( protocolDataSize, 'B' );
                    const std::string protocolDataUnprocessed( protocolDataSize, 'U' );

                    UTF_REQUIRE_EQUAL( protocolData.size(), protocolDataInvalid.size() );
                    UTF_REQUIRE_EQUAL( protocolData.size(), protocolDataUnprocessed.size() );

                    /*
                     * Define some local callbacks to be shared and used below:
                     *
                     * createBlock( ... ) to allocate new block from the pool initialize it accordingly
                     *
                     * onReady( ... ) callback which will mark data block with a special pattern and
                     *     return it to the pool
                     */

                    const auto createBlock = [ & ]( SAA_in const bool unprocessed ) -> om::ObjPtr< data::DataBlock >
                    {
                        auto dataBlock = DataBlock::get( dataBlocksPool );

                        UTF_REQUIRE_EQUAL( DataBlock::defaultCapacity(), dataBlock -> capacity() );

                        dataBlock -> setSize( dataBlock -> capacity() );

                        UTF_REQUIRE( ( protocolDataOffset + protocolData.size() ) == dataBlock -> size() );

                        const auto& dataToCopy = unprocessed ? protocolDataUnprocessed : protocolData;

                        std::memcpy(
                            dataBlock -> begin() + protocolDataOffset,
                            dataToCopy.c_str(),
                            dataToCopy.size()
                            );

                        dataBlock -> setOffset1( protocolDataOffset );

                        return dataBlock;
                    };

                    const auto onReady = [ & ](
                        SAA_in              const om::ObjPtrCopyable< DataBlock >&          dataBlock,
                        SAA_in              const std::exception_ptr&                       eptr
                        )
                        -> void
                    {
                        BL_NOEXCEPT_BEGIN()

                        if( eptr )
                        {
                            cpp::safeRethrowException( eptr );
                        }

                        UTF_REQUIRE_EQUAL( protocolDataOffset, dataBlock -> offset1() );

                        UTF_REQUIRE( ( protocolDataOffset + protocolData.size() ) == dataBlock -> size() );

                        UTF_REQUIRE_EQUAL(
                            0,
                            std::memcmp(
                                dataBlock -> begin() + protocolDataOffset,
                                protocolData.c_str(),
                                protocolData.size()
                                )
                            );

                        std::memcpy(
                            dataBlock -> begin() + protocolDataOffset,
                            protocolDataInvalid.c_str(),
                            protocolDataInvalid.size()
                            );

                        dataBlocksPool -> put( om::copy( dataBlock ) );

                        BL_NOEXCEPT_END()
                    };

                    /*
                     * Create the dispatching backend and run the tests
                     */

                    const long heartbeatIntervalInSeconds = 2L;

                    const auto processingBackend =
                        LocalBackendProcessingImpl::template createInstance< messaging::BackendProcessing >(
                            protocolDataOffset                          /* dataExpectedOffset */,
                            cpp::copy( protocolData )                   /* dataProcessed */,
                            cpp::copy( protocolDataUnprocessed )        /* dataUnprocessed */
                            );

                    const auto peerId = uuids::create();

                    const auto dispatchingBackendImpl = om::lockDisposable(
                        DispatchingBackend::template createInstance< DispatchingBackend >(
                            om::copy( processingBackend ),
                            controlToken,
                            dataBlocksPool,
                            "localhost",
                            28100,
                            test::UtfCrypto::getDefaultServerKey()              /* privateKeyPem */,
                            test::UtfCrypto::getDefaultServerCertificate()      /* certificatePem */,
                            peerId,
                            time::seconds( heartbeatIntervalInSeconds )         /* heartbeatInterval */
                            )
                        );

                    UTF_REQUIRE( dispatchingBackendImpl );

                    const auto& acceptor = dispatchingBackendImpl -> acceptor();

                    /*
                     * Sleep for a couple of seconds to give it a chance to start the server
                     */

                    os::sleep( time::milliseconds( 2000 ) );

                    {
                        {
                            /*
                             * Simply create a large # of connections first to observe the smooth
                             * logging and then shut them down immediately
                             */

                            tasks::scheduleAndExecuteInParallel(
                                [ & ]( SAA_in const om::ObjPtr< tasks::ExecutionQueue >& eqLocal ) -> void
                                {
                                    const std::size_t maxConnections = 220U;

                                    for( std::size_t i = 0U; i < maxConnections; ++i )
                                    {
                                        const auto connector =
                                            Connector::template createInstance<>( "localhost", 28100 );

                                        const auto taskConnector = om::qi< tasks::Task >( connector );
                                        eqLocal -> push_back( taskConnector );
                                        eqLocal -> waitForSuccess( taskConnector );

                                        const auto peerId = uuids::create();

                                        const auto transfer =
                                            server_connection_t::createInstance( serverState, peerId );

                                        UTF_REQUIRE_EQUAL( transfer -> peerId(), peerId );
                                        UTF_REQUIRE_EQUAL( transfer -> remotePeerId(), uuids::nil() );

                                        transfer -> attachStream( connector -> detachStream() );
                                        eqLocal -> push_back( om::qi< tasks::Task >( transfer ) );
                                    }

                                    os::sleep( time::seconds( 1L ) );

                                    eqLocal -> forceFlushNoThrow();

                                    /*
                                     * Note that after we shutdown the connections on the client side we need
                                     * to wait for at least heartbeatIntervalInSeconds + some extra timeout
                                     * to ensure that the server tasks have sent heartbeat messages and have
                                     * disconnected (after which point we should not have any server tasks
                                     * associated with the acceptor - see UTF_REQUIRE_EQUAL check below)
                                     */

                                    os::sleep( time::seconds( heartbeatIntervalInSeconds ) + time::seconds( 5L ) );

                                    UTF_REQUIRE_EQUAL( acceptor -> activeEndpoints().size(), 0U );
                                }
                                );
                        }

                        const auto connector = Connector::template createInstance< Connector >( "localhost", 28100 );
                        const auto taskConnector = om::qi< tasks::Task >( connector.get() );
                        eq -> push_back( taskConnector );
                        eq -> waitForSuccess( taskConnector );

                        const auto peerId = uuids::create();

                        const auto transfer = server_connection_t::createInstance( serverState, peerId );

                        /*
                         * This will allow to test for successful SSL shutdown as the
                         * default behavior is to not do SSL shutdown if task is canceled
                         */

                        transfer -> forceShutdownContinuation( true );

                        UTF_REQUIRE_EQUAL( transfer -> peerId(), peerId );
                        UTF_REQUIRE_EQUAL( transfer -> remotePeerId(), uuids::nil() );

                        transfer -> attachStream( connector -> detachStream() );
                        const auto taskTransfer = om::qi< tasks::Task >( transfer );
                        eq -> push_back( taskTransfer );

                        /*
                         * The taskTransfer task is now a server style connection and will never terminate
                         * on its own, so we need to cancel it explicitly when we exit the scope
                         */

                        auto guard = BL_SCOPE_GUARD(
                            {
                                if( server_connection_t::isProtocolHandshakeNeeded )
                                {
                                    UTF_REQUIRE( transfer -> isShutdownNeeded() );
                                }

                                BL_NOEXCEPT_BEGIN()

                                try
                                {
                                    cancelAndWaitForSuccess( eq, taskTransfer );
                                }
                                catch( std::exception& e )
                                {
                                    const auto* errorCode = eh::get_error_info< eh::errinfo_error_code >( e );

                                    if(
                                        ! TcpSocketCommonBase::isExpectedSocketException(
                                            true /* isCancelExpected */,
                                            errorCode
                                            )
                                        )
                                    {
                                        throw;
                                    }
                                }

                                BL_NOEXCEPT_END()

                                /*
                                 * Since the task was cancelled by forcefully closing the socket
                                 * it would terminate without having a chance to execute proper
                                 * SSL shutdown sequence (and this is expected)
                                 *
                                 * However since the SSL tasks explicitly handles this
                                 * isShutdownNeeded() should still return false
                                 */

                                UTF_REQUIRE( ! transfer -> hasShutdownCompletedSuccessfully() );
                                UTF_REQUIRE( ! transfer -> isShutdownNeeded() );
                            }
                            );

                        /*
                         * Wait for the server connection to be established
                         */

                        typedef typename DispatchingBackend::acceptor_t             acceptor_t;
                        typedef typename acceptor_t::connection_t                   connection_t;

                        std::size_t retries = 0;
                        const std::size_t maxRetries = 2 * 60;
                        om::ObjPtr< connection_t > serverTask;

                        for( ;; )
                        {
                            os::sleep( time::seconds( 1 ) );

                            chkTaskCompletedOkOrRunning( acceptor );
                            chkTaskCompletedOkOrRunning( transfer );

                            const auto serverEndpoints = acceptor -> activeEndpoints();

                            if( serverEndpoints.size() )
                            {
                                UTF_REQUIRE_EQUAL( serverEndpoints.size(), 1U );

                                serverTask = om::qi< connection_t >( serverEndpoints.back() );

                                chkTaskCompletedOkOrRunning( serverTask );
                                if( serverTask -> lastSuccessfulHeartbeat() != time::neg_infin )
                                {
                                    break;
                                }
                            }

                            if( retries > maxRetries )
                            {
                                UTF_FAIL( "Connection with server can't be established" );
                            }

                            ++retries;
                        }

                        UTF_REQUIRE( serverTask -> lastSuccessfulHeartbeat() != time::neg_infin );

                        const auto& serverConnection = serverTask -> connection();
                        UTF_REQUIRE( serverConnection -> isClientVersionNegotiated() );

                        UTF_REQUIRE_EQUAL( transfer -> peerId(), peerId );
                        UTF_REQUIRE_EQUAL( transfer -> remotePeerId(), serverConnection -> peerId() );
                        UTF_REQUIRE_EQUAL( serverConnection -> remotePeerId(), transfer -> peerId() );

                        UTF_REQUIRE(
                            serverConnection -> targetPeerId() == uuids::nil() ||
                            serverConnection -> targetPeerId() == transfer -> peerId()
                            );

                        UTF_REQUIRE_EQUAL(
                            serverConnection -> clientVersion(),
                            CommandBlock::BLOB_TRANSFER_PROTOCOL_CLIENT_VERSION_V2
                            );

                        /*
                         * Wait until the last heartbeat changes and ensure it has moved forward
                         */

                        const auto waitForNewHeartbeat = [ & ](
                            SAA_in              const time::ptime&                              referenceTimestamp
                            ) -> time::ptime
                        {
                            retries = 0;
                            time::ptime newHeartbeat;

                            for( ;; )
                            {
                                newHeartbeat = serverTask -> lastSuccessfulHeartbeat();

                                if( newHeartbeat > referenceTimestamp )
                                {
                                    break;
                                }

                                os::sleep( time::seconds( 1 ) );

                                ++retries;
                            }

                            return newHeartbeat;
                        };

                        const auto lastSuccessfulHeartbeat = serverTask -> lastSuccessfulHeartbeat();
                        UTF_REQUIRE( waitForNewHeartbeat( lastSuccessfulHeartbeat ) > lastSuccessfulHeartbeat );

                        /*
                         * Send a data block and then verify that the targetPeerId and sourcePeerId
                         * are propagated correctly
                         */

                        auto targetPeerId = uuids::create();
                        const auto sourcePeerId = serverConnection -> peerId();

                        const auto waitForBlocks = [ & ]( SAA_in const std::size_t blocksNo ) -> void
                        {
                            retries = 0;

                            for( ;; )
                            {
                                chkTaskCompletedOkOrRunning( acceptor );
                                chkTaskCompletedOkOrRunning( transfer );
                                chkTaskCompletedOkOrRunning( serverTask );

                                os::sleep( time::seconds( 1 ) );

                                BL_ASSERT( backendImpl -> saveCalls() <= blocksNo );

                                if( backendImpl -> saveCalls() == blocksNo )
                                {
                                    break;
                                }

                                if( retries > maxRetries )
                                {
                                    UTF_FAIL( "Connection with server can't be established" );
                                }

                                ++retries;
                            }
                        };

                        const auto scheduleBlocks = [ & ]( SAA_in const std::size_t noOfBlocks ) -> std::size_t
                        {
                            for( std::size_t i = 0U; i < noOfBlocks; ++i )
                            {
                                const auto dataBlock = createBlock( false /* unprocessed */ );

                                try
                                {
                                    serverTask -> scheduleBlock(
                                        targetPeerId,
                                        om::copy( dataBlock ),
                                        cpp::bind< void /* result_type */ >(
                                            onReady,
                                            om::ObjPtrCopyable< DataBlock >( dataBlock ),
                                            _1 /* onReady - the NOEXCEPT completion callback */
                                            )
                                        );
                                }
                                catch( ServerErrorException& e )
                                {
                                    const auto* ec = e.errorCode();

                                    UTF_REQUIRE( ec );

                                    UTF_REQUIRE(
                                        eh::errc::make_error_code( BrokerErrorCodes::TargetPeerQueueFull ) == *ec
                                        );

                                    return i;
                                }
                            }

                            return noOfBlocks;
                        };

                        std::size_t totalBlocksScheduled = 0U;

                        backendImpl -> setExpectRealData( true );

                        UTF_REQUIRE_EQUAL( totalBlocksScheduled, backendImpl -> saveCalls() );

                        UTF_REQUIRE_EQUAL( scheduleBlocks( 1 ), 1U );
                        totalBlocksScheduled += 1;
                        waitForBlocks( totalBlocksScheduled );

                        UTF_REQUIRE_EQUAL( targetPeerId, backendImpl -> targetPeerId() );
                        UTF_REQUIRE_EQUAL( sourcePeerId, backendImpl -> sourcePeerId() );
                        UTF_REQUIRE_EQUAL( totalBlocksScheduled, backendImpl -> saveCalls() );

                        targetPeerId = uuids::create();

                        UTF_REQUIRE_EQUAL( scheduleBlocks( 1 ), 1U );
                        totalBlocksScheduled += 1;
                        waitForBlocks( totalBlocksScheduled );

                        UTF_REQUIRE_EQUAL( targetPeerId, backendImpl -> targetPeerId() );
                        UTF_REQUIRE_EQUAL( sourcePeerId, backendImpl -> sourcePeerId() );
                        UTF_REQUIRE_EQUAL( totalBlocksScheduled, backendImpl -> saveCalls() );

                        {
                            /*
                             * An expected broker error must not tear down the outbound connection
                             *
                             * When the block in flight fails with a ServerErrorException whose code
                             * is one of BrokerErrorCodes::{AuthorizationFailed,
                             * ProtocolValidationFailed, TargetPeerNotFound, TargetPeerQueueFull},
                             * continuationTask() pops that one block, invokes its callback with the
                             * exception and keeps going. Collapsing that expected / fatal split
                             * would make one rejected message drop the whole broker to peer
                             * connection, unregister the peer and fail every other queued block -
                             * a cascading outage from a single bad message
                             */

                            const auto rejectedState = std::make_shared< BlockCallbackState >();
                            const auto rejectedBlock = createBlock( false /* unprocessed */ );

                            rejectingBackend -> rejectNextBlock();

                            serverTask -> scheduleBlock(
                                targetPeerId,
                                om::copy( rejectedBlock ),
                                cpp::bind< void /* result_type */ >(
                                    &recordBlockCallback,
                                    rejectedState,
                                    _1 /* the NOEXCEPT completion callback */
                                    )
                                );

                            retries = 0;

                            while( 0U == rejectedState -> invocations.load() )
                            {
                                if( retries > maxRetries )
                                {
                                    UTF_FAIL( "The rejected block callback was never invoked" );

                                    break;
                                }

                                os::sleep( time::seconds( 1 ) );

                                ++retries;
                            }

                            UTF_REQUIRE_EQUAL( rejectedState -> invocations.load(), 1U );
                            UTF_REQUIRE_EQUAL( rejectedState -> withException.load(), 1U );
                            UTF_REQUIRE_EQUAL( rejectedState -> badExceptions.load(), 0U );
                            UTF_REQUIRE( rejectedState -> lastException );

                            try
                            {
                                cpp::safeRethrowException( rejectedState -> lastException );

                                UTF_FAIL( "The rejected block must have failed" );
                            }
                            catch( ServerErrorException& e )
                            {
                                const auto* ec = e.errorCode();

                                UTF_REQUIRE( ec );

                                UTF_REQUIRE(
                                    eh::errc::make_error_code( BrokerErrorCodes::AuthorizationFailed ) == *ec
                                    );
                            }

                            /*
                             * The outbound connection survived, no Unregister was delivered and
                             * the registry still routes to this peer
                             */

                            UTF_REQUIRE( Task::Completed != serverTask -> getState() );

                            UTF_REQUIRE(
                                dispatchingBackendImpl -> getAllActiveQueuesIds().count( transfer -> peerId() )
                                );

                            UTF_REQUIRE_EQUAL( totalBlocksScheduled, backendImpl -> saveCalls() );

                            dataBlocksPool -> put( om::copy( rejectedBlock ) );

                            /*
                             * The next block is delivered normally - the task returned to its
                             * normal cycle
                             */

                            const auto followUpState = std::make_shared< BlockCallbackState >();
                            const auto followUpBlock = createBlock( false /* unprocessed */ );

                            serverTask -> scheduleBlock(
                                targetPeerId,
                                om::copy( followUpBlock ),
                                cpp::bind< void /* result_type */ >(
                                    &recordBlockCallback,
                                    followUpState,
                                    _1 /* the NOEXCEPT completion callback */
                                    )
                                );

                            ++totalBlocksScheduled;
                            waitForBlocks( totalBlocksScheduled );

                            retries = 0;

                            while( 0U == followUpState -> invocations.load() )
                            {
                                if( retries > maxRetries )
                                {
                                    UTF_FAIL( "The follow up block callback was never invoked" );

                                    break;
                                }

                                os::sleep( time::seconds( 1 ) );

                                ++retries;
                            }

                            UTF_REQUIRE_EQUAL( followUpState -> invocations.load(), 1U );
                            UTF_REQUIRE_EQUAL( followUpState -> withException.load(), 0U );
                            UTF_REQUIRE( ! followUpState -> lastException );

                            UTF_REQUIRE_EQUAL( totalBlocksScheduled, backendImpl -> saveCalls() );

                            dataBlocksPool -> put( om::copy( followUpBlock ) );

                            const auto heartbeatBeforeReject = serverTask -> lastSuccessfulHeartbeat();

                            UTF_REQUIRE(
                                waitForNewHeartbeat( heartbeatBeforeReject ) > heartbeatBeforeReject
                                );

                            backendImpl -> assertions().requireNone();
                        }

                        auto noOfBlocksToSchedule = connection_t::BLOCK_QUEUE_SIZE / 2;

                        UTF_REQUIRE_EQUAL( scheduleBlocks( noOfBlocksToSchedule ), noOfBlocksToSchedule );
                        totalBlocksScheduled += noOfBlocksToSchedule;
                        waitForBlocks( totalBlocksScheduled );

                        UTF_REQUIRE_EQUAL( targetPeerId, backendImpl -> targetPeerId() );
                        UTF_REQUIRE_EQUAL( sourcePeerId, backendImpl -> sourcePeerId() );
                        UTF_REQUIRE_EQUAL( totalBlocksScheduled, backendImpl -> saveCalls() );

                        os::sleep( time::seconds( 2L * heartbeatIntervalInSeconds ) );

                        UTF_REQUIRE_EQUAL( targetPeerId, backendImpl -> targetPeerId() );
                        UTF_REQUIRE_EQUAL( sourcePeerId, backendImpl -> sourcePeerId() );
                        UTF_REQUIRE_EQUAL( totalBlocksScheduled, backendImpl -> saveCalls() );

                        typedef cpp::function< std::size_t () > blocks_schedule_callback_t;

                        const auto perfTest = [ & ]( SAA_in const blocks_schedule_callback_t& callback ) -> void
                        {
                            BL_LOG(
                                Logging::debug(),
                                BL_MSG()
                                    << "Start sending data ..."
                                );

                            const auto t1 = bl::time::microsec_clock::universal_time();

                            const auto noOfBlocksScheduled = callback();

                            /*
                             * Note that to measure accurately we need to remember the last heartbeat
                             * before we start sending and then measure from t1 until a new heartbeat
                             * but not until the time after the wait because the wait can add up a
                             * second rounding time which can skew the measurement significantly
                             */

                            const auto duration = waitForNewHeartbeat( t1 /* referenceTimestamp */ ) - t1;
                            const auto durationInSeconds = duration.total_milliseconds() / 1000.0;

                            const auto totalSizeInMB =
                                ( noOfBlocksScheduled * DataBlock::defaultCapacity() ) / ( 1024 * 1024.0 );

                            BL_LOG(
                                Logging::debug(),
                                BL_MSG()
                                    << "Sending "
                                    << totalSizeInMB
                                    << " MB ("
                                    << noOfBlocksScheduled
                                    << " messages) took "
                                    << durationInSeconds
                                    << " seconds; "
                                    << "speed is "
                                    << ( totalSizeInMB / durationInSeconds )
                                    << " MB/s"
                                );

                            UTF_REQUIRE_EQUAL( targetPeerId, backendImpl -> targetPeerId() );
                            UTF_REQUIRE_EQUAL( sourcePeerId, backendImpl -> sourcePeerId() );
                            UTF_REQUIRE_EQUAL( totalBlocksScheduled, backendImpl -> saveCalls() );

                            os::sleep( time::seconds( 2 * heartbeatIntervalInSeconds ) );

                            UTF_REQUIRE_EQUAL( totalBlocksScheduled, backendImpl -> saveCalls() );

                            backendImpl -> assertions().requireNone();
                        };

                        /*
                         * Schedule some blocks directly on the acceptor to test raw performance
                         */

                        const auto noOfPerfTestBlocks = connection_t::BLOCK_QUEUE_SIZE * 5;

                        perfTest(
                            [ & ]() -> std::size_t
                            {
                                noOfBlocksToSchedule = noOfPerfTestBlocks;
                                const auto noOfBlocksScheduled = scheduleBlocks( noOfBlocksToSchedule );

                                UTF_REQUIRE( noOfBlocksScheduled <= noOfBlocksToSchedule );
                                totalBlocksScheduled += noOfBlocksScheduled;
                                waitForBlocks( totalBlocksScheduled );

                                return noOfBlocksScheduled;
                            }
                            );

                        /*
                         * Schedule some blocks via the dispatching backend interface to test
                         * this execution path
                         */

                        perfTest(
                            [ & ]() -> std::size_t
                            {
                                const std::size_t noOfBlocksToSchedule = noOfPerfTestBlocks;
                                std::size_t noOfBlocksScheduled = 0U;

                                tasks::scheduleAndExecuteInParallel(
                                    [ & ]( SAA_in const om::ObjPtr< tasks::ExecutionQueue >& eqLocal ) -> void
                                    {
                                        eqLocal -> setOptions( ExecutionQueue::OptionKeepAll );

                                        const auto dispatchingBackend =
                                            om::qi< messaging::BackendProcessing >( dispatchingBackendImpl );

                                        const auto sessionId = uuids::create();
                                        const auto chunkId = uuids::create();

                                        targetPeerId = transfer -> peerId();

                                        std::unordered_map< const Task*, om::ObjPtr< DataBlock > > dataBlocksInProgress;

                                        const auto scheduleNewBlock = [ & ]() -> void
                                        {
                                            const auto dataBlock = createBlock( true /* unprocessed */ );

                                            const auto task = dispatchingBackend -> createBackendProcessingTask(
                                                OperationId::Put,
                                                CommandId::None,
                                                sessionId,
                                                chunkId,
                                                sourcePeerId,
                                                targetPeerId,
                                                dataBlock
                                                );

                                            const auto pair =
                                                dataBlocksInProgress.emplace( task.get(), om::copy( dataBlock ) );

                                            UTF_REQUIRE( pair.second );

                                            eqLocal -> push_back( task );
                                        };

                                        /*
                                         * We should be able to schedule safely at least
                                         * connection_t::BLOCK_QUEUE_SIZE / 2 workers before filling up the queue
                                         */

                                        const std::size_t noOfWorkers = connection_t::BLOCK_QUEUE_SIZE / 2;

                                        for( std::size_t i = 0U; i < noOfWorkers; ++i )
                                        {
                                            scheduleNewBlock();
                                        }

                                        noOfBlocksScheduled += noOfWorkers;

                                        const auto popTask = [ & ]() -> void
                                        {
                                            const auto task = eqLocal -> pop();

                                            const auto eptr = task -> exception();

                                            if( eptr )
                                            {
                                                cpp::safeRethrowException( eptr );
                                            }

                                            const auto pos = dataBlocksInProgress.find( task.get() );
                                            UTF_REQUIRE( pos != std::end( dataBlocksInProgress ) );

                                            /*
                                             * onReady will check the block has the correct
                                             * pattern and then will mark it with a different pattern
                                             * before it gets returned in the data blocks pool
                                             */

                                            onReady( pos -> second, eptr );
                                            dataBlocksInProgress.erase( pos );
                                        };

                                        while( noOfBlocksScheduled < noOfBlocksToSchedule )
                                        {
                                            popTask();

                                            scheduleNewBlock();

                                            ++noOfBlocksScheduled;
                                        }

                                        while( ! eqLocal -> isEmpty() )
                                        {
                                            popTask();
                                        }

                                        totalBlocksScheduled += noOfBlocksScheduled;
                                    }
                                    );

                                return noOfBlocksScheduled;
                            }
                            );

                        os::sleep( time::seconds( 4 ) );

                        /*
                         * Fill the pending queue and then drop the socket under the auto push
                         * connection while blocks are still queued
                         *
                         * When the connection terminates for any reason other than an expected
                         * broker error, every block still sitting in m_pendingQueue is swapped
                         * out under the lock and each of its callbacks is invoked *after* the
                         * lock is released. A lost callback is a hang in MessagingClientImpl,
                         * whose ExternalCompletionTasks wait on exactly these callbacks - the
                         * worst possible regression signature - and the only latent protection
                         * is the destructor's BL_RIP, which fires only if the swap itself is
                         * lost, so a regression which swapped but stopped invoking the
                         * callbacks would be completely silent
                         *
                         * A separate trivial callback is used here on purpose - onReady returns
                         * the block to the pool and asserts its content, which is not
                         * appropriate for a block which was never delivered
                         */

                        const auto drainState = std::make_shared< BlockCallbackState >();

                        std::size_t accepted = 0U;

                        for( std::size_t i = 0U; i < connection_t::BLOCK_QUEUE_SIZE; ++i )
                        {
                            try
                            {
                                serverTask -> scheduleBlock(
                                    targetPeerId,
                                    createBlock( false /* unprocessed */ ),
                                    cpp::bind< void /* result_type */ >(
                                        &recordBlockCallback,
                                        drainState,
                                        _1 /* the NOEXCEPT completion callback */
                                        )
                                    );
                            }
                            catch( ServerErrorException& e )
                            {
                                const auto* ec = e.errorCode();

                                UTF_REQUIRE( ec );

                                UTF_REQUIRE(
                                    eh::errc::make_error_code( BrokerErrorCodes::TargetPeerQueueFull ) == *ec
                                    );

                                break;
                            }

                            ++accepted;
                        }

                        UTF_REQUIRE( accepted > 0U );

                        guard.runNow();

                        retries = 0;

                        for( ;; )
                        {
                            os::sleep( time::seconds( 1 ) );

                            chkTaskCompletedOkOrRunning( acceptor );

                            if( Task::Completed == serverTask -> getState() )
                            {
                                break;
                            }

                            if( retries > maxRetries )
                            {
                                UTF_FAIL( "The server task did not finish in the expected time" );
                            }

                            ++retries;
                        }

                        /*
                         * Every accepted block's callback must have run exactly once
                         */

                        retries = 0;

                        while( drainState -> invocations.load() < accepted )
                        {
                            if( retries > maxRetries )
                            {
                                UTF_FAIL( "Not every pending block callback was invoked on teardown" );

                                break;
                            }

                            os::sleep( time::seconds( 1 ) );

                            ++retries;
                        }

                        BL_LOG(
                            Logging::debug(),
                            BL_MSG()
                                << "Teardown drain: accepted "
                                << accepted
                                << " blocks; callbacks invoked "
                                << drainState -> invocations.load()
                                << "; of which with an exception "
                                << drainState -> withException.load()
                            );

                        UTF_REQUIRE_EQUAL( drainState -> invocations.load(), accepted );

                        /*
                         * Deliberately a check and not a requirement - the accepted blocks may
                         * all have been delivered over loopback before the cancel landed
                         */

                        UTF_CHECK( drainState -> withException.load() > 0U );

                        UTF_REQUIRE_EQUAL( drainState -> badExceptions.load(), 0U );

                        UTF_REQUIRE( Task::Completed == serverConnection -> getState() );

                        {
                            /*
                             * Once the task is terminated every further block is rejected
                             * outright with a user friendly NotSupportedException carrying
                             * ErrorUuidNotConnectedToBroker - the uuid
                             * MessagingUtils::isRetryableMessagingBrokerError() keys its retry
                             * decision off, so a bare NotSupportedException, a
                             * ServerErrorException or a different flag would make the messaging
                             * client stop retrying after a broker connection drop and surface a
                             * hard failure instead of reconnecting
                             *
                             * A rejected block's callback must not fire - the caller learns of
                             * the failure through the throw
                             */

                            const auto rejectedOnTeardownState = std::make_shared< BlockCallbackState >();

                            const auto saveCallsBefore = backendImpl -> saveCalls();

                            const auto chkRejected = [ & ]( SAA_in const bool useTryScheduleBlock ) -> void
                            {
                                const auto dataBlock = createBlock( false /* unprocessed */ );

                                try
                                {
                                    if( useTryScheduleBlock )
                                    {
                                        ( void ) serverTask -> tryScheduleBlock(
                                            targetPeerId,
                                            om::copy( dataBlock ),
                                            cpp::bind< void /* result_type */ >(
                                                &recordBlockCallback,
                                                rejectedOnTeardownState,
                                                _1 /* the NOEXCEPT completion callback */
                                                )
                                            );
                                    }
                                    else
                                    {
                                        serverTask -> scheduleBlock(
                                            targetPeerId,
                                            om::copy( dataBlock ),
                                            cpp::bind< void /* result_type */ >(
                                                &recordBlockCallback,
                                                rejectedOnTeardownState,
                                                _1 /* the NOEXCEPT completion callback */
                                                )
                                            );
                                    }

                                    UTF_FAIL( "Scheduling a block on a terminated connection must throw" );
                                }
                                catch( bl::NotSupportedException& e )
                                {
                                    const auto* errorUuid = eh::get_error_info< eh::errinfo_error_uuid >( e );

                                    UTF_REQUIRE( errorUuid );

                                    UTF_REQUIRE_EQUAL(
                                        *errorUuid,
                                        messaging::uuiddefs::ErrorUuidNotConnectedToBroker()
                                        );
                                }

                                dataBlocksPool -> put( om::copy( dataBlock ) );
                            };

                            chkRejected( false /* useTryScheduleBlock */ );
                            chkRejected( true /* useTryScheduleBlock */ );

                            UTF_REQUIRE_EQUAL( rejectedOnTeardownState -> invocations.load(), 0U );
                            UTF_REQUIRE_EQUAL( backendImpl -> saveCalls(), saveCallsBefore );
                        }

                        backendImpl -> assertions().requireNone();

                        /*
                         * Since the remote peer task is cancelled by closing the socket
                         * this task would terminate without having a chance to execute
                         * proper shutdown (likely with one of the expected
                         * error codes which happen when the socket is closed abruptly)
                         *
                         * However since shutdown was attempted isShutdownNeeded() should
                         * still return false
                         */

                        UTF_REQUIRE( ! serverConnection -> hasShutdownCompletedSuccessfully() );
                        UTF_REQUIRE( ! serverConnection -> isShutdownNeeded() );
                    }
                }
            }
            );
    }

} // __unnamed

UTF_AUTO_TEST_CASE( IO_SimpleConnectAndTransmitDataMessageDispatcherOutgoingTests )
{
    simpleConnectAndTransmitDataOutgoingTest<
        bl::messaging::BrokerDispatchingBackendProcessingImpl               /* DispatchingBackend */,
        connector_t,                                                        /* Connector */
        bl::tasks::TcpBlockServerMessageDispatcher::async_wrapper_t         /* AsyncWrapper */
        >();
}

UTF_AUTO_TEST_CASE( IO_SslSimpleConnectAndTransmitDataMessageDispatcherOutgoingTests )
{
    simpleConnectAndTransmitDataOutgoingTest<
        bl::messaging::SslBrokerDispatchingBackendProcessingImpl            /* DispatchingBackend */,
        ssl_connector_t,                                                    /* Connector */
        bl::tasks::TcpSslBlockServerMessageDispatcher::async_wrapper_t      /* AsyncWrapper */
        >();
}

#endif /* __UTEST_TESTOUTGOINGCONNECTION_H_ */
