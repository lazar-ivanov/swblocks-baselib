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

#ifndef __UTESTS_BASELIB_HTTPCLIENTREQUESTTASKTESTUTILS_H_
#define __UTESTS_BASELIB_HTTPCLIENTREQUESTTASKTESTUTILS_H_

#include <baselib/httpclient/HttpClientRequestTask.h>
#include <baselib/httpclient/ConnectionPool.h>

#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/ExecutionQueueImpl.h>
#include <baselib/tasks/TasksUtils.h>

#include <baselib/core/ThreadPool.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <utests/baselib/Utf.h>

/************************************************************************
 * A request task between a connection and a pool which a case plays - what several modules use.
 *
 * Every record here is mutex guarded and every wait is a condition variable signalled inside that
 * same lock, because the request task is genuinely concurrent: its mailbox drains on
 * ThreadPoolId::GeneralPurpose while a case delivers events from its own thread
 */

namespace utest
{
    namespace requesttask
    {
        using bl::httpclient::ClientConnection;
        using bl::httpclient::ClientRequest;
        using bl::httpclient::ClientStreamEventSink;
        using bl::httpclient::ConnectionKey;
        using bl::httpclient::ConnectionPool;
        using bl::httpclient::ConnectionState;
        using bl::httpclient::NegotiatedProtocol;
        using bl::httpclient::RequestOutcome;
        using bl::httpclient::stream_handle_t;

        enum : std::size_t
        {
            DEFAULT_WAIT_IN_MILLISECONDS        = 30U * 1000U,
        };

        /**
         * @brief The connection a case plays, and the record of what the task asked of it
         *
         * Two directions cross here. Downwards, the task calls submit( ), consumed( ),
         * provideBody( ) and cancel( ), and each is appended to a trace. Upwards, the case calls
         * the deliver…( ) helpers, which is the connection strand's role in design 5.2 - the sink
         * only ever posts, so calling it from the case's thread is exactly as legal as calling it
         * from a strand, and that is itself worth having exercised
         */

        template
        <
            typename E = void
        >
        class ProbeConnectionT : public ClientConnection
        {
            BL_DECLARE_OBJECT_IMPL_ONEIFACE( ProbeConnectionT, ClientConnection )

        protected:

            mutable bl::os::mutex                                               m_lock;
            mutable bl::os::condition_variable                                  m_cvTrace;

            std::vector< std::string >                                          m_trace;
            std::string                                                         m_uploaded;

            bl::om::ObjPtr< ClientStreamEventSink >                             m_sink;

            const NegotiatedProtocol                                            m_negotiated;

            bl::cpp::ScalarTypeIniter< stream_handle_t >                        m_handle;
            bl::cpp::ScalarTypeIniter< bool >                                   m_isSubmitRefused;
            bl::cpp::ScalarTypeIniter< bool >                                   m_isStreamingRefused;
            bl::cpp::ScalarTypeIniter< std::size_t >                            m_consumedTotal;

            /**
             * @brief What the connection READS at the moment a stream ends, which is a second
             * thing a case has to be able to say
             *
             * A driver publishes Draining or Closed on every connection-level route out and leaves
             * it at Ready when it merely resets one stream, and the request task reads it to
             * decide whether the failure was the connection's. A probe which was always Ready could
             * not express the difference, so the two closes which have to be told apart would look
             * the same here
             */

            bl::cpp::ScalarTypeIniter< ConnectionState >                        m_state;

            std::exception_ptr                                                  m_submitFailure;
            bl::eh::error_code                                                  m_cancelCode;

            /**
             * @brief The two refusals a driver has, and they are not the same refusal
             *
             * isSubmitRefused is the connection's: it refuses everything, which is what a driver on
             * its way out does. isStreamingRefused is the HTTP/1.1 driver's rule and only that -
             * every request whose body is a BodySource is refused, unconditionally and ahead of
             * every other test its submit( ) makes, because HTTP/1.1 would need request-side
             * chunked framing for a body of unknown length. A connection which refuses THAT way is
             * perfectly well, and a case which cannot express the difference cannot ask what the
             * pool should do about it
             */

