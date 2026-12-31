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

#ifndef __UTEST_TESTRESTBRIDGETABLE_H_
#define __UTEST_TESTRESTBRIDGETABLE_H_

#include <baselib/core/Logging.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <atomic>
#include <cstddef>
#include <functional>
#include <string>

#include <utests/baselib/Utf.h>

#include "RestBridgeTestUtils.h"

/************************************************************************
 * WHAT THE GATEWAY MAKES OF A REPLY, AND THE TABLE OF ITS REQUESTS - findings 23 and 37 and N23 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-40 of
 * notes/plans/http2-full-review-implementation-plan.md
 */

/**
 * @brief A reply which cannot be read, or may not be sent, becomes a 502 with nothing of the backend's in it. The log
 * says why
 */

UTF_AUTO_TEST_CASE( RestBridge_ABadReplyIsABadGatewayTests )
{
    using namespace bl;
    using namespace utest::restbridge;

    Gateway gateway;

    const std::string body( "the body of the backend's" );

    const auto exchange = [ & ]( SAA_in const std::string& metadata ) -> om::ObjPtr< httpserver::Response >
    {
        gateway.backend().onSend(
            [ & ]( SAA_in const block_t& message ) -> void
            {
                gateway.state().processIncomingMessage( messageFor( idOf( message ), metadata, body ) );
            }
            );

        const auto task = gateway.start();

        UTF_REQUIRE_EQUAL( Gateway::endOf( task ), 0 );

        return gateway.responseOf( task );
    };

    const auto stock = httpserver::Response::createInstance( http::Parameters::HTTP_SERVER_ERROR_BAD_GATEWAY );

    struct Row
    {
        std::string                                                             metadata;
        std::string                                                             reason;
    };

    const Row rows[] =
    {
        /*
         * What may not be sent
         */

        {
            "{ \"httpStatusCode\": 200, \"contentType\": \"text/plain\\r\\nX-Of-The-Backend: 1\" }",
            "Its content type has a character which may not be sent"
        },
        {
            "{ \"httpStatusCode\": 200, \"contentType\": \"text/plain\", "
                "\"headers\": { \"X-Of-The-Backend\": \"a\\r\\nb: 1\" } }",
            "It has a header which may not be sent: 'X-Of-The-Backend'"
        },
        {
            "{ \"httpStatusCode\": 200, \"contentType\": \"text/plain\", \"headers\": { \"X Of\": \"1\" } }",
            "It has a header which may not be sent: 'X Of'"
        },
        {
            "{ \"httpStatusCode\": 200, \"contentType\": \"text/plain\", \"headers\": { \"content-length\": \"5\" } }",
            "It has a header which may not be sent: 'content-length'"
        },
        {
            "{ \"httpStatusCode\": 200, \"contentType\": \"text/plain\", "
                "\"headers\": { \"Connection\": \"keep-alive\" } }",
            "It has a header which may not be sent: 'Connection'"
        },
        {
            "{ \"httpStatusCode\": 200, \"contentType\": \"text/plain\", "
                "\"headers\": { \"content-type\": \"text/xml\" } }",
            "It has two content types"
        },

        /*
         * What cannot be read
         */

        { "{ \"contentType\": \"text/plain\" }", "'httpStatusCode' is not provided" },
        { "{ \"httpStatusCode\": 200 }", "'contentType' is not provided" },
        { "{ \"httpStatusCode\": \"200\", \"contentType\": \"text/plain\" }", "property 'httpStatusCode'" },
        {
            "{ \"httpStatusCode\": 200, \"contentType\": \"text/plain\", \"headers\": [] }",
            "property 'headers'"
        },

        /*
         * What is no status of a final answer
         */

        {
            "{ \"httpStatusCode\": 100, \"contentType\": \"text/plain\", "
                "\"headers\": { \"X-Of-The-Backend\": \"1\" } }",
            "Its status is 100"
        },
        { "{ \"httpStatusCode\": 199, \"contentType\": \"text/plain\" }", "Its status is 199" },
        { "{ \"httpStatusCode\": 600, \"contentType\": \"text/plain\" }", "Its status is 600" },
        { "{ \"httpStatusCode\": -1, \"contentType\": \"text/plain\" }", "Its status is -1" },
    };

    for( const auto& row : rows )
    {
        os::mutex lock;
        std::string logged;

        om::ObjPtr< httpserver::Response > response;

        {
            const Logging::LineLoggerPusher logger(
                [ & ](
                    SAA_in      const std::string&                              /* prefix */,
                    SAA_in      const std::string&                              text,
                    SAA_in      const bool                                      /* enableTimestamp */,
                    SAA_in      const Logging::Level                            /* level */
                    )
                    -> void
                {
                    BL_MUTEX_GUARD( lock );

                    logged += text + "\n";
                }
                );

            response = exchange( row.metadata );
        }

        if( response -> getSerialized() != stock -> getSerialized() )
        {
            UTF_ERROR_MESSAGE( "For " + row.metadata + " the answer is " + response -> getSerialized() );
        }

        BL_MUTEX_GUARD( lock );

        if( std::string::npos == logged.find( row.reason ) )
        {
            UTF_ERROR_MESSAGE( "For " + row.metadata + " the log does not say why:\n" + logged );
        }
    }

    /*
     * The controls
     */

    for( const int status : { 0, 200, 204, 599 } )
    {
        const auto response = exchange( metadataOf( status ) );

        UTF_CHECK_EQUAL( static_cast< int >( response -> status() ), status ? status : 200 );
        UTF_CHECK_EQUAL( response -> content(), body );
    }

    const auto response = exchange(
        "{ \"httpStatusCode\": 201, \"contentType\": \"text/xml\", "
        "\"headers\": { \"X-Of-The-Backend\": \"1\", \"CONTENT-TYPE\": \"text/xml\" } }"
        );

    UTF_CHECK_EQUAL( static_cast< int >( response -> status() ), 201 );
    UTF_CHECK_EQUAL( response -> headers().at( http::HttpHeader::g_contentType ), "text/xml" );
    UTF_CHECK_EQUAL( response -> headers().at( "X-Of-The-Backend" ), "1" );

    const auto plain = exchange( std::string() );

    UTF_CHECK_EQUAL( static_cast< int >( plain -> status() ), 200 );
    UTF_CHECK_EQUAL( plain -> content(), body );
}

