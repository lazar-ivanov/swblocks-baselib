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

#ifndef __BL_HTTPCLIENT_SIMPLEHTTP2TASK_H_
#define __BL_HTTPCLIENT_SIMPLEHTTP2TASK_H_

#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/http/SimpleHttpResponseRules.h>
#include <baselib/http/RequestFields.h>
#include <baselib/http/HeaderList.h>
#include <baselib/http/Globals.h>

#include <baselib/tasks/TcpSslStrandedStreams.h>
#include <baselib/tasks/TcpStrandedStreams.h>
#include <baselib/tasks/TaskBase.h>
#include <baselib/tasks/Task.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/ProcessDisposables.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/Uri.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <cstring>
#include <set>
#include <string>
#include <utility>

/*
 * THE COMPATIBILITY FACADE of design 5.8, slice S8.1 - notes/plans/issues/l8-s8-1-compatibility-facade-design.md
 *
 * One type for each of the old task's, with its constructor and its getters, over a request on a
 * process-default session: a caller of SimpleHttpGetTaskImpl changes its type to SimpleHttp2GetTaskImpl and
 * includes this header, and the request then goes through the HTTP/2 client - HTTP/2 over TLS where the server
 * offers it, and pooled connections - while every getter, every exception and every default stays what the old
 * task gave, but for what the note's 3.6 lists
 *
 * THE SESSIONS ARE THE PROCESS'S. Two, one per transport, made on first use under a lock, and disposed by the
 * process's AppInitDone before its thread pools, through bl::ProcessDisposables (core/ProcessDisposables.h, the
 * note's 3.4 and 3.8). In a process with no AppInitDone which makes its own pools, or after its teardown, a facade
 * task fails with a message which says so rather than make sessions nothing would dispose
 *
 * THIS HEADER IS INCLUDED BY NO UMBRELLA the old types come from, since http/ sits below httpclient/
 */

namespace bl
{
    namespace tasks
    {
        namespace detail
        {
            /**
             * @brief class SimpleHttp2DefaultSessions - the facade's two sessions, and what disposes them
             *
             * The holder, and not the sessions, is what the process's registry keeps (the note's R3-1): it is
             * added before either session is made, so that a refused add leaves nothing made, and its dispose( )
             * disposes both and drops every reference to them, so that the test harness's leak check, which runs
             * right after AppInitDone::dispose( ), finds none. A disposed holder makes no session again: the next
             * facade task asks for a holder of its own, and the registry refuses it while it is closed
             *
             * IT NAMES NO SESSION TYPE. It holds each session through the ClientSession interface, and the task
             * type which needs one hands it the factory of its own transport, so that a binary which uses only
             * one transport's facade types instantiates only that transport's session
             */

            template
            <
                typename E = void
            >
            class SimpleHttp2DefaultSessionsT : public om::Disposable
            {
                BL_CTR_DEFAULT( SimpleHttp2DefaultSessionsT, protected )
                BL_DECLARE_OBJECT_IMPL_ONEIFACE( SimpleHttp2DefaultSessionsT, om::Disposable )

            public:

                typedef om::ObjPtr< httpclient::ClientSession > ( *factory_t )();

            private:

                typedef SimpleHttp2DefaultSessionsT< E >                                    this_type;
                typedef om::ObjectImpl< this_type >                                         impl_t;

                enum : std::size_t
                {
                    SESSION_TCP = 0U,
                    SESSION_TLS = 1U,
                    SESSIONS_COUNT = 2U,
                };

                mutable os::mutex                                                           m_lock;
                om::ObjPtr< httpclient::ClientSession >                                     m_sessions[ SESSIONS_COUNT ];
                cpp::ScalarTypeIniter< bool >                                               m_isDisposed;

                /*
                 * The holder in force, with a reference of its own, or nullptr. A plain pointer and a mutex, both
                 * constant initialized, so that a facade task made during static initialization finds them whole
                 * and static destruction has nothing of them to run: the holder clears it as it is disposed
                 */

                static os::mutex                                                            g_currentLock;
                static this_type*                                                           g_current;

            public:

                /**
                 * @brief A session of the facade's defaults, those of the note's 3.3.5: no redirect is followed (a
                 * session follows none until its RedirectPolicy is enabled), no cookie is kept, no header profile
                 * is applied, and no decoder is registered
                 */

                template
                <
                    typename STREAM
                >
                static auto makeSession() -> om::ObjPtr< httpclient::ClientSession >
                {
                    typedef httpclient::ClientSessionImplT< STREAM > session_t;

                    auto session = session_t::template createInstance< session_t >( httpclient::ClientSessionConfig() );

                    session -> cookieJar().maxCookiesTotal( 0U );

                    return om::qi< httpclient::ClientSession >( session );
                }

                /**
                 * @brief The holder in force, made and added to the process's registry on first use
                 *
                 * @throw UnexpectedException when the registry refuses it: after the process's AppInitDone has
                 * disposed it, or in a process with no AppInitDone which makes the thread pools
                 */

                static auto current() -> om::ObjPtr< this_type >
                {
                    BL_MUTEX_GUARD( g_currentLock );

                    if( g_current )
                    {
                        return om::copy( g_current );
                    }

                    auto holder = impl_t::template createInstance< this_type >();

                    BL_CHK_T(
                        false,
                        ProcessDisposables::process().tryAdd( om::copyAs< om::Disposable >( holder.get() ) ),
                        UnexpectedException(),
                        BL_MSG()
                            << "The process-default HTTP sessions are not available: the process's AppInitDone "
                            << "has disposed them at its teardown, or no AppInitDone which makes the default "
                            << "thread pools exists"
                        );

                    g_current = om::copy( holder ).release();

                    return holder;
                }

