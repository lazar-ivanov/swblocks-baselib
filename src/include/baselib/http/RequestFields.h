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

#ifndef __BL_HTTP_REQUESTFIELDS_H_
#define __BL_HTTP_REQUESTFIELDS_H_

#include <baselib/http/HeaderList.h>

#include <baselib/core/OS.h>
#include <baselib/core/Uri.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>

namespace bl
{
    namespace http
    {
        /**
         * @brief What a request carries as its content, as far as its fields depend on it
         */

        enum class RequestContent
        {
            None,

            /*
             * A body whose size is known, and which can be zero
             */

            Buffered,

            /*
             * One which is read while it is sent, so that only the caller can know how long it is
             */

            Streamed,
        };

        /**
         * @brief The rules a request's method, its URL, its Host field and the fields on its content are held to
         * on every protocol - CS-13 (notes/plans/issues/cs13-rider-host-refusal-design.md), CS-30 of
         * notes/plans/http2-full-review-implementation-plan.md for the last of them, and CS-48 of
         * notes/plans/http2-branch-review-implementation-plan.md for the URL and for TRACE
         *
         * ONE RULE FOR BOTH DRIVERS. RFC 9112 3.2 has an HTTP/1.1 client send a Host identical to
         * the target URI's authority, and has a server answer 400 to more than one Host and to an
         * invalid one; RFC 9113 8.3.1 forbids an HTTP/2 client a Host which differs from
         * :authority; and RFC 9110 9.1 makes a method a token on every protocol. Both drivers take
         * the URL as the target URI, so what this refuses no connection can carry, and each driver
         * refuses it at submit, before a byte is written - which the request task reads as the
         * request's fault, so it is neither retried nor charged to the connection
         *
         * Generic HTTP, so it lives here and not in http2/ (http2-design.md's D7), and it needs only
         * what both httpclient/ and http2/ already include: http/HeaderList.h, core/Uri.h and core/OS.h.
         * No message says which version of HTTP it is about, and none echoes the field: a Host can carry a
         * userinfo and its credentials
         */

        template
        <
            typename E = void
        >
        class RequestFieldsT FINAL
        {
            BL_DECLARE_STATIC( RequestFieldsT )

        public:

            /**
             * @brief Parses a Host field as the authority it claims to be - D7
             *
             * RFC 9110 7.2 gives the field the grammar uri-host [ ":" port ], which is an RFC 3986
             * authority without its userinfo, so net::Uri's own parser is the one to read it with:
             * "//" followed by the field is a network-path reference, and parseImpl( ) takes what
             * follows a leading "//" as its authority. That parser validates the host, an IP
             * literal included, folds it to lower ASCII, refuses a port which is not all digits or
             * is above 65535, and reads an empty port as none (RFC 3986 6.2.3) - where the
             * hand-rolled split this replaced read ':garbage' and ':0' as no port at all and
             * wrapped ':4294967739' to 443. What it ALSO accepts, and a Host may not carry, is
             * anything beyond the authority: a userinfo, a path, a query or a fragment
             *
             * Returns false for a field which is not a host and an optional port. Moved here from
             * the HTTP/2 driver by CS-13, unchanged
             */

            static bool tryParseHostField(
                SAA_in          const std::string&                              hostField,
                SAA_out         net::Uri&                                       authority
                )
            {
                if( ! net::Uri::tryParse( "//" + hostField, authority ) )
                {
                    return false;
                }

                return
                    ! authority.hasUserInfo() &&
                    authority.path().empty() &&
                    ! authority.hasQuery() &&
                    ! authority.hasFragment();
            }

            /**
             * @brief Whether a Host field, once parsed, names the same origin as the URL's - H16
             * and D7
             *
             * IT IS A COMPARISON OF AUTHORITIES AND NOT OF STRINGS, which is what stops this from
             * rejecting a request that is perfectly ordinary: a caller who writes 'Host:
             * example.com:443' against 'https://example.com/' names exactly the same origin, and what
             * goes out leaves the default port off in either spelling ( requestAuthority( ) ). Both
             * sides come out of net::Uri's parser, so each host is already folded to lower ASCII and
             * an IP literal carries no brackets on either side; isIpLiteral( ) is compared as well,
             * because '[v1.x]' and 'v1.x' have the same host( ) and are not the same host
             *
             * A PORT THE FIELD LEAVES OUT IS THE SCHEME'S, NEVER THE URL'S: 'Host: example.com'
             * names port 443, and so disagrees with 'https://example.com:8443/'. The URL's side is
             * its effective port - the one it spells, or its scheme's
             *
             * Moved here from the HTTP/2 driver by CS-13, unchanged
             */

            static bool isSameAuthority(
                SAA_in          const net::Uri&                                 hostAuthority,
                SAA_in          const net::Uri&                                 url
                )
            {
                const auto hostPort = hostAuthority.hasPort() ?
                    hostAuthority.port() : net::Uri::defaultPort( url.scheme() );

                return
                    hostAuthority.isIpLiteral() == url.isIpLiteral() &&
                    hostAuthority.host() == url.host() &&
                    hostPort == url.effectivePort();
            }

