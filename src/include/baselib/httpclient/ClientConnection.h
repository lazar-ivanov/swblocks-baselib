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

#ifndef __BL_HTTPCLIENT_CLIENTCONNECTION_H_
#define __BL_HTTPCLIENT_CLIENTCONNECTION_H_

#include <baselib/httpclient/ClientTypes.h>

#include <baselib/http/HeaderList.h>

#include <baselib/tasks/TaskControlToken.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <vector>

BL_IID_DECLARE( ClientStreamEventSink, "f2642719-a67a-42c5-8b26-7385bcfa9979" )
BL_IID_DECLARE( ClientConnection, "075efa1e-c818-480a-9698-59abb3b6501c" )
BL_IID_DECLARE( ConnectionOpeningSource, "5243223e-aaff-4e5a-9f1c-b075e5f3caac" )
BL_IID_DECLARE( ConnectionStreamLimitSource, "4789a236-bd4f-4243-a27c-245adcb440d0" )
BL_IID_DECLARE( ConnectionPool, "60c0d216-2279-4246-aa9c-04dbbdaa08c9" )

namespace bl
{
    namespace httpclient
    {
        /*
         * The role interfaces of the client's I/O shell - notes/plans/http2-design.md 5.2 and 5.4,
         * and the work order of slice S2.6
         *
         * The decoupling statement at the top of ClientTypes.h governs this file too, and this is
         * where it does the most work: a ClientConnection is implemented by the HTTP/2 connection
         * task, which owns an http2::Session, AND by the HTTP/1.1 connection task, which has no
         * Session at all. Not one signature below could name a Session type and still be
         * implementable by both
         *
         * EVERY CALL ON ClientConnection IS ASYNCHRONOUS (design 5.2 rule L3). An implementation
         * posts to its own strand and returns; none of them may block, and none may call the
         * caller back before returning. The event sink is fed from the request's mailbox by a
         * posted drain, never from inside one of these calls and never under the connection's
         * lock (rules L2 and L4). That is a deadlock-avoidance rule with a worked example in
         * design 5.2, not a style preference
         */

        /**
         * @brief The handle a connection gives back for one submitted request
         *
         * Opaque to everything above the driver. It is NOT an HTTP/2 stream id: an HTTP/1.1
         * connection has no stream ids and still has to hand back something the request task can
         * name itself with, and an h2 driver is free to make it an id or an index into its own
         * stream table. Treating it as a protocol value is exactly the coupling this contract
         * exists to prevent
         */

        typedef std::uint64_t                                                   stream_handle_t;

        /**
         * @brief The lifecycle of a connection, as the pool sees it (design 5.4)
         */

        enum class ConnectionState : std::uint8_t
        {
            /**
             * A placeholder the pool inserted before the connection task was created, so that
             * concurrent requests for one key queue behind it instead of each opening a connection
             */

            Connecting,

            /**
             * Usable; freeStreamSlots() decides whether it can take another request now
             */

            Ready,

            /**
             * GOAWAY received, or a graceful close started. In-flight streams finish; nothing new
             * is dispatched to it
             */

            Draining,

            /**
             * Finished. Nothing is in flight and nothing may be submitted
             */

            Closed,
        };

        /**
         * @brief How one request ended, as told to the pool when its slot is released
         *
         * The pool needs this and not the status code: what it decides is whether the connection
         * is still reusable and whether a waiter may have the slot
         */

        enum class RequestOutcome : std::uint8_t
        {
            /**
             * The response was fully received and the connection is reusable
             */

            Completed,

            /**
             * The request failed but the connection itself is intact - a stream error
             */

            Failed,

            /**
             * The request failed and the connection cannot be used again
             */

            ConnectionUnusable,
        };

        /**
         * @brief The stream events a driver delivers to one request (design 5.2 rule L3)
         *
         * Implemented by the request task; fed through that task's mailbox, which is what makes
         * the order below a guarantee rather than a hope - posting two handlers to a
         * multi-threaded io_service does not order them
         *
         * The order is: zero or more onHeaders( ..., isInterim = true ), then exactly one
         * onHeaders( ..., isInterim = false ), then zero or more onData( ... ), then at most one
         * onTrailers( ... ), then exactly one onClosed( ... ). onClosed( ... ) arrives even when
         * the stream failed before any header, and it is always the last event. Where the driver
         * knows why the stream failed, one onFailure( ... ) comes right before it
         *
         * onBodyWanted( ... ) is NOT a step in that order. It belongs to the request body rather
         * than to the response and interleaves freely with everything above it; the order it is
         * bound by is only that it never follows onClosed( ... ). Its own comment says why it
         * exists and what answers it
         */

