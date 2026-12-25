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

#ifndef __BL_PROCESSDISPOSABLES_H_
#define __BL_PROCESSDISPOSABLES_H_

#include <baselib/core/ObjModel.h>
#include <baselib/core/Singleton.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <utility>
#include <vector>

namespace bl
{
    /**
     * @brief class ProcessDisposables - the process-default objects disposed before the default
     * thread pools are
     *
     * A process-default object is one made on first use and kept for the process, as the
     * compatibility facade's default sessions are (notes/plans/issues/l8-s8-1-compatibility-
     * facade-design.md 3.4 and 3.8). Such an object's I/O runs on the default thread pools, and
     * its disposal waits for its tasks, which needs their threads. So it must be disposed before
     * the pools are, and AppInitDone, which owns them, disposes what was added here first
     *
     * THE REGISTRY STARTS CLOSED. An AppInitDone opens it where it makes a pool of its own, and
     * disposeAll( ) closes it again. A tryAdd( ) while it is closed is refused - after a teardown,
     * and in a process with no AppInitDone which owns a pool, where nothing would dispose what was
     * added - so that its caller can fail with a message naming the reason
     *
     * disposeAll( ) takes the list and closes the registry under its lock, and only then disposes
     * what it took, in the reverse order of tryAdd( ) and outside the lock: a tryAdd( ) racing it
     * is either in what it took or refused, and an object's dispose( ) cannot deadlock against a
     * concurrent tryAdd( ). An object added must not throw from dispose( ): one which does ends the
     * process at teardown, as anything escaping AppInitDone::dispose( ) does
     *
     * The process's own instance is process( ), made on first use under a lock and never destroyed,
     * as core/Singleton.h makes its instances: so an AppInitDone made during static initialization
     * finds it whole, and nothing it still holds is released during static destruction, after the
     * pools' threads are gone. The class can be instantiated as well, so that a test checks the rules
     * on an instance of its own without closing the process's
     */

    template
    <
        typename E = void
    >
    class ProcessDisposablesT
    {
        BL_NO_COPY_OR_MOVE( ProcessDisposablesT )

    private:

        mutable os::mutex                                                       m_lock;
        std::vector< om::ObjPtr< om::Disposable > >                             m_objects;
        cpp::ScalarTypeIniter< bool >                                           m_isOpen;

    public:

        ProcessDisposablesT()
        {
        }

        /**
         * @brief The registry the process's AppInitDone opens and disposes
         */

        static auto process() -> ProcessDisposablesT&
        {
            return Singleton< ProcessDisposablesT >::getInstance();
        }

        void open()
        {
            BL_MUTEX_GUARD( m_lock );

            m_isOpen = true;
        }

        bool isOpen() const
        {
            BL_MUTEX_GUARD( m_lock );

            return m_isOpen;
        }

        /**
         * @brief Adds an object to dispose before the default thread pools, unless the registry
         * is closed
         *
         * @returns false, and keeps nothing, while the registry is closed
         */

        bool tryAdd( SAA_in om::ObjPtr< om::Disposable > object )
        {
            BL_CHK_T(
                false,
                !! object,
                ArgumentException(),
                BL_MSG()
                    << "A process-default object to dispose must not be null"
                );

            BL_MUTEX_GUARD( m_lock );

            if( ! m_isOpen )
            {
                return false;
            }

            m_objects.push_back( std::move( object ) );

            return true;
        }

        std::size_t size() const
        {
            BL_MUTEX_GUARD( m_lock );

            return m_objects.size();
        }

        /**
         * @brief Closes the registry and disposes what was added, the last first
         */

        void disposeAll()
        {
            std::vector< om::ObjPtr< om::Disposable > > taken;

            {
                BL_MUTEX_GUARD( m_lock );

                taken.swap( m_objects );

                m_isOpen = false;
            }

            for( auto pos = taken.rbegin(); pos != taken.rend(); ++pos )
            {
                ( *pos ) -> dispose();
            }
        }
    };

    typedef ProcessDisposablesT<> ProcessDisposables;

} // bl

#endif /* __BL_PROCESSDISPOSABLES_H_ */
