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

#ifndef __UTEST_TESTSIMPLEHTTPRESPONSERULES_H_
#define __UTEST_TESTSIMPLEHTTPRESPONSERULES_H_

#include <baselib/http/SimpleHttpResponseRules.h>
#include <baselib/http/Globals.h>

#include <baselib/core/Utils.h>
#include <baselib/core/StringUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <locale>
#include <string>
#include <vector>

#include <utests/baselib/Utf.h>

/*
 * The ASCII fold's facet and its global locale guard (utest::ascii)
 */

#include "TestStringUtilsAscii.h"

/*
 * http::SimpleHttpResponseRules, http/SimpleHttpResponseRules.h - how SimpleHttpTask reads a
 * response, shared with the compatibility facade (notes/plans/issues/l8-s8-1-compatibility-facade-
 * design.md 3.5 and 3.8). Under the classic locale each rule answers what the old task's own code
 * answered; under a global locale which is wrong on purpose each answers the same, where the
 * locale-bound call it replaced does not
 * (notes/plans/issues/simplehttptask-locale-dependent-framing-record.md)
 */

namespace utest
{
    namespace responserules
    {
        /**
         * @brief A std::ctype facet which upper-cases 'i' to a dotted capital I, which is what a
         * Turkish locale really does, and is the classic locale otherwise
         *
         * It reaches the two calls the old task made through std::toupper: str::to_upper on the
         * charset, and str::iequals on the Set-Cookie name, which compares octets upper-cased.
         * The ASCII fold's facet (TestStringUtilsAscii.h) perturbs the lower-casing and the
         * whitespace instead
         */

        class TurkishUpperCtype FINAL : public std::ctype< char >
        {
        public:

            enum : unsigned char
            {
                g_dottedCapitalI    = 0xDDU,
            };

            TurkishUpperCtype()
                :
                std::ctype< char >( nullptr /* the classic table */, false /* del */, 0U /* refs */ )
            {
            }

        protected:

            char do_toupper( char ch ) const OVERRIDE
            {
                return 'i' == ch ?
                    static_cast< char >( g_dottedCapitalI ) : std::ctype< char >::do_toupper( ch );
            }

            const char* do_toupper( char* low, const char* high ) const OVERRIDE
            {
                for( ; low != high; ++low )
                {
                    *low = do_toupper( *low );
                }

                return high;
            }
        };

        /**
         * @brief A std::numpunct facet which groups digits in threes with ',', as an en_US locale
         * does, so that a lexical_cast to an integer reads "1,000" as 1000
         */

        class GroupingNumpunct FINAL : public std::numpunct< char >
        {
        protected:

            char do_thousands_sep() const OVERRIDE
            {
                return ',';
            }

            std::string do_grouping() const OVERRIDE
            {
                return "\3";
            }
        };

        inline std::locale turkishUpperLocale()
        {
            return std::locale( std::locale::classic(), new TurkishUpperCtype() );
        }

        inline std::locale groupingLocale()
        {
            return std::locale( std::locale::classic(), new GroupingNumpunct() );
        }

        /**
         * @brief What the old task did with a Content-Length value before the rules were shared:
         * it refused an empty or a signed value itself, and read the rest by a lexical_cast to
         * std::size_t, whose refusal escaped as bad_lexical_cast
         */

        inline bool oldContentLengthRule(
            SAA_in          const std::string&                                  value,
            SAA_out         std::size_t&                                        length
            )
        {
            if( value.empty() || '-' == value[ 0 ] || '+' == value[ 0 ] )
            {
                return false;
            }

            try
            {
                length = bl::utils::lexical_cast< std::size_t >( value );
            }
            catch( bl::utils::bad_lexical_cast& )
            {
                return false;
            }

            return true;
        }

        /**
         * @brief A Content-Length answer as text, so that a failed comparison names its value
         */

        inline std::string contentLengthAnswer(
            SAA_in          const std::string&                                  value,
            SAA_in          const bool                                          isAccepted,
            SAA_in          const std::size_t                                   length
            )
        {
            return "'" + value + "' " + ( isAccepted ? std::to_string( length ) : std::string( "refused" ) );
        }

        /**
         * @brief A header map as one line, its entries sorted, for a comparison
         */

