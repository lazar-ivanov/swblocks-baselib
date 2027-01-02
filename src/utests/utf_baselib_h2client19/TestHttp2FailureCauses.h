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
#ifndef __UTEST_TESTHTTP2FAILURECAUSES_H_
#define __UTEST_TESTHTTP2FAILURECAUSES_H_

#include <baselib/http2/Globals.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <utests/baselib/DeadlineTestUtils.h>
#include <utests/baselib/Http2DirectedPeer.h>
#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Utf.h>

#include "TestHttp2SilentConnection.h"

/************************************************************************
 * What the driver says about a request which failed - finding 9 and the reason which finding 16 asks for of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-33 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * The cases read what onFailure( ) of the sink was given. What the request task makes of it has its case in
 * utf_baselib_httpclient15
 */

namespace utest
{
    namespace h2causes
    {
        using namespace utest::h2silent;

        using bl::http2::Globals;

        typedef std::vector< std::string >                                      texts_t;

        inline auto infoOf( SAA_in const bl::eh::exception& e ) -> std::string
        {
            using namespace bl;

            std::string result;

            if( const auto* code = eh::get_error_info< eh::errinfo_http2_error_code >( e ) )
            {
                result += "|code=" + Globals::errorCodeToString( *code );
            }

            if( const auto* streamId = eh::get_error_info< eh::errinfo_http2_stream_id >( e ) )
            {
                result += "|stream=" + std::to_string( *streamId );
            }

            if( const auto* lastStreamId = eh::get_error_info< eh::errinfo_http2_goaway_last_stream_id >( e ) )
            {
                result += "|last=" + std::to_string( *lastStreamId );
            }

            if( const auto* debugData = eh::get_error_info< eh::errinfo_http2_debug_data >( e ) )
            {
                result += "|text=" + *debugData;
            }

            if( eh::get_error_info< eh::errinfo_nested_exception_ptr >( e ) )
            {
                result += "|chained";
            }

            return result;
        }

        /**
         * @brief A cause as one text: the type, the message and the infos
         */

        inline auto textOf( SAA_in const std::exception_ptr& cause ) -> std::string
        {
            using namespace bl;

            if( ! cause )
            {
                return "nothing";
            }

            try
            {
                cpp::safeRethrowException( cause );
            }
            catch( Http2StreamException& e )
            {
                return std::string( "stream: " ) + e.what() + infoOf( e );
            }
            catch( Http2ProtocolException& e )
            {
                return std::string( "connection: " ) + e.what() + infoOf( e );
            }
            catch( std::exception& e )
            {
                return std::string( "another type: " ) + e.what();
            }

            return std::string();
        }

        /**
         * @brief Each of these goes to a thread of its own, where it is printed and may be added to. So no two of them
         * may have a link of their chains in common
         */

        inline void chkApart( SAA_in const std::vector< std::exception_ptr >& failures )
        {
            using namespace bl;

            std::vector< std::exception_ptr > links;

            for( auto link : failures )
            {
                while( link )
                {
                    UTF_CHECK( links.end() == std::find( links.begin(), links.end(), link ) );

                    links.push_back( link );

                    link = nullptr;

                    try
                    {
                        cpp::safeRethrowException( links.back() );
                    }
                    catch( eh::exception& e )
                    {
                        if( const auto* nested = eh::get_error_info< eh::errinfo_nested_exception_ptr >( e ) )
                        {
                            link = *nested;
                        }
                    }
                }
            }
        }

        inline auto streamText(
            SAA_in          const std::string&                                  code,
            SAA_in          const std::uint32_t                                 streamId,
            SAA_in          const std::string&                                  reason,
            SAA_in_opt      const bool                                          isThrownByTheEngine = false
            )
            -> std::string
        {
            return
                "stream: The HTTP/2 stream was closed with " + code + ": " + reason + "|code=" + code +
                "|stream=" + std::to_string( streamId ) + ( isThrownByTheEngine ? "|chained" : "" );
        }

        inline auto goAwayText(
            SAA_in          const std::string&                                  code,
            SAA_in          const std::uint32_t                                 lastStreamId,
            SAA_in_opt      const std::string&                                  debugData = std::string()
            )
            -> std::string
        {
            return
                "connection: The server ended the HTTP/2 connection with GOAWAY and the code " + code +
                "|code=" + code + "|last=" + std::to_string( lastStreamId ) +
                ( debugData.empty() ? "" : "|text=" + debugData );
        }

