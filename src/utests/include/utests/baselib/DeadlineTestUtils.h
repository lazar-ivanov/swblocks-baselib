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

#ifndef __UTEST_DEADLINETESTUTILS_H_
#define __UTEST_DEADLINETESTUTILS_H_

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/BaseIncludes.h>

#include <exception>
#include <string>

#include <utests/baselib/FailureTestUtils.h>

namespace utest
{
    /**
     * @brief What a failure says of the deadline which has cancelled the task: the text of the TimeoutException among
     * its nested causes, or one in brackets where there is none
     */

    inline auto deadlineTextOf( SAA_in_opt const std::exception_ptr& failure ) -> std::string
    {
        using namespace bl;

        std::exception_ptr link = failure;

        while( link )
        {
            const auto current = link;

            link = nullptr;

            try
            {
                cpp::safeRethrowException( current );
            }
            catch( TimeoutException& e )
            {
                return e.what();
            }
            catch( eh::exception& e )
            {
                if( const auto* const nested = eh::get_error_info< eh::errinfo_nested_exception_ptr >( e ) )
                {
                    link = *nested;
                }
            }
        }

        logFailure( failure );

        return failure ? "( a failure, and no deadline behind it )" : "( no failure )";
    }

} // utest

#endif /* __UTEST_DEADLINETESTUTILS_H_ */