            /**
             * @brief Refuses a request's Host fields unless there is at most one and it names the
             * URL's authority
             *
             * MORE THAN ONE Host field is refused whatever they say - checking only the first used
             * to let the rest go unread (D7). A Host which agrees, in any spelling
             * isSameAuthority( ) accepts, passes, and what each driver then does with it is its own:
             * HTTP/2 drops it for :authority, HTTP/1.1 sends the URL's authority in its place
             *
             * @throw ArgumentException for more than one Host field, for one which is not a host
             * and an optional port, and for one naming another authority than the URL - each with
             * its own reason
             */

            static void chkRequestHost(
                SAA_in          const net::Uri&                                 url,
                SAA_in          const HeaderList&                               headers
                )
            {
                BL_CHK_T(
                    true,
                    headers.count( "host" ) > 1U,
                    ArgumentException(),
                    BL_MSG()
                        << "A request carries more than one Host field"
                    );

                const auto* const host = headers.tryGet( "host" );

                if( nullptr == host )
                {
                    return;
                }

                net::Uri hostAuthority;

                BL_CHK_T(
                    false,
                    tryParseHostField( *host, hostAuthority ),
                    ArgumentException(),
                    BL_MSG()
                        << "A request carries a Host field which is not a valid host with an optional "
                        << "port"
                    );

                BL_CHK_T(
                    false,
                    isSameAuthority( hostAuthority, url ),
                    ArgumentException(),
                    BL_MSG()
                        << "A request carries a Host field which names a different authority than its "
                        << "URL"
                    );
            }

            /**
             * @brief Refuses a method which is not a token - RFC 9110 9.1
             *
             * A method is a token as a field name is, one grammar (RFC 9110 5.1 and 9.1), so the
             * field name check is the one to use. It is held on every protocol because over HTTP/2
             * nothing else checks the method's octets: the engine requires only that it is not
             * empty, and RFC 9113 8.2.1 makes a field value with CR, LF or NUL malformed
             *
             * CONNECT is a token and is refused all the same. It asks for a tunnel, which only the tunnel
             * stage opens, and an ordinary request with it is malformed over HTTP/2 (RFC 9113 8.5). The
             * comparison is exact, as methods are
             *
             * @throw ArgumentException for an empty method or one carrying a character a token may
             * not carry; the method is not echoed
             * @throw NotSupportedException for CONNECT
             */

            static void chkRequestMethod( SAA_in const std::string& method )
            {
                BL_CHK_T(
                    true,
                    "CONNECT" == method,
                    NotSupportedException(),
                    BL_MSG()
                        << "A request cannot have the method CONNECT. To go through a proxy, configure it on "
                        << "the session, which then opens the tunnel by itself"
                    );

                BL_CHK_T(
                    false,
                    HeaderList::isValidHeaderName( method ),
                    ArgumentException(),
                    BL_MSG()
                        << "A request's method is empty or carries a character which is not allowed "
                        << "in a token"
                    );
            }

            /**
             * @brief Refuses a URL without a scheme or without a host
             *
             * An http or https URI has a host which is not empty (RFC 9110 4.2.1 and 4.2.2), and over HTTP/2 a request
             * without :scheme is malformed (RFC 9113 8.3.1). HTTP/1.1 could send one which lacks the scheme alone, and
             * refuses it as well, so that the outcome does not depend on the protocol
             *
             * @throw ArgumentException, which does not echo the URL
             */

            static void chkRequestUrl( SAA_in const net::Uri& url )
            {
                BL_CHK_T(
                    true,
                    url.scheme().empty() || url.host().empty(),
                    ArgumentException(),
                    BL_MSG()
                        << "The URL of a request has no scheme or no host"
                    );
            }

            /**
             * @brief Refuses a TRACE with content, or with a field which may have a credential in it
             *
             * A server answers a TRACE with the request as it came, so whoever reads the answer reads them too. RFC
             * 9110 9.3.8 forbids a client both. The method as such is allowed: browsers refuse it, but a program may
             * need it. Like every method it is compared exactly, so 'trace' is another one
             *
             * @throw ArgumentException, which names the field and not its value
             */

            static void chkTraceRequest(
                SAA_in          const std::string&                              method,
                SAA_in          const HeaderList&                               headers,
                SAA_in          const bool                                      hasContent
                )
            {
                if( "TRACE" != method )
                {
                    return;
                }

                BL_CHK_T(
                    true,
                    hasContent,
                    ArgumentException(),
                    BL_MSG()
                        << "A TRACE request cannot have content"
                    );

                for( const auto* const name : { "Authorization", "Cookie", "Proxy-Authorization" } )
                {
                    BL_CHK_T(
                        true,
                        headers.has( name ),
                        ArgumentException(),
                        BL_MSG()
                            << "A TRACE request cannot have the field "
                            << name
                            << ", since the server sends back what it gets"
                        );
                }
            }

