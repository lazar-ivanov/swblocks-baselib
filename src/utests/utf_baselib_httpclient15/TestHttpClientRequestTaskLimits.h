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

#ifndef __UTEST_TESTHTTPCLIENTREQUESTTASKLIMITS_H_
#define __UTEST_TESTHTTPCLIENTREQUESTTASKLIMITS_H_

#include <baselib/httpclient/ClientTypes.h>
#include <baselib/httpclient/HttpClientRequestTask.h>

#include <baselib/tasks/Task.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/ThreadPool.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <string>
#include <utility>

#include <utests/baselib/HeldIoThreads.h>
#include <utests/baselib/HttpClientRequestTaskTestUtils.h>
#include <utests/baselib/LogCollector.h>
#include <utests/baselib/Utf.h>

#include "TestHttpClientRequestTaskLife.h"

/************************************************************************
 * A limit below a millisecond is one, and a failure behind the first one is not lost - points 21 and 15 of
 * notes/plans/issues/http2-branch-review-2026-12-31-record.md, CS-46 of
 * notes/plans/http2-branch-review-implementation-plan.md
 */

namespace utest
{
    namespace requesttasklimits
    {
        using namespace utest::requesttask;

        using bl::httpclient::BodyReadResult;
        using bl::httpclient::BodySource;

        inline auto sourceFailure() -> std::string
        {
            return "The source of the case cannot be read";
        }

        /**
         * @brief A body source which throws when it is read
         */

        template
        <
            typename E = void
        >
        class ThrowingSourceT : public BodySource
        {
            BL_CTR_DEFAULT( ThrowingSourceT, protected )
            BL_DECLARE_OBJECT_IMPL_ONEIFACE( ThrowingSourceT, BodySource )

        public:

            virtual auto read( SAA_inout bl::data::DataBlock& target ) -> BodyReadResult OVERRIDE
            {
                BL_UNUSED( target );

                BL_THROW(
                    bl::UnexpectedException(),
                    BL_MSG()
                        << sourceFailure()
                    );
            }

            virtual bool canRewind() const NOEXCEPT OVERRIDE
            {
                return true;
            }

            virtual void rewind() OVERRIDE
            {
            }
        };

        typedef bl::om::ObjectImpl< ThrowingSourceT<> >                         ThrowingSource;

    } // requesttasklimits

} // utest

/**
 * @brief The pool never answers, so nothing but the limit ends the request
 */

UTF_AUTO_TEST_CASE( HttpClientRequestTask_ATimeoutBelowAMillisecondTests )
{
    using namespace bl;
    using namespace utest::requesttasklife;

    for( const long microseconds : { 1L, 500L, 999L, 1000L } )
    {
        UTF_MESSAGE( BL_MSG() << "A total timeout of " << microseconds << " microseconds" );

        const auto pool = makePool( makeConnection() );

        pool -> holdTheAnswer();

        const auto lifeTask = LifeTask::createInstance( pool, configOf( time::microseconds( microseconds ) ) );

        runTask(
            om::qi< tasks::Task >( lifeTask ),
            [ & ]() -> void
            {
                lifeTask -> waitUntilCompleted();
            }
            );

        chkFailedWith( lifeTask, "has timed out" );

        if( pool -> isAcquired() )
        {
            /*
             * The answer keeps the request alive until it is given
             */

            pool -> answerNow();

            UTF_REQUIRE( pool -> waitForRelease() );
        }
    }
}

/**
 * @brief The connection asks for more of the upload and then ends, and the source throws. The request fails with what
 * the connection says, so the log is the only place for the other failure
 */

UTF_AUTO_TEST_CASE( HttpClientRequestTask_ALaterFailureIsLoggedTests )
{
    using namespace bl;
    using namespace utest::requesttasklimits;

    for( const bool isAlone : { false, true } )
    {
        const auto connection = ProbeConnection::createInstance(
            NegotiatedProtocol::fromAlpn( "h2" ),
            false /* isSubmitRefused */
            );

        const auto pool = ProbePool::createInstance(
            om::qi< ClientConnection >( connection ),
            true /* isAnswered */
            );

        auto request = makeRequest( "PUT" );

        request.bodySource(
            om::ObjPtrCopyable< BodySource >( ThrowingSource::createInstance< BodySource >() )
            );

        const auto task = om::qi< tasks::Task >(
            httpclient::HttpClientRequestTaskImpl::createInstance(
                std::move( request ),
                makeKey(),
                om::qi< ConnectionPool >( pool )
                )
            );

        const utest::LogCollector log;

        runTask(
            task,
            [ & ]() -> void
            {
                connection -> waitFor( "submit" );

                /*
                 * So both events are in the mailbox before either is looked at
                 */

                utest::heldiothreads::HeldThreads held( ThreadPoolId::GeneralPurpose, 0U /* toLeave */ );

                UTF_REQUIRE( held.isHeld() );

                connection -> deliverBodyWanted( 1024U );

                if( ! isAlone )
                {
                    connection -> publishState( ConnectionState::Closed );
                    connection -> deliverClosed( asio::error::connection_reset, true /* isRetryable */ );
                }
            }
            );

        if( isAlone )
        {
            connection -> deliverClosed( asio::error::operation_aborted );
        }

        UTF_REQUIRE( task -> isFailed() );

        const bool isInTheException = messageOf( task ) == sourceFailure();

        UTF_CHECK_EQUAL( isInTheException, isAlone );

        if( ! isAlone )
        {
            UTF_CHECK_EQUAL( log.levelOf( "has failed again" ), Logging::LL_DEBUG );
            UTF_CHECK( log.has( sourceFailure() ) );
            UTF_CHECK( log.has( "UnexpectedException" ) );
        }
    }
}

#endif /* __UTEST_TESTHTTPCLIENTREQUESTTASKLIMITS_H_ */