        inline auto literalField(
            SAA_in          const std::string&                                  name,
            SAA_in          const std::string&                                  value
            )
            -> std::string
        {
            return
                h2peer::rawOctets( { 0x00, static_cast< int >( name.size() ) } ) + name +
                h2peer::rawOctets( { static_cast< int >( value.size() ) } ) + value;
        }

        inline auto headersFrame(
            SAA_in          const std::uint32_t                                 streamId,
            SAA_in          const std::string&                                  fields,
            SAA_in          const bool                                          isLast
            )
            -> std::string
        {
            return h2peer::frameOctets(
                Globals::FRAME_TYPE_HEADERS,
                static_cast< std::uint8_t >(
                    Globals::FRAME_FLAG_END_HEADERS |
                    ( isLast ? Globals::FRAME_FLAG_END_STREAM : Globals::FRAME_FLAG_NONE )
                    ),
                streamId,
                fields
                );
        }

        inline auto rstFrame(
            SAA_in          const std::uint32_t                                 streamId,
            SAA_in          const std::uint32_t                                 errorCode
            )
            -> std::string
        {
            return h2peer::frameOctets(
                Globals::FRAME_TYPE_RST_STREAM,
                0U,
                streamId,
                h2peer::uint32Octets( errorCode )
                );
        }

        /**
         * @brief A sink which sends another request on the same connection while it is told that its own has ended
         */

        template
        <
            typename E = void
        >
        class NextRequestSinkT : public RecordingSinkT< E >
        {
            BL_DECLARE_OBJECT_IMPL( NextRequestSinkT )
            BL_CTR_DEFAULT( NextRequestSinkT, protected )

        protected:

            typedef RecordingSinkT< E >                                         base_type;

            bl::om::ObjPtr< RecordingSink >                                     m_next;

        public:

            void nextTo( SAA_in const bl::om::ObjPtr< RecordingSink >& next )
            {
                m_next = bl::om::copy( next );
            }

            virtual void onClosed(
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const bl::eh::error_code&                       errorCode,
                SAA_in          const bool                                      isRetryable
                ) NOEXCEPT OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                ( void ) base_type::m_connection -> submit(
                    requestTo( "/next" ),
                    bl::om::qi< ClientStreamEventSink >( m_next )
                    );

                BL_NOEXCEPT_END()

                base_type::onClosed( handle, errorCode, isRetryable );
            }
        };

        typedef bl::om::ObjectImpl< NextRequestSinkT<> >                        NextRequestSink;

        /**
         * @brief What a case sees of a connection which carries some requests
         */

        struct Setting
        {
            const bl::om::ObjPtr< ClientConnection >&                           connection;
            DirectedPeer&                                                       peer;
            std::vector< bl::om::ObjPtr< RecordingSink > >&                     sinks;
            std::vector< stream_handle_t >&                                     handles;

            /**
             * @brief Submits one request more
             */

            void submit( SAA_in const std::string& path )
            {
                sinks.push_back( RecordingSink::createInstance() );
                handles.push_back( submitTo( connection, requestTo( path ), sinks.back() ) );
            }
        };

        /**
         * @brief Has one request served, which was stream 1; submits these many, of which the server lets the first
         * ones be open: streams 3, 5 and so on; lets something happen; and says what the driver told each of them, and
         * if asked, what its own task failed with
         *
         * Each must have failed, unless its text is to be "nothing"
         */

