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

#ifndef __UTEST_TESTHTTP1DRIVERTEFIELD_H_
#define __UTEST_TESTHTTP1DRIVERTEFIELD_H_

#include <baselib/http/HeaderList.h>

#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <vector>

#include <utests/baselib/Http1DriverStartupHook.h>
#include <utests/baselib/Http1DriverTestUtils.h>
#include <utests/baselib/Utf.h>

/**
 * @brief CS-14 - over HTTP/1.1 a TE goes out only beside a Connection field naming it
 * (notes/plans/issues/l7-e-builtin-profiles-design.md, its Q1 and section 8)
 *
 * RFC 9110 10.1.4 has a sender of TE also send TE as a connection option, so that an intermediary
 * which does not know TE does not forward it. The HTTP/2 driver already normalises TE, sending
 * 'te: trailers' or nothing; the HTTP/1.1 driver passed a caller's TE through as it was. Now its
 * render drops every TE field when no Connection field names TE, whichever Connection field and
 * whichever position in its list names it - which is also what keeps a browser profile's
 * 'te: trailers', a header a browser sends over HTTP/2, off HTTP/1.1.
 *
 * Each request goes out on one connection, in turn, and the peer records each whole, so every
 * assertion is about what reached the wire: the caller's fields in its order, and the Host the
 * render appends. It uses utest::requestfields' helpers, which
 * TestRequestFields.h defines and this module's main includes first.
 *
 * RED AT e320408, which sent the TE fields of the three rows in which no Connection field names TE.
 */

UTF_AUTO_TEST_CASE( Http1Driver_TeGoesOutOnlyBesideAConnectionFieldNamingItTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::http1driver;
    using namespace utest::http1startup;
    using namespace utest::requestfields;

    resetHook( false /* isArmed */ );

    ScriptedPeer peer( servingUntil( "/twice" ) );

    const auto port = peer.port();

    struct Script
    {
        const char*     target;
        const char*     connection;
        const char*     secondConnection;
        const char*     te;
        const char*     secondTe;
        const char*     names;
    };

    static const Script scripts[] =
    {
        /*
         * No Connection field at all, or one which does not name TE: the TE is dropped
         */

        { "/alone",         nullptr,            nullptr,    "trailers",     nullptr,    "Host|"                             },
        { "/other",         "keep-alive",       nullptr,    "trailers",     nullptr,    "Connection|Host|"                  },

        /*
         * A Connection field naming TE - alone, within a list, in any case, or the second of two Connection
         * fields: the TE goes out, and so does every Connection field
         */

        { "/named",         "TE",               nullptr,    "trailers",     nullptr,    "Connection|TE|Host|"               },
        { "/listed",        "keep-alive, te",   nullptr,    "trailers",     nullptr,    "Connection|TE|Host|"               },
        { "/second",        "keep-alive",       "TE",       "trailers",     nullptr,    "Connection|Connection|TE|Host|"    },

        /*
         * Every TE field is dropped, not only the first
         */

        { "/twice",         nullptr,            nullptr,    "trailers",     "gzip",     "Host|"                             },
    };

    std::vector< Submission > submissions;

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            const auto driver = establishPlainHookDriver( eq, port );
            const auto driverTask = om::qi< Task >( driver );

            eq -> push_back( driverTask );

            for( std::size_t i = 0U; i < sizeof( scripts ) / sizeof( scripts[ 0 ] ); ++i )
            {
                const auto& script = scripts[ i ];

                auto request = makeRequest( port, script.target );

                if( script.connection )
                {
                    request.headers().append( "Connection", script.connection );
                }

                if( script.secondConnection )
                {
                    request.headers().append( "Connection", script.secondConnection );
                }

                request.headers().append( "TE", script.te );

                if( script.secondTe )
                {
                    request.headers().append( "TE", script.secondTe );
                }

                submissions.push_back( submitAndRecord( driver, request ) );
            }

            peer.release();

            eq -> wait( driverTask );

            chkTaskSucceeded( driverTask );
        }
        );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

    const auto records = peer.records();

    UTF_REQUIRE_EQUAL( submissions.size(), sizeof( scripts ) / sizeof( scripts[ 0 ] ) );
    UTF_REQUIRE_EQUAL( records.size(), submissions.size() );

    for( std::size_t i = 0U; i < records.size(); ++i )
    {
        const auto& script = scripts[ i ];

        UTF_MESSAGE(
            std::string( "TE: " ) + script.te + ( script.secondTe ? std::string( ", " ) + script.secondTe : std::string() ) +
            " with Connection: " + ( script.connection ? script.connection : "<none>" ) +
            ( script.secondConnection ? std::string( " and Connection: " ) + script.secondConnection : std::string() ) +
            " - sent as " + script.names
            );

        UTF_CHECK( submissions[ i ].isAccepted );
        UTF_CHECK_EQUAL( joinEvents( submissions[ i ].events ), std::string( "headers:200:final|closed:ok" ) );

        UTF_CHECK_EQUAL( ScriptedPeer::requestLineOf( records[ i ] ), "GET " + std::string( script.target ) + " HTTP/1.1" );
        UTF_CHECK_EQUAL( namesOf( fieldsOf( records[ i ] ) ), std::string( script.names ) );
    }
}

#endif /* __UTEST_TESTHTTP1DRIVERTEFIELD_H_ */