                /**
                 * @brief The session for a transport, made by its factory on its first use
                 *
                 * @throw UnexpectedException once the holder has been disposed
                 */

                auto session(
                    SAA_in          const bool                                              isTls,
                    SAA_in          const factory_t                                         factory
                    )
                    -> om::ObjPtr< httpclient::ClientSession >
                {
                    BL_MUTEX_GUARD( m_lock );

                    BL_CHK_T(
                        true,
                        m_isDisposed.value(),
                        UnexpectedException(),
                        BL_MSG()
                            << "The process-default HTTP sessions were disposed at the process's teardown"
                        );

                    auto& session = m_sessions[ isTls ? SESSION_TLS : SESSION_TCP ];

                    if( ! session )
                    {
                        session = factory();
                    }

                    return om::copy( session );
                }

                /**
                 * @brief Disposes both sessions, outside the lock, and drops every reference to them
                 *
                 * Called by the process's registry, which requires that it does not throw
                 */

                virtual void dispose() OVERRIDE
                {
                    BL_NOEXCEPT_BEGIN()

                    om::ObjPtr< httpclient::ClientSession > sessions[ SESSIONS_COUNT ];

                    {
                        BL_MUTEX_GUARD( m_lock );

                        m_isDisposed = true;

                        for( std::size_t i = 0U; i < SESSIONS_COUNT; ++i )
                        {
                            sessions[ i ].swap( m_sessions[ i ] );
                        }
                    }

                    {
                        BL_MUTEX_GUARD( g_currentLock );

                        if( this == g_current )
                        {
                            om::ObjPtr< this_type >::attach( g_current );

                            g_current = nullptr;
                        }
                    }

                    for( std::size_t i = 0U; i < SESSIONS_COUNT; ++i )
                    {
                        if( sessions[ i ] )
                        {
                            BL_WARN_NOEXCEPT_BEGIN()

                            om::qi< om::Disposable >( sessions[ i ] ) -> dispose();

                            BL_WARN_NOEXCEPT_END( "SimpleHttp2DefaultSessions::dispose( )" )
                        }
                    }

                    BL_NOEXCEPT_END()
                }
            };

            BL_DEFINE_STATIC_MEMBER( SimpleHttp2DefaultSessionsT, os::mutex, g_currentLock );

            template
            <
                typename E
            >
            SimpleHttp2DefaultSessionsT< E >*
            SimpleHttp2DefaultSessionsT< E >::g_current = nullptr;

            typedef SimpleHttp2DefaultSessionsT<> SimpleHttp2DefaultSessions;

            /**
             * @brief class SimpleHttp2BodySink - the body, gathered into a string and held to the task's maximum
             *
             * Each block is counted against the maximum as it arrives, and the old task's message refuses the one
             * which passes it - during the read, as the old task does, and at any maximum, since the session's own
             * cap is on its buffered path alone. A sink's throw fails the request (the note's 3.3.4)
             */

            template
            <
                typename E = void
            >
            class SimpleHttp2BodySinkT : public httpclient::BodySink
            {
                BL_DECLARE_OBJECT_IMPL_ONEIFACE( SimpleHttp2BodySinkT, httpclient::BodySink )

            protected:

                const std::size_t                                                           m_maxSize;
                std::string                                                                 m_body;

                SimpleHttp2BodySinkT( SAA_in const std::size_t maxSize )
                    :
                    m_maxSize( maxSize )
                {
                }

            public:

                virtual std::size_t onData( SAA_in const om::ObjPtr< data::DataBlock >& data ) OVERRIDE
                {
                    const auto size = data -> size() - data -> offset1();

                    BL_CHK_T_USER_FRIENDLY(
                        false,
                        m_body.size() + size <= m_maxSize,
                        BufferTooSmallException(),
                        BL_MSG()
                            << "The HTTP response body is larger than the maximum of "
                            << m_maxSize
                            << " bytes"
                        );

                    m_body.append( data -> begin() + data -> offset1(), size );

                    return size;
                }

                virtual void onComplete() OVERRIDE
                {
                    /*
                     * Nothing to do: the session fails a request whose body is cut short (the note's 3.3), so the
                     * body is whole once the request has succeeded
                     */
                }

                auto body() NOEXCEPT -> std::string&
                {
                    return m_body;
                }
            };

            typedef om::ObjectImpl< SimpleHttp2BodySinkT<> > SimpleHttp2BodySinkImpl;

        } // detail

        /**
         * @brief class SimpleHttp2TaskBase - the facade's logic, which its cleartext and TLS types share
         *
         * A WrapperTaskBase over the session's request task (the note's 3.7). Scheduling it makes the request and
         * its task on the default session and wraps that task; until then it wraps nothing and answers the queue
         * itself - Created, not failed, no exception, and a cancel latched, which then fails the scheduling at once
         * with operation_aborted, as TaskBase::scheduleNothrow( ) does for a task cancelled before it starts
         *
         * The response is mapped in continuationTask( ), once the session's request has finished, failed or not:
         * the status and the folded header map go into the getters, the body the sink gathered is decoded, and any
         * status but 200 fails the task with the old task's HttpException. That runs under the caller's queue lock,
         * so it never blocks and never calls back into the queue
         */

