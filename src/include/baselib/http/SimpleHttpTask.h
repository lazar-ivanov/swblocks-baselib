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

#ifndef __BL_TASKS_SIMPLEHTTPTASK_H_
#define __BL_TASKS_SIMPLEHTTPTASK_H_

#include <baselib/tasks/TaskBase.h>
#include <baselib/tasks/TcpBaseTasks.h>
#include <baselib/tasks/TimerArming.h>

#include <baselib/http/SimpleHttpResponseRules.h>
#include <baselib/http/HeaderList.h>
#include <baselib/http/Globals.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/TlsState.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/Utils.h>
#include <baselib/core/NetUtils.h>
#include <baselib/core/StringUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <locale>
#include <sstream>
#include <string>
#include <vector>
#include <set>

namespace bl
{
    namespace tasks
    {
        /**
         * @brief class SimpleHttpTask - one request over HTTP/1.0 on a connection of its own, which the
         * server closes behind its response
         *
         * WHAT IS CHECKED BEFORE ANYTHING IS SENT. The method and the names of the caller's headers are tokens.
         * The path, the host, the values of the headers and the user agent have no control character, but for a
         * tab in the last two, and the host has no space. So nothing the caller gives can add a header or a
         * request. One which is refused fails the task with an ArgumentException, and no connection is made
         *
         * WHAT IS WRITTEN AS IT WAS GIVEN:
         *  - the path. It is the caller who encodes it, and a space in it goes out as a space, which makes a
         *    request line some servers refuse;
         *  - a Host, a User-Agent, an Accept or a Connection among the caller's headers: it goes out beside the
         *    one which the task writes, and does not replace it.
         *
         * THE LENGTH OF THE CONTENT IS THE TASK'S. A Content-Length among the caller's headers has to name the
         * size of the content, and goes out once. A Transfer-Encoding is refused, since nothing here applies one
         */

        template
        <
            typename STREAM = TcpSocketAsyncBase
        >
        class SimpleHttpTaskT :
            public http::Parameters,
            public TcpConnectionEstablisherConnector< STREAM >
        {
            BL_DECLARE_OBJECT_IMPL( SimpleHttpTaskT )

        public:

            typedef SimpleHttpTaskT< STREAM >                                       this_type;
            typedef TcpConnectionEstablisherConnector< STREAM >                     base_type;
            typedef asio::ip::tcp                                                   tcp;

            typedef http::HeadersMap                                                HeadersMap;

        protected:

            enum
            {
                MAX_DUMP_STRING_LENGTH = 2048
            };

            enum : std::size_t
            {
                /*
                 * The maximum size of the status line and of the response headers; it matches
                 * the maximum headers size accepted by the HTTP server implementation
                 */

                g_maxResponseHeadersSize = 1U << 16,

                /*
                 * The default maximum size of a response body which will be accepted
                 */

                g_maxResponseSizeDefault = 1U << 26,
            };

            static const std::string                                                g_protocolDefault;

            const std::string                                                       m_path;
            const std::string                                                       m_action;
            std::string                                                             m_contentIn;
            std::string                                                             m_contentOut;
            cpp::SafeOutputStringStream                                             m_contentOutStream;
            asio::streambuf                                                         m_request;

            /*
             * The response streambuf is bounded, so a server which never sends the end of
             * the status line or of the headers can't exhaust the memory of the client
             * (async_read_until fails with not_found once the limit is reached)
             */

            asio::streambuf                                                         m_response;

            const om::ObjPtr< data::DataBlock >                                     m_contentBuffer;
            const HeadersMap                                                        m_requestHeaders;
            HeadersMap                                                              m_responseHeaders;
            size_t                                                                  m_responseLength;
            std::size_t                                                             m_contentReceived;
            std::size_t                                                             m_maxResponseSize;
            unsigned int                                                            m_httpStatus;
            std::set< unsigned int >                                                m_expectedHttpStatuses;
            std::string                                                             m_remoteEndpointId;
            cpp::SafeUniquePtr< asio::deadline_timer >                              m_timer;
            cpp::ScalarTypeIniter< bool >                                           m_timedOut;
            time::time_duration                                                     m_timeout;
            cpp::ScalarTypeIniter< bool >                                           m_isSecureMode;
            cpp::ScalarTypeIniter< bool >                                           m_isExpectUtf8Content;
            std::string                                                             m_userAgent;

            SimpleHttpTaskT(
                SAA_in          std::string&&               host,
                SAA_in          const unsigned short        port,
                SAA_in          const std::string&          path,
                SAA_in          const std::string&          action,
                SAA_in          const std::string&          content,
                SAA_in          HeadersMap&&                requestHeaders
                )
                :
                base_type( BL_PARAM_FWD( host ), port ),
                m_path( path ),
                m_action( action ),
                m_contentIn( content ),
                m_response( g_maxResponseHeadersSize /* maximum_size */ ),
                m_contentBuffer( data::DataBlock::createInstance( 2048U /* capacity */ ) ),
                m_requestHeaders( BL_PARAM_FWD( requestHeaders ) ),
                m_responseLength( -1 ),
                m_contentReceived( 0U ),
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
                /*
                 * Request the socket to be closed when the task finishes which will ensure that
                 * the protocol shutdown is also executed
                 */

                base_type::isCloseStreamOnTaskFinish( true );
            }