        inline std::string mapText( SAA_in const bl::http::HeadersMap& headers )
        {
            std::vector< std::string > entries;

            for( const auto& entry : headers )
            {
                entries.push_back( entry.first + "=[" + entry.second + "]" );
            }

            std::sort( entries.begin(), entries.end() );

            std::string result;

            for( const auto& entry : entries )
            {
                if( ! result.empty() )
                {
                    result += ' ';
                }

                result += entry;
            }

            return result;
        }

        /**
         * @brief What the rules answer over a fixed set of inputs, as text, so that answers
         * computed under one global locale can be compared outside it
         */

        inline std::vector< std::string > answers()
        {
            using namespace bl::http;

            std::vector< std::string > result;

            {
                HeadersMap headers;
                std::string cookies;
                std::string name;
                std::string value;

                if( SimpleHttpResponseRules::splitFieldLine( "X-ITEM-ID: 12,\r", name, value ) )
                {
                    SimpleHttpResponseRules::foldField( name, value, headers, cookies );
                }

                if( SimpleHttpResponseRules::splitFieldLine( "SET-COOKIE: a=1\r", name, value ) )
                {
                    SimpleHttpResponseRules::foldField( name, value, headers, cookies );
                }

                SimpleHttpResponseRules::foldCookies( cookies, headers );

                result.push_back( mapText( headers ) );
            }

            result.push_back( SimpleHttpResponseRules::contentCharset( "text/html; charset=iso-8859-1" ) );
            result.push_back( SimpleHttpResponseRules::contentCharset( "text/html; charset=utf-8,x" ) );

            const char* const lengths[] = { "12,", "1,000", "1000" };

            for( const auto* text : lengths )
            {
                std::size_t length = 0U;

                const bool isAccepted = SimpleHttpResponseRules::tryParseContentLength( text, length );

                result.push_back( contentLengthAnswer( text, isAccepted, length ) );
            }

            return result;
        }

    } // responserules

} // utest

/**
 * @brief A field line: split at its first ':', each side trimmed of the classic locale's six
 * whitespace characters and of nothing else; and folded into the map as the old task folds it
 */

