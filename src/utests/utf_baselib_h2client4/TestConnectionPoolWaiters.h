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

#ifndef __UTEST_TESTCONNECTIONPOOLWAITERS_H_
#define __UTEST_TESTCONNECTIONPOOLWAITERS_H_

#include <baselib/httpclient/ConnectionPool.h>
#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/tasks/SimpleTaskControlToken.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TaskControlToken.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/ThreadPool.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <atomic>
#include <cstddef>
#include <memory>
#include <string>

#include <utests/baselib/Utf.h>

/************************************************************************
 * The pool dispatches by the server's own limit and looks after its waiters - CS-25 of
 * notes/plans/http2-full-review-implementation-plan.md, for findings 21, 1, 5, 30, 42 and nits N18, N26
 * and N33 of notes/plans/issues/http2-full-review-2026-12-27-record.md
 *
 * The harness is TestConnectionPool.h's and TestConnectionPoolRetiredEntry.h's, which this module's
 * Main.cpp includes ahead of this file. examineNow( ) runs a pass of the pool on the case's own thread,
 * so what the pool decides is settled when it returns, and nothing here waits to see that something does
 * not happen
 */

namespace utest
{
    namespace connpoolwaiters
    {
        using utest::connpool::StubFactory;
        using utest::connpool::answers_ptr_t;
        using utest::connpool::factory_ptr_t;
        using utest::connpool::pool_impl_t;

        using utest::connpoolretired::examineNow;

        typedef bl::om::ObjPtr< pool_impl_t >                                   pool_ptr_t;

        typedef bl::om::ObjPtrCopyable< bl::tasks::TaskControlToken >           token_ptr_t;

        inline auto createToken() -> bl::om::ObjPtr< bl::tasks::TaskControlTokenRW >
        {
            return bl::tasks::SimpleTaskControlTokenImpl::createInstance< bl::tasks::TaskControlTokenRW >();
        }

        inline auto readOnly( SAA_in const bl::om::ObjPtr< bl::tasks::TaskControlTokenRW >& token ) -> token_ptr_t
        {
            return token_ptr_t::acquireRef( token.get() );
        }

        /**
         * @brief A request with the timeout it is given; zero asks for none
         */

        inline auto makeTimedRequest( SAA_in const long timeoutInMilliseconds ) -> bl::httpclient::ClientRequest
        {
            auto request = utest::connpool::makeRequest( true /* isReplayable */ );

            request.totalTimeout( bl::time::milliseconds( timeoutInMilliseconds ) );

            return request;
        }

        inline auto connectionAt(
            SAA_in          const factory_ptr_t&                                factory,
            SAA_in          const std::size_t                                   index
            )
            -> bl::om::ObjPtr< bl::httpclient::ClientConnection >
        {
            return bl::om::qi< bl::httpclient::ClientConnection >( factory -> taskAt( index ) );
        }

        /**
         * @brief Something which happens once, on another thread
         */

        class Event FINAL
        {
        private:

            mutable bl::os::mutex                                               m_lock;
            mutable bl::os::condition_variable                                  m_cv;

            bool                                                                m_isSet;

        public:

            Event()
                :
                m_isSet( false )
            {
            }

            void set()
            {
                BL_MUTEX_GUARD( m_lock );

                m_isSet = true;

                m_cv.notify_all();
            }

            bool isSet() const
            {
                BL_MUTEX_GUARD( m_lock );

                return m_isSet;
            }

            bool waitFor( SAA_in_opt const std::size_t timeoutInMilliseconds = 10000U ) const
            {
                bl::os::mutex_unique_lock guard( m_lock );

                return m_cv.wait_for(
                    guard,
                    bl::os::chrono::milliseconds( timeoutInMilliseconds ),
                    [ this ]() -> bool
                    {
                        return m_isSet;
                    }
                    );
            }
        };

        /**
         * @brief What a body source notes of itself, for a case which outlives it
         */

        struct SourceNotes
        {
            Event                                                               end;
            std::atomic< std::size_t >                                          rewindQueries;

            SourceNotes()
                :
                rewindQueries( 0U )
            {
            }
        };

        typedef std::shared_ptr< SourceNotes >                                  notes_ptr_t;

        /**
         * @brief A body source which cannot rewind, and notes when it is asked and when it ends
         */

        template
        <
            typename E = void
        >
        class NotingBodySourceT : public bl::httpclient::BodySource
        {
            BL_CTR_DEFAULT( NotingBodySourceT, protected )
            BL_DECLARE_OBJECT_IMPL_NO_DESTRUCTOR( NotingBodySourceT )

            BL_QITBL_BEGIN()
                BL_QITBL_ENTRY( bl::httpclient::BodySource )
            BL_QITBL_END( bl::httpclient::BodySource )

        protected:

            const notes_ptr_t                                                   m_notes;

            explicit NotingBodySourceT( SAA_in const notes_ptr_t& notes )
                :
                m_notes( notes )
            {
            }

            ~NotingBodySourceT() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                m_notes -> end.set();

                BL_NOEXCEPT_END()
            }

        public:

            virtual auto read( SAA_inout bl::data::DataBlock& target )
                -> bl::httpclient::BodyReadResult OVERRIDE
            {
                BL_UNUSED( target );

                bl::httpclient::BodyReadResult result;

                result.isEndOfStream = true;

                return result;
            }

            virtual bool canRewind() const NOEXCEPT OVERRIDE
            {
                ++m_notes -> rewindQueries;

                return false;
            }

            virtual void rewind() OVERRIDE
            {
                BL_THROW(
                    bl::NotSupportedException(),
                    BL_MSG()
                        << "This body source cannot rewind"
                    );
            }
        };

        typedef bl::om::ObjectImpl< NotingBodySourceT<> >                       NotingBodySource;

        inline auto createSource( SAA_in const notes_ptr_t& notes )
            -> bl::om::ObjPtrCopyable< bl::httpclient::BodySource >
        {
            return bl::om::ObjPtrCopyable< bl::httpclient::BodySource >(
                NotingBodySource::createInstance< bl::httpclient::BodySource >( notes )
                );
        }

        /**
         * @brief Keeps every thread of the general purpose pool busy for as long as it lives, so that no
         * maintenance tick can run
         */

        class BlockedThreads FINAL
        {
        private:

            struct State
            {
                bl::os::mutex                                                   lock;
                bl::os::condition_variable                                      cv;

                std::size_t                                                     blocked;
                bool                                                            isReleased;

                State()
                    :
                    blocked( 0U ),
                    isReleased( false )
                {
                }
            };

            const std::shared_ptr< State >                                      m_state;

        public:

