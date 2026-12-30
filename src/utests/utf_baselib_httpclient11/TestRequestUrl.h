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
#ifndef __UTEST_TESTREQUESTURL_H_
#define __UTEST_TESTREQUESTURL_H_

#include <baselib/http/RequestFields.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <string>

#include <utests/baselib/LocaleTestUtils.h>
#include <utests/baselib/Utf.h>

namespace utest
{
    namespace requesturl
    {
        inline auto urlOf(
            SAA_in          const std::string&                                  scheme,
            SAA_in          const std::string&                                  host,
            SAA_in          const bl::os::port_t                                port,
            SAA_in_opt      const std::string&                                  path = "/p?q=1"
            )
            -> std::string
        {
            return bl::http::RequestFields::makeRequestUrl( scheme, host, port, path ).toString();
        }

    } // requesturl

} // utest

/**
 * @brief The URL which the facade and bl-tool make of a host, a port and a path - nit N20 and finding 7 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-37 of
 * notes/plans/http2-full-review-implementation-plan.md
 */

UTF_AUTO_TEST_CASE( RequestFields_RequestUrlTests )
{
    using namespace bl;
    using utest::requesturl::urlOf;

    std::string underTheLocale;

    {
        /*
         * Which writes 8443 as 8,443
         */

        const utest::ascii::GlobalLocaleGuard guard( utest::responserules::groupingLocale() );

        underTheLocale = urlOf( "https", "example.com", 8443U );
    }

    UTF_CHECK_EQUAL( underTheLocale, std::string( "https://example.com:8443/p?q=1" ) );

    UTF_CHECK_EQUAL( urlOf( "https", "example.com", 443U ), std::string( "https://example.com/p?q=1" ) );
    UTF_CHECK_EQUAL( urlOf( "http", "example.com", 80U ), std::string( "http://example.com/p?q=1" ) );
    UTF_CHECK_EQUAL( urlOf( "http", "example.com", 443U ), std::string( "http://example.com:443/p?q=1" ) );
    UTF_CHECK_EQUAL( urlOf( "https", "Example.COM", 80U ), std::string( "https://example.com:80/p?q=1" ) );
    UTF_CHECK_EQUAL( urlOf( "http", "::1", 80U ), std::string( "http://[::1]/p?q=1" ) );
    UTF_CHECK_EQUAL( urlOf( "http", "[::1]", 8080U ), std::string( "http://[::1]:8080/p?q=1" ) );
    UTF_CHECK_EQUAL( urlOf( "http", "FE80::A", 80U ), std::string( "http://[fe80::a]/p?q=1" ) );
    UTF_CHECK_EQUAL( urlOf( "http", "127.0.0.1", 80U, "//x" ), std::string( "http://127.0.0.1//x" ) );

    for( const std::string host :
        {
            "", "h/x", "u@h", "u:p@h", "h?x", "h#x", "h:1", "h:", "[", "[]", "[h]", "[::1]:8", "h h",
            "h\r\nX: 1", "h%41",
        }
        )
    {
        std::string message;

        try
        {
            ( void ) urlOf( "http", host, 80U );
        }
        catch( ArgumentException& e )
        {
            message = e.what();
        }

        UTF_CHECK_EQUAL( message, std::string( "The host of an HTTP request is not a host name" ) );
    }

    /*
     * What is wrong with a path is not laid to the host
     */

    for( const std::string path : { "", "p", "?q" } )
    {
        UTF_CHECK_THROW_MESSAGE(
            ( void ) urlOf( "http", "example.com", 80U, path ),
            ArgumentException,
            "The path of an HTTP request must begin with '/'"
            );
    }

    std::string message;

    try
    {
        ( void ) urlOf( "http", "example.com", 80U, "/a b" );
    }
    catch( InvalidDataFormatException& e )
    {
        message = e.what();
    }

    UTF_CHECK( ! message.empty() && std::string::npos == message.find( "host" ) );
}

#endif /* __UTEST_TESTREQUESTURL_H_ */
