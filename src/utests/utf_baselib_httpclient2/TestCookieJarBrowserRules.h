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
#ifndef __UTEST_TESTCOOKIEJARBROWSERRULES_H_
#define __UTEST_TESTCOOKIEJARBROWSERRULES_H_

#include <baselib/httpclient/CookieJar.h>

#include <baselib/core/OS.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/Uri.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <utests/baselib/Utf.h>

/************************************************************************
 * What a browser keeps of the cookies which it is sent, and the jar's limits - findings 15 and 33 and nit N32 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-36 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * The jar's other cases are in utf_baselib_httpclient
 */

namespace utest
{
    namespace cookierules
    {
        using bl::httpclient::Cookie;
        using bl::httpclient::CookieJar;
        using bl::httpclient::CookieStoreResult;

        inline auto baseTime() -> bl::time::ptime
        {
            return bl::time::ptime( bl::time::date( 2027, 1, 1 ), bl::time::hours( 12 ) );
        }

        /**
         * @brief What becomes of one Set-Cookie in a jar of its own
         */

        inline auto resultOf(
            SAA_in          const std::string&                                  text,
            SAA_in_opt      const std::string&                                  url = "https://example.com/a/b",
            SAA_in_opt      const bool                                          isHttpApi = true
            )
            -> CookieStoreResult
        {
            CookieJar jar;

            const auto result = jar.setCookie( bl::net::Uri::parse( url ), text, isHttpApi, baseTime() );

            UTF_CHECK_EQUAL( jar.size(), CookieStoreResult::Stored == result ? 1U : 0U );

            return result;
        }

        /**
         * @brief The one cookie which this text leaves in a jar
         */

        inline auto storedFrom( SAA_in const std::string& text ) -> Cookie
        {
            CookieJar jar;

            UTF_REQUIRE(
                CookieStoreResult::Stored ==
                    jar.setCookie(
                        bl::net::Uri::parse( "https://example.com/a/b" ),
                        text,
                        true /* isHttpApi */,
                        baseTime()
                        )
                );

            return jar.allCookies()[ 0U ];
        }

        /**
         * @brief A cookie-date as "2027-01-01 12:00:00", or an empty text where it is none
         */

        inline auto dateOf( SAA_in const std::string& text ) -> std::string
        {
            bl::time::ptime result;

            return CookieJar::tryParseCookieDate( text, result ) ?
                bl::time::to_iso_extended_string( result ) : std::string();
        }

        inline auto namesOf( SAA_in const CookieJar& jar ) -> std::string
        {
            std::string result;

            for( const auto& cookie : jar.allCookies() )
            {
                result += cookie.name + " ";
            }

            return result;
        }

    } // cookierules

} // utest

/**
 * @brief A cookie with too much in its name and value is refused, and an attribute which is too long is passed over
 */

UTF_AUTO_TEST_CASE( CookieJar_SizeLimitTests )
{
    using namespace utest::cookierules;

    const std::string name( 96U, 'n' );

    UTF_CHECK( CookieStoreResult::Stored == resultOf( name + "=" + std::string( 4000U, 'v' ) ) );
    UTF_CHECK( CookieStoreResult::RejectedSize == resultOf( name + "=" + std::string( 4001U, 'v' ) ) );
    UTF_CHECK( CookieStoreResult::RejectedSize == resultOf( std::string( 4097U, 'n' ) + "=" ) );

    /*
     * The octets are counted without the spaces around them
     */

    UTF_CHECK( CookieStoreResult::Stored == resultOf( "  " + name + " = " + std::string( 4000U, 'v' ) + "  " ) );

    const auto pathOf = []( SAA_in const std::size_t size ) -> std::string
    {
        return "/" + std::string( size - 1U, 'p' );
    };

    UTF_CHECK_EQUAL( storedFrom( "a=b; Path=" + pathOf( 1024U ) ).path, pathOf( 1024U ) );
    UTF_CHECK_EQUAL( storedFrom( "a=b; Path=" + pathOf( 1025U ) ).path, std::string( "/a" ) );
}

/**
 * @brief A name which begins with one of the prefixes is held to what it promises
 */

