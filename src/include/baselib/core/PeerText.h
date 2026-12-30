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

#ifndef __BL_PEERTEXT_H_
#define __BL_PEERTEXT_H_

#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>

namespace bl
{
    /**
     * @brief class PeerTextT - a text which came from the other side of a connection, made fit to be shown
     */

    template
    <
        typename E = void
    >
    class PeerTextT
    {
        BL_DECLARE_STATIC( PeerTextT )

    public:

        /**
         * @brief The text with a '?' for every octet which is not a printable ASCII one, cut at 'maxSize' octets
         * with "..." behind it
         *
         * So it cannot write a line of its own into a log, nor steer a terminal
         */

        static std::string printable(
            SAA_in          const std::string&                                  text,
            SAA_in          const std::size_t                                   maxSize
            )
        {
            auto result = text.substr( 0U, maxSize );

            for( auto& ch : result )
            {
                if( ch < 0x20 || ch > 0x7E )
                {
                    ch = '?';
                }
            }

            if( text.size() > maxSize )
            {
                result += "...";
            }

            return result;
        }
    };

    typedef PeerTextT<> PeerText;

} // bl

#endif /* __BL_PEERTEXT_H_ */
