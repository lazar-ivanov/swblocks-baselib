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
#ifndef __UTEST_TESTHTTP1DRIVERFAILURECAUSES_H_
#define __UTEST_TESTHTTP1DRIVERFAILURECAUSES_H_

#include <baselib/httpclient/Http1Codec.h>
#include <baselib/httpclient/Http1ConnectionTask.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <set>
#include <string>
#include <vector>

#include <utests/baselib/Http1DriverTestUtils.h>
#include <utests/baselib/Utf.h>

#include "TestHttp1DriverRequestEndings.h"

/************************************************************************
 * What the driver says about a request which failed - finding 9 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-33 of
 * notes/plans/http2-full-review-implementation-plan.md
 */

namespace utest
{
    namespace http1causes
    {
        using namespace utest::http1endings;

        /**
         * @brief The message of what onFailure( ) of the sink was given, or an empty text
         */

        inline auto causeOf( SAA_in const bl::om::ObjPtr< RecordingSinkImpl >& sink ) -> std::string
        {
            using namespace bl;

            const auto cause = sink -> cause();

            if( cause )
            {
                try
                {
                    cpp::safeRethrowException( cause );
                }
                catch( HttpException& e )
                {
                    return e.what();
                }
                catch( InvalidDataFormatException& e )
                {
                    return std::string( "The serializer: " ) + e.what();
                }
            }

            return std::string();
        }

        /**
         * @brief Sends these requests over one connection, one behind the other, to a server which answers each that
         * it gets with these octets and closes behind the last. Returns the cause of each
         */

        inline auto causesAfter(
            SAA_in          const std::vector< bl::httpclient::ClientRequest >& requests,
            SAA_in          const std::vector< std::string >&                   responses,
            SAA_in_opt      const bl::httpclient::Http1ResponseLimits&          limits =
                                bl::httpclient::Http1ResponseLimits()
            )
            -> std::vector< std::string >
        {
            using namespace bl;
            using namespace bl::tasks;

            ScriptedPeer peer(
                [ &responses ]( SAA_inout ScriptedPeer&, SAA_inout asio::ip::tcp::socket& socket ) -> void
                {
                    for( const auto& response : responses )
                    {
                        ( void ) ScriptedPeer::readRequest( socket );

                        ScriptedPeer::send( socket, response );
                    }

                    ScriptedPeer::closeSocket( socket );
                }
                );

            std::vector< std::string > result;

            scheduleAndExecuteInParallel(
                [ & ]( SAA_in const queue_ptr_t& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepAll );

                    const auto driver = establishWithLimits< UncheckedDriver >( eq, peer.port(), limits );
                    const auto driverTask = om::qi< Task >( driver );

                    eq -> push_back( driverTask );

                    for( const auto& request : requests )
                    {
                        const auto sink = RecordingSinkImpl::createInstance();

                        driver -> submitUnchecked( request, om::qi< httpclient::ClientStreamEventSink >( sink ) );

                        UTF_REQUIRE( sink -> waitForClosed() );

                        result.push_back( causeOf( sink ) );

                        UTF_CHECK_EQUAL( ! sink -> errorCode(), result.back().empty() );
                    }

                    eq -> wait( driverTask );
                }
                );

            UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

            return result;
        }

        /**
         * @brief The cause of a request which gets these octets, and then a reset of the connection
         */

        inline auto causeAfterAReset(
            SAA_in          const std::string&                                  response,
            SAA_in          const std::size_t                                   bodySize
            )
            -> std::string
        {
            using namespace bl;
            using namespace bl::tasks;

            ScriptedPeer peer(
                [ &response ]( SAA_inout ScriptedPeer& self, SAA_inout asio::ip::tcp::socket& socket ) -> void
                {
                    self.record( ScriptedPeer::readRequest( socket ) );

                    ScriptedPeer::send( socket, response );

                    self.waitForRelease();

                    socket.set_option( asio::socket_base::linger( true, 0 ) );
                    socket.close();
                }
                );

            const auto sink = RecordingSinkImpl::createInstance();

            scheduleAndExecuteInParallel(
                [ & ]( SAA_in const queue_ptr_t& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepAll );

                    const auto driver = establishDriver( eq, peer.port() );
                    const auto driverTask = om::qi< Task >( driver );

                    eq -> push_back( driverTask );

                    ( void ) driver -> submit(
                        makeRequest( peer.port() ),
                        om::qi< httpclient::ClientStreamEventSink >( sink )
                        );

                    UTF_REQUIRE( peer.waitForRecords( 1U ) );
                    UTF_REQUIRE( sink -> waitForBodyAtLeast( bodySize ) );

                    peer.release();

                    UTF_REQUIRE( sink -> waitForClosed() );

                    eq -> wait( driverTask );
                }
                );

            UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
            UTF_CHECK( sink -> errorCode() );

            return causeOf( sink );
        }

        inline auto causeAfter(
            SAA_in          const std::string&                                  response,
            SAA_in_opt      const bl::httpclient::Http1ResponseLimits&          limits =
                                bl::httpclient::Http1ResponseLimits()
            )
            -> std::string
        {
            return causesAfter( { makeRequest( 80U ) }, { response }, limits )[ 0U ];
        }

    } // http1causes

} // utest

/**
 * @brief Each way in which a response can be refused has a sentence of its own, and so have the server's close and a
 * request which cannot be written
 */