UTF_AUTO_TEST_CASE( SimpleHttpResponseRules_FieldTests )
{
    using namespace bl;
    using namespace bl::http;
    using namespace utest::responserules;

    /*
     * Octet for octet, the trim's whitespace and the charset's upper-casing are the classic
     * locale's, which is what boost::trim and str::to_upper did under it
     */

    const auto& classic = std::locale::classic();

    std::size_t spaceCount = 0U;
    std::size_t upperedCount = 0U;

    for( unsigned octet = 0U; octet < 256U; ++octet )
    {
        const auto ch = static_cast< char >( octet );

        const bool isSpace = SimpleHttpResponseRules::isClassicSpace( ch );

        UTF_CHECK_EQUAL( isSpace, std::isspace( ch, classic ) );

        if( isSpace )
        {
            ++spaceCount;
        }

        const auto uppered = SimpleHttpResponseRules::toUpperAsciiCopy( std::string( 1U, ch ) );

        UTF_REQUIRE_EQUAL( uppered.size(), 1U );
        UTF_CHECK( uppered[ 0 ] == std::toupper( ch, classic ) );

        if( uppered[ 0 ] != ch )
        {
            ++upperedCount;
        }
    }

    UTF_CHECK_EQUAL( spaceCount, 6U );
    UTF_CHECK_EQUAL( upperedCount, 26U );

    UTF_CHECK_EQUAL( SimpleHttpResponseRules::trimClassicSpaceCopy( std::string() ), std::string() );
    UTF_CHECK_EQUAL( SimpleHttpResponseRules::trimClassicSpaceCopy( " \t\n\x0b\x0c\r" ), std::string() );

    /*
     * The split: the name and the value either side of the first ':', each trimmed - the line's own
     * CR is whitespace there, as it was to boost::trim - and a line with no ':', or nothing before
     * it, is not a field. A name of nothing but whitespace is kept, empty, as the old task kept it
     */

    struct SplitCase
    {
        const char*                                                             line;
        bool                                                                    isField;
        const char*                                                             name;
        const char*                                                             value;
    };

    const SplitCase splitCases[] =
    {
        { "Content-Length: 12\r",                       true,   "Content-Length",   "12" },
        { "Content-Type:text/html; charset=utf-8\r",    true,   "Content-Type",     "text/html; charset=utf-8" },
        { " \tX-Spaced \t: \x0b a : b \x0c\r",          true,   "X-Spaced",         "a : b" },
        { "X-Empty:\r",                                 true,   "X-Empty",          "" },
        { "X-Comma: 12,\r",                             true,   "X-Comma",          "12," },
        { "X-Nbsp: \xa0" "v\xa0\r",                     true,   "X-Nbsp",           "\xa0" "v\xa0" },
        { " : nameless\r",                              true,   "",                 "nameless" },
        { ":value\r",                                   false,  "",                 "" },
        { "no separator\r",                             false,  "",                 "" },
        { "\r",                                         false,  "",                 "" },
    };

    for( const auto& splitCase : splitCases )
    {
        std::string name( "unset" );
        std::string value( "unset" );

        const bool isField = SimpleHttpResponseRules::splitFieldLine( splitCase.line, name, value );

        UTF_CHECK_EQUAL( isField, splitCase.isField );

        if( isField && splitCase.isField )
        {
            UTF_CHECK_EQUAL( name, std::string( splitCase.name ) );
            UTF_CHECK_EQUAL( value, std::string( splitCase.value ) );
        }
    }

    /*
     * The fold: names lowercased, the first of a name kept, and every Set-Cookie value, however its
     * name is spelled, gathered with its separator into one "cookie" entry
     */

    {
        HeadersMap headers;
        std::string cookies;

        SimpleHttpResponseRules::foldField( "Content-Type", "text/html", headers, cookies );
        SimpleHttpResponseRules::foldField( "CONTENT-TYPE", "text/plain", headers, cookies );
        SimpleHttpResponseRules::foldField( "Set-Cookie", "a=1", headers, cookies );
        SimpleHttpResponseRules::foldField( "SET-COOKIE", "b=2; Path=/", headers, cookies );
        SimpleHttpResponseRules::foldField( "set-cookie", "c=3", headers, cookies );
        SimpleHttpResponseRules::foldField( "X-Item-ID", "7", headers, cookies );

        UTF_CHECK_EQUAL( cookies, std::string( "a=1;b=2; Path=/;c=3;" ) );
        UTF_CHECK_EQUAL( mapText( headers ), std::string( "content-type=[text/html] x-item-id=[7]" ) );

        SimpleHttpResponseRules::foldCookies( cookies, headers );

        UTF_CHECK_EQUAL(
            mapText( headers ),
            std::string( "content-type=[text/html] cookie=[a=1;b=2; Path=/;c=3;] x-item-id=[7]" )
            );
    }

    /*
     * No Set-Cookie, no "cookie" entry; and a server's own Cookie field is kept over the gathered
     * values, since the first of a name is kept - both as the old task had them
     */

    {
        HeadersMap headers;

        SimpleHttpResponseRules::foldCookies( std::string(), headers );

        UTF_CHECK( headers.empty() );

        std::string cookies;

        SimpleHttpResponseRules::foldField( "Cookie", "server=1", headers, cookies );
        SimpleHttpResponseRules::foldField( "Set-Cookie", "a=1", headers, cookies );
        SimpleHttpResponseRules::foldCookies( cookies, headers );

        UTF_CHECK_EQUAL( mapText( headers ), std::string( "cookie=[server=1]" ) );
    }
}

/**
 * @brief A Content-Length: ASCII digits, and no more than a std::size_t holds - exactly the values
 * the old task accepted under the classic locale, read as it read them
 */

