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
#ifndef __UTEST_TESTHTTP1CODECSTATUSLINE_H_
#define __UTEST_TESTHTTP1CODECSTATUSLINE_H_

#include <baselib/httpclient/Http1Codec.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <vector>

#include <utests/baselib/Utf.h>

/************************************************************************
 * The status line of an HTTP/1.1 response: one without its last space, and a status which is none -
 * finding 16 and nit N8 of notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-32 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * All of it is pure. Each response comes whole, cut in two at every octet, and octet by octet, since a socket
 * may deliver it in any of these ways
 */

namespace utest
{
    namespace http1statusline
    {
        using bl::httpclient::Http1CodecError;

        /**
         * @brief What the parser made of a response, as one text, so that two of them compare whole
         */

        inline auto parsed(
            SAA_in          const std::vector< std::string >&                   pieces,
            SAA_in_opt      const std::size_t                                   maxHeadersSize = 0U
            )
            -> std::string
        {
            using namespace bl;

            httpclient::Http1ResponseLimits limits;

            if( maxHeadersSize )
            {
                limits.maxHeadersSize = static_cast< std::uint32_t >( maxHeadersSize );
            }

            httpclient::Http1ResponseParser parser( limits );

            /*
             * As the driver feeds it: what the parser did not take comes again, ahead of the next octets
             */

            std::string pending;

            for( const auto& piece : pieces )
            {
                pending += piece;

                eh::error_code ec;

                pending.erase( 0U, parser.parse( pending, ec ) );

                if( ec )
                {
                    UTF_CHECK( Http1CodecError::None != parser.codecError() );

                    return "refused: " + std::to_string( static_cast< int >( parser.codecError() ) );
                }

                UTF_CHECK( Http1CodecError::None == parser.codecError() );
            }

            std::string result;

            for( const auto& interim : parser.interimResponses() )
            {
                result += "interim " + std::to_string( interim.statusCode ) + "|";
            }

            result += std::to_string( parser.statusCode() ) + " '" + parser.reasonPhrase() + "'";

            for( const auto& header : parser.headers() )
            {
                result += "|" + header.name() + "=" + header.value();
            }

            return
                result + "|" + parser.body() +
                ( parser.isComplete() ? "" : "|not complete" ) +
                ( pending.empty() ? "" : "|left: " + pending );
        }

        inline auto refused( SAA_in const Http1CodecError error ) -> std::string
        {
            return "refused: " + std::to_string( static_cast< int >( error ) );
        }

        /**
         * @brief Holds that the response reads the same however it is cut
         */

        inline void chkParsed(
            SAA_in          const std::string&                                  response,
            SAA_in          const std::string&                                  expected,
            SAA_in_opt      const std::size_t                                   maxHeadersSize = 0U
            )
        {
            UTF_CHECK_EQUAL( parsed( { response }, maxHeadersSize ), expected );

            std::vector< std::string > octets;

            for( std::size_t i = 0U; i < response.size(); ++i )
            {
                octets.push_back( response.substr( i, 1U ) );

                if( 0U == i )
                {
                    continue;
                }

                const auto actual = parsed( { response.substr( 0U, i ), response.substr( i ) }, maxHeadersSize );

                if( actual != expected )
                {
                    UTF_ERROR_MESSAGE( "Cut behind octet " + std::to_string( i ) + " it reads: " + actual );
                }
            }

            UTF_CHECK_EQUAL( parsed( octets, maxHeadersSize ), expected );
        }

    } // http1statusline

} // utest

/**
 * @brief A status line which ends right behind the status code is read as one with an empty reason
 */

