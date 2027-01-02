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

#ifndef __UTEST_TESTCONVERSATIONTASK_H_
#define __UTEST_TESTCONVERSATIONTASK_H_

#include <baselib/messaging/asyncrpc/ConversationProcessingBaseImpl.h>
#include <baselib/messaging/asyncrpc/ConversationProcessingTask.h>
#include <baselib/messaging/MessagingClientObjectDispatch.h>
#include <baselib/messaging/MessagingUtils.h>

#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/ExecutionQueueImpl.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TaskBase.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/StringUtils.h>
#include <baselib/core/ThreadPool.h>
#include <baselib/core/ThreadPoolImpl.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/Uuid.h>
#include <baselib/core/BaseIncludes.h>

#include <atomic>
#include <cstddef>
#include <memory>
#include <string>

#include <utests/baselib/HeldIoThreads.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * THE TASK OF A CONVERSATION, which takes turns between processing a message, sending one and waiting for the next one
 * with a timer. The conversation is the library's own. There is no broker, and the test does what the task's queue does
 *
 * It is here because the messaging modules are over the size target
 */

namespace utest
{
    namespace conversation
    {
        /**
         * @brief Takes what a conversation sends, and says on another thread that it is sent
         */

        template
        <
            typename E = void
        >
        class TakingDispatchT : public bl::messaging::MessagingClientObjectDispatch
        {
            BL_CTR_DEFAULT( TakingDispatchT, protected )
            BL_DECLARE_OBJECT_IMPL_ONEIFACE_DISPOSABLE(
                TakingDispatchT,
                bl::messaging::MessagingClientObjectDispatch
                )

        public:

            virtual void dispose() NOEXCEPT OVERRIDE
            {
            }

            virtual void pushMessage(
                SAA_in                  const bl::uuid_t&                                       targetPeerId,
                SAA_in                  const bl::om::ObjPtr< bl::messaging::BrokerProtocol >&  brokerProtocol,
                SAA_in_opt              const bl::om::ObjPtr< bl::messaging::Payload >&         payload,
                SAA_in_opt              bl::tasks::CompletionCallback&&                         completionCallback =
                    bl::tasks::CompletionCallback()
                ) OVERRIDE
            {
                BL_UNUSED( targetPeerId );
                BL_UNUSED( brokerProtocol );
                BL_UNUSED( payload );

                const bl::tasks::CompletionCallback callback = BL_PARAM_FWD( completionCallback );

                bl::ThreadPoolDefault::getDefault( bl::ThreadPoolId::GeneralPurpose ) -> aioService().post(
                    [ callback ]() -> void
                    {
                        callback( nullptr /* exception */ );
                    }
                    );
            }

            virtual bool isConnected() const NOEXCEPT OVERRIDE
            {
                return true;
            }
        };

        typedef bl::om::ObjectImpl< TakingDispatchT<> >                         TakingDispatch;

        /**
         * @brief The library's conversation, which counts the messages it is done with
         */

        template
        <
            typename E = void
        >
        class CountingConversationT : public bl::messaging::ConversationProcessingBaseImpl<>
        {
            BL_DECLARE_OBJECT_IMPL( CountingConversationT )

        protected:

            typedef bl::messaging::ConversationProcessingBaseImpl<>             base_type;

            CountingConversationT(
                SAA_in          const bl::uuid_t&                               peerId,
                SAA_in          const bl::uuid_t&                               targetPeerId,
                SAA_in          const bl::uuid_t&                               conversationId,
                SAA_inout       bl::om::ObjPtr< base_type::object_dispatch_t >&&  objectDispatcher
                )
                :
                base_type( peerId, targetPeerId, conversationId, BL_PARAM_FWD( objectDispatcher ) ),
                turnsLeft( 1U ),
                processed( 0U ),
                isLeaving( false )
            {
                /*
                 * Longer than the test waits for anything
                 */

                m_timeout = bl::time::seconds( 120 );
            }

            virtual void processCurrentMessage() OVERRIDE
            {
                if( ! --turnsLeft )
                {
                    m_currentMessage = MessageInfo();

                    turnsLeft = 1U;
                    ++processed;
                }
            }

        public:

            /**
             * @brief How many turns the message takes which it is busy with, or the next one
             */

            std::atomic< std::size_t >                                          turnsLeft;
            std::atomic< std::size_t >                                          processed;

            /**
             * @brief Whether it leaves every message lying, as a conversation with an onProcessing( ) of its own can
             */

            std::atomic< bool >                                                 isLeaving;

            /**
             * @brief Called once, when the processing has started: before it looks for a message, and behind that
             */

            bl::cpp::void_callback_t                                            aheadOfTheLook;
            bl::cpp::void_callback_t                                            behindTheLook;