        inline auto causesAfter(
            SAA_in          const std::size_t                                   open,
            SAA_in          const std::size_t                                   waiting,
            SAA_in          const std::function< void ( SAA_inout Setting& setting ) >& what,
            SAA_in_opt      const Http2ConnectionConfig&                        h2config = Http2ConnectionConfig(),
            SAA_out_opt     std::string*                                        failureOfTheTask = nullptr,
            SAA_in_opt      const bool                                          isEndSeenFirst = false
            )
            -> texts_t
        {
            using namespace bl;

            DirectedPeer::Options options;

            options.maxConcurrentStreams = static_cast< std::uint32_t >( open );

            DirectedPeer peer( options );

            const auto driver = makeDriver< LivenessProbe >( peer.port(), h2config );

            if( isEndSeenFirst )
            {
                driver -> seeTheEndFirst();
            }

            texts_t result;
            std::vector< std::exception_ptr > failures;

            runAgainst(
                driver,
                peer,
                [ & ]( SAA_in const om::ObjPtr< ClientConnection >& connection ) -> void
                {
                    serve( connection, peer, "/first" );

                    std::vector< om::ObjPtr< RecordingSink > > sinks;
                    std::vector< stream_handle_t > handles;

                    Setting setting = { connection, peer, sinks, handles };

                    for( std::size_t i = 0U; i < open + waiting; ++i )
                    {
                        setting.submit( "/" + std::to_string( i ) );
                    }

                    UTF_REQUIRE( peer.waitForRequests( 1U + open ) );

                    what( setting );

                    for( const auto& sink : sinks )
                    {
                        sink -> waitForClosed();

                        failures.push_back( sink -> cause() );

                        const auto text = textOf( failures.back() );

                        UTF_CHECK( sink -> errorCode() || "nothing" == text );

                        result.push_back( text );
                    }
                }
                );

            failures.push_back( om::qi< bl::tasks::Task >( driver ) -> exception() );

            chkApart( failures );

            if( failureOfTheTask )
            {
                *failureOfTheTask = textOf( failures.back() );
            }

            return result;
        }

        inline void chkTexts( SAA_in const texts_t& actual, SAA_in const texts_t& expected )
        {
            UTF_CHECK_EQUAL_COLLECTIONS( actual.begin(), actual.end(), expected.begin(), expected.end() );
        }

        inline bool waitUntilDraining( SAA_in const Setting& setting )
        {
            return waitUntil(
                [ &setting ]() -> bool
                {
                    return ConnectionState::Ready != setting.connection -> state();
                }
                );
        }

    } // h2causes

} // utest

/**
 * @brief Everybody whom the end behind a GOAWAY reaches learns its code, its last stream id and its text
 */

UTF_AUTO_TEST_CASE( H2Driver_AGoAwayIsNamedTests )
{
    using namespace utest::h2causes;

    enum : std::uint32_t
    {
        CALM                                    = Globals::ERROR_CODE_ENHANCE_YOUR_CALM,
        NO_ERROR_CODE                           = Globals::ERROR_CODE_NO_ERROR,
    };

    /*
     * An open request which the server has not processed, and a waiting one
     */

    {
        const auto expected =
            goAwayText( "ENHANCE_YOUR_CALM", 0U, "too_many_requests_from_your_address?" );

        chkTexts(
            causesAfter(
                1U /* open */,
                1U /* waiting */,
                []( SAA_inout Setting& setting ) -> void
                {
                    setting.peer.send(
                        DirectedPeer::goAway( 0U, CALM, "too_many_requests_from_your_address\x01" )
                        );
                }
                ),
            { expected, expected }
            );
    }

    /*
     * The server goes on with the open one, a request comes too late, and the server closes
     */

    {
        const auto expected = goAwayText( "ENHANCE_YOUR_CALM", 3U );

        chkTexts(
            causesAfter(
                1U /* open */,
                0U /* waiting */,
                []( SAA_inout Setting& setting ) -> void
                {
                    setting.peer.send( DirectedPeer::goAway( 3U, CALM ) );

                    UTF_REQUIRE( waitUntilDraining( setting ) );

                    setting.submit( "/late" );
                    setting.sinks.back() -> waitForClosed();

                    setting.peer.endInOrder();
                }
                ),
            { expected, expected }
            );
    }

    /*
     * One which says that all is well takes no other one's place
     */

    chkTexts(
        causesAfter(
            1U /* open */,
            0U /* waiting */,
            []( SAA_inout Setting& setting ) -> void
            {
                setting.peer.send(
                    DirectedPeer::goAway( 0x7FFFFFFFU, NO_ERROR_CODE, "soon" ) +
                    DirectedPeer::goAway( 3U, CALM, "calm" ) +
                    DirectedPeer::goAway( 3U, NO_ERROR_CODE, "well" )
                    );

                setting.peer.endInOrder();
            }
            ),
        { goAwayText( "ENHANCE_YOUR_CALM", 3U, "calm" ) }
        );

    chkTexts(
        causesAfter(
            1U /* open */,
            0U /* waiting */,
            []( SAA_inout Setting& setting ) -> void
            {
                setting.peer.send(
                    DirectedPeer::goAway( 0x7FFFFFFFU, NO_ERROR_CODE, "soon" ) +
                    DirectedPeer::goAway( 3U, NO_ERROR_CODE, "now" )
                    );

                setting.peer.endInOrder();
            }
            ),
        { goAwayText( "NO_ERROR", 3U, "now" ) }
        );

    /*
     * And one which lowers the last id closes a stream: that is explained by the error, and by the lower id. The
     * stream below it is answered yet
     */

    chkTexts(
        causesAfter(
            2U /* open */,
            0U /* waiting */,
            []( SAA_inout Setting& setting ) -> void
            {
                setting.peer.send(
                    DirectedPeer::goAway( 5U, CALM, "calm" ) + DirectedPeer::goAway( 3U, NO_ERROR_CODE )
                    );

                setting.sinks[ 1U ] -> waitForClosed();

                setting.peer.answer( 3U );
            }
            ),
        { "nothing", goAwayText( "ENHANCE_YOUR_CALM", 3U, "calm" ) }
        );
}

