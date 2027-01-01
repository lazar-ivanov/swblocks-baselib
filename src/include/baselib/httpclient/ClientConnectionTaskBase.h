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

#ifndef __BL_HTTPCLIENT_CLIENTCONNECTIONTASKBASE_H_
#define __BL_HTTPCLIENT_CLIENTCONNECTIONTASKBASE_H_

#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/tasks/MultiOperationTask.h>
#include <baselib/tasks/TcpTunnelStage.h>
#include <baselib/tasks/TcpBaseTasks.h>
#include <baselib/tasks/TaskBase.h>
#include <baselib/tasks/TimerArming.h>
#include <baselib/tasks/TasksIncludes.h>

#include <baselib/crypto/CryptoBase.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <atomic>
#include <cstddef>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

/*
 * The floor check of design 3.3 (D4) is crypto::CryptoBase::chkNegotiatedParametersMeetFloor,
 * which that header declares only from OpenSSL 1.1.1 onwards. The guard is on the capability
 * rather than on a devenv version, which is what every header here does - only the project
 * makefiles define BL_DEVENV_VERSION and no public header may require it
 */

#if ( OPENSSL_VERSION_NUMBER < 0x10101000L )
#error ClientConnectionTaskBase.h requires OpenSSL 1.1.1 or later for the negotiated parameter floor check (design 3.3, D4)
#endif

namespace bl
{
    namespace tasks
    {
        /**
         * @brief What a client connection task offers and assumes before ALPN has spoken
         *
         * It is a value the caller copies into the task, so two connections under two profiles do
         * not share it - which is also why the ALPN offer is a per connection list and not a
         * property of the TLS context (AsioSslStreamWrapper::setAlpnProtocolOffer says the same)
         */

        class ClientConnectionConfig FINAL
        {
        public:

            enum : long
            {
                /**
                 * Design 5.7's "TCP connected through preface" deadline. It is the only thing in this
                 * task which bounds a proxy that accepts the TCP connection and then never answers -
                 * the tunnel stage owns no timer of its own, deliberately (TcpTunnelStage.h, the
                 * three obligations), and the establisher has no connect deadline either
                 */

                DEFAULT_CONNECT_TIMEOUT_IN_SECONDS = 60L,
            };

            enum : std::size_t
            {
                /**
                 * @brief The handshake retry budget of a client connection task
                 *
                 * TcpConnectionEstablisherConnector::scheduleTaskFinishContinuation restarts the
                 * WHOLE resolve / connect / handshake transaction on a retryable handshake error,
                 * immediately and with no delay between attempts, and its own MAX_RETRY_COUNT of 5
                 * therefore costs six handshakes against a peer which rejects consistently. Since
                 * the classifier was widened after L0 that is reachable with a real peer, so this
                 * budget is deliberately ONE: a single immediate retry is what catches the
                 * genuinely transient case the retry exists for - a peer which went away or
                 * truncated between the connect and the ServerHello - and anything beyond it, with
                 * no backoff, is amplification against a peer which is refusing. A retry policy
                 * which weighs the request and the origin belongs to the pool (design 5.4), not
                 * here
                 */

                DEFAULT_HANDSHAKE_RETRY_COUNT = 1U,
            };

            /**
             * @brief The ALPN identifiers offered, in descending order of preference
             *
             * Empty offers no ALPN at all. ALPN is a TLS extension, so this says nothing about a
             * cleartext connection - what such a connection speaks is cleartextProtocol below
             */

            std::vector< std::string >                                          alpnOffer;

            /**
             * @brief The TLS client context of the connection's streams, when it is not the
             * process global one
             *
             * A browser profile's, built once per profile and shared by the connections made under
             * it (notes/plans/issues/l7-f-wiring-design.md, 3.1). Empty - the default - is the global
             * context, as for every connection before it. Like the ALPN offer it describes the
             * handshake, so a cleartext connection does not consult it. Each stream takes its own
             * share (AsioSslStreamWrapper.h), so the context lives as long as any stream built on it.
             * With it the server is told the host as it was written, as a browser does, and not
             * without a dot at the end (TcpSslStrandedStreams.h)
             */

            std::shared_ptr< asio::ssl::context >                               clientContext;

            /**
             * @brief Whether the connection captures what it sends at its opening, for a fidelity
             * report to read (httpclient::ConnectionOpening)
             *
             * That is its ClientHello, the version and cipher its handshake settles, and its HTTP/2
             * opening. Off by default: the capture costs a copy of each, and only a session with a
             * browser profile has a report to build from them - so the session's connection
             * factory turns it on for a key which names a registered TLS profile, beside the
             * profile's context (notes/plans/issues/l7-g-fidelity-report-design.md, 3.2)
             */