            void onProcessing()
            {
                call( aheadOfTheLook );

                if( ! isLeaving )
                {
                    base_type::onProcessing();
                }

                call( behindTheLook );
            }

            void expectAcknowledgment( SAA_in const bl::uuid_t& messageId )
            {
                BL_MUTEX_GUARD( m_lock );

                m_lastSentMessageId = messageId;
                m_lastUnacknowledgedMessageSent = bl::time::microsec_clock::universal_time();
                m_isAckExpected = true;
            }

            bool isAcknowledgmentExpected() const
            {
                BL_MUTEX_GUARD( m_lock );

                return m_isAckExpected;
            }

        private:

            /**
             * @brief Calls it once
             */

            static void call( SAA_inout bl::cpp::void_callback_t& callback )
            {
                bl::cpp::void_callback_t once;

                once.swap( callback );

                if( once )
                {
                    once();
                }
            }
        };

        typedef bl::om::ObjectImpl< CountingConversationT<> >                   CountingConversation;

        template
        <
            typename E = void
        >
        class ConversationTaskT : public bl::messaging::ConversationProcessingTaskT< CountingConversation >
        {
            BL_DECLARE_OBJECT_IMPL( ConversationTaskT )

        protected:

            typedef bl::messaging::ConversationProcessingTaskT< CountingConversation >  base_type;

            ConversationTaskT( SAA_in bl::om::ObjPtr< CountingConversation >&& conversation )
                :
                base_type( BL_PARAM_FWD( conversation ) )
            {
            }

        public:

            bool isTimerNext() const
            {
                BL_MUTEX_GUARD( this -> m_lock );

                return this -> m_wrappedTask == this -> m_timerTask;
            }
        };

        typedef bl::om::ObjectImpl< ConversationTaskT<> >                       ConversationTask;

        /**
         * @brief A conversation's task, and what its queue does with it, one turn after the other. Between two calls
         * the next turn is chosen and not started yet
         */

        class Turns
        {
            BL_NO_COPY_OR_MOVE( Turns )

        public:

            explicit Turns( SAA_in std::string&& name )
                :
                m_name( BL_PARAM_FWD( name ) ),
                m_peerId( bl::uuids::create() ),
                m_remotePeerId( bl::uuids::create() ),
                m_conversationId( bl::uuids::create() ),
                m_queue(
                    bl::tasks::ExecutionQueueImpl::createInstance< bl::tasks::ExecutionQueue >()
                    ),
                m_eq( bl::om::getSharedPtr< bl::tasks::ExecutionQueue >( m_queue ) ),
                m_dispatch( TakingDispatch::createInstance< bl::messaging::MessagingClientObjectDispatch >() ),
                m_conversation(
                    CountingConversation::createInstance(
                        m_peerId,
                        m_remotePeerId,
                        m_conversationId,
                        bl::om::copy( m_dispatch )
                        )
                    ),
                m_impl( ConversationTask::createInstance( bl::om::copy( m_conversation ) ) ),
                m_task( bl::om::qi< bl::tasks::Task >( m_impl ) ),
                m_isReady( std::make_shared< std::atomic< bool > >( false ) )
            {
            }

            ~Turns() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                m_queue -> dispose();

                BL_NOEXCEPT_END()
            }

            CountingConversation& conversation() NOEXCEPT
            {
                return *m_conversation;
            }

            void push()
            {
                const auto message = bl::messaging::MessagingUtils::createBrokerProtocolMessage(
                    bl::messaging::MessageType::AsyncRpcDispatch,
                    m_conversationId,
                    bl::str::empty()                                            /* tokenType */,
                    bl::str::empty()                                            /* tokenData */,
                    bl::uuids::create()                                         /* messageId */
                    );

                message -> sourcePeerId( bl::uuids::uuid2string( m_remotePeerId ) );

                m_impl -> pushMessage( m_peerId, message, nullptr /* payload */ );
            }

            void pushAcknowledgment( SAA_in const bl::uuid_t& messageId )
            {
                m_impl -> pushMessage(
                    m_peerId,
                    bl::messaging::MessagingUtils::createAcknowledgmentMessage( m_conversationId, messageId ),
                    nullptr                                                     /* payload */
                    );
            }

            void requestCancel()
            {
                m_task -> requestCancel();
            }

            void start()
            {
                const auto isReady = m_isReady;

                *isReady = false;

                m_task -> scheduleNothrow(
                    m_eq,
                    [ isReady ]() NOEXCEPT -> void
                    {
                        *isReady = true;
                    }
                    );
            }

            bool endsWithin( SAA_in const bl::time::time_duration& duration ) const
            {
                const auto deadline =
                    bl::os::chrono::steady_clock::now() +
                    bl::os::chrono::milliseconds( duration.total_milliseconds() );

                while( ! *m_isReady && bl::os::chrono::steady_clock::now() < deadline )
                {
                    bl::os::sleep( bl::time::milliseconds( 1 ) );
                }

                return *m_isReady;
            }

