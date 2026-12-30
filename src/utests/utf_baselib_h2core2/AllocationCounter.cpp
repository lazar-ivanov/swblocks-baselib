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

/*
 * This is a second translation unit of the utf_baselib_h2core2 module - projects/make/common.mk
 * picks it up automatically through the wildcard over every .cpp in this directory - and it
 * exists for one reason which a Test*.h header included from UtfBaselibH2Core2Main.cpp could not
 * serve: A REPLACEMENT OF THE GLOBAL ALLOCATION FUNCTIONS must be defined exactly once in the
 * program, at global scope, and not inline (C++11 [replacement.functions])
 *
 * WHAT IT IS FOR. HpackBlockBounds_DroppedFieldsAreNotBuiltTests shows, deterministically and with
 * no production API, that the HPACK decoder builds nothing for a field it will drop: it counts
 * the octets the calling thread requests of operator new around one decode( ) (CS-11's design
 * note, notes/plans/issues/cs11-hpack-block-insertion-cap-design.md, section 5.3).
 * FlowControl_AWindowChangeBuildsNoTextTests counts them around one feed( ) of a session
 *
 * WHAT IT REPLACES is the scalar operator new( std::size_t ) and operator delete( void* ) only.
 * On libc++ and libstdc++ at C++11 every other form reaches that pair - the array and nothrow
 * forms, std::allocator, and libc++'s compiled code, which frees through the sized delete whose
 * default forwards to the unsized one. That MSVC's CRT forwards the same way is the Windows
 * round's to see. Disarmed, the pair is malloc( ), free( ) and one branch, which is what the
 * libraries' own defaults come to, since nothing here installs a new-handler
 *
 * PER THREAD. The global fixture starts the library's thread pools, so a process-wide count could
 * be fed by their threads; this one is armed and read on the case's own thread. The flag and the
 * count are trivially initialized thread_locals, so touching them inside operator new allocates
 * nothing
 *
 * NOT UNDER A SANITIZER. A sanitizer's runtime defines the global operators itself: measured with
 * this replacement, clang's ThreadSanitizer and MemorySanitizer and gcc's ThreadSanitizer refuse
 * to link it, clang's AddressSanitizer aborts at the first string libc++ releases, and gcc's
 * misses operator new[ ]. So under one this file replaces nothing, isAllocationCountAvailable( )
 * says so, and both cases skip themselves - listed under SKIPPED CASES rather than passed. Clang
 * defines no __SANITIZE_* macro, hence the feature test, nested because not every compiler has
 * __has_feature. UndefinedBehaviorSanitizer defines no allocation function, and keeps the cases
 */

#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <cstdlib>
#include <new>

#if defined( __SANITIZE_ADDRESS__ ) || defined( __SANITIZE_THREAD__ )
#define UTF_ALLOCATION_COUNT_AVAILABLE 0
#elif defined( __has_feature )
#if __has_feature( address_sanitizer ) || __has_feature( thread_sanitizer ) || \
    __has_feature( memory_sanitizer )
#define UTF_ALLOCATION_COUNT_AVAILABLE 0
#endif
#endif

#if ! defined( UTF_ALLOCATION_COUNT_AVAILABLE )
#define UTF_ALLOCATION_COUNT_AVAILABLE 1
#endif

namespace utest
{
    namespace hpackbounds
    {
        /*
         * The three entry points, declared as TestHpackBlockBounds.h declares them
         */

        bool isAllocationCountAvailable() NOEXCEPT;

        void armAllocationCount() NOEXCEPT;

        std::size_t disarmAllocationCount() NOEXCEPT;

        namespace
        {
            thread_local bool                                       g_armed = false;
            thread_local std::size_t                                g_count = 0U;

        } // __unnamed

        bool isAllocationCountAvailable() NOEXCEPT
        {
            return UTF_ALLOCATION_COUNT_AVAILABLE != 0;
        }

        void armAllocationCount() NOEXCEPT
        {
            g_count = 0U;
            g_armed = true;
        }

        std::size_t disarmAllocationCount() NOEXCEPT
        {
            g_armed = false;

            return g_count;
        }

    } // hpackbounds

} // utest

#if UTF_ALLOCATION_COUNT_AVAILABLE

void* operator new( std::size_t size )
{
    if( utest::hpackbounds::g_armed )
    {
        utest::hpackbounds::g_count += size;
    }

    /*
     * A request of zero octets must still return a distinct pointer, which malloc( 0 ) need not
     */

    void* const p = std::malloc( size == 0U ? 1U : size );

    if( p == nullptr )
    {
        throw std::bad_alloc();
    }

    return p;
}

void operator delete( void* p ) NOEXCEPT
{
    std::free( p );
}

#endif /* UTF_ALLOCATION_COUNT_AVAILABLE */