            void chkResponseSize() const
            {
                BL_CHK_T_USER_FRIENDLY(
                    false,
                    m_contentReceived <= m_maxResponseSize,
                    BufferTooSmallException(),
                    BL_MSG()
                        << "The HTTP response body is larger than the maximum of "
                        << m_maxResponseSize
                        << " bytes"
                    );
            }

            void cancelTimer()
            {
                if( m_timer )
                {
                    m_timer -> cancel();
                }
            }

            std::string createUrl() const
            {
                return resolveMessage(
                    BL_MSG()
                        << getProtocol()
                        << "://"
                        << base_type::m_query.host_name()
                        << ":"
                        << base_type::m_query.service_name()
                        << ( m_isSecureMode ? "[REDACTED]" : m_path )
                    );
            }

            std::string createTimeoutMessage()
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

            void chkHttpResponse(
                SAA_in          const bool                  cond,
                SAA_in          const std::string&          info
                )
            {
                if( ! cond )
                {
                    BL_THROW(
                        createException< HttpException >( false /* isExpected */ ),
                        BL_MSG()
                            << "HTTP "
                            << m_action
                            << " request to '"
                            << createUrl()
                            << "' returned invalid response: "
                            << ( m_isSecureMode ? "[REDACTED]" : info )
                        );
                }
            }

            virtual const std::string& getProtocol() const NOEXCEPT
            {
                return g_protocolDefault;
            }

            /**
             * @brief What the request's Host says - RFC 9110 7.2: the host, an IPv6 address in brackets and
             * without its zone, which means something on this machine only (RFC 6874 1), and the port unless
             * it is the default one of the protocol. Nothing where there is no host, since a port alone names
             * no server (RFC 9112 3.2)
             */

            std::string hostHeaderValue() const
            {
                std::string result = base_type::m_query.host_name();

                if( result.empty() )
                {
                    return result;
                }

                if( std::string::npos != result.find( ':' ) )
                {
                    result = '[' + result.substr( 0U, result.find( '%' ) ) + ']';
                }

                const std::string port = base_type::m_query.service_name();

                if( port != ( g_protocolDefault == getProtocol() ? "80" : "443" ) )
                {
                    result += ':';
                    result += port;
                }

                return result;
            }

