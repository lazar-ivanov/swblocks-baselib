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

#ifndef __UTEST_TESTPROCESSPINGERFAILURES_H_
#define __UTEST_TESTPROCESSPINGERFAILURES_H_

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/utils/Pinger.h>

#include <baselib/core/FsUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstdlib>
#include <string>

#include <utests/baselib/ChildProcessTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * A ping which fails says which command it was, how it has ended and what it has said - CS-54b of
 * notes/plans/http2-branch-review-implementation-plan.md
 */

namespace utest
{
    namespace pingerfailures
    {
        struct Failure
        {
            std::string                                                         message;
            std::string                                                         output;
            int                                                                 exitCode;
        };

        inline auto failureOf( SAA_in const std::string& host, SAA_in const int timeoutMs ) -> Failure
        {
            using namespace bl;
            using namespace bl::tasks;

            Failure result = { std::string(), std::string(), 0 };

            scheduleAndExecuteInParallel(
                [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepAll );

                    const auto task = ProcessPingerTaskImpl::createInstance< Task >( cpp::copy( host ), timeoutMs );

                    eq -> push_back( task );
                    eq -> wait( task );

                    UTF_REQUIRE( task -> isFailed() );

                    try
                    {
                        cpp::safeRethrowException( task -> exception() );
                    }
                    catch( ExternalCommandException& e )
                    {
                        const auto* const output = eh::get_error_info< eh::errinfo_external_command_output >( e );
                        const auto* const exitCode = eh::get_error_info< eh::errinfo_external_command_exit_code >( e );

                        UTF_REQUIRE( output && exitCode );

                        result.message = e.what();
                        result.output = *output;
                        result.exitCode = *exitCode;
                    }

                    eq -> forceFlushNoThrow();
                }
                );

            return result;
        }

    } // pingerfailures

} // utest

#if ! defined( _WIN32 )

/**
 * @brief The child of Tasks_ProcessPingerTellsWhyItFailedTests, whose PATH has a ping of the case's own in front
 */

UTF_AUTO_TEST_CASE( Tasks_ProcessPingerChildTests )
{
    using namespace bl;

    UTF_SKIP_UNLESS(
        test::UtfArgsParser::isClient(),
        "requires --is-client (the child of Tasks_ProcessPingerTellsWhyItFailedTests)"
        );

    fs::TmpDir tmpDir;

    const auto ping = tmpDir.path() / "ping";

    {
        const auto file = os::fopen( ping, "wb" );

        const std::string script( "#!/bin/sh\necho 'a line of the ping'\nsleep 20\n" );

        os::fwrite( file, script.c_str(), script.size() );
    }

    fs::permissions( ping, fs::perms::add_perms | fs::ExecutableFileMask );

    const auto path = tmpDir.path().string() + ":" + os::getEnvironmentVariable( "PATH" );

    os::setEnvironmentVariable( "PATH", path );

    const auto started = time::microsec_clock::universal_time();

    const auto failure = utest::pingerfailures::failureOf( "localhost", 500 /* timeoutMs */ );

    UTF_CHECK( time::microsec_clock::universal_time() - started < time::seconds( 10 ) );

    UTF_CHECK( cpp::contains( failure.message, "'ping'" ) );
    UTF_CHECK( cpp::contains( failure.message, "'localhost'" ) );
    UTF_CHECK( cpp::contains( failure.message, "did not end in time" ) );
    UTF_CHECK( cpp::contains( failure.output, "a line of the ping" ) );
    UTF_CHECK_EQUAL( failure.exitCode, -1 );
}

#endif // ! defined( _WIN32 )

UTF_AUTO_TEST_CASE( Tasks_ProcessPingerTellsWhyItFailedTests )
{
    using namespace bl;

    /*
     * No ping takes such a name, and each says so at once
     */

    const auto failure = utest::pingerfailures::failureOf( "a b", 10000 /* timeoutMs */ );

    UTF_CHECK( cpp::contains( failure.message, "ping" ) );
    UTF_CHECK( cpp::contains( failure.message, "'a b'" ) );
    UTF_CHECK( cpp::contains( failure.message, "has failed" ) );
    UTF_CHECK( ! failure.output.empty() );
    UTF_CHECK( 0 != failure.exitCode && -1 != failure.exitCode );

    #if ! defined( _WIN32 )

    const auto child = utest::childprocess::run( "Tasks_ProcessPingerChildTests" );

    UTF_MESSAGE( BL_MSG() << "the child says:" << child.echoed );

    UTF_CHECK( child.hasEnded );
    UTF_CHECK_EQUAL( child.exitCode, 0 );

    #endif // ! defined( _WIN32 )
}

#endif /* __UTEST_TESTPROCESSPINGERFAILURES_H_ */
