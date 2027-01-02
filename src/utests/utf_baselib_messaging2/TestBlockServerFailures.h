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

#ifndef __UTEST_TESTBLOCKSERVERFAILURES_H_
#define __UTEST_TESTBLOCKSERVERFAILURES_H_

#include <baselib/messaging/BackendProcessingBase.h>
#include <baselib/messaging/BlobServerFacade.h>
#include <baselib/messaging/BrokerErrorCodes.h>
#include <baselib/messaging/BrokerFacade.h>
#include <baselib/messaging/TcpBlockServerMessageDispatcher.h>
#include <baselib/messaging/TcpBlockTransferClient.h>

#include <baselib/tasks/Algorithms.h>

#include <baselib/core/BaseIncludes.h>

#include <atomic>
#include <cstdint>
#include <string>

#include <utests/baselib/LogCollector.h>
#include <utests/baselib/MachineGlobalTestLock.h>
#include <utests/baselib/TestTaskUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * What a client of a block server hears of a failure, CS-58 of
 * notes/plans/http2-branch-review-implementation-plan.md
 *
 * A server tells its client of a failure by a bit in its answer, and by a code beside that where it has one which
 * means the same on every platform. The cases look at the failures which have no such code. In messaging the client is
 * told one which it survives, and the client of a storage hears only that the server has failed. The server is a real
 * one over cleartext, and so is the client
 */

namespace utest
{
    namespace serverfailures
    {
        using namespace bl;
        using namespace bl::tasks;
        using namespace bl::messaging;

        typedef TcpBlockTransferClientConnectionImpl< TcpSocketAsyncBase >      connection_t;
        typedef TcpConnectionEstablisherConnectorImpl< TcpSocketAsyncBase >     connector_t;

        /**
         * @brief A task whose continuation does what the case says
         */

        template
        <
            typename E = void
        >
        class ScriptedTaskT : public SimpleTaskT<>
        {
            BL_DECLARE_OBJECT_IMPL( ScriptedTaskT )

        protected:

            const cpp::void_callback_t                                          m_continue;

            ScriptedTaskT(
                SAA_in          cpp::void_callback_t&&                          process,
                SAA_in          cpp::void_callback_t&&                          continueWith
                )
                :
                SimpleTaskT<>( BL_PARAM_FWD( process ) ),
                m_continue( BL_PARAM_FWD( continueWith ) )
            {
            }

        public:

            virtual om::ObjPtr< Task > continuationTask() OVERRIDE
            {
                if( m_continue )
                {
                    m_continue();
                }

                return nullptr;
            }
        };

        typedef om::ObjectImpl< ScriptedTaskT<> >                               ScriptedTask;

        /**
         * @brief A processing backend of a program's own, which leaves the dispatching to the broker. Its task does
         * what the case says, and so does whoever makes the task
         */

        class ScriptedBackend : public BackendProcessingBase
        {
        protected:

            cpp::void_callback_t                                                m_process;
            cpp::void_callback_t                                                m_continue;
            cpp::void_callback_t                                                m_makeTask;

        public:

            /**
             * @brief To be called only while no message is being processed
             */

            void process(
                SAA_in          cpp::void_callback_t&&                          process,
                SAA_in_opt      cpp::void_callback_t&&                          continueWith = cpp::void_callback_t(),
                SAA_in_opt      cpp::void_callback_t&&                          makeTask = cpp::void_callback_t()
                )
            {
                m_process = BL_PARAM_FWD( process );
                m_continue = BL_PARAM_FWD( continueWith );
                m_makeTask = BL_PARAM_FWD( makeTask );
            }

            virtual auto createBackendProcessingTask(
                SAA_in                  const OperationId                       operationId,
                SAA_in                  const CommandId                         commandId,
                SAA_in                  const uuid_t&                           sessionId,
                SAA_in                  const uuid_t&                           chunkId,
                SAA_in_opt              const uuid_t&                           sourcePeerId,
                SAA_in_opt              const uuid_t&                           targetPeerId,
                SAA_in_opt              const om::ObjPtr< data::DataBlock >&    data
                )
                -> om::ObjPtr< Task > OVERRIDE
            {
                BL_UNUSED( operationId );
                BL_UNUSED( commandId );
                BL_UNUSED( sessionId );
                BL_UNUSED( chunkId );
                BL_UNUSED( sourcePeerId );
                BL_UNUSED( targetPeerId );
                BL_UNUSED( data );

                if( m_makeTask )
                {
                    m_makeTask();
                }

                return ScriptedTask::createInstance< Task >( cpp::copy( m_process ), cpp::copy( m_continue ) );
            }
        };

        typedef om::ObjectImpl< ScriptedBackend >                               ScriptedBackendImpl;

