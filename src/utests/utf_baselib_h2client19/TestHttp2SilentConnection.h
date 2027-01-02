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

#ifndef __UTEST_TESTHTTP2SILENTCONNECTION_H_
#define __UTEST_TESTHTTP2SILENTCONNECTION_H_

#include <baselib/http2/Http2ConnectionTask.h>
#include <baselib/http2/Http2Profile.h>
#include <baselib/http2/Globals.h>

#include <baselib/tasks/Task.h>
#include <baselib/tasks/TimerArming.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/Http2BlockedWriteTestUtils.h>
#include <utests/baselib/Http2DirectedPeer.h>
#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Utf.h>
#include <utests/baselib/UtfConcurrent.h>

/************************************************************************
 * A connection on which a request timed out while the server said nothing - findings 2 and 29 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-28 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * The driver asks the server with a PING whether it is still there, and takes no request until it hears
 * something. It looks at what came since the request's headers went out, or since the last event of its
 * response, so every case first has one request served: with it everything has been read which the peer
 * sends by itself, and from then on nothing comes but what the case sends
 */

namespace utest
{
    namespace h2silent
    {
        using namespace utest::h2driver;

        using bl::http2::LivenessCheck;

        /**
         * @brief A driver which tells the state of its check, and whose timer handlers a case can call
         */

        template
        <
            typename E = void
        >
        class LivenessProbeT : public DriverProbeT< plain_policy_t >
        {
            BL_DECLARE_OBJECT_IMPL( LivenessProbeT )

        public:

            typedef LivenessProbeT< E >                                         this_type;
            typedef DriverProbeT< plain_policy_t >                              base_type;

            typedef bl::om::ObjPtrCopyable< this_type, bl::tasks::Task >        self_ref_t;
            typedef bl::tasks::TimerArming::number_t                            number_t;

        protected:

            /**
             * @brief How many requests wait in the driver, as the strand has found it
             */

            struct Waiting
            {
                utest::TestSignal                                               isCounted;
                std::atomic< std::size_t >                                      count;

                Waiting()
                    :
                    count( 0U )
                {
                }
            };

            mutable bl::os::condition_variable                                  m_cvLateExpiries;
            bl::cpp::ScalarTypeIniter< std::size_t >                            m_lateExpiries;
            bl::cpp::ScalarTypeIniter< bool >                                   m_isEndSeenFirst;

            LivenessProbeT(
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

            virtual void onWriteScheduled(
                SAA_in          const bl::http2::Session::wire_buffer_t&        buffer
                ) OVERRIDE
            {
                base_type::onWriteScheduled( buffer );

                if( m_isEndSeenFirst && base_type::m_session -> isClosed() )
                {
                    m_isEndSeenFirst = false;

                    base_type::beginOperation();

                    base_type::postToStrand(
                        bl::cpp::bind( &this_type::onEndOfTheStream, self_ref_t::acquireRef( this ) )
                        );
                }
            }

            void onEndOfTheStream() NOEXCEPT
            {
                base_type::onRead( bl::asio::error::make_error_code( bl::asio::error::eof ), 0U );
            }

            void onLatePingDeadline( SAA_in const number_t number ) NOEXCEPT
            {
                base_type::onPingDeadline( number, bl::eh::error_code() );

                countLateExpiry();
            }

            void onDrainDeadlineOfAClose() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                {
                    BL_MUTEX_GUARD( base_type::m_lock );

                    base_type::closeGracefully();
                }

                base_type::onDrainDeadline( bl::eh::error_code() );

                BL_NOEXCEPT_END()
            }

            void onLateKeepAlive( SAA_in const number_t number ) NOEXCEPT
            {
                base_type::onKeepAlive( number, bl::eh::error_code() );

                countLateExpiry();
            }

            void onLatePingDeadlineOfAClose( SAA_in const number_t number ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                {
                    BL_MUTEX_GUARD( base_type::m_lock );

                    base_type::closeGracefully();

                    base_type::pumpWrites();
                }

                onLatePingDeadline( number );

                BL_NOEXCEPT_END()
            }

            void countLateExpiry() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                BL_MUTEX_GUARD( base_type::m_lock );

                ++m_lateExpiries.lvalue();

                m_cvLateExpiries.notify_all();

                BL_NOEXCEPT_END()
            }

            void onCountWaiting( SAA_in const std::shared_ptr< Waiting >& waiting ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN()

                waiting -> count = base_type::m_waiting.size();

                waiting -> isCounted.signal();

                BL_TASKS_HANDLER_END_MULTIOP()
            }

        public:

            /**
             * @brief The driver hears that the server has closed ahead of the end of the write which has the GOAWAY of
             * a connection error. A real close comes at any time, and here it is queued on the strand before that
             * write is started, so this happens on every run. onRead( ) completes the operation begun for it
             */

            void seeTheEndFirst()
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                m_isEndSeenFirst = true;
            }

