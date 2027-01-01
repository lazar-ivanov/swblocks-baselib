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

#ifndef __UTEST_TESTRESTSERVERFAILURES_H_
#define __UTEST_TESTRESTSERVERFAILURES_H_

#include <baselib/examples/echoserver/EchoServerProcessingContext.h>

#include <baselib/rest/BaseRestServerProcessingContext.h>
#include <baselib/rest/RestUtils.h>

#include <baselib/httpserver/Response.h>

#include <baselib/messaging/BackendProcessing.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>

#include <baselib/data/models/Http.h>
#include <baselib/data/models/JsonMessaging.h>
#include <baselib/data/DataBlock.h>
#include <baselib/data/DataModelObject.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/Logging.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/Uuid.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <exception>
#include <string>

#include <utests/baselib/LogCollector.h>
#include <utests/baselib/LoggerUtils.h>
#include <utests/baselib/RestBridgeTestUtils.h>
#include <utests/baselib/Utf.h>

#include "TestRestServerReplies.h"

/************************************************************************
 * WHAT A REST SERVER DOES WITH A FAILURE: what it logs, at which level, and whether a reply goes out - points 7, 16,
 * 17 and 37 of notes/plans/issues/http2-branch-review-2026-12-31-record.md, CS-47 of
 * notes/plans/http2-branch-review-implementation-plan.md
 */

namespace utest
{
    namespace restfailures
    {
        using namespace utest::restserver;

        using utest::restbridge::ScriptedMessagingBackendImpl;

        /**
         * @brief A REST server whose processor is a case's, and which sends its replies through a backend
         */

        template
        <
            typename E = void
        >
        class SendingServerT : public bl::rest::BaseRestServerProcessingContext< SendingServerT< E > >
        {
            BL_DECLARE_OBJECT_IMPL( SendingServerT )

        protected:

            typedef bl::rest::BaseRestServerProcessingContext< SendingServerT< E > >    base_type;

            const ServerProbe::processor_t                                      m_processor;

            SendingServerT(
                SAA_in          const ServerProbe::processor_t&                 processor,
                SAA_in          bl::om::ObjPtr< bl::om::Proxy >&&               backendReference
                )
                :
                base_type(
                    false                                                       /* isGraphQLServer */,
                    false                                                       /* isAuthnticationAlwaysRequired */,
                    std::string()                                               /* requiredContentType */,
                    bl::data::datablocks_pool_type::createInstance(),
                    BL_PARAM_FWD( backendReference ),
                    std::string()                                               /* tokenType */
                    ),
                m_processor( processor )
            {
            }

        public:

            auto processingSync(
                SAA_in          const bl::om::ObjPtr< BrokerProtocol >&         brokerProtocol,
                SAA_in          const block_t&                                  block
                )
                -> bl::om::ObjPtr< HttpResponseMetadata >
            {
                BL_UNUSED( brokerProtocol );

                return m_processor( block );
            }

            auto taskFor( SAA_in const block_t& message ) -> bl::om::ObjPtr< bl::tasks::Task >
            {
                return base_type::createProcessingAndResponseTask( message );
            }

            void incoming( SAA_in const block_t& message )
            {
                base_type::scheduleIncomingRequest( message );
            }

            /**
             * @brief A request which is cancelled between its message and its processing, as one which still waits
             * when the server stops
             */

            auto cancelledRequest( SAA_in const block_t& message ) -> bl::om::ObjPtr< bl::tasks::Task >
            {
                typedef typename base_type::RequestTask                         request_task_t;

                return request_task_t::template createInstance< bl::tasks::Task >(
                    bl::tasks::SimpleTaskWithContinuation::createInstance< bl::tasks::Task >(
                        [ this, message ]() -> bl::om::ObjPtr< bl::tasks::Task >
                        {
                            auto processing = taskFor( message );

                            processing -> requestCancel();

                            return processing;
                        }
                        )
                    );
            }
        };

        typedef bl::om::ObjectImpl< SendingServerT<> >                          SendingServer;

        /**
         * @brief Such a server with its backend
         */

        class RunningServer
        {
            BL_NO_COPY_OR_MOVE( RunningServer )

        public:

            explicit RunningServer( SAA_in const ServerProbe::processor_t& processor )
                :
                m_backend( ScriptedMessagingBackendImpl::createInstance() ),
                m_reference( bl::om::ProxyImpl::createInstance< bl::om::Proxy >( false /* strongRef */ ) )
            {
                m_reference -> connect( m_backend.get() );

                m_server = SendingServer::createInstance( processor, bl::om::copy( m_reference ) );
            }

            ~RunningServer() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                m_server -> dispose();

                m_reference -> disconnect();

                BL_NOEXCEPT_END()
            }

            ScriptedMessagingBackendImpl& backend() NOEXCEPT
            {
                return *m_backend;
            }

            SendingServer& server() NOEXCEPT
            {
                return *m_server;
            }

        private:

            const bl::om::ObjPtr< ScriptedMessagingBackendImpl >                m_backend;
            const bl::om::ObjPtr< bl::om::Proxy >                               m_reference;
            bl::om::ObjPtr< SendingServer >                                     m_server;
        };

        enum : std::size_t
        {
            PLENTY_OF_ROOM                      = 1024U * 1024U,
        };

        /**
         * @brief A request as the broker hands it on, in a block with this much room behind it
         */

        inline auto messageWithRoom( SAA_in const std::size_t room ) -> block_t
        {
            const auto protocol = requestWith( bl::http::HeadersMap() );

            protocol -> sourcePeerId( bl::uuids::uuid2string( bl::uuids::create() ) );

            const auto protocolText = bl::dm::DataModelUtils::getDocAsPackedJsonString( protocol );
            const std::string content( "what the client sent" );

            const auto block = bl::data::DataBlock::createInstance( content.size() + protocolText.size() + room );

            block -> reset();
            block -> write( content.data(), content.size() );
            block -> setOffset1( block -> size() );
            block -> write( protocolText.data(), protocolText.size() );

            return block_t( block );
        }

        inline auto processingFailure() -> std::string
        {
            return "The processor of the case has failed";
        }

        inline auto failing( SAA_in const std::exception_ptr& failure ) -> ServerProbe::processor_t
        {
            return [ failure ]( SAA_in const block_t& ) -> bl::om::ObjPtr< HttpResponseMetadata >
            {
                bl::cpp::safeRethrowException( failure );

                return nullptr;
            };
        }

        inline auto failing() -> ServerProbe::processor_t
        {
            return failing(
                BL_MAKE_EXCEPTION_PTR( bl::UnexpectedException(), BL_MSG() << processingFailure() )
                );
        }

        inline auto succeeding() -> ServerProbe::processor_t
        {
            return []( SAA_in const block_t& ) -> bl::om::ObjPtr< HttpResponseMetadata >
            {
                return okMetadata();
            };
        }

    } // restfailures

} // utest

/**
 * @brief Only a 500 is an error of the server's own
 */

UTF_AUTO_TEST_CASE( RestServer_TheLevelSaysWhoseFailureItIsTests )
{
    using namespace bl;
    using namespace utest::restfailures;

    struct Row
    {
        std::exception_ptr                                                      failure;
        int                                                                     status;
        Logging::Level                                                          level;
    };

    const Row rows[] =
    {
        {
            BL_MAKE_EXCEPTION_PTR( UnexpectedException(), BL_MSG() << processingFailure() ),
            500,
            Logging::LL_ERROR
        },
        {
            BL_MAKE_EXCEPTION_PTR( UserMessageException(), BL_MSG() << processingFailure() ),
            400,
            Logging::LL_DEBUG
        },
        {
            BL_MAKE_EXCEPTION_PTR(
                HttpServerException() << eh::errinfo_http_status_code( 503 ),
                BL_MSG()
                    << processingFailure()
                ),
            503,
            Logging::LL_DEBUG
        },
    };

    for( const auto& row : rows )
    {
        const utest::LogCollector log;

        const auto reply = replyOf( failing( row.failure ) );

        UTF_CHECK_EQUAL( reply.status, row.status );
        UTF_CHECK_EQUAL( log.levelOf( "Request failed with the following exception" ), row.level );
        UTF_CHECK_EQUAL( log.levelOf( processingFailure() ), row.level );
    }
}

/**
 * @brief Where not even the document of a failure can be made, or the request was cancelled before it was processed,
 * there is no reply in the block: what is there is the request, or nothing
 */