/**
 * @brief A request which does not fit a block together with what describes it is answered with a 413, and is not sent
 */

UTF_AUTO_TEST_CASE( RestBridge_ARequestWhichDoesNotFitTests )
{
    using namespace bl;
    using namespace utest::restbridge;

    Gateway gateway;

    gateway.backend().onSend(
        [ & ]( SAA_in const block_t& message ) -> void
        {
            gateway.state().processIncomingMessage( messageFor( idOf( message ), metadataOf( 200 ), "served" ) );
        }
        );

    const auto capacity = data::DataBlock::createInstance() -> capacity();

    UTF_CHECK_EQUAL( Gateway::endOf( gateway.start( std::string( capacity - 16U, 'b' ) ) ), 413 );
    UTF_CHECK_EQUAL( Gateway::endOf( gateway.start( std::string( capacity + 1U, 'b' ) ) ), 413 );

    http::HeadersMap headers;

    for( std::size_t i = 0U; i < 6U; ++i )
    {
        headers.emplace( "x-" + std::to_string( i ), std::string( 8U * 1024U, 'h' ) );
    }

    const auto withHeaders = gateway.start( std::string( capacity - 8U * 1024U, 'b' ), std::move( headers ) );

    UTF_CHECK_EQUAL( Gateway::endOf( withHeaders ), 413 );

    UTF_CHECK_EQUAL( gateway.backend().sends(), 0U );

    const auto task = gateway.start( std::string( 512U * 1024U, 'b' ) );

    UTF_REQUIRE_EQUAL( Gateway::endOf( task ), 0 );
    UTF_CHECK_EQUAL( gateway.responseOf( task ) -> content(), "served" );
    UTF_CHECK_EQUAL( gateway.backend().sends(), 1U );

    /*
     * The largest one which is sent has room for what the broker adds. Without it the broker would refuse the request
     */

    block_t largest;

    gateway.backend().onSend(
        [ & ]( SAA_in const block_t& message ) -> void
        {
            largest = message;

            gateway.state().processIncomingMessage( messageFor( idOf( message ), metadataOf( 200 ) ) );
        }
        );

    for( std::size_t sent = capacity - 8U * 1024U, refused = capacity; refused - sent > 1U; )
    {
        const auto size = sent + ( refused - sent ) / 2U;

        ( 413 == Gateway::endOf( gateway.start( std::string( size, 'b' ) ) ) ? refused : sent ) = size;
    }

    UTF_REQUIRE( largest );
    UTF_CHECK_NO_THROW( writeAsTheBroker( largest ) );
}