            ProbeConnectionT(
                NegotiatedProtocol                                              negotiated,
                const bool                                                      isSubmitRefused,
                const bool                                                      isStreamingRefused = false
                )
                :
                m_negotiated( BL_PARAM_FWD( negotiated ) )
            {
                m_handle = ClientConnection::INVALID_STREAM_HANDLE;
                m_isSubmitRefused = isSubmitRefused;
                m_isStreamingRefused = isStreamingRefused;
                m_state = ConnectionState::Ready;
            }

            void record( SAA_in std::string what )
            {
                BL_MUTEX_GUARD( m_lock );

                m_trace.push_back( BL_PARAM_FWD( what ) );

                m_cvTrace.notify_all();
            }

            auto sink() const -> bl::om::ObjPtr< ClientStreamEventSink >
            {
                BL_MUTEX_GUARD( m_lock );

                return bl::om::copy( m_sink );
            }

        public:

            std::vector< std::string > trace() const
            {
                BL_MUTEX_GUARD( m_lock );

                return m_trace;
            }

            std::string uploaded() const
            {
                BL_MUTEX_GUARD( m_lock );

                return m_uploaded;
            }

            std::size_t consumedTotal() const NOEXCEPT
            {
                BL_MUTEX_GUARD( m_lock );

                return m_consumedTotal;
            }

            stream_handle_t handle() const NOEXCEPT
            {
                BL_MUTEX_GUARD( m_lock );

                return m_handle;
            }

            /**
             * @brief Why the request task gave its stream up
             */

            auto cancelCode() const -> bl::eh::error_code
            {
                BL_MUTEX_GUARD( m_lock );

                return m_cancelCode;
            }

            /**
             * @brief Waits until the trace contains a line, and prints the whole trace when it
             * never does
             *
             * ON CONTENT AND NEVER ON A COUNT. A rendezvous on a number makes the case guess how
             * many records precede the one it is about, and the L3 protocol records a suite which
             * guessed wrong and passed three times before failing. Each iteration blocks for one
             * MORE record than has been seen, so the loop advances only when the task really
             * appends and at most one wait can expire
             */

            void waitFor(
                SAA_in          const std::string&                              expected,
                SAA_in_opt      const std::size_t                               timeoutInMilliseconds =
                                    DEFAULT_WAIT_IN_MILLISECONDS
                ) const
            {
                bl::os::mutex_unique_lock guard( m_lock );

                for( ;; )
                {
                    if( std::find( m_trace.begin(), m_trace.end(), expected ) != m_trace.end() )
                    {
                        return;
                    }

                    const auto seen = m_trace.size();

                    const auto advanced = m_cvTrace.wait_for(
                        guard,
                        bl::os::chrono::milliseconds( timeoutInMilliseconds ),
                        [ this, seen ]() -> bool
                        {
                            return m_trace.size() > seen;
                        }
                        );

                    if( ! advanced )
                    {
                        break;
                    }
                }

                std::string what;

                for( std::size_t i = 0U; i < m_trace.size(); ++i )
                {
                    what += "\n    ";
                    what += m_trace[ i ];
                }

                UTF_FAIL(
                    BL_MSG()
                        << "The request task never did '"
                        << expected
                        << "'; it did:"
                        << what
                    );
            }

            /**
             * @brief Waits for the CUMULATIVE credited total to reach a number
             *
             * The trace records each consumed( ) call by its own byte count, so two rounds of
             * three bytes are two identical lines and waiting on the line would return on the
             * first. The quantity a backpressure case asserts is the TOTAL, so that is what it
             * waits on - the same predicate as the assertion, which is what the L3 protocol
             * requires of a rendezvous
             */

            void waitForConsumedTotal(
                SAA_in          const std::size_t                               expected,
                SAA_in_opt      const std::size_t                               timeoutInMilliseconds =
                                    DEFAULT_WAIT_IN_MILLISECONDS
                ) const
            {
                bl::os::mutex_unique_lock guard( m_lock );

                const auto reached = m_cvTrace.wait_for(
                    guard,
                    bl::os::chrono::milliseconds( timeoutInMilliseconds ),
                    [ this, expected ]() -> bool
                    {
                        return m_consumedTotal >= expected;
                    }
                    );

                if( ! reached )
                {
                    UTF_FAIL(
                        BL_MSG()
                            << "The request task credited "
                            << m_consumedTotal.value()
                            << " bytes where the case expects "
                            << expected
                        );
                }
            }

