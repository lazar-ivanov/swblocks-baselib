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

#ifndef __UTEST_TESTRESTBRIDGEREQUESTS_H_
#define __UTEST_TESTRESTBRIDGEREQUESTS_H_

#include <baselib/rest/HttpServerBackendMessagingBridge.h>

#include <baselib/messaging/BackendProcessing.h>
#include <baselib/messaging/BackendProcessingBase.h>

#include <baselib/httpserver/Request.h>
#include <baselib/httpserver/ServerBackendProcessing.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/SimpleTaskControlToken.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TaskBase.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/Uuid.h>
#include <baselib/core/BaseIncludes.h>

#include <string>
#include <unordered_set>
#include <utility>

#include <utests/baselib/LocaleTestUtils.h>
#include <utests/baselib/RestBridgeTestUtils.h>
#include <utests/baselib/Utf.h>
#include <utests/baselib/UtfConcurrent.h>

/************************************************************************
 * WHAT THE GATEWAY SENDS TO A BACKEND, without a broker - findings 20 and 46 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-39 of
 * notes/plans/http2-full-review-implementation-plan.md
 */

namespace utest
{
    namespace restbridge
    {
        /**
         * @brief A messaging backend which says when it was asked to send a second message, keeps the last one, and
         * answers nothing
         */

        class RecordingBackend : public bl::messaging::BackendProcessingBase
        {
        protected:

            mutable bl::os::mutex                                               m_recordLock;
            std::string                                                         m_message;
            std::size_t                                                         m_count;
            utest::TestSignal                                                   m_hasTwo;

            RecordingBackend()
                :
                m_count( 0U )
            {
            }

        public:

            /**
             * @brief Waits, BOUNDED, until it was given two messages
             */

            bool waitForTwo()
            {
                return m_hasTwo.wait();
            }

            std::string message() const
            {
                BL_MUTEX_GUARD( m_recordLock );

                return m_message;
            }

            virtual auto createBackendProcessingTask(
                SAA_in                  const OperationId                       operationId,
                SAA_in                  const CommandId                         commandId,
                SAA_in                  const bl::uuid_t&                       sessionId,
                SAA_in                  const bl::uuid_t&                       chunkId,
                SAA_in_opt              const bl::uuid_t&                       sourcePeerId,
                SAA_in_opt              const bl::uuid_t&                       targetPeerId,
                SAA_in_opt              const bl::om::ObjPtr< bl::data::DataBlock >&  data
                )
                -> bl::om::ObjPtr< bl::tasks::Task > OVERRIDE
            {
                BL_UNUSED( operationId );
                BL_UNUSED( commandId );
                BL_UNUSED( sessionId );
                BL_UNUSED( chunkId );
                BL_UNUSED( sourcePeerId );
                BL_UNUSED( targetPeerId );

                const auto block = bl::om::ObjPtrCopyable< bl::data::DataBlock >::acquireRef( data.get() );

                return bl::tasks::SimpleTaskImpl::createInstance< bl::tasks::Task >(
                    [ this, block ]() -> void
                    {
                        BL_MUTEX_GUARD( m_recordLock );

                        m_message.assign( block -> begin(), block -> begin() + block -> size() );
                        ++m_count;

                        if( 2U == m_count )
                        {
                            m_hasTwo.signal();
                        }
                    }
                    );
            }
        };

        typedef bl::om::ObjectImpl< RecordingBackend >                          RecordingBackendImpl;

        /**
         * @brief What became of a request with this header: the message which the backend got, and the status and the
         * text of the failure
         */

        struct Outcome
        {
            std::string                                                         message;
            int                                                                 status;
            std::string                                                         failure;

            Outcome()
                :
                status( 0 )
            {
            }
        };

