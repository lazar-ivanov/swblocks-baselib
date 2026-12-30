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

#ifndef __UTEST_TESTHTTP2DRIVERWRITEBARRIER_H_
#define __UTEST_TESTHTTP2DRIVERWRITEBARRIER_H_

#include <baselib/data/DataBlock.h>

#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <vector>

#include <utests/baselib/Http2BlockedWriteTestUtils.h>
#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * initiateClose( ) must reach a write a cancel cannot - the HTTP/2 half
 *
 * THE DEFECT IS THE SAME ONE THE HTTP/1.1 BARRIER CASE MEASURED, in a driver that reaches it
 * through a different door. asio::async_write( ) is a resumable loop over async_write_some( ), and
 * between two of its steps it has NOTHING registered with the reactor; socket.cancel( ) reaps what
 * is registered, so it finds nothing of that write, and the loop arms its next step afterwards.
 * initiateClose( ) runs exactly once per run, so no second cancel is coming and the task can never
 * take its terminal path - a HANG, because MultiOperationTaskT requires zero pending operations
 *
 * AND THE DOOR HAS TO BE THE PEER'S CLOSE, WHICH IS WHY THIS CASE LOOKS NOTHING LIKE A GRACEFUL
 * ONE. The h2 driver's graceful close CANNOT reach initiateClose( ) with a write outstanding:
 * chkFinishClose( ) is called only from pumpWrites( ), and pumpWrites( ) returns at its first line
 * while m_isWriteInFlight is true. That door is protected by construction, and a case built on it
 * would be green against the unfixed driver and prove nothing
 *
 * What is NOT protected is onRead( ) taking a peer close with a write still going out:
 * onPeerClosed( ) -> cancelTimers( ) -> beginClose( ), and the epilog of that same read handler
 * runs initiateClose( ). Every timer has just been cancelled and this door arms no deadline, so
 * nothing whatever is left to bound the wait. That is the door this case uses
 *
 * HOW THE WRITE IS HELD OPEN, AND WHY IT IS NOT A LARGE NUMBER AND A HOPE. Three levers, none of
 * them timing:
 *
 *   - the peer shrinks its own receive buffer to the minimum the stack will give it, and then
 *     never reads at all;
 *   - the driver's own send buffer is shrunk, from the one seam that runs on the strand just
 *     before each async_write - so the pipe between the two is a few kilobytes end to end;
 *   - the request carries a body far larger than the initial HTTP/2 flow-control window, so the
 *     driver always has DATA to write - one frame of about 16KB per write, see
 *     BIG_WRITE_THRESHOLD - and the first such write cannot be absorbed.
 *
 * The opening write - preface, SETTINGS, WINDOW_UPDATE and HEADERS - is a few hundred bytes and
 * goes out through that narrow pipe unaided, which is what lets the driver reach the DATA write
 *
 * AND THE RENDEZVOUS IS THE WRITE ITSELF, NOT A SLEEP. onWriteScheduled( ) is called on the strand
 * immediately before async_write( ) is issued, so the probe signals from there and the case half
 * closes the peer only once the driver has handed the big buffer over. The read completion that
 * then carries the peer's FIN cannot be dispatched until the strand is free, and the strand is
 * inside the handler that is issuing the write - so by the time onRead( ) runs, the composed write
 * is in flight. The ordering is the strand's and not the scheduler's
 */

/**
 * @brief A peer that half closes while our upload is stuck must not leave the task hanging
 *
 * THE TWO ASSERTIONS ARE ONE PER HALF OF THE FIX, and neither is redundant:
 *
 *   - the task ends WITHOUT outside help. That is initiateClose( ) shutting the send side down
 *     where its cancel cannot reach the composed write. Red before it, because nothing else was
 *     ever coming - the timers were cancelled by that same call;
 *   - and it ends CLEAN. That is onWrite( ) not counting the error our own shutdown produced as
 *     this task's. Red with the shutdown alone, because a locally shut send side reports
 *     broken_pipe here and only operation_aborted is excused by the accounting - so the fix
 *     without it would turn a hang into a FAILED connection, which is not a fix.
 *
 * The order matters: the second is read after the peer has been released, and a task which never
 * ended would fail the first and then report the release's own RST in the second. Asserting the
 * deadlock first is what keeps the two defects apart
 */