            bool has( SAA_in const std::string& expected ) const
            {
                BL_MUTEX_GUARD( m_lock );

                return std::find( m_trace.begin(), m_trace.end(), expected ) != m_trace.end();
            }

            /**
             * @brief Makes every submit( ) from now on throw
             */

            void throwOnSubmit( SAA_in const std::exception_ptr& failure )
            {
                BL_MUTEX_GUARD( m_lock );

                m_submitFailure = failure;
            }

            /*************************************************************************************
             * What the case delivers, playing the connection strand
             */

            void deliverHeaders(
                SAA_in          const unsigned                                  status,
                SAA_in          bl::http::HeaderList                            headers,
                SAA_in          const bool                                      isInterim
                )
            {
                sink() -> onHeaders( handle(), status, BL_PARAM_FWD( headers ), isInterim );
            }

            void deliverData( SAA_in const std::string& text )
            {
                const auto block = bl::data::DataBlock::copy(
                    text.c_str(),
                    text.size(),
                    nullptr /* dataBlocksPool */,
                    std::max< std::size_t >( text.size(), 1U )
                    );

                sink() -> onData( handle(), block );
            }

            void deliverTrailers( SAA_in bl::http::HeaderList trailers )
            {
                sink() -> onTrailers( handle(), BL_PARAM_FWD( trailers ) );
            }

            void deliverBodyWanted( SAA_in const std::size_t bytes )
            {
                sink() -> onBodyWanted( handle(), bytes );
            }

            /**
             * @brief Publishes the state the connection will READ at the close, before it happens
             *
             * Set before deliverClosed( ) and under the same lock state( ) reads, so what the
             * request task sees is ordered rather than raced.
             *
             * THAT ORDER IS A CONTRACT THIS PROBE ASSUMES AND CANNOT ENFORCE. A probe publishes
             * before it answers by construction, so every case here would pass against a driver
             * which did it the other way round - and the h2 driver did, on two routes, until L6
             * finding 16. What enforces it is at the drivers: the h2 cases record state( ) inside
             * the sink's onClosed( ) ( Http2DriverTestUtils.h, stateOnClosed( ) )
             */

            void publishState( SAA_in const ConnectionState state ) NOEXCEPT
            {
                BL_MUTEX_GUARD( m_lock );

                m_state = state;
            }

            void deliverFailure( SAA_in const std::exception_ptr& cause )
            {
                sink() -> onFailure( handle(), cause );
            }

            /**
             * @brief The last event, and the one which RELEASES the sink
             *
             * "The sink is held for the life of the stream and released after onClosed( ... )" is
             * part of the ClientConnection contract and not housekeeping: the connection holds the
             * request task and the request task holds the connection, so a driver which kept the
             * sink would make a cycle that outlives both. A probe which kept it would report that
             * cycle as a leak and blame the task
             */

            void deliverClosed(
                SAA_in_opt      const bl::eh::error_code&                       errorCode =
                                    bl::eh::error_code(),
                SAA_in_opt      const bool                                      isRetryable = false
                )
            {
                const auto held = sink();

                held -> onClosed( handle(), errorCode, isRetryable );

                BL_MUTEX_GUARD( m_lock );

                m_sink.reset();
            }

            /*************************************************************************************
             * ClientConnection
             */

            virtual auto submit(
                SAA_in          const ClientRequest&                            request,
                SAA_in          const bl::om::ObjPtr< ClientStreamEventSink >&  eventSink
                )
                -> stream_handle_t OVERRIDE
            {
                if( m_isSubmitRefused || ( m_isStreamingRefused && nullptr != request.bodySource() ) )
                {
                    record( "submit:refused" );

                    return ClientConnection::INVALID_STREAM_HANDLE;
                }

                {
                    BL_MUTEX_GUARD( m_lock );

                    if( m_submitFailure )
                    {
                        bl::cpp::safeRethrowException( m_submitFailure );
                    }

                    m_sink = bl::om::copy( eventSink );
                    m_handle = 42U;
                }

                record( "submit" );

                return 42U;
            }

