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

#ifndef __BL_HTTPCLIENT_CLIENTSESSION_H_
#define __BL_HTTPCLIENT_CLIENTSESSION_H_

#include <baselib/httpclient/impersonation/TlsProfileContext.h>
#include <baselib/httpclient/impersonation/FidelityReport.h>
#include <baselib/httpclient/impersonation/BrowserProfile.h>
#include <baselib/httpclient/impersonation/ChromiumHeaderOrder.h>
#include <baselib/httpclient/ConnectionPool.h>
#include <baselib/httpclient/HttpClientRequestTask.h>
#include <baselib/httpclient/Http1ConnectionTask.h>
#include <baselib/httpclient/Http1Codec.h>
#include <baselib/httpclient/ClientConnectionTaskBase.h>
#include <baselib/httpclient/ContentDecoder.h>
#include <baselib/httpclient/CookieJar.h>
#include <baselib/httpclient/RedirectPolicy.h>
#include <baselib/httpclient/HeaderProfile.h>
#include <baselib/httpclient/HeaderProfileRules.h>
#include <baselib/httpclient/ClientTypes.h>
#include <baselib/httpclient/ClientConnection.h>

#include <baselib/http2/Http2ConnectionTask.h>
#include <baselib/http2/Http2Profile.h>
#include <baselib/http2/Session.h>

#include <baselib/tasks/TaskBase.h>

#include <baselib/core/Uri.h>
#include <baselib/core/HostSpelling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <algorithm>
#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

BL_IID_DECLARE( ClientRequestTask, "60ee6482-6177-439f-a13b-b9ce8df9a09a" )
BL_IID_DECLARE( ClientSession, "a4f21ad6-e0fc-4d1a-9ca5-0a13c2bba35a" )

namespace bl
{
    namespace httpclient
    {
        /**
         * @brief Everything one session applies to every request it makes
         *
         * The four configuration values below are the ones the layers underneath already take, and
         * they are held here rather than merged into one flat struct so that a knob keeps the name
         * and the documentation it has where it is enforced
         *
         * WHAT THE SESSION DERIVES RATHER THAN COPIES. ConnectionPoolPolicy::drainingReserve and
         * ::idleTimeout are pool policy which only a driver can enforce, so the session's
         * connection factory writes them into the Http2ConnectionConfig of every connection it
         * builds - see makeConnectionFactory( ). Setting them in http2Config here instead would be
         * overwritten, and that is deliberate: there is one place each of those two numbers lives
         *
         * ::idleTimeout reaches BOTH drivers and has to, which is what L6 finding 5 was: the
         * HTTP/1.1 driver had no idle timer and the pool has no reaper, so an idle keep-alive
         * connection obtained through a session was nobody's. The h2 half goes through the
         * connection factory and the h1 half through the driver factory - see makeDriverFactory( )
         */

        struct ClientSessionConfig
        {
            ConnectionPoolPolicy                                                poolPolicy;
            HttpClientRequestConfig                                             requestConfig;

            tasks::ClientConnectionConfig                                       connectionConfig;
            tasks::Http2ConnectionConfig                                        http2Config;
            tasks::ProxyConfig                                                  proxyConfig;

            Http1ResponseLimits                                                 http1Limits;

            /**
             * @brief The header shape of design 6.5, by request kind
             *
             * A default constructed profile has no kind table at all, and that is the ordinary
             * non-impersonating session: the caller's headers are sent as the caller wrote them
             */

            HeaderProfile                                                       headerProfile;

            /**
             * @brief STRICT content-encoding - design 6.5 and the decoder deferral record
             *
             * Off: the accept-encoding sent is the profile's list intersected with the REGISTERED
             * decoders, so a server which keeps to the offer sends nothing that cannot be decoded,
             * and with no decoder registered (D9) the header is omitted altogether - which does not
             * stop a server coding a body (RFC 9110 12.5.3, and the note of
             * ContentDecoderRegistryT).
             *
             * On: the profile's list is sent exactly as the profile writes it and the body is
             * handed back in whatever coding the server chose, with its content-encoding intact -
             * for a caller who decodes it themselves. This is the mode which keeps the header
             * layer exact under impersonation while no decoder exists
             */

            cpp::ScalarTypeIniter< bool >                                       isStrictContentEncoding;

            /**
             * @brief The three identity fields of ConnectionKey which are the session's
             *
             * They are part of the pool's key because two requests which disagree about any of
             * them must not share a connection. ClientSession::profile( BrowserProfile ) replaces
             * the two profile ids with the names of its layers' registry entries, "<id>#<n>", so an
             * id of a caller's own ending in '#' and digits may name one of those
             * (SessionProfileRegistryT)
             */

            std::string                                                         tlsProfileId;
            std::string                                                         http2ProfileId;

            cpp::ScalarTypeIniter< std::uint32_t >                              verificationFlags;

            /**
             * @brief The caller's languages, most preferred first - see
             * ClientSession::acceptLanguages( ), which validates them as the constructor does
             */

            std::vector< std::string >                                          acceptLanguages;
        };

        /**
         * @brief What a caller holds after createRequestTask( ), and reads after it has run
         *
         * It is an interface and not the task class because the task is one of two things: a
         * single request, or a redirect chain of them. A caller schedules it as a tasks::Task and
         * reads the result through this
         */

        class ClientRequestTask : public om::Object
        {
            BL_DECLARE_INTERFACE( ClientRequestTask )

        public:

            /**
             * @brief The request as it was finally sent - after any redirect, with the session's
             * own headers on it
             *
             * Until the task starts it is the first request without a cookie of the jar, which is read then. So it
             * is not to be read while another thread may be starting the task
             */

            virtual const ClientRequest& request() const NOEXCEPT = 0;

            /**
             * @brief The response of the last hop
             */

            virtual const ClientResponse& response() const NOEXCEPT = 0;

            /**
             * @brief How many redirects were followed to reach it; zero for the ordinary request
             */

            virtual std::size_t redirectHops() const NOEXCEPT = 0;
        };

        /**
         * @brief The session of design 5.6 and 5.8
         *
         * An interface over ClientSessionT< STREAM >, so that the transport the session speaks is
         * a property of the object and not of every type which holds one
         */

        class ClientSession : public om::Object
        {
            BL_DECLARE_INTERFACE( ClientSession )

        public:

            /**
             * @brief Makes the task for one request; it is not scheduled
             *
             * The task runs once: a second run fails with an UnexpectedException, whatever became of the first
             *
             * The refusals below are made here. What a connection refuses, such as a method which no protocol may
             * carry, fails the task when it runs. The cookies which the request is sent with are those which the jar
             * has when the task starts, or none for a TRACE, and the time limit begins then too. A request which is
             * never run leaves the jar alone
             *
             * @throw ArgumentException when the URL is not an absolute http or https URL, or when a
             * request with a streamed body has more than one Content-Length
             * @throw NotSupportedException when the URL's scheme is not the one this session's
             * transport speaks, when no connection would go where the URL says (SessionHeaders::
             * isHostSupported( )), or when the request cannot be carried at all - see the
             * BodySource rule at ClientSessionT
             * @throw ArgumentException, or InvalidDataFormatException for one which does not parse,
             * when the request's initiatorOrigin( ) is not an absolute URI with a host - for any
             * session (ClientRequest::initiatorOrigin( ))
             */

            virtual auto createRequestTask(
                SAA_in          const ClientRequest&                            request,
                SAA_in_opt      const om::ObjPtrCopyable< BodySink >&           bodySink =
                                    om::ObjPtrCopyable< BodySink >()
                )
                -> om::ObjPtr< ClientRequestTask > = 0;

            /**
             * @brief The scheme this session's transport speaks - "http" or "https"
             */

            virtual const std::string& transportScheme() const NOEXCEPT = 0;

            virtual CookieJar& cookieJar() NOEXCEPT = 0;

            virtual ContentDecoderRegistry& decoders() NOEXCEPT = 0;

            /**
             * @brief The redirect policy the requests made from now on follow - design 5.6
             *
             * CONFIGURED BEFORE REQUESTS ARE MADE, OR BETWEEN THEM - never while another thread is
             * inside createRequestTask( ). Each request copies the policy into its own snapshot
             * there, with no lock, so a request already made is unaffected by a change and one
             * being made at the same moment races it. There is deliberately no lock, as there is
             * none on the decoder registry: this reference is how the policy is edited, and no
             * lock taken here could cover what a caller then does through it
             */

            virtual RedirectPolicy& redirectPolicy() NOEXCEPT = 0;

            /**
             * @brief The active header profile - design 6.5
             *
             * Set under the same contract as redirectPolicy( ): before requests are made or between
             * them, never concurrently with createRequestTask( ), which snapshots it unlocked
             */

            virtual const HeaderProfile& profile() const NOEXCEPT = 0;

            /**
             * @brief Replaces the header layer only - after a browser profile too, whose TLS and
             * HTTP/2 layers then stay in force (the L7-F note, 3.6), which browserProfile( ) says
             *
             * @throw ArgumentException for a profile which breaks a rule of HeaderProfileRules, before anything
             * changes. The constructor holds the configured one to the same rules
             */

            virtual void profile( SAA_in HeaderProfile profile ) = 0;

            /**
             * @brief Applies a browser profile to the requests made from now on: its TLS layer and
             * ALPN list to the connections they open, its HTTP/2 layer to those connections' HTTP/2
             * sessions, and its header layer to the requests themselves (the L7-F note)
             *
             * Each response to such a request carries its fidelity report, which states what the
             * connection and the request sent against the profile they were planned under:
             * om::qi< impersonation::FidelityReport >( response.impersonationReport( ) ) (the L7-G
             * note, 3.3 to 3.7)
             *
             * Set under redirectPolicy( )'s contract. Every refusal comes before anything changes:
             *
             * @throw NotSupportedException on a cleartext session, which carries none of the three
             * layers as a browser does; below OpenSSL 3.5, which cannot build the TLS layer; when
             * the profile's ALPN list, narrowed to this session's own offer, is empty, or has no h2
             * while the session's pool rides the HTTP/2 preface (ConnectionPoolPolicy::ridePreface,
             * which the session turns off when its own offer has no h2); for an OCSP or CT request
             * the linked OpenSSL cannot honour; and when the profile would add a layer of a kind of
             * which the session already holds SessionProfileRegistry::MAX_ENTRIES_PER_LAYER
             * @throw SecurityException from TlsProfileContext::create( ), naming a TLS name the
             * linked OpenSSL refuses
             * @throw ArgumentException when the profile's HTTP/2 layer breaks a rule of
             * http2::Session::chkClientProfile( ): a stream which no profile may name, a setting, a window
             * or a threshold out of its range, or an order of the pseudo-headers which does not have each of
             * them once; and when its header layer breaks one of HeaderProfileRules
             */

            virtual void profile( SAA_in impersonation::BrowserProfile profile ) = 0;

            /**
             * @brief The browser profile last set, or null for none
             *
             * Its header layer is the one in force unless profile( HeaderProfile ) was called after
             * it, which replaces the header layer alone - profile( ) is always the header layer in
             * force
             */

            virtual auto browserProfile() const -> std::shared_ptr< const impersonation::BrowserProfile > = 0;

            /**
             * @brief The caller's languages, most preferred first, which a profile's marked
             * accept-language is rendered from with its q-value ladder (the L7-F note, 3.8)
             *
             * Set under redirectPolicy( )'s contract; each request snapshots them. Empty, the
             * default, sends the profile's literal; so does a profile with no q-value ladder when
             * more than one language is set, which only a profile built in code can be - the loader
             * refuses a ladder left empty beside a marked accept-language
             *
             * @throw ArgumentException when one is not a language range of RFC 4647 2.1, named by
             * its position, or when there are more than MAX_ACCEPT_LANGUAGES
             */

            virtual const std::vector< std::string >& acceptLanguages() const NOEXCEPT = 0;

            virtual void acceptLanguages( SAA_in std::vector< std::string > languages ) = 0;

            enum : std::size_t
            {
                /**
                 * A generous multiple of what a browser sends: a bound on the list, as the profile
                 * loader bounds each of its lists
                 */

                MAX_ACCEPT_LANGUAGES = 32U,
            };

            virtual const om::ObjPtr< ConnectionPool >& pool() const NOEXCEPT = 0;

            virtual const ClientSessionConfig& config() const NOEXCEPT = 0;
        };

        /**
         * @brief The mutable state one session shares with every request task it makes
         *
         * A counted object of its own, and not the session, so that a request task in flight keeps
         * exactly what it reads alive - the jar it writes a Set-Cookie into and the registry it
         * asks for a decoder - without keeping the pool and the driver factory alive with it
         */

        template
        <
            typename E = void
        >
        class SessionStateT : public om::ObjectDefaultBase
        {
        public:

            CookieJar                                                           cookieJar;
            ContentDecoderRegistry                                              decoders;
        };

        typedef SessionStateT<>                                                 SessionState;
        typedef om::ObjectImpl< SessionState >                                  SessionStateImpl;

        /**
         * @brief Everything a request task needs from the session it came from, as ONE value
         *
         * Snapshotted at createRequestTask( ) so that a session reconfigured while a request is in
         * flight does not change what that request is doing halfway through. The snapshot itself is
         * taken with no lock, so a reconfiguration must not RACE it - the contract is stated at
         * ClientSession::redirectPolicy( ). The two things which are deliberately NOT snapshotted
         * are the cookie jar and the decoder registry: the jar is per session, thread safe and
         * meant to accumulate across requests, and the registry is populated once at set-up
         */

        struct SessionRequestPlan
        {
            om::ObjPtrCopyable< ConnectionPool >                                pool;
            om::ObjPtrCopyable< SessionState >                                  state;

            HttpClientRequestConfig                                             requestConfig;
            RedirectPolicy                                                      redirectPolicy;
            HeaderProfile                                                       headerProfile;

            /**
             * @brief The pool's own policy, for the DISPATCHED half of the retry
             *
             * The pool replays a request which was still queued behind a failed connection; a
             * request which had already been dispatched comes back through releaseStream( ) and a
             * fresh acquire( ), and the frozen S2.6 contract gives the pool no identity to count
             * those against. That half is this task's - see chkPrepareRetry( ), which applies
             * chkRequestMayBeReplayed( ) whole. The pool's queued half applies only its budget
             * clause, inline: a request which never left the queue was never sent
             */

            ConnectionPoolPolicy                                                policy;

            /**
             * @brief The identity fields of every key this request uses, with the host and the
             * port left to the hop's own URL
             */

            ConnectionKey                                                       templateKey;

            /**
             * @brief The one scheme this session speaks - ClientSessionT::transportScheme( )
             *
             * Carried as a field of its own rather than in templateKey.scheme, which keyFor( )
             * deliberately leaves to the hop's own URL. A REDIRECT TARGET IS A URL THIS SESSION
             * WAS NOT GIVEN BY ITS CALLER, so the rule createRequestTask( ) enforces has to be
             * enforced against it too - see chkPrepareNextHop( )
             */

            std::string                                                         transportScheme;

            cpp::ScalarTypeIniter< bool >                                       isStrictContentEncoding;

            /**
             * @brief Whether a request carrying a BodySource has to be routed to a key of its own
             *
             * See the BodySource rule at ClientSessionT: true when this session's transport may
             * produce an HTTP/1.1 connection, which is the only case in which the routing buys
             * anything
             */

            cpp::ScalarTypeIniter< bool >                                       isProtocolNegotiated;

            /**
             * @brief The caller's languages, most preferred first, which an accept-language the
             * profile marks is rendered from - ClientSession::acceptLanguages( )
             */

            std::vector< std::string >                                          acceptLanguages;

            /**
             * @brief The browser profile this request was planned under, or null, and whether
             * headerProfile is still that profile's own header layer
             *
             * What the fidelity report of each response reads (the L7-G note, 3.3): the request's
             * own snapshot, never the session's member, which the setter may move between requests
             */

            std::shared_ptr< const impersonation::BrowserProfile >              browserProfile;
            cpp::ScalarTypeIniter< bool >                                       isBrowserHeaderLayer;
        };

        /******************************************************************************************
         * ============================== The session's header work ===============================
         */

        /**
         * @brief The pure functions which turn a caller's request into the one which goes out
         *
         * Free of the session, of the pool and of any task, so that every one of them is testable
         * on its own and none of them can reach for state it was not given
         */

        template
        <
            typename E = void
        >
        class SessionHeadersT FINAL
        {
            BL_DECLARE_STATIC( SessionHeadersT )

        public:

            /**
             * @brief The marker this session puts in ConnectionKey::http2ProfileId for a request
             * which must not be carried over HTTP/1.1 - see the BodySource rule at ClientSessionT
             *
             * It is APPENDED to the session's own HTTP/2 profile id, so a session which has none
             * produces a key whose id is the marker alone, "#h2-only"
             */

            static const std::string& h2OnlyKeyMarker() NOEXCEPT
            {
                return g_h2OnlyKeyMarker;
            }