            virtual auto onTaskStoppedNothrow(
                SAA_in_opt              const std::exception_ptr&                   eptrIn = nullptr,
                SAA_inout_opt           bool*                                       isExpectedException = nullptr
                ) NOEXCEPT
                -> std::exception_ptr OVERRIDE
            {
                BL_NOEXCEPT_BEGIN()

                cancelTimer();

                if( TaskBase::isCanceled() && m_timedOut )
                {
                    /*
                     * The base does not get to it on this way out. The deadline of TLS may have given a reason of its
                     * own, and a later run of this task would begin with it
                     */

                    base_type::m_cancelReason = nullptr;

                    if( eptrIn )
                    {
                        return std::make_exception_ptr(
                            BL_EXCEPTION(
                                createException< TimeoutException >( true /* isExpected */ )
                                    << eh::errinfo_nested_exception_ptr( eptrIn ),
                                createTimeoutMessage()
                                )
                            );
                    }

                    return std::make_exception_ptr(
                        BL_EXCEPTION(
                            createException< TimeoutException >( true /* isExpected */ ),
                            createTimeoutMessage()
                            )
                        );
                }

                BL_NOEXCEPT_END()

                return base_type::onTaskStoppedNothrow( eptrIn, isExpectedException );
            }

            virtual void cancelTask() OVERRIDE
            {
                cancelTimer();

                base_type::cancelTask();
            }

            virtual void scheduleTask( SAA_in const std::shared_ptr< ExecutionQueue >& eq ) OVERRIDE
            {
                initRequest();

                base_type::scheduleTask( eq );
            }

            void scheduleTimer()
            {
                m_timer -> expires_from_now( m_timeout );

                m_timer -> async_wait(
                    cpp::bind(
                        &this_type::onTimer,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        asio::placeholders::error
                        )
                    );
            }

            /**
             * @brief Arms the request timer before the protocol handshake: the task's one deadline,
             * from its first attempt's established connection until it stops
             *
             * A TLS handshake runs between this stage and continueAfterConnected( ), and nothing
             * else bounds a connector's handshake, so a server which accepts the connection and never
             * answers the ClientHello would otherwise hold the task. The timer is created and armed
             * once per task: a handshake retry enters this stage again and leaves it running. It is
             * built on the resolver's executor - the I/O pool's - which outlives the retry's reset of
             * the resolver. Over cleartext there is no handshake, and the timer is armed in the same
             * connect handler as before, just ahead of continueAfterConnected( )
             * (notes/plans/issues/astra2-cs6-lost-forced-cancel-design.md, section 8)
             */

            virtual bool beginPreHandshakeStage( SAA_in const cpp::bool_callback_t& continueCallback ) OVERRIDE
            {
                if( ! m_timer )
                {
                    m_timer.reset(
                        new asio::deadline_timer(
                            #if ( ( BOOST_VERSION / 100 ) >= 1072 )
                            base_type::m_resolver -> get_executor(),
                            #else
                            base_type::m_resolver -> get_io_service(),
                            #endif
                            time::milliseconds( 0 )
                            )
                        );

                    scheduleTimer();
                }

                return base_type::beginPreHandshakeStage( continueCallback );
            }

            virtual bool continueAfterConnected() OVERRIDE
            {
                base_type::ensureChannelIsOpen();

                m_remoteEndpointId = net::safeRemoteEndpointId( base_type::getSocket() );

                asio::async_write(
                    base_type::getStream(),
                    m_request,
                    cpp::bind(
                        &this_type::doRequest,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        asio::placeholders::error
                        )
                    );

                return true;
            }

            void onTimer( SAA_in const eh::error_code& ec ) NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                /*
                 * Another code ends the process, on purpose - see isTimerExpired( )
                 */

                if( ! isTimerExpired( ec ) )
                {
                    return;
                }

                BL_MUTEX_GUARD( TaskBase::m_lock );

                BL_LOG(
                    Logging::debug(),
                    BL_MSG()
                        << "HTTP task timeout timer kicked in"
                        << "; m_timedOut is "
                        << m_timedOut.value()
                        << "; task state is "
                        << TaskBase::m_state.load()
                        << "; channel open is "
                        << base_type::isChannelOpen()
                    );

                /*
                 * WHETHER OR NOT THERE IS A CHANNEL: a task still running has none only while a
                 * handshake retry resolves, and the deadline holds there too - the cancel reaches the
                 * resolver - so that it stays one deadline until the task stops
                 */

