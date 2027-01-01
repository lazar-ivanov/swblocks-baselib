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
#ifndef __UTEST_TESTHTTP2DRIVERWAITINGREQUESTS_H_
#define __UTEST_TESTHTTP2DRIVERWAITINGREQUESTS_H_

#include <baselib/http2/Http2ConnectionTask.h>
#include <baselib/http2/Globals.h>

#include <baselib/tasks/Task.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/Http2BlockedWriteTestUtils.h>
#include <utests/baselib/Http2DirectedPeer.h>
#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * The HTTP/2 driver's requests which wait - CS-24 of
 * notes/plans/http2-full-review-implementation-plan.md, for findings 22, 21, 25 and nits N5 and N21 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md
 *
 * A request which was submitted is in the driver's own table until a write is about to take it, and
 * only then is its stream opened and its header block encoded. So there are two states: a WAITING
 * request, of which nothing was encoded and nothing was sent, and an OPEN one, whose headers go into
 * the write which follows in the same handler. These cases pin what that buys: a cancel of a waiting
 * request sends nothing, its caller may send it elsewhere whatever ends the connection, and no stream
 * is opened over the server's limit.
 *
 * What the wire carried is read off a raw peer which the case directs (Http2DirectedPeer.h), and that
 * something was NOT sent is asserted after a round trip on the connection, so that it would have
 * arrived.
 */

namespace utest
{
    namespace h2waiting
    {
        using namespace utest::h2driver;

        inline auto aborted() -> bl::eh::error_code
        {
            return bl::eh::errc::make_error_code( bl::eh::errc::connection_aborted );
        }

        inline auto timedOut() -> bl::eh::error_code
        {
            return bl::eh::errc::make_error_code( bl::eh::errc::timed_out );
        }

        /**
         * @brief A sink which cancels another request of its connection from its own onClosed( )
         */

        template
        <
            typename E = void
        >
        class CancellingSinkT : public RecordingSinkT< E >
        {
            BL_DECLARE_OBJECT_IMPL( CancellingSinkT )
            BL_CTR_DEFAULT( CancellingSinkT, protected )

        protected:

            typedef RecordingSinkT< E >                                         base_type;

            bl::cpp::ScalarTypeIniter< stream_handle_t >                        m_other;

        public:

            /**
             * @brief Called before the task is scheduled, whose first handler is what reads it
             */

            void cancelsWhenClosed( SAA_in const stream_handle_t other ) NOEXCEPT
            {
                m_other = other;
            }

            virtual void onClosed(
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const bl::eh::error_code&                       errorCode,
                SAA_in          const bool                                      isRetryable
                ) NOEXCEPT OVERRIDE
            {
                base_type::m_connection -> cancel( m_other, bl::asio::error::operation_aborted );

                base_type::onClosed( handle, errorCode, isRetryable );
            }
        };

        typedef bl::om::ObjectImpl< CancellingSinkT<> >                         CancellingSink;

        /**
         * @brief A driver which, from the write which acknowledges a PING, credits octets which never
         * came and then submits two requests
         *
         * From in there all three commands are in the mailbox before the strand looks again, so one
         * batch holds them, in this order
         */

        template
        <
            typename E = void
        >
        class ThrowingCommandProbeT : public DriverProbeT< plain_policy_t >
        {
            BL_DECLARE_OBJECT_IMPL( ThrowingCommandProbeT )

        public:

            typedef DriverProbeT< plain_policy_t >                                    base_type;

        protected:

            bl::os::mutex                                                       m_probeLock;

            stream_handle_t                                                     m_handle;
            std::vector< bl::om::ObjPtrCopyable< RecordingSink > >              m_sinks;

            ThrowingCommandProbeT(
                SAA_in          ConnectionKey                                   key,
                SAA_in          typename base_type::factory_ptr_t               driverFactory,
                SAA_in          Http2ConnectionConfig                           h2config,
                SAA_in          ClientConnectionConfig                          config
                )
                :
                base_type(
                    BL_PARAM_FWD( key ),
                    BL_PARAM_FWD( driverFactory ),
                    BL_PARAM_FWD( h2config ),
                    BL_PARAM_FWD( config )
                    ),
                m_handle( ClientConnection::INVALID_STREAM_HANDLE )
            {
            }

            virtual void onWriteScheduled( SAA_in const bl::http2::Session::wire_buffer_t& buffer ) OVERRIDE
            {
                base_type::onWriteScheduled( buffer );

                const std::string wire( reinterpret_cast< const char* >( &buffer[ 0 ] ), buffer.size() );

                if( ! containsFrameType( frameTypesOf( wire ), bl::http2::Globals::FRAME_TYPE_PING ) )
                {
                    return;
                }

                std::vector< bl::om::ObjPtrCopyable< RecordingSink > > sinks;
                stream_handle_t handle;

                {
                    BL_MUTEX_GUARD( m_probeLock );

                    sinks.swap( m_sinks );
                    handle = m_handle;
                }

                if( sinks.empty() )
                {
                    return;
                }

                base_type::consumed( handle, 1000U );

                for( const auto& sink : sinks )
                {
                    ( void ) base_type::submit(
                        requestTo( "/behind-the-throw" ),
                        bl::om::qi< ClientStreamEventSink >( sink )
                        );
                }
            }