            static bool isH2OnlyKey( SAA_in const ConnectionKey& key )
            {
                const auto& marker = g_h2OnlyKeyMarker;

                return
                    key.http2ProfileId.size() >= marker.size() &&
                    0 == key.http2ProfileId.compare(
                        key.http2ProfileId.size() - marker.size(),
                        marker.size(),
                        marker
                        );
            }

            /**
             * @brief The HTTP/2 profile name a key carries - its http2ProfileId with the h2-only
             * marker taken off, which is what the session's profile registry is asked for
             */

            static std::string http2ProfileIdOf( SAA_in const ConnectionKey& key )
            {
                if( ! isH2OnlyKey( key ) )
                {
                    return key.http2ProfileId;
                }

                return key.http2ProfileId.substr( 0U, key.http2ProfileId.size() - g_h2OnlyKeyMarker.size() );
            }

            /**
             * @brief What the session computes for a request's headers, for buildRequestHeaders( )
             * to place where the profile marks them - the L7-F note, 3.7 to 3.10
             *
             * An empty value means "nothing to compute from", and then the profile's literal is
             * sent - except for host, which has no literal: a host marker with no value computed
             * is left out, and the driver writes the hop's own
             *
             * 'bodyLength' is the length of the request's body, or empty where there is no body or nobody knows its
             * length. 'isEmptyBodyLengthDue' says that there is none and that a browser says so, with a zero
             */

            struct ComputedValues
            {
                std::string                                                     host;
                std::string                                                     acceptLanguage;
                std::string                                                     secFetchSite;
                std::string                                                     bodyLength;
                cpp::ScalarTypeIniter< bool >                                   isEmptyBodyLengthDue;
            };

            /**
             * @brief Whether a browser says of this request that it has no body, with a content-length of zero. The
             * Fetch standard has it so for POST and PUT
             */

            static bool isEmptyBodyLengthDue( SAA_in const ClientRequest& request )
            {
                return ! request.hasBody() && ( "POST" == request.method() || "PUT" == request.method() );
            }

            /**
             * @brief Whether a string is a language range of RFC 4647 2.1 - "*", or 1*8ALPHA
             * followed by any number of "-" 1*8alphanum
             *
             * The caller's languages become header text, and http::HeaderList refuses only CR, LF
             * and NUL: a ',' or ';' inside a "language" would still change the list's structure
             */

            static bool isLanguageRange( SAA_in const std::string& value ) NOEXCEPT
            {
                if( "*" == value )
                {
                    return true;
                }

                std::size_t subtag = 0U;
                std::size_t length = 0U;

                for( std::size_t i = 0U; i <= value.size(); ++i )
                {
                    if( i == value.size() || '-' == value[ i ] )
                    {
                        if( 0U == length || length > 8U )
                        {
                            return false;
                        }

                        ++subtag;
                        length = 0U;

                        continue;
                    }

                    const auto c = value[ i ];

                    const bool isAlpha = ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' );
                    const bool isDigit = c >= '0' && c <= '9';

                    if( ! isAlpha && ! ( isDigit && subtag > 0U ) )
                    {
                        return false;
                    }

                    ++length;
                }

                return true;
            }

            /**
             * @brief The accept-language value of the caller's languages under a profile's
             * q-value ladder - the L7-F note, 3.8, and its Q5 (ii)
             *
             * The first language bare and each later one with the ladder's next step, as the
             * profile writes it, so the bytes are the browser's; past the ladder's end, its last
             * step again, which is Chromium's own rule (and a deviation the report lists for a
             * family whose rule differs, Firefox's). Empty - send the profile's literal - when no
             * languages are set, or when more than one is set and the ladder has no step to render
             * the second with
             */

            static std::string acceptLanguageValue(
                SAA_in          const std::vector< std::string >&               languages,
                SAA_in          const std::vector< std::string >&               ladder
                )
            {
                if( languages.empty() || ( languages.size() > 1U && ladder.empty() ) )
                {
                    return std::string();
                }

                std::string result = languages[ 0 ];

                for( std::size_t i = 1U; i < languages.size(); ++i )
                {
                    result += ",";
                    result += languages[ i ];
                    result += ";q=";
                    result += i - 1U < ladder.size() ? ladder[ i - 1U ] : ladder.back();
                }

                return result;
            }

            /**
             * @brief The value a chain's sec-fetch-site starts from when the request names an
             * initiator - see nextFetchSite( )
             */

            static const std::string& fetchSiteSameOrigin() NOEXCEPT
            {
                return g_fetchSiteSameOrigin;
            }

            /**
             * @brief One step of a chain's sec-fetch-site walk - Fetch Metadata 2.3 over the
             * request's URL list (the L7-F note, 3.10)
             *
             * 'current' is the chain's value so far: empty with no initiator, which no step moves,
             * and otherwise fetchSiteSameOrigin( ) until a step moves it. A URL which shares the
             * initiator's origin leaves the value as it is; one on the host the caller declared
             * same-site makes it same-site; any other makes it cross-site, and cross-site, once
             * reached, stays for the rest of the chain. Origins compare as Uri::origin( ) renders
             * them, and hosts as Uri holds them, lower-cased as it parses
             */

            static std::string nextFetchSite(
                SAA_in          const std::string&                              current,
                SAA_in          const net::Uri&                                 url,
                SAA_in          const std::string&                              initiatorOrigin,
                SAA_in          const std::string&                              sameSiteHost
                )
            {
                if( initiatorOrigin.empty() || g_fetchSiteCrossSite == current )
                {
                    return current;
                }

                if( url.origin() == initiatorOrigin )
                {
                    return current;
                }

                if( ! sameSiteHost.empty() && url.host() == sameSiteHost )
                {
                    return g_fetchSiteSameSite;
                }

                return g_fetchSiteCrossSite;
            }

            /**
             * @brief The key one request's URL resolves to
             *
             * @param templateKey the session's own identity fields - proxy, profiles and
             * verification flags; its host and port are ignored, because they are the URL's
             * @param isProtocolNegotiated whether this session's transport may produce an
             * HTTP/1.1 connection as well as an HTTP/2 one
             *
             * THE h2-ONLY MARKER, and why it is part of the key rather than a flag beside it. The
             * HTTP/1.1 driver refuses every request carrying a BodySource, and the session is the
             * only layer which knows both the request and what a connection for a key will speak.
             * A connection which does not offer http/1.1 is a DIFFERENT connection from one which
             * does - a peer may select only from what it was offered ( RFC 7301 3.1 ) - so two
             * requests which disagree about the offer must not share one, which is exactly what a
             * key is for. The session's connection factory reads the marker back off the key and
             * narrows the offer for it, so such a request cannot be dispatched to HTTP/1.1 at all
             *
             * It is appended rather than substituted so that a session which really does have two
             * HTTP/2 profiles keeps them apart, and a marker of its own is what makes the ordinary
             * requests to the same origin stay on the ordinary connection
             */

            static auto keyFor(
                SAA_in          const ClientRequest&                            request,
                SAA_in          const ConnectionKey&                            templateKey,
                SAA_in          const bool                                      isProtocolNegotiated
                )
                -> ConnectionKey
            {
                auto key = ConnectionKey::fromUri( request.url() );

                key.proxyId = templateKey.proxyId;
                key.tlsProfileId = templateKey.tlsProfileId;
                key.http2ProfileId = templateKey.http2ProfileId;
                key.verificationFlags = templateKey.verificationFlags;

                if( isProtocolNegotiated && nullptr != request.bodySource() )
                {
                    key.http2ProfileId += g_h2OnlyKeyMarker;
                }

                return key;
            }

            /**
             * @brief The content codings this session may advertise
             *
             * Design 6.5: the value actually sent is the profile's list INTERSECTED WITH THE
             * REGISTERED DECODERS, and with none registered (D9) the header is omitted. Strict
             * mode sends the profile's list exactly and takes the raw body back
             *
             * The intersection keeps the PROFILE's order, because the order is the fingerprint;
             * the registry's order is an artefact of who registered first
             */

            static std::string acceptEncodingValue(
                SAA_in          const std::vector< std::string >&               profileCodings,
                SAA_in          const std::vector< std::string >&               registeredCodings,
                SAA_in          const bool                                      isStrict
                )
            {
                std::string result;

                for( std::size_t i = 0U; i < profileCodings.size(); ++i )
                {
                    const auto& coding = profileCodings[ i ];

                    if( ! isStrict && ! contains( registeredCodings, coding ) )
                    {
                        continue;
                    }

                    if( ! result.empty() )
                    {
                        result += ", ";
                    }

                    result += coding;
                }

                return result;
            }

            /**
             * @brief Splits a Cookie field value into its name=value pairs, trimming OWS
             *
             * The pairs are kept as they were written - this is a merge and not a re-encode, so a
             * value is never normalized on its way through
             */

            static std::vector< std::string > splitCookiePairs( SAA_in const std::string& value )
            {
                std::vector< std::string > result;

                std::size_t pos = 0U;

                while( pos <= value.size() )
                {
                    const auto end = value.find( ';', pos );

                    const auto piece = str::ascii::trim_ws_copy(
                        value.substr(
                            pos,
                            std::string::npos == end ? std::string::npos : end - pos
                            )
                        );

                    if( ! piece.empty() )
                    {
                        result.push_back( piece );
                    }

                    if( std::string::npos == end )
                    {
                        break;
                    }

                    pos = end + 1U;
                }

                return result;
            }

            static std::string cookiePairName( SAA_in const std::string& pair )
            {
                const auto pos = pair.find( '=' );

                return std::string::npos == pos ? pair : pair.substr( 0U, pos );
            }

            /**
             * @brief ONE Cookie field, merged from the caller's and the jar's - RFC 6265 5.4
             *
             * AN HTTP/1.1 REQUEST CARRIES EXACTLY ONE Cookie FIELD, and a request which carries
             * two is malformed. The jar and the caller both produce one, so they are merged here
             * rather than both appended - and the place the two meet is specific: on a SAME-ORIGIN
             * redirect the caller's header survives RedirectPolicy::dropCredentialHeaders( ) while
             * the jar recomputes for the new target, so both are present and both are in scope
             *
             * THE CALLER'S PAIR WINS for a name they both carry. A caller who wrote a cookie by
             * hand named it deliberately, and the jar's value for that name would otherwise
             * silently override an explicit instruction - or, worse, be sent beside it, which is
             * a Cookie field with the same name twice
             */

            static std::string mergeCookieValues(
                SAA_in          const std::string&                              callerValue,
                SAA_in          const std::string&                              jarValue
                )
            {
                const auto callerPairs = splitCookiePairs( callerValue );
                const auto jarPairs = splitCookiePairs( jarValue );

                std::vector< std::string > names;

                for( std::size_t i = 0U; i < callerPairs.size(); ++i )
                {
                    names.push_back( cookiePairName( callerPairs[ i ] ) );
                }

                std::string result;

                for( std::size_t i = 0U; i < callerPairs.size(); ++i )
                {
                    appendCookiePair( result, callerPairs[ i ] );
                }

                for( std::size_t i = 0U; i < jarPairs.size(); ++i )
                {
                    /*
                     * BYTE EXACT, and deliberately not the shared contains( ). A cookie name is
                     * case sensitive (RFC 6265 4.1.1) and the jar's own identity comparison is
                     * exact, so it stores "sid" and "SID" as two cookies and emits both - folding
                     * case here would drop one of them and send a request the origin reads as
                     * signed out. The shared helper stays case-insensitive because the
                     * accept-encoding intersection needs it to be
                     */

                    if( containsExact( names, cookiePairName( jarPairs[ i ] ) ) )
                    {
                        continue;
                    }

                    appendCookiePair( result, jarPairs[ i ] );
                }

                return result;
            }

            /**
             * @brief The headers one request goes out with - the profile's set for its kind, the
             * caller's own, and the one Cookie field
             *
             * @param callerHeaders what the caller put on the request, minus anything a redirect
             * has already dropped
             * @param jarCookieValue CookieJar::cookieHeaderValue( ) for this hop's URL, or empty
             * @param computed what the session computed for this hop - see ComputedValues
             *
             * THE COMPUTED NAMES (the L7-F note, 3.7). A default the profile marks isComputed gets
             * the session's value in the default's position: host the hop's authority, and
             * accept-language and sec-fetch-site the values computed from the caller's languages
             * and the request's initiator, or their literals when there is nothing to compute from.
             * A caller's own value for any of them still wins, in the same position, as every
             * caller value does - so a caller's Host routes a profiled session as it routes any
             * other - except accept-encoding, which is always the session's
             *
             * THE MARKS ( ProfileHeaderPlace ). A mark for origin or referer is where the caller's own one goes, all of
             * them if there are several, and nothing goes out without one. A mark for cookie is where the one Cookie
             * field goes, which is last without a mark. The marks for content-length take the computed length and the
             * computed zero. With either of them in the list the caller's own content-length goes nowhere: the session
             * knows the length, has taken it from there, or there is none. But where the one which this request needs
             * is not there, the caller's goes with the rest of the caller's fields
             *
             * CHROMIUM'S TABLE ( CallerHeaderPlacement::ChromiumMap ). What the list places nowhere is mixed with the
             * defaults of the kind's headerMap, in the order which ChromiumHeaderOrder gives. The caller's value for
             * one of them goes out in its place, and several values of one name go out as one field, joined with ", ",
             * because the table has each name once. So has the caller's own accept and accept-language: Chromium puts
             * its defaults for these two behind the table, and only if they are missing. It treats priority the same,
             * but the caller's own stays where the list has it: a page hardly gives one, and a program has it from a
             * browser's request, where it is last
             *
             * THE CASING (the L7-F note, 3.5). Every name is rendered through the kind's
             * http1CaseMap as it is appended, so the HTTP/1.1 driver sends the profile's casing;
             * HTTP/2 lowercases every name it writes, and http::HeaderList compares names without
             * case, so nothing else reads the difference
             */