        template
        <
            typename E = void
        >
        class SimpleHttp2TaskBaseT :
            public http::Parameters,
            public WrapperTaskBase
        {
            BL_DECLARE_OBJECT_IMPL( SimpleHttp2TaskBaseT )

        public:

            typedef SimpleHttp2TaskBaseT< E >                                       this_type;
            typedef WrapperTaskBase                                                 base_type;

            typedef http::HeadersMap                                                HeadersMap;

        protected:

            enum
            {
                MAX_DUMP_STRING_LENGTH = 2048
            };

            enum : std::size_t
            {
                /*
                 * The default maximum size of a response body which will be accepted - the old task's
                 */

                g_maxResponseSizeDefault = 1U << 26,
            };

            static const std::string                                                g_protocolHttp;
            static const std::string                                                g_protocolHttps;
            static const std::string                                                g_emptyName;
            static const std::string                                                g_headerAccept;
            static const std::string                                                g_headerLocation;
            static const std::string                                                g_acceptAny;

            const bool                                                              m_isTls;
            const std::string                                                       m_host;
            const unsigned short                                                    m_port;
            const std::string                                                       m_path;
            const std::string                                                       m_action;
            const std::string                                                       m_contentIn;
            const HeadersMap                                                        m_requestHeaders;
            const std::string                                                       m_remoteEndpointId;

            std::string                                                             m_contentOut;
            HeadersMap                                                              m_responseHeaders;
            std::size_t                                                             m_maxResponseSize;
            unsigned int                                                            m_httpStatus;
            std::set< unsigned int >                                                m_expectedHttpStatuses;
            time::time_duration                                                     m_timeout;
            cpp::ScalarTypeIniter< bool >                                           m_timedOut;
            cpp::ScalarTypeIniter< bool >                                           m_isSecureMode;
            cpp::ScalarTypeIniter< bool >                                           m_isExpectUtf8Content;
            std::string                                                             m_userAgent;

            /*
             * The facade's own state, under the wrapper's m_lock: whether it has been scheduled, a cancel asked
             * for before it was, the request task it wraps, its sink, and when it was scheduled, which is where
             * its deadline is measured from (the note's 3.7)
             */

            cpp::ScalarTypeIniter< bool >                                           m_isScheduled;
            cpp::ScalarTypeIniter< bool >                                           m_isCancelLatched;

            /*
             * The URL of the request, which is made first, and whether its host was refused. Such a host can be
             * anything, credentials included, so nothing shows it then - see createUrl( )
             */

            net::Uri                                                                m_requestUrl;
            cpp::ScalarTypeIniter< bool >                                           m_isHostRefused;

            om::ObjPtr< httpclient::ClientRequestTask >                             m_requestTask;
            om::ObjPtr< detail::SimpleHttp2BodySinkImpl >                           m_sink;
            time::ptime                                                             m_scheduledAt;

            SimpleHttp2TaskBaseT(
                SAA_in          std::string&&               host,
                SAA_in          const unsigned short        port,
                SAA_in          const std::string&          path,
                SAA_in          const std::string&          action,
                SAA_in          const std::string&          content,
                SAA_in          HeadersMap&&                requestHeaders,
                SAA_in          const bool                  isTls
                )
                :
                m_isTls( isTls ),
                m_host( BL_PARAM_FWD( host ) ),
                m_port( port ),
                m_path( path ),
                m_action( action ),
                m_contentIn( content ),
                m_requestHeaders( BL_PARAM_FWD( requestHeaders ) ),
                m_remoteEndpointId( m_host + ":" + std::to_string( port ) ),
                m_maxResponseSize( g_maxResponseSizeDefault ),
                m_httpStatus( HTTP_STATUS_UNDEFINED ),
                m_timeout(
                    time::seconds(
                        "GET" == action ?
                            http::Parameters::timeoutInSecondsGet() :
                            http::Parameters::timeoutInSecondsOther()
                        )
                    )
            {
            }

            /**
             * @brief The factory of the session of this type's transport - the one place a session type is named,
             * so that a binary instantiates only the sessions of the facade types it uses
             */

            virtual auto sessionFactory() const NOEXCEPT -> detail::SimpleHttp2DefaultSessions::factory_t = 0;

            const std::string& getProtocol() const NOEXCEPT
            {
                return m_isTls ? g_protocolHttps : g_protocolHttp;
            }

            /**
             * @brief The URL in the messages and the errinfo, as the old task writes it: the port always, and the
             * path [REDACTED] in secure mode. Where the host was refused it is [REFUSED], in any mode
             */

            std::string createUrl() const
            {
                if( m_isHostRefused )
                {
                    return "[REFUSED]";
                }

                return resolveMessage(
                    BL_MSG()
                        << getProtocol()
                        << "://"
                        << m_remoteEndpointId
                        << ( m_isSecureMode ? "[REDACTED]" : m_path )
                    );
            }

            std::string createTimeoutMessage() const
            {
                return resolveMessage(
                    BL_MSG()
                        << "HTTP "
                        << m_action
                        << " request to '"
                        << createUrl()
                        << "' has timed out ("
                        << m_timeout
                        << ")"
                    );
            }

            /**
             * @brief The request's URL, with the port only where it is not the scheme's default, so that Host and
             * :authority are what the old task sent where it is (the note's 3.3.1)
             */

            net::Uri createRequestUrl() const
            {
                return http::RequestFields::makeRequestUrl( getProtocol(), m_host, m_port, m_path );
            }

            httpclient::ClientRequest createRequest() const
            {
                httpclient::ClientRequest request;

                request.method( cpp::copy( m_action ) );
                request.url( m_requestUrl );

                /*
                 * The caller's headers, validated and ordered by name, then the two the old task sent of its own,
                 * each only where the caller named none (the note's 3.3.1 and 3.6)
                 */

                auto headers = http::HeaderList::fromMap( m_requestHeaders );

                const auto& agent = userAgent();

                if( ! agent.empty() && ! headers.has( HttpHeader::g_userAgent ) )
                {
                    headers.append( cpp::copy( HttpHeader::g_userAgent ), cpp::copy( agent ) );
                }

                if( ! headers.has( g_headerAccept ) )
                {
                    headers.append( cpp::copy( g_headerAccept ), cpp::copy( g_acceptAny ) );
                }

                request.headers( std::move( headers ) );

                if( ! m_contentIn.empty() )
                {
                    auto body = data::DataBlock::createInstance( m_contentIn.size() );

                    std::memcpy( body -> pv(), m_contentIn.data(), m_contentIn.size() );

                    request.body( om::ObjPtrCopyable< data::DataBlock >( std::move( body ) ) );
                }

                /*
                 * A request without a limit says zero: a special value would get the session's default
                 */

                request.totalTimeout(
                    m_timeout.is_pos_infinity() ? time::time_duration( time::milliseconds( 0 ) ) : m_timeout
                    );

                return request;
            }

            void chk2EnhanceException( SAA_in eh::exception& exception ) const
            {
                exception << eh::errinfo_http_url( createUrl() );

                if( ! eh::get_error_info< eh::errinfo_http_response_headers >( exception ) )
                {
                    cpp::SafeOutputStringStream headersBuffer;

                    if( m_isSecureMode )
                    {
                        headersBuffer
                            << "[REDACTED]";
                    }
                    else
                    {
                        const auto& names = errorResponseHeaderNamesLvalue();

                        for( const auto& name : names )
                        {
                            const auto value = tryGetResponseHeader( name );

                            if( value )
                            {
                                headersBuffer
                                    << name
                                    << ": "
                                    << *value
                                    << "; ";
                            }
                        }
                    }

                    auto headers = headersBuffer.str();

                    if( ! headers.empty() )
                    {
                        exception << eh::errinfo_http_response_headers( std::move( headers ) );
                    }
                }

                if( ! eh::get_error_info< eh::errinfo_http_request_details >( exception ) )
                {
                    cpp::SafeOutputStringStream buffer;

                    if( m_isSecureMode )
                    {
                        buffer
                            << "[REDACTED]";
                    }
                    else
                    {
                        buffer
                            << "HTTP action: "
                            << m_action
                            << "\nHTTP request path: "
                            << getPath()
                            << "\nHTTP request content:\n"
                            << ( m_contentIn.size() < MAX_DUMP_STRING_LENGTH ?
                                    m_contentIn :
                                    m_contentIn.substr( 0, MAX_DUMP_STRING_LENGTH ) + "..."
                                    )
                            << "\nHTTP request response:\n"
                            << ( m_contentOut.size() < MAX_DUMP_STRING_LENGTH ?
                                    m_contentOut :
                                    m_contentOut.substr( 0, MAX_DUMP_STRING_LENGTH ) + "..."
                                    );
                    }

                    exception << eh::errinfo_http_request_details( buffer.str() );
                }
            }

            template
            <
                typename EXCEPTION
            >
            EXCEPTION createException( SAA_in const bool isExpected ) const
            {
                auto exception = EXCEPTION();

                if( isExpected )
                {
                    exception << eh::errinfo_is_expected( true );
                }

                chk2EnhanceException( exception );

                return exception;
            }

            HttpException createHttpException() const
            {
                auto exception = createException< HttpException >( true /* isExpected */ )
                    << eh::errinfo_http_status_code( m_httpStatus );

                if(
                    m_httpStatus >= HTTP_REDIRECT_START_RANGE &&
                    m_httpStatus <= HTTP_REDIRECT_END_RANGE
                    )
                {
                    /*
                     * The redirect URL is the response's location, and the body's href only where there is none,
                     * which is what the old task read (the note's 3.3.4)
                     */

                    const auto location = tryGetResponseHeader( g_headerLocation );

                    const auto redirectUrl = location ?
                        *location : http::SimpleHttpResponseRules::redirectUrlOfBody( m_contentOut );

                    if( ! redirectUrl.empty() )
                    {
                        /*
                         * Its query can be as sensitive as the path of the request, which the secure mode hides too
                         */

                        exception
                            << eh::errinfo_http_redirect_url(
                                m_isSecureMode ? std::string( "[REDACTED]" ) : redirectUrl
                                );
                    }
                }

                return exception;
            }

            /**
             * @brief A cause without the text of the server's GOAWAY, or the same one where it has none
             *
             * What is left is what the library says about it: the type, the message, the code and the last stream id
             */

            static auto withoutDebugData( SAA_in const std::exception_ptr& cause ) -> std::exception_ptr
            {
                try
                {
                    cpp::safeRethrowException( cause );
                }
                catch( Http2ProtocolException& e )
                {
                    if( ! eh::get_error_info< eh::errinfo_http2_debug_data >( e ) )
                    {
                        return cause;
                    }

                    Http2ProtocolException result;

                    if( const auto* errorCode = eh::get_error_info< eh::errinfo_http2_error_code >( e ) )
                    {
                        result << eh::errinfo_http2_error_code( *errorCode );
                    }

                    if( const auto* lastStreamId = eh::get_error_info< eh::errinfo_http2_goaway_last_stream_id >( e ) )
                    {
                        result << eh::errinfo_http2_goaway_last_stream_id( *lastStreamId );
                    }

                    return std::make_exception_ptr( BL_EXCEPTION( result, std::string( e.what() ) ) );
                }
                catch( std::exception& )
                {
                    /*
                     * Only the exception for a GOAWAY has such a text
                     */
                }

                return cause;
            }

            /**
             * @brief Re-throws an exception of the request's own, enriched as the old task enriches its own
             *
             * In secure mode the server's text does not go with it, since a program may print the whole chain
             */

            SAA_noreturn
            void rethrowEnhanced( SAA_in const std::exception_ptr& eptr ) const
            {
                try
                {
                    cpp::safeRethrowException( eptr );
                }
                catch( eh::exception& exception )
                {
                    chk2EnhanceException( exception );

                    const auto* const cause = eh::get_error_info< eh::errinfo_nested_exception_ptr >( exception );

                    if( m_isSecureMode && cause && *cause )
                    {
                        exception << eh::errinfo_nested_exception_ptr( withoutDebugData( *cause ) );
                    }

                    throw;
                }
            }

            /**
             * @brief The status and the folded header map, as far as the session got them, into the getters
             */

            void copyStatusAndHeaders( SAA_in const httpclient::ClientResponse& response )
            {
                if( response.status() )
                {
                    m_httpStatus = response.status();
                }

                HeadersMap headers;
                std::string cookies;

                for( const auto& header : response.headers() )
                {
                    http::SimpleHttpResponseRules::foldField( header.name(), header.value(), headers, cookies );
                }

                http::SimpleHttpResponseRules::foldCookies( std::move( cookies ), headers );

                m_responseHeaders.swap( headers );
            }

            /**
             * @brief The response, mapped once the session's request has finished (the note's 3.7)
             *
             * @throw what the old task throws for the same outcome
             */

            void mapResponse()
            {
                const auto& response = m_requestTask -> response();

                const auto task = om::qi< Task >( m_requestTask );

                const auto eptr = task -> exception();

                copyStatusAndHeaders( response );

                if( eptr )
                {
                    /*
                     * The request's own failure: the body stays empty, as the old task's does on a truncated body
                     * and on the cap; the request's deadline is the facade's own TimeoutException, and any other
                     * failure passes through, enriched
                     */

                    try
                    {
                        cpp::safeRethrowException( eptr );
                    }
                    catch( TimeoutException& )
                    {
                        if( time::microsec_clock::universal_time() - m_scheduledAt >= m_timeout )
                        {
                            m_timedOut = true;

                            if( m_isSecureMode )
                            {
                                BL_THROW(
                                    createException< TimeoutException >( true /* isExpected */ ),
                                    createTimeoutMessage()
                                    );
                            }

                            BL_THROW(
                                createException< TimeoutException >( true /* isExpected */ )
                                    << eh::errinfo_nested_exception_ptr( eptr ),
                                createTimeoutMessage()
                                );
                        }
                    }
                    catch( std::exception& )
                    {
                        /*
                         * Any other failure is rethrown below
                         */
                    }

                    rethrowEnhanced( eptr );
                }

                if( m_sink )
                {
                    m_contentOut = http::SimpleHttpResponseRules::decodeContent(
                        std::move( m_sink -> body() ),
                        tryGetContentCharset(),
                        m_isExpectUtf8Content
                        );
                }

                if( HTTP_SUCCESS_OK != m_httpStatus )
                {
                    throwHttpException();
                }
            }

            std::string tryGetContentCharset() const
            {
                const auto contentType = tryGetResponseHeader( HttpHeader::g_contentType );

                return contentType ? http::SimpleHttpResponseRules::contentCharset( *contentType ) : std::string();
            }

            /**
             * @brief Whether the timeout is over before anything can happen: the old task's timer fires at once then.
             * The session takes a zero for no limit, and the request would run without one
             */

            bool isTimedOutAtOnce() const
            {
                return
                    m_timeout.is_neg_infinity() ||
                    ( ! m_timeout.is_special() && m_timeout < time::milliseconds( 1 ) );
            }

            /**
             * @brief Makes the request and its task on the default session, or a task which fails as the
             * scheduling did
             */

            auto createWrappedTask() -> om::ObjPtr< Task >
            {
                if( m_isCancelLatched )
                {
                    /*
                     * Cancelled before it was scheduled: a task which is cancelled before its scheduling fails it at
                     * once with operation_aborted, as TaskBase::scheduleNothrow( ) does for any task. The callback
                     * is for a second run, which begins without the cancel and is refused as the session's task
                     * refuses one: without it that run would succeed, with no request made
                     */

                    auto failing = SimpleTaskImpl::createInstance< Task >(
                        []() -> void
                        {
                            BL_THROW(
                                UnexpectedException(),
                                BL_MSG()
                                    << "An HTTP client request can be executed only once"
                                );
                        }
                        );

                    failing -> requestCancel();

                    return failing;
                }

                try
                {
                    /*
                     * The host by itself first, since it is the only part which has to stay out. Where the path is
                     * refused, the failure still says which server the request was for
                     */

                    m_isHostRefused = true;

                    ( void ) http::RequestFields::makeRequestUrl( getProtocol(), m_host, m_port, "/" );

                    m_isHostRefused = false;

                    m_requestUrl = createRequestUrl();

                    if( isTimedOutAtOnce() )
                    {
                        m_timedOut = true;

                        const auto eptr = std::make_exception_ptr(
                            BL_EXCEPTION(
                                createException< TimeoutException >( true /* isExpected */ ),
                                createTimeoutMessage()
                                )
                            );

                        return SimpleTaskImpl::createInstance< Task >(
                            [ eptr ]() -> void
                            {
                                cpp::safeRethrowException( eptr );
                            }
                            );
                    }

                    m_sink = detail::SimpleHttp2BodySinkImpl::createInstance( m_maxResponseSize );

                    const auto session =
                        detail::SimpleHttp2DefaultSessions::current() -> session( m_isTls, sessionFactory() );

                    m_requestTask = session -> createRequestTask(
                        createRequest(),
                        om::ObjPtrCopyable< httpclient::BodySink >( om::copyAs< httpclient::BodySink >( m_sink.get() ) )
                        );

                    return om::qi< Task >( m_requestTask );
                }
                catch( std::exception& )
                {
                    m_requestTask.reset();

                    auto eptr = std::current_exception();

                    try
                    {
                        rethrowEnhanced( eptr );
                    }
                    catch( std::exception& )
                    {
                        eptr = std::current_exception();
                    }

                    return SimpleTaskImpl::createInstance< Task >(
                        [ eptr ]() -> void
                        {
                            cpp::safeRethrowException( eptr );
                        }
                        );
                }
            }

        public:

            /*
             * The task's own answers until it is scheduled, since it wraps nothing until then
             */

            virtual bool isFailed() const NOEXCEPT OVERRIDE
            {
                os::mutex_unique_lock guard( m_lock );

                return m_wrappedTask ? m_wrappedTask -> isFailed() : false;
            }

            virtual bool isFailedOrFailing() const NOEXCEPT OVERRIDE
            {
                os::mutex_unique_lock guard( m_lock );

                return m_wrappedTask ? m_wrappedTask -> isFailedOrFailing() : m_isCancelLatched.value();
            }

            virtual Task::State getState() const NOEXCEPT OVERRIDE
            {
                os::mutex_unique_lock guard( m_lock );

                return m_wrappedTask ? m_wrappedTask -> getState() : Task::Created;
            }

            virtual void setCompletedState() NOEXCEPT OVERRIDE
            {
                os::mutex_unique_lock guard( m_lock );

                if( m_wrappedTask )
                {
                    m_wrappedTask -> setCompletedState();
                }
            }

            virtual std::exception_ptr exception() const NOEXCEPT OVERRIDE
            {
                os::mutex_unique_lock guard( m_lock );

                return m_wrappedTask ? m_wrappedTask -> exception() : std::exception_ptr();
            }

            virtual void exception( SAA_in_opt const std::exception_ptr& exception ) NOEXCEPT OVERRIDE
            {
                os::mutex_unique_lock guard( m_lock );

                if( m_wrappedTask )
                {
                    m_wrappedTask -> exception( exception );
                }
            }

            virtual const std::string& name() const NOEXCEPT OVERRIDE
            {
                os::mutex_unique_lock guard( m_lock );

                return m_wrappedTask ? m_wrappedTask -> name() : g_emptyName;
            }

            virtual void scheduleNothrow(
                SAA_in                  const std::shared_ptr< ExecutionQueue >&    eq,
                SAA_in                  cpp::void_callback_noexcept_t&&             callbackReady
                ) NOEXCEPT OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                os::mutex_unique_lock guard( m_lock );

                if( ! m_isScheduled )
                {
                    m_isScheduled = true;

                    m_scheduledAt = time::microsec_clock::universal_time();

                    m_wrappedTask = createWrappedTask();
                }

                m_wrappedTask -> scheduleNothrow( eq, BL_PARAM_FWD( callbackReady ) );

                BL_NOEXCEPT_END()
            }