        public:

            void arm(
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const bl::om::ObjPtr< RecordingSink >&          first,
                SAA_in          const bl::om::ObjPtr< RecordingSink >&          second
                )
            {
                BL_MUTEX_GUARD( m_probeLock );

                m_handle = handle;
                m_sinks.push_back( bl::om::ObjPtrCopyable< RecordingSink >( first ) );
                m_sinks.push_back( bl::om::ObjPtrCopyable< RecordingSink >( second ) );
            }
        };

        typedef bl::om::ObjectImpl< ThrowingCommandProbeT<> >                   ThrowingCommandProbe;

        /**
         * @brief A driver whose mailbox a case can put a request into which submit( ) would never make:
         * one without a scheme
         */

        template
        <
            typename E = void
        >
        class MalformedRequestProbeT : public DriverProbeT< plain_policy_t >
        {
            BL_DECLARE_OBJECT_IMPL( MalformedRequestProbeT )

        public:

            typedef DriverProbeT< plain_policy_t >                                    base_type;

        protected:

            MalformedRequestProbeT(
                SAA_in          ConnectionKey                                   key,
                SAA_in          typename base_type::factory_ptr_t               driverFactory,
                SAA_in          Http2ConnectionConfig                           h2config,
                SAA_in          ClientConnectionConfig                          config
                )
                :
                base_type(
                    BL_PARAM_FWD( key ),
                    BL_PARAM_FWD( driverFactory ),
                    BL_PARAM_FWD( h2config ),
                    BL_PARAM_FWD( config )
                    )
            {
            }

        public:

            void submitWithoutAScheme( SAA_in const bl::om::ObjPtr< RecordingSink >& sink )
            {
                typename base_type::Command command;

                command.kind = base_type::CommandKind::Submit;
                command.handle = 1000000U;
                command.request.method = "GET";
                command.request.path = "/";
                command.request.authority = "127.0.0.1";
                command.sink = bl::om::ObjPtrCopyable< ClientStreamEventSink >(
                    bl::om::qi< ClientStreamEventSink >( sink )
                    );

                UTF_REQUIRE( base_type::postCommand( std::move( command ) ) );
            }
        };

        typedef bl::om::ObjectImpl< MalformedRequestProbeT<> >                  MalformedRequestProbe;

        /**
         * @brief A block whose data begins behind 'offset' octets which are not part of it
         */

        inline auto blockBehind(
            SAA_in          const std::size_t                                   offset,
            SAA_in          const std::string&                                  payload
            )
            -> bl::om::ObjPtr< bl::data::DataBlock >
        {
            auto block = blockOf( std::string( offset, '#' ) + payload );

            block -> setOffset1( offset );

            return block;
        }

        inline auto pathsText( SAA_in const PeerSeen& seen ) -> std::string
        {
            std::string text;

            for( const auto& path : seen.paths() )
            {
                text += path + " ";
            }

            return text;
        }

    } // h2waiting

} // utest

/**
 * @brief A request which is cancelled before the connection is up never reaches the server
 */

UTF_AUTO_TEST_CASE( H2Driver_ACancelBeforeTheConnectionIsUpSendsNothingTests )
{
    using namespace bl;
    using namespace utest::h2waiting;

    DirectedPeer::Options options;

    options.isAnswering = true;

    DirectedPeer peer( options );

    const auto driver = makeDriver< PlainDriver >( peer.port() );
    const auto connection = om::qi< ClientConnection >( driver );

    const auto post = RecordingSink::createInstance();
    const auto del = RecordingSink::createInstance();
    const auto get = RecordingSink::createInstance();

    connection -> cancel(
        submitTo( connection, requestTo( "/post", "POST", "a body" ), post ),
        asio::error::operation_aborted
        );

    connection -> cancel(
        submitTo( connection, requestTo( "/delete", "DELETE" ), del ),
        asio::error::operation_aborted
        );

    ( void ) submitTo( connection, requestTo( "/get" ), get );

    runDriver(
        driver,
        [ & ]() -> void
        {
            const EndsThePeer guard( peer );

            get -> waitForClosed();
            post -> waitForClosed();
            del -> waitForClosed();

            UTF_REQUIRE( peer.roundTrip() );
        }
        );

    const auto seen = peer.seen();

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

    UTF_CHECK_EQUAL( pathsText( seen ), std::string( "/get " ) );
    UTF_CHECK_EQUAL( seen.streamOf( "/get" ), 1U );
    UTF_CHECK_EQUAL( seen.count( http2::Globals::FRAME_TYPE_DATA ), 0U );
    UTF_CHECK_EQUAL( seen.count( http2::Globals::FRAME_TYPE_RST_STREAM ), 0U );

    UTF_CHECK_EQUAL( get -> status(), 200U );

    for( const auto& sink : { &post, &del } )
    {
        UTF_CHECK_EQUAL( ( *sink ) -> errorCode(), eh::error_code( asio::error::operation_aborted ) );
        UTF_CHECK( ( *sink ) -> isRetryable() );
    }
}

