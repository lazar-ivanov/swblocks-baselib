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

#ifndef __UTEST_TESTSESSIONTRAILINGDOT_H_
#define __UTEST_TESTSESSIONTRAILINGDOT_H_

#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/impersonation/BrowserProfiles.h>

#include <baselib/core/Uri.h>
#include <baselib/core/BaseIncludes.h>

#include <string>
#include <vector>

#include <utests/baselib/HttpClientSessionTlsTestUtils.h>
#include <utests/baselib/ProfileVectorTestUtils.h>
#include <utests/baselib/TlsWirePeer.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * A host which is written in full, with a dot at the end - finding 16 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-29 of
 * notes/plans/http2-full-review-implementation-plan.md
 */

/**
 * @brief https://localhost./ is served by the server whose certificate is for localhost. The name it is
 * told is the one without the dot, but under a browser profile, where it is as it was written. The request
 * itself says the host as it was written, with a profile or without one
 */

UTF_AUTO_TEST_CASE( ClientSession_ATrailingDotIsServedTests )
{
    using namespace bl;
    using namespace utest;

    {
        asio::io_service ioService;
        asio::ip::tcp::resolver resolver( ioService );

        eh::error_code ec;

        ( void ) resolver.resolve( "localhost.", "443", ec );

        UTF_SKIP_UNLESS( ! ec, "the resolver of this host does not know 'localhost.': " << ec.message() );
    }

    for( const auto isUnderAProfile : { false, true } )
    {
        UTF_MESSAGE( std::string( "The session has " ) + ( isUnderAProfile ? "Chrome's profile" : "no profile" ) );

        sessionprofile::WirePeer peer( std::vector< std::string >{ "h2", "http/1.1" } );

        httpclient::ClientSessionConfig config;

        config.isStrictContentEncoding = true;

        const auto session = sessiontls::makeSession( config );

        BL_SCOPE_EXIT_WARN_ON_FAILURE(
            {
                session -> dispose();
            },
            "ClientSession_ATrailingDotIsServedTests"
            );

        if( isUnderAProfile )
        {
            session -> profile( httpclient::impersonation::BrowserProfiles::get( "chrome" ) );
        }

        httpclient::ClientRequest request;

        request.method( "GET" );
        request.url(
            net::Uri::parse( "https://localhost.:" + utils::lexical_cast< std::string >( peer.port() ) + "/" )
            );

        const auto task = sessiontls::runRequest( session, request );

        UTF_CHECK_EQUAL( task -> response().status(), 200U );

        const auto connections = peer.connections();

        UTF_REQUIRE_EQUAL( connections.size(), 1U );
        UTF_CHECK_EQUAL( connections[ 0U ].serverName, std::string( isUnderAProfile ? "localhost." : "localhost" ) );

        const auto requests = fidelityreport::fieldsOf( connections[ 0U ] );

        UTF_REQUIRE_EQUAL( requests.size(), 1U );

        std::string authority;

        for( const auto& field : requests[ 0U ] )
        {
            if( ":authority" == field.first )
            {
                authority = field.second;
            }
        }

        UTF_CHECK_EQUAL( authority, "localhost.:" + utils::lexical_cast< std::string >( peer.port() ) );

        UTF_CHECK_EQUAL( peer.failure(), std::string() );
    }
}

#endif /* __UTEST_TESTSESSIONTRAILINGDOT_H_ */