            BlockedThreads()
                :
                m_state( std::make_shared< State >() )
            {
                const auto threadPool =
                    bl::ThreadPoolDefault::getDefault( bl::ThreadPoolId::GeneralPurpose );

                const auto count = threadPool -> size();
                const auto state = m_state;

                for( std::size_t i = 0U; i < count; ++i )
                {
                    threadPool -> aioService().post(
                        [ state ]() -> void
                        {
                            bl::os::mutex_unique_lock guard( state -> lock );

                            ++state -> blocked;

                            state -> cv.notify_all();

                            state -> cv.wait(
                                guard,
                                [ &state ]() -> bool
                                {
                                    return state -> isReleased;
                                }
                                );
                        }
                        );
                }

                bool areAllBlocked = false;

                {
                    bl::os::mutex_unique_lock guard( m_state -> lock );

                    areAllBlocked = m_state -> cv.wait_for(
                        guard,
                        bl::os::chrono::seconds( 30 ),
                        [ this, count ]() -> bool
                        {
                            return count == m_state -> blocked;
                        }
                        );
                }

                if( ! areAllBlocked )
                {
                    /*
                     * The destructor does not run for a constructor which throws
                     */

                    release();

                    UTF_FAIL( "a thread of the general purpose pool is busy with something else" );
                }
            }

            ~BlockedThreads() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                release();

                BL_NOEXCEPT_END()
            }

        private:

            void release()
            {
                BL_MUTEX_GUARD( m_state -> lock );

                m_state -> isReleased = true;

                m_state -> cv.notify_all();
            }
        };

        /**
         * @brief How many requests a connection carries by the limit which its server states
         *
         * The requests can be sent once only and have no retry, so each one the pool hands out over the
         * limit would be lost
         */

        inline void acquireMany(
            SAA_in          const pool_ptr_t&                                   pool,
            SAA_in          const answers_ptr_t&                                answers,
            SAA_in          const std::size_t                                   count
            )
        {
            for( std::size_t i = 0U; i < count; ++i )
            {
                utest::connpool::acquireInto(
                    pool,
                    utest::connpool::makeKey(),
                    utest::connpool::makeRequest( false /* isReplayable */ ),
                    answers,
                    i
                    );
            }
        }

        inline std::size_t carriedByASilentConnectionWhichStates( SAA_in const std::size_t limit )
        {
            const auto factory = std::make_shared< StubFactory >();
            const auto answers = std::make_shared< utest::connpool::Answers >();

            factory -> initialState = bl::httpclient::ConnectionState::Ready;
            factory -> isSilent = true;

            bl::httpclient::ConnectionPoolPolicy policy;

            policy.maxRetriesPerRequest = 0U;

            const auto pool = pool_impl_t::createInstance( utest::connpool::factoryOf( factory ), policy );

            const utest::connpool::PoolGuard guard( pool );

            acquireMany( pool, answers, limit + 5U );

            UTF_REQUIRE_EQUAL( pool -> slotsInUse( connectionAt( factory, 0U ) ), 1U );

            factory -> taskAt( 0U ) -> setReady( limit );

            examineNow( pool );

            return pool -> slotsInUse( connectionAt( factory, 0U ) );
        }

        inline std::size_t carriedByAnIdleConnectionWhichStated(
            SAA_in          const std::size_t                                   limitWhenIdle,
            SAA_in          const std::size_t                                   countBeforeTheChange,
            SAA_in          const std::size_t                                   limitAfterwards
            )
        {
            const auto factory = std::make_shared< StubFactory >();
            const auto answers = std::make_shared< utest::connpool::Answers >();

            factory -> initialState = bl::httpclient::ConnectionState::Ready;
            factory -> initialFreeSlots = 1U;

            bl::httpclient::ConnectionPoolPolicy policy;

            policy.maxRetriesPerRequest = 0U;

            const auto pool = pool_impl_t::createInstance( utest::connpool::factoryOf( factory ), policy );

            const utest::connpool::PoolGuard guard( pool );

            /*
             * One request comes and goes, and the server states its limit while nothing runs
             */

            acquireMany( pool, answers, 1U );

            const auto connection = connectionAt( factory, 0U );

            factory -> taskAt( 0U ) -> setReady( limitWhenIdle );

            pool -> releaseStream( connection, 1U, bl::httpclient::RequestOutcome::Completed );

            UTF_REQUIRE_EQUAL( pool -> slotsInUse( connection ), 0U );

            acquireMany( pool, answers, countBeforeTheChange );

            UTF_REQUIRE_EQUAL( pool -> slotsInUse( connection ), countBeforeTheChange );

            factory -> taskAt( 0U ) -> setReady( limitAfterwards );

            acquireMany( pool, answers, limitAfterwards + 5U );

            return pool -> slotsInUse( connection );
        }

        /**
         * @brief A pool which can collect a pass and act on it later, as a thread does which loses its
         * turn between the two
         */

        template
        <
            typename E = void
        >
        class HoldingPoolT : public bl::httpclient::ConnectionPoolImplT< E >
        {
            BL_DECLARE_OBJECT_IMPL( HoldingPoolT )

        protected:

            typedef bl::httpclient::ConnectionPoolImplT< E >                    base_type;

            typename base_type::Actions                                         m_heldActions;

            HoldingPoolT(
                SAA_in          bl::httpclient::connection_factory_t            factory,
                SAA_in          bl::httpclient::ConnectionPoolPolicy            policy
                )
                :
                base_type( BL_PARAM_FWD( factory ), BL_PARAM_FWD( policy ) )
            {
            }

        public:

            /**
             * @brief Changes something and examines every key, with no other pass in between
             */

            void changeAndHoldTheActions( SAA_in const bl::cpp::void_callback_t& change )
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                change();

                base_type::examineAll( m_heldActions );
            }

            void runTheHeldActions()
            {
                base_type::runActions( m_heldActions );
            }

            /**
             * @brief Lets the time pass for which adopted drivers are kept
             */

            void letTheKeptTimePass()
            {
                BL_MUTEX_GUARD( base_type::m_lock );

                for( auto& pair : base_type::m_keys )
                {
                    for( const auto& entry : pair.second.connections )
                    {
                        entry -> keptUntil = base_type::now();
                    }
                }
            }
        };

        typedef bl::om::ObjectImpl< HoldingPoolT<> >                            HoldingPool;

        /**
         * @brief Waits, BOUNDED, until the pool has given up one establishment. That is a number of the pool, for which
         * it has no event. The case asks for it afterwards
         */

        inline void waitForEstablishmentTimeout( SAA_in const pool_impl_t& pool )
        {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds( 10 );

            while(
                0U == pool.stats().establishmentTimeouts &&
                std::chrono::steady_clock::now() < deadline
                )
            {
                bl::os::sleep( bl::time::milliseconds( 5 ) );
            }
        }

    } // connpoolwaiters

} // utest