/**
 * @brief A request which is cancelled while a write is stuck never reaches the server either, and its
 * caller does not wait for that write
 */

UTF_AUTO_TEST_CASE( H2Driver_ACancelBehindAStalledWriteSendsNothingTests )
{
    using namespace bl;
    using namespace utest::h2waiting;

    enum : std::size_t
    {
        /*
         * Well below the 10 seconds which the engine gives the peer for our SETTINGS
         */

        WHILE_STALLED_IN_MILLISECONDS = 3000U,
    };

    StalledPeer peer;

    const auto driver = makeDriver< BlockedWriteProbe >( peer.port() );
    const auto connection = om::qi< ClientConnection >( driver );

    const auto upload = RecordingSink::createInstance();
    const auto post = RecordingSink::createInstance();
    const auto del = RecordingSink::createInstance();
    const auto get = RecordingSink::createInstance();

    runDriver(
        driver,
        [ & ]() -> void
        {
            const EndsThePeer guard( peer );

            ( void ) submitTo(
                connection,
                requestTo( "/upload", "POST", std::string( BLOCKED_BODY_SIZE, 'u' ) ),
                upload
                );

            UTF_REQUIRE( driver -> waitForBigWrite( WHILE_STALLED_IN_MILLISECONDS ) );

            /*
             * The peer's SETTINGS have arrived, so the driver offers all but the one stream in use
             */

            const std::size_t slots = PlainDriver::ASSUMED_MAX_CONCURRENT_STREAMS - 1U;

            UTF_REQUIRE( waitForFreeSlots( connection, slots, WHILE_STALLED_IN_MILLISECONDS ) );

            const auto postHandle = submitTo( connection, requestTo( "/post", "POST", "a body" ), post );
            const auto delHandle = submitTo( connection, requestTo( "/delete", "DELETE" ), del );

            connection -> cancel( postHandle, asio::error::operation_aborted );
            connection -> cancel( delHandle, asio::error::operation_aborted );

            post -> waitForClosed( WHILE_STALLED_IN_MILLISECONDS );
            del -> waitForClosed( WHILE_STALLED_IN_MILLISECONDS );

            UTF_CHECK( waitForFreeSlots( connection, slots, WHILE_STALLED_IN_MILLISECONDS ) );

            peer.release();

            ( void ) submitTo( connection, requestTo( "/get" ), get );

            get -> waitForClosed();
            upload -> waitForClosed();

            UTF_REQUIRE( peer.roundTrip() );
        }
        );

    const auto seen = peer.seen();

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

    UTF_CHECK_EQUAL( pathsText( seen ), std::string( "/upload /get " ) );
    UTF_CHECK_EQUAL( seen.count( http2::Globals::FRAME_TYPE_RST_STREAM ), 0U );
    UTF_CHECK_EQUAL(
        seen.bodyOf( seen.streamOf( "/upload" ) ).size(),
        static_cast< std::size_t >( BLOCKED_BODY_SIZE )
        );

    UTF_CHECK_EQUAL( get -> status(), 200U );
    UTF_CHECK_EQUAL( upload -> status(), 200U );

    for( const auto& sink : { &post, &del } )
    {
        UTF_CHECK_EQUAL( ( *sink ) -> errorCode(), eh::error_code( asio::error::operation_aborted ) );
        UTF_CHECK( ( *sink ) -> isRetryable() );
    }
}

/**
 * @brief WHERE THE LINE IS: a cancel which reaches the mailbox once the strand has taken it, while the
 * same handler is still at work, is the cancel of an open request - the server gets the request, and
 * then its reset
 *
 * The first request's sink makes that cancel from inside applyCommands( ), behind the swap of the
 * mailbox
 */