/**
 * @brief A reset is the stream's own cause, also behind a GOAWAY which leaves the stream alone
 */

UTF_AUTO_TEST_CASE( H2Driver_AResetIsNamedTests )
{
    using namespace utest::h2causes;

    const std::string reason = "the peer reset the stream";

    for( const auto& before : { std::string(), DirectedPeer::goAway( 3U, Globals::ERROR_CODE_NO_ERROR ) } )
    {
        chkTexts(
            causesAfter(
                1U /* open */,
                0U /* waiting */,
                [ &before ]( SAA_inout Setting& setting ) -> void
                {
                    setting.peer.send( before + rstFrame( 3U, Globals::ERROR_CODE_INTERNAL_ERROR ) );
                }
                ),
            { streamText( "INTERNAL_ERROR", 3U, reason ) }
            );
    }

    /*
     * Also where the request goes elsewhere, and where the code is the one of our own resets
     */

    chkTexts(
        causesAfter(
            2U /* open */,
            0U /* waiting */,
            []( SAA_inout Setting& setting ) -> void
            {
                setting.peer.send(
                    rstFrame( 3U, Globals::ERROR_CODE_REFUSED_STREAM ) + rstFrame( 5U, Globals::ERROR_CODE_CANCEL )
                    );
            }
            ),
        { streamText( "REFUSED_STREAM", 3U, reason ), streamText( "CANCEL", 5U, reason ) }
        );
}

/**
 * @brief A response which breaks the rules says which one, and with the whole connection everybody learns why
 */