        class ClientStreamEventSink : public om::Object
        {
            BL_DECLARE_INTERFACE( ClientStreamEventSink )

        public:

            /**
             * @brief The connection has room to send more of this stream's request body
             *
             * THE UPLOAD SIDE OF THE PULL, added in S5.1 to close a gap S4.2 found and left. The
             * session engine has always pulled - http2::Session::bodyBytesWanted( ... ) is a hard
             * contract and handing it more than it asks for is a BL_CHK - but the driver had no
             * way to ask the layer ABOVE for more, so whatever provideBody( ... ) handed over sat
             * in the driver until the windows took it. With no such event a request task holding a
             * BodySource has exactly two possible behaviours: hand the whole source over, which
             * buffers the entire upload inside the driver and is worse than not streaming at all,
             * or hand over a bounded amount and then stall, because nothing else on this interface
             * reports stream progress upwards. The second is not an implementation, so the
             * contract as first published FORCED the first - and design 5.3's "an upload never
             * buffers ahead of the peer" was true of the engine and false of the shell
             *
             * OUTSIDE THE RESPONSE ORDERING ABOVE, and deliberately so. It is not a fourth step in
             * that sequence: it concerns the REQUEST body, it may arrive before any header, between
             * header blocks, or interleaved with onData( ... ), and a consumer must not read the
             * ordering guarantee as saying anything about it. The one thing it is ordered against
             * is the end of the stream - it never arrives after onClosed( ... )
             *
             * FIRED ONLY FOR A STREAM SUBMITTED WITH A BodySource. A request with no body, or with
             * a buffered one, has its body in hand at submit( ... ) and is never pulled
             *
             * ONE EVENT IS ANSWERED BY EXACTLY ONE provideBody( ... ), and the driver does not ask
             * again until it has been answered. That is what bounds the buffering: at most one
             * outstanding chunk per stream. 'bytes' is the room available when the event was
             * raised and the answer should not exceed it - a larger one is accepted, and held, but
             * it is the caller re-creating the very problem this event exists to remove
             *
             * A SOURCE WHICH HAS NOTHING RIGHT NOW ANSWERS WITH A NULL BLOCK AND endStream FALSE.
             * That is a legal answer - BodyReadResult exists to distinguish "produced nothing" from
             * "finished" - and the driver re-raises the event when its room next grows. It is also
             * where this contract stops: BodySource::read( ... ) is synchronous and has no
             * readiness signal, so on a connection with no other traffic there is no next growth
             * and such a source stalls. Closing that needs a readiness event on BodySource itself,
             * which is a ClientTypes.h change and therefore a negotiated one; it is recorded in
             * notes/plans/issues/body-source-readiness-deferral.md rather than left implicit
             */

            virtual void onBodyWanted(
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const std::size_t                               bytes
                ) = 0;

            /**
             * @brief A response header block, and the status of the response it belongs to
             *
             * 'status' is the response status code - the three-digit ':status' pseudo-header for
             * HTTP/2 and the status-line code for HTTP/1.1. It is a PARAMETER and not a field of
             * 'headers' because http::HeaderList cannot hold ':status': a colon is not a token
             * character, so the list refuses that name by design (S1.2), and the session engine
             * strips the pseudo-headers when it validates a decoded block in any case. Without it
             * ClientResponse::status() has nothing to be filled from, which is how this contract
             * was first published and what the L2 review found
             *
             * EVERY header block carries its OWN status, interim ones included: a 103 Early Hints
             * block arrives as onHeaders( handle, 103, hints, true ) and the response that follows
             * as onHeaders( handle, 200, headers, false ). The consumer takes the status of the
             * final block as the response's; an interim status is that interim response's own and
             * never overwrites it
             *
             * 'isInterim' marks a 1xx response other than 101 (RFC 9110 section 15.2), which is
             * followed by a further header block rather than by the body. It stays although the
             * status makes it derivable - it is true exactly when 'status' is in [100, 199] and is
             * not 101 - because it states the STRUCTURAL fact the ordering guarantee above is
             * written in terms of, that another header block follows, and a consumer should not
             * have to re-derive that from a number. A driver states both, and the two must agree
             */