UTF_AUTO_TEST_CASE( H2Driver_ACancelBehindTheMailboxResetsTests )
{
    using namespace bl;
    using namespace utest::h2waiting;

    DirectedPeer peer;

    const auto driver = makeDriver< PlainDriver >( peer.port() );
    const auto connection = om::qi< ClientConnection >( driver );

    const auto first = CancellingSink::createInstance();
    const auto second = RecordingSink::createInstance();

    first -> setConnection( connection.get() );

    const auto firstHandle = connection -> submit( requestTo( "/first" ), om::qi< ClientStreamEventSink >( first ) );
    const auto secondHandle = submitTo( connection, requestTo( "/second" ), second );

    first -> cancelsWhenClosed( secondHandle );

    connection -> cancel( firstHandle, asio::error::operation_aborted );

    runDriver(
        driver,
        [ & ]() -> void
        {
            const EndsThePeer guard( peer );

            first -> waitForClosed();
            second -> waitForClosed();

            UTF_REQUIRE( peer.roundTrip() );
        }
        );

    first -> setConnection( nullptr );

    const auto seen = peer.seen();

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

    UTF_CHECK_EQUAL( pathsText( seen ), std::string( "/second " ) );
    UTF_CHECK_EQUAL( seen.count( http2::Globals::FRAME_TYPE_RST_STREAM, seen.streamOf( "/second" ) ), 1U );

    UTF_CHECK_EQUAL( second -> errorCode(), eh::error_code( asio::error::operation_aborted ) );
    UTF_CHECK( ! second -> isRetryable() );
}

/**
 * @brief Whatever ends the connection, a request which was waiting was not sent and may be sent again,
 * and the one which was open is answered as that ending asks
 */

UTF_AUTO_TEST_CASE( H2Driver_AWaitingRequestIsRetryableOnEveryEndingTests )
{
    using namespace bl;
    using namespace utest::h2waiting;

    typedef om::ObjPtr< tasks::Task >                                           task_t;

    struct Row
    {
        const char*                                                             name;
        std::function< void ( DirectedPeer& peer, const task_t& task ) >        end;
        eh::error_code                                                          waitingCode;
        eh::error_code                                                          openCode;
    };

    const Row rows[] =
    {
        {
            "a GOAWAY which names the open stream as the last one",
            []( SAA_inout DirectedPeer& peer, SAA_in const task_t& /* task */ ) -> void
            {
                peer.send( DirectedPeer::goAway( 1U, http2::Globals::ERROR_CODE_NO_ERROR ) );
                peer.answer( 1U );
            },
            aborted(),
            eh::error_code()
        },
        {
            "a DATA frame on stream 0",
            []( SAA_inout DirectedPeer& peer, SAA_in const task_t& /* task */ ) -> void
            {
                peer.send( DirectedPeer::dataFrame( 0U, "x", false /* isLast */ ) );
            },
            aborted(),
            eh::errc::make_error_code( eh::errc::protocol_error )
        },
        {
            "no answer to a PING",
            []( SAA_inout DirectedPeer& peer, SAA_in const task_t& /* task */ ) -> void
            {
                peer.answerPings( false );
            },
            timedOut(),
            timedOut()
        },
        {
            "the peer closes",
            []( SAA_inout DirectedPeer& peer, SAA_in const task_t& /* task */ ) -> void
            {
                peer.endInOrder();
            },
            aborted(),
            aborted()
        },
        {
            "the connection's own task is cancelled",
            []( SAA_inout DirectedPeer& /* peer */, SAA_in const task_t& task ) -> void
            {
                task -> requestCancel();
            },
            aborted(),
            eh::error_code( asio::error::operation_aborted )
        },
    };

    for( const auto& row : rows )
    {
        UTF_MESSAGE( std::string( "The connection ends by: " ) + row.name );

        DirectedPeer::Options options;

        options.maxConcurrentStreams = 1U;

        DirectedPeer peer( options );

        Http2ConnectionConfig h2config;

        h2config.keepAliveInterval = time::milliseconds( 100 );
        h2config.keepAlivePingReplyTimeout = time::milliseconds( 1000 );

        const auto driver = makeDriver< PlainDriver >( peer.port(), h2config );
        const auto connection = om::qi< ClientConnection >( driver );

        const auto open = RecordingSink::createInstance();
        const auto waiting = RecordingSink::createInstance();
        const auto cancelled = RecordingSink::createInstance();

        /*
         * So that each records the state which the connection had published when it was answered
         */

        open -> setConnection( connection.get() );
        waiting -> setConnection( connection.get() );

        runDriver(
            driver,
            [ & ]() -> void
            {
                const EndsThePeer guard( peer );

                ( void ) submitTo( connection, requestTo( "/open" ), open );

                UTF_REQUIRE( peer.waitForRequests( 1U ) );
                UTF_REQUIRE( peer.waitForSettingsAcknowledged( 1U ) );

                /*
                 * The third request is only there to say that the second is in the driver's table:
                 * the mailbox is drained in order, so it is once the cancel of the third is answered
                 */

                ( void ) submitTo( connection, requestTo( "/waiting" ), waiting );

                connection -> cancel(
                    submitTo( connection, requestTo( "/cancelled" ), cancelled ),
                    asio::error::operation_aborted
                    );

                cancelled -> waitForClosed();

                row.end( peer, om::qi< tasks::Task >( driver ) );

                waiting -> waitForClosed();
                open -> waitForClosed();
            }
            );

        const auto seen = peer.seen();

        UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

        UTF_CHECK_EQUAL( pathsText( seen ), std::string( "/open " ) );
        UTF_CHECK_EQUAL( seen.openedOverTheLimit.value(), 0U );

        UTF_CHECK_EQUAL( waiting -> errorCode(), row.waitingCode );
        UTF_CHECK( waiting -> isRetryable() );

        UTF_CHECK_EQUAL( open -> errorCode(), row.openCode );
        UTF_CHECK( ! open -> isRetryable() );

        for( const auto& sink : { &open, &waiting } )
        {
            UTF_CHECK( ConnectionState::Ready != ( *sink ) -> stateOnClosed() );

            ( *sink ) -> setConnection( nullptr );
        }
    }
}