            /**
             * @brief Lets the task choose its next turn: a message to send, the processing or the timer
             */

            void choose()
            {
                m_task -> setCompletedState();

                UTF_REQUIRE( bl::om::areEqual( m_task, m_task -> continuationTask() ) );
            }

            /**
             * @brief What the task ends with, where its last turn has failed and nothing follows
             */

            auto failureOfTheLastTurn() const -> bl::eh::error_code
            {
                m_task -> setCompletedState();

                UTF_CHECK( nullptr == m_task -> continuationTask() );

                return bl::eh::errorCodeFromExceptionPtr( m_task -> exception() );
            }

            /**
             * @brief One turn, which has to end by itself. A timer which does not is ended, so that the case can go on
             */

            void run()
            {
                start();

                if( ! endsWithin( bl::time::seconds( 10 ) ) )
                {
                    UTF_ERROR_MESSAGE( m_name + ": a turn does not end by itself" );

                    endTheTimer();

                    UTF_REQUIRE( endsWithin( bl::time::seconds( 10 ) ) );
                }
            }

            /**
             * @brief Ends a timer which runs, as when its interval is over
             */

            void endTheTimer()
            {
                m_impl -> m_timerTask -> requestCancel();
            }

            /**
             * @brief Runs one turn after the other until the timer is next
             */

            void goToTheTimer()
            {
                while( ! m_impl -> isTimerNext() )
                {
                    run();
                    choose();
                }
            }

            /**
             * @brief Runs one turn after the other, the timer's as well, until so many messages are done
             */

            void process( SAA_in const std::size_t count )
            {
                for( std::size_t i = 0U; i < 20U && m_conversation -> processed < count; ++i )
                {
                    run();
                    choose();
                }

                UTF_CHECK_EQUAL( m_conversation -> processed.load(), count );
            }

            /**
             * @brief The timer is next, and it has to wait. It goes on running
             */

            void rest()
            {
                UTF_REQUIRE( m_impl -> isTimerNext() );

                start();

                UTF_CHECK( ! endsWithin( bl::time::milliseconds( 100 ) ) );
            }

            /**
             * @brief Waits for the end of a turn which is running, and lets the task choose the next one
             */

            void finish()
            {
                UTF_REQUIRE( endsWithin( bl::time::seconds( 10 ) ) );

                choose();
            }

        private:

            const std::string                                                   m_name;
            const bl::uuid_t                                                    m_peerId;
            const bl::uuid_t                                                    m_remotePeerId;
            const bl::uuid_t                                                    m_conversationId;
            const bl::om::ObjPtr< bl::tasks::ExecutionQueue >                   m_queue;
            const std::shared_ptr< bl::tasks::ExecutionQueue >                  m_eq;
            const bl::om::ObjPtr< bl::messaging::MessagingClientObjectDispatch >  m_dispatch;
            const bl::om::ObjPtr< CountingConversation >                        m_conversation;
            const bl::om::ObjPtr< ConversationTask >                            m_impl;
            const bl::om::ObjPtr< bl::tasks::Task >                             m_task;
            const std::shared_ptr< std::atomic< bool > >                        m_isReady;
        };

    } // conversation

} // utest

/**
 * @brief A message, an acknowledgment and a cancel do not wait for the timer of a conversation, whenever they come. It
 * does wait where there is nothing to do
 */