/**
 * @brief The pool hands out as many requests as the server allows, and neither more nor fewer
 *
 * The stub's free slots do not move when the pool hands out a request, which is how a driver looks that
 * has not seen the request yet
 */

UTF_AUTO_TEST_CASE( H2Pool_DispatchesByTheStatedLimitTests )
{
    using namespace utest::connpoolwaiters;

    /*
     * The first request goes out while the server is silent, and then it states its limit. The one which
     * is out counts, also against a limit of 0
     */

    UTF_CHECK_EQUAL( carriedByASilentConnectionWhichStates( 0U ), 1U );
    UTF_CHECK_EQUAL( carriedByASilentConnectionWhichStates( 1U ), 1U );
    UTF_CHECK_EQUAL( carriedByASilentConnectionWhichStates( 2U ), 2U );
    UTF_CHECK_EQUAL( carriedByASilentConnectionWhichStates( 3U ), 3U );
    UTF_CHECK_EQUAL( carriedByASilentConnectionWhichStates( 100U ), 100U );

    /*
     * The pool has a ceiling of its own
     */

    UTF_CHECK_EQUAL( carriedByASilentConnectionWhichStates( 300U ), 256U );

    /*
     * A limit which was stated while nothing ran: raised, lowered, and left alone
     */

    UTF_CHECK_EQUAL( carriedByAnIdleConnectionWhichStated( 3U, 3U, 100U ), 100U );
    UTF_CHECK_EQUAL( carriedByAnIdleConnectionWhichStated( 100U, 1U, 2U ), 2U );

    UTF_CHECK_EQUAL( carriedByAnIdleConnectionWhichStated( 0U, 0U, 0U ), 0U );
    UTF_CHECK_EQUAL( carriedByAnIdleConnectionWhichStated( 1U, 1U, 1U ), 1U );
    UTF_CHECK_EQUAL( carriedByAnIdleConnectionWhichStated( 2U, 1U, 2U ), 2U );
    UTF_CHECK_EQUAL( carriedByAnIdleConnectionWhichStated( 3U, 1U, 3U ), 3U );
    UTF_CHECK_EQUAL( carriedByAnIdleConnectionWhichStated( 100U, 1U, 100U ), 100U );

    {
        /*
         * A driver which offers no slot gets nothing, whatever its server allows
         */

        const auto factory = std::make_shared< StubFactory >();
        const auto answers = std::make_shared< utest::connpool::Answers >();

        factory -> initialState = bl::httpclient::ConnectionState::Ready;
        factory -> initialFreeSlots = 0U;

        const auto pool = pool_impl_t::createInstance(
            utest::connpool::factoryOf( factory ),
            bl::httpclient::ConnectionPoolPolicy()
            );

        const utest::connpool::PoolGuard guard( pool );

        acquireMany( pool, answers, 3U );

        factory -> taskAt( 0U ) -> setLimit( 3U );

        examineNow( pool );

        UTF_CHECK_EQUAL( pool -> slotsInUse( connectionAt( factory, 0U ) ), 0U );

        factory -> taskAt( 0U ) -> setReady( 3U );

        examineNow( pool );

        UTF_CHECK_EQUAL( pool -> slotsInUse( connectionAt( factory, 0U ) ), 3U );
    }

    {
        /*
         * A connection which states no limit at all carries one request at a time, as one over HTTP/1.1
         * does
         */

        const auto connection = bl::om::qi< bl::httpclient::ClientConnection >(
            utest::pooledrequest::RuleKeepingConnection::createInstance(
                bl::httpclient::NegotiatedProtocol::withoutAlpn( bl::httpclient::HttpProtocol::Http11 )
                )
            );

        const auto answers = std::make_shared< utest::connpool::Answers >();

        bl::httpclient::ConnectionPoolPolicy policy;

        policy.maxConnectionsPerKeyHttp11 = 1U;

        const auto pool = pool_impl_t::createInstance(
            utest::pooledrequest::factoryFor(
                connection,
                std::make_shared< std::atomic< std::size_t > >( 0U )
                ),
            policy
            );

        const utest::connpool::PoolGuard guard( pool );

        acquireMany( pool, answers, 2U );

        UTF_REQUIRE( answers -> waitFor( 1U ) );

        examineNow( pool );

        UTF_CHECK_EQUAL( pool -> slotsInUse( connection ), 1U );
        UTF_CHECK_EQUAL( pool -> waiterCount(), 1U );
    }
}

/**
 * @brief A pool which is full gives up the idle connection which was used longest ago
 */