            virtual void onHeaders(
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const unsigned                                  status,
                SAA_in          http::HeaderList&&                              headers,
                SAA_in          const bool                                      isInterim
                ) = 0;

            /**
             * @brief Body bytes, between data -> offset1() and data -> size()
             *
             * The receiver credits flow control by calling ClientConnection::consumed( ... ) with
             * what it took; until it does, the window it was given is spent (design 5.3)
             */

            virtual void onData(
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const om::ObjPtr< data::DataBlock >&            data
                ) = 0;

            virtual void onTrailers(
                SAA_in          const stream_handle_t                           handle,
                SAA_in          http::HeaderList&&                              trailers
                ) = 0;

            /**
             * @brief Why the stream which is about to be closed failed: at most once, right before its onClosed( ... )
             *
             * It explains the code which onClosed( ... ) gives and takes nothing from it: the request is judged by
             * the code and by 'isRetryable' alone. Where a driver says nothing, the reason is the failure of the
             * connection's own task, if there is one, and the request task finds that by itself. The exception is this
             * request's alone, since it goes to another thread. An implementation need not take it
             */

            virtual void onFailure(
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const std::exception_ptr&                       cause
                ) NOEXCEPT
            {
                BL_UNUSED( handle );
                BL_UNUSED( cause );
            }

            /**
             * @brief The stream ended; a default constructed error code means it ended normally
             *
             * asio::error::operation_aborted is the code of a cancel, of this stream or of the whole
             * connection, and of nothing else: a caller knows its own cancel by it. What the server or the
             * network does has another one
             *
             * 'isRetryable' is the connection's answer to the "provably unprocessed" half of the
             * retry rule of design 5.4 - the stream id was above a GOAWAY's last-stream-id, or the
             * reset was REFUSED_STREAM, or nothing was written. It is NOT a judgement about the
             * body, which is the request's own (ClientRequest::isReplayable); a replay needs both
             */

            virtual void onClosed(
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const eh::error_code&                           errorCode,
                SAA_in          const bool                                      isRetryable
                ) NOEXCEPT = 0;
        };

        /**
         * @brief What a request task and the pool can ask of a connection, whatever it speaks
         *
         * Implemented by both drivers (design 5.5). Every call posts and returns
         */

        class ClientConnection : public om::Object
        {
            BL_DECLARE_INTERFACE( ClientConnection )

        public:

            enum : stream_handle_t
            {
                /**
                 * The handle value no submitted request ever has
                 */

                INVALID_STREAM_HANDLE               = 0U,
            };

            /**
             * @brief Submits a request and returns the handle its events will carry
             *
             * The handle is returned synchronously - the caller needs something to cancel with
             * before any event can arrive - but nothing is written synchronously. A connection
             * which cannot take the request returns INVALID_STREAM_HANDLE and delivers nothing
             *
             * A REQUEST WHICH IS AT FAULT IS A THROW, and delivers nothing: a method or a Host
             * field which no protocol may carry, the method CONNECT, a URL without a scheme or a
             * host, a TRACE with content or with a field for credentials, more than one length for a
             * streamed body (http::RequestFields), and a framing field the caller may not set, which
             * the driver does not honour - a caller's Transfer-Encoding, which the HTTP/1.1 driver
             * refuses and the HTTP/2 driver removes (CS-13). A request
             * which is well formed but which this connection cannot carry - a streamed body, on
             * the HTTP/1.1 driver - is refused instead, with INVALID_STREAM_HANDLE. The request
             * task reads a throw as the request's fault: it is not retried, and the connection
             * stays the pool's
             *
             * The sink is held for the life of the stream and released after onClosed( ... )
             */

            virtual stream_handle_t submit(
                SAA_in          const ClientRequest&                            request,
                SAA_in          const om::ObjPtr< ClientStreamEventSink >&      eventSink
                ) = 0;

