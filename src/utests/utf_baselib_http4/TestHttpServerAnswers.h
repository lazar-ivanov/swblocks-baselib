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

#ifndef __UTEST_TESTHTTPSERVERANSWERS_H_
#define __UTEST_TESTHTTPSERVERANSWERS_H_

#include <baselib/httpserver/HttpServer.h>
#include <baselib/httpserver/Request.h>
#include <baselib/httpserver/Response.h>
#include <baselib/httpserver/ServerBackendProcessing.h>

#include <baselib/http/Globals.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TaskBase.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/Logging.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <exception>
#include <functional>
#include <locale>
#include <memory>
#include <string>
#include <vector>

#include <utests/baselib/LocaleTestUtils.h>
#include <utests/baselib/LogCollector.h>
#include <utests/baselib/LoggerUtils.h>
#include <utests/baselib/Utf.h>

#include "TestHttpServerReceiveTimer.h"
#include "TestHttpServerSendTimer.h"

/************************************************************************
 * WHAT THE SERVER ANSWERS - findings 7, 23, 35 and 36 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-39 of
 * notes/plans/http2-full-review-implementation-plan.md
 */

namespace utest
{
    namespace httpserveranswers
    {
        using bl::http::HttpHeader;
        using bl::httpserver::Request;
        using bl::httpserver::Response;

        typedef bl::http::Parameters                                            Parameters;

        /**
         * @brief A backend which throws where a case says so, and otherwise answers with a status and a content
         */

        template
        <
            typename E = void
        >
        class ScriptedBackendT : public bl::httpserver::ServerBackendProcessing
        {
            BL_DECLARE_OBJECT_IMPL_ONEIFACE( ScriptedBackendT, bl::httpserver::ServerBackendProcessing )

        public:

            struct Script
            {
                /**
                 * @brief What the backend throws, and where. A place without one goes on
                 */

                std::function< void () >                                        inGetProcessingTask;
                std::function< void () >                                        inTheTask;
                std::function< void () >                                        behindTheTask;
                std::function< void () >                                        inGetResponse;
                std::function< void () >                                        inGetStdErrorResponse;

                /**
                 * @brief Whether the backend returns nothing where a task or a response is asked for
                 */

                bool                                                            isWithoutTask;
                bool                                                            isWithoutResponse;
                bool                                                            isWithoutStdErrorResponse;

                Parameters::HttpStatusCode                                      status;
                std::string                                                     content;

                /**
                 * @brief The status of the answer to a failure, or zero for the one which the server has worked out
                 */

                int                                                             stdErrorStatus;

                Script()
                    :
                    isWithoutTask( false ),
                    isWithoutResponse( false ),
                    isWithoutStdErrorResponse( false ),
                    status( Parameters::HTTP_SUCCESS_OK ),
                    content( "the content" ),
                    stdErrorStatus( 0 )
                {
                }
            };

            typedef std::function< void () > Script::*                          place_t;

            /**
             * @brief Where a failure has an answer: everywhere but where that answer is made
             */

            static auto places() -> std::vector< place_t >
            {
                std::vector< place_t > result;

                result.push_back( &Script::inGetProcessingTask );
                result.push_back( &Script::inTheTask );
                result.push_back( &Script::behindTheTask );
                result.push_back( &Script::inGetResponse );

                return result;
            }

        protected:

            const Script                                                        m_script;

            ScriptedBackendT( SAA_in const Script& script )
                :
                m_script( script )
            {
            }

            static void run( SAA_in const std::function< void () >& step )
            {
                if( step )
                {
                    step();
                }
            }

        public:

            virtual auto getProcessingTask( SAA_in bl::om::ObjPtr< Request >&& request )
                -> bl::om::ObjPtr< bl::tasks::Task > OVERRIDE
            {
                BL_UNUSED( request );

                run( m_script.inGetProcessingTask );

                if( m_script.isWithoutTask )
                {
                    return nullptr;
                }

                const auto task = bl::tasks::SimpleTaskImpl::createInstance(
                    [ this ]() -> void
                    {
                        run( m_script.inTheTask );
                    }
                    );

                task -> setContinuationCallback(
                    [ this ]( SAA_inout bl::tasks::Task* finished ) -> bl::om::ObjPtr< bl::tasks::Task >
                    {
                        BL_UNUSED( finished );

                        run( m_script.behindTheTask );

                        return nullptr;
                    }
                    );

                return bl::om::qi< bl::tasks::Task >( task );
            }

            virtual auto getResponse( SAA_in const bl::om::ObjPtr< bl::tasks::Task >& task )
                -> bl::om::ObjPtr< Response > OVERRIDE
            {
                BL_UNUSED( task );

                run( m_script.inGetResponse );

                if( m_script.isWithoutResponse )
                {
                    return nullptr;
                }

                return Response::createInstance(
                    m_script.status,
                    bl::cpp::copy( m_script.content ),
                    bl::cpp::copy( HttpHeader::g_contentTypePlainText )
                    );
            }

            virtual auto getStdErrorResponse(
                SAA_in          const HttpStatusCode                            httpStatusCode,
                SAA_in          const std::exception_ptr&                       eptr
                )
                -> bl::om::ObjPtr< Response > OVERRIDE
            {
                BL_UNUSED( eptr );

                run( m_script.inGetStdErrorResponse );

                if( m_script.isWithoutStdErrorResponse )
                {
                    return nullptr;
                }

                return Response::createInstance(
                    m_script.stdErrorStatus ?
                        static_cast< HttpStatusCode >( m_script.stdErrorStatus ) : httpStatusCode,
                    std::string( "the error" )
                    );
            }
        };

        typedef bl::om::ObjectImpl< ScriptedBackendT<> >                        ScriptedBackend;

        /**
         * @brief One request to the server's own connection task, and the octets which come back
         */

        inline std::string answerTo(
            SAA_in          const std::string&                                  request,
            SAA_in_opt      const ScriptedBackend::Script&                      script = ScriptedBackend::Script()
            )
        {
            using namespace bl;
            using namespace bl::tasks;
            using utest::httpreceivetimer::LoopbackClient;
            using utest::httpreceivetimer::plain_policy_t;

            LoopbackClient client;

            std::string received;

            scheduleAndExecuteInParallel(
                [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepNone );

                    /*
                     * Nobody else holds the task, so the connection ends with it, answered or not
                     */

                    eq -> push_back(
                        httpserver::HttpServerConnectionImpl< plain_policy_t >::createInstance< Task >(
                            ScriptedBackend::createInstance< httpserver::ServerBackendProcessing >( script ),
                            client.takeServerStream(),
                            time::seconds( 60 )
                            )
                        );

                    client.send( request );

                    received = client.receiveAll();
                }
                );

            return received;
        }

        inline std::string headOf( SAA_in const std::string& answer )
        {
            const auto pos = answer.find( "\r\n\r\n" );

            return std::string::npos == pos ? answer : answer.substr( 0U, pos + 4U );
        }

        inline std::string contentOf( SAA_in const std::string& answer )
        {
            return answer.substr( headOf( answer ).size() );
        }

        inline bool has( SAA_in const std::string& text, SAA_in const std::string& what )
        {
            return std::string::npos != text.find( what );
        }

        /**
         * @brief A facet in which 'i' in upper case is not 'I', as in a Turkish locale
         */

        class DottedUpperCase FINAL : public std::ctype< char >
        {
        protected:

            char do_toupper( char ch ) const OVERRIDE
            {
                return 'i' == ch ? static_cast< char >( 0xDDU ) : std::ctype< char >::do_toupper( ch );
            }

            const char* do_toupper( char* low, const char* high ) const OVERRIDE
            {
                for( ; low != high; ++low )
                {
                    *low = do_toupper( *low );
                }

                return high;
            }
        };

        inline auto throwing( SAA_in const std::exception_ptr& failure ) -> std::function< void () >
        {
            return [ failure ]() -> void
            {
                bl::cpp::safeRethrowException( failure );
            };
        }

    } // httpserveranswers

} // utest

