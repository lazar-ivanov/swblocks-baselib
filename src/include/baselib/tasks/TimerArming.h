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

#ifndef __BL_TASKS_TIMERARMING_H_
#define __BL_TASKS_TIMERARMING_H_

#include <baselib/core/NetUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstdint>

namespace bl
{
    namespace tasks
    {
        /**
         * @brief class TimerArmingT - tells the expiry of the timer as it is armed now from a late one
         *
         * Cancelling a timer, or arming it again, does not recall a handler which is already queued: it
         * runs later, and without an error. So the owner of the timer binds each handler with the number
         * which arm( ) returned, calls retire( ) wherever it cancels the timer, and has the handler do
         * nothing when its number is not current any more
         *
         * NOT THREAD SAFE: its owner uses it where it already serializes the timer - under its lock or on
         * its strand
         */

        template
        <
            typename E = void
        >
        class TimerArmingT
        {
            BL_NO_COPY_OR_MOVE( TimerArmingT )

        public:

            typedef std::uint32_t                                                       number_t;

        private:

            cpp::ScalarTypeIniter< number_t >                                           m_current;

        public:

            TimerArmingT() NOEXCEPT
            {
            }

            /**
             * @brief The number for a timer which is about to be armed; all the earlier ones are over
             */

            number_t arm() NOEXCEPT
            {
                retire();

                return current();
            }

            /**
             * @brief The timer has been cancelled, so the last number is over as well
             */

            void retire() NOEXCEPT
            {
                ++m_current.lvalue();
            }

            number_t current() const NOEXCEPT
            {
                return m_current.value();
            }

            bool isCurrent( SAA_in const number_t number ) const NOEXCEPT
            {
                return number == m_current.value();
            }
        };

        typedef TimerArmingT<> TimerArming;

        /**
         * @brief Whether the wait of a timer has ended by its expiry
         *
         * It has two results only: success, when the time is over, and operation_aborted, when the timer was
         * cancelled or armed again. Boost.Asio documents these two, and has no other. Any other one would be a
         * defect, and is thrown: a handler with the task macros fails its task by it, and one which is a BL_NOEXCEPT
         * block ends the process, as it does for any other exception. That is on purpose, decided by the maintainer on
         * 2026-12-31 (D3 of notes/plans/issues/http2-branch-review-2026-12-31-record.md)
         */

        inline bool isTimerExpired( SAA_in const eh::error_code& ec )
        {
            if( asio::error::operation_aborted == ec )
            {
                return false;
            }

            BL_CHK_EC( ec, BL_MSG() << "The wait of a timer has failed" );

            return true;
        }

    } // tasks

} // bl

#endif /* __BL_TASKS_TIMERARMING_H_ */