            bool isPingOutstanding() const
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                return base_type::m_isPingOutstanding;
            }

            /**
             * @brief The number of the deadline which was armed last for a PING. Each arming, and each
             * cancel, moves it
             */

            number_t pingDeadline() const
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                return base_type::m_pingArming.current();
            }

            number_t keepAlive() const
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                return base_type::m_keepAliveArming.current();
            }

            /**
             * @brief Waits, BOUNDED, until so many of the late expiries below were handled
             */

            bool waitForLateExpiries( SAA_in const std::size_t count ) const
            {
                bl::os::mutex_unique_lock guard( base_type::m_lock );

                return m_cvLateExpiries.wait_for(
                    guard,
                    bl::os::chrono::milliseconds( static_cast< std::size_t >( DEFAULT_WAIT_IN_MILLISECONDS ) ),
                    [ this, count ]() -> bool
                    {
                        return count == m_lateExpiries;
                    }
                    );
            }

            /**
             * @brief How many requests wait in the driver. It is asked on the strand, and so behind all which was
             * posted to that before: a request which was submitted has been looked at by then
             */

            std::size_t requestsWaiting()
            {
                const auto waiting = std::make_shared< Waiting >();

                base_type::beginOperation();

                base_type::postToStrand(
                    bl::cpp::bind( &this_type::onCountWaiting, self_ref_t::acquireRef( this ), waiting )
                    );

                UTF_REQUIRE( waiting -> isCounted.wait() );

                return waiting -> count;
            }

            /**
             * @brief An expiry of the timer with that number, as one which was queued before it was cancelled
             * or armed again
             */

            void expirePingDeadline( SAA_in const number_t number )
            {
                base_type::beginOperation();

                base_type::postToStrand(
                    bl::cpp::bind( &this_type::onLatePingDeadline, self_ref_t::acquireRef( this ), number )
                    );
            }

            /**
             * @brief The connection says GOAWAY, and right behind that comes such an expiry
             */

            void closeAndExpirePingDeadline( SAA_in const number_t number )
            {
                base_type::beginOperation();

                base_type::postToStrand(
                    bl::cpp::bind( &this_type::onLatePingDeadlineOfAClose, self_ref_t::acquireRef( this ), number )
                    );
            }

            /**
             * @brief The connection says GOAWAY, and that has not gone out when the deadline for it comes
             */

            void closeAndExpireTheDrain()
            {
                base_type::beginOperation();

                base_type::postToStrand(
                    bl::cpp::bind( &this_type::onDrainDeadlineOfAClose, self_ref_t::acquireRef( this ) )
                    );
            }

            void expireKeepAlive( SAA_in const number_t number )
            {
                base_type::beginOperation();

                base_type::postToStrand(
                    bl::cpp::bind( &this_type::onLateKeepAlive, self_ref_t::acquireRef( this ), number )
                    );
            }
        };

        typedef bl::om::ObjectImpl< LivenessProbeT<> >                          LivenessProbe;

        /**
         * @brief A sink which notes how many slots its connection offers while it is told of the end, since that
         * is when the pool looks
         */

        template
        <
            typename E = void
        >
        class SlotsSinkT : public RecordingSinkT< E >
        {
            BL_DECLARE_OBJECT_IMPL( SlotsSinkT )
            BL_CTR_DEFAULT( SlotsSinkT, protected )

        protected:

            typedef RecordingSinkT< E >                                         base_type;

            bl::cpp::ScalarTypeIniter< std::size_t >                            m_slots;

        public:

            virtual void onClosed(
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const bl::eh::error_code&                       errorCode,
                SAA_in          const bool                                      isRetryable
                ) NOEXCEPT OVERRIDE
            {
                m_slots = base_type::m_connection -> freeStreamSlots();

                base_type::onClosed( handle, errorCode, isRetryable );
            }

            /**
             * @brief To be asked behind waitForClosed( )
             */

            std::size_t slotsOnClosed() const NOEXCEPT
            {
                return m_slots;
            }
        };

        typedef bl::om::ObjectImpl< SlotsSinkT<> >                              SlotsSink;

        enum : long
        {
            /**
             * @brief A deadline which a case does not come near, and one which it waits for
             */

            FAR_DEADLINE_IN_MILLISECONDS        = 60L * 1000L,
            NEAR_DEADLINE_IN_MILLISECONDS       = 1000L,
        };

        enum : std::size_t
        {
            /**
             * @brief The bound on what has to happen while a write is stuck. It is under the 10 seconds after
             * which a connection that cannot finish its close is cancelled, and would answer everybody
             */

            WHILE_STUCK_IN_MILLISECONDS         = 5U * 1000U,
        };

        inline auto checkingConfig(
            SAA_in          const long                                          replyTimeoutInMilliseconds,
            SAA_in_opt      const LivenessCheck                                 check = LivenessCheck::CountingPing
            )
            -> Http2ConnectionConfig
        {
            Http2ConnectionConfig h2config;

            h2config.keepAlivePingReplyTimeout = bl::time::milliseconds( replyTimeoutInMilliseconds );
            h2config.profile.livenessCheck = check;

            return h2config;
        }

        inline auto timedOut() -> bl::eh::error_code
        {
            return bl::eh::errc::make_error_code( bl::eh::errc::timed_out );
        }

        /**
         * @brief Waits, BOUNDED, for something no event tells
         */

        inline bool waitUntil( SAA_in const std::function< bool () >& predicate )
        {
            const auto deadline =
                bl::os::chrono::steady_clock::now() +
                bl::os::chrono::milliseconds( static_cast< std::size_t >( DEFAULT_WAIT_IN_MILLISECONDS ) );

            for( ;; )
            {
                if( predicate() )
                {
                    return true;
                }

                if( bl::os::chrono::steady_clock::now() >= deadline )
                {
                    return false;
                }

                bl::os::sleep( bl::time::milliseconds( 2 ) );
            }
        }

        /**
         * @brief The octets of each PING the client sent of its own, in order
         */

        inline auto pingsOf( SAA_in const PeerSeen& seen ) -> std::vector< std::string >
        {
            std::vector< std::string > result;

            for( const auto& frame : seen.frames )
            {
                if(
                    bl::http2::Globals::FRAME_TYPE_PING == frame.type.value() &&
                    ! frame.has( bl::http2::Globals::FRAME_FLAG_ACK )
                    )
                {
                    result.push_back( frame.payload );
                }
            }

            return result;
        }

        inline bool waitForPings( SAA_in const DirectedPeer& peer, SAA_in const std::size_t count )
        {
            return peer.waitFor(
                [ count ]( SAA_in const PeerSeen& seen ) -> bool
                {
                    return pingsOf( seen ).size() >= count;
                }
                );
        }

        /**
         * @brief The octets of the counter's n-th PING
         */

        inline auto countedPing( SAA_in const std::uint8_t number ) -> std::string
        {
            return std::string( 7U, '\0' ) + std::string( 1U, static_cast< char >( number ) );
        }

        inline auto windowUpdate() -> std::string
        {
            return h2peer::frameOctets(
                bl::http2::Globals::FRAME_TYPE_WINDOW_UPDATE,
                0U,
                0U /* streamId */,
                h2peer::uint32Octets( 1000U )
                );
        }

        /**
         * @brief Sends a request and waits until the peer has all of it. Returns its handle
         */

        template
        <
            typename SINK
        >
        inline auto sendTo(
            SAA_in          const bl::om::ObjPtr< ClientConnection >&           connection,
            SAA_in          const DirectedPeer&                                 peer,
            SAA_in          const std::string&                                  path,
            SAA_in          const bl::om::ObjPtr< SINK >&                       sink
            )
            -> stream_handle_t
        {
            const auto handle = connection -> submit( requestTo( path ), bl::om::qi< ClientStreamEventSink >( sink ) );

            UTF_REQUIRE( ClientConnection::INVALID_STREAM_HANDLE != handle );

            UTF_REQUIRE(
                peer.waitFor(
                    [ &path ]( SAA_in const PeerSeen& seen ) -> bool
                    {
                        return 0U != seen.streamOf( path );
                    }
                    )
                );

            return handle;
        }

        /**
         * @brief Sends a request which the peer answers
         */

        inline void serve(
            SAA_in          const bl::om::ObjPtr< ClientConnection >&           connection,
            SAA_inout       DirectedPeer&                                       peer,
            SAA_in          const std::string&                                  path
            )
        {
            const auto sink = RecordingSink::createInstance();

            ( void ) sendTo( connection, peer, path, sink );

            peer.answer( peer.seen().streamOf( path ) );

            sink -> waitForClosed();

            UTF_REQUIRE_EQUAL( sink -> errorCode(), bl::eh::error_code() );
            UTF_REQUIRE_EQUAL( sink -> status(), 200U );
        }

        /**
         * @brief Has one request served, and with it the peer has said all which it says by itself: from
         * here on it answers no PING either
         */

        inline void serveOneThenFallSilent(
            SAA_in          const bl::om::ObjPtr< ClientConnection >&           connection,
            SAA_inout       DirectedPeer&                                       peer
            )
        {
            peer.answerPings( false );

            serve( connection, peer, "/first" );
        }

        /**
         * @brief Gives a request up as the request task does when it has timed out
         */

        template
        <
            typename SINK
        >
        inline void timeOut(
            SAA_in          const bl::om::ObjPtr< ClientConnection >&           connection,
            SAA_in          const stream_handle_t                               handle,
            SAA_in          const bl::om::ObjPtr< SINK >&                       sink
            )
        {
            connection -> cancel( handle, timedOut() );

            sink -> waitForClosed();
        }

        /**
         * @brief Sends a request and gives it up. Returns how many slots the connection offered while the sink was
         * told of that
         */

        inline std::size_t sendAndTimeOut(
            SAA_in          const bl::om::ObjPtr< ClientConnection >&           connection,
            SAA_in          const DirectedPeer&                                 peer,
            SAA_in          const std::string&                                  path
            )
        {
            const auto sink = SlotsSink::createInstance();

            sink -> setConnection( connection.get() );

            const auto handle = sendTo( connection, peer, path, sink );

            timeOut( connection, handle, sink );

            return sink -> slotsOnClosed();
        }

        /**
         * @brief Runs a driver against a peer, and ends the peer's side when the case has said all
         */

        inline void runAgainst(
            SAA_in          const bl::om::ObjPtr< LivenessProbe >&              driver,
            SAA_inout       DirectedPeer&                                       peer,
            SAA_in          const std::function< void ( const bl::om::ObjPtr< ClientConnection >& connection ) >& what
            )
        {
            const auto connection = bl::om::qi< ClientConnection >( driver );

            runDriver(
                driver,
                [ & ]() -> void
                {
                    const EndsThePeer guard( peer );

                    what( connection );
                }
                );

            UTF_REQUIRE_EQUAL( peer.failure(), std::string() );
        }

    } // h2silent

} // utest