/**
 * @brief The content type of a response is checked like the custom headers. Under every locale its length is plain
 * digits, and none of the server's own headers gets past the check as a custom one
 */

UTF_AUTO_TEST_CASE( HttpServerResponse_ContentTypeIsCheckedTests )
{
    using namespace bl;
    using namespace utest::httpserveranswers;

    const auto withType = []( SAA_in const std::string& type ) -> om::ObjPtr< Response >
    {
        return Response::createInstance( Parameters::HTTP_SUCCESS_OK, std::string( "x" ), cpp::copy( type ) );
    };

    for( const std::string type :
        { "text/plain\r\nSet-Cookie: a=1", "text/plain\n", "text/\x7Fplain", "text/caf\xC3\xA9" } )
    {
        UTF_CHECK_THROW_MESSAGE( withType( type ), UnexpectedException, "Invalid characters in the content type" );
    }

    UTF_CHECK(
        has(
            withType( "text/plain; charset=\"a b\"" ) -> getSerialized(),
            "Content-Type: text/plain; charset=\"a b\"\r\n"
            )
        );

    std::string serialized;

    {
        const utest::ascii::GlobalLocaleGuard guard( utest::responserules::groupingLocale() );

        serialized =
            Response::createInstance( Parameters::HTTP_SUCCESS_OK, std::string( 1234U, 'x' ) ) -> getSerialized();
    }

    UTF_CHECK( has( serialized, "Content-Length: 1234\r\n" ) );

    for( const std::string name :
        { "CONNECTION", "connection", "TRANSFER-ENCODING", "content-type", "CONTENT-LENGTH" } )
    {
        std::string failure;

        {
            const utest::ascii::GlobalLocaleGuard guard(
                std::locale( std::locale::classic(), new DottedUpperCase() )
                );

            http::HeadersMap custom;

            custom.emplace( name, "1" );

            try
            {
                Response::createInstance(
                    Parameters::HTTP_SUCCESS_OK,
                    std::string( "x" ),
                    std::string() /* contentType */,
                    std::move( custom )
                    );
            }
            catch( UnexpectedException& e )
            {
                failure = e.what();
            }
        }

        UTF_CHECK_EQUAL(
            failure,
            "Custom response header '" + name + "' is generated by the server and can't be provided"
            );
    }
}

/**
 * @brief The status line and the stock body have the three digits of the status also under a locale which groups fewer
 * than that
 */

UTF_AUTO_TEST_CASE( HttpServerResponse_TheStatusIsPlainDigitsTests )
{
    using namespace bl;
    using namespace utest::httpserveranswers;

    /*
     * The first has a phrase of its own and the second has none. The body has the number either way
     */

    for( const auto status : { 404U, 422U } )
    {
        std::string serialized;

        {
            const utest::ascii::GlobalLocaleGuard guard( utest::responserules::groupingLocale( ',', 2 ) );

            serialized =
                Response::createInstance( static_cast< Parameters::HttpStatusCode >( status ) ) -> getSerialized();
        }

        UTF_CHECK_EQUAL( serialized.substr( 0U, 13U ), "HTTP/1.0 " + std::to_string( status ) + " " );
        UTF_CHECK_EQUAL( contentOf( serialized ), "{\"statusCode\" : " + std::to_string( status ) + "}" );
    }
}

/**
 * @brief A 204 and a 304 have no content on the wire and nothing which describes one
 */

