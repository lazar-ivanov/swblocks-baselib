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

#ifndef __UTEST_TESTBROKEROWNFAILURES_H_
#define __UTEST_TESTBROKEROWNFAILURES_H_

#include <baselib/messaging/AcceptorNotify.h>
#include <baselib/messaging/BrokerBackendProcessing.h>
#include <baselib/messaging/MessagingUtils.h>

#include <baselib/security/SecurityInterfaces.h>

#include <baselib/tasks/Algorithms.h>

#include <baselib/core/BaseIncludes.h>

#include <functional>
#include <string>
#include <unordered_set>
#include <vector>

#include <utests/baselib/LogCollector.h>
#include <utests/baselib/Utf.h>
#include <utests/baselib/UtfConcurrent.h>

/************************************************************************
 * What the broker's own task makes of a failure: the sender is refused, or the broker itself has failed - CS-54a of
 * notes/plans/http2-branch-review-implementation-plan.md, with the decisions D8 and D10 there
 */

namespace utest
{
    namespace brokerfailures
    {
        typedef bl::om::ObjPtr< bl::data::DataBlock >                           token_t;
        typedef bl::om::ObjPtr< bl::security::SecurityPrincipal >               principal_t;
        typedef bl::om::ObjPtr< bl::tasks::Task >                               task_t;

        /**
         * @brief A cache which does what the case says
         */

        template
        <
            typename E = void
        >
        class ScriptedCacheT : public bl::security::AuthorizationCache
        {
            BL_CTR_DEFAULT( ScriptedCacheT, protected )
            BL_DECLARE_OBJECT_IMPL_ONEIFACE( ScriptedCacheT, AuthorizationCache )

        public:

            std::function< void () >                                            onAsked;
            std::function< task_t () >                                          onCreateTask;
            std::function< void () >                                            onUpdate;

            virtual auto tokenType() const NOEXCEPT -> const std::string& OVERRIDE
            {
                static const std::string type( "cookies" );

                return type;
            }

            virtual void configureFreshnessInterval( SAA_in_opt const bl::time::time_duration& ) OVERRIDE
            {
            }

            virtual auto tryGetAuthorizedPrinciplal( SAA_in const token_t& ) -> principal_t OVERRIDE
            {
                if( onAsked )
                {
                    onAsked();
                }

                return nullptr;
            }

            virtual auto createAuthorizationTask( SAA_in const token_t& ) -> task_t OVERRIDE
            {
                return onCreateTask ?
                    onCreateTask() :
                    bl::tasks::SimpleTaskImpl::createInstance< bl::tasks::Task >( []() -> void {} );
            }

            virtual auto tryUpdate( SAA_in const token_t& token, SAA_in_opt const task_t& task ) -> principal_t OVERRIDE
            {
                return update( token, task );
            }

            virtual auto update( SAA_in const token_t&, SAA_in_opt const task_t& ) -> principal_t OVERRIDE
            {
                if( onUpdate )
                {
                    onUpdate();
                }

                return bl::security::SecurityPrincipal::createInstance(
                    std::string( "sid" ),
                    std::string( "given" ),
                    std::string( "family" ),
                    std::string( "email" ),
                    std::string( "0" ),
                    bl::om::ObjPtr< bl::data::DataBlock >()
                    );
            }

            virtual void evict( SAA_in const token_t& ) OVERRIDE
            {
            }
        };

        typedef bl::om::ObjectImpl< ScriptedCacheT<> >                          ScriptedCache;

        /**
         * @brief A dispatcher which does what the case says
         */

        template
        <
            typename E = void
        >
        class ScriptedDispatcherT : public bl::messaging::AsyncBlockDispatcher
        {
            BL_CTR_DEFAULT( ScriptedDispatcherT, protected )
            BL_DECLARE_OBJECT_IMPL_ONEIFACE( ScriptedDispatcherT, AsyncBlockDispatcher )

        public:

            std::function< task_t () >                                          onCreateTask;

            virtual auto getAllActiveQueuesIds() -> std::unordered_set< bl::uuid_t > OVERRIDE
            {
                return std::unordered_set< bl::uuid_t >();
            }

            virtual auto tryGetMessageBlockCompletionQueue( SAA_in const bl::uuid_t& )
                -> bl::om::ObjPtr< bl::messaging::MessageBlockCompletionQueue > OVERRIDE
            {
                return nullptr;
            }

