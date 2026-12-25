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

#ifndef __UTEST_BLTOOLHTTPCLIENTTESTUTILS_H_
#define __UTEST_BLTOOLHTTPCLIENTTESTUTILS_H_

#include <apps/bl-tool/commands/HttpClient.h>

#include <baselib/cmdline/CmdLineBase.h>

#include <baselib/core/Logging.h>
#include <baselib/core/BaseIncludes.h>

#include <algorithm>
#include <initializer_list>
#include <string>
#include <vector>

#include <utests/baselib/Utf.h>

/*
 * What the tests of S8.2's 'httpclient request' share (notes/plans/issues/l8-s8-2-bl-tool-command-design.md 6): a
 * bare root for the group over one transport, the run of one command line under it, and what a case reads back -
 * the log's lines and what a responder saw. utf_baselib_apps3 holds the cases over TLS and utf_baselib_apps4 those
 * over cleartext, each naming the transport policy of its own, so that each makes one session
 */

namespace utest
{
    namespace blhttpclient
    {
        /**
         * @brief A bare root for the group, so that a module includes no other command of bl-tool's tree
         */

        template
        <
            typename TRANSPORTS
        >
        class TestRootT : public bl::cmdline::CmdLineBase
        {
            bltool::GlobalOptions                                               m_globalOptions;
            bltool::commands::HttpClientT< TRANSPORTS >                         m_httpClient;

        public:

            TestRootT()
                :
                bl::cmdline::CmdLineBase( "bl-tool <commands> [options]" ),
                m_httpClient( this, m_globalOptions )
            {
            }
        };

        inline auto args( SAA_in std::initializer_list< std::string > items ) -> std::vector< std::string >
        {
            return std::vector< std::string >( items );
        }

        inline auto portText( SAA_in const unsigned short port ) -> std::string
        {
            return bl::utils::lexical_cast< std::string >( port );
        }

        /**
         * @brief Parses the arguments under a root of its own and runs the leaf, which must be 'httpclient request'
         */

        template
        <
            typename TRANSPORTS
        >
        inline void runCommand( SAA_in std::vector< std::string > commandLine )
        {
            TestRootT< TRANSPORTS > root;

            const auto command = root.parseCommandLine( commandLine );

            UTF_REQUIRE( command != nullptr );
            UTF_REQUIRE_EQUAL( command -> getFullName(), std::string( "httpclient request" ) );

            command -> execute();
        }

        /**
         * @brief What the line logger saw: each line's text, from any thread
         */

        class LogLines
        {
            BL_NO_COPY_OR_MOVE( LogLines )

        public:

            LogLines()
            {
            }

            auto logger() -> bl::Logging::line_logger_t
            {
                return [ this ](
                    SAA_in      const std::string&                              /* prefix */,
                    SAA_in      const std::string&                              text,
                    SAA_in      const bool                                      /* enableTimestamp */,
                    SAA_in      const bl::Logging::Level                        /* level */
                    )
                    -> void
                {
                    BL_MUTEX_GUARD( m_lock );

                    m_lines.push_back( text );
                };
            }

            bool has( SAA_in const std::string& line ) const
            {
                BL_MUTEX_GUARD( m_lock );

                return m_lines.end() != std::find( m_lines.begin(), m_lines.end(), line );
            }

            /**
             * @brief Whether a line begins with 'prefix' and holds 'part' too
             */

            bool hasStartingWith( SAA_in const std::string& prefix, SAA_in const std::string& part ) const
            {
                BL_MUTEX_GUARD( m_lock );

                for( const auto& line : m_lines )
                {
                    if( 0U == line.find( prefix ) && std::string::npos != line.find( part ) )
                    {
                        return true;
                    }
                }

                return false;
            }

        private:

            mutable bl::os::mutex                                               m_lock;
            std::vector< std::string >                                          m_lines;
        };

        /**
         * @brief What a responder saw, recorded on the peer's thread and read on the case's
         */

        class Seen
        {
            BL_NO_COPY_OR_MOVE( Seen )

        public:

            Seen()
            {
            }

            void add( SAA_in std::string&& what )
            {
                BL_MUTEX_GUARD( m_lock );

                m_entries.push_back( BL_PARAM_FWD( what ) );
            }

            auto entries() const -> std::vector< std::string >
            {
                BL_MUTEX_GUARD( m_lock );

                return m_entries;
            }

        private:

            mutable bl::os::mutex                                               m_lock;
            std::vector< std::string >                                          m_entries;
        };

    } // blhttpclient

} // utest

#endif /* __UTEST_BLTOOLHTTPCLIENTTESTUTILS_H_ */
