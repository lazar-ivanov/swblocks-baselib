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

#ifndef __UTEST_TESTHTTPSERVERPARSERRULES_H_
#define __UTEST_TESTHTTPSERVERPARSERRULES_H_

#include <baselib/httpserver/Parser.h>
#include <baselib/httpserver/Request.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <vector>

#include <utests/baselib/LocaleTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * HOW THE SERVER READS A REQUEST - findings 20, 39 and 46 and N27 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-39 of
 * notes/plans/http2-full-review-implementation-plan.md
 */

namespace utest
{
    namespace httpserverparser
    {
        using bl::httpserver::Parser;
        using bl::httpserver::Request;
        using bl::httpserver::detail::HttpParserResult;

        /**
         * @brief What became of a request which came in these pieces
         */

        struct Outcome
        {
            /**
             * @brief The refusal's text, "more" while something is missing, or an empty text for a request which was
             * read
             */

            std::string                                                         refusal;

            bl::om::ObjPtrCopyable< Request >                                   request;

            bool isRead() const NOEXCEPT
            {
                return nullptr != request;
            }

            const Request& required() const
            {
                UTF_REQUIRE_EQUAL( refusal, std::string() );
                UTF_REQUIRE( request );

                return *request;
            }

            std::string header( SAA_in const std::string& name ) const
            {
                const auto& headers = required().headers();

                const auto pos = headers.find( name );

                return pos == headers.end() ? std::string( "(none)" ) : pos -> second;
            }
        };

        inline Outcome read( SAA_in const std::vector< std::string >& pieces )
        {
            const auto parser = Parser::createInstance();

            Outcome outcome;

            for( const auto& piece : pieces )
            {
                if( piece.empty() )
                {
                    continue;
                }

                const auto result = parser -> parse( piece.data(), piece.data() + piece.size() );

                outcome.refusal.clear();

                if( HttpParserResult::PARSED == result.first )
                {
                    outcome.request = bl::om::ObjPtrCopyable< Request >( parser -> buildRequest() );

                    continue;
                }

                if( HttpParserResult::MORE_DATA_REQUIRED == result.first )
                {
                    outcome.refusal = "more";

                    continue;
                }

                try
                {
                    bl::cpp::safeRethrowException( result.second );
                }
                catch( bl::HttpServerException& e )
                {
                    outcome.refusal = e.what();
                }

                break;
            }

            return outcome;
        }

        /**
         * @brief A request with these header lines, over HTTP/1.0 unless said otherwise, which needs no Host
         */

        inline Outcome readLines(
            SAA_in          const std::vector< std::string >&                   lines,
            SAA_in_opt      const std::string&                                  version = "HTTP/1.0",
            SAA_in_opt      const std::string&                                  target = "/page",
            SAA_in_opt      const std::string&                                  body = std::string()
            )
        {
            std::string text = "GET " + target + " " + version + "\r\n";

            for( const auto& line : lines )
            {
                text += line + "\r\n";
            }

            return read( { text + "\r\n" + body } );
        }

        inline bool isRefusedWith( SAA_in const Outcome& outcome, SAA_in const std::string& text )
        {
            return ! outcome.isRead() && std::string::npos != outcome.refusal.find( text );
        }

        /**
         * @brief The head of a request with this many octets, without the end of its last line
         */

        inline auto headOf(
            SAA_in          const std::size_t                                   size,
            SAA_in_opt      const std::string&                                  more = std::string()
            )
            -> std::string
        {
            const auto start = "GET /page HTTP/1.0\r\n" + more + "X-Own: ";

            return start + std::string( size - start.size(), 'a' );
        }

    } // httpserverparser

} // utest

/**
 * @brief Neither a length nor a name goes through the global locale
 */