            /**
             * @brief Cancels one stream; the connection itself stays up, but for an HTTP/1.1 one (design 5.7)
             *
             * The code says why, and only one is more than that: with eh::errc::timed_out the caller has
             * waited in vain, so the server may be gone. A connection which has heard nothing since looks
             * whether it is, and takes no request until it knows. One which has no way to look takes none
             * any more, and ends with its last stream
             */

            virtual void cancel(
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const eh::error_code&                           errorCode
                ) NOEXCEPT = 0;

            /**
             * @brief Reports bytes the request has consumed, which is what credits the stream's
             * flow control window (design 5.3)
             */

            virtual void consumed(
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const std::size_t                               bytes
                ) = 0;

            /**
             * @brief Hands the next chunk of a streaming request body to the driver
             *
             * 'endStream' marks the last chunk; a nullptr block with endStream true ends a body
             * which has no further bytes
             *
             * The driver keeps the block and does not copy it, so its content must not change any more
             * once it has been handed over
             */

            virtual void provideBody(
                SAA_in          const stream_handle_t                           handle,
                SAA_in_opt      const om::ObjPtr< data::DataBlock >&            data,
                SAA_in          const bool                                      endStream
                ) = 0;

            /**
             * @brief How many more requests this connection can take right now
             *
             * Bounded by the peer's SETTINGS_MAX_CONCURRENT_STREAMS, or by one in flight for
             * HTTP/1.1. Zero for a connection which is Connecting, Draining or Closed.
             *
             * AT MOST ONE UNTIL THE PEER HAS STATED ITS LIMIT, because until then nothing says that it
             * takes more than the one request which rides the preface. Which limit the peer has
             * stated is asked of ConnectionStreamLimitSource and never worked out from this number:
             * it is already lower by the requests which run, but not yet by those on their way to the
             * driver
             */

            virtual std::size_t freeStreamSlots() const NOEXCEPT = 0;

            virtual ConnectionState state() const NOEXCEPT = 0;

            /**
             * @brief What this connection speaks, and the ALPN identifier which settled it
             *
             * ONE QUERY AND NOT TWO, so that the protocol and the identifier cannot disagree -
             * NegotiatedProtocol's own note says why, and why an empty identifier is a statement
             * rather than a gap. It fills BOTH ClientResponse::protocol() and negotiatedAlpn()
             *
             * A REQUIREMENT ON EVERY IMPLEMENTATION: safe from any thread at any time, with no rule
             * about state( ) first. Unknown with no identifier until the protocol is settled - by
             * ALPN in the TLS handshake, or by configuration for cleartext - and then the settled
             * value. The object a returned reference names is never written afterwards, so a
             * reference taken while Unknown stays Unknown: a caller which wants a later value asks
             * again. A driver built after negotiation holds its value const; the HTTP/2 driver,
             * which IS the establishing task, publishes it (ClientConnectionTaskBase.h)
             */

            virtual const NegotiatedProtocol& negotiated() const NOEXCEPT = 0;
        };

        /**
         * @brief What a connection sent at its opening - captured only when its configuration
         * asks, and published once (notes/plans/issues/l7-g-fidelity-report-design.md 3.2)
         *
         * The connection is the one object which knows what went out: the ClientHello OpenSSL
         * wrote, the version and the cipher the handshake settled, and the bytes which opened
         * HTTP/2. A fidelity report states what was SENT, not what was asked for, and these are its
         * evidence. Nothing here is parsed; the impersonation layer reads it
         *
         * IMMUTABLE ONCE PUBLISHED. A connection builds one on its strand and hands it out only
         * through ConnectionOpeningSource::opening( ), after which nothing writes it
         *
         * THE HTTP/2 BYTES CARRY THE FIRST REQUEST'S HEADER BLOCK - its cookie, its credentials and
         * its URL, encoded. They are what a fingerprint of the opening reads, so they stop at the
         * frame which ends that block and never hold a request's body; and a caller above the
         * session is handed what is read from them, never the bytes themselves (the note, 3.7)
         */

        struct ConnectionOpening
        {
            enum : std::size_t
            {
                /**
                 * The most the HTTP/2 opening may take; one which grows past it keeps nothing. A
                 * browser's opening is a few kilobytes, and the fingerprint reader bounds the
                 * decoded first header block at the same 64 KB (http2/Fingerprint.h)
                 */