UTF_AUTO_TEST_CASE( H2Pool_AnIdleConnectionMakesRoomTests )
{
    using namespace bl;
    using namespace utest::connpool;
    using namespace utest::connpoolwaiters;

    {
        const auto factory = std::make_shared< StubFactory >();
        const auto answers = std::make_shared< Answers >();

        factory -> initialState = httpclient::ConnectionState::Ready;
        factory -> initialFreeSlots = 1U;

        httpclient::ConnectionPoolPolicy policy;

        policy.maxTotalConnections = 2U;

        const auto pool = pool_impl_t::createInstance( factoryOf( factory ), policy );

        const PoolGuard guard( pool );

        /*
         * The first connection is the older one, and the second one was used longer ago
         */

        const auto completed = httpclient::RequestOutcome::Completed;

        acquireInto( pool, makeKey( "a.example.com" ), makeRequest(), answers, 0U );
        pool -> releaseStream( connectionAt( factory, 0U ), 1U, completed );

        acquireInto( pool, makeKey( "b.example.com" ), makeRequest(), answers, 1U );
        pool -> releaseStream( connectionAt( factory, 1U ), 1U, completed );

        acquireInto( pool, makeKey( "a.example.com" ), makeRequest(), answers, 2U );
        pool -> releaseStream( connectionAt( factory, 0U ), 2U, completed );

        UTF_REQUIRE_EQUAL( factory -> calls(), 2U );

        acquireInto( pool, makeKey( "c.example.com" ), makeRequest(), answers, 3U );

        UTF_REQUIRE_EQUAL( factory -> calls(), 3U );
        UTF_REQUIRE_EQUAL( pool -> connectionCount(), 2U );
        UTF_REQUIRE_EQUAL( pool -> slotsInUse( connectionAt( factory, 2U ) ), 1U );

        UTF_CHECK( factory -> controlAt( 1U ) -> waitForCancel() );
        UTF_CHECK( ! factory -> taskAt( 0U ) -> isCanceled() );

        /*
         * Both are busy now, so a fourth key waits
         */

        acquireInto( pool, makeKey( "a.example.com" ), makeRequest(), answers, 4U );

        UTF_REQUIRE_EQUAL( pool -> slotsInUse( connectionAt( factory, 0U ) ), 1U );

        acquireInto( pool, makeKey( "d.example.com" ), makeRequest(), answers, 5U );

        examineNow( pool );

        UTF_CHECK_EQUAL( factory -> calls(), 3U );
        UTF_CHECK_EQUAL( pool -> waiterCount(), 1U );

        /*
         * And it has its turn when one of them is idle again
         */

        pool -> releaseStream( connectionAt( factory, 2U ), 1U, completed );

        UTF_CHECK_EQUAL( factory -> calls(), 4U );
        UTF_CHECK_EQUAL( pool -> waiterCount(), 0U );
        UTF_CHECK( factory -> controlAt( 2U ) -> waitForCancel() );

        UTF_REQUIRE( answers -> waitFor( 6U ) );
    }

    {
        /*
         * To become ready is a use too: the connection which was ready last and never carried a request
         * stays, and the one which was used before that goes. One which is not ready yet is not idle
         */

        const auto factory = std::make_shared< StubFactory >();
        const auto answers = std::make_shared< Answers >();

        factory -> initialState = httpclient::ConnectionState::Ready;
        factory -> initialFreeSlots = 1U;

        httpclient::ConnectionPoolPolicy policy;

        policy.maxTotalConnections = 2U;

        const auto pool = pool_impl_t::createInstance( factoryOf( factory ), policy );

        const PoolGuard guard( pool );

        acquireInto( pool, makeKey( "a.example.com" ), makeRequest(), answers, 0U );

        factory -> initialState = httpclient::ConnectionState::Connecting;
        factory -> initialFreeSlots = 0U;

        const auto token = createToken();

        acquireInto(
            pool,
            makeKey( "b.example.com" ),
            makeRequest( false /* isReplayable */ ),
            answers,
            1U,
            readOnly( token )
            );

        token -> requestCancel();

        examineNow( pool );

        acquireInto( pool, makeKey( "c.example.com" ), makeRequest(), answers, 2U );

        UTF_CHECK_EQUAL( factory -> calls(), 2U );
        UTF_CHECK_EQUAL( pool -> waiterCount(), 1U );

        const auto completed = httpclient::RequestOutcome::Completed;

        pool -> releaseStream( connectionAt( factory, 0U ), 1U, completed );

        UTF_CHECK_EQUAL( factory -> calls(), 3U );
        UTF_CHECK( factory -> taskAt( 0U ) -> isCanceled() );
        UTF_CHECK( ! factory -> taskAt( 1U ) -> isCanceled() );

        factory -> taskAt( 2U ) -> setReady( 1U );

        examineNow( pool );

        pool -> releaseStream( connectionAt( factory, 2U ), 1U, completed );

        factory -> taskAt( 1U ) -> setReady( 1U );

        examineNow( pool );

        acquireInto( pool, makeKey( "d.example.com" ), makeRequest(), answers, 3U );

        UTF_CHECK_EQUAL( factory -> calls(), 4U );
        UTF_CHECK( factory -> taskAt( 2U ) -> isCanceled() );
        UTF_CHECK( ! factory -> taskAt( 1U ) -> isCanceled() );
    }

    {
        /*
         * A connection whose own key has a waiter is not given up, although nothing runs on it: its
         * server allows no request for the moment
         */

        const auto factory = std::make_shared< StubFactory >();
        const auto answers = std::make_shared< Answers >();

        factory -> initialState = httpclient::ConnectionState::Ready;
        factory -> initialFreeSlots = 0U;

        httpclient::ConnectionPoolPolicy policy;

        policy.maxTotalConnections = 1U;

        const auto pool = pool_impl_t::createInstance( factoryOf( factory ), policy );

        const PoolGuard guard( pool );

        acquireInto( pool, makeKey( "a.example.com" ), makeRequest(), answers, 0U );
        acquireInto( pool, makeKey( "b.example.com" ), makeRequest(), answers, 1U );

        examineNow( pool );

        UTF_CHECK_EQUAL( factory -> calls(), 1U );
        UTF_CHECK_EQUAL( pool -> waiterCount(), 2U );
        UTF_CHECK( ! factory -> taskAt( 0U ) -> isCanceled() );
    }
}

/**
 * @brief A request which was cancelled leaves the queue, wherever it stands, and the pool holds nothing
 * of the caller's while a request waits
 */

UTF_AUTO_TEST_CASE( H2Pool_ACancelledWaiterLeavesTheQueueTests )
{
    using namespace bl;
    using namespace utest::connpool;
    using namespace utest::connpoolwaiters;

    const auto factory = std::make_shared< StubFactory >();
    const auto answers = std::make_shared< Answers >();

    factory -> initialState = httpclient::ConnectionState::Ready;
    factory -> initialFreeSlots = 0U;

    const auto pool = pool_impl_t::createInstance( factoryOf( factory ), httpclient::ConnectionPoolPolicy() );

    const PoolGuard guard( pool );

    const auto key = makeKey();

    const auto sourceOfTheRequest = std::make_shared< SourceNotes >();
    const auto sourceOfTheCallback = std::make_shared< SourceNotes >();

    const auto token = createToken();

    acquireInto( pool, key, makeTimedRequest( 0L ), answers, 0U );

    {
        auto request = makeTimedRequest( 0L );

        request.bodySource( createSource( sourceOfTheRequest ) );

        const auto held = createSource( sourceOfTheCallback );

        pool -> acquire(
            key,
            request,
            [ answers, held ](
                SAA_in_opt      const om::ObjPtr< httpclient::ClientConnection >&   connection,
                SAA_in_opt      const std::exception_ptr&                           exception
                ) -> void
            {
                answers -> record( 1U, connection, exception );
            },
            readOnly( token )
            );
    }

    acquireInto( pool, key, makeTimedRequest( 0L ), answers, 2U );

    UTF_CHECK( sourceOfTheRequest -> end.isSet() );
    UTF_REQUIRE( ! sourceOfTheCallback -> end.isSet() );
    UTF_REQUIRE_EQUAL( pool -> waiterCount(), 3U );

    token -> requestCancel();

    /*
     * It stands in the middle of the queue, which the pool looks through at a tick
     */

    UTF_REQUIRE( answers -> waitFor( 1U ) );
    UTF_REQUIRE_EQUAL( pool -> waiterCount(), 2U );

    const auto records = answers -> records();

    UTF_REQUIRE_EQUAL( records[ 0U ].index, 1U );
    UTF_REQUIRE( nullptr == records[ 0U ].connection );
    chkCodeOf( records[ 0U ].exception, asio::error::operation_aborted );

    /*
     * The thread which made the call can hold the callback a little longer
     */

    UTF_CHECK( sourceOfTheCallback -> end.waitFor() );

    /*
     * A cancel is no failure of the pool's
     */

    UTF_CHECK_EQUAL( pool -> stats().failures.value(), 0U );

    /*
     * The other two are still there, and in their order
     */

    const auto connection = connectionAt( factory, 0U );

    factory -> taskAt( 0U ) -> setReady( 1U );

    examineNow( pool );

    UTF_REQUIRE( answers -> waitFor( 2U ) );
    UTF_CHECK_EQUAL( answers -> records()[ 1U ].index, 0U );

    pool -> releaseStream( connection, 1U, httpclient::RequestOutcome::Completed );

    UTF_REQUIRE( answers -> waitFor( 3U ) );
    UTF_CHECK_EQUAL( answers -> records()[ 2U ].index, 2U );

    pool -> releaseStream( connection, 2U, httpclient::RequestOutcome::Completed );

    UTF_CHECK_EQUAL( pool -> waiterCount(), 0U );

    /*
     * One which is over is not served either when the pass which could serve it takes the one ahead of it
     * first, although the pool has just looked through its queue
     */

    factory -> taskAt( 0U ) -> setReady( 0U );

    const auto secondToken = createToken();

    acquireInto( pool, key, makeTimedRequest( 0L ), answers, 3U );
    acquireInto( pool, key, makeTimedRequest( 0L ), answers, 4U, readOnly( secondToken ) );

    secondToken -> requestCancel();

    factory -> taskAt( 0U ) -> setReady( 2U );

    examineNow( pool );

    UTF_CHECK_EQUAL( pool -> slotsInUse( connection ), 1U );
    UTF_CHECK_EQUAL( pool -> waiterCount(), 0U );
}

