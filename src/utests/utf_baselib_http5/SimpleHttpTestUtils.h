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

#ifndef __UTEST_SIMPLEHTTPTESTUTILS_H_
#define __UTEST_SIMPLEHTTPTESTUTILS_H_

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <exception>
#include <string>

#include <utests/baselib/RawHttpResponder.h>
#include <utests/baselib/Utf.h>

/*
 * What this module's cases on http/SimpleHttpTask.h share
 */

namespace utest
{
    namespace simplehttp
    {
        inline std::string okResponse()
        {
            return RawHttpResponder::makeResponse( "HTTP/1.0 200 OK", { "Content-Length: 2" }, "ok" );
        }

        /**
         * @brief Runs the task to its end
         *
         * @returns what it failed with, or nullptr if it succeeded
         */

        template
        <
            typename TASK
        >
        inline std::exception_ptr runToTheEnd( SAA_in const bl::om::ObjPtr< TASK >& taskImpl )
        {
            const auto task = bl::om::qi< bl::tasks::Task >( taskImpl );

            bl::tasks::scheduleAndExecuteInParallel(
                [ &task ]( SAA_in const bl::om::ObjPtr< bl::tasks::ExecutionQueue >& eq ) -> void
                {
                    eq -> setOptions( bl::tasks::ExecutionQueue::OptionKeepAll );

                    eq -> push_back( task );

                    ( void ) eq -> pop( true /* wait */ );
                }
                );

            return task -> exception();
        }

    } // simplehttp

} // utest

#endif /* __UTEST_SIMPLEHTTPTESTUTILS_H_ */