                MAX_HTTP2_OPENING_SIZE              = 64U * 1024U,
            };

            /**
             * @brief What the HTTP/2 opening's bytes are - and when there are none, why
             */

            enum class Http2Opening : std::uint8_t
            {
                /**
                 * There are none: the connection speaks HTTP/1.1
                 */

                NotSpoken,

                /**
                 * The client preface, then every frame up to and including the one which ends the
                 * first request's header block - over as many writes as that took
                 */

                Captured,

                /**
                 * There are none: the opening grew past MAX_HTTP2_OPENING_SIZE before that frame
                 */

                OverBound,
            };

            /*
             * The first ClientHello the stream wrote, the whole handshake message with its four
             * byte header - empty on cleartext, which has none - then the version and the cipher
             * the handshake settled, as OpenSSL names them
             */

            std::vector< unsigned char >                                        clientHello;
            std::string                                                         tlsVersion;
            std::string                                                         tlsCipher;

            cpp::ScalarTypeIniter< Http2Opening >                               http2State;
            std::vector< std::uint8_t >                                         http2Opening;

            /*
             * What the first request asked for as the weight of its HEADERS frame - ClientRequest::
             * http2HeadersWeight( ), with 0 for the profile's own. A later request on the connection can
             * have asked for another one, so only this says what the opening was meant to carry
             */

            cpp::ScalarTypeIniter< std::uint8_t >                               askedHeadersWeight;
        };

        /**
         * @brief A connection's record of its opening, asked for by query and not part of
         * ClientConnection
         *
         * A SECOND INTERFACE AND NOT A MEMBER OF ClientConnection, so that neither that interface
         * nor anything implementing it changes: a connection which does not implement this one is
         * asked with om::tryQI( ) and answers nothing, exactly as one which captured nothing does
         * (the L7-G note, 9's Q1). Both drivers implement it
         *
         * A REQUIREMENT ON EVERY IMPLEMENTATION: safe from any thread at any time. Null until the
         * record is published and the published record from then on - published the way
         * negotiated( ) is (ClientConnectionTaskBase.h), so a reader which sees a record sees the
         * whole of it
         */

        class ConnectionOpeningSource : public om::Object
        {
            BL_DECLARE_INTERFACE( ConnectionOpeningSource )

        public:

            virtual auto opening() const NOEXCEPT -> std::shared_ptr< const ConnectionOpening > = 0;
        };

        namespace detail
        {
            /**
             * @brief The opening's capture on a stream - only TLS has a ClientHello to capture
             *
             * Here and not beside ClientConnectionTaskBase.h's stream operations because both
             * drivers take the TLS half off a stream, and the HTTP/1.1 driver - handed its stream
             * on the fallback (ClientConnectionTaskBase.h, onProtocolNegotiated( )) - does not
             * include the establishing task
             */

            template
            <
                typename STREAM,
                bool ProtocolHandshakeNeeded = STREAM::isProtocolHandshakeNeeded
            >
            class ConnectionOpeningStreamOps;

            template
            <
                typename STREAM
            >
            class ConnectionOpeningStreamOps< STREAM, true >
            {
            public:

                /**
                 * @brief Arms the stream's capture of the ClientHello it is about to send - before
                 * the handshake, on each attempt
                 */

                static void armCapture( SAA_inout typename STREAM::stream_t& stream )
                {
                    stream.enableClientHelloCapture();
                }

                /**
                 * @brief A record holding the TLS half, or null when the stream captured no
                 * ClientHello because its capture was never armed
                 */

                static auto takeTlsHalf( SAA_in const typename STREAM::stream_t& stream )
                    -> std::shared_ptr< ConnectionOpening >
                {
                    const auto& clientHello = stream.getCapturedClientHello();

                    if( clientHello.empty() )
                    {
                        return nullptr;
                    }

                    auto opening = std::make_shared< ConnectionOpening >();

                    opening -> clientHello = clientHello;
                    opening -> tlsVersion = stream.getNegotiatedVersion();
                    opening -> tlsCipher = stream.getNegotiatedCipher();

                    return opening;
                }
            };

