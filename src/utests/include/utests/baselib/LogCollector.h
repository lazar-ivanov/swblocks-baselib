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

#ifndef __UTEST_LOGCOLLECTOR_H_
#define __UTEST_LOGCOLLECTOR_H_

#include <baselib/core/Logging.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/Utf.h>

namespace utest
{
    /**
     * @brief Collects what is logged while it lives, from every thread, for a case which asserts what the log says and
     * at which level. None of it reaches the test's own logger, so an error does not fail the case
     */

    class LogCollector FINAL
    {
        BL_NO_COPY_OR_MOVE( LogCollector )

    private:

        typedef bl::Logging::Level                                              level_t;

        /*
         * Shared with the logger, since another thread can be in the middle of a line when this object goes
         */

        struct State
        {
            bl::os::mutex                                                       lock;
            bl::os::condition_variable                                          added;
            std::vector< std::pair< level_t, std::string > >                    lines;
        };

        const std::shared_ptr< State >                                          m_state;

        const bl::Logging::LevelPusher                                          m_level;
        const bl::Logging::LineLoggerPusher                                     m_logger;

        static auto loggerTo( SAA_in const std::shared_ptr< State >& state ) -> bl::Logging::line_logger_t
        {
            return [ state ](
                SAA_in          const std::string&                              /* prefix */,
                SAA_in          const std::string&                              text,
                SAA_in          const bool                                      /* enableTimestamp */,
                SAA_in          const level_t                                   level
                )
                -> void
            {
                BL_MUTEX_GUARD( state -> lock );

                state -> lines.push_back( std::make_pair( level, text ) );

                state -> added.notify_all();
            };
        }

        auto levelOfNoLock( SAA_in const std::string& what ) const -> level_t
        {
            for( const auto& line : m_state -> lines )
            {
                if( std::string::npos != line.second.find( what ) )
                {
                    return line.first;
                }
            }

            return bl::Logging::LL_NONE;
        }

    public:

        explicit LogCollector( SAA_in_opt const level_t level = bl::Logging::LL_DEBUG )
            :
            m_state( std::make_shared< State >() ),
            m_level( level, true /* global */ ),
            m_logger( loggerTo( m_state ) )
        {
        }

        /**
         * @brief The level of the first line which has this text in it, or LL_NONE where no line has it
         */

        auto levelOf( SAA_in const std::string& what ) const -> level_t
        {
            BL_MUTEX_GUARD( m_state -> lock );

            return levelOfNoLock( what );
        }

        bool has( SAA_in const std::string& what ) const
        {
            return bl::Logging::LL_NONE != levelOf( what );
        }

        /**
         * @brief Waits, with a bound, until a line has this text
         */

        bool waitFor( SAA_in const std::string& what ) const
        {
            bl::os::mutex_unique_lock guard( m_state -> lock );

            return m_state -> added.wait_for(
                guard,
                bl::os::chrono::seconds( 30 ),
                [ this, &what ]() -> bool
                {
                    return bl::Logging::LL_NONE != levelOfNoLock( what );
                }
                );
        }

        /**
         * @brief In how many lines this text is
         */

        auto count( SAA_in const std::string& what ) const -> std::size_t
        {
            BL_MUTEX_GUARD( m_state -> lock );

            std::size_t result = 0U;

            for( const auto& line : m_state -> lines )
            {
                result += std::string::npos != line.second.find( what ) ? 1U : 0U;
            }

            return result;
        }

        /**
         * @brief All of it, for the message of a check which fails
         */

        auto text() const -> std::string
        {
            BL_MUTEX_GUARD( m_state -> lock );

            std::string result;

            for( const auto& line : m_state -> lines )
            {
                result += line.second + "\n";
            }

            return result;
        }
    };

} // utest

#endif /* __UTEST_LOGCOLLECTOR_H_ */
