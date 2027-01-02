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

#ifndef __UTEST_TESTAUTOPUSHCONNECTION_H_
#define __UTEST_TESTAUTOPUSHCONNECTION_H_

#include <baselib/messaging/TcpBlockTransferClient.h>

#include <baselib/data/DataBlock.h>

#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/ExecutionQueueImpl.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TcpBaseTasks.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/Uuid.h>
#include <baselib/core/BaseIncludes.h>

#include <atomic>
#include <exception>
#include <memory>
#include <vector>

#include <utests/baselib/Utf.h>

/************************************************************************
 * THE CONNECTION WHICH PUSHES MESSAGES, of a messaging client to its broker and of a broker to its clients, while it
 * waits for the next message with its heartbeat timer. There is no network: the test does what the connection's queue
 * does
 *
 * It is here because the messaging modules are over the size target
 */

namespace utest
{
    namespace autopush
    {
        /**
         * @brief A connection which has nothing to send, as between two messages
         */

        template
        <
            typename E = void
        >
        class IdleConnectionT :
            public bl::tasks::TcpBlockTransferClientAutoPushConnectionT< bl::tasks::TcpSocketAsyncBase >
        {
            BL_DECLARE_OBJECT_IMPL_NO_DESTRUCTOR( IdleConnectionT )

        protected:

            typedef bl::tasks::TcpSocketAsyncBase                                                       stream_t;
            typedef bl::tasks::TcpBlockTransferClientAutoPushConnectionT< stream_t >                    base_type;

            IdleConnectionT( SAA_in bl::time::time_duration&& heartbeatInterval )
                :
                base_type(
                    typename base_type::notify_callback_t(),
                    nullptr                                                     /* connectedStream */,
                    bl::data::datablocks_pool_type::createInstance(),
                    bl::uuids::create()                                         /* peerId */,
                    BL_PARAM_FWD( heartbeatInterval )
                    )
            {
                this -> m_wrappedTask = bl::om::copy( this -> m_heartbeatTask );
            }

            ~IdleConnectionT() NOEXCEPT
            {
                /*
                 * A connection which still has messages ends the process
                 */

                this -> m_pendingQueue.clear();
            }

        public:

            /**
             * @brief Forgets what was asked of the connection, which a real one does when it has done it
             */

            void forget()
            {
                BL_MUTEX_GUARD( this -> m_lock );

                this -> m_pendingQueue.clear();
                this -> m_heartbeatWasRequested = false;
                this -> m_stopWasRequested = false;
            }

            /**
             * @brief The connection's own task is next, in place of the timer. It ends with an error, since there is no
             * network
             */

            void goToTheConnection()
            {
                BL_MUTEX_GUARD( this -> m_lock );

                this -> m_wrappedTask = bl::om::copy( this -> m_connectionTask );
            }

            /**
             * @brief The connection's own task is next for the last time, for the protocol shutdown
             */

            void goToTheShutdown()
            {
                goToTheConnection();

                this -> m_taskTerminated = true;
                this -> m_protocolShutdownInProgress = true;
            }
        };

        typedef bl::om::ObjectImpl< IdleConnectionT<> >                         IdleConnection;

    } // autopush

} // utest

/**
 * @brief A message, a heartbeat and a cancel do not wait for the heartbeat timer, also when they come just before the
 * connection's queue starts it again. That is when the sender of the last message has just been told that it is sent
 */