/**
 * @brief A PING goes out behind the reset, no slot is offered from the timeout on, and when nothing comes the
 * connection ends at the PING's deadline: the open request has failed, and the waiting one may go elsewhere
 */

UTF_AUTO_TEST_CASE( H2Driver_ATimeoutOnASilentConnectionIsCheckedTests )
{
    using namespace bl;
    using namespace utest::h2silent;

    DirectedPeer peer;

    const auto driver =
        makeDriver< LivenessProbe >( peer.port(), checkingConfig( NEAR_DEADLINE_IN_MILLISECONDS ) );

    const auto open = RecordingSink::createInstance();
    const auto waiting = RecordingSink::createInstance();

    runAgainst(
        driver,
        peer,
        [ & ]( SAA_in const om::ObjPtr< ClientConnection >& connection ) -> void
        {
            serveOneThenFallSilent( connection, peer );

            ( void ) sendTo( connection, peer, "/open", open );

            UTF_REQUIRE( connection -> freeStreamSlots() > 0U );

            UTF_CHECK_EQUAL( sendAndTimeOut( connection, peer, "/late" ), 0U );

            UTF_CHECK_EQUAL( connection -> freeStreamSlots(), 0U );
            UTF_CHECK( ConnectionState::Ready == connection -> state() );

            ( void ) submitTo( connection, requestTo( "/waiting" ), waiting );

            open -> waitForClosed();
            waiting -> waitForClosed();
        }
        );

    const auto seen = peer.seen();

    UTF_REQUIRE_EQUAL( pingsOf( seen ).size(), 1U );
    UTF_CHECK_EQUAL( pingsOf( seen )[ 0 ], countedPing( 1U ) );

    UTF_REQUIRE( seen.frames.size() >= 2U );

    UTF_CHECK_EQUAL(
        static_cast< unsigned >( seen.frames[ seen.frames.size() - 2U ].type.value() ),
        static_cast< unsigned >( http2::Globals::FRAME_TYPE_RST_STREAM )
        );

    UTF_CHECK_EQUAL( seen.requests.size(), 3U );

    UTF_CHECK_EQUAL( open -> errorCode(), timedOut() );
    UTF_CHECK( ! open -> isRetryable() );

    UTF_CHECK_EQUAL( waiting -> errorCode(), timedOut() );
    UTF_CHECK( waiting -> isRetryable() );

    ( void ) chkTaskFailed( om::qi< tasks::Task >( driver ) );
}

