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

#ifndef __UTEST_TESTTCPTUNNELSTAGEREADS_H_
#define __UTEST_TESTTCPTUNNELSTAGEREADS_H_

#include <baselib/tasks/TcpTunnelStage.h>
#include <baselib/tasks/Task.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <algorithm>
#include <cstddef>
#include <string>

#include <utests/baselib/LocaleTestUtils.h>
#include <utests/baselib/Utf.h>

#include "TestTcpTunnelStage.h"

/************************************************************************
 * HOW A PROXY'S ANSWER IS READ - finding 7 (the tunnel's port), N12 and N16 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-41 of
 * notes/plans/http2-full-review-implementation-plan.md
 */

namespace utest
{
    namespace tunnel
    {
        /**
         * @brief A negotiation with an HTTP proxy which is fed as the task feeds it: what it asks for, and never more
         */

        class FedConnect
        {
            BL_NO_COPY_OR_MOVE( FedConnect )

        public:

            FedConnect()
                :
                m_negotiation(
                    bl::tasks::ProxyConfig::httpConnect( "proxy.example.com", 3128U ),
                    "origin.example.com",
                    443U
                    ),
                m_consumed( 0U )
            {
            }

            /**
             * @brief Whether the tunnel stands behind this answer, or more of it is needed
             */

            bool feed( SAA_in const std::string& answer )
            {
                m_consumed = 0U;

                auto step = m_negotiation.onWriteCompleted();

                while( bl::tasks::TunnelStep::Action::ReadSome == step.action() )
                {
                    if( m_consumed == answer.size() )
                    {
                        return false;
                    }

                    const auto size = std::min< std::size_t >( step.length(), answer.size() - m_consumed );

                    m_consumed += size;

                    step = m_negotiation.onDataRead( answer.data() + m_consumed - size, size );
                }

                return true;
            }

            /**
             * @brief The status with which the proxy refuses in this answer, or 0 where the answer breaks a rule
             */

            int refusalOf( SAA_in const std::string& answer )
            {
                try
                {
                    ( void ) feed( answer );
                }
                catch( bl::HttpException& e )
                {
                    const auto* const statusCode = bl::eh::get_error_info< bl::eh::errinfo_http_status_code >( e );

                    UTF_REQUIRE( statusCode );

                    return *statusCode;
                }
                catch( bl::InvalidDataFormatException& )
                {
                    return 0;
                }

                UTF_ERROR_MESSAGE( "The answer was not refused: " + answer.substr( 0U, 60U ) );

                return -1;
            }

            /**
             * @brief How much of the answer was read
             */

            std::size_t consumed() const NOEXCEPT
            {
                return m_consumed;
            }

        private:

            bl::tasks::HttpConnectNegotiation                                   m_negotiation;
            std::size_t                                                         m_consumed;
        };

    } // tunnel

} // utest

/**
 * @brief What the origin sent comes through the tunnel, although it came in one piece with the proxy's answer
 */

UTF_AUTO_TEST_CASE( TcpTunnelStage_ReadsNoOctetOfTheOriginTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::tunnel;

    FakeProxy proxy(
        []( SAA_inout FakeProxy& self, SAA_inout bl::asio::ip::tcp::socket& socket ) -> void
        {
            ( void ) FakeProxy::readHeaders( socket );

            FakeProxy::send( socket, "HTTP/1.1 200 Connection established\r\n\r\n0123456789" );

            /*
             * So that the probe, which waits for ten octets, does not wait for ever when there are fewer
             */

            socket.shutdown( bl::asio::ip::tcp::socket::shutdown_send );

            self.record( FakeProxy::waitForPeerToClose( socket ) ? "closed" : "spoke" );
        }
        );

    const auto probe = TunnelProbeImpl::createInstance(
        std::string( "origin.example.com" ),
        static_cast< os::port_t >( 443U ),
        ProxyConfig::httpConnect( "127.0.0.1", proxy.port() )
        );

    probe -> readFromTunnel( 10U );

    runProbeToCompletion( probe );

    const auto task = om::qi< Task >( probe );

    UTF_REQUIRE( ! task -> isFailed() );
    UTF_CHECK_EQUAL( probe -> tunnelOctets(), "0123456789" );

    waitForRecordsOf( proxy, 1U );

    UTF_CHECK( proxy.failure().empty() );
    UTF_CHECK_EQUAL( proxy.records().at( 0U ), "closed" );
}

/**
 * @brief An interim response is read past, and the final one decides
 */

