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
#ifndef __UTEST_TESTHTTP2DRIVERENDINGS_H_
#define __UTEST_TESTHTTP2DRIVERENDINGS_H_

#include <baselib/http2/Http2ConnectionTask.h>
#include <baselib/http2/Globals.h>

#include <baselib/tasks/Task.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include <utests/baselib/Http2DirectedPeer.h>
#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * How the end of a connection answers a request whose response is there already - findings 4 and 12 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-24 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * A server may answer in full while the request's body is still on its way, and then close. The
 * response is complete then, so the request has succeeded, whatever became of the connection.
 */

namespace utest
{
    namespace h2endings
    {
        using namespace utest::h2driver;

        /**
         * @brief A driver to which a case can hand a read which has failed
         */

        template
        <
            typename E = void
        >
        class FailingReadProbeT : public DriverProbeT< plain_policy_t >
        {
            BL_DECLARE_OBJECT_IMPL( FailingReadProbeT )

        public:

            typedef FailingReadProbeT< E >                                      this_type;
            typedef DriverProbeT< plain_policy_t >                              base_type;

            typedef bl::om::ObjPtrCopyable< this_type, bl::tasks::Task >        self_ref_t;

        protected:

            FailingReadProbeT(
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

            void onFailedRead( SAA_in const bl::eh::error_code& ec ) NOEXCEPT
            {
                base_type::onRead( ec, 0U );
            }

        public:

            /**
             * @brief onRead( ) completes the operation begun here, as it does for a read of the driver's
             */

            void failARead( SAA_in const bl::eh::error_code& ec )
            {
                base_type::beginOperation();

                base_type::postToStrand(
                    bl::cpp::bind( &this_type::onFailedRead, self_ref_t::acquireRef( this ), ec )
                    );
            }
        };

        typedef bl::om::ObjectImpl< FailingReadProbeT<> >                       FailingReadProbe;
        typedef bl::om::ObjPtr< FailingReadProbe >                              driver_t;

        /**
         * @brief One way for a connection to end, and the code with which it answers a request which it
         * cuts off
         */

        struct Ending
        {
            const char*                                                         name;
            std::function< void ( DirectedPeer& peer, const driver_t& driver ) > end;
            bl::eh::error_code                                                  errorCode;
        };

        inline auto endings() -> std::vector< Ending >
        {
            const auto aborted = bl::eh::errc::make_error_code( bl::eh::errc::connection_aborted );
            const auto timedOut = bl::eh::errc::make_error_code( bl::eh::errc::timed_out );

            std::vector< Ending > result;

            result.push_back(
                Ending{
                    "the peer closes in order",
                    []( SAA_inout DirectedPeer& peer, SAA_in const driver_t& /* driver */ ) -> void
                    {
                        peer.endInOrder();
                    },
                    aborted
                    }
                );

            result.push_back(
                Ending{
                    "the peer resets",
                    []( SAA_inout DirectedPeer& peer, SAA_in const driver_t& /* driver */ ) -> void
                    {
                        peer.reset();
                    },
                    aborted
                    }
                );

            result.push_back(
                Ending{
                    "the peer stops answering PINGs",
                    []( SAA_inout DirectedPeer& peer, SAA_in const driver_t& /* driver */ ) -> void
                    {
                        peer.answerPings( false );
                    },
                    timedOut
                    }
                );

            result.push_back(
                Ending{
                    "the connection's own task is cancelled",
                    []( SAA_inout DirectedPeer& /* peer */, SAA_in const driver_t& driver ) -> void
                    {
                        driver -> requestCancel();
                    },
                    bl::asio::error::operation_aborted
                    }
                );

            result.push_back(
                Ending{
                    "a read fails in another way",
                    [ timedOut ]( SAA_inout DirectedPeer& /* peer */, SAA_in const driver_t& driver ) -> void
                    {
                        driver -> failARead( timedOut );
                    },
                    timedOut
                    }
                );

            return result;
        }

        /**
         * @brief Sends a request whose upload never ends, lets the peer answer it with 'response' on
         * stream 1, and then ends the connection
         *
         * The connection ends only after a round trip, so the driver has read and delivered all of the
         * response before
         */

