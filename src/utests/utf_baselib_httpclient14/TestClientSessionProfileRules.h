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
#ifndef __UTEST_TESTCLIENTSESSIONPROFILERULES_H_
#define __UTEST_TESTCLIENTSESSIONPROFILERULES_H_

#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/HeaderProfile.h>

#include <baselib/http2/Http2Profile.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <string>

#include <utests/baselib/Utf.h>

#include "TestClientSessionRequestFields.h"
#include "TestClientSessionRequestLife.h"

/**
 * @brief A session takes no profile of a program's which breaks the rules, neither with its configuration nor later,
 * and keeps the one which it has - finding 31 of notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-34 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * An 'authorization' default would go to every origin, the target of a redirect included. Each rule has its row in
 * HeaderProfileRules_EveryRuleTests and in Session_AClientProfileIsCheckedWholeTests
 */

UTF_AUTO_TEST_CASE( ClientSession_ACodeBuiltHeaderProfileIsCheckedTests )
{
    using namespace bl;
    using namespace utest::sessionlife;

    const auto good = profileOf( { profileHeader( "x-profile", "good" ) } );

    const auto bad = profileOf(
        {
            profileHeader( "x-profile", "bad" ),
            profileHeader( "Authorization", "Basic YTpi" ),
        }
        );

    {
        httpclient::ClientSessionConfig config;

        config.headerProfile = bad;

        UTF_CHECK_THROW( PlainSessionImpl::createInstance( std::move( config ) ), ArgumentException );
    }

    {
        httpclient::ClientSessionConfig config;

        config.http2Config.profile.pseudoHeaderOrder.push_back( http2::Http2PseudoHeader::Method );

        UTF_CHECK_THROW( PlainSessionImpl::createInstance( std::move( config ) ), UnexpectedException );
    }

    httpclient::ClientSessionConfig config;

    config.headerProfile = good;

    const auto session = PlainSessionImpl::createInstance( std::move( config ) );

    UTF_CHECK_THROW( session -> profile( bad ), ArgumentException );

    Http1Peer peer( { ok() } );

    const auto failure = runOnce( session -> createRequestTask( requestTo( peer, "/" ) ) );

    session -> dispose();

    UTF_CHECK_EQUAL( failure, std::string() );
    UTF_REQUIRE_EQUAL( peer.received().size(), 1U );

    chkValues( peer.received()[ 0U ].all( "x-profile" ), { "good" } );
    chkValues( peer.received()[ 0U ].all( "authorization" ), {} );
}

#endif /* __UTEST_TESTCLIENTSESSIONPROFILERULES_H_ */
