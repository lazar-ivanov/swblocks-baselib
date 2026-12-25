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

/*
 * bl-tool's second translation unit: the HTTP client's command group, attached to the tree at run time (S8.2,
 * notes/plans/issues/l8-s8-2-bl-tool-command-design.md 3.7). The client doubles whatever includes it, so it is
 * compiled here alone, and BaselibToolMain.cpp's unit and the tests of the tree do not carry it
 *
 * NEVER INCLUDE CmdLine.h HERE: its CmdLineStrings.h defines two pointers with external linkage, which a second
 * translation unit would duplicate at link time
 *
 * The client builds on devenv7 and later only: its stranded streams need Boost 1.72 and its connections OpenSSL
 * 1.1.1. The guard draws the line the devenv7_only marker draws for its test modules (projects/make/common.mk);
 * BL_DEVENV_VERSION is the project makefiles' define, read in this source and in none of the command's headers,
 * and devenv2 defines none
 */

#include <apps/bl-tool/commands/HttpClientAttach.h>

#if defined( BL_DEVENV_VERSION ) && BL_DEVENV_VERSION >= 7
#include <apps/bl-tool/commands/HttpClient.h>
#endif

namespace bltool
{
    namespace commands
    {
        auto attachHttpClient(
            SAA_inout       bl::cmdline::CommandBase*                   parent,
            SAA_in          const GlobalOptions&                        globalOptions
            )
            -> std::shared_ptr< void >
        {
#if defined( BL_DEVENV_VERSION ) && BL_DEVENV_VERSION >= 7
            return std::make_shared< HttpClient >( parent, globalOptions );
#else
            BL_UNUSED( parent );
            BL_UNUSED( globalOptions );

            return std::shared_ptr< void >();
#endif
        }

    } // commands

} // bltool