            virtual void cancel(
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const bl::eh::error_code&                       errorCode
                ) NOEXCEPT OVERRIDE
            {
                {
                    BL_MUTEX_GUARD( m_lock );

                    m_cancelCode = errorCode;
                }

                record( "cancel:" + bl::utils::lexical_cast< std::string >( handle ) );
            }

            virtual void consumed(
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const std::size_t                               bytes
                ) OVERRIDE
            {
                BL_UNUSED( handle );

                {
                    BL_MUTEX_GUARD( m_lock );

                    m_consumedTotal = m_consumedTotal + bytes;
                }

                record( "consumed:" + bl::utils::lexical_cast< std::string >( bytes ) );
            }

            virtual void provideBody(
                SAA_in          const stream_handle_t                           handle,
                SAA_in_opt      const bl::om::ObjPtr< bl::data::DataBlock >&    data,
                SAA_in          const bool                                      endStream
                ) OVERRIDE
            {
                BL_UNUSED( handle );

                std::size_t size = 0U;

                {
                    BL_MUTEX_GUARD( m_lock );

                    if( data )
                    {
                        size = data -> size() - data -> offset1();

                        m_uploaded.append(
                            data -> begin() + data -> offset1(),
                            data -> begin() + data -> size()
                            );
                    }

                }

                record(
                    "body:" +
                    bl::utils::lexical_cast< std::string >( size ) +
                    ( endStream ? ":end" : ":more" )
                    );
            }

            virtual std::size_t freeStreamSlots() const NOEXCEPT OVERRIDE
            {
                return 1U;
            }

            virtual ConnectionState state() const NOEXCEPT OVERRIDE
            {
                BL_MUTEX_GUARD( m_lock );

                return m_state;
            }

            virtual auto negotiated() const NOEXCEPT -> const NegotiatedProtocol& OVERRIDE
            {
                return m_negotiated;
            }
        };

        typedef bl::om::ObjectImpl< ProbeConnectionT<> > ProbeConnection;

        /**
         * @brief The pool a case plays - it POSTS its answer, or withholds it entirely
         *
         * Posting is not a detail of the stub, it is the contract: acquire( ) "never returns a
         * connection: it posts one", because a pool which answered inline would be calling into
         * the request task under the pool lock. The thread the answer is made on is recorded, so a
         * case can assert that the task's start really did leave the caller's execution queue
         */

        template
        <
            typename E = void
        >
        class ProbePoolT : public ConnectionPool
        {
            BL_DECLARE_OBJECT_IMPL_ONEIFACE( ProbePoolT, ConnectionPool )

        protected:

            mutable bl::os::mutex                                               m_lock;
            mutable bl::os::condition_variable                                  m_cvReleased;
            mutable bl::os::condition_variable                                  m_cvAcquired;

            const bl::om::ObjPtr< ClientConnection >                            m_connection;

            std::vector< std::string >                                          m_releases;

            std::thread::id                                                     m_acquiredOn;

            std::shared_ptr< on_ready_callback_t >                              m_held;
            bl::om::ObjPtrCopyable< bl::tasks::TaskControlToken >               m_controlToken;
            bl::time::time_duration                                             m_totalTimeout;

            bl::cpp::ScalarTypeIniter< bool >                                   m_isAcquired;
            bl::cpp::ScalarTypeIniter< bool >                                   m_isAnswered;
            bl::cpp::ScalarTypeIniter< bool >                                   m_isHeld;

            ProbePoolT(
                bl::om::ObjPtr< ClientConnection >                              connection,
                const bool                                                      isAnswered
                )
                :
                m_connection( BL_PARAM_FWD( connection ) )
            {
                m_isAnswered = isAnswered;
            }

            /**
             * @brief Says that the pool was asked, once an answer which is to be held is there
             */

            void announceAcquire( SAA_in const std::shared_ptr< on_ready_callback_t >& held )
            {
                BL_MUTEX_GUARD( m_lock );

                m_held = held;
                m_isAcquired = true;

                m_cvAcquired.notify_all();
            }

            auto takeHeld() -> std::shared_ptr< on_ready_callback_t >
            {
                std::shared_ptr< on_ready_callback_t > callback;

                {
                    BL_MUTEX_GUARD( m_lock );

                    callback.swap( m_held );
                }

                UTF_REQUIRE( nullptr != callback );

                return callback;
            }

