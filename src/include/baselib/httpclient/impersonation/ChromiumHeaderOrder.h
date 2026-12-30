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

/*
 * The function rapidhash( ) below is after Chromium's copy of rapidhash, third_party/rapidhash/rapidhash.h of its
 * release 150.0.7871.127, whose notice follows
 *
 * rapidhash - Very fast, high quality, platform-independent hashing algorithm.
 * Copyright (C) 2024 Nicolas De Carli
 *
 * Based on 'wyhash', by Wang Yi <godspeed_china@yeah.net>
 *
 * BSD 2-Clause License (https://www.opensource.org/licenses/bsd-license.php)
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met:
 *
 *    * Redistributions of source code must retain the above copyright
 *      notice, this list of conditions and the following disclaimer.
 *    * Redistributions in binary form must reproduce the above
 *      copyright notice, this list of conditions and the following disclaimer
 *      in the documentation and/or other materials provided with the
 *      distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 * You can contact the author at:
 *   - rapidhash source repository: https://github.com/Nicoshev/rapidhash
 */

#ifndef __BL_HTTPCLIENT_IMPERSONATION_CHROMIUMHEADERORDER_H_
#define __BL_HTTPCLIENT_IMPERSONATION_CHROMIUMHEADERORDER_H_

#include <baselib/core/StringUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace bl
{
    namespace httpclient
    {
        namespace impersonation
        {
            /**
             * @brief class ChromiumHeaderOrderT - the order in which Chromium sends the first fields of a fetch
             *
             * Chromium keeps them in a hash table while it makes the request: the page's own fields and four of the
             * browser's. They go out in the order of the table's buckets, which looks like no order at all, and which
             * another field of the page can change. So it is worked out here for each request, as the table does it
             * (blink/platform/network/http_header_map.h and the containers behind it)
             */

            template
            <
                typename E = void
            >
            class ChromiumHeaderOrderT
            {
                BL_DECLARE_STATIC( ChromiumHeaderOrderT )

            public:

                /**
                 * @brief The names in lower case, in the order in which the table gives them back
                 *
                 * @param callerNames the page's own, in any order and any case, each of them once. The table gets them
                 * first, sorted without case
                 * @param mapNames the browser's own, in the order in which it puts them in. One which the page has
                 * given already stays where it is
                 */

                static auto order(
                    SAA_in          const std::vector< std::string >&           callerNames,
                    SAA_in          const std::vector< std::string >&           mapNames
                    )
                    -> std::vector< std::string >
                {
                    std::vector< std::string > names;

                    for( const auto& name : callerNames )
                    {
                        names.push_back( str::ascii::to_lower_copy( name ) );
                    }

                    std::sort( names.begin(), names.end() );

                    for( const auto& name : mapNames )
                    {
                        const auto lowered = str::ascii::to_lower_copy( name );

                        if( names.end() == std::find( names.begin(), names.end(), lowered ) )
                        {
                            names.push_back( lowered );
                        }
                    }

                    table_t table( static_cast< std::size_t >( INITIAL_TABLE_SIZE ) );

                    std::size_t count = 0U;

                    for( const auto& name : names )
                    {
                        insert( table, name );

                        ++count;

                        if( count * 2U >= table.size() )
                        {
                            table_t larger( table.size() * 2U );

                            for( const auto& held : table )
                            {
                                if( ! held.empty() )
                                {
                                    insert( larger, held );
                                }
                            }

                            table.swap( larger );
                        }
                    }

                    names.clear();

                    for( const auto& held : table )
                    {
                        if( ! held.empty() )
                        {
                            names.push_back( held );
                        }
                    }

                    return names;
                }

                /**
                 * @brief The hash of a name in lower case, which the table finds its bucket by: 24 bits of the
                 * rapidhash of its UTF-16 text, and never zero
                 */

                static std::uint32_t hashOf( SAA_in const std::string& name )
                {
                    std::vector< std::uint8_t > text;

                    text.reserve( name.size() * 2U );

                    for( const auto ch : name )
                    {
                        text.push_back( static_cast< std::uint8_t >( ch ) );
                        text.push_back( 0U );
                    }

                    const auto hash = static_cast< std::uint32_t >( rapidhash( text ) & 0xFFFFFFU );

                    return hash ? hash : 0x800000U;
                }

            private:

                /**
                 * @brief One name for each bucket. An empty one is free, since no field has an empty name
                 */

                typedef std::vector< std::string >                              table_t;

                enum : std::size_t
                {
                    INITIAL_TABLE_SIZE                          = 8U,
                };

                enum : std::uint64_t
                {
                    SEED                                        = 0xbdd89aa982704029ULL,
                    SECRET_0                                    = 0x2d358dccaa6c78a5ULL,
                    SECRET_1                                    = 0x8bb84b93962eacc9ULL,
                    SECRET_2                                    = 0x4b33a62ed433d4a3ULL,
                };

                static void insert(
                    SAA_inout       table_t&                                    table,
                    SAA_in          const std::string&                          name
                    )
                {
                    const auto mask = table.size() - 1U;

                    auto bucket = static_cast< std::size_t >( hashOf( name ) ) & mask;

                    for( std::size_t step = 1U; ! table[ bucket ].empty(); ++step )
                    {
                        bucket = ( bucket + step ) & mask;
                    }

                    table[ bucket ] = name;
                }

                /**
                 * @brief The low and the high half of a product of 128 bits. MSVC has no type for one
                 */

                static auto multiply( SAA_in const std::uint64_t a, SAA_in const std::uint64_t b )
                    -> std::pair< std::uint64_t, std::uint64_t >
                {
                    const std::uint64_t lowMask = 0xFFFFFFFFULL;

                    const auto lowLow = ( a & lowMask ) * ( b & lowMask );
                    const auto lowHigh = ( a & lowMask ) * ( b >> 32 );
                    const auto highLow = ( a >> 32 ) * ( b & lowMask );
                    const auto highHigh = ( a >> 32 ) * ( b >> 32 );

                    const auto middle = ( lowLow >> 32 ) + ( lowHigh & lowMask ) + ( highLow & lowMask );

                    return std::make_pair(
                        ( middle << 32 ) | ( lowLow & lowMask ),
                        highHigh + ( lowHigh >> 32 ) + ( highLow >> 32 ) + ( middle >> 32 )
                        );
                }

                /**
                 * @brief The product of two numbers with its halves put over one another
                 */

                static std::uint64_t mix( SAA_in const std::uint64_t a, SAA_in const std::uint64_t b )
                {
                    const auto product = multiply( a, b );

                    return product.first ^ product.second;
                }

                typedef std::vector< std::uint8_t >                             text_t;

                /**
                 * @brief A number of this many octets, the lowest one first
                 */

                static std::uint64_t read(
                    SAA_in          const text_t&                               text,
                    SAA_in          const std::size_t                           pos,
                    SAA_in          const std::size_t                           size = 8U
                    )
                {
                    std::uint64_t result = 0U;

                    for( std::size_t i = size; i > 0U; --i )
                    {
                        result = ( result << 8 ) | text[ pos + i - 1U ];
                    }

                    return result;
                }

                /**
                 * @brief The hash of a text with an even number of octets, which a UTF-16 text always has
                 */

                static std::uint64_t rapidhash( SAA_in const text_t& text )
                {
                    const auto size = text.size();

                    std::uint64_t seed = SEED;

                    seed ^= mix( seed ^ SECRET_0, SECRET_1 ) ^ size;

                    std::uint64_t a = 0U;
                    std::uint64_t b = 0U;

                    if( size <= 16U )
                    {
                        if( size >= 4U )
                        {
                            /*
                             * The first and the last 32 bits, and from 8 octets on the ones behind and before them
                             */

                            const auto last = size - 4U;
                            const std::size_t delta = size >= 8U ? 4U : 0U;

                            a = ( read( text, 0U, 4U ) << 32 ) | read( text, last, 4U );
                            b = ( read( text, delta, 4U ) << 32 ) | read( text, last - delta, 4U );
                        }
                        else if( size > 0U )
                        {
                            /*
                             * The one unit there is, as Chromium reads a text of one character
                             */

                            a = read( text, 0U, size );
                        }
                    }
                    else
                    {
                        std::size_t left = size;
                        std::size_t pos = 0U;

                        if( left > 48U )
                        {
                            auto see1 = seed;
                            auto see2 = seed;

                            do
                            {
                                seed = mix( read( text, pos ) ^ SECRET_0, read( text, pos + 8U ) ^ seed );
                                see1 = mix( read( text, pos + 16U ) ^ SECRET_1, read( text, pos + 24U ) ^ see1 );
                                see2 = mix( read( text, pos + 32U ) ^ SECRET_2, read( text, pos + 40U ) ^ see2 );

                                pos += 48U;
                                left -= 48U;
                            }
                            while( left >= 48U );

                            seed ^= see1 ^ see2;
                        }

                        if( left > 16U )
                        {
                            seed = mix( read( text, pos ) ^ SECRET_2, read( text, pos + 8U ) ^ seed ^ SECRET_1 );

                            if( left > 32U )
                            {
                                seed = mix( read( text, pos + 16U ) ^ SECRET_2, read( text, pos + 24U ) ^ seed );
                            }
                        }

                        /*
                         * The last 16 octets, which can begin ahead of what is left
                         */

                        a = read( text, size - 16U );
                        b = read( text, size - 8U );
                    }

                    a ^= SECRET_1;
                    b ^= seed;

                    const auto product = multiply( a, b );

                    return mix( product.first ^ SECRET_0 ^ size, product.second ^ SECRET_1 );
                }
            };

            typedef ChromiumHeaderOrderT<>                                      ChromiumHeaderOrder;

        } // impersonation

    } // httpclient

} // bl

#endif /* __BL_HTTPCLIENT_IMPERSONATION_CHROMIUMHEADERORDER_H_ */
