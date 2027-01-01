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

#ifndef __BL_APPS_BL_TOOL_COMMANDS_HTTPCLIENTATTACH_H_
#define __BL_APPS_BL_TOOL_COMMANDS_HTTPCLIENTATTACH_H_

#include <apps/bl-tool/GlobalOptions.h>

#include <baselib/cmdline/CommandBase.h>

#include <baselib/core/BaseIncludes.h>

#include <memory>

namespace bltool
{
    namespace commands
    {
        /**
         * @brief Makes the 'httpclient' group (HttpClient.h) under the given parent, and returns it to be held for
         * as long as the tree is used (notes/plans/issues/l8-s8-2-bl-tool-command-design.md 3.7)
         *
         * Defined in bl-tool's second translation unit, src/apps/bl-tool/HttpClientCommand.cpp, so that the
         * client, which doubles whatever includes it, is compiled there alone. This declaration is all that
         * BaselibToolApp.h sees of it. It returns a std::shared_ptr< void >, made where the group's type is
         * complete, since a command's destructor is protected; and an empty one, with no group made, where the
         * client cannot build
         */

        auto attachHttpClient(
            SAA_inout       bl::cmdline::CommandBase*                   parent,
            SAA_in          const GlobalOptions&                        globalOptions
            )
            -> std::shared_ptr< void >;

    } // commands

} // bltool

#endif /* __BL_APPS_BL_TOOL_COMMANDS_HTTPCLIENTATTACH_H_ */
