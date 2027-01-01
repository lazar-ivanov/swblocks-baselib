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

#ifndef __UTEST_SIMPLEHTTP2TESTUTILS_H_
#define __UTEST_SIMPLEHTTP2TESTUTILS_H_

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <vector>

#include <utests/baselib/Utf.h>

/************************************************************************
 * The helpers the compatibility facade's cases share (httpclient/SimpleHttp2Task.h, S8.1)
 *
 * They live here and not in a module directory because two modules run the facade - utf_baselib_h2client14, its
 * cases over TLS, and utf_baselib_h2client15, its cases over cleartext - split by transport so that each instantiates
 * one session only, and a test header may never be included across module directories (src/utests/AGENTS.md)
 */

namespace utest
{
    namespace facade
    {
        /**
         * @brief Runs one task to completion; the queue keeps it, so a case can look at how it ended
         */

        inline void runTask( SAA_in const bl::om::ObjPtr< bl::tasks::Task >& task )
        {
            using namespace bl;
            using namespace bl::tasks;

            scheduleAndExecuteInParallel(
                [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepAll );

                    eq -> push_back( task );

                    eq -> wait( task );
                }
                );
        }

        /**
         * @brief Why a task failed, or an empty string - a function and not a UTF macro argument, since UTF_FAIL
         * takes the globals lock before it evaluates its message ( Utf.h )
         */

        inline auto failureText( SAA_in const bl::om::ObjPtr< bl::tasks::Task >& task ) -> std::string
        {
            if( ! task -> isFailed() )
            {
                return std::string();
            }

            return bl::eh::diagnostic_information( task -> exception() );
        }

        inline void requireSucceeded( SAA_in const bl::om::ObjPtr< bl::tasks::Task >& task )
        {
            const auto text = failureText( task );

            if( ! text.empty() )
            {
                UTF_FAIL( "the facade task failed: " + text );
            }
        }

        /**
         * @brief What a peer saw, kept for the case to assert on, with a bounded wait for the n-th of it
         *
         * A peer records before it sends its response, which the task must receive before it completes, so a case
         * which reads this after its task has completed reads every record; waitFor( ) is for a case which acts
         * while the task is still running, a cancel for instance
         */

        class SeenRequests
        {
            BL_NO_COPY_OR_MOVE( SeenRequests )

        public:

            SeenRequests()
            {
            }

            void add( SAA_in std::string&& what )
            {
                BL_MUTEX_GUARD( m_lock );

                m_seen.push_back( BL_PARAM_FWD( what ) );

                m_cv.notify_all();
            }

            auto seen() const -> std::vector< std::string >
            {
                BL_MUTEX_GUARD( m_lock );

                return m_seen;
            }

            bool waitFor( SAA_in const std::size_t count ) const
            {
                bl::os::mutex_unique_lock guard( m_lock );

                return m_cv.wait_for(
                    guard,
                    bl::os::chrono::seconds( 60 ),
                    [ this, count ]() -> bool
                    {
                        return m_seen.size() >= count;
                    }
                    );
            }

        private:

            mutable bl::os::mutex                                               m_lock;
            mutable bl::os::condition_variable                                  m_cv;
            std::vector< std::string >                                          m_seen;
        };

        /**
         * @brief The text of what a task failed with, for a case to match a message in
         */

        inline auto messageOf( SAA_in const bl::om::ObjPtr< bl::tasks::Task >& task ) -> std::string
        {
            try
            {
                bl::cpp::safeRethrowException( task -> exception() );
            }
            catch( std::exception& e )
            {
                return e.what();
            }

            return std::string();
        }

    } // facade

} // utest

#endif /* __UTEST_SIMPLEHTTP2TESTUTILS_H_ */
