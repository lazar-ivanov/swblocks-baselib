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

#ifndef __APPS_BLTOOL_COMMANDS_STANDARDOUTPUT_H_
#define __APPS_BLTOOL_COMMANDS_STANDARDOUTPUT_H_

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/Logging.h>
#include <baselib/core/BaseIncludes.h>

#include <iostream>
#include <string>

namespace bltool
{
    namespace commands
    {
        /**
         * @brief Fails a command whose result went to standard output and could not be written there
         *
         * The stream keeps its failure, so this is also for a result which went there by the log, as most of them do.
         * Standard output which takes something and cannot hand it on, as with a full disk, says so only when it is
         * flushed
         */

        inline void chkStandardOutput( SAA_in const char* what )
        {
            std::cout.flush();

            BL_CHK_USER(
                false,
                ! std::cout.fail(),
                BL_MSG()
                    << what
                    << " could not be written to standard output"
                );
        }

        /**
         * @brief The line logger of the program, which writes to standard output. Where that could not be written, an
         * error or a warning goes to standard error as well, or nobody would see why a command has failed
         *
         * No other line does. The result of a command is a line of the log too, and that can be a private key
         */

        inline void logLine(
            SAA_in          const std::string&                                  prefix,
            SAA_in          const std::string&                                  text,
            SAA_in          const bool                                          enableTimestamp,
            SAA_in          const bl::Logging::Level                            level
            )
        {
            using bl::Logging;

            BL_STDIO_TEXT(
                {
                    Logging::defaultLineLoggerNoLock( prefix, text, enableTimestamp, level );

                    if( std::cout.fail() && ( Logging::LL_ERROR == level || Logging::LL_WARNING == level ) )
                    {
                        Logging::defaultLineLoggerNoLock(
                            prefix,
                            text,
                            enableTimestamp,
                            level,
                            true /* addNewLine */,
                            std::cerr
                            );
                    }
                }
                );
        }

    } // commands

} // bltool

#endif /* __APPS_BLTOOL_COMMANDS_STANDARDOUTPUT_H_ */