UTF_AUTO_TEST_CASE( TcpTunnelStage_InterimAnswersTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::tunnel;

    const std::string interim( "HTTP/1.1 100 Continue\r\n\r\n" );
    const std::string hints( "HTTP/1.1 103 Early Hints\r\nLink: </a>\r\n\r\n" );
    const std::string established( "HTTP/1.1 200 OK\r\n\r\n" );
    const std::string refused( "HTTP/1.1 407 Proxy Authentication Required\r\nContent-Length: 2\r\n\r\n" );

    const auto times = []( SAA_in const std::size_t count, SAA_in const std::string& text ) -> std::string
    {
        std::string result;

        for( std::size_t i = 0U; i < count; ++i )
        {
            result += text;
        }

        return result;
    };

    for( const auto& ahead : { interim, hints + interim, times( 8U, interim ) } )
    {
        FedConnect connect;

        UTF_CHECK( connect.feed( ahead + established + "the origin's" ) );
        UTF_CHECK_EQUAL( connect.consumed(), ahead.size() + established.size() );
    }

    {
        FedConnect connect;

        UTF_CHECK( ! connect.feed( interim ) );
    }

    {
        FedConnect connect;

        UTF_CHECK_EQUAL( connect.refusalOf( hints + hints + refused + "no" ), 407 );
        UTF_CHECK_EQUAL( connect.consumed(), 2U * hints.size() + refused.size() );
    }

    /*
     * One more than is read past, and more octets than are read in all. What the first head took counts for the second
     */

    {
        FedConnect connect;

        UTF_CHECK_EQUAL( connect.refusalOf( times( 9U, interim ) + established ), 0 );
        UTF_CHECK_EQUAL( connect.consumed(), 9U * interim.size() );
    }

    {
        const auto large = "HTTP/1.1 100 Continue\r\nX: " + std::string( 40U * 1024U, 'x' ) + "\r\n\r\n";

        FedConnect connect;

        UTF_CHECK_EQUAL( connect.refusalOf( large + large + established ), 0 );
        UTF_CHECK_EQUAL( connect.consumed(), static_cast< std::size_t >( HttpConnectNegotiation::MAX_RESPONSE_SIZE ) );
    }

    /*
     * No protocol to switch to was named
     */

    {
        FedConnect connect;

        UTF_CHECK_EQUAL( connect.refusalOf( "HTTP/1.1 101 Switching Protocols\r\n\r\n" + established ), 101 );
    }

    /*
     * A head which comes whole is found behind an interim one which came in pieces, and whoever hands over more than
     * was asked for is told, with an interim response as with a final one
     */

    {
        HttpConnectNegotiation negotiation(
            ProxyConfig::httpConnect( "proxy.example.com", 3128U ),
            "origin.example.com",
            443U
            );

        ( void ) negotiation.onWriteCompleted();
        ( void ) negotiation.onDataRead( hints.data(), hints.size() - 1U );
        ( void ) negotiation.onDataRead( hints.data() + hints.size() - 1U, 1U );

        UTF_CHECK(
            TunnelStep::Action::Done ==
                negotiation.onDataRead( established.data(), established.size() ).action()
            );
    }

    {
        HttpConnectNegotiation negotiation(
            ProxyConfig::httpConnect( "proxy.example.com", 3128U ),
            "origin.example.com",
            443U
            );

        ( void ) negotiation.onWriteCompleted();

        const auto both = interim + established;

        UTF_CHECK_THROW( ( void ) negotiation.onDataRead( both.data(), both.size() ), InvalidDataFormatException );
    }
}

/**
 * @brief Each read asks for what the end of the head still needs at least
 */