UTF_AUTO_TEST_CASE( HttpServerParser_NoLocaleReachesTheRequestTests )
{
    using namespace utest::httpserverparser;

    const std::string body( 1000U, 'b' );

    Outcome plain;
    Outcome grouped;
    Outcome signedLength;
    Outcome spaced;

    const auto readAll = [ & ]() -> void
    {
        plain = readLines( { "Content-Length: 1000" }, "HTTP/1.0", "/page", body );
        grouped = readLines( { "Content-Length: 1,000" }, "HTTP/1.0", "/page", body );
        signedLength = readLines( { "Content-Length: +5" }, "HTTP/1.0", "/page", "hello" );
        spaced = readLines( { "Content-Length: \t 5 \t" }, "HTTP/1.0", "/page", "hello" );
    };

    const auto chkAll = [ & ]() -> void
    {
        UTF_CHECK( body == plain.required().body() );
        UTF_CHECK( isRefusedWith( grouped, "Invalid Content-Length value" ) );
        UTF_CHECK( isRefusedWith( signedLength, "Invalid Content-Length value" ) );
        UTF_CHECK_EQUAL( spaced.required().body(), "hello" );
    };

    readAll();
    chkAll();

    {
        const utest::ascii::GlobalLocaleGuard guard( utest::responserules::groupingLocale() );

        readAll();
    }

    chkAll();

    /*
     * Under this one ',' is white space, and 'I' in lower case is not 'i'
     */

    Outcome hostile;

    {
        const utest::ascii::GlobalLocaleGuard guard( utest::ascii::hostileLocale() );

        hostile = readLines( { "IF-MATCH: a,", "CONTENT-LENGTH: 5", ",x: 1" }, "HTTP/1.0", "/page", "hello" );
    }

    UTF_CHECK( isRefusedWith( hostile, "Invalid characters in a header name" ) );

    {
        const utest::ascii::GlobalLocaleGuard guard( utest::ascii::hostileLocale() );

        hostile = readLines( { "IF-MATCH: a,", "CONTENT-LENGTH: 5" }, "HTTP/1.0", "/page", "hello" );
    }

    UTF_CHECK_EQUAL( hostile.header( "if-match" ), "a," );
    UTF_CHECK_EQUAL( hostile.header( "content-length" ), "5" );
    UTF_CHECK_EQUAL( hostile.required().body(), "hello" );
}

/**
 * @brief Around a value there may be spaces and tabs, and no other control character
 */

UTF_AUTO_TEST_CASE( HttpServerParser_WhiteSpaceAroundAValueTests )
{
    using namespace utest::httpserverparser;

    for( const std::string space : { "", " ", "\t", " \t \t" } )
    {
        UTF_CHECK_EQUAL( readLines( { "X-Own:" + space + "a b" + space } ).header( "x-own" ), "a b" );
        UTF_CHECK_EQUAL( readLines( { "X-Own:" + space } ).header( "x-own" ), "" );
    }

    for( const std::string control : { "\v", "\f", "\r", "\n" } )
    {
        const std::string refusal( "Invalid characters in the value of header 'x-own'" );

        UTF_CHECK( isRefusedWith( readLines( { "X-Own: " + control + "a" } ), refusal ) );
        UTF_CHECK( isRefusedWith( readLines( { "X-Own: a" + control + " " } ), refusal ) );
    }
}

/**
 * @brief A request which says HTTP/1.1 has a Host, and every Host is empty or a host with or without a port
 */

UTF_AUTO_TEST_CASE( HttpServerParser_HostIsRequiredTests )
{
    using namespace utest::httpserverparser;

    const std::string refusal( "The Host header is missing, or it is not a host with or without a port" );

    UTF_CHECK( isRefusedWith( readLines( {}, "HTTP/1.1" ), refusal ) );
    UTF_CHECK( isRefusedWith( readLines( { "X-Own: 1" }, "HTTP/1.1" ), refusal ) );
    UTF_CHECK( readLines( {}, "HTTP/1.0" ).isRead() );

    for( const std::string version : { "HTTP/1.0", "HTTP/1.1" } )
    {
        for( const std::string host :
            { "", "h", "h:8080", "my_host", "[::1]:80", "[::1]", "example.com", "127.0.0.1:65535", "a,b" } )
        {
            UTF_CHECK_EQUAL( readLines( { "Host: " + host }, version ).header( "host" ), host );
        }

        for( const std::string host :
            {
                "h/x", "h/", "u@h", "@h", "h?x", "h?", "h#x", "h:x", "h:99999", "[::1", "::1", "a b", ":80", ":",
                "http://h", "h\\x", "h%zz",
            } )
        {
            UTF_CHECK( isRefusedWith( readLines( { "Host: " + host }, version ), refusal ) );
        }

        UTF_CHECK( isRefusedWith( readLines( { "Host: h", "Host: h" }, version ), "Duplicate header name: 'host'" ) );
    }
}

