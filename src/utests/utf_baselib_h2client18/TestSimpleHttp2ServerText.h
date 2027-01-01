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
#ifndef __UTEST_TESTSIMPLEHTTP2SERVERTEXT_H_
#define __UTEST_TESTSIMPLEHTTP2SERVERTEXT_H_

#include <baselib/http2/Globals.h>

#include <baselib/httpclient/SimpleHttp2Task.h>

#include <baselib/tasks/Task.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/Logging.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <memory>
#include <string>
#include <vector>

#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Http2TlsTestServer.h>
#include <utests/baselib/SimpleHttp2TestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * Where the text goes which a server gives with its GOAWAY - findings 9 and 41 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-33 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * It can be sensitive (RFC 9113 6.8). A program gets it as an error info of the failure's cause, and in secure mode it
 * does not: such a program may print the whole exception. The library itself never logs it
 */

namespace utest
{
    namespace facadetext
    {
        /**
         * @brief Every line which is logged, from any thread
         */

        class LogText
        {
            BL_NO_COPY_OR_MOVE( LogText )

        public:

            LogText()
            {
            }

            auto logger() -> bl::Logging::line_logger_t
            {
                return [ this ](
                    SAA_in      const std::string&                              /* prefix */,
                    SAA_in      const std::string&                              text,
                    SAA_in      const bool                                      /* enableTimestamp */,
                    SAA_in      const bl::Logging::Level                        /* level */
                    )
                    -> void
                {
                    BL_MUTEX_GUARD( m_lock );

                    m_text += text + "\n";
                };
            }

            auto text() const -> std::string
            {
                BL_MUTEX_GUARD( m_lock );

                return m_text;
            }

        private:

            mutable bl::os::mutex                                               m_lock;
            std::string                                                         m_text;
        };

        inline bool has( SAA_in const std::string& text, SAA_in const std::string& what )
        {
            return std::string::npos != text.find( what );
        }

    } // facadetext

} // utest

/**
 * @brief The failure names the code of the GOAWAY in both modes, and has the server's text only where the mode is not
 * the secure one. The log has it in neither
 *
 * The GOAWAY covers the stream which is open, and then the server closes. So nothing is tried again, and there is one
 * cause
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_SecureModeKeepsTheServersTextOutTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;
    using namespace utest::facadetext;

    const std::string serversText = "the-text-of-the-server";
    const std::string code = "ENHANCE_YOUR_CALM";

    const auto peer = h2peer::makeTlsPeer( { "h2" } );

    peer -> setResponder(
        [ &serversText ]( SAA_in const h2peer::Http2TestRequest& ) -> h2peer::Http2ResponseScript
        {
            return h2peer::Http2ResponseScript()
                .goAway( http2::Globals::ERROR_CODE_ENHANCE_YOUR_CALM, serversText )
                .closeConnection();
        }
        );

    h2driver::withPeer(
        peer,
        [ & ]( SAA_in const unsigned short port ) -> void
        {
            for( const bool isSecureMode : { false, true } )
            {
                UTF_MESSAGE( BL_MSG() << "Secure mode: " << isSecureMode );

                LogText log;

                std::string printed;

                {
                    const Logging::LineLoggerPusher pushLogger( log.logger() );
                    const Logging::LevelPusher pushLevel( Logging::LL_TRACE, true /* global */ );

                    const auto taskImpl = SimpleHttp2SslGetTaskImpl::createInstance(
                        std::string( "localhost" ),
                        port,
                        "/",
                        std::string()
                        );

                    taskImpl -> isSecureMode( isSecureMode );

                    const auto task = om::qi< Task >( taskImpl );

                    facade::runTask( task );

                    if( task -> isFailed() )
                    {
                        printed = eh::diagnostic_information( task -> exception() );
                    }
                }

                UTF_CHECK( has( printed, "The HTTP request failed" ) );
                UTF_CHECK( has( printed, "The server ended the HTTP/2 connection with GOAWAY and the code " + code ) );
                UTF_CHECK( has( printed, "errinfo_http2_error_code" ) );
                UTF_CHECK( has( printed, "errinfo_http2_goaway_last_stream_id" ) );

                UTF_CHECK_EQUAL( has( printed, serversText ), ! isSecureMode );

                UTF_CHECK( ! log.text().empty() );
                UTF_CHECK( ! has( log.text(), serversText ) );
            }
        }
        );
}

#endif /* __UTEST_TESTSIMPLEHTTP2SERVERTEXT_H_ */
