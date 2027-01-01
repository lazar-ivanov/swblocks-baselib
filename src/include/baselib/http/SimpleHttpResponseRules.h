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

#ifndef __BL_HTTP_SIMPLEHTTPRESPONSERULES_H_
#define __BL_HTTP_SIMPLEHTTPRESPONSERULES_H_

#include <baselib/http/Globals.h>

#include <baselib/core/Logging.h>
#include <baselib/core/StringUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <limits>
#include <string>

namespace bl
{
    namespace http
    {
        /**
         * @brief class SimpleHttpResponseRules - how SimpleHttpTask reads a response: its header
         * fields into a map, its Content-Length, its charset and its body, and the redirect URL
         * of a 3xx's body
         *
         * Five of them are shared with the compatibility facade (notes/plans/issues/l8-s8-1-
         * compatibility-facade-design.md 3.3.4, 3.5 and 3.8) - contentCharset( ), decodeContent( ),
         * foldField( ), foldCookies( ) and redirectUrlOfBody( ) - so that the facade's getters keep
         * the old task's meaning by the same code rather than a copy of it. splitFieldLine( ) is the
         * old task's alone, and the HTTP server's parser asks tryParseContentLength( ) as well: the
         * two sit here because the locale fix rewrote them, so that its cases test them directly
         *
         * NONE OF THEM READS std::locale( ). Text a protocol defines folds and trims as a property
         * of the text and not of a global an embedder may install
         * (notes/plans/issues/simplehttptask-locale-dependent-framing-record.md). Under the classic
         * locale each answers what the old task's locale-dependent calls answered:
         *  - a field line is trimmed of the classic locale's six whitespace characters, its CR
         *    included, which is what boost::trim did there;
         *  - a name is lowercased, and a charset uppercased, in ASCII, which is what the classic
         *    locale does to every octet;
         *  - a Content-Length is ASCII digits alone, which is what a lexical_cast to std::size_t
         *    accepts there once a sign has been refused
         *
         * The two regexes are static and take their locale when they are constructed, before
         * main( ), so a locale installed later does not reach them (the S8.1 note's R3-2)
         */

        template
        <
            typename E = void
        >
        class SimpleHttpResponseRulesT FINAL
        {
            BL_DECLARE_STATIC( SimpleHttpResponseRulesT )

        public:

            static const str::regex                                             g_hrefRegex;
            static const str::regex                                             g_charsetRegex;

            /**
             * @brief One of the classic locale's whitespace characters: SP, HTAB, LF, VT, FF and CR
             */

            static bool isClassicSpace( SAA_in const char ch ) NOEXCEPT
            {
                return
                    ' ' == ch || '\t' == ch || '\n' == ch || '\v' == ch || '\f' == ch || '\r' == ch;
            }

            static std::string trimClassicSpaceCopy( SAA_in const std::string& text )
            {
                std::size_t begin = 0U;
                std::size_t end = text.size();

                while( begin < end && isClassicSpace( text[ begin ] ) )
                {
                    ++begin;
                }

                while( end > begin && isClassicSpace( text[ end - 1U ] ) )
                {
                    --end;
                }

                return text.substr( begin, end - begin );
            }

            /**
             * @brief 'a' to 'z' become 'A' to 'Z', and every other octet is returned as it is
             */

            static std::string toUpperAsciiCopy( SAA_in const std::string& text )
            {
                std::string result( text );

                for( std::size_t i = 0U; i < result.size(); ++i )
                {
                    const auto octet = static_cast< unsigned char >( result[ i ] );

                    if( octet >= 'a' && octet <= 'z' )
                    {
                        result[ i ] = static_cast< char >( octet - 'a' + 'A' );
                    }
                }

                return result;
            }

            /**
             * @brief One line of a response head as the old task reads it, its line end included:
             * the name and the value either side of the first ':', each trimmed
             *
             * @returns false for a line with no ':', or with nothing before it, which the old task
             * skips
             */

            static bool splitFieldLine(
                SAA_in          const std::string&                              line,
                SAA_out         std::string&                                    name,
                SAA_out         std::string&                                    value
                )
            {
                const auto pos = line.find( HttpHeader::g_nameSeparator );

                if( std::string::npos == pos || 0U == pos )
                {
                    return false;
                }

                name = trimClassicSpaceCopy( line.substr( 0U, pos ) );
                value = trimClassicSpaceCopy( line.substr( pos + 1U ) );

                return true;
            }

            /**
             * @brief Folds one field into the map as the old task does: the name lowercased and the
             * first of a name kept; but a Set-Cookie value, followed by the cookie separator, is
             * appended to 'cookies' instead, which foldCookies( ) then enters as one entry
             */

            static void foldField(
                SAA_in          const std::string&                              name,
                SAA_in          std::string                                     value,
                SAA_inout       HeadersMap&                                     headers,
                SAA_inout       std::string&                                    cookies
                )
            {
                auto lowerName = str::ascii::to_lower_copy( name );

                if( str::ascii::to_lower_copy( HttpHeader::g_setCookie ) == lowerName )
                {
                    cookies += value;
                    cookies += HttpHeader::g_cookieSeparator;

                    return;
                }

                headers.emplace( std::move( lowerName ), std::move( value ) );
            }