            virtual auto createDispatchTask(
                SAA_in      const bl::uuid_t&                                   /* targetPeerId */,
                SAA_in      const bl::om::ObjPtr< bl::data::DataBlock >&        /* data */
                )
                -> task_t OVERRIDE
            {
                return onCreateTask();
            }
        };

        typedef bl::om::ObjectImpl< ScriptedDispatcherT<> >                     ScriptedDispatcher;

        /**
         * @brief The processing of a broker, without a server around it
         */

        class Broker FINAL
        {
            BL_NO_COPY_OR_MOVE( Broker )

        private:

            typedef bl::om::ObjectImpl< bl::messaging::BrokerBackendProcessingT<> > processing_t;

            const bl::om::ObjPtr< bl::data::datablocks_pool_type >              m_pool;
            const bl::om::ObjPtr< bl::om::Proxy >                               m_hostServices;
            bl::om::ObjPtrDisposable< bl::messaging::BackendProcessing >        m_processing;
            const bl::om::ObjPtrDisposable< bl::tasks::ExecutionQueue >         m_eq;

        public:

            const bl::om::ObjPtr< ScriptedCache >                               cache;
            const bl::om::ObjPtr< ScriptedDispatcher >                          dispatcher;

            explicit Broker( SAA_in_opt const bool hasDispatcher = true )
                :
                m_pool( bl::data::datablocks_pool_type::createInstance() ),
                m_hostServices( bl::om::ProxyImpl::createInstance< bl::om::Proxy >( true /* strongRef */ ) ),
                m_eq(
                    bl::om::lockDisposable(
                        bl::tasks::ExecutionQueueImpl::createInstance< bl::tasks::ExecutionQueue >(
                            bl::tasks::ExecutionQueue::OptionKeepAll
                            )
                        )
                    ),
                cache( ScriptedCache::createInstance() ),
                dispatcher( ScriptedDispatcher::createInstance() )
            {
                dispatcher -> onCreateTask = []() -> task_t
                {
                    return bl::tasks::SimpleTaskImpl::createInstance< bl::tasks::Task >( []() -> void {} );
                };

                if( hasDispatcher )
                {
                    m_hostServices -> connect( dispatcher.get() );
                }

                m_processing = bl::om::lockDisposable(
                    processing_t::createInstance< bl::messaging::BackendProcessing >(
                        bl::om::copyAs< bl::security::AuthorizationCache >( cache.get() )
                        )
                    );

                m_processing -> setHostServices( bl::om::copy( m_hostServices ) );
            }

            ~Broker() NOEXCEPT
            {
                m_hostServices -> disconnect();
            }

            auto start() -> task_t
            {
                using namespace bl::messaging;

                auto message = m_processing -> createBackendProcessingTask(
                    BackendProcessing::OperationId::Put,
                    BackendProcessing::CommandId::None,
                    bl::uuids::create()                                         /* sessionId */,
                    bl::tasks::BlockTransferDefs::chunkIdDefault()              /* chunkId */,
                    bl::uuids::create()                                         /* sourcePeerId */,
                    bl::uuids::create()                                         /* targetPeerId */,
                    MessagingUtils::serializeObjectsToBlock(
                        MessagingUtils::createBrokerProtocolMessage(
                            MessageType::AsyncRpcDispatch,
                            bl::uuids::create()                                 /* conversationId */,
                            "cookies"                                           /* tokenType */,
                            "the token"                                         /* tokenData */,
                            bl::uuids::create()                                 /* messageId */
                            ),
                        bl::om::ObjPtr< Payload >(),
                        m_pool
                        )
                    );

                m_eq -> push_back( message );

                return message;
            }

            void waitFor( SAA_in const task_t& message )
            {
                m_eq -> wait( message );
            }

            /**
             * @brief Lets the broker process a message. Returns how that has failed, or null
             */

            auto process() -> std::exception_ptr
            {
                const auto message = start();

                waitFor( message );

                return message -> exception();
            }
        };

        /**
         * @brief What the client would be told of this failure, and the code which says what kind of failure it is
         */

        struct Told
        {
            bool                                                                isServerError;
            int                                                                 errorNo;
            bl::eh::error_code                                                  code;
        };

