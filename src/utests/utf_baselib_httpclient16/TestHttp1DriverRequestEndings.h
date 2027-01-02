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
#ifndef __UTEST_TESTHTTP1DRIVERREQUESTENDINGS_H_
#define __UTEST_TESTHTTP1DRIVERREQUESTENDINGS_H_

#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/ClientTypes.h>
#include <baselib/httpclient/Http1Codec.h>
#include <baselib/httpclient/Http1ConnectionTask.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <memory>
#include <string>

#include <utests/baselib/Http1DriverTestUtils.h>
#include <utests/baselib/Http1DriverTlsTestUtils.h>
#include <utests/baselib/TlsWirePeer.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * How a request ends over HTTP/1.1, and what becomes of its connection - finding 45 and nits N5 and N19 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-32 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * The driver runs alone, without a pool, whose own cancel would end the connection as well
 */

namespace utest
{
    namespace http1endings
    {
        using namespace utest::http1driver;

        typedef bl::om::ObjPtr< bl::httpclient::ClientConnection >              connection_ptr_t;
        typedef bl::om::ObjPtr< bl::tasks::ExecutionQueue >                     queue_ptr_t;
        typedef bl::om::ObjPtr< RecordingSinkImpl >                             sink_ptr_t;

        typedef bl::tasks::Http1ConnectionTaskImpl< http1drivertls::tls_stream_t >
            TlsDriverImpl;

        enum : std::size_t
        {
            /**
             * @brief How long a connection which has to end may take
             */

            END_IN_MILLISECONDS = 10U * 1000U,
        };

        /**
         * @brief Establishes a cleartext connection with these limits on a response
         */

        template
        <
            typename DRIVER = PlainDriverImpl
        >
        inline auto establishWithLimits(
            SAA_in          const queue_ptr_t&                                  eq,
            SAA_in          const bl::os::port_t                                port,
            SAA_in          const bl::httpclient::Http1ResponseLimits&          limits
            )
            -> bl::om::ObjPtr< DRIVER >
        {
            using namespace bl;
            using namespace bl::tasks;

            const auto slot = std::make_shared< om::ObjPtr< DRIVER > >();

            auto factory = std::make_shared< httpclient::ClientDriverFactoryT< plain_stream_t > >();

            factory -> registerDriver(
                httpclient::HttpProtocol::Http11,
                [ slot, limits ](
                    SAA_in      const httpclient::NegotiatedProtocol&           negotiated,
                    SAA_inout   plain_stream_t::stream_ref&&                    connectedStream,
                    SAA_in      const httpclient::ConnectionKey&                key
                    )
                    -> om::ObjPtr< httpclient::ClientConnection >
                {
                    *slot = DRIVER::createInstance(
                        cpp::copy( negotiated ),
                        BL_PARAM_FWD( connectedStream ),
                        cpp::copy( key ),
                        cpp::copy( limits )
                        );

                    return om::qi< httpclient::ClientConnection >( *slot );
                }
                );

            const auto establisher = PlainEstablisherImpl::createInstance(
                makeKey( "127.0.0.1", port ),
                factory,
                ProxyConfig::none(),
                ClientConnectionConfig(),
                false /* logExceptions */
                );

            const auto establisherTask = om::qi< Task >( establisher );

            eq -> push_back( establisherTask );
            eq -> wait( establisherTask );

            chkTaskSucceeded( establisherTask );

            UTF_REQUIRE( *slot );

            return om::copy( *slot );
        }

        /**
         * @brief Cancels a request at the moment which is waited for, and holds that the connection ends by that alone,
         * and without a failure
         */

        inline void chkACancelEndsTheConnection(
            SAA_in          const bl::cpp::function< connection_ptr_t ( SAA_in const queue_ptr_t& eq ) >& establish,
            SAA_in          const bl::httpclient::ClientRequest&                request,
            SAA_in          const bl::cpp::function< bool ( SAA_in const sink_ptr_t& sink ) >& waitForTheMoment
            )
        {
            using namespace bl;
            using namespace bl::tasks;

            const auto sink = RecordingSinkImpl::createInstance();

            scheduleAndExecuteInParallel(
                [ & ]( SAA_in const queue_ptr_t& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepAll );

                    const auto driver = establish( eq );
                    const auto driverTask = om::qi< Task >( driver );

                    eq -> push_back( driverTask );

                    const auto handle =
                        driver -> submit( request, om::qi< httpclient::ClientStreamEventSink >( sink ) );

                    UTF_REQUIRE( httpclient::ClientConnection::INVALID_STREAM_HANDLE != handle );
                    UTF_REQUIRE( waitForTheMoment( sink ) );

                    driver -> cancel( handle, eh::error_code() );

                    if( ! waitForTaskEnd( driverTask, END_IN_MILLISECONDS ) )
                    {
                        UTF_ERROR_MESSAGE( "The connection of a cancelled request is still there" );

                        driverTask -> requestCancel();
                    }

                    eq -> wait( driverTask );

                    UTF_CHECK_EQUAL( taskFailureText( driverTask ), std::string( "<none>" ) );
                    UTF_CHECK( httpclient::ConnectionState::Closed == driver -> state() );
                }
                );