                if( TaskBase::Running == TaskBase::m_state )
                {
                    m_timedOut = true;

                    base_type::requestCancelInternal();
                }

                BL_NOEXCEPT_END()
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

            virtual void enhanceException( SAA_in eh::exception& exception ) const OVERRIDE
            {
                base_type::enhanceException( exception );

                chk2EnhanceException( exception );
            }

            virtual bool isExpectedException(
                SAA_in                  const std::exception_ptr&                   eptr,
                SAA_in                  const std::exception&                       exception,
                SAA_in_opt              const eh::error_code*                       ec
                ) NOEXCEPT OVERRIDE
            {
                if( ! m_expectedHttpStatuses.empty() )
                {
                    const auto* httpStatus = eh::get_error_info< eh::errinfo_http_status_code >( exception );

                    if( httpStatus && cpp::contains( m_expectedHttpStatuses, *httpStatus ) )
                    {
                        return true;
                    }
                }

                return base_type::isExpectedException( eptr, exception, ec );
            }

            virtual auto userAgent() const NOEXCEPT -> const std::string&
            {
                if( ! m_userAgent.empty() )
                {
                    /*
                     * User agent value is locally overridden in the task
                     */

                    return m_userAgent;
                }

                /*
                 * Use the global default user agent value
                 */

                return http::Parameters::userAgentDefault();
            }

        public:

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

            void userAgent( SAA_in std::string&& userAgent ) NOEXCEPT
            {
                m_userAgent = BL_PARAM_FWD( userAgent );
            }

            void addExpectedHttpStatuses( SAA_in const http::StatusesList& expectedHttpStatuses )
            {
                m_expectedHttpStatuses.insert( expectedHttpStatuses.begin(), expectedHttpStatuses.end() );
            }