        inline auto toldOf( SAA_in const std::exception_ptr& failure ) -> Told
        {
            Told result = { false, 0, bl::eh::error_code() };

            try
            {
                bl::cpp::safeRethrowException( failure );
            }
            catch( std::exception& e )
            {
                result.isServerError = nullptr != dynamic_cast< const bl::ServerErrorException* >( &e );

                if( const auto* const number = bl::eh::get_error_info< bl::eh::errinfo_errno >( e ) )
                {
                    result.errorNo = *number;
                }

                if( const auto* const code = bl::eh::get_error_info< bl::eh::errinfo_error_code >( e ) )
                {
                    result.code = *code;
                }
            }

            return result;
        }

        inline auto failingTask( SAA_in const std::exception_ptr& failure ) -> task_t
        {
            return bl::tasks::SimpleTaskImpl::createInstance< bl::tasks::Task >(
                [ failure ]() -> void
                {
                    std::rethrow_exception( failure );
                }
                );
        }

        /**
         * @brief Such a task runs well, and its continuation throws, as that of a request of a program's own client may
         */

        inline auto taskWithAFailingContinuation( SAA_in const std::exception_ptr& failure ) -> task_t
        {
            const auto task = bl::tasks::SimpleTaskImpl::createInstance( []() -> void {} );

            task -> setContinuationCallback(
                [ failure ]( SAA_inout bl::tasks::Task* ) -> task_t
                {
                    std::rethrow_exception( failure );
                }
                );

            return bl::om::qi< bl::tasks::Task >( task );
        }

        inline auto cancelWith( SAA_in_opt const std::exception_ptr& cause ) -> std::exception_ptr
        {
            auto exception = bl::SystemException::create(
                bl::asio::error::operation_aborted,
                BL_SYSTEM_ERROR_DEFAULT_MSG
                );

            if( cause )
            {
                exception << bl::eh::errinfo_nested_exception_ptr( cause );
            }

            return std::make_exception_ptr( exception );
        }

        inline auto refusal() -> std::exception_ptr
        {
            return std::make_exception_ptr(
                BL_EXCEPTION( bl::SecurityException() << bl::eh::errinfo_service_status( 7 ), "the service says no" )
                );
        }

        inline auto httpFailure( SAA_in const int status ) -> std::exception_ptr
        {
            return std::make_exception_ptr(
                BL_EXCEPTION(
                    bl::HttpException() << bl::eh::errinfo_http_status_code( status ),
                    "the HTTP status says no"
                    )
                );
        }

        /**
         * @brief How many failures the log has at level error. Each has the function which has thrown in a line of its
         * own
         */

        inline auto countOfErrors( SAA_in const utest::LogCollector& log ) -> std::size_t
        {
            return
                log.count( "The authorization service cannot be asked" ) +
                log.count( "The authorization cache has failed" ) +
                log.count( "has failed on the server's side" );
        }

    } // brokerfailures

} // utest

/**
 * @brief A sender is refused with the same code whatever has failed. The log tells a failure of the broker's own from a
 * refusal
 */