            static http::HeaderList buildRequestHeaders(
                SAA_in          const http::HeaderList&                         callerHeaders,
                SAA_in          const HeaderProfileForKind*                     kindProfile,
                SAA_in          const std::vector< std::string >&               profileCodings,
                SAA_in          const std::vector< std::string >&               registeredCodings,
                SAA_in          const bool                                      isStrict,
                SAA_in          const std::string&                              jarCookieValue,
                SAA_in_opt      const ComputedValues&                           computed = ComputedValues()
                )
            {
                std::string callerCookieValue;

                for( const auto& value : callerHeaders.getAll( g_headerCookie ) )
                {
                    appendCookiePair( callerCookieValue, value );
                }

                const auto cookieValue = mergeCookieValues( callerCookieValue, jarCookieValue );

                /*
                 * What the profile places anywhere, with the caller's value for it IN THE PROFILE'S POSITION -
                 * placement is part of the fingerprint (design 6.5), so a caller header which the browser also
                 * sends belongs where the browser sends it. The rest of the caller's goes where the profile puts
                 * what it does not know, in the caller's order
                 *
                 * accept-encoding is always the session's where the profile names it (the L7-F note's R1-9; CS-15),
                 * so a caller's own one never goes out - not beside the session's value, and not in place of its
                 * choice to send none. An absent field does not stop a server coding the body (RFC 9110 12.5.3, and
                 * the note of ContentDecoderRegistryT): one this session cannot decode is handed back as it
                 * arrived, labelled
                 */

                std::vector< std::string > placed;

                bool hasPlaceForLength = false;
                bool hasPlaceForZero = false;

                if( kindProfile )
                {
                    for( const auto& header : kindProfile -> defaultHeaders )
                    {
                        if( ! isInTheTable( header.name, kindProfile, callerHeaders ) )
                        {
                            placed.push_back( str::ascii::to_lower_copy( header.name ) );
                        }

                        if( ProfileHeaderPlace::Body == header.place )
                        {
                            hasPlaceForLength = true;
                        }
                        else if( ProfileHeaderPlace::EmptyBody == header.place )
                        {
                            hasPlaceForZero = true;
                        }
                    }
                }

                /*
                 * A place for the zero of an empty body is no place for the length of one, nor the other way round.
                 * Without one of its own, what the caller gave goes with the rest of the caller's fields. The drivers
                 * write the length of a buffered body, and without a body they take out all but a zero
                 */

                const bool isLengthWithTheRest =
                    ( ! hasPlaceForLength && ! computed.bodyLength.empty() ) ||
                    ( ! hasPlaceForZero && computed.isEmptyBodyLengthDue );

                http::HeaderList callerRemaining;

                for( std::size_t i = 0U; i < callerHeaders.size(); ++i )
                {
                    const auto& header = callerHeaders.at( i );

                    const bool isPlaced =
                        contains( placed, header.name() ) &&
                        ! ( isLengthWithTheRest && equalsIgnoreCase( header.name(), g_headerContentLength ) );

                    if( isIgnoredCallerHeader( header.name() ) || isPlaced )
                    {
                        continue;
                    }

                    callerRemaining.append( renderedName( header.name(), kindProfile ), cpp::copy( header.value() ) );
                }

                if( ! kindProfile )
                {
                    if( ! cookieValue.empty() )
                    {
                        callerRemaining.append( cpp::copy( g_headerCookie ), cpp::copy( cookieValue ) );
                    }

                    return callerRemaining;
                }

                /*
                 * One walk over the profile's list, in the profile's own order
                 */

                const auto placement = kindProfile -> callerHeaderPlacement.value();

                http::HeaderList result;

                bool isCookiePlaced = false;
                bool isRemainderPlaced = false;

                const auto placeTheRemainder = [ & ]() -> void
                {
                    if( isRemainderPlaced )
                    {
                        return;
                    }

                    isRemainderPlaced = true;

                    if( CallerHeaderPlacement::ChromiumMap == placement )
                    {
                        appendTheTable( result, callerRemaining, *kindProfile, computed );
                    }
                    else
                    {
                        appendAll( result, callerRemaining );
                    }
                };

                if( CallerHeaderPlacement::Prepended == placement )
                {
                    placeTheRemainder();
                }

                for( const auto& header : kindProfile -> defaultHeaders )
                {
                    if( isInTheTable( header.name, kindProfile, callerHeaders ) )
                    {
                        if( contains( kindProfile -> headerMap, header.name ) )
                        {
                            placeTheRemainder();
                        }

                        continue;
                    }

                    if(
                        CallerHeaderPlacement::BeforeAnchor == placement &&
                        equalsIgnoreCase( header.name, kindProfile -> callerHeaderAnchor )
                        )
                    {
                        placeTheRemainder();
                    }

                    const auto append = [ & ]( SAA_in const std::string& value ) -> void
                    {
                        result.append( renderedName( header.name, kindProfile ), cpp::copy( value ) );
                    };

                    if( equalsIgnoreCase( header.name, g_headerCookie ) )
                    {
                        isCookiePlaced = true;

                        if( ! cookieValue.empty() )
                        {
                            append( cookieValue );
                        }
                    }
                    else if( isIgnoredCallerHeader( header.name ) )
                    {
                        continue;
                    }
                    else if( ProfileHeaderPlace::Body == header.place )
                    {
                        if( ! computed.bodyLength.empty() )
                        {
                            append( computed.bodyLength );
                        }
                    }
                    else if( ProfileHeaderPlace::EmptyBody == header.place )
                    {
                        if( computed.isEmptyBodyLengthDue )
                        {
                            append( "0" );
                        }
                    }
                    else if( equalsIgnoreCase( header.name, g_headerAcceptEncoding ) )
                    {
                        const auto value = acceptEncodingValue( profileCodings, registeredCodings, isStrict );

                        if( ! value.empty() )
                        {
                            append( value );
                        }
                    }
                    else if( nullptr != callerHeaders.tryGet( header.name ) )
                    {
                        /*
                         * A caller who gave several gets all of them there, in their order, one field each. No
                         * profile names a field twice ( HeaderProfileRules )
                         */

                        for( const auto& callerValue : callerHeaders.getAll( header.name ) )
                        {
                            append( callerValue );
                        }
                    }
                    else if( ProfileHeaderPlace::None == header.place )
                    {
                        appendDefault( result, header, *kindProfile, computed );
                    }
                }

                /*
                 * Last, when nothing above was the place for it
                 */

                placeTheRemainder();

                if( ! isCookiePlaced && ! cookieValue.empty() )
                {
                    result.append( renderedName( g_headerCookie, kindProfile ), cpp::copy( cookieValue ) );
                }

                return result;
            }

            /**
             * @brief Whether a connection to the URL's host would go where the URL says
             *
             * Two kinds of host are refused. One in brackets which is no IPv6 address ( RFC 3986's IPvFuture )
             * would be looked up as the name without them, and share that name's connections and cookies. One
             * made of numbers alone which is not an IPv4 address in its usual spelling ( net::IPv4Spelling ) is
             * read by the resolver in a way of its own: 010.0.0.1 is 8.0.0.1. A browser rewrites such a host to
             * the plain address before it sends anything
             */

            static bool isHostSupported( SAA_in const net::Uri& url )
            {
                if( ! url.isIpLiteral() )
                {
                    return ! net::isUnusualIPv4Spelling( url.host() );
                }

                eh::error_code ec;

                const auto address = asio::ip::make_address( url.host(), ec );

                return ! ec && address.is_v6();
            }

            /**
             * @brief What a request which went out was, for the fidelity report's per-request
             * deviations (the L7-G note, 3.5) - facts read by the rules buildRequestHeaders( )
             * applied, and never the request's own fields
             *
             * @param given this hop's request as the caller gave it, whose fields buildRequestHeaders( ) got, and
             * @param kindProfile as that one was given it
             * @param sent the request which went out
             * @param headerProfile and @param languages the request's plan
             * @param fetchSite the chain's sec-fetch-site as it stood for this hop
             */

            static impersonation::FidelityRequestFacts fidelityFacts(
                SAA_in          const ClientRequest&                            given,
                SAA_in          const HeaderProfileForKind*                     kindProfile,
                SAA_in          const ClientRequest&                            sent,
                SAA_in          const HeaderProfile&                            headerProfile,
                SAA_in          const std::vector< std::string >&               languages,
                SAA_in          const std::string&                              fetchSite
                )
            {
                impersonation::FidelityRequestFacts facts;

                facts.profileCodings = headerProfile.acceptEncoding;
                facts.ladderSteps = headerProfile.acceptLanguageQValues.size();

                if( kindProfile )
                {
                    ComputedValues computed;

                    computed.acceptLanguage = acceptLanguageValue( languages, headerProfile.acceptLanguageQValues );
                    computed.secFetchSite = fetchSite;

                    for( std::size_t i = 0U; i < kindProfile -> defaultHeaders.size(); ++i )
                    {
                        const auto& header = kindProfile -> defaultHeaders[ i ];

                        if( ProfileHeaderPlace::None != header.place )
                        {
                            /*
                             * A mark: what goes there is the request's own, and no default of the profile's. Of the
                             * two for content-length a request needs one
                             */

                            const auto needed =
                                given.hasBody() ? ProfileHeaderPlace::Body : ProfileHeaderPlace::EmptyBody;

                            if( needed == header.place )
                            {
                                facts.isContentLengthPlaced = true;
                            }

                            continue;
                        }

                        if( equalsIgnoreCase( header.name, g_headerAcceptEncoding ) )
                        {
                            facts.isAcceptEncodingNamed = true;

                            continue;
                        }

                        const auto callerValues = given.headers().getAll( header.name );

                        if( ! callerValues.empty() )
                        {
                            /*
                             * A caller who writes what the profile sends has replaced nothing, and a Host is
                             * the URL's authority, whoever writes it
                             */

                            if(
                                ! equalsIgnoreCase( header.name, g_headerHost ) &&
                                (
                                    callerValues.size() > 1U ||
                                    callerValues.front() !=
                                        ( header.isComputed ? computedValueOf( header, computed ) : header.value )
                                )
                                )
                            {
                                facts.replacedDefaults.push_back( header.name );
                            }

                            continue;
                        }

                        /*
                         * A computed name went out computed only when the caller gave none, and
                         * there was something to compute it from - computedValueOf( )'s rule
                         */

                        if( ! header.isComputed )
                        {
                            continue;
                        }

                        if( equalsIgnoreCase( header.name, g_headerAcceptLanguage ) )
                        {
                            if( ! computed.acceptLanguage.empty() )
                            {
                                facts.renderedLanguages = languages.size();
                            }
                        }
                        else if( equalsIgnoreCase( header.name, g_headerSecFetchSite ) && ! fetchSite.empty() )
                        {
                            facts.isFetchSiteComputed = true;
                        }
                    }
                }

                if( const auto* const value = sent.headers().tryGet( g_headerAcceptEncoding ) )
                {
                    facts.isAcceptEncodingSent = true;
                    facts.acceptEncoding = *value;
                }

                /*
                 * The length as the driver leaves it ( http::RequestFields::setContentFields( ) ). It writes that of
                 * each buffered body, also of the empty one which a profile can send in place of none. For a streamed
                 * one it is the caller's, where there is one. And without a body only a zero stays
                 */

                const auto* const length = sent.headers().tryGet( g_headerContentLength );

                facts.isLengthSent =
                    nullptr != sent.body().get() ||
                    (
                        length &&
                        (
                            sent.hasBody() ||
                            ( "0" == *length && http::RequestFields::isContentExpected( sent.method() ) )
                        )
                    );

                facts.isEmptyBodyLengthMissing =
                    kindProfile && isEmptyBodyLengthDue( given ) && ! facts.isLengthSent.value();

                facts.isHostPutByTheDriver = nullptr == sent.headers().tryGet( g_headerHost );

                return facts;
            }

        private:

            static bool equalsIgnoreCase(
                SAA_in          const std::string&                              lhs,
                SAA_in          const std::string&                              rhs
                ) NOEXCEPT
            {
                if( lhs.size() != rhs.size() )
                {
                    return false;
                }

                for( std::size_t i = 0U; i < lhs.size(); ++i )
                {
                    if( str::ascii::to_lower_copy( lhs[ i ] ) !=
                        str::ascii::to_lower_copy( rhs[ i ] ) )
                    {
                        return false;
                    }
                }

                return true;
            }

            static bool contains(
                SAA_in          const std::vector< std::string >&               values,
                SAA_in          const std::string&                              value
                )
            {
                for( std::size_t i = 0U; i < values.size(); ++i )
                {
                    if( equalsIgnoreCase( values[ i ], value ) )
                    {
                        return true;
                    }
                }

                return false;
            }

            /**
             * @brief contains( )'s case-sensitive sibling, for the one comparison which must be
             * exact - see mergeCookieValues( )
             */

            static bool containsExact(
                SAA_in          const std::vector< std::string >&               values,
                SAA_in          const std::string&                              value
                )
            {
                for( std::size_t i = 0U; i < values.size(); ++i )
                {
                    if( values[ i ] == value )
                    {
                        return true;
                    }
                }

                return false;
            }

            static void appendCookiePair(
                SAA_inout       std::string&                                    result,
                SAA_in          const std::string&                              pair
                )
            {
                if( ! result.empty() )
                {
                    result += "; ";
                }

                result += pair;
            }

            /**
             * @brief The header names a caller may not set, because the session or the driver owns
             * them
             *
             * cookie is here only so that the copies above - the profile's defaults and the caller's - skip it:
             * its value is taken first, merged with the jar's and sent once, last. It is never dropped.
             *
             * proxy-authorization IS here, and that is the L2 review's second item settled.
             * Proxy credentials in this client are SESSION CONFIGURATION applied by the tunnel
             * stage (tasks::ProxyConfig, design 3.6) and never a request header - and RFC 9110
             * 11.7.1 makes Proxy-Authorization hop-by-hop, so a caller-supplied one on a request
             * which goes through a CONNECT tunnel is a credential sent to the ORIGIN rather than
             * to the proxy. Dropping it here is what makes RedirectPolicy::dropCredentialHeaders(
             * )'s removal of the same field a no-op by construction, so the tunnel stage and the
             * redirect policy agree rather than merely happening not to disagree
             */

            static bool isIgnoredCallerHeader( SAA_in const std::string& name )
            {
                return
                    equalsIgnoreCase( name, g_headerCookie ) ||
                    equalsIgnoreCase( name, g_headerProxyAuthorization );
            }

            /**
             * @brief A name as the kind's http1CaseMap spells it, or as given with no profile
             */

            static std::string renderedName(
                SAA_in          const std::string&                              name,
                SAA_in          const HeaderProfileForKind*                     kindProfile
                )
            {
                return kindProfile ? Http1RequestSerializer::renderName( name, *kindProfile ) : cpp::copy( name );
            }

            /**
             * @brief The value of a default the profile marks isComputed, when the caller gave none
             *
             * The loader marks exactly the four names the session computes, and accept-encoding is
             * computed before this is reached; a mark on any other name can only come from a
             * profile built in code, and is then sent as the literal it carries
             */

            static std::string computedValueOf(
                SAA_in          const ProfileHeader&                            header,
                SAA_in          const ComputedValues&                           computed
                )
            {
                if( equalsIgnoreCase( header.name, g_headerHost ) )
                {
                    return computed.host;
                }

                if( equalsIgnoreCase( header.name, g_headerAcceptLanguage ) && ! computed.acceptLanguage.empty() )
                {
                    return computed.acceptLanguage;
                }

                if( equalsIgnoreCase( header.name, g_headerSecFetchSite ) && ! computed.secFetchSite.empty() )
                {
                    return computed.secFetchSite;
                }

                return header.value;
            }

            /**
             * @brief Whether a name of the profile's list goes into Chromium's table for this request: a member of
             * the kind's headerMap always, and accept and accept-language when the caller gives them
             */

            static bool isInTheTable(
                SAA_in          const std::string&                              name,
                SAA_in          const HeaderProfileForKind*                     kindProfile,
                SAA_in          const http::HeaderList&                         callerHeaders
                )
            {
                return
                    CallerHeaderPlacement::ChromiumMap == kindProfile -> callerHeaderPlacement &&
                    (
                        contains( kindProfile -> headerMap, name ) ||
                        (
                            (
                                equalsIgnoreCase( name, g_headerAccept ) ||
                                equalsIgnoreCase( name, g_headerAcceptLanguage )
                            ) &&
                            nullptr != callerHeaders.tryGet( name )
                        )
                    );
            }

            /**
             * @brief Appends a default of the profile's with its value, or nothing for a marker with nothing
             * computed and no literal - host always, accept-language and sec-fetch-site only in a profile built in
             * code. For host the driver writes the hop's own Host where it writes it
             */

            static void appendDefault(
                SAA_inout       http::HeaderList&                               target,
                SAA_in          const ProfileHeader&                            header,
                SAA_in          const HeaderProfileForKind&                     kindProfile,
                SAA_in          const ComputedValues&                           computed
                )
            {
                auto value = header.isComputed ? computedValueOf( header, computed ) : header.value;

                if( header.isComputed && value.empty() )
                {
                    return;
                }

                target.append( renderedName( header.name, &kindProfile ), std::move( value ) );
            }

            /**
             * @brief Appends what Chromium holds in its hash table: the caller's fields, one for each name, and the
             * defaults of the kind's headerMap which the caller does not give
             */

            static void appendTheTable(
                SAA_inout       http::HeaderList&                               target,
                SAA_in          const http::HeaderList&                         callerHeaders,
                SAA_in          const HeaderProfileForKind&                     kindProfile,
                SAA_in          const ComputedValues&                           computed
                )
            {
                std::vector< std::string > callerNames;

                for( std::size_t i = 0U; i < callerHeaders.size(); ++i )
                {
                    if( ! contains( callerNames, callerHeaders.at( i ).name() ) )
                    {
                        callerNames.push_back( callerHeaders.at( i ).name() );
                    }
                }

                const auto names = impersonation::ChromiumHeaderOrder::order( callerNames, kindProfile.headerMap );

                for( const auto& name : names )
                {
                    const auto values = callerHeaders.getAll( name );

                    if( ! values.empty() )
                    {
                        /*
                         * An empty value leaves its comma, and no space at the end, as in Chromium
                         */

                        std::string joined = values.front();

                        for( std::size_t i = 1U; i < values.size(); ++i )
                        {
                            joined += ", " + values[ i ];
                        }

                        joined = str::ascii::trim_ws_copy( joined );

                        for( const auto& callerName : callerNames )
                        {
                            if( equalsIgnoreCase( callerName, name ) )
                            {
                                target.append( cpp::copy( callerName ), std::move( joined ) );

                                break;
                            }
                        }

                        continue;
                    }

                    for( const auto& header : kindProfile.defaultHeaders )
                    {
                        if( equalsIgnoreCase( header.name, name ) )
                        {
                            appendDefault( target, header, kindProfile, computed );
                        }
                    }
                }
            }

            static void appendAll(
                SAA_inout       http::HeaderList&                               target,
                SAA_in          const http::HeaderList&                         source
                )
            {
                for( std::size_t i = 0U; i < source.size(); ++i )
                {
                    const auto& header = source.at( i );

                    target.append( cpp::copy( header.name() ), cpp::copy( header.value() ) );
                }
            }

            static const std::string                                            g_headerCookie;
            static const std::string                                            g_headerAcceptEncoding;
            static const std::string                                            g_headerProxyAuthorization;
            static const std::string                                            g_headerHost;
            static const std::string                                            g_headerContentLength;
            static const std::string                                            g_headerAccept;
            static const std::string                                            g_headerAcceptLanguage;
            static const std::string                                            g_headerSecFetchSite;
            static const std::string                                            g_fetchSiteSameOrigin;
            static const std::string                                            g_fetchSiteSameSite;
            static const std::string                                            g_fetchSiteCrossSite;
            static const std::string                                            g_h2OnlyKeyMarker;
        };