UTF_AUTO_TEST_CASE( HttpServerResponse_NoBodyWhereNoneMayBeTests )
{
    using namespace bl;
    using namespace utest::httpserveranswers;

    for( const auto status :
        { Parameters::HTTP_SUCCESS_OK, Parameters::HTTP_SUCCESS_NO_CONTENT, Parameters::HTTP_REDIRECT_NOT_MODIFIED } )
    {
        const bool hasContent = Parameters::HTTP_SUCCESS_OK == status;

        http::HeadersMap custom;

        custom.emplace( "ETag", "\"1\"" );

        const auto response = Response::createInstance(
            status,
            std::string( "the content" ),
            cpp::copy( HttpHeader::g_contentTypePlainText ),
            std::move( custom )
            );

        const auto& serialized = response -> getSerialized();

        UTF_CHECK_EQUAL( contentOf( serialized ), hasContent ? "the content" : "" );
        UTF_CHECK_EQUAL( response -> headSize(), headOf( serialized ).size() );
        UTF_CHECK_EQUAL( response -> content(), "the content" );

        UTF_CHECK_EQUAL( response -> headers().count( HttpHeader::g_contentType ), hasContent ? 1U : 0U );
        UTF_CHECK_EQUAL( response -> headers().count( HttpHeader::g_contentLength ), hasContent ? 1U : 0U );
        UTF_CHECK_EQUAL( has( serialized, "Content-Length: 11\r\n" ), hasContent );
        UTF_CHECK_EQUAL( has( serialized, "Content-Type: " ), hasContent );

        UTF_CHECK( has( serialized, "ETag: \"1\"\r\n" ) );
        UTF_CHECK( has( serialized, "Connection: close\r\n" ) );

        /*
         * The stock response of a status
         */

        UTF_CHECK_EQUAL( contentOf( Response::createInstance( status ) -> getSerialized() ).empty(), ! hasContent );
    }

    /*
     * A client does not know of a 205 that no content follows (RFC 9112 6.3), so it says so itself
     */

    const auto reset = static_cast< Parameters::HttpStatusCode >( 205 );

    for( const auto& response :
        {
            Response::createInstance( reset ),
            Response::createInstance(
                reset,
                std::string( "the content" ),
                cpp::copy( HttpHeader::g_contentTypePlainText )
                ),
        } )
    {
        const auto& serialized = response -> getSerialized();

        UTF_CHECK_EQUAL( contentOf( serialized ), "" );
        UTF_CHECK_EQUAL( response -> headSize(), serialized.size() );
        UTF_CHECK_EQUAL( response -> headers().count( HttpHeader::g_contentType ), 0U );

        const auto pos = serialized.find( "Content-Length: " );

        UTF_CHECK_EQUAL( serialized.compare( pos, 19U, "Content-Length: 0\r\n" ), 0 );
        UTF_CHECK_EQUAL( serialized.find( "Content-Length: ", pos + 1U ), std::string::npos );
    }
}

/**
 * @brief An answer to HEAD has the headers of the one to GET and no content, also when the request failed
 */

UTF_AUTO_TEST_CASE( HttpServer_HeadIsAnsweredWithoutABodyTests )
{
    using namespace bl;
    using namespace utest::httpserveranswers;

    ScriptedBackend::Script failing;

    failing.inTheTask = throwing( std::make_exception_ptr( UnexpectedException() ) );

    /*
     * The server logs a 500 as an error
     */

    const Logging::LineLoggerPusher pushLogger( &utest::errorToDebugLineLogger );

    for( const auto isFailing : { false, true } )
    {
        const auto script = isFailing ? failing : ScriptedBackend::Script();

        const auto get = answerTo( "GET /page HTTP/1.1\r\nHost: h\r\n\r\n", script );
        const auto head = answerTo( "HEAD /page HTTP/1.1\r\nHost: h\r\n\r\n", script );

        UTF_CHECK( has( get, isFailing ? "HTTP/1.0 500 " : "HTTP/1.0 200 " ) );
        UTF_CHECK_EQUAL( contentOf( get ), isFailing ? "the error" : "the content" );
        UTF_CHECK( has( get, isFailing ? "Content-Length: 9\r\n" : "Content-Length: 11\r\n" ) );

        UTF_CHECK_EQUAL( head, headOf( get ) );
    }

    /*
     * A request which could not be read is no HEAD
     */

    const auto refused = answerTo( "HEAD /page HTTP/1.1\r\n\r\n" );

    UTF_CHECK( has( refused, "HTTP/1.0 400 " ) );
    UTF_CHECK_EQUAL( contentOf( refused ), "the error" );
}