/**
 * @brief The PING's answer ends the check, and so does any other frame: the waiting request goes out, and the
 * PING's deadline is over
 */

UTF_AUTO_TEST_CASE( H2Driver_AnAnswerEndsTheCheckTests )
{
    using namespace bl;
    using namespace utest::h2silent;

    const std::pair< const char*, std::string > answers[] =
    {
        {
            "the PING's answer",
            utest::h2peer::frameOctets(
                http2::Globals::FRAME_TYPE_PING,
                http2::Globals::FRAME_FLAG_ACK,
                0U /* streamId */,
                countedPing( 1U )
                )
        },
        { "a WINDOW_UPDATE", windowUpdate() },
    };

    for( const auto& answer : answers )
    {
        UTF_MESSAGE( std::string( "The server sends " ) + answer.first );

        DirectedPeer peer;

        const auto driver =
            makeDriver< LivenessProbe >( peer.port(), checkingConfig( NEAR_DEADLINE_IN_MILLISECONDS ) );

        runAgainst(
            driver,
            peer,
            [ & ]( SAA_in const om::ObjPtr< ClientConnection >& connection ) -> void
            {
                serveOneThenFallSilent( connection, peer );

                ( void ) sendAndTimeOut( connection, peer, "/late" );

                UTF_REQUIRE( waitForPings( peer, 1U ) );

                const auto waiting = RecordingSink::createInstance();

                ( void ) submitTo( connection, requestTo( "/waiting" ), waiting );

                /*
                 * The driver has looked at it, and keeps it
                 */

                UTF_CHECK_EQUAL( driver -> requestsWaiting(), 1U );
                UTF_CHECK_EQUAL( peer.seen().streamOf( "/waiting" ), 0U );

                peer.send( answer.second );

                UTF_REQUIRE( peer.waitForRequests( 3U ) );

                peer.answer( peer.seen().streamOf( "/waiting" ) );

                waiting -> waitForClosed();

                UTF_CHECK_EQUAL( waiting -> errorCode(), eh::error_code() );
                UTF_CHECK_EQUAL( waiting -> status(), 200U );

                UTF_CHECK( connection -> freeStreamSlots() > 0U );

                /*
                 * The connection outlives the deadline
                 */

                os::sleep( time::milliseconds( NEAR_DEADLINE_IN_MILLISECONDS + 200L ) );

                serve( connection, peer, "/after" );
            }
            );

        UTF_CHECK_EQUAL( pingsOf( peer.seen() ).size(), 1U );
    }
}

/**
 * @brief THE CONTROL: no check begins when the connection has spoken since the request went out, when the
 * caller gave the request up, when the request was never sent, or when there is no deadline for a check
 */