UTF_AUTO_TEST_CASE( SimpleHttpResponseRules_ContentLengthTests )
{
    using namespace bl;
    using namespace bl::http;
    using namespace utest::responserules;

    /*
     * The comparison with the old rule is made under the classic locale, installed for the case, so
     * that nothing an earlier case left behind can decide it
     */

    const utest::ascii::GlobalLocaleGuard guard( std::locale::classic() );

    const auto maxText = std::to_string( std::numeric_limits< std::size_t >::max() );

    /*
     * One past the maximum: its last digit is a 5 at either width std::size_t has here
     */

    UTF_REQUIRE( '5' == maxText.back() );

    auto pastMaxText = maxText;
    pastMaxText.back() = '6';

    const std::vector< std::string > values =
    {
        "0", "7", "007", "1000", "4096", maxText,
        pastMaxText, maxText + "0", "99999999999999999999999",
        "", "-1", "+10", "-0", "12abc", "a12", " 12", "12 ", "1 2", "1,000", "1.0", "0x10", "1e3",
        "\xef\xbc\x91" /* a fullwidth digit one */,
        "\xd9\xa1" /* an Arabic-Indic digit one */
    };

    for( const auto& value : values )
    {
        std::size_t oldLength = 0U;
        std::size_t newLength = 0U;

        const bool oldIsAccepted = oldContentLengthRule( value, oldLength );
        const bool newIsAccepted = SimpleHttpResponseRules::tryParseContentLength( value, newLength );

        UTF_CHECK_EQUAL(
            contentLengthAnswer( value, newIsAccepted, newLength ),
            contentLengthAnswer( value, oldIsAccepted, oldLength )
            );
    }

    /*
     * ... and what both answer is the rule, not merely the same thing twice
     */

    std::size_t length = 0U;

    UTF_CHECK( SimpleHttpResponseRules::tryParseContentLength( "007", length ) && 7U == length );

    UTF_CHECK(
        SimpleHttpResponseRules::tryParseContentLength( maxText, length ) &&
        std::numeric_limits< std::size_t >::max() == length
        );

    UTF_CHECK( ! SimpleHttpResponseRules::tryParseContentLength( pastMaxText, length ) );
    UTF_CHECK( ! SimpleHttpResponseRules::tryParseContentLength( "1,000", length ) );
    UTF_CHECK( ! SimpleHttpResponseRules::tryParseContentLength( std::string(), length ) );

    /*
     * A refusal leaves the length as it was
     */

    length = 42U;

    UTF_CHECK( ! SimpleHttpResponseRules::tryParseContentLength( "12abc", length ) );
    UTF_CHECK_EQUAL( length, 42U );
}

/**
 * @brief The charset of a Content-Type, upper-cased, and the body as the old task hands it on
 */

UTF_AUTO_TEST_CASE( SimpleHttpResponseRules_CharsetAndDecodeTests )
{
    using namespace bl;
    using namespace bl::http;

    UTF_CHECK_EQUAL( SimpleHttpResponseRules::contentCharset( std::string() ), std::string() );
    UTF_CHECK_EQUAL( SimpleHttpResponseRules::contentCharset( "text/html" ), std::string() );

    UTF_CHECK_EQUAL(
        SimpleHttpResponseRules::contentCharset( "text/html; charset=utf-8" ),
        std::string( "UTF-8" )
        );

    UTF_CHECK_EQUAL(
        SimpleHttpResponseRules::contentCharset( "text/html; charset=\"utf-8\"" ),
        std::string( "UTF-8" )
        );

    UTF_CHECK_EQUAL(
        SimpleHttpResponseRules::contentCharset( "text/html;CHARSET = iso-8859-1 ; q=1" ),
        std::string( "ISO-8859-1" )
        );

    UTF_CHECK_EQUAL(
        SimpleHttpResponseRules::contentCharset( "text/plain; charset=Windows-1252" ),
        std::string( "WINDOWS-1252" )
        );

    UTF_CHECK_EQUAL( SimpleHttpResponseRules::contentCharset( "application/json; charset=" ), std::string() );

    /*
     * The body: as it is with no charset, or with one of the three single-octet ones; UTF-8
     * converted to ISO-8859-1 unless the caller expects UTF-8; and in any other charset logged and
     * left as it is
     */

    const std::string latin( "caf\xe9" );
    const std::string utf8( "caf\xc3\xa9" );
    const std::string euro( "\xe2\x82\xac" );

    UTF_CHECK_EQUAL( SimpleHttpResponseRules::decodeContent( utf8, std::string(), false ), utf8 );
    UTF_CHECK_EQUAL( SimpleHttpResponseRules::decodeContent( utf8, HttpHeader::g_iso8859_1, false ), utf8 );
    UTF_CHECK_EQUAL( SimpleHttpResponseRules::decodeContent( utf8, HttpHeader::g_latin1, false ), utf8 );
    UTF_CHECK_EQUAL( SimpleHttpResponseRules::decodeContent( utf8, HttpHeader::g_windows1252, false ), utf8 );
    UTF_CHECK_EQUAL( SimpleHttpResponseRules::decodeContent( utf8, HttpHeader::g_utf8, false ), latin );
    UTF_CHECK_EQUAL( SimpleHttpResponseRules::decodeContent( utf8, HttpHeader::g_utf8, true ), utf8 );
    UTF_CHECK_EQUAL( SimpleHttpResponseRules::decodeContent( euro, HttpHeader::g_utf8, true ), euro );

    {
        /*
         * The test binaries route every warning to a test error, and this one is logged on this
         * thread, so this thread's level is raised for it
         */

        Logging::LevelPusher pushLevel( Logging::LL_ERROR );

        UTF_CHECK_EQUAL( SimpleHttpResponseRules::decodeContent( utf8, "KOI8-R", false ), utf8 );
    }

    /*
     * A character ISO-8859-1 cannot hold fails the conversion: with Boost.Locale's conversion_error,
     * or with ArgumentException where the build has no Boost.Locale
     */

    UTF_CHECK_THROW( SimpleHttpResponseRules::decodeContent( euro, HttpHeader::g_utf8, false ), std::exception );
}