/**
 * @brief A request target is visible ASCII
 */

UTF_AUTO_TEST_CASE( HttpServerParser_TargetTests )
{
    using namespace utest::httpserverparser;

    UTF_CHECK_EQUAL(
        readLines( {}, "HTTP/1.0", "/~a/%20?b=c&d=!'()*,;:@[]\\" ).required().uri(),
        "/~a/%20?b=c&d=!'()*,;:@[]\\"
        );

    for( const std::string octet : { "\t", "\x01", "\x7F", "\x80", "\xC3\xA9", "\xFF" } )
    {
        UTF_CHECK(
            isRefusedWith( readLines( {}, "HTTP/1.0", "/a" + octet ), "Invalid characters in the request URI" )
            );
    }
}

/**
 * @brief A header which holds one value may come once. The others are joined, the cookies with a separator of their
 * own
 */

UTF_AUTO_TEST_CASE( HttpServerParser_RepeatedFieldsTests )
{
    using namespace utest::httpserverparser;

    for( const std::string name :
        {
            "host", "content-length", "content-type", "content-location", "content-range", "authorization",
            "proxy-authorization", "from", "date", "etag", "last-modified", "if-modified-since", "if-unmodified-since",
            "if-range", "max-forwards", "range", "referer", "user-agent", "origin", "transfer-encoding",
        } )
    {
        auto capitals = name;

        capitals[ 0U ] = static_cast< char >( capitals[ 0U ] - 'a' + 'A' );

        for( const std::string value : { "0", "" } )
        {
            for( const auto& second : { name, capitals } )
            {
                UTF_CHECK(
                    isRefusedWith(
                        readLines( { name + ": 0", second + ": " + value } ),
                        "Duplicate header name: '" + name + "'"
                        )
                    );
            }
        }
    }

    for( const std::string name : { "accept", "x-forwarded-for", "via", "if-match", "x-own" } )
    {
        auto capitals = name;

        capitals[ 0U ] = static_cast< char >( capitals[ 0U ] - 'a' + 'A' );

        UTF_CHECK_EQUAL(
            readLines( { name + ": a", capitals + ": b", name + ": c, d" } ).header( name ),
            "a, b, c, d"
            );

        /*
         * An empty value adds nothing, wherever it comes
         */

        UTF_CHECK_EQUAL( readLines( { name + ":", name + ": b", name + ": ", name + ": c" } ).header( name ), "b, c" );
        UTF_CHECK_EQUAL( readLines( { name + ":", name + ": " } ).header( name ), "" );
    }

    UTF_CHECK_EQUAL( readLines( { "Cookie: a=1; b=2", "cookie: c=3" } ).header( "cookie" ), "a=1; b=2; c=3" );
}

/**
 * @brief An octet above 127 is accepted in a value, and in no name
 */

UTF_AUTO_TEST_CASE( HttpServerParser_ReceivedOctetsTests )
{
    using namespace utest::httpserverparser;

    std::string high;

    for( unsigned octet = 0x80U; octet <= 0xFFU; ++octet )
    {
        high += static_cast< char >( octet );
    }

    UTF_CHECK_EQUAL( readLines( { "X-Own: a" + high + "b" } ).header( "x-own" ), "a" + high + "b" );
    UTF_CHECK_EQUAL( readLines( { "X-Own: " + high } ).header( "x-own" ), high );

    for( unsigned octet = 0U; octet < 0x20U; ++octet )
    {
        if( '\t' == octet )
        {
            continue;
        }

        UTF_CHECK(
            isRefusedWith(
                readLines( { std::string( "X-Own: a" ) + static_cast< char >( octet ) + "b" } ),
                "Invalid characters in the value of header 'x-own'"
                )
            );
    }

    UTF_CHECK( isRefusedWith( readLines( { "X-Own: a\x7F" "b" } ), "Invalid characters in the value" ) );
    UTF_CHECK( isRefusedWith( readLines( { "X-Own\x80: a" } ), "Invalid characters in a header name" ) );

    /*
     * What the server sends stays ASCII
     */

    UTF_CHECK( ! bl::httpserver::detail::ParserHelpers::isValidValue( "caf\xC3\xA9" ) );
}