UTF_AUTO_TEST_CASE( H2Driver_NoCheckWhenTheConnectionSpokeTests )
{
    using namespace bl;
    using namespace utest::h2silent;

    typedef std::function<
        void ( SAA_in const om::ObjPtr< ClientConnection >& connection, SAA_inout DirectedPeer& peer )
        >
        giving_up_t;

    struct Row
    {
        const char*                                                             name;
        long                                                                    replyTimeoutInMilliseconds;
        std::uint32_t                                                           maxConcurrentStreams;
        giving_up_t                                                             giveUp;
    };

    const Row rows[] =
    {
        {
            "a frame came for another stream, and a request went out behind it",
            FAR_DEADLINE_IN_MILLISECONDS,
            DirectedPeer::NO_LIMIT,
            []( SAA_in const om::ObjPtr< ClientConnection >& connection, SAA_inout DirectedPeer& peer ) -> void
            {
                const auto other = RecordingSink::createInstance();
                const auto late = RecordingSink::createInstance();
                const auto behind = RecordingSink::createInstance();

                ( void ) sendTo( connection, peer, "/other", other );

                const auto handle = sendTo( connection, peer, "/late", late );

                peer.answer( peer.seen().streamOf( "/other" ) );

                other -> waitForClosed();

                /*
                 * What counts for /late is when its own headers went out, and not when others did
                 */

                ( void ) sendTo( connection, peer, "/behind", behind );

                timeOut( connection, handle, late );
            }
        },
        {
            "the caller gave the request up",
            FAR_DEADLINE_IN_MILLISECONDS,
            DirectedPeer::NO_LIMIT,
            []( SAA_in const om::ObjPtr< ClientConnection >& connection, SAA_inout DirectedPeer& peer ) -> void
            {
                const auto late = RecordingSink::createInstance();

                const auto handle = sendTo( connection, peer, "/late", late );

                connection -> cancel( handle, asio::error::make_error_code( asio::error::operation_aborted ) );

                late -> waitForClosed();
            }
        },
        {
            "the request was still waiting",
            FAR_DEADLINE_IN_MILLISECONDS,
            1U /* maxConcurrentStreams */,
            []( SAA_in const om::ObjPtr< ClientConnection >& connection, SAA_inout DirectedPeer& peer ) -> void
            {
                const auto open = RecordingSink::createInstance();
                const auto late = RecordingSink::createInstance();

                const auto opened = sendTo( connection, peer, "/open", open );

                timeOut( connection, submitTo( connection, requestTo( "/late" ), late ), late );

                connection -> cancel( opened, asio::error::make_error_code( asio::error::operation_aborted ) );

                open -> waitForClosed();

                UTF_CHECK_EQUAL( peer.seen().streamOf( "/late" ), 0U );
            }
        },
        {
            "there is no deadline for a check",
            0L /* replyTimeoutInMilliseconds */,
            DirectedPeer::NO_LIMIT,
            []( SAA_in const om::ObjPtr< ClientConnection >& connection, SAA_inout DirectedPeer& peer ) -> void
            {
                ( void ) sendAndTimeOut( connection, peer, "/late" );
            }
        },
    };

    for( const auto& row : rows )
    {
        UTF_MESSAGE( std::string( "A request is given up, and " ) + row.name );

        DirectedPeer::Options options;

        options.maxConcurrentStreams = row.maxConcurrentStreams;

        DirectedPeer peer( options );

        const auto driver =
            makeDriver< LivenessProbe >( peer.port(), checkingConfig( row.replyTimeoutInMilliseconds ) );

        runAgainst(
            driver,
            peer,
            [ & ]( SAA_in const om::ObjPtr< ClientConnection >& connection ) -> void
            {
                serveOneThenFallSilent( connection, peer );

                row.giveUp( connection, peer );

                UTF_CHECK( connection -> freeStreamSlots() > 0U );

                serve( connection, peer, "/after" );
            }
            );

        UTF_CHECK_EQUAL( pingsOf( peer.seen() ).size(), 0U );
    }
}

/**
 * @brief A server which goes silent halfway through a response is checked as well
 */

UTF_AUTO_TEST_CASE( H2Driver_AResponseWhichStopsHalfwayIsCheckedTests )
{
    using namespace bl;
    using namespace utest::h2silent;

    DirectedPeer peer;

    const auto driver =
        makeDriver< LivenessProbe >( peer.port(), checkingConfig( FAR_DEADLINE_IN_MILLISECONDS ) );

    runAgainst(
        driver,
        peer,
        [ & ]( SAA_in const om::ObjPtr< ClientConnection >& connection ) -> void
        {
            serveOneThenFallSilent( connection, peer );

            const auto sink = RecordingSink::createInstance();

            const auto handle = sendTo( connection, peer, "/half", sink );
            const auto streamId = peer.seen().streamOf( "/half" );

            peer.send(
                DirectedPeer::okHeaders( streamId, false /* isLast */ ) +
                DirectedPeer::dataFrame( streamId, "half", false /* isLast */ )
                );

            sink -> waitForBody( "half" );

            timeOut( connection, handle, sink );

            UTF_CHECK_EQUAL( connection -> freeStreamSlots(), 0U );
            UTF_CHECK( waitForPings( peer, 1U ) );
        }
        );
}

/**
 * @brief While a check runs, neither another timeout nor the keepalive sends a PING of its own, and neither
 * moves the deadline of the first
 */

UTF_AUTO_TEST_CASE( H2Driver_ASecondTimeoutMovesNoDeadlineTests )
{
    using namespace bl;
    using namespace utest::h2silent;

    for( const auto isKeepAlive : { false, true } )
    {
        UTF_MESSAGE( std::string( "During the check comes " ) + ( isKeepAlive ? "a keepalive" : "another timeout" ) );

        DirectedPeer peer;

        auto h2config = checkingConfig( NEAR_DEADLINE_IN_MILLISECONDS );

        h2config.keepAliveInterval = time::milliseconds( FAR_DEADLINE_IN_MILLISECONDS );

        const auto driver = makeDriver< LivenessProbe >( peer.port(), h2config );

        runAgainst(
            driver,
            peer,
            [ & ]( SAA_in const om::ObjPtr< ClientConnection >& connection ) -> void
            {
                serveOneThenFallSilent( connection, peer );

                const auto one = RecordingSink::createInstance();
                const auto two = RecordingSink::createInstance();

                const auto first = sendTo( connection, peer, "/one", one );
                const auto second = sendTo( connection, peer, "/two", two );

                timeOut( connection, first, one );

                UTF_REQUIRE( waitForPings( peer, 1U ) );

                const auto deadline = driver -> pingDeadline();

                if( isKeepAlive )
                {
                    driver -> expireKeepAlive( driver -> keepAlive() );

                    UTF_REQUIRE( driver -> waitForLateExpiries( 1U ) );
                }
                else
                {
                    timeOut( connection, second, two );
                }

                UTF_CHECK_EQUAL( driver -> pingDeadline(), deadline );

                /*
                 * And that deadline is the end of the connection
                 */

                UTF_REQUIRE(
                    peer.waitFor( []( SAA_in const PeerSeen& seen ) -> bool { return seen.isEnded; } )
                    );
            }
            );

        UTF_CHECK_EQUAL( pingsOf( peer.seen() ).size(), 1U );

        ( void ) chkTaskFailed( om::qi< tasks::Task >( driver ) );
    }
}