UTF_AUTO_TEST_CASE( Tasks_TheBrokerTellsItsFailureFromARefusalTests )
{
    using namespace bl;
    using namespace utest::brokerfailures;

    struct Row
    {
        std::string                                                             description;
        std::function< void ( SAA_inout Broker& ) >                             prepare;
        bool                                                                    hasDispatcher;
        bool                                                                    isCancel;
        std::string                                                             ownFailure;
    };

    std::vector< Row > rows;

    const auto add = [ &rows ](
        SAA_in          const std::string&                                      description,
        SAA_in          const std::function< void ( SAA_inout Broker& ) >&      prepare,
        SAA_in          const bool                                              isCancel,
        SAA_in          const std::string&                                      ownFailure
        )
        -> void
    {
        const Row row = { description, prepare, true /* hasDispatcher */, isCancel, ownFailure };

        rows.push_back( row );
    };

    add(
        "refused in the cache",
        []( SAA_inout Broker& broker ) -> void
        {
            broker.cache -> onAsked = []() -> void { std::rethrow_exception( refusal() ); };
        },
        false,
        std::string()
        );

    add(
        "refused in the cache, with a code",
        []( SAA_inout Broker& broker ) -> void
        {
            broker.cache -> onAsked = []() -> void
            {
                BL_THROW_EC( eh::errc::make_error_code( eh::errc::permission_denied ), "the token is known as bad" );
            };
        },
        false,
        std::string()
        );

    add(
        "refused where the authorization task is made",
        []( SAA_inout Broker& broker ) -> void
        {
            broker.cache -> onCreateTask = []() -> task_t { BL_THROW( ArgumentException(), "no Base64" ); };
        },
        false,
        std::string()
        );

    add(
        "refused by the authorization task, with a SecurityException",
        []( SAA_inout Broker& broker ) -> void
        {
            broker.cache -> onCreateTask = []() -> task_t { return failingTask( refusal() ); };
        },
        false,
        std::string()
        );

    add(
        "refused by the authorization task, with a 401",
        []( SAA_inout Broker& broker ) -> void
        {
            broker.cache -> onCreateTask = []() -> task_t { return failingTask( httpFailure( 401 ) ); };
        },
        false,
        std::string()
        );

    add(
        "refused by the continuation of the authorization task, with a 403",
        []( SAA_inout Broker& broker ) -> void
        {
            broker.cache -> onCreateTask = []() -> task_t
            {
                return taskWithAFailingContinuation( httpFailure( 403 ) );
            };
        },
        false,
        std::string()
        );

    add(
        "refused in the answer",
        []( SAA_inout Broker& broker ) -> void
        {
            broker.cache -> onUpdate = []() -> void { std::rethrow_exception( refusal() ); };
        },
        false,
        std::string()
        );

    add(
        "the authorization task is cancelled",
        []( SAA_inout Broker& broker ) -> void
        {
            broker.cache -> onCreateTask = []() -> task_t { return failingTask( cancelWith( nullptr ) ); };
        },
        true,
        std::string()
        );

    add(
        "the authorization task is cancelled in its TLS handshake",
        []( SAA_inout Broker& broker ) -> void
        {
            broker.cache -> onCreateTask = []() -> task_t
            {
                return failingTask(
                    cancelWith(
                        std::make_exception_ptr(
                            SystemException::create( asio::ssl::error::stream_truncated, BL_SYSTEM_ERROR_DEFAULT_MSG )
                            )
                        )
                    );
            };
        },
        true,
        std::string()
        );

    add(
        "the connection of the authorization task is cancelled",
        []( SAA_inout Broker& broker ) -> void
        {
            broker.cache -> onCreateTask = []() -> task_t
            {
                return failingTask(
                    std::make_exception_ptr(
                        BL_EXCEPTION(
                            HttpException()
                                << eh::errinfo_error_code(
                                    asio::error::make_error_code( asio::error::operation_aborted )
                                    ),
                            "The HTTP request failed"
                            )
                        )
                    );
            };
        },
        true,
        std::string()
        );

    add(
        "there is no dispatcher",
        []( SAA_inout Broker& ) -> void {},
        false,
        "Host services do not provide block dispatching service"
        );

    rows.back().hasDispatcher = false;

    add(
        "the dispatcher throws",
        []( SAA_inout Broker& broker ) -> void
        {
            broker.dispatcher -> onCreateTask = []() -> task_t
            {
                BL_THROW( UnexpectedException(), "the dispatcher has failed" );
            };
        },
        false,
        "the dispatcher has failed"
        );

    add(
        "the dispatcher returns no task",
        []( SAA_inout Broker& broker ) -> void
        {
            broker.dispatcher -> onCreateTask = []() -> task_t { return nullptr; };
        },
        false,
        "The block dispatching service did not create a dispatching task"
        );

    for( const auto& row : rows )
    {
        UTF_MESSAGE( row.description );

        std::exception_ptr failure;
        std::size_t errors = 0U;
        auto levelOfOwnFailure = Logging::Level( Logging::LL_NONE );
        auto levelOfItsDetails = Logging::Level( Logging::LL_NONE );
        std::string text;

        {
            Broker broker( row.hasDispatcher );

            row.prepare( broker );

            const utest::LogCollector log;

            failure = broker.process();

            errors = countOfErrors( log );
            levelOfOwnFailure = log.levelOf( row.ownFailure );
            levelOfItsDetails = log.levelOf( "Dynamic exception type" );
            text = log.text();
        }

        UTF_REQUIRE( failure );

        const auto told = toldOf( failure );

        UTF_CHECK( told.isServerError );
        UTF_CHECK_EQUAL( told.errorNo, static_cast< int >( messaging::BrokerErrorCodes::AuthorizationFailed ) );
        UTF_CHECK_EQUAL( row.isCancel, asio::error::operation_aborted == told.code );

        const std::size_t expected = row.ownFailure.empty() ? 0U : 1U;

        if( expected != errors )
        {
            UTF_ERROR_MESSAGE( "The log has " + std::to_string( errors ) + " failures at level error:\n" + text );
        }

        if( expected )
        {
            UTF_CHECK_EQUAL( levelOfOwnFailure, Logging::Level( Logging::LL_ERROR ) );
            UTF_CHECK_EQUAL( levelOfItsDetails, Logging::Level( Logging::LL_ERROR ) );
        }
    }

    /*
     * An authorization task which fails, and whose continuation throws another failure. That one counts, and the first
     * one is in the log. Where the continuation throws the same again there is one failure. On Windows each rethrow
     * makes an exception of its own, so there the log has it as a lost one ahead of the error
     */

    for( const bool isSame : { false, true } )
    {
        Broker broker( true /* hasDispatcher */ );

        broker.cache -> onCreateTask = [ isSame ]() -> task_t
        {
            const auto task = tasks::SimpleTaskImpl::createInstance(
                []() -> void
                {
                    BL_THROW( UnexpectedException(), "the first failure of the check" );
                }
                );

            task -> setContinuationCallback(
                [ isSame ]( SAA_inout tasks::Task* finished ) -> task_t
                {
                    std::rethrow_exception( isSame ? finished -> exception() : refusal() );
                }
                );

            return om::qi< tasks::Task >( task );
        };

        const utest::LogCollector log;

        UTF_CHECK( broker.process() );
        UTF_CHECK_EQUAL( countOfErrors( log ), isSame ? 1U : 0U );

        if( ! isSame || ! os::onWindows() )
        {
            UTF_CHECK_EQUAL(
                log.levelOf( "the first failure of the check" ),
                Logging::Level( isSame ? Logging::LL_ERROR : Logging::LL_DEBUG )
                );

            UTF_CHECK_EQUAL( log.has( "has failed, and then its continuation" ), ! isSame );
        }
    }
}