UTF_AUTO_TEST_CASE( CookieJar_NamePrefixTests )
{
    using namespace utest::cookierules;

    const std::string http = "http://example.com/";
    const std::string https = "https://example.com/";

    const auto isStored = []( SAA_in const std::string& text, SAA_in const std::string& url ) -> bool
    {
        const auto result = resultOf( text, url );

        UTF_CHECK( CookieStoreResult::Stored == result || CookieStoreResult::RejectedPrefix == result );

        return CookieStoreResult::Stored == result;
    };

    for( const std::string prefix : { "__Secure-", "__secure-", "__SECURE-" } )
    {
        UTF_CHECK( isStored( prefix + "a=b; Secure", https ) );
        UTF_CHECK( isStored( prefix + "a=b; Secure; Domain=example.com; Path=/x", https ) );
        UTF_CHECK( ! isStored( prefix + "a=b", https ) );
        UTF_CHECK( ! isStored( prefix + "a=b; Secure", http ) );
    }

    for( const std::string prefix : { "__Host-", "__host-", "__HOST-" } )
    {
        UTF_CHECK( isStored( prefix + "a=b; Secure; Path=/", https ) );
        UTF_CHECK( isStored( prefix + "a=b; Secure; Path=/; Domain=", https ) );
        UTF_CHECK( ! isStored( prefix + "a=b; Path=/", https ) );
        UTF_CHECK( ! isStored( prefix + "a=b; Secure; Path=/", http ) );
        UTF_CHECK( ! isStored( prefix + "a=b; Secure; Path=/; Domain=example.com", https ) );
        UTF_CHECK( ! isStored( prefix + "a=b; Secure; Path=/x", https ) );

        /*
         * The path which the cookie would get by default is '/', and it named none
         */

        UTF_CHECK( ! isStored( prefix + "a=b; Secure", https ) );
    }

    for( const std::string prefix : { "__Http-", "__http-", "__HTTP-" } )
    {
        UTF_CHECK( isStored( prefix + "a=b; Secure; HttpOnly; Domain=example.com; Path=/x", https ) );
        UTF_CHECK( ! isStored( prefix + "a=b; Secure", https ) );
        UTF_CHECK( ! isStored( prefix + "a=b; HttpOnly", https ) );
        UTF_CHECK( ! isStored( prefix + "a=b; Secure; HttpOnly", http ) );
    }

    for( const std::string prefix : { "__Host-Http-", "__host-http-", "__HOST-HTTP-" } )
    {
        UTF_CHECK( isStored( prefix + "a=b; Secure; HttpOnly; Path=/", https ) );
        UTF_CHECK( ! isStored( prefix + "a=b; Secure; Path=/", https ) );
        UTF_CHECK( ! isStored( prefix + "a=b; Secure; HttpOnly", https ) );
    }

    for( const std::string name : { "Secure-a", "_Secure-a", "__Secure", "__Hosta", "a__Host-", "__Httpa" } )
    {
        UTF_CHECK( isStored( name + "=b", http ) );
    }

    /*
     * The prefix is judged before the domain and before HttpOnly, which would refuse these two as well
     */

    UTF_CHECK( CookieStoreResult::RejectedPrefix == resultOf( "__Host-a=b; Secure; Path=/; Domain=other.org" ) );
    UTF_CHECK(
        CookieStoreResult::RejectedPrefix == resultOf( "__Secure-a=b; HttpOnly", https, false /* isHttpApi */ )
        );
}

/**
 * @brief A control character anywhere refuses the whole text, but for a tab
 */

UTF_AUTO_TEST_CASE( CookieJar_ControlCharactersTests )
{
    using namespace utest::cookierules;

    for( const char octet : { '\r', '\n', '\0', '\x01', '\x1f', '\x7f', '\t' } )
    {
        const auto expected = '\t' == octet ? CookieStoreResult::Stored : CookieStoreResult::RejectedMalformed;

        const std::string text( 1U, octet );

        UTF_CHECK( expected == resultOf( "a" + text + "b=c" ) );
        UTF_CHECK( expected == resultOf( "a=b" + text + "c" ) );
        UTF_CHECK( expected == resultOf( "a=b; x=c" + text + "d" ) );
    }

    /*
     * An octet from 0x80 on is none
     */

    UTF_CHECK( CookieStoreResult::Stored == resultOf( "a=\xc3\xa9" ) );
}