        BL_DEFINE_STATIC_CONST_STRING( SessionHeadersT, g_headerCookie )            = "cookie";
        BL_DEFINE_STATIC_CONST_STRING( SessionHeadersT, g_headerAcceptEncoding )    = "accept-encoding";
        BL_DEFINE_STATIC_CONST_STRING( SessionHeadersT, g_headerProxyAuthorization ) = "proxy-authorization";
        BL_DEFINE_STATIC_CONST_STRING( SessionHeadersT, g_headerHost )              = "host";
        BL_DEFINE_STATIC_CONST_STRING( SessionHeadersT, g_headerContentLength )     = "content-length";
        BL_DEFINE_STATIC_CONST_STRING( SessionHeadersT, g_headerAccept )            = "accept";
        BL_DEFINE_STATIC_CONST_STRING( SessionHeadersT, g_headerAcceptLanguage )    = "accept-language";
        BL_DEFINE_STATIC_CONST_STRING( SessionHeadersT, g_headerSecFetchSite )      = "sec-fetch-site";
        BL_DEFINE_STATIC_CONST_STRING( SessionHeadersT, g_fetchSiteSameOrigin )     = "same-origin";
        BL_DEFINE_STATIC_CONST_STRING( SessionHeadersT, g_fetchSiteSameSite )       = "same-site";
        BL_DEFINE_STATIC_CONST_STRING( SessionHeadersT, g_fetchSiteCrossSite )      = "cross-site";
        BL_DEFINE_STATIC_CONST_STRING( SessionHeadersT, g_h2OnlyKeyMarker )         = "#h2-only";

        typedef SessionHeadersT<>                                               SessionHeaders;

        /******************************************************************************************
         * ============================== SessionRequestTaskT =====================================
         */

        /**
         * @brief One request through a session, redirects included - design 5.6
         *
         * A WRAPPER TASK AND NOT ONE REQUEST TASK, because following a redirect means sending a
         * SECOND request: HttpClientRequestTaskT is one request over one connection by
         * construction (design 5.3) and must stay that way. The library's own idiom for "one task
         * which runs a sequence of tasks" is WrapperTaskBase plus continuationTask( ), which is
         * what RetryableWrapperTaskT does for a retry, and this is the same shape for a hop
         *
         * WHAT RUNS BETWEEN TWO HOPS, and it is all of the session's own work: the response's
         * Set-Cookie fields go into the jar, the body is decoded if a decoder is registered for
         * its coding, the redirect policy decides, and the next request is built from the
         * decision - with the credentials dropped on a cross-origin hop and the Cookie field
         * recomputed for the new target
         *
         * THE FIRST HOP IS MADE TWICE: by the constructor, for the refusals of createRequestTask( ) and
         * without the jar, and for good when the task is scheduled, with the cookies of that moment. The
         * task needs a hop before it runs, since every question about its state goes to the hop
         *
         * A CALLER'S BodySink AND A REDIRECT ARE MUTUALLY EXCLUSIVE, deliberately. BodySink
         * carries no status (ClientTypes.h: onData and onComplete, and nothing else), so a hop's
         * body cannot be told from the final one on the way through, and a streamed 302 body
         * would reach the caller's sink as if it were the answer. So a request with a sink
         * installed does not follow redirects: its 3xx is handed back, which is the behaviour of
         * the existing client and of this one with redirects off
         */

        template
        <
            typename E = void
        >
        class SessionRequestTaskT :
            public tasks::WrapperTaskBase,
            public ClientRequestTask
        {
            BL_DECLARE_OBJECT_IMPL( SessionRequestTaskT )

            BL_QITBL_BEGIN()
                BL_QITBL_ENTRY( ClientRequestTask )
                BL_QITBL_ENTRY_CHAIN_BASE( tasks::WrapperTaskBase )
            BL_QITBL_END( tasks::Task )

        public:

            typedef SessionRequestTaskT< E >                                    this_type;
            typedef tasks::WrapperTaskBase                                      base_type;

        protected:

            const SessionRequestPlan                                            m_plan;
            const om::ObjPtrCopyable< BodySink >                                m_bodySink;

            /*
             * The caller's request, carried forward from hop to hop: its URL and method are the
             * next hop's, and its headers are the caller's own with whatever a cross-origin hop
             * has already dropped. The request which actually went out - the caller's, plus the
             * profile's set and the one Cookie field - is m_request
             */

            ClientRequest                                                       m_next;
            ClientRequest                                                       m_request;
            ClientResponse                                                      m_response;

            cpp::ScalarTypeIniter< std::size_t >                                m_hops;

            /*
             * Whether a redirect of this chain has dropped the body, and with it the fields which describe
             * one. The hops behind it, and their retries, have none either, so nothing clears this
             */

            cpp::ScalarTypeIniter< bool >                                       m_isContentDropped;

            /**
             * @brief How many attempts THIS hop has already spent - the dispatched half of the
             * retry of design 5.4. The hop which the constructor makes is none: see scheduleNothrow( )
             */

            cpp::ScalarTypeIniter< std::size_t >                                m_attempts;

            /**
             * @brief The instant the WHOLE chain must be done by, or not_a_date_time for no bound
             *
             * Design 5.7's "request total, including pool wait" is a deadline for the REQUEST, and
             * a request through a session is a chain of hops and attempts each of which is a fresh
             * HttpClientRequestTaskT arming its own full total timer. Without a deadline chained
             * through them the bound is the per-hop timeout times the retry budget times the hop
             * limit - thirty minutes becomes forty hours, and a peer which answers slowly and then
             * redirects can hold a caller for as long as it likes
             *
             * It is set when the task is first scheduled, from the budget which the constructor worked out: a
             * caller may make a request long before it is run. Every hop gets it as it is, and not what is left
             * of it, which would start anew wherever the hop has to wait
             */

            const time::time_duration                                           m_budget;
            time::ptime                                                         m_deadline;

            /*
             * Under the wrapper's lock, with the hop: whether the task has been scheduled, and whether its chain
             * is over, whatever became of it. It runs only once - see scheduleNothrow( )
             */

            cpp::ScalarTypeIniter< bool >                                       m_wasScheduled;
            cpp::ScalarTypeIniter< bool >                                       m_isChainOver;

            om::ObjPtr< HttpClientRequestTaskImpl >                             m_hop;

            /*
             * The cancel latch of the wrapper itself, for the reason RetryableWrapperTaskT states:
             * the forwarding requestCancel( ) reaches only the hop which happens to be wrapped at
             * the time of the call, and the operation this task represents is the whole chain
             */

            std::atomic< bool >                                                 m_cancelRequested;

            /*
             * The chain's sec-fetch-site, walked over its hops as Fetch Metadata 2.3 walks a
             * request's URL list (the L7-F note, 3.10): empty with no initiator, so the profile's
             * literal is sent; otherwise same-origin while every hop has shared the initiator's
             * origin, same-site from a hop to the host the caller declared same-site, and
             * cross-site from the first other hop, for the rest of the chain. advanceFetchSite( )
             * moves it per hop and leaves it where it was for a hop it has seen, so a retry of the
             * hop does not move it
             */

            std::string                                                         m_initiatorOrigin;
            std::string                                                         m_sameSiteHost;
            std::string                                                         m_fetchSite;

            SessionRequestTaskT(
                SAA_in              SessionRequestPlan                          plan,
                SAA_in              ClientRequest                               request,
                SAA_in_opt          om::ObjPtrCopyable< BodySink >              bodySink =
                                        om::ObjPtrCopyable< BodySink >()
                )
                :
                m_plan( BL_PARAM_FWD( plan ) ),
                m_bodySink( BL_PARAM_FWD( bodySink ) ),
                m_next( BL_PARAM_FWD( request ) ),
                m_budget( budgetFor( m_next, m_plan.requestConfig ) ),
                m_cancelRequested( false )
            {
                if( ! m_next.initiatorOrigin().empty() )
                {
                    /*
                     * Parsed and serialized again, so that it compares as Uri::origin( ) renders
                     * a hop's - a default port spelled out or left out alike - and refused here,
                     * at createRequestTask( ), when it is not an absolute URI with a host. A host
                     * compares as it is held, since Uri lower-cases every host it parses
                     */

                    m_initiatorOrigin = net::Uri::parse( m_next.initiatorOrigin() ).origin();
                    m_fetchSite = SessionHeaders::fetchSiteSameOrigin();

                    if( m_next.isSameSite() )
                    {
                        m_sameSiteHost = m_next.url().host();
                    }
                }

                /*
                 * This is the rest of what createRequestTask( ) refuses, and it gives the questions about the
                 * state of this task a hop to go to. The hop never runs: scheduleNothrow( ) makes the one which
                 * does. The jar is not read for it, since each read counts as a use of the cookies which it gives
                 */

                startHop( m_budget, false /* isJarRead */ );
            }

            /**
             * @brief Moves the chain's sec-fetch-site for one hop's URL - see m_fetchSite and
             * SessionHeaders::nextFetchSite( )
             */

            void advanceFetchSite( SAA_in const net::Uri& url )
            {
                m_fetchSite = SessionHeaders::nextFetchSite( m_fetchSite, url, m_initiatorOrigin, m_sameSiteHost );
            }

            /**
             * @brief How long the chain may take, from the caller's request and the config, or neg_infin
             *
             * The effective duration is the request's own when it set one and the session's
             * otherwise, which is HttpClientRequestTaskT::effectiveTimeout( )'s rule - it is not
             * reachable from here, and stating it twice is cheaper than opening that class
             *
             * A duration which would not ARM A TIMER at the hop means no deadline here either:
             * unset, neg_infin and non-positive already mean "no total timeout" one layer down,
             * and a chain deadline which bound what the hop's own timer does not would be a
             * behaviour this client never had
             */

            static auto budgetFor(
                SAA_in          const ClientRequest&                            request,
                SAA_in          const HttpClientRequestConfig&                  config
                )
                -> time::time_duration
            {
                const auto total =
                    request.totalTimeout().is_special()
                        ? config.totalTimeout
                        : request.totalTimeout();

                return HttpClientRequestConfig::isArmed( total ) ? total : time::time_duration( time::neg_infin );
            }

            /**
             * @brief What is left of the chain's budget, or neg_infin when it has none
             *
             * @throw TimeoutException when the budget is spent - which is the chain's own way of
             * ending, and is marked expected for the reason the hop's timeout is: a deadline
             * which was reached is not a defect to be logged as a failure
             *
             * The URL goes in through redactedUrl( ) and not net::Uri::toString( ), which is the
             * second of the two sites astra H20 named - see that function. No case reaches this
             * throw (L6's finding 3 records it as a guard), so the pin for the rendering is the
             * hop's own timeout message in utf_baselib_httpclient
             */

            auto chkRemainingBudget() const -> time::time_duration
            {
                const auto remaining =
                    HttpClientRequestTaskImpl::timeLeft( m_deadline, time::microsec_clock::universal_time() );

                BL_CHK_T(
                    false,
                    remaining.is_special() || HttpClientRequestConfig::isArmed( remaining ),
                    TimeoutException() << eh::errinfo_is_expected( true ),
                    BL_MSG()
                        << "HTTP "
                        << m_next.method()
                        << " request to '"
                        << redactedUrl( m_next.url() )
                        << "' has timed out - the request's budget was spent by the "
                        << m_hops.value()
                        << " redirect hop(s) and the attempts before it"
                    );

                return remaining;
            }

            /**
             * @brief The key one hop's URL resolves to - see SessionHeaders::keyFor( )
             */

            auto keyFor( SAA_in const ClientRequest& request ) const -> ConnectionKey
            {
                return SessionHeaders::keyFor(
                    request,
                    m_plan.templateKey,
                    m_plan.isProtocolNegotiated.value()
                    );
            }

            /**
             * @brief Builds the request which actually goes out for one hop, with this value of the jar for its
             * Cookie field
             */

            auto prepareRequest(
                SAA_in          const ClientRequest&                            next,
                SAA_in          const std::string&                              jarCookieValue
                ) const
                -> ClientRequest
            {
                ClientRequest request( next );

                const HeaderProfileForKind* kindProfile = nullptr;

                const auto pos = m_plan.headerProfile.byRequestKind.find( next.kind() );

                if( pos != m_plan.headerProfile.byRequestKind.end() )
                {
                    kindProfile = &pos -> second;
                }

                /*
                 * What a profile's computed names get, for this hop: the hop's own authority, the
                 * value :authority gets over HTTP/2; the caller's languages under the profile's
                 * ladder; and the chain's sec-fetch-site as advanceFetchSite( ) left it
                 */

                SessionHeaders::ComputedValues computed;

                computed.host = Http1RequestSerializer::hostHeaderValue( next.url() );
                computed.acceptLanguage = SessionHeaders::acceptLanguageValue(
                    m_plan.acceptLanguages,
                    m_plan.headerProfile.acceptLanguageQValues
                    );
                computed.secFetchSite = m_fetchSite;
                computed.bodyLength = bodyLengthOf( next );
                computed.isEmptyBodyLengthDue = SessionHeaders::isEmptyBodyLengthDue( next );

                auto headers = SessionHeaders::buildRequestHeaders(
                    next.headers(),
                    kindProfile,
                    m_plan.headerProfile.acceptEncoding,
                    m_plan.state -> decoders.registeredCodings(),
                    m_plan.isStrictContentEncoding.value(),
                    jarCookieValue,
                    computed
                    );

                if( m_isContentDropped )
                {
                    /*
                     * Here and not where the body is dropped, since a profile's defaults can name one of
                     * these fields too, and the merge would bring it back
                     */

                    RedirectPolicy::dropContentHeaders( headers );
                }

                if( ! kindProfile && ! next.hasBody() && http::RequestFields::isContentExpected( next.method() ) )
                {
                    /*
                     * A server may answer 411 to such a request which does not say that it is empty. Under a
                     * profile it is the profile's to say what its browser sends, and the drivers cannot tell
                     * whether there is one
                     */

                    headers.set( "Content-Length", "0" );
                }

                request.headers( std::move( headers ) );

                if( kindProfile )
                {
                    request.http2HeadersWeight( kindProfile -> http2HeadersWeight );

                    if( kindProfile -> isEmptyBodySentAsData && computed.isEmptyBodyLengthDue )
                    {
                        /*
                         * A body which is empty and not missing: over HTTP/2 it is an empty DATA frame which ends
                         * the stream, and over HTTP/1.1 nothing
                         */

                        auto empty = data::DataBlock::createInstance( 1U /* capacity */ );

                        empty -> setSize( 0U );

                        request.body( om::ObjPtrCopyable< data::DataBlock >( empty ) );
                    }
                }

                return request;
            }

            /**
             * @brief The length of a request's body as its Content-Length says it, or empty where it has none
             *
             * @throw ArgumentException if the caller gives two for a streamed body. The drivers refuse that too, but
             * under a profile which has a place for the length they see one
             */

            static std::string bodyLengthOf( SAA_in const ClientRequest& request )
            {
                if( const auto& body = request.body() )
                {
                    return std::to_string( body -> size() - body -> offset1() );
                }

                if( ! request.hasBody() )
                {
                    return std::string();
                }

                auto headers = request.headers();

                http::RequestFields::setContentFields(
                    request.method(),
                    http::RequestContent::Streamed,
                    0U /* bufferedSize */,
                    headers
                    );

                const auto* const length = headers.tryGet( "content-length" );

                return length ? *length : std::string();
            }

            /**
             * @brief Makes the task of the next hop
             *
             * @param remaining what is left of the chain's budget, or neg_infin where there is none. The caller
             * asks chkRemainingBudget( ) for it FIRST, because that can throw and nothing of this task's state may
             * have moved when it does - the queue turns a throw out of continuationTask( ) into this task's
             * failure, and a half started hop would be observed by whatever looks at it afterwards
             *
             * @param isJarRead whether the hop gets the cookies of the jar: all but the one which the constructor
             * makes, which never runs
             */

            void startHop(
                SAA_in          const time::time_duration&                      remaining,
                SAA_in          const bool                                      isJarRead
                )
            {
                advanceFetchSite( m_next.url() );

                /*
                 * A TRACE gets no cookie, since the server sends back what it gets ( http::RequestFields::
                 * chkTraceRequest( ) ). isHttpApi is TRUE from this client and there is no second answer to
                 * give - see the note at ClientSessionT on RFC 6265 5.3 step 11
                 */

                m_request = prepareRequest(
                    m_next,
                    isJarRead && "TRACE" != m_next.method() ?
                        m_plan.state -> cookieJar.cookieHeaderValue( m_next.url() ) : std::string()
                    );

                if( HttpClientRequestConfig::isArmed( remaining ) )
                {
                    /*
                     * Stamped on the request which actually GOES OUT and not on m_next, which is
                     * the caller's own and is carried forward from hop to hop. It says what was left
                     * when the hop was made, for request( ) and for the message of a timeout. What
                     * ends the hop is the deadline, which it gets below
                     */

                    m_request.totalTimeout( remaining );
                }

                m_hop = HttpClientRequestTaskImpl::createInstance(
                    cpp::copy( m_request ),
                    keyFor( m_request ),
                    om::copy( m_plan.pool ),
                    m_plan.requestConfig,
                    m_bodySink
                    );

                m_hop -> deadline( m_deadline );

                /*
                 * THE WRAPPED TASK IS ASSIGNED DIRECTLY AND NOT THROUGH setWrappedTask( ), and
                 * that is not a shortcut. This runs from continuationTask( ) with the wrapper's
                 * own lock already held - which is what makes the decision and the replacement
                 * atomic against a concurrent requestCancel( ) - and setWrappedTask( ) takes the
                 * same lock, which os::mutex does not allow twice. RetryableWrapperTaskT says the
                 * same thing where it swaps its own; found here by the redirect chain hanging on
                 * its first run rather than by reading
                 */

                base_type::m_wrappedTask = om::qi< tasks::Task >( m_hop );

                m_attempts = m_attempts.value() + 1U;
            }

            /**
             * @brief THE DISPATCHED HALF OF THE RETRY - design 5.4, and it is this slice's
             *
             * The pool replays what was still QUEUED behind a connection which failed; nothing
             * replayed what had already been DISPATCHED, because acquire( ) takes a ClientRequest
             * by reference and releaseStream( ) names a handle the pool never issued, so the pool
             * has no identity to count attempts against. This task has one by construction, and
             * applies chkRequestMayBeReplayed( ) whole; the pool's queued half applies only its
             * budget clause, inline
             *
             * IT IS NOT AN OPTIMIZATION, AND THE ALPN FALLBACK IS WHY. The pool dispatches the
             * first request of a key onto the Connecting placeholder so that its HEADERS ride the
             * preface (design 5.4). When the peer then selects http/1.1, the HTTP/2 task hands the
             * connected stream to the HTTP/1.1 driver and completes - and answers the rider it is
             * holding with connection_aborted, correctly flagged retryable because not a byte of
             * it was written. Without this, EVERY first request over a fallback connection fails,
             * which is what the first end-to-end run against the library's own HttpServer showed
             */

            bool chkPrepareRetry()
            {
                /*
                 * A HOP WHICH REACHED THE CALLER'S SINK HAS SPENT IT, and that is refused here
                 * rather than inside chkRequestMayBeReplayed( ). That predicate is about the
                 * REQUEST - its budget, whether it can be replayed, whether its method is
                 * idempotent - and the pool's queued half, which applies only the budget clause
                 * inline, never meets a sink at all: a queued request was never sent. "Response
                 * bytes escaped" is about the HOP, and only this task sees hops
                 *
                 * IT IS ABOVE THE REPLAY RULE because it is also above the rewind( ): a retry
                 * refused here must not have moved the caller's body source first
                 *
                 * The ALPN fallback is untouched by it, and that is checkable rather than hoped
                 * for: the bounced rider is answered before a byte of its response exists, so
                 * sinkDelivered( ) is zero and the dispatched retry below proceeds exactly as it
                 * did. What this refuses is a retry after a genuine mid-body loss, where the
                 * alternative is appending a second copy of the body to the prefix the caller's
                 * sink already holds
                 *
                 * A SINK WHICH THREW HAS SPENT IT TOO, whether or not it took a byte first - D4 of
                 * astra's second review: no delivery and no replay reaches a sink once it has
                 * thrown. hasSinkThrown( ) is false on the bounce for the reason sinkDelivered( )
                 * is zero there - nothing was offered - and
                 * ClientSessionTls_SinkIsToldCompleteOnceAcrossTheFallbackRetryTests
                 * ( utf_baselib_httpclient10 ) is the control for both
                 */

                if( 0U != m_hop -> sinkDelivered() || m_hop -> hasSinkThrown() )
                {
                    return false;
                }

                /*
                 * A HOP WHICH FAILED ON A VERDICT OF ITS OWN IS NOT REPLAYED - the general rule the
                 * maintainer decided with owed-list row I5. A timeout, a cancel, a body cap, a sink
                 * or source which threw: the request task decided the failure, and a close drained in
                 * the same batch behind it - which is what isRetryable( ) and outcome( ) below would
                 * read - reports what the connection did afterwards, not why the request failed. So
                 * an overflow is not retried into a second overflow, and a caller's timeout ends the
                 * request instead of starting a fresh hop. Only a failure which is the connection's
                 * - a close with an error code, a refused submit - reaches the replay rule
                 */

                if( m_hop -> isOwnFailure() )
                {
                    return false;
                }

                RetryContext context;

                context.isRetryable = m_hop -> isRetryable();
                context.isConnectionLost =
                    ( RequestOutcome::ConnectionUnusable == m_hop -> outcome() );
                context.attempts = m_attempts;

                if( ! chkRequestMayBeReplayed( m_next, context, m_plan.policy ) )
                {
                    return false;
                }

                if( nullptr != m_next.bodySource() )
                {
                    /*
                     * chkRequestMayBeReplayed( ) has already refused a source which cannot rewind
                     */

                    m_next.bodySource() -> rewind();
                }

                return true;
            }

            /**
             * @brief Everything the session does to a response before the caller sees it
             */

            void absorbResponse()
            {
                m_response = m_hop -> response();

                if( 0U == m_response.status() )
                {
                    /*
                     * The hop never got an answer, so there is nothing to store and nothing to
                     * decode; its exception is what the caller will see
                     */

                    return;
                }

                if( m_plan.browserProfile )
                {
                    attachFidelityReport();
                }

                storeCookies();

                decodeBody();
            }

            /**
             * @brief The fidelity report of design 6.6, on this hop's response (the L7-G note, 3.3)
             *
             * Built from the request's own snapshot of the profile, the record of what the hop's
             * connection sent at its opening, and what the hop's request was. Its parts are
             * computed when it is first read, except for the first report of each profile and
             * backend, which is computed whole for the log, where its level is on
             * ( impersonation::FidelityReports::logLevel( ) )
             */

            void attachFidelityReport()
            {
                const HeaderProfileForKind* kindProfile = nullptr;

                const auto pos = m_plan.headerProfile.byRequestKind.find( m_request.kind() );

                if( pos != m_plan.headerProfile.byRequestKind.end() )
                {
                    kindProfile = &pos -> second;
                }

                impersonation::FidelityReportInputs inputs;

                inputs.profile = m_plan.browserProfile;
                inputs.opening = m_hop -> connectionOpening();
                inputs.protocol = m_response.protocol();
                inputs.isHeaderLayerTheProfiles = m_plan.isBrowserHeaderLayer.value();
                inputs.request = SessionHeaders::fidelityFacts(
                    m_next,
                    kindProfile,
                    m_request,
                    m_plan.headerProfile,
                    m_plan.acceptLanguages,
                    m_fetchSite
                    );

                const auto report = impersonation::FidelityReports::create( std::move( inputs ) );

                impersonation::FidelityReports::logOnce( m_plan.browserProfile -> id, report );

                m_response.impersonationReport( om::ObjPtrCopyable< om::Object >::acquireRef( report.get() ) );
            }

            void storeCookies()
            {
                const auto values = m_response.headers().getAll( g_headerSetCookie );

                for( std::size_t i = 0U; i < values.size(); ++i )
                {
                    ( void ) m_plan.state -> cookieJar.setCookie( m_request.url(), values[ i ] );
                }
            }

            /**
             * @brief Whether a response to this method, with this status, can carry content at all
             *
             * RFC 9110: a response to HEAD has none ( 9.3.2 ), and neither has a 204 ( 15.3.5 ) nor a
             * 304 ( 15.4.5 ). Nor has a 205 - framed like any other, but a server MUST NOT generate
             * content in one ( 15.3.6 ). The method is matched EXACTLY, as the HTTP/1.1 driver and
             * the pool match it - the method token is case sensitive ( 9.1 )
             */

            static bool canCarryContent(
                SAA_in          const std::string&                              method,
                SAA_in          const unsigned                                  status
                ) NOEXCEPT
            {
                return "HEAD" != method && 204U != status && 205U != status && 304U != status;
            }

            /**
             * @brief The one content coding a response carries - false when it carries none, or more
             * than one, counted across EVERY Content-Encoding field
             *
             * H24 ( D5 of astra's second review ): this used to read the FIRST field alone, and
             * decodeBody( ) then removed them all. The field is a list ( RFC 9110 8.4 ): codings
             * separated by commas, with optional whitespace around them, and empty elements neither
             * counted nor an error ( 5.6.1 ); and several fields of one name are one list, in field
             * order ( 5.3 ). So "x-utest" in one field and "gzip" in the next are two codings, exactly
             * as "x-utest, gzip" in one field is
             */

            static bool tryGetTheOnlyCoding(
                SAA_in          const http::HeaderList&                         headers,
                SAA_inout       std::string&                                    coding
                )
            {
                const auto values = headers.getAll( g_headerContentEncoding );

                std::size_t count = 0U;

                for( std::size_t i = 0U; i < values.size(); ++i )
                {
                    const auto& value = values[ i ];

                    std::size_t pos = 0U;

                    while( pos <= value.size() )
                    {
                        auto end = value.find( ',', pos );

                        if( std::string::npos == end )
                        {
                            end = value.size();
                        }

                        auto first = pos;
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
                            ++count;

                            coding.assign( value, first, last - first );
                        }

                        pos = end + 1U;
                    }
                }

                return 1U == count;
            }

