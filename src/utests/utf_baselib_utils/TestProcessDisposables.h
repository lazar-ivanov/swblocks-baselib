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

#ifndef __UTEST_TESTPROCESSDISPOSABLES_H_
#define __UTEST_TESTPROCESSDISPOSABLES_H_

#include <baselib/core/AppInitDone.h>
#include <baselib/core/ProcessDisposables.h>
#include <baselib/core/ThreadPool.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/UtfArgsParser.h>
#include <utests/baselib/Utf.h>

/*
 * bl::ProcessDisposables, core/ProcessDisposables.h - the process-default objects which an owning
 * AppInitDone disposes before its thread pools (notes/plans/issues/l8-s8-1-compatibility-facade-
 * design.md 3.4 and 3.8). Its rules are checked on an instance of the case's own, so that the
 * process's registry, which the test fixture's AppInitDone owns, is never closed; the process's
 * registry itself is only observed
 */

namespace utest
{
    namespace processdisposables
    {
        /**
         * @brief A disposable which appends its tag to a log the case owns, so that the order of
         * disposal is what the assertions read
         *
         * Given a registry, it also asks it from inside its own dispose( ) whether it is open, and
         * whether it keeps another object: disposeAll( ) closes the registry before it disposes
         * anything and disposes outside its lock, so the answers are "closed" and "refused", and
         * asking does not deadlock
         */

        template
        <
            typename E = void
        >
        class RecordingDisposableT : public bl::om::Disposable
        {
            BL_DECLARE_OBJECT_IMPL_ONEIFACE( RecordingDisposableT, bl::om::Disposable )

        protected:

            std::vector< std::string >&                                         m_log;
            const std::string                                                   m_tag;
            bl::ProcessDisposables* const                                       m_registry;

            RecordingDisposableT(
                SAA_inout       std::vector< std::string >&                     log,
                SAA_in          std::string                                     tag,
                SAA_in_opt      bl::ProcessDisposables*                         registry = nullptr
                )
                :
                m_log( log ),
                m_tag( std::move( tag ) ),
                m_registry( registry )
            {
            }

        public:

            virtual void dispose() OVERRIDE
            {
                m_log.push_back( m_tag );

                if( m_registry )
                {
                    m_log.push_back( m_registry -> isOpen() ? "open" : "closed" );

                    auto late =
                        bl::om::ObjectImpl< RecordingDisposableT >::template createInstance< bl::om::Disposable >(
                            m_log,
                            m_tag + "-late"
                            );

                    m_log.push_back( m_registry -> tryAdd( std::move( late ) ) ? "kept" : "refused" );
                }
            }
        };

        typedef bl::om::ObjectImpl< RecordingDisposableT<> > RecordingDisposableImpl;

        inline auto recording(
            SAA_inout       std::vector< std::string >&                         log,
            SAA_in          const std::string&                                  tag,
            SAA_in_opt      bl::ProcessDisposables*                             registry = nullptr
            )
            -> bl::om::ObjPtr< bl::om::Disposable >
        {
            return RecordingDisposableImpl::createInstance< bl::om::Disposable >( log, tag, registry );
        }

        /**
         * @brief A disposable for the process's registry, which the test fixture's AppInitDone
         * disposes at the binary's end, after the test tree: there it asserts that both default
         * pools are still set, so that a registry disposed after a pool ends the run
         *
         * BL_RT_ASSERT rather than a UTF assertion, since nothing is under test by then. And if the
         * fixture's AppInitDone never disposes the registry, the object is still held at exit, and
         * the harness fails the run on the reference it counts
         */

        template
        <
            typename E = void
        >
        class PoolsStillSetDisposableT : public bl::om::Disposable
        {
            BL_CTR_DEFAULT( PoolsStillSetDisposableT, protected )
            BL_DECLARE_OBJECT_IMPL_ONEIFACE( PoolsStillSetDisposableT, bl::om::Disposable )

        public:

            virtual void dispose() OVERRIDE
            {
                BL_RT_ASSERT(
                    bl::ThreadPoolDefault::getDefault( bl::ThreadPoolId::GeneralPurpose ) &&
                        bl::ThreadPoolDefault::getDefault( bl::ThreadPoolId::NonBlocking ),
                    "The process-default objects must be disposed before the default thread pools"
                    );
            }
        };

        typedef bl::om::ObjectImpl< PoolsStillSetDisposableT<> > PoolsStillSetDisposableImpl;

        /**
         * @brief The log as one line, so that a failed comparison shows the whole order
         */

        inline std::string joined( SAA_in const std::vector< std::string >& log )
        {
            std::string result;

            for( const auto& entry : log )
            {
                if( ! result.empty() )
                {
                    result += ' ';
                }

                result += entry;
            }

            return result;
        }

    } // processdisposables

} // utest

/**
 * @brief The rules, on an instance of the case's own: it starts closed and keeps nothing while it
 * is closed; disposeAll( ) closes it, and then disposes the last added first, outside its lock; a
 * second disposeAll( ) finds nothing; a reopened one keeps only what was added since; and a null
 * object is refused either way
 */