/**
 * @brief When the server ends the connection while a write is stuck, a request which waits is answered at
 * once and does not wait for that write
 */

UTF_AUTO_TEST_CASE( H2Driver_AWaitingRequestDoesNotWaitForAStuckWriteTests )
{
    using namespace bl;
    using namespace utest::h2waiting;

    enum : std::size_t
    {
        WHILE_STALLED_IN_MILLISECONDS = 3000U,
    };

    const std::pair< const char*, std::string > endings[] =
    {
        {
            "a GOAWAY which names the upload as the last stream",
            DirectedPeer::goAway( 1U, http2::Globals::ERROR_CODE_NO_ERROR )
        },
        { "a DATA frame on stream 0", DirectedPeer::dataFrame( 0U, "x", false /* isLast */ ) },
    };

    for( const auto& ending : endings )
    {
        UTF_MESSAGE( std::string( "The server sends " ) + ending.first );

        StalledPeer peer;

        const auto driver = makeDriver< BlockedWriteProbe >( peer.port() );
        const auto connection = om::qi< ClientConnection >( driver );

        const auto upload = RecordingSink::createInstance();
        const auto waiting = RecordingSink::createInstance();

        runDriver(
            driver,
            [ & ]() -> void
            {
                const EndsThePeer guard( peer );

                ( void ) submitTo(
                    connection,
                    requestTo( "/upload", "POST", std::string( BLOCKED_BODY_SIZE, 'u' ) ),
                    upload
                    );

                UTF_REQUIRE( driver -> waitForBigWrite( WHILE_STALLED_IN_MILLISECONDS ) );

                const std::size_t slots = PlainDriver::ASSUMED_MAX_CONCURRENT_STREAMS - 1U;

                UTF_REQUIRE( waitForFreeSlots( connection, slots, WHILE_STALLED_IN_MILLISECONDS ) );

                ( void ) submitTo( connection, requestTo( "/waiting" ), waiting );

                /*
                 * It is in the driver's table, and takes a slot there
                 */

                UTF_REQUIRE( waitForFreeSlots( connection, slots - 1U, WHILE_STALLED_IN_MILLISECONDS ) );

                peer.send( ending.second );

                waiting -> waitForClosed( WHILE_STALLED_IN_MILLISECONDS );
            }
            );

        UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

        UTF_CHECK_EQUAL( waiting -> errorCode(), aborted() );
        UTF_CHECK( waiting -> isRetryable() );
    }
}

/**
 * @brief No stream is opened over the limit the server has set, whichever way the limit moves and
 * however many requests come at once
 */