            cpp::ScalarTypeIniter< bool >                                       isOpeningCaptured;

            /**
             * @brief What a CLEARTEXT connection speaks, since nothing negotiates it
             *
             * Http11, or Http2 for a peer known to speak it by prior knowledge (RFC 9113 section
             * 3.3). It is never consulted on a TLS connection
             */

            cpp::ScalarTypeIniter< httpclient::HttpProtocol >                   cleartextProtocol;

            /**
             * @brief The deadline above; a zero or special duration disables it
             */

            time::time_duration                                                 connectTimeout;

            cpp::ScalarTypeIniter< std::size_t >                                maxHandshakeRetries;

            ClientConnectionConfig()
                :
                connectTimeout( time::seconds( DEFAULT_CONNECT_TIMEOUT_IN_SECONDS ) )
            {
                alpnOffer.push_back( "h2" );
                alpnOffer.push_back( "http/1.1" );

                cleartextProtocol = httpclient::HttpProtocol::Http11;
                maxHandshakeRetries = DEFAULT_HANDSHAKE_RETRY_COUNT;
            }

            /**
             * @brief The forced HTTP/1.1 configuration - "h2" is not offered, so the peer cannot
             * select it
             *
             * Forcing is done by not offering rather than by refusing what the peer chose: a peer
             * may only select from what it was offered (RFC 7301 section 3.1), so an offer of
             * "http/1.1" alone settles the protocol before a byte of it is spoken. Refusing an
             * "h2" the peer legitimately selected would be a connection failure instead
             */

            static auto forcedHttp11() -> ClientConnectionConfig
            {
                ClientConnectionConfig config;

                config.alpnOffer.clear();
                config.alpnOffer.push_back( "http/1.1" );

                return config;
            }
        };

        namespace detail
        {
            /**
             * @brief The three things which only a TLS stream policy can do, selected at compile
             * time from STREAM::isProtocolHandshakeNeeded
             *
             * The same mechanism, and for the same reason, as detail::HandshakeTaskHelper in
             * TcpBaseTasks.h: the stream policy is a static interface resolved by template
             * composition, so a cleartext policy simply has no getAlpnSelected() to call and a
             * runtime branch on a compile time constant would not compile
             */

            template
            <
                typename STREAM,
                bool ProtocolHandshakeNeeded = STREAM::isProtocolHandshakeNeeded
            >
            class ClientTlsStreamOps;

            template
            <
                typename STREAM
            >
            class ClientTlsStreamOps< STREAM, true >
            {
            public:

                static void setAlpnOffer(
                    SAA_inout       typename STREAM::stream_t&                  stream,
                    SAA_in          const std::vector< std::string >&           offer
                    )
                {
                    if( offer.empty() )
                    {
                        return;
                    }

                    stream.setAlpnProtocolOffer( offer );
                }

                static void chkFloor( SAA_inout typename STREAM::stream_t& stream )
                {
                    crypto::CryptoBase::chkNegotiatedParametersMeetFloor(
                        stream.getStream().native_handle()
                        );
                }

                /**
                 * @brief What the completed handshake settled, and how
                 *
                 * NegotiatedProtocol::fromAlpn( "" ) throws by design, so an EMPTY selection - the
                 * peer completed the handshake and chose nothing - must not go through it. Such a
                 * connection is HTTP/1.1 with no identifier, which is a statement and not a gap:
                 * a client which fell back must not report "http/1.1" as though the peer had
                 * selected it, and that is the one case ClientResponse::negotiatedAlpn() exists to
                 * distinguish. Only a NON-EMPTY SSL_get0_alpn_selected result goes through
                 * fromAlpn, which is also where an identifier this build does not speak is refused
                 *
                 * The configuration's cleartextProtocol is not consulted here: nothing about a TLS
                 * connection is settled by prior knowledge. Its ALPN offer is, for the one fallback
                 * which is refused - see chkMayFallBackToHttp11( )
                 */