/**
 * @brief A lower limit is applied when it is set, to every domain: the expired cookies go first, and then the ones
 * which were used least recently
 */

UTF_AUTO_TEST_CASE( CookieJar_LimitsApplyAtOnceTests )
{
    using namespace bl;
    using namespace utest::cookierules;

    const auto fill = []( SAA_inout CookieJar& jar ) -> void
    {
        for( const std::string domain : { "a", "b" } )
        {
            const auto url = net::Uri::parse( "https://" + domain + ".example.com/" );

            for( int i = 0; i < 10; ++i )
            {
                /*
                 * The sixth one lives for a minute, the others for the session. Each is a second younger than the one
                 * before
                 */

                const auto text = domain + std::to_string( i ) + "=1" + ( 5 == i ? "; Max-Age=60" : "" );

                UTF_REQUIRE(
                    CookieStoreResult::Stored ==
                        jar.setCookie( url, text, true /* isHttpApi */, baseTime() + time::seconds( i ) )
                    );
            }
        }
    };

    const auto later = baseTime() + time::minutes( 5 );

    {
        CookieJar jar;

        fill( jar );

        jar.maxCookiesPerDomain( 9U, later );

        UTF_CHECK_EQUAL( jar.maxCookiesPerDomain(), 9U );
        UTF_CHECK_EQUAL( namesOf( jar ), "a0 a1 a2 a3 a4 a6 a7 a8 a9 b0 b1 b2 b3 b4 b6 b7 b8 b9 " );

        jar.maxCookiesPerDomain( 2U, later );

        UTF_CHECK_EQUAL( namesOf( jar ), "a8 a9 b8 b9 " );
    }

    {
        CookieJar jar;

        fill( jar );

        jar.maxCookiesTotal( 18U, later );

        UTF_CHECK_EQUAL( jar.maxCookiesTotal(), 18U );
        UTF_CHECK_EQUAL( namesOf( jar ), "a0 a1 a2 a3 a4 a6 a7 a8 a9 b0 b1 b2 b3 b4 b6 b7 b8 b9 " );

        jar.maxCookiesTotal( 3U, later );

        UTF_CHECK_EQUAL( jar.size(), 3U );
        UTF_CHECK( std::string::npos != namesOf( jar ).find( "a9" ) );
        UTF_CHECK( std::string::npos != namesOf( jar ).find( "b9" ) );

        /*
         * How the facade's default session keeps none
         */

        jar.maxCookiesTotal( 0U );

        UTF_CHECK_EQUAL( jar.size(), 0U );
        UTF_CHECK( CookieStoreResult::Stored == jar.setCookie( net::Uri::parse( "https://example.com/" ), "a=b" ) );
        UTF_CHECK_EQUAL( jar.size(), 0U );
    }
}

/**
 * @brief The limits may be set and read while another thread stores: a regression check, which ThreadSanitizer would
 * make more of
 */

UTF_AUTO_TEST_CASE( CookieJar_LimitsUnderTheLockTests )
{
    using namespace bl;
    using namespace utest::cookierules;

    enum : int
    {
        ROUNDS = 1000,
    };

    /*
     * On the heap, since ThreadSanitizer does not see what this function reads of a local of its own
     */

    const auto jar = std::make_shared< CookieJar >();

    const auto url = net::Uri::parse( "https://example.com/" );

    os::thread other(
        [ & ]() -> void
        {
            for( int i = 0; i < ROUNDS; ++i )
            {
                jar -> maxCookiesPerDomain( 1U + static_cast< std::size_t >( i % 5 ) );
                jar -> maxCookiesTotal( 1U + static_cast< std::size_t >( i % 7 ) );
            }
        }
        );

    for( int i = 0; i < ROUNDS; ++i )
    {
        ( void ) jar -> setCookie( url, "a" + std::to_string( i % 20 ) + "=b" );

        UTF_CHECK( jar -> maxCookiesPerDomain() > 0U );
        UTF_CHECK( jar -> maxCookiesTotal() > 0U );
    }

    other.join();

    UTF_CHECK_EQUAL( jar -> maxCookiesPerDomain(), 5U );
    UTF_CHECK( jar -> size() <= 5U );
}

/**
 * @brief A number of a date ends where its digits end
 */

