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

#ifndef __UTEST_TESTLOGGINGOTHERTHREADS_H_
#define __UTEST_TESTLOGGINGOTHERTHREADS_H_

#include <baselib/core/Logging.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <atomic>
#include <cstddef>
#include <istream>
#include <ostream>
#include <string>
#include <thread>
#include <vector>

#include <utests/baselib/LoggerUtils.h>
#include <utests/baselib/UtfArgsParser.h>
#include <utests/baselib/Utf.h>

/*
 * CS-20 (notes/plans/issues/cs20-logging-thread-safety-design.md): the two logging races S8.3's ThreadSanitizer
 * pass found. T2: Logging's isEnabled( ) read the line logger without g_lock, which a swap writes under. T1: the
 * harness's two line loggers handed other threads' lines to Boost.Test, which is not thread-safe. Every case passes
 * in any build; the reds report only under ThreadSanitizer, and only at the parent
 */

namespace utest
{
    namespace loggingthreads
    {
        inline void noop()
        {
        }

        /**
         * @brief A line logger which counts the lines whose text is the case's own, and does nothing else: a
         * line another thread logs while it is pushed is not counted
         */

        inline auto countingLogger(
            SAA_inout       std::atomic< std::size_t >&                         count,
            SAA_in          const std::string&                                  ownText
            )
            -> bl::Logging::line_logger_t
        {
            return [ &count, ownText ](
                SAA_in      const std::string&                /* prefix */,
                SAA_in      const std::string&                text,
                SAA_in      const bool                        /* enableTimestamp */,
                SAA_in      const bl::Logging::Level          /* level */
                ) -> void
            {
                if( text == ownText )
                {
                    ++count;
                }
            };
        }

        /**
         * @brief Logs lines on another thread while the test's thread runs an unwrapped check in a loop
         *
         * The check is UTF_CHECK_NO_THROW, which Utf.h leaves unwrapped on purpose: a wrapped one takes
         * UtfGlobals::g_lock, as the harness's forwarders did around their Boost.Test calls, so it would be
         * serialized with them and never race. The checks start once the other thread has logged its first line,
         * so that the two overlap, and their number is fixed, so that the case's assertion count is too. The lines
         * are kept to the hundreds, since each is printed at --log_level=test_suite
         */

        inline void logOnAnotherThreadWhileChecking( SAA_in const bl::Logging::Level level )
        {
            using namespace bl;

            std::atomic< bool > logging( false );

            os::thread other(
                [ &logging, level ]() -> void
                {
                    for( std::size_t i = 0U; i < 300U; ++i )
                    {
                        if( Logging::LL_WARNING == level )
                        {
                            BL_LOG( Logging::warning(), BL_MSG() << "a warning logged on another thread, " << i );
                        }
                        else
                        {
                            BL_LOG( Logging::debug(), BL_MSG() << "a debug line logged on another thread, " << i );
                        }

                        logging.store( true );
                    }
                }
                );

            while( ! logging.load() )
            {
                std::this_thread::yield();
            }

            for( std::size_t i = 0U; i < 2000U; ++i )
            {
                UTF_CHECK_NO_THROW( noop() );
            }

            os::safeThreadJoin( other );
        }

    } // loggingthreads

} // utest

/**
 * @brief T2's red: another thread logs in a loop while the test's thread pushes and pops a LineLoggerPusher,
 * alternating between two loggers of the case's own, so that no line reaches the harness's forwarder
 *
 * At the parent isEnabled( ) read the logger without g_lock, which the swaps write under, and under
 * ThreadSanitizer that is a report. The logging thread logs again as soon as it can after each line, and holds a
 * lock no other thread takes while it waits for g_lock, so that it keeps a slot of its own. The swaps start once it
 * has logged its first line, so that the two overlap
 */

UTF_AUTO_TEST_CASE( BaseLib_LoggingLineLoggerSwapWhileLoggingTests )
{
    using namespace bl;
    using namespace utest::loggingthreads;

    const std::string ownText( "a line logged while the line logger is swapped" );

    std::atomic< std::size_t > linesA( 0U );
    std::atomic< std::size_t > linesB( 0U );

    const auto loggerA = countingLogger( linesA, ownText );
    const auto loggerB = countingLogger( linesB, ownText );

    {
        const Logging::LineLoggerPusher pushA( loggerA );

        std::atomic< bool > stop( false );
        os::mutex ownLock;

        os::thread logging(
            [ &stop, &ownLock, &ownText ]() -> void
            {
                while( ! stop.load() )
                {
                    BL_MUTEX_GUARD( ownLock );

                    BL_LOG( Logging::notify(), ownText );
                }
            }
            );

        while( 0U == linesA.load() )
        {
            std::this_thread::yield();
        }

        for( std::size_t i = 0U; i < 2000U; ++i )
        {
            const Logging::LineLoggerPusher push( 0U == i % 2U ? loggerB : loggerA );
        }

        stop.store( true );

        os::safeThreadJoin( logging );
    }

    UTF_REQUIRE( linesA.load() + linesB.load() > 0U );
}

/**
 * @brief With an empty line logger set, a line at an enabled level is dropped and nothing throws
 *
 * The emptiness test is out( )'s and outMultiLine( )'s now, under g_lock, where it was isEnabled( )'s: without it
 * the empty logger would be called, which throws, and BL_NOEXCEPT_END( ) would end the process. The line logged
 * once the empty logger is popped reaches the case's own again
 */