                static auto negotiatedProtocol(
                    SAA_inout       typename STREAM::stream_t&                  stream,
                    SAA_in          const ClientConnectionConfig&               config
                    )
                    -> httpclient::NegotiatedProtocol
                {
                    const auto selected = stream.getAlpnSelected();

                    if( selected.empty() )
                    {
                        chkMayFallBackToHttp11( config.alpnOffer );

                        return httpclient::NegotiatedProtocol::withoutAlpn(
                            httpclient::HttpProtocol::Http11
                            );
                    }

                    return httpclient::NegotiatedProtocol::fromAlpn( selected );
                }

                /**
                 * @brief Refuses to fall back to HTTP/1.1 on a connection which did not offer it
                 *
                 * A peer which selects nothing leaves the connection to HTTP/1.1 (design 5.5). For
                 * an offer which named http/1.1 that is a protocol it asked for, and an EMPTY offer
                 * sent no ALPN at all, so HTTP/1.1 is what it expects. An offer which named
                 * protocols but not http/1.1 is different: it is the h2-only key's, or a session's
                 * configured for h2 alone, and either way the session decided as though this
                 * connection could never be HTTP/1.1. The request it was opened for may be one which
                 * HTTP/1.1 cannot carry - a streaming upload, which the HTTP/1.1 driver refuses only
                 * once an attempt is spent (ClientSession.h, the BodySource rule). So such a
                 * connection fails here, saying why, rather than fall back
                 * (notes/plans/issues/l7-f-wiring-design.md, 3.4)
                 */

                static void chkMayFallBackToHttp11( SAA_in const std::vector< std::string >& offer )
                {
                    bool offersHttp11 = false;

                    for( const auto& identifier : offer )
                    {
                        if( "http/1.1" == identifier )
                        {
                            offersHttp11 = true;
                        }
                    }

                    BL_CHK_T(
                        false,
                        offer.empty() || offersHttp11,
                        NotSupportedException(),
                        BL_MSG()
                            << "The peer selected no ALPN protocol, and this connection did not "
                            << "offer http/1.1, so it cannot fall back to HTTP/1.1"
                        );
                }
            };

            template
            <
                typename STREAM
            >
            class ClientTlsStreamOps< STREAM, false >
            {
            public:

                /**
                 * @brief A cleartext connection carries no ALPN extension, so the offer is a
                 * no-op rather than an error
                 *
                 * One configuration describes a connection whatever its scheme turns out to be,
                 * and a caller which offers "h2, http/1.1" has said nothing wrong by connecting in
                 * cleartext - it has said what it would offer if there were a handshake
                 */

                static void setAlpnOffer(
                    SAA_inout       typename STREAM::stream_t&                  stream,
                    SAA_in          const std::vector< std::string >&           offer
                    )
                {
                    BL_UNUSED( stream );
                    BL_UNUSED( offer );
                }

                static void chkFloor( SAA_inout typename STREAM::stream_t& stream )
                {
                    BL_UNUSED( stream );
                }

                static auto negotiatedProtocol(
                    SAA_inout       typename STREAM::stream_t&                  stream,
                    SAA_in          const ClientConnectionConfig&               config
                    )
                    -> httpclient::NegotiatedProtocol
                {
                    BL_UNUSED( stream );

                    return httpclient::NegotiatedProtocol::withoutAlpn( config.cleartextProtocol.value() );
                }
            };

        } // detail

        /******************************************************************************************
         * ================================ ClientConnectionTaskBase ==============================
         */