UTF_AUTO_TEST_CASE( RestServer_NoReplyIsSentWhereNoneCanBeMadeTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::restfailures;

    const auto sendsFor = []( SAA_in const std::size_t room, SAA_in const bool isCancelled ) -> std::size_t
    {
        const Logging::LineLoggerPusher pushLogger( &utest::errorToDebugLineLogger );

        RunningServer running( isCancelled ? succeeding() : failing() );

        const auto task = running.server().taskFor( messageWithRoom( room ) );

        if( isCancelled )
        {
            task -> requestCancel();
        }

        scheduleAndExecuteInParallel(
            [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
            {
                eq -> setOptions( ExecutionQueue::OptionKeepAll );

                eq -> push_back( task );
                eq -> wait( task );

                eq -> forceFlushNoThrow();
            }
            );

        return running.backend().sends();
    };

    UTF_CHECK_EQUAL( sendsFor( 0U /* room */, false /* isCancelled */ ), 0U );
    UTF_CHECK_EQUAL( sendsFor( PLENTY_OF_ROOM, false /* isCancelled */ ), 1U );
    UTF_CHECK_EQUAL( sendsFor( PLENTY_OF_ROOM, true /* isCancelled */ ), 0U );
}

/**
 * @brief Nobody asks for what becomes of a request, so the log has to say it
 */

UTF_AUTO_TEST_CASE( RestServer_EachFailureOfARequestIsLoggedTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::restfailures;

    const std::string noRead( "A request cannot be read" );
    const std::string noAnswer( "A request gets no reply, since its processing has failed" );
    const std::string noSend( "The reply to a request cannot be sent" );

    const auto chk = [ & ](
        SAA_in          const utest::LogCollector&                              log,
        SAA_in          const std::string&                                      what,
        SAA_in          const std::string&                                      reason,
        SAA_in          const Logging::Level                                    level
        )
        -> void
    {
        UTF_CHECK( log.waitFor( reason ) );

        for( const auto& line : { noRead, noAnswer, noSend } )
        {
            UTF_CHECK_EQUAL( log.count( line ), line == what ? 1U : 0U );
        }

        UTF_CHECK_EQUAL( log.levelOf( what ), level );
    };

    {
        const utest::LogCollector log;

        {
            RunningServer running( succeeding() );

            const auto message = messageWithRoom( PLENTY_OF_ROOM );

            message -> setSize( message -> offset1() );
            message -> write( "no protocol", 11U );

            running.server().incoming( message );

            UTF_CHECK( log.waitFor( noRead ) );
        }

        chk( log, noRead, "JSON", Logging::LL_DEBUG );
    }

    {
        const utest::LogCollector log;

        {
            RunningServer running( failing() );

            running.server().incoming( messageWithRoom( 0U ) );

            UTF_CHECK( log.waitFor( noAnswer ) );
        }

        chk( log, noAnswer, processingFailure(), Logging::LL_ERROR );
    }

    {
        const utest::LogCollector log;

        {
            RunningServer running( succeeding() );

            running.backend().onSend(
                []( SAA_in const block_t& ) -> void
                {
                    BL_THROW( UnexpectedException(), BL_MSG() << "The backend of the case does not send" );
                }
                );

            running.server().incoming( messageWithRoom( PLENTY_OF_ROOM ) );

            UTF_CHECK( log.waitFor( noSend ) );
        }

        chk( log, noSend, "The backend of the case does not send", Logging::LL_DEBUG );
    }

    {
        /*
         * A server which stops has not failed, whatever still waits in it
         */

        const utest::LogCollector log;

        {
            RunningServer running( succeeding() );

            scheduleAndExecuteInParallel(
                [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepNone );

                    eq -> push_back( running.server().cancelledRequest( messageWithRoom( PLENTY_OF_ROOM ) ) );
                }
                );

            UTF_CHECK_EQUAL( running.backend().sends(), 0U );
        }

        const auto cancelled = asio::error::make_error_code( asio::error::operation_aborted );

        chk( log, noAnswer, cancelled.message(), Logging::LL_DEBUG );
    }

    {
        /*
         * A control: a good request is answered, and the log has nothing of this kind
         */

        const utest::LogCollector log;

        {
            RunningServer running( succeeding() );

            running.backend().onSend(
                []( SAA_in const block_t& ) -> void
                {
                    BL_LOG( Logging::debug(), BL_MSG() << "The backend of the case sends" );
                }
                );

            running.server().incoming( messageWithRoom( PLENTY_OF_ROOM ) );

            UTF_CHECK( log.waitFor( "The backend of the case sends" ) );
        }

        UTF_CHECK( ! log.has( noRead ) );
        UTF_CHECK( ! log.has( noAnswer ) );
        UTF_CHECK( ! log.has( noSend ) );
    }
}