/**
 * @brief A cancel which meets the dispatch: exactly one answer for each request, and no slot is lost
 */

UTF_AUTO_TEST_CASE( H2Pool_ACancelWhichMeetsTheDispatchTests )
{
    using namespace bl;
    using namespace utest::connpool;
    using namespace utest::connpoolwaiters;

    const std::size_t rounds = 1000U;

    const auto factory = std::make_shared< StubFactory >();
    const auto answers = std::make_shared< Answers >();

    factory -> initialState = httpclient::ConnectionState::Ready;
    factory -> initialFreeSlots = 0U;

    const auto pool = pool_impl_t::createInstance( factoryOf( factory ), httpclient::ConnectionPoolPolicy() );

    const PoolGuard guard( pool );

    std::size_t served = 0U;

    for( std::size_t i = 0U; i < rounds; ++i )
    {
        const auto token = createToken();

        acquireInto( pool, makeKey(), makeTimedRequest( 0L ), answers, i, readOnly( token ) );

        /*
         * Both threads leave the barrier together, and the cancel is held back by a little more in each
         * round, over and over, so that it falls ahead of the dispatch, into it and behind it
         */

        const auto stub = factory -> taskAt( 0U );

        std::atomic< std::size_t > arrived( 0U );

        const auto waitForTheOther = [ &arrived ]() -> void
        {
            ++arrived;

            while( arrived < 2U )
            {
            }
        };

        os::thread canceller(
            [ &token, &pool, &waitForTheOther, &arrived, i ]() -> void
            {
                waitForTheOther();

                for( std::size_t j = 0U; j < ( i % 50U ) * 20U; ++j )
                {
                    ++arrived;
                }

                token -> requestCancel();

                examineNow( pool );
            }
            );

        waitForTheOther();

        stub -> setReady( 1U );

        examineNow( pool );

        canceller.join();

        UTF_REQUIRE( answers -> waitFor( i + 1U ) );

        const auto record = answers -> records().back();

        UTF_REQUIRE_EQUAL( record.index, i );

        stub -> setReady( 0U );

        if( record.connection )
        {
            UTF_REQUIRE( nullptr == record.exception );

            pool -> releaseStream( record.connection, 1U, httpclient::RequestOutcome::Completed );

            ++served;
        }
        else
        {
            chkCodeOf( record.exception, asio::error::operation_aborted );
        }

        UTF_REQUIRE_EQUAL( pool -> slotsInUse( connectionAt( factory, 0U ) ), 0U );
        UTF_REQUIRE_EQUAL( pool -> waiterCount(), 0U );
    }

    pool -> dispose();

    UTF_REQUIRE_EQUAL( answers -> count(), rounds );

    UTF_MESSAGE(
        BL_MSG()
            << "Of "
            << rounds
            << " requests "
            << served
            << " were served and the others cancelled"
        );
}

/**
 * @brief One waiter starts one connection, however often the pool looks
 */

UTF_AUTO_TEST_CASE( H2Pool_OneWaiterStartsOneConnectionTests )
{
    using namespace bl;
    using namespace utest::connpool;
    using namespace utest::connpoolwaiters;

    const auto factory = std::make_shared< StubFactory >();
    const auto answers = std::make_shared< Answers >();

    factory -> protocol = httpclient::HttpProtocol::Http11;
    factory -> initialState = httpclient::ConnectionState::Ready;
    factory -> initialFreeSlots = 1U;

    httpclient::ConnectionPoolPolicy policy;

    policy.ridePreface = false;

    const auto pool = pool_impl_t::createInstance( factoryOf( factory ), policy );

    const PoolGuard guard( pool );

    acquireInto( pool, makeKey(), makeRequest(), answers, 0U );

    UTF_REQUIRE_EQUAL( pool -> slotsInUse( connectionAt( factory, 0U ) ), 1U );

    factory -> initialState = httpclient::ConnectionState::Connecting;
    factory -> initialFreeSlots = 0U;

    acquireInto( pool, makeKey(), makeRequest(), answers, 1U );

    for( std::size_t i = 0U; i < 10U; ++i )
    {
        examineNow( pool );
    }

    UTF_CHECK_EQUAL( factory -> calls(), 2U );
    UTF_CHECK_EQUAL( pool -> waiterCount(), 1U );
}

/**
 * @brief The control of the case above: several requests at once still open their connections side by side
 */

