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

#ifndef __UTEST_TESTGLOBALLOCALE_H_
#define __UTEST_TESTGLOBALLOCALE_H_

#include <baselib/loader/Version.h>

#include <baselib/core/JsonUtils.h>
#include <baselib/core/Logging.h>
#include <baselib/core/MessageBuffer.h>
#include <baselib/core/OS.h>
#include <baselib/core/StringUtils.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/Utils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <locale>
#include <string>
#include <vector>

#include <utests/baselib/LocaleTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * What the library writes does not follow the locale of the program - point 5 and decision D2 of
 * notes/plans/issues/http2-branch-review-2026-12-31-record.md, CS-49 of
 * notes/plans/http2-branch-review-implementation-plan.md
 *
 * Each case makes its texts while such a locale is installed, and compares them behind that, since the macros of
 * Boost.Test write numbers as well
 */

namespace utest
{
    namespace globallocale
    {
        /**
         * @brief Writes 1234.5 as 1.234,5, as in German
         */

        class CommaNumpunct FINAL : public std::numpunct< char >
        {
        protected:

            char do_decimal_point() const OVERRIDE
            {
                return ',';
            }

            char do_thousands_sep() const OVERRIDE
            {
                return '.';
            }

            std::string do_grouping() const OVERRIDE
            {
                return std::string( 1U, '\3' );
            }
        };

        /**
         * @brief Locales which group the digits, as the ones of many countries do. The last one has a comma in a
         * fraction as well
         */

        inline auto locales() -> std::vector< std::locale >
        {
            std::vector< std::locale > result;

            result.push_back( utest::responserules::groupingLocale() );
            result.push_back( utest::responserules::groupingLocale( ' ' ) );
            result.push_back( utest::responserules::groupingLocale( '.', 2 ) );
            result.push_back( std::locale( std::locale::classic(), new CommaNumpunct ) );

            return result;
        }

        /**
         * @brief What the callback writes under this locale
         */

        template
        <
            typename CALLABLE
        >
        inline auto writtenUnder( SAA_in const std::locale& locale, SAA_in const CALLABLE& write ) -> std::string
        {
            const utest::ascii::GlobalLocaleGuard guard( locale );

            return write();
        }

    } // globallocale

} // utest

UTF_AUTO_TEST_CASE( BaseLib_MessagesAreWrittenPlainlyTests )
{
    using namespace utest::globallocale;

    const auto write = []() -> std::string
    {
        return bl::resolveMessage( BL_MSG() << 8443 << ' ' << 1234.5 << ' ' << std::size_t( 2000000U ) );
    };

    /*
     * The version of a plug-in goes into the log as well
     */

    const auto writeVersion = []() -> std::string
    {
        return bl::loader::Version::toString( 1U, 0U, 12345U );
    };

    for( const auto& locale : locales() )
    {
        UTF_CHECK_EQUAL( writtenUnder( locale, write ), std::string( "8443 1234.5 2000000" ) );
        UTF_CHECK_EQUAL( writtenUnder( locale, writeVersion ), std::string( "1.0.12345" ) );
    }
}

/**
 * @brief The line of the log in which a timer says how long something took
 */

UTF_AUTO_TEST_CASE( BaseLib_TheLineOfATimerIsWrittenPlainlyTests )
{
    using namespace utest::globallocale;

    const auto write = []() -> std::string
    {
        std::string line;

        const bl::Logging::LineLoggerPusher pushLogger(
            [ &line ](
                SAA_in          const std::string&                              /* prefix */,
                SAA_in          const std::string&                              text,
                SAA_in          const bool                                      /* enableTimestamp */,
                SAA_in          const bl::Logging::Level                        /* level */
                )
                -> void
            {
                line = text;
            }
            );

        {
            const bl::utils::ExecutionTimer timer( std::string( "It" ) );

            /*
             * So that the fraction has four digits at least, which is where a locale begins to group them
             */

            bl::os::sleep( bl::time::milliseconds( 2 ) );
        }

        return line;
    };

    const bl::str::regex regex( "It completed in \\d{2}:\\d{2}:\\d{2}(\\.\\d{6})?" );

    for( const auto& locale : locales() )
    {
        const auto line = writtenUnder( locale, write );

        bl::str::smatch results;

        if( ! bl::str::regex_match( line, results, regex ) )
        {
            UTF_ERROR_MESSAGE( "The line is not written plainly: " + line );
        }
    }
}

/**
 * @brief The time in each line of the log and in each exception. The fraction is always there, also where it is zero
 */

UTF_AUTO_TEST_CASE( BaseLib_TheLocalTimeIsIsoUnderEveryLocaleTests )
{
    using namespace utest::globallocale;

    const bl::str::regex regex( bl::time::regexLocalTimeISO() );

    /*
     * One early in the day and one late, so that nearly everywhere one of the two has another date there
     */

    for( const std::string text : { "20020201T003807.000159", "20020131T235807.979890", "20020131T235807" } )
    {
        const auto utcTime = bl::time::from_iso_string( text );

        const auto write = [ &utcTime ]() -> std::string
        {
            return bl::time::getLocalTimeISO( utcTime );
        };

        const auto expected = write();

        bl::str::smatch results;

        UTF_CHECK( bl::str::regex_match( expected, results, regex ) );
        UTF_CHECK_EQUAL( expected.size(), 32U );

        /*
         * Boost's own text of this time, which has no fraction where that is zero, and is right without such a locale
         */

        const auto boostText = bl::time::to_iso_extended_string(
            bl::time::c_local_adjustor< bl::time::ptime >::utc_to_local( utcTime )
            );

        UTF_CHECK_EQUAL( expected.substr( 0U, boostText.size() ), boostText );

        const auto writeSimple = [ &text ]() -> std::string
        {
            return bl::TimeUtils::isoToSimpleString( text );
        };

        const auto simple = bl::time::to_simple_string( utcTime );

        for( const auto& locale : locales() )
        {
            UTF_CHECK_EQUAL( writtenUnder( locale, write ), expected );
            UTF_CHECK_EQUAL( writtenUnder( locale, writeSimple ), simple );
        }
    }
}

/**
 * @brief A document whose numbers were grouped could not be read back
 */

UTF_AUTO_TEST_CASE( BaseLib_JsonNumbersAreWrittenPlainlyTests )
{
    using namespace utest::globallocale;

    bl::json::object document;

    document[ "integer" ] = 2000000;
    document[ "fraction" ] = 1234.5;

    const auto write = [ &document ]() -> std::string
    {
        return bl::json::saveToString( document );
    };

    for( const auto& locale : locales() )
    {
        const auto text = writtenUnder( locale, write );

        UTF_CHECK( std::string::npos != text.find( "2000000" ) );

        const auto value = bl::json::readFromString( text );
        const auto& read = value.as_object();

        UTF_CHECK_EQUAL( read.at( "integer" ).as_int64(), 2000000 );
        UTF_CHECK_EQUAL( read.at( "fraction" ).as_double(), 1234.5 );
    }
}

#endif /* __UTEST_TESTGLOBALLOCALE_H_ */