/**
 * @brief Whatever the backend throws, and wherever, the client gets an answer. An HttpServerException says which, and
 * no other exception does
 */

UTF_AUTO_TEST_CASE( HttpServer_AThrowingBackendIsAnsweredTests )
{
    using namespace bl;
    using namespace utest::httpserveranswers;

    const std::string request( "GET /page HTTP/1.0\r\n\r\n" );

    const auto withStatus = []( SAA_in const int status ) -> std::exception_ptr
    {
        return std::make_exception_ptr( HttpServerException() << eh::errinfo_http_status_code( status ) );
    };

    struct Row
    {
        std::exception_ptr                                                      thrown;
        std::string                                                             answer;
    };

    const Row rows[] =
    {
        { std::make_exception_ptr( UnexpectedException() ),                                     "HTTP/1.0 500 " },
        { std::make_exception_ptr( std::runtime_error( "of the backend's" ) ),                  "HTTP/1.0 500 " },
        { std::make_exception_ptr( SystemException::create( asio::error::timed_out, "late" ) ), "HTTP/1.0 504 " },
        { std::make_exception_ptr( HttpServerException() ),                                     "HTTP/1.0 500 " },
        { withStatus( 400 ),                                                                    "HTTP/1.0 400 " },
        { withStatus( 413 ),                                                                    "HTTP/1.0 413 " },
        { withStatus( 599 ),                                                                    "HTTP/1.0 599 " },
        { withStatus( 399 ),                                                                    "HTTP/1.0 500 " },
        { withStatus( 600 ),                                                                    "HTTP/1.0 500 " },
        { withStatus( 200 ),                                                                    "HTTP/1.0 500 " },
        {
            std::make_exception_ptr( HttpException() << eh::errinfo_http_status_code( 404 ) ),
            "HTTP/1.0 500 "
        },
    };

    /*
     * The server logs a 500 as an error, and a failure without an answer too
     */

    const Logging::LineLoggerPusher pushLogger( &utest::errorToDebugLineLogger );

    for( const auto& row : rows )
    {
        const auto step = throwing( row.thrown );

        for( const auto place : ScriptedBackend::places() )
        {
            ScriptedBackend::Script script;

            script.*place = step;

            const auto answer = answerTo( request, script );

            UTF_CHECK_EQUAL( answer.substr( 0U, row.answer.size() ), row.answer );
            UTF_CHECK_EQUAL( contentOf( answer ), "the error" );
        }
    }

    /*
     * A backend which returns nothing has failed as well
     */

    for( const auto isWithoutTask : { true, false } )
    {
        ScriptedBackend::Script script;

        script.isWithoutTask = isWithoutTask;
        script.isWithoutResponse = ! isWithoutTask;

        const auto answer = answerTo( request, script );

        UTF_CHECK( has( answer, "HTTP/1.0 500 " ) );
        UTF_CHECK_EQUAL( contentOf( answer ), "the error" );
    }

    /*
     * Where the answer itself fails the connection ends without one
     */

    for( const auto isThrowing : { true, false } )
    {
        ScriptedBackend::Script script;

        script.isWithoutResponse = true;
        script.isWithoutStdErrorResponse = ! isThrowing;

        if( isThrowing )
        {
            script.inGetStdErrorResponse = throwing( std::make_exception_ptr( UnexpectedException() ) );
        }

        UTF_CHECK_EQUAL( answerTo( request, script ), std::string() );
    }
}

/**
 * @brief The answer to a failed request says little of the failure, and the log keeps it whole
 */