            virtual void requestCancel() NOEXCEPT OVERRIDE
            {
                os::mutex_unique_lock guard( m_lock );

                if( m_wrappedTask )
                {
                    m_wrappedTask -> requestCancel();
                }
                else
                {
                    m_isCancelLatched = true;
                }
            }

            virtual om::ObjPtr< Task > continuationTask() OVERRIDE
            {
                /*
                 * A retry of the session's first, on the same connection or another: while the request task hands one
                 * back, the facade does too, and the queue runs it again (the note's R2-1)
                 */

                om::ObjPtr< Task > continuation;

                try
                {
                    continuation = base_type::handleContinuationForward();
                }
                catch( std::exception& )
                {
                    /*
                     * A throw out of the request task's own continuation - its next attempt could not start, as
                     * when the request's budget is spent - is the request's failure: it is put where the
                     * request's failures are, and mapped as they are. A task which failed at the scheduling has
                     * no request task, and its continuation does not throw
                     */

                    if( ! m_requestTask )
                    {
                        throw;
                    }

                    const auto requestTask = om::qi< Task >( m_requestTask );

                    logLostFailure(
                        requestTask -> exception(),
                        "A request has failed, and its next try could not start"
                        );

                    requestTask -> exception( std::current_exception() );
                }

                if( continuation )
                {
                    return continuation;
                }

                if( m_requestTask )
                {
                    try
                    {
                        mapResponse();
                    }
                    catch( std::exception& )
                    {
                        /*
                         * The failure is put where the request's failures are, and is not thrown. A queue makes the
                         * same of both. But a wrapper asks the task for its failure, such as a RetryableWrapperTask,
                         * which would not repeat a request whose failure went past it
                         */

                        om::qi< Task >( m_requestTask ) -> exception( std::current_exception() );
                    }
                }

                return nullptr;
            }