/**
 * @brief Where the service cannot be asked, or the cache itself fails, every sender is refused. The log says so once
 * for each outage, which ends when a sender is let in and not with a refusal (D8)
 */

UTF_AUTO_TEST_CASE( Tasks_AnOutageOfTheAuthorizationIsLoggedOnceTests )
{
    using namespace bl;
    using namespace utest::brokerfailures;

    const auto refused = []() -> std::exception_ptr
    {
        auto exception = SystemException::create( asio::error::connection_refused, BL_SYSTEM_ERROR_DEFAULT_MSG );

        exception << eh::errinfo_is_expected( true );

        return std::make_exception_ptr( exception );
    };

    const auto timeout = std::make_exception_ptr( BL_EXCEPTION( TimeoutException(), "no answer in time" ) );
    const auto broken = std::make_exception_ptr( BL_EXCEPTION( UnexpectedException(), "the cache is broken" ) );

    struct Row
    {
        std::string                                                             description;
        std::exception_ptr                                                      failure;

        /*
         * Without one the cache itself fails
         */

        std::function< task_t ( SAA_in const std::exception_ptr& ) >            makeTask;
    };

    const std::vector< Row > rows =
    {
        { "a refused connection, which is marked as expected", refused(), &failingTask },
        { "the same, out of the continuation of the task", refused(), &taskWithAFailingContinuation },
        { "a timeout", timeout, &failingTask },
        { "a deadline which has cancelled the task", cancelWith( timeout ), &failingTask },
        { "an HTTP status 503", httpFailure( 503 ), &failingTask },
        { "the same, out of the continuation of the task", httpFailure( 503 ), &taskWithAFailingContinuation },
        { "a proxy asks who the broker is", httpFailure( 407 ), &failingTask },
        { "the service has not got the request in time", httpFailure( 408 ), &failingTask },
        { "the service gets too many requests", httpFailure( 429 ), &failingTask },
        { "the cache fails where it is updated", broken, nullptr },
    };

    for( const auto& row : rows )
    {
        UTF_MESSAGE( row.description );

        std::size_t errorsInTheOutage = 0U;
        std::size_t errorsInAll = 0U;
        bool wasLetIn = false;
        bool isWhole = false;
        std::string text;

        {
            Broker broker;

            const auto fail = [ & ]() -> void
            {
                broker.cache -> onCreateTask = nullptr;
                broker.cache -> onUpdate = nullptr;

                if( row.makeTask )
                {
                    broker.cache -> onCreateTask = [ &row ]() -> task_t { return row.makeTask( row.failure ); };
                }
                else
                {
                    broker.cache -> onUpdate = [ &row ]() -> void { std::rethrow_exception( row.failure ); };
                }

                ( void ) broker.process();
            };

            const utest::LogCollector log( Logging::LL_ERROR );

            fail();

            broker.cache -> onCreateTask = nullptr;
            broker.cache -> onUpdate = []() -> void { std::rethrow_exception( refusal() ); };

            ( void ) broker.process();

            fail();

            broker.cache -> onUpdate = nullptr;
            broker.cache -> onCreateTask = []() -> task_t
            {
                BL_THROW( InvalidDataFormatException(), "the token cannot be read" );
            };

            ( void ) broker.process();

            fail();

            errorsInTheOutage = countOfErrors( log );

            broker.cache -> onCreateTask = nullptr;
            broker.cache -> onUpdate = nullptr;

            wasLetIn = ! broker.process();

            fail();

            errorsInAll = countOfErrors( log );
            isWhole = log.has( "Dynamic exception type" );
            text = log.text();
        }

        UTF_CHECK( wasLetIn );
        UTF_CHECK( isWhole );

        if( 1U != errorsInTheOutage || 2U != errorsInAll )
        {
            UTF_ERROR_MESSAGE(
                "The log has " + std::to_string( errorsInTheOutage ) +
                " failures at level error of the first outage, and " + std::to_string( errorsInAll ) +
                " in all:\n" + text
                );
        }
    }
}