            /**
             * @brief Enters the gathered Set-Cookie values as the map's one "cookie" entry, as the
             * old task does - and nothing when there were none
             */

            static void foldCookies(
                SAA_in          std::string                                     cookies,
                SAA_inout       HeadersMap&                                     headers
                )
            {
                if( ! cookies.empty() )
                {
                    headers.emplace( str::ascii::to_lower_copy( HttpHeader::g_cookie ), std::move( cookies ) );
                }
            }

            /**
             * @brief A Content-Length value: one or more ASCII digits, and no more than a
             * std::size_t holds
             *
             * @returns false for anything else - a sign, a space, a separator a locale would group
             * digits with, or a value too large
             */

            static bool tryParseContentLength(
                SAA_in          const std::string&                              value,
                SAA_out         std::size_t&                                    length
                ) NOEXCEPT
            {
                if( value.empty() )
                {
                    return false;
                }

                std::size_t result = 0U;

                for( std::size_t i = 0U; i < value.size(); ++i )
                {
                    const auto octet = static_cast< unsigned char >( value[ i ] );

                    if( octet < '0' || octet > '9' )
                    {
                        return false;
                    }

                    const auto digit = static_cast< std::size_t >( octet - '0' );

                    if( result > ( std::numeric_limits< std::size_t >::max() - digit ) / 10U )
                    {
                        return false;
                    }

                    result = 10U * result + digit;
                }

                length = result;

                return true;
            }

            /**
             * @brief The charset=value parameter of a Content-Type field, uppercased, or an empty
             * string
             */

            static std::string contentCharset( SAA_in const std::string& contentType )
            {
                if( contentType.empty() )
                {
                    return std::string();
                }

                str::smatch results;

                if( str::regex_search( contentType, results, g_charsetRegex ) )
                {
                    const auto& expression = results[ 1 ];

                    if( expression.matched )
                    {
                        return toUpperAsciiCopy( expression.str() );
                    }
                }

                return std::string();
            }

            /**
             * @brief The body as the old task hands it on: a UTF-8 body converted to ISO-8859-1,
             * unless isExpectUtf8Content; an ISO-8859-1, LATIN-1 or WINDOWS-1252 one left as it is;
             * and one in any other charset logged and left
             *
             * @throw what the UTF-8 conversion throws, for a character ISO-8859-1 cannot hold
             */

            static std::string decodeContent(
                SAA_in          std::string                                     content,
                SAA_in          const std::string&                              charset,
                SAA_in          const bool                                      isExpectUtf8Content
                )
            {
                if( charset.empty() )
                {
                    return content;
                }

                if(
                    HttpHeader::g_iso8859_1   == charset ||
                    HttpHeader::g_latin1      == charset ||
                    HttpHeader::g_windows1252 == charset
                    )
                {
                    return content;
                }

                if( HttpHeader::g_utf8 == charset )
                {
                    /*
                     * If the charset is UTF-8 and isExpectUtf8Content is true then the content is
                     * expected to be UTF-8 and to contain non-ASCII characters, so in this case it
                     * is not converted to ISO-8859-1, since that would fail
                     */

                    if( ! isExpectUtf8Content )
                    {
#if defined( BL_NO_BOOST_LOCALE_LIB )
                        return str::utf8ToIso88591Simple( content );
#else
                        return str::from_utf( content, HttpHeader::g_iso8859_1, str::method_type::stop );
#endif
                    }

                    return content;
                }

                BL_LOG(
                    Logging::warning(),
                    BL_MSG()
                        << "Unsupported "
                        << HttpHeader::g_contentType
                        << " charset: "
                        << charset
                    );

                return content;
            }

            /**
             * @brief The URL of the first href="..." in a body, or an empty string - what the old
             * task attaches to a 3xx's exception
             */

            static std::string redirectUrlOfBody( SAA_in const std::string& body )
            {
                str::smatch results;

                if( str::regex_search( body, results, g_hrefRegex ) )
                {
                    const auto& expression = results[ 1 ];

                    if( expression.matched )
                    {
                        return expression.str();
                    }
                }

                return std::string();
            }
        };

        BL_DEFINE_STATIC_MEMBER( SimpleHttpResponseRulesT, const str::regex, g_hrefRegex )
            ( "\\bhref\\s*=\\s*[\"']([^\"']+)[\"']", str::regex::icase );

        /*
         * RFC 7231 allows the charset parameter value to be a quoted string, so the quotes are
         * excluded from the capture rather than becoming part of the charset name
         */

        BL_DEFINE_STATIC_MEMBER( SimpleHttpResponseRulesT, const str::regex, g_charsetRegex )
            ( "\\bcharset\\s*=\\s*\"?([^;\"\\s]+)\"?", str::regex::icase );

        typedef SimpleHttpResponseRulesT<> SimpleHttpResponseRules;

    } // http

} // bl

#endif /* __BL_HTTP_SIMPLEHTTPRESPONSERULES_H_ */