            const std::string& getRemoteEndpointId() const NOEXCEPT
            {
                return m_remoteEndpointId;
            }

            const std::string& getPath() const NOEXCEPT
            {
                return m_path;
            }

            const std::string& getContent() const NOEXCEPT
            {
                return m_contentIn;
            }

            const std::string& getResponse() const NOEXCEPT
            {
                return m_contentOut;
            }

            std::string& getResponseLvalue() NOEXCEPT
            {
                return m_contentOut;
            }

            const HeadersMap& getResponseHeaders() const NOEXCEPT
            {
                return m_responseHeaders;
            }

            os::string_ptr tryGetResponseHeader( SAA_in const std::string& name ) const
            {
                os::string_ptr value;

                const auto pos = m_responseHeaders.find( str::ascii::to_lower_copy( name ) );

                if( pos != m_responseHeaders.end() )
                {
                    value = os::string_ptr::attach( new std::string( pos -> second ) );
                }

                return value;
            }

            unsigned int getHttpStatus() const NOEXCEPT
            {
                return m_httpStatus;
            }

            const time::time_duration& getTimeout() const NOEXCEPT
            {
                return m_timeout;
            }

            void setTimeout( SAA_in const time::time_duration& timeout ) NOEXCEPT
            {
                m_timeout = timeout;
            }