            /**
             * @brief Decodes the buffered body when a decoder is registered for its coding
             *
             * NOT DONE IN STRICT MODE and not done for a streamed body. Strict mode exists to hand
             * the caller the exact bytes with their content-encoding (design 6.5), and a streamed
             * body has already reached the caller's sink by the time this runs
             *
             * NOR FOR A HOP WHICH FAILED, OR A RESPONSE WHICH CANNOT CARRY CONTENT - H25, D5 of
             * astra's second review. A failed hop's body is whatever arrived before the failure, and
             * a decoder refusing it - as every real one refuses a truncated input - threw out of
             * continuationTask( ), which the execution queue turns into the task's failure IN PLACE
             * of the failure which really happened. And a response to HEAD, a 204, a 205 and a 304
             * have no content to decode: their Content-Encoding and Content-Length describe a
             * representation the caller did not receive, and removing them lost that part of the
             * answer
             *
             * AND ONLY FOR EXACTLY ONE CODING - H24, see tryGetTheOnlyCoding( ). Undoing several is
             * the decoder programme's ( notes/plans/issues/http-content-decoders-deferral.md ); until
             * then anything else is handed back with its body and every header as it arrived, which is
             * what already happens to a coding this client cannot decode
             */

            void decodeBody()
            {
                if( m_plan.isStrictContentEncoding || m_bodySink )
                {
                    return;
                }

                if( m_hop -> exception() || ! canCarryContent( m_request.method(), m_response.status() ) )
                {
                    return;
                }

                std::string coding;

                if( ! tryGetTheOnlyCoding( m_response.headers(), coding ) )
                {
                    return;
                }

                if( ! m_plan.state -> decoders.hasDecoder( coding ) )
                {
                    /*
                     * A coding this client never advertised. It is NOT decoded and it is NOT
                     * hidden either: the body and its content-encoding are handed on exactly as
                     * they arrived, which is what a caller needs in order to see what happened.
                     * The registry's own createStream( ) refusal is for the path which asked for a
                     * decoder; this path did not
                     */

                    return;
                }

                std::string decoded;

                auto stream = m_plan.state -> decoders.createStream(
                    coding,
                    [ &decoded ]( SAA_in const om::ObjPtr< data::DataBlock >& output ) -> void
                    {
                        decoded.append(
                            output -> begin() + output -> offset1(),
                            output -> begin() + output -> size()
                            );
                    }
                    );

                if( m_response.body() )
                {
                    stream.write( m_response.body() );
                }

                stream.finish();

                m_response.body(
                    om::ObjPtrCopyable< data::DataBlock >(
                        data::DataBlock::copy(
                            decoded.c_str(),
                            decoded.size(),
                            nullptr /* dataBlocksPool */,
                            std::max< std::size_t >( decoded.size(), 1U )
                            )
                        )
                    );

                /*
                 * Both fields describe the coded body and neither is true of the decoded one -
                 * a content-length which says what the compressed body measured is worse than no
                 * content-length at all
                 */

                ( void ) m_response.headers().removeAll( g_headerContentEncoding );
                ( void ) m_response.headers().removeAll( g_headerContentLength );
            }

            /**
             * @brief Whether a next hop follows, and what it is
             *
             * IT DOES NOT COUNT THE HOP. m_hops is incremented by continuationTask( ), which is
             * the only caller, at the point where the hop is actually TAKEN - because this may be
             * asked and then abandoned, and a chain which ended as cancelled must not report a
             * redirect it never followed. The increment sits immediately before the startHop( )
             * it has always preceded, so nothing else about it moved
             */

            bool chkPrepareNextHop()
            {
                if( m_bodySink )
                {
                    /*
                     * See the class note: a sink and a redirect cannot both be honoured
                     */

                    return false;
                }

                const auto decision = m_plan.redirectPolicy.evaluate(
                    m_request.url(),
                    m_request.method(),
                    m_response.status(),
                    m_response.headers(),
                    m_next.isReplayable(),
                    m_hops.value()
                    );

                if( ! decision.shouldFollow() )
                {
                    return false;
                }

                if( decision.target.scheme() != m_plan.transportScheme )
                {
                    /*
                     * ONE SESSION SPEAKS ONE SCHEME, AND A SESSION HAS TWO ENTRY POINTS FOR A URL:
                     * the caller's, which createRequestTask( ) refuses, and this one. The policy
                     * refuses only the https-to-http downgrade, so without this an http session
                     * following the commonest redirect on the web would build an https key, hand
                     * it to a factory which only has the CLEARTEXT stream policy, and write the
                     * request head in the clear to port 443 - carrying the Cookie field the jar
                     * computed for the https target, Secure cookies and all
                     *
                     * REFUSED RATHER THAN FAILED, for the reason RedirectPolicy states where it
                     * refuses a target with no origin: a server must not be able to turn a
                     * response into an exception, and a Location is the server's. So this behaves
                     * as every other refusal there does - the chain stops and the caller gets the
                     * 3xx with its Location, which is what the existing client does with a
                     * redirect and is the URL to re-issue on a session of the right scheme
                     */

                    return false;
                }

                if( ! SessionHeaders::isHostSupported( decision.target ) )
                {
                    /*
                     * As for another scheme, and for the same reason: the Location is the server's
                     */

                    return false;
                }

                auto headers = m_next.headers();

                if( decision.dropCredentials )
                {
                    RedirectPolicy::dropCredentialHeaders( headers );
                }

                m_next.headers( std::move( headers ) );
                m_next.url( withFragmentOf( decision.target, m_request.url() ) );
                m_next.method( cpp::copy( decision.method ) );

                if( decision.dropBody )
                {
                    m_next.body( om::ObjPtrCopyable< data::DataBlock >() );

                    m_isContentDropped = true;
                }
                else if( nullptr != m_next.bodySource() )
                {
                    /*
                     * A 307 or a 308 preserves the body, so a streaming source is read a second
                     * time - which the policy only allows for a source which can rewind
                     */

                    m_next.bodySource() -> rewind();
                }

                return true;
            }

            /**
             * @brief A redirect's target, with the fragment of the URL it came from where it has none itself - RFC
             * 9110 10.2.2. No request carries it, but the caller reads the last URL from request( )
             */

            static auto withFragmentOf(
                SAA_in              const net::Uri&                             target,
                SAA_in              const net::Uri&                             from
                )
                -> net::Uri
            {
                return target.hasFragment() || ! from.hasFragment() ?
                    target : net::Uri::parse( target.toString() + "#" + from.fragment() );
            }

            /**
             * @brief Ends the chain as cancelled, on the hop because the wrapper has nowhere else
             *
             * WHY THE EXCEPTION GOES ON THE HOP. ForwarderTaskBaseT holds no state of its own -
             * isFailed( ), isFailedOrFailing( ), exception( ) and getState( ) all forward to the
             * wrapped task - so this is the only place a verdict for the whole chain can be put,
             * and it is where RetryableWrapperTaskT puts its own cancellation too. The hop is in
             * PendingCompletion when this runs, because onReady( ) calls setCompletedState( )
             * only AFTER continuationTask( ) returns, and that is what makes isFailed( ) - which
             * is m_state >= PendingCompletion && m_hasException - true for the caller
             *
             * THE SHAPE IS applyStopped( )'s AND NOT RetryableWrapperTaskT's SystemException: an
             * UnexpectedException carrying errinfo_error_code( operation_aborted ), whose message
             * says the request was cancelled. One event gets one exception type - a caller must
             * not have to catch two different ones depending on which side of a hop boundary its
             * cancel landed, which is the discrimination problem this fix is about, one level down
             *
             * MARKED EXPECTED because that is the shape applyStopped( ) produces for the same
             * event and because CmdLineAppBase and BackendProcessingBase read the mark. It is NOT
             * what keeps this out of the failure log: notifyReadyImpl( ) has already run for the
             * hop and m_notifyCalled stops it running a second time, so that decision was taken
             * from the hop's own isExpected before this exception existed
             *
             * m_response IS LEFT ALONE and the 3xx stays readable. With isFailed( ) true and an
             * explicit operation_aborted the answer is no longer ambiguous, and a failed chain
             * already leaves the failing hop's partial response readable
             *
             * NO URL IN THE MESSAGE - astra H20's rule, and there is nothing a redactedUrl( )
             * would add here that the caller does not already have from request( )
             */