        /**
         * @brief The client's connection establishment task - design 5.1, 5.5 and 5.7
         *
         * Resolve, connect, optional tunnel, TLS handshake, floor check, ALPN, and then the driver
         * the negotiated protocol calls for. STREAM is one of the stranded stream policies of
         * design 3.1. Nothing WRITTEN here requires that - every timer is built on the socket's own
         * executor, which is the strand under a stranded policy and the I/O service under a plain
         * one - but nothing instantiates a plain one either, and a template nothing instantiates is
         * not compiled, let alone correct. So what is claimed is what is compiled: the two STRANDED
         * policies, which the probes of TestClientConnectionTaskBase.h name
         *
         * WHAT THE CHAIN IS, AND WHY IN THAT ORDER. MultiOperationTaskT is the outermost, because
         * its accounting has to see the completion of every operation the task will run; the
         * tunnel stage is under it, because it overrides beginPreHandshakeStage and
         * continueAfterResolved of the establisher; the establisher is under that. Both mix-ins
         * are parameterized on their base for the same reason - a hard-wired base would give this
         * task two TaskBase subobjects, or two establishers
         *
         * THE MULTI-OPERATION ACCOUNTING IS NOT ENTERED BEFORE THE HANDSHAKE, AND THIS CLASS MUST
         * KEEP IT THAT WAY. MultiOperationTaskT clears its accounting in scheduleNothrow, while
         * TcpConnectionEstablisherConnector::scheduleTaskFinishContinuation restarts the whole
         * resolve / connect / handshake transaction IN PLACE and never passes through it. So a
         * beginOperation(), or a handler ending with BL_TASKS_HANDLER_END_MULTIOP(), anywhere
         * before continueAfterConnected would leave a retry with a pending count carried over from
         * the attempt before - and if the terminal path had been taken the task would never
         * complete at all. Nothing in this class calls either: the connect deadline below is
         * deliberately outside the accounting, exactly as the tunnel stage under it is. A derived
         * driver (S4.2) begins its operations from onProtocolNegotiated onwards, which is after
         * the handshake and therefore after the last point a retry can restart from
         *
         * THE TWO PATHS OUT STAY DISTINGUISHABLE (design 3.2). cancelTask() is an external cancel
         * and completes the task failed with operation_aborted; a deliberate beginClose() is the
         * task deciding it is done and completes it successfully. Both converge on the single
         * terminal notifyReady of the mix-in. The connect deadline takes the FIRST of those, not
         * the second: a deadline which expired is not a task which decided it was done
         */