UTF_AUTO_TEST_CASE( HttpServer_AFailureIsLoggedWholeTests )
{
    using namespace bl;
    using namespace utest::httpserveranswers;

    const auto step = throwing(
        BL_MAKE_EXCEPTION_PTR(
            UnexpectedException()
                << eh::errinfo_nested_exception_ptr(
                    BL_MAKE_EXCEPTION_PTR( UnexpectedException(), BL_MSG() << "what is behind it" )
                    ),
            BL_MSG()
                << "the reason of the failure"
            )
        );

    struct Log
    {
        os::mutex                                                               lock;
        std::string                                                             text;
    };

    for( const auto place : ScriptedBackend::places() )
    {
        ScriptedBackend::Script script;

        script.*place = step;

        const auto log = std::make_shared< Log >();

        std::string answer;

        {
            const Logging::LineLoggerPusher pusher(
                [ log ](
                    SAA_in          const std::string&                          prefix,
                    SAA_in          const std::string&                          text,
                    SAA_in          const bool                                  enableTimestamp,
                    SAA_in          const Logging::Level                        level
                    )
                    -> void
                {
                    BL_UNUSED( prefix );
                    BL_UNUSED( enableTimestamp );
                    BL_UNUSED( level );

                    BL_MUTEX_GUARD( log -> lock );

                    log -> text += text + "\n";
                }
                );

            answer = answerTo( "GET /page HTTP/1.0\r\n\r\n", script );
        }

        UTF_CHECK_EQUAL( contentOf( answer ), "the error" );

        BL_MUTEX_GUARD( log -> lock );

        UTF_CHECK( has( log -> text, "the reason of the failure" ) );
        UTF_CHECK( has( log -> text, "what is behind it" ) );
        UTF_CHECK( has( log -> text, "bl::UnexpectedException" ) );
    }
}

/**
 * @brief A 500 is an error of the server's own, and every other answer is ordinary. What counts is the status which
 * goes out. A failure which gets no answer is an error too
 */

UTF_AUTO_TEST_CASE( HttpServer_TheLevelSaysWhoseFailureItIsTests )
{
    using namespace bl;
    using namespace utest::httpserveranswers;

    const std::string reason( "the reason of the failure" );

    struct Row
    {
        std::exception_ptr                                                      thrown;
        int                                                                     stdErrorStatus;
        bool                                                                    isAnswerFailing;
        std::string                                                             answer;
        Logging::Level                                                          level;
    };

    const auto unexpected = BL_MAKE_EXCEPTION_PTR( UnexpectedException(), BL_MSG() << reason );

    const Row rows[] =
    {
        { unexpected, 0, false, "HTTP/1.0 500 ", Logging::LL_ERROR },
        { unexpected, 404, false, "HTTP/1.0 404 ", Logging::LL_DEBUG },
        {
            BL_MAKE_EXCEPTION_PTR(
                HttpServerException() << eh::errinfo_http_status_code( 429 ),
                BL_MSG()
                    << reason
                ),
            0,
            false,
            "HTTP/1.0 429 ",
            Logging::LL_DEBUG
        },
        {
            std::make_exception_ptr( SystemException::create( asio::error::timed_out, reason ) ),
            0,
            false,
            "HTTP/1.0 504 ",
            Logging::LL_DEBUG
        },
        { unexpected, 0, true, "", Logging::LL_ERROR },
    };

    for( const auto& row : rows )
    {
        ScriptedBackend::Script script;

        script.inTheTask = throwing( row.thrown );
        script.stdErrorStatus = row.stdErrorStatus;

        if( row.isAnswerFailing )
        {
            script.inGetStdErrorResponse = throwing( std::make_exception_ptr( UnexpectedException() ) );
        }

        const utest::LogCollector log;

        const auto answer = answerTo( "GET /page HTTP/1.0\r\n\r\n", script );

        UTF_CHECK_EQUAL( answer.substr( 0U, row.answer.size() ), row.answer );
        UTF_CHECK_EQUAL( answer.empty(), row.answer.empty() );

        UTF_CHECK_EQUAL( log.levelOf( "An HTTP request failed from the following endpoint" ), row.level );
        UTF_CHECK_EQUAL( log.count( "An HTTP request failed from the following endpoint" ), 1U );
        UTF_CHECK_EQUAL( log.levelOf( reason ), row.level );
    }
}

/**
 * @brief Where a request fails twice, or cannot be answered, the log says so at debug level
 */