            void throwHttpException( SAA_in_opt const std::string& message = str::empty() )
            {
                if( m_httpStatus == HttpStatusCode::HTTP_SUCCESS_OK )
                {
                    /*
                     * This function may be called when m_httpStatus == HttpStatusCode::HTTP_SUCCESS_OK
                     * because of the way the server may stream results. When processing complex queries
                     * the server may stream HttpStatusCode::HTTP_SUCCESS_OK if the operation generally
                     * succeeded but then report errors in the response document if the one or more of
                     * the sub-operations have failed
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

        private:

            /**
             * @brief True for a text without control characters, a tab included unless it is allowed - which is
             * what keeps it on the line it is written to
             */

            static bool isFreeOfControls(
                SAA_in          const std::string&                                  text,
                SAA_in_opt      const bool                                          isTabAllowed = false
                ) NOEXCEPT
            {
                for( std::size_t i = 0U; i < text.size(); ++i )
                {
                    const auto octet = static_cast< unsigned char >( text[ i ] );

                    if( ( octet < 0x20U && ! ( isTabAllowed && '\t' == octet ) ) || 0x7FU == octet )
                    {
                        return false;
                    }
                }

                return true;
            }

            static void chkRequestPart(
                SAA_in          const bool                                          cond,
                SAA_in          const char*                                         message,
                SAA_in_opt      const std::string&                                  headerName = str::empty()
                )
            {
                /*
                 * The message names the part and does not echo it. A header's name is given only where it has
                 * passed itself, so it is a token
                 */

                BL_CHK_T(
                    false,
                    cond,
                    ArgumentException(),
                    BL_MSG()
                        << "The HTTP request cannot be sent: "
                        << message
                        << headerName
                    );
            }

            /**
             * @brief Refuses a request which would not go out as the one request it is meant to be - see the
             * class note
             *
             * @returns true if the caller gave the length of the content, and gave it right
             *
             * @throw ArgumentException for the first part which cannot be sent
             */

            bool chkRequest() const
            {
                const auto& host = base_type::m_query.host_name();

                chkRequestPart(
                    http::HeaderList::isValidHeaderName( m_action ),
                    "its method is empty or has a character which a token cannot have"
                    );

                chkRequestPart( isFreeOfControls( m_path ), "its path has a control character" );

                chkRequestPart(
                    isFreeOfControls( host ) && std::string::npos == host.find( ' ' ),
                    "its host has a space or a control character"
                    );

                chkRequestPart(
                    isFreeOfControls( userAgent(), true /* isTabAllowed */ ),
                    "its user agent has a control character"
                    );

                bool isLengthGiven = false;

                for( const auto& headerPair : m_requestHeaders )
                {
                    const auto& name = headerPair.first;
                    const auto& value = headerPair.second;

                    chkRequestPart(
                        http::HeaderList::isValidHeaderName( name ),
                        "the name of a header is empty or has a character which a token cannot have"
                        );

                    chkRequestPart(
                        isFreeOfControls( value, true /* isTabAllowed */ ),
                        "there is a control character in the value of its header ",
                        name
                        );

                    chkRequestPart(
                        ! http::HeaderList::equalsIgnoreCase( name, HttpHeader::g_transferEncoding ),
                        "a Transfer-Encoding is given, and the content is sent as it is"
                        );

                    if( http::HeaderList::equalsIgnoreCase( name, HttpHeader::g_contentLength ) )
                    {
                        std::size_t length = 0U;

                        chkRequestPart(
                            http::SimpleHttpResponseRules::tryParseContentLength( value, length ) &&
                                m_contentIn.size() == length,
                            "the Content-Length which is given is not the size of the content"
                            );

                        isLengthGiven = true;
                    }
                }

                return isLengthGiven;
            }

            void initRequest()
            {
                const bool isLengthGiven = chkRequest();

                std::ostream rstream( &m_request );

                /*
                 * Without this a stream keeps to itself what its buffer throws, and a request for which there is
                 * not enough memory would go out cut short
                 */

                rstream.exceptions( std::ios_base::badbit );

                rstream
                    << m_action
                    << " "
                    << m_path
                    << " HTTP/1.0\r\nHost: "
                    << hostHeaderValue();

                const auto& agent = userAgent();

                if( ! agent.empty() )
                {
                    rstream
                        << "\r\nUser-Agent: "
                        << agent;
                }

                rstream
                    << "\r\nAccept: */*\r\nConnection: close";

                for( const auto& headerPair : m_requestHeaders )
                {
                    if( http::HeaderList::equalsIgnoreCase( headerPair.first, HttpHeader::g_contentLength ) )
                    {
                        /*
                         * It says what the one below says, which goes out for all of them
                         */

                        continue;
                    }

                    rstream
                        << "\r\n"
                        << headerPair.first
                        << HttpHeader::g_nameSeparator
                        << headerPair.second;
                }

                if( isLengthGiven || m_contentIn.size() )
                {
                    /*
                     * Not inserted as a number, whose digits the stream would group as the global locale does
                     */

                    rstream
                        << "\r\nContent-Length: "
                        << std::to_string( m_contentIn.size() );
                }

                rstream << "\r\n\r\n";

                if( m_contentIn.size() )
                {
                    rstream << m_contentIn;
                }
            }

            void doRequest( SAA_in const eh::error_code& ec ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN_CHK_EC()

                asio::async_read_until(
                    base_type::getStream(),
                    m_response,
                    "\r\n",
                    cpp::bind(
                        &this_type::doReadStatus,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        asio::placeholders::error
                        )
                    );

                BL_TASKS_HANDLER_END_NOTREADY()
            }

            void doReadStatus( SAA_in const eh::error_code& ec ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN_CHK_EC()

                std::istream rstream( &m_response );

                /*
                 * The status code is read as a number, and the stream has the global locale. Where that groups
                 * digits by a space, as a French one does, it takes the space behind the code for a part of the
                 * number, and "200 OK" for none
                 */

                rstream.imbue( std::locale::classic() );

                std::string httpVersion;
                rstream >> httpVersion;

                chkHttpResponse(
                    rstream && httpVersion.substr( 0, 5 ) == "HTTP/",
                    httpVersion
                    );

                unsigned int statusCode;
                rstream >> statusCode;

                chkHttpResponse(
                    rstream && 0 != statusCode,
                    "HTTP status code is zero or invalid"
                    );

                std::string statusMsg;
                std::getline( rstream, statusMsg );

                chkHttpResponse(
                    rstream && false == statusMsg.empty(),
                    statusMsg
                    );

                m_httpStatus = statusCode;

                /*
                 * One line first: a response without header fields has only the empty line here, and the blank
                 * line which ends any other head would be waited for in vain
                 */

                asio::async_read_until(
                    base_type::getStream(),
                    m_response,
                    "\r\n",
                    cpp::bind(
                        &this_type::doReadFirstHeaderLine,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        asio::placeholders::error,
                        asio::placeholders::bytes_transferred
                        )
                    );

                BL_TASKS_HANDLER_END_NOTREADY()
            }

            void doReadFirstHeaderLine(
                SAA_in      const eh::error_code&                   ec,
                SAA_in      const std::size_t                       bytesTransferred
                ) NOEXCEPT
            {
                /*
                 * 'bytesTransferred' is the size of the line with its line break, and the line stays in
                 * m_response: where it is the only header, its end is the beginning of what is read for below
                 */

                if( ! ec && 2U == bytesTransferred )
                {
                    doReadHeaders( ec );

                    return;
                }

                BL_TASKS_HANDLER_BEGIN_CHK_EC()

                // Read the response headers, which are terminated by a blank line.
                asio::async_read_until(
                    base_type::getStream(),
                    m_response,
                    "\r\n\r\n",
                    cpp::bind(
                        &this_type::doReadHeaders,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        asio::placeholders::error
                        )
                    );

                BL_TASKS_HANDLER_END_NOTREADY()
            }

            /**
             * @brief False for a response which has no content, whatever its header fields say: any answer to
             * HEAD, and a 204 or a 304 (RFC 9112 6.3)
             */

            bool canResponseHaveContent() const NOEXCEPT
            {
                return
                    "HEAD" != m_action &&
                    HTTP_SUCCESS_NO_CONTENT != m_httpStatus &&
                    HTTP_REDIRECT_NOT_MODIFIED != m_httpStatus;
            }

            void doReadHeaders( SAA_in const eh::error_code& ec ) NOEXCEPT
            {
                BL_TASKS_HANDLER_BEGIN_CHK_EC()

                std::istream rstream( &m_response );
                std::string header;

                std::string cookies;
                std::vector< std::string > contentLengths;

                /*
                 * Each field by the shared rules, which read no std::locale( ) - see
                 * http/SimpleHttpResponseRules.h, and
                 * notes/plans/issues/simplehttptask-locale-dependent-framing-record.md
                 */

                while( std::getline( rstream, header ) && header != "\r" )
                {
                    std::string name;
                    std::string value;

                    if( ! http::SimpleHttpResponseRules::splitFieldLine( header, name, value ) )
                    {
                        continue;
                    }

                    if( http::HeaderList::equalsIgnoreCase( name, HttpHeader::g_contentLength ) )
                    {
                        contentLengths.push_back( value );
                    }

                    http::SimpleHttpResponseRules::foldField( name, std::move( value ), m_responseHeaders, cookies );
                }

                for( const auto& contentLength : contentLengths )
                {
                    /*
                     * ASCII digits alone: a sign, which a lexical cast to an unsigned type would
                     * wrap silently, is refused, and so is a digit separator a locale would group
                     * digits with. The largest value is refused as well: it is this task's mark for
                     * no Content-Length, so taking it would let a short body pass as whole, and a
                     * body that long could never be delivered
                     *
                     * And all of them the same: of two which differ nobody can say where the body
                     * ends (RFC 9112 6.3), and the map keeps the first only
                     */

                    std::size_t length = 0U;

                    chkHttpResponse(
                        http::SimpleHttpResponseRules::tryParseContentLength( contentLength, length ) &&
                            static_cast< std::size_t >( -1 ) != length &&
                            ( static_cast< std::size_t >( -1 ) == m_responseLength || length == m_responseLength ),
                        contentLength
                        );

                    m_responseLength = length;
                }

                http::SimpleHttpResponseRules::foldCookies( std::move( cookies ), m_responseHeaders );

                if( m_response.size() > 0 )
                {
                    // get current content
                    m_contentReceived += m_response.size();

                    if( canResponseHaveContent() )
                    {
                        m_contentOutStream << &m_response;
                    }
                    else
                    {
                        m_response.consume( m_response.size() );
                    }
                }

                chkResponseSize();

                // Start reading remaining data
                base_type::getStream().async_read_some(
                    asio::buffer( m_contentBuffer -> pv(), m_contentBuffer -> size() ),
                    cpp::bind(
                        &this_type::doReadContent,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        asio::placeholders::error,
                        asio::placeholders::bytes_transferred
                        )
                    );

                BL_TASKS_HANDLER_END_NOTREADY()
            }

            void doReadContent(
                SAA_in      const eh::error_code&                   ec,
                SAA_in      const std::size_t                       bytesTransferred
                ) NOEXCEPT

            {
                /*
                 * We can finish reading in two cases:
                 * 1. EOF which means that the whole response has been read
                 * 2. Expected protocol error/exception (short read for SSL), which can
                 * be a genuine error or indicate that a server is not shutting down the
                 * protocol before closing the socket. In this case, we can compare
                 * the expected size of the response to the number of bytes received,
                 * to distinguish between failure and bad behavior. For it to work,
                 * the 'Content-Length' header has to be present in HTTP response,
                 * otherwise this will always fail on protocol exception.
                 *
                 * A response which has no content is whole with its head, in both cases,
                 * and its 'Content-Length' says what another request would have got.
                 */

                if( net::isCleanEndOfStreamErrorCode( ec ) ||
                    ( base_type::isStreamTruncationError( ec ) &&
                      ( ! canResponseHaveContent() || m_responseLength == m_contentReceived ) )
                  )
                {
                    BL_TASKS_HANDLER_BEGIN()

                    /*
                     * A clean EOF is not a complete response if the server announced a
                     * Content-Length which was not delivered - accepting it would hand a
                     * silently truncated body to the caller
                     */

                    if(
                        canResponseHaveContent() &&
                        static_cast< std::size_t >( -1 ) != m_responseLength &&
                        m_responseLength != m_contentReceived
                        )
                    {
                        BL_THROW(
                            HttpException(),
                            BL_MSG()
                                << "The HTTP response was truncated - "
                                << m_contentReceived
                                << " bytes were received out of the "
                                << m_responseLength
                                << " bytes announced in the Content-Length header"
                            );
                    }

                    m_contentOut = decodeContent();

                    m_contentOutStream.str( std::string() );

                    if( HTTP_SUCCESS_OK != m_httpStatus )
                    {
                        throwHttpException();
                    }

                    BL_TASKS_HANDLER_END()

                    return;
                }

                BL_TASKS_HANDLER_BEGIN_CHK_EC()

                // store any content from response
                m_contentReceived += bytesTransferred;

                chkResponseSize();

                if( canResponseHaveContent() )
                {
                    m_contentOutStream
                        << std::string( reinterpret_cast< char* >( m_contentBuffer -> pv() ), bytesTransferred );
                }

                // Continue reading remaining data until EOF.
                base_type::getStream().async_read_some(
                    asio::buffer( m_contentBuffer -> pv(), m_contentBuffer -> size() ),
                    cpp::bind(
                        &this_type::doReadContent,
                        om::ObjPtrCopyable< this_type >::acquireRef( this ),
                        asio::placeholders::error,
                        asio::placeholders::bytes_transferred
                        )
                    );

                BL_TASKS_HANDLER_END_NOTREADY()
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
                     * Try to extract the re-direct URL and add it to the exception. It may carry what the
                     * secure mode hides, such as a token in its query
                     */

                    auto redirectUrl = http::SimpleHttpResponseRules::redirectUrlOfBody( m_contentOut );

                    if( ! redirectUrl.empty() )
                    {
                        exception
                            << eh::errinfo_http_redirect_url(
                                m_isSecureMode ? std::string( "[REDACTED]" ) : std::move( redirectUrl )
                                );
                    }
                }

                return exception;
            }

            /**
             * @brief Convert received content from the response charset into ISO-8859-1
             *
             * If the content is UTF-8 and m_isExpectUtf8Content is 'true' then it won't
             * be converted to ISO-8859-1 and be left as is
             */

            std::string decodeContent()
            {
                /*
                 * The shared rule, which the compatibility facade decodes by as well - see
                 * http/SimpleHttpResponseRules.h
                 */

                return http::SimpleHttpResponseRules::decodeContent(
                    m_contentOutStream.str(),
                    tryGetContentCharset(),
                    m_isExpectUtf8Content
                    );
            }

            /**
             * @brief Extract charset=value from the Content-Type header field
             * @returns Charset name in uppercase or an empty string
             */

            std::string tryGetContentCharset()
            {
                const auto contentType = tryGetResponseHeader( HttpHeader::g_contentType );

                return contentType ? http::SimpleHttpResponseRules::contentCharset( *contentType ) : std::string();
            }
        };