        template
        <
            typename STREAM
        >
        class ClientConnectionTaskBaseT :
            public MultiOperationTaskT< TcpTunnelStageT< TcpConnectionEstablisherConnector< STREAM > > >
        {
            BL_DECLARE_OBJECT_IMPL( ClientConnectionTaskBaseT )

        public:

            /*
             * Both are redeclared because the mix-in's are public and hide the establisher's
             * protected ones - which is what every derived task in this library does anyway
             * (SimpleHttpTask.h:57-58), so it is the house idiom rather than a workaround
             */

            typedef ClientConnectionTaskBaseT< STREAM >                         this_type;

            typedef MultiOperationTaskT
            <
                TcpTunnelStageT< TcpConnectionEstablisherConnector< STREAM > >
            >
            base_type;

            typedef httpclient::ClientDriverFactoryT< STREAM >                  factory_t;
            typedef std::shared_ptr< factory_t >                                factory_ptr_t;

        protected:

            typedef detail::ClientTlsStreamOps< STREAM >                        tls_ops_t;
            typedef httpclient::detail::ConnectionOpeningStreamOps< STREAM >    opening_ops_t;

            const httpclient::ConnectionKey                                     m_key;
            const factory_ptr_t                                                 m_driverFactory;
            const ClientConnectionConfig                                        m_config;

            /*
             * Written once, on the strand, by publishNegotiated( ), which then sets
             * m_isNegotiatedPublished. Off the strand it is read ONLY through negotiated( ), which
             * reads the flag first: a driver which IS this task answers ClientConnection::negotiated( )
             * by delegating to it, and never returns this member. A factory-built driver is given the
             * value at construction, below - the one moment it is in hand - and holds it const
             */

            httpclient::NegotiatedProtocol                                      m_negotiated;

            /*
             * Set by publishNegotiated( ), once m_negotiated holds the settled value, and never
             * cleared. negotiated( ) loads it first, so no reader off the strand reads m_negotiated
             * before the write is over - it reads m_unsettled until then
             */

            std::atomic< bool >                                                 m_isNegotiatedPublished;

            /*
             * What negotiated( ) answers until the value is published: default constructed,
             * HttpProtocol::Unknown with no identifier. Per object and const, so it lives exactly as
             * long as the member it stands in for and is never written
             * (notes/plans/issues/astra4-cs9-negotiated-publication-design.md, section 4)
             */

            const httpclient::NegotiatedProtocol                                m_unsettled;

            om::ObjPtr< httpclient::ClientConnection >                          m_connection;

            /*
             * Both under the task lock, wherever they are used
             */

            cpp::SafeUniquePtr< asio::deadline_timer >                          m_connectTimer;
            TimerArming                                                         m_connectTimerArming;

            /*
             * The reason for a cancel which is about to be made - the pool's, when it gives one
             * ( cancelReason( ) ), or the connect deadline's ( onConnectDeadline( ) ); the first one
             * given is kept. Under the task lock: written by those two, read by
             * onTaskStoppedNothrow( ), which TaskBase runs holding that lock
             */

            std::exception_ptr                                                  m_cancelReason;

            ClientConnectionTaskBaseT(
                SAA_in              httpclient::ConnectionKey                   key,
                SAA_in              factory_ptr_t                               driverFactory,
                SAA_in              ProxyConfig                                 proxyConfig = ProxyConfig::none(),
                SAA_in              ClientConnectionConfig                      config = ClientConnectionConfig(),
                SAA_in              const bool                                  logExceptions = true
                )
                :
                base_type(
                    std::string( key.host ),
                    key.port,
                    BL_PARAM_FWD( proxyConfig ),
                    logExceptions
                    ),
                m_key( BL_PARAM_FWD( key ) ),
                m_driverFactory( BL_PARAM_FWD( driverFactory ) ),
                m_config( BL_PARAM_FWD( config ) ),
                m_isNegotiatedPublished( false )
            {
                BL_CHK_T(
                    false,
                    nullptr != m_driverFactory,
                    ArgumentException(),
                    BL_MSG()
                        << "A client connection task requires a driver factory"
                    );

                base_type::m_maxRetryCount = m_config.maxHandshakeRetries;

                applyClientContext( std::integral_constant< bool, STREAM::isProtocolHandshakeNeeded >() );
            }

            /**
             * @brief Hands the configuration's client context to the stream policy, which builds
             * every stream of this task on it, a retry's included
             *
             * Selected at compile time, as ClientTlsStreamOps is and for the same reason: only a
             * TLS policy has a context to take. A cleartext connection does not consult it, as it
             * does not consult the ALPN offer. Only the overload called is instantiated, so a
             * cleartext policy never names the TLS policy's setter
             */

            void applyClientContext( SAA_in const std::true_type& /* isTls */ )
            {
                base_type::setClientContext( m_config.clientContext );
            }

            void applyClientContext( SAA_in const std::false_type& /* isTls */ ) NOEXCEPT
            {
            }

            /**
             * @brief The deadline of design 5.7, on the socket's own executor
             *
             * Under a stranded policy that executor IS the strand and a thread pool's io_service
             * is not, so a timer built on the pool would run its handler off the strand - the race
             * D13 exists to make unrepresentable. It is built per attempt because the socket is:
             * scheduleTaskFinishContinuation creates a new one on every retry, and a timer which
             * outlived its socket would be armed on the previous attempt's strand
             */

            void armConnectDeadline()
            {
                if(
                    m_config.connectTimeout.is_special() ||
                    m_config.connectTimeout.total_milliseconds() <= 0
                    )
                {
                    return;
                }

                cancelConnectDeadline();

                m_connectTimer.reset(
                    new asio::deadline_timer(
                        #if ( ( BOOST_VERSION / 100 ) >= 1072 )
                        base_type::getSocket().get_executor()
                        #else
                        base_type::getSocket().get_io_service()
                        #endif
                        )
                    );

                m_connectTimer -> expires_from_now( m_config.connectTimeout );

                m_connectTimer -> async_wait(
                    cpp::bind(
                        &this_type::onConnectDeadline,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        m_connectTimerArming.arm(),
                        asio::placeholders::error
                        )
                    );
            }

            /**
             * @brief Disarms the deadline; a derived driver calls it once the preface is away
             *
             * A handler which is already due still runs, and finds that its number is over
             */

            void cancelConnectDeadline() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                m_connectTimerArming.retire();

                if( m_connectTimer )
                {
                    eh::error_code ec;

                    m_connectTimer -> cancel( ec );
                }

                BL_NOEXCEPT_END()
            }

            /**
             * @brief The deadline expired - cancel the task, exactly as the TLS protocol deadline
             * of TcpSslBaseTasks.h does
             *
             * It is deliberately NOT one of the task handler macros. The macros complete the task
             * from the handler which failed first, and this handler is outside the
             * multi-operation accounting - the task may have no operation in flight at all when it
             * runs, since the tunnel stage is entered from inside the connect handler. What it
             * does instead touches no stream state: it takes the task lock and requests a cancel,
             * which reaches the stranded cancelTask() and is posted to the strand from there
             */

