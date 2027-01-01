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

#ifndef __UTEST_TESTCONNECTIONPOOLLIMITS_H_
#define __UTEST_TESTCONNECTIONPOOLLIMITS_H_

#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/ConnectionPool.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <memory>

#include <utests/baselib/Utf.h>

/************************************************************************
 * What the pool takes for a limit - points 21 and 25 of
 * notes/plans/issues/http2-branch-review-2026-12-31-record.md, CS-46 of
 * notes/plans/http2-branch-review-implementation-plan.md
 *
 * The harness is TestConnectionPool.h's, which this module's Main.cpp includes ahead of this file
 */

/**
 * @brief A request waits for a connection which never becomes usable, for less than a millisecond
 */

UTF_AUTO_TEST_CASE( H2Pool_ATimeoutBelowAMillisecondTests )
{
    using namespace bl;
    using namespace utest::connpool;

    const auto factory = std::make_shared< StubFactory >();
    const auto answers = std::make_shared< Answers >();

    factory -> initialState = httpclient::ConnectionState::Ready;
    factory -> initialFreeSlots = 0U;

    const auto pool = pool_impl_t::createInstance( factoryOf( factory ), httpclient::ConnectionPoolPolicy() );

    const PoolGuard guard( pool );

    auto request = makeRequest( true /* isReplayable */ );

    request.totalTimeout( time::microseconds( 500 ) );

    acquireInto( pool, makeKey(), request, answers, 0U );

    UTF_REQUIRE( answers -> waitFor( 1U ) );

    const auto records = answers -> records();

    UTF_CHECK( nullptr == records[ 0U ].connection );
    UTF_REQUIRE( records[ 0U ].exception );
    UTF_CHECK_THROW( cpp::safeRethrowException( records[ 0U ].exception ), TimeoutException );
    UTF_CHECK_EQUAL( pool -> waiterCount(), 0U );
}

/**
 * @brief A zero does not mean "no limit", and the pool refuses it
 */

UTF_AUTO_TEST_CASE( H2Pool_AZeroAmongTheLimitsIsRefusedTests )
{
    using namespace bl;
    using namespace utest::connpool;

    const auto make = []( SAA_in const httpclient::ConnectionPoolPolicy& policy ) -> void
    {
        const auto pool =
            pool_impl_t::createInstance( factoryOf( std::make_shared< StubFactory >() ), policy );

        const PoolGuard guard( pool );
    };

    typedef cpp::ScalarTypeIniter< std::size_t > httpclient::ConnectionPoolPolicy::* limit_t;

    const limit_t limits[] =
    {
        &httpclient::ConnectionPoolPolicy::maxConnectionsPerKey,
        &httpclient::ConnectionPoolPolicy::maxConnectionsPerKeyHttp11,
        &httpclient::ConnectionPoolPolicy::maxTotalConnections,
        &httpclient::ConnectionPoolPolicy::maxStreamsPerConnection,
    };

    for( const auto& limit : limits )
    {
        httpclient::ConnectionPoolPolicy policy;

        policy.*limit = 1U;

        UTF_CHECK_NO_THROW( make( policy ) );

        policy.*limit = 0U;

        UTF_CHECK_THROW( make( policy ), ArgumentException );
    }
}

#endif /* __UTEST_TESTCONNECTIONPOOLLIMITS_H_ */