/**
 * @brief At the limit one more request is refused before it is sent, and one which was sent gets its reply however
 * early that comes
 */

UTF_AUTO_TEST_CASE( RestBridge_TheTableHasOneLimitTests )
{
    using namespace bl;
    using namespace utest::restbridge;

    Gateway gateway;

    std::atomic< bool > isSettled( false );

    gateway.backend().onSend(
        [ & ]( SAA_in const block_t& message ) -> void
        {
            gateway.state().processIncomingMessage( messageFor( idOf( message ), metadataOf( 200 ), "served" ) );

            /*
             * No send ends before the other request was sent as well, or refused
             */

            ( void ) waitUntil( [ & ]() -> bool { return isSettled; } );
        }
        );

    const auto limit = BridgeTypes::maxRequestsInFlight();

    gateway.state().fill( limit - 1U );

    auto first = gateway.start();
    auto second = gateway.start();

    UTF_CHECK(
        waitUntil(
            [ & ]() -> bool
            {
                return
                    2U == gateway.backend().sends() ||
                    ( 1U == gateway.backend().sends() && ( Gateway::isOver( first ) || Gateway::isOver( second ) ) );
            }
            )
        );

    isSettled = true;

    const auto firstEnd = Gateway::endOf( first );
    const auto secondEnd = Gateway::endOf( second );

    UTF_CHECK_EQUAL( gateway.backend().sends(), 1U );
    UTF_CHECK_EQUAL( firstEnd + secondEnd, 503 );

    UTF_CHECK_EQUAL( gateway.responseOf( firstEnd ? second : first ) -> content(), "served" );

    UTF_CHECK( gateway.isGone( first, limit - 1U ) );
    UTF_CHECK( gateway.isGone( second, limit - 1U ) );

    const auto last = gateway.start();

    UTF_REQUIRE_EQUAL( Gateway::endOf( last ), 0 );
    UTF_CHECK_EQUAL( gateway.responseOf( last ) -> content(), "served" );
}

/**
 * @brief What comes for an id which is not in the table leaves nothing behind
 */

UTF_AUTO_TEST_CASE( RestBridge_NothingIsKeptForAnUnknownIdTests )
{
    using namespace bl;
    using namespace utest::restbridge;

    Gateway gateway;

    auto& state = gateway.state();

    state.processIncomingMessage( messageFor( uuids::create(), metadataOf( 200 ) ) );

    UTF_CHECK_EQUAL( state.size(), 0U );

    /*
     * The reply to a request which has timed out
     */

    {
        auto task = gateway.start();

        const auto id = StateProbe::idOfTask( task );

        UTF_REQUIRE( waitUntil( [ & ]() -> bool { return state.isRegistered( id ); } ) );

        state.setBack( id, StateProbe::requestTimeout() + time::seconds( 1 ) );

        ( void ) state.onTimer();

        UTF_CHECK_EQUAL( Gateway::endOf( task ), -1 );
        UTF_CHECK( gateway.isGone( task ) );

        state.processIncomingMessage( messageFor( id, metadataOf( 200 ) ) );

        UTF_CHECK_EQUAL( state.size(), 0U );
    }

    /*
     * A cancel which is looked at when the request has its reply and is gone
     */

    {
        auto task = gateway.start();

        const auto id = StateProbe::idOfTask( task );

        UTF_REQUIRE( waitUntil( [ & ]() -> bool { return state.isRegistered( id ); } ) );

        task -> requestCancel();

        state.processIncomingMessage( messageFor( id, metadataOf( 200 ) ) );

        ( void ) Gateway::endOf( task );

        UTF_CHECK( gateway.isGone( task ) );

        ( void ) state.onCheckCancelRequestsTimer();

        UTF_CHECK_EQUAL( state.size(), 0U );
    }
}

/**
 * @brief A reply which comes while the send still runs is kept for as long as that takes, and one which was not
 * fetched yet does not time out
 */