UTF_AUTO_TEST_CASE( H2Pool_SeveralRequestsOpenConnectionsSideBySideTests )
{
    using namespace bl;
    using namespace utest::connpool;
    using namespace utest::connpoolwaiters;

    const auto factory = std::make_shared< StubFactory >();
    const auto answers = std::make_shared< Answers >();

    factory -> protocol = httpclient::HttpProtocol::Http11;
    factory -> initialState = httpclient::ConnectionState::Ready;
    factory -> initialFreeSlots = 1U;

    const auto pool = pool_impl_t::createInstance( factoryOf( factory ), httpclient::ConnectionPoolPolicy() );

    const PoolGuard guard( pool );

    acquireInto( pool, makeKey(), makeRequest(), answers, 0U );

    UTF_REQUIRE_EQUAL( pool -> slotsInUse( connectionAt( factory, 0U ) ), 1U );

    factory -> initialState = httpclient::ConnectionState::Connecting;
    factory -> initialFreeSlots = 0U;

    for( std::size_t i = 1U; i <= 5U; ++i )
    {
        acquireInto( pool, makeKey(), makeRequest(), answers, i );
    }

    UTF_REQUIRE_EQUAL( factory -> calls(), 6U );
    UTF_REQUIRE_EQUAL( pool -> waiterCount(), 0U );

    for( std::size_t i = 1U; i <= 5U; ++i )
    {
        UTF_CHECK_EQUAL( pool -> slotsInUse( connectionAt( factory, i ) ), 1U );
    }

    UTF_REQUIRE( answers -> waitFor( 6U ) );
}

/**
 * @brief A deadline is kept wherever the request stands in the queue, and one which asks for no timeout
 * has none
 */

UTF_AUTO_TEST_CASE( H2Pool_AnExpiredWaiterLeavesAtOnceTests )
{
    using namespace bl;
    using namespace utest::connpool;
    using namespace utest::connpoolwaiters;

    {
        const auto factory = std::make_shared< StubFactory >();
        const auto answers = std::make_shared< Answers >();

        factory -> initialState = httpclient::ConnectionState::Ready;
        factory -> initialFreeSlots = 0U;

        const auto pool =
            pool_impl_t::createInstance( factoryOf( factory ), httpclient::ConnectionPoolPolicy() );

        const PoolGuard guard( pool );

        acquireInto( pool, makeKey(), makeTimedRequest( 60000L ), answers, 0U );
        acquireInto( pool, makeKey(), makeTimedRequest( 200L ), answers, 1U );

        UTF_REQUIRE( answers -> waitFor( 1U ) );

        const auto record = answers -> records().front();

        UTF_CHECK_EQUAL( record.index, 1U );
        UTF_CHECK( isTimeoutException( record.exception ) );
        UTF_CHECK_EQUAL( pool -> waiterCount(), 1U );
    }

    {
        /*
         * The second request says nothing of a timeout and gets the pool's default. It came later than
         * the first one, so if that had the default too, it would be answered first
         */

        const auto factory = std::make_shared< StubFactory >();
        const auto answers = std::make_shared< Answers >();

        factory -> initialState = httpclient::ConnectionState::Ready;
        factory -> initialFreeSlots = 0U;

        httpclient::ConnectionPoolPolicy policy;

        policy.requestTimeout = time::milliseconds( 300 );

        const auto pool = pool_impl_t::createInstance( factoryOf( factory ), policy );

        const PoolGuard guard( pool );

        acquireInto( pool, makeKey(), makeTimedRequest( 0L ), answers, 0U );
        acquireInto( pool, makeKey(), makeRequest(), answers, 1U );

        UTF_REQUIRE( answers -> waitFor( 1U ) );

        const auto record = answers -> records().front();

        UTF_CHECK_EQUAL( record.index, 1U );
        UTF_CHECK( isTimeoutException( record.exception ) );
        UTF_CHECK_EQUAL( pool -> waiterCount(), 1U );
    }
}

/**
 * @brief The pool asks a body source once whether it can rewind, and not in every pass
 */

UTF_AUTO_TEST_CASE( H2Pool_CanRewindIsAskedOnceTests )
{
    using namespace bl;
    using namespace utest::connpool;
    using namespace utest::connpoolwaiters;

    const auto factory = std::make_shared< StubFactory >();
    const auto answers = std::make_shared< Answers >();

    const auto pool = pool_impl_t::createInstance( factoryOf( factory ), httpclient::ConnectionPoolPolicy() );

    const PoolGuard guard( pool );

    const auto notes = std::make_shared< SourceNotes >();

    auto request = makeTimedRequest( 0L );

    request.bodySource( createSource( notes ) );

    acquireInto( pool, makeKey(), request, answers, 0U );

    for( std::size_t i = 0U; i < 10U; ++i )
    {
        examineNow( pool );
    }

    UTF_REQUIRE_EQUAL( pool -> waiterCount(), 1U );
    UTF_CHECK_EQUAL( notes -> rewindQueries.load(), 1U );
}

/**
 * @brief A connection which the factory returns too late is never started
 */

UTF_AUTO_TEST_CASE( H2Pool_AFactoryWhichReturnsLateTests )
{
    using namespace bl;
    using namespace utest::connpool;
    using namespace utest::connpoolwaiters;

    const auto runOne = [](
        SAA_in          const bool                                              isBehindATick,
        SAA_in          const httpclient::ConnectionState                       state
        ) -> void
    {
        const auto factory = std::make_shared< StubFactory >();
        const auto answers = std::make_shared< Answers >();

        const auto beforeItReturns = std::make_shared< cpp::void_callback_t >();

        factory -> initialState = state;
        factory -> initialFreeSlots = 1U;

        httpclient::ConnectionPoolPolicy policy;

        policy.establishmentTimeout = time::milliseconds( 50 );
        policy.maxRetriesPerRequest = 0U;

        const auto pool = pool_impl_t::createInstance(
            [ factory, beforeItReturns ](
                SAA_in          const httpclient::ConnectionKey&                key,
                SAA_in          const httpclient::ConnectionPoolPolicy&         factoryPolicy
                )
                -> httpclient::ConnectionAttempt
            {
                ( *beforeItReturns )();

                return ( *factory )( key, factoryPolicy );
            },
            policy
            );

        const PoolGuard guard( pool );

        if( isBehindATick )
        {
            const auto& impl = *pool;

            *beforeItReturns = [ &impl ]() -> void
            {
                waitForEstablishmentTimeout( impl );
            };

            acquireInto( pool, makeKey(), makeRequest(), answers, 0U );
        }
        else
        {
            *beforeItReturns = []() -> void
            {
                /*
                 * The deadline of the establishment goes by
                 */

                os::sleep( time::milliseconds( 100 ) );
            };

            const BlockedThreads noTicks;

            acquireInto( pool, makeKey(), makeRequest(), answers, 0U );
        }

        UTF_REQUIRE_EQUAL( factory -> calls(), 1U );

        UTF_CHECK_EQUAL( pool -> stats().establishmentTimeouts.value(), 1U );
        UTF_CHECK_EQUAL( pool -> connectionCount(), 0U );
        UTF_CHECK( factory -> taskAt( 0U ) -> isCanceled() );

        UTF_REQUIRE( answers -> waitFor( 1U ) );

        const auto record = answers -> records().front();

        UTF_CHECK( nullptr == record.connection );
        UTF_CHECK( nullptr != record.exception && isTimeoutException( record.exception ) );

        pool -> dispose();

        /*
         * A task which was scheduled is Completed by now, since the disposal waits for it
         */

        const auto task = om::qi< tasks::Task >( factory -> taskAt( 0U ) );

        UTF_CHECK( tasks::Task::Created == task -> getState() );
    };

    runOne( true /* isBehindATick */, httpclient::ConnectionState::Connecting );
    runOne( false /* isBehindATick */, httpclient::ConnectionState::Connecting );
    runOne( false /* isBehindATick */, httpclient::ConnectionState::Ready );
}

