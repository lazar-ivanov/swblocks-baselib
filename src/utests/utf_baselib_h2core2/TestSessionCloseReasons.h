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
#ifndef __UTEST_TESTSESSIONCLOSEREASONS_H_
#define __UTEST_TESTSESSIONCLOSEREASONS_H_

#include <baselib/http2/Globals.h>
#include <baselib/http2/Session.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/PeerText.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstdint>
#include <string>
#include <vector>

#include <utests/baselib/Utf.h>

/************************************************************************
 * What the engine says about a stream which did not end well - finding 9 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-33 of
 * notes/plans/http2-full-review-implementation-plan.md. The helpers are TestSessionEngineRules.h's, which this
 * module's Main.cpp includes ahead of this file
 */

namespace utest
{
    namespace h2reasons
    {
        using namespace utest::h2rules;

        inline std::string rstFrame(
            SAA_in          const std::uint32_t                  streamId,
            SAA_in          const std::uint32_t                  errorCode
            )
        {
            return makeFrame(
                Globals::FRAME_TYPE_RST_STREAM,
                Globals::FRAME_FLAG_NONE,
                streamId,
                uint32Octets( errorCode )
                );
        }

        inline std::string goAwayFrame(
            SAA_in          const std::uint32_t                  lastStreamId,
            SAA_in          const std::uint32_t                  errorCode
            )
        {
            return makeFrame(
                Globals::FRAME_TYPE_GOAWAY,
                Globals::FRAME_FLAG_NONE,
                0U,
                uint32Octets( lastStreamId ) + uint32Octets( errorCode )
                );
        }

        /**
         * @brief Three open requests, the first of them answered as far as its headers and the second still with a body
         * to send, and then these octets: a line for each stream which ended, and one for the connection
         */

        inline std::vector< std::string > reasonsAfter( SAA_in const std::string& octets )
        {
            const auto now = baseTime();

            Session session( StreamRole::Client, now );

            settle( session, now );

            for( std::size_t i = 0U; i < 3U; ++i )
            {
                auto request = makeRequest();

                request.hasBody = 1U == i;

                ( void ) session.submitRequest( request );
            }

            ( void ) produceText( session, now );

            feed( session, headersOf( 1U, fieldsOf( { field( ":status", "200" ) } ), false /* endStream */ ), now );

            ( void ) drain( session );

            feed( session, octets, now );

            std::vector< std::string > result;

            for( const auto& event : drain( session ) )
            {
                if( SessionEventType::StreamClosed == event.type )
                {
                    result.push_back( std::to_string( event.streamId.value() ) + ": " + event.reason );
                }
                else if( SessionEventType::ConnectionError == event.type )
                {
                    result.push_back( "connection: " + event.reason );

                    UTF_REQUIRE( event.exception );
                    UTF_CHECK_THROW( bl::cpp::safeRethrowException( event.exception ), bl::Http2ProtocolException );
                }
            }

            return result;
        }

        inline void chkReasons(
            SAA_in          const std::string&                   octets,
            SAA_in          const std::vector< std::string >&    expected
            )
        {
            const auto actual = reasonsAfter( octets );

            UTF_CHECK_EQUAL_COLLECTIONS( actual.begin(), actual.end(), expected.begin(), expected.end() );
        }

    } // h2reasons

} // utest

/**
 * @brief Each stream which did not end well says why, also where the whole connection failed
 */

UTF_AUTO_TEST_CASE( Session_AClosedStreamSaysWhyTests )
{
    using namespace utest::h2reasons;

    chkReasons( rstFrame( 3U, Globals::ERROR_CODE_INTERNAL_ERROR ), { "3: the peer reset the stream" } );

    chkReasons(
        goAwayFrame( 1U, Globals::ERROR_CODE_ENHANCE_YOUR_CALM ),
        {
            "3: the peer had not processed the stream when it sent GOAWAY",
            "5: the peer had not processed the stream when it sent GOAWAY",
        }
        );

    /*
     * A PING of a wrong size is a connection error
     */

    const std::string sizeError =
        "HTTP/2 connection error FRAME_SIZE_ERROR - a PING frame must carry exactly 8 octets";

    chkReasons(
        makeFrame( Globals::FRAME_TYPE_PING, Globals::FRAME_FLAG_NONE, 0U, "1234567" ),
        {
            "1: the connection failed: " + sizeError,
            "3: the connection failed: " + sizeError,
            "5: the connection failed: " + sizeError,
            "connection: " + sizeError,
        }
        );

    /*
     * The two ways to a stream error: a response which the engine refuses, and a frame which it cannot take
     */

    chkReasons(
        headersOf(
            3U,
            fieldsOf( { field( ":status", "200" ), field( "connection", "close" ) } ),
            true /* endStream */
            ),
        { "3: a connection-specific field is present (8.2.2)" }
        );

    chkReasons(
        windowUpdateFrame( 3U, 0U ),
        {
            "3: HTTP/2 stream error PROTOCOL_ERROR - a WINDOW_UPDATE for the flow-control window of stream 3 "
            "carries an increment of zero",
        }
        );

    /*
     * A reset behind a whole response, while the request still goes up. With NO_ERROR it is a success, as below, and
     * with any other code a failure
     */

    const auto wholeResponse = headersOf( 3U, fieldsOf( { field( ":status", "200" ) } ), true /* endStream */ );

    chkReasons( wholeResponse + rstFrame( 3U, Globals::ERROR_CODE_CANCEL ), { "3: the peer reset the stream" } );

    /*
     * The controls: a stream which ends well has no reason, also where the server does not want the rest of the
     * request (RFC 9113 8.1)
     */

    chkReasons( dataFrame( 1U, 4U, true /* endStream */ ), { "1: " } );

    chkReasons( wholeResponse + rstFrame( 3U, Globals::ERROR_CODE_NO_ERROR ), { "3: " } );
}

/**
 * @brief A text of a peer's cannot do more than be read
 */

UTF_AUTO_TEST_CASE( PeerText_PrintableTests )
{
    using bl::PeerText;

    UTF_CHECK_EQUAL( PeerText::printable( "", 4U ), "" );
    UTF_CHECK_EQUAL( PeerText::printable( "too many", 8U ), "too many" );
    UTF_CHECK_EQUAL( PeerText::printable( "too many", 7U ), "too man..." );
    UTF_CHECK_EQUAL( PeerText::printable( "too many", 0U ), "..." );
    UTF_CHECK_EQUAL( PeerText::printable( " ~", 9U ), " ~" );
    UTF_CHECK_EQUAL( PeerText::printable( "a\r\nb\tc\x1b[1m", 99U ), "a??b?c?[1m" );
    UTF_CHECK_EQUAL( PeerText::printable( std::string( "\0\x1f\x7f\x80\xff", 5U ), 5U ), "?????" );
}

#endif /* __UTEST_TESTSESSIONCLOSEREASONS_H_ */
