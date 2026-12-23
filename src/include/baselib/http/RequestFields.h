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

#include <baselib/core/Uri.h>
#include <baselib/core/BaseIncludes.h>

#include <string>

namespace bl
{
    namespace http
    {
        /**
         * @brief The rules a request's method and Host field are held to on every protocol - CS-13
         * (notes/plans/issues/cs13-rider-host-refusal-design.md)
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
         * what both httpclient/ and http2/ already include: http/HeaderList.h and core/Uri.h. No
         * message names a protocol, and none echoes the field: a Host can carry a userinfo and its
         * credentials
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
             * rejecting a request that is perfectly ordinary. ':authority' is
             * request.url( ).authority( ), which carries ':port' only when the URL SPELLS one, so
             * a caller who writes 'Host: example.com:443' against 'https://example.com/' names
             * exactly the same origin. Both sides come out of net::Uri's parser, so each host is
             * already folded to lower ASCII and an IP literal carries no brackets on either side;
             * isIpLiteral( ) is compared as well, because '[v1.x]' and 'v1.x' have the same host( )
             * and are not the same host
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
             * @throw ArgumentException for an empty method or one carrying a character a token may
             * not carry; the method is not echoed
             */

            static void chkRequestMethod( SAA_in const std::string& method )
            {
                BL_CHK_T(
                    false,
                    HeaderList::isValidHeaderName( method ),
                    ArgumentException(),
                    BL_MSG()
                        << "A request's method is empty or carries a character which is not allowed "
                        << "in a token"
                    );
            }
        };

        typedef RequestFieldsT<>                                                RequestFields;

    } // http

} // bl

#endif /* __BL_HTTP_REQUESTFIELDS_H_ */