UTF_AUTO_TEST_CASE( H2Driver_ARefusedResponseIsExplainedTests )
{
    using namespace utest::h2causes;

    const auto answerWith = []( SAA_in const std::string& name, SAA_in const std::string& value ) -> texts_t
    {
        return causesAfter(
            1U /* open */,
            0U /* waiting */,
            [ & ]( SAA_inout Setting& setting ) -> void
            {
                setting.peer.send(
                    headersFrame(
                        3U,
                        literalField( ":status", "200" ) + literalField( name, value ),
                        true /* isLast */
                        )
                    );
            }
            );
    };

    chkTexts(
        answerWith( "connection", "close" ),
        { streamText( "PROTOCOL_ERROR", 3U, "a connection-specific field is present (8.2.2)" ) }
        );

    chkTexts(
        answerWith( "x-a", "ends in a space " ),
        { streamText( "PROTOCOL_ERROR", 3U, "a field value starts or ends with whitespace (8.2.1)" ) }
        );

    /*
     * The engine finds the two above by itself. Where it has thrown an exception, that is behind the cause
     */

    chkTexts(
        causesAfter(
            1U /* open */,
            0U /* waiting */,
            []( SAA_inout Setting& setting ) -> void
            {
                setting.peer.send(
                    utest::h2peer::frameOctets(
                        Globals::FRAME_TYPE_WINDOW_UPDATE,
                        0U,
                        3U /* streamId */,
                        utest::h2peer::uint32Octets( 0U )
                        )
                    );
            }
            ),
        {
            streamText(
                "PROTOCOL_ERROR",
                3U,
                "HTTP/2 stream error PROTOCOL_ERROR - a WINDOW_UPDATE for the flow-control window of stream 3 carries "
                "an increment of zero",
                true /* isThrownByTheEngine */
                )
        }
        );

    /*
     * A PING of a wrong size. Two streams are open, and each has a copy of the engine's exception behind its cause
     * ( chkApart( ) ). The waiting requests have no stream, so their cause is the connection's
     */

    const std::string sizeError =
        "HTTP/2 connection error FRAME_SIZE_ERROR - a PING frame must carry exactly 8 octets";

    /*
     * With the engine's own exception behind it
     */

    const auto ofTheConnection =
        "connection: The HTTP/2 connection failed: " + sizeError + "|code=FRAME_SIZE_ERROR|chained";

    const auto badPing = utest::h2peer::frameOctets( Globals::FRAME_TYPE_PING, 0U, 0U, "1234567" );

    /*
     * The connection has failed with it also where the server closes before our GOAWAY is out
     */

    for( const bool isEndSeenFirst : { false, true } )
    {
        std::string failureOfTheTask;

        chkTexts(
            causesAfter(
                2U /* open */,
                2U /* waiting */,
                [ &badPing ]( SAA_inout Setting& setting ) -> void
                {
                    setting.peer.send( badPing );
                },
                Http2ConnectionConfig(),
                &failureOfTheTask,
                isEndSeenFirst
                ),
            {
                streamText(
                    "FRAME_SIZE_ERROR",
                    3U,
                    "the connection failed: " + sizeError,
                    true /* isThrownByTheEngine */
                    ),
                streamText(
                    "FRAME_SIZE_ERROR",
                    5U,
                    "the connection failed: " + sizeError,
                    true /* isThrownByTheEngine */
                    ),
                ofTheConnection,
                ofTheConnection,
            }
            );

        UTF_CHECK_EQUAL( failureOfTheTask, ofTheConnection );
    }

    /*
     * A request which comes while the open ones are answered already is behind the same end
     */

    DirectedPeer peer;

    const auto driver = makeDriver< LivenessProbe >( peer.port() );
    const auto next = RecordingSink::createInstance();

    runAgainst(
        driver,
        peer,
        [ & ]( SAA_in const bl::om::ObjPtr< ClientConnection >& connection ) -> void
        {
            const auto sink = NextRequestSink::createInstance();

            sink -> setConnection( connection.get() );
            sink -> nextTo( next );

            ( void ) sendTo( connection, peer, "/open", sink );

            peer.send( badPing );

            sink -> waitForClosed();
            next -> waitForClosed();
        }
        );

    UTF_CHECK_EQUAL( textOf( next -> cause() ), ofTheConnection );

    /*
     * And where the server does not read, so that our GOAWAY never goes out. The deadline of the drain ends the
     * connection then, and nobody has cancelled it
     */

    StalledPeer stalled;

    Http2ConnectionConfig h2config;

    h2config.drainTimeout = bl::time::milliseconds( 50 );

    const auto stuck = makeDriver< BlockedWriteProbe >( stalled.port(), h2config );
    const auto task = bl::om::qi< bl::tasks::Task >( stuck );
    const auto upload = RecordingSink::createInstance();

    runDriver(
        stuck,
        [ & ]() -> void
        {
            const EndsThePeer guard( stalled );

            ( void ) submitTo(
                bl::om::qi< ClientConnection >( stuck ),
                requestTo( "/upload", "POST", std::string( BLOCKED_BODY_SIZE, 'u' ) ),
                upload
                );

            UTF_REQUIRE( stuck -> waitForBigWrite( WHILE_STUCK_IN_MILLISECONDS ) );

            stalled.send( badPing );

            upload -> waitForClosed();

            UTF_CHECK( waitUntil( [ &task ]() -> bool { return bl::tasks::Task::Completed == task -> getState(); } ) );
        }
        );

    UTF_REQUIRE_EQUAL( stalled.failure(), std::string() );

    UTF_CHECK_EQUAL(
        textOf( upload -> cause() ),
        streamText( "FRAME_SIZE_ERROR", 1U, "the connection failed: " + sizeError, true /* isThrownByTheEngine */ )
        );
    UTF_CHECK_EQUAL( textOf( task -> exception() ), ofTheConnection );
}

/**
 * @brief The server closes without a word, or answers no PING
 */

