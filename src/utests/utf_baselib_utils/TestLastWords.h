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

#ifndef __UTEST_TESTLASTWORDS_H_
#define __UTEST_TESTLASTWORDS_H_

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/ThreadPoolImpl.h>
#include <baselib/core/BaseIncludes.h>

#include <exception>
#include <future>
#include <string>

#include <utests/baselib/ChildProcessTestUtils.h>
#include <utests/baselib/UtfArgsParser.h>
#include <utests/baselib/UtfConcurrent.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * What a process says when an exception meets a block or a function which may not throw, or a thread of the pool -
 * P29 of notes/plans/http2-branch-review-implementation-plan.md, CS-53 there
 */

namespace utest
{
    namespace lastwords
    {
        /**
         * @brief A failure with a code, and a cause behind it
         */

        inline void fail()
        {
            using namespace bl;

            BL_THROW(
                ArgumentException()
                    << eh::errinfo_errno( 4711 )
                    << eh::errinfo_nested_exception_ptr(
                        BL_MAKE_EXCEPTION_PTR( UnexpectedException(), "the cause of the failure" )
                        ),
                BL_MSG()
                    << "the failure itself"
                );
        }

        /**
         * @brief The same out of a function which may not throw, and has no BL_NOEXCEPT block
         */

        inline void failWhereNothingMayThrow() NOEXCEPT
        {
            fail();
        }

        inline bool has( SAA_in const std::string& text, SAA_in const std::string& part )
        {
            return std::string::npos != text.find( part );
        }

        inline void chkWhole( SAA_in const std::string& text )
        {
            UTF_CHECK( has( text, "the failure itself" ) );
            UTF_CHECK( has( text, "ArgumentException" ) );
            UTF_CHECK( has( text, "4711" ) );
            UTF_CHECK( has( text, "the cause of the failure" ) );
            UTF_CHECK( has( text, "UnexpectedException" ) );
        }

    } // lastwords

} // utest

#if BOOST_VERSION >= 105900

/**
 * @brief The children of BaseLib_TheLastWordsAreWholeTests, each of which ends its process
 */

UTF_AUTO_TEST_CASE( BaseLib_TheLastWordsChildTests )
{
    UTF_SKIP_UNLESS(
        test::UtfArgsParser::isClient(),
        "requires --is-client (the child of BaseLib_TheLastWordsAreWholeTests)"
        );

    utest::childprocess::endQuietly();

    BL_NOEXCEPT_BEGIN()

    utest::lastwords::fail();

    BL_NOEXCEPT_END()
}

UTF_AUTO_TEST_CASE( BaseLib_TheLastWordsOfAFunctionChildTests )
{
    UTF_SKIP_UNLESS(
        test::UtfArgsParser::isClient(),
        "requires --is-client (the child of BaseLib_TheLastWordsAreWholeTests)"
        );

    utest::childprocess::endQuietly();

    utest::lastwords::failWhereNothingMayThrow();
}

UTF_AUTO_TEST_CASE( BaseLib_TheLastWordsOfAPoolChildTests )
{
    using namespace bl;

    UTF_SKIP_UNLESS(
        test::UtfArgsParser::isClient(),
        "requires --is-client (the child of BaseLib_TheLastWordsAreWholeTests)"
        );

    utest::childprocess::endQuietly();

    const auto pool = om::lockDisposable(
        ThreadPoolImpl::createInstance< ThreadPool >( os::AbstractPriority::Normal, 1U /* threadsCount */ )
        );

    pool -> aioService().post( &utest::lastwords::fail );

    /*
     * The process ends meanwhile
     */

    std::promise< void > never;

    never.get_future().wait();
}

UTF_AUTO_TEST_CASE( BaseLib_TheLastWordsBesideAWriterChildTests )
{
    using namespace bl;

    UTF_SKIP_UNLESS(
        test::UtfArgsParser::isClient(),
        "requires --is-client (the child of BaseLib_TheLastWordsAreWholeTests)"
        );

    utest::childprocess::endQuietly();

    /*
     * Another thread is in the middle of a line, and stays there
     */

    utest::TestSignal isWriting;
    std::promise< void > never;

    const os::thread writer(
        [ &isWriting, &never ]() -> void
        {
            stdioText(
                [ &isWriting, &never ]() -> void
                {
                    isWriting.signal();

                    never.get_future().wait();
                }
                );
        }
        );

    BL_NOEXCEPT_BEGIN()

    BL_CHK( false, isWriting.wait(), BL_MSG() << "The other thread does not write" );

    utest::lastwords::fail();

    BL_NOEXCEPT_END()
}

/**
 * @brief The last words of a process have the whole failure: its type, its text, its code, and its causes. The first
 * line is what it always was
 */

UTF_AUTO_TEST_CASE( BaseLib_TheLastWordsAreWholeTests )
{
    using namespace bl;
    using namespace utest::lastwords;

    std::string text;

    try
    {
        fail();
    }
    catch( ArgumentException& e )
    {
        text = eh::unrecoverableErrorText( e );
    }

    chkWhole( text );

    const auto chkChild = [](
        SAA_in      const std::string&                                      testCase,
        SAA_in      const std::string&                                      place,
        SAA_in      const std::string&                                      words
        )
        -> void
    {
        const auto child = utest::childprocess::run( testCase );

        UTF_MESSAGE( BL_MSG() << testCase << " says:" << child.echoed );

        UTF_CHECK( child.hasEnded );
        UTF_CHECK( 0 != child.exitCode );

        const auto pos = child.output.find( "ERROR: RIP: Unrecoverable error has occurred at " );

        UTF_REQUIRE( std::string::npos != pos );

        const auto firstLine = child.output.substr( pos, child.output.find( '\n', pos ) - pos );

        UTF_CHECK( has( firstLine, place ) );
        UTF_CHECK( has( firstLine, ": " + words ) );

        chkWhole( child.output.substr( pos ) );
    };

    chkChild( "BaseLib_TheLastWordsChildTests", "TestLastWords.h(", "the failure itself" );

    chkChild(
        "BaseLib_TheLastWordsOfAFunctionChildTests",
        "OSImplPlatformCommon.h(",
        "Exception handling failure"
        );

    chkChild(
        "BaseLib_TheLastWordsOfAPoolChildTests",
        "ThreadPoolImpl.h(",
        "An exception was caught in a thread pool thread"
        );

    /*
     * They wait for nobody, and have no number of the line then
     */

    chkChild( "BaseLib_TheLastWordsBesideAWriterChildTests", "TestLastWords.h: ", "the failure itself" );
}

#endif // BOOST_VERSION >= 105900

#endif /* __UTEST_TESTLASTWORDS_H_ */
