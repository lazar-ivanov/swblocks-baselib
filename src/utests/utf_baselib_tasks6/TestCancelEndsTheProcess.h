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

#ifndef __UTEST_TESTCANCELENDSTHEPROCESS_H_
#define __UTEST_TESTCANCELENDSTHEPROCESS_H_

#include <baselib/tasks/ExecutionQueueImpl.h>
#include <baselib/tasks/TaskBase.h>

#include <baselib/core/BaseIncludes.h>

#include <memory>

#include <utests/baselib/ChildProcessTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * A cancelTask( ) which throws anything but a refusal of the system is a defect of its task, and ends the process -
 * CS-51 of notes/plans/http2-branch-review-implementation-plan.md, whose case needs the child process of CS-53
 */

namespace utest
{
    namespace cancelendstheprocess
    {
        template
        <
            typename E = void
        >
        class DefectiveCancelT : public bl::tasks::TaskBase
        {
            BL_CTR_DEFAULT( DefectiveCancelT, protected )
            BL_DECLARE_OBJECT_IMPL( DefectiveCancelT )

        protected:

            virtual void scheduleTask( SAA_in const std::shared_ptr< bl::tasks::ExecutionQueue >& eq ) OVERRIDE
            {
                BL_UNUSED( eq );
            }

            virtual void cancelTask() OVERRIDE
            {
                BL_THROW(
                    bl::UnexpectedException() << bl::eh::errinfo_string_value( "<the info of the defect>" ),
                    "a defect of the cancel"
                    );
            }
        };

        typedef bl::om::ObjectImpl< DefectiveCancelT<> >                        DefectiveCancel;

    } // cancelendstheprocess

} // utest

/**
 * @brief The child of TaskBase_AnotherFailureOfACancelEndsTheProcessTests
 */

UTF_AUTO_TEST_CASE( TaskBase_AnotherFailureOfACancelChildTests )
{
    using namespace bl;
    using namespace bl::tasks;

    UTF_SKIP_UNLESS(
        test::UtfArgsParser::isClient(),
        "requires --is-client (the child of TaskBase_AnotherFailureOfACancelEndsTheProcessTests)"
        );

    utest::childprocess::endQuietly();

    const auto eq = om::lockDisposable( ExecutionQueueImpl::createInstance< ExecutionQueue >() );
    const auto task = utest::cancelendstheprocess::DefectiveCancel::createInstance< Task >();

    eq -> push_back( task );

    task -> requestCancel();

    UTF_FAIL( "the process goes on" );
}

UTF_AUTO_TEST_CASE( TaskBase_AnotherFailureOfACancelEndsTheProcessTests )
{
    using namespace bl;

    const auto child = utest::childprocess::run( "TaskBase_AnotherFailureOfACancelChildTests" );

    UTF_MESSAGE( BL_MSG() << "the child says:" << child.echoed );

    UTF_CHECK( child.hasEnded );
    UTF_CHECK( 0 != child.exitCode );

    UTF_CHECK( cpp::contains( child.output, "a defect of the cancel" ) );
    UTF_CHECK( cpp::contains( child.output, "<the info of the defect>" ) );
    UTF_CHECK( ! cpp::contains( child.output, "the process goes on" ) );
}

#endif /* __UTEST_TESTCANCELENDSTHEPROCESS_H_ */