        inline auto createBridge( SAA_in bl::om::ObjPtr< bl::messaging::BackendProcessing >&& backend )
            -> bl::om::ObjPtr< bl::httpserver::ServerBackendProcessing >
        {
            using namespace bl;
            using namespace bl::tasks;

            std::unordered_set< std::string > tokenCookieNames;

            tokenCookieNames.emplace( "sid" );

            return rest::HttpServerBackendMessagingBridge::createInstance< httpserver::ServerBackendProcessing >(
                SimpleTaskControlTokenImpl::createInstance< TaskControlTokenRW >(),
                std::move( backend ),
                uuids::create()                                         /* sourcePeerId */,
                uuids::create()                                         /* targetPeerId */,
                data::datablocks_pool_type::createInstance(),
                std::move( tokenCookieNames ),
                false                                                   /* serverAuthenticationRequired */,
                std::string()                                           /* expectedSecurityId */,
                false                                                   /* logUnauthorizedMessages */,
                std::string( "cookies" )                                /* tokenTypeDefault */
                );
        }

        inline auto createRequest(
            SAA_in          const std::string&                                  name,
            SAA_in          const std::string&                                  value
            )
            -> bl::om::ObjPtr< bl::httpserver::Request >
        {
            bl::http::HeadersMap headers;

            headers.emplace( name, value );

            return bl::httpserver::Request::createInstance(
                std::string( "GET" ),
                std::string( "/page" ),
                std::move( headers )
                );
        }

        inline Outcome send(
            SAA_in          const std::string&                                  value,
            SAA_in_opt      const std::string&                                  name = "x-own"
            )
        {
            using namespace bl;
            using namespace bl::tasks;
            using namespace bl::messaging;

            Outcome outcome;

            const auto stub = om::lockDisposable( RecordingBackendImpl::createInstance() );

            const auto bridge = om::lockDisposable( createBridge( om::qi< BackendProcessing >( stub ) ) );

            const auto task = bridge -> getProcessingTask( createRequest( name, value ) );

            scheduleAndExecuteInParallel(
                [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepAll );

                    eq -> push_back( task );

                    /*
                     * A request which was sent waits for an answer, which nobody gives. One which was refused has
                     * failed. There is no event for the two together, so this is a loop
                     */

                    UTF_CHECK(
                        waitUntil(
                            [ & ]() -> bool
                            {
                                outcome.message = stub -> message();

                                return ! outcome.message.empty() || task -> isFailed();
                            }
                            )
                        );

                    task -> requestCancel();

                    eq -> wait( task );
                }
                );

            try
            {
                cpp::safeRethrowException( task -> exception() );
            }
            catch( HttpServerException& e )
            {
                outcome.status = e.httpStatusCode() ? *e.httpStatusCode() : 0;
                outcome.failure = e.what();
            }
            catch( SystemException& e )
            {
                UTF_CHECK( asio::error::operation_aborted == e.code() );
            }

            return outcome;
        }

        /**
         * @brief What a request ended with, or an empty text if it was cancelled while it waited for its answer
         */

        inline std::string otherEndOf( SAA_in const bl::om::ObjPtr< bl::tasks::Task >& task )
        {
            using namespace bl;

            const auto failure = task -> exception();

            if( ! failure )
            {
                return "the request succeeded";
            }

            return
                asio::error::operation_aborted == eh::errorCodeFromExceptionPtr( failure ) ?
                    std::string() : eh::diagnostic_information( failure );
        }

    } // restbridge

} // utest

/**
 * @brief A header which is not UTF-8 is answered with a 400 and goes to no backend, which could not read the message
 */