UTF_AUTO_TEST_CASE( TcpTunnelStage_TheReadsAreExactTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::tunnel;

    const std::string terminator( "\r\n\r\n" );

    /*
     * The fewest octets which can complete the head
     */

    const auto needed = [ &terminator ]( SAA_in const std::string& head ) -> std::size_t
    {
        std::size_t count = 1U;

        for( ; count < terminator.size(); ++count )
        {
            const auto complete = head + terminator.substr( terminator.size() - count );

            if(
                complete.size() >= terminator.size() &&
                complete.substr( complete.size() - terminator.size() ) == terminator
                )
            {
                break;
            }
        }

        return count;
    };

    for( const std::string head :
        {
            "HTTP/1.1 200 OK\r\nX-Proxy: yes\r\n\r\n",
            "HTTP/1.1 200 OK\r\r\nX: \n\r\n\r\r\n\r\n",
        } )
    {
        for( std::size_t size = 1U; size < head.size(); ++size )
        {
            HttpConnectNegotiation negotiation(
                ProxyConfig::httpConnect( "proxy.example.com", 3128U ),
                "origin.example.com",
                443U
                );

            UTF_CHECK_EQUAL( negotiation.onWriteCompleted().length(), terminator.size() );

            const auto step = negotiation.onDataRead( head.data(), size );

            UTF_REQUIRE( TunnelStep::Action::ReadSome == step.action() );
            UTF_CHECK_EQUAL( step.length(), needed( head.substr( 0U, size ) ) );
        }
    }

    /*
     * And never for more than the limit leaves
     */

    HttpConnectNegotiation negotiation(
        ProxyConfig::httpConnect( "proxy.example.com", 3128U ),
        "origin.example.com",
        443U
        );

    ( void ) negotiation.onWriteCompleted();

    const std::string filler( static_cast< std::size_t >( HttpConnectNegotiation::MAX_RESPONSE_SIZE ) - 2U, 'x' );

    UTF_CHECK_EQUAL( negotiation.onDataRead( filler.data(), filler.size() ).length(), 2U );
}

/**
 * @brief The proxy's reason cannot write a line of its own into a log, and shows when it was cut
 */

UTF_AUTO_TEST_CASE( TcpTunnelStage_TheRefusalIsPrintableTests )
{
    using namespace bl;
    using namespace utest::tunnel;

    const auto messageFor = []( SAA_in const std::string& reason ) -> std::string
    {
        return messageOfThrown(
            [ &reason ]() -> void
            {
                FedConnect connect;

                ( void ) connect.feed( "HTTP/1.1 403 " + reason + "\r\n\r\n" );
            }
            );
    };

    UTF_CHECK_EQUAL(
        messageFor( "Go\nERROR: a line \x1B[31mof its own" ),
        "The proxy refused a CONNECT request with status 403 'Go?ERROR: a line ?[31mof its own'"
        );

    UTF_CHECK_EQUAL(
        messageFor( std::string( 300U, 'r' ) ),
        "The proxy refused a CONNECT request with status 403 '" + std::string( 128U, 'r' ) + "...'"
        );

    UTF_CHECK_EQUAL(
        messageFor( std::string( 128U, 'r' ) ),
        "The proxy refused a CONNECT request with status 403 '" + std::string( 128U, 'r' ) + "'"
        );
}

/**
 * @brief The origin's port, and the proxy's in its identity, are written with their digits alone, whatever the locale
 * does with a number
 */

UTF_AUTO_TEST_CASE( TcpTunnelStage_NoLocaleReachesTheConnectTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::tunnel;

    FakeProxy proxy(
        []( SAA_inout FakeProxy& self, SAA_inout bl::asio::ip::tcp::socket& socket ) -> void
        {
            self.record( FakeProxy::readHeaders( socket ) );

            FakeProxy::send( socket, "HTTP/1.1 200 OK\r\n\r\n" );

            ( void ) FakeProxy::waitForPeerToClose( socket );
        }
        );

    const auto config = ProxyConfig::httpConnect( "127.0.0.1", proxy.port() );

    om::ObjPtr< TunnelProbeImpl > probe;
    std::string proxyId;

    {
        const utest::ascii::GlobalLocaleGuard guard( utest::responserules::groupingLocale() );

        proxyId = config.proxyId();

        probe = TunnelProbeImpl::createInstance(
            std::string( "origin.example.com" ),
            static_cast< os::port_t >( 8443U ),
            cpp::copy( config )
            );

        runProbeToCompletion( probe );
    }

    UTF_REQUIRE( ! om::qi< Task >( probe ) -> isFailed() );
    UTF_CHECK_EQUAL( probe -> m_createSocketServiceName, "8443" );

    /*
     * By which the pool tells the connections through this proxy from others
     */

    UTF_CHECK_EQUAL( proxyId, "http-connect://127.0.0.1:" + std::to_string( proxy.port() ) );

    waitForRecordsOf( proxy, 1U );

    UTF_CHECK_EQUAL(
        proxy.records().at( 0U ),
        "CONNECT origin.example.com:8443 HTTP/1.1\r\nHost: origin.example.com:8443\r\n\r\n"
        );
}

#endif /* __UTEST_TESTTCPTUNNELSTAGEREADS_H_ */
