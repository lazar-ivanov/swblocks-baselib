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

#ifndef __UTEST_TESTSIMPLEHTTPRESPONSEENDS_H_
#define __UTEST_TESTSIMPLEHTTPRESPONSEENDS_H_

#include "SimpleHttpTestUtils.h"

#include <baselib/http/SimpleHttpSslTask.h>
#include <baselib/http/SimpleHttpTask.h>
#include <baselib/http/Globals.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/LocaleTestUtils.h>
#include <utests/baselib/RawHttpResponder.h>
#include <utests/baselib/TlsEndingPeer.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * WHERE A RESPONSE TO THE OLD CLIENT ENDS (CS-38 of
 * notes/plans/http2-full-review-implementation-plan.md, finding 40), what the secure mode hides of a
 * redirect (finding 41), and that no locale reaches the status code (finding 7)
 */

namespace utest
{
    namespace simplehttp
    {
        /**
         * @brief How the peer sends its answer, and how it ends the stream behind it
         */

        enum class Transport
        {
            Cleartext,

            /**
             * @brief The body goes out some time after the head
             */

            CleartextInTwoParts,

            TlsWithCloseNotify,
            TlsWithoutCloseNotify,
        };

        /**
         * @brief What a request came to
         */

        struct Answer
        {
            std::exception_ptr                                                  exception;
            unsigned int                                                        status;
            std::string                                                         content;
            bl::http::HeadersMap                                                headers;
        };

        template
        <
            typename TASK
        >
        inline Answer answerOf( SAA_in const bl::om::ObjPtr< TASK >& task )
        {
            Answer answer;

            task -> setTimeout( bl::time::seconds( 60 ) );

            answer.exception = runToTheEnd( task );
            answer.status = task -> getHttpStatus();
            answer.content = task -> getResponse();
            answer.headers = task -> getResponseHeaders();

            return answer;
        }

        inline Answer ask(
            SAA_in          const Transport                                     transport,
            SAA_in          const std::string&                                  method,
            SAA_in          const std::string&                                  head,
            SAA_in          const std::string&                                  body,
            SAA_in_opt      const std::size_t                                   maxResponseSize = 1024U
            )
        {
            using namespace bl;
            using namespace bl::tasks;

            if( Transport::Cleartext == transport || Transport::CleartextInTwoParts == transport )
            {
                RawHttpResponder responder(
                    head + body,
                    time::milliseconds( 0 ) /* delayBeforeResponse */,
                    Transport::CleartextInTwoParts == transport ? head.size() : 0U /* chunkSize */,
                    time::milliseconds( 50 ) /* delayBetweenChunks */
                    );

                const auto task = SimpleHttpTaskImpl::createInstance(
                    std::string( "127.0.0.1" ),
                    responder.port(),
                    "/probe",
                    method,
                    std::string() /* content */,
                    http::HeadersMap()
                    );

                task -> setMaxResponseSize( maxResponseSize );

                return answerOf( task );
            }

            typedef tlsendingpeer::TlsEndingPeer peer_t;

            peer_t::Script script(
                Transport::TlsWithCloseNotify == transport ? peer_t::Ending::CloseNotify : peer_t::Ending::Truncate
                );

            script.response = head + body;

            peer_t peer( script );

            const auto task = SimpleHttpSslTaskImpl::createInstance(
                std::string( "localhost" ),
                peer.port(),
                "/probe",
                method,
                std::string() /* content */,
                http::HeadersMap()
                );

            task -> setMaxResponseSize( maxResponseSize );

            return answerOf( task );
        }

    } // simplehttp

} // utest

/**
 * @brief A response without a header field is read, however its octets are divided
 */

UTF_AUTO_TEST_CASE( SimpleHttp_AResponseWithoutFieldsTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::simplehttp;

    const auto chkRead = [](
        SAA_in          const std::string&                                      head,
        SAA_in          const std::string&                                      body,
        SAA_in          const std::size_t                                       chunkSize,
        SAA_in          const std::size_t                                       headers
        )
        -> void
    {
        utest::RawHttpResponder responder(
            head + body,
            time::milliseconds( 0 ) /* delayBeforeResponse */,
            chunkSize,
            time::milliseconds( 1 ) /* delayBetweenChunks */
            );

        const auto answer = answerOf(
            SimpleHttpGetTaskImpl::createInstance( std::string( "127.0.0.1" ), responder.port(), "/probe" )
            );

        UTF_REQUIRE( ! answer.exception );
        UTF_REQUIRE_EQUAL( 200U, answer.status );
        UTF_REQUIRE_EQUAL( answer.content, body );
        UTF_REQUIRE_EQUAL( answer.headers.size(), headers );
    };

    const std::string head( "HTTP/1.0 200 OK\r\n\r\n" );

    /*
     * The last body has what ends a head, and it stays in the body
     */

    for( const std::string body : { "", "the body", "A: 1\r\n\r\nB: 2" } )
    {
        chkRead( head, body, 0U /* chunkSize */, 0U /* headers */ );
    }

    for( std::size_t chunkSize = 1U; chunkSize <= head.size(); ++chunkSize )
    {
        chkRead( head, "the body", chunkSize, 0U /* headers */ );
    }

    /*
     * With one field the end of its line is the beginning of what ends the head
     */

    const std::string headWithAField( "HTTP/1.0 200 OK\r\nA: 1\r\n\r\n" );

    for( std::size_t chunkSize = 0U; chunkSize <= headWithAField.size(); ++chunkSize )
    {
        chkRead( headWithAField, "the body", chunkSize, 1U /* headers */ );
    }
}

