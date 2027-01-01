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

#ifndef __UTEST_TESTHTTPCLIENTREQUESTTASKSUBMIT_H_
#define __UTEST_TESTHTTPCLIENTREQUESTTASKSUBMIT_H_

#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/HttpClientRequestTask.h>

#include <baselib/tasks/Task.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <exception>
#include <new>
#include <string>

#include <utests/baselib/HttpClientRequestTaskTestUtils.h>
#include <utests/baselib/Utf.h>

namespace utest
{
    namespace requesttasksubmit
    {
        using namespace utest::requesttask;

        /**
         * @brief Runs one request over a connection whose submit( ) throws, and says what the pool was told
         *
         * Whatever was thrown is what the request fails with. It is not marked for a retry, and it is the
         * task's own failure, so that no session sends the request again and the exception is lost
         */

        inline auto outcomeAfter(
            SAA_in          const std::exception_ptr&                           failure,
            SAA_in          const std::string&                                  expectedMessage
            )
            -> std::string
        {
            using namespace bl;
            using namespace bl::httpclient;

            const auto connection = ProbeConnection::createInstance(
                NegotiatedProtocol::fromAlpn( "h2" ),
                false /* isSubmitRefused */
                );

            connection -> throwOnSubmit( failure );

            const auto pool = ProbePool::createInstance(
                om::qi< ClientConnection >( connection ),
                true /* isAnswered */
                );

            const auto taskImpl = HttpClientRequestTaskImpl::createInstance(
                makeRequest(),
                makeKey(),
                om::qi< ConnectionPool >( pool )
                );

            const auto task = om::qi< tasks::Task >( taskImpl );

            runTask( task, []() -> void {} );

            UTF_REQUIRE( task -> isFailed() );

            const auto message = messageOf( task );

            UTF_CHECK_EQUAL( message, expectedMessage );
            UTF_CHECK( ! taskImpl -> isRetryable() );
            UTF_CHECK( taskImpl -> isOwnFailure() );

            UTF_REQUIRE( pool -> waitForRelease() );
            UTF_REQUIRE_EQUAL( pool -> releases().size(), 1U );

            return pool -> releases()[ 0U ];
        }

    } // requesttasksubmit

} // utest

/**
 * @brief Only a request which is at fault leaves the connection in the pool
 *
 * The drivers have two exceptions which say so. After any other one nobody knows what state the driver is
 * in
 */

UTF_AUTO_TEST_CASE( HttpClientRequestTask_OnlyARequestAtFaultSparesTheConnectionTests )
{
    using namespace bl;
    using namespace utest::requesttasksubmit;

    const std::string text( "The case throws this" );

    UTF_CHECK_EQUAL(
        outcomeAfter( std::make_exception_ptr( BL_EXCEPTION( ArgumentException(), text ) ), text ),
        std::string( "0:failed" )
        );

    UTF_CHECK_EQUAL(
        outcomeAfter( std::make_exception_ptr( BL_EXCEPTION( NotSupportedException(), text ) ), text ),
        std::string( "0:failed" )
        );

    UTF_CHECK_EQUAL(
        outcomeAfter( std::make_exception_ptr( BL_EXCEPTION( UnexpectedException(), text ) ), text ),
        std::string( "0:unusable" )
        );

    UTF_CHECK_EQUAL(
        outcomeAfter( std::make_exception_ptr( std::bad_alloc() ), std::bad_alloc().what() ),
        std::string( "0:unusable" )
        );
}

#endif /* __UTEST_TESTHTTPCLIENTREQUESTTASKSUBMIT_H_ */