/**
 * @brief A request goes out while a keepalive PING is out, and when it times out that PING becomes the check:
 * no slot is offered any more, no second PING goes out, and the deadline stays where it was
 */

UTF_AUTO_TEST_CASE( H2Driver_ATimeoutTurnsAKeepaliveIntoACheckTests )
{
    using namespace bl;
    using namespace utest::h2silent;

    DirectedPeer peer;

    auto h2config = checkingConfig( NEAR_DEADLINE_IN_MILLISECONDS );

    h2config.keepAliveInterval = time::milliseconds( 20 );

    const auto driver = makeDriver< LivenessProbe >( peer.port(), h2config );

    std::size_t pings = 0U;

    runAgainst(
        driver,
        peer,
        [ & ]( SAA_in const om::ObjPtr< ClientConnection >& connection ) -> void
        {
            serveOneThenFallSilent( connection, peer );

            /*
             * Nothing is read any more, so from here on this PING is the only one which is out
             */

            UTF_REQUIRE( waitUntil( [ &driver ]() -> bool { return driver -> isPingOutstanding(); } ) );

            const auto deadline = driver -> pingDeadline();

            UTF_CHECK( connection -> freeStreamSlots() > 0U );

            const auto sink = RecordingSink::createInstance();

            const auto handle = sendTo( connection, peer, "/late", sink );

            /*
             * The PING went out ahead of the request, so the peer has it
             */

            pings = pingsOf( peer.seen() ).size();

            timeOut( connection, handle, sink );

            UTF_CHECK_EQUAL( connection -> freeStreamSlots(), 0U );
            UTF_CHECK_EQUAL( driver -> pingDeadline(), deadline );

            UTF_REQUIRE(
                peer.waitFor( []( SAA_in const PeerSeen& seen ) -> bool { return seen.isEnded; } )
                );
        }
        );

    UTF_CHECK( pings > 0U );
    UTF_CHECK_EQUAL( pingsOf( peer.seen() ).size(), pings );

    ( void ) chkTaskFailed( om::qi< tasks::Task >( driver ) );
}

/**
 * @brief A server which speaks once and falls silent again is checked again, with a PING and a deadline of its
 * own
 */

UTF_AUTO_TEST_CASE( H2Driver_ACheckWhichEndedCanBeginAgainTests )
{
    using namespace bl;
    using namespace utest::h2silent;

    DirectedPeer peer;

    const auto driver =
        makeDriver< LivenessProbe >( peer.port(), checkingConfig( NEAR_DEADLINE_IN_MILLISECONDS ) );

    runAgainst(
        driver,
        peer,
        [ & ]( SAA_in const om::ObjPtr< ClientConnection >& connection ) -> void
        {
            serveOneThenFallSilent( connection, peer );

            ( void ) sendAndTimeOut( connection, peer, "/one" );

            const auto deadline = driver -> pingDeadline();

            UTF_CHECK_EQUAL( connection -> freeStreamSlots(), 0U );

            peer.send( windowUpdate() );

            UTF_REQUIRE( waitUntil( [ &connection ]() -> bool { return connection -> freeStreamSlots() > 0U; } ) );

            ( void ) sendAndTimeOut( connection, peer, "/two" );

            UTF_CHECK_EQUAL( connection -> freeStreamSlots(), 0U );
            UTF_CHECK( deadline != driver -> pingDeadline() );

            UTF_REQUIRE(
                peer.waitFor( []( SAA_in const PeerSeen& seen ) -> bool { return seen.isEnded; } )
                );
        }
        );

    const auto pings = pingsOf( peer.seen() );

    UTF_REQUIRE_EQUAL( pings.size(), 2U );

    UTF_CHECK_EQUAL( pings[ 0 ], countedPing( 1U ) );
    UTF_CHECK_EQUAL( pings[ 1 ], countedPing( 2U ) );

    ( void ) chkTaskFailed( om::qi< tasks::Task >( driver ) );
}

/**
 * @brief An expiry which was queued before its timer was cancelled or armed again does nothing: neither that
 * of a PING's deadline nor that of the keepalive
 */