            void onConnectDeadline(
                SAA_in              const TimerArming::number_t                 number,
                SAA_in              const eh::error_code&                       ec
                ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                BL_MUTEX_GUARD( TaskBase::m_lock );

                if( asio::error::operation_aborted == ec || ! m_connectTimerArming.isCurrent( number ) )
                {
                    /*
                     * The deadline was disarmed, before it expired or after: the connection is up, or
                     * the attempt which it bounded is over
                     */

                    return;
                }

                BL_CHK_EC( ec, BL_MSG() << "The connect timer of a client connection failed" );

                if( Task::Running == TaskBase::m_state )
                {
                    BL_LOG(
                        Logging::debug(),
                        BL_MSG()
                            << "Cancelling a client connection to '"
                            << m_key.host
                            << ":"
                            << m_key.port.value()
                            << "' which did not establish within "
                            << m_config.connectTimeout
                        );

                    /*
                     * WHETHER THIS DEADLINE IS WHAT CANCELS, read before the cancel is requested and
                     * under the task lock, which a requestCancel( ) takes too. A deadline which fires
                     * on a task someone else has already cancelled does not claim that cancel: it
                     * gives no reason below, and only issues it again - cancelTask( ) once more.
                     * That is another cancel still on its way, whose attempt has not ended yet, where a
                     * second cancelTask( ) is harmless; or one which was requested and then lost between
                     * two steps of the handshake, CS-6's D-L3-1, which only the second one ends
                     */

                    const bool isDeadlineCancel = ! TaskBase::isCanceled();

                    TaskBase::requestCancelOrReissueInternal();

                    /*
                     * AND ITS REASON, as the pool's establishment bound gives one ( cancelReason( ) ):
                     * the cancel's own failure is operation_aborted, which says nothing about this
                     * deadline, and onTaskStoppedNothrow( ) chains the reason onto it. Set after the
                     * cancel is requested, which is safe - the cancel is posted to the strand, and
                     * the terminal needs this lock. A reason the pool gave first is kept
                     */

                    if( isDeadlineCancel && ! m_cancelReason )
                    {
                        m_cancelReason = std::make_exception_ptr(
                            BL_EXCEPTION(
                                TimeoutException(),
                                resolveMessage(
                                    BL_MSG()
                                        << "A connection to '"
                                        << m_key.host
                                        << ":"
                                        << m_key.port.value()
                                        << "' did not establish within "
                                        << m_config.connectTimeout
                                    )
                                )
                            );
                    }
                }

                BL_NOEXCEPT_END()
            }

            /**
             * @brief Arms the deadline, offers ALPN and arms the opening's capture, BEFORE the
             * pre-handshake stage is entered
             *
             * The deadline has to be armed before the stage and not after it. The stage owns no
             * timer, deliberately - one inside it would acquire obligation 2 of
             * beginPreHandshakeStage, since a stage with no socket I/O in flight is never woken by
             * the base cancelTask() - so this deadline is the only thing which bounds a proxy that
             * accepts the connection and then never answers, and a deadline armed after the stage
             * returned is never reached on that path at all
             *
             * WHY HERE AND NOT IN continueAfterResolved, WHICH WOULD ALSO COVER THE CONNECT. There
             * is no socket to build the timer on, and no stream to offer ALPN on, until the base's
             * continueAfterResolved has created one - and by the time it returns it has an
             * async_connect in flight, so anything which threw after it would complete the task
             * with an operation outstanding and re-enter the completion path from the connect
             * handler. That is the very failure mode MultiOperationTaskT exists to prevent, and
             * the pre-handshake phase is outside its accounting by construction. Here the connect
             * has completed and nothing is in flight, so a throw fails the task once and cleanly,
             * exactly as a tryConfigureConnectedStream failure would
             *
             * What is left outside the deadline is therefore the resolve and the TCP connect. Both
             * are bounded by the operating system, and the establisher has never had a connect
             * deadline of its own; the tunnel is the part which is bounded by nothing else
             *
             * Entered once per attempt, so a retry re-arms the deadline on the new socket and
             * re-offers ALPN on the new stream - neither can be carried over, because
             * scheduleTaskFinishContinuation creates both again. The opening's capture is armed on
             * that new stream as well, so what it records is the ClientHello of the attempt which
             * connected (httpclient::ConnectionOpening)
             */

            virtual bool beginPreHandshakeStage( SAA_in const cpp::bool_callback_t& continueCallback ) OVERRIDE
            {
                armConnectDeadline();

                tls_ops_t::setAlpnOffer( base_type::getStream(), m_config.alpnOffer );

                if( m_config.isOpeningCaptured )
                {
                    opening_ops_t::armCapture( base_type::getStream() );
                }

                return base_type::beginPreHandshakeStage( continueCallback );
            }