/**
 * @brief The redirect URL of a 3xx's body: the first href="..." or href='...', case-insensitively
 */

UTF_AUTO_TEST_CASE( SimpleHttpResponseRules_RedirectUrlTests )
{
    using namespace bl;
    using namespace bl::http;

    UTF_CHECK_EQUAL(
        SimpleHttpResponseRules::redirectUrlOfBody( "<a href=\"http://host/path\">moved</a>" ),
        std::string( "http://host/path" )
        );

    UTF_CHECK_EQUAL(
        SimpleHttpResponseRules::redirectUrlOfBody( "<A HREF = 'https://host/q?x=1'>" ),
        std::string( "https://host/q?x=1" )
        );

    UTF_CHECK_EQUAL(
        SimpleHttpResponseRules::redirectUrlOfBody( "<a href=\"/first\"></a><a href=\"/second\"></a>" ),
        std::string( "/first" )
        );

    UTF_CHECK_EQUAL( SimpleHttpResponseRules::redirectUrlOfBody( "moved, with no link" ), std::string() );
    UTF_CHECK_EQUAL( SimpleHttpResponseRules::redirectUrlOfBody( "<a href=\"\">empty</a>" ), std::string() );
    UTF_CHECK_EQUAL( SimpleHttpResponseRules::redirectUrlOfBody( "<a xhref=\"/x\">" ), std::string() );
    UTF_CHECK_EQUAL( SimpleHttpResponseRules::redirectUrlOfBody( std::string() ), std::string() );
}

/**
 * @brief The rules answer the same under global locales which are wrong on purpose, where the
 * locale-bound calls they replaced do not
 *
 * Three windows, one perturbation each. Every result is COMPUTED inside its window and ASSERTED
 * outside it, as the ASCII fold's case does (TestStringUtilsAscii.h): the global locale is
 * process-wide, so the test framework's own formatting never runs under a facet which is wrong on
 * purpose
 */