UTF_AUTO_TEST_CASE( RestBridge_AnEarlyReplyIsKeptTests )
{
    using namespace bl;
    using namespace utest::restbridge;

    Gateway gateway;

    gateway.backend().onSend(
        [ & ]( SAA_in const block_t& message ) -> void
        {
            const auto id = idOf( message );

            /*
             * Before the reply and behind it
             */

            for( const bool isAnswered : { false, true } )
            {
                if( isAnswered )
                {
                    gateway.state().processIncomingMessage( messageFor( id, metadataOf( 200 ), "early" ) );
                }

                gateway.state().setBack( id, StateProbe::requestTimeout() + time::minutes( 1 ) );

                ( void ) gateway.state().onTimer();
            }
        }
        );

    const auto early = gateway.start();

    UTF_REQUIRE_EQUAL( Gateway::endOf( early ), 0 );
    UTF_CHECK_EQUAL( gateway.responseOf( early ) -> content(), "early" );

    gateway.backend().onSend( ScriptedMessagingBackend::send_t() );

    const auto task = gateway.start();

    const auto id = StateProbe::idOfTask( task );

    UTF_REQUIRE( waitUntil( [ & ]() -> bool { return gateway.state().isRegistered( id ); } ) );

    gateway.state().processIncomingMessage( messageFor( id, metadataOf( 200 ), "late" ) );

    UTF_REQUIRE_EQUAL( Gateway::endOf( task ), 0 );

    gateway.state().setBack( id, StateProbe::requestTimeout() + time::seconds( 1 ) );

    ( void ) gateway.state().onTimer();

    UTF_CHECK_EQUAL( gateway.responseOf( task ) -> content(), "late" );
}

/**
 * @brief A request has a place from before its send until its task is gone, however it ends
 */

UTF_AUTO_TEST_CASE( RestBridge_APlaceComesBackTests )
{
    using namespace bl;
    using namespace utest::restbridge;

    Gateway gateway;

    auto& state = gateway.state();

    /*
     * One which is refused because it does not fit
     */

    {
        auto task = gateway.start( std::string( data::DataBlock::createInstance() -> capacity(), 'b' ) );

        UTF_CHECK_EQUAL( Gateway::endOf( task ), 413 );
        UTF_CHECK_EQUAL( state.size(), 1U );
        UTF_CHECK( gateway.isGone( task ) );
    }

    std::atomic< std::size_t > whileSending( 0U );

    const auto withSend = [ & ]( SAA_in const std::function< void () >& send ) -> task_ptr_t
    {
        whileSending = 0U;

        gateway.backend().onSend(
            [ &whileSending, &state, send ]( SAA_in const block_t& ) -> void
            {
                whileSending = state.size();

                send();
            }
            );

        return gateway.start();
    };

    /*
     * One whose send fails
     */

    {
        auto task = withSend(
            []() -> void
            {
                BL_THROW( UnexpectedException(), BL_MSG() << "The send of the case's fails" );
            }
            );

        UTF_CHECK_THROW( ( void ) Gateway::endOf( task ), UnexpectedException );
        UTF_CHECK_EQUAL( whileSending.load(), 1U );
        UTF_CHECK( gateway.isGone( task ) );
    }

    /*
     * And one which waits: until a cancel, until it times out, and until its reply was fetched
     */

    for( const auto ending : { 0U, 1U, 2U } )
    {
        auto task = withSend( []() -> void {} );

        const auto id = StateProbe::idOfTask( task );

        UTF_REQUIRE( waitUntil( [ & ]() -> bool { return state.isRegistered( id ); } ) );

        UTF_CHECK_EQUAL( whileSending.load(), 1U );

        if( 0U == ending )
        {
            task -> requestCancel();

            ( void ) state.onCheckCancelRequestsTimer();
        }
        else if( 1U == ending )
        {
            state.setBack( id, StateProbe::requestTimeout() + time::seconds( 1 ) );

            ( void ) state.onTimer();
        }
        else
        {
            state.processIncomingMessage( messageFor( id, metadataOf( 200 ), "served" ) );
        }

        UTF_CHECK_EQUAL( Gateway::endOf( task ), 2U == ending ? 0 : -1 );

        if( 2U == ending )
        {
            UTF_CHECK_EQUAL( gateway.responseOf( task ) -> content(), "served" );
            UTF_CHECK_EQUAL( state.size(), 0U );
        }

        UTF_CHECK( gateway.isGone( task ) );
    }
}

/**
 * @brief Nothing comes into the table of a state which was disposed. A request which is closed a second time, or was
 * never there, is no event
 */