/**
 * @brief A factory which throws fails the attempt, and only the requests which nothing else can serve
 */

UTF_AUTO_TEST_CASE( H2Pool_AFactoryWhichThrowsChargesNobodyWithALiveSiblingTests )
{
    using namespace bl;
    using namespace utest::connpool;
    using namespace utest::connpoolwaiters;

    const auto factory = std::make_shared< StubFactory >();

    const auto isThrowing = std::make_shared< std::atomic< bool > >( false );

    factory -> protocol = httpclient::HttpProtocol::Http11;
    factory -> initialState = httpclient::ConnectionState::Ready;
    factory -> initialFreeSlots = 1U;

    /*
     * Each pool counts its own throws: a tick of the first one can still be on its way to the factory
     * when that pool has been disposed of
     */

    const auto throwingFactoryFor = [ factory, isThrowing ](
        SAA_in          const std::shared_ptr< std::atomic< std::size_t > >&    throws
        )
        -> httpclient::connection_factory_t
    {
        return [ factory, isThrowing, throws ](
            SAA_in          const httpclient::ConnectionKey&                    key,
            SAA_in          const httpclient::ConnectionPoolPolicy&             policy
            )
            -> httpclient::ConnectionAttempt
        {
            if( *isThrowing )
            {
                ++*throws;

                BL_THROW(
                    UnexpectedException(),
                    BL_MSG()
                        << "The factory of the case throws"
                    );
            }

            return ( *factory )( key, policy );
        };
    };

    {
        const auto throws = std::make_shared< std::atomic< std::size_t > >( 0U );
        const auto answers = std::make_shared< Answers >();

        httpclient::ConnectionPoolPolicy policy;

        policy.maxRetriesPerRequest = 0U;

        const auto pool = pool_impl_t::createInstance( throwingFactoryFor( throws ), policy );

        const PoolGuard guard( pool );

        acquireInto( pool, makeKey(), makeRequest(), answers, 0U );

        *isThrowing = true;

        acquireInto( pool, makeKey(), makeRequest(), answers, 1U );

        UTF_REQUIRE( 0U != *throws );
        UTF_CHECK_EQUAL( pool -> waiterCount(), 1U );

        /*
         * The connection which is alive serves it
         */

        pool -> releaseStream(
            connectionAt( factory, 0U ),
            1U,
            httpclient::RequestOutcome::Completed
            );

        UTF_REQUIRE( answers -> waitFor( 2U ) );

        UTF_CHECK( answers -> records()[ 1U ].connection.get() == connectionAt( factory, 0U ).get() );
    }

    {
        /*
         * The control: with nothing alive each throw is charged, and the last one is what the request is
         * told
         */

        const auto throws = std::make_shared< std::atomic< std::size_t > >( 0U );
        const auto answers = std::make_shared< Answers >();

        httpclient::ConnectionPoolPolicy policy;

        policy.maxRetriesPerRequest = 1U;

        const auto pool = pool_impl_t::createInstance( throwingFactoryFor( throws ), policy );

        const PoolGuard guard( pool );

        acquireInto( pool, makeKey(), makeRequest(), answers, 0U );

        UTF_REQUIRE( answers -> waitFor( 1U ) );

        const auto record = answers -> records().front();

        UTF_CHECK( nullptr == record.connection );
        UTF_CHECK_EQUAL( throws -> load(), 2U );
        UTF_CHECK_EQUAL( pool -> connectionCount(), 0U );

        UTF_REQUIRE( nullptr != record.exception );

        UTF_CHECK_THROW_MESSAGE(
            cpp::safeRethrowException( record.exception ),
            UnexpectedException,
            "The factory of the case throws"
            );
    }
}

/**
 * @brief An attempt which fails at once, and which no waiter is charged for, is followed by the next one at
 * the next tick, and not on the same stack
 */

UTF_AUTO_TEST_CASE( H2Pool_AnUnchargedFailureWaitsForTheTickTests )
{
    using namespace bl;
    using namespace utest::connpool;
    using namespace utest::connpoolwaiters;

    const auto factory = std::make_shared< StubFactory >();
    const auto answers = std::make_shared< Answers >();

    factory -> protocol = httpclient::HttpProtocol::Http11;
    factory -> initialState = httpclient::ConnectionState::Ready;
    factory -> initialFreeSlots = 1U;

    const auto pool = pool_impl_t::createInstance( factoryOf( factory ), httpclient::ConnectionPoolPolicy() );

    const PoolGuard guard( pool );

    acquireInto( pool, makeKey(), makeRequest(), answers, 0U );

    /*
     * Every further connection is closed at the pool's first look
     */

    factory -> initialState = httpclient::ConnectionState::Closed;
    factory -> initialFreeSlots = 0U;

    {
        const BlockedThreads noTicks;

        acquireInto( pool, makeKey(), makeRequest(), answers, 1U );

        UTF_CHECK_EQUAL( factory -> calls(), 2U );
    }

    UTF_CHECK( factory -> waitForCalls( 3U ) );

    /*
     * The connection which is alive serves the request
     */

    pool -> releaseStream( connectionAt( factory, 0U ), 1U, httpclient::RequestOutcome::Completed );

    UTF_REQUIRE( answers -> waitFor( 2U ) );

    UTF_CHECK( answers -> records()[ 1U ].connection.get() == connectionAt( factory, 0U ).get() );
}

/**
 * @brief A driver which an ALPN fallback has built is there for the request which rode the preface, also
 * when the pool is full and another key waits
 *
 * That request was bounced, and comes back through a fresh acquire( ). Without this the other key takes
 * the connection in between, and the request rides and is bounced again until it has no attempt left
 */