UTF_AUTO_TEST_CASE( H2Driver_StreamLimitOfThePeerIsKeptTests )
{
    using namespace bl;
    using namespace utest::h2waiting;

    DirectedPeer::Options options;

    options.maxConcurrentStreams = 1U;

    DirectedPeer peer( options );

    const auto driver = makeDriver< PlainDriver >( peer.port() );
    const auto connection = om::qi< ClientConnection >( driver );

    std::vector< om::ObjPtrCopyable< RecordingSink > > sinks;

    const auto submitMore = [ &connection, &sinks ]( SAA_in const std::size_t count ) -> void
    {
        for( std::size_t i = 0U; i < count; ++i )
        {
            const auto sink = RecordingSink::createInstance();

            sinks.push_back( om::ObjPtrCopyable< RecordingSink >( sink ) );

            ( void ) submitTo( connection, requestTo( "/" + std::to_string( sinks.size() ) ), sink );
        }
    };

    /*
     * Everything the driver has decided to send is at the peer, and this many streams are open there
     */

    const auto requireOpen = [ &peer ]( SAA_in const std::size_t requests, SAA_in const std::size_t open ) -> void
    {
        UTF_REQUIRE( peer.waitForRequests( requests ) );
        UTF_REQUIRE( peer.roundTrip() );

        const auto seen = peer.seen();

        UTF_REQUIRE_EQUAL( seen.openedOverTheLimit.value(), 0U );
        UTF_REQUIRE_EQUAL( seen.requests.size(), requests );
        UTF_REQUIRE_EQUAL( seen.openStreams.value(), open );
    };

    const auto answerNext = [ &peer ]( SAA_in const std::size_t index ) -> void
    {
        peer.answer( peer.seen().streamOf( "/" + std::to_string( index ) ) );
    };

    runDriver(
        driver,
        [ & ]() -> void
        {
            const EndsThePeer guard( peer );

            /*
             * A limit of 1: the first one is open, and the next ones go out one by one
             */

            submitMore( 1U );

            UTF_REQUIRE( peer.waitForSettingsAcknowledged( 1U ) );

            submitMore( 2U );

            requireOpen( 1U, 1U );

            for( std::size_t i = 1U; i <= 2U; ++i )
            {
                answerNext( i );

                requireOpen( i + 1U, 1U );
            }

            answerNext( 3U );

            /*
             * A limit of 0: nothing is opened. Then 2
             */

            peer.changeLimit( 0U );

            UTF_REQUIRE( peer.waitForSettingsAcknowledged( 2U ) );

            submitMore( 5U );

            requireOpen( 3U, 0U );

            peer.changeLimit( 2U );

            requireOpen( 5U, 2U );

            /*
             * Down to 1 with two streams open and three requests waiting: the next one goes out only
             * when both are over
             */

            peer.changeLimit( 1U );

            UTF_REQUIRE( peer.waitForSettingsAcknowledged( 4U ) );

            answerNext( 4U );

            requireOpen( 5U, 1U );

            for( std::size_t i = 5U; i <= 7U; ++i )
            {
                answerNext( i );

                requireOpen( i + 1U, 1U );
            }

            answerNext( 8U );

            /*
             * Twenty at once against a limit of 2
             */

            peer.changeLimit( 2U );

            UTF_REQUIRE( peer.waitForSettingsAcknowledged( 5U ) );

            submitMore( 20U );

            for( std::size_t i = 9U; i <= 28U; ++i )
            {
                requireOpen( std::min< std::size_t >( i + 1U, 28U ), i < 28U ? 2U : 1U );

                answerNext( i );
            }

            for( const auto& sink : sinks )
            {
                sink -> waitForClosed();
            }
        }
        );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

    for( const auto& sink : sinks )
    {
        UTF_CHECK_EQUAL( sink -> status(), 200U );
        UTF_CHECK_EQUAL( sink -> errorCode(), eh::error_code() );
    }
}

/**
 * @brief A command which throws ends the connection, and the requests which came behind it in the same
 * batch are answered: nothing of them was sent, so they may be sent again
 */

UTF_AUTO_TEST_CASE( H2Driver_ACommandWhichThrowsLosesNoRequestTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::h2waiting;

    DirectedPeer peer;

    const auto driver = makeDriver< ThrowingCommandProbe >( peer.port() );
    const auto connection = om::qi< ClientConnection >( driver );

    const auto underway = RecordingSink::createInstance();
    const auto first = RecordingSink::createInstance();
    const auto second = RecordingSink::createInstance();

    first -> setConnection( connection.get() );
    second -> setConnection( connection.get() );

    runDriver(
        driver,
        [ & ]() -> void
        {
            const EndsThePeer guard( peer );

            const auto handle = submitTo( connection, requestTo( "/underway" ), underway );

            UTF_REQUIRE( peer.waitForRequests( 1U ) );

            driver -> arm( handle, first, second );

            peer.send( DirectedPeer::okHeaders( 1U, false /* isLast */ ) );
            peer.send( DirectedPeer::dataFrame( 1U, "five!", false /* isLast */ ) );

            /*
             * The write which acknowledges this is where the probe puts its commands into the mailbox
             */

            peer.send(
                utest::h2peer::frameOctets( http2::Globals::FRAME_TYPE_PING, 0U, 0U, std::string( 8U, 'p' ) )
                );

            first -> waitForClosed( UNAIDED_END_IN_MILLISECONDS );
            second -> waitForClosed( UNAIDED_END_IN_MILLISECONDS );

            underway -> waitForClosed();
        }
        );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

    const auto message = chkTaskFailed( om::qi< Task >( driver ) );

    UTF_CHECK( std::string::npos != message.find( "More octets were acknowledged" ) );

    UTF_CHECK_EQUAL( pathsText( peer.seen() ), std::string( "/underway " ) );

    for( const auto& sink : { &first, &second } )
    {
        UTF_CHECK_EQUAL( ( *sink ) -> errorCode(), aborted() );
        UTF_CHECK( ( *sink ) -> isRetryable() );
        UTF_CHECK( ConnectionState::Ready != ( *sink ) -> stateOnClosed() );

        /*
         * They were left over because of what the command threw, and are told that. It is a copy: what was thrown goes
         * on to the connection's own failure, which is added to while this one is on its way to another thread
         */

        const auto cause = ( *sink ) -> cause();

        UTF_REQUIRE( cause );
        UTF_CHECK( std::string::npos != eh::diagnostic_information( cause ).find( "More octets were acknowledged" ) );
        UTF_CHECK( om::qi< Task >( driver ) -> exception() != cause );

        ( *sink ) -> setConnection( nullptr );
    }

    UTF_CHECK( first -> cause() != second -> cause() );

    /*
     * The one under way is answered by the end of the connection, whose failure says it
     */

    UTF_CHECK( ! underway -> cause() );
    UTF_CHECK( underway -> errorCode() );
    UTF_CHECK( ! underway -> isRetryable() );
}