            void failChainAsCancelled()
            {
                m_hop -> exception(
                    std::make_exception_ptr(
                        BL_EXCEPTION(
                            UnexpectedException()
                                << eh::errinfo_is_expected( true )
                                << eh::errinfo_error_code(
                                    asio::error::make_error_code( asio::error::operation_aborted )
                                    ),
                            "The HTTP request was cancelled between redirect hops"
                            )
                        )
                    );
            }

            /**
             * @brief Ends the chain ahead of its next hop: a task which fails with this exception takes the place of
             * the hop. To be called under the wrapper's lock
             */

            void failInPlaceOfTheHop( SAA_in const std::exception_ptr& eptr )
            {
                m_isChainOver = true;

                base_type::m_wrappedTask = tasks::SimpleTaskImpl::createInstance< tasks::Task >(
                    [ eptr ]() -> void
                    {
                        cpp::safeRethrowException( eptr );
                    }
                    );
            }

        public:

            /**
             * @brief The first call starts the clock of the budget and reads the jar, and one behind the chain's end
             * is refused
             *
             * A caller may make a request long before it is run, and the jar can change in between: a login behind
             * which it is to go, or a logout. So the first hop is made again here, with the cookies of this moment
             *
             * It is called once for each hop, because this task goes back to its queue with each. A second RUN is
             * something else: the hop which it would run again has completed, and the response's cookies would be
             * stored a second time. So a task which fails in place of the hop says so, whatever became of the first
             * run, one which was cancelled before it began included. The hop and the response stay what they were
             */

            virtual void scheduleNothrow(
                SAA_in                  const std::shared_ptr< tasks::ExecutionQueue >& eq,
                SAA_in                  cpp::void_callback_noexcept_t&&             callbackReady
                ) NOEXCEPT OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                {
                    /*
                     * Given back before the base is called, which takes it itself
                     */

                    BL_MUTEX_GUARD( base_type::m_lock );

                    if( m_isChainOver )
                    {
                        failInPlaceOfTheHop(
                            BL_MAKE_EXCEPTION_PTR(
                                UnexpectedException(),
                                BL_MSG()
                                    << "An HTTP client request can be executed only once"
                                )
                            );
                    }
                    else if( ! m_wasScheduled )
                    {
                        m_wasScheduled = true;

                        if( ! m_budget.is_special() )
                        {
                            m_deadline = time::microsec_clock::universal_time() + m_budget;
                        }

                        try
                        {
                            /*
                             * The hop which the constructor made has stood in until now. It is no attempt
                             */

                            m_attempts = 0U;

                            startHop( m_budget, true /* isJarRead */ );

                            if( m_cancelRequested )
                            {
                                /*
                                 * A cancel which came ahead of this has reached only the hop which stood in. One
                                 * which comes now waits for the lock, and reaches this one
                                 */

                                base_type::m_wrappedTask -> requestCancel();
                            }
                        }
                        catch( std::exception& )
                        {
                            /*
                             * Nothing may be thrown from here, so the task fails with it
                             */

                            failInPlaceOfTheHop( std::current_exception() );
                        }
                    }
                }

                base_type::scheduleNothrow( eq, BL_PARAM_FWD( callbackReady ) );

                BL_NOEXCEPT_END()
            }

            virtual void requestCancel() NOEXCEPT OVERRIDE
            {
                m_cancelRequested = true;

                base_type::requestCancel();
            }

            virtual auto continuationTask() -> om::ObjPtr< tasks::Task > OVERRIDE
            {
                auto task = base_type::handleContinuationForward();

                if( task )
                {
                    return task;
                }

                /*
                 * The hop is over. Everything below replaces the wrapped task, so it is under the
                 * same lock which protects it - the reason RetryableWrapperTaskT gives
                 */

                BL_MUTEX_GUARD( base_type::m_lock );

                if( m_isChainOver )
                {
                    /*
                     * The end of a second run, or of a first one which got no hop - see scheduleNothrow( )
                     */

                    return nullptr;
                }

                /*
                 * The chain ends on every way out from here on but the two which start a hop - also where an
                 * exception is the way out, since a decoder can throw
                 */

                auto chainIsOver = BL_SCOPE_GUARD(
                    {
                        m_isChainOver = true;
                    }
                    );

                absorbResponse();

                if( m_hop -> exception() )
                {
                    if( m_cancelRequested )
                    {
                        /*
                         * THE LIMB THE LATCH ALREADY ANSWERED CORRECTLY, and it keeps its early
                         * check for the reason RetryableWrapperTaskT gives: the work task's own
                         * error is more informative than a bare cancellation, so a cancelled
                         * chain whose last hop failed reports THAT error and prepares no retry
                         */

                        return nullptr;
                    }

                    if( ! chkPrepareRetry() )
                    {
                        return nullptr;
                    }

                    startHop( chkRemainingBudget(), true /* isJarRead */ );

                    chainIsOver.dismiss();

                    return om::copyAs< tasks::Task >( this );
                }

                /*
                 * THE DECISION IS ASKED BEFORE THE LATCH IS READ, and that is the whole of H22.
                 *
                 * Asked the other way round - which is how this was written - a cancel latched
                 * between two hops ended the chain on the intermediate 3xx and set NO exception
                 * anywhere, so the logical request inherited the SUCCESSFUL hop's verdict. What
                 * the caller then held - isFailed( ) false, exception( ) null, status 302,
                 * redirectHops( ) accurate - is byte for byte the legitimate "the policy did not
                 * follow this redirect" outcome that redirects-off, the hop limit, a cross-scheme
                 * target and a BodySink all produce on purpose. A cancelled chain was
                 * indistinguishable from a policy decision, which is the severity of it
                 *
                 * SO THE LOGICAL REQUEST IS FINISHED WHEN THE CHAIN HAS DECIDED IT HAS NO MORE
                 * WORK TO DO. If no next hop follows, this hop IS the answer and a cancel which
                 * arrived after it lost the race - which is what every other cancellable API in
                 * this tree does with a cancel that arrives after completion. If a next hop was
                 * due, the chain still owed the caller work and the cancel truncated it, so it
                 * ends as aborted rather than as the 3xx it happens to be holding
                 *
                 * NOT RetryableWrapperTaskT's SHAPE, deliberately, although the latch above is
                 * copied from it: failing the wrapped task whenever the latch is set cannot tell
                 * those two cases apart, and would hand operation_aborted to a caller whose
                 * single-hop request had already completed with the 200 it asked for. That
                 * wrapper accepts the trade because it cannot know whether more attempts were
                 * coming; this one can know, by asking. And the caller in question is not exotic:
                 * the queue's own cancelAll( ), dispose( ) and forceFlushNoThrow( ) all reach
                 * this window, because the queue lock serialises them against onReady( ) and NOT
                 * against the hop completion which opens it
                 *
                 * chkPrepareNextHop( ) HAS ALREADY MOVED m_next WHEN THE CANCEL WINS, and on a
                 * 307 or a 308 it has rewound the caller's body source for a request which will
                 * now never be sent. Both are accepted: m_next is invisible to the caller, which
                 * reads request( ), and a rewind is harmless by BodySource's own contract. The
                 * alternative is splitting this predicate into a pure decision and an apply,
                 * which is its own change and not one to smuggle in behind a cancellation fix
                 */

                if( ! chkPrepareNextHop() )
                {
                    return nullptr;
                }

                if( m_cancelRequested )
                {
                    failChainAsCancelled();

                    return nullptr;
                }

                /*
                 * COUNTED HERE AND NOT IN THE PREDICATE, so that redirectHops( ) stays "how many
                 * redirects were followed" for the chain the check above just ended - see
                 * chkPrepareNextHop( ). Everywhere else this is neutral, because startHop( )
                 * follows it unconditionally on every other path
                 */

                m_hops = m_hops.value() + 1U;

                m_attempts = 0U;

                startHop( chkRemainingBudget(), true /* isJarRead */ );

                chainIsOver.dismiss();

                return om::copyAs< tasks::Task >( this );
            }

            virtual const ClientRequest& request() const NOEXCEPT OVERRIDE
            {
                return m_request;
            }

            virtual const ClientResponse& response() const NOEXCEPT OVERRIDE
            {
                return m_response;
            }

            virtual std::size_t redirectHops() const NOEXCEPT OVERRIDE
            {
                return m_hops;
            }

        private:

            static const std::string                                            g_headerSetCookie;
            static const std::string                                            g_headerContentEncoding;
            static const std::string                                            g_headerContentLength;
        };

        BL_DEFINE_STATIC_CONST_STRING( SessionRequestTaskT, g_headerSetCookie )         = "set-cookie";
        BL_DEFINE_STATIC_CONST_STRING( SessionRequestTaskT, g_headerContentEncoding )   = "content-encoding";
        BL_DEFINE_STATIC_CONST_STRING( SessionRequestTaskT, g_headerContentLength )     = "content-length";

        typedef SessionRequestTaskT<>                                           SessionRequestTask;
        typedef om::ObjectImpl< SessionRequestTask >                            SessionRequestTaskImpl;

        /******************************************************************************************
         * ============================ The session's profile registry ============================
         */

        /**
         * @brief What the browser profiles set on one session put on the connections made for
         * them - the L7-F note, 3.0 to 3.2
         *
         * Held by the session and captured, by shared pointer, by its connection factory. It is
         * not the session, so there is no cycle through the pool, and the pool is not rebuilt, so
         * no live connection is dropped when the session moves to another profile
         *
         * AN ENTRY IS PER LAYER CONTENT: a TLS entry, the profile's client context and the ALPN
         * offer it is made with, and an HTTP/2 entry, the profile. Each map is keyed on its
         * layer's canonical text, which covers every field of the layer, so two profiles which
         * share an id but not a layer get two entries and two connection keys, and two which share
         * a layer share its entry. An entry is NAMED "<id>#<n>": a log still reads as the profile,
         * no digest is needed, two names never collide, and a name ends in digits, so never in the
         * h2-only marker
         *
         * A KEY'S IDS ARE THE NAMES RESOLVED, not "the session's current profile": a key's ids
         * were fixed when its request was planned, so a connection opened for that request after
         * the session moved to another profile still gets the profile its request was planned
         * under. A name the registry does not hold, empty or not, is the session's own
         * configuration, as every id was before. A caller's own configured id is resolved the same
         * way, so one spelled as a registry name names that entry once the registry holds it: a
         * '#' suffix on an id is the session's, as the h2-only marker already is
         *
         * LOCKED, AND NEVER SHRINKING. The pool's thread runs the factory whenever it needs a
         * connection, which C2 does not order against the session's profile( ), so the maps take a
         * lock of their own. An entry is never removed while the session lives - it is a few
         * kilobytes and a context, and a session switches profiles rarely - and each layer holds at
         * most MAX_ENTRIES_PER_LAYER, so a session given ever more profiles is refused rather than
         * grown without a bound, as the loader bounds every list it reads
         */

        template
        <
            typename E = void
        >
        class SessionProfileRegistryT FINAL
        {
            BL_NO_COPY_OR_MOVE( SessionProfileRegistryT )

        public:

            enum : std::size_t
            {
                MAX_ENTRIES_PER_LAYER = 64U,
            };

            /**
             * @brief A TLS entry: the profile's client context, and the ALPN offer made with it
             */

            struct TlsEntry
            {
                std::shared_ptr< asio::ssl::context >                           context;
                std::vector< std::string >                                      alpnOffer;
            };

            SessionProfileRegistryT()
            {
            }

            /**
             * @brief The names of one browser profile's two layer entries, each added if the
             * registry does not hold its content yet - first ( TLS, HTTP/2 )
             *
             * Both layers are checked against the bound before either is added, so a refusal leaves
             * the registry as it was. 'tls' is taken only when its content is new; otherwise the
             * entry already held is named, with the context it was first made with
             */

            auto add(
                SAA_in          const std::string&                              id,
                SAA_in          const impersonation::TlsClientProfile&          tlsProfile,
                SAA_in          TlsEntry                                        tls,
                SAA_in          const http2::Http2Profile&                      http2Profile
                )
                -> std::pair< std::string, std::string >
            {
                const auto tlsText = canonicalTextOf( tlsProfile );
                const auto http2Text = canonicalTextOf( http2Profile );

                BL_MUTEX_GUARD( m_lock );

                const auto tlsPos = m_tlsNames.find( tlsText );
                const auto http2Pos = m_http2Names.find( http2Text );

                chkRoomFor( tlsPos == m_tlsNames.end(), m_tls.size(), "TLS" );
                chkRoomFor( http2Pos == m_http2Names.end(), m_http2.size(), "HTTP/2" );

                std::pair< std::string, std::string > names;

                if( tlsPos == m_tlsNames.end() )
                {
                    names.first = nameFor( id, m_tls.size() );

                    m_tls[ names.first ] = std::make_shared< const TlsEntry >( std::move( tls ) );
                    m_tlsNames[ tlsText ] = names.first;
                }
                else
                {
                    names.first = tlsPos -> second;
                }

                if( http2Pos == m_http2Names.end() )
                {
                    names.second = nameFor( id, m_http2.size() );

                    m_http2[ names.second ] = std::make_shared< const http2::Http2Profile >( http2Profile );
                    m_http2Names[ http2Text ] = names.second;
                }
                else
                {
                    names.second = http2Pos -> second;
                }

                return names;
            }

            /**
             * @brief The TLS entry of a name, or null for a name the registry does not hold
             */

            auto tlsEntry( SAA_in const std::string& name ) const -> std::shared_ptr< const TlsEntry >
            {
                BL_MUTEX_GUARD( m_lock );

                const auto pos = m_tls.find( name );

                return pos == m_tls.end() ? std::shared_ptr< const TlsEntry >() : pos -> second;
            }

            /**
             * @brief The HTTP/2 entry of a name, or null for a name the registry does not hold
             */

            auto http2Entry( SAA_in const std::string& name ) const -> std::shared_ptr< const http2::Http2Profile >
            {
                BL_MUTEX_GUARD( m_lock );

                const auto pos = m_http2.find( name );

                return pos == m_http2.end() ? std::shared_ptr< const http2::Http2Profile >() : pos -> second;
            }

            std::size_t tlsEntries() const
            {
                BL_MUTEX_GUARD( m_lock );

                return m_tls.size();
            }

            std::size_t http2Entries() const
            {
                BL_MUTEX_GUARD( m_lock );

                return m_http2.size();
            }

            /**
             * @brief A TLS layer's canonical text: every field of TlsClientProfile, in declaration
             * order, each string length-prefixed so that no content can read as another
             *
             * A FIELD ADDED TO TlsClientProfile MUST JOIN THIS, or two layers which differ only in
             * it share an entry - and a context built for one of them. utf_baselib_h2profiles2's
             * SessionProfileRegistry_EveryLayerFieldMakesANewEntryTests pins the struct's field
             * count, so an addition fails there until it does
             */

            static std::string canonicalTextOf( SAA_in const impersonation::TlsClientProfile& profile )
            {
                std::string text;

                appendList( text, "cipherSuitesTls12", profile.cipherSuitesTls12 );
                appendList( text, "cipherSuitesTls13", profile.cipherSuitesTls13 );

                text += "groups=";

                for( std::size_t i = 0U; i < profile.groups.size(); ++i )
                {
                    appendString( text, profile.groups[ i ].name );

                    text += profile.groups[ i ].keyShare ? "+" : "-";
                }

                text += ";";

                appendList( text, "signatureAlgorithms", profile.signatureAlgorithms );
                appendList( text, "alpnProtocols", profile.alpnProtocols );

                appendNumber( text, "sessionTicket", profile.sessionTicket ? 1U : 0U );
                appendNumber( text, "statusRequest", profile.statusRequest ? 1U : 0U );
                appendNumber( text, "signedCertificateTimestamp", profile.signedCertificateTimestamp ? 1U : 0U );
                appendNumber( text, "padding", profile.padding ? 1U : 0U );
                appendNumber( text, "encryptThenMac", profile.encryptThenMac ? 1U : 0U );

                return text;
            }

            /**
             * @brief An HTTP/2 layer's canonical text: every field of http2::Http2Profile, in
             * declaration order
             *
             * A FIELD ADDED TO Http2Profile MUST JOIN THIS, for the reason the TLS text gives, and
             * the same case pins its field count
             */

            static std::string canonicalTextOf( SAA_in const http2::Http2Profile& profile )
            {
                std::string text;

                text += "settings=";

                for( std::size_t i = 0U; i < profile.settings.size(); ++i )
                {
                    text += utils::lexical_cast< std::string >( profile.settings[ i ].id.value() );
                    text += ":";
                    text += utils::lexical_cast< std::string >( profile.settings[ i ].value.value() );
                    text += ",";
                }

                text += ";";

                appendNumber( text, "connectionWindowUpdateIncrement", profile.connectionWindowUpdateIncrement.value() );
                appendNumber( text, "windowUpdateThreshold", profile.windowUpdateThreshold.value() );

                text += "idleStreamPriorities=";

                for( std::size_t i = 0U; i < profile.idleStreamPriorities.size(); ++i )
                {
                    const auto& frame = profile.idleStreamPriorities[ i ];

                    appendPriority(
                        text,
                        frame.streamId.value(),
                        frame.streamDependency.value(),
                        frame.weight.value(),
                        frame.exclusive.value()
                        );
                }

                text += ";";

                const auto& headers = profile.headersPriority;

                appendNumber( text, "headersPriority.isSet", headers.isSet ? 1U : 0U );

                text += "headersPriority=";

                appendPriority(
                    text,
                    0U,
                    headers.streamDependency.value(),
                    headers.weight.value(),
                    headers.exclusive.value()
                    );

                text += ";pseudoHeaderOrder=";

                for( std::size_t i = 0U; i < profile.pseudoHeaderOrder.size(); ++i )
                {
                    text += utils::lexical_cast< std::string >( static_cast< unsigned >( profile.pseudoHeaderOrder[ i ] ) );
                    text += ",";
                }

                text += ";";

                appendNumber( text, "hpackEncoderTableSize", profile.hpackEncoderTableSize.value() );
                appendNumber(
                    text,
                    "hpackIndexingPolicy",
                    static_cast< unsigned >( profile.hpackIndexingPolicy.value() )
                    );
                appendNumber(
                    text,
                    "hpackSensitiveFields",
                    static_cast< unsigned >( profile.hpackSensitiveFields.value() )
                    );
                appendNumber(
                    text,
                    "hpackPseudoHeaders",
                    static_cast< unsigned >( profile.hpackPseudoHeaders.value() )
                    );
                appendNumber( text, "cookieCrumbling", profile.cookieCrumbling ? 1U : 0U );
                appendNumber( text, "livenessCheck", static_cast< unsigned >( profile.livenessCheck.value() ) );

                return text;
            }

        private:

            static void chkRoomFor(
                SAA_in          const bool                                      isNew,
                SAA_in          const std::size_t                               held,
                SAA_in          const char*                                     layer
                )
            {
                BL_CHK_T(
                    false,
                    ! isNew || held < MAX_ENTRIES_PER_LAYER,
                    NotSupportedException(),
                    BL_MSG()
                        << "A session holds at most "
                        << static_cast< std::size_t >( MAX_ENTRIES_PER_LAYER )
                        << " distinct "
                        << layer
                        << " layers of browser profiles, and this one would be one more"
                    );
            }

            static std::string nameFor(
                SAA_in          const std::string&                              id,
                SAA_in          const std::size_t                               held
                )
            {
                return id + "#" + utils::lexical_cast< std::string >( held + 1U );
            }

            static void appendString(
                SAA_inout       std::string&                                    text,
                SAA_in          const std::string&                              value
                )
            {
                text += utils::lexical_cast< std::string >( value.size() );
                text += ":";
                text += value;
            }

            static void appendList(
                SAA_inout       std::string&                                    text,
                SAA_in          const char*                                     label,
                SAA_in          const std::vector< std::string >&               values
                )
            {
                text += label;
                text += "=";

                for( std::size_t i = 0U; i < values.size(); ++i )
                {
                    appendString( text, values[ i ] );
                    text += ",";
                }

                text += ";";
            }

            static void appendNumber(
                SAA_inout       std::string&                                    text,
                SAA_in          const char*                                     label,
                SAA_in          const std::uint64_t                             value
                )
            {
                text += label;
                text += "=";
                text += utils::lexical_cast< std::string >( value );
                text += ";";
            }

            static void appendPriority(
                SAA_inout       std::string&                                    text,
                SAA_in          const std::uint32_t                             streamId,
                SAA_in          const std::uint32_t                             dependency,
                SAA_in          const unsigned                                  weight,
                SAA_in          const bool                                      isExclusive
                )
            {
                text += utils::lexical_cast< std::string >( streamId );
                text += "/";
                text += utils::lexical_cast< std::string >( dependency );
                text += "/";
                text += utils::lexical_cast< std::string >( weight );
                text += isExclusive ? "/e," : "/n,";
            }

            mutable os::mutex                                                   m_lock;

            std::map< std::string, std::string >                                m_tlsNames;
            std::map< std::string, std::string >                                m_http2Names;

            std::map< std::string, std::shared_ptr< const TlsEntry > >          m_tls;
            std::map< std::string, std::shared_ptr< const http2::Http2Profile > > m_http2;
        };

        typedef SessionProfileRegistryT<>                                       SessionProfileRegistry;

        /******************************************************************************************
         * ================================= ClientSessionT =======================================
         */

        /**
         * @brief The session of design 5.6 - the pool, the profile, the proxy configuration, the
         * cookie jar, the redirect policy and the decoder registry, and the thing which makes
         * request tasks out of them
         *
         * ------------------------------------------------------------------------------------
         * WHY IT IS PARAMETERIZED ON THE STREAM POLICY, AND WHAT THAT SETTLES
         * ------------------------------------------------------------------------------------
         *
         * Every layer underneath already is: Http2ConnectionTaskT< STREAM >,
         * Http1ConnectionTaskT< STREAM >, ClientConnectionTaskBaseT< STREAM > and
         * ClientDriverFactoryT< STREAM >. A session which picked the policy per request at run
         * time would have to type-erase all four at this boundary, and every translation unit
         * which named the session would then instantiate BOTH the cleartext and the TLS half of
         * all of them - measured, for the driver alone, at 9.8 MB of object (utf_baselib_h2client3
         * exists because of exactly that number). So the policy is the caller's, as it is for
         * SimpleHttpTask and SimpleHttpSslTask, and a module pays for the transport it names
         *
         * THE CONSEQUENCE IS A PROPERTY AND NOT ONLY A COST: one session speaks ONE scheme, AT
         * BOTH OF THE ENTRY POINTS A URL HAS. createRequestTask( ) refuses a URL whose scheme is
         * not the transport's rather than connecting cleartext to a TLS port, and
         * chkPrepareNextHop( ) refuses a redirect target of another scheme rather than following
         * it there - the redirect policy refuses only the https-to-http downgrade, so http to
         * https, which is the commonest redirect on the web, reaches the session as something it
         * must decide about. That is what settles the third item the L2
         * review left to this slice. CookieJar's isHttpApi is always true from this client -
         * there is no non-HTTP API here for RFC 6265 5.3 step 11 to be about - and the Secure
         * cookie question design 5.6 records (an http response overwriting a Secure cookie) needs
         * one session speaking both schemes to one host, which this type cannot do
         *
         * ------------------------------------------------------------------------------------
         * THE BodySource RULE - "never dispatch a streaming upload to an HTTP/1.1 connection"
         * ------------------------------------------------------------------------------------
         *
         * The HTTP/1.1 driver refuses EVERY request carrying a BodySource ( Http1ConnectionTask.h,
         * tested before it takes its own state lock ), and the request task reports that refusal
         * correctly - but the request has still been dispatched, has burned an attempt against
         * maxRetriesPerRequest and can land on another HTTP/1.1 connection next time. The session
         * is the only layer which knows both the request and what the connection for a key will
         * speak, so the rule is here, in two halves:
         *
         *   - a session whose transport can never produce an HTTP/2 connection REFUSES such a
         *     request outright, in createRequestTask( ), before any attempt is spent;
         *   - a session whose transport negotiates ROUTES it to a key of its own, whose
         *     connections are built with an ALPN offer of "h2" alone. A peer may select only from
         *     what it was offered ( RFC 7301 3.1 ), and against a peer which selects nothing such
         *     a connection fails rather than fall back ( ClientConnectionTaskBase.h ), so it cannot
         *     be HTTP/1.1. A key of its own is what keeps the ordinary requests to the same origin
         *     on the ordinary connection
         *
         * ------------------------------------------------------------------------------------
         * THE CONNECTION FACTORY IS WHAT CARRIES THE POOL'S POLICY INTO A DRIVER
         * ------------------------------------------------------------------------------------
         *
         * connection_factory_t takes ( key, policy ) for exactly that reason, and this is the only
         * implementation of it outside the pool's own tests. Two of the policy's knobs reach
         * nothing else: drainingReserve becomes Http2ConnectionConfig::limits.drainingReserve and
         * idleTimeout becomes Http2ConnectionConfig::idleTimeout. A knob which reaches nothing is
         * the same defect one layer up, which is what the reserve already was once
         *
         * ------------------------------------------------------------------------------------
         * A BROWSER PROFILE IS THREE LAYERS, AND ONLY ONE OF THEM IS PER REQUEST
         * ------------------------------------------------------------------------------------
         *
         * profile( BrowserProfile ) sets the header layer as profile( HeaderProfile ) does, and
         * puts the TLS and HTTP/2 layers in SessionProfileRegistryT, which the connection factory
         * reads by the key's ids: a connection is built with the layers its request was planned
         * under, and the pool is never rebuilt, so no live connection is dropped. The profile's
         * ALPN list is narrowed to the session's own offer, so that the decisions the session
         * takes from that offer hold for every connection it opens (the L7-F note)
         */

        template
        <
            typename STREAM
        >
        class ClientSessionT :
            public ClientSession,
            public om::Disposable
        {
            BL_DECLARE_OBJECT_IMPL_NO_DESTRUCTOR( ClientSessionT )

            BL_QITBL_BEGIN()
                BL_QITBL_ENTRY( ClientSession )
                BL_QITBL_ENTRY( om::Disposable )
            BL_QITBL_END( ClientSession )

        public:

            typedef ClientSessionT< STREAM >                                    this_type;

            typedef ClientDriverFactoryT< STREAM >                              driver_factory_t;
            typedef std::shared_ptr< driver_factory_t >                         driver_factory_ptr_t;

            typedef om::ObjectImpl< tasks::Http2ConnectionTaskT< STREAM > >     h2_task_impl_t;
            typedef tasks::Http1ConnectionTaskImpl< STREAM >                    h1_task_impl_t;

        protected:

            ClientSessionConfig                                                 m_config;

            const driver_factory_ptr_t                                          m_driverFactory;
            const om::ObjPtrCopyable< SessionState >                            m_state;

            /*
             * The browser profiles' per-connection layers, shared with the connection factory - see
             * SessionProfileRegistryT
             */

            const std::shared_ptr< SessionProfileRegistry >                     m_registry;

            om::ObjPtr< ConnectionPool >                                        m_pool;

            RedirectPolicy                                                      m_redirectPolicy;

            std::shared_ptr< const impersonation::BrowserProfile >              m_browserProfile;

            /*
             * Whether m_config.headerProfile is still m_browserProfile's own header layer: set by
             * profile( BrowserProfile ), cleared by profile( HeaderProfile ), which replaces the
             * header layer only (the L7-G note, 3.3)
             */

            cpp::ScalarTypeIniter< bool >                                       m_isBrowserHeaderLayer;

            cpp::ScalarTypeIniter< bool >                                       m_isDisposed;

            ClientSessionT( SAA_in_opt ClientSessionConfig config = ClientSessionConfig() )
                :
                m_config( BL_PARAM_FWD( config ) ),
                m_driverFactory(
                    makeDriverFactory( m_config.http1Limits, m_config.poolPolicy.idleTimeout )
                    ),
                m_state(
                    om::ObjPtrCopyable< SessionState >(
                        SessionStateImpl::template createInstance< SessionState >()
                        )
                    ),
                m_registry( std::make_shared< SessionProfileRegistry >() )
            {
                chkAcceptLanguages( m_config.acceptLanguages );

                HeaderProfileRules::chkHeaderProfile( m_config.headerProfile );
                http2::Session::chkClientProfile( m_config.http2Config.profile );

                /*
                 * THE SESSION'S HALF OF L6 FINDING 4a ( astra H21 ), AND IT IS THE ONLY LAYER
                 * WHICH CAN ANSWER. Riding the preface is a bet that the establishing connection
                 * will speak HTTP/2, and a lost bet costs a bounce and a RETRY - which is why
                 * maxRetriesPerRequest of zero used to make a cleartext HTTP/1.1 session unable to
                 * make any request at all. The pool cannot see the bet: its key carries no
                 * protocol and cleartextProtocol is the session's. mayProduceHttp2( ) is exactly
                 * "there is a bet to make", and it is the same predicate canCarryBodySource( )
                 * already answers with
                 *
                 * NARROWING ONLY. A caller who turned the rider off on a session which CAN produce
                 * HTTP/2 meant it; there is nothing to say back to a caller who turned it on where
                 * it cannot be won
                 */

                if( ! mayProduceHttp2() )
                {
                    m_config.poolPolicy.ridePreface = false;
                }

                m_pool = om::qi< ConnectionPool >(
                    ConnectionPoolImpl::createInstance(
                        makeConnectionFactory(
                            m_driverFactory,
                            m_config.http2Config,
                            m_config.connectionConfig,
                            m_config.proxyConfig,
                            m_registry
                            ),
                        m_config.poolPolicy
                        )
                    );
            }

            /**
             * @brief Refuses languages which are not language ranges, or too many of them - see
             * ClientSession::acceptLanguages( )
             *
             * A refused one is named by its position and never echoed: it is a caller's string on
             * its way into a header
             */

            static void chkAcceptLanguages( SAA_in const std::vector< std::string >& languages )
            {
                BL_CHK_T(
                    false,
                    languages.size() <= ClientSession::MAX_ACCEPT_LANGUAGES,
                    ArgumentException(),
                    BL_MSG()
                        << "A session takes at most "
                        << static_cast< std::size_t >( ClientSession::MAX_ACCEPT_LANGUAGES )
                        << " accept-language languages"
                    );

                for( std::size_t i = 0U; i < languages.size(); ++i )
                {
                    BL_CHK_T(
                        false,
                        SessionHeaders::isLanguageRange( languages[ i ] ),
                        ArgumentException(),
                        BL_MSG()
                            << "Accept-language language "
                            << i
                            << " is not a language range (RFC 4647 2.1)"
                        );
                }
            }

            ~ClientSessionT() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                disposeInternal();

                BL_NOEXCEPT_END()
            }

            void disposeInternal() NOEXCEPT
            {
                if( m_isDisposed )
                {
                    return;
                }

                m_isDisposed = true;

                if( m_pool )
                {
                    const auto disposable = om::tryQI< om::Disposable >( m_pool );

                    if( disposable )
                    {
                        disposable -> dispose();
                    }
                }
            }

            /**
             * @brief The driver factory of design 5.5 - what the ALPN fallback goes through
             *
             * Only HTTP/1.1 is registered, and that is not an omission: an HTTP/2 connection task
             * IS the connection and never goes through the factory for itself, because a driver
             * which attachStream( )s a stream created elsewhere loses that policy's strand
             *
             * THE IDLE LIFETIME COMES THROUGH HERE for the same reason it goes through the
             * connection factory for HTTP/2: it is pool policy which only a driver can enforce,
             * and this is the only moment at which the session's policy and the driver being
             * built are both in hand. Capturing it at construction rather than reading it per
             * connection the way makeConnectionFactory( ) does is not a second rule - the pool
             * holds its policy by value and const, so the two are the same number
             */

            static auto makeDriverFactory(
                SAA_in          const Http1ResponseLimits&                      limits,
                SAA_in          const time::time_duration&                      idleTimeout
                )
                -> driver_factory_ptr_t
            {
                auto factory = std::make_shared< driver_factory_t >();

                factory -> registerDriver(
                    HttpProtocol::Http11,
                    [ limits, idleTimeout ](
                        SAA_in          const NegotiatedProtocol&               negotiated,
                        SAA_inout       typename STREAM::stream_ref&&           connectedStream,
                        SAA_in          const ConnectionKey&                    key
                        )
                        -> om::ObjPtr< ClientConnection >
                    {
                        return om::qi< ClientConnection >(
                            h1_task_impl_t::createInstance(
                                cpp::copy( negotiated ),
                                BL_PARAM_FWD( connectedStream ),
                                cpp::copy( key ),
                                limits,
                                idleTimeout
                                )
                            );
                    }
                    );

                return factory;
            }

        public:

            /**
             * @brief Narrows a connection configuration to HTTP/2 only - the BodySource rule
             *
             * Both fields are set although only one of them is consulted for a given policy: a
             * cleartext connection reads cleartextProtocol and never the ALPN offer, and a TLS
             * connection the other way round. ONLY THE TLS HALF IS EVER REACHED TODAY: a cleartext
             * session speaks exactly one protocol, so it never negotiates and keyFor( ) never marks
             * one of its keys. The cleartextProtocol line is kept so that the function stays right
             * if a cleartext session ever could negotiate
             */

            static void narrowToHttp2( SAA_inout tasks::ClientConnectionConfig& config )
            {
                config.alpnOffer.clear();
                config.alpnOffer.push_back( g_alpnHttp2 );

                config.cleartextProtocol = HttpProtocol::Http2;
            }

            /**
             * @brief The ALPN offer a browser profile's connections make - the profile's list
             * narrowed to this session's own offer, in the profile's order (the L7-F note, 3.4)
             *
             * A connection never offers an id which the session's own offer lacks, so the three
             * decisions the session takes from that offer - the BodySource refusal, the h2-only key
             * and the preface rider - hold for every connection it opens. A profile with no list
             * keeps the session's offer
             */

            static auto narrowedAlpnOffer(
                SAA_in          const std::vector< std::string >&               profileList,
                SAA_in          const std::vector< std::string >&               sessionOffer
                )
                -> std::vector< std::string >
            {
                if( profileList.empty() )
                {
                    return sessionOffer;
                }

                std::vector< std::string > offer;

                for( std::size_t i = 0U; i < profileList.size(); ++i )
                {
                    if( sessionOffer.end() != std::find( sessionOffer.begin(), sessionOffer.end(), profileList[ i ] ) )
                    {
                        offer.push_back( profileList[ i ] );
                    }
                }

                return offer;
            }

            /**
             * @brief The pool's connection factory - see the class note
             *
             * Static, and capturing only values and the profile registry, deliberately: a factory
             * which captured the session would be a cycle through the pool the session owns, and
             * the pool calls it from a thread of its own after the lock has been dropped - which is
             * why the registry, shared with the session, takes a lock of its own
             * (SessionProfileRegistryT)
             */

            static auto makeConnectionFactory(
                SAA_in          driver_factory_ptr_t                            driverFactory,
                SAA_in          tasks::Http2ConnectionConfig                    http2Config,
                SAA_in          tasks::ClientConnectionConfig                   connectionConfig,
                SAA_in          tasks::ProxyConfig                              proxyConfig,
                SAA_in          std::shared_ptr< SessionProfileRegistry >       registry
                )
                -> connection_factory_t
            {
                return [ driverFactory, http2Config, connectionConfig, proxyConfig, registry ](
                    SAA_in          const ConnectionKey&                        key,
                    SAA_in          const ConnectionPoolPolicy&                 policy
                    )
                    -> ConnectionAttempt
                {
                    auto h2config = http2Config;

                    /*
                     * A BROWSER PROFILE'S LAYERS, BY THE KEY'S OWN NAMES - see
                     * SessionProfileRegistryT: the HTTP/2 profile named by the key, its h2-only
                     * marker taken off, and the TLS context and ALPN offer named by it. A name the
                     * registry does not hold is the session's own configuration, as before
                     */

                    if( const auto http2Entry = registry -> http2Entry( SessionHeaders::http2ProfileIdOf( key ) ) )
                    {
                        h2config.profile = *http2Entry;
                    }

                    /*
                     * THE TWO POLICY KNOBS WHICH REACH NOTHING ELSE - see the class note. The
                     * idle timeout has a second half, in makeDriverFactory( ): this one is the
                     * HTTP/2 connection's and that one is the HTTP/1.1 driver's
                     */

                    h2config.limits.drainingReserve = policy.drainingReserve;
                    h2config.idleTimeout = policy.idleTimeout;

                    auto config = connectionConfig;

                    if( const auto tlsEntry = registry -> tlsEntry( key.tlsProfileId ) )
                    {
                        config.clientContext = tlsEntry -> context;
                        config.alpnOffer = tlsEntry -> alpnOffer;

                        /*
                         * A connection the profile shapes records what it sent, for the fidelity
                         * report to read (ConnectionOpening; the L7-G note, 3.2). Nothing else
                         * captures, so a session without a profile pays nothing for it
                         */

                        config.isOpeningCaptured = true;
                    }

                    /*
                     * After the profile's offer, so that the h2-only key keeps its h2-only offer
                     * whatever the profile's list (the L7-F note, 3.4)
                     */

                    if( SessionHeaders::isH2OnlyKey( key ) )
                    {
                        narrowToHttp2( config );
                    }

                    auto task = h2_task_impl_t::createInstance(
                        cpp::copy( key ),
                        driverFactory,
                        std::move( h2config ),
                        proxyConfig,
                        std::move( config )
                        );

                    const om::ObjPtrCopyable< h2_task_impl_t > held( task );

                    ConnectionAttempt attempt;

                    attempt.task = om::ObjPtrCopyable< tasks::Task >(
                        om::qi< tasks::Task >( task )
                        );

                    attempt.driver = [ held ]() -> om::ObjPtr< ClientConnection >
                    {
                        return om::copy( held -> connection() );
                    };

                    attempt.cancelReason = [ held ]( SAA_in const std::exception_ptr& reason ) -> void
                    {
                        held -> cancelReason( reason );
                    };

                    return attempt;
                };
            }

            /**
             * @brief Whether this session's transport can ever produce an HTTP/2 connection
             */

            bool canCarryBodySource() const NOEXCEPT
            {
                return mayProduceHttp2();
            }

            virtual auto createRequestTask(
                SAA_in          const ClientRequest&                            request,
                SAA_in_opt      const om::ObjPtrCopyable< BodySink >&           bodySink =
                                    om::ObjPtrCopyable< BodySink >()
                )
                -> om::ObjPtr< ClientRequestTask > OVERRIDE
            {
                /*
                 * Called for the refusal and not for the value: an absolute URL with a host is
                 * what a key needs, and ConnectionKey::fromUri( ) says why
                 */

                ( void ) request.url().origin();

                BL_CHK_T(
                    false,
                    transportScheme() == request.url().scheme(),
                    NotSupportedException(),
                    BL_MSG()
                        << "This session speaks '"
                        << transportScheme()
                        << "' and was given a '"
                        << request.url().scheme()
                        << "' URL - a session speaks one scheme (ClientSessionT)"
                    );

                BL_CHK_T(
                    false,
                    SessionHeaders::isHostSupported( request.url() ),
                    NotSupportedException(),
                    BL_MSG()
                        << "A session cannot connect to the host of the URL: one in brackets has to be an IPv6 "
                        << "address, and one made of numbers alone an IPv4 address in its usual spelling"
                    );

                BL_CHK_T(
                    false,
                    nullptr == request.bodySource() || canCarryBodySource(),
                    NotSupportedException(),
                    BL_MSG()
                        << "A request with a streaming body source needs an HTTP/2 connection, "
                        << "and this session's transport cannot produce one - the HTTP/1.1 "
                        << "driver refuses every such request"
                    );

                SessionRequestPlan plan;

                plan.pool = om::ObjPtrCopyable< ConnectionPool >( m_pool );
                plan.state = m_state;

                plan.requestConfig = m_config.requestConfig;
                plan.policy = m_config.poolPolicy;
                plan.redirectPolicy = m_redirectPolicy;
                plan.headerProfile = m_config.headerProfile;

                plan.templateKey.tlsProfileId = m_config.tlsProfileId;
                plan.templateKey.http2ProfileId = m_config.http2ProfileId;
                plan.templateKey.proxyId = m_config.proxyConfig.proxyId();
                plan.templateKey.verificationFlags = m_config.verificationFlags;

                plan.transportScheme = transportScheme();

                plan.isStrictContentEncoding = m_config.isStrictContentEncoding.value();
                plan.isProtocolNegotiated = mayProduceHttp2() && mayProduceHttp11();

                plan.acceptLanguages = m_config.acceptLanguages;

                plan.browserProfile = m_browserProfile;
                plan.isBrowserHeaderLayer = m_isBrowserHeaderLayer.value();

                return om::qi< ClientRequestTask >(
                    SessionRequestTaskImpl::createInstance(
                        std::move( plan ),
                        cpp::copy( request ),
                        bodySink
                        )
                    );
            }

            virtual const std::string& transportScheme() const NOEXCEPT OVERRIDE
            {
                return STREAM::isProtocolHandshakeNeeded ? g_schemeHttps : g_schemeHttp;
            }

            virtual CookieJar& cookieJar() NOEXCEPT OVERRIDE
            {
                return m_state -> cookieJar;
            }

            virtual ContentDecoderRegistry& decoders() NOEXCEPT OVERRIDE
            {
                return m_state -> decoders;
            }

            virtual RedirectPolicy& redirectPolicy() NOEXCEPT OVERRIDE
            {
                return m_redirectPolicy;
            }

            virtual const HeaderProfile& profile() const NOEXCEPT OVERRIDE
            {
                return m_config.headerProfile;
            }

            virtual void profile( SAA_in HeaderProfile profile ) OVERRIDE
            {
                HeaderProfileRules::chkHeaderProfile( profile );

                m_config.headerProfile = BL_PARAM_FWD( profile );

                m_isBrowserHeaderLayer = false;
            }

            virtual void profile( SAA_in impersonation::BrowserProfile profile ) OVERRIDE
            {
                applyBrowserProfile(
                    std::integral_constant< bool, STREAM::isProtocolHandshakeNeeded >(),
                    BL_PARAM_FWD( profile )
                    );
            }

            virtual auto browserProfile() const -> std::shared_ptr< const impersonation::BrowserProfile > OVERRIDE
            {
                return m_browserProfile;
            }

            virtual const std::vector< std::string >& acceptLanguages() const NOEXCEPT OVERRIDE
            {
                return m_config.acceptLanguages;
            }

            virtual void acceptLanguages( SAA_in std::vector< std::string > languages ) OVERRIDE
            {
                chkAcceptLanguages( languages );

                m_config.acceptLanguages = BL_PARAM_FWD( languages );
            }

            /**
             * @brief The registry of this session's browser profile layers - for its tests
             */

            const SessionProfileRegistry& profileRegistry() const NOEXCEPT
            {
                return *m_registry;
            }

            virtual const om::ObjPtr< ConnectionPool >& pool() const NOEXCEPT OVERRIDE
            {
                return m_pool;
            }

            virtual const ClientSessionConfig& config() const NOEXCEPT OVERRIDE
            {
                return m_config;
            }

            virtual void dispose() OVERRIDE
            {
                disposeInternal();
            }

        protected:

            bool mayProduceHttp2() const NOEXCEPT
            {
                if( ! STREAM::isProtocolHandshakeNeeded )
                {
                    return HttpProtocol::Http2 == m_config.connectionConfig.cleartextProtocol.value();
                }

                return offers( g_alpnHttp2 );
            }

            bool mayProduceHttp11() const NOEXCEPT
            {
                if( ! STREAM::isProtocolHandshakeNeeded )
                {
                    return HttpProtocol::Http2 != m_config.connectionConfig.cleartextProtocol.value();
                }

                return m_config.connectionConfig.alpnOffer.empty() || offers( g_alpnHttp11 );
            }

            bool offers( SAA_in const std::string& identifier ) const NOEXCEPT
            {
                const auto& offer = m_config.connectionConfig.alpnOffer;

                return offer.end() != std::find( offer.begin(), offer.end(), identifier );
            }

            /**
             * @brief profile( BrowserProfile ) on a cleartext session: refused (the L7-F note, 3.6,
             * its Q4)
             *
             * A browser profile is a TLS layer, an HTTP/2 layer and secure-context headers. A
             * cleartext session can carry neither of the first two as the browser does, nor send
             * the third as the browser would - Fetch Metadata 3 sends its headers to potentially
             * trustworthy URLs only. Chosen at compile time, so that a cleartext session
             * instantiates none of the TLS profile code
             */

            void applyBrowserProfile(
                SAA_in          const std::false_type&                          /* isTls */,
                SAA_inout       impersonation::BrowserProfile&&                 /* profile */
                )
            {
                BL_THROW(
                    NotSupportedException(),
                    BL_MSG()
                        << "A cleartext session cannot carry a browser profile: its TLS and HTTP/2 "
                        << "layers need TLS, and its secure-context headers a secure context"
                    );
            }

            /**
             * @brief profile( BrowserProfile ) on a TLS session (the L7-F note, 3.0 to 3.6)
             *
             * EVERY REFUSAL COMES BEFORE ANYTHING CHANGES: the OpenSSL version, the rules for a profile's
             * HTTP/2 and header layers (http2::Session::chkClientProfile( ), HeaderProfileRules), the ALPN
             * list's two refusals, and then TlsProfileContext::create( ), which refuses a name the
             * linked OpenSSL does not implement. Both registry entries are made before the
             * session's ids move. The context is therefore built even when the registry already
             * holds its layer, and the registry then keeps the one it was first made with
             *
             * THE h2 REFUSAL READS THE POOL'S RIDER, as the note's Q3 (B) was taken: the rider is
             * fixed when the pool is built, so on a profile without h2 every new connection's first
             * request would spend an attempt on a bet it cannot win. A caller who turned ridePreface
             * off bets nothing, and such a profile breaks none of the session's decisions there - a
             * streaming upload still takes the h2-only key, whose offer is h2 alone
             */

            void applyBrowserProfile(
                SAA_in          const std::true_type&                           /* isTls */,
                SAA_inout       impersonation::BrowserProfile&&                 profile
                )
            {
                BL_CHK_T(
                    false,
                    impersonation::TlsProfileContext::isSupported(),
                    NotSupportedException(),
                    BL_MSG()
                        << "A browser profile requires OpenSSL 3.5 or later, to build its TLS layer"
                    );

                http2::Session::chkClientProfile( profile.http2 );
                HeaderProfileRules::chkHeaderProfile( profile.headers );

                auto offer = narrowedAlpnOffer( profile.tls.alpnProtocols, m_config.connectionConfig.alpnOffer );

                BL_CHK_T(
                    false,
                    ! offer.empty(),
                    NotSupportedException(),
                    BL_MSG()
                        << "The browser profile's ALPN list names no protocol this session offers, "
                        << "so its connections would offer none"
                    );

                BL_CHK_T(
                    false,
                    ! m_config.poolPolicy.ridePreface.value() ||
                        offer.end() != std::find( offer.begin(), offer.end(), g_alpnHttp2 ),
                    NotSupportedException(),
                    BL_MSG()
                        << "The browser profile's ALPN list, narrowed to this session's offer, has no "
                        << "h2 while the session's pool rides each new connection's first request "
                        << "on HTTP/2"
                    );

                SessionProfileRegistry::TlsEntry tls;

                tls.context = std::shared_ptr< asio::ssl::context >(
                    impersonation::TlsProfileContext::create( profile.tls )
                    );

                tls.alpnOffer = std::move( offer );

                const auto held =
                    std::make_shared< const impersonation::BrowserProfile >( BL_PARAM_FWD( profile ) );

                auto headerProfile = held -> headers;

                auto names = m_registry -> add( held -> id, held -> tls, std::move( tls ), held -> http2 );

                m_config.tlsProfileId = std::move( names.first );
                m_config.http2ProfileId = std::move( names.second );
                m_config.headerProfile = std::move( headerProfile );

                m_browserProfile = held;
                m_isBrowserHeaderLayer = true;
            }

        private:

            static const std::string                                            g_schemeHttp;
            static const std::string                                            g_schemeHttps;
            static const std::string                                            g_alpnHttp2;
            static const std::string                                            g_alpnHttp11;
        };

        BL_DEFINE_STATIC_CONST_STRING( ClientSessionT, g_schemeHttp )    = "http";
        BL_DEFINE_STATIC_CONST_STRING( ClientSessionT, g_schemeHttps )   = "https";
        BL_DEFINE_STATIC_CONST_STRING( ClientSessionT, g_alpnHttp2 )     = "h2";
        BL_DEFINE_STATIC_CONST_STRING( ClientSessionT, g_alpnHttp11 )    = "http/1.1";

        /**
         * @brief The session of design 5.8, per stream policy
         *
         * The sketch there names one ClientSessionImpl; the type is parameterized for the reason
         * the class note gives, so the cleartext session is
         * ClientSessionImplT< tasks::TcpSocketAsyncStrandedBase > and the TLS one is
         * ClientSessionImplT< tasks::TcpSslSocketAsyncStrandedBase >
         */

        template
        <
            typename STREAM
        >
        using ClientSessionImplT = om::ObjectImpl< ClientSessionT< STREAM > >;

    } // httpclient

} // bl

#endif /* __BL_HTTPCLIENT_CLIENTSESSION_H_ */