UTF_AUTO_TEST_CASE( BaseLib_LoggingAnEmptyLineLoggerDropsTheLineTests )
{
    using namespace bl;
    using namespace utest::loggingthreads;

    const std::string ownText( "a line the case's own logger takes" );

    std::atomic< std::size_t > lines( 0U );

    {
        const Logging::LineLoggerPusher pushCounting( countingLogger( lines, ownText ) );

        {
            const Logging::LineLoggerPusher pushEmpty( ( Logging::line_logger_t() ) );

            BL_LOG( Logging::notify(), ownText );

            BL_LOG_MULTILINE( Logging::notify(), ownText + "\n" + ownText );
        }

        BL_LOG( Logging::notify(), ownText );
    }

    UTF_REQUIRE_EQUAL( lines.load(), 1U );
}

/**
 * @brief T1's red: another thread logs debug lines while the test's thread checks; at the parent the harness's
 * forwarder handed each to Boost.Test from that thread, and under ThreadSanitizer that is a report
 */

UTF_AUTO_TEST_CASE( UtfOtherThreadsLinesStayOutOfBoostTestTests )
{
    utest::loggingthreads::logOnAnotherThreadWhileChecking( bl::Logging::LL_DEBUG );
}

/**
 * @brief The second forwarder's red: with LoggerUtils.h's warningToDebugLineLogger pushed, another thread logs
 * warnings while the test's thread checks; at the parent toDebugLineLogger( ) handed each to UTF_MESSAGE from that
 * thread, and under ThreadSanitizer that is a report
 */

UTF_AUTO_TEST_CASE( UtfDebugLineLoggerFromOtherThreadsTests )
{
    const bl::Logging::LineLoggerPusher pushDebug( &utest::warningToDebugLineLogger );

    utest::loggingthreads::logOnAnotherThreadWhileChecking( bl::Logging::LL_WARNING );
}

#if BOOST_VERSION >= 105900

/**
 * @brief The child of UtfOtherThreadsWarningFailsTheCaseTests: a warning logged on another thread, which must fail
 * this case
 *
 * It waits for the other thread to have logged before it returns, so that the line is queued in its own case and
 * reported in its own teardown. Skipped unless the parent runs it with --is-client
 */

UTF_AUTO_TEST_CASE( UtfOtherThreadsWarningChildTests )
{
    UTF_SKIP_UNLESS(
        test::UtfArgsParser::isClient(),
        "requires --is-client (the child of UtfOtherThreadsWarningFailsTheCaseTests)"
        );

    using namespace bl;

    os::thread other(
        []() -> void
        {
            BL_LOG( Logging::warning(), BL_MSG() << "a warning logged on another thread, which fails the case" );
        }
        );

    os::safeThreadJoin( other );
}

/**
 * @brief The property the harness keeps: a warning logged on another thread during a case fails that case
 *
 * It runs its own module as a child on the child case, and checks that the child exits as a run with a failed case
 * does, and that its log names the warning as an error in that case. It passes before and after CS-20: before, the
 * other thread called BOOST_ERROR itself; after, the case's teardown reports what that thread queued. The child's
 * output is written into this case's log, so that a ThreadSanitizer report in the child is seen where the pass
 * reads this module's log: each of its lines behind a prefix, and the child at --log_level=error, so that
 * utf_runlog.py reads none of it as this module's own, since its report patterns anchor at a line's start and its
 * case patterns match anywhere. Compiled where the new path is: devenv2's Boost 1.58 drops a test's options after
 * the "--"
 */

UTF_AUTO_TEST_CASE( UtfOtherThreadsWarningFailsTheCaseTests )
{
    using namespace bl;

    std::vector< std::string > commandArguments;

    commandArguments.push_back( os::getCurrentExecutablePath() );
    commandArguments.push_back( "--run_test=UtfOtherThreadsWarningChildTests" );
    commandArguments.push_back( "--log_level=error" );
    commandArguments.push_back( "--color_output=no" );
    commandArguments.push_back( "--" );
    commandArguments.push_back( "--is-client" );

    std::string output;
    std::string echoed;

    const os::process_redirect_callback_ios_t cbIos = [ &output, &echoed ](
        SAA_in              const os::process_handle_t      process,
        SAA_in_opt          std::istream*                   out,
        SAA_in_opt          std::istream*                   err,
        SAA_in_opt          std::ostream*                   in
        ) -> void
    {
        UTF_REQUIRE( process );
        UTF_REQUIRE( out );
        UTF_REQUIRE( ! err );
        UTF_REQUIRE( ! in );

        std::string line;

        while( std::getline( *out, line ) )
        {
            output += line;
            output += '\n';

            echoed += "\nthe child: ";
            echoed += line;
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

    const int exitCode = os::tryAwaitTermination( process );

    UTF_MESSAGE( BL_MSG() << "the child's output, each line behind a prefix:" << echoed );

    UTF_REQUIRE_EQUAL( exitCode, static_cast< int >( boost::exit_test_failure ) );

    UTF_REQUIRE( std::string::npos != output.find( "error: in \"UtfOtherThreadsWarningChildTests\"" ) );
    UTF_REQUIRE( std::string::npos != output.find( "a warning logged on another thread, which fails the case" ) );
}

#endif // BOOST_VERSION >= 105900

#endif /* __UTEST_TESTLOGGINGOTHERTHREADS_H_ */