UTF_AUTO_TEST_CASE( SimpleHttpResponseRules_LocaleIndependenceTests )
{
    using namespace bl;
    using namespace bl::http;
    using namespace utest::responserules;

    const auto classicAnswers = answers();

    /*
     * First, that each facet really does bite: without that the case is vacuous, because a locale
     * which changes nothing cannot demonstrate anything. Each is the locale-bound call the rules
     * replaced, run under the same locale
     */

    bool trimIsPerturbed = false;
    bool lowerIsPerturbed = false;
    bool regexIsPerturbed = false;
    bool upperIsPerturbed = false;
    bool iequalsIsPerturbed = false;
    bool castIsPerturbed = false;

    std::vector< std::string > asciiAnswers;
    std::vector< std::string > turkishUpperAnswers;
    std::vector< std::string > groupingAnswers;

    {
        /*
         * ',' is whitespace, and 'I' lowers to a dotless i: the field line's trim, the name's fold
         * and a regex made under it
         */

        const utest::ascii::GlobalLocaleGuard guard( utest::ascii::hostileLocale() );

        trimIsPerturbed = ( "12" == str::trim_copy( std::string( "12," ) ) );
        lowerIsPerturbed = ( "x-item-id" != str::to_lower_copy( std::string( "X-ITEM-ID" ) ) );

        {
            /*
             * A regex of the charset's pattern made now reads ',' as whitespace, where Boost.Regex
             * reads the C++ locale, which is everywhere but Windows. The rules' own regexes were
             * made before main( ), under the classic locale, which is why the charset's answer does
             * not move with them (the S8.1 note's R3-2)
             */

            const str::regex madeUnderTheFacet(
                SimpleHttpResponseRules::g_charsetRegex.str(),
                str::regex::icase
                );

            const std::string contentType( "text/html; charset=utf-8,x" );

            str::smatch results;

            regexIsPerturbed =
                str::regex_search( contentType, results, madeUnderTheFacet ) &&
                "utf-8" == results[ 1 ].str();
        }

        asciiAnswers = answers();
    }

    {
        /*
         * 'i' upper-cases to a dotted capital I: the charset's upper-casing and the Set-Cookie compare
         */

        const utest::ascii::GlobalLocaleGuard guard( turkishUpperLocale() );

        upperIsPerturbed = ( "ISO-8859-1" != str::to_upper_copy( std::string( "iso-8859-1" ) ) );
        iequalsIsPerturbed = ! str::iequals( std::string( "SET-COOKIE" ), HttpHeader::g_setCookie );

        turkishUpperAnswers = answers();
    }

    {
        /*
         * ',' groups digits in threes: the Content-Length's cast
         */

        const utest::ascii::GlobalLocaleGuard guard( groupingLocale() );

        try
        {
            castIsPerturbed = ( 1000U == utils::lexical_cast< std::size_t >( std::string( "1,000" ) ) );
        }
        catch( utils::bad_lexical_cast& )
        {
            castIsPerturbed = false;
        }

        groupingAnswers = answers();
    }

    /*
     * The global locale is back, so from here on the framework formats under whatever the process was
     * started with
     */

    UTF_REQUIRE( trimIsPerturbed );
    UTF_REQUIRE( lowerIsPerturbed );

#if defined( BOOST_REGEX_USE_CPP_LOCALE )
    UTF_REQUIRE( regexIsPerturbed );
#else
    /*
     * Boost.Regex's default traits here read no std::locale - on Windows they are w32_regex_traits,
     * which classify by the user's default LCID - so no global C++ locale reaches a regex made at
     * any time, and the rules' regexes hold by construction
     */

    UTF_REQUIRE( ! regexIsPerturbed );
#endif

    UTF_REQUIRE( upperIsPerturbed );
    UTF_REQUIRE( iequalsIsPerturbed );
    UTF_REQUIRE( castIsPerturbed );

    UTF_REQUIRE_EQUAL( asciiAnswers.size(), classicAnswers.size() );
    UTF_REQUIRE_EQUAL( turkishUpperAnswers.size(), classicAnswers.size() );
    UTF_REQUIRE_EQUAL( groupingAnswers.size(), classicAnswers.size() );

    for( std::size_t i = 0U; i < classicAnswers.size(); ++i )
    {
        UTF_CHECK_EQUAL( asciiAnswers[ i ], classicAnswers[ i ] );
        UTF_CHECK_EQUAL( turkishUpperAnswers[ i ], classicAnswers[ i ] );
        UTF_CHECK_EQUAL( groupingAnswers[ i ], classicAnswers[ i ] );
    }

    /*
     * ... and what they answer is the rule, not merely the same thing four times
     */

    UTF_REQUIRE_EQUAL( classicAnswers.size(), 6U );

    UTF_CHECK_EQUAL( classicAnswers[ 0 ], std::string( "cookie=[a=1;] x-item-id=[12,]" ) );
    UTF_CHECK_EQUAL( classicAnswers[ 1 ], std::string( "ISO-8859-1" ) );
    UTF_CHECK_EQUAL( classicAnswers[ 2 ], std::string( "UTF-8,X" ) );
    UTF_CHECK_EQUAL( classicAnswers[ 3 ], std::string( "'12,' refused" ) );
    UTF_CHECK_EQUAL( classicAnswers[ 4 ], std::string( "'1,000' refused" ) );
    UTF_CHECK_EQUAL( classicAnswers[ 5 ], std::string( "'1000' 1000" ) );
}

#endif /* __UTEST_TESTSIMPLEHTTPRESPONSERULES_H_ */