/**
 * @brief The handles grow in the order in which the requests are queued, whichever threads submit
 */

UTF_AUTO_TEST_CASE( H2Driver_HandlesFollowTheQueueTests )
{
    using namespace bl;
    using namespace utest::h2waiting;

    enum : std::size_t
    {
        REQUESTS_PER_THREAD = 1000U,
    };

    DirectedPeer peer;

    const auto driver = makeDriver< PlainDriver >( peer.port() );
    const auto connection = om::qi< ClientConnection >( driver );

    const auto sink = RecordingSink::createInstance();

    typedef std::map< stream_handle_t, std::string >                            paths_t;

    paths_t submitted[ 2 ];

    {
        const auto submitAll = [ &connection, &sink ]( SAA_in const std::string& name, SAA_out paths_t& paths ) -> void
        {
            for( std::size_t i = 0U; i < REQUESTS_PER_THREAD; ++i )
            {
                const auto path = "/" + name + "/" + std::to_string( i );

                paths[ connection -> submit( requestTo( path ), om::qi< ClientStreamEventSink >( sink ) ) ] = path;
            }
        };

        os::thread other( [ & ]() -> void { submitAll( "b", submitted[ 1 ] ); } );

        submitAll( "a", submitted[ 0 ] );

        other.join();
    }

    runDriver(
        driver,
        [ & ]() -> void
        {
            const EndsThePeer guard( peer );

            UTF_REQUIRE( peer.waitForRequests( 2U * REQUESTS_PER_THREAD ) );
        }
        );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

    submitted[ 0 ].insert( submitted[ 1 ].begin(), submitted[ 1 ].end() );

    const auto paths = peer.seen().paths();

    UTF_REQUIRE_EQUAL( submitted[ 0 ].size(), 2U * REQUESTS_PER_THREAD );
    UTF_REQUIRE_EQUAL( paths.size(), submitted[ 0 ].size() );

    std::size_t outOfOrder = 0U;
    std::size_t i = 0U;

    for( const auto& pair : submitted[ 0 ] )
    {
        if( pair.second != paths[ i++ ] )
        {
            ++outOfOrder;
        }
    }

    UTF_CHECK_EQUAL( outOfOrder, 0U );
}

/**
 * @brief A request at fault is refused for good and not offered for a retry, and the connection it was
 * put on goes on: it ends by its idle timer
 */

UTF_AUTO_TEST_CASE( H2Driver_AMalformedRequestIsNotRetryableTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::h2waiting;

    DirectedPeer peer;

    Http2ConnectionConfig h2config;

    h2config.idleTimeout = time::milliseconds( 1000 );

    const auto driver = makeDriver< MalformedRequestProbe >( peer.port(), h2config );

    const auto sink = RecordingSink::createInstance();

    runDriver(
        driver,
        [ & ]() -> void
        {
            /*
             * Only now, since a connection arms its idle timer once more at the end of its opening.
             * This request disarms it, and what has to arm it again is the refusal
             */

            UTF_REQUIRE( peer.waitForSettingsAcknowledged( 1U ) );

            driver -> submitWithoutAScheme( sink );

            sink -> waitForClosed();

            UTF_REQUIRE(
                peer.waitFor(
                    []( SAA_in const PeerSeen& seen ) -> bool
                    {
                        return 0U != seen.count( http2::Globals::FRAME_TYPE_GOAWAY );
                    }
                    )
                );
        }
        );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

    chkTaskSucceeded( om::qi< Task >( driver ) );

    UTF_CHECK_EQUAL( peer.seen().requests.size(), 0U );

    UTF_CHECK_EQUAL( sink -> errorCode(), eh::errc::make_error_code( eh::errc::invalid_argument ) );
    UTF_CHECK( ! sink -> isRetryable() );
}

/**
 * @brief A connection whose only request was cancelled while it waited is idle again, and ends by its
 * idle timer. The server allows no stream, so the request waits for certain
 */