UTF_AUTO_TEST_CASE( H2Driver_AnEndWithoutAWordIsExplainedTests )
{
    using namespace utest::h2causes;

    const std::string before = "connection: The server closed the connection before it answered";

    /*
     * The first has its headers, the second an interim answer alone, the third nothing, and the last one waits
     */

    chkTexts(
        causesAfter(
            3U /* open */,
            1U /* waiting */,
            []( SAA_inout Setting& setting ) -> void
            {
                setting.peer.send(
                    headersFrame( 3U, literalField( ":status", "200" ), false /* isLast */ ) +
                    headersFrame( 5U, literalField( ":status", "103" ), false /* isLast */ )
                    );

                setting.peer.endInOrder();
            }
            ),
        {
            "connection: The server closed the connection in the middle of the response",
            before,
            before,
            before,
        }
        );

    auto h2config = checkingConfig( NEAR_DEADLINE_IN_MILLISECONDS );

    h2config.keepAliveInterval = bl::time::milliseconds( 50 );

    const std::string unanswered = "connection: The server did not answer a PING, so the connection was given up";

    chkTexts(
        causesAfter(
            1U /* open */,
            1U /* waiting */,
            []( SAA_inout Setting& setting ) -> void
            {
                setting.peer.answerPings( false );
            },
            h2config
            ),
        { unanswered, unanswered }
        );
}

/**
 * @brief Where a deadline ends the connection, the failure of its own task says which one. The requests on it have
 * their causes above
 */

UTF_AUTO_TEST_CASE( H2Driver_ADeadlineNamesItselfTests )
{
    using namespace bl;
    using namespace utest::h2causes;

    const auto failureAfter = [](
        SAA_in          const Http2ConnectionConfig&                            h2config,
        SAA_in          const std::function< void (
                            SAA_in          const om::ObjPtr< LivenessProbe >&  driver,
                            SAA_inout       DirectedPeer&                       peer
                            ) >&                                                what
        )
        -> std::string
    {
        DirectedPeer peer;

        const auto driver = makeDriver< LivenessProbe >( peer.port(), h2config );
        const auto task = om::qi< bl::tasks::Task >( driver );

        runAgainst(
            driver,
            peer,
            [ & ]( SAA_in const om::ObjPtr< ClientConnection >& connection ) -> void
            {
                serve( connection, peer, "/first" );

                what( driver, peer );

                UTF_CHECK(
                    waitUntil( [ &task ]() -> bool { return bl::tasks::Task::Completed == task -> getState(); } )
                    );
            }
            );

        UTF_CHECK( task -> isFailed() );

        return utest::deadlineTextOf( task -> exception() );
    };

    UTF_CHECK_EQUAL(
        failureAfter(
            checkingConfig( 50L ),
            []( SAA_in const om::ObjPtr< LivenessProbe >& driver, SAA_inout DirectedPeer& peer ) -> void
            {
                const auto sink = RecordingSink::createInstance();

                peer.answerPings( false );

                const auto connection = om::qi< ClientConnection >( driver );

                timeOut( connection, sendTo( connection, peer, "/silent", sink ), sink );
            }
            ),
        std::string( "An HTTP/2 connection to '127.0.0.1' did not answer a PING within 00:00:00.050000" )
        );

    UTF_CHECK_EQUAL(
        failureAfter(
            Http2ConnectionConfig(),
            []( SAA_in const om::ObjPtr< LivenessProbe >& driver, SAA_inout DirectedPeer& ) -> void
            {
                driver -> closeAndExpireTheDrain();
            }
            ),
        std::string( "An HTTP/2 connection to '127.0.0.1' did not drain within 00:00:10" )
        );
}

/**
 * @brief The controls: a request which was answered in full has not failed, whatever comes behind it, and a caller
 * needs no explanation for its own cancel
 */

UTF_AUTO_TEST_CASE( H2Driver_ACompleteResponseHasNoCauseTests )
{
    using namespace utest::h2causes;

    chkTexts(
        causesAfter(
            1U /* open */,
            0U /* waiting */,
            []( SAA_inout Setting& setting ) -> void
            {
                setting.peer.answer( 3U );
                setting.peer.send( DirectedPeer::goAway( 3U, Globals::ERROR_CODE_ENHANCE_YOUR_CALM, "calm" ) );
                setting.peer.endInOrder();
            }
            ),
        { "nothing" }
        );

    chkTexts(
        causesAfter(
            1U /* open */,
            1U /* waiting */,
            []( SAA_inout Setting& setting ) -> void
            {
                for( const auto handle : setting.handles )
                {
                    setting.connection -> cancel( handle, bl::eh::error_code() );
                }
            }
            ),
        { "nothing", "nothing" }
        );
}

#endif /* __UTEST_TESTHTTP2FAILURECAUSES_H_ */