/**
 * @brief An answer to HEAD, a 204 and a 304 end with their head, whatever length they state, and what comes
 * behind it is not their content
 */

UTF_AUTO_TEST_CASE( SimpleHttp_NoBodyCanFollowTests )
{
    using namespace bl;
    using namespace utest::simplehttp;

    std::vector< Transport > transports;

    transports.push_back( Transport::Cleartext );
    transports.push_back( Transport::CleartextInTwoParts );
    transports.push_back( Transport::TlsWithCloseNotify );
    transports.push_back( Transport::TlsWithoutCloseNotify );

    const std::string length( "Content-Length: 5\r\nX-Name: value\r\n\r\n" );

    const auto chkFields = []( SAA_in const Answer& answer ) -> void
    {
        UTF_REQUIRE_EQUAL( answer.content, std::string() );
        UTF_REQUIRE_EQUAL( 2U, answer.headers.size() );
        UTF_REQUIRE_EQUAL( answer.headers.at( "content-length" ), "5" );
        UTF_REQUIRE_EQUAL( answer.headers.at( "x-name" ), "value" );
    };

    const auto chkFailedWithItsStatus = [ &chkFields ](
        SAA_in          const Answer&                                           answer,
        SAA_in          const unsigned int                                      status
        )
        -> void
    {
        UTF_REQUIRE( answer.exception );
        UTF_REQUIRE_EQUAL( status, answer.status );

        chkFields( answer );

        try
        {
            cpp::safeRethrowException( answer.exception );
        }
        catch( HttpException& e )
        {
            UTF_REQUIRE( e.httpStatusCode() );
            UTF_REQUIRE_EQUAL( status, static_cast< unsigned int >( *e.httpStatusCode() ) );
        }
    };

    for( const auto transport : transports )
    {
        for( const std::string body : { "", "01234" } )
        {
            const auto answer = ask( transport, "HEAD", "HTTP/1.0 200 OK\r\n" + length, body );

            UTF_REQUIRE( ! answer.exception );
            UTF_REQUIRE_EQUAL( 200U, answer.status );

            chkFields( answer );

            chkFailedWithItsStatus( ask( transport, "HEAD", "HTTP/1.0 404 Not Found\r\n" + length, body ), 404U );
            chkFailedWithItsStatus( ask( transport, "GET", "HTTP/1.0 204 No Content\r\n" + length, body ), 204U );
            chkFailedWithItsStatus( ask( transport, "GET", "HTTP/1.0 304 Not Modified\r\n" + length, body ), 304U );
        }

        /*
         * What comes behind the head counts against the largest size, although it is dropped
         */

        UTF_REQUIRE( ! ask( transport, "HEAD", "HTTP/1.0 200 OK\r\n" + length, "01234", 5U ).exception );

        const auto tooLarge = ask( transport, "HEAD", "HTTP/1.0 200 OK\r\n" + length, "01234", 4U );

        UTF_REQUIRE( tooLarge.exception );

        UTF_REQUIRE_THROW_MESSAGE(
            cpp::safeRethrowException( tooLarge.exception ),
            UnexpectedException,
            "The HTTP response body is larger than the maximum of 4 bytes"
            );

        /*
         * The control: the same head is the beginning of a truncated response where a body belongs to it
         */

        UTF_REQUIRE( ask( transport, "GET", "HTTP/1.0 200 OK\r\n" + length, "" ).exception );
        UTF_REQUIRE( ask( transport, "GET", "HTTP/1.0 200 OK\r\n" + length, "0123" ).exception );

        const auto whole = ask( transport, "GET", "HTTP/1.0 200 OK\r\n" + length, "01234" );

        UTF_REQUIRE( ! whole.exception );
        UTF_REQUIRE_EQUAL( whole.content, "01234" );
    }
}

/**
 * @brief Of two lengths which differ none is taken
 */