        inline auto answerThenEnd(
            SAA_in          const std::string&                                  response,
            SAA_in          const Ending&                                       ending
            )
            -> bl::om::ObjPtr< RecordingSink >
        {
            using namespace bl;

            DirectedPeer peer;

            Http2ConnectionConfig h2config;

            h2config.keepAliveInterval = time::milliseconds( 50 );
            h2config.keepAlivePingReplyTimeout = time::milliseconds( 500 );

            const auto driver = makeDriver< FailingReadProbe >( peer.port(), h2config );
            const auto connection = om::qi< ClientConnection >( driver );

            auto sink = RecordingSink::createInstance();

            /*
             * So that it records the state which the connection had published when it was answered
             */

            sink -> setConnection( connection.get() );

            runDriver(
                driver,
                [ & ]() -> void
                {
                    const EndsThePeer guard( peer );

                    auto request = requestTo( "/upload", "POST" );

                    request.bodySource(
                        om::ObjPtrCopyable< httpclient::BodySource >(
                            om::qi< httpclient::BodySource >( StubBodySource::createInstance() )
                            )
                        );

                    ( void ) submitTo( connection, request, sink );

                    UTF_REQUIRE( peer.waitForRequests( 1U ) );

                    peer.send( response );

                    UTF_REQUIRE( peer.roundTrip() );

                    ending.end( peer, driver );

                    sink -> waitForClosed();
                }
                );

            sink -> setConnection( nullptr );

            UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

            return sink;
        }

        /**
         * @brief A header block with one literal field, never in the table, so that no state builds up
         */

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
            SAA_in          const std::string&                                  block,
            SAA_in          const bool                                          isLast
            )
            -> std::string
        {
            return h2peer::frameOctets(
                bl::http2::Globals::FRAME_TYPE_HEADERS,
                static_cast< std::uint8_t >(
                    bl::http2::Globals::FRAME_FLAG_END_HEADERS |
                    ( isLast ? bl::http2::Globals::FRAME_FLAG_END_STREAM : bl::http2::Globals::FRAME_FLAG_NONE )
                    ),
                1U /* streamId */,
                block
                );
        }

        /**
         * @brief A driver which a case can have end a write the way the peer's close ends one, and which
         * submits a request right behind that
         *
         * Only the completion is simulated, and the socket goes on working. A real one is followed by the
         * end of the read within microseconds, and what the case is about lies between the two. Both steps
         * are taken in one handler on the strand, so nothing of the driver's can come between them
         */

        template
        <
            typename E = void
        >
        class PeerGoneOnWriteProbeT : public DriverProbeT< plain_policy_t >
        {
            BL_DECLARE_OBJECT_IMPL( PeerGoneOnWriteProbeT )

        public:

            typedef PeerGoneOnWriteProbeT< E >                                  this_type;
            typedef DriverProbeT< plain_policy_t >                              base_type;

            typedef bl::om::ObjPtrCopyable< this_type, bl::tasks::Task >        self_ref_t;

        protected:

            bl::om::ObjPtrCopyable< RecordingSink >                             m_lateSink;
            bl::cpp::ScalarTypeIniter< std::size_t >                            m_slotsBehindIt;

            PeerGoneOnWriteProbeT(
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

            void onWriteEnded() NOEXCEPT
            {
                base_type::onWrite( bl::asio::error::make_error_code( bl::asio::error::broken_pipe ), 0U );

                m_slotsBehindIt = base_type::freeStreamSlots();

                ( void ) base_type::submit( requestTo( "/late" ), bl::om::qi< ClientStreamEventSink >( m_lateSink ) );
            }

        public:

            /**
             * @brief onWrite( ) completes the operation begun here, as it does for a write of the driver's
             */

            void endAWriteThenSubmit( SAA_in const bl::om::ObjPtr< RecordingSink >& lateSink )
            {
                m_lateSink = lateSink;

                base_type::beginOperation();

                base_type::postToStrand(
                    bl::cpp::bind( &this_type::onWriteEnded, self_ref_t::acquireRef( this ) )
                    );
            }

            /**
             * @brief How many slots were offered behind that write, ahead of the request - read by the case
             * once the request has been answered
             */

            std::size_t slotsBehindIt() const NOEXCEPT
            {
                return m_slotsBehindIt;
            }
        };

        typedef bl::om::ObjectImpl< PeerGoneOnWriteProbeT<> >                   PeerGoneOnWriteProbe;

        /**
         * @brief A driver whose cancel finds no read to end
         *
         * That happens when a read has completed and its handler still waits for its turn on the strand:
         * the socket has nothing registered then, and a cancel is issued only once. Leaving the socket's
         * part out makes it happen on every run
         */

        template
        <
            typename E = void
        >
        class LostCancelProbeT : public DriverProbeT< plain_policy_t >
        {
            BL_DECLARE_OBJECT_IMPL( LostCancelProbeT )

        public:

            typedef DriverProbeT< plain_policy_t >                              base_type;

        protected:

            LostCancelProbeT(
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

            virtual void cancelTask() OVERRIDE
            {
            }
        };