            /**
             * @brief Posts an answer - a prompt one, and one which was held
             */

            void postAnswer( SAA_in const std::shared_ptr< on_ready_callback_t >& callback ) const
            {
                const auto connection = bl::om::ObjPtrCopyable< ClientConnection >( m_connection );

                bl::ThreadPoolDefault::getDefault(
                    bl::ThreadPoolId::GeneralPurpose
                    ) -> aioService().post(
                        [ connection, callback ]() -> void
                        {
                            ( *callback )( connection, std::exception_ptr() );
                        }
                        );
            }

        public:

            std::vector< std::string > releases() const
            {
                BL_MUTEX_GUARD( m_lock );

                return m_releases;
            }

            bool isAcquired() const NOEXCEPT
            {
                BL_MUTEX_GUARD( m_lock );

                return m_isAcquired;
            }

            /**
             * @brief Waits until the pool was asked - what a case has to know before it can say that a
             * request is waiting
             */

            bool waitForAcquire(
                SAA_in_opt      const std::size_t                               timeoutInMilliseconds =
                                    DEFAULT_WAIT_IN_MILLISECONDS
                ) const
            {
                bl::os::mutex_unique_lock guard( m_lock );

                return m_cvAcquired.wait_for(
                    guard,
                    bl::os::chrono::milliseconds( timeoutInMilliseconds ),
                    [ this ]() -> bool
                    {
                        return m_isAcquired;
                    }
                    );
            }

            /**
             * @brief The token which came with the request, or null
             */

            auto controlToken() const -> bl::om::ObjPtrCopyable< bl::tasks::TaskControlToken >
            {
                BL_MUTEX_GUARD( m_lock );

                return m_controlToken;
            }

            /**
             * @brief The timeout which the request came with
             */

            auto totalTimeout() const -> bl::time::time_duration
            {
                BL_MUTEX_GUARD( m_lock );

                return m_totalTimeout;
            }

            auto acquiredOn() const -> std::thread::id
            {
                BL_MUTEX_GUARD( m_lock );

                return m_acquiredOn;
            }

            /**
             * @brief Keeps the next answer back, so a case can deliver it LATE
             *
             * A request which gives up while it is queued says so through its token, but the pool may
             * have dispatched it a moment before it looks there: then a connection reaches a request
             * which has already failed. That answer is the one the pool must still get its slot back
             * for, and holding the callback is how a case produces it without a race
             */

            void holdTheAnswer() NOEXCEPT
            {
                BL_MUTEX_GUARD( m_lock );

                m_isHeld = true;
            }

            /**
             * @brief Delivers the answer that was held, on the pool's own thread as always
             */

            void answerNow()
            {
                postAnswer( takeHeld() );
            }

            /**
             * @brief Delivers the answer that was held, on the thread of the case, which holds the pool's own
             */

            void answerHere()
            {
                ( *takeHeld() )( bl::om::ObjPtrCopyable< ClientConnection >( m_connection ), std::exception_ptr() );
            }

            /**
             * @brief Waits for the stream slot to come back - the rendezvous for everything a case
             * wants to assert about releaseStream( )
             */

            bool waitForRelease(
                SAA_in_opt      const std::size_t                               timeoutInMilliseconds =
                                    DEFAULT_WAIT_IN_MILLISECONDS
                ) const
            {
                bl::os::mutex_unique_lock guard( m_lock );

                return m_cvReleased.wait_for(
                    guard,
                    bl::os::chrono::milliseconds( timeoutInMilliseconds ),
                    [ this ]() -> bool
                    {
                        return ! m_releases.empty();
                    }
                    );
            }