UTF_AUTO_TEST_CASE( H2Pool_AFallbackDriverWaitsForItsRequestTests )
{
    using namespace bl;
    using namespace utest::connpool;
    using namespace utest::connpoolwaiters;

    /*
     * The task answers the request which rides it, or refuses one which comes just after the fallback
     */

    const auto runOne = []( SAA_in const bool isLate, SAA_in const bool isComingBack ) -> void
    {
        const auto factory = std::make_shared< StubFactory >();
        const auto answers = std::make_shared< Answers >();

        factory -> initialState = httpclient::ConnectionState::Ready;
        factory -> initialFreeSlots = 1U;
        factory -> isFallback = true;
        factory -> fallbackTaskState = httpclient::ConnectionState::Connecting;

        httpclient::ConnectionPoolPolicy policy;

        policy.maxTotalConnections = 1U;

        const auto pool = HoldingPool::createInstance( factoryOf( factory ), cpp::copy( policy ) );

        BL_SCOPE_EXIT(
            {
                pool -> dispose();
            }
            );

        const auto acquire = [ &pool, &answers ]( SAA_in const std::string& host, SAA_in const std::size_t index )
            -> void
        {
            const auto held = answers;

            pool -> acquire(
                makeKey( host ),
                makeRequest(),
                [ held, index ](
                    SAA_in_opt      const om::ObjPtr< httpclient::ClientConnection >&   connection,
                    SAA_in_opt      const std::exception_ptr&                           exception
                    ) -> void
                {
                    held -> record( index, connection, exception );
                }
                );
        };

        const auto examine = [ &pool ]() -> void
        {
            pool -> releaseStream(
                om::ObjPtr< httpclient::ClientConnection >(),
                httpclient::ClientConnection::INVALID_STREAM_HANDLE,
                httpclient::RequestOutcome::Failed
                );
        };

        acquire( "a.example.com", 0U );
        acquire( "b.example.com", 1U );

        const auto task = connectionAt( factory, 0U );

        UTF_REQUIRE_EQUAL( pool -> slotsInUse( task ), 1U );
        UTF_REQUIRE_EQUAL( pool -> waiterCount(), 1U );

        factory -> taskAt( 0U ) -> setState( httpclient::ConnectionState::Closed );

        if( isLate )
        {
            pool -> releaseStream(
                task,
                httpclient::ClientConnection::INVALID_STREAM_HANDLE,
                httpclient::RequestOutcome::ConnectionUnusable
                );
        }
        else
        {
            pool -> releaseStream( task, 1U, httpclient::RequestOutcome::Failed );
        }

        examine();

        UTF_CHECK_EQUAL( factory -> calls(), 1U );
        UTF_CHECK_EQUAL( pool -> waiterCount(), 1U );

        if( isComingBack )
        {
            const auto driver = om::qi< httpclient::ClientConnection >( factory -> driverAt( 0U ) );

            acquire( "a.example.com", 2U );

            UTF_CHECK_EQUAL( factory -> calls(), 1U );
            UTF_CHECK_EQUAL( pool -> slotsInUse( driver ), 1U );

            pool -> releaseStream( driver, 1U, httpclient::RequestOutcome::Completed );
        }
        else
        {
            pool -> letTheKeptTimePass();

            examine();
        }

        /*
         * And then the other key has its turn
         */

        UTF_CHECK_EQUAL( factory -> calls(), 2U );
        UTF_CHECK_EQUAL( pool -> waiterCount(), 0U );
        UTF_CHECK( factory -> driverAt( 0U ) -> isCanceled() );
    };

    runOne( false /* isLate */, true /* isComingBack */ );
    runOne( true /* isLate */, true /* isComingBack */ );
    runOne( false /* isLate */, false /* isComingBack */ );
}

/**
 * @brief A driver which is adopted as the pool is disposed of ends at once
 */

UTF_AUTO_TEST_CASE( H2Pool_DisposalReachesAnAdoptedDriverTests )
{
    using namespace bl;
    using namespace utest::connpool;
    using namespace utest::connpoolwaiters;

    const auto factory = std::make_shared< StubFactory >();
    const auto answers = std::make_shared< Answers >();

    const auto pool =
        HoldingPool::createInstance( factoryOf( factory ), httpclient::ConnectionPoolPolicy() );

    const auto acquireFor = [ &pool, &answers ]( SAA_in const std::string& host, SAA_in const std::size_t index )
        -> void
    {
        const auto held = answers;

        pool -> acquire(
            makeKey( host ),
            makeRequest( false /* isReplayable */ ),
            [ held, index ](
                SAA_in_opt      const om::ObjPtr< httpclient::ClientConnection >&   connection,
                SAA_in_opt      const std::exception_ptr&                           exception
                ) -> void
            {
                held -> record( index, connection, exception );
            }
            );
    };

    /*
     * A connection which will fall back to HTTP/1.1, with a request which waits for that, and another
     * one, whose task does not end when it is cancelled: it keeps the disposal waiting
     */

    factory -> initialState = httpclient::ConnectionState::Ready;
    factory -> initialFreeSlots = 1U;

    factory -> isFallback = true;
    factory -> fallbackTaskState = httpclient::ConnectionState::Connecting;

    acquireFor( "a.example.com", 0U );

    factory -> isFallback = false;

    acquireFor( "b.example.com", 1U );

    const auto fallback = factory -> controlAt( 0U );
    const auto other = factory -> controlAt( 1U );

    other -> ignoreCancel();

    UTF_REQUIRE( fallback -> waitForScheduled() );
    UTF_REQUIRE( other -> waitForScheduled() );

    /*
     * The pass which adopts the driver is collected, and the pool is disposed of before the pass is acted
     * on. The other task's cancel is the last thing which the disposal does before it waits
     */

    pool -> changeAndHoldTheActions(
        [ &factory ]() -> void
        {
            factory -> taskAt( 0U ) -> setState( httpclient::ConnectionState::Closed );
        }
        );

    const auto driver = factory -> driverAt( 0U );

    UTF_REQUIRE_EQUAL( pool -> slotsInUse( om::qi< httpclient::ClientConnection >( driver ) ), 1U );

    Event isDisposed;

    os::thread disposal(
        [ &pool, &isDisposed ]() -> void
        {
            pool -> dispose();

            isDisposed.set();
        }
        );

    const bool isOtherCancelled = other -> waitForCancel();

    pool -> runTheHeldActions();

    other -> complete();

    const bool hasEndedByItself = isDisposed.waitFor( 5000U );

    if( ! hasEndedByItself )
    {
        factory -> driverControlAt( 0U ) -> complete();
    }

    disposal.join();

    UTF_CHECK( isOtherCancelled );
    UTF_CHECK( hasEndedByItself );
    UTF_CHECK( driver -> isCanceled() );
}

#endif /* __UTEST_TESTCONNECTIONPOOLWAITERS_H_ */
