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

#ifndef __BL_HTTPSERVER_DETAIL_PARSERHELPERS_H_
#define __BL_HTTPSERVER_DETAIL_PARSERHELPERS_H_

#include <baselib/http/Globals.h>

#include <baselib/core/StringUtils.h>
#include <baselib/core/Uri.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace bl
{
    namespace httpserver
    {
        namespace detail
        {
            enum HttpParserResult : std::size_t
            {
                PARSING_ERROR,
                PARSED,
                MORE_DATA_REQUIRED
            };

            typedef std::pair< HttpParserResult, std::exception_ptr >               ServerResult;

            /**
             * @brief class Context
             */

            template
            <
                typename E = void
            >
            class ContextT
            {
            public:

                std::string                                                         m_method;
                std::string                                                         m_uri;
                http::HeadersMap                                                    m_headers;
                std::string                                                         m_body;

                std::string                                                         m_buffer;

                /*
                 * Whether the request says HTTP/1.1, which has to name its host
                 */

                bool                                                                m_isHttp11;

                bool                                                                m_headersParsed;
                bool                                                                m_parsed;

                std::size_t                                                         m_bodyBeginPos;
                std::size_t                                                         m_expectedBodyLength;
                std::size_t                                                         m_maxRequestLength;

                ContextT()
                    :
                    m_isHttp11( false ),
                    m_headersParsed( false ),
                    m_parsed( false ),
                    m_bodyBeginPos( 0U ),
                    m_expectedBodyLength( 0U ),
                    m_maxRequestLength( 0U )
                {
                }
            };

            typedef ContextT<> Context;

            /**
             * @brief class ParserHelpers
             *
             * A refusal says what is wrong and does not show the text, which goes back to the client and into the
             * log: a line which could not be read can hold a credential, and an octet above 127 in it would make the
             * error document, which is JSON, unreadable. A header's name is shown once it has passed as a token
             */

            template
            <
                typename E = void
            >
            class ParserHelpersT
            {
                BL_DECLARE_STATIC( ParserHelpersT )

            public:

                typedef http::Parameters::HttpHeader                                HttpHeader;

                enum : std::size_t
                {
                    /*
                     * The maximum length of the request URI; the request line as a whole is
                     * already bounded by the maximum headers size of the parser
                     */

                    MAX_URI_SIZE = 8192U,
                };

                static auto serverError( SAA_in const MessageBuffer& message ) -> ServerResult
                {
                    return std::make_pair(
                        HttpParserResult::PARSING_ERROR,
                        std::make_exception_ptr(
                            BL_MAKE_USER_FRIENDLY(
                                BL_EXCEPTION(
                                    HttpServerException(),
                                    message.text()
                                    )
                                )
                            )
                        );
                }

                static auto serverResult( SAA_in const HttpParserResult resultCode ) -> ServerResult
                {
                    if( resultCode == HttpParserResult::PARSING_ERROR )
                    {
                        return serverError(
                            BL_MSG()
                                << "Unknown server error"
                            );
                    }

                    return std::make_pair( resultCode, nullptr );
                }

                static bool isChar( SAA_in const int ch ) NOEXCEPT
                {
                    return ch >= 0 && ch <= 127;
                }

                static bool isCtl( SAA_in const int ch ) NOEXCEPT
                {
                    return ( ch >= 0 && ch <= 31 ) || ( ch == 127 );
                }

                static bool isTSpecial( SAA_in const int ch ) NOEXCEPT
                {
                    switch( ch )
                    {
                        case '(':
                        case ')':
                        case '<':
                        case '>':
                        case '@':
                        case ',':
                        case ';':
                        case ':':
                        case '\\':
                        case '"':
                        case '/':
                        case '[':
                        case ']':
                        case '?':
                        case '=':
                        case '{':
                        case '}':
                        case ' ':
                        case '\t':
                            return true;

                        default:
                            return false;
                    }
                }

                /**
                 * @brief Checks that a header value contains no CTL characters
                 *
                 * HTAB is the only control character which is allowed in a field value
                 * (RFC 9110 5.5); an embedded CR or LF would make the message ambiguous for
                 * any intermediary which is more lenient than we are
                 *
                 * It judges what this server sends, and allows ASCII alone. For what it
                 * receives see isValidReceivedValue( )
                 */

                static bool isValidValue( SAA_in const std::string& value ) NOEXCEPT
                {
                    for( const auto ch : value )
                    {
                        if( '\t' == ch )
                        {
                            continue;
                        }

                        if( ! isChar( ch ) || isCtl( ch ) )
                        {
                            return false;
                        }
                    }

                    return true;
                }

                /**
                 * @brief The same for the value of a header which was received
                 *
                 * An octet above 127 has no meaning of its own there, and a recipient treats it as
                 * opaque data (RFC 9110 5.5)
                 */

                static bool isValidReceivedValue( SAA_in const std::string& value ) NOEXCEPT
                {
                    for( const auto ch : value )
                    {
                        if( '\t' != ch && isCtl( static_cast< unsigned char >( ch ) ) )
                        {
                            return false;
                        }
                    }

                    return true;
                }

                /**
                 * @brief Checks the characters of a request target: visible ASCII alone
                 */

                static bool isValidTarget( SAA_in const std::string& target ) NOEXCEPT
                {
                    for( const auto ch : target )
                    {
                        const auto octet = static_cast< unsigned char >( ch );

                        if( octet <= 0x20U || octet >= 0x7FU )
                        {
                            return false;
                        }
                    }

                    return true;
                }

                /**
                 * @brief Checks the value of a Host header: empty, or a host with or without a port
                 * (RFC 9112 3.2)
                 */

                static bool isValidHost( SAA_in const std::string& value )
                {
                    if( value.empty() )
                    {
                        return true;
                    }

                    net::Uri uri;

                    return
                        net::Uri::tryParse( "http://" + value, uri ) &&
                        ! uri.host().empty() &&
                        ! uri.hasUserInfo() &&
                        uri.path().empty() &&
                        ! uri.hasQuery() &&
                        ! uri.hasFragment();
                }

                /**
                 * @brief Whether a request may have only one header of this name, which is in lower case
                 *
                 * These are the fields of RFC 9110 which a request can carry and which hold one value,
                 * whether this server reads them or not, with origin (RFC 6454) and transfer-encoding.
                 * Two of them can disagree, and then somebody in front of the server may have gone by
                 * the other one
                 */

                static bool isSingleValued( SAA_in const std::string& name )
                {
                    static const char* const names[] =
                    {
                        "authorization",
                        "content-length",
                        "content-location",
                        "content-range",
                        "content-type",
                        "date",
                        "etag",
                        "from",
                        "host",
                        "if-modified-since",
                        "if-range",
                        "if-unmodified-since",
                        "last-modified",
                        "max-forwards",
                        "origin",
                        "proxy-authorization",
                        "range",
                        "referer",
                        "transfer-encoding",
                        "user-agent",
                    };

                    for( const auto* const single : names )
                    {
                        if( name == single )
                        {
                            return true;
                        }
                    }

                    return false;
                }

                static bool isValidName( SAA_in const std::string& name ) NOEXCEPT
                {
                    if( name.empty() )
                    {
                        return false;
                    }

                    for( const auto ch : name )
                    {
                        if( ! isChar( ch ) || isCtl( ch ) || isTSpecial( ch ) )
                        {
                            return false;
                        }
                    }

                    return true;
                }

                static auto parseMethodURIVersion(
                    SAA_in      const std::string&                                  input,
                    SAA_inout   Context&                                            context
                    )
                    -> ServerResult
                {
                    std::vector< std::string > elements;

                    str::split( elements, input, str::is_equal_to( HttpHeader::g_space ) );

                    if(
                        elements.size() != 3U   ||
                        elements[ 0 ].empty()   ||
                        elements[ 1 ].empty()   ||
                        elements[ 2 ].empty()
                        )
                    {
                        return serverError(
                            BL_MSG()
                                << "Invalid start line"
                            );
                    }

                    if( ! isValidName( elements[ 0 ] ) )
                    {
                        return serverError(
                            BL_MSG()
                                << "Invalid characters in the method name"
                            );
                    }

                    context.m_method = std::move( elements[ 0 ] );

                    if( elements[ 1 ].size() > MAX_URI_SIZE )
                    {
                        return serverError(
                            BL_MSG()
                                << "The request URI is longer than the maximum of "
                                << static_cast< std::size_t >( MAX_URI_SIZE )
                                << " characters"
                            );
                    }

                    if( ! isValidTarget( elements[ 1 ] ) )
                    {
                        return serverError(
                            BL_MSG()
                                << "Invalid characters in the request URI"
                            );
                    }

                    context.m_uri = std::move( elements[ 1 ] );

                    if(
                        elements[ 2 ] != HttpHeader::g_httpVersion1_1 &&
                        elements[ 2 ] != HttpHeader::g_httpVersion1_0
                        )
                    {
                        return serverError(
                            BL_MSG()
                                << "Unsupported protocol version. Supported are "
                                << bl::str::quoteString(HttpHeader::g_httpVersion1_0)
                                << " and "
                                << bl::str::quoteString(HttpHeader::g_httpVersion1_1)
                            );
                    }

                    context.m_isHttp11 = elements[ 2 ] == HttpHeader::g_httpVersion1_1;

                    return serverResult( HttpParserResult::PARSED );
                }

                /**
                 * @brief Reads one header line into the context. Nothing of it goes through a locale
                 */

                static auto parseHeader(
                    SAA_in      const::std::string&                                 input,
                    SAA_inout   Context&                                            context
                    )
                    -> ServerResult
                {
                    const auto pos = input.find( HttpHeader::g_nameSeparator );

                    if( pos == std::string::npos )
                    {
                        return serverError(
                            BL_MSG()
                                << "Invalid header: it has no colon"
                            );
                    }

                    auto name = input.substr( 0, pos );

                    if( name.empty() )
                    {
                        return serverError(
                            BL_MSG()
                                << "Empty header name"
                            );
                    }

                    /*
                     * No white space is allowed between the header name and the colon, nor
                     * before the name itself (RFC 9112 5.1 requires a request with such a
                     * header to be rejected as it is a request smuggling vector)
                     */

                    if( str::ascii::is_ws( name.front() ) || str::ascii::is_ws( name.back() ) )
                    {
                        return serverError(
                            BL_MSG()
                                << "White space in a header name"
                            );
                    }

                    if( ! isValidName( name ) )
                    {
                        return serverError(
                            BL_MSG()
                                << "Invalid characters in a header name"
                            );
                    }

                    /*
                     * The header names are normalized to lower case, so a header which is
                     * sent twice in a different case can't end up as two distinct entries
                     * (which for Content-Length would make the framing of the request depend
                     * on the iteration order of the map)
                     */

                    name = str::ascii::to_lower_copy( name );

                    /*
                     * Around a value there may be spaces and tabs, and an empty value is legal
                     * (RFC 9110 5.5)
                     */

                    auto value = str::ascii::trim_ws_copy( input.substr( pos + 1 ) );

                    if( ! isValidReceivedValue( value ) )
                    {
                        return serverError(
                            BL_MSG()
                                << "Invalid characters in the value of header '"
                                << name
                                << "'"
                            );
                    }

                    const auto known = context.m_headers.find( name );

                    if( known == context.m_headers.end() )
                    {
                        context.m_headers.emplace( std::move( name ), std::move( value ) );

                        return serverResult( HttpParserResult::PARSED );
                    }

                    if( isSingleValued( name ) )
                    {
                        return serverError(
                            BL_MSG()
                                << "Duplicate header name: '"
                                << name
                                << "'"
                            );
                    }

                    /*
                     * The other names hold lists, and several lines of one name are one list in their
                     * order (RFC 9110 5.3). Cookies have a separator of their own (RFC 6265 4.2.1). An
                     * empty value adds nothing
                     */

                    if( ! value.empty() )
                    {
                        auto& joined = known -> second;

                        if( ! joined.empty() )
                        {
                            joined += "cookie" == name ? "; " : ", ";
                        }

                        joined += value;
                    }

                    return serverResult( HttpParserResult::PARSED );
                }
            };

            typedef ParserHelpersT<> ParserHelpers;

        } // detail

    } // httpserver

} // bl

#endif /*__BL_HTTPSERVER_DETAIL_PARSERHELPERS_H_ */
