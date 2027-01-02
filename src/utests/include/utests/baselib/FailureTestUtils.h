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

#ifndef __UTEST_FAILURETESTUTILS_H_
#define __UTEST_FAILURETESTUTILS_H_

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/Logging.h>
#include <baselib/core/BaseIncludes.h>

#include <exception>
#include <string>

#include <utests/baselib/Utf.h>

/************************************************************************
 * So that a case which fails says what has come in place of what it expected - CS-55 of
 * notes/plans/http2-branch-review-implementation-plan.md
 */

namespace utest
{
    /**
     * @brief Writes a failure to the log of the test, whole. Only for the thread of the test
     *
     * The library's formatter does not take a null
     */

    inline void logFailure( SAA_in_opt const std::exception_ptr& failure )
    {
        UTF_MESSAGE(
            failure ?
                "The failure is:\n" + bl::eh::diagnostic_information( failure ) :
                std::string( "There is no failure" )
            );
    }

    /**
     * @brief Whether the failure is of this type. Any other one goes to the log of the test
     */

    template
    <
        typename EXCEPTION
    >
    inline bool isFailureOf( SAA_in_opt const std::exception_ptr& failure )
    {
        if( failure )
        {
            try
            {
                std::rethrow_exception( failure );
            }
            catch( EXCEPTION& )
            {
                return true;
            }
            catch( ... )
            {
                /*
                 * Another one, which the caller still has
                 */
            }
        }

        logFailure( failure );

        return false;
    }

    /**
     * @brief For a cancel without which a wait does not end. Where the system refuses it, which only Windows does, what
     * runs on the socket is ended by its close
     *
     * Only where nobody else uses the socket meanwhile, as in a peer which runs on one thread
     */

    template
    <
        typename CANCELABLE
    >
    inline void cancelOrClose( SAA_inout CANCELABLE& cancelable )
    {
        bl::eh::error_code ec;

        cancelable.cancel( ec );

        if( ! ec )
        {
            return;
        }

        BL_LOG(
            bl::Logging::debug(),
            BL_MSG()
                << "A cancel was refused, and the socket is closed: "
                << bl::eh::errorCodeToString( ec )
            );

        /*
         * The handle is gone whatever this says
         */

        cancelable.close( ec );
    }

} // utest

#endif /* __UTEST_FAILURETESTUTILS_H_ */