        inline auto codeText( SAA_in const int errNo ) -> std::string
        {
            return "a server error with the code " + std::to_string( errNo );
        }

        inline auto noCodeText() -> std::string
        {
            return "a server error: Unexpected server error has occurred";
        }

        /**
         * @brief What the client was told, as one text
         */

        inline auto answerOf( SAA_in const om::ObjPtr< Task >& task ) -> std::string
        {
            if( ! task -> isFailed() )
            {
                return "success";
            }

            try
            {
                cpp::safeRethrowException( task -> exception() );
            }
            catch( ServerErrorException& e )
            {
                const auto* const errNo = eh::get_error_info< eh::errinfo_errno >( e );

                return errNo ? codeText( *errNo ) : std::string( "a server error: " ) + e.what();
            }
            catch( std::exception& e )
            {
                return std::string( "another failure: " ) + e.what();
            }

            return "nothing";
        }

        inline auto connect( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> om::ObjPtr< connection_t >
        {
            const auto connector = connector_t::createInstance(
                std::string( test::UtfArgsParser::host() ),
                test::UtfArgsParser::port()
                );

            const auto taskConnector = om::qi< Task >( connector );

            eq -> push_back( taskConnector );
            eq -> waitForSuccess( taskConnector );

            auto transfer = connection_t::createInstance(
                connection_t::CommandId::NoCommand,
                uuids::create()                                                 /* peerId */,
                data::datablocks_pool_type::createInstance( "[client pool]" )
                );

            transfer -> attachStream( connector -> detachStream() );

            return transfer;
        }

        /**
         * @brief Sends one block over the connection, and returns what the client was told of it
         */

        inline auto send(
            SAA_in          const om::ObjPtr< ExecutionQueue >&                 eq,
            SAA_in          const om::ObjPtr< connection_t >&                   transfer,
            SAA_in          const uuid_t&                                       chunkId,
            SAA_in_opt      const BlockTransferDefs::BlockType                  blockType =
                                BlockTransferDefs::BlockType::Normal
            )
            -> std::string
        {
            transfer -> setCommandInfo(
                connection_t::CommandId::SendChunk,
                chunkId,
                nullptr                                                         /* chunkData */,
                blockType
                );

            transfer -> setChunkData( BackendImplTestImpl::initDataBlock() );

            const auto task = om::qi< Task >( transfer );

            eq -> push_back( task );
            eq -> wait( task );

            return answerOf( task );
        }

    } // serverfailures

} // utest

UTF_AUTO_TEST_CASE( Messaging_AFailedMessageIsNotAcknowledgedTests )
{
    using namespace utest::serverfailures;

    test::MachineGlobalTestLock lock;

    /*
     * The level is that of the line which has the failure. Where the client hears a code which says nothing of it, the
     * log is the only place which does
     */

    struct Row
    {
        const char*                                                             name;
        cpp::void_callback_t                                                    process;
        cpp::void_callback_t                                                    continueWith;
        std::string                                                             expected;
        Logging::Level                                                          level;
        cpp::void_callback_t                                                    makeTask;
    };

    const int busy = eh::errc::device_or_resource_busy;
    const int timedOut = eh::errc::timed_out;

    const Row rows[] =
    {
        {
            "an errno (a control)",
            [ = ]() -> void
            {
                BL_THROW( UnexpectedException() << eh::errinfo_errno( busy ), "the processing fails" );
            },
            cpp::void_callback_t(),
            codeText( busy ),
            Logging::LL_DEBUG,
            cpp::void_callback_t()
        },
        {
            "an errno, of a failure which is marked as expected (a control)",
            [ = ]() -> void
            {
                BL_THROW(
                    UnexpectedException() << eh::errinfo_errno( busy ) << eh::errinfo_is_expected( true ),
                    "the processing fails"
                    );
            },
            cpp::void_callback_t(),
            codeText( busy ),
            Logging::LL_NONE,
            cpp::void_callback_t()
        },
        {
            "a code of the generic category and no errno (a control)",
            [ = ]() -> void
            {
                BL_THROW(
                    UnexpectedException()
                        << eh::errinfo_error_code( eh::errc::make_error_code( eh::errc::device_or_resource_busy ) ),
                    "the processing fails"
                    );
            },
            cpp::void_callback_t(),
            codeText( busy ),
            Logging::LL_DEBUG,
            cpp::void_callback_t()
        },
        {
            "no code",
            []() -> void
            {
                BL_THROW( UnexpectedException(), "the processing fails" );
            },
            cpp::void_callback_t(),
            codeText( BrokerErrorCodes::AuthorizationFailed ),
            Logging::LL_ERROR,
            cpp::void_callback_t()
        },
        {
            "no code, from the continuation",
            []() -> void {},
            []() -> void
            {
                BL_THROW( UnexpectedException(), "the processing fails" );
            },
            codeText( BrokerErrorCodes::AuthorizationFailed ),
            Logging::LL_ERROR,
            cpp::void_callback_t()
        },
        {
            "no code, where the task is made",
            []() -> void {},
            cpp::void_callback_t(),
            codeText( BrokerErrorCodes::AuthorizationFailed ),
            Logging::LL_ERROR,
            []() -> void
            {
                BL_THROW( UnexpectedException(), "the processing fails" );
            }
        },
        {
            "a code of the system's",
            []() -> void
            {
                BL_THROW_EC( eh::error_code( 104, eh::system_category() ), "the processing fails" );
            },
            cpp::void_callback_t(),
            codeText( BrokerErrorCodes::AuthorizationFailed ),
            Logging::LL_DEBUG,
            cpp::void_callback_t()
        },
        {
            "a cancel with nothing behind it",
            []() -> void
            {
                BL_THROW_EC( asio::error::make_error_code( asio::error::operation_aborted ), "the processing fails" );
            },
            cpp::void_callback_t(),
            codeText( BrokerErrorCodes::AuthorizationFailed ),
            Logging::LL_NONE,
            cpp::void_callback_t()
        },
        {
            "a ServerErrorException without a code",
            []() -> void
            {
                BL_THROW( ServerErrorException(), "the processing fails" );
            },
            cpp::void_callback_t(),
            codeText( BrokerErrorCodes::AuthorizationFailed ),
            Logging::LL_DEBUG,
            cpp::void_callback_t()
        },
    };

    const auto backend = om::lockDisposable( ScriptedBackendImpl::createInstance() );

    BrokerFacade::execute<
        BrokerDispatchingBackendProcessingImpl,
        AsyncMessageDispatcherWrapper,
        TcpBlockServerMessageDispatcher
        >(
        om::qi< BackendProcessing >( backend ),
        std::string()                                                           /* privateKeyPem */,
        std::string()                                                           /* certificatePem */,
        test::UtfArgsParser::port()                                             /* inboundPort */,
        test::UtfArgsParser::port() + 1                                         /* outboundPort */,
        test::UtfArgsParser::threadsCount(),
        0U                                                                      /* maxConcurrentTasks */,
        [ & ]() -> void
        {
            for( const auto& row : rows )
            {
                scheduleAndExecuteInParallel(
                    [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                    {
                        const auto transfer = connect( eq );

                        backend -> process(
                            cpp::copy( row.process ),
                            cpp::copy( row.continueWith ),
                            cpp::copy( row.makeTask )
                            );

                        std::string answer;
                        auto level = Logging::Level( Logging::LL_NONE );
                        bool isWhole = false;

                        {
                            const utest::LogCollector log;

                            answer = send( eq, transfer, uuids::create() );

                            level = log.levelOf( "the processing fails" );
                            isWhole = log.has( "Throw in function" );
                        }

                        UTF_CHECK_EQUAL(
                            std::string( row.name ) + ": " + answer,
                            std::string( row.name ) + ": " + row.expected
                            );

                        UTF_CHECK_EQUAL( level, row.level );
                        UTF_CHECK( isWhole || Logging::LL_NONE == row.level );

                        /*
                         * A messaging client goes on after one of the broker's own codes. Over anything else it ends
                         * its connection, with the messages of everybody which wait in it
                         */

                        const auto failure = om::qi< Task >( transfer ) -> exception();

                        UTF_CHECK_EQUAL(
                            failure && BrokerErrorCodes::isExpectedException( failure ),
                            row.expected != codeText( busy )
                            );

                        /*
                         * The connection goes on, and the next message gets an answer of its own
                         */

                        backend -> process(
                            [ = ]() -> void
                            {
                                BL_THROW( UnexpectedException() << eh::errinfo_errno( timedOut ), "the next fails" );
                            }
                            );

                        UTF_CHECK_EQUAL(
                            std::string( row.name ) + ", the next: " + send( eq, transfer, uuids::create() ),
                            std::string( row.name ) + ", the next: " + codeText( timedOut )
                            );

                        eq -> forceFlushNoThrow();
                    }
                    );
            }
        }
        );
}

UTF_AUTO_TEST_CASE( Messaging_AFailedCheckLetsNobodyInTests )
{
    using namespace utest::serverfailures;

    test::MachineGlobalTestLock lock;

    struct Row
    {
        const char*                                                             name;
        cpp::void_callback_t                                                    check;
        std::string                                                             expected;
    };

    const int denied = eh::errc::permission_denied;

    const Row rows[] =
    {
        {
            "nothing (a control)",
            []() -> void {},
            "success"
        },
        {
            "permission_denied (a control)",
            []() -> void
            {
                BL_THROW_EC( eh::errc::make_error_code( eh::errc::permission_denied ), "the check fails" );
            },
            codeText( denied )
        },
        {
            "an exception without a code (a control)",
            []() -> void
            {
                BL_THROW( SecurityException(), "the check fails" );
            },
            codeText( denied )
        },
        {
            "a ServerErrorException without a code",
            []() -> void
            {
                BL_THROW( ServerErrorException(), "the check fails" );
            },
            noCodeText()
        },
        {
            "a ServerErrorException with a code of the system's",
            []() -> void
            {
                BL_THROW(
                    ServerErrorException() << eh::errinfo_error_code( eh::error_code( 13, eh::system_category() ) ),
                    "the check fails"
                    );
            },
            noCodeText()
        },
    };

    for( const auto& row : rows )
    {
        const auto storage = om::lockDisposable( utest::BackendImplTestImpl::createInstance() );

        std::atomic< bool > isRefusedNow( false );

        const auto asyncStorage = om::lockDisposable(
            AsyncDataChunkStorage::createInstance(
                om::copy< data::DataChunkStorage >( storage )                   /* writeStorage */,
                om::copy< data::DataChunkStorage >( storage )                   /* readStorage */,
                test::UtfArgsParser::threadsCount(),
                nullptr                                                         /* controlToken */,
                0U                                                              /* maxConcurrentTasks */,
                nullptr                                                         /* dataBlocksPool */,
                [ &row, &isRefusedNow ]( SAA_in const om::ObjPtr< data::DataBlock >& data ) -> void
                {
                    BL_UNUSED( data );

                    if( isRefusedNow )
                    {
                        BL_THROW( SecurityException(), "the check fails" );
                    }

                    row.check();
                }
                )
            );

        /*
         * The server takes a chunk only from a client which has signed in
         */

        const auto acceptor = TcpBlockServerDataChunkStorage::createInstance<>(
            SimpleTaskControlTokenImpl::createInstance< TaskControlTokenRW >(),
            data::datablocks_pool_type::createInstance( "[server pool]" ),
            std::string( test::UtfArgsParser::host() ),
            test::UtfArgsParser::port(),
            str::empty()                                                        /* privateKeyPem */,
            str::empty()                                                        /* certificatePem */,
            asyncStorage,
            uuids::nil()                                                        /* peerId */,
            []( SAA_in const BlockTransferDefs::BlockType blockType, SAA_in const std::uint16_t cntrlCode ) -> bool
            {
                return
                    bl::tasks::detail::CommandBlock::CntrlCodePutDataBlock == cntrlCode &&
                    BlockTransferDefs::BlockType::Normal == blockType;
            }
            );

        utest::TestTaskUtils::startAcceptorAndExecuteCallback(
            [ & ]() -> void
            {
                scheduleAndExecuteInParallel(
                    [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                    {
                        const auto transfer = connect( eq );

                        transfer -> clientVersion(
                            bl::tasks::detail::CommandBlock::BLOB_TRANSFER_PROTOCOL_CLIENT_VERSION_V2
                            );

                        const auto signIn =
                            send( eq, transfer, uuids::nil(), BlockTransferDefs::BlockType::Authentication );

                        UTF_CHECK_EQUAL(
                            std::string( row.name ) + ": " + signIn,
                            std::string( row.name ) + ": " + row.expected
                            );

                        const bool isLetIn = row.expected == "success";

                        UTF_CHECK_EQUAL(
                            std::string( row.name ) + ", a chunk: " + send( eq, transfer, uuids::create() ),
                            std::string( row.name ) + ", a chunk: " + ( isLetIn ? row.expected : codeText( denied ) )
                            );

                        UTF_CHECK_EQUAL( isLetIn ? 1U : 0U, storage -> saveCalls() );

                        /*
                         * Who was let in and is refused the next time is out again. An earlier connection was refused
                         * already, and ends then
                         */

                        if( isLetIn )
                        {
                            isRefusedNow = true;

                            UTF_CHECK_EQUAL(
                                send( eq, transfer, uuids::nil(), BlockTransferDefs::BlockType::Authentication ),
                                codeText( denied )
                                );

                            UTF_CHECK_EQUAL( send( eq, transfer, uuids::create() ), codeText( denied ) );

                            UTF_CHECK_EQUAL( 1U, storage -> saveCalls() );
                        }

                        eq -> forceFlushNoThrow();
                    }
                    );
            },
            acceptor,
            std::string( test::UtfArgsParser::host() ),
            test::UtfArgsParser::port()
            );

        storage -> assertions().requireNone();
    }
}

#endif /* __UTEST_TESTBLOCKSERVERFAILURES_H_ */