UTF_AUTO_TEST_CASE( Tasks_NothingWaitsForTheConversationsTimerTests )
{
    using namespace bl;
    using namespace utest::conversation;

    /*
     * What comes while a turn runs comes on another thread, as from a broker
     */

    const auto onAnotherThread = []( SAA_in const cpp::void_callback_t& callback ) -> cpp::void_callback_t
    {
        return [ callback ]() -> void
        {
            os::thread( callback ).join();
        };
    };

    /*
     * As ever: the timer waits, and a message ends it. It has to have run once for the rest, since a timer which has
     * never run keeps an early cancel
     */

    const auto begin = []( SAA_inout Turns& turns ) -> void
    {
        turns.goToTheTimer();
        turns.rest();

        turns.push();

        turns.finish();
        turns.process( 1U );
        turns.goToTheTimer();
    };

    /*
     * A message which comes between the choice of the timer and its start
     */

    {
        Turns turns( "A message before the timer starts" );

        begin( turns );

        turns.push();

        turns.process( 2U );
    }

    /*
     * Two which come one right behind the other
     */

    {
        Turns turns( "Two messages" );

        begin( turns );

        turns.push();
        turns.push();

        turns.process( 3U );
    }

    /*
     * One which comes when the processing for another has just started. That turn takes neither, since the
     * acknowledgment has to be sent first
     */

    {
        Turns turns( "A message while the processing starts" );

        begin( turns );

        turns.push();

        turns.conversation().aheadOfTheLook = onAnotherThread( [ & ]() -> void { turns.push(); } );

        turns.process( 3U );
    }

    /*
     * The acknowledgment which the conversation waits for, when the processing has looked for it already. It is taken
     * also while the conversation is busy with a message
     */

    {
        Turns turns( "An acknowledgment while the processing runs" );

        begin( turns );

        turns.conversation().turnsLeft = 3U;

        turns.push();

        turns.run();
        turns.choose();
        turns.goToTheTimer();

        const auto messageId = uuids::create();

        turns.conversation().expectAcknowledgment( messageId );
        turns.conversation().behindTheLook =
            onAnotherThread( [ & ]() -> void { turns.pushAcknowledgment( messageId ); } );

        turns.rest();
        turns.endTheTimer();
        turns.finish();

        turns.goToTheTimer();

        UTF_CHECK( turns.conversation().isAcknowledgmentExpected() );

        turns.run();
        turns.choose();
        turns.run();

        UTF_CHECK( ! turns.conversation().isAcknowledgmentExpected() );
    }

    /*
     * Two acknowledgments. The second is expected and comes when the processing has just taken the first, so that there
     * is one to take each time when the timer starts
     */

    {
        Turns turns( "Two acknowledgments" );

        begin( turns );

        const auto messageId1 = uuids::create();
        const auto messageId2 = uuids::create();

        turns.conversation().expectAcknowledgment( messageId1 );
        turns.conversation().behindTheLook = onAnotherThread(
            [ & ]() -> void
            {
                turns.conversation().expectAcknowledgment( messageId2 );
                turns.pushAcknowledgment( messageId2 );
            }
            );

        turns.pushAcknowledgment( messageId1 );

        turns.run();
        turns.choose();
        turns.goToTheTimer();

        UTF_CHECK( turns.conversation().isAcknowledgmentExpected() );

        turns.run();
        turns.choose();
        turns.run();

        UTF_CHECK( ! turns.conversation().isAcknowledgmentExpected() );
    }

    /*
     * One which the processing leaves lying although it is not busy. The task lets it look, and rests then
     */

    {
        Turns turns( "A message which is left lying" );

        begin( turns );

        turns.conversation().isLeaving = true;

        turns.push();

        turns.run();
        turns.choose();
        turns.goToTheTimer();
        turns.rest();

        turns.conversation().isLeaving = false;

        turns.endTheTimer();

        turns.finish();
        turns.process( 2U );
    }

    /*
     * One which comes while the conversation is busy with another. It lies until that one is done, and the timer waits
     * meanwhile. Then it is taken at once
     */

    {
        Turns turns( "A message for a conversation which is busy" );

        begin( turns );

        turns.conversation().turnsLeft = 3U;

        turns.push();

        turns.run();
        turns.choose();
        turns.goToTheTimer();
        turns.rest();

        turns.push();

        turns.finish();
        turns.goToTheTimer();
        turns.rest();

        turns.endTheTimer();

        turns.finish();
        turns.process( 3U );
    }

    /*
     * A cancel which comes between the choice of the timer and its start
     */

    {
        Turns turns( "A cancel before the timer starts" );

        begin( turns );

        turns.requestCancel();
        turns.run();

        UTF_CHECK_THROW( turns.choose(), SystemException );
    }

    /*
     * One which comes between the choice of the processing and its start. The processing has run before, since a task
     * which has never run keeps an early cancel. Its turn is posted to the pool ahead of the cancel, so no thread of
     * the pool may take it until the cancel is there
     */

    {
        Turns turns( "A cancel before the processing starts" );

        begin( turns );

        turns.rest();
        turns.endTheTimer();
        turns.finish();

        std::atomic< bool > hasLooked( false );

        turns.conversation().aheadOfTheLook = [ &hasLooked ]() -> void { hasLooked = true; };

        turns.requestCancel();

        {
            utest::heldiothreads::HeldThreads held( ThreadPoolId::GeneralPurpose, 0U /* toLeave */ );

            UTF_REQUIRE( held.isHeld() );

            turns.start();
        }

        UTF_REQUIRE( turns.endsWithin( time::seconds( 10 ) ) );

        UTF_CHECK( ! hasLooked );

        /*
         * The turn itself has failed, so there is no next one to choose
         */

        UTF_CHECK_EQUAL( turns.failureOfTheLastTurn(), eh::error_code( asio::error::operation_aborted ) );
    }
}

#endif /* __UTEST_TESTCONVERSATIONTASK_H_ */