UTF_AUTO_TEST_CASE( Tasks_NothingWaitsForTheHeartbeatTests )
{
    using namespace bl;
    using namespace bl::tasks;

    const auto queue = om::lockDisposable( ExecutionQueueImpl::createInstance< ExecutionQueue >() );
    const auto eq = om::getSharedPtr< ExecutionQueue >( queue );

    /*
     * The interval is longer than the test waits for anything
     */

    const auto connection = utest::autopush::IdleConnection::createInstance( time::seconds( 120 ) );

    std::atomic< bool > isReady( false );

    const auto start = [ & ]() -> void
    {
        isReady = false;

        connection -> scheduleNothrow(
            eq,
            [ & ]() NOEXCEPT -> void
            {
                isReady = true;
            }
            );
    };

    const auto endsWithin = [ & ]( SAA_in const time::time_duration& duration ) -> bool
    {
        const auto deadline =
            os::chrono::steady_clock::now() + os::chrono::milliseconds( duration.total_milliseconds() );

        while( ! isReady && os::chrono::steady_clock::now() < deadline )
        {
            os::sleep( time::milliseconds( 1 ) );
        }

        return isReady;
    };

    const auto push = [ & ]() -> void
    {
        UTF_REQUIRE(
            connection -> tryScheduleBlock(
                uuids::create()                                                 /* targetPeerId */,
                data::DataBlock::createInstance( 16U ),
                CompletionCallback()
                )
            );
    };

    /*
     * The first run is as ever: the timer waits, and a message which comes meanwhile ends it
     */

    start();

    UTF_CHECK( ! endsWithin( time::milliseconds( 100 ) ) );

    push();

    UTF_REQUIRE( endsWithin( time::seconds( 10 ) ) );

    const auto requestHeartbeat = [ & ]() -> void { connection -> requestHeartbeat(); };
    const auto requestCancel = [ & ]() -> void { connection -> requestCancel(); };

    const cpp::void_callback_t requests[] = { push, requestHeartbeat, requestCancel };

    for( const auto& request : requests )
    {
        connection -> setCompletedState();
        connection -> forget();

        request();

        start();

        const bool hasEnded = endsWithin( time::seconds( 10 ) );

        UTF_CHECK( hasEnded );

        if( ! hasEnded )
        {
            connection -> requestCancel();

            UTF_REQUIRE( endsWithin( time::seconds( 10 ) ) );
        }
    }

    /*
     * And a cancel reaches the connection's own task where that is next, also when it has run before
     */

    connection -> setCompletedState();
    connection -> forget();
    connection -> goToTheConnection();

    start();

    UTF_REQUIRE( endsWithin( time::seconds( 10 ) ) );
    UTF_CHECK( ! connection -> connection() -> isCanceled() );

    connection -> setCompletedState();

    requestCancel();

    start();

    UTF_REQUIRE( endsWithin( time::seconds( 10 ) ) );
    UTF_CHECK( connection -> connection() -> isCanceled() );

    /*
     * But not where it is there for the protocol shutdown, which follows a cancel
     */

    connection -> setCompletedState();
    connection -> goToTheShutdown();

    start();

    UTF_REQUIRE( endsWithin( time::seconds( 10 ) ) );
    UTF_CHECK( ! connection -> connection() -> isCanceled() );

    /*
     * The messages which wait when a connection ends have several senders, and each of them writes the failure to the
     * log on a thread of its own. That writes into the exception, so each message gets one of its own
     */

    {
        const auto other = utest::autopush::IdleConnection::createInstance( time::seconds( 120 ) );

        std::vector< std::exception_ptr > failures;

        const auto keep = [ &failures ]( SAA_in_opt const std::exception_ptr& failure ) -> void
        {
            failures.push_back( failure );
        };

        for( std::size_t i = 0U; i < 2U; ++i )
        {
            UTF_REQUIRE(
                other -> tryScheduleBlock(
                    uuids::create()                                             /* targetPeerId */,
                    data::DataBlock::createInstance( 16U ),
                    keep
                    )
                );
        }

        other -> requestCancel();

        UTF_CHECK( ! other -> continuationTask() );

        UTF_REQUIRE_EQUAL( failures.size(), 2U );
        UTF_CHECK( asio::error::operation_aborted == eh::errorCodeFromExceptionPtr( failures[ 0U ] ) );
        UTF_CHECK( asio::error::operation_aborted == eh::errorCodeFromExceptionPtr( failures[ 1U ] ) );
        UTF_CHECK( failures[ 0U ] != failures[ 1U ] );
    }
}

#endif /* __UTEST_TESTAUTOPUSHCONNECTION_H_ */