UTF_AUTO_TEST_CASE( CookieJar_DateNumbersEndTests )
{
    using namespace utest::cookierules;

    const std::string expected = "2026-12-27T10:00:00";

    UTF_CHECK_EQUAL( dateOf( "Sun, 27 Dec 2026 10:00:00 GMT" ), expected );
    UTF_CHECK_EQUAL( dateOf( "Sunday, 27-Dec-26 10:00:00 GMT" ), expected );
    UTF_CHECK_EQUAL( dateOf( "Sun Dec 27 10:00:00 2026" ), expected );
    UTF_CHECK_EQUAL( dateOf( "2026 Dec 27 10:00:00 GMT" ), expected );
    UTF_CHECK_EQUAL( dateOf( "27th Dec 2026AD 10:00:00Z" ), expected );

    for( const std::string text :
        {
            "27 Dec 2026 10:00:000",
            "27 Dec 2026 10:000:00",
            "27 Dec 20261 10:00:00",
            "271 Dec 2026 10:00:00",
            "29 Feb 2026 10:00:00",
            "31 Nov 2026 10:00:00",
        }
        )
    {
        UTF_CHECK_EQUAL( dateOf( text ), std::string() );
    }

    UTF_CHECK_EQUAL( dateOf( "29 Feb 2028 10:00:00" ), std::string( "2028-02-29T10:00:00" ) );
    UTF_CHECK_EQUAL( dateOf( "31 Dec 9999 10:00:00" ), std::string( "9999-12-31T10:00:00" ) );
}

/**
 * @brief A Max-Age is a number to its end, however large it is
 */

UTF_AUTO_TEST_CASE( CookieJar_MaxAgeTailTests )
{
    using namespace bl;
    using namespace utest::cookierules;

    const std::string digits( 20U, '9' );

    UTF_CHECK( storedFrom( "a=b; Max-Age=" + digits + "junk" ).isSessionCookie() );
    UTF_CHECK( storedFrom( "a=b; Max-Age=60junk" ).isSessionCookie() );

    UTF_CHECK_EQUAL( storedFrom( "a=b; Max-Age=60" ).expiryTime, baseTime() + time::seconds( 60 ) );

    const auto longest = baseTime() + time::seconds( static_cast< std::int64_t >( CookieJar::MAX_MAX_AGE_SECONDS ) );

    /*
     * The second is 2^63, and the third 2^64 and one: in 64 bits they would be a large negative number and 1
     */

    for( const auto& text : { digits, std::string( "9223372036854775808" ), std::string( "18446744073709551617" ) } )
    {
        UTF_CHECK_EQUAL( storedFrom( "a=b; Max-Age=" + text ).expiryTime, longest );
        UTF_CHECK( CookieStoreResult::Removed == resultOf( "a=b; Max-Age=-" + text ) );
    }

    UTF_CHECK( CookieStoreResult::Removed == resultOf( "a=b; Max-Age=0" ) );
}

/**
 * @brief An expired cookie keeps no other one out, and hands on nothing
 */

UTF_AUTO_TEST_CASE( CookieJar_AnExpiredHttpOnlyCookieDoesNotBlockTests )
{
    using namespace bl;
    using namespace utest::cookierules;

    const auto url = net::Uri::parse( "https://example.com/" );

    CookieJar jar;

    UTF_REQUIRE(
        CookieStoreResult::Stored ==
            jar.setCookie( url, "a=old; HttpOnly; Max-Age=60", true /* isHttpApi */, baseTime() )
        );

    /*
     * The control: while it lives it is protected
     */

    UTF_CHECK(
        CookieStoreResult::RejectedHttpOnly ==
            jar.setCookie( url, "a=new", false /* isHttpApi */, baseTime() + time::seconds( 59 ) )
        );

    const auto later = baseTime() + time::seconds( 60 );

    UTF_CHECK( CookieStoreResult::Stored == jar.setCookie( url, "a=new", false /* isHttpApi */, later ) );

    UTF_REQUIRE_EQUAL( jar.size(), 1U );
    UTF_CHECK_EQUAL( jar.allCookies()[ 0U ].value, std::string( "new" ) );
    UTF_CHECK_EQUAL( jar.allCookies()[ 0U ].creationTime, later );
}

#endif /* __UTEST_TESTCOOKIEJARBROWSERRULES_H_ */