            template
            <
                typename STREAM
            >
            class ConnectionOpeningStreamOps< STREAM, false >
            {
            public:

                static void armCapture( SAA_inout typename STREAM::stream_t& stream )
                {
                    BL_UNUSED( stream );
                }

                static auto takeTlsHalf( SAA_in const typename STREAM::stream_t& stream )
                    -> std::shared_ptr< ConnectionOpening >
                {
                    BL_UNUSED( stream );

                    return nullptr;
                }
            };

        } // detail

        /**
         * @brief What decides that two requests may share a connection (design 5.4)
         *
         * The HTTP/2 profile is part of the key because the connection-level fingerprint - the
         * SETTINGS, the window and the PRIORITY frames of the preface - is per connection, so two
         * requests under different profiles cannot share one however identical their origins are.
         * The TLS profile is in it for the same reason one layer down
         *
         * The scheme and the host are the lowercased ones net::Uri normalizes to, and the port is
         * the effective port rather than the written one, so that a URL which spells out the
         * default port and one which leaves it out land on the same connection - which is the
         * reason net::Uri::origin() renders the effective port at all
         */

        struct ConnectionKey
        {
            std::string                                                         scheme;
            std::string                                                         host;
            cpp::ScalarTypeIniter< os::port_t >                                 port;

            /**
             * The proxy this connection goes through, as a stable identity string; empty for a
             * direct connection
             */

            std::string                                                         proxyId;

            std::string                                                         tlsProfileId;
            std::string                                                         http2ProfileId;

            /**
             * The peer verification flags in force, as a stable identity value. Two requests which
             * disagree about verification must not share a connection: the second would inherit
             * the first one's verification decision silently
             */

            cpp::ScalarTypeIniter< std::uint32_t >                              verificationFlags;

            /**
             * @brief The total order the pool indexes by
             */

            bool operator<( SAA_in const ConnectionKey& other ) const
            {
                if( scheme != other.scheme )
                {
                    return scheme < other.scheme;
                }

                if( host != other.host )
                {
                    return host < other.host;
                }

                if( port != other.port )
                {
                    return port < other.port;
                }

                if( proxyId != other.proxyId )
                {
                    return proxyId < other.proxyId;
                }

                if( tlsProfileId != other.tlsProfileId )
                {
                    return tlsProfileId < other.tlsProfileId;
                }

                if( http2ProfileId != other.http2ProfileId )
                {
                    return http2ProfileId < other.http2ProfileId;
                }

                return verificationFlags < other.verificationFlags;
            }

            bool operator==( SAA_in const ConnectionKey& other ) const
            {
                return
                    scheme == other.scheme &&
                    host == other.host &&
                    port == other.port &&
                    proxyId == other.proxyId &&
                    tlsProfileId == other.tlsProfileId &&
                    http2ProfileId == other.http2ProfileId &&
                    verificationFlags == other.verificationFlags;
            }

            bool operator!=( SAA_in const ConnectionKey& other ) const
            {
                return ! ( *this == other );
            }

            /**
             * @brief The key of the origin a URI names, with no proxy and no profile
             *
             * net::Uri::origin() is called for its refusal and not for its value: it throws for a
             * relative reference and for one with no host, which are exactly the two cases that
             * would otherwise produce a key with an empty host - and a key with an empty host
             * collides with every other such key, which is one request reusing another's
             * connection. The caller fills in the proxy and the profile fields afterwards
             *
             * @throw ArgumentException when the URI is not an absolute URI with a host
             */

            static ConnectionKey fromUri( SAA_in const net::Uri& uri )
            {
                ( void ) uri.origin();

                ConnectionKey key;

                key.scheme = uri.scheme();
                key.host = uri.host();
                key.port = uri.effectivePort();

                return key;
            }
        };

        /**
         * @brief How many requests the server lets a connection carry at once, asked for by query as
         * ConnectionOpeningSource is
         *
         * A connection which does not implement it carries one request at a time, which is what
         * HTTP/1.1 does
         *
         * A REQUIREMENT ON EVERY IMPLEMENTATION: safe from any thread at any time, and it takes no
         * lock and calls nothing back, because a pool asks it under its own lock
         */

        class ConnectionStreamLimitSource : public om::Object
        {
            BL_DECLARE_INTERFACE( ConnectionStreamLimitSource )