UTF_AUTO_TEST_CASE( H2Driver_ACancelOfAWaitingRequestLeavesAnIdleConnectionTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::h2waiting;

    DirectedPeer::Options options;

    options.maxConcurrentStreams = 0U;

    DirectedPeer peer( options );

    Http2ConnectionConfig h2config;

    h2config.idleTimeout = time::milliseconds( 1000 );

    const auto driver = makeDriver< PlainDriver >( peer.port(), h2config );
    const auto connection = om::qi< ClientConnection >( driver );

    const auto sink = RecordingSink::createInstance();

    runDriver(
        driver,
        [ & ]() -> void
        {
            UTF_REQUIRE( peer.waitForSettingsAcknowledged( 1U ) );

            connection -> cancel(
                submitTo( connection, requestTo( "/waiting" ), sink ),
                asio::error::operation_aborted
                );

            sink -> waitForClosed();

            UTF_REQUIRE(
                peer.waitFor(
                    []( SAA_in const PeerSeen& seen ) -> bool
                    {
                        return 0U != seen.count( http2::Globals::FRAME_TYPE_GOAWAY );
                    }
                    )
                );
        }
        );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

    chkTaskSucceeded( om::qi< Task >( driver ) );

    UTF_CHECK_EQUAL( peer.seen().requests.size(), 0U );
}

/**
 * @brief An upload handed over in several blocks arrives whole and in order, each block taken from its
 * own beginning, and ends once
 *
 * The blocks are pushed unasked. The window ends inside the second one, and an empty block lies between.
 * In the last round the server allows no stream until they are all handed over, so the driver keeps them
 * for a request which waits
 */

UTF_AUTO_TEST_CASE( H2Driver_AnUploadOfSeveralBlocksArrivesWholeTests )
{
    using namespace bl;
    using namespace utest::h2waiting;

    const std::pair< bool, bool > rounds[] = { { false, false }, { true, false }, { true, true } };

    for( const auto& round : rounds )
    {
        const bool isEndAlone = round.first;
        const bool isWaiting = round.second;

        UTF_MESSAGE(
            std::string( isEndAlone ? "The end comes alone" : "The end comes with the last block" ) +
            ( isWaiting ? ", and the request waits" : "" )
            );

        DirectedPeer::Options options;

        options.isAnswering = true;
        options.maxConcurrentStreams = isWaiting ? 0U : 1U;
        options.settings = DirectedPeer::settingOctets(
            static_cast< std::uint16_t >( http2::Globals::SETTINGS_INITIAL_WINDOW_SIZE ),
            70U
            );

        DirectedPeer peer( options );

        const auto driver = makeDriver< PlainDriver >( peer.port() );
        const auto connection = om::qi< ClientConnection >( driver );

        const auto sink = RecordingSink::createInstance();

        const std::string blocks[] =
        {
            std::string( 50U, 'a' ) + "|",
            std::string( 90U, 'b' ) + "|",
            std::string( 30U, 'c' ) + "|",
        };

        runDriver(
            driver,
            [ & ]() -> void
            {
                const EndsThePeer guard( peer );

                /*
                 * The window counts for a stream opened after it was acknowledged
                 */

                UTF_REQUIRE( peer.waitForSettingsAcknowledged( 1U ) );

                auto request = requestTo( "/blocks", "POST" );

                request.bodySource(
                    om::ObjPtrCopyable< httpclient::BodySource >(
                        om::qi< httpclient::BodySource >( StubBodySource::createInstance() )
                        )
                    );

                const auto handle = submitTo( connection, request, sink );

                connection -> provideBody( handle, blockBehind( 3U, blocks[ 0 ] ), false /* endStream */ );
                connection -> provideBody( handle, blockBehind( 7U, std::string() ), false /* endStream */ );
                connection -> provideBody( handle, blockBehind( 1U, blocks[ 1 ] ), false /* endStream */ );
                connection -> provideBody( handle, blockBehind( 9U, blocks[ 2 ] ), ! isEndAlone );

                if( isEndAlone )
                {
                    connection -> provideBody( handle, nullptr, true /* endStream */ );
                }

                if( isWaiting )
                {
                    UTF_REQUIRE( peer.roundTrip() );
                    UTF_CHECK_EQUAL( peer.seen().requests.size(), 0U );

                    peer.changeLimit( 1U );
                }

                sink -> waitForClosed();
            }
            );

        const auto seen = peer.seen();

        UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

        UTF_CHECK_EQUAL( seen.bodyOf( 1U ), blocks[ 0 ] + blocks[ 1 ] + blocks[ 2 ] );
        UTF_CHECK_EQUAL( sink -> status(), 200U );

        std::size_t ends = 0U;
        bool isLastFrameTheEnd = false;

        for( const auto& frame : seen.frames )
        {
            if( http2::Globals::FRAME_TYPE_DATA == frame.type.value() )
            {
                isLastFrameTheEnd = frame.has( http2::Globals::FRAME_FLAG_END_STREAM );

                ends += isLastFrameTheEnd ? 1U : 0U;
            }
        }

        UTF_CHECK_EQUAL( ends, 1U );
        UTF_CHECK( isLastFrameTheEnd );
    }
}

#endif /* __UTEST_TESTHTTP2DRIVERWAITINGREQUESTS_H_ */