            virtual void acquire(
                SAA_in          const ConnectionKey&                            key,
                SAA_in          const ClientRequest&                            request,
                SAA_in          on_ready_callback_t&&                           onReady,
                SAA_in_opt      const bl::om::ObjPtrCopyable< bl::tasks::TaskControlToken >&
                                                                                controlToken = nullptr
                ) OVERRIDE
            {
                BL_UNUSED( key );

                bool answer = false;
                bool hold = false;

                {
                    BL_MUTEX_GUARD( m_lock );

                    m_acquiredOn = std::this_thread::get_id();
                    m_controlToken = controlToken;
                    m_totalTimeout = request.totalTimeout();

                    answer = m_isAnswered;
                    hold = m_isHeld;
                }

                if( ! answer )
                {
                    /*
                     * The connection which never comes - which is what a request timing out in the
                     * pool's FIFO queue looks like from here. The callback is simply dropped
                     */

                    announceAcquire( std::shared_ptr< on_ready_callback_t >() );

                    return;
                }

                const auto callback = std::make_shared< on_ready_callback_t >( BL_PARAM_FWD( onReady ) );

                announceAcquire( hold ? callback : std::shared_ptr< on_ready_callback_t >() );

                if( ! hold )
                {
                    postAnswer( callback );
                }
            }

            virtual void releaseStream(
                SAA_in          const bl::om::ObjPtr< ClientConnection >&       connection,
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const RequestOutcome                            outcome
                ) NOEXCEPT OVERRIDE
            {
                BL_UNUSED( connection );

                BL_NOEXCEPT_BEGIN()

                BL_MUTEX_GUARD( m_lock );

                m_releases.push_back(
                    bl::utils::lexical_cast< std::string >( handle ) +
                    ":" +
                    (
                        RequestOutcome::Completed == outcome ? "completed" :
                            ( RequestOutcome::Failed == outcome ? "failed" : "unusable" )
                    )
                    );

                m_cvReleased.notify_all();

                BL_NOEXCEPT_END()
            }
        };

        typedef bl::om::ObjectImpl< ProbePoolT<> > ProbePool;

        inline auto makeRequest( SAA_in_opt const std::string& method = "GET" ) -> ClientRequest
        {
            ClientRequest request;

            request.method( bl::cpp::copy( method ) );
            request.url( bl::net::Uri::parse( "https://example.com/resource" ) );

            return request;
        }

        inline auto makeKey() -> ConnectionKey
        {
            return ConnectionKey::fromUri( bl::net::Uri::parse( "https://example.com/resource" ) );
        }

        /**
         * @brief Runs one request task, with the case driving the connection while it runs
         */

        template
        <
            typename CALLABLE
        >
        inline void runTask(
            SAA_in          const bl::om::ObjPtr< bl::tasks::Task >&            task,
            SAA_in          const CALLABLE&                                     callback
            )
        {
            using namespace bl;
            using namespace bl::tasks;

            scheduleAndExecuteInParallel(
                [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepAll );

                    eq -> push_back( task );

                    callback();

                    eq -> wait( task );
                }
                );
        }

        inline auto messageOf( SAA_in const bl::om::ObjPtr< bl::tasks::Task >& task ) -> std::string
        {
            using namespace bl;

            if( ! task -> exception() )
            {
                return std::string( "<no exception>" );
            }

            try
            {
                cpp::safeRethrowException( task -> exception() );
            }
            catch( std::exception& e )
            {
                return std::string( e.what() );
            }

            return std::string( "<unknown exception>" );
        }

        /**
         * @brief Fails with the reason the task failed, rather than with a bare predicate
         *
         * IT IS A FUNCTION AND NOT A UTF MACRO ARGUMENT, and that is not a style choice.
         * UTF_FAIL( msg ) takes UtfGlobals::g_lock and THEN evaluates msg, and bl::os::mutex is not
         * recursive - so a UTF macro inside the message of another one deadlocks the binary on its
         * own thread, looking exactly like a hung test. Utf.h warns about it where the exception
         * macros are defined
         */

        inline void requireSucceeded( SAA_in const bl::om::ObjPtr< bl::tasks::Task >& task )
        {
            if( ! task -> isFailed() )
            {
                return;
            }

            UTF_FAIL( "the request task failed: " + messageOf( task ) );
        }

        inline void requireTrue(
            SAA_in          const bool                                          condition,
            SAA_in          const std::string&                                  message
            )
        {
            if( condition )
            {
                return;
            }

            UTF_FAIL( message );
        }

    } // requesttask

} // utest

#endif /* __UTESTS_BASELIB_HTTPCLIENTREQUESTTASKTESTUTILS_H_ */