UTF_AUTO_TEST_CASE( H2Driver_ALateDeadlineIsIgnoredTests )
{
    using namespace bl;
    using namespace utest::h2silent;

    for( const auto isKeepAlive : { false, true } )
    {
        UTF_MESSAGE( std::string( "The late expiry is that of " ) + ( isKeepAlive ? "the keepalive" : "a PING" ) );

        DirectedPeer peer;

        auto h2config = checkingConfig( FAR_DEADLINE_IN_MILLISECONDS );

        h2config.keepAliveInterval = time::milliseconds( FAR_DEADLINE_IN_MILLISECONDS );

        const auto driver = makeDriver< LivenessProbe >( peer.port(), h2config );

        runAgainst(
            driver,
            peer,
            [ & ]( SAA_in const om::ObjPtr< ClientConnection >& connection ) -> void
            {
                serveOneThenFallSilent( connection, peer );

                const auto keepAlive = driver -> keepAlive();

                ( void ) sendAndTimeOut( connection, peer, "/late" );

                UTF_REQUIRE( waitForPings( peer, 1U ) );

                const auto deadline = driver -> pingDeadline();

                peer.send(
                    utest::h2peer::frameOctets(
                        http2::Globals::FRAME_TYPE_PING,
                        http2::Globals::FRAME_FLAG_ACK,
                        0U /* streamId */,
                        countedPing( 1U )
                        )
                    );

                UTF_REQUIRE( waitUntil( [ &driver ]() -> bool { return ! driver -> isPingOutstanding(); } ) );

                if( isKeepAlive )
                {
                    driver -> expireKeepAlive( keepAlive );
                }
                else
                {
                    driver -> expirePingDeadline( deadline );
                }

                UTF_REQUIRE( driver -> waitForLateExpiries( 1U ) );

                UTF_CHECK( ! driver -> isPingOutstanding() );
                UTF_CHECK( ! driver -> isCanceled() );

                serve( connection, peer, "/after" );
            }
            );

        UTF_CHECK_EQUAL( pingsOf( peer.seen() ).size(), 1U );
    }
}

/**
 * @brief Nor does such an expiry of a PING's deadline when the connection has begun to close: it would cut the
 * GOAWAY off, and the connection would end as a failure
 */

UTF_AUTO_TEST_CASE( H2Driver_ALateDeadlineSparesAGracefulCloseTests )
{
    using namespace bl;
    using namespace utest::h2silent;

    DirectedPeer peer;

    const auto driver =
        makeDriver< LivenessProbe >( peer.port(), checkingConfig( FAR_DEADLINE_IN_MILLISECONDS ) );

    runAgainst(
        driver,
        peer,
        [ & ]( SAA_in const om::ObjPtr< ClientConnection >& connection ) -> void
        {
            serveOneThenFallSilent( connection, peer );

            ( void ) sendAndTimeOut( connection, peer, "/late" );

            UTF_REQUIRE( waitForPings( peer, 1U ) );

            driver -> closeAndExpirePingDeadline( driver -> pingDeadline() );

            UTF_REQUIRE(
                peer.waitFor( []( SAA_in const PeerSeen& seen ) -> bool { return seen.isEnded; } )
                );
        }
        );

    UTF_CHECK_EQUAL( peer.seen().count( http2::Globals::FRAME_TYPE_GOAWAY ), 1U );

    chkTaskSucceeded( om::qi< tasks::Task >( driver ) );
}

/**
 * @brief A timeout in silence can end the last stream of a connection which the server is closing. It says GOAWAY
 * then, and sends no PING behind it
 */

UTF_AUTO_TEST_CASE( H2Driver_NoPingGoesOutBehindOurGoAwayTests )
{
    using namespace bl;
    using namespace utest::h2silent;

    DirectedPeer peer;

    const auto driver =
        makeDriver< LivenessProbe >( peer.port(), checkingConfig( FAR_DEADLINE_IN_MILLISECONDS ) );

    runAgainst(
        driver,
        peer,
        [ & ]( SAA_in const om::ObjPtr< ClientConnection >& connection ) -> void
        {
            serveOneThenFallSilent( connection, peer );

            const auto last = RecordingSink::createInstance();

            const auto handle = sendTo( connection, peer, "/last", last );
            const auto streamId = peer.seen().streamOf( "/last" );

            /*
             * The head of the response is the last which comes, so that nothing has come since the stream's
             * last event
             */

            peer.send(
                DirectedPeer::goAway( streamId, http2::Globals::ERROR_CODE_NO_ERROR ) +
                DirectedPeer::okHeaders( streamId, false /* isLast */ )
                );

            last -> waitForStatus( 200U );

            timeOut( connection, handle, last );

            UTF_REQUIRE(
                peer.waitFor( []( SAA_in const PeerSeen& seen ) -> bool { return seen.isEnded; } )
                );
        }
        );

    const auto seen = peer.seen();

    UTF_CHECK_EQUAL( seen.count( http2::Globals::FRAME_TYPE_GOAWAY ), 1U );
    UTF_CHECK_EQUAL( pingsOf( seen ).size(), 0U );

    chkTaskSucceeded( om::qi< tasks::Task >( driver ) );
}

/**
 * @brief The check is the profile's: a PING which counts up, one of zeros, or none, where the connection is
 * given up
 */

