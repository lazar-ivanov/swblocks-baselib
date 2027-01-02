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


#ifndef __UTEST_HELDIOTHREADS_H_
#define __UTEST_HELDIOTHREADS_H_

#include <baselib/core/ThreadPool.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>

/*
 * Holding the threads of a thread pool. With all but one of them held, the handlers of a case run in the
 * order they were queued - how the CS-6 cases make the order of a cancel certain without a delay. With all
 * of them held, nothing runs until the case lets it. Shared by utf_baselib_tasks3, where it was written,
 * utf_baselib_tasks2, utf_baselib_tasks4 and utf_baselib_httpclient15
 */

namespace utest
{
    namespace heldiothreads
    {
        enum : std::size_t
        {
            /**
             * @brief How long anything here waits for something that IS coming
             */

            WAIT_IN_MILLISECONDS                = 30000U,
        };

        /**
         * @brief Holds the threads of a thread pool, but for the ones it is told to leave
         *
         * Each held thread runs a handler which blocks until release( ) or the destructor. The
         * destructor also waits for each to return, because each refers to this object
         */

        class HeldThreads
        {
            BL_NO_COPY_OR_MOVE( HeldThreads )

        public:

            HeldThreads(
                SAA_in          const bl::ThreadPoolId                          poolId,
                SAA_in          const std::size_t                               toLeave
                )
                :
                m_toHold( 0U ),
                m_holding( 0U ),
                m_returned( 0U ),
                m_isReleased( false ),
                m_isHeld( false )
            {
                const auto pool = bl::ThreadPoolDefault::getDefault( poolId );

                BL_CHK(
                    false,
                    nullptr != pool && pool -> size() >= 1U && pool -> size() >= toLeave,
                    BL_MSG()
                        << "The thread pool is not available"
                    );

                m_toHold = pool -> size() - toLeave;

                for( std::size_t i = 0U; i < m_toHold; ++i )
                {
                    pool -> aioService().post(
                        [ this ]() -> void
                        {
                            hold();
                        }
                        );
                }

                bl::os::mutex_unique_lock guard( m_lock );

                m_isHeld = m_cv.wait_for(
                    guard,
                    bl::os::chrono::milliseconds( static_cast< std::size_t >( WAIT_IN_MILLISECONDS ) ),
                    [ this ]() -> bool
                    {
                        return m_holding == m_toHold;
                    }
                    );
            }

            ~HeldThreads() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                release();

                bl::os::mutex_unique_lock guard( m_lock );

                ( void ) m_cv.wait_for(
                    guard,
                    bl::os::chrono::milliseconds( static_cast< std::size_t >( WAIT_IN_MILLISECONDS ) ),
                    [ this ]() -> bool
                    {
                        return m_returned == m_holding;
                    }
                    );

                BL_NOEXCEPT_END()
            }

            void release()
            {
                BL_MUTEX_GUARD( m_lock );

                m_isReleased = true;

                m_cv.notify_all();
            }

            bool isHeld() const
            {
                BL_MUTEX_GUARD( m_lock );

                return m_isHeld;
            }

        private:

            void hold()
            {
                bl::os::mutex_unique_lock guard( m_lock );

                ++m_holding;

                m_cv.notify_all();

                m_cv.wait(
                    guard,
                    [ this ]() -> bool
                    {
                        return m_isReleased;
                    }
                    );

                ++m_returned;

                m_cv.notify_all();
            }

            mutable bl::os::mutex                                               m_lock;
            bl::os::condition_variable                                          m_cv;
            std::size_t                                                         m_toHold;
            std::size_t                                                         m_holding;
            std::size_t                                                         m_returned;
            bool                                                                m_isReleased;
            bool                                                                m_isHeld;
        };

        /**
         * @brief Holds all but one thread of the I/O thread pool, so that the one left runs every
         * handler of the case in the order they were queued
         */

        class HeldIoThreads : public HeldThreads
        {
            BL_NO_COPY_OR_MOVE( HeldIoThreads )

        public:

            HeldIoThreads()
                :
                HeldThreads( bl::ThreadPoolId::NonBlocking, 1U /* toLeave */ )
            {
            }
        };

    } // heldiothreads

} // utest

#endif /* __UTEST_HELDIOTHREADS_H_ */