/**
 * @brief A cancel which comes while the broker reads the message reaches the check of its sender. Without that a broker
 * which stops waits for the check, as long as the authorization service takes
 */

UTF_AUTO_TEST_CASE( Tasks_ACancelledMessageWaitsForNoCheckTests )
{
    using namespace bl;
    using namespace utest::brokerfailures;

    utest::TestSignal isAsked;
    utest::TestSignal isCancelled;
    utest::TestSignal hasEnded;

    tasks::CompletionCallback endCheck;

    Broker broker;

    broker.cache -> onAsked = [ & ]() -> void
    {
        isAsked.signal();

        ( void ) isCancelled.wait();
    };

    broker.cache -> onCreateTask = [ & ]() -> task_t
    {
        /*
         * A check which nobody answers. It ends by a cancel only
         */

        return tasks::ExternalCompletionTaskImpl::createInstance< tasks::Task >(
            [ & ]( SAA_in const tasks::CompletionCallback& onReady ) -> void
            {
                endCheck = onReady;
            },
            [ & ]() NOEXCEPT -> void
            {
                /*
                 * Not from here, since the lock of the task is held
                 */

                ThreadPoolDefault::getDefault() -> aioService().post(
                    [ & ]() -> void
                    {
                        endCheck( cancelWith( nullptr ) );
                    }
                    );
            }
            );
    };

    const auto message = broker.start();

    UTF_REQUIRE( isAsked.wait() );

    message -> requestCancel();

    isCancelled.signal();

    os::thread waiter(
        [ & ]() -> void
        {
            broker.waitFor( message );

            hasEnded.signal();
        }
        );

    const bool hasEndedByItself = hasEnded.wait( 5000U /* timeoutInMilliseconds */ );

    if( ! hasEndedByItself )
    {
        /*
         * A second cancel finds the check, and ends the red run
         */

        message -> requestCancel();
    }

    waiter.join();

    UTF_CHECK( hasEndedByItself );
    UTF_REQUIRE( message -> exception() );
    UTF_CHECK( asio::error::operation_aborted == toldOf( message -> exception() ).code );
}

#endif /* __UTEST_TESTBROKEROWNFAILURES_H_ */