            bool isTimedOut() const NOEXCEPT
            {
                return m_timedOut;
            }

            std::size_t getMaxResponseSize() const NOEXCEPT
            {
                return m_maxResponseSize;
            }

            void setMaxResponseSize( SAA_in const std::size_t maxResponseSize ) NOEXCEPT
            {
                m_maxResponseSize = maxResponseSize;
            }

            bool isSecureMode() const NOEXCEPT
            {
                return m_isSecureMode;
            }

            void isSecureMode( SAA_in const bool isSecureMode ) NOEXCEPT
            {
                m_isSecureMode = isSecureMode;
            }

            bool isExpectUtf8Content() const NOEXCEPT
            {
                return m_isExpectUtf8Content;
            }

            void isExpectUtf8Content( SAA_in const bool isExpectUtf8Content ) NOEXCEPT
            {
                m_isExpectUtf8Content = isExpectUtf8Content;
            }

            virtual auto userAgent() const NOEXCEPT -> const std::string&
            {
                return m_userAgent.empty() ? http::Parameters::userAgentDefault() : m_userAgent;
            }

            void userAgent( SAA_in std::string&& userAgent ) NOEXCEPT
            {
                m_userAgent = BL_PARAM_FWD( userAgent );
            }

            /**
             * @brief Kept so that a caller compiles: the facade logs no failure, so they quiet nothing
             * (the note's 3.3.7)
             */

