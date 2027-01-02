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

#ifndef __BL_HTTPCLIENT_CONNECTIONPOOL_H_
#define __BL_HTTPCLIENT_CONNECTIONPOOL_H_

#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/ClientTypes.h>
#include <baselib/httpclient/OwnFailure.h>

#include <baselib/tasks/ExecutionQueueImpl.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TaskControlToken.h>
#include <baselib/tasks/TasksIncludes.h>
#include <baselib/tasks/TimerArming.h>

#include <baselib/core/ThreadPool.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/ObjModelDefs.h>
#include <baselib/core/OS.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/Logging.h>
#include <baselib/core/BaseIncludes.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace bl
{
    namespace httpclient
    {
        /**
         * @brief The policy knobs of design 5.4, and the two numbers this slice had to choose
         *
         * It is a value the pool copies, and it travels to the connection factory with every key
         * the pool asks for - which is what lets a factory build a driver configured the way the
         * pool it serves is configured, rather than the two agreeing by coincidence. The idle
         * lifetime and the draining reserve are pool policy which only a DRIVER can enforce, and
         * that is exactly why they are here and not there ( see below )
         */

        class ConnectionPoolPolicy FINAL
        {
        public:

            enum : std::size_t
            {
                /**
                 * Design 5.4: one connection per key for HTTP/2, six for HTTP/1.1. Which of the
                 * two applies is not known until a connection has been established, so the pool
                 * uses the HTTP/2 figure until it is - see effectiveMaxConnectionsPerKey( )
                 */

                DEFAULT_MAX_CONNECTIONS_PER_KEY             = 1U,
                DEFAULT_MAX_CONNECTIONS_PER_KEY_HTTP11      = 6U,

                DEFAULT_MAX_TOTAL_CONNECTIONS               = 64U,

                /**
                 * @brief What the pool will dispatch onto one connection at once, whatever the
                 * peer advertises
                 *
                 * The peer's SETTINGS_MAX_CONCURRENT_STREAMS is a 32 bit value and RFC 9113
                 * 6.5.2 gives it no upper bound, so a peer which advertises 2^31-1 would
                 * otherwise let one connection absorb every request there is - and with it every
                 * request's failure, since they all die together when it does. This is the pool's
                 * own ceiling and the peer's value is honoured only when it is lower
                 */

                DEFAULT_MAX_STREAMS_PER_CONNECTION          = 256U,

                /**
                 * Design 4.6 - "retries of one request: 3, then fail with the last error"
                 */

                DEFAULT_MAX_RETRIES_PER_REQUEST             = 3U,

                /**
                 * What the pool will put on one connection while the peer's limit is still
                 * unknown. This is design 5.1's own rule - "exactly one rides the preface,
                 * because until the peer's SETTINGS arrive nothing else is known" - applied by
                 * the layer which dispatches rather than only by the one which writes; the note
                 * on the peer's limit at ConnectionPoolImplT says why the pool may not assume
                 */

                UNCONFIRMED_MAX_CONCURRENT_STREAMS          = 1U,
            };

            enum : std::uint32_t
            {
                /**
                 * @brief THE DRAINING RESERVE - the margin design 4.3 left to the pool, chosen
                 * here ( S5.2 )
                 *
                 * StreamRegistry::isDraining( ) fires when the identifiers a connection can still
                 * open fall to this many. The registry deliberately defaults it to NONE, which
                 * means "when the space is spent", because how much room is needed is a function
                 * of what the pool has already committed to that connection and only the pool
                 * knows that.
                 *
                 * WHAT IT HAS TO COVER. A request is committed to a connection at the moment the
                 * pool answers acquire( ) with it, and the identifier is not taken until the
                 * driver's mailbox drain reaches the strand. Everything in that window is past
                 * the pool's own check, so the reserve must be at least the number of requests
                 * which can be in it at once. That is bounded by what the pool will dispatch onto
                 * one connection - maxStreamsPerConnection, 256 by default - and the requests it
                 * will hand out as slots free while a replacement connection is still being
                 * established. 1024 is four times the dispatch ceiling, which covers the window
                 * plus three further generations of slot reuse.
                 *
                 * WHY BEING GENEROUS COSTS NOTHING. A client connection can open ( 2^31 - 1 ) / 2
                 * + 1 streams, about 1.07 billion. Reserving 1024 of them gives up under one
                 * millionth of the connection's life.
                 *
                 * WHY BEING STINGY COSTS SOMETHING. The margin is what the pool is told about:
                 * the driver publishes Draining as soon as the registry begins draining, and
                 * offers no slots from then on, so a connection at its margin is one the pool
                 * retires rather than one it dispatches to ( Http2ConnectionTaskT::
                 * chkPublishDraining( ), called once the driver has opened what it could and where it
                 * refuses a request - it did not exist until the L5 review, and without it this
                 * reserve announced nothing ).
                 * What the SIZE of the margin buys is identifiers for what the pool has already
                 * committed: a request is committed at acquire( ) and does not take an identifier
                 * until the driver opens its stream, so a margin too small to cover that
                 * window sends every request in it back through one of the driver's canOpenStream( )
                 * branches as a retryable bounce, spending a retry budget of three per request at
                 * the one moment a connection has none to give
                 */

                DEFAULT_DRAINING_RESERVE                    = 1024U,
            };

            enum : long
            {
                /**
                 * @brief THE ESTABLISHMENT BOUND - see the long note at ConnectionPoolImplT
                 *
                 * How long "acquire( ) through a connection which can carry a request" may take,
                 * armed when the Connecting placeholder is inserted
                 */

                DEFAULT_ESTABLISHMENT_TIMEOUT_IN_SECONDS    = 120L,

                /**
                 * Design 5.7's connection idle lifetime, whose owner that table names as the
                 * pool. It is enforced by the driver, which owns the timer, and configured from
                 * here, which is where the policy lives
                 */

                DEFAULT_IDLE_TIMEOUT_IN_SECONDS             = 300L,

                /**
                 * Design 5.7's request total timeout, which includes the pool wait. It is the
                 * session default a ClientRequest's own time::neg_infin resolves to
                 */

                DEFAULT_REQUEST_TIMEOUT_IN_SECONDS          = 30L * 60L,
            };

            enum : long
            {
                /**
                 * @brief The maintenance tick, and why there is one
                 *
                 * THE CONTRACT HAS NO CONNECTION -> POOL NOTIFICATION, although design 5.2 rule
                 * L3 names that direction. A driver publishes its state into an atomic and there
                 * is nothing to subscribe to, so the pool cannot be TOLD that a connection became
                 * Ready, that an establishment is taking too long or that a queued request's
                 * deadline has passed. Everything else the pool does is driven by a call it
                 * receives - acquire( ) or releaseStream( ) - and those three are not.
                 *
                 * So the pool looks, on a timer which runs only while there is something to look
                 * at: a waiter queued, or a connection which has not become usable yet. The
                 * interval starts at the minimum and doubles up to the maximum for every tick
                 * which changes nothing, so a connection which establishes in the usual few
                 * milliseconds is noticed at once while a black-holed one costs a few hundred
                 * wakeups over the whole establishment bound rather than tens of thousands.
                 *
                 * THIS IS THE SEAM. If a driver ever offers a "state changed" notification - the
                 * posted notification L3 anticipates - the pool consumes it and this tick becomes
                 * the backstop for the two deadlines, which are time based and need a timer in
                 * any case. Nothing above the pool would change
                 */

                MIN_MAINTENANCE_INTERVAL_IN_MILLISECONDS    = 10L,
                MAX_MAINTENANCE_INTERVAL_IN_MILLISECONDS    = 250L,

                /**
                 * How long an adopted HTTP/1.1 driver is kept for the request which rode the task that
                 * built it - see ConnectionPoolImplT::Entry::keptUntil. That request is on its way back,
                 * which takes a few milliseconds, and much longer when the thread pool is busy. The time
                 * costs something only when it does not come back: another key waits that long for the
                 * place
                 */

                ADOPTED_DRIVER_KEPT_IN_MILLISECONDS         = 10L * 1000L,
            };

            /*
             * The four limits. A zero does not mean "no limit", and the pool's constructor refuses it
             */

            cpp::ScalarTypeIniter< std::size_t >                                maxConnectionsPerKey;
            cpp::ScalarTypeIniter< std::size_t >                                maxConnectionsPerKeyHttp11;
            cpp::ScalarTypeIniter< std::size_t >                                maxTotalConnections;
            cpp::ScalarTypeIniter< std::size_t >                                maxStreamsPerConnection;

            /**
             * @brief How many times one request may be re-dispatched - AND ZERO IS SAFE ONLY
             * WHERE THE PROTOCOL IS SETTLED BEFORE THE REQUEST IS MADE
             *
             * The first request on a new connection RIDES THE PREFACE ( findDispatchable( ) ):
             * it is dispatched onto a task which is still establishing, and one which turns out
             * to speak http/1.1 bounces it retryable by construction. That bounce spends an
             * attempt, so with none to spend the request fails - as "connection aborted", with
             * nothing chained to explain it, because the placeholder itself completed
             * successfully. A caller who needs the budget tight should set one rather than zero;
             * the default is DEFAULT_MAX_RETRIES_PER_REQUEST
             *
             * THAT USED TO MAKE ZERO SWITCH OFF HTTP/1.1 ENTIRELY, which is a knob whose value
             * disables a protocol, and it is what L6 finding 4a and astra H21 are about. It no
             * longer does: ridePreface below is off whenever the session knows it cannot produce
             * HTTP/2, so a cleartext HTTP/1.1 session, or a TLS one which does not offer "h2",
             * dispatches no rider and spends nothing on the protocol. What remains is the case
             * the rider exists for - ALPN, where "h2" was offered and the peer may yet select
             * http/1.1 - and an attempt is still spent there; forcedHttp11( ) is what makes zero safe
             *
             * ONE KNOB, TWO BUDGETS, AND THEY MULTIPLY (L6 finding 10, astra H23). This number
             * bounds two counters which are renewed independently of one another:
             *
             *  - the POOL's, Waiter::attempts, which counts ESTABLISHMENT failures and is
             *    refused by examineKey( )'s "attempts > maxRetriesPerRequest". A waiter is made
             *    per acquire( ), so the counter starts at zero for every acquire( );
             *
             *  - the SESSION's, SessionRequestTaskT::m_attempts, which counts DISPATCHED attempts
             *    and is refused by chkRequestMayBeReplayed( ) on the same comparison. It is reset
             *    to zero at every redirect hop, and each retry it grants performs a FRESH
             *    acquire( ) - which is to say a fresh waiter with a fresh pool budget.
             *
             * So a hop's worst case is not N + 1 establishments but (N + 1) squared: N + 1
             * dispatch attempts, each of which may spend N + 1 establishments underneath it. At
             * the default of 3 that is 16, and design 5.4's "bounded by the retry limit (4.6)"
             * reads as one budget of three. Nothing here is unbounded and nothing here is a
             * defect; it is a promise about counts which the knob's name does not keep.
             *
             * WHY IT IS A NOTE AND NOT A FIX. The chain deadline (L6 finding 3) bounds the whole
             * of it in TIME: the session computes one deadline for the request and gives it to
             * every hop, and each hop tells the pool how much of it is left, so the 16
             * establishments cannot outlive the caller's own budget whatever they cost in round
             * trips. The fix, when it is wanted, is to share one logical attempt budget or to give
             * establishment and replay separately named limits - not to tighten this one, which
             * would tighten both halves at once
             */

            cpp::ScalarTypeIniter< std::size_t >                                maxRetriesPerRequest;

            /**
             * @brief Whether the first request of a key may be dispatched onto a connection which
             * is still establishing ( L6 finding 4a, astra H21 ) - default true, AND TWO SIDED
             *
             * The rider buys a round trip when the connection turns out to speak HTTP/2, and
             * costs a bounce plus a retry when it turns out to speak HTTP/1.1. That trade is only
             * a trade while the answer is UNKNOWN, and the pool is not the layer which knows: the
             * key carries no protocol, and what decides a cleartext connection is the session's
             * ClientConnectionConfig::cleartextProtocol, which the pool never sees. So the pool
             * offers the switch and the session throws it - ClientSessionT turns it off when
             * mayProduceHttp2( ) is false, which is exactly "ALPN cannot select h2, or nothing
             * negotiates and the configuration says http/1.1"
             *
             * The session only ever turns it OFF. A caller who sets it false on a session which
             * COULD produce HTTP/2 is asking to give up the preface optimization, which is a
             * legitimate wish and is honoured; a true on one which could not is OVERRIDDEN and not
             * rejected - nothing throws, and ClientSession::config( ) shows the value which won
             *
             * IT IS NOT A PER KEY ANSWER, and that is the complement rather than the whole. A per
             * key rule would have to REMEMBER that an origin selected http/1.1 last time, so it
             * cannot help the FIRST connection to one - which is where this flag bites. What it
             * would buy is the ALPN remainder: second connection onward to an h2-offered h1 origin
             */

            cpp::ScalarTypeIniter< bool >                                       ridePreface;

            cpp::ScalarTypeIniter< std::uint32_t >                              drainingReserve;

            time::time_duration                                                 establishmentTimeout;

            /**
             * @brief How long a pooled connection may hold no stream before it closes itself -
             * SET HERE AND ENFORCED BY THE DRIVERS
             *
             * THIS POOL HAS NO REAPER AND IS NOT THE PLACE FOR ONE. Its only lever on a connection
             * is requestCancel( ) - see forgetConnection( ), which says why that can never be a
             * graceful close - while design 5.4 names the idle lifetime as the graceful path an
             * ordinary connection takes. So a session hands this number to every connection it
             * builds and each driver arms its own timer while it holds no stream. A pool built
             * with a factory which does not pass it on has no idle lifetime at all, which is what
             * L6 finding 5 found for HTTP/1.1
             */

            time::time_duration                                                 idleTimeout;

            /**
             * @brief How long a request may wait which comes with a totalTimeout( ) that is special
             *
             * That is one whose caller asks the pool by itself: the request task always says what is left of its own
             * time, or that nothing bounds it
             */

            time::time_duration                                                 requestTimeout;

            /**
             * @brief Retrying a request the server MAY have processed, after the connection was
             * lost - design 5.4's separate knob, default off
             *
             * It is off because "the connection died" does not prove the request was not
             * processed: the response may have been lost on the way back, and replaying a POST
             * then performs it twice. Turning it on limits the replay to the idempotent methods
             * of RFC 9110 9.2.2 even so
             *
             * AND IT REACHES ONLY A FAILURE WHICH IS THE CONNECTION'S. A request which failed on a
             * verdict of its own - a timeout, a body cap, a sink or source which threw - is not
             * replayed on it, however the connection ended behind that failure: see the session's
             * chkPrepareRetry( ), and owed-list row I5
             */

            cpp::ScalarTypeIniter< bool >                                       retryIdempotentOnConnectionLoss;

            /**
             * @brief Connection coalescing ( D21 ) - designed, and not implemented in the first
             * version
             *
             * RFC 9113 9.1.1 lets a connection to one origin carry a request for another when the
             * server's certificate covers that name and the name resolves to the connection's
             * address. The design is written down so that the decision is not re-litigated:
             *
             *   - the certificate check is crypto::TlsPeerVerification::certificateMatchesPeerName
             *     against the peer certificate saved at handshake time, which is why the key
             *     carries the verification flags - two requests which disagree about verification
             *     may not share a connection however identical their origins are;
             *   - the address check needs the resolved addresses of both names, so the resolver
             *     result has to be kept with the connection rather than discarded after connect;
             *   - a 421 Misdirected Request is remembered per ( connection, host ) and forces a
             *     dedicated connection from then on;
             *   - an ORIGIN frame, which the engine ignores today, would narrow the set a
             *     connection claims and may only ever narrow it.
             *
             * What makes it more than an optimization is that a mistake here sends a request for
             * one host to a different host's connection. So it is refused rather than silently
             * ignored while it is unimplemented: a caller who turns it on is told, instead of
             * believing they have it
             */

            cpp::ScalarTypeIniter< bool >                                       enableCoalescing;

            ConnectionPoolPolicy()
                :
                establishmentTimeout(
                    time::seconds( DEFAULT_ESTABLISHMENT_TIMEOUT_IN_SECONDS )
                    ),
                idleTimeout( time::seconds( DEFAULT_IDLE_TIMEOUT_IN_SECONDS ) ),
                requestTimeout( time::seconds( DEFAULT_REQUEST_TIMEOUT_IN_SECONDS ) )
            {
                maxConnectionsPerKey = DEFAULT_MAX_CONNECTIONS_PER_KEY;
                maxConnectionsPerKeyHttp11 = DEFAULT_MAX_CONNECTIONS_PER_KEY_HTTP11;
                maxTotalConnections = DEFAULT_MAX_TOTAL_CONNECTIONS;
                maxStreamsPerConnection = DEFAULT_MAX_STREAMS_PER_CONNECTION;
                maxRetriesPerRequest = DEFAULT_MAX_RETRIES_PER_REQUEST;

                ridePreface = true;

                drainingReserve = DEFAULT_DRAINING_RESERVE;
            }
        };

        /**
         * @brief What a connection factory hands the pool for one key
         *
         * TWO THINGS AND NOT ONE, because which object the requests go to is not known when the
         * attempt starts. The task is what the pool schedules and watches; the accessor is how
         * the pool finds the driver the ALPN fallback built, if it built one.
         *
         * THE RULE THE POOL APPLIES TO THEM, which is the L4 review's and cost a defect to learn:
         * prefer what the accessor returns, and fall back to the task itself while it returns
         * nothing. An h2 connection task IS a ClientConnection and builds no driver, so the
         * accessor never returns anything and the task is the connection. A task whose peer
         * selected http/1.1 hands the connected stream to the factory, and from that moment the
         * driver is the connection while the task's own state( ) reads Closed - so a pool which
         * asked the task it submitted to would see a dead connection and a live one at the same
         * time, and believe the dead one
         */

        struct ConnectionAttempt
        {
            /**
             * The connection task, created but NOT scheduled - scheduling it is the pool's, on
             * its own queue. The same goes for a driver the accessor later produces
             */

            om::ObjPtrCopyable< tasks::Task >                                   task;

            /**
             * Reads the task's connection( ) - the driver the ALPN fallback built, or nullptr.
             * May itself be empty for a factory which cannot fall back. The pool calls it under its
             * own lock, so it may neither throw nor call the pool
             */

            cpp::function< om::ObjPtr< ClientConnection > () >                  driver;

            /**
             * Hands the task the pool's REASON for a cancel which is about to follow, for the
             * failure that cancel produces to carry - owed-list row I6. The pool gives one when the
             * establishment bound expires, so the request riding the connection is told the bound
             * expired and not only "Operation canceled". May be empty: a task which takes no reason
             * is cancelled exactly as before
             */

            cpp::function< void ( SAA_in const std::exception_ptr& reason ) >    cancelReason;
        };

        /**
         * @brief What the pool asks of whoever knows how to open a connection ( the session, S6.1 )
         *
         * The policy travels with the key because a driver has to be configured from it - the idle
         * lifetime of design 5.7 and the draining reserve of design 4.3 are pool policy which only
         * the driver can enforce, and handing over the policy is what stops the two drifting apart
         *
         * It is called OUTSIDE the pool lock, always ( design 5.2 rule L4 )
         */

        typedef cpp::function
        <
            ConnectionAttempt (
                SAA_in          const ConnectionKey&                            key,
                SAA_in          const ConnectionPoolPolicy&                     policy
                )
        >
        connection_factory_t;

        /**
         * @brief What the connection said about the failure, for the replay rule below
         */

        struct RetryContext
        {
            /**
             * The "provably unprocessed" verdict of the connection - ClientStreamEventSink::
             * onClosed( )'s isRetryable. The stream id was above a GOAWAY's last-stream-id, or the
             * reset was REFUSED_STREAM, or nothing of the request had been written
             */

            cpp::ScalarTypeIniter< bool >                                       isRetryable;

            /**
             * The connection itself is gone - RequestOutcome::ConnectionUnusable. On its own this
             * proves nothing about whether the request was processed
             */

            cpp::ScalarTypeIniter< bool >                                       isConnectionLost;

            /**
             * How many attempts this request has already spent
             */

            cpp::ScalarTypeIniter< std::size_t >                                attempts;
        };

        /**
         * @brief The retry rule of design 5.4 and D6, as one predicate
         *
         * It is a free function rather than a member because the half of the retry which calls it
         * is not the pool's. The pool owns the half it can see end to end: a request still queued
         * when the connection it was queued behind failed never left the pool and was never sent,
         * so only the BUDGET clause below can apply to it, and examineKey( ) applies that clause
         * inline to the attempts the pool counts itself. A request which was already dispatched
         * comes back through releaseStream( ) and a fresh acquire( ), and the frozen S2.6 contract
         * gives the pool no identity to count those against - acquire( ) takes a ClientRequest by
         * reference and releaseStream( ) names a handle the pool never issued - so that half is
         * the session's: SessionRequestTaskT counts the attempts of each hop, and applies the rule whole
         *
         * Both limbs must hold ( design 5.4 ): the failure must prove the request was unprocessed,
         * and the request must be replayable. A request whose body source cannot rewind is not,
         * however unprocessed the failure was
         */

        inline bool isIdempotentMethod( SAA_in const std::string& method ) NOEXCEPT
        {
            /*
             * RFC 9110 9.2.2 - the methods defined as idempotent. POST and PATCH are not, and a
             * method we do not know is assumed not to be
             */

            return
                "GET" == method ||
                "HEAD" == method ||
                "PUT" == method ||
                "DELETE" == method ||
                "OPTIONS" == method ||
                "TRACE" == method;
        }

        inline bool chkRequestMayBeReplayed(
            SAA_in          const ClientRequest&                                request,
            SAA_in          const RetryContext&                                 context,
            SAA_in          const ConnectionPoolPolicy&                         policy
            ) NOEXCEPT
        {
            if( context.attempts > policy.maxRetriesPerRequest )
            {
                return false;
            }

            if( ! request.isReplayable() )
            {
                return false;
            }

            if( context.isRetryable )
            {
                return true;
            }

            return
                context.isConnectionLost &&
                policy.retryIdempotentOnConnectionLoss &&
                isIdempotentMethod( request.method() );
        }

        /******************************************************************************************
         * ================================= ConnectionPoolImplT ==================================
         */

        /**
         * @brief The connection pool of design 5.4
         *
         * ------------------------------------------------------------------------------------
         * THE LOCK DISCIPLINE - DESIGN 5.2 RULE L4, WHICH IS WHY THIS CLASS LOOKS THE WAY IT DOES
         * ------------------------------------------------------------------------------------
         *
         * The pool lock is a LEAF. Nothing which can call BACK into the pool is called while it is
         * held: not a waiter's callback, not the connection factory, not the execution queue, not
         * a timer. Every entry point therefore has the same shape - take the lock, decide, fill an
         * Actions value, drop the lock, and only then act. The worked deadlock in design 5.2 is
         * built entirely out of individually reasonable calls made the other way round, and the
         * only thing which stops it is that this file never makes one.
         *
         * WHAT IS CALLED UNDER THE LOCK, SINCE IT IS NOT NOTHING, and the reason it is safe is
         * worth writing down because a future driver is what would break it. refreshEntry( ),
         * findDispatchable( ), capacityOf( ) and effectiveMaxConnectionsPerKey( ) read a connection -
         * state( ), freeStreamSlots( ), streamLimit( ), negotiated( ) - and a task - getState( ),
         * exception( ) - and answerWaitersWhichAreOver( ) reads isCanceled( ) of a caller's token, of
         * which ConnectionPool::acquire( ) asks the same. resolveDriver( ) calls the accessor of an
         * attempt, of which ConnectionAttempt::driver asks it too. For the h2
         * driver the connection reads are atomic loads and a reference; for the h1 driver state( )
         * and freeStreamSlots( ) take that driver's own state lock, and TaskBase::exception( )
         * takes the task's. So the real order is POOL LOCK, then a driver's or a task's lock, and
         * what makes that safe is not that nothing is called but that NOTHING ON THE OTHER SIDE
         * EVER CALLS THE POOL: a driver and a connection task do not know the pool exists, and the
         * one thing which does call in - the request task - calls from its deferred phase holding
         * nothing. A driver which one day calls the pool back from under its own lock, which is
         * exactly what the connection -> pool notification design 5.2 rule L3 anticipates would
         * be, closes that cycle. It has to be posted for that reason and not only for L2's.
         *
         * The one thing the pool does under the lock which LOOKS like an exception is inserting
         * the Connecting placeholder before the factory is called. That is the point: the entry
         * exists before the lock is released, so the second request for the same key finds it and
         * queues behind it instead of opening a second connection. The factory itself runs after
         * the lock is dropped, and the entry is filled in under a second acquisition.
         *
         * ------------------------------------------------------------------------------------
         * THE ESTABLISHMENT BOUND, WHICH THIS SLICE OWNS
         * ------------------------------------------------------------------------------------
         *
         * Design 5.7's connect deadline covers "TCP connected through preface" and says so: it is
         * armed inside the connect completion handler, so the resolve and the connect loop are
         * outside it. What bounds THOSE is the operating system, which is not one number - the
         * resolver query is all_matching, so the connect loop walks every address returned and a
         * black-holed one costs a full SYN timeout each, measured at 134 s on this host at the
         * Linux default tcp_syn_retries of 6, and the establisher's handshake retry buys a second
         * pass over the lot. So an origin which drops SYNs holds a Connecting placeholder, and
         * every request queued behind it, for minutes - bounded only by each request's own 30
         * minute total timeout.
         *
         * Design 5.7 recorded arming at schedule time as deferred rather than rejected, and left
         * the part it does not cover to nobody. It is bounded HERE, for the reason that section
         * gives: an overall establishment bound belongs with the retry policy, design 5.4 gives
         * the retry policy to the pool, and the pool is where a caller's deadline for "get me a
         * connection" is actually known.
         *
         * The bound is armed when the placeholder is inserted and is satisfied the first time the
         * connection reads Ready - so it covers resolve, connect, tunnel, handshake, floor and
         * ALPN, across the establisher's handshake retry. It ends ahead of the preface, which the
         * connect deadline covers. On expiry the task is cancelled, the entry is retired and the
         * waiters behind it are retried on a fresh connection or failed with a TimeoutException.
         *
         * 120 SECONDS, AND THE NUMBER IT HAS TO BE ARGUED AGAINST IS 134, NOT 2 x 60. The earlier
         * argument here - two attempts of the 60 s per-attempt deadline plus two connect legs -
         * contradicted itself, since that sum is more than 120 by the two legs, and it argued
         * against the wrong quantity: the per-attempt deadline does not cover resolve-and-connect,
         * which is the gap this bound exists for, so what the bound truncates is measured in SYN
         * timeouts and one of those is the 134 s above. An origin whose first address is dead and
         * whose second answers - a dual-stack host with a stale AAAA, which getaddrinfo returns
         * first - would have connected at about 135 s and is failed at 120 instead, on each of the
         * four attempts design 4.6 allows. So this bound does truncate something which would have
         * succeeded, and the claim that it does not was simply wrong.
         *
         * IT IS KEPT AT 120 ANYWAY, because no single overall number is right and a larger one is
         * worse. What is being bounded is addresses x SYN timeout x handshake attempts, so a bound
         * which clears one dead address is about 200 s, two about 330 and three about 470: there
         * is no number which rescues the ordinary case without giving up on bounding anything. And
         * a caller does not wait this once - an establishment which expires retires the placeholder
         * and the waiters behind it are retried, up to maxRetriesPerRequest - so what a caller
         * actually waits is up to FOUR times the bound, and 200 s would be 13 minutes of silence
         * for an origin the operating system is going to refuse anyway. Two minutes, four times,
         * ending in a TimeoutException the caller can act on, is the choice this slice makes.
         *
         * THE REAL FIX IS NOT A NUMBER HERE. It is a per-endpoint connect bound in the establisher
         * - L4 finding 1's front end, still open - which is what Happy Eyeballs does and what makes
         * a dead address cost a second instead of 134. With it, every address of an ordinary origin
         * is tried well inside 120 s and this bound goes back to being what it is meant to be, a
         * backstop on an establishment which is going nowhere. Until then a black-holed FIRST
         * address is a hard failure through the pool - a policy choice, recorded in design 5.7 and
         * here, rather than a property to be discovered by whoever meets it.
         *
         * ------------------------------------------------------------------------------------
         * THE PEER'S CONCURRENCY LIMIT, AND WHY THE POOL WILL NOT ASSUME IT
         * ------------------------------------------------------------------------------------
         *
         * The limit is the driver's to state ( ConnectionStreamLimitSource ), and the pool holds its
         * own count of what it has handed out against it. It never works the limit out from
         * freeStreamSlots( ), which does not count a request yet that is on its way to the driver.
         *
         * A connection reads Ready one round trip before the peer's SETTINGS arrive, and until then
         * its limit is unknown. The pool gives it ONE request while that is so - design 5.1's own
         * preface rule - and does not assume a number, as a browser does: what is sent over the
         * peer's real limit comes back as REFUSED_STREAM, which costs a retry, or from a strict peer
         * as a connection error. A limit which is raised or lowered later counts from the next pass
         * on, and a request above a lowered one is not taken back.
         *
         * ------------------------------------------------------------------------------------
         * WHAT IT WATCHES, AND WHAT IT CANNOT
         * ------------------------------------------------------------------------------------
         *
         * A driver publishes its state into an atomic and offers nothing to subscribe to, so the
         * pool has to look - see the maintenance tick note in ConnectionPoolPolicy. Three things
         * it must not get wrong while looking, all of them learned in L4:
         *
         *  - a clean close is not a failure. A connection which ended because a GOAWAY was drained,
         *    because it idled out or because its last stream finished completes SUCCESSFULLY, and
         *    the pool must not count it against anything. cancelTask( ) still reports failed, and
         *    that one is a failure.
         *  - the state is settled before onClosed( ) is delivered, because the request task calls
         *    releaseStream( ) from its handling of onClosed( ). So asking state( ) inside
         *    releaseStream( ) is meaningful and is where a connection which has just gone Draining
         *    or Closed is retired.
         *  - cancel( ) ends an HTTP/1.1 connection, because HTTP/1.1 has no stream reset. Design
         *    5.7's "cancelling a request never closes the connection" cannot hold there, so a
         *    connection which reports itself unusable after a cancel is ordinary rather than
         *    surprising
         */

        template
        <
            typename E = void
        >
        class ConnectionPoolImplT :
            public ConnectionPool,
            public om::Disposable
        {
            BL_DECLARE_OBJECT_IMPL_NO_DESTRUCTOR( ConnectionPoolImplT )

            BL_QITBL_BEGIN()
                BL_QITBL_ENTRY( ConnectionPool )
                BL_QITBL_ENTRY( om::Disposable )
            BL_QITBL_END( ConnectionPool )

        public:

            typedef ConnectionPoolImplT< E >                                    this_type;

            /**
             * @brief The reference the maintenance timer's handler holds on this pool
             *
             * om::Object is a base of this type TWICE - once through ConnectionPool and once
             * through om::Disposable - so a plain om::ObjPtrCopyable< this_type > cannot be formed
             * at all: its acquireRef( ) converts to om::Object to call addRef( ) and that
             * conversion is ambiguous. Naming the interface half resolves it, which is the same
             * answer TcpServerBase and the HTTP/2 driver reach for the same reason
             */

            typedef om::ObjPtrCopyable< this_type, ConnectionPool >             self_ref_t;

            /**
             * @brief What the pool has done, for diagnostics and for the cases which pin it
             */

            struct Stats
            {
                cpp::ScalarTypeIniter< std::size_t >                            connectionsCreated;
                cpp::ScalarTypeIniter< std::size_t >                            connectionsRetired;
                cpp::ScalarTypeIniter< std::size_t >                            dispatched;
                cpp::ScalarTypeIniter< std::size_t >                            released;
                cpp::ScalarTypeIniter< std::size_t >                            establishmentTimeouts;
                cpp::ScalarTypeIniter< std::size_t >                            requestTimeouts;
                cpp::ScalarTypeIniter< std::size_t >                            establishmentRetries;
                cpp::ScalarTypeIniter< std::size_t >                            failures;
            };

        protected:

            /**
             * @brief One connection, or one attempt at one
             */

            struct Entry
            {
                ConnectionKey                                                   key;
                ConnectionAttempt                                               attempt;

                /**
                 * The task AS a ClientConnection, when it is one - an h2 connection task is. The
                 * driver the factory built on the fallback path, when there is one. current( )
                 * applies the rule of ConnectionAttempt to the two
                 */

                om::ObjPtrCopyable< ClientConnection >                          taskConnection;
                om::ObjPtrCopyable< ClientConnection >                          driverConnection;

                /**
                 * Slots the pool has handed out and not yet had back. It is the POOL's count and
                 * not the driver's: a request the pool has answered has not reached the driver's
                 * strand yet, so freeStreamSlots( ) is stale high for exactly as long as that
                 * takes and cannot be the thing which limits dispatch
                 */

                cpp::ScalarTypeIniter< std::size_t >                            slotsInUse;

                /**
                 * Where current( ) states the server's limit, or null for a connection which carries
                 * one request at a time. It is asked for once for each connection, where that is set
                 */

                om::ObjPtrCopyable< ConnectionStreamLimitSource >               limitSource;

                /**
                 * Whether a response completed on it, so that it was usable whatever the pool has
                 * seen of its state
                 */

                cpp::ScalarTypeIniter< bool >                                   hasServed;

                cpp::ScalarTypeIniter< bool >                                   isReady;
                cpp::ScalarTypeIniter< bool >                                   isRetired;

                /**
                 * A failed attempt the ConnectionUnusable arm of releaseStream( ) or
                 * startConnection( ) retired this entry for and left to the next refreshEntry( ) to
                 * report - which reports it once and clears it. The second one says why it failed
                 */

                cpp::ScalarTypeIniter< bool >                                   hasUnreportedFailure;
                std::exception_ptr                                              startFailure;

                /**
                 * When it was used last, by the pool's own count of such moments and not by a clock:
                 * it became ready, or a slot came back
                 */

                cpp::ScalarTypeIniter< std::uint64_t >                          lastUsed;

                /**
                 * Until when an adopted driver which has not served yet is not given up for another key.
                 * The request which rode the preface was bounced by the fallback, and comes back for this
                 * driver through a fresh acquire( ). If the connection were given up in between, that
                 * request would ride and be bounced again, until it has no attempt left
                 */

                time::ptime                                                     keptUntil;

                /**
                 * Whether the pool has already asked this entry's tasks to stop - see
                 * forgetConnection( ), which is where an entry the pool lets go of is stopped
                 */

                cpp::ScalarTypeIniter< bool >                                   isCancelRequested;

                time::ptime                                                     establishBy;

                auto current() const NOEXCEPT -> const om::ObjPtrCopyable< ClientConnection >&
                {
                    return driverConnection ? driverConnection : taskConnection;
                }
            };

            typedef std::shared_ptr< Entry >                                    entry_ptr_t;

            /**
             * @brief One request waiting for a connection
             *
             * WHAT THE POOL NEEDS OF THE REQUEST IS READ BEFORE THE LOCK IS TAKEN, and the request
             * itself is not kept: canRewind( ) is a caller's code, and so is the destructor of a body
             * source, and neither may run under the pool's lock
             */

            struct Waiter
            {
                on_ready_callback_t                                             onReady;

                om::ObjPtrCopyable< tasks::TaskControlToken >                   controlToken;

                /**
                 * ClientRequest::isReplayable( ), asked once
                 */

                cpp::ScalarTypeIniter< bool >                                   isReplayable;

                time::ptime                                                     deadline;

                /**
                 * Establishment attempts the POOL has spent on this waiter - see
                 * chkRequestMayBeReplayed( ) for why only this half is counted here
                 */

                cpp::ScalarTypeIniter< std::size_t >                            attempts;

                std::exception_ptr                                              lastError;
            };

            typedef std::shared_ptr< Waiter >                                   waiter_ptr_t;

            struct KeyState
            {
                std::vector< entry_ptr_t >                                      connections;
                std::deque< waiter_ptr_t >                                      waiters;

                /**
                 * An attempt failed while it was being started, or no waiter was charged for one, so
                 * the next one waits for the maintenance tick. Without that an attempt which fails each
                 * time, and at once, would be followed by the next one on the same stack
                 */

                cpp::ScalarTypeIniter< bool >                                   isStartHeld;

                /**
                 * When the whole queue was looked through last - see answerWaitersWhichAreOver( )
                 */

                time::ptime                                                     lookedThroughAt;
            };

            /**
             * @brief What a decision taken under the lock turns into once the lock is dropped
             */

            struct Answer
            {
                on_ready_callback_t                                             onReady;
                om::ObjPtrCopyable< ClientConnection >                          connection;
                std::exception_ptr                                              exception;
            };

            /**
             * @brief A reason handed to a connection task ahead of its cancel - ConnectionAttempt::
             * cancelReason, and what it is given
             */

            struct CancelReason
            {
                cpp::function< void ( SAA_in const std::exception_ptr& reason ) > cancelReason;
                std::exception_ptr                                              reason;
            };

            struct Actions
            {
                std::vector< Answer >                                           answers;
                std::vector< CancelReason >                                     reasons;
                std::vector< om::ObjPtrCopyable< tasks::Task > >                cancels;
                std::vector< om::ObjPtrCopyable< tasks::Task > >                schedules;
                std::vector< entry_ptr_t >                                      starts;

                cpp::ScalarTypeIniter< bool >                                   armMaintenance;

                /**
                 * No action: this pass has looked for an idle connection and there is none. A pass over
                 * a full pool would look through all keys for each key which waits otherwise. One which
                 * becomes idle later in the same pass can be missed, and the next pass finds it
                 */

                cpp::ScalarTypeIniter< bool >                                   isNoneIdle;

                bool empty() const NOEXCEPT
                {
                    return
                        answers.empty() && reasons.empty() && cancels.empty() && schedules.empty() &&
                        starts.empty() && ! armMaintenance;
                }
            };

            const connection_factory_t                                          m_factory;
            const ConnectionPoolPolicy                                          m_policy;

            mutable os::mutex                                                   m_lock;

            std::map< ConnectionKey, KeyState >                                 m_keys;
            std::map< const ClientConnection*, entry_ptr_t >                    m_byConnection;

            om::ObjPtrDisposable< tasks::ExecutionQueue >                       m_eqConnections;

            cpp::SafeUniquePtr< asio::deadline_timer >                          m_maintenanceTimer;

            /**
             * @brief The maintenance timer's OWN lock - H03b, and it is a LEAF
             *
             * armMaintenance( ) runs from runActions( ), which by the leaf-lock rule runs OUTSIDE
             * m_lock; disposeInternal( ) cancels the same timer, also outside it. Two threads
             * inside one basic_deadline_timer is the documented "Shared objects: Unsafe", and it
             * is the same byte the HTTP/2 driver's timer race was caught on
             *
             * NARROWER THAN THAT RACE IN TWO WAYS, both read rather than assumed. The timer
             * object is created once in the constructor and NEVER reassigned, so there is no
             * use-after-free from a re-arm destroying the object under a concurrent cancel( ) -
             * the worse half of the h2 hazard is simply absent here. And two concurrent arms are
             * impossible, because m_isMaintenanceArmed is set and cleared only under m_lock. The
             * race is arm against dispose-cancel, and nothing else
             *
             * WHY NOT THE h2 FIX'S SHAPE. That race was closed by posting the off-strand caller
             * to the strand. This pool has no strand: its timer lives on a bare io_service, and a
             * post to an io_service is not a serialization. Giving the pool a strand is REJECTED
             * for the reason the h2 record itself gives - disposeInternal( ) is also called from
             * the DESTRUCTOR, and a handler posted there would bind acquireRef( this ) on an
             * object whose count has already reached zero
             *
             * WHY NOT m_lock ITSELF. The timer functions do not re-enter the pool - asio never
             * invokes a completion handler from inside the initiating call, and cancel( ) posts
             * rather than calls - so it would not deadlock. It would still widen the pool's
             * documented leaf lock to cover an asio service mutex for no benefit over four lines
             * of its own, and that lock discipline is the comment in this file most likely to be
             * read as a contract
             *
             * NOTHING IS CALLED WHILE IT IS HELD except the timer's own two calls
             */

            mutable os::mutex                                                   m_timerLock;

            /**
             * @brief Disposal is FINAL for the timer, which the mutex alone would not give
             *
             * It also closes the post-dispose re-arm - work scheduled by a batch collected before
             * the disposal sweep and executed after it, which would otherwise arm a timer on a
             * pool that is going away
             */

            cpp::ScalarTypeIniter< bool >                                       m_isTimerDisposed;

            cpp::ScalarTypeIniter< bool >                                       m_isMaintenanceArmed;
            cpp::ScalarTypeIniter< long >                                       m_maintenanceIntervalMs;

            cpp::ScalarTypeIniter< std::size_t >                                m_totalConnections;
            cpp::ScalarTypeIniter< std::uint64_t >                              m_usesCounter;
            cpp::ScalarTypeIniter< bool >                                       m_isDisposed;

            Stats                                                               m_stats;

            ConnectionPoolImplT(
                SAA_in              connection_factory_t                        factory,
                SAA_in_opt          ConnectionPoolPolicy                        policy = ConnectionPoolPolicy()
                )
                :
                m_factory( BL_PARAM_FWD( factory ) ),
                m_policy( BL_PARAM_FWD( policy ) )
            {
                BL_CHK_T(
                    false,
                    !! m_factory,
                    ArgumentException(),
                    BL_MSG()
                        << "A connection pool requires a connection factory"
                    );

                BL_CHK_T(
                    true,
                    m_policy.enableCoalescing.value(),
                    NotSupportedException(),
                    BL_MSG()
                        << "HTTP/2 connection coalescing is designed but not implemented in this "
                        << "version (D21) - see ConnectionPoolPolicy::enableCoalescing for what "
                        << "implementing it requires"
                    );

                BL_CHK_T(
                    false,
                    0U != m_policy.maxConnectionsPerKey &&
                    0U != m_policy.maxConnectionsPerKeyHttp11 &&
                    0U != m_policy.maxTotalConnections &&
                    0U != m_policy.maxStreamsPerConnection,
                    ArgumentException(),
                    BL_MSG()
                        << "None of a connection pool's limits maxConnectionsPerKey, maxConnectionsPerKeyHttp11, "
                        << "maxTotalConnections and maxStreamsPerConnection can be zero, which does not mean "
                        << "'no limit'"
                    );

                m_maintenanceIntervalMs =
                    ConnectionPoolPolicy::MIN_MAINTENANCE_INTERVAL_IN_MILLISECONDS;

                m_eqConnections = tasks::ExecutionQueueImpl::createInstance< tasks::ExecutionQueue >(
                    tasks::ExecutionQueue::OptionKeepNone
                    );

                m_maintenanceTimer.reset(
                    new asio::deadline_timer(
                        ThreadPoolDefault::getDefault( ThreadPoolId::GeneralPurpose )
                            -> aioService()
                        )
                    );
            }

            ~ConnectionPoolImplT() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                disposeInternal( true /* isFromDestructor */ );

                BL_NOEXCEPT_END()
            }

            /*************************************************************************************
             * Small helpers
             */

            static auto now() NOEXCEPT -> time::ptime
            {
                return time::microsec_clock::universal_time();
            }

            static bool isEnabled( SAA_in const time::time_duration& duration ) NOEXCEPT
            {
                return ! duration.is_special() && duration > time::time_duration();
            }

            template
            <
                typename EXCEPTION
            >
            static auto makeException( SAA_in std::string message ) NOEXCEPT -> std::exception_ptr
            {
                return std::make_exception_ptr(
                    BL_EXCEPTION( EXCEPTION(), BL_PARAM_FWD( message ) )
                    );
            }

            static auto makeTimeoutException( SAA_in const ConnectionKey& key ) NOEXCEPT
                -> std::exception_ptr
            {
                return makeException< TimeoutException >(
                    resolveMessage(
                        BL_MSG()
                            << "A request for a connection to '"
                            << key.host
                            << ":"
                            << key.port.value()
                            << "' timed out"
                        )
                    );
            }

            /**
             * @brief The reason a connection is abandoned for its establishment bound - the words
             * the pool logs, as the TimeoutException the connection chains onto its failure
             */

            auto makeEstablishmentTimeoutException( SAA_in const ConnectionKey& key ) const NOEXCEPT
                -> std::exception_ptr
            {
                return makeException< TimeoutException >(
                    resolveMessage(
                        BL_MSG()
                            << "A connection to '"
                            << key.host
                            << ":"
                            << key.port.value()
                            << "' did not become usable within "
                            << m_policy.establishmentTimeout
                            << " and was abandoned by the pool"
                        )
                    );
            }

            static auto makeAbortedException( SAA_in std::string message ) NOEXCEPT -> std::exception_ptr
            {
                return std::make_exception_ptr(
                    BL_EXCEPTION(
                        UnexpectedException()
                            << eh::errinfo_error_code(
                                eh::error_code( asio::error::operation_aborted )
                                ),
                        BL_PARAM_FWD( message )
                        )
                    );
            }

            static auto makeDisposedException() NOEXCEPT -> std::exception_ptr
            {
                return makeAbortedException(
                    "The connection pool was disposed while the request was waiting for a connection"
                    );
            }

            static auto makeCanceledException( SAA_in const ConnectionKey& key ) NOEXCEPT
                -> std::exception_ptr
            {
                return makeAbortedException(
                    resolveMessage(
                        BL_MSG()
                            << "A request for a connection to '"
                            << key.host
                            << ":"
                            << key.port.value()
                            << "' was canceled while it was waiting"
                        )
                    );
            }

            /**
             * @brief The rule of ConnectionAttempt, in one place
             */

            static auto resolveDriver( SAA_in const ConnectionAttempt& attempt ) NOEXCEPT
                -> om::ObjPtr< ClientConnection >
            {
                if( attempt.driver )
                {
                    auto driver = attempt.driver();

                    if( driver )
                    {
                        return driver;
                    }
                }

                return nullptr;
            }

            /*************************************************************************************
             * Everything below runs UNDER the pool lock and calls nothing ( rule L4 )
             */

            /**
             * @brief Whether a request gives back the task which has fallen back to HTTP/1.1, and not the
             * driver which that task has built
             *
             * A request which rides the preface can reach the task just after the fallback. It is refused
             * there, and that says nothing of the driver. The driver may be read once the task says
             * Closed - refreshEntry( ) says why
             */

            static bool isFallenBackTask(
                SAA_in          const Entry&                                    entry,
                SAA_in          const om::ObjPtr< ClientConnection >&           connection
                ) NOEXCEPT
            {
                if( ! entry.taskConnection || entry.taskConnection.get() != connection.get() )
                {
                    return false;
                }

                return
                    entry.driverConnection ||
                    ( ConnectionState::Closed == connection -> state() && resolveDriver( entry.attempt ) );
            }

            /**
             * @brief Design 5.4's connections per key - one for HTTP/2, six for HTTP/1.1
             *
             * Which applies is a property of the protocol, which is not known until a connection
             * has been established. Until then the HTTP/2 figure is used, and that is the
             * conservative direction: opening a second connection to an origin which turns out to
             * speak h2 wastes a connection AND a handshake, while queueing behind the first one
             * costs only the wait the placeholder exists to impose
             */

            std::size_t effectiveMaxConnectionsPerKey( SAA_in const KeyState& ks ) const NOEXCEPT
            {
                for( const auto& entry : ks.connections )
                {
                    const auto& connection = entry -> current();

                    /*
                     * isReady FIRST, and it is not a style preference - though it is no longer what
                     * makes the read safe: every driver's negotiated( ) is safe from any thread at
                     * any time (ClientConnection.h), the h2 driver's because the establishment
                     * base publishes its value itself. What isReady decides is which entries COUNT.
                     * It is the pool's own record of having observed Ready, and an h2 task which
                     * fell back reports Http11 from its handshake onwards but never publishes
                     * Ready: read without isReady, it would raise the key's limit to
                     * maxConnectionsPerKeyHttp11 before the pool has adopted, and observed, the
                     * HTTP/1.1 driver which replaces it
                     * (notes/plans/issues/astra4-cs9-negotiated-publication-design.md, section 5)
                     */

                    if(
                        entry -> isReady &&
                        connection &&
                        HttpProtocol::Http11 == connection -> negotiated().protocol()
                        )
                    {
                        return m_policy.maxConnectionsPerKeyHttp11;
                    }
                }

                return m_policy.maxConnectionsPerKey;
            }

            /**
             * @brief How many streams the pool will have outstanding on one connection
             *
             * ONE UNTIL THE PEER'S LIMIT IS KNOWN, which is the whole of the note on the peer's
             * limit at the top of this class
             */

            std::size_t capacityOf( SAA_in const Entry& entry ) const NOEXCEPT
            {
                if( ! entry.limitSource )
                {
                    return 1U;
                }

                const auto limit = entry.limitSource -> streamLimit();

                if( ConnectionStreamLimitSource::LIMIT_UNKNOWN == limit )
                {
                    return ConnectionPoolPolicy::UNCONFIRMED_MAX_CONCURRENT_STREAMS;
                }

                return std::min< std::size_t >( m_policy.maxStreamsPerConnection, limit );
            }

            /**
             * @brief Notes that the entry is in use now - see Entry::lastUsed
             */

            void markUsed( SAA_in const entry_ptr_t& entry ) NOEXCEPT
            {
                entry -> lastUsed = ++m_usesCounter.lvalue();
            }

            static void chkCancelTask(
                SAA_in_opt      const om::ObjPtrCopyable< tasks::Task >&        task,
                SAA_inout       Actions&                                        actions
                )
            {
                if( task && tasks::Task::Completed != task -> getState() )
                {
                    actions.cancels.push_back( task );
                }
            }

            /**
             * @brief Asks everything this entry started to stop, once
             *
             * The flag is on the ENTRY and not on the task because an entry can be retired long
             * before it is forgotten - the establishment bound expires while the request which
             * rode the preface is still out - and asking twice would be untidy rather than wrong
             */

            void chkCancelEntry(
                SAA_in          const entry_ptr_t&                              entry,
                SAA_inout       Actions&                                        actions
                )
            {
                if( entry -> isCancelRequested )
                {
                    return;
                }

                entry -> isCancelRequested = true;

                chkCancelTask( entry -> attempt.task, actions );

                if( entry -> driverConnection )
                {
                    auto driverTask = om::tryQI< tasks::Task >( entry -> driverConnection );

                    if( driverTask )
                    {
                        chkCancelTask(
                            om::ObjPtrCopyable< tasks::Task >( driverTask ),
                            actions
                            );
                    }
                }
            }

            /**
             * @brief The pool lets go of one entry, which first means stopping what it started
             *
             * A CONNECTION THE POOL FORGETS IS ONE NOTHING ELSE WILL STOP. The task runs on the
             * pool's own queue, the pool is the only thing which knows it is there, and dropping
             * it leaves a live connection - socket, TLS session and timers - which nobody will
             * close until the pool itself is disposed. So the cancel belongs HERE, at the single
             * point where an entry is let go, and not in any one of the branches which retire it:
             * a driver which went Draining or Closed, an establishment which expired, an attempt
             * whose task ended, and a request task which reported the connection unusable all
             * arrive here, and putting the rule in one of them would leave the same shape in the
             * others. Two of those routes only became reachable in the L5 fix round - a refused
             * submit now gives its slot back, so the entry reaches zero and is forgotten, and the
             * h2 driver now publishes Draining for its identifier reserve.
             *
             * IT IS NOT A GRACEFUL CLOSE, and there is no path here by which it could be: a
             * cancelled connection sends no GOAWAY, which is the same abruptness disposal has and
             * documents. What it costs is a client GOAWAY (RFC 9113 6.8, a SHOULD) on a connection
             * which by this point carries NO streams - the pool is the only thing which opens any
             * and it holds none - and what it buys is that a connection the pool has given up on
             * stops.
             *
             * ON THE Draining ROUTES IT USUALLY FINDS A CLOSE ALREADY IN PROGRESS AND CUTS IT
             * SHORT. What brings an entry here is its last slot coming back, and the driver's
             * onStreamClosedEvent( ) posts that stream's onClosed and then, in the SAME strand
             * handler, calls closeGracefully( ) once its table is empty - so by the time the event
             * has crossed the mailbox, been drained and reached releaseStream( ), the driver has
             * queued its GOAWAY, armed its drain deadline and is on its way to Closed. The cancel
             * races that write: the task ends as a cancel marked expected rather than as a
             * success, and the GOAWAY reaches the peer only if it had already left the socket
             * buffer, which for a nine byte frame it ordinarily has. That is classification and a
             * SHOULD rather than correctness, and it is the shape the drain deadline already has,
             * since it takes the same requestCancelInternal( ) path.
             *
             * THE DRIVER WHICH REALLY DOES STAY UP IS NARROWER than "Draining with nothing in
             * flight": an idle one which makes room for another key ( evictIdleConnection( ) );
             * Draining published from the REFUSED branch of applySubmit( ) with an empty stream
             * table - a session draining from birth; and one which a request task reported
             * ConnectionUnusable after a submit( ) which threw. Those are the ones which would run
             * until the pool itself was disposed, and they are what this cancel is for. Cancelling a
             * Closed one is harmless, since Closed is published only once there is nothing left to
             * write.
             *
             * If a driver ever offers a public "say GOAWAY and close" - the design says none does,
             * and disposal names the idle lifetime as the graceful path - this is the second place
             * which should call it instead of cancelling
             */

            void forgetConnection(
                SAA_in          const entry_ptr_t&                              entry,
                SAA_inout       Actions&                                        actions
                )
            {
                chkCancelEntry( entry, actions );

                if( entry -> taskConnection )
                {
                    m_byConnection.erase( entry -> taskConnection.get() );
                }

                if( entry -> driverConnection )
                {
                    m_byConnection.erase( entry -> driverConnection.get() );
                }
            }

            static bool isEstablishmentOver(
                SAA_in          const Entry&                                    entry,
                SAA_in          const time::ptime&                              timeNow
                ) NOEXCEPT
            {
                return ! entry.establishBy.is_special() && timeNow >= entry.establishBy;
            }

            void logAbandoned( SAA_in const ConnectionKey& key ) const
            {
                BL_LOG(
                    Logging::debug(),
                    BL_MSG()
                        << "A connection to '"
                        << key.host
                        << ":"
                        << key.port.value()
                        << "' did not become usable within "
                        << m_policy.establishmentTimeout
                        << " and was abandoned by the pool"
                    );
            }

            /**
             * @brief The failure of the connection's task for those who wait for the connection, or null
             *
             * A deadline of the connection's own ends the task by a cancel, so its failure has the code of a cancel,
             * with the reason behind it. Those who wait have cancelled nothing, and a caller knows its own cancel by
             * that code. So they are told of a timeout, as where the bound of the pool expires, and of that failure
             */

            static auto taskFailure( SAA_in const entry_ptr_t& entry ) -> std::exception_ptr
            {
                /*
                 * A copy of its own, as each request on the connection takes one: to ask it for its code is to rethrow
                 * it, which on Windows writes into what those requests may be copying ( OwnFailure )
                 */

                const auto eptr = entry -> attempt.task ?
                    OwnFailure::copyOf( entry -> attempt.task -> exception() ) :
                    std::exception_ptr();

                if( ! eptr || asio::error::operation_aborted != eh::errorCodeFromExceptionPtr( eptr ) )
                {
                    return eptr;
                }

                return std::make_exception_ptr(
                    BL_EXCEPTION(
                        TimeoutException() << eh::errinfo_nested_exception_ptr( eptr ),
                        resolveMessage(
                            BL_MSG()
                                << "A connection to '"
                                << entry -> key.host
                                << ":"
                                << entry -> key.port.value()
                                << "' ran out of time before it could carry a request"
                            )
                        )
                    );
            }

            /**
             * @brief Looks at one connection and answers whether its attempt has just failed
             *
             * Everything which can be learned by LOOKING at a connection is learned here, because
             * there is nothing to subscribe to: the driver the fallback built has appeared; the
             * connection has become usable, which satisfies the establishment bound; it has gone
             * Draining or Closed, which retires it; the bound has expired; or the task ended
             * without ever producing a usable connection, which is an attempt that failed
             */

            bool refreshEntry(
                SAA_in          const entry_ptr_t&                              entry,
                SAA_in          const time::ptime&                              timeNow,
                SAA_inout       Actions&                                        actions,
                SAA_inout       std::exception_ptr&                             failure
                )
            {
                bool hasFailed = false;

                if( entry -> hasUnreportedFailure )
                {
                    /*
                     * The failed attempt startConnection( ) or releaseStream( )'s ConnectionUnusable
                     * arm retired this entry for, reported here and once - the arms below all find it
                     * retired
                     */

                    entry -> hasUnreportedFailure = false;

                    hasFailed = true;

                    const auto eptr = entry -> startFailure ? entry -> startFailure : taskFailure( entry );

                    /*
                     * AN HttpException AND NOT AN UnexpectedException, here and in the other places below
                     * where a connection was lost and has no failure of its own to tell: a server which
                     * drops its connections is a failure of the network, as it is for a request which the
                     * connection had already taken. A caller has to be able to tell it from a failure
                     * which nobody expects, for instance to make the request again
                     */

                    failure = eptr ? eptr : makeException< HttpException >(
                        resolveMessage(
                            BL_MSG()
                                << "A connection to '"
                                << entry -> key.host
                                << ":"
                                << entry -> key.port.value()
                                << "' became unusable before a request completed on it"
                            )
                        );
                }

                /*
                 * ONE READING OF THE TASK CONNECTION'S STATE PER EXAMINE, and BOTH decisions which
                 * depend on it - whether the driver may be polled, and whether the entry is
                 * retired - made from that one reading.
                 *
                 * WHAT THE GATE IS FOR. The driver pointer is written by the establishing task on
                 * its own thread ( ClientConnectionTaskBase::onProtocolNegotiated( ) ) and read
                 * here through attempt.driver( ); nothing the pool holds orders the two, because
                 * the writer never takes the pool lock. state( ) IS ordered: the task publishes
                 * Closed from its own completion, after the pointer is written, so a reading of
                 * Closed is an acquire on the only write there is and the pointer read which
                 * follows it is ordered.
                 *
                 * WHY THE SAME READING MUST DECIDE THE RETIRE. The arms below retire an entry
                 * whose connection reads Draining or Closed. Take the state a second time for
                 * them and the two loads can straddle the writer's Closed store - the poll reads
                 * the earlier value and declines, the retire reads the later one and fires, and
                 * the entry is forgotten in the very examine which should have adopted the
                 * driver. That is not a narrow window to be argued about: it is removed by
                 * construction, because there is only one load to straddle.
                 *
                 * WHY Closed AND NOT THE TASK'S OWN "FINISHED". The task publishes Closed BEFORE
                 * it stores PendingCompletion ( notifyReadyImpl( ) calls onTaskStoppedNothrow( ),
                 * which publishes, and stores the task state only once it returns ). A gate on
                 * "finished" therefore opens LATER than the store which arms the retire arm, and
                 * between the two this function reads Closed from the task connection and retires
                 * the entry. Gating on Closed opens the poll at the instant the retire can first
                 * fire, and the poll runs first.
                 *
                 * AND THE ARM FOR AN ATTEMPT WITH NO TASK CONNECTION. taskConnection is null when
                 * the attempt's task is not itself a ClientConnection, and there is no state to
                 * read; the task's own completion is then the ordered store. It is safe there
                 * precisely because current( ) is null until the driver is adopted, so the retire
                 * arm cannot fire while this gate is shut. Created is excluded deliberately:
                 * startConnection( ) examines the entry it has just filled BEFORE it pushes the
                 * task, so a Created reading can be taken by another thread against a write which
                 * has not happened - the same race one state earlier
                 */

                ConnectionState taskState = ConnectionState::Connecting;
                bool mayPollDriver = false;

                if( entry -> taskConnection )
                {
                    taskState = entry -> taskConnection -> state();

                    mayPollDriver = ( ConnectionState::Closed == taskState );
                }
                else if( entry -> attempt.task )
                {
                    mayPollDriver =
                        entry -> attempt.task -> getState() >= tasks::Task::PendingCompletion;
                }

                if( ! entry -> driverConnection && mayPollDriver )
                {
                    auto driver = resolveDriver( entry -> attempt );

                    if( driver )
                    {
                        /*
                         * The ALPN fallback built a driver. It is created and NOT scheduled - the
                         * h1 tests say why in as many words: pushing it onto a queue from inside
                         * the factory would be a connection strand taking a queue lock, which is
                         * rule L2. So the pool schedules it, here, and hands it out only after
                         */

                        entry -> driverConnection = om::ObjPtrCopyable< ClientConnection >( driver );

                        entry -> limitSource = om::ObjPtrCopyable< ConnectionStreamLimitSource >(
                            om::tryQI< ConnectionStreamLimitSource >( entry -> driverConnection )
                            );

                        entry -> keptUntil = timeNow + time::milliseconds(
                            static_cast< long >( ConnectionPoolPolicy::ADOPTED_DRIVER_KEPT_IN_MILLISECONDS )
                            );

                        m_byConnection[ entry -> driverConnection.get() ] = entry;

                        auto driverTask = om::tryQI< tasks::Task >( entry -> driverConnection );

                        if( driverTask && tasks::Task::Created == driverTask -> getState() )
                        {
                            actions.schedules.push_back(
                                om::ObjPtrCopyable< tasks::Task >( driverTask )
                                );
                        }
                    }
                }

                const auto& connection = entry -> current();

                if( connection )
                {
                    /*
                     * THE ONE READING ABOVE, when current( ) is the task connection. When it is
                     * the driver it is a different object, so this is a first load of that one
                     * and not a second of the same
                     */

                    const auto state = connection.get() == entry -> taskConnection.get() ?
                        taskState : connection -> state();

                    if( ConnectionState::Ready == state )
                    {
                        if( ! entry -> isReady )
                        {
                            entry -> isReady = true;

                            markUsed( entry );

                            actions.isNoneIdle = false;
                        }
                    }
                    else if( ConnectionState::Draining == state || ConnectionState::Closed == state )
                    {
                        if( ! entry -> isRetired )
                        {
                            entry -> isRetired = true;

                            ++m_stats.connectionsRetired.lvalue();

                            /*
                             * A CLEAN CLOSE IS NOT A FAILURE - unless the connection was never
                             * usable, and then it is the only failure there will ever be. Such an
                             * entry holds no slot, so it is forgotten in the same pass; nothing
                             * counts it, needsConnection( ) says yes, and a replacement goes
                             * out - with nothing having spent maxRetriesPerRequest. An origin
                             * which answers every connection with an immediate GOAWAY is then
                             * reconnected to once per round trip until the waiter's own deadline,
                             * and a connection whose FIRST reading is terminal turns the same
                             * hole into startConnection( ) -> runActions( ) -> startConnection( )
                             * on one thread, which overflows the stack.
                             *
                             * "NEVER USABLE" HAS TWO WITNESSES AND BOTH ARE NEEDED. isReady is
                             * the pool's own record of having OBSERVED Ready, and it is not
                             * enough by itself: the first request rides the preface of a
                             * connection which is still Connecting, so a connection can serve a
                             * request without that reading ever being taken. hasServed is the
                             * second, through releaseStream( )'s Completed arm - a response
                             * came back, so the connection WAS usable whatever the pool saw of
                             * it. Without it an origin which answers one request per connection
                             * and then closes would be charged for behaving normally, and would
                             * stop being served after maxRetriesPerRequest connections
                             */

                            if( ! entry -> isReady && ! entry -> hasServed )
                            {
                                hasFailed = true;

                                const auto eptr = taskFailure( entry );

                                failure = eptr ? eptr : makeException< HttpException >(
                                    resolveMessage(
                                        BL_MSG()
                                            << "A connection to '"
                                            << entry -> key.host
                                            << ":"
                                            << entry -> key.port.value()
                                            << "' was closed before it could carry a request"
                                        )
                                    );
                            }
                        }
                    }
                }

                if( entry -> isReady )
                {
                    return false;
                }

                /*
                 * From here on the entry has never become usable, so the two ways an attempt ends
                 * without producing a connection apply
                 */

                if( isEstablishmentOver( *entry, timeNow ) && ! entry -> isRetired )
                {
                    entry -> isRetired = true;
                    hasFailed = true;

                    ++m_stats.establishmentTimeouts.lvalue();
                    ++m_stats.connectionsRetired.lvalue();

                    failure = makeTimeoutException( entry -> key );

                    /*
                     * HERE AND NOT ONLY AT forgetConnection( ), because an entry whose bound
                     * expired while the request which rode the preface is still out is retired
                     * now and forgotten only when that request comes back - and the bound's whole
                     * promise is that the connection stops when it expires
                     *
                     * AND WITH ITS REASON, handed over ahead of the cancel - owed-list row I6. The
                     * cancel's own failure is operation_aborted, which says nothing about the
                     * bound, and the request riding the connection is told the connection's
                     * failure; so the connection chains this onto it
                     */

                    if( ! entry -> isCancelRequested && entry -> attempt.cancelReason )
                    {
                        CancelReason reason;

                        reason.cancelReason = entry -> attempt.cancelReason;
                        reason.reason = makeEstablishmentTimeoutException( entry -> key );

                        actions.reasons.push_back( std::move( reason ) );
                    }

                    chkCancelEntry( entry, actions );

                    logAbandoned( entry -> key );

                    return hasFailed;
                }

                if(
                    entry -> attempt.task &&
                    tasks::Task::Completed == entry -> attempt.task -> getState()
                    )
                {
                    /*
                     * The task ended and there is no connection to show for it. A task which fell
                     * back to HTTP/1.1 ends this way too and is NOT a failure - but it produced a
                     * driver, which the refresh above would have picked up, so reaching here means
                     * it did not
                     *
                     * IT REPORTS A FAILED ATTEMPT ONLY WHEN IT IS THE ARM WHICH RETIRES THE ENTRY,
                     * as the Closed arm and the bound above always have. An entry already retired
                     * was settled by whichever arm retired it: the bound charged it, the Closed arm
                     * charged it or decided a response had made it usable, and a release which
                     * found it unusable retired it for a request which fails with its own error.
                     * And a retired entry is examined again on every pass for as long as a rider
                     * holds its slot, so reporting here each time charged every queued waiter once
                     * per pass - one establishment, several charges, a request failed before its
                     * retry and with the cancelled task's exception in place of the bound's; and a
                     * connection which had served a request, which the Closed arm retires without
                     * a charge, charged anyway. A pool at maxTotalConnections is where that bit,
                     * since a held retired entry counts against the total and so no live
                     * replacement can start
                     */

                    if( ! entry -> isRetired )
                    {
                        entry -> isRetired = true;

                        ++m_stats.connectionsRetired.lvalue();

                        hasFailed = true;

                        const auto eptr = taskFailure( entry );

                        failure = eptr ? eptr : makeException< HttpException >(
                            resolveMessage(
                                BL_MSG()
                                    << "A connection to '"
                                    << entry -> key.host
                                    << ":"
                                    << entry -> key.port.value()
                                    << "' ended before it could carry a request"
                                )
                            );
                    }
                }

                return hasFailed;
            }

            auto findDispatchable(
                SAA_in          const KeyState&                                 ks,
                SAA_in          const Waiter&                                   waiter
                ) const NOEXCEPT -> entry_ptr_t
            {
                entry_ptr_t connecting;

                for( const auto& entry : ks.connections )
                {
                    if( entry -> isRetired )
                    {
                        continue;
                    }

                    const auto& connection = entry -> current();

                    if( ! connection )
                    {
                        continue;
                    }

                    const auto state = connection -> state();

                    if( ConnectionState::Ready == state )
                    {
                        /*
                         * freeStreamSlots( ) is asked for one thing only: zero is how a driver says
                         * "nothing now". Its number is stale HIGH while the pool's dispatches are
                         * still on their way to the strand, so what bounds dispatch is the pool's own
                         * count against the capacity
                         */

                        if(
                            entry -> slotsInUse < capacityOf( *entry ) &&
                            connection -> freeStreamSlots() > 0U
                            )
                        {
                            return entry;
                        }
                    }
                    else if( ConnectionState::Connecting == state && ! connecting && 0U == entry -> slotsInUse )
                    {
                        connecting = entry;
                    }
                }

                /*
                 * THE FIRST REQUEST RIDES THE PREFACE ( design 5.1 and 5.4 ): it is submitted to a
                 * connection which is still establishing, so that its HEADERS are gathered into
                 * the opening write with the client preface, the SETTINGS and the WINDOW_UPDATE,
                 * the way a browser does it. Exactly one, because until the peer's SETTINGS arrive
                 * nothing else is known.
                 *
                 * ONLY A REPLAYABLE REQUEST, and that is not a detail. A connection which is still
                 * establishing may yet turn out to speak http/1.1, and a request submitted to an
                 * h2 task before ALPN resolves is bounced retryable when it does. A request which
                 * cannot be replayed would simply fail, where waiting a few milliseconds for the
                 * connection to be Ready would have cost it nothing
                 *
                 * AND ONLY WHILE THE PROTOCOL IS ACTUALLY IN QUESTION. That bounce is a RETRY, so
                 * on a transport whose protocol was settled before the request was made it is a
                 * retry spent on nothing - and with maxRetriesPerRequest at zero it was the
                 * difference between a request and a failure. ridePreface is how the session says
                 * so; see the note on it at ConnectionPoolPolicy ( L6 finding 4a, astra H21 )
                 */

                if( connecting && m_policy.ridePreface && waiter.isReplayable )
                {
                    return connecting;
                }

                return entry_ptr_t();
            }

            /**
             * @brief Whether the key may have another connection, and whether its waiters need one
             *
             * ONE CONNECTION FOR EACH WAITER AND NOT MORE: an entry which is free and still being set
             * up is there for one of them. One which a request rides already does not count, since
             * that request takes no other one before the entry is ready. If it did, several requests at
             * once to a server which speaks HTTP/1.1 only would open their connections partly one
             * after another
             */

            bool needsConnection( SAA_in const KeyState& ks ) const NOEXCEPT
            {
                if( ks.isStartHeld )
                {
                    return false;
                }

                std::size_t live = 0U;
                std::size_t onTheirWay = 0U;

                for( const auto& entry : ks.connections )
                {
                    if( entry -> isRetired )
                    {
                        continue;
                    }

                    ++live;

                    if( ! entry -> isReady && 0U == entry -> slotsInUse )
                    {
                        ++onTheirWay;
                    }
                }

                return live < effectiveMaxConnectionsPerKey( ks ) && onTheirWay < ks.waiters.size();
            }

            bool hasRoomForConnection() const NOEXCEPT
            {
                return m_totalConnections < m_policy.maxTotalConnections;
            }

            /**
             * @brief Lets go of the idle connection which was used longest ago, whatever its key, so
             * that another key can have one. Answers false when there is none
             *
             * A connection whose own key has waiters is not taken: they are about to use it, or they
             * wait for a limit of zero to rise, or until the driver knows whether its server is still
             * there. That also keeps two keys from taking the last connection from each other in turn.
             * Nor is one taken which waits for the request it was built for - Entry::keptUntil
             *
             * It erases from the vector of another key, so it is not called while one is being walked
             */

            bool evictIdleConnection(
                SAA_in          const time::ptime&                              timeNow,
                SAA_inout       Actions&                                        actions
                )
            {
                if( actions.isNoneIdle )
                {
                    return false;
                }

                KeyState* owner = nullptr;
                std::size_t position = 0U;

                for( auto& pair : m_keys )
                {
                    auto& ks = pair.second;

                    if( ! ks.waiters.empty() )
                    {
                        continue;
                    }

                    for( std::size_t i = 0U; i < ks.connections.size(); ++i )
                    {
                        const auto& entry = ks.connections[ i ];

                        if( ! entry -> isReady || entry -> isRetired || entry -> slotsInUse )
                        {
                            continue;
                        }

                        if(
                            ! entry -> hasServed &&
                            ! entry -> keptUntil.is_special() &&
                            timeNow < entry -> keptUntil
                            )
                        {
                            continue;
                        }

                        if(
                            ! owner ||
                            entry -> lastUsed < owner -> connections[ position ] -> lastUsed
                            )
                        {
                            owner = &ks;
                            position = i;
                        }
                    }
                }

                if( ! owner )
                {
                    actions.isNoneIdle = true;

                    return false;
                }

                const auto entry = owner -> connections[ position ];

                entry -> isRetired = true;

                ++m_stats.connectionsRetired.lvalue();

                forgetConnection( entry, actions );

                owner -> connections.erase( owner -> connections.begin() + position );

                --m_totalConnections.lvalue();

                BL_LOG(
                    Logging::debug(),
                    BL_MSG()
                        << "An idle connection to '"
                        << entry -> key.host
                        << ":"
                        << entry -> key.port.value()
                        << "' was given up by the pool to make room for another one"
                    );

                return true;
            }

            /**
             * @brief Inserts the Connecting placeholder - UNDER THE LOCK, before it is released
             *
             * This is the whole of design 5.4's queueing rule: the entry is in the map before the
             * lock is dropped, so the next request for the same key finds it and queues behind it.
             * The task is created afterwards, outside the lock, by startConnection( )
             */

            auto insertPlaceholder(
                SAA_in          const ConnectionKey&                            key,
                SAA_inout       KeyState&                                       ks
                ) -> entry_ptr_t
            {
                auto entry = std::make_shared< Entry >();

                entry -> key = key;

                if( isEnabled( m_policy.establishmentTimeout ) )
                {
                    entry -> establishBy = now() + m_policy.establishmentTimeout;
                }

                ks.connections.push_back( entry );

                ++m_totalConnections.lvalue();
                ++m_stats.connectionsCreated.lvalue();

                return entry;
            }

            void answerWaiter(
                SAA_inout       Actions&                                        actions,
                SAA_in          const waiter_ptr_t&                             waiter,
                SAA_in_opt      const om::ObjPtrCopyable< ClientConnection >&   connection,
                SAA_in_opt      const std::exception_ptr&                       exception
                )
            {
                Answer answer;

                answer.onReady = waiter -> onReady;
                answer.connection = connection;
                answer.exception = exception;

                actions.answers.push_back( std::move( answer ) );
            }

            /**
             * @brief Answers a waiter which is over: its deadline has passed, or its request was cancelled
             */

            bool answerIfOver(
                SAA_in          const ConnectionKey&                            key,
                SAA_in          const waiter_ptr_t&                             waiter,
                SAA_in          const time::ptime&                              timeNow,
                SAA_inout       Actions&                                        actions
                )
            {
                if( ! waiter -> deadline.is_special() && timeNow >= waiter -> deadline )
                {
                    answerWaiter( actions, waiter, nullptr, makeTimeoutException( key ) );

                    ++m_stats.requestTimeouts.lvalue();
                    ++m_stats.failures.lvalue();

                    return true;
                }

                if( waiter -> controlToken && waiter -> controlToken -> isCanceled() )
                {
                    answerWaiter( actions, waiter, nullptr, makeCanceledException( key ) );

                    return true;
                }

                return false;
            }

            /**
             * @brief Answers every waiter which is over, wherever it stands in the queue
             *
             * At most once in the shortest interval of the maintenance tick: each acquire( ) and each
             * release is a pass, so the cost of a request would grow with the length of the queue
             * otherwise. examineKey( ) looks at each waiter as well when that comes to the head
             */

            void answerWaitersWhichAreOver(
                SAA_in          const ConnectionKey&                            key,
                SAA_inout       KeyState&                                       ks,
                SAA_in          const time::ptime&                              timeNow,
                SAA_inout       Actions&                                        actions
                )
            {
                /*
                 * A clock which was set back does not count as "just now"
                 */

                const bool isJustLookedThrough =
                    ! ks.lookedThroughAt.is_special() &&
                    timeNow >= ks.lookedThroughAt &&
                    timeNow - ks.lookedThroughAt < time::milliseconds(
                        static_cast< long >(
                            ConnectionPoolPolicy::MIN_MAINTENANCE_INTERVAL_IN_MILLISECONDS
                            )
                        );

                if( isJustLookedThrough )
                {
                    return;
                }

                ks.lookedThroughAt = timeNow;

                std::size_t kept = 0U;

                for( std::size_t i = 0U; i < ks.waiters.size(); ++i )
                {
                    if( answerIfOver( key, ks.waiters[ i ], timeNow, actions ) )
                    {
                        continue;
                    }

                    if( kept != i )
                    {
                        ks.waiters[ kept ].swap( ks.waiters[ i ] );
                    }

                    ++kept;
                }

                ks.waiters.resize( kept );
            }

            /**
             * @brief The whole of the pool's decision making, for one key
             */

            void examineKey(
                SAA_in          const ConnectionKey&                            key,
                SAA_inout       KeyState&                                       ks,
                SAA_inout       Actions&                                        actions
                )
            {
                const auto timeNow = now();

                answerWaitersWhichAreOver( key, ks, timeNow, actions );

                std::exception_ptr failure;
                bool hasFailedAttempt = false;

                for( auto it = ks.connections.begin(); it != ks.connections.end(); )
                {
                    const auto& entry = *it;

                    if( refreshEntry( entry, timeNow, actions, failure ) )
                    {
                        hasFailedAttempt = true;
                    }

                    if( entry -> isRetired && 0U == entry -> slotsInUse )
                    {
                        forgetConnection( entry, actions );

                        if( m_totalConnections )
                        {
                            --m_totalConnections.lvalue();
                        }

                        it = ks.connections.erase( it );

                        continue;
                    }

                    ++it;
                }

                bool hasLiveConnection = false;

                for( const auto& entry : ks.connections )
                {
                    if( ! entry -> isRetired )
                    {
                        hasLiveConnection = true;

                        break;
                    }
                }

                if( hasFailedAttempt && ! hasLiveConnection )
                {
                    /*
                     * THE HALF OF THE RETRY THE POOL OWNS END TO END. These requests never left
                     * the pool - they were queued behind a connection which failed before it could
                     * carry anything, which is the third limb of design 5.4's "provably
                     * unprocessed": not a byte of them was written. So the pool counts their
                     * attempts itself and replays them on a fresh connection, up to the bound of
                     * design 4.6, after which they fail with the LAST error rather than with an
                     * invented one.
                     *
                     * ONLY WHEN NOTHING IS LEFT TO SERVE THEM. A key which may hold six HTTP/1.1
                     * connections loses them one at a time, and a waiter must not spend an attempt
                     * on a failure which did not actually leave it stuck - it is still queued, and
                     * what it is queued behind is the connection that is still there
                     */

                    for( auto it = ks.waiters.begin(); it != ks.waiters.end(); ++it )
                    {
                        ++( *it ) -> attempts.lvalue();

                        ( *it ) -> lastError = failure;
                    }

                    ++m_stats.establishmentRetries.lvalue();
                }
                else if( hasFailedAttempt )
                {
                    ks.isStartHeld = true;
                }

                while( ! ks.waiters.empty() )
                {
                    const auto waiter = ks.waiters.front();

                    if( answerIfOver( key, waiter, timeNow, actions ) )
                    {
                        ks.waiters.pop_front();

                        continue;
                    }

                    if( waiter -> attempts > m_policy.maxRetriesPerRequest )
                    {
                        /*
                         * All who waited for the connection have the same last error, and each request
                         * fails with the exception which it gets from here
                         */

                        answerWaiter(
                            actions,
                            waiter,
                            nullptr,
                            waiter -> lastError ?
                                OwnFailure::copyOf( waiter -> lastError ) :
                                makeException< UnexpectedException >(
                                    resolveMessage(
                                        BL_MSG()
                                            << "No connection to '"
                                            << key.host
                                            << ":"
                                            << key.port.value()
                                            << "' could be established"
                                        )
                                    )
                            );

                        ks.waiters.pop_front();

                        ++m_stats.failures.lvalue();

                        continue;
                    }

                    const auto entry = findDispatchable( ks, *waiter );

                    if( entry )
                    {
                        ++entry -> slotsInUse.lvalue();
                        ++m_stats.dispatched.lvalue();

                        answerWaiter( actions, waiter, entry -> current(), nullptr );

                        ks.waiters.pop_front();

                        continue;
                    }

                    if(
                        needsConnection( ks ) &&
                        ( hasRoomForConnection() || evictIdleConnection( timeNow, actions ) )
                        )
                    {
                        actions.starts.push_back( insertPlaceholder( key, ks ) );

                        /*
                         * The waiter STAYS queued - it is now queued behind the placeholder, which
                         * is the point of the placeholder
                         */
                    }

                    /*
                     * FIFO ( design 5.4 ): a waiter which cannot be served blocks the ones behind
                     * it. Serving a later one first would be a request overtaking an older one
                     * because its body happened to be replayable
                     */

                    break;
                }

                if( ! ks.waiters.empty() )
                {
                    actions.armMaintenance = true;
                }
                else
                {
                    for( const auto& entry : ks.connections )
                    {
                        if( ! entry -> isReady && ! entry -> isRetired )
                        {
                            actions.armMaintenance = true;

                            break;
                        }
                    }
                }
            }

            void examineAll( SAA_inout Actions& actions )
            {
                for( auto it = m_keys.begin(); it != m_keys.end(); )
                {
                    examineKey( it -> first, it -> second, actions );

                    if( it -> second.connections.empty() && it -> second.waiters.empty() )
                    {
                        it = m_keys.erase( it );

                        continue;
                    }

                    ++it;
                }

                if( actions.armMaintenance && ! m_isMaintenanceArmed )
                {
                    m_isMaintenanceArmed = true;

                    /*
                     * ARMING FROM IDLE STARTS AT THE MINIMUM AGAIN. The interval is the backoff
                     * of the tick which just stopped, up to the maximum, and a pool which has once
                     * idled with something to watch would otherwise begin its NEXT establishment a
                     * quarter of a second late - which is the first dispatch after Ready
                     */

                    m_maintenanceIntervalMs =
                        ConnectionPoolPolicy::MIN_MAINTENANCE_INTERVAL_IN_MILLISECONDS;
                }
                else
                {
                    /*
                     * Either there is nothing to watch, or a tick is already pending - and a
                     * pending tick keeps the flag true for its whole run, so this is the only
                     * thread which can be about to arm the timer
                     */

                    actions.armMaintenance = false;
                }
            }

            /*************************************************************************************
             * Everything below runs OUTSIDE the pool lock
             */

            static void deliver(
                SAA_in          const on_ready_callback_t&                      onReady,
                SAA_in_opt      const om::ObjPtrCopyable< ClientConnection >&   connection,
                SAA_in_opt      const std::exception_ptr&                       exception
                ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                onReady( connection, exception );

                BL_NOEXCEPT_END()
            }

            void post( SAA_in Answer&& answer ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                /*
                 * "acquire( ) never returns a connection: it posts one" - the contract says so and
                 * says why: a pool which answered inline would be calling into the request task
                 * from inside acquire( ), which is where the caller's own lock may still be held
                 */

                ThreadPoolDefault::getDefault( ThreadPoolId::GeneralPurpose )
                    -> aioService().post(
                        cpp::bind(
                            &this_type::deliver,
                            answer.onReady,
                            answer.connection,
                            answer.exception
                            )
                        );

                BL_NOEXCEPT_END()
            }

            void runActions( SAA_inout Actions& actions ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                /*
                 * The driver goes onto the queue BEFORE anyone is told about it, so a request task
                 * which submits the moment it is answered submits to a connection which is running
                 */

                for( const auto& task : actions.schedules )
                {
                    m_eqConnections -> push_back( om::ObjPtrCopyable< tasks::Task >( task ) );
                }

                for( auto& answer : actions.answers )
                {
                    post( std::move( answer ) );
                }

                /*
                 * A REASON GOES AHEAD OF ITS CANCEL, so that the task holds it by the time the
                 * cancel ends it
                 */

                for( const auto& reason : actions.reasons )
                {
                    reason.cancelReason( reason.reason );
                }

                for( const auto& task : actions.cancels )
                {
                    task -> requestCancel();
                }

                if( actions.armMaintenance )
                {
                    armMaintenance();
                }

                for( const auto& entry : actions.starts )
                {
                    startConnection( entry );
                }

                BL_NOEXCEPT_END()
            }

            /**
             * @brief Builds the connection the placeholder stands for - outside the lock ( L4 )
             */

            void startConnection( SAA_in const entry_ptr_t& entry ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                ConnectionAttempt attempt;
                std::exception_ptr failure;

                try
                {
                    attempt = m_factory( entry -> key, m_policy );

                    BL_CHK_T(
                        false,
                        nullptr != attempt.task,
                        UnexpectedException(),
                        BL_MSG()
                            << "A client connection factory created no connection task"
                        );
                }
                catch( std::exception& e )
                {
                    /*
                     * Logged as well, because no request may be told: one which another connection can
                     * serve goes on waiting
                     */

                    failure = std::current_exception();

                    BL_LOG_MULTILINE(
                        Logging::debug(),
                        BL_MSG()
                            << "A connection to '"
                            << entry -> key.host
                            << ":"
                            << entry -> key.port.value()
                            << "' could not be started:\n"
                            << eh::diagnostic_information( e )
                        );
                }

                Actions actions;

                {
                    BL_MUTEX_GUARD( m_lock );

                    if( m_isDisposed || entry -> isRetired )
                    {
                        /*
                         * The pool has let go of the entry while the factory was at work: it was
                         * disposed, or a tick has found the establishment to take too long, which has
                         * reported that failure as well
                         */

                        chkCancelTask( attempt.task, actions );
                    }
                    else
                    {
                        if( ! failure && isEstablishmentOver( *entry, now() ) )
                        {
                            /*
                             * No tick has looked yet, but the time is over just the same, whatever
                             * the connection says of itself
                             */

                            failure = makeTimeoutException( entry -> key );

                            ++m_stats.establishmentTimeouts.lvalue();
                            ++m_stats.connectionsRetired.lvalue();

                            logAbandoned( entry -> key );
                        }

                        if( failure )
                        {
                            /*
                             * A failed attempt like any other: the examine below decides who is
                             * charged for it
                             */

                            entry -> isRetired = true;
                            entry -> hasUnreportedFailure = true;
                            entry -> startFailure = failure;

                            m_keys[ entry -> key ].isStartHeld = true;

                            chkCancelTask( attempt.task, actions );
                        }
                        else
                        {
                            entry -> attempt = attempt;

                            entry -> taskConnection = om::ObjPtrCopyable< ClientConnection >(
                                om::tryQI< ClientConnection >( attempt.task )
                                );

                            entry -> limitSource = om::ObjPtrCopyable< ConnectionStreamLimitSource >(
                                om::tryQI< ConnectionStreamLimitSource >( attempt.task )
                                );

                            if( entry -> taskConnection )
                            {
                                m_byConnection[ entry -> taskConnection.get() ] = entry;
                            }
                        }

                        examineAll( actions );

                        if( ! entry -> isRetired )
                        {
                            /*
                             * BEHIND THE EXAMINE, which may have given the connection up at its first
                             * look: runActions( ) schedules before it cancels, and one which is not
                             * wanted is never started
                             */

                            actions.schedules.push_back( entry -> attempt.task );
                        }
                    }
                }

                runActions( actions );

                BL_NOEXCEPT_END()
            }

            void armMaintenance() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                /*
                 * H03b - THE TIMER'S OWN LEAF LOCK, because this runs outside m_lock and so does
                 * the cancel in disposeInternal( ). See m_timerLock for why it is a lock of its
                 * own and not the pool's, and why the h2 driver's post-to-the-strand fix is not
                 * available here
                 */

                BL_MUTEX_GUARD( m_timerLock );

                if( m_isTimerDisposed )
                {
                    return;
                }

                m_maintenanceTimer -> expires_from_now(
                    time::milliseconds( m_maintenanceIntervalMs.value() )
                    );

                m_maintenanceTimer -> async_wait(
                    cpp::bind(
                        &this_type::onMaintenance,
                        self_ref_t::acquireRef( this ),
                        asio::placeholders::error
                        )
                    );

                BL_NOEXCEPT_END()
            }

            /**
             * @brief The tick - the only thing which LOOKS at what nothing reports
             */

            void onMaintenance( SAA_in const eh::error_code& ec ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                /*
                 * Another code ends the process, on purpose - see isTimerExpired( )
                 */

                if( ! tasks::isTimerExpired( ec ) )
                {
                    /*
                     * Cancelled, which is what dispose( ) does to it. The flag stays true and
                     * nothing re-arms, which is what dispose( ) wants
                     */

                    return;
                }

                Actions actions;

                {
                    BL_MUTEX_GUARD( m_lock );

                    if( m_isDisposed )
                    {
                        m_isMaintenanceArmed = false;

                        return;
                    }

                    for( auto& pair : m_keys )
                    {
                        pair.second.isStartHeld = false;
                    }

                    /*
                     * The flag is held true for the whole run, so no other thread can decide to
                     * arm the timer while this handler is deciding whether to re-arm it
                     */

                    examineAll( actions );

                    if( actions.empty() )
                    {
                        const auto doubled = m_maintenanceIntervalMs * 2L;

                        m_maintenanceIntervalMs = std::min< long >(
                            doubled,
                            ConnectionPoolPolicy::MAX_MAINTENANCE_INTERVAL_IN_MILLISECONDS
                            );
                    }
                    else
                    {
                        m_maintenanceIntervalMs =
                            ConnectionPoolPolicy::MIN_MAINTENANCE_INTERVAL_IN_MILLISECONDS;
                    }

                    if( hasWorkToWatch() )
                    {
                        actions.armMaintenance = true;
                    }
                    else
                    {
                        m_isMaintenanceArmed = false;

                        actions.armMaintenance = false;
                    }
                }

                runActions( actions );

                BL_NOEXCEPT_END()
            }

            bool hasWorkToWatch() const NOEXCEPT
            {
                for( const auto& pair : m_keys )
                {
                    if( ! pair.second.waiters.empty() )
                    {
                        return true;
                    }

                    for( const auto& entry : pair.second.connections )
                    {
                        if( ! entry -> isReady && ! entry -> isRetired )
                        {
                            return true;
                        }
                    }
                }

                return false;
            }

            /**
             * @brief The disposal of design 5.4
             *
             * FROM THE DESTRUCTOR IT ANSWERS NOBODY, and that is not a shortcut. A request which is
             * waiting holds the pool it is waiting on - that is what an om::ObjPtr is for - so a
             * pool which is being destroyed has no waiter anyone is still listening for, and the
             * queue it is dropping belongs to callers which are already gone. Posting there would
             * be worse than useless: the destructor of the last reference can run during process
             * teardown, when the thread pool it would post to has already been disposed, and
             * asking a disposed thread pool for its io_service is fatal rather than an error
             */

            void disposeInternal( SAA_in const bool isFromDestructor = false ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                std::vector< Answer > answers;
                std::vector< om::ObjPtrCopyable< tasks::Task > > tasks;

                {
                    BL_MUTEX_GUARD( m_lock );

                    if( m_isDisposed )
                    {
                        return;
                    }

                    m_isDisposed = true;

                    /*
                     * Design 5.4's disposal: the queued requests are FAILED with operation_aborted
                     * rather than left waiting for a connection which is never coming
                     */

                    for( auto& pair : m_keys )
                    {
                        if( isFromDestructor )
                        {
                            if( ! pair.second.waiters.empty() )
                            {
                                BL_LOG(
                                    Logging::warning(),
                                    BL_MSG()
                                        << "A connection pool was destroyed without being disposed, "
                                        << "dropping "
                                        << pair.second.waiters.size()
                                        << " request(s) queued for '"
                                        << pair.first.host
                                        << "'"
                                    );
                            }
                        }
                        else
                        {
                            for( const auto& waiter : pair.second.waiters )
                            {
                                Answer answer;

                                answer.onReady = waiter -> onReady;
                                answer.exception = makeDisposedException();

                                answers.push_back( std::move( answer ) );
                            }
                        }

                        pair.second.waiters.clear();

                        for( const auto& entry : pair.second.connections )
                        {
                            if( entry -> attempt.task )
                            {
                                tasks.push_back( entry -> attempt.task );
                            }

                            if( entry -> driverConnection )
                            {
                                auto driverTask = om::tryQI< tasks::Task >( entry -> driverConnection );

                                if( driverTask )
                                {
                                    tasks.push_back(
                                        om::ObjPtrCopyable< tasks::Task >( driverTask )
                                        );
                                }
                            }
                        }

                        pair.second.connections.clear();
                    }

                    m_keys.clear();
                    m_byConnection.clear();

                    m_totalConnections = 0U;
                }

                for( auto& answer : answers )
                {
                    post( std::move( answer ) );
                }

                {
                    /*
                     * H03b - UNDER THE TIMER'S OWN LOCK, and the flag is what makes disposal
                     * FINAL. A lost cancel would leave the timer armed; when it fired,
                     * onMaintenance( ) would take m_lock, see m_isDisposed and return, so the
                     * cost was bounded at one interval of delayed destruction rather than a
                     * crash - but the concurrent access itself is real UB, and the flag closes
                     * the separate hole of a batch collected before this sweep arming the timer
                     * after it
                     */

                    BL_MUTEX_GUARD( m_timerLock );

                    m_isTimerDisposed = true;

                    eh::error_code ec;

                    m_maintenanceTimer -> cancel( ec );
                }

                /*
                 * The connection queue is flushed the way TcpServerBase flushes its own: cancel
                 * everything, and take the queue's own join - which happens HERE rather than at a
                 * reset( ), for the reason below. A connection which is cancelled sends no GOAWAY
                 * - a request cancel does not end an
                 * h2 connection but a TASK cancel does, and there is no public door on a driver
                 * for "say GOAWAY and close" ( closeGracefully( ) is the driver's own, taken from
                 * its idle timer, its drained GOAWAY and its last stream ). What the pool does
                 * have is the idle lifetime it configures, which is the graceful path for an
                 * ordinary connection; disposal is the abrupt one, and it says so
                 */

                for( const auto& task : tasks )
                {
                    task -> requestCancel();
                }

                /*
                 * FLUSHED WITH THE WAIT, AND THE MEMBER IS NEVER RESET. runActions( )
                 * dereferences m_eqConnections OUTSIDE the pool lock - it must, since pushing a
                 * task to the queue under the lock is what rule L2 forbids - so resetting a
                 * non-atomic ObjPtr here raced every batch already collected and not yet
                 * executed: a null dereference, or a use-after-free of the pointer that batch
                 * had read. Not resetting removes the race BY CONSTRUCTION rather than by
                 * protocol - the member is then written once, in the constructor, and the queue
                 * is disposed by its own ObjPtrDisposable when the pool is destroyed, which is
                 * the path a never-disposed pool already takes.
                 *
                 * The join is not new and not moved: forceFlushNoThrow( true ) and the dispose( )
                 * this used to reach through reset( ) pass flag-for-flag identical arguments to
                 * flushInternal( ) - wait, discardPending, nothrowIfFailed, discardReady and
                 * cancelExecuting, all true - so the same wait happens at the same point, with
                 * the queue's observer proxy still connected through it.
                 *
                 * WHAT IT DOES NOT BUY: a push landing during the wait is accepted rather than
                 * refused, since flushInternal( )'s predicate releases the queue lock and the
                 * cancel sweep has already run - so disposal can block on an orphan's own idle
                 * lifetime. That window is pre-existing ( today's reset( ) reaches the same wait ).
                 *
                 * AND NO ADMISSION PROTOCOL CLOSES IT, WHICH THIS SENTENCE USED TO PROMISE. It read
                 * "and is closed by the admission protocol of S6R.3, with H04a"; the S6R.3 design
                 * answers the question that promise assumed, and answers it narrower ( §4.2 ).
                 * H04a is a READ-SIDE fix in refreshEntry( ) - an acquire on the publishing store
                 * of the task which writes the driver pointer - while this residual needs an
                 * admission gate WITH A DRAIN: admit under the pool lock, release it, push, and
                 * have this function wait for admissions in flight before it flushes. The two
                 * share the adoption site and nothing else, and the drain is not two lines beside
                 * a read gate. A disposed gate under the pool lock alone narrows the window
                 * without closing it, since the batch is collected before it is executed; and the
                 * check cannot simply move to the push, because m_isDisposed is a
                 * ScalarTypeIniter< bool > whose read outside the lock is itself a race, while
                 * taking the pool lock around the queue push would order pool lock -> queue lock,
                 * which is the edge rule L4 forbids. So the window stands, and closing it is a
                 * change to this disposal protocol which nothing has taken.
                 *
                 * WHAT KEEPS IT SHORT is that the sweep above asks the adopted drivers to cancel too,
                 * and not only the tasks which built them. A driver which is pushed during the wait
                 * then refuses its own schedule - TaskBase::scheduleNothrow( ) throws
                 * operation_aborted for a task already cancel-requested - and completes at once, where
                 * it would idle its full lifetime otherwise
                 */

                if( m_eqConnections )
                {
                    m_eqConnections -> forceFlushNoThrow( true /* wait */ );
                }

                BL_NOEXCEPT_END()
            }

        public:

            /*************************************************************************************
             * httpclient::ConnectionPool
             */

            virtual void acquire(
                SAA_in          const ConnectionKey&                            key,
                SAA_in          const ClientRequest&                            request,
                SAA_in          on_ready_callback_t&&                           onReady,
                SAA_in_opt      const om::ObjPtrCopyable< tasks::TaskControlToken >& controlToken = nullptr
                ) OVERRIDE
            {
                BL_CHK_T(
                    false,
                    !! onReady,
                    ArgumentException(),
                    BL_MSG()
                        << "A connection cannot be acquired without a callback to answer"
                    );

                auto waiter = std::make_shared< Waiter >();

                waiter -> onReady = BL_PARAM_FWD( onReady );
                waiter -> controlToken = controlToken;
                waiter -> isReplayable = request.isReplayable();

                /*
                 * The default is for a request which says nothing, as it is for the request task's own
                 * timer. One which asks for no timeout, by a duration of zero or less, waits as long as
                 * it takes
                 */

                const auto& timeout = request.totalTimeout().is_special() ?
                    m_policy.requestTimeout : request.totalTimeout();

                if( isEnabled( timeout ) )
                {
                    waiter -> deadline = now() + timeout;
                }

                Actions actions;

                {
                    BL_MUTEX_GUARD( m_lock );

                    if( m_isDisposed )
                    {
                        Answer answer;

                        answer.onReady = waiter -> onReady;
                        answer.exception = makeDisposedException();

                        actions.answers.push_back( std::move( answer ) );
                    }
                    else
                    {
                        m_keys[ key ].waiters.push_back( waiter );

                        examineAll( actions );
                    }
                }

                runActions( actions );
            }

            virtual void releaseStream(
                SAA_in          const om::ObjPtr< ClientConnection >&           connection,
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const RequestOutcome                            outcome
                ) NOEXCEPT OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                Actions actions;

                {
                    BL_MUTEX_GUARD( m_lock );

                    const auto it = connection ?
                        m_byConnection.find( connection.get() ) : m_byConnection.end();

                    if( it != m_byConnection.end() )
                    {
                        const auto entry = it -> second;

                        if( entry -> slotsInUse )
                        {
                            --entry -> slotsInUse.lvalue();
                        }

                        markUsed( entry );

                        ++m_stats.released.lvalue();

                        if( RequestOutcome::Completed == outcome )
                        {
                            entry -> hasServed = true;
                        }
                        else if(
                            RequestOutcome::ConnectionUnusable == outcome &&
                            ! isFallenBackTask( *entry, connection )
                            )
                        {
                            if( ! entry -> isRetired )
                            {
                                entry -> isRetired = true;

                                ++m_stats.connectionsRetired.lvalue();

                                /*
                                 * A NEVER-USABLE ENTRY RETIRED HERE IS A FAILED ATTEMPT, and this is
                                 * the arm which retires it, so it is this arm's to report - once
                                 * per entry, by the arm which retires it, the rule refreshEntry( )'s
                                 * arms follow. Each of them finds the entry retired from here on and
                                 * reports nothing, so the waiters queued behind it were never charged
                                 * ( owed-list row I10 ). "Never usable" is the Closed arm's rule and
                                 * its two witnesses: an entry which was seen Ready, or on which a
                                 * response completed, was no failed attempt. The report is made by
                                 * the examine below, which is where waiters are charged
                                 */

                                if( ! entry -> isReady && ! entry -> hasServed )
                                {
                                    entry -> hasUnreportedFailure = true;
                                }
                            }
                        }

                        BL_LOG(
                            Logging::trace(),
                            BL_MSG()
                                << "The pool took back stream "
                                << handle
                                << " on a connection to '"
                                << entry -> key.host
                                << ":"
                                << entry -> key.port.value()
                                << "'"
                            );
                    }

                    examineAll( actions );
                }

                runActions( actions );

                BL_NOEXCEPT_END()
            }

            /*************************************************************************************
             * om::Disposable
             */

            virtual void dispose() OVERRIDE
            {
                disposeInternal( false /* isFromDestructor */ );
            }

            /*************************************************************************************
             * What a case can ask
             */

            auto stats() const NOEXCEPT -> Stats
            {
                BL_MUTEX_GUARD( m_lock );

                return m_stats;
            }

            std::size_t connectionCount() const NOEXCEPT
            {
                BL_MUTEX_GUARD( m_lock );

                return m_totalConnections;
            }

            std::size_t waiterCount() const NOEXCEPT
            {
                BL_MUTEX_GUARD( m_lock );

                std::size_t count = 0U;

                for( const auto& pair : m_keys )
                {
                    count += pair.second.waiters.size();
                }

                return count;
            }

            std::size_t slotsInUse( SAA_in const om::ObjPtr< ClientConnection >& connection ) const NOEXCEPT
            {
                BL_MUTEX_GUARD( m_lock );

                const auto it = connection ?
                    m_byConnection.find( connection.get() ) : m_byConnection.end();

                return it == m_byConnection.end() ? 0U : it -> second -> slotsInUse.value();
            }

            /**
             * @brief What the pool believes this connection can carry, and nothing about how it
             * came to believe it - which is what a case should be asserting
             */

            std::size_t dispatchCapacity( SAA_in const om::ObjPtr< ClientConnection >& connection ) const NOEXCEPT
            {
                BL_MUTEX_GUARD( m_lock );

                const auto it = connection ?
                    m_byConnection.find( connection.get() ) : m_byConnection.end();

                return it == m_byConnection.end() ? 0U : capacityOf( *it -> second );
            }

            auto policy() const NOEXCEPT -> const ConnectionPoolPolicy&
            {
                return m_policy;
            }
        };

        typedef om::ObjectImpl< ConnectionPoolImplT<> >                         ConnectionPoolImpl;

    } // httpclient

} // bl

#endif /* __BL_HTTPCLIENT_CONNECTIONPOOL_H_ */
