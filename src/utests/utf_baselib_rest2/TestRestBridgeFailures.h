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

#ifndef __UTEST_TESTRESTBRIDGEFAILURES_H_
#define __UTEST_TESTRESTBRIDGEFAILURES_H_

#include <baselib/rest/HttpServerBackendMessagingBridge.h>

#include <baselib/messaging/BackendProcessing.h>
#include <baselib/messaging/MessagingUtils.h>

#include <baselib/data/models/JsonMessaging.h>
#include <baselib/data/DataBlock.h>
#include <baselib/data/DataModelObject.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/Uuid.h>
#include <baselib/core/BaseIncludes.h>

#include <string>
#include <unordered_set>

#include <utests/baselib/LogCollector.h>
#include <utests/baselib/RestBridgeTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * WHAT THE GATEWAY SAYS OF A FAILURE: what it logs of a message which it refuses, and why a request has ended - points
 * 32 and 36 of notes/plans/issues/http2-branch-review-2026-12-31-record.md, CS-47 of
 * notes/plans/http2-branch-review-implementation-plan.md
 */

namespace utest
{
    namespace restbridge
    {
        /**
         * @brief A state which takes a message only from a server it knows, and logs the others
         */

        class StrictState : public BridgeTypes::state_t
        {
        protected:

            typedef BridgeTypes::state_t                                        base_type;

            explicit StrictState( SAA_in bl::om::ObjPtr< bl::messaging::BackendProcessing >&& messagingBackend )
                :
                base_type(
                    nullptr                                                     /* controlToken */,
                    BL_PARAM_FWD( messagingBackend ),
                    bl::uuids::create()                                         /* sourcePeerId */,
                    bl::uuids::create()                                         /* targetPeerId */,
                    bl::data::datablocks_pool_type::createInstance(),
                    std::unordered_set< std::string >()                         /* tokenCookieNames */,
                    std::string()                                               /* tokenTypeDefault */,
                    std::string()                                               /* tokenDataDefault */,
                    bl::time::seconds( 60 )                                     /* requestTimeout */,
                    true                                                        /* serverAuthenticationRequired */,
                    std::string( "the-server" )                                 /* expectedSecurityId */,
                    true                                                        /* logUnauthorizedMessages */
                    )
            {
            }
        };

        typedef bl::om::ObjectImpl< StrictState >                               StrictStateImpl;

        /**
         * @brief A message with this protocol part, as it is given
         */

        inline auto messageWith( SAA_in const std::string& protocol ) -> block_t
        {
            const auto block = bl::data::DataBlock::createInstance();

            block -> reset();
            block -> write( "the body", 8U );
            block -> setOffset1( block -> size() );
            block -> write( protocol.data(), protocol.size() );

            return block_t( block );
        }

        inline auto failureOf( SAA_in const task_ptr_t& task ) -> std::string
        {
            if( ! task -> exception() )
            {
                return "no failure";
            }

            try
            {
                bl::cpp::safeRethrowException( task -> exception() );
            }
            catch( std::exception& e )
            {
                return e.what();
            }

            return "nothing";
        }

    } // restbridge

} // utest

/**
 * @brief The log says who has sent a message which is refused, and has nothing in it which may be a credential. Anybody
 * can send one, with properties which the data model does not know
 */