            void addExpectedHttpStatuses( SAA_in const http::StatusesList& expectedHttpStatuses )
            {
                m_expectedHttpStatuses.insert( expectedHttpStatuses.begin(), expectedHttpStatuses.end() );
            }

            void throwHttpException( SAA_in_opt const std::string& message = str::empty() )
            {
                if( m_httpStatus == HttpStatusCode::HTTP_SUCCESS_OK )
                {
                    /*
                     * Called on a 200 when the server streamed success and then reported an error in the
                     * document, as the old task allows
                     */

                    m_httpStatus = HttpStatusCode::HTTP_SERVER_ERROR_INTERNAL;
                }

                BL_THROW(
                    createHttpException(),
                    BL_MSG()
                        << "HTTP "
                        << m_action
                        << " request to '"
                        << createUrl()
                        << "' returned error status code: "
                        << m_httpStatus
                        << message
                    );
            }
        };

        BL_DEFINE_STATIC_CONST_STRING( SimpleHttp2TaskBaseT, g_protocolHttp ) = "http";
        BL_DEFINE_STATIC_CONST_STRING( SimpleHttp2TaskBaseT, g_protocolHttps ) = "https";
        BL_DEFINE_STATIC_CONST_STRING( SimpleHttp2TaskBaseT, g_emptyName );
        BL_DEFINE_STATIC_CONST_STRING( SimpleHttp2TaskBaseT, g_headerAccept ) = "Accept";
        BL_DEFINE_STATIC_CONST_STRING( SimpleHttp2TaskBaseT, g_headerLocation ) = "Location";
        BL_DEFINE_STATIC_CONST_STRING( SimpleHttp2TaskBaseT, g_acceptAny ) = "*/*";

        typedef SimpleHttp2TaskBaseT<> SimpleHttp2TaskBase;

        /**
         * @brief class SimpleHttp2Task - the facade over the cleartext session, which speaks HTTP/1.1
         */

        template
        <
            typename E = void
        >
        class SimpleHttp2TaskT : public SimpleHttp2TaskBase
        {
            BL_DECLARE_OBJECT_IMPL( SimpleHttp2TaskT )

        protected:

            SimpleHttp2TaskT(
                SAA_in          std::string&&               host,
                SAA_in          const unsigned short        port,
                SAA_in          const std::string&          path,
                SAA_in          const std::string&          action,
                SAA_in          const std::string&          content,
                SAA_in          HeadersMap&&                requestHeaders
                )
                :
                SimpleHttp2TaskBase(
                    BL_PARAM_FWD( host ),
                    port,
                    path,
                    action,
                    content,
                    BL_PARAM_FWD( requestHeaders ),
                    false /* isTls */
                    )
            {
            }

            virtual auto sessionFactory() const NOEXCEPT -> detail::SimpleHttp2DefaultSessions::factory_t OVERRIDE
            {
                return &detail::SimpleHttp2DefaultSessions::makeSession< TcpSocketAsyncStrandedBase >;
            }
        };

        typedef SimpleHttp2TaskT<> SimpleHttp2Task;

        typedef om::ObjectImpl< SimpleHttp2TaskT<> > SimpleHttp2TaskImpl;

        /**
         * @brief class SimpleHttp2SslTask - the facade over the TLS session, which offers h2 and http/1.1
         */

        template
        <
            typename E = void
        >
        class SimpleHttp2SslTaskT : public SimpleHttp2TaskBase
        {
            BL_DECLARE_OBJECT_IMPL( SimpleHttp2SslTaskT )

        protected:

            SimpleHttp2SslTaskT(
                SAA_in          std::string&&               host,
                SAA_in          const unsigned short        port,
                SAA_in          const std::string&          path,
                SAA_in          const std::string&          action,
                SAA_in          const std::string&          content,
                SAA_in          HeadersMap&&                requestHeaders
                )
                :
                SimpleHttp2TaskBase(
                    BL_PARAM_FWD( host ),
                    port,
                    path,
                    action,
                    content,
                    BL_PARAM_FWD( requestHeaders ),
                    true /* isTls */
                    )
            {
            }

            virtual auto sessionFactory() const NOEXCEPT -> detail::SimpleHttp2DefaultSessions::factory_t OVERRIDE
            {
                return &detail::SimpleHttp2DefaultSessions::makeSession< TcpSslSocketAsyncStrandedBase >;
            }
        };

        typedef SimpleHttp2SslTaskT<> SimpleHttp2SslTask;