UTF_AUTO_TEST_CASE( HttpServer_TheSecondFailureOfARequestIsLoggedTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::httpserveranswers;

    const std::string request( "GET /page HTTP/1.0\r\n\r\n" );

    const auto debug = Logging::Level( Logging::LL_DEBUG );

    {
        /*
         * The client is told of what came last, and so is the log, as an error
         */

        ScriptedBackend::Script script;

        script.inTheTask = throwing(
            BL_MAKE_EXCEPTION_PTR( UnexpectedException(), BL_MSG() << "the processing has failed" )
            );

        script.behindTheTask = throwing(
            BL_MAKE_EXCEPTION_PTR( UnexpectedException(), BL_MSG() << "the continuation has failed" )
            );

        const utest::LogCollector log;

        UTF_CHECK( has( answerTo( request, script ), "HTTP/1.0 500 " ) );

        UTF_CHECK_EQUAL( log.levelOf( "the continuation has failed" ), Logging::Level( Logging::LL_ERROR ) );
        UTF_CHECK_EQUAL( log.levelOf( "the processing has failed" ), debug );
    }

    if( ! os::onWindows() )
    {
        /*
         * A continuation which throws the same again is no second failure. On Windows each rethrow makes an exception
         * of its own
         */

        const auto failure = BL_MAKE_EXCEPTION_PTR( UnexpectedException(), BL_MSG() << "the only failure" );

        ScriptedBackend::Script script;

        script.inTheTask = throwing( failure );
        script.behindTheTask = throwing( failure );

        const utest::LogCollector log;

        UTF_CHECK( has( answerTo( request, script ), "HTTP/1.0 500 " ) );

        UTF_CHECK_EQUAL( log.levelOf( "the only failure" ), Logging::Level( Logging::LL_ERROR ) );
        UTF_CHECK( ! log.has( "and then its continuation" ) );
    }

    /*
     * A response which is more than the two ends of a connection keep for a client which does not read. One such client
     * stays. The others go, which is no failure: the server's write ends by a reset, or by a broken pipe where the
     * client has ended its own side before
     */

    for( const std::string what : { "stays", "goes", "ends its own side and goes" } )
    {
        UTF_MESSAGE( "the client " + what );

        const bool isGone = "stays" != what;

        ScriptedBackend::Script script;

        script.content =
            std::string( static_cast< std::size_t >( utest::httpsendtimer::MORE_THAN_A_SOCKET_TAKES ), 'x' );

        const utest::LogCollector log;

        scheduleAndExecuteInParallel(
            [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
            {
                auto client = cpp::SafeUniquePtr< utest::httpreceivetimer::LoopbackClient >::attach(
                    new utest::httpreceivetimer::LoopbackClient
                    );

                eq -> setOptions( ExecutionQueue::OptionKeepNone );

                typedef httpserver::HttpServerConnectionImpl< utest::httpreceivetimer::plain_policy_t > connection_t;

                eq -> push_back(
                    connection_t::createInstance< Task >(
                        ScriptedBackend::createInstance< httpserver::ServerBackendProcessing >( script ),
                        client -> takeServerStream(),
                        time::seconds( isGone ? 60 : 1 )
                        )
                    );

                client -> send( request );

                if( isGone )
                {
                    client -> receiveSome();

                    if( "goes" != what )
                    {
                        client -> endSending();
                    }

                    client.reset();
                }

                eq -> flush();
            }
            );

        const std::string line( "The task which sends the response to an HTTP request has failed" );

        UTF_CHECK_EQUAL( log.count( line ), isGone ? 0U : 1U );

        if( ! isGone )
        {
            UTF_CHECK_EQUAL( log.levelOf( line ), debug );

            /*
             * The deadline has a line of its own, and is the reason in this one too
             */

            UTF_CHECK( 1U < log.count( "An HTTP connection did not accept the response within 00:00:01" ) );
        }
    }
}

#endif /* __UTEST_TESTHTTPSERVERANSWERS_H_ */
