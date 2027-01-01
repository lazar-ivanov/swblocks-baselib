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

#ifndef __UTEST_TESTTCPRESOLVERPORT_H_
#define __UTEST_TESTTCPRESOLVERPORT_H_

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TcpBaseTasks.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/Utils.h>
#include <baselib/core/BaseIncludes.h>

#include <string>

#include <utests/baselib/LocaleTestUtils.h>
#include <utests/baselib/Utf.h>

/*
 * The port a connecting or a listening task hands to the resolver, which takes it as text (finding 7
 * of notes/plans/issues/http2-full-review-2026-12-27-record.md)
 */

/**
 * @brief A port reaches the resolver as plain digits, whatever the global locale does to numbers:
 * "8,443" is the name of no service, so a task could neither connect to such a port nor listen on it
 */

UTF_AUTO_TEST_CASE( TcpBaseTasks_TheResolverGetsAPlainPortTests )
{
    using namespace bl;
    using namespace bl::tasks;

    typedef TcpConnectionEstablisherConnectorImpl< TcpSocketAsyncBase >         connector_t;

    const std::string host( "127.0.0.1" );

    /*
     * The connection below completes in the listener's backlog, so nothing accepts it
     */

    asio::io_service ioService;

    asio::ip::tcp::acceptor acceptor(
        ioService,
        asio::ip::tcp::endpoint( asio::ip::address_v4::loopback(), 0 /* ephemeral */ )
        );

    const auto port = acceptor.local_endpoint().port();

    UTF_REQUIRE( port >= 1000U );

    std::string castPort;

    om::ObjPtr< connector_t > unscheduled;
    om::ObjPtr< connector_t > connector;

    {
        /*
         * The locale is put back before the task runs, since the query is built with the task
         */

        const utest::ascii::GlobalLocaleGuard guard( utest::responserules::groupingLocale() );

        /*
         * First, that the facet really does bite: a locale which changes nothing cannot demonstrate
         * anything
         */

        castPort = utils::lexical_cast< std::string >( 8443U );

        unscheduled = connector_t::createInstance( cpp::copy( host ), static_cast< os::port_t >( 8443U ) );
        connector = connector_t::createInstance( cpp::copy( host ), port );
    }

    UTF_REQUIRE_EQUAL( castPort, std::string( "8,443" ) );

    UTF_CHECK_EQUAL( unscheduled -> endpointId(), host + ":8443" );
    UTF_CHECK_EQUAL( connector -> endpointId(), host + ":" + std::to_string( port ) );

    const auto task = om::qi< Task >( connector );

    scheduleAndExecuteInParallel(
        [ &task ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            eq -> push_back( task );

            eq -> wait( task );
        }
        );

    if( task -> isFailed() )
    {
        UTF_FAIL( "the connector failed: " + eh::diagnostic_information( task -> exception() ) );
    }
}

#endif /* __UTEST_TESTTCPRESOLVERPORT_H_ */