        BL_DEFINE_STATIC_CONST_STRING( SimpleHttpTaskT, g_protocolDefault ) = "http";

        typedef SimpleHttpTaskT<> SimpleHttpTask;

        typedef om::ObjectImpl< SimpleHttpTaskT<> > SimpleHttpTaskImpl;

    } // tasks

} // bl

#define BL_TASKS_DECLARE_HTTP_TASK_IMPL_BEGIN( verbId ) \
    namespace bl \
    { \
        namespace tasks \
        { \
            \
            template \
            < \
                typename E = void \
            > \
            class SimpleHttp ## verbId ## TaskT : public SimpleHttpTask \
            { \
                BL_DECLARE_OBJECT_IMPL( SimpleHttp ## verbId ##  TaskT ) \
            \
            protected: \
            \
                SimpleHttp ## verbId ##  TaskT( \
                    SAA_in          std::string&&               host, \
                    SAA_in          const unsigned short        port, \
                    SAA_in          const std::string&          path, \

#define BL_TASKS_DECLARE_HTTP_TASK_IMPL_END( verbId, verbStr, contentValue ) \
                    SAA_in_opt      HeadersMap&&                requestHeaders = HeadersMap() \
                    ) \
                    : \
                    SimpleHttpTask( \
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
            typedef om::ObjectImpl< SimpleHttp ## verbId ## TaskT<> > SimpleHttp ## verbId ## TaskImpl; \
        } \
    } \


#define BL_TASKS_DECLARE_HTTP_TASK_NO_CONTENT( verbId, verbStr ) \
    BL_TASKS_DECLARE_HTTP_TASK_IMPL_BEGIN( verbId ) \
    BL_TASKS_DECLARE_HTTP_TASK_IMPL_END( verbId, verbStr, "" ) \

#define BL_TASKS_DECLARE_HTTP_TASK_WITH_CONTENT( verbId, verbStr ) \
    BL_TASKS_DECLARE_HTTP_TASK_IMPL_BEGIN( verbId ) \
    SAA_in const std::string& content, \
    BL_TASKS_DECLARE_HTTP_TASK_IMPL_END( verbId, verbStr, content ) \

BL_TASKS_DECLARE_HTTP_TASK_NO_CONTENT( Get, "GET" )
BL_TASKS_DECLARE_HTTP_TASK_NO_CONTENT( Delete, "DELETE" )
BL_TASKS_DECLARE_HTTP_TASK_WITH_CONTENT( GetWithContent, "GET" )
BL_TASKS_DECLARE_HTTP_TASK_WITH_CONTENT( Put, "PUT" )
BL_TASKS_DECLARE_HTTP_TASK_WITH_CONTENT( Post, "POST" )

#endif /* __BL_TASKS_SIMPLEHTTPTASK_H_ */