            /**
             * @brief Refuses a connection whose negotiated TLS parameters are below the floor
             * (design 3.3, D4)
             *
             * The ORDER is what this task owns and the rule itself is not: it is called from
             * continueAfterConnected before the protocol is read and before any driver exists, so
             * a connection which fails it carries no HTTP byte in either direction. What the floor
             * actually is lives in crypto::CryptoBase and is tested there
             *
             * Virtual so that a profile can tighten it, and so that the ordering above can be
             * exercised without a peer which negotiates a below-floor suite - which, against a
             * client context at security level 2, cannot be produced at all
             */

            virtual void chkNegotiatedParametersMeetFloor()
            {
                tls_ops_t::chkFloor( base_type::getStream() );
            }

            /**
             * @brief The connection is established and the protocol is settled - build the driver
             *
             * The whole NegotiatedProtocol travels to the factory, not the protocol it dispatches
             * on: the driver has to answer negotiated() afterwards and this is the only moment at
             * which the identifier the peer actually selected is in hand. The stream travels with
             * it by rvalue reference, because ownership moves - after the call the driver owns the
             * connected stream and this task does not, which is also why nothing here shuts it
             * down afterwards
             *
             * Returning false completes this task, which is the base behaviour: establishment is
             * all it does. A derived driver which IS the connection (design 5.1) overrides this,
             * keeps the stream, starts its own operations and returns true - and falls back to
             * this implementation for the protocol it does not speak, which is how an h2 task
             * whose peer selected http/1.1 hands the connected stream to the HTTP/1.1 driver
             */

            virtual bool onProtocolNegotiated()
            {
                auto connectedStream = base_type::detachStream();

                m_connection = m_driverFactory -> createDriver(
                    m_negotiated,
                    std::move( connectedStream ),
                    m_key
                    );

                BL_CHK_T(
                    false,
                    nullptr != m_connection.get(),
                    UnexpectedException(),
                    BL_MSG()
                        << "A client driver factory created no connection"
                    );

                return false;
            }

            /**
             * @brief Writes the settled value and then publishes it - the one write of m_negotiated
             *
             * THE WRITE, THEN THE FLAG, and both before anything reads the value: the trace in
             * continueAfterConnected( ), onProtocolNegotiated( ) - which publishes Ready on the h2 path
             * - and every reader through negotiated( ). A reader whose load of the flag sees it set
             * synchronizes with this store, so it reads the value written here and never one being
             * written
             *
             * AT MOST ONCE PER TASK, which is what makes one flag enough. continueAfterConnected( ) is
             * the handshake handler's continuation: the establisher restarts only an attempt whose
             * handshake did not complete, and refuses a second run of the task
             * (notes/plans/issues/astra4-cs9-negotiated-publication-design.md, section 1). The
             * assertion is the tripwire for a route which would write twice
             *
             * Protected, so that a test can publish a value it wrote; nothing else is exposed for it
             */

            void publishNegotiated( SAA_in httpclient::NegotiatedProtocol negotiated )
            {
                BL_ASSERT( ! m_isNegotiatedPublished.load() );

                m_negotiated = BL_PARAM_FWD( negotiated );

                m_isNegotiatedPublished.store( true );
            }

            virtual bool continueAfterConnected() OVERRIDE
            {
                base_type::ensureChannelIsOpen();

                /*
                 * Before anything is read off the connection or written to it
                 */

                chkNegotiatedParametersMeetFloor();

                publishNegotiated(
                    tls_ops_t::negotiatedProtocol(
                        base_type::getStream(),
                        m_config
                        )
                    );

                BL_LOG(
                    Logging::trace(),
                    BL_MSG()
                        << "Client connection to '"
                        << m_key.host
                        << ":"
                        << m_key.port.value()
                        << "' established; ALPN selected '"
                        << m_negotiated.alpn()
                        << "'"
                    );

                return onProtocolNegotiated();
            }

            /**
             * @brief Chains a cancel's reason - the pool's bound or the connect deadline - onto the
             * failure the cancel produced, owed-list row I6
             *
             * ONLY FOR A CANCELLED TASK WHICH FAILED AND WAS GIVEN A REASON. The failure is the
             * connector's own - the operation_aborted of the cancel, naming the endpoint - and it is
             * kept: the reason goes on it as its nested cause, in place, before TaskBase records it.
             * So the request which rode the connection, which reads this task's exception( ) when
             * it is answered, is told both. A failure which already carries a nested cause keeps
             * that one; a task which ended by itself before the cancel came was never cancelled
             *
             * WITH ONE EXCEPTION: a task which failed by itself after its TLS handshake still shuts its
             * TLS session down. The pool's bound can come during that shutdown: it gives its reason and
             * cancels, and the reason then goes onto the task's own failure, where it reads as context
             * and not as the cause. The connect deadline cannot, since it ends before the shutdown begins
             *
             * IN PLACE IS WHAT REACHES THE RECORDED EXCEPTION, on every platform: where
             * std::rethrow_exception( ) hands the catch a copy ( MSVC ), the copy shares
             * boost::exception's error-info container with the original by reference count, so the
             * cause added here is what the recorded failure carries - the property
             * InputConnector.h's copyForTarget( ) relies on. It needs a container to share, and a
             * failure which reaches here already carries error info
             */