        public:

            enum : std::size_t
            {
                /**
                 * What streamLimit( ) answers until the server has said what it allows
                 */

                LIMIT_UNKNOWN = std::numeric_limits< std::size_t >::max(),
            };

            /**
             * @brief The server's limit, or LIMIT_UNKNOWN. Zero is a limit like any other, and the
             * server may raise and lower it at any time
             *
             * A limit as large as LIMIT_UNKNOWN is stated one lower, which only a 32-bit build can meet
             */

            virtual std::size_t streamLimit() const NOEXCEPT = 0;
        };

        /**
         * @brief What a request task asks of the connection pool (design 5.4)
         *
         * acquire( ... ) never returns a connection: it posts one. A pool which answered inline
         * would be calling into the request task under the pool lock, which is rule L4
         */

        class ConnectionPool : public om::Object
        {
            BL_DECLARE_INTERFACE( ConnectionPool )

        public:

            /**
             * @brief Called with a connection, or with an exception when none could be had
             *
             * Exactly one of the two is set. Posted, never called from inside acquire( ... )
             */

            typedef cpp::function
            <
                void (
                    SAA_in_opt      const om::ObjPtr< ClientConnection >&       connection,
                    SAA_in_opt      const std::exception_ptr&                   exception
                    )
            >
            on_ready_callback_t;

            /**
             * @brief Asks for a connection for 'key', queueing behind a Connecting placeholder or
             * behind a busy connection if it has to
             *
             * The request is a parameter because the pool's decision depends on it - its deadline
             * bounds the FIFO wait, and its replayability decides what may be moved to another
             * connection - and not because the pool submits it; submitting is the request task's.
             * A totalTimeout( ) which is special leaves the bound to the pool, and one of zero or less
             * asks for none
             *
             * A request which is given up while it waits says so through 'controlToken': the pool then
             * takes it out of the queue and answers it with operation_aborted. Nobody tells the pool,
             * which looks at the token on its next pass, so this is no promise of a time. The pool asks
             * isCanceled( ) under its own lock, and may drop the last reference to the token there. So
             * the function reads an atomic, takes no lock and calls nothing back, and the destructor
             * does no more than SimpleTaskControlTokenImpl's
             */

            virtual void acquire(
                SAA_in          const ConnectionKey&                            key,
                SAA_in          const ClientRequest&                            request,
                SAA_in          on_ready_callback_t&&                           onReady,
                SAA_in_opt      const om::ObjPtrCopyable< tasks::TaskControlToken >& controlToken = nullptr
                ) = 0;

            /**
             * @brief Gives the stream slot back and tells the pool what became of the request
             *
             * Named releaseStream( ... ) and not release( ... ): om::Object's reference counting
             * IS a release() (om::detail::DeleterT calls ptr -> release()), so an interface which
             * declares its own release( ... ) hides it and every ObjPtr to that interface fails to
             * compile at its destructor. The collision is not specific to this contract - no
             * om interface in this library may carry a member of that name
             */

            virtual void releaseStream(
                SAA_in          const om::ObjPtr< ClientConnection >&           connection,
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const RequestOutcome                            outcome
                ) NOEXCEPT = 0;
        };

        /**
         * @brief The factory S4.1 dispatches through once ALPN has chosen a protocol
         *
         * WHY THIS IS A CLASS TEMPLATE AND NOT AN om INTERFACE. It is unavoidably parameterized by
         * the stream policy: the two drivers are Http2ConnectionTaskT< STREAM > and
         * Http1ConnectionTaskT< STREAM > (design 5.1, 5.5), and what is handed over is that
         * policy's own STREAM::stream_ref. There is no templated om interface anywhere in this
         * library and there cannot be one - BL_DECLARE_INTERFACE needs an interface id per type
         * and an id cannot be generated per instantiation. The precedent for a factory over STREAM
         * here is tasks::detail::HandshakeTaskHelper< STREAM, bool > (TcpBaseTasks.h), a class
         * template with static creators taking typename STREAM::stream_ref&&
         *
         * WHY THE CREATORS ARE REGISTERED RATHER THAN NAMED. This slice publishes the contract
         * before either driver exists, and it may not name them. That also makes the dispatch
         * testable now, against a stub creator and a stub stream, which is the point of publishing
         * the contract first
         *
         * WHAT ACTUALLY GOES THROUGH THIS FACTORY, corrected in S4.1 after the original claim that
         * "S4.1 registers the h2 creator" did not survive contact. **The h2 task does not go
         * through the factory for itself at all.** A driver which attachStream()s a stream created
         * elsewhere loses that policy's m_strand - TcpStrandedStreams.h states this - so the h2
         * task must BE the object which created the socket, not one handed a stream afterwards.
         * The factory is what the FALLBACK goes through: the connection task base hands off to it
         * for the protocol it does not itself speak, and the session is what populates it
         *
         * Not thread safe, and deliberately so: a factory is populated once at session
         * construction and read afterwards, so a lock here would be a lock on the path of every
         * connection for a race that does not exist
         */

