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

#ifndef __UTEST_TESTSTRINGUTILSASCII_H_
#define __UTEST_TESTSTRINGUTILSASCII_H_

#include <baselib/core/StringUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <vector>

#include <utests/baselib/LocaleTestUtils.h>
#include <utests/baselib/Utf.h>

/*
 * str::ascii, core/StringUtils.h - the one ASCII fold and the one SP-and-HTAB trim every protocol
 * layer uses (notes/plans/issues/ascii-fold-consolidation-record.md). Each class which used to carry
 * a copy keeps its own cases; these pin the shared functions themselves, over every octet, and
 * under a global locale which is wrong on purpose
 */

namespace utest
{
    namespace ascii
    {
        /**
         * @brief Every octet once, 0x00 to 0xFF, in order
         */

        inline std::string allOctets()
        {
            std::string result;

            for( unsigned octet = 0U; octet < 256U; ++octet )
            {
                result.push_back( static_cast< char >( octet ) );
            }

            return result;
        }

        /**
         * @brief What the four functions answer over a fixed set of inputs, captured as text so
         * that two runs can be compared outside the window they were computed in
         */

        inline std::vector< std::string > answers()
        {
            using namespace bl;

            std::vector< std::string > result;

            result.push_back( str::ascii::to_lower_copy( std::string( "IF-MODIFIED-SINCE" ) ) );
            result.push_back( std::string( 1U, str::ascii::to_lower_copy( 'I' ) ) );
            result.push_back( str::ascii::to_lower_copy( allOctets() ) );
            result.push_back( str::ascii::trim_ws_copy( std::string( "chunked," ) ) );
            result.push_back( str::ascii::trim_ws_copy( std::string( ",\t chunked \t," ) ) );
            result.push_back( str::ascii::is_ws( ',' ) ? "ws" : "not-ws" );

            return result;
        }

    } // ascii

} // utest

/**
 * @brief The fold and the trim over every octet - nothing outside 'A' to 'Z' folds, and nothing
 * but SP and HTAB is whitespace
 */

UTF_AUTO_TEST_CASE( StringUtilsAscii_FoldAndTrimTests )
{
    using namespace bl;
    using namespace utest::ascii;

    const auto octets = allOctets();
    const auto folded = str::ascii::to_lower_copy( octets );

    UTF_REQUIRE_EQUAL( folded.size(), octets.size() );

    std::size_t foldedCount = 0U;
    std::size_t wsCount = 0U;

    for( std::size_t i = 0U; i < octets.size(); ++i )
    {
        const auto octet = static_cast< unsigned char >( octets[ i ] );

        const bool isUpper = octet >= 'A' && octet <= 'Z';

        const auto expected = isUpper ? static_cast< char >( octet - 'A' + 'a' ) : octets[ i ];

        UTF_CHECK_EQUAL( static_cast< unsigned >( octet ), i );

        UTF_CHECK( expected == str::ascii::to_lower_copy( octets[ i ] ) );
        UTF_CHECK( expected == folded[ i ] );

        if( expected != octets[ i ] )
        {
            ++foldedCount;
        }

        const bool isWs = str::ascii::is_ws( octets[ i ] );

        UTF_CHECK_EQUAL( isWs, ' ' == octets[ i ] || '\t' == octets[ i ] );

        if( isWs )
        {
            ++wsCount;
        }
    }

    UTF_CHECK_EQUAL( foldedCount, 26U );
    UTF_CHECK_EQUAL( wsCount, 2U );

    UTF_CHECK_EQUAL( str::ascii::to_lower_copy( std::string() ), std::string() );

    /*
     * The trim: SP and HTAB at either end, and nothing else - not CR, LF, VT or FF, not NBSP,
     * and not inside the text
     */

    UTF_CHECK_EQUAL( str::ascii::trim_ws_copy( std::string() ), std::string() );
    UTF_CHECK_EQUAL( str::ascii::trim_ws_copy( " \t \t" ), std::string() );
    UTF_CHECK_EQUAL( str::ascii::trim_ws_copy( " \tab c\t " ), std::string( "ab c" ) );
    UTF_CHECK_EQUAL( str::ascii::trim_ws_copy( "ab" ), std::string( "ab" ) );
    UTF_CHECK_EQUAL( str::ascii::trim_ws_copy( "\r\nab\r\n" ), std::string( "\r\nab\r\n" ) );
    UTF_CHECK_EQUAL( str::ascii::trim_ws_copy( "\x0b ab \x0c" ), std::string( "\x0b ab \x0c" ) );
    UTF_CHECK_EQUAL( str::ascii::trim_ws_copy( "\xa0" "ab\xa0" ), std::string( "\xa0" "ab\xa0" ) );
    UTF_CHECK_EQUAL( str::ascii::trim_ws_copy( ",ab," ), std::string( ",ab," ) );
}

/**
 * @brief The four answer the same under a global locale which is wrong on purpose
 *
 * Every result is COMPUTED inside the hostile locale and ASSERTED outside it. The global locale is
 * process-wide, so running the test framework's own formatting under a facet which is wrong on
 * purpose would prove nothing and risk a good deal
 */

UTF_AUTO_TEST_CASE( StringUtilsAscii_LocaleIndependenceTests )
{
    using namespace bl;
    using namespace utest::ascii;

    const auto classicAnswers = answers();

    bool trimIsPerturbed = false;
    bool foldIsPerturbed = false;

    std::vector< std::string > hostileAnswers;

    {
        const GlobalLocaleGuard guard( hostileLocale() );

        /*
         * First, that the facet really does bite - without this the rest of the case is vacuous,
         * because a locale which changes nothing cannot demonstrate anything. These two are the
         * locale-bound functions str::ascii exists to replace, run under the same locale
         */

        trimIsPerturbed = ( "chunked" == str::trim_copy( std::string( "chunked," ) ) );

        foldIsPerturbed =
            ( "if-modified-since" != str::to_lower_copy( std::string( "IF-MODIFIED-SINCE" ) ) );

        hostileAnswers = answers();
    }

    /*
     * The global locale is back, so from here on the framework formats under whatever the process
     * was started with
     */

    UTF_REQUIRE( trimIsPerturbed );
    UTF_REQUIRE( foldIsPerturbed );

    UTF_REQUIRE_EQUAL( hostileAnswers.size(), classicAnswers.size() );

    for( std::size_t i = 0U; i < hostileAnswers.size(); ++i )
    {
        UTF_CHECK( hostileAnswers[ i ] == classicAnswers[ i ] );
    }

    /*
     * ... and what they answer is the ASCII rule, not merely the same thing twice
     */

    UTF_CHECK_EQUAL( classicAnswers[ 0 ], std::string( "if-modified-since" ) );
    UTF_CHECK_EQUAL( classicAnswers[ 1 ], std::string( "i" ) );
    UTF_CHECK_EQUAL( classicAnswers[ 3 ], std::string( "chunked," ) );
    UTF_CHECK_EQUAL( classicAnswers[ 4 ], std::string( ",\t chunked \t," ) );
    UTF_CHECK_EQUAL( classicAnswers[ 5 ], std::string( "not-ws" ) );
}

#endif /* __UTEST_TESTSTRINGUTILSASCII_H_ */
