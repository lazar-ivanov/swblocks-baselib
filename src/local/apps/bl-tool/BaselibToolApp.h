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

#ifndef __APPS_BLTOOL_BASELIBTOOLAPP_H_
#define __APPS_BLTOOL_BASELIBTOOLAPP_H_

#include <apps/bl-tool/CmdLine.h>
#include <apps/bl-tool/commands/HttpClientAttach.h>
#include <apps/bl-tool/commands/StandardOutput.h>

#include <baselib/cmdline/CmdLineAppBase.h>

#include <baselib/crypto/TrustedRoots.h>

#include <baselib/http/Globals.h>

#include <baselib/core/AppInitDone.h>
#include <baselib/core/Logging.h>
#include <baselib/core/BaseIncludes.h>

namespace bltool
{
    /**
     * @brief class BaselibToolApp
     */

    template
    <
        typename E = void
    >
    class BaselibToolAppT
    {
        BL_DECLARE_STATIC( BaselibToolAppT )

        /**
         * @brief class BaselibToolAppImpl
         */

        template
        <
            typename E2 = void
        >
        class BaselibToolAppImplT : public bl::cmdline::CmdLineAppBase< BaselibToolAppImplT< E2 > >
        {
            BL_CTR_DEFAULT( BaselibToolAppImplT, public )
            BL_NO_COPY_OR_MOVE( BaselibToolAppImplT )

        public:

            typedef bl::cmdline::CmdLineAppBase< BaselibToolAppImplT< E2 > > base_type;

            void appMain(
                SAA_in                      std::size_t                 argc,
                SAA_in_ecount( argc )       const char* const*          argv
                )
            {
                CmdLine cmdLine;

                /*
                 * The HTTP client's group, made in bl-tool's second translation unit and attached to the tree
                 * before it is parsed (commands/HttpClientAttach.h); declared after the tree, so that it leaves
                 * the tree before the tree is destroyed
                 */

                const auto httpClient = commands::attachHttpClient( &cmdLine, cmdLine.getGlobalOptions() );

                /*
                 * An invalid command line is CmdLineAppBase::main( )'s to report: it logs a po::error as "Invalid
                 * command line: " and its message, and a UserMessageException as its message, as this function did,
                 * and it also sets the exit code to ERROR_CODE_DEFAULT, where catching them here exited 0
                 */

                const auto command = cmdLine.parseCommandLine( argc, argv );

                bl::Logging::setLevel(
                    cmdLine.getGlobalOptions().m_debug.getValue()
                        ? static_cast< int >( bl::Logging::LL_DEBUG )
                        : bl::Logging::LL_DEFAULT
                    );

                cmdLine.executeCommand( command );
            }
        };

        typedef BaselibToolAppImplT<> BaselibToolAppImpl;

    public:

        static int main(
            SAA_in                          std::size_t                 argc,
            SAA_in_ecount( argc )           const char* const*          argv
            )
        {
            const bl::Logging::LineLoggerPusher pushLogger( &commands::logLine );

            bl::crypto::initGlobalTrustedRootsCallback( &bl::crypto::detail::TrustedRoots::initAllGlobalTrustedRoots );

            BaselibToolAppImpl app;

            return app.main( argc, argv );
        }
    };

    typedef BaselibToolAppT<> BaselibToolApp;

} // bltool

#endif /* __APPS_BLTOOL_BASELIBTOOLAPP_H_ */