            void chainCancelReason( SAA_in_opt const std::exception_ptr& eptr ) NOEXCEPT
            {
                if( ! eptr || ! m_cancelReason || ! base_type::isCanceled() )
                {
                    return;
                }

                try
                {
                    std::rethrow_exception( eptr );
                }
                catch( eh::exception& e )
                {
                    if( ! eh::get_error_info< eh::errinfo_nested_exception_ptr >( e ) )
                    {
                        e << eh::errinfo_nested_exception_ptr( m_cancelReason );
                    }
                }
                catch( std::exception& )
                {
                    /*
                     * A failure which carries no error info, so there is nothing to chain the reason to.
                     * The task still holds the failure and records it as it is
                     */
                }
            }

            /**
             * @brief The end of an attempt, or of the task: the connect deadline ends with it
             *
             * An attempt whose handshake failed may be started over from the resolve, and that attempt
             * arms a deadline of its own; until it does, the deadline of the one before must not end it.
             * And where the task ends with a TLS shutdown, that has the protocol timer of
             * TcpSslBaseTasks.h
             */

            virtual bool scheduleTaskFinishContinuation( SAA_in_opt const std::exception_ptr& eptrIn = nullptr ) OVERRIDE
            {
                cancelConnectDeadline();

                return base_type::scheduleTaskFinishContinuation( eptrIn );
            }

            virtual auto onTaskStoppedNothrow(
                SAA_in_opt          const std::exception_ptr&                   eptrIn = nullptr,
                SAA_inout_opt       bool*                                       isExpectedException = nullptr
                ) NOEXCEPT
                -> std::exception_ptr OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                /*
                 * The deadline holds a reference to this task for as long as it is armed. An attempt's
                 * end has disarmed it already, except where a task ends without its finish continuation
                 */

                cancelConnectDeadline();

                chainCancelReason( eptrIn );

                BL_NOEXCEPT_END()

                return base_type::onTaskStoppedNothrow( eptrIn, isExpectedException );
            }

        public:

            /**
             * @brief What the connection speaks and the identifier which settled it
             *
             * Safe from any thread at any time. Default constructed - HttpProtocol::Unknown with no
             * identifier - until the value is published ( publishNegotiated( ) ), and then the settled
             * value. The reference names an object which is never written afterwards: one taken before
             * the publication stays Unknown, so a caller which wants a later value asks again
             */

            auto negotiated() const NOEXCEPT -> const httpclient::NegotiatedProtocol&
            {
                return m_isNegotiatedPublished.load() ? m_negotiated : m_unsettled;
            }

            /**
             * @brief The driver the factory built, or nullptr if the task has not got that far
             */

            auto connection() const NOEXCEPT -> const om::ObjPtr< httpclient::ClientConnection >&
            {
                return m_connection;
            }

            auto key() const NOEXCEPT -> const httpclient::ConnectionKey&
            {
                return m_key;
            }

            /**
             * @brief The reason for a cancel which is about to follow, for the failure it produces
             * to carry - httpclient::ConnectionAttempt::cancelReason, owed-list row I6
             *
             * The pool gives one when it abandons the connection for its establishment bound, and
             * onTaskStoppedNothrow( ) chains it onto the cancel's failure. Additive: a cancel with no
             * reason, and a task which ends before the cancel arrives, are what they were. The first
             * reason given is kept - the pool's bound's or the connect deadline's, whichever gives
             * one first
             */

            void cancelReason( SAA_in const std::exception_ptr& reason ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                BL_MUTEX_GUARD( base_type::m_lock );

                if( ! m_cancelReason )
                {
                    m_cancelReason = reason;
                }

                BL_NOEXCEPT_END()
            }
        };

    } // tasks

} // bl

#endif /* __BL_HTTPCLIENT_CLIENTCONNECTIONTASKBASE_H_ */