        typedef bl::om::ObjectImpl< LostCancelProbeT<> >                        LostCancelProbe;

    } // h2endings

} // utest

/**
 * @brief A response which is complete stays a success when the connection ends behind it, although the
 * request's upload has not
 */

UTF_AUTO_TEST_CASE( H2Driver_ACompleteResponseSurvivesThePeersCloseTests )
{
    using namespace bl;
    using namespace utest::h2endings;

    struct Response
    {
        const char*                                                             name;
        std::string                                                             octets;
        std::string                                                             body;
    };

    const Response responses[] =
    {
        {
            "data",
            DirectedPeer::okHeaders( 1U, false ) + DirectedPeer::dataFrame( 1U, "hello", true ),
            "hello"
        },
        {
            "an empty DATA frame",
            DirectedPeer::okHeaders( 1U, false ) + DirectedPeer::dataFrame( 1U, "hello", false ) +
                DirectedPeer::dataFrame( 1U, std::string(), true ),
            "hello"
        },
        {
            "trailers",
            DirectedPeer::okHeaders( 1U, false ) + DirectedPeer::dataFrame( 1U, "hello", false ) +
                headersFrame( literalField( "x-checksum", "1" ), true ),
            "hello"
        },
        {
            "its HEADERS",
            DirectedPeer::okHeaders( 1U, true ),
            std::string()
        },
    };

    for( const auto& ending : endings() )
    {
        for( const auto& response : responses )
        {
            UTF_MESSAGE( std::string( "The response ends with " ) + response.name + ", and then " + ending.name );

            const auto sink = answerThenEnd( response.octets, ending );

            UTF_CHECK_EQUAL( sink -> errorCode(), eh::error_code() );
            UTF_CHECK( ! sink -> isRetryable() );
            UTF_CHECK_EQUAL( sink -> status(), 200U );
            UTF_CHECK_EQUAL( sink -> body(), response.body );

            /*
             * A success gives its slot back like any other, so what the pool reads by then has to say
             * that the connection is no longer one to use
             */

            UTF_CHECK( ConnectionState::Ready != sink -> stateOnClosed() );
        }
    }
}

/**
 * @brief THE CONTROL: a response which is cut off is a failure, whichever way the connection ends
 */

UTF_AUTO_TEST_CASE( H2Driver_ACutResponseStaysAFailureTests )
{
    using namespace bl;
    using namespace utest::h2endings;

    const auto response =
        headersFrame( utest::h2peer::rawOctets( { 0x88 } ) + literalField( "content-length", "10" ), false ) +
        DirectedPeer::dataFrame( 1U, "hello", false );

    /*
     * And where the server gives up this response alone. That is no cancel of ours
     */

    auto all = endings();

    all.push_back(
        Ending{
            "the peer gives the stream up",
            []( SAA_inout DirectedPeer& peer, SAA_in const driver_t& /* driver */ ) -> void
            {
                peer.send(
                    utest::h2peer::frameOctets(
                        http2::Globals::FRAME_TYPE_RST_STREAM,
                        0U,
                        1U /* streamId */,
                        utest::h2peer::uint32Octets( http2::Globals::ERROR_CODE_CANCEL )
                        )
                    );
            },
            eh::errc::make_error_code( eh::errc::connection_aborted )
            }
        );

    for( const auto& ending : all )
    {
        UTF_MESSAGE( std::string( "Half of the declared body has come, and then " ) + ending.name );

        const auto sink = answerThenEnd( response, ending );

        UTF_CHECK_EQUAL( sink -> errorCode(), ending.errorCode );
        UTF_CHECK( ! sink -> isRetryable() );
        UTF_CHECK_EQUAL( sink -> body(), std::string( "hello" ) );
    }
}

/**
 * @brief The request which takes the last stream a connection may open is served, and one which came with
 * it goes back unsent
 *
 * Both are there before the connection is up, so one pass of the driver opens the first and finds out
 * that it cannot open the second
 */

UTF_AUTO_TEST_CASE( H2Driver_ARequestBehindTheLastStreamGoesBackTests )
{
    using namespace bl;
    using namespace utest::h2endings;

    DirectedPeer::Options options;

    options.isAnswering = true;

    DirectedPeer peer( options );

    Http2ConnectionConfig h2config;

    /*
     * All of the identifiers but one
     */

    h2config.limits.drainingReserve = ( http2::Globals::MAX_STREAM_ID - 1U ) / 2U;

    const auto driver = makeDriver< PlainDriver >( peer.port(), h2config );
    const auto connection = om::qi< ClientConnection >( driver );

    const auto last = RecordingSink::createInstance();
    const auto behind = RecordingSink::createInstance();

    ( void ) submitTo( connection, requestTo( "/last" ), last );
    ( void ) submitTo( connection, requestTo( "/behind" ), behind );

    runDriver(
        driver,
        [ & ]() -> void
        {
            last -> waitForClosed();
            behind -> waitForClosed();
        }
        );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

    /*
     * It drained and ended by itself
     */

    chkTaskSucceeded( om::qi< tasks::Task >( driver ) );

    UTF_CHECK_EQUAL( peer.seen().requests.size(), 1U );

    UTF_CHECK_EQUAL( last -> errorCode(), eh::error_code() );
    UTF_CHECK_EQUAL( last -> status(), 200U );

    UTF_CHECK_EQUAL( behind -> errorCode(), eh::errc::make_error_code( eh::errc::connection_aborted ) );
    UTF_CHECK( behind -> isRetryable() );
}

/**
 * @brief Between a write which the peer's close ended and the read which says so, no slot is offered and
 * nothing is opened: a request which comes then is not sent into a dead connection, and goes back
 *
 * What the peer had sent before it closed is still read, so the open request gets its answer
 */

UTF_AUTO_TEST_CASE( H2Driver_NothingIsOpenedBehindAWriteThePeerEndedTests )
{
    using namespace bl;
    using namespace utest::h2endings;

    DirectedPeer::Options options;

    options.maxConcurrentStreams = 2U;

    DirectedPeer peer( options );

    const auto driver = makeDriver< PeerGoneOnWriteProbe >( peer.port() );
    const auto connection = om::qi< ClientConnection >( driver );

    const auto open = RecordingSink::createInstance();
    const auto late = RecordingSink::createInstance();

    runDriver(
        driver,
        [ & ]() -> void
        {
            const EndsThePeer guard( peer );

            ( void ) submitTo( connection, requestTo( "/open" ), open );

            UTF_REQUIRE( peer.waitForRequests( 1U ) );
            UTF_REQUIRE( peer.waitForSettingsAcknowledged( 1U ) );
            UTF_REQUIRE( waitForFreeSlots( connection, 1U ) );

            driver -> endAWriteThenSubmit( late );

            late -> waitForClosed();

            UTF_CHECK_EQUAL( driver -> slotsBehindIt(), 0U );

            peer.answer( 1U );

            open -> waitForClosed();

            UTF_REQUIRE( peer.roundTrip() );
        }
        );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

    UTF_CHECK_EQUAL( peer.seen().requests.size(), 1U );

    UTF_CHECK_EQUAL( late -> errorCode(), eh::errc::make_error_code( eh::errc::connection_aborted ) );
    UTF_CHECK( late -> isRetryable() );

    /*
     * And it is told what the write has found out
     */

    UTF_REQUIRE( late -> cause() );

    UTF_CHECK(
        std::string::npos !=
            eh::diagnostic_information( late -> cause() ).find( "The server closed the connection before it answered" )
        );

    UTF_CHECK_EQUAL( open -> errorCode(), eh::error_code() );
    UTF_CHECK_EQUAL( open -> status(), 200U );
}

/**
 * @brief A cancel of the connection's own task which found no read to end is not lost: the next read which
 * completes ends the task, whatever it brings
 */

UTF_AUTO_TEST_CASE( H2Driver_ACancelWhichFoundNoReadEndsTheTaskTests )
{
    using namespace bl;
    using namespace utest::h2endings;

    DirectedPeer peer;

    const auto driver = makeDriver< LostCancelProbe >( peer.port() );
    const auto connection = om::qi< ClientConnection >( driver );
    const auto task = om::qi< tasks::Task >( driver );

    const auto open = RecordingSink::createInstance();

    runDriver(
        driver,
        [ & ]() -> void
        {
            const EndsThePeer guard( peer );

            ( void ) submitTo( connection, requestTo( "/open" ), open );

            UTF_REQUIRE( peer.waitForRequests( 1U ) );
            UTF_REQUIRE( peer.roundTrip() );

            task -> requestCancel();

            /*
             * A frame which the driver answers with nothing, since the end of a write would do as well
             */

            peer.send( DirectedPeer::okHeaders( 1U, false /* isLast */ ) );

            open -> waitForClosed();
        }
        );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

    ( void ) chkTaskFailed( task );

    UTF_CHECK_EQUAL( open -> errorCode(), eh::error_code( asio::error::operation_aborted ) );
    UTF_CHECK_EQUAL( open -> status(), 0U );
}

#endif /* __UTEST_TESTHTTP2DRIVERENDINGS_H_ */
