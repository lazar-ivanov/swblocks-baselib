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

#ifndef __UTEST_CHILDPROCESSTESTUTILS_H_
#define __UTEST_CHILDPROCESSTESTUTILS_H_

#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <istream>
#include <ostream>
#include <string>
#include <vector>

#if defined( __linux__ )
#include <sys/prctl.h>
#endif

#include <utests/baselib/UtfArgsParser.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * Running a case of a test module as a process of its own, for what ends the process. The child's case is skipped
 * unless it is asked for with --is-client: UTF_SKIP_UNLESS( test::UtfArgsParser::isClient(), ... ). Both cases need
 * Boost 1.59, since an older one drops the options behind the "--"
 */

namespace utest
{
    namespace childprocess
    {
        struct Result
        {
            /**
             * @brief Whether the child has ended by itself. If not, it was terminated when its time was over
             */

            bool                                                                hasEnded;
            int                                                                 exitCode;
            std::string                                                         output;

            /**
             * @brief The output for the log of the case which asks, with each line behind a prefix. Otherwise
             * utf_runlog.py takes the child's lines for those of this module, such as "Running 1 test case..."
             */

            std::string                                                         echoed;
        };

        /**
         * @brief Runs one case of this module in a child, for a minute at most, and returns what it has written to
         * either of its two streams
         */

        inline auto run( SAA_in const std::string& testCase ) -> Result
        {
            using namespace bl;

            Result result = { false /* hasEnded */, -1 /* exitCode */, std::string(), std::string() };

            std::vector< std::string > commandArguments;

            commandArguments.push_back( os::getCurrentExecutablePath() );
            commandArguments.push_back( "--run_test=" + testCase );
            commandArguments.push_back( "--log_level=error" );
            commandArguments.push_back( "--color_output=no" );
            commandArguments.push_back( "--" );
            commandArguments.push_back( "--is-client" );

            const os::process_redirect_callback_ios_t cbIos = [ &result ](
                SAA_in              const os::process_handle_t                  process,
                SAA_in_opt          std::istream*                               out,
                SAA_in_opt          std::istream*                               /* err */,
                SAA_in_opt          std::ostream*                               /* in */
                ) -> void
            {
                /*
                 * The reading ends only with the child, so the bound cannot stand behind it
                 */

                os::thread bound(
                    [ &result, process ]() -> void
                    {
                        result.hasEnded =
                            os::tryTimedAwaitTermination( process, &result.exitCode, 60 * 1000 /* timeoutMs */ );

                        if( ! result.hasEnded )
                        {
                            os::terminateProcess( process );
                        }
                    }
                    );

                BL_SCOPE_EXIT( { os::safeThreadJoin( bound ); } );

                std::string line;

                while( std::getline( *out, line ) )
                {
                    result.output += line + "\n";
                    result.echoed += "\nthe child: " + line;
                }
            };

            const auto process = os::createProcess(
                commandArguments,
                os::ProcessCreateFlags::RedirectStdout |
                    os::ProcessCreateFlags::RedirectStderr |
                    os::ProcessCreateFlags::MergeStdoutAndStderr,
                cbIos
                );

            UTF_REQUIRE( process );

            return result;
        }

        /**
         * @brief To be called by a child which ends its process on purpose, so that the system makes nothing of it: no
         * program which handles core files, and no dialog which waits for somebody
         */

        inline void endQuietly()
        {
            #if defined( __linux__ )

            /*
             * Where core_pattern is a pipe, its program is started for each crash, whatever the limit on core files
             * says
             */

            BL_CHK_ERRNO_NM( false, 0 == ::prctl( PR_SET_DUMPABLE, 0 ) );

            #elif defined( _WIN32 )

            ::SetErrorMode( SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX );

            #endif
        }

    } // childprocess

} // utest

#endif /* __UTEST_CHILDPROCESSTESTUTILS_H_ */