UTF_AUTO_TEST_CASE( Http1Driver_ABadResponseIsExplainedTests )
{
    using namespace bl;
    using namespace utest::http1causes;
    using httpclient::Http1CodecError;

    typedef httpclient::Http1ResponseParser                                     parser_t;

    httpclient::Http1ResponseLimits limits;

    limits.maxHeadersSize = 1024U;
    limits.maxBodySize = 16U;
    limits.maxInterimResponses = 1U;

    const std::string ok = "HTTP/1.1 200 OK\r\n";
    const std::string interim = "HTTP/1.1 103 Early Hints\r\n\r\n";
    const std::string chunked = ok + "Transfer-Encoding: chunked\r\n";

    const struct
    {
        Http1CodecError                                                         error;
        std::string                                                             response;
    }
    rows[] =
    {
        { Http1CodecError::MalformedMessage, "HTTP/1.1 20\r\n\r\n" },
        { Http1CodecError::InvalidFraming, chunked + "\r\nxyz\r\n" },
        { Http1CodecError::HeadersTooLarge, ok + "X-Long: " + std::string( 2000U, 'a' ) + "\r\n\r\n" },
        { Http1CodecError::BodyTooLarge, ok + "Content-Length: 17\r\n\r\n" + std::string( 17U, 'b' ) },
        { Http1CodecError::ObsoleteLineFolding, ok + "X-A: 1\r\n 2\r\n\r\n" },
        { Http1CodecError::InvalidFraming, chunked + "Content-Length: 5\r\n\r\n" },
        { Http1CodecError::UnsupportedTransferCoding, ok + "Transfer-Encoding: gzip\r\n\r\n" },
        { Http1CodecError::InvalidContentLength, ok + "Content-Length: 5, 5\r\n\r\n" },
        { Http1CodecError::ForbiddenTrailerField, chunked + "\r\n0\r\nLocation: /\r\n\r\n" },
        { Http1CodecError::TooManyInterimResponses, interim + interim + ok + "\r\n" },
    };

    for( const auto& row : rows )
    {
        const auto text = parser_t::errorText( row.error );

        UTF_MESSAGE( BL_MSG() << text );

        UTF_CHECK_EQUAL( causeAfter( row.response, limits ), text );
    }

    /*
     * Two of the reasons are for what Beast refuses by itself today: ConflictingFraming and InvalidFieldSyntax
     */

    std::set< std::string > texts;

    const auto last = static_cast< std::size_t >( Http1CodecError::TooManyInterimResponses );

    for( std::size_t i = 1U; i <= last; ++i )
    {
        const auto text = parser_t::errorText( static_cast< Http1CodecError >( i ) );

        UTF_CHECK( ! text.empty() && texts.insert( text ).second );
    }

    /*
     * The server's close. To the codec a message which was cut short is a malformed one
     */

    const std::string before = "The server closed the connection before it answered";
    const std::string middle = "The server closed the connection in the middle of the response";

    UTF_CHECK_EQUAL( causeAfter( "" ), before );
    UTF_CHECK_EQUAL( causeAfter( interim ), before );
    UTF_CHECK_EQUAL( causeAfter( "HTTP/1.1 200" ), middle );
    UTF_CHECK_EQUAL( causeAfter( ok + "Content-Length: 5\r\n\r\nab" ), middle );

    UTF_CHECK_EQUAL( causeAfterAReset( "", 0U /* bodySize */ ), before );
    UTF_CHECK_EQUAL( causeAfterAReset( ok + "Content-Length: 5\r\n\r\nab", 2U /* bodySize */ ), middle );

    /*
     * A complete response has no cause, whether the server's close ends it or not
     */

    UTF_CHECK_EQUAL( causeAfter( ok + "\r\nall of it" ), std::string() );

    /*
     * A request which cannot be written, and one behind it whose response is cut: each has its own cause
     */

    const auto causes = causesAfter(
        { makeRequest( 80U, "/", "GET\r\n" ), makeRequest( 80U ) },
        { ok + "Content-Length: 5\r\n\r\nab" }
        );

    UTF_REQUIRE_EQUAL( causes.size(), 2U );

    UTF_CHECK_EQUAL(
        causes[ 0U ],
        std::string(
            "The serializer: The HTTP request method is empty or carries a character which is not allowed in a token"
            )
        );

    UTF_CHECK_EQUAL( causes[ 1U ], middle );

    /*
     * And one behind it which its caller gives up has none
     */

    ScriptedPeer peer(
        []( SAA_inout ScriptedPeer& self, SAA_inout asio::ip::tcp::socket& socket ) -> void
        {
            self.record( ScriptedPeer::readRequest( socket ) );
            self.waitForRelease();
        }
        );

    const auto unwritable = RecordingSinkImpl::createInstance();
    const auto cancelled = RecordingSinkImpl::createInstance();

    tasks::scheduleAndExecuteInParallel(
        [ & ]( SAA_in const queue_ptr_t& eq ) -> void
        {
            eq -> setOptions( tasks::ExecutionQueue::OptionKeepAll );

            const auto driver = establishWithLimits< UncheckedDriver >( eq, peer.port() );
            const auto driverTask = om::qi< tasks::Task >( driver );

            eq -> push_back( driverTask );

            driver -> submitUnchecked(
                makeRequest( peer.port(), "/", "GET\r\n" ),
                om::qi< httpclient::ClientStreamEventSink >( unwritable )
                );

            UTF_REQUIRE( unwritable -> waitForClosed() );

            const auto handle = driver -> submit(
                makeRequest( peer.port() ),
                om::qi< httpclient::ClientStreamEventSink >( cancelled )
                );

            UTF_REQUIRE( peer.waitForRecords( 1U ) );

            driver -> cancel( handle, eh::error_code() );

            eq -> wait( driverTask );
        }
        );

    UTF_CHECK( ! causeOf( unwritable ).empty() );
    UTF_CHECK( asio::error::operation_aborted == cancelled -> errorCode() );
    UTF_CHECK_EQUAL( causeOf( cancelled ), std::string() );
}

#endif /* __UTEST_TESTHTTP1DRIVERFAILURECAUSES_H_ */
