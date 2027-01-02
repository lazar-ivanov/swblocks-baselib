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

#ifndef __UTEST_TESTOWNFAILURE_H_
#define __UTEST_TESTOWNFAILURE_H_

#include <baselib/core/OwnFailure.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/BaseIncludes.h>

#include <exception>
#include <stdexcept>
#include <string>

#include <utests/baselib/Utf.h>

namespace utest
{
    namespace ownfailure
    {
        /**
         * @brief All that a failure says, but for the address of each nested one
         */

        inline auto textOf( SAA_in const std::exception_ptr& failure ) -> std::string
        {
            auto text = bl::eh::diagnostic_information( failure );

            for( ;; )
            {
                const auto begin = text.find( "[bl::eh::errinfo_nested_exception_ptr_" );

                if( std::string::npos == begin )
                {
                    return text;
                }

                text.erase( begin, text.find( '\n', begin ) - begin );
            }
        }

    } // ownfailure

} // utest

/**
 * @brief A copy says what the original says, all along the chain, and has no link in common with it which anybody
 * writes into
 */

UTF_AUTO_TEST_CASE( OwnFailure_ACopyIsWholeAndApartTests )
{
    using namespace bl;
    using namespace utest::ownfailure;

    UTF_CHECK( ! OwnFailure::copyOf( nullptr ) );

    const auto innermost = std::make_exception_ptr( std::runtime_error( "Not one of boost's" ) );

    const auto cause = std::make_exception_ptr(
        BL_EXCEPTION( TimeoutException() << eh::errinfo_nested_exception_ptr( innermost ), "It took too long" )
        );

    const auto failure = std::make_exception_ptr(
        BL_EXCEPTION(
            Http2ProtocolException()
                << eh::errinfo_http2_error_code( 11U )
                << eh::errinfo_nested_exception_ptr( cause ),
            "The connection failed"
            )
        );

    const auto text = textOf( failure );
    const auto copy = OwnFailure::copyOf( failure );

    UTF_CHECK_EQUAL( textOf( copy ), text );

    UTF_CHECK( copy != failure );
    UTF_CHECK( eh::nestedExceptionFromExceptionPtr( copy ) != cause );
    UTF_CHECK( eh::nestedExceptionFromExceptionPtr( eh::nestedExceptionFromExceptionPtr( copy ) ) == innermost );

    try
    {
        cpp::safeRethrowException( copy );
    }
    catch( Http2ProtocolException& e )
    {
        e << eh::errinfo_http_url( "of-the-copy" );
    }

    UTF_CHECK( std::string::npos != textOf( copy ).find( "of-the-copy" ) );
    UTF_CHECK_EQUAL( textOf( failure ), text );

    /*
     * One which was made without the macros. A caller asks it for its type and its code
     */

    const auto refused = asio::error::make_error_code( asio::error::connection_refused );

    auto systemError = SystemException::create( refused, "refused" );

    systemError << eh::errinfo_endpoint_port( 443U ) << eh::errinfo_nested_exception_ptr( cause );

    const auto original = std::make_exception_ptr( systemError );
    const auto copyOfIt = OwnFailure::copyOf( original );

    UTF_CHECK( copyOfIt != original );
    const auto causeOfIt = eh::nestedExceptionFromExceptionPtr( copyOfIt );

    UTF_CHECK( causeOfIt && causeOfIt != cause );

    try
    {
        cpp::safeRethrowException( copyOfIt );
    }
    catch( SystemException& e )
    {
        const auto* const port = eh::get_error_info< eh::errinfo_endpoint_port >( e );

        UTF_CHECK( refused == e.code() );
        UTF_CHECK_EQUAL( std::string( e.what() ), std::string( systemError.what() ) );
        UTF_CHECK( port && 443U == *port );
    }

    /*
     * And one which cannot be copied: what it says goes on in another
     */

    UnexpectedException plain;

    plain << eh::errinfo_message( "It cannot be copied" );

    const auto uncopyable = std::make_exception_ptr( plain );
    const auto another = OwnFailure::copyOf( uncopyable );

    UTF_CHECK( another != uncopyable );
    UTF_CHECK( std::string::npos != textOf( another ).find( "It cannot be copied" ) );

    /*
     * Such a one between two others: only that link becomes a text, and it says nothing of what stands behind it
     */

    const auto behind = std::make_exception_ptr( BL_EXCEPTION( TimeoutException(), "It took too long" ) );

    UnexpectedException between;

    between << eh::errinfo_message( "It cannot be copied" ) << eh::errinfo_nested_exception_ptr( behind );

    const auto chain = std::make_exception_ptr(
        BL_EXCEPTION(
            HttpException() << eh::errinfo_nested_exception_ptr( std::make_exception_ptr( between ) ),
            "The request failed"
            )
        );

    const auto copyOfChain = OwnFailure::copyOf( chain );
    const auto link = eh::nestedExceptionFromExceptionPtr( copyOfChain );

    UTF_REQUIRE( link && eh::nestedExceptionFromExceptionPtr( link ) );

    UTF_CHECK_THROW( cpp::safeRethrowException( copyOfChain ), HttpException );
    UTF_CHECK_THROW( cpp::safeRethrowException( link ), UnexpectedException );
    UTF_CHECK_THROW( cpp::safeRethrowException( eh::nestedExceptionFromExceptionPtr( link ) ), TimeoutException );

    UTF_CHECK( eh::nestedExceptionFromExceptionPtr( link ) != behind );

    try
    {
        cpp::safeRethrowException( link );
    }
    catch( UnexpectedException& e )
    {
        UTF_CHECK( cpp::contains( std::string( e.what() ), "It cannot be copied" ) );
        UTF_CHECK( ! cpp::contains( std::string( e.what() ), "It took too long" ) );
    }

    /*
     * For the log, what a server has sent with its GOAWAY is left out, and nothing else. Also where a link which cannot
     * be cloned stands in front of it
     */

    const auto goAway = std::make_exception_ptr(
        BL_EXCEPTION(
            Http2ProtocolException()
                << eh::errinfo_http2_error_code( 11U )
                << eh::errinfo_http2_debug_data( "the text of the server" )
                << eh::errinfo_nested_exception_ptr( behind ),
            "The server has sent a GOAWAY"
            )
        );

    UnexpectedException inFront;

    inFront << eh::errinfo_message( "It cannot be copied" ) << eh::errinfo_nested_exception_ptr( goAway );

    for( const auto& cause : { goAway, std::make_exception_ptr( inFront ) } )
    {
        const auto request = std::make_exception_ptr(
            BL_EXCEPTION( HttpException() << eh::errinfo_nested_exception_ptr( cause ), "The request failed" )
            );

        const auto logged = textOf( OwnFailure::copyForLog( request ) );

        UTF_CHECK( ! cpp::contains( logged, "the text of the server" ) );

        for( const auto& part :
            { "The request failed", "The server has sent a GOAWAY", "[REDACTED]", "It took too long" } )
        {
            UTF_CHECK( cpp::contains( logged, part ) );
        }

        UTF_CHECK_EQUAL( cause != goAway, cpp::contains( logged, "It cannot be copied" ) );

        UTF_CHECK( cpp::contains( textOf( request ), "the text of the server" ) );
        UTF_CHECK( cpp::contains( textOf( OwnFailure::copyOf( request ) ), "the text of the server" ) );
    }
}

#endif /* __UTEST_TESTOWNFAILURE_H_ */
