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
#ifndef __UTEST_TESTHTTPCLIENTREQUESTTASKCAUSE_H_
#define __UTEST_TESTHTTPCLIENTREQUESTTASKCAUSE_H_

#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/HttpClientRequestTask.h>

#include <baselib/tasks/Task.h>
#include <baselib/tasks/TaskBase.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <exception>
#include <string>

#include <utests/baselib/HttpClientRequestTaskTestUtils.h>
#include <utests/baselib/Utf.h>

namespace utest
{
    namespace requesttaskcause
    {
        using namespace utest::requesttask;

        /**
         * @brief A connection which is a task as well, as each driver is. It is never run: a case says what it failed
         * with
         */

        template
        <
            typename E = void
        >
        class TaskConnectionT :
            public bl::tasks::SimpleTaskBase,
            public ProbeConnectionT< E >
        {
        private:

            BL_DECLARE_OBJECT_IMPL( TaskConnectionT )

            BL_QITBL_BEGIN()
                BL_QITBL_ENTRY( ClientConnection )
                BL_QITBL_ENTRY_CHAIN_BASE( bl::tasks::SimpleTaskBase )
            BL_QITBL_END( bl::tasks::Task )

        protected:

            TaskConnectionT( SAA_in_opt const bool isSubmitRefused = false )
                :
                ProbeConnectionT< E >( NegotiatedProtocol::fromAlpn( "h2" ), isSubmitRefused )
            {
            }

            virtual void onExecute() NOEXCEPT OVERRIDE
            {
            }
        };

        typedef bl::om::ObjectImpl< TaskConnectionT<> >                         TaskConnection;

        /**
         * @brief What a request has chained to its failure, or null, when the connection gives this cause for the
         * end of the stream, if any, and its own task has this failure, if any
         */

        inline auto chainedAfter(
            SAA_in_opt      const std::exception_ptr&                           cause,
            SAA_in_opt      const std::exception_ptr&                           connectionFailure
            )
            -> std::exception_ptr
        {
            using namespace bl;
            using namespace bl::httpclient;

            const auto errorCode = eh::errc::make_error_code( eh::errc::protocol_error );

            const auto connection = TaskConnection::createInstance();

            om::qi< tasks::Task >( connection ) -> exception( connectionFailure );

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

            runTask(
                task,
                [ & ]() -> void
                {
                    connection -> waitFor( "submit" );

                    if( cause )
                    {
                        connection -> deliverFailure( cause );
                    }

                    connection -> deliverClosed( errorCode );
                }
                );

            UTF_REQUIRE( task -> isFailed() );

            /*
             * The answer stays the request's own
             */

            UTF_CHECK_EQUAL( messageOf( task ), std::string( "The HTTP request failed" ) );

            std::exception_ptr result;

            try
            {
                cpp::safeRethrowException( task -> exception() );
            }
            catch( HttpException& e )
            {
                const auto* const code = eh::get_error_info< eh::errinfo_error_code >( e );

                UTF_CHECK( code && errorCode == *code );

                const auto* const nested = eh::get_error_info< eh::errinfo_nested_exception_ptr >( e );

                if( nested )
                {
                    result = *nested;

                    /*
                     * A null one could not be printed
                     */

                    UTF_CHECK( result );
                }
            }

            return result;
        }

    } // requesttaskcause

} // utest

/**
 * @brief What the connection says of the stream is chained to the failure of the request. Where it says nothing the
 * failure of its own task is, and where there is none nothing is
 */

UTF_AUTO_TEST_CASE( HttpClientRequestTask_TheStreamsReasonIsChainedTests )
{
    using namespace bl;
    using namespace utest::requesttaskcause;

    const auto cause = std::make_exception_ptr( BL_EXCEPTION( Http2StreamException(), "The case says why" ) );
    const auto failure = std::make_exception_ptr( BL_EXCEPTION( UnexpectedException(), "The connection failed" ) );

    UTF_CHECK( cause == chainedAfter( cause, nullptr ) );
    UTF_CHECK( cause == chainedAfter( cause, failure ) );
    UTF_CHECK( nullptr == chainedAfter( nullptr, nullptr ) );

    /*
     * The failure of the connection's task goes to every request which was on it, so each has a copy
     */

    const auto chained = chainedAfter( nullptr, failure );

    UTF_REQUIRE( chained );
    UTF_CHECK( failure != chained );
    UTF_CHECK_EQUAL( eh::diagnostic_information( chained ), eh::diagnostic_information( failure ) );
}

#endif /* __UTEST_TESTHTTPCLIENTREQUESTTASKCAUSE_H_ */
