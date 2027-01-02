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

#ifndef __UTEST_TESTTCPREFUSEDCANCEL_H_
#define __UTEST_TESTTCPREFUSEDCANCEL_H_

#include <baselib/tasks/TcpBaseTasks.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/Logging.h>
#include <baselib/core/NetUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>

#include <utests/baselib/LogCollector.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * A cancel which the system refuses - point 3 of notes/plans/issues/http2-branch-review-2026-12-31-record.md and D5 of
 * notes/plans/http2-branch-review-implementation-plan.md, CS-51 there
 *
 * Only Windows can refuse one, so the socket is a stand-in here, which does it on demand
 */

namespace utest
{
    namespace refusedcancel
    {
        class SocketStandIn
        {
        public:

            explicit SocketStandIn(
                SAA_in          const bl::eh::error_code&                       answer,
                SAA_in_opt      const bool                                      isOpen = true
                )
                :
                cancels( 0U ),
                shutdowns( 0U ),
                m_answer( answer ),
                m_isOpen( isOpen )
            {
            }

            std::size_t                                                         cancels;
            std::size_t                                                         shutdowns;

            bool is_open() const NOEXCEPT
            {
                return m_isOpen;
            }

            void cancel( SAA_inout bl::eh::error_code& ec )
            {
                ++cancels;

                ec = m_answer;
            }

            void shutdown(
                SAA_in          const bl::asio::ip::tcp::socket::shutdown_type  /* what */,
                SAA_inout       bl::eh::error_code&                             ec
                )
            {
                ++shutdowns;

                ec = bl::eh::error_code();
            }

        private:

            const bl::eh::error_code                                            m_answer;
            const bool                                                          m_isOpen;
        };

    } // refusedcancel

} // utest

/**
 * @brief The line on a refused cancel is an error, since the task may wait for good. Where nothing was refused there is
 * none
 */

UTF_AUTO_TEST_CASE( TcpSocketCommonBase_ARefusedCancelIsSeenTests )
{
    using namespace bl;
    using bl::tasks::TcpSocketCommonBase;
    using utest::refusedcancel::SocketStandIn;

    const auto refusal = eh::errc::make_error_code( eh::errc::permission_denied );
    const std::string text( "The cancel of a socket was refused" );

    {
        const utest::LogCollector log;

        SocketStandIn socket( refusal );

        UTF_CHECK( ! TcpSocketCommonBase::tryCancel( socket ) );

        UTF_CHECK_EQUAL( socket.cancels, 1U );
        UTF_CHECK_EQUAL( log.levelOf( text ), Logging::Level( Logging::LL_ERROR ) );
        UTF_CHECK( log.has( refusal.message() ) );
    }

    {
        const utest::LogCollector log;

        SocketStandIn open( ( eh::error_code() ) );
        SocketStandIn closed( refusal, false /* isOpen */ );

        UTF_CHECK( TcpSocketCommonBase::tryCancel( open ) );
        UTF_CHECK( TcpSocketCommonBase::tryCancel( closed ) );

        UTF_CHECK_EQUAL( open.cancels, 1U );
        UTF_CHECK_EQUAL( closed.cancels, 0U );
        UTF_CHECK( ! log.has( text ) );
    }

    /*
     * The forced shutdown, through which every cancel of a task with a socket goes
     */

    {
        const utest::LogCollector log;

        SocketStandIn socket( refusal );

        TcpSocketCommonBase::shutdownSocket( socket, true /* force */ );

        UTF_CHECK_EQUAL( socket.shutdowns, 1U );
        UTF_CHECK_EQUAL( socket.cancels, 1U );
        UTF_CHECK_EQUAL( log.levelOf( refusal.message() ), Logging::Level( Logging::LL_ERROR ) );
    }
}

#endif /* __UTEST_TESTTCPREFUSEDCANCEL_H_ */