UTF_AUTO_TEST_CASE( H2Driver_TheCheckFollowsTheProfileTests )
{
    using namespace bl;
    using namespace utest::h2silent;

    const std::pair< LivenessCheck, std::string > rows[] =
    {
        { LivenessCheck::CountingPing, countedPing( 1U ) },
        { LivenessCheck::ZeroPing, std::string( 8U, '\0' ) },
        { LivenessCheck::NoPing, std::string() },
    };

    for( const auto& row : rows )
    {
        UTF_MESSAGE( BL_MSG() << "The profile's check is " << static_cast< unsigned >( row.first ) );

        DirectedPeer peer;

        const auto driver =
            makeDriver< LivenessProbe >( peer.port(), checkingConfig( FAR_DEADLINE_IN_MILLISECONDS, row.first ) );

        runAgainst(
            driver,
            peer,
            [ & ]( SAA_in const om::ObjPtr< ClientConnection >& connection ) -> void
            {
                serveOneThenFallSilent( connection, peer );

                UTF_CHECK_EQUAL( sendAndTimeOut( connection, peer, "/late" ), 0U );

                UTF_CHECK_EQUAL( connection -> freeStreamSlots(), 0U );

                if( ! row.second.empty() )
                {
                    UTF_REQUIRE( waitForPings( peer, 1U ) );

                    return;
                }

                UTF_CHECK( ConnectionState::Ready != connection -> state() );

                UTF_REQUIRE(
                    peer.waitFor( []( SAA_in const PeerSeen& seen ) -> bool { return seen.isEnded; } )
                    );

                UTF_CHECK_EQUAL( peer.seen().count( http2::Globals::FRAME_TYPE_GOAWAY ), 1U );
            }
            );

        const auto pings = pingsOf( peer.seen() );

        UTF_CHECK_EQUAL( pings.size(), row.second.empty() ? 0U : 1U );

        if( ! pings.empty() )
        {
            UTF_CHECK_EQUAL( pings[ 0 ], row.second );
        }
    }
}

/**
 * @brief Without a PING the connection takes no request from the timeout on. What is open on it is still
 * served, with the last of it the connection closes, and a request which comes meanwhile goes back
 */

UTF_AUTO_TEST_CASE( H2Driver_WithoutAPingTheConnectionIsGivenUpTests )
{
    using namespace bl;
    using namespace utest::h2silent;

    DirectedPeer peer;

    /*
     * There is no PING to wait for, so it does not matter that there is no deadline for one
     */

    const auto driver =
        makeDriver< LivenessProbe >( peer.port(), checkingConfig( 0L, LivenessCheck::NoPing ) );

    runAgainst(
        driver,
        peer,
        [ & ]( SAA_in const om::ObjPtr< ClientConnection >& connection ) -> void
        {
            serveOneThenFallSilent( connection, peer );

            const auto open = RecordingSink::createInstance();
            const auto behind = RecordingSink::createInstance();

            ( void ) sendTo( connection, peer, "/open", open );

            ( void ) sendAndTimeOut( connection, peer, "/late" );

            UTF_CHECK( ConnectionState::Draining == connection -> state() );
            UTF_CHECK_EQUAL( connection -> freeStreamSlots(), 0U );

            ( void ) submitTo( connection, requestTo( "/behind" ), behind );

            behind -> waitForClosed();

            UTF_CHECK_EQUAL( behind -> errorCode(), eh::errc::make_error_code( eh::errc::connection_aborted ) );
            UTF_CHECK( behind -> isRetryable() );

            UTF_CHECK_EQUAL( peer.seen().count( http2::Globals::FRAME_TYPE_GOAWAY ), 0U );

            peer.answer( peer.seen().streamOf( "/open" ) );

            open -> waitForClosed();

            UTF_CHECK_EQUAL( open -> errorCode(), eh::error_code() );
            UTF_CHECK_EQUAL( open -> status(), 200U );

            UTF_REQUIRE(
                peer.waitFor( []( SAA_in const PeerSeen& seen ) -> bool { return seen.isEnded; } )
                );
        }
        );

    const auto seen = peer.seen();

    UTF_CHECK_EQUAL( seen.count( http2::Globals::FRAME_TYPE_GOAWAY ), 1U );
    UTF_CHECK_EQUAL( pingsOf( seen ).size(), 0U );
    UTF_CHECK_EQUAL( seen.streamOf( "/behind" ), 0U );

    chkTaskSucceeded( om::qi< tasks::Task >( driver ) );
}

/**
 * @brief What waits behind a write which is stuck goes back at once when the connection is given up, and not
 * only when the write ends
 */

UTF_AUTO_TEST_CASE( H2Driver_WhatWaitsBehindAStuckWriteGoesBackTests )
{
    using namespace bl;
    using namespace utest::h2silent;

    StalledPeer peer;

    const auto driver =
        makeDriver< BlockedWriteProbe >(
            peer.port(),
            checkingConfig( FAR_DEADLINE_IN_MILLISECONDS, LivenessCheck::NoPing )
            );

    const auto connection = om::qi< ClientConnection >( driver );

    const auto upload = RecordingSink::createInstance();
    const auto waiting = RecordingSink::createInstance();

    runDriver(
        driver,
        [ & ]() -> void
        {
            const EndsThePeer guard( peer );

            const auto handle = submitTo(
                connection,
                requestTo( "/upload", "POST", std::string( BLOCKED_BODY_SIZE, 'u' ) ),
                upload
                );

            UTF_REQUIRE( driver -> waitForBigWrite( WHILE_STUCK_IN_MILLISECONDS ) );

            /*
             * An event of the response, and with it all has been read which the peer sends
             */

            peer.send( DirectedPeer::okHeaders( 1U, false /* isLast */ ) );

            upload -> waitForStatus( 200U );

            ( void ) submitTo( connection, requestTo( "/waiting" ), waiting );

            connection -> cancel( handle, timedOut() );

            waiting -> waitForClosed( WHILE_STUCK_IN_MILLISECONDS );
        }
        );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

    UTF_CHECK_EQUAL( waiting -> errorCode(), eh::errc::make_error_code( eh::errc::connection_aborted ) );
    UTF_CHECK( waiting -> isRetryable() );

    UTF_CHECK_EQUAL( peer.seen().streamOf( "/waiting" ), 0U );
}

#endif /* __UTEST_TESTHTTP2SILENTCONNECTION_H_ */
