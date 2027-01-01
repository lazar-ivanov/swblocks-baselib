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

#ifndef __BL_HTTP_TRAILERFIELDS_H_
#define __BL_HTTP_TRAILERFIELDS_H_

#include <baselib/http/HeaderList.h>

#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>

namespace bl
{
    namespace http
    {
        /**
         * @brief class TrailerFieldsT - which fields a trailer section may not carry, for both protocols.
         * The HTTP/1.1 codec refuses a response which has one there. The HTTP/2 engine leaves it out,
         * unless it is one which makes the message malformed
         */

        template
        <
            typename E = void
        >
        class TrailerFieldsT
        {
            BL_DECLARE_STATIC( TrailerFieldsT )

        public:

            /**
             * @brief RFC 9110 section 6.5.1 - what a trailer section may not carry
             */

            static bool isForbiddenTrailerField( SAA_in const std::string& name ) NOEXCEPT
            {
                static const char* g_forbidden[] =
                {
                    /*
                     * Message framing
                     */

                    "transfer-encoding", "content-length", "host",

                    /*
                     * Routing and authentication
                     */

                    "location", "authorization", "proxy-authorization", "www-authenticate",
                    "proxy-authenticate", "set-cookie", "cookie",

                    /*
                     * Request modifiers and response control data
                     */

                    "cache-control", "expect", "max-forwards", "pragma", "range", "te",
                    "age", "expires", "date", "retry-after", "vary",

                    /*
                     * Payload processing
                     */

                    "content-encoding", "content-type", "content-range", "trailer",
                };

                for( std::size_t i = 0U; i < ( sizeof( g_forbidden ) / sizeof( g_forbidden[ 0 ] ) ); ++i )
                {
                    if( http::HeaderList::equalsIgnoreCase( name, g_forbidden[ i ] ) )
                    {
                        return true;
                    }
                }

                return false;
            }
        };

        typedef TrailerFieldsT<> TrailerFields;

    } // http

} // bl

#endif /* __BL_HTTP_TRAILERFIELDS_H_ */
