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

#ifndef __BL_HTTP2_HTTP2CONNECTIONTASK_H_
#define __BL_HTTP2_HTTP2CONNECTIONTASK_H_

#include <baselib/http2/Session.h>
#include <baselib/http2/FrameCodec.h>
#include <baselib/http2/Globals.h>
#include <baselib/http2/Http2Profile.h>

#include <baselib/httpclient/ClientConnectionTaskBase.h>
#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/ClientTypes.h>
#include <baselib/httpclient/OwnFailure.h>

#include <baselib/http/RequestFields.h>
#include <baselib/http/HeaderList.h>

#include <baselib/tasks/MultiOperationTask.h>
#include <baselib/tasks/TaskBase.h>
#include <baselib/tasks/TimerArming.h>
#include <baselib/tasks/TasksIncludes.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/ObjModelDefs.h>
#include <baselib/core/OS.h>
#include <baselib/core/PeerText.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/Uri.h>
#include <baselib/core/BaseIncludes.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace bl
{
    namespace tasks
    {
        namespace detail
        {
            /**
             * @brief class UploadQueueT - the body blocks a request has handed over and the engine has
             * not taken yet
             *
             * It holds the blocks themselves and an offset into the first one, and it NEVER COPIES AND
             * NEVER WRITES TO A BLOCK. A block is shared: a buffered body is the caller's own, and the
             * request it belongs to may be sent again. So a block has to keep its content for as long
             * as the request lives, which ClientRequest::body( ) and ClientConnection::provideBody( )
             * state. Of a block what lies between offset1( ) and size( ) counts
             */

            template
            <
                typename E = void
            >
            class UploadQueueT
            {
                BL_NO_COPY_OR_MOVE( UploadQueueT )

            private:

                std::deque< om::ObjPtrCopyable< data::DataBlock > >             m_blocks;

                /*
                 * Where the first block's untaken octets begin, and how many are left in all of them
                 */

                cpp::ScalarTypeIniter< std::size_t >                            m_offset;
                cpp::ScalarTypeIniter< std::size_t >                            m_size;

            public:

                UploadQueueT()
                {
                }

                std::size_t size() const NOEXCEPT
                {
                    return m_size;
                }

                bool empty() const NOEXCEPT
                {
                    return 0U == m_size;
                }

                /**
                 * @brief Takes a block behind the others; a null one, or one without data, is ignored
                 */

                void push( SAA_in_opt const om::ObjPtrCopyable< data::DataBlock >& block )
                {
                    if( ! block || block -> size() <= block -> offset1() )
                    {
                        return;
                    }

                    m_blocks.push_back( block );

                    if( 1U == m_blocks.size() )
                    {
                        m_offset = block -> offset1();
                    }

                    m_size += block -> size() - block -> offset1();
                }

                /**
                 * @brief What is left of the first block - null and 0 when the queue is empty
                 */

                auto front() const NOEXCEPT -> std::pair< const std::uint8_t*, std::size_t >
                {
                    if( m_blocks.empty() )
                    {
                        return std::make_pair( static_cast< const std::uint8_t* >( nullptr ), std::size_t( 0U ) );
                    }

                    const auto& block = m_blocks.front();

                    return std::make_pair(
                        reinterpret_cast< const std::uint8_t* >( block -> begin() + m_offset.value() ),
                        block -> size() - m_offset.value()
                        );
                }

                /**
                 * @brief Drops the first 'count' octets, which front( ) has to have offered
                 */

                void consume( SAA_in const std::size_t count )
                {
                    if( 0U == count )
                    {
                        return;
                    }

                    BL_CHK(
                        false,
                        count <= front().second,
                        BL_MSG()
                            << "More octets were taken from an upload than its first block has left"
                        );

                    m_offset += count;
                    m_size -= count;

                    if( m_offset == m_blocks.front() -> size() )
                    {
                        m_blocks.pop_front();

                        m_offset = m_blocks.empty() ? 0U : m_blocks.front() -> offset1();
                    }
                }
            };

            typedef UploadQueueT<>                                              UploadQueue;

        } // detail

        /**
         * @brief Everything an HTTP/2 connection needs which is not the session engine's
         *
         * A value the caller copies into the task, for the same reason ClientConnectionConfig is
         * one: two connections under two profiles must not share it
         *
         * THE DURATIONS ARE OFF BY DEFAULT WHERE DESIGN 5.7 GIVES THEM NO OWNER HERE. The
         * keepalive PING is optional by design, and the connection idle lifetime's VALUE is the
         * POOL's (design 5.4 lists it as a pool policy knob and 5.7's table, as the L6 fix round
         * corrected it, has the pool set it and each driver enforce it), so this task takes it as
         * a parameter rather than inventing the five minutes the table quotes. A special or
         * non-positive duration disables the timer it belongs to
         *
         * drainTimeout is the exception and is ON by default: it is this task's own backstop
         * rather than a policy anyone above it sets, and a connection with it off can wait on a
         * write the peer controls for as long as TCP will let it - see armDrainDeadline( )
         *
         * THE PROFILE IS NOT EMPTY BY DEFAULT - CS-21: it carries defaultProfile( )'s receive
         * windows, and nothing else
         */

        class Http2ConnectionConfig FINAL
        {
        public:

            enum : std::uint32_t
            {
                /**
                 * CS-21 - the receive windows of a connection which no browser profile shapes,
                 * Chrome's: 6 MiB for each stream and 15 MiB for the connection. The protocol's
                 * own, 65,535 octets for each (RFC 9113 6.9.2), let a peer have no more than that
                 * in flight on the whole connection per round trip - about 3 MB/s at a 20 ms round
                 * trip and 650 KB/s at 100 ms, whatever the link can carry
                 *
                 * The windows are flow control, not the memory bound: every request stays under
                 * HttpClientRequestConfig's two caps whatever the windows are, as it does over
                 * HTTP/1.1, which has no windows at all
                 */

                DEFAULT_STREAM_RECEIVE_WINDOW_SIZE          = 6U * 1024U * 1024U,
                DEFAULT_CONNECTION_RECEIVE_WINDOW_SIZE      = 15U * 1024U * 1024U,
            };

            enum : long
            {
                /**
                 * Design 5.7's deadline for the answer to a PING, the keepalive's or that of a check
                 */

                DEFAULT_PING_REPLY_TIMEOUT_IN_SECONDS       = 15L,

                /**
                 * How long the GOAWAY of a close may take to reach a peer before the connection
                 * is cancelled instead - see armDrainDeadline( ). Ten seconds is the SETTINGS
                 * acknowledgement deadline of design 5.7, and for the same reason: a peer which
                 * cannot absorb a few hundred bytes of control frame in that time is gone,
                 * whatever its socket still says
                 */

                DEFAULT_DRAIN_TIMEOUT_IN_SECONDS           = 10L,
            };

            enum : std::size_t
            {
                /**
                 * One pooled block is held for the life of the connection and read into
                 * repeatedly; it is not the frame size and does not have to be a multiple of it,
                 * because FrameReader owns re-assembly across reads
                 */

                DEFAULT_READ_BUFFER_SIZE                    = 32U * 1024U,
            };

            http2::Http2Profile                                                 profile;
            http2::SessionLimits                                                limits;

            /*
             * The keepalive is a PING at every interval. A connection which is silent when a request times
             * out on it is checked with a PING of its own (see applyCancel( )): that needs no keepalive,
             * and sends nothing until then. The reply timeout is the deadline of both, and without it there
             * is no such check
             */

            time::time_duration                                                 keepAliveInterval;
            time::time_duration                                                 keepAlivePingReplyTimeout;
            time::time_duration                                                 idleTimeout;
            time::time_duration                                                 drainTimeout;

            cpp::ScalarTypeIniter< std::size_t >                                readBufferSize;

            /**
             * Optional; a null pool means every block is freshly allocated, which is what the
             * unit tests and a caller who has not set one up get
             */

            om::ObjPtrCopyable< data::datablocks_pool_type >                    dataBlocksPool;

            /**
             * @brief The HTTP/2 layer of a connection which no browser profile shapes - CS-21
             *
             * Its SETTINGS carry SETTINGS_INITIAL_WINDOW_SIZE alone, which the engine follows with
             * its SETTINGS_ENABLE_PUSH of zero (D11), and its connection WINDOW_UPDATE opens the
             * connection window from the protocol's 65,535 octets to
             * DEFAULT_CONNECTION_RECEIVE_WINDOW_SIZE. Nothing else is shaped: what a browser
             * profile carries beyond its windows is its fingerprint, which a connection under no
             * profile has no reason to copy
             *
             * A caller who wants the protocol's own windows assigns a default constructed
             * http2::Http2Profile to the profile member. A browser profile replaces the member
             * whole (ClientSessionT's makeConnectionFactory( )), so it never sees these values
             */

            static auto defaultProfile() -> http2::Http2Profile
            {
                http2::Http2Profile profile;

                http2::Http2Setting initialWindowSize;

                initialWindowSize.id =
                    static_cast< std::uint16_t >( http2::Globals::SETTINGS_INITIAL_WINDOW_SIZE );
                initialWindowSize.value = DEFAULT_STREAM_RECEIVE_WINDOW_SIZE;

                profile.settings.push_back( initialWindowSize );

                profile.connectionWindowUpdateIncrement =
                    DEFAULT_CONNECTION_RECEIVE_WINDOW_SIZE -
                    static_cast< std::uint32_t >( http2::Globals::INITIAL_WINDOW_SIZE_DEFAULT );

                return profile;
            }

            Http2ConnectionConfig()
                :
                profile( defaultProfile() ),
                keepAliveInterval( time::neg_infin ),
                keepAlivePingReplyTimeout(
                    time::seconds( DEFAULT_PING_REPLY_TIMEOUT_IN_SECONDS )
                    ),
                idleTimeout( time::neg_infin ),
                drainTimeout( time::seconds( DEFAULT_DRAIN_TIMEOUT_IN_SECONDS ) )
            {
                readBufferSize = DEFAULT_READ_BUFFER_SIZE;
            }
        };

        /******************************************************************************************
         * ================================= Http2ConnectionTaskT =================================
         */

        /**
         * @brief The HTTP/2 I/O shell of design 5.1 - a connection task which IS the connection
         *
         * It derives from S4.1's establishment base and takes over at onProtocolNegotiated( ): the
         * base resolves, connects, tunnels, handshakes, checks the floor and reads ALPN, and this
         * class keeps the stream and starts the three loops. For any protocol other than h2 it
         * falls back to the base, which hands the connected stream to the driver factory - that is
         * design 5.5's fallback and the only thing the factory is for on this path.
         *
         * IT DOES NOT GO THROUGH THE FACTORY FOR ITSELF, and it cannot: a task which attachStream( )s
         * a stream created elsewhere loses that stream policy's strand (TcpStrandedStreams.h says
         * so), and the strand is the whole of design 3.1. So the h2 driver has to BE the object
         * which created the socket.
         *
         * ------------------------------------------------------------------------------------
         * THE OPENING WRITE IS ONE WRITE, AND THAT IS A FINGERPRINT STATEMENT
         * ------------------------------------------------------------------------------------
         *
         * The client preface, our SETTINGS, the connection WINDOW_UPDATE, the profile's PRIORITY
         * frames and the first request's HEADERS leave in a single async_write. Session's
         * constructor queues the first four (queueOpeningFrames), openWaitingStreams( ) adds the fifth
         * behind the pending-command drain, and exactly one produce( ) then gathers all of them - so
         * the coalescing is a property of the ORDER things are done in here, not of a buffer someone
         * remembered to fill. It is one write because that is what a browser looks like on the wire;
         * efficiency is a side effect. Nothing on the wire can tell one write from two, so
         * onWriteScheduled( ) exists to let a test see it.
         *
         * ------------------------------------------------------------------------------------
         * A REQUEST WAITS HERE UNTIL A WRITE IS ABOUT TO TAKE IT
         * ------------------------------------------------------------------------------------
         *
         * An accepted request is in one of two states, with nothing between them:
         *
         *   - WAITING: it is in this driver's table without a stream ( StreamState::streamId is 0 ).
         *     Nothing of it was encoded and nothing was sent, so a cancel ends it at once and the
         *     server never hears of it, and whatever ends the connection leaves it retryable;
         *   - OPEN: its stream exists, and the produce( ) which follows in the same handler puts its
         *     headers into the write buffer.
         *
         * Four handlers open streams, and no other: onCommandsPosted( ), onRead( ), onWrite( ) after a
         * write which went well, and onProtocolNegotiated( ). Each empties the mailbox, then calls
         * openWaitingStreams( ), then pumpWrites( ). pumpWrites( ) itself opens nothing, because three
         * timers call it as well and do not empty the mailbox, where a cancel could lie unread. A
         * request waits only while a write runs, the server's limit is reached or the connection is
         * being checked, and each of these ends in one of the four.
         *
         * WHERE THE LINE IS: the swap in takeCommands( ). A cancel which is in the mailbox by then is
         * applied before anything is opened. One which comes later, while the same handler is still at
         * work, is the cancel of an open request: the server gets the request, and then its reset. That
         * is the most a mailbox can promise.
         *
         * ------------------------------------------------------------------------------------
         * THE CONCURRENCY MODEL - DESIGN 5.2 RULES L1 TO L4
         * ------------------------------------------------------------------------------------
         *
         * L1. The session, the stream table, the write buffer and every timer belong to the
         *     strand. Only strand handlers touch them, and every one which touches SESSION state
         *     also holds the task lock (BL_TASKS_HANDLER_BEGIN) - Session's single-threaded
         *     contract. The handler cancelTask( ) posts is the one exception: no lock, timers only
         *
         * L2/L3. Every ClientConnection call - submit, cancel, consumed, provideBody - arrives
         *     from another thread, appends to THIS connection's command mailbox under a leaf lock
         *     and posts a drain. It is the mirror image of the mailbox a request task keeps, and
         *     it exists for the same reason: posting two handlers to a multi-threaded io_service
         *     does not order them, so a cancel posted after a submit could otherwise overtake it.
         *     ONE queue drained in order is the only thing which makes "cancel what I just
         *     submitted" mean anything.
         *
         * L4. m_commandsLock is a leaf. Nothing is called while it is held - not the session, not
         *     a sink, not even beginOperation( ), with the single deliberate exception documented
         *     at postCommand( ), where taking the accounting lock under it is what closes the
         *     window between "the connection accepted my command" and "the connection took its
         *     terminal path".
         *
         * Events travel the other way by calling the request's ClientStreamEventSink from the
         * strand. That is the append to the REQUEST's mailbox; the request task's own drain is
         * what runs its handlers (design 5.3), so no request handler ever runs on an I/O thread.
         *
         * ------------------------------------------------------------------------------------
         * WHAT negotiated( ) RESTS ON, AND WHY IT IS NOT A CONST MEMBER HERE
         * ------------------------------------------------------------------------------------
         *
         * A driver built by the factory receives the value at construction and stores it const,
         * which is what makes the reference-returning accessor safe under off-strand reads. This
         * driver cannot: it IS the establishing task, so the value is settled by the handshake and
         * not by a constructor argument. What replaces the const is a publication the establishment
         * base makes itself: it writes the value once and then sets an atomic flag
         * ( publishNegotiated( ) ), and its negotiated( ) reads the flag first - Unknown with no
         * identifier until it is set, the settled value from then on. So the getter is safe from
         * any thread at any time, and no reader needs a rule: not state( ) first, and not Ready,
         * which follows the publication and is this driver's own later state. This class's
         * negotiated( ) delegates to the base's and never returns the member itself
         * (notes/plans/issues/astra4-cs9-negotiated-publication-design.md).
         *
         * freeStreamSlots( ) is an atomic because it too is read off the strand: it answers a
         * question about the session, which is strand state a caller may not touch.
         */

        template
        <
            typename STREAM
        >
        class Http2ConnectionTaskT :
            public ClientConnectionTaskBaseT< STREAM >,
            public httpclient::ClientConnection,
            public httpclient::ConnectionOpeningSource,
            public httpclient::ConnectionStreamLimitSource
        {
        public:

            typedef Http2ConnectionTaskT< STREAM >                              this_type;
            typedef ClientConnectionTaskBaseT< STREAM >                         base_type;

            typedef httpclient::stream_handle_t                                 stream_handle_t;
            typedef httpclient::ConnectionState                                 ConnectionState;

        private:

            BL_DECLARE_OBJECT_IMPL( Http2ConnectionTaskT )

            BL_QITBL_BEGIN()
                BL_QITBL_ENTRY( httpclient::ClientConnection )
                BL_QITBL_ENTRY( httpclient::ConnectionOpeningSource )
                BL_QITBL_ENTRY( httpclient::ConnectionStreamLimitSource )
                BL_QITBL_ENTRY_CHAIN_BASE( base_type )
            BL_QITBL_END( Task )

        public:

            /**
             * @brief The reference this task's own handlers hold on it
             *
             * om::Object is a base of this type FOUR TIMES - once through the task chain and once
             * through each of ClientConnection, ConnectionOpeningSource and
             * ConnectionStreamLimitSource - so a plain om::ObjPtrCopyable< this_type > cannot be
             * formed at all: its acquireRef( ) converts to om::Object to call addRef( ) and that
             * conversion is ambiguous. Naming the
             * interface half of the pointer resolves it to the task subobject, which is the one the
             * object model's implementation lives in, and the pointer still points at this_type so
             * a handler can be a member of it
             *
             * It is the same answer TcpServerBase reaches, which has the same double base and
             * spells om::ObjPtrCopyable< Task > at its one call site
             */

            typedef om::ObjPtrCopyable< this_type, Task >                       self_ref_t;

            enum : std::size_t
            {
                /**
                 * The limit which streamLimit( ) states for a peer which HAS spoken and set none of
                 * its own - SETTINGS_MAX_CONCURRENT_STREAMS has no initial value and is unlimited
                 * until a peer sends one ( RFC 9113 6.5.2 ), so this is OUR ceiling for such a
                 * peer rather than the peer's, and design 5.4's assumed 100 is where it comes from
                 */

                ASSUMED_MAX_CONCURRENT_STREAMS      = 100U,

                /**
                 * What freeStreamSlots( ) answers UNTIL the peer's SETTINGS have arrived - design
                 * 5.1's own rule, "exactly one rides the preface, because until the peer's
                 * SETTINGS arrive nothing else is known". The pool carries as many on a connection
                 * whose limit is unknown, ConnectionPoolPolicy::UNCONFIRMED_MAX_CONCURRENT_STREAMS
                 */

                UNCONFIRMED_MAX_CONCURRENT_STREAMS  = 1U,
            };

        protected:

            /**
             * @brief What one ClientConnection call became, waiting for the strand
             *
             * One flat type rather than a hierarchy, for the reason SessionEvent gives: the drain
             * is a switch on the kind, and a hierarchy would put an allocation in the path of
             * every body chunk
             */

            enum class CommandKind : std::uint8_t
            {
                Submit,
                Cancel,
                Consumed,
                ProvideBody,
            };

            struct Command
            {
                cpp::ScalarTypeIniter< CommandKind >                            kind;
                cpp::ScalarTypeIniter< stream_handle_t >                        handle;
                cpp::ScalarTypeIniter< std::size_t >                            bytes;
                cpp::ScalarTypeIniter< bool >                                   endStream;
                cpp::ScalarTypeIniter< bool >                                   hasBodySource;

                http2::SessionRequest                                           request;
                eh::error_code                                                  errorCode;

                om::ObjPtrCopyable< data::DataBlock >                           data;
                om::ObjPtrCopyable< httpclient::ClientStreamEventSink >         sink;
            };

            /**
             * @brief What the driver keeps about one submitted request
             *
             * The session keeps the protocol state of the stream; this is the part which is the
             * DRIVER's - who to tell about it, the request itself while it waits, and the upload which
             * has been handed over but not yet placed
             */

            struct StreamState
            {
                om::ObjPtrCopyable< httpclient::ClientStreamEventSink >         sink;

                /*
                 * 0 while the request waits, and what is sent of it then - see the class comment
                 */

                cpp::ScalarTypeIniter< std::uint32_t >                          streamId;
                http2::SessionRequest                                           request;

                cpp::ScalarTypeIniter< bool >                                   isEndQueued;
                cpp::ScalarTypeIniter< bool >                                   uploadEnded;

                /*
                 * Whether the stream's opening header block has been handed to a write yet, which is
                 * what makes a request not provably unprocessed -
                 * closeAllStreamsUnwrittenRetryable( )
                 */

                cpp::ScalarTypeIniter< bool >                                   isHeadersProduced;

                /*
                 * Whether the sink has been told all of the response, so that the end of the
                 * connection is no failure of this request
                 */

                cpp::ScalarTypeIniter< bool >                                   isResponseEnded;

                /*
                 * Whether the final header block of the response has come, which says how a failure is explained,
                 * and whether the caller has given the request up, whose end needs no explanation then
                 */

                cpp::ScalarTypeIniter< bool >                                   isAnswered;
                cpp::ScalarTypeIniter< bool >                                   isCancelled;

                /*
                 * Whether an onBodyWanted( ) is out and unanswered - see raiseBodyWanted( ). It is
                 * what keeps the driver to at most one un-placed chunk per stream
                 */

                cpp::ScalarTypeIniter< bool >                                   isBodyWantedOutstanding;

                /*
                 * What m_reads was when the headers went out, and then at each event the sink was given.
                 * While it is still the same, nothing at all has come from the server since
                 */

                cpp::ScalarTypeIniter< std::uint64_t >                          readsSeen;

                detail::UploadQueue                                             upload;
            };

            /**
             * @brief What the server said with its GOAWAY frames, its text already printable
             */

            struct GoAway
            {
                cpp::ScalarTypeIniter< bool >                                   isReceived;
                cpp::ScalarTypeIniter< std::uint32_t >                          errorCode;
                cpp::ScalarTypeIniter< std::uint32_t >                          lastStreamId;
                std::string                                                     debugData;
            };

            /**
             * @brief An end of the connection of which its requests learn only from this: behind a close of the
             * server's the task has not failed, and at a PING without an answer they are answered before it fails
             */

            enum class ConnectionEnd : std::uint8_t
            {
                None,
                PeerClosed,
                PingNotAnswered,
            };

            enum : std::size_t
            {
                /**
                 * @brief How much of the text of a GOAWAY is kept
                 */

                MAX_DEBUG_DATA_SIZE                         = 256U,
            };

            typedef std::map< stream_handle_t, StreamState >                    streams_t;
            typedef std::map< std::uint32_t, stream_handle_t >                  handles_t;

            const Http2ConnectionConfig                                         m_h2config;

            /*
             * Strand state - design 5.2 rule L1. Nothing below this line is touched off the strand
             */

            cpp::SafeUniquePtr< http2::Session >                                m_session;

            om::ObjPtr< data::DataBlock >                                       m_readBlock;
            http2::Session::wire_buffer_t                                       m_writeBuffer;

            /*
             * Every accepted request; the open streams, so its size is the number the server counts;
             * and the waiting requests, which are exactly those whose streamId is 0, oldest first
             */

            streams_t                                                           m_streams;
            handles_t                                                           m_handles;
            std::deque< stream_handle_t >                                       m_waiting;

            cpp::SafeUniquePtr< asio::deadline_timer >                          m_settingsTimer;
            cpp::SafeUniquePtr< asio::deadline_timer >                          m_keepAliveTimer;
            cpp::SafeUniquePtr< asio::deadline_timer >                          m_pingDeadlineTimer;
            cpp::SafeUniquePtr< asio::deadline_timer >                          m_idleTimer;
            cpp::SafeUniquePtr< asio::deadline_timer >                          m_drainTimer;

            cpp::ScalarTypeIniter< bool >                                       m_isWriteInFlight;
            cpp::ScalarTypeIniter< bool >                                       m_isPrefaceWritePending;
            cpp::ScalarTypeIniter< bool >                                       m_isCloseWhenDrained;
            cpp::ScalarTypeIniter< bool >                                       m_isSettingsTimerArmed;
            cpp::ScalarTypeIniter< bool >                                       m_isDrainingEvents;

            /**
             * Whether a write has ended because the peer went away. The read is what ends the connection
             * then ( onWrite( ) ), and until it does no stream may be opened on it
             */

            cpp::ScalarTypeIniter< bool >                                       m_isPeerGoneOnWrite;

            /**
             * Whether the peer's SETTINGS have arrived at this driver - strand state, read by
             * peerStatedLimit( ) and set by the event which carries them. It is not the
             * same question as Session::peerLimitsConcurrentStreams( ), which a peer that sends
             * no SETTINGS_MAX_CONCURRENT_STREAMS leaves false for ever
             */

            cpp::ScalarTypeIniter< bool >                                       m_isPeerSettingsSeen;

            /**
             * How many reads have brought something, whatever it was
             */

            cpp::ScalarTypeIniter< std::uint64_t >                              m_reads;

            /**
             * Whether a PING of ours is out and nothing has been read since; and whether the connection is
             * being checked, because a request timed out on it in silence - it takes no request until the
             * check is over. The second implies the first, and endLivenessCheck( ) clears both
             */

            cpp::ScalarTypeIniter< bool >                                       m_isPingOutstanding;
            cpp::ScalarTypeIniter< bool >                                       m_isSuspect;

            TimerArming                                                         m_keepAliveArming;
            TimerArming                                                         m_pingArming;

            cpp::ScalarTypeIniter< std::uint64_t >                              m_pingCounter;

            /*
             * What the requests which fail with the connection are told - see connectionCause( ). First whether
             * the engine has ended the connection by an error, which alone says so, and then what the event of it
             * told: the code, the text, and the exception where the engine threw one
             */

            cpp::ScalarTypeIniter< bool >                                       m_hasConnectionError;
            cpp::ScalarTypeIniter< std::uint32_t >                              m_connectionErrorCode;
            std::string                                                         m_connectionErrorReason;
            std::exception_ptr                                                  m_connectionErrorException;

            GoAway                                                              m_goAway;
            cpp::ScalarTypeIniter< ConnectionEnd >                              m_connectionEnd;

            /*
             * The opening's record while it is captured (httpclient::ConnectionOpening): made when
             * the protocol is settled, if the configuration asks for the capture, and handed to
             * m_opening once the opening is over or past its bound (captureOpening( )). Null
             * otherwise, and after it is handed over
             */

            std::shared_ptr< httpclient::ConnectionOpening >                    m_openingUnderway;

            /*
             * Whether a request has been opened yet. The first one's HEADERS belong to the opening
             */

            cpp::ScalarTypeIniter< bool >                                       m_isAnyStreamOpened;

            /*
             * The command mailbox and its leaf lock - design 5.2 rules L3 and L4
             */

            mutable os::mutex                                                   m_commandsLock;
            std::deque< Command >                                               m_commands;
            stream_handle_t                                                     m_nextHandle;
            bool                                                                m_isDrainScheduled;
            bool                                                                m_isStrandReady;
            bool                                                                m_isSubmitClosed;

            /*
             * What an off-strand caller is allowed to read - see the class comment
             */

            std::atomic< ConnectionState >                                      m_connectionState;
            std::atomic< std::size_t >                                          m_freeStreamSlots;
            std::atomic< std::size_t >                                          m_streamLimit;

            /*
             * The opening's record, written once by publishOpening( ) and never again. Off the
             * strand it is read ONLY through opening( ), which loads the flag first - the way the
             * establishing task publishes negotiated( ) (ClientConnectionTaskBase.h)
             */

            std::shared_ptr< const httpclient::ConnectionOpening >              m_opening;
            std::atomic< bool >                                                 m_isOpeningPublished;

            Http2ConnectionTaskT(
                SAA_in              httpclient::ConnectionKey                   key,
                SAA_in              typename base_type::factory_ptr_t           driverFactory,
                SAA_in_opt          Http2ConnectionConfig                       h2config = Http2ConnectionConfig(),
                SAA_in_opt          ProxyConfig                                 proxyConfig = ProxyConfig::none(),
                SAA_in_opt          ClientConnectionConfig                      config = ClientConnectionConfig(),
                SAA_in_opt          const bool                                  logExceptions = true
                )
                :
                base_type(
                    BL_PARAM_FWD( key ),
                    BL_PARAM_FWD( driverFactory ),
                    BL_PARAM_FWD( proxyConfig ),
                    BL_PARAM_FWD( config ),
                    logExceptions
                    ),
                m_h2config( BL_PARAM_FWD( h2config ) ),
                m_nextHandle( httpclient::ClientConnection::INVALID_STREAM_HANDLE ),
                m_isDrainScheduled( false ),
                m_isStrandReady( false ),
                m_isSubmitClosed( false ),
                m_connectionState( ConnectionState::Connecting ),
                m_freeStreamSlots( 0U ),
                m_streamLimit( httpclient::ConnectionStreamLimitSource::LIMIT_UNKNOWN ),
                m_isOpeningPublished( false )
            {
                /*
                 * The inherited shutdown of design 3.2 - for a TLS policy this is what performs
                 * the SSL shutdown as the task's finish continuation, once no operation is left
                 * pending. The graceful close of design 5.1 is GOAWAY( NO_ERROR ), then this
                 */

                base_type::isCloseStreamOnTaskFinish( true );
            }

            static auto now() NOEXCEPT -> time::ptime
            {
                return time::microsec_clock::universal_time();
            }

            static bool isEnabled( SAA_in const time::time_duration& duration ) NOEXCEPT
            {
                return ! duration.is_special() && duration.total_milliseconds() > 0;
            }

            /*************************************************************************************
             * The command mailbox - design 5.2 rules L3 and L4
             */

            /**
             * @brief Appends one command and, if the strand is not already going to look, wakes it
             *
             * @param newHandle when given, a handle is minted for the command and returned here. It
             * is minted in the critical section which queues the command, so that the order of the
             * handles is the order of the queue whichever threads submit
             *
             * @return false when the connection will never look again, in which case the caller
             * has to answer its own request - nothing was queued
             *
             * THE ACCOUNTING LOCK IS TAKEN UNDER THE MAILBOX LOCK, and this is the one place that
             * happens. beginOperation( ) has to be inside the same critical section which decides
             * the connection is still open, or a command could be accepted by a connection whose
             * terminal path had already been taken between the two - and that command's stream
             * would never be answered at all. The order is mailbox then accounting and there is no
             * path which takes them the other way round: MultiOperationTaskT releases the
             * accounting lock before it calls anything (applyDecision), and nothing under the
             * accounting lock knows this mailbox exists
             */

            bool postCommand(
                SAA_inout           Command&&                                   command,
                SAA_out_opt         stream_handle_t*                            newHandle = nullptr
                )
            {
                bool needsPost = false;

                {
                    BL_MUTEX_GUARD( m_commandsLock );

                    if( m_isSubmitClosed )
                    {
                        return false;
                    }

                    if( newHandle )
                    {
                        *newHandle = ++m_nextHandle;

                        command.handle = *newHandle;
                    }

                    m_commands.push_back( BL_PARAM_FWD( command ) );

                    if( m_isStrandReady && ! m_isDrainScheduled )
                    {
                        m_isDrainScheduled = true;
                        needsPost = true;

                        base_type::beginOperation();
                    }
                }

                if( needsPost )
                {
                    auto guard = BL_SCOPE_GUARD(
                        {
                            /*
                             * The accounting guard of scheduleRead( ). The drain was begun and the
                             * post never started, so the operation is given back and the caller is
                             * told by the throw - which is where it went before the guard too
                             *
                             * THE SCHEDULED FLAG GOES BACK WITH IT, and both for the same reason: it
                             * says a drain handler is owed, and none is. Left set, this mailbox would
                             * never be posted for again - the commands already in it, and every one
                             * accepted afterwards, would wait for a handler which cannot come. The
                             * two locks are taken one after the other and never nested, so the order
                             * this class documents at postCommand( ) is untouched
                             *
                             * THE ONE SITE OF THE EIGHT WITH NO DECIDER DOWNSTREAM, which is why
                             * abandonOperation( ) takes a terminal that is already due. The other
                             * seven let the exception pass into a handler epilog or the establisher's;
                             * here it goes to whichever thread called submit( ), cancel( ), consumed( ) or
                             * provideBody( ). A first error initiates the close but does NOT close
                             * submissions - on THAT path closeSubmissions( ) runs from the terminal -
                             * so a command can be accepted, and an operation begun, on a task already
                             * closing; giving that one back after the last real handler has completed
                             * leaves the count at zero, the task closing and NOBODY to complete it
                             *
                             * THE CAVEAT THAT COMES WITH IT: initiateClose( ) and onTaskStoppedNothrow( )
                             * then run on two threads, this caller's and the strand's - a route neither
                             * comment lists. The task lock still excludes cancelTask( ), but not the
                             * cancelTimers( ) it POSTS, and not initiateClose( ), whose flag is set
                             * under the accounting lock and whose body runs after it. The shared
                             * objects are the five TIMERS with the two numbers of TimerArming which
                             * cancelTimers( ) changes, and the SOCKET. With the count at zero every
                             * one of those cancels is a no-op, so what is at stake is asio's rule and
                             * not the task. And it takes a post which throws, so a lack of memory
                             */

                            {
                                BL_MUTEX_GUARD( m_commandsLock );

                                m_isDrainScheduled = false;
                            }

                            base_type::abandonOperation();
                        }
                        );

                    base_type::postToStrand(
                        cpp::bind(
                            &this_type::onCommandsPosted,
                            self_ref_t::acquireRef( this )
                            )
                        );

                    guard.dismiss();
                }

                return true;
            }

            /**
             * @brief Takes everything the mailbox holds; the strand owns it from here
             */

            void takeCommands( SAA_inout std::deque< Command >& commands )
            {
                BL_MUTEX_GUARD( m_commandsLock );

                m_isDrainScheduled = false;

                commands.swap( m_commands );
            }

            void onCommandsPosted() NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN()

                applyCommands();

                openWaitingStreams();

                pumpWrites();

                BL_TASKS_HANDLER_END_MULTIOP()
            }

            /**
             * @brief Applies everything the mailbox holds, in the order in which it was queued
             *
             * A COMMAND WHICH THROWS ENDS THE CONNECTION, by the epilog of the handler this runs in, and
             * the commands behind it are applied no more. They are in this batch and no longer in the
             * mailbox, so closeSubmissions( ) cannot find them: the submissions among them are answered
             * here, or nobody would ever answer them, and told what the exception was. It is not handled
             * here, whatever it is: it goes on to the epilog, which adds to it
             */

            void applyCommands()
            {
                std::deque< Command > commands;

                takeCommands( commands );

                try
                {
                    while( ! commands.empty() )
                    {
                        applyCommand( commands.front() );

                        commands.pop_front();
                    }
                }
                catch( std::exception& )
                {
                    publishState( ConnectionState::Draining );

                    if( m_streams.find( commands.front().handle ) != m_streams.end() )
                    {
                        /*
                         * The command which threw is about a request in the table, so the end of the
                         * connection answers that one
                         */

                        commands.pop_front();
                    }

                    failSubmissions( commands, std::current_exception() );

                    throw;
                }
            }

            void applyCommand( SAA_inout Command& command )
            {
                switch( command.kind.value() )
                {
                    case CommandKind::Submit:

                        applySubmit( command );
                        break;

                    case CommandKind::Cancel:

                        applyCancel( command );
                        break;

                    case CommandKind::Consumed:

                        applyConsumed( command );
                        break;

                    case CommandKind::ProvideBody:

                        applyProvideBody( command );
                        break;

                    default:

                        BL_RIP_MSG( "An unknown HTTP/2 connection command was queued" );
                        break;
                }
            }

            /*************************************************************************************
             * The commands, on the strand
             */

            /**
             * @brief Whether the session can still be asked to open another stream
             */

            bool canOpenStream() const NOEXCEPT
            {
                const auto state = m_connectionState.load();

                return
                    m_session &&
                    ConnectionState::Draining != state &&
                    ConnectionState::Closed != state &&
                    ! m_isPeerGoneOnWrite &&
                    ! m_isCloseWhenDrained &&
                    ! m_session -> isClosed() &&
                    ! m_session -> isDraining() &&
                    ! base_type::isClosing();
            }

            void applySubmit( SAA_inout Command& command )
            {
                if( ! canOpenStream() )
                {
                    /*
                     * Nothing of this request was written, which is exactly the third limb of the
                     * "provably unprocessed" rule of design 5.4 - so it is retryable on another
                     * connection whatever else is true
                     */

                    failSubmission(
                        command,
                        eh::errc::make_error_code( eh::errc::connection_aborted ),
                        true /* isRetryable */,
                        connectionCause( false /* isAnswered */ )
                        );

                    chkPublishDraining();

                    return;
                }

                auto& state = m_streams[ command.handle ];

                state.sink = command.sink;
                state.uploadEnded = ! command.hasBodySource;

                /*
                 * A request with no body at all has END_STREAM on its HEADERS, so the stream is
                 * ended locally from the start and the engine refuses - loudly, and rightly - any body
                 * offered for it afterwards. Only a request which declared one is ever pumped
                 */

                state.isEndQueued = ! command.request.hasBody;

                state.upload.push( command.data );
                state.request = std::move( command.request );

                m_waiting.push_back( command.handle );

                cancelIdleTimer();

                publishFreeStreamSlots();
            }

            /**
             * @brief How many streams the server lets this connection have open at once
             */

            std::size_t peerStreamLimit() const NOEXCEPT
            {
                return m_session -> peerLimitsConcurrentStreams() ?
                    static_cast< std::size_t >( m_session -> peerMaxConcurrentStreams() ) :
                    std::numeric_limits< std::size_t >::max();
            }

            /**
             * @brief Opens a stream for each waiting request the connection may carry now - called right
             * before pumpWrites( ), whose produce( ) then writes their headers (see the class comment)
             *
             * It does nothing while a write runs, since nothing would take the headers, nor while the
             * connection is being checked, since a request which was not sent can still go elsewhere. A
             * request above the server's limit goes on waiting: it was not sent, so nothing is lost,
             * where one which is sent over the limit costs the connection.
             *
             * NOTHING WHICH submitRequest( ) THROWS IS HANDLED HERE. It is no fault of the request then,
             * since submit( ) has refused one which cannot be sent, but a lack of memory or a broken
             * invariant, with a stream half opened or a block in the encoder's table which nobody sent.
             * The connection cannot be used any more: the handler fails it, and every request is answered
             * as at any other end
             */

            void openWaitingStreams()
            {
                if( m_isWriteInFlight || m_isSuspect || base_type::isClosing() || ! m_session )
                {
                    return;
                }

                bool isAnyClosed = false;

                while( ! m_waiting.empty() )
                {
                    if( ! canOpenStream() )
                    {
                        chkPublishDraining();

                        failWaitingStreams();

                        isAnyClosed = true;

                        break;
                    }

                    if( m_handles.size() >= peerStreamLimit() )
                    {
                        break;
                    }

                    const auto handle = m_waiting.front();

                    auto& state = m_streams.find( handle ) -> second;

                    const auto streamId = m_session -> submitRequest( state.request );

                    if( m_openingUnderway && ! m_isAnyStreamOpened )
                    {
                        m_openingUnderway -> askedHeadersWeight = state.request.headersWeight;
                    }

                    m_isAnyStreamOpened = true;

                    m_waiting.pop_front();

                    state.streamId = streamId;
                    state.request = http2::SessionRequest();

                    m_handles[ streamId ] = handle;

                    pumpBody( handle );
                }

                chkPublishDraining();

                publishFreeStreamSlots();

                if( isAnyClosed )
                {
                    chkStreamsDrained();
                }
            }

            /**
             * @brief Resets one stream - design 5.7: cancelling a request never closes the
             * connection
             *
             * A WAITING REQUEST IS CLOSED HERE AND THE SERVER NEVER HEARS OF IT. An open one has its
             * headers in a write already, since the handler which opens a stream pumps before it
             * returns, so its RST_STREAM goes out behind them. That order is this driver's to keep:
             * Session::produce( ) writes the control queue ahead of the header blocks, and a reset
             * which overtook its stream's own HEADERS would reach the server on an idle stream, which
             * RFC 9113 5.1 makes a connection error
             *
             * A TIMEOUT ON A CONNECTION WHICH HAS GONE SILENT ALSO ASKS WHETHER THE SERVER IS STILL THERE,
             * or gives the connection up, where the profile sends no PING - see beginLivenessCheck( ). The
             * code tells a timeout from a caller's own cancel, which asks nothing. Nor does the timeout of
             * a waiting request, of which the server knows nothing. What counts is what has come since the
             * stream's last event, once it had one, so a timeout which cuts a response that is still coming
             * in asks as well, and the next read answers it. The check comes before the reset, because the
             * sink's onClosed( ) lets the pool look at this connection at once
             */

            void applyCancel( SAA_inout Command& command )
            {
                const auto it = m_streams.find( command.handle );

                if( it == m_streams.end() || ! m_session )
                {
                    return;
                }

                if( 0U == it -> second.streamId )
                {
                    closeStream( command.handle, asio::error::operation_aborted, true /* isRetryable */ );

                    chkStreamsDrained();

                    return;
                }

                /*
                 * THE WIRE CODE IS ALWAYS CANCEL and never the caller's, which design 5.7 states
                 * outright: a request timeout or a requestCancel( ) "posts a RST_STREAM( CANCEL )".
                 * The error code the caller passed is the reason IT will complete its request
                 * with, and it is the only layer which knows that reason - a TimeoutException
                 * reads differently from a user cancel, and neither is an HTTP/2 error code. So it
                 * is deliberately not forwarded to the peer and not substituted for the closure
                 * the session is about to emit
                 *
                 * That closure is what answers the sink, so nothing is delivered from here. It looks
                 * like one of the server's, and the caller needs no explanation for its own cancel
                 */

                it -> second.isCancelled = true;

                if( eh::errc::timed_out == command.errorCode && m_reads == it -> second.readsSeen )
                {
                    beginLivenessCheck();
                }

                m_session -> resetStream(
                    it -> second.streamId,
                    http2::Globals::ERROR_CODE_CANCEL
                    );

                drainSessionEvents();

                if( m_isSuspect )
                {
                    /*
                     * Behind the reset. While one is out already this does nothing
                     */

                    sendPing();
                }
            }

            void applyConsumed( SAA_inout Command& command )
            {
                const auto it = m_streams.find( command.handle );

                if( it == m_streams.end() || ! m_session || 0U == it -> second.streamId )
                {
                    return;
                }

                m_session -> consumed( it -> second.streamId, command.bytes );
            }

            void applyProvideBody( SAA_inout Command& command )
            {
                const auto it = m_streams.find( command.handle );

                if( it == m_streams.end() )
                {
                    return;
                }

                auto& state = it -> second;

                /*
                 * This answers whatever pull was outstanding, whether or not one was: a caller
                 * which pushes body unasked is still served, it simply does not get the bound the
                 * pull gives
                 */

                state.isBodyWantedOutstanding = false;

                const bool isEmptyAnswer =
                    ! command.data || command.data -> size() == command.data -> offset1();

                state.upload.push( command.data );

                if( command.endStream )
                {
                    state.uploadEnded = true;
                }

                if( isEmptyAnswer && ! command.endStream && state.upload.empty() )
                {
                    /*
                     * THE SOURCE HAD NOTHING RIGHT NOW, which ClientStreamEventSink documents as a
                     * legal answer, AND there is nothing waiting to be placed. Pumping here would
                     * place nothing and then immediately raise the pull again, and the two layers
                     * would ping-pong across two thread pools for as long as the source stayed
                     * empty. The re-raise is left to the next pumpAllBodies( ) instead - a read or
                     * a write completion, which is to say the next moment at which either the room
                     * or the source can really have changed
                     *
                     * The third condition is what keeps this from swallowing progress: an empty
                     * answer arriving on top of bytes a caller pushed unasked still pumps those
                     * bytes, and only a stream with genuinely nothing to place waits
                     */

                    return;
                }

                pumpBody( command.handle );
            }

            /**
             * @brief Places as much of a stream's upload into the session as it asks for, then
             * asks the layer above for more when it has room and nothing left to place
             *
             * THE PULL OF DESIGN 4.5 IS OBEYED HERE AND NOWHERE ELSE: bodyBytesWanted( ) is the
             * contract, and handing over more than it asks for is a BL_CHK in the engine. S5.1
             * carried that pull one hop further up, to ClientStreamEventSink::onBodyWanted( ) -
             * before it this loop could not ask the layer above for anything, so what a caller
             * handed over was held here until the windows took it, and a streaming upload was
             * buffered whole inside the driver
             *
             * The raise is AFTER the loop and not inside it, because what makes the event worth
             * having is that it is raised only when this stream has actually run dry: mid-loop
             * there is still pending upload to place and asking for more would refill the very
             * buffer the event exists to keep empty
             *
             * ONE ROUND TAKES AT MOST WHAT IS LEFT OF THE FIRST BLOCK, and the next one goes on with the
             * block behind it. The engine joins what it is handed until it has a frame's worth, so the
             * frames do not show where a block ended. Whether a piece is the last one is judged over
             * all the blocks. A waiting request has no stream to place anything in, so for it nothing
             * happens until it is opened
             */

            void pumpBody( SAA_in const stream_handle_t handle )
            {
                const auto it = m_streams.find( handle );

                if( it == m_streams.end() || ! m_session || 0U == it -> second.streamId )
                {
                    return;
                }

                auto& state = it -> second;

                while( ! state.isEndQueued )
                {
                    const auto wanted = m_session -> bodyBytesWanted( state.streamId );

                    const auto front = state.upload.front();

                    const auto take = std::min< std::size_t >( wanted, front.second );

                    const bool isLast =
                        state.uploadEnded && take == state.upload.size();

                    if( 0U == take && ! isLast )
                    {
                        break;
                    }

                    m_session -> provideBody(
                        state.streamId,
                        0U == take ? nullptr : front.first,
                        take,
                        isLast
                        );

                    state.upload.consume( take );

                    if( isLast )
                    {
                        state.isEndQueued = true;
                        break;
                    }

                    if( 0U == take )
                    {
                        break;
                    }
                }

                raiseBodyWanted( handle );
            }

            /**
             * @brief Asks this stream's request for more body, when there is room for it
             *
             * Four conditions, and each one is load-bearing. The stream must still have an upload
             * coming ( uploadEnded is set at submit( ) for a request with no BodySource, so a
             * buffered body is never pulled ); nothing may be waiting to be placed, or the pull
             * would refill a buffer which is not yet empty; there must be room in the windows to
             * send into, since an event raised with nothing wanted only moves the wait; and no
             * pull may already be outstanding, which is what bounds the driver to AT MOST ONE
             * un-placed chunk per stream and is the whole reason this is a request/answer and not
             * a notification
             *
             * The sink call goes out on the strand, like every other delivery in this file: it
             * appends to the request's mailbox and returns ( design 5.2 rule L3 ), so it re-enters
             * nothing and takes no lock of the layer above
             */

            void raiseBodyWanted( SAA_in const stream_handle_t handle )
            {
                const auto it = m_streams.find( handle );

                if( it == m_streams.end() || ! m_session || 0U == it -> second.streamId )
                {
                    return;
                }

                auto& state = it -> second;

                if(
                    state.isEndQueued ||
                    state.uploadEnded ||
                    state.isBodyWantedOutstanding ||
                    ! state.upload.empty()
                    )
                {
                    return;
                }

                const auto wanted = m_session -> bodyBytesWanted( state.streamId );

                if( 0U == wanted || ! state.sink )
                {
                    return;
                }

                /*
                 * The sink is copied out and the flag is set BEFORE the call, so that neither
                 * depends on 'state' surviving it - every other delivery in this file takes the
                 * sink by value for the same reason
                 */

                const auto sink = state.sink;

                state.isBodyWantedOutstanding = true;

                sink -> onBodyWanted( handle, wanted );
            }

            void pumpAllBodies()
            {
                /*
                 * A completed write is where the windows can have moved, so every stream with
                 * something left is offered to the session again. The handles are copied first
                 * because pumpBody( ) is free to change the table
                 */

                std::vector< stream_handle_t > handles;

                handles.reserve( m_streams.size() );

                for( auto it = m_streams.begin(); it != m_streams.end(); ++it )
                {
                    if( ! it -> second.isEndQueued )
                    {
                        handles.push_back( it -> first );
                    }
                }

                for( std::size_t i = 0U; i < handles.size(); ++i )
                {
                    pumpBody( handles[ i ] );
                }
            }

            /*************************************************************************************
             * Delivering to a request - design 5.2 rule L3
             */

            /**
             * @brief The regular fields of a decoded block, as http::HeaderList holds them
             *
             * The pseudo-headers are dropped and not renamed: http::HeaderList refuses a colon in
             * a field name by design (3.5), the status travels as its own parameter for exactly
             * that reason (S2.6), and a response carries no other pseudo-header the session would
             * have let through
             */

            static auto headerListOf( SAA_in const http2::HpackFieldList& fields ) -> http::HeaderList
            {
                http::HeaderList headers;

                for( std::size_t i = 0U; i < fields.size(); ++i )
                {
                    const auto& name = fields[ i ].name();

                    if( ! name.empty() && ':' == name[ 0 ] )
                    {
                        continue;
                    }

                    headers.append(
                        cpp::copy( name ),
                        cpp::copy( fields[ i ].value() )
                        );
                }

                return headers;
            }

            /**
             * @brief One DATA payload in its own block - the copy design 5.1 budgets for
             *
             * The engine's own SessionEvent carries the payload as a std::string and frontEvent( )
             * hands it out by const reference, so it cannot be moved from; that copy is S3.1's
             * shape and moving it would be a change to landed core. What this driver owns is
             * exactly one copy, and it is this one
             *
             * THE BLOCK IS ASKED FOR AT THE PAYLOAD'S SIZE. It used to be asked for at
             * max( payload, defaultCapacity( ) ) - 1 MiB for any frame smaller than that - and with
             * no pool configured every frame, a one-byte frame included, was a fresh allocation of
             * that size: the stream window bounds the octets a stalled sink holds, not the
             * allocations made for them. A configured pool is still asked first, and a pooled
             * block too small for the payload is replaced below. The sink reads the same bytes
             * either way; only the capacity behind them changes. An empty payload never gets here
             * - onDataEvent( ) returns first - which matters, because DataBlock makes a zero
             * capacity its 1 MiB default
             */

            auto blockOf( SAA_in const std::string& payload ) -> om::ObjPtr< data::DataBlock >
            {
                auto block = data::DataBlock::get( m_h2config.dataBlocksPool, payload.size() );

                if( block -> capacity() < payload.size() )
                {
                    /*
                     * A block which came out of the pool is whatever size it was made, and a peer
                     * may advertise a frame size larger than that. Through get( ), not the
                     * constructor: a block the constructor makes has size( ) == capacity( ), and
                     * write( ) below appends at size( ) - get( ) resets both, as it did above
                     */

                    block = data::DataBlock::get( nullptr /* dataBlocksPool */, payload.size() );
                }

                if( ! payload.empty() )
                {
                    block -> write( payload.c_str(), payload.size() );
                }

                return block;
            }

            /**
             * @brief What one closed stream means to the layer above
             *
             * A default constructed code means it ended normally, which is what the sink's
             * contract says. Everything else is a diagnosis and not a decision - the decision the
             * pool makes is carried by the retryable flag beside it
             *
             * CANCEL can be ours, or the server's. Only the first one is told with the code of a
             * cancel, by which a caller knows its own
             */

            static auto errorCodeOf(
                SAA_in          const http2::SessionEvent&                      event,
                SAA_in          const bool                                      isCancelled
                )
                -> eh::error_code
            {
                if( http2::Globals::ERROR_CODE_NO_ERROR == event.errorCode )
                {
                    return event.isMessageComplete ?
                        eh::error_code() :
                        eh::errc::make_error_code( eh::errc::connection_aborted );
                }

                if( http2::Globals::ERROR_CODE_CANCEL == event.errorCode )
                {
                    return isCancelled ?
                        eh::error_code( asio::error::operation_aborted ) :
                        eh::errc::make_error_code( eh::errc::connection_aborted );
                }

                if( http2::Globals::ERROR_CODE_REFUSED_STREAM == event.errorCode )
                {
                    return eh::errc::make_error_code( eh::errc::connection_refused );
                }

                return eh::errc::make_error_code( eh::errc::protocol_error );
            }

            /*************************************************************************************
             * Why a request failed - ClientStreamEventSink::onFailure( ). Each request gets an exception
             * of its own, the links of its chain included, since it goes to another thread ( OwnFailure )
             */

            /**
             * @brief The engine closed one stream: a reset, or a response which breaks the rules. Where the engine has
             * thrown an exception for it, that is behind this one
             */

            static auto makeStreamCause(
                SAA_in              const std::uint32_t                         errorCode,
                SAA_in              const std::uint32_t                         streamId,
                SAA_in              const std::string&                          reason,
                SAA_in_opt          const std::exception_ptr&                   exceptionOfTheEngine
                )
                -> std::exception_ptr
            {
                Http2StreamException exception;

                exception
                    << eh::errinfo_http2_error_code( errorCode )
                    << eh::errinfo_http2_stream_id( streamId );

                if( exceptionOfTheEngine )
                {
                    exception << eh::errinfo_nested_exception_ptr(
                        httpclient::OwnFailure::copyOf( exceptionOfTheEngine )
                        );
                }

                return std::make_exception_ptr(
                    BL_EXCEPTION(
                        exception,
                        resolveMessage(
                            BL_MSG()
                                << "The HTTP/2 stream was closed with "
                                << http2::Globals::errorCodeToString( errorCode )
                                << ": "
                                << reason
                            )
                        )
                    );
            }

            /**
             * @brief The server's GOAWAY. Its text can be sensitive (RFC 9113 6.8): it is an error info of its own,
             * and never a part of a message or of a line in the log
             */

            auto makeGoAwayCause() const -> std::exception_ptr
            {
                Http2ProtocolException exception;

                exception
                    << eh::errinfo_http2_error_code( m_goAway.errorCode )
                    << eh::errinfo_http2_goaway_last_stream_id( m_goAway.lastStreamId );

                if( ! m_goAway.debugData.empty() )
                {
                    exception << eh::errinfo_http2_debug_data( m_goAway.debugData );
                }

                return std::make_exception_ptr(
                    BL_EXCEPTION(
                        exception,
                        resolveMessage(
                            BL_MSG()
                                << "The server ended the HTTP/2 connection with GOAWAY and the code "
                                << http2::Globals::errorCodeToString( m_goAway.errorCode )
                            )
                        )
                    );
            }

            /**
             * @brief The engine's connection error, for the requests and for the failure of this task
             */

            auto makeConnectionErrorCause() const -> std::exception_ptr
            {
                Http2ProtocolException exception;

                exception << eh::errinfo_http2_error_code( m_connectionErrorCode );

                if( m_connectionErrorException )
                {
                    exception << eh::errinfo_nested_exception_ptr(
                        httpclient::OwnFailure::copyOf( m_connectionErrorException )
                        );
                }

                return std::make_exception_ptr(
                    BL_EXCEPTION(
                        exception,
                        resolveMessage( BL_MSG() << "The HTTP/2 connection failed: " << m_connectionErrorReason )
                        )
                    );
            }

            /**
             * @brief Why a request which ends with its connection failed, or null where only the failure of this
             * task can say it: the request task finds that one by itself
             *
             * What the server did last is not always what ended the connection: behind a GOAWAY its close was to be
             * expected, and the GOAWAY has the reason
             *
             * @param isAnswered whether the final header block of the response has come
             */

            auto connectionCause( SAA_in const bool isAnswered ) const -> std::exception_ptr
            {
                if( m_hasConnectionError )
                {
                    return makeConnectionErrorCause();
                }

                if( m_goAway.isReceived )
                {
                    return makeGoAwayCause();
                }

                if( ConnectionEnd::None == m_connectionEnd )
                {
                    return nullptr;
                }

                return std::make_exception_ptr(
                    BL_EXCEPTION(
                        Http2ProtocolException(),
                        ConnectionEnd::PingNotAnswered == m_connectionEnd ?
                            "The server did not answer a PING, so the connection was given up" :
                            isAnswered ?
                                "The server closed the connection in the middle of the response" :
                                "The server closed the connection before it answered"
                        )
                    );
            }

            /**
             * @brief Answers a request which never reached a stream at all
             */

            void failSubmission(
                SAA_inout           Command&                                    command,
                SAA_in              const eh::error_code&                       errorCode,
                SAA_in              const bool                                  isRetryable,
                SAA_in_opt          const std::exception_ptr&                   cause
                ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                if( command.sink )
                {
                    if( cause )
                    {
                        command.sink -> onFailure( command.handle, cause );
                    }

                    command.sink -> onClosed( command.handle, errorCode, isRetryable );
                }

                BL_NOEXCEPT_END()
            }

            /**
             * @brief Answers the submissions in a batch of commands which nobody will apply any more
             *
             * Answered rather than dropped: a request whose command never reached the table was never
             * written, so it is provably unprocessed and the layer above may replay it
             *
             * @param cause why, or null. Each gets a copy
             */

            void failSubmissions(
                SAA_inout           std::deque< Command >&                      commands,
                SAA_in_opt          const std::exception_ptr&                   cause
                ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                while( ! commands.empty() )
                {
                    auto& command = commands.front();

                    if( CommandKind::Submit == command.kind )
                    {
                        failSubmission(
                            command,
                            eh::errc::make_error_code( eh::errc::connection_aborted ),
                            true /* isRetryable */,
                            httpclient::OwnFailure::copyOf( cause )
                            );
                    }

                    commands.pop_front();
                }

                BL_NOEXCEPT_END()
            }

            /**
             * @brief Closes one stream out, or one waiting request, tells its sink and forgets it
             *
             * @param cause why it failed, or null where it did not or where nothing is known here
             */

            void closeStream(
                SAA_in              const stream_handle_t                       handle,
                SAA_in              const eh::error_code&                       errorCode,
                SAA_in              const bool                                  isRetryable,
                SAA_in_opt          const std::exception_ptr&                   cause = nullptr
                ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                const auto it = m_streams.find( handle );

                if( it == m_streams.end() )
                {
                    return;
                }

                const auto sink = it -> second.sink;

                if( 0U == it -> second.streamId )
                {
                    const auto pos = std::find( m_waiting.begin(), m_waiting.end(), handle );

                    if( pos != m_waiting.end() )
                    {
                        m_waiting.erase( pos );
                    }
                }
                else
                {
                    m_handles.erase( it -> second.streamId );
                }

                m_streams.erase( it );

                /*
                 * BEFORE THE SINK IS TOLD, AND NOT AFTER, because onClosed( ) is what gives the
                 * pool its slot back ( HttpClientRequestTaskImpl ) and the pool re-reads
                 * freeStreamSlots( ) in the same breath. Publishing afterwards leaves a window in
                 * which this driver reports a stream it has already closed out as open, and a
                 * release landing in that window is read by the pool at slotsInUse == 0 - the one
                 * moment it takes a reading as the peer's limit outright. The pool then stores a
                 * number one below the peer's and only another idle moment can raise it again.
                 *
                 * It also makes true what the pool's own comment says of this number, that it is
                 * stale HIGH while dispatches are in flight and never stale low
                 */

                publishFreeStreamSlots();

                if( sink )
                {
                    if( cause )
                    {
                        sink -> onFailure( handle, cause );
                    }

                    sink -> onClosed( handle, errorCode, isRetryable );
                }

                BL_NOEXCEPT_END()
            }

            /**
             * @brief Answers every waiting request, once the connection will open no stream any more -
             * nothing of them was sent, so each may go to another connection
             */

            void failWaitingStreams() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                while( ! m_waiting.empty() )
                {
                    closeStream(
                        m_waiting.front(),
                        eh::errc::make_error_code( eh::errc::connection_aborted ),
                        true /* isRetryable */,
                        connectionCause( false /* isAnswered */ )
                        );
                }

                BL_NOEXCEPT_END()
            }

            /**
             * @brief Closes every live stream, deciding retryability per stream
             *
             * Design 5.4's third limb is "the connection failed before any byte of the request was
             * written", and isHeadersProduced is exactly that fact: a request which waits has had
             * nothing of it put on the wire, so it is PROVABLY unprocessed and the layer above may
             * replay it. closeSubmissions( ) already says the same thing one step earlier, for a
             * command which never reached the table
             *
             * The flag is the conservative side of the line and not a guess: a block which WAS
             * handed to a write, and that write then failed part way, is not provably unwritten,
             * and such a stream stays non-retryable
             *
             * A STREAM WHOSE RESPONSE IS COMPLETE HAS NOT FAILED, whatever its connection came to. Its
             * upload can still be under way, since a server may answer before it has read the request
             * to its end (RFC 9113 8.1). It is told from what the SINK has been told and not from the
             * engine: when an exception cuts the delivery short, the engine knows of data the sink
             * never got
             */

            void closeAllStreamsUnwrittenRetryable(
                SAA_in              const eh::error_code&                       errorCode
                ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                while( ! m_streams.empty() )
                {
                    const auto it = m_streams.begin();

                    const auto handle = it -> first;

                    if( it -> second.isResponseEnded )
                    {
                        closeStream( handle, eh::error_code(), false /* isRetryable */ );

                        continue;
                    }

                    const bool isRetryable = ! it -> second.isHeadersProduced;

                    closeStream(
                        handle,
                        errorCode,
                        isRetryable,
                        connectionCause( it -> second.isAnswered )
                        );
                }

                BL_NOEXCEPT_END()
            }

            /*************************************************************************************
             * The session event queue, drained after every feed( ) and after every write
             */

            /**
             * @brief Delivers everything the engine has queued, and is RE-ENTRANT BY DESIGN
             *
             * Dispatching an event can drive the connection far enough to produce more of them -
             * the last stream closing is what starts the graceful close, and the GOAWAY that queues
             * reaps whatever is left. Without the guard the inner drain would consume the very
             * event the outer loop is still holding a reference to, and the outer popEvent( ) would
             * then be asked for an event which no longer exists; the engine says so out loud, which
             * is how this was found rather than lived with
             *
             * The reference dispatchEvent( ) holds stays valid because only this loop ever pops and
             * because appending to a std::deque does not invalidate references to its elements
             */

            void drainSessionEvents()
            {
                if( m_isDrainingEvents )
                {
                    return;
                }

                m_isDrainingEvents = true;

                BL_SCOPE_EXIT(
                    {
                        m_isDrainingEvents = false;
                    }
                    );

                while( m_session -> hasEvents() )
                {
                    dispatchEvent( m_session -> frontEvent() );

                    m_session -> popEvent();
                }
            }

            void dispatchEvent( SAA_in const http2::SessionEvent& event )
            {
                switch( event.type.value() )
                {
                    case http2::SessionEventType::Headers:

                        onHeadersEvent( event );
                        break;

                    case http2::SessionEventType::Data:

                        onDataEvent( event );
                        break;

                    case http2::SessionEventType::StreamClosed:

                        onStreamClosedEvent( event );
                        break;

                    case http2::SessionEventType::SettingsReceived:

                        /*
                         * The peer has spoken, whether or not its SETTINGS named a concurrency
                         * limit - which is the fact publishFreeStreamSlots( ) needs and which the
                         * session's peerLimitsConcurrentStreams( ) does not answer
                         */

                        m_isPeerSettingsSeen = true;

                        publishFreeStreamSlots();
                        break;

                    case http2::SessionEventType::SettingsAcknowledged:

                        chkDisarmSettingsTimer();
                        break;

                    case http2::SessionEventType::PingAcknowledged:

                        /*
                         * Every read says that the server is there, and the one which brought this has
                         * ended the wait for it - see endLivenessCheck( )
                         */

                        break;

                    case http2::SessionEventType::GoAwayReceived:

                        onGoAwayReceived( event );
                        break;

                    case http2::SessionEventType::ConnectionError:

                        onConnectionErrorEvent( event );
                        break;

                    default:

                        break;
                }
            }

            auto sinkOf( SAA_in const std::uint32_t streamId ) const
                -> om::ObjPtrCopyable< httpclient::ClientStreamEventSink >
            {
                const auto handleIt = m_handles.find( streamId );

                if( handleIt == m_handles.end() )
                {
                    return nullptr;
                }

                const auto it = m_streams.find( handleIt -> second );

                return it == m_streams.end() ? nullptr : it -> second.sink;
            }

            auto handleOf( SAA_in const std::uint32_t streamId ) const NOEXCEPT -> stream_handle_t
            {
                const auto handleIt = m_handles.find( streamId );

                return handleIt == m_handles.end() ?
                    httpclient::ClientConnection::INVALID_STREAM_HANDLE : handleIt -> second;
            }

            /**
             * @brief Remembers what the sink has been told, behind the delivery: that the server has just
             * spoken on this stream, and whether this was the end of its response
             */

            void onDelivered( SAA_in const http2::SessionEvent& event )
            {
                const auto it = m_streams.find( handleOf( event.streamId ) );

                if( it == m_streams.end() )
                {
                    return;
                }

                it -> second.readsSeen = m_reads.value();

                if( http2::SessionEventType::Headers == event.type && ! event.isInformational )
                {
                    it -> second.isAnswered = true;
                }

                if( event.endStream )
                {
                    it -> second.isResponseEnded = true;
                }
            }

            void onHeadersEvent( SAA_in const http2::SessionEvent& event )
            {
                const auto sink = sinkOf( event.streamId );

                if( ! sink )
                {
                    return;
                }

                const auto handle = handleOf( event.streamId );

                if( event.isTrailers )
                {
                    sink -> onTrailers( handle, headerListOf( event.fields ) );

                    onDelivered( event );

                    return;
                }

                sink -> onHeaders(
                    handle,
                    event.status,
                    headerListOf( event.fields ),
                    event.isInformational
                    );

                onDelivered( event );
            }

            void onDataEvent( SAA_in const http2::SessionEvent& event )
            {
                const auto sink = sinkOf( event.streamId );

                if( ! sink )
                {
                    return;
                }

                if( event.data.empty() )
                {
                    /*
                     * An empty DATA frame carries only END_STREAM, and the closure which follows
                     * is what says so - there is nothing to deliver
                     */

                    onDelivered( event );

                    return;
                }

                sink -> onData( handleOf( event.streamId ), blockOf( event.data ) );

                onDelivered( event );
            }

            void onStreamClosedEvent( SAA_in const http2::SessionEvent& event )
            {
                const auto handle = handleOf( event.streamId );

                if( httpclient::ClientConnection::INVALID_STREAM_HANDLE == handle )
                {
                    return;
                }

                if( m_session -> isClosed() )
                {
                    /*
                     * The engine has ended the connection. It closes the streams first and reports the
                     * connection error behind them, and the state is published BEFORE ANYBODY IS
                     * ANSWERED: the request task reads it when it applies onClosed( ), as it does on
                     * every other ending
                     */

                    publishState( ConnectionState::Draining );
                }

                const bool isCancelled = m_streams.find( handle ) -> second.isCancelled;

                const auto errorCode = errorCodeOf( event, isCancelled );

                closeStream(
                    handle,
                    errorCode,
                    event.isRetryable,
                    errorCode && ! isCancelled ?
                        (
                            m_goAway.isReceived && event.streamId > m_goAway.lastStreamId ?
                                makeGoAwayCause() :
                                makeStreamCause( event.errorCode, event.streamId, event.reason, event.exception )
                        ) :
                        nullptr
                    );

                /*
                 * An end of the connection is left to the event of the connection error, which knows the reason
                 */

                if( ! m_session -> isClosed() )
                {
                    chkStreamsDrained();
                }
            }

            /**
             * @brief What follows once a stream or a waiting request has been closed out: with nothing
             * left the connection is idle, and if it is draining it is done
             */

            void chkStreamsDrained()
            {
                chkArmIdleTimer();

                if( m_streams.empty() && ConnectionState::Draining == m_connectionState.load() )
                {
                    /*
                     * The GOAWAY drain of design 5.1: in-flight streams at or below the peer's
                     * last-stream-id were allowed to finish, and the last of them just has
                     */

                    closeGracefully();
                }
            }

            /**
             * @brief The server ends the connection. The streams above its last stream id are closed by the events
             * which follow this one
             *
             * With several of them the last id is always the latest one's, which the engine has taken for the smallest
             * so far. The code and the text are the latest one's too, but a GOAWAY which says that all is well does not
             * take the place of one which said what went wrong
             */

            void onGoAwayReceived( SAA_in const http2::SessionEvent& event )
            {
                if(
                    http2::Globals::ERROR_CODE_NO_ERROR != event.errorCode ||
                    http2::Globals::ERROR_CODE_NO_ERROR == m_goAway.errorCode
                    )
                {
                    m_goAway.errorCode = event.errorCode;
                    m_goAway.debugData = PeerText::printable( event.debugData, MAX_DEBUG_DATA_SIZE );
                }

                m_goAway.isReceived = true;
                m_goAway.lastStreamId = event.lastStreamId;

                publishState( ConnectionState::Draining );

                publishFreeStreamSlots();

                failWaitingStreams();

                if( m_streams.empty() )
                {
                    closeGracefully();
                }
            }

            void onConnectionErrorEvent( SAA_in const http2::SessionEvent& event )
            {
                BL_LOG(
                    Logging::debug(),
                    BL_MSG()
                        << "An HTTP/2 connection to '"
                        << base_type::key().host
                        << "' failed: "
                        << event.reason
                    );

                /*
                 * The session has already queued its GOAWAY and closed every stream it knew about,
                 * so what is left is to let that GOAWAY out and then shut down. The streams were
                 * answered by the StreamClosed events which preceded this one
                 *
                 * The CONNECTION, however, did not end because it was done, and the pool must not
                 * be told it did - so the reason is remembered and thrown from closeNow( ),
                 * AFTER the GOAWAY which RFC 9113 5.4.1 asks for has gone out. Throwing here would
                 * take the task down with the GOAWAY still in the queue
                 */

                publishState( ConnectionState::Draining );

                m_isCloseWhenDrained = true;
                m_hasConnectionError = true;
                m_connectionErrorCode = event.errorCode;
                m_connectionErrorReason = event.reason;
                m_connectionErrorException = event.exception;

                closeSubmissions();

                cancelKeepAliveTimers();
                cancelIdleTimer();

                armDrainDeadline();
            }

            /*************************************************************************************
             * The read loop
             */

            /**
             * @brief Arms the read which is in flight for the whole life of this connection
             *
             * THE SCOPE GUARD IS THE ACCOUNTING'S, NOT THE SOCKET'S, and it is the shape every one
             * of this class's eight beginOperation( ) sites carries. An operation which was begun
             * and then never started has to be given back here or the pending count never reaches
             * zero again - and a task whose count cannot reach zero can never take its terminal
             * path, which is a hang rather than a failure. What can throw is the same at every
             * site: the allocation the initiating call makes, since asio reports I/O failure
             * through the handler
             *
             * IT GIVES THE OPERATION BACK AND LETS THE EXCEPTION PASS; IT DOES NOT COMPLETE IT, which is
             * where this departs from h1's catch. Completing inline is safe only where the count cannot
             * reach zero, and ONE of these eight sites refutes that: onProtocolNegotiated( ) runs
             * under the establisher's task lock with the count at ZERO, and pumpWrites( ) arms the
             * SETTINGS deadline through chkArmSettingsTimer( ) BEFORE it begins the write.
             * Completing an operation there would drive the count to zero, take the terminal path
             * and call notifyReady( ), which re-acquires the task lock the handler already holds
             * and is not recursive. A self-deadlock, not a style question
             *
             * ONE SITE IS ENOUGH TO RULE THE SHAPE OUT, and once two shapes would be needed the
             * one that is safe everywhere is the better design: the settings timer's safety rests
             * on nothing but the order inside pumpWrites( ), which a reorder could take away in
             * silence. One more site can be reached from the negotiation chain with the count at zero:
             * a request which waits there is closed when it was cancelled, and chkStreamsDrained( )
             * then arms the idle timer. Giving the operation back is right for it as well.
             * postCommand( ), the eighth, holds no task lock and is its own case: it CAN begin at zero,
             * and its own guard says what that costs
             *
             * h1 IS NOT THE COUNTER-EXAMPLE IT LOOKS LIKE. Its scheduleRead( ) reached from
             * scheduleTask( ) with the count at zero was the defect design 4 records as A4; it now
             * runs only inside handlers, whose own operation keeps the count above zero
             *
             * Giving it back decides nothing beyond a terminal which is ALREADY DUE
             * (MultiOperationTask.h), so it is safe at every site, and the throw then takes
             * exactly the route it took before the guard existed
             */

            void scheduleRead()
            {
                if( base_type::isClosing() )
                {
                    return;
                }

                base_type::beginOperation();

                auto guard = BL_SCOPE_GUARD(
                    {
                        base_type::abandonOperation();
                    }
                    );

                base_type::getStream().async_read_some(
                    asio::buffer( m_readBlock -> begin(), m_readBlock -> capacity() ),
                    cpp::bind(
                        &this_type::onRead,
                        self_ref_t::acquireRef( this ),
                        asio::placeholders::error,
                        asio::placeholders::bytes_transferred
                        )
                    );

                guard.dismiss();
            }

            /**
             * @brief Whether an error code means the peer ended the conversation
             *
             * operation_aborted is deliberately NOT here: it is what our own initiateClose( ) and
             * an external cancelTask( ) produce, and design 3.2's accounting is what tells those
             * two apart
             */

            bool isPeerClosed( SAA_in const eh::error_code& ec ) NOEXCEPT
            {
                /*
                 * The question here is whether the conversation is OVER, not whether it ended
                 * tidily, so this is net::isPeerClosedErrorCode() and not the orderly variant - a
                 * reset connection is just as finished as a closed one, and the read loop has
                 * nothing left to do either way
                 *
                 * The codes themselves are net's to know, and deliberately not compared here: the
                 * peer ending the conversation reaches us as eof, as connection_reset or - on
                 * Windows, once a reset follows the peer's FIN - as connection_aborted, and which of
                 * those it is depends on the platform and on timing rather than on anything HTTP/2
                 * does. The connection_aborted case is what failed this driver roughly one run in
                 * eight on Windows until it was added, against a peer our own shutdown_both reset -
                 * see core/NetUtils.h and notes/plans/issues/windows-peer-close-error-codes-record.md
                 *
                 * operation_aborted is not in either set, which is what keeps the distinction
                 * above working: it is what our own initiateClose( ) and an external cancelTask( )
                 * produce, and design 3.2's accounting is what tells those two apart
                 *
                 * The truncation is asked of the stream policy because which codes mean a
                 * truncated TLS stream is knowledge the policy owns and the transport does not
                 */

                return net::isPeerClosedErrorCode( ec ) || base_type::isStreamTruncationError( ec );
            }

            /**
             * @brief Whether a WRITE's error code means the peer ended the conversation
             *
             * A SEPARATE QUESTION FROM isPeerClosed( ), AND NOT A STYLISTIC ONE. That one is the
             * read-side pair and admits no broken_pipe on any platform, and broken_pipe is what a
             * send takes when a FIN preceded the peer's reset - a server which answers, half
             * closes and then closes with our upload unread. Asking the read-side pair on the
             * write path sent that ordinary ending to CHK_EC and failed the task
             *
             * NOT net::isPeerResetOnWriteErrorCode( ), which is the same family and the wrong
             * member: that one's subject is EVIDENCE - what a write's code proves about the read's
             * half - and it is isPeerClosedErrorCode( ) minus eof, so it refuses broken_pipe by
             * construction. The question here is routing only, since onWrite( ) draws no
             * conclusion from the code beyond whether to excuse it
             *
             * The truncation is asked of the stream policy for the same reason isPeerClosed( )
             * asks it: this class is instantiated over TLS, and which codes mean a truncated TLS
             * stream is knowledge the policy owns and the transport does not
             */

            bool isPeerClosedOnWrite( SAA_in const eh::error_code& ec ) NOEXCEPT
            {
                return net::isPeerClosedOnWriteErrorCode( ec )
                    || base_type::isStreamTruncationError( ec );
            }

            void onRead(
                SAA_in              const eh::error_code&                       ec,
                SAA_in              const std::size_t                           bytesTransferred
                ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN()

                if( ec )
                {
                    if( isPeerClosed( ec ) )
                    {
                        onPeerClosed();
                    }
                    else
                    {
                        BL_TASKS_HANDLER_CHK_EC( ec );
                    }
                }
                else
                {
                    /*
                     * A cancel which comes while a read has completed and this handler waits for its turn
                     * finds no read to reap. It is answered here, or the read which is armed below would
                     * go on until the peer ends it
                     */

                    BL_TASKS_HANDLER_CHK_CANCEL_IMPL()

                    ++m_reads.lvalue();

                    endLivenessCheck();

                    m_session -> feed(
                        reinterpret_cast< const std::uint8_t* >( m_readBlock -> begin() ),
                        bytesTransferred,
                        now()
                        );

                    drainSessionEvents();

                    applyCommands();

                    pumpAllBodies();

                    chkArmSettingsTimer();

                    openWaitingStreams();

                    pumpWrites();

                    scheduleRead();
                }

                BL_TASKS_HANDLER_END_MULTIOP()
            }

            /**
             * @brief The peer went away without a GOAWAY, or after one
             *
             * A stream whose header block reached a write may have been processed, so it is not
             * provably unprocessed and it is not retryable - that is the rule of design 5.4 and
             * not a pessimism. A stream whose block never reached one is the rule's third limb and
             * IS retryable, which is what closeAllStreamsUnwrittenRetryable( ) decides per stream.
             * A stream the peer DID prove unprocessed, by putting it above a GOAWAY's
             * last-stream-id, was already closed with its retryable flag when the GOAWAY arrived
             */

            void onPeerClosed()
            {
                m_connectionEnd = ConnectionEnd::PeerClosed;

                publishState( ConnectionState::Draining );

                closeAllStreamsUnwrittenRetryable(
                    eh::errc::make_error_code( eh::errc::connection_aborted )
                    );

                closeSubmissions();

                cancelTimers();

                closeNow();
            }

            /*************************************************************************************
             * The write pump - exactly one write in flight
             */

            /**
             * @brief Hands the opening's record to off-strand readers - the one write of m_opening,
             * then its flag
             *
             * AT MOST ONCE PER CONNECTION: captureOpening( ) publishes when the opening is over or
             * past its bound, and its record moves here as it does, so nothing captures afterwards.
             * The assertion is the tripwire for a route which would publish twice, as
             * publishNegotiated( )'s is (ClientConnectionTaskBase.h)
             */

            void publishOpening()
            {
                BL_ASSERT( ! m_isOpeningPublished.load() );

                m_opening = std::move( m_openingUnderway );

                m_isOpeningPublished.store( true );
            }

            /**
             * @brief Adds what is about to go out to the opening's record, and publishes the record
             * once the opening is over (httpclient::ConnectionOpening; the L7-G note, 3.2)
             *
             * The opening is the client preface and every frame up to and including the one which
             * ends the first request's header block. produce( ) writes whole frames - the control
             * frames, then the header blocks, then DATA - so that frame is found by walking this
             * write's frames, and nothing after it is kept: not the request's DATA, which can be
             * large and is the caller's, and not a later request's headers
             *
             * Usually the first write holds all of it (the class note's one opening write). When no
             * request was waiting at the negotiation, the first write ends before any HEADERS and
             * the capture runs on into the write which carries the first; what went out between -
             * a SETTINGS ACK, a PING ACK - is kept as it went out, and the fingerprint reader skips
             * it
             *
             * An opening which grows past the bound keeps nothing and is published as such, so a
             * report reads "not available" rather than a part of it
             */

            void captureOpening()
            {
                if( ! m_openingUnderway )
                {
                    return;
                }

                auto& bytes = m_openingUnderway -> http2Opening;

                const auto& preface = http2::Globals::g_connectionPreface;

                std::size_t pos = 0U;

                if(
                    bytes.empty() &&
                    m_writeBuffer.size() >= preface.size() &&
                    std::equal( preface.begin(), preface.end(), m_writeBuffer.begin() )
                    )
                {
                    pos = preface.size();
                }

                std::size_t kept = m_writeBuffer.size();
                bool isOpeningOver = false;

                while( pos + http2::Globals::FRAME_HEADER_SIZE <= m_writeBuffer.size() )
                {
                    const auto header = http2::FrameCodec::parseFrameHeader( &m_writeBuffer[ pos ] );

                    const std::size_t end =
                        pos +
                        static_cast< std::size_t >( http2::Globals::FRAME_HEADER_SIZE ) +
                        static_cast< std::size_t >( header.length.value() );

                    if( end > m_writeBuffer.size() )
                    {
                        /*
                         * Not reached: produce( ) writes whole frames. Kept whole, the write is
                         * the reader's to judge
                         */

                        break;
                    }

                    const bool isHeaderBlockFrame =
                        http2::Globals::FRAME_TYPE_HEADERS == header.type.value() ||
                        http2::Globals::FRAME_TYPE_CONTINUATION == header.type.value();

                    const bool isEndHeaders =
                        0U != ( header.flags.value() & http2::Globals::FRAME_FLAG_END_HEADERS );

                    if( isHeaderBlockFrame && isEndHeaders )
                    {
                        kept = end;
                        isOpeningOver = true;

                        break;
                    }

                    pos = end;
                }

                if( bytes.size() + kept > httpclient::ConnectionOpening::MAX_HTTP2_OPENING_SIZE )
                {
                    std::vector< std::uint8_t >().swap( bytes );

                    m_openingUnderway -> http2State = httpclient::ConnectionOpening::Http2Opening::OverBound;

                    publishOpening();

                    return;
                }

                bytes.insert(
                    bytes.end(),
                    m_writeBuffer.begin(),
                    m_writeBuffer.begin() + static_cast< std::ptrdiff_t >( kept )
                    );

                if( isOpeningOver )
                {
                    m_openingUnderway -> http2State = httpclient::ConnectionOpening::Http2Opening::Captured;

                    publishOpening();
                }
            }

            /**
             * @brief Called immediately before each async_write with what is about to go out
             *
             * Virtual because nothing on the wire can distinguish one write from two - TCP does
             * not preserve write boundaries - so the opening write being ONE write is only
             * checkable from in here. Default does nothing
             */

            virtual void onWriteScheduled( SAA_in const http2::Session::wire_buffer_t& buffer )
            {
                BL_UNUSED( buffer );
            }

            void pumpWrites()
            {
                if( m_isWriteInFlight || base_type::isClosing() || ! m_session )
                {
                    return;
                }

                if( ! m_session -> wantsWrite() )
                {
                    chkFinishClose();

                    return;
                }

                m_writeBuffer.clear();

                m_session -> produce( m_writeBuffer, now() );

                /*
                 * produce( ) takes the WHOLE header block queue, so every open stream has its headers
                 * in the buffer which is about to go on the wire
                 */

                for( auto it = m_streams.begin(); it != m_streams.end(); ++it )
                {
                    if( 0U != it -> second.streamId && ! it -> second.isHeadersProduced )
                    {
                        it -> second.isHeadersProduced = true;
                        it -> second.readsSeen = m_reads.value();
                    }
                }

                if( m_writeBuffer.empty() )
                {
                    chkFinishClose();

                    return;
                }

                chkArmSettingsTimer();

                captureOpening();

                onWriteScheduled( m_writeBuffer );

                m_isWriteInFlight = true;

                base_type::beginOperation();

                auto guard = BL_SCOPE_GUARD(
                    {
                        /*
                         * The accounting guard of scheduleRead( ). m_isWriteInFlight goes back with
                         * the operation - no handler is owed, which is the premise this guard already
                         * rests on - and what it costs if it does not is initiateClose( ): the flag is
                         * that function's gate for the FORCEFUL shutdown, so a write which never
                         * started would take the FAILURE close's close_notify with it - no deliberate
                         * close can follow a recorded first error. Not, as this comment first said, a
                         * later pump being refused: the epilog closes and every pump returns at its head
                         */

                        m_isWriteInFlight = false;

                        base_type::abandonOperation();
                    }
                    );

                asio::async_write(
                    base_type::getStream(),
                    asio::buffer( &m_writeBuffer[ 0 ], m_writeBuffer.size() ),
                    cpp::bind(
                        &this_type::onWrite,
                        self_ref_t::acquireRef( this ),
                        asio::placeholders::error,
                        asio::placeholders::bytes_transferred
                        )
                    );

                guard.dismiss();
            }

            void onWrite(
                SAA_in              const eh::error_code&                       ec,
                SAA_in              const std::size_t                           bytesTransferred
                ) NOEXCEPT
            {
                BL_UNUSED( bytesTransferred );

                BL_TASKS_HANDLER_BEGIN()

                /*
                 * A peer close is EXCUSED here and classified nowhere: the conversation can end
                 * while a write is outstanding just as easily as while a read is, and the whole of
                 * this handler's answer to that is to say nothing and leave the ending to onRead( )
                 *
                 * This used to be BL_TASKS_HANDLER_BEGIN_CHK_EC( ), which turns any error into an
                 * exception, so a peer which went away while we still had a frame in flight failed
                 * the whole task with a diagnostic identical to the one a genuine write error
                 * produces. onRead( ) had asked isPeerClosed( ) since the beginning; the write
                 * path simply never did, which made the classification depend on which handler the
                 * ending happened to reach first
                 *
                 * WHY IT DECLINES RATHER THAN CALLING onPeerClosed( ), which is what it did until
                 * this arm was corrected, and it is NOT that the call is redundant. onPeerClosed( )
                 * takes no error code and every step of it is code-free, so the write side
                 * contributes no information by calling it - whatever it would decide, the read
                 * decides identically one strand turn later. The only thing the write's call
                 * changes is WHEN, and earlier is strictly worse: onPeerClosed( ) empties
                 * m_streams through closeAllStreamsUnwrittenRetryable( ), after which sinkOf( )
                 * answers nullptr for every stream id, and onRead( )'s feed( ) - the one and only
                 * place in this class which feeds the session - then has nowhere to put what the
                 * reactor was already holding. A peer which answers, half closes and then closes
                 * with our upload unread had its ANSWER dropped that way and its stream reported
                 * connection_aborted and NOT retryable: told not to retry a request the server
                 * had already answered
                 *
                 * AND THE READ IS ALWAYS THERE TO DECIDE, which is what declining rests on -
                 * WHICHEVER of the two handlers runs first. That order is deliberately NOT relied
                 * on here: it belongs to the reactor and to the strand rather than to this class,
                 * and both cases end the same way.
                 *
                 *   - A read was armed when the ending landed, so its own handler is told, with
                 *     one of the codes isPeerClosed( ) admits.
                 *   - Or none was, and then the strand turn which issued this write arms one before
                 *     it ends. The two places no read is armed are onRead( )'s pump-then-arm pair and
                 *     onProtocolNegotiated( )'s, and this arm sets no flag which could gate the
                 *     scheduleRead( ) which follows.
                 *
                 * What the read is handed is an ending either way: after a FIN the recv( ) returns
                 * zero because tcp_fin( ) set SOCK_DONE, and after a bare reset the write consumed
                 * sk_err and RCV_SHUTDOWN makes it return zero as well - eof both times, measured
                 * on this platform in both orders
                 *
                 * AND A THIRD ANSWER AHEAD OF BOTH, which is the write this task's own teardown
                 * broke. initiateClose( ) shuts the send side down to reach a composed write no
                 * cancel can, so that write then fails - broken_pipe on POSIX, WSAESHUTDOWN on
                 * Windows, something else again through an ssl::stream. None of those is
                 * operation_aborted, which is the only code the accounting excuses, so without
                 * this arm the fix would turn a hang into a FAILED connection
                 *
                 * THE QUESTION IS THIS TASK'S STATE AND NOT THE CODE, for the reason above: the
                 * codes diverge by platform and by policy, our own closing state does not.
                 * isClosing( ) is true either deliberately - the case this exists for - or
                 * because a first error is already recorded, in which case this one would have
                 * been discarded anyway
                 *
                 * IT MUST COME FIRST, AND THE REASON IS THE CODE AND NOT A RE-ENTRY. broken_pipe
                 * is what our own shutdown_send produces on POSIX and it is exactly what the
                 * write-side predicate admits, so on our own teardown both questions answer yes
                 * together on every run and only the order says which one is TRUE. Nothing about
                 * the outcome turns on it while both arms do nothing - and that is precisely why
                 * it is written down: the order is what would have to hold if either arm ever
                 * gained a body, and an arm which drifted ahead would classify our own teardown as
                 * the peer's in silence
                 *
                 * What the earlier version of this comment said here - that reaching
                 * onPeerClosed( ) a second time would republish state and re-close streams - was
                 * false in both halves. publishState( ) is monotone and returns for any state at
                 * or below the current one, and closeAllStreamsUnwrittenRetryable( ) has already
                 * drained m_streams, so a second pass finds nothing to close
                 */

                m_isWriteInFlight = false;

                if( ec )
                {
                    if( base_type::isClosing() )
                    {
                        /*
                         * Our own teardown - nothing to report and nothing to do
                         */
                    }
                    else if( isPeerClosedOnWrite( ec ) )
                    {
                        /*
                         * The peer ended it, and onRead( ) is what classifies that ending - see
                         * above for why saying nothing here is the whole of the answer
                         *
                         * BUT NOTHING IS OPENED ANY MORE. A command which comes before that read would
                         * otherwise open a waiting request onto a connection which is dead, and it would
                         * lose its right to a retry; and the pool must not hand this connection out again.
                         * What is refused until then is told why
                         */

                        m_isPeerGoneOnWrite = true;
                        m_connectionEnd = ConnectionEnd::PeerClosed;

                        publishFreeStreamSlots();
                    }
                    else
                    {
                        BL_TASKS_HANDLER_CHK_EC( ec );
                    }
                }
                else
                {
                    /*
                     * BL_TASKS_HANDLER_BEGIN_CHK_EC( ) is BEGIN + CHK_EC + CHK_CANCEL_IMPL
                     * (TaskBase.h:165), and splitting the error check out of it above would
                     * otherwise drop the cancellation check with it. Without this a write which
                     * completed after requestCancel( ) set the flag, but before the posted socket
                     * shutdown lands, would drain events and schedule one more write instead of
                     * ending at once - bounded, since the shutdown runs next on the strand, but a
                     * silent change to a handler's contract. Http1ConnectionTask.h:932-937 spells
                     * it out the same way for the same reason
                     */

                    BL_TASKS_HANDLER_CHK_CANCEL_IMPL()

                    if( m_isPrefaceWritePending )
                    {
                        /*
                         * The preface is away, which is exactly where design 5.7's connect deadline
                         * ends - see onProtocolNegotiated( ) for why it is not disarmed there
                         */

                        m_isPrefaceWritePending = false;

                        base_type::cancelConnectDeadline();
                    }

                    /*
                     * produce( ) is what reaps a stream our own last frame closed, so its events are
                     * drained here as well as on the read path - a peer which says nothing further
                     * would otherwise leave that closure undelivered
                     */

                    drainSessionEvents();

                    applyCommands();

                    pumpAllBodies();

                    openWaitingStreams();

                    pumpWrites();
                }

                BL_TASKS_HANDLER_END_MULTIOP()
            }

            /*************************************************************************************
             * The connection level timers of design 5.7, every one of them on the strand
             */

            /**
             * @brief Arms the SETTINGS acknowledgement deadline while a frame of ours is unacked
             *
             * NOT a periodic tick. Session::onTimer( ) measures the deadline from the OLDEST
             * unacknowledged frame and this is armed as soon as one exists, so one expiry is
             * always at or after the engine's own deadline and the engine is the thing which
             * decides. A connection whose SETTINGS have been acknowledged therefore holds no timer
             * at all, which is what every steady-state connection is
             *
             * The value is SessionLimits::settingsTimeoutInSeconds and this task does not have a
             * second one - see the note on the reconciliation in design 5.7
             */

            void chkArmSettingsTimer()
            {
                if( ! m_session || base_type::isClosing() || m_isCloseWhenDrained )
                {
                    return;
                }

                if(
                    m_session -> isClosed() ||
                    0U == m_session -> unacknowledgedSettingsCount() ||
                    m_isSettingsTimerArmed
                    )
                {
                    return;
                }

                m_settingsTimer = base_type::createTimer();

                m_settingsTimer -> expires_from_now(
                    time::seconds(
                        static_cast< long >( m_session -> limits().settingsTimeoutInSeconds )
                        )
                    );

                m_isSettingsTimerArmed = true;

                base_type::beginOperation();

                auto guard = BL_SCOPE_GUARD(
                    {
                        /*
                         * The accounting guard of scheduleRead( ), and THE SITE THAT SETTLES ITS
                         * SHAPE: this one is reached from onProtocolNegotiated( ), through
                         * pumpWrites( ), with the count at zero and the task lock held
                         *
                         * The armed flag goes back with the operation - no handler is owed, so a later
                         * pump must be free to arm this deadline again
                         */

                        m_isSettingsTimerArmed = false;

                        base_type::abandonOperation();
                    }
                    );

                m_settingsTimer -> async_wait(
                    cpp::bind(
                        &this_type::onSettingsDeadline,
                        self_ref_t::acquireRef( this ),
                        asio::placeholders::error
                        )
                    );

                guard.dismiss();
            }

            void chkDisarmSettingsTimer() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                if( m_session && 0U != m_session -> unacknowledgedSettingsCount() )
                {
                    return;
                }

                if( m_settingsTimer )
                {
                    eh::error_code ec;

                    m_settingsTimer -> cancel( ec );
                }

                m_isSettingsTimerArmed = false;

                BL_NOEXCEPT_END()
            }

            void onSettingsDeadline( SAA_in const eh::error_code& ec ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN()

                m_isSettingsTimerArmed = false;

                if( isTimerExpired( ec ) && m_session && ! base_type::isClosing() )
                {
                    /*
                     * The engine decides, not this timer: onTimer( ) raises SETTINGS_TIMEOUT only
                     * when the oldest unacknowledged frame really has run out of time, and it
                     * queues the GOAWAY and the ConnectionError event which the drain below turns
                     * into a close
                     */

                    m_session -> onTimer( now() );

                    drainSessionEvents();

                    chkArmSettingsTimer();

                    pumpWrites();
                }

                BL_TASKS_HANDLER_END_MULTIOP()
            }

            /**
             * @brief The optional keepalive PING of design 5.7, and its reply deadline
             */

            void chkArmKeepAlive()
            {
                if(
                    ! isEnabled( m_h2config.keepAliveInterval ) ||
                    base_type::isClosing() ||
                    m_isCloseWhenDrained
                    )
                {
                    return;
                }

                m_keepAliveTimer = base_type::createTimer();

                m_keepAliveTimer -> expires_from_now( m_h2config.keepAliveInterval );

                base_type::beginOperation();

                auto guard = BL_SCOPE_GUARD(
                    {
                        /*
                         * The accounting guard of scheduleRead( )
                         */

                        base_type::abandonOperation();
                    }
                    );

                m_keepAliveTimer -> async_wait(
                    cpp::bind(
                        &this_type::onKeepAlive,
                        self_ref_t::acquireRef( this ),
                        m_keepAliveArming.arm(),
                        asio::placeholders::error
                        )
                    );

                guard.dismiss();
            }

            /**
             * @brief The keepalive's interval is over. It is a counted operation, as every timer here is, so
             * a late expiry does not return early (see TimerArming)
             */

            void onKeepAlive(
                SAA_in              const TimerArming::number_t                 number,
                SAA_in              const eh::error_code&                       ec
                ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN()

                if( isTimerExpired( ec ) && m_keepAliveArming.isCurrent( number ) && m_session )
                {
                    sendPing();

                    pumpWrites();
                }

                BL_TASKS_HANDLER_END_MULTIOP()
            }

            /**
             * @brief A request timed out, and since it last heard of its server nothing at all has come on
             * this connection. It takes no request until something does, and what has not been sent yet
             * keeps its right to go elsewhere
             *
             * How the server is asked is the profile's ( LivenessCheck ). applyCancel( ) sends the PING, behind
             * the reset of the stream; a keepalive's which is out already becomes the check, with the
             * deadline which it has. Without a PING there is nothing to wait for, so the connection is given
             * up: the streams which are left may end, and the last of them closes it
             */

            void beginLivenessCheck()
            {
                if( http2::LivenessCheck::NoPing == m_h2config.profile.livenessCheck )
                {
                    if( ConnectionState::Ready == m_connectionState.load() )
                    {
                        /*
                         * Behind an earlier such timeout, or a GOAWAY, it is on its way out already
                         */

                        BL_LOG(
                            Logging::debug(),
                            BL_MSG()
                                << "An HTTP/2 connection to '"
                                << base_type::key().host
                                << "' is given up, since a request timed out on it in silence"
                            );
                    }

                    publishState( ConnectionState::Draining );

                    failWaitingStreams();

                    return;
                }

                if( ! isEnabled( m_h2config.keepAlivePingReplyTimeout ) )
                {
                    /*
                     * Without a deadline a check would not end on a server which is gone
                     */

                    return;
                }

                m_isSuspect = true;

                publishFreeStreamSlots();
            }

            /**
             * @brief Something was read, so the server is there, whatever it said: a server whose answer to
             * the PING has to wait behind a large upload is not taken for a dead one
             *
             * The two flags are cleared together, here and nowhere else. The next silence then gets a PING
             * and a deadline of its own
             */

            void endLivenessCheck()
            {
                if( ! m_isPingOutstanding )
                {
                    return;
                }

                cancelPingDeadline();

                m_isPingOutstanding = false;
                m_isSuspect = false;

                publishFreeStreamSlots();

                chkArmKeepAlive();
            }

            /**
             * @brief Sends a PING and arms the deadline for the answer, unless one is out already, whose
             * deadline stands
             */

            void sendPing()
            {
                if( m_isPingOutstanding || m_isCloseWhenDrained || base_type::isClosing() )
                {
                    return;
                }

                std::uint8_t opaque[ 8 ] = { 0U };

                if( http2::LivenessCheck::ZeroPing != m_h2config.profile.livenessCheck )
                {
                    m_pingCounter = m_pingCounter.value() + 1U;

                    const auto value = m_pingCounter.value();

                    for( std::size_t i = 0U; i < sizeof( opaque ); ++i )
                    {
                        opaque[ i ] =
                            static_cast< std::uint8_t >( ( value >> ( 8U * ( 7U - i ) ) ) & 0xFFU );
                    }
                }

                m_session -> ping( opaque );

                m_isPingOutstanding = true;

                armPingDeadline();
            }

            void armPingDeadline()
            {
                if( ! isEnabled( m_h2config.keepAlivePingReplyTimeout ) )
                {
                    return;
                }

                m_pingDeadlineTimer = base_type::createTimer();

                m_pingDeadlineTimer -> expires_from_now( m_h2config.keepAlivePingReplyTimeout );

                base_type::beginOperation();

                auto guard = BL_SCOPE_GUARD(
                    {
                        /*
                         * The accounting guard of scheduleRead( )
                         */

                        base_type::abandonOperation();
                    }
                    );

                m_pingDeadlineTimer -> async_wait(
                    cpp::bind(
                        &this_type::onPingDeadline,
                        self_ref_t::acquireRef( this ),
                        m_pingArming.arm(),
                        asio::placeholders::error
                        )
                    );

                guard.dismiss();
            }

            /**
             * @brief Nothing at all was read since the PING went out
             */

            void onPingDeadline(
                SAA_in              const TimerArming::number_t                 number,
                SAA_in              const eh::error_code&                       ec
                ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN()

                if( isTimerExpired( ec ) && m_pingArming.isCurrent( number ) && ! base_type::isClosing() )
                {
                    /*
                     * A peer which does not answer a PING is not a peer we close gracefully with:
                     * the GOAWAY would go into the same silence. Every live stream is answered and
                     * the task is cancelled, which is the external-cancel path of design 3.2 and
                     * completes the connection FAILED - which is what the pool has to see
                     *
                     * PUBLISHED BEFORE ANYBODY IS ANSWERED, and that order is the contract: a
                     * request task reads state( ) when it applies onClosed( ) and reports its
                     * connection unusable on anything but Ready, so answering first would let it
                     * read the Ready this route is entered from. It costs nothing to publish here
                     * - publishState( ) is monotone and neither
                     * closeAllStreamsUnwrittenRetryable( ) nor closeSubmissions( ) reads the state
                     */

                    m_connectionEnd = ConnectionEnd::PingNotAnswered;

                    publishState( ConnectionState::Closed );

                    closeAllStreamsUnwrittenRetryable(
                        eh::errc::make_error_code( eh::errc::timed_out )
                        );

                    closeSubmissions();

                    base_type::cancelOnDeadlineInternal(
                        resolveMessage(
                            BL_MSG()
                                << "An HTTP/2 connection to '"
                                << base_type::key().host
                                << "' did not answer a PING within "
                                << m_h2config.keepAlivePingReplyTimeout
                            )
                        );
                }

                BL_TASKS_HANDLER_END_MULTIOP()
            }

            void cancelPingDeadline() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                m_pingArming.retire();

                if( m_pingDeadlineTimer )
                {
                    eh::error_code ec;

                    m_pingDeadlineTimer -> cancel( ec );
                }

                BL_NOEXCEPT_END()
            }

            void cancelKeepAliveTimers() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                m_keepAliveArming.retire();
                m_pingArming.retire();

                eh::error_code ec;

                if( m_keepAliveTimer )
                {
                    m_keepAliveTimer -> cancel( ec );
                }

                if( m_pingDeadlineTimer )
                {
                    m_pingDeadlineTimer -> cancel( ec );
                }

                BL_NOEXCEPT_END()
            }

            /**
             * @brief The connection idle timer - armed only while no stream is in flight
             *
             * Idle is a STATE and not an elapsed time here: the timer is armed when the last
             * request is over and cancelled when one is accepted, whether or not it has to wait, so
             * what it measures is exactly the span design 5.4 calls the connection's idle lifetime. Its
             * value is the pool's, which is why it is a parameter of this task and not a constant in it
             */

            void chkArmIdleTimer()
            {
                if(
                    ! isEnabled( m_h2config.idleTimeout ) ||
                    ! m_streams.empty() ||
                    base_type::isClosing() ||
                    m_isCloseWhenDrained
                    )
                {
                    return;
                }

                m_idleTimer = base_type::createTimer();

                m_idleTimer -> expires_from_now( m_h2config.idleTimeout );

                base_type::beginOperation();

                auto guard = BL_SCOPE_GUARD(
                    {
                        /*
                         * The accounting guard of scheduleRead( ), whose comment names this site as one
                         * which can be reached with the count at zero
                         */

                        base_type::abandonOperation();
                    }
                    );

                m_idleTimer -> async_wait(
                    cpp::bind(
                        &this_type::onIdleDeadline,
                        self_ref_t::acquireRef( this ),
                        asio::placeholders::error
                        )
                    );

                guard.dismiss();
            }

            void cancelIdleTimer() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                if( m_idleTimer )
                {
                    eh::error_code ec;

                    m_idleTimer -> cancel( ec );
                }

                BL_NOEXCEPT_END()
            }

            void onIdleDeadline( SAA_in const eh::error_code& ec ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN()

                if( isTimerExpired( ec ) && m_streams.empty() && ! base_type::isClosing() )
                {
                    BL_LOG(
                        Logging::trace(),
                        BL_MSG()
                            << "Closing an idle HTTP/2 connection to '"
                            << base_type::key().host
                            << "'"
                        );

                    closeGracefully();

                    pumpWrites();
                }

                BL_TASKS_HANDLER_END_MULTIOP()
            }

            /**
             * @brief Disarms all five timers, ON THE STRAND - the only context allowed to touch
             * them
             *
             * boost::asio::basic_deadline_timer is documented "Distinct objects: Safe. Shared
             * objects: Unsafe", and the cost of ignoring it is not formal: cancel( ) returns
             * early on impl.might_have_pending_waits, so an update lost between the strand's arm
             * and another thread's cancel leaves a timer which should have been disarmed armed -
             * and here the drain deadline cancels the task while the PING deadline closes every
             * stream
             *
             * THE INVARIANT IS THAT EVERY CALLER IS ON THE STRAND. onPeerClosed( ),
             * closeGracefully( ) and every arm run in strand handler bodies; initiateClose( )
             * runs in a strand handler's epilog; cancelTask( ) arrives on any thread and
             * therefore posts. onTaskStoppedNothrow( ) is the one caller which is on the strand
             * by argument rather than by construction, and that argument is at its call site
             *
             * notes/plans/issues/http2-driver-timer-cancel-cross-thread-race-record.md is the
             * ThreadSanitizer report which found this with two contexts
             */

            void cancelTimers() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                m_keepAliveArming.retire();
                m_pingArming.retire();

                eh::error_code ec;

                if( m_settingsTimer )
                {
                    m_settingsTimer -> cancel( ec );
                }

                if( m_keepAliveTimer )
                {
                    m_keepAliveTimer -> cancel( ec );
                }

                if( m_pingDeadlineTimer )
                {
                    m_pingDeadlineTimer -> cancel( ec );
                }

                if( m_idleTimer )
                {
                    m_idleTimer -> cancel( ec );
                }

                if( m_drainTimer )
                {
                    m_drainTimer -> cancel( ec );
                }

                BL_NOEXCEPT_END()
            }

            /**
             * @brief Bounds the drain, so that a close is never waiting on a write the peer
             * controls
             *
             * THE CLOSE IS TAKEN THROUGH THE WRITE PUMP AND ONLY THROUGH IT: chkFinishClose( ) is
             * called from pumpWrites( ), and pumpWrites( ) returns immediately while a write is in
             * flight. That is fine for the GOAWAY and for a peer whose socket accepts the few
             * hundred bytes of it - but a peer which stops reading with our send buffer full
             * leaves the async_write outstanding for as long as TCP keeps retransmitting, and
             * against a zero-window peer indefinitely. Nothing else would end the task: the idle
             * timer's closeGracefully( ), a request's cancel and a connection error all end in
             * pumpWrites( ) returning
             *
             * So the drain has a deadline of its own, armed wherever m_isCloseWhenDrained is set
             * and disarmed by cancelTimers( ) once the close is taken. On expiry the task is
             * cancelled, which is the PING deadline's ending and for the same reason - a peer
             * which is not reading will not read a GOAWAY either. A connection which has failed
             * already ends with its connection error then
             */

            void armDrainDeadline()
            {
                /*
                 * m_drainTimer is created here and nowhere else, so its presence is what says the
                 * drain has already been bounded - a connection drains once
                 */

                if(
                    m_drainTimer ||
                    ! isEnabled( m_h2config.drainTimeout ) ||
                    base_type::isClosing()
                    )
                {
                    return;
                }

                m_drainTimer = base_type::createTimer();

                m_drainTimer -> expires_from_now( m_h2config.drainTimeout );

                base_type::beginOperation();

                auto guard = BL_SCOPE_GUARD(
                    {
                        /*
                         * The accounting guard of scheduleRead( ). Both callers - onConnectionErrorEvent( )
                         * and closeGracefully( ) - run from a handler body, so the count here cannot
                         * reach zero
                         *
                         * THE TIMER'S PRESENCE GOES BACK WITH THE OPERATION, because this function
                         * makes it the gate: "a connection drains once". Left set, a drain which was
                         * never bounded could never be bounded again. Nothing reaches this function
                         * twice after an exception today - every re-arm is behind isClosing( ) - so
                         * this is the principle and not a defect
                         */

                        m_drainTimer.reset();

                        base_type::abandonOperation();
                    }
                    );

                m_drainTimer -> async_wait(
                    cpp::bind(
                        &this_type::onDrainDeadline,
                        self_ref_t::acquireRef( this ),
                        asio::placeholders::error
                        )
                    );

                guard.dismiss();
            }

            void onDrainDeadline( SAA_in const eh::error_code& ec ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN()

                if( isTimerExpired( ec ) && ! base_type::isClosing() )
                {
                    const auto message = resolveMessage(
                        BL_MSG()
                            << "An HTTP/2 connection to '"
                            << base_type::key().host
                            << "' did not drain within "
                            << m_h2config.drainTimeout
                        );

                    /*
                     * Every live stream is failed and the task is cancelled, which completes the
                     * connection FAILED - it did not end because it was done, it ended because the
                     * peer stopped taking what we had already decided to say
                     *
                     * Where that was the GOAWAY of a connection error, nobody has cancelled anything:
                     * the error is what ended the connection, and the close shuts the socket down
                     * under the write which is stuck
                     */

                    closeAllStreamsUnwrittenRetryable(
                        eh::errc::make_error_code( eh::errc::timed_out )
                        );

                    closeSubmissions();

                    if( m_hasConnectionError )
                    {
                        /*
                         * Nothing is cancelled here, so nothing else tells of this deadline
                         */

                        BL_LOG(
                            Logging::debug(),
                            BL_MSG()
                                << message
                            );

                        closeNow();
                    }
                    else
                    {
                        publishState( ConnectionState::Closed );

                        base_type::cancelOnDeadlineInternal( message );
                    }
                }

                BL_TASKS_HANDLER_END_MULTIOP()
            }

            /*************************************************************************************
             * The graceful close of design 5.1
             */

            /**
             * @brief Says GOAWAY( NO_ERROR ) and closes once it, and everything queued before it,
             * has gone out
             *
             * This is the DELIBERATE door of design 3.2 and the task completes SUCCESSFULLY
             * through it - which is what lets the pool tell a connection that ended because it was
             * done from one that failed. cancelTask( ) is the other door and still reports failed,
             * deliberately
             */

            void closeGracefully()
            {
                if( m_isCloseWhenDrained || base_type::isClosing() )
                {
                    return;
                }

                m_isCloseWhenDrained = true;

                publishState( ConnectionState::Draining );

                cancelTimers();
                closeSubmissions();

                armDrainDeadline();

                if( m_session && ! m_session -> isClosed() )
                {
                    m_session -> goAway( http2::Globals::ERROR_CODE_NO_ERROR );

                    drainSessionEvents();
                }
            }

            /**
             * @brief Takes the deliberate close once there is nothing left to write
             */

            void chkFinishClose()
            {
                if( ! m_isCloseWhenDrained || base_type::isClosing() )
                {
                    return;
                }

                closeAllStreamsUnwrittenRetryable(
                    eh::errc::make_error_code( eh::errc::connection_aborted )
                    );

                closeNow();
            }

            /**
             * @brief Closes the connection, and fails it with the engine's connection error where there was one
             *
             * That one is thrown at the end and not when it happens, since its GOAWAY has to go out first. But the
             * server can close before that, or the write can fail with it, and then its close is what ends the
             * connection; and where the server does not read, the deadline of the drain is. So all three ways out go
             * through here
             */

            void closeNow()
            {
                publishState( ConnectionState::Closed );

                base_type::beginClose();

                if( m_hasConnectionError )
                {
                    /*
                     * beginClose( ) first and the throw second, on purpose. The deliberate close
                     * is what excuses the operation_aborted of everything initiateClose( ) is
                     * about to cancel; this exception is not an abort, so it is still recorded as
                     * the task's first error and the connection completes FAILED - which is the
                     * distinction design 3.2 asks for, applied to the one case that is neither a
                     * clean end nor an external cancel
                     */

                    cpp::safeRethrowException( makeConnectionErrorCause() );
                }
            }

            /**
             * @brief Refuses anything further and hands back what the mailbox still holds, and with it
             * every request which waits - nothing of either was written
             */

            void closeSubmissions() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                std::deque< Command > commands;

                {
                    BL_MUTEX_GUARD( m_commandsLock );

                    m_isSubmitClosed = true;

                    commands.swap( m_commands );
                }

                m_freeStreamSlots.store( 0U );

                failSubmissions( commands, connectionCause( false /* isAnswered */ ) );

                failWaitingStreams();

                BL_NOEXCEPT_END()
            }

            /*************************************************************************************
             * What an off-strand caller may read
             */

            void publishState( SAA_in const ConnectionState state ) NOEXCEPT
            {
                /*
                 * Monotone: a connection never goes back to Ready once it is Draining, and never
                 * leaves Closed. Publishing it out of order would let the pool dispatch onto a
                 * connection which had already said GOAWAY
                 */

                const auto current = m_connectionState.load();

                if( static_cast< std::uint8_t >( state ) <= static_cast< std::uint8_t >( current ) )
                {
                    return;
                }

                m_connectionState.store( state );

                if( ConnectionState::Ready != state )
                {
                    m_freeStreamSlots.store( 0U );
                }
            }

            /**
             * @brief Turns a session which has begun draining into a Draining CONNECTION
             *
             * The registry begins draining on its own, without an event and without telling
             * anybody: isDraining( ) goes true the moment the identifiers left fall to the reserve
             * design 4.3 leaves to the pool, and that happens INSIDE submitRequest( ). Every other
             * way a session drains - our own goAway( ) and a GOAWAY received - already publishes
             * Draining from the path which caused it, so this is the one transition nothing else
             * announces.
             *
             * WITHOUT IT THE RESERVE BUYS NOTHING. The pool retires a connection it sees Draining,
             * and has no other way to learn that this one will refuse the next request: the state
             * would still read Ready with slots free, so the pool would keep dispatching and the
             * driver would bounce every one of them back through canOpenStream( ) - which is the
             * stream of retryable bounces the reserve exists to prevent, arriving one reserve
             * later rather than not at all.
             *
             * openWaitingStreams( ) calls it after the streams it opened, one of which can take the
             * identifier that crosses the margin; and it is called where a request is refused because
             * the margin has been crossed already, there and in applySubmit( ) - which is what a
             * session configured draining from birth would otherwise never publish
             */

            void chkPublishDraining() NOEXCEPT
            {
                if( m_session && m_session -> isDraining() )
                {
                    publishState( ConnectionState::Draining );
                }
            }

            /**
             * @brief The limit which the peer has stated, or LIMIT_UNKNOWN until it has
             *
             * A peer which has named a limit is honoured at its own number, and one which has sent its
             * SETTINGS without that setting has said that it has none, so our own ceiling applies
             */

            std::size_t peerStatedLimit() const NOEXCEPT
            {
                typedef httpclient::ConnectionStreamLimitSource source_t;

                if( m_session && m_session -> peerLimitsConcurrentStreams() )
                {
                    /*
                     * A peer may state 2^32 - 1, which is LIMIT_UNKNOWN itself on a 32-bit build
                     */

                    return std::min< std::size_t >(
                        m_session -> peerMaxConcurrentStreams(),
                        static_cast< std::size_t >( source_t::LIMIT_UNKNOWN ) - 1U
                        );
                }

                return m_session && m_isPeerSettingsSeen ?
                    static_cast< std::size_t >( ASSUMED_MAX_CONCURRENT_STREAMS ) :
                    static_cast< std::size_t >( source_t::LIMIT_UNKNOWN );
            }

            void publishFreeStreamSlots() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                const auto stated = peerStatedLimit();

                m_streamLimit.store( stated );

                /*
                 * canOpenStream( ) and not just the published state, so that a connection which
                 * will refuse the next submission never offers a slot for it. The state is a
                 * coarser thing and lags this by design - Draining is published once, from the
                 * strand, while the refusal is decided per submission
                 */

                if( ! canOpenStream() || m_isSuspect || ConnectionState::Ready != m_connectionState.load() )
                {
                    m_freeStreamSlots.store( 0U );

                    return;
                }

                /*
                 * ONE UNTIL THE PEER HAS SPOKEN ( design 5.1, L5 finding 5(c) ): it has told us nothing
                 * yet, so exactly one stream - the one which rides the preface - is offered
                 */

                const std::size_t limit =
                    static_cast< std::size_t >(
                        httpclient::ConnectionStreamLimitSource::LIMIT_UNKNOWN
                        ) == stated ?
                        static_cast< std::size_t >( UNCONFIRMED_MAX_CONCURRENT_STREAMS ) : stated;

                const auto used = m_streams.size();

                m_freeStreamSlots.store( used >= limit ? 0U : limit - used );

                BL_NOEXCEPT_END()
            }

            /*************************************************************************************
             * Taking over from the establishment base
             */

            /**
             * @brief The handshake settled on h2 - keep the stream and start the loops
             *
             * Everything this class ever begins is begun from here or later, which is what keeps
             * the multi-operation accounting out of the establisher's retry: a retry restarts the
             * whole resolve / connect / handshake transaction IN PLACE and never passes through
             * scheduleNothrow, so an operation begun before the handshake would leave the next
             * attempt with a pending count carried over
             */

            virtual bool onProtocolNegotiated() OVERRIDE
            {
                if( httpclient::HttpProtocol::Http2 != base_type::m_negotiated.protocol() )
                {
                    /*
                     * Design 5.5's fallback. The base hands the connected stream to the factory,
                     * which is the one thing the factory is for on this path, and this task then
                     * completes - establishment really was all it did
                     */

                    return base_type::onProtocolNegotiated();
                }

                /*
                 * THE CONNECT DEADLINE IS NOT DISARMED HERE, AND THAT IS THE WHOLE POINT OF THE
                 * FLAG. Design 5.7's row ends at the preface and the base says the same ("a
                 * derived driver calls it once the preface is away"), so cancelling at the top of
                 * this function would end the deadline before the read block exists, before the
                 * session exists and before the opening write has been issued - and on a cleartext
                 * connection with no proxy the arm and the cancel sit in ONE synchronous chain, so
                 * the deadline would cover nothing at all. onWrite( ) disarms it instead, which is
                 * the first moment the preface really is away
                 *
                 * If that write never completes, the deadline is what ends the task; if it fails,
                 * the handler completes the task and the base disarms it, as at every attempt's end
                 */

                m_isPrefaceWritePending = true;

                m_readBlock = data::DataBlock::get(
                    m_h2config.dataBlocksPool,
                    m_h2config.readBufferSize
                    );

                if( m_readBlock -> capacity() < m_h2config.readBufferSize )
                {
                    m_readBlock = data::DataBlock::createInstance( m_h2config.readBufferSize );
                }

                m_session.reset(
                    new http2::Session(
                        http2::StreamRole::Client,
                        now(),
                        m_h2config.profile,
                        m_h2config.limits
                        )
                    );

                /*
                 * THE OPENING'S CAPTURE, when the configuration asks for it: the TLS half now, off
                 * the stream which made the handshake, and the HTTP/2 half from the writes which
                 * follow (captureOpening( )). A cleartext connection has no TLS half, so its record
                 * starts empty
                 */

                if( base_type::m_config.isOpeningCaptured )
                {
                    m_openingUnderway = base_type::opening_ops_t::takeTlsHalf( base_type::getStream() );

                    if( ! m_openingUnderway )
                    {
                        m_openingUnderway = std::make_shared< httpclient::ConnectionOpening >();
                    }
                }

                /*
                 * Ready BEFORE the commands are drained and a stream is opened, so that the first
                 * request's HEADERS can join the preface which the session queued in its constructor.
                 * The negotiated value was published before this, by continueAfterConnected( ) (see the
                 * class comment): Ready follows the value's own publication, and releases nothing of it
                 */

                publishState( ConnectionState::Ready );

                {
                    BL_MUTEX_GUARD( m_commandsLock );

                    m_isStrandReady = true;
                }

                publishFreeStreamSlots();

                applyCommands();

                openWaitingStreams();

                /*
                 * ONE produce( ), ONE async_write: preface, SETTINGS, connection WINDOW_UPDATE,
                 * the profile's PRIORITY frames and the first HEADERS
                 */

                pumpWrites();

                scheduleRead();

                chkArmKeepAlive();
                chkArmIdleTimer();

                return true;
            }

            /**
             * @brief Cancels what is in flight so the one terminal path can be taken
             *
             * It must NOT go through cancelTask( ): that sets the cancel flag, and design 3.2's
             * accounting excuses the operation_aborted of a deliberate close only while the task
             * has not been cancelled - so a connection which closed because it was done would
             * otherwise complete isFailed( ) and the pool would count a clean shutdown as a
             * failure
             */

            virtual void initiateClose() NOEXCEPT OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                cancelTimers();

                /*
                 * A CANCEL CANNOT REACH A COMPOSED WRITE, which is what the shutdown below is
                 * for. asio::async_write( ) is a resumable loop over async_write_some( ), and
                 * between two of its steps it has nothing registered with the reactor; cancel( )
                 * reaps what is registered, finds nothing of that write, and the loop arms its
                 * next step afterwards. initiateClose( ) runs once per run, so no second cancel
                 * is coming and the task can never take its terminal path - a hang, not a failure
                 *
                 * THE DOOR IS THE PEER'S CLOSE, and it is why this driver needs it too. The
                 * graceful close cannot get here with a write outstanding: chkFinishClose( ) is
                 * reached only from pumpWrites( ), which returns while m_isWriteInFlight is true.
                 * onPeerClosed( ) can - a peer that stops reading and then half-closes leaves the
                 * upload outstanding, and this function has just cancelled every timer, so
                 * nothing else is left to bound it. So can any first error raised while a write
                 * is in flight
                 *
                 * The rest of the reasoning is the h1 driver's initiateClose( ), verbatim: the
                 * library's own teardown rather than a line written here, shutdown_send and not
                 * both, gated so a deliberate TLS close keeps its close_notify, and the flag set
                 * FIRST because shutdownSocket( ) is static and touches no task state
                 */

                if( base_type::isSocketCreated() )
                {
                    if( m_isWriteInFlight )
                    {
                        TcpSocketCommonBase::m_wasSocketShutdownForcefully = true;

                        TcpSocketCommonBase::shutdownSocket( base_type::getSocket() );
                    }

                    /*
                     * The task ends only when this has woken the read. Where it is refused, the line in the
                     * log is all. The socket is not closed: here on the strand that would write its handle
                     * while the thread which cancels reads it (P27 of
                     * notes/plans/http2-branch-review-implementation-plan.md)
                     */

                    ( void ) TcpSocketCommonBase::tryCancel( base_type::getSocket() );
                }

                BL_NOEXCEPT_END()
            }

            /**
             * @brief The external cancel - it arrives on ANY thread, so the timers are POSTED
             *
             * Calling cancelTimers( ) here gave it a second serialisation domain which excludes
             * nothing: the task lock this is always called under (requestCancelInternal( )) is
             * not held by initiateClose( ), which cancels the same five timers from the strand.
             * That is the race of the record above, observed on the drain deadline
             *
             * The shape is the h1 driver's - its cancelTask( ) posts shutdownOnStreamExecutor( )
             * rather than touching its timer - and the stranded stream policy's underneath this
             * one, which posts shutdownSocketOnStrand( ) for the same reason (TcpStrandedStreams.h)
             *
             * The guard is isSocketCreated( ), the same predicate initiateClose( ) above asks for
             * the socket: both stranded policies create the strand and the socket in one call,
             * strand first, so a created socket means there is a strand to post to - and with no
             * socket there is no timer either, since createTimer( ) is built on that same strand
             *
             * The post carries a reference to the task, so the handler cannot outlive it, and it
             * begins NO operation - the accounting is for operations the task waits on, and a
             * cancel must not add one to a task which is ending
             */

            virtual void cancelTask() OVERRIDE
            {
                if( base_type::isSocketCreated() )
                {
                    base_type::postToStrand(
                        cpp::bind(
                            &this_type::cancelTimers,
                            self_ref_t::acquireRef( this )
                            )
                        );
                }

                base_type::cancelTask();
            }

            virtual auto onTaskStoppedNothrow(
                SAA_in_opt          const std::exception_ptr&                   eptrIn = nullptr,
                SAA_inout_opt       bool*                                       isExpectedException = nullptr
                ) NOEXCEPT
                -> std::exception_ptr OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                /*
                 * The last word on every stream, and it USUALLY runs on the strand: the terminal
                 * notifyReady of the mix-in is taken from the handler of the operation which
                 * completed last, which for this task is a strand handler - except on the one
                 * route postCommand( )'s guard describes, where a caller's thread gives back the
                 * last operation of a task already closing and takes the due terminal itself. A
                 * sink never told its stream ended leaves a request task waiting for good
                 */

                /*
                 * NOT POSTED, and the one caller of cancelTimers( ) which is not: a handler posted
                 * from here may never run - the task is completing - so a post could lose the
                 * disarm altogether. It is a disarm which needs no wake, and the first one on the
                 * cleartext route; it is not the only one. Without it they would still be disarmed
                 * when the stream policy's onTaskStoppedNothrow( ) shuts the socket down and the
                 * read that wakes - aborted or eof - reaches cancelTimers( ) on the strand. Kept
                 * because it needs nothing to wake, costs nothing, and is safe
                 *
                 * Safe because it runs from notifyReadyImpl( ) under the TASK LOCK (TaskBase.h
                 * says so where onTaskStoppedNothrow( ) is declared), which excludes every handler
                 * body - every arm, onPeerClosed( ), closeGracefully( ) - and cancelTask( ),
                 * always reached under that same lock. What is left holds NO lock: initiateClose( )
                 * and the handler cancelTask( ) posts. Both run on the strand, and so does every
                 * notifyReady( ) which can reach here with a timer armed - the mix-in's terminal
                 * one, and the BL_TASKS_HANDLER_END( ) of the establishment handlers
                 * (onConnectionEstablished( ), onHandshakeCompleted( ), and on a proxied cleartext
                 * connection the tunnel stage's own two) - the route that arrives with operations
                 * still pending, after a throw out of onProtocolNegotiated( ). The one off-strand
                 * route, scheduleNothrow( )'s catch posting notifyReadyImpl( ) to the execution
                 * queue's pool, is taken only before the handshake, where all five timers are null
                 */

                cancelTimers();

                /*
                 * PUBLISHED BEFORE ANYBODY IS ANSWERED, and on this route that matters most: it is
                 * where every write error ends up, and every read error other than a peer close,
                 * and an external cancel - and the state last published on all of those is Ready.
                 * A request task reads state( ) when it applies onClosed( ), so publishing after
                 * the answers would make "the connection was lost" a race against a mailbox post
                 */

                publishState( ConnectionState::Closed );

                closeSubmissions();

                /*
                 * The code of a cancel only where there was one, since a caller knows its own cancel by it.
                 * Otherwise that of the failure, as over HTTP/1.1
                 */

                auto errorCode = TaskBase::isCanceled() ?
                    eh::error_code( asio::error::operation_aborted ) :
                    eptrIn ? eh::errorCodeFromExceptionPtr( eptrIn ) : eh::error_code();

                if( ! errorCode )
                {
                    errorCode = eh::errc::make_error_code( eh::errc::connection_aborted );
                }

                closeAllStreamsUnwrittenRetryable( errorCode );

                BL_NOEXCEPT_END()

                return base_type::onTaskStoppedNothrow( eptrIn, isExpectedException );
            }

        public:

            /*************************************************************************************
             * httpclient::ClientConnection - every one of these posts and returns (rule L3)
             */

            virtual stream_handle_t submit(
                SAA_in          const httpclient::ClientRequest&                request,
                SAA_in          const om::ObjPtr< httpclient::ClientStreamEventSink >& eventSink
                ) OVERRIDE
            {
                BL_CHK_T(
                    false,
                    nullptr != eventSink,
                    ArgumentException(),
                    BL_MSG()
                        << "An HTTP/2 request cannot be submitted without an event sink"
                    );

                Command command;

                command.kind = CommandKind::Submit;
                command.request = toSessionRequest( request );
                command.data = request.body();
                command.hasBodySource = ( nullptr != request.bodySource() );
                command.sink = eventSink;

                /*
                 * Minted by the mailbox as it queues the command, so that the handles are in the order
                 * of the queue - which is what makes a cancel of a handle that has not reached the
                 * strand yet meaningful
                 */

                stream_handle_t handle = httpclient::ClientConnection::INVALID_STREAM_HANDLE;

                if( ! postCommand( std::move( command ), &handle ) )
                {
                    return httpclient::ClientConnection::INVALID_STREAM_HANDLE;
                }

                return handle;
            }

            virtual void cancel(
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const eh::error_code&                           errorCode
                ) NOEXCEPT OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                Command command;

                command.kind = CommandKind::Cancel;
                command.handle = handle;
                command.errorCode = errorCode;

                ( void ) postCommand( std::move( command ) );

                BL_NOEXCEPT_END()
            }

            virtual void consumed(
                SAA_in          const stream_handle_t                           handle,
                SAA_in          const std::size_t                               bytes
                ) OVERRIDE
            {
                if( 0U == bytes )
                {
                    return;
                }

                Command command;

                command.kind = CommandKind::Consumed;
                command.handle = handle;
                command.bytes = bytes;

                ( void ) postCommand( std::move( command ) );
            }

            virtual void provideBody(
                SAA_in          const stream_handle_t                           handle,
                SAA_in_opt      const om::ObjPtr< data::DataBlock >&            data,
                SAA_in          const bool                                      endStream
                ) OVERRIDE
            {
                Command command;

                command.kind = CommandKind::ProvideBody;
                command.handle = handle;
                command.data = data;
                command.endStream = endStream;

                ( void ) postCommand( std::move( command ) );
            }

            virtual std::size_t freeStreamSlots() const NOEXCEPT OVERRIDE
            {
                return m_freeStreamSlots.load();
            }

            /**
             * @brief The limit which the peer has stated - httpclient::ConnectionStreamLimitSource
             */

            virtual std::size_t streamLimit() const NOEXCEPT OVERRIDE
            {
                return m_streamLimit.load();
            }

            virtual ConnectionState state() const NOEXCEPT OVERRIDE
            {
                return m_connectionState.load();
            }

            /**
             * @brief What this connection speaks - safe from any thread at any time
             *
             * The establishment base publishes the value, and this delegates to its getter; see the
             * class comment for why this is not the const member a factory-built driver has. The
             * reference names an object which is never written afterwards, so a caller which
             * wants a later value asks again
             */

            virtual auto negotiated() const NOEXCEPT -> const httpclient::NegotiatedProtocol& OVERRIDE
            {
                return base_type::negotiated();
            }

            /**
             * @brief What this connection sent at its opening - httpclient::ConnectionOpeningSource
             *
             * Null until the opening is over, and always when nothing was captured. The flag is
             * loaded first, so a reader which sees the record sees all of it (publishOpening( ))
             */

            virtual auto opening() const NOEXCEPT
                -> std::shared_ptr< const httpclient::ConnectionOpening > OVERRIDE
            {
                if( ! m_isOpeningPublished.load() )
                {
                    return nullptr;
                }

                return m_opening;
            }

            /**
             * @brief Every element of every field with this name, trimmed, in field order - D6
             *
             * A list-based field may be sent as several field lines, which RFC 9110 5.3 makes
             * equivalent to one line joining them with commas, so a rule about the field has to
             * read every line and not only the first - HeaderList::tryGet( ) returns the first.
             * Each line is a comma separated list (9110 5.6.1): an element may carry OWS around it,
             * and an empty element is skipped, as 5.6.1.2 has a recipient parse and ignore one. The
             * walk is the one the HTTP/1.1 driver's hasConnectionToken( ) does, which is private to
             * that driver
             */

            static std::vector< std::string > listElementsOf(
                SAA_in          const http::HeaderList&                         headers,
                SAA_in          const std::string&                              name
                )
            {
                std::vector< std::string > elements;

                for( auto it = headers.begin(); it != headers.end(); ++it )
                {
                    if( ! http::HeaderList::equalsIgnoreCase( it -> name(), name ) )
                    {
                        continue;
                    }

                    const auto& value = it -> value();

                    std::size_t begin = 0U;

                    while( begin <= value.size() )
                    {
                        auto end = value.find( ',', begin );

                        if( end == std::string::npos )
                        {
                            end = value.size();
                        }

                        auto first = begin;
                        auto last = end;

                        while( first < last && str::ascii::is_ws( value[ first ] ) )
                        {
                            ++first;
                        }

                        while( last > first && str::ascii::is_ws( value[ last - 1U ] ) )
                        {
                            --last;
                        }

                        if( first < last )
                        {
                            elements.push_back( value.substr( first, last - first ) );
                        }

                        begin = end + 1U;
                    }
                }

                return elements;
            }

            /**
             * @brief Makes a caller's protocol-neutral header list into a legal HTTP/2 one - H16
             *
             * What becomes of each field is said at its arm below. The HTTP/1.1 driver does the same
             * for its own protocol: it refuses Transfer-Encoding in submit( ), and its
             * serializeRequestHead( ) puts the URL's authority in for Host. The fields on the content
             * follow one rule in both drivers ( http::RequestFields::setContentFields( ) ), and here a
             * length which the DATA frames do not add up to makes the request malformed, also where
             * there are none (RFC 9113 8.1.1).
             *
             * NORMALIZED RATHER THAN REJECTED, except where normalizing would misrepresent the
             * request. A 'Connection: keep-alive' from a caller is legal protocol-neutral input,
             * and rejecting it would make one ClientRequest succeed over h1 and fail over h2 -
             * which is the difference this client exists to hide. RFC 9113 8.2.2 says an
             * intermediary translating h1 to h2 MUST remove these fields, so removing them is the
             * specified behaviour and not a leniency.
             *
             * ONE ARM ASTRA IMPLIES IS DELIBERATELY NOT WRITTEN, so that nobody adds it later:
             * pseudo-header injection through the caller's list is impossible. http::HeaderList
             * validates every name as 1*tchar and ':' is not a token character, so a caller
             * cannot put ':method' in there at all and a check for it would be dead code
             */

            static void normalizeHeaders(
                SAA_in          const httpclient::ClientRequest&                request,
                SAA_inout       http2::SessionRequest&                          result
                )
            {
                /*
                 * (1) The connection-specific fields of RFC 9113 8.2.2, and every field the
                 * caller's Connection fields name - D6
                 *
                 * RFC 9110 7.6.1 has an intermediary remove each field a connection option names
                 * and then Connection itself, and 8.2.2 has one translating to HTTP/2 do the same.
                 * EVERY Connection field is read, and all of them BEFORE anything is removed: the
                 * fixed-name loop below removes 'connection', and the tokens used to go with it
                 * unread. Two names are exempt, because an arm of their own decides each: 'te' -
                 * 9110 10.1.4 has a sender of TE also send a TE connection option, so
                 * 'Connection: TE' is what a CORRECT caller writes - goes by (2); and 'host' goes
                 * by (4), which refuses one that disagrees with the URL rather than dropping it
                 * unread because a token said so
                 */

                {
                    const auto tokens = listElementsOf( result.headers, "connection" );

                    for( std::size_t i = 0U; i < tokens.size(); ++i )
                    {
                        if(
                            ! http::HeaderList::equalsIgnoreCase( tokens[ i ], "te" ) &&
                            ! http::HeaderList::equalsIgnoreCase( tokens[ i ], "host" )
                            )
                        {
                            ( void ) result.headers.removeAll( tokens[ i ] );
                        }
                    }
                }

                static const char* g_connectionSpecific[] =
                {
                    "connection",
                    "keep-alive",
                    "proxy-connection",
                    "transfer-encoding",
                    "upgrade",
                };

                for( std::size_t i = 0U; i < sizeof( g_connectionSpecific ) / sizeof( char* ); ++i )
                {
                    ( void ) result.headers.removeAll( g_connectionSpecific[ i ] );
                }

                /*
                 * (2) 'te', which 8.2.2 permits only with the exact value 'trailers' - D6
                 *
                 * Canonicalized across EVERY TE field: if any of them lists trailers among its
                 * codings, exactly one 'te: trailers' is sent, and otherwise none. It goes where
                 * the first TE field was - HeaderList::set( ) keeps that position - so the
                 * caller's order, which a profile's fingerprint is made of, is kept, and it is
                 * spelled exactly as 8.2.2 names it. 'trailers' is matched without regard to case:
                 * it is a quoted literal in RFC 9110 10.1.4's grammar, and RFC 5234 2.3 makes those
                 * case-insensitive. The list itself keeps repeated fields, as its contract says:
                 * this is the HTTP/2 boundary's rule, not the list's
                 */

                {
                    const auto codings = listElementsOf( result.headers, "te" );

                    bool trailers = false;

                    for( std::size_t i = 0U; i < codings.size(); ++i )
                    {
                        if( http::HeaderList::equalsIgnoreCase( codings[ i ], "trailers" ) )
                        {
                            trailers = true;
                        }
                    }

                    if( trailers )
                    {
                        result.headers.set( "te", "trailers" );
                    }
                    else
                    {
                        ( void ) result.headers.removeAll( "te" );
                    }
                }

                /*
                 * (3) content-length and expect, from the body which will actually be written. A BodySource
                 * is the one place this is weaker than the h1 renderer: its length is not known
                 * at this layer, so the caller's framing claim stays the caller's
                 */

                const auto& body = request.body();

                http::RequestFields::setContentFields(
                    request.method(),
                    body ? http::RequestContent::Buffered :
                        request.hasBody() ? http::RequestContent::Streamed : http::RequestContent::None,
                    body ? body -> size() - body -> offset1() : 0U,
                    result.headers
                    );

                /*
                 * (4) host, which RFC 9113 8.3.1 replaces with :authority for a client generating
                 * HTTP/2. One that AGREES is dropped; one that DISAGREES is refused, because
                 * dropping it would silently change which origin the request claims - a caller
                 * setting Host to something other than the URL host is doing virtual-host routing
                 * that h2 expresses through :authority, and failing them loudly beats sending a
                 * request whose two authorities disagree. This is the only arm which can fail a
                 * request that works today
                 *
                 * D7: the field is parsed as an authority before it is compared, and refused if it
                 * is not one; and MORE THAN ONE Host field is refused, whatever they say - RFC 9112
                 * 3.2 has a server answer 400 to that, so no caller can mean it, and checking only
                 * the first used to drop the rest unread. Each refusal gives its own reason, and
                 * none echoes the field, which can carry a userinfo and its credentials
                 *
                 * THE RULE IS BOTH DRIVERS' SINCE CS-13, and lives in http::RequestFields: RFC 9112
                 * 3.2 asks the same of an HTTP/1.1 client, whose driver refuses exactly this at its
                 * own submit( ), so the outcome no longer depends on which protocol the connection
                 * turns out to speak - nor, on a negotiating session, on whether the request rode
                 * the preface
                 */

                http::RequestFields::chkRequestHost( request.url(), result.headers );

                ( void ) result.headers.removeAll( "host" );
            }

            /**
             * @brief The HTTP/2 request one ClientRequest is, without touching any session state
             *
             * Static and pure, so it runs on the CALLER's thread inside submit( ) rather than on
             * the strand - the strand's time belongs to I/O. The pseudo-header ORDER is not
             * decided here; it is the profile's, and the engine applies it (design 6.4)
             */

            static auto toSessionRequest( SAA_in const httpclient::ClientRequest& request )
                -> http2::SessionRequest
            {
                /*
                 * The rules which hold on every protocol, in the order of the HTTP/1.1 driver, so that a
                 * request which breaks two of them is refused for the same one. The last of them, on the
                 * Host, is in normalizeHeaders( ). Nothing past this point checks a method's octets: the
                 * engine requires only that it is not empty (CS-13)
                 */

                http::RequestFields::chkRequestMethod( request.method() );
                http::RequestFields::chkRequestUrl( request.url() );
                http::RequestFields::chkTraceRequest( request.method(), request.headers(), request.hasContent() );

                http2::SessionRequest result;

                result.method = request.method();
                result.scheme = request.url().scheme();
                result.authority = http::RequestFields::requestAuthority( request.url() );
                result.path = request.url().pathAndQuery();
                result.headers = request.headers();
                result.hasBody = request.hasBody();

                normalizeHeaders( request, result );

                result.priority.urgency = request.priority().urgency;
                result.priority.incremental = request.priority().isIncremental;
                result.headersWeight = request.http2HeadersWeight();

                return result;
            }
        };

    } // tasks

} // bl

#endif /* __BL_HTTP2_HTTP2CONNECTIONTASK_H_ */