/**
 * @brief The status which an exception names goes out, whatever error code it has as well
 */

UTF_AUTO_TEST_CASE( RestUtils_ANamedStatusStaysTests )
{
    using namespace bl;
    using namespace bl::rest;

    const auto notFound = eh::errc::make_error_code( eh::errc::no_such_file_or_directory );

    struct Row
    {
        std::exception_ptr                                                      failure;
        int                                                                     assumed;
        int                                                                     status;
    };

    const Row rows[] =
    {
        /*
         * As the HTTP server asks, which has read the status out of the exception itself
         */

        {
            std::make_exception_ptr(
                HttpServerException() << eh::errinfo_http_status_code( 429 ) << eh::errinfo_error_code( notFound )
                ),
            429,
            429
        },
        { std::make_exception_ptr( HttpServerException() << eh::errinfo_http_status_code( 429 ) ), 429, 429 },

        /*
         * As somebody asks who has assumed another one
         */

        {
            std::make_exception_ptr(
                HttpServerException() << eh::errinfo_http_status_code( 429 ) << eh::errinfo_error_code( notFound )
                ),
            400,
            429
        },

        /*
         * The controls: a status which is none of a failure, and one which another server gave
         */

        {
            std::make_exception_ptr(
                HttpServerException() << eh::errinfo_http_status_code( 200 ) << eh::errinfo_error_code( notFound )
                ),
            400,
            404
        },
        {
            std::make_exception_ptr(
                HttpException() << eh::errinfo_http_status_code( 429 ) << eh::errinfo_error_code( notFound )
                ),
            400,
            404
        },
    };

    for( const auto& row : rows )
    {
        const auto assumed = static_cast< http::Parameters::HttpStatusCode >( row.assumed );

        UTF_CHECK_EQUAL(
            static_cast< int >( RestUtils::formatEhResponseSimpleJson( assumed, row.failure ) -> status() ),
            row.status
            );

        UTF_CHECK_EQUAL(
            static_cast< int >( RestUtils::formatEhResponseGraphQL( assumed, row.failure ) -> status() ),
            row.status
            );
    }
}

/**
 * @brief The echo example shows what it answers with, but not the credential which it has itself
 */

UTF_AUTO_TEST_CASE( EchoServer_ShowsNoCredentialOfItsOwnTests )
{
    using namespace bl;
    using namespace utest::restfailures;

    const auto server = om::lockDisposable(
        echo::EchoServerProcessingContext::createInstance(
            true                                                                /* isQuietMode */,
            0UL                                                                 /* maxProcessingDelayInMicroseconds */,
            false                                                               /* isGraphQLServer */,
            false                                                               /* isAuthnticationAlwaysRequired */,
            std::string()                                                       /* requiredContentType */,
            data::datablocks_pool_type::createInstance(),
            om::ProxyImpl::createInstance< om::Proxy >( false /* strongRef */ ),
            std::string( "OF-THE-SERVER-TYPE" ),
            std::string( "OF-THE-SERVER-DATA" )
            )
        );

    for( const std::string path : { "/responseMetadata", "/cookie/a=b", "/requestMetadata", "/other" } )
    {
        const auto block = blockOf( "the body" );

        ( void ) server -> processingSync( requestWith( http::HeadersMap(), path, "GET" ), block );

        const std::string content( block -> begin(), block -> end() );

        UTF_CHECK( ! has( content, "OF-THE-SERVER" ) );

        /*
         * What was asked for is there
         */

        UTF_CHECK_EQUAL( has( content, "httpResponseMetadata" ), "/responseMetadata" == path || "/cookie/a=b" == path );
        UTF_CHECK_EQUAL( has( content, "httpRequestMetadata" ), "/requestMetadata" == path );
        UTF_CHECK_EQUAL( content == "the body", "/other" == path );
    }
}

#endif /* __UTEST_TESTRESTSERVERFAILURES_H_ */