            UTF_REQUIRE( sink -> waitForClosed() );

            UTF_CHECK( asio::error::operation_aborted == sink -> errorCode() );
            UTF_CHECK( ! sink -> isRetryable() );
        }

    } // http1endings

} // utest

/**
 * @brief HTTP/1.1 has no reset of a stream, so a cancel ends the connection - also while the server says nothing
 */

UTF_AUTO_TEST_CASE( Http1Driver_ACancelAfterTheStartEndsTheConnectionTests )
{
    using namespace bl;
    using namespace utest::http1endings;

    ScriptedPeer peer(
        []( SAA_inout ScriptedPeer& self, SAA_inout asio::ip::tcp::socket& socket ) -> void
        {
            self.record( ScriptedPeer::readRequest( socket ) );
            self.waitForRelease();
        }
        );

    chkACancelEndsTheConnection(
        [ &peer ]( SAA_in const queue_ptr_t& eq ) -> connection_ptr_t
        {
            return establishDriver( eq, peer.port() );
        },
        makeRequest( peer.port() ),
        [ &peer ]( SAA_in const sink_ptr_t& ) -> bool
        {
            return peer.waitForRecords( 1U );
        }
        );

    UTF_CHECK_EQUAL( peer.failure(), std::string() );
}

/**
 * @brief In the middle of the content it ends the connection as well. What the server had sent by then has no request
 * to go to any more, and does not make a failure of it
 */

UTF_AUTO_TEST_CASE( Http1Driver_ACancelInTheMiddleOfTheContentTests )
{
    using namespace bl;
    using namespace utest::http1endings;

    ScriptedPeer peer(
        []( SAA_inout ScriptedPeer&, SAA_inout asio::ip::tcp::socket& socket ) -> void
        {
            ( void ) ScriptedPeer::readRequest( socket );

            const std::string head( "HTTP/1.1 200 OK\r\nContent-Length: 4000000000\r\n\r\n" );
            const std::string block( 16U * 1024U, 'b' );

            /*
             * It goes on until the connection is gone, so that a read of the driver is always complete
             */

            eh::error_code ec;

            for( ( void ) asio::write( socket, asio::buffer( head ), ec ); ! ec; )
            {
                ( void ) asio::write( socket, asio::buffer( block ), ec );
            }
        }
        );

    chkACancelEndsTheConnection(
        [ &peer ]( SAA_in const queue_ptr_t& eq ) -> connection_ptr_t
        {
            return establishDriver( eq, peer.port() );
        },
        makeRequest( peer.port() ),
        []( SAA_in const sink_ptr_t& sink ) -> bool
        {
            return sink -> waitForBodyAtLeast( 1U );
        }
        );
}

/**
 * @brief Over TLS it ends without a close_notify, as a browser ends such a connection and as the pool's cancel does
 */

UTF_AUTO_TEST_CASE( Http1DriverTls_ACancelAfterTheStartSendsNoCloseNotifyTests )
{
    using namespace bl;
    using namespace utest::http1endings;
    using utest::http1drivertls::TlsPeer;

    TlsPeer peer(
        []( SAA_inout TlsPeer& self, SAA_inout TlsPeer::sslstream_t& stream ) -> void
        {
            self.record( self.readRequestHead( stream ) );

            ( void ) self.observeStreamEnd( stream );
        }
        );

    chkACancelEndsTheConnection(
        [ &peer ]( SAA_in const queue_ptr_t& eq ) -> connection_ptr_t
        {
            return utest::http1drivertls::establishTlsDriver< TlsDriverImpl >( eq, peer.port() );
        },
        utest::http1drivertls::makeTlsRequest( peer.port(), "/cancelled" ),
        [ &peer ]( SAA_in const sink_ptr_t& ) -> bool
        {
            /*
             * There is no wait for a record here, and the script sends nothing which would say so
             */

            for( std::size_t i = 0U; i < END_IN_MILLISECONDS; ++i )
            {
                if( ! peer.records().empty() )
                {
                    return true;
                }

                os::sleep( time::milliseconds( 1 ) );
            }

            return false;
        }
        );

    UTF_REQUIRE( peer.waitForStreamEnd() );

    UTF_CHECK_EQUAL( utest::sessionprofile::endingOf( peer.streamEndCode() ), std::string( "none" ) );
    UTF_CHECK_EQUAL( peer.failure(), std::string() );
}

/**
 * @brief Where the limits allow a larger head, a field line may be as long as they say
 */

