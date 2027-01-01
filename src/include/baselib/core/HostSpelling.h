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

#ifndef __BL_HOSTSPELLING_H_
#define __BL_HOSTSPELLING_H_

#include <baselib/core/BaseIncludes.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

namespace bl
{
    namespace net
    {
        /**
         * @brief How a host is spelled which is made of numbers alone, and which is therefore an IPv4
         * address or nothing: no top-level domain is made of digits (RFC 3696 section 2)
         */

        enum class IPv4Spelling : std::uint8_t
        {
            /*
             * It is not made of numbers alone: a name, an IPv6 address, or no host at all
             */

            None,

            /*
             * Four decimal numbers up to 255, with no zero ahead of any of them and no dot at the end
             */

            Plain,

            /*
             * Every other one, such as 127.1, 0x7f000001, 010.0.0.1 or 10.0.0.1. with a dot at the end.
             * The C library's resolver reads most of these as an address and hands the others to the DNS,
             * and not every reader takes the same one for the same address
             */

            Unusual,
        };

        namespace detail
        {
            /**
             * @brief class HostSpellingT - the parts of ipv4SpellingOf( )
             */

            template
            <
                typename E = void
            >
            class HostSpellingT
            {
                BL_DECLARE_STATIC( HostSpellingT )

                static bool isDigit( SAA_in const char ch ) NOEXCEPT
                {
                    return ch >= '0' && ch <= '9';
                }

                static bool isHexDigit( SAA_in const char ch ) NOEXCEPT
                {
                    return isDigit( ch ) || ( ch >= 'a' && ch <= 'f' ) || ( ch >= 'A' && ch <= 'F' );
                }

            public:

                /**
                 * @brief Decimal digits, or 0x with hexadecimal digits behind it
                 */

                static bool isNumber( SAA_in const char* begin, SAA_in const char* end ) NOEXCEPT
                {
                    const auto size = end - begin;

                    if( size > 2 && '0' == begin[ 0 ] && ( 'x' == begin[ 1 ] || 'X' == begin[ 1 ] ) )
                    {
                        return std::all_of( begin + 2, end, &isHexDigit );
                    }

                    return size > 0 && std::all_of( begin, end, &isDigit );
                }

                /**
                 * @brief A number, as isNumber( ) has it, which is written as an octet of an address usually is
                 */

                static bool isPlainOctet( SAA_in const char* begin, SAA_in const char* end ) NOEXCEPT
                {
                    const auto size = end - begin;

                    if( size > 3 || ! std::all_of( begin, end, &isDigit ) || ( size > 1 && '0' == *begin ) )
                    {
                        return false;
                    }

                    unsigned value = 0U;

                    for( ; begin != end; ++begin )
                    {
                        value = 10U * value + static_cast< unsigned >( *begin - '0' );
                    }

                    return value <= 255U;
                }
            };

            typedef HostSpellingT<> HostSpelling;

        } // detail

        /**
         * @brief Which of the three a host is. Pure, and without an allocation
         */

        inline auto ipv4SpellingOf( SAA_in const char* begin, SAA_in const char* end ) NOEXCEPT -> IPv4Spelling
        {
            bool isPlain = true;

            if( begin != end && '.' == *( end - 1 ) )
            {
                /*
                 * One dot at the end is that of a name which is written in full
                 */

                --end;

                isPlain = false;
            }

            std::size_t numbers = 0U;

            for( ;; )
            {
                const auto labelEnd = std::find( begin, end, '.' );

                if( ! detail::HostSpelling::isNumber( begin, labelEnd ) )
                {
                    return IPv4Spelling::None;
                }

                isPlain = isPlain && detail::HostSpelling::isPlainOctet( begin, labelEnd );

                ++numbers;

                if( labelEnd == end )
                {
                    break;
                }

                begin = labelEnd + 1;
            }

            return isPlain && 4U == numbers ? IPv4Spelling::Plain : IPv4Spelling::Unusual;
        }

        inline bool isUnusualIPv4Spelling( SAA_in const std::string& host ) NOEXCEPT
        {
            return IPv4Spelling::Unusual == ipv4SpellingOf( host.data(), host.data() + host.size() );
        }

        /**
         * @brief Whether a host can only be an address, and so is no DNS name: it is made of numbers alone, or
         * it has a colon, which every IPv6 address has and no name does
         */

        inline bool isAddressLiteral( SAA_in const std::string& host ) NOEXCEPT
        {
            return
                std::string::npos != host.find( ':' ) ||
                IPv4Spelling::None != ipv4SpellingOf( host.data(), host.data() + host.size() );
        }

    } // net

} // bl

#endif /* __BL_HOSTSPELLING_H_ */