UTF_AUTO_TEST_CASE( RestBridge_AValueWhichIsNotUtf8Tests )
{
    using namespace utest::restbridge;

    for( const std::string value :
        {
            "plain", "", "caf\xC3\xA9", "\xC2\x80", "\xDF\xBF", "\xE0\xA0\x80", "\xED\x9F\xBF", "\xEE\x80\x80",
            "\xEF\xBF\xBF", "\xF0\x90\x80\x80", "\xF4\x8F\xBF\xBF a \xC3\xA9",
        } )
    {
        const auto outcome = send( value );

        UTF_CHECK_EQUAL( outcome.failure, std::string() );
        UTF_CHECK( std::string::npos != outcome.message.find( "\"x-own\"" ) );
        UTF_CHECK( std::string::npos != outcome.message.find( "\"" + value + "\"" ) );
    }

    for( const std::string value :
        {
            /*
             * An octet of Latin-1, one which only follows, and sequences which are cut short
             */

            "caf\xE9", "\x80", "\xBF", "\xC3", "\xC3 ", "\xE2\x82", "\xE2\x82 ", "\xF0\x9F\x98", "\xF0\x9F\x98 ",
            "\xE2 \x82",

            /*
             * Longer than they have to be, surrogates, and above U+10FFFF
             */

            "\xC0\xAF", "\xC1\xBF", "\xE0\x9F\xBF", "\xF0\x8F\xBF\xBF", "\xED\xA0\x80", "\xED\xBF\xBF",
            "\xF4\x90\x80\x80",
            "\xF5\x80\x80\x80", "\xFF", "\xC3\xA9\xE9",
        } )
    {
        const auto outcome = send( value );

        UTF_CHECK_EQUAL( outcome.status, 400 );
        UTF_CHECK_EQUAL( outcome.failure, "The value of header 'x-own' is not valid UTF-8" );
        UTF_CHECK_EQUAL( outcome.message, std::string() );
    }
}

/**
 * @brief The cookies with the caller's token reach the backend as they came, whatever the global locale takes for white
 * space
 */

UTF_AUTO_TEST_CASE( RestBridge_NoLocaleReachesTheTokenTests )
{
    using namespace utest::restbridge;

    /*
     * Under this one ',' is white space. The space around a cookie is dropped under every one
     */

    Outcome outcome;

    {
        const utest::ascii::GlobalLocaleGuard guard( utest::ascii::hostileLocale() );

        outcome = send( "a=1; sid=caf\xC3\xA9, ;b=2", "Cookie" );
    }

    UTF_CHECK_EQUAL( outcome.failure, std::string() );
    UTF_CHECK( std::string::npos != outcome.message.find( "\"data\":\"sid=caf\xC3\xA9,\"" ) );
}

/**
 * @brief Requests which are cancelled together do not share their failure. Each connection reports it on a thread of
 * its own, and writes into its error infos when it does so
 */

UTF_AUTO_TEST_CASE( RestBridge_EachCancelledRequestHasItsOwnFailureTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::restbridge;

    /*
     * Nothing shows from outside when a request begins to wait, which is a moment after its message was sent. One which
     * had not begun yet when the bridge was disposed fails in another way. Such a round says nothing, and the next one
     * leaves more time. What it ended with is kept, for a case in which no round is of use
     */

    std::string otherEnd( "no round was run" );

    for( long pauseInMilliseconds = 10L; ! otherEnd.empty() && pauseInMilliseconds < 10000L; pauseInMilliseconds *= 4L )
    {
        const auto stub = om::lockDisposable( RecordingBackendImpl::createInstance() );

        const auto bridge =
            om::lockDisposable( createBridge( om::qi< messaging::BackendProcessing >( stub ) ) );

        const auto first = bridge -> getProcessingTask( createRequest( "x-own", "1" ) );
        const auto second = bridge -> getProcessingTask( createRequest( "x-own", "2" ) );

        scheduleAndExecuteInParallel(
            [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
            {
                eq -> setOptions( ExecutionQueue::OptionKeepAll );

                eq -> push_back( first );
                eq -> push_back( second );

                /*
                 * One which fails before it was sent is told by what it ends with
                 */

                ( void ) stub -> waitForTwo();

                os::sleep( time::milliseconds( pauseInMilliseconds ) );

                om::qi< om::Disposable >( bridge ) -> dispose();

                eq -> wait( first );
                eq -> wait( second );
            }
            );

        otherEnd = otherEndOf( first ) + otherEndOf( second );

        if( otherEnd.empty() )
        {
            UTF_CHECK( first -> exception() != second -> exception() );
        }
    }

    UTF_CHECK_EQUAL( otherEnd, std::string() );
}

#endif /* __UTEST_TESTRESTBRIDGEREQUESTS_H_ */