        typedef om::ObjectImpl< SimpleHttp2SslTaskT<> > SimpleHttp2SslTaskImpl;

    } // tasks

} // bl

/*
 * The nine verb types, as http/SimpleHttpTask.h and http/SimpleHttpSslTask.h declare the old ones: one macro family
 * per transport, as there, each type with its old type's constructor - the TLS GET takes content, as the old one does
 */

#define BL_TASKS_DECLARE_HTTP2_TASK_IMPL_BEGIN( verbId ) \
    namespace bl \
    { \
        namespace tasks \
        { \
            \
            template \
            < \
                typename E = void \
            > \
            class SimpleHttp2 ## verbId ## TaskT : public SimpleHttp2Task \
            { \
                BL_DECLARE_OBJECT_IMPL( SimpleHttp2 ## verbId ## TaskT ) \
            \
            protected: \
            \
                SimpleHttp2 ## verbId ## TaskT( \
                    SAA_in          std::string&&               host, \
                    SAA_in          const unsigned short        port, \
                    SAA_in          const std::string&          path, \

#define BL_TASKS_DECLARE_HTTP2_TASK_IMPL_END( verbId, verbStr, contentValue ) \
                    SAA_in_opt      HeadersMap&&                requestHeaders = HeadersMap() \
                    ) \
                    : \
                    SimpleHttp2Task( \
                        BL_PARAM_FWD( host ), \
                        port, \
                        path, \
                        verbStr, \
                        contentValue, \
                        BL_PARAM_FWD( requestHeaders ) ) \
                { \
                } \
            }; \
            \
            typedef om::ObjectImpl< SimpleHttp2 ## verbId ## TaskT<> > SimpleHttp2 ## verbId ## TaskImpl; \
        } \
    } \

#define BL_TASKS_DECLARE_HTTP2_TASK_NO_CONTENT( verbId, verbStr ) \
    BL_TASKS_DECLARE_HTTP2_TASK_IMPL_BEGIN( verbId ) \
    BL_TASKS_DECLARE_HTTP2_TASK_IMPL_END( verbId, verbStr, "" ) \

#define BL_TASKS_DECLARE_HTTP2_TASK_WITH_CONTENT( verbId, verbStr ) \
    BL_TASKS_DECLARE_HTTP2_TASK_IMPL_BEGIN( verbId ) \
    SAA_in const std::string& content, \
    BL_TASKS_DECLARE_HTTP2_TASK_IMPL_END( verbId, verbStr, content ) \

BL_TASKS_DECLARE_HTTP2_TASK_NO_CONTENT( Get, "GET" )
BL_TASKS_DECLARE_HTTP2_TASK_NO_CONTENT( Delete, "DELETE" )
BL_TASKS_DECLARE_HTTP2_TASK_WITH_CONTENT( GetWithContent, "GET" )
BL_TASKS_DECLARE_HTTP2_TASK_WITH_CONTENT( Put, "PUT" )
BL_TASKS_DECLARE_HTTP2_TASK_WITH_CONTENT( Post, "POST" )

#define BL_TASKS_DECLARE_HTTP2S_TASK_IMPL_BEGIN( verbId ) \
    namespace bl \
    { \
        namespace tasks \
        { \
            \
            template \
            < \
                typename E = void \
            > \
            class SimpleHttp2Ssl ## verbId ## TaskT : public SimpleHttp2SslTask \
            { \
                BL_DECLARE_OBJECT_IMPL( SimpleHttp2Ssl ## verbId ## TaskT ) \
            \
            protected: \
            \
                SimpleHttp2Ssl ## verbId ## TaskT( \
                    SAA_in          std::string&&               host, \
                    SAA_in          const unsigned short        port, \
                    SAA_in          const std::string&          path, \

#define BL_TASKS_DECLARE_HTTP2S_TASK_IMPL_END( verbId, verbStr, contentValue ) \
                    SAA_in_opt      HeadersMap&&                requestHeaders = HeadersMap() \
                    ) \
                    : \
                    SimpleHttp2SslTask( \
                        BL_PARAM_FWD( host ), \
                        port, \
                        path, \
                        verbStr, \
                        contentValue, \
                        BL_PARAM_FWD( requestHeaders ) ) \
                { \
                } \
            }; \
            \
            typedef om::ObjectImpl< SimpleHttp2Ssl ## verbId ## TaskT<> > SimpleHttp2Ssl ## verbId ## TaskImpl; \
        } \
    } \

#define BL_TASKS_DECLARE_HTTP2S_TASK_NO_CONTENT( verbId, verbStr ) \
    BL_TASKS_DECLARE_HTTP2S_TASK_IMPL_BEGIN( verbId ) \
    BL_TASKS_DECLARE_HTTP2S_TASK_IMPL_END( verbId, verbStr, "" ) \

#define BL_TASKS_DECLARE_HTTP2S_TASK_WITH_CONTENT( verbId, verbStr ) \
    BL_TASKS_DECLARE_HTTP2S_TASK_IMPL_BEGIN( verbId ) \
    SAA_in const std::string& content, \
    BL_TASKS_DECLARE_HTTP2S_TASK_IMPL_END( verbId, verbStr, content ) \

BL_TASKS_DECLARE_HTTP2S_TASK_WITH_CONTENT( Get, "GET" )
BL_TASKS_DECLARE_HTTP2S_TASK_NO_CONTENT( Delete, "DELETE" )
BL_TASKS_DECLARE_HTTP2S_TASK_WITH_CONTENT( Put, "PUT" )
BL_TASKS_DECLARE_HTTP2S_TASK_WITH_CONTENT( Post, "POST" )

#endif /* __BL_HTTPCLIENT_SIMPLEHTTP2TASK_H_ */