UTF_AUTO_TEST_CASE( RestBridge_ARejectedReplyIsLoggedWithoutCookiesTests )
{
    using namespace bl;
    using namespace utest::restbridge;

    const auto backend = ScriptedMessagingBackendImpl::createInstance();

    const auto state = om::lockDisposable(
        StrictStateImpl::createInstance( om::qi< messaging::BackendProcessing >( backend ) )
        );

    const auto conversationId = uuids::uuid2string( uuids::create() );
    const auto messageId = uuids::uuid2string( uuids::create() );
    const auto sourcePeerId = uuids::uuid2string( uuids::create() );
    const auto targetPeerId = uuids::uuid2string( uuids::create() );

    const auto head =
        "{ \"messageType\": \"AsyncRpcDispatch\", \"messageId\": \"" + messageId + "\", \"conversationId\": \"" +
        conversationId + "\", \"sourcePeerId\": \"" + sourcePeerId + "\", \"targetPeerId\": \"" + targetPeerId + "\"";

    const std::string token(
        "\"authenticationToken\": { \"type\": \"SECRET-TYPE\", \"data\": \"SECRET-TOKEN\", "
        "\"refresh\": \"SECRET-REFRESH\" }"
        );

    const std::string reply(
        ", \"passThroughUserData\": { \"httpResponseMetadata\": { \"httpStatusCode\": 200, "
        "\"contentType\": \"text/plain\", \"headers\": { \"Set-Cookie\": \"SECRET-COOKIE\" } } }"
        );

    const std::string request(
        ", \"passThroughUserData\": { \"httpRequestMetadata\": { \"method\": \"GET\", \"urlPath\": \"/SECRET-PATH\", "
        "\"headers\": { \"Cookie\": \"SECRET-COOKIE\", \"Authorization\": \"SECRET-AUTHORIZATION\" } } }"
        );

    struct Row
    {
        std::string                                                             protocol;
        std::string                                                             reason;
        std::string                                                             sid;
    };

    const std::string isNobody( "Unauthenticated message received from peer" );
    const std::string isSomebodyElse( "but not match the expected security id" );

    const Row rows[] =
    {
        { head + reply + " }", isNobody, "" },
        { head + request + " }", isNobody, "" },

        /*
         * Without any pass-through data
         */

        { head + " }", isNobody, "" },

        {
            head + reply + ", \"second\": \"SECRET-TOP\", "
                "\"principalIdentityInfo\": { \"session\": \"SECRET-IDENTITY\", " + token + " } }",
            isNobody,
            ""
        },
        {
            head + reply + ", \"second\": \"SECRET-TOP\", "
                "\"principalIdentityInfo\": { \"session\": \"SECRET-IDENTITY\", "
                "\"securityPrincipal\": { \"sid\": \"another-server\", \"email\": \"SECRET-EMAIL\", "
                "\"cookie\": \"SECRET-PRINCIPAL\" } } }",
            isSomebodyElse,
            "another-server"
        },
    };

    for( const auto& row : rows )
    {
        const auto message = messageWith( row.protocol );

        const utest::LogCollector log;

        state -> processIncomingMessage( message );

        UTF_CHECK( log.has( row.reason ) );
        UTF_CHECK( log.has( "without what may be secret" ) );

        for( const auto& shown : { conversationId, messageId, sourcePeerId, targetPeerId, row.sid } )
        {
            UTF_CHECK( log.has( shown ) );
        }

        if( log.has( "SECRET" ) )
        {
            UTF_ERROR_MESSAGE( "The log has a credential: " + log.text() );
        }

        /*
         * What is logged is another message than this one
         */

        UTF_CHECK_EQUAL( std::string( message -> begin() + message -> offset1(), message -> end() ), row.protocol );
    }
}

/**
 * @brief A request whose time is over says so, and is told from one which was cancelled. Both are answered with a 504
 */

UTF_AUTO_TEST_CASE( RestBridge_TheTimeLimitSaysSoTests )
{
    using namespace bl;
    using namespace utest::restbridge;

    const auto endOf = []( SAA_in const bool isLate ) -> task_ptr_t
    {
        Gateway gateway;

        const auto task = gateway.start();
        const auto id = StateProbe::idOfTask( task );

        UTF_REQUIRE( waitUntil( [ & ]() -> bool { return gateway.state().isRegistered( id ); } ) );

        if( isLate )
        {
            gateway.state().setBack( id, StateProbe::requestTimeout() + time::seconds( 1 ) );

            ( void ) gateway.state().onTimer();
        }
        else
        {
            gateway.state().dispose();
        }

        UTF_CHECK_EQUAL( Gateway::endOf( task ), -1 );

        return task;
    };

    const auto late = endOf( true /* isLate */ );

    /*
     * The text of the code stands behind it, which is the platform's
     */

    UTF_CHECK_EQUAL( failureOf( late ).find( "The backend did not answer within 00:01:00" ), 0U );
    UTF_CHECK( asio::error::timed_out == eh::errorCodeFromExceptionPtr( late -> exception() ) );

    const auto cancelled = endOf( false /* isLate */ );

    UTF_CHECK( asio::error::operation_aborted == eh::errorCodeFromExceptionPtr( cancelled -> exception() ) );
}

#endif /* __UTEST_TESTRESTBRIDGEFAILURES_H_ */