UTF_AUTO_TEST_CASE( RestBridge_DisposalAndASecondCleanupTests )
{
    using namespace bl;
    using namespace utest::restbridge;

    Gateway gateway;

    auto& state = gateway.state();

    const auto id = uuids::create();

    state.reserveRequest( id );

    UTF_CHECK_EQUAL( state.size(), 1U );

    state.processIncomingMessage( messageFor( id, metadataOf( 200 ) ) );

    UTF_CHECK( state.closeRequest( id ) );
    UTF_CHECK_EQUAL( state.size(), 0U );

    std::atomic< std::size_t > lines( 0U );

    {
        Logging::LineLoggerPusher logger(
            [ &lines ](
                SAA_in      const std::string&                                  /* prefix */,
                SAA_in      const std::string&                                  text,
                SAA_in      const bool                                          /* enableTimestamp */,
                SAA_in      const Logging::Level                                /* level */
                )
                -> void
            {
                if( std::string::npos != text.find( "conversation id" ) )
                {
                    ++lines;
                }
            }
            );

        UTF_CHECK( ! state.closeRequest( id ) );
        UTF_CHECK( ! state.closeRequest( uuids::create() ) );

        UTF_CHECK_EQUAL( lines.load(), 0U );

        /*
         * Where a reply for it is one
         */

        state.processIncomingMessage( messageFor( id, metadataOf( 200 ) ) );

        UTF_CHECK_EQUAL( lines.load(), 1U );
    }

    UTF_CHECK_EQUAL( state.size(), 0U );

    state.dispose();

    UTF_CHECK_THROW( state.reserveRequest( uuids::create() ), UnexpectedException );
    UTF_CHECK_EQUAL( state.size(), 0U );
}

/**
 * @brief The first thing which comes for a request counts, a reply or a cancel, and nothing behind it
 */

UTF_AUTO_TEST_CASE( RestBridge_TheFirstReplyCountsTests )
{
    using namespace bl;
    using namespace utest::restbridge;

    Gateway gateway;

    auto& state = gateway.state();

    const auto cancel = [ & ]( SAA_in const uuid_t& id ) -> void
    {
        state.completeRequest(
            id,
            nullptr /* dataBlock */,
            std::make_exception_ptr(
                SystemException::create( asio::error::operation_aborted, BL_SYSTEM_ERROR_DEFAULT_MSG )
                )
            );
    };

    const auto reply = [ & ]( SAA_in const uuid_t& id, SAA_in const std::string& content ) -> void
    {
        state.processIncomingMessage( messageFor( id, metadataOf( 200 ), content ) );
    };

    /*
     * To a request which waits
     */

    for( const auto order : { 0U, 1U, 2U } )
    {
        auto task = gateway.start();

        const auto id = StateProbe::idOfTask( task );

        UTF_REQUIRE( waitUntil( [ & ]() -> bool { return state.isRegistered( id ); } ) );

        if( 2U == order )
        {
            cancel( id );
            reply( id, "second" );

            UTF_CHECK_EQUAL( Gateway::endOf( task ), -1 );
            UTF_CHECK( ! state.closeRequest( id ) );
        }
        else
        {
            reply( id, "first" );

            0U == order ? reply( id, "second" ) : cancel( id );

            UTF_CHECK_EQUAL( Gateway::endOf( task ), 0 );
            UTF_CHECK_EQUAL( gateway.responseOf( task ) -> content(), "first" );
        }

        UTF_CHECK( gateway.isGone( task ) );
    }

    /*
     * And while it is being sent
     */

    gateway.backend().onSend(
        [ & ]( SAA_in const block_t& message ) -> void
        {
            reply( idOf( message ), "first" );
            reply( idOf( message ), "second" );
        }
        );

    const auto task = gateway.start();

    UTF_REQUIRE_EQUAL( Gateway::endOf( task ), 0 );
    UTF_CHECK_EQUAL( gateway.responseOf( task ) -> content(), "first" );
}

/**
 * @brief A request can be asked for its state on another thread at any time, also while it goes from one of its steps
 * to the next. Every wait in this file does that
 */

UTF_AUTO_TEST_CASE( RestBridge_ARequestCanBeAskedAtAnyTimeTests )
{
    using namespace bl;
    using namespace utest::restbridge;

    Gateway gateway;

    gateway.backend().onSend(
        [ & ]( SAA_in const block_t& message ) -> void
        {
            gateway.state().processIncomingMessage( messageFor( idOf( message ), metadataOf( 200 ) ) );
        }
        );

    for( std::size_t i = 0U; i < 300U; ++i )
    {
        const auto task = gateway.start();

        for( std::size_t j = 0U; j < 1000U; ++j )
        {
            ( void ) Gateway::isOver( task );
        }

        UTF_REQUIRE_EQUAL( Gateway::endOf( task ), 0 );
    }
}

#endif /* __UTEST_TESTRESTBRIDGETABLE_H_ */
