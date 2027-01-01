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

#ifndef __UTEST_TESTCLIENTSESSIONSILENTCONNECTION_H_
#define __UTEST_TESTCLIENTSESSIONSILENTCONNECTION_H_

#include <baselib/httpclient/ClientSession.h>

#include <baselib/http2/Http2Profile.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TcpStrandedStreams.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/Uri.h>
#include <baselib/core/BaseIncludes.h>

#include <functional>
#include <string>
#include <vector>

#include <utests/baselib/Http2DirectedPeer.h>
#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * A session whose HTTP/2 connection goes silent - finding 2 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-28 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * The driver's part has its cases in utf_baselib_h2client19. This is about all of it together: the
 * request task's timeout, the driver's check, and the pool, which has to open another connection
 */

namespace utest
{
    namespace sessionsilent
    {
        typedef bl::httpclient::ClientSessionImplT< bl::tasks::TcpSocketAsyncStrandedBase >
            PlainSessionImpl;

        /**
         * @brief Runs one GET with a total timeout of a second, and says whether it was answered
         */

        inline bool isServed(
            SAA_in          const bl::om::ObjPtr< PlainSessionImpl >&           session,
            SAA_in          const bl::os::port_t                                port,
            SAA_in          const std::string&                                  path,
            SAA_in_opt      const bl::cpp::void_callback_t&                     whileItRuns = bl::cpp::void_callback_t()
            )
        {
            using namespace bl;
            using namespace bl::tasks;

            httpclient::ClientRequest request;

            request.method( "GET" );
            request.url(
                net::Uri::parse( "http://127.0.0.1:" + utils::lexical_cast< std::string >( port ) + path )
                );
            request.totalTimeout( time::seconds( 1 ) );

            const auto requestTask = session -> createRequestTask( request );
            const auto task = om::qi< Task >( requestTask );

            scheduleAndExecuteInParallel(
                [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepAll );

                    eq -> push_back( task );

                    if( whileItRuns )
                    {
                        whileItRuns();
                    }

                    eq -> wait( task );
                }
                );

            return ! task -> isFailed() && 200U == requestTask -> response().status();
        }

    } // sessionsilent

} // utest

/**
 * @brief The server's first connection goes silent after one answer. The request which is on it then times out,
 * and the ones after it are served over another connection, whether the driver sends a PING or gives up at once
 */

UTF_AUTO_TEST_CASE( ClientSession_ASilentConnectionIsReplacedTests )
{
    using namespace bl;
    using namespace utest::h2driver;
    using namespace utest::sessionsilent;

    for( const auto check : { http2::LivenessCheck::CountingPing, http2::LivenessCheck::NoPing } )
    {
        UTF_MESSAGE( BL_MSG() << "The profile's check is " << static_cast< unsigned >( check ) );

        DirectedPeer silent;

        httpclient::ClientSessionConfig config;

        config.connectionConfig = cleartextHttp2Config();
        config.http2Config.keepAlivePingReplyTimeout = time::milliseconds( 300 );
        config.http2Config.profile.livenessCheck = check;

        const auto session = PlainSessionImpl::createInstance( std::move( config ) );

        UTF_REQUIRE(
            isServed(
                session,
                silent.port(),
                "/1",
                [ &silent ]() -> void
                {
                    UTF_REQUIRE( silent.waitForRequests( 1U ) );

                    silent.answerPings( false );
                    silent.answer( 1U );
                }
                )
            );

        /*
         * Whoever connects from here on comes to this one
         */

        DirectedPeer::Options options;

        options.port = silent.port();
        options.isAnswering = true;

        DirectedPeer next( options );

        UTF_CHECK( ! isServed( session, silent.port(), "/2" ) );

        UTF_CHECK( isServed( session, silent.port(), "/3" ) );
        UTF_CHECK( isServed( session, silent.port(), "/4" ) );
        UTF_CHECK( isServed( session, silent.port(), "/5" ) );

        UTF_CHECK_EQUAL( silent.seen().requests.size(), 2U );
        UTF_CHECK_EQUAL( next.seen().requests.size(), 3U );

        UTF_CHECK_EQUAL( silent.failure(), std::string() );
        UTF_CHECK_EQUAL( next.failure(), std::string() );
    }
}

#endif /* __UTEST_TESTCLIENTSESSIONSILENTCONNECTION_H_ */