UTF_AUTO_TEST_CASE( ProcessDisposables_RulesTests )
{
    using namespace bl;
    using namespace utest::processdisposables;

    std::vector< std::string > log;

    ProcessDisposables registry;

    UTF_REQUIRE( ! registry.isOpen() );

    UTF_REQUIRE( ! registry.tryAdd( recording( log, "before-open" ) ) );
    UTF_REQUIRE_EQUAL( registry.size(), 0U );

    registry.open();

    UTF_REQUIRE( registry.isOpen() );

    UTF_REQUIRE( registry.tryAdd( recording( log, "first" ) ) );
    UTF_REQUIRE( registry.tryAdd( recording( log, "second" ) ) );
    UTF_REQUIRE( registry.tryAdd( recording( log, "third", &registry ) ) );

    UTF_REQUIRE_EQUAL( registry.size(), 3U );
    UTF_REQUIRE( log.empty() );

    registry.disposeAll();

    /*
     * The last added first. The third, asking from inside its dispose( ), found the registry closed
     * already and its own late add refused, so nothing added during a teardown is kept where
     * nothing would dispose it; and neither refused object was disposed
     */

    UTF_CHECK_EQUAL( joined( log ), std::string( "third closed refused second first" ) );

    UTF_REQUIRE( ! registry.isOpen() );
    UTF_REQUIRE_EQUAL( registry.size(), 0U );

    /*
     * After the teardown an add is refused, and a second disposeAll( ) disposes nothing
     */

    UTF_REQUIRE( ! registry.tryAdd( recording( log, "after-teardown" ) ) );

    registry.disposeAll();

    UTF_CHECK_EQUAL( joined( log ), std::string( "third closed refused second first" ) );

    /*
     * Reopened, it keeps and disposes only what was added since
     */

    registry.open();

    UTF_REQUIRE( registry.tryAdd( recording( log, "reopened" ) ) );
    UTF_REQUIRE_EQUAL( registry.size(), 1U );

    registry.disposeAll();

    UTF_CHECK_EQUAL( joined( log ), std::string( "third closed refused second first reopened" ) );

    /*
     * A null object is refused open or closed, and nothing is kept
     */

    UTF_REQUIRE_THROW( registry.tryAdd( om::ObjPtr< om::Disposable >() ), ArgumentException );

    registry.open();

    UTF_REQUIRE_THROW( registry.tryAdd( om::ObjPtr< om::Disposable >() ), ArgumentException );
    UTF_REQUIRE_EQUAL( registry.size(), 0U );

    registry.disposeAll();

    UTF_REQUIRE( ! registry.isOpen() );
}

/**
 * @brief The process's registry: open under the test fixture, whose AppInitDone makes both pools
 * of its own, and disposed by it before those pools; and left alone by an AppInitDone given both
 * pools, a plug-in's, which leaves it to the pools' owner
 */

UTF_AUTO_TEST_CASE( ProcessDisposables_ProcessRegistryTests )
{
    using namespace bl;
    using namespace utest::processdisposables;

    auto& registry = ProcessDisposables::process();

    UTF_REQUIRE( registry.isOpen() );

    const auto sizeBefore = registry.size();

    const auto generalPurpose = ThreadPoolDefault::getDefault( ThreadPoolId::GeneralPurpose );
    const auto nonBlocking = ThreadPoolDefault::getDefault( ThreadPoolId::NonBlocking );

    UTF_REQUIRE( generalPurpose );
    UTF_REQUIRE( nonBlocking );

    /*
     * One object of the case's own stays in the process's registry until the binary's end, where
     * the fixture's AppInitDone must dispose it before either pool, and drop it (see the object)
     */

    UTF_REQUIRE( registry.tryAdd( PoolsStillSetDisposableImpl::createInstance< om::Disposable >() ) );
    UTF_REQUIRE_EQUAL( registry.size(), sizeBefore + 1U );

    /*
     * The one second AppInitDone this binary makes, and why it is safe where the others warn against
     * one (utf_baselib/TestBaselibDefault9.h, utf_baselib/TestPublicHeaderInstantiation.cpp): it is
     * given the fixture's own two pools, so it makes no pool and, at its end, disposes none and
     * clears neither default; the level it pushes is the one the fixture set, and it puts back what
     * it found, as it does on Windows with the CRT's invalid parameter handler it installs; and the
     * rest of what it does - the main thread's default priority, the UTF-8 path conversion, the
     * process's init helpers - the fixture did already
     */

    {
        AppInitDoneDefault plugin(
            ( int ) test::UtfArgsParser::loggingLevel(),
            test::UtfArgsParser::threadsCount(),
            generalPurpose.get(),
            nonBlocking.get()
            );

        UTF_REQUIRE( registry.isOpen() );

        plugin.dispose();

        /*
         * Its dispose( ) did not dispose the registry, since disposeAll( ) always closes it
         */

        UTF_REQUIRE( registry.isOpen() );
    }

    UTF_REQUIRE( registry.isOpen() );
    UTF_REQUIRE_EQUAL( registry.size(), sizeBefore + 1U );

    UTF_REQUIRE( om::areEqual( ThreadPoolDefault::getDefault( ThreadPoolId::GeneralPurpose ), generalPurpose.get() ) );
    UTF_REQUIRE( om::areEqual( ThreadPoolDefault::getDefault( ThreadPoolId::NonBlocking ), nonBlocking.get() ) );
}

#endif /* __UTEST_TESTPROCESSDISPOSABLES_H_ */