UTF_AUTO_TEST_CASE( H2Driver_PeerHalfClosesWithAWriteInFlightTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::h2driver;

    HalfClosingPeer peer;

    const auto record = std::make_shared< FallbackRecord >();

    const auto driver = BlockedWriteProbe::createInstance(
        makeKey( "http", "127.0.0.1", peer.port() ),
        makeFallbackFactory< TcpSocketAsyncStrandedBase >( record ),
        Http2ConnectionConfig(),
        cleartextHttp2Config()
        );

    const auto connection = om::qi< httpclient::ClientConnection >( driver );
    const auto sink = RecordingSink::createInstance();

    const auto driverTask = om::qi< Task >( driver );

    bool taskEndedUnaided = false;
    bool taskFailed = false;
    std::string taskFailure;
    std::string writeSizes;
    std::size_t biggestWrite = 0U;

    scheduleAndExecuteInParallel(
        [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
        {
            eq -> setOptions( ExecutionQueue::OptionKeepAll );

            eq -> push_back( driverTask );

            auto request = makeRequest( "http://127.0.0.1/blocked", "POST" );

            const auto block =
                data::DataBlock::createInstance(
                    static_cast< std::size_t >( BLOCKED_BODY_SIZE )
                    );

            block -> setSize( static_cast< std::size_t >( BLOCKED_BODY_SIZE ) );

            request.body( om::ObjPtrCopyable< data::DataBlock >( block ) );

            const auto handle = connection -> submit(
                request,
                om::qi< httpclient::ClientStreamEventSink >( sink )
                );

            UTF_REQUIRE( httpclient::ClientConnection::INVALID_STREAM_HANDLE != handle );

            /*
             * THE RENDEZVOUS, and the whole reason this case is not timing. The driver has handed
             * a DATA frame - one frame, about 16KB - to async_write( ) and the peer will not take
             * it, so from here the write can only be freed by the driver's own teardown
             */

            const auto unaidedBound = static_cast< std::size_t >( UNAIDED_END_IN_MILLISECONDS );

            const bool sawBigWrite = driver -> waitForBigWrite( unaidedBound );

            biggestWrite = driver -> biggestWrite();

            writeSizes = describeWrites( driver -> writes() );

            if( ! sawBigWrite )
            {
                UTF_FAIL(
                    "the driver never handed a DATA frame to async_write( ) - "
                    "writes so far: " + writeSizes
                    );
            }

            peer.requestHalfClose();

            UTF_REQUIRE( peer.waitForHalfClosed( unaidedBound ) );

            /*
             * THE PEER IS STILL HOLDING ITS END HERE, AND MUST BE. FIN is out, so our read handler
             * takes onPeerClosed( ) -> beginClose( ) and the epilog runs initiateClose( ) with the
             * write still outstanding; the peer's receive queue is untouched, so nothing on its
             * side can free that write
             */

            taskEndedUnaided = waitForTaskEnd( driverTask, unaidedBound );

            /*
             * RELEASED ONLY NOW, AND ONLY SO THE HARNESS CAN ALWAYS FINISH. If the bound expired
             * there is a write nothing woke, and the peer's close is then what ends it - with the
             * broken_pipe of its RST rather than with the driver's own teardown. That is the same
             * deadlock reported a second way, which is why the assertions are ordered as they are
             */

            peer.release();

            eq -> wait( driverTask );

            taskFailed = driverTask -> isFailed();
            taskFailure = exceptionMessageOf( driverTask );

            /*
             * DISCARDED HERE rather than left to the outer flush, which turns a failed task into
             * an exception out of the harness. Whether the task ended clean is an ASSERTION below,
             * so it has to be read and reported rather than thrown
             */

            eq -> forceFlushNoThrow();
        }
        );

    UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

    /*
     * The precondition the two assertions rest on, asserted rather than assumed: the write the
     * driver was blocked on really carried a DATA frame and not a handful of control frames. If
     * the flow-control defaults or the framing ever change under this case, THIS is what fails,
     * and it fails saying so
     */

    if( biggestWrite < static_cast< std::size_t >( BIG_WRITE_THRESHOLD ) )
    {
        UTF_FAIL( "the blocked write did not carry a DATA frame - writes: " + writeSizes );
    }

    if( ! taskEndedUnaided )
    {
        UTF_FAIL(
            "the peer's half close left a write nothing woke - the task had not ended with the "
            "peer still holding its end"
            );
    }

    if( taskFailed )
    {
        UTF_FAIL( "the driver task did not end clean: " + taskFailure );
    }
}

#endif /* __UTEST_TESTHTTP2DRIVERWRITEBARRIER_H_ */