UTF_AUTO_TEST_CASE( Http1Codec_AStatusLineWithoutItsLastSpaceTests )
{
    using namespace utest::http1statusline;

    for( const std::string space : { "", " " } )
    {
        chkParsed(
            "HTTP/1.1 200" + space + "\r\nContent-Length: 5\r\nX-A: 1\r\n\r\nhello",
            "200 ''|Content-Length=5|X-A=1|hello"
            );

        /*
         * Only the first line of a message is one, whatever its content looks like
         */

        chkParsed(
            "HTTP/1.1 200" + space + "\r\nContent-Length: 14\r\n\r\nHTTP/1.1 200\r\n",
            "200 ''|Content-Length=14|HTTP/1.1 200\r\n"
            );

        /*
         * The message ends with its head, so what follows is not a part of it
         */

        chkParsed( "HTTP/1.0 204" + space + "\r\nX-A: 1\r\n\r\nextra", "204 ''|X-A=1||left: extra" );

        chkParsed(
            "HTTP/1.1 100" + space + "\r\n\r\nHTTP/1.1 200" + space + "\r\nContent-Length: 0\r\n\r\n",
            "interim 100|200 ''|Content-Length=0|"
            );
    }
}

/**
 * @brief Nothing else about the status line is forgiven, and what follows it is held to the same rules as ever
 */

UTF_AUTO_TEST_CASE( Http1Codec_WhatStaysAnErrorWithoutTheSpaceTests )
{
    using namespace utest::http1statusline;

    const std::string rest = "Content-Length: 0\r\n\r\n";

    for( const std::string line :
        {
            "HTTP/1.2 200\r\n",
            "HTTP/1.9 200\r\n",
            "HTTP/2.0 200\r\n",
            "HTTP/1.1 099\r\n",
            "HTTP/1.1 20\r\n",
            "HTTP/1.1 2000\r\n",
            "HTTP/1.1 200\n",
            "HTTP/1.1 200\r\r\n",
        }
        )
    {
        UTF_MESSAGE( BL_MSG() << "The line is " << line );

        chkParsed( line + rest, refused( Http1CodecError::MalformedMessage ) );
    }

    chkParsed(
        "HTTP/1.1 200\r\nX-Long: " + std::string( 100U, 'a' ) + "\r\n" + rest,
        refused( Http1CodecError::HeadersTooLarge ),
        64U /* maxHeadersSize */
        );

    chkParsed( "HTTP/1.1 200\r\nX-A: 1\r\n 2\r\n" + rest, refused( Http1CodecError::ObsoleteLineFolding ) );
    chkParsed( "HTTP/1.1 200\r\n X-A: 1\r\n" + rest, refused( Http1CodecError::ObsoleteLineFolding ) );

    /*
     * A server which closes in the middle of the line has begun a response, wherever it stops
     */

    const std::string line = "HTTP/1.1 200\r\n";

    for( std::size_t size = 0U; size <= line.size(); ++size )
    {
        bl::httpclient::Http1ResponseParser parser;

        bl::eh::error_code ec;

        ( void ) parser.parse( line.substr( 0U, size ), ec );

        UTF_CHECK( ! ec );

        parser.parseEof( ec );

        UTF_CHECK( ec );

        if( ( size ? Http1CodecError::MalformedMessage : Http1CodecError::NoResponse ) != parser.codecError() )
        {
            UTF_ERROR_MESSAGE(
                "Closed behind octet " + std::to_string( size ) + " it is: " + refused( parser.codecError() )
                );
        }
    }
}

/**
 * @brief A status below 100 is none. One from 600 on is handed over as it came, as over HTTP/2
 */

UTF_AUTO_TEST_CASE( Http1Codec_AStatusBelow100IsRefusedTests )
{
    using namespace utest::http1statusline;

    for( const std::string space : { "", " " } )
    {
        const auto responseWith = [ &space ]( SAA_in const std::string& status ) -> std::string
        {
            return "HTTP/1.1 " + status + space + "\r\nContent-Length: 0\r\n\r\n";
        };

        for( const std::string status : { "000", "099" } )
        {
            chkParsed( responseWith( status ), refused( Http1CodecError::MalformedMessage ) );
        }

        for( const std::string status : { "200", "599", "600", "999" } )
        {
            chkParsed( responseWith( status ), status + " ''|Content-Length=0|" );
        }

        chkParsed(
            "HTTP/1.1 100" + space + "\r\n\r\n" + responseWith( "200" ),
            "interim 100|200 ''|Content-Length=0|"
            );
    }
}

#endif /* __UTEST_TESTHTTP1CODECSTATUSLINE_H_ */