UTF_AUTO_TEST_CASE( SimpleHttp_LengthsWhichDisagreeTests )
{
    using namespace bl;
    using namespace utest::simplehttp;

    const auto run = [](
        SAA_in          const std::string&                                      first,
        SAA_in          const std::string&                                      second,
        SAA_in          const std::string&                                      body
        )
        -> Answer
    {
        return ask(
            Transport::Cleartext,
            "GET",
            "HTTP/1.0 200 OK\r\nContent-Length: " + first + "\r\ncontent-length: " + second + "\r\n\r\n",
            body
            );
    };

    const auto chkRefused = [ &run ](
        SAA_in          const std::string&                                      first,
        SAA_in          const std::string&                                      second,
        SAA_in          const std::string&                                      body,
        SAA_in          const std::string&                                      echoed
        )
        -> void
    {
        const auto answer = run( first, second, body );

        UTF_REQUIRE( answer.exception );

        UTF_REQUIRE_THROW_MESSAGE(
            cpp::safeRethrowException( answer.exception ),
            UnexpectedException,
            "returned invalid response: " + echoed
            );

        UTF_REQUIRE_EQUAL( answer.content, std::string() );
    };

    chkRefused( "5", "2", "01234", "2" );
    chkRefused( "2", "5", "01", "5" );
    chkRefused( "5", "x", "01234", "x" );
    chkRefused( "x", "5", "01234", "x" );
    chkRefused( "0", "5", "", "5" );

    const auto answer = run( "5", "5", "01234" );

    UTF_REQUIRE( ! answer.exception );
    UTF_REQUIRE_EQUAL( answer.content, "01234" );
    UTF_REQUIRE_EQUAL( answer.headers.at( "content-length" ), "5" );
}

/**
 * @brief The target of a redirect is attached to the exception, but not in the secure mode, since it may
 * carry a secret
 */

UTF_AUTO_TEST_CASE( SimpleHttp_SecureModeHidesTheRedirectTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest::simplehttp;

    const std::string target( "https://example.invalid/next?token=TheSecret" );

    const auto run = [ &target ]( SAA_in const bool isSecureMode ) -> std::string
    {
        const auto body = "<a href=\"" + target + "\">here</a>";

        utest::RawHttpResponder responder(
            utest::RawHttpResponder::makeResponse(
                "HTTP/1.0 302 Found",
                { "Location: " + target, "Content-Length: " + std::to_string( body.size() ) },
                body
                )
            );

        const auto task =
            SimpleHttpGetTaskImpl::createInstance( std::string( "127.0.0.1" ), responder.port(), "/probe" );

        task -> isSecureMode( isSecureMode );

        const auto answer = answerOf( task );

        UTF_REQUIRE( answer.exception );
        UTF_REQUIRE_EQUAL( 302U, answer.status );

        /*
         * A caller who needs the target has it from the response in both modes
         */

        UTF_REQUIRE_EQUAL( answer.headers.at( "location" ), target );
        UTF_REQUIRE_EQUAL( answer.content, body );

        UTF_REQUIRE_EQUAL(
            ! isSecureMode,
            cpp::contains( eh::diagnostic_information( answer.exception ), "TheSecret" )
            );

        std::string redirectUrl;

        try
        {
            cpp::safeRethrowException( answer.exception );
        }
        catch( HttpException& e )
        {
            UTF_REQUIRE( e.httpRedirectUrl() );

            redirectUrl = *e.httpRedirectUrl();
        }

        return redirectUrl;
    };

    UTF_REQUIRE_EQUAL( run( false /* isSecureMode */ ), target );
    UTF_REQUIRE_EQUAL( run( true /* isSecureMode */ ), "[REDACTED]" );
}

/**
 * @brief The status code is read whatever the global locale does with digits. One which groups them by a
 * space, as a French one does, takes the space behind the code for a part of the number
 */

UTF_AUTO_TEST_CASE( SimpleHttp_NoLocaleReachesTheResponseTests )
{
    using namespace bl;
    using namespace utest::simplehttp;

    for( const char separator : { ',', ' ' } )
    {
        Answer found;
        Answer missing;

        {
            const utest::ascii::GlobalLocaleGuard guard( utest::responserules::groupingLocale( separator ) );

            found = ask( Transport::Cleartext, "GET", "HTTP/1.0 200 OK\r\nContent-Length: 2\r\n\r\n", "ok" );
            missing = ask( Transport::Cleartext, "GET", "HTTP/1.0 404 Not Found\r\n\r\n", "" );
        }

        UTF_REQUIRE( ! found.exception );
        UTF_REQUIRE_EQUAL( 200U, found.status );
        UTF_REQUIRE_EQUAL( found.content, "ok" );

        UTF_REQUIRE( missing.exception );
        UTF_REQUIRE_EQUAL( 404U, missing.status );
    }
}

#endif /* __UTEST_TESTSIMPLEHTTPRESPONSEENDS_H_ */