        template
        <
            typename STREAM
        >
        class ClientDriverFactoryT FINAL
        {
        public:

            typedef typename STREAM::stream_ref                                 stream_ref;

            /**
             * @brief Builds the driver for one already connected stream
             *
             * The stream is passed by rvalue reference because ownership moves: after the call the
             * driver owns it and the connection establisher does not
             *
             * The WHOLE NegotiatedProtocol travels, not the protocol it dispatches on, because the
             * driver has to answer negotiated() afterwards and this is the only moment at which the
             * identifier the peer actually selected is in hand. Passing the enum alone is where
             * that identifier used to be dropped, and it cannot be recovered downstream: the
             * creator is registered once per session and cannot capture a per-connection value.
             * Being handed the value is also what stops a driver inventing one which disagrees
             */

            typedef cpp::function
            <
                om::ObjPtr< ClientConnection > (
                    SAA_in          const NegotiatedProtocol&                   negotiated,
                    SAA_inout       stream_ref&&                                connectedStream,
                    SAA_in          const ConnectionKey&                        key
                    )
            >
            creator_t;

        private:

            std::map< HttpProtocol, creator_t >                                 m_creators;

        public:

            /**
             * @brief Registers the creator for one protocol, replacing any previous one
             *
             * @throw ArgumentException for HttpProtocol::Unknown, which is the value that means
             * "ALPN has not resolved" and can therefore never name a driver
             */

            void registerDriver(
                SAA_in          const HttpProtocol                              protocol,
                SAA_in          creator_t&&                                     creator
                )
            {
                BL_CHK_T(
                    true,
                    HttpProtocol::Unknown == protocol,
                    ArgumentException(),
                    BL_MSG()
                        << "A driver cannot be registered for HttpProtocol::Unknown, which is the "
                        << "state of a connection before ALPN has resolved"
                    );

                BL_CHK_T(
                    false,
                    !! creator,
                    ArgumentException(),
                    BL_MSG()
                        << "A driver creator must not be empty"
                    );

                m_creators[ protocol ] = BL_PARAM_FWD( creator );
            }

            bool hasDriver( SAA_in const HttpProtocol protocol ) const NOEXCEPT
            {
                return m_creators.find( protocol ) != m_creators.end();
            }

            /**
             * @brief Creates the driver for the negotiated protocol
             *
             * @throw NotSupportedException when no driver is registered for it - which is what a
             * peer selecting an ALPN protocol this build does not speak looks like, and is a
             * refusal rather than a fallback on purpose: quietly speaking something other than
             * what was negotiated is how a client ends up sending HTTP/1.1 into an h2 connection
             */

            om::ObjPtr< ClientConnection > createDriver(
                SAA_in          const NegotiatedProtocol&                       negotiated,
                SAA_inout       stream_ref&&                                    connectedStream,
                SAA_in          const ConnectionKey&                            key
                )
            {
                const auto pos = m_creators.find( negotiated.protocol() );

                BL_CHK_T(
                    true,
                    pos == m_creators.end(),
                    NotSupportedException(),
                    BL_MSG()
                        << "No HTTP client driver is registered for the negotiated protocol"
                    );

                return pos -> second( negotiated, BL_PARAM_FWD( connectedStream ), key );
            }
        };

    } // httpclient

} // bl

#endif /* __BL_HTTPCLIENT_CLIENTCONNECTION_H_ */
