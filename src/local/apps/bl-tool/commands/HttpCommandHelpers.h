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

#ifndef __BL_APPS_BL_TOOL_COMMANDS_HTTPCOMMANDHELPERS_H_
#define __BL_APPS_BL_TOOL_COMMANDS_HTTPCOMMANDHELPERS_H_

#include <baselib/http/Globals.h>

#include <baselib/core/StringUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <string>

namespace bltool
{
    namespace commands
    {
        /**
         * @brief class HttpCommandHelpers - what the two commands which make an HTTP request have in common
         */

        template
        <
            typename E = void
        >
        class HttpCommandHelpersT
        {
            BL_DECLARE_STATIC( HttpCommandHelpersT )

        public:

            typedef bl::http::HeadersMap                                        HeadersMap;

            /**
             * @brief The fields of a request: the caller's own, and what the options add to them. A name is the same
             * one in any case
             *
             * @param cookies and @param agent the value of the option, or null where it was not given. Either takes the
             * place of a field of the caller's
             * @param hasContent whether there is content. It is taken for UTF-8 text where the caller does not say
             * otherwise
             */

            static auto requestHeaders(
                SAA_in          HeadersMap                                      headers,
                SAA_in_opt      const std::string*                              cookies,
                SAA_in_opt      const std::string*                              agent,
                SAA_in          const bool                                      hasContent
                )
                -> HeadersMap
            {
                typedef bl::http::Parameters::HttpHeader                        HttpHeader;

                if( cookies )
                {
                    removeHeader( headers, HttpHeader::g_cookie );

                    headers[ HttpHeader::g_cookie ] = *cookies;
                }

                if( agent )
                {
                    removeHeader( headers, HttpHeader::g_userAgent );

                    headers[ HttpHeader::g_userAgent ] = *agent;
                }

                if( hasContent && ! hasHeader( headers, HttpHeader::g_contentType ) )
                {
                    headers[ HttpHeader::g_contentType ] = HttpHeader::g_contentTypePlainTextUtf8;
                }

                return headers;
            }

            static bool hasHeader(
                SAA_in          const HeadersMap&                               headers,
                SAA_in          const std::string&                              name
                )
            {
                for( const auto& header : headers )
                {
                    if( isSameName( header.first, name ) )
                    {
                        return true;
                    }
                }

                return false;
            }

            static void removeHeader(
                SAA_inout       HeadersMap&                                     headers,
                SAA_in          const std::string&                              name
                )
            {
                for( auto it = headers.begin(); it != headers.end(); )
                {
                    if( isSameName( it -> first, name ) )
                    {
                        it = headers.erase( it );
                    }
                    else
                    {
                        ++it;
                    }
                }
            }

        private:

            static bool isSameName(
                SAA_in          const std::string&                              lhs,
                SAA_in          const std::string&                              rhs
                )
            {
                return bl::str::ascii::to_lower_copy( lhs ) == bl::str::ascii::to_lower_copy( rhs );
            }
        };

        typedef HttpCommandHelpersT<>                                           HttpCommandHelpers;

    } // commands

} // bltool

#endif /* __BL_APPS_BL_TOOL_COMMANDS_HTTPCOMMANDHELPERS_H_ */