UTF_AUTO_TEST_CASE( Http1Driver_ALongFieldLineFitsARaisedLimitTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::http1endings;

    const std::string value( 100U * 1024U, 'v' );

    ScriptedPeer peer(
        [ &value ]( SAA_inout ScriptedPeer& self, SAA_inout asio::ip::tcp::socket& socket ) -> void
        {
            self.record( ScriptedPeer::readRequest( socket ) );

            const auto response = "HTTP/1.1 200 OK\r\nX-Long: " + value + "\r\nContent-Length: 0\r\n\r\n";

            for( std::size_t i = 0U; i < response.size(); i += 10000U )
            {
                ScriptedPeer::send( socket, response.substr( i, 10000U ) );
            }

            self.waitForRelease();
        }
        );

    const auto sink = RecordingSinkImpl::createInstance();

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const queue_ptr_t& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            httpclient::Http1ResponseLimits limits;

            limits.maxHeadersSize = 256U * 1024U;

            const auto driver = establishWithLimits( eq, peer.port(), limits );
            const auto driverTask = om::qi< Task >( driver );

            eq -> push_back( driverTask );

            ( void ) driver -> submit(
                makeRequest( peer.port() ),
                om::qi< httpclient::ClientStreamEventSink >( sink )
                );

            UTF_REQUIRE( sink -> waitForClosed() );

            peer.release();

            eq -> wait( driverTask );

            chkTaskSucceeded( driverTask );
        }
        );

    UTF_CHECK( ! sink -> errorCode() );
    UTF_REQUIRE_EQUAL( sink -> finalStatus(), 200U );

    const auto blocks = sink -> blocks();

    UTF_REQUIRE_EQUAL( blocks.size(), 1U );

    const auto* received = blocks[ 0U ].headers.tryGet( "x-long" );

    UTF_REQUIRE( received );
    UTF_CHECK( value == *received );
}

/**
 * @brief The codec has no limit of its own on the line of a chunk, so the one on a head holds there too: a line without
 * an end is not read for good. That is a failure of the server, and so are octets which come when nothing was asked for
 */

UTF_AUTO_TEST_CASE( Http1Driver_ALineWithoutAnEndIsRefusedTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::http1endings;

    ScriptedPeer peer(
        []( SAA_inout ScriptedPeer& self, SAA_inout asio::ip::tcp::socket& socket ) -> void
        {
            self.record( ScriptedPeer::readRequest( socket ) );

            ScriptedPeer::send(
                socket,
                "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5;" + std::string( 1024U * 1024U, 'x' )
                );

            self.waitForRelease();
        }
        );

    const auto sink = RecordingSinkImpl::createInstance();

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const queue_ptr_t& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            httpclient::Http1ResponseLimits limits;

            limits.maxHeadersSize = 100U * 1024U;

            const auto driver = establishWithLimits( eq, peer.port(), limits );
            const auto driverTask = om::qi< Task >( driver );

            eq -> push_back( driverTask );

            ( void ) driver -> submit(
                makeRequest( peer.port() ),
                om::qi< httpclient::ClientStreamEventSink >( sink )
                );

            if( ! waitForTaskEnd( driverTask, END_IN_MILLISECONDS ) )
            {
                UTF_ERROR_MESSAGE( "The driver still reads the line" );

                driverTask -> requestCancel();
            }

            eq -> wait( driverTask );

            UTF_CHECK(
                std::string::npos != taskFailureText( driverTask ).find( "exceeds the read buffer of 102400 bytes" )
                );

            UTF_CHECK_THROW( cpp::safeRethrowException( driverTask -> exception() ), HttpException );
        }
        );

    UTF_CHECK( sink -> errorCode() );
    UTF_CHECK_EQUAL( sink -> finalStatus(), 200U );

    /*
     * A second response behind the one which was asked for. It comes when the client has the first one whole
     */

    const std::string response( "HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n" );

    ScriptedPeer twice(
        [ &response ]( SAA_inout ScriptedPeer& self, SAA_inout asio::ip::tcp::socket& socket ) -> void
        {
            self.record( ScriptedPeer::readRequest( socket ) );

            ScriptedPeer::send( socket, response );

            self.waitForRelease();

            ScriptedPeer::send( socket, response );
        }
        );

    const auto first = RecordingSinkImpl::createInstance();

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const queue_ptr_t& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            const auto driver = establishDriver( eq, twice.port() );
            const auto driverTask = om::qi< Task >( driver );

            eq -> push_back( driverTask );

            ( void ) driver -> submit(
                makeRequest( twice.port() ),
                om::qi< httpclient::ClientStreamEventSink >( first )
                );

            UTF_REQUIRE( first -> waitForClosed() );

            twice.release();

            eq -> wait( driverTask );

            UTF_CHECK(
                std::string::npos != taskFailureText( driverTask ).find( "sent data on an idle HTTP/1.1 connection" )
                );

            UTF_CHECK_THROW( cpp::safeRethrowException( driverTask -> exception() ), HttpException );
        }
        );

    UTF_CHECK( ! first -> errorCode() );
}

#endif /* __UTEST_TESTHTTP1DRIVERREQUESTENDINGS_H_ */