            /**
             * @brief The URL's authority as Host and :authority carry it: the host, and the port only when
             * it is not the default one of the scheme
             *
             * A browser never sends a default port, also where the URL spells it out, since the URL
             * standard drops it. net::Uri::authority( ) keeps it, because a URL is written out as it was read
             */

            static std::string requestAuthority( SAA_in const net::Uri& url )
            {
                std::string result = url.isIpLiteral() ? '[' + url.host() + ']' : url.host();

                if( url.hasPort() && url.port() != net::Uri::defaultPort( url.scheme() ) )
                {
                    result += ':';
                    result += std::to_string( static_cast< unsigned >( url.port() ) );
                }

                return result;
            }

            /**
             * @brief The URL of a request to a host and a port which came apart, as the facade and bl-tool have them:
             * the port only where it is not the scheme's default, and an IPv6 address in brackets, with which it may
             * also come
             *
             * The host has to come out of the parser as it went in. 'h/x' or 'u@h' would name another host or
             * another path, and a list of the characters which do that would miss one
             *
             * @throw ArgumentException when the host is not a host name, which it does not show, or when the path does
             * not begin with '/'
             * @throw InvalidDataFormatException, the parser's own, when the path or the query is not well formed
             */

            static auto makeRequestUrl(
                SAA_in          const std::string&                                  scheme,
                SAA_in          const std::string&                                  host,
                SAA_in          const os::port_t                                    port,
                SAA_in          const std::string&                                  path
                )
                -> net::Uri
            {
                BL_CHK_T(
                    false,
                    ! path.empty() && '/' == path[ 0 ],
                    ArgumentException(),
                    BL_MSG()
                        << "The path of an HTTP request must begin with '/'"
                    );

                const bool isBracketed = host.size() > 2U && '[' == host[ 0 ] && ']' == host[ host.size() - 1U ];

                const auto address = isBracketed ? host.substr( 1U, host.size() - 2U ) : host;

                auto front =
                    scheme + "://" +
                    ( std::string::npos != address.find( ':' ) || isBracketed ? "[" + address + "]" : address );

                net::Uri url;

                BL_CHK_T(
                    false,
                    ! host.empty() &&
                        net::Uri::tryParse( front + "/", url ) &&
                        HeaderList::equalsIgnoreCase( url.host(), address ),
                    ArgumentException(),
                    BL_MSG()
                        << "The host of an HTTP request is not a host name"
                    );

                if( port != url.effectivePort() )
                {
                    front += ":" + std::to_string( static_cast< unsigned >( port ) );
                }

                return net::Uri::parse( front + path );
            }

            /**
             * @brief Whether a server expects a request with this method to say how long its content is, also
             * when there is none - RFC 9110 8.6, and the Fetch standard for POST and PUT
             */

            static bool isContentExpected( SAA_in const std::string& method )
            {
                return "POST" == method || "PUT" == method || "PATCH" == method;
            }

            /**
             * @brief Makes Content-Length and Expect fit the content which will really be sent. Both drivers
             * call it, so a request says the same on either protocol
             *
             * CONTENT-LENGTH. With a buffered body there is one, with its size, in the place of the
             * caller's first one. With a streamed one the caller's stays, since nobody else knows it. Without
             * a body there is none: a length which is not written makes the server read the next request as
             * this one's body, and over HTTP/2 it makes the request malformed. A zero is the exception, for a
             * method whose request is expected to have content: it says what is true, and the session puts it
             * there for a POST without a body
             *
             * EXPECT goes from a request without content. RFC 9110 10.1.1 forbids 100-continue there, which is
             * the only expectation it knows
             *
             * The size is not written through a stream, which would follow the global locale: 12,345
             *
             * @throw ArgumentException for more than one Content-Length beside a streamed body
             */

            static void setContentFields(
                SAA_in          const std::string&                              method,
                SAA_in          const RequestContent                            content,
                SAA_in          const std::size_t                               bufferedSize,
                SAA_inout       HeaderList&                                     headers
                )
            {
                const std::string contentLength( "Content-Length" );

                switch( content )
                {
                    case RequestContent::Buffered:

                        headers.set( cpp::copy( contentLength ), std::to_string( bufferedSize ) );
                        break;

                    case RequestContent::Streamed:

                        BL_CHK_T(
                            true,
                            headers.count( contentLength ) > 1U,
                            ArgumentException(),
                            BL_MSG()
                                << "A request with a streamed body carries more than one Content-Length field"
                            );
                        break;

                    case RequestContent::None:
                        {
                            const auto* const length = headers.tryGet( contentLength );

                            if( nullptr != length && "0" == *length && isContentExpected( method ) )
                            {
                                headers.set( cpp::copy( contentLength ), "0" );
                            }
                            else
                            {
                                ( void ) headers.removeAll( contentLength );
                            }
                        }
                        break;
                }

                if(
                    RequestContent::None == content ||
                    ( RequestContent::Buffered == content && 0U == bufferedSize )
                    )
                {
                    ( void ) headers.removeAll( "expect" );
                }
            }
        };

        typedef RequestFieldsT<>                                                RequestFields;

    } // http

} // bl

#endif /* __BL_HTTP_REQUESTFIELDS_H_ */
