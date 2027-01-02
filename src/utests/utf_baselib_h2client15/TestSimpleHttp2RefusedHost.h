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

#ifndef __UTEST_TESTSIMPLEHTTP2REFUSEDHOST_H_
#define __UTEST_TESTSIMPLEHTTP2REFUSEDHOST_H_

#include <baselib/httpclient/SimpleHttp2Task.h>

#include <baselib/tasks/Task.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <string>

#include <utests/baselib/FailureTestUtils.h>
#include <utests/baselib/SimpleHttp2TestUtils.h>
#include <utests/baselib/Utf.h>

#include "TestSimpleHttp2Task.h"

/************************************************************************
 * A host which is refused can be anything, a password included, so no message and no error info shows it - point 31 of
 * notes/plans/issues/http2-branch-review-2026-12-31-record.md, CS-48 of
 * notes/plans/http2-branch-review-implementation-plan.md
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_ARefusedHostStaysOutTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::facade;

    const auto chkStaysOut = []( SAA_in const std::exception_ptr& failure ) -> void
    {
        UTF_REQUIRE( failure );

        const auto what = eh::diagnostic_information( failure );

        if( std::string::npos != what.find( "THE-PASSWORD" ) )
        {
            UTF_ERROR_MESSAGE( "The failure shows the host: " + what );
        }

        UTF_CHECK( std::string::npos != what.find( "[REFUSED]" ) );
    };

    for( const bool isSecureMode : { true, false } )
    {
        for( const bool isTimedOutAtOnce : { false, true } )
        {
            const auto taskImpl = SimpleHttp2GetTaskImpl::createInstance(
                std::string( "user:THE-PASSWORD@example.com" ),
                static_cast< unsigned short >( 80U ),
                "/p"
                );

            taskImpl -> isSecureMode( isSecureMode );

            if( isTimedOutAtOnce )
            {
                taskImpl -> setTimeout( time::milliseconds( 0 ) );
            }

            const auto task = om::qi< Task >( taskImpl );

            runTask( task );

            UTF_REQUIRE( task -> isFailed() );

            /*
             * The refusal comes first, whatever the timeout
             */

            UTF_CHECK_THROW( cpp::safeRethrowException( task -> exception() ), ArgumentException );

            chkStaysOut( task -> exception() );

            try
            {
                taskImpl -> throwHttpException();

                UTF_FAIL( "throwHttpException( ) must throw" );
            }
            catch( HttpException& )
            {
                chkStaysOut( std::current_exception() );
            }
        }
    }

    /*
     * The controls: a host which is accepted stays in, also where the path is refused, since in secure mode nothing
     * else says then which request it was, and where the time is over at once. No request is made for these either
     */

    const auto urlInTheFailure = [](
        SAA_in          const std::string&                                      path,
        SAA_in          const bool                                              isSecureMode,
        SAA_in          const time::time_duration&                              timeout
        )
        -> std::string
    {
        const auto taskImpl = SimpleHttp2GetTaskImpl::createInstance(
            std::string( "example.com" ),
            static_cast< unsigned short >( 80U ),
            path
            );

        taskImpl -> isSecureMode( isSecureMode );
        taskImpl -> setTimeout( timeout );

        const auto task = om::qi< Task >( taskImpl );

        runTask( task );

        UTF_REQUIRE( task -> isFailed() );

        try
        {
            cpp::safeRethrowException( task -> exception() );
        }
        catch( eh::exception& e )
        {
            const auto* const url = eh::get_error_info< eh::errinfo_http_url >( e );

            if( url )
            {
                return *url;
            }
        }

        utest::logFailure( task -> exception() );

        return std::string();
    };

    const time::time_duration minute( time::seconds( 60 ) );
    const time::time_duration none( time::seconds( 0 ) );

    UTF_CHECK_EQUAL( urlInTheFailure( "/a b", false /* isSecureMode */, minute ), "http://example.com:80/a b" );
    UTF_CHECK_EQUAL( urlInTheFailure( "/a b", true /* isSecureMode */, minute ), "http://example.com:80[REDACTED]" );
    UTF_CHECK_EQUAL( urlInTheFailure( "/p", false /* isSecureMode */, none ), "http://example.com:80/p" );
}

#endif /* __UTEST_TESTSIMPLEHTTP2REFUSEDHOST_H_ */
