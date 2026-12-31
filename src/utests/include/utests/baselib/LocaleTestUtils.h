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

#ifndef __UTEST_LOCALETESTUTILS_H_
#define __UTEST_LOCALETESTUTILS_H_

#include <baselib/core/BaseIncludes.h>

#include <locale>
#include <string>
#include <vector>

/*
 * Locales which are wrong on purpose, and the guard which installs one as the process's global
 * locale, for the cases which hold that the text of a protocol never goes through a locale. They were
 * written for str::ascii and for http::SimpleHttpResponseRules (utf_baselib_utils), and live here
 * because several modules need them
 */

namespace utest
{
    namespace ascii
    {
        /**
         * @brief A std::ctype facet which is wrong on purpose, the way the codec's and the URI
         * parser's cases build theirs (utf_baselib_httpclient/TestHttp1Codec.h,
         * utf_baselib2/TestUri.h)
         *
         * ',' is classified as whitespace, which a trim through std::locale( ) then strips, and
         * 'I' lowers to a dotless i, which is what a Turkish locale really does. ',' is chosen
         * over an obs-text octet because libc++ short-circuits ctype< char >::is( ... ) to false
         * for every non-ASCII octet, so only an ASCII octet is reachable through the table on
         * both standard libraries
         */

        class HostileCtype FINAL : public std::ctype< char >
        {
        public:

            enum : unsigned char
            {
                g_spaceChar         = static_cast< unsigned char >( ',' ),
                g_dotlessI          = 0xFDU,
            };

            HostileCtype()
                :
                std::ctype< char >( hostileTable(), false /* del */, 0U /* refs */ )
            {
            }

        protected:

            char do_tolower( char ch ) const OVERRIDE
            {
                return 'I' == ch ?
                    static_cast< char >( g_dotlessI ) : std::ctype< char >::do_tolower( ch );
            }

            const char* do_tolower( char* low, const char* high ) const OVERRIDE
            {
                for( ; low != high; ++low )
                {
                    *low = do_tolower( *low );
                }

                return high;
            }

        private:

            static const mask* hostileTable()
            {
                static std::vector< mask > g_table = makeTable();

                return &g_table[ 0 ];
            }

            static std::vector< mask > makeTable()
            {
                std::vector< mask > table( classic_table(), classic_table() + table_size );

                table[ g_spaceChar ] =
                    static_cast< mask >( table[ g_spaceChar ] | std::ctype_base::space );

                return table;
            }
        };

        inline std::locale hostileLocale()
        {
            return std::locale( std::locale::classic(), new HostileCtype() );
        }

        /**
         * @brief Installs a global locale for the life of the object and puts the old one back
         *
         * std::locale::global is process-wide, so the window it is installed for is kept as small
         * as it can be and nothing inside it formats anything
         */

        class GlobalLocaleGuard FINAL
        {
            BL_NO_COPY_OR_MOVE( GlobalLocaleGuard )

        public:

            explicit GlobalLocaleGuard( const std::locale& installed )
                :
                m_saved( std::locale::global( installed ) )
            {
            }

            ~GlobalLocaleGuard() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                std::locale::global( m_saved );

                BL_NOEXCEPT_END()
            }

        private:

            const std::locale                                                   m_saved;
        };

    } // ascii

    namespace responserules
    {
        /**
         * @brief A std::numpunct facet which groups digits in threes with ',', as an en_US locale
         * does, so that a lexical_cast to an integer reads "1,000" as 1000 - or with another
         * separator, such as the ' ' of a French one, or in twos, as unm_US does
         */

        class GroupingNumpunct FINAL : public std::numpunct< char >
        {
        public:

            explicit GroupingNumpunct(
                SAA_in_opt      const char                                      separator = ',',
                SAA_in_opt      const char                                      groupSize = 3
                )
                :
                m_separator( separator ),
                m_groupSize( groupSize )
            {
            }

        protected:

            char do_thousands_sep() const OVERRIDE
            {
                return m_separator;
            }

            std::string do_grouping() const OVERRIDE
            {
                return std::string( 1U, m_groupSize );
            }

        private:

            const char                                                          m_separator;
            const char                                                          m_groupSize;
        };

        inline std::locale groupingLocale(
            SAA_in_opt      const char                                          separator = ',',
            SAA_in_opt      const char                                          groupSize = 3
            )
        {
            return std::locale( std::locale::classic(), new GroupingNumpunct( separator, groupSize ) );
        }

    } // responserules

} // utest

#endif /* __UTEST_LOCALETESTUTILS_H_ */
