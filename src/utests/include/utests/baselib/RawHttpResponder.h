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

#ifndef __UTEST_RAWHTTPRESPONDER_H_
#define __UTEST_RAWHTTPRESPONDER_H_

#include <baselib/core/AsioSSL.h>
#include <baselib/core/NetUtils.h>
#include <baselib/core/OS.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/Utils.h>
#include <baselib/core/BaseIncludes.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <string>
#include <vector>

namespace utest
{
    /**
     * @brief For the peers which talk to a client over a plain socket: true if the client has gone, which a
     * case may bring about at any time - its deadline comes, or it has got all it takes
     *
     * @throw SystemException for any other code. That is a failure of the peer itself, which says nothing
     * about the client
     */

    inline bool isClientGone( SAA_in const bl::eh::error_code& ec )
    {
        if( bl::net::isPeerClosedOnWriteErrorCode( ec ) )
        {
            return true;
        }

        BL_CHK_EC_NM( ec );

        return false;
    }

    /**
     * @brief A one-shot canned-response raw TCP server for the HTTP client tests
     *
     * The real bl::httpserver::HttpServer is correct by construction - it derives
     * Content-Length from the body it holds, validates every custom header and always
     * emits a well formed status line - so it cannot produce the inputs the client's
     * defensive guards exist for. This responder serves a byte exact response instead,
     * on an ephemeral loopback port so no test needs a fixed port or a global lock
     */

    class RawHttpResponder
    {
        BL_NO_COPY_OR_MOVE( RawHttpResponder )

    private:

        bl::asio::io_service                    m_ioService;
        bl::asio::ip::tcp::acceptor             m_acceptor;
        const unsigned short                    m_port;
        const std::string                       m_response;
        const bl::time::time_duration           m_delayBeforeResponse;
        const std::size_t                       m_chunkSize;
        const bl::time::time_duration           m_delayBetweenChunks;
        std::atomic< bool >                     m_stopRequested;
        mutable bl::os::mutex                   m_lock;
        std::string                             m_request;
        bl::cpp::SafeUniquePtr< bl::os::thread > m_thread;

    public:

        explicit RawHttpResponder(
            SAA_in          std::string&&                       response,
            SAA_in_opt      const bl::time::time_duration&      delayBeforeResponse = bl::time::milliseconds( 0 ),
            SAA_in_opt      const std::size_t                   chunkSize = 0U /* 0 = write the response in one go */,
            SAA_in_opt      const bl::time::time_duration&      delayBetweenChunks = bl::time::milliseconds( 0 )
            )
            :
            m_acceptor(
                m_ioService,
                bl::asio::ip::tcp::endpoint( bl::asio::ip::address_v4::loopback(), 0 /* ephemeral port */ )
                ),
            m_port( m_acceptor.local_endpoint().port() ),
            m_response( BL_PARAM_FWD( response ) ),
            m_delayBeforeResponse( delayBeforeResponse ),
            m_chunkSize( chunkSize ),
            m_delayBetweenChunks( delayBetweenChunks ),
            m_stopRequested( false )
        {
            /*
             * The acceptor constructor above has already bound and started listening, so a
             * client which connects before the worker reaches accept() lands in the backlog
             */

            m_thread.reset( new bl::os::thread( bl::cpp::bind( &RawHttpResponder::run, this ) ) );
        }

        ~RawHttpResponder() NOEXCEPT
        {
            BL_NOEXCEPT_BEGIN()

            m_stopRequested = true;

            /*
             * Closing the acceptor does not reliably wake a worker which is already blocked
             * in accept(), so unblock it with one throwaway loopback connection while the
             * acceptor is still open and only then join - the acceptor is closed afterwards
             * by its own destructor. Without this a case which never connects would hang
             */

            {
                bl::eh::error_code ec;

                bl::asio::io_service ioService;
                bl::asio::ip::tcp::socket socket( ioService );

                socket.connect(
                    bl::asio::ip::tcp::endpoint( bl::asio::ip::address_v4::loopback(), m_port ),
                    ec
                    );

                socket.close( ec );
            }

            bl::os::safeThreadJoin( *m_thread );

            BL_NOEXCEPT_END()
        }

        unsigned short port() const NOEXCEPT
        {
            return m_port;
        }

        std::string lastRequest() const
        {
            BL_MUTEX_GUARD( m_lock );

            return m_request;
        }

        /**
         * @brief Assembles a raw response out of a status line, a list of headers and a body,
         * so the cases below read as data rather than as string concatenation
         */

        static std::string makeResponse(
            SAA_in          const std::string&                  statusLine,
            SAA_in          const std::vector< std::string >&   headers,
            SAA_in          const std::string&                  body
            )
        {
            bl::cpp::SafeOutputStringStream oss;

            oss << statusLine << "\r\n";

            for( const auto& header : headers )
            {
                oss << header << "\r\n";
            }

            oss << "\r\n" << body;

            return oss.str();
        }

    private:

        /**
         * @brief Sleeps in small slices and returns false if a shutdown was requested meanwhile
         *
         * The destructor joins the worker, so a long uninterruptible sleep here would make
         * every case which configures a delay pay for it in full
         */

        bool sleepUnlessStopping( SAA_in const bl::time::time_duration& duration )
        {
            if( duration.total_milliseconds() > 0 )
            {
                bl::os::interruptibleSleep(
                    bl::cpp::copy( duration ),
                    bl::time::milliseconds( 250 ),
                    [ this ]() -> bool
                    {
                        return m_stopRequested;
                    }
                    );
            }

            return ! m_stopRequested;
        }

        /**
         * @brief A failure of the responder itself ends the process, since no case would see it
         */

        void run()
        {
            BL_NOEXCEPT_BEGIN()

            bl::eh::error_code ec;

            bl::asio::ip::tcp::socket socket( m_ioService );

            m_acceptor.accept( socket );

            {
                bl::asio::streambuf buffer( 64U * 1024U );

                bl::asio::read_until( socket, buffer, "\r\n\r\n", ec );

                if( buffer.size() > 0 )
                {
                    /*
                     * The capture idiom and the non-empty guard are the production ones from
                     * SimpleHttpTask.h - inserting an empty streambuf would set failbit, which
                     * cpp::SafeOutputStringStream turns into an exception
                     */

                    bl::cpp::SafeOutputStringStream oss;

                    oss << &buffer;

                    BL_MUTEX_GUARD( m_lock );

                    m_request = oss.str();
                }
            }

            if( isClientGone( ec ) || ! sleepUnlessStopping( m_delayBeforeResponse ) )
            {
                return;
            }

            if( 0U == m_chunkSize )
            {
                bl::asio::write( socket, bl::asio::buffer( m_response ), ec );

                ( void ) isClientGone( ec );
            }
            else
            {
                for( std::size_t offset = 0U; offset < m_response.size(); offset += m_chunkSize )
                {
                    if( 0U != offset && ! sleepUnlessStopping( m_delayBetweenChunks ) )
                    {
                        break;
                    }

                    bl::asio::write(
                        socket,
                        bl::asio::buffer(
                            m_response.c_str() + offset,
                            std::min( m_chunkSize, m_response.size() - offset )
                            ),
                        ec
                        );

                    if( isClientGone( ec ) )
                    {
                        break;
                    }
                }
            }

            socket.shutdown( bl::asio::ip::tcp::socket::shutdown_both, ec );
            socket.close( ec );

            BL_NOEXCEPT_END()
        }
    };

} // utest

#endif /* __UTEST_RAWHTTPRESPONDER_H_ */
