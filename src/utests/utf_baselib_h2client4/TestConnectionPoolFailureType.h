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

#ifndef __UTEST_TESTCONNECTIONPOOLFAILURETYPE_H_
#define __UTEST_TESTCONNECTIONPOOLFAILURETYPE_H_

#include <baselib/httpclient/ConnectionPool.h>
#include <baselib/httpclient/ClientConnection.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <memory>
#include <string>

#include <utests/baselib/Utf.h>

namespace utest
{
    namespace connpoolfailuretype
    {
        /**
         * @brief Checks that the one answer is an HttpException with this in its message
         */

        inline void chkHttpFailure(
            SAA_in          const utest::connpool::Answers&                     answers,
            SAA_in          const std::size_t                                   position,
            SAA_in          const std::string&                                  text
            )
        {
            const auto records = answers.records();

            UTF_REQUIRE_EQUAL( records.size(), position + 1U );
            UTF_REQUIRE( nullptr == records[ position ].connection );
            UTF_REQUIRE( nullptr != records[ position ].exception );

            try
            {
                bl::cpp::safeRethrowException( records[ position ].exception );
            }
            catch( bl::HttpException& e )
            {
                UTF_CHECK( std::string::npos != std::string( e.what() ).find( text ) );
            }
        }

    } // connpoolfailuretype

} // utest

/**
 * @brief A server which takes a connection and drops it before it has carried a request is a failure of the
 * network, and the requests which waited for the connection are told so: with an HttpException, as is a request
 * which the connection had already taken, and not with the UnexpectedException of a failure which nobody expects.
 * A caller can then make such a request again without repeating every failure
 *
 * The connection has no failure of its own in any of these but the last two, where the request is told of it. One
 * which its own deadline has ended has the code of a cancel. Who waits for it has cancelled nothing, and is told of a
 * timeout
 */

UTF_AUTO_TEST_CASE( H2Pool_ADroppedConnectionIsAnHttpFailureTests )
{
    using namespace bl;
    using namespace utest::connpool;
    using namespace utest::connpoolfailuretype;

    httpclient::ConnectionPoolPolicy policy;

    policy.maxRetriesPerRequest = 0U;
    policy.maxTotalConnections = 1U;

    /*
     * The connection is closed, or is about to be, before the pool has seen it ready
     */

    for( const auto state : { httpclient::ConnectionState::Closed, httpclient::ConnectionState::Draining } )
    {
        const auto factory = std::make_shared< StubFactory >();
        const auto answers = std::make_shared< Answers >();

        factory -> initialState = state;

        const auto pool = pool_impl_t::createInstance( factoryOf( factory ), policy );

        const PoolGuard guard( pool );

        acquireInto( pool, makeKey(), makeRequest( false /* isReplayable */ ), answers, 0U );

        UTF_REQUIRE( answers -> waitFor( 1U ) );

        chkHttpFailure( *answers, 0U, "was closed before it could carry a request" );

        pool -> dispose();
    }

    /*
     * The task of the connection ends without a failure, and there is no connection to show for it
     */

    {
        const auto factory = std::make_shared< StubFactory >();
        const auto answers = std::make_shared< Answers >();

        const auto pool = pool_impl_t::createInstance( factoryOf( factory ), policy );

        const PoolGuard guard( pool );

        acquireInto( pool, makeKey(), makeRequest( false /* isReplayable */ ), answers, 0U );

        factory -> controlAt( 0U ) -> complete();

        UTF_REQUIRE( answers -> waitFor( 1U ) );

        chkHttpFailure( *answers, 0U, "ended before it could carry a request" );

        pool -> dispose();
    }

    /*
     * The connection becomes unusable under the one request which it has taken, with another one waiting for it
     */

    {
        const auto factory = std::make_shared< StubFactory >();
        const auto answers = std::make_shared< Answers >();

        const auto pool = pool_impl_t::createInstance( factoryOf( factory ), policy );

        const PoolGuard guard( pool );

        acquireInto( pool, makeKey(), makeRequest( true /* isReplayable */ ), answers, 0U );

        UTF_REQUIRE( answers -> waitFor( 1U ) );

        acquireInto( pool, makeKey(), makeRequest( false /* isReplayable */ ), answers, 1U );

        UTF_REQUIRE_EQUAL( pool -> waiterCount(), 1U );

        pool -> releaseStream(
            om::qi< httpclient::ClientConnection >( factory -> taskAt( 0U ) ),
            1U,
            httpclient::RequestOutcome::ConnectionUnusable
            );

        UTF_REQUIRE( answers -> waitFor( 2U ) );

        chkHttpFailure( *answers, 1U, "became unusable before a request completed on it" );

        pool -> dispose();
    }

    /*
     * The task of the connection fails: since the server sends what it may not, and since a deadline has cancelled it
     */

    const auto timeout = std::make_exception_ptr( BL_EXCEPTION( TimeoutException(), "It took too long" ) );

    for( const bool isOutOfTime : { false, true } )
    {
        const auto factory = std::make_shared< StubFactory >();
        const auto answers = std::make_shared< Answers >();

        const auto pool = pool_impl_t::createInstance( factoryOf( factory ), policy );

        const PoolGuard guard( pool );

        acquireInto( pool, makeKey(), makeRequest( false /* isReplayable */ ), answers, 0U );

        const auto control = factory -> controlAt( 0U );

        UTF_REQUIRE( control -> waitForScheduled() );

        /*
         * Built ahead of the call, as every exception which goes to another thread ( onScheduled( ) )
         */

        const auto cause = isOutOfTime ?
            std::make_exception_ptr(
                SystemException::create( asio::error::operation_aborted, BL_SYSTEM_ERROR_DEFAULT_MSG )
                    << eh::errinfo_nested_exception_ptr( timeout )
                ) :
            std::make_exception_ptr( BL_EXCEPTION( HttpException(), "The server sends what it may not" ) );

        control -> fail( cause );

        UTF_REQUIRE( answers -> waitFor( 1U ) );

        if( isOutOfTime )
        {
            const auto failure = answers -> records()[ 0U ].exception;

            UTF_REQUIRE( failure );

            UTF_CHECK_THROW_MESSAGE(
                cpp::safeRethrowException( failure ),
                TimeoutException,
                "ran out of time before it could carry a request"
                );

            UTF_CHECK_EQUAL( eh::errorCodeFromExceptionPtr( failure ), eh::error_code() );

            UTF_CHECK( std::string::npos != eh::diagnostic_information( failure ).find( "It took too long" ) );
        }
        else
        {
            chkHttpFailure( *answers, 0U, "The server sends what it may not" );
        }

        pool -> dispose();
    }
}

#endif /* __UTEST_TESTCONNECTIONPOOLFAILURETYPE_H_ */