/**
 * @brief A refusal does not show the text which was refused. It goes into the log and into a document, and a line which
 * could not be read may hold a credential, or an octet which no JSON document can have
 */

UTF_AUTO_TEST_CASE( HttpServerParser_ARefusalDoesNotShowTheTextTests )
{
    using namespace utest::httpserverparser;

    const std::vector< std::vector< std::string > > requests =
    {
        { "GET /page?token=secret more HTTP/1.0\r\n\r\n", "Invalid start line" },
        { "GET,secret /page HTTP/1.0\r\n\r\n", "Invalid characters in the method name" },
        { "GET /secret\x80 HTTP/1.0\r\n\r\n", "Invalid characters in the request URI" },
        { "GET /page secret\x80\r\n\r\n", "Unsupported protocol version" },
        { "GET /page HTTP/1.0\r\nAuthorization Bearer secret\r\n\r\n", "Invalid header: it has no colon" },
        { "GET /page HTTP/1.0\r\n secret: 1\r\n\r\n", "White space in a header name" },
        { "GET /page HTTP/1.0\r\nCookie sid=secret; a:b\r\n\r\n", "Invalid characters in a header name" },
        { "GET /page HTTP/1.0\r\nX-Own: secret\x01\r\n\r\n", "Invalid characters in the value of header 'x-own'" },
        { "GET /page HTTP/1.0\r\nHost: secret\x80\r\n\r\n", "The Host header is missing, or it is not a host" },
        { "GET /page HTTP/1.0\r\nContent-Length: secret\x80\r\n\r\n", "Invalid Content-Length value" },
    };

    for( const auto& request : requests )
    {
        const auto outcome = read( { request[ 0U ] } );

        UTF_CHECK( isRefusedWith( outcome, request[ 1U ] ) );
        UTF_CHECK_EQUAL( std::string::npos, outcome.refusal.find( "secret" ) );
        UTF_CHECK_EQUAL( std::string::npos, outcome.refusal.find( '\x80' ) );
    }
}

/**
 * @brief The blank line does not count against the limit on the headers, however it is divided, and neither does it
 * against the limit on the whole
 */

UTF_AUTO_TEST_CASE( HttpServerParser_TheLimitsTests )
{
    using namespace utest::httpserverparser;

    const auto maxHeaders = Parser::g_maxHeadersSize;
    const auto maxContent = Parser::g_maxContentSize;

    const std::string blankLine( "\r\n\r\n" );

    for( std::size_t split = 0U; split <= blankLine.size(); ++split )
    {
        for( const auto size : { maxHeaders - 1U, maxHeaders } )
        {
            UTF_CHECK(
                read( { headOf( size ) + blankLine.substr( 0U, split ), blankLine.substr( split ) } ).isRead()
                );
        }

        UTF_CHECK(
            isRefusedWith(
                read( { headOf( maxHeaders + 1U ) + blankLine.substr( 0U, split ), blankLine.substr( split ) } ),
                "HTTP header size too large"
                )
            );
    }

    /*
     * What only looks like the beginning of the blank line counts
     */

    UTF_CHECK( isRefusedWith( read( { headOf( maxHeaders ) + "\n" } ), "HTTP header size too large" ) );

    const auto length = "Content-Length: " + std::to_string( maxContent ) + "\r\n";
    const std::string body( maxContent, 'b' );

    const auto whole = read( { headOf( maxHeaders, length ) + blankLine + body } );

    UTF_CHECK( body == whole.required().body() );

    UTF_CHECK( isRefusedWith( read( { headOf( maxHeaders, length ) + blankLine + body + "b" } ), "size too large" ) );
}

#endif /* __UTEST_TESTHTTPSERVERPARSERRULES_H_ */
