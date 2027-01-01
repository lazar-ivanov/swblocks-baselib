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
#ifndef __UTEST_TESTSIMPLEHTTP2REQUESTS_H_
#define __UTEST_TESTSIMPLEHTTP2REQUESTS_H_

#include <baselib/httpclient/SimpleHttp2Task.h>

#include <baselib/http2/HpackEncoder.h>

#include <baselib/http/SimpleHttpSslTask.h>

#include <baselib/tasks/Task.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/TimeUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <memory>
#include <string>

#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Http2TlsTestServer.h>
#include <utests/baselib/LocaleTestUtils.h>
#include <utests/baselib/SimpleHttp2TestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * What the facade makes of its caller's settings - findings 7 and 41 and nit N31 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-37 of
 * notes/plans/http2-full-review-implementation-plan.md
 */

namespace utest
{
    namespace facaderequests
    {
        /**
         * @brief The facade, with a look at the request which it would make, and at the URL which its failures name
         */

        template
        <
            typename E = void
        >
        class RequestProbeT : public bl::tasks::SimpleHttp2SslTask
        {
            BL_DECLARE_OBJECT_IMPL( RequestProbeT )

        protected:

            RequestProbeT()
                :
                bl::tasks::SimpleHttp2SslTask(
                    std::string( "localhost" ),
                    8443U /* port */,
                    "/",
                    "GET",
                    std::string() /* content */,
                    HeadersMap()
                    )
            {
            }

        public:

            auto requestTimeout() const -> bl::time::time_duration
            {
                return createRequest().totalTimeout();
            }

            auto urlOfAFailure() const -> std::string
            {
                return createUrl();
            }
        };

        typedef bl::om::ObjectImpl< RequestProbeT<> >                           RequestProbe;

    } // facaderequests

} // utest

/**
 * @brief In secure mode the failure of a redirect does not show where it leads, whether the target is in the field or
 * in the body
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_SecureModeHidesTheRedirectTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;

    const std::string target = "https://example.com/next?token=a-secret";

    const auto peer = h2peer::makeTlsPeer( { "h2" } );

    peer -> setResponder(
        [ &target ]( SAA_in const h2peer::Http2TestRequest& request ) -> h2peer::Http2ResponseScript
        {
            http2::HpackFieldList fields;

            if( "/field" == request.path )
            {
                fields.push_back( http2::HpackField( "location", cpp::copy( target ) ) );
            }

            return h2peer::Http2ResponseScript()
                .headers( 302U, fields )
                .data( "<a href=\"" + target + "\">moved</a>" )
                .endStream();
        }
        );

    h2driver::withPeer(
        peer,
        [ & ]( SAA_in const unsigned short port ) -> void
        {
            for( const std::string path : { "/field", "/body" } )
            {
                for( const bool isSecureMode : { false, true } )
                {
                    const auto taskImpl = SimpleHttp2SslGetTaskImpl::createInstance(
                        std::string( "localhost" ),
                        port,
                        path,
                        std::string()
                        );

                    taskImpl -> isSecureMode( isSecureMode );

                    const auto task = om::qi< Task >( taskImpl );

                    facade::runTask( task );

                    UTF_REQUIRE( task -> isFailed() );
                    UTF_CHECK_EQUAL( taskImpl -> getHttpStatus(), 302U );

                    std::string shown;

                    try
                    {
                        cpp::safeRethrowException( task -> exception() );
                    }
                    catch( HttpException& e )
                    {
                        const auto* const url = eh::get_error_info< eh::errinfo_http_redirect_url >( e );

                        shown = url ? *url : std::string();
                    }

                    UTF_CHECK_EQUAL( shown, isSecureMode ? std::string( "[REDACTED]" ) : target );
                }
            }
        }
        );
}

/**
 * @brief A timeout which is over before anything can happen fails the task at once, as it fails the old one, and
 * nothing is sent. One which never ends is none
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_ATimeoutOfZeroTests )
{
    using namespace bl;
    using namespace bl::tasks;
    using namespace utest;

    const auto seen = std::make_shared< facade::SeenRequests >();

    const auto peer = h2peer::makeTlsPeer( { "h2" } );

    peer -> setResponder(
        [ seen ]( SAA_in const h2peer::Http2TestRequest& request ) -> h2peer::Http2ResponseScript
        {
            seen -> add( std::string( request.path ) );

            return h2peer::Http2ResponseScript().headers( 200U ).data( "served" ).endStream();
        }
        );

    h2driver::withPeer(
        peer,
        [ & ]( SAA_in const unsigned short port ) -> void
        {
            const auto makeTask = [ port ]( SAA_in const time::time_duration& timeout )
                -> om::ObjPtr< SimpleHttp2SslGetTaskImpl >
            {
                auto taskImpl = SimpleHttp2SslGetTaskImpl::createInstance(
                    std::string( "localhost" ),
                    port,
                    "/",
                    std::string()
                    );

                taskImpl -> setTimeout( timeout );

                return taskImpl;
            };

            const time::time_duration none( time::milliseconds( 0 ) );

            for( const time::time_duration& timeout :
                {
                    none,
                    time::time_duration( time::microseconds( 500 ) ),
                    time::time_duration( time::seconds( -1 ) ),
                    time::time_duration( time::neg_infin ),
                }
                )
            {
                const auto taskImpl = makeTask( timeout );
                const auto task = om::qi< Task >( taskImpl );

                facade::runTask( task );

                UTF_REQUIRE( task -> isFailed() );
                UTF_CHECK( taskImpl -> isTimedOut() );
                UTF_CHECK_THROW( cpp::safeRethrowException( task -> exception() ), TimeoutException );
            }

            {
                /*
                 * A server which never says anything, so that nothing but the timer can end the old task. The one of
                 * this case speaks HTTP/2 alone, and would close on it
                 */

                asio::io_service aioService;

                const asio::ip::tcp::acceptor silent(
                    aioService,
                    asio::ip::tcp::endpoint( asio::ip::address_v4::loopback(), 0U /* port */ )
                    );

                const auto old = SimpleHttpSslGetTaskImpl::createInstance(
                    std::string( "127.0.0.1" ),
                    silent.local_endpoint().port(),
                    "/",
                    std::string()
                    );

                const auto task = om::qi< Task >( old );

                old -> setTimeout( none );

                facade::runTask( task );

                UTF_REQUIRE( task -> isFailed() );
                UTF_CHECK( old -> isTimedOut() );
            }

            {
                /*
                 * A cancel ahead of the scheduling is asked for first
                 */

                const auto taskImpl = makeTask( none );
                const auto task = om::qi< Task >( taskImpl );

                task -> requestCancel();

                facade::runTask( task );

                UTF_REQUIRE( task -> isFailed() );
                UTF_CHECK( ! taskImpl -> isTimedOut() );
                UTF_CHECK( asio::error::operation_aborted == eh::errorCodeFromExceptionPtr( task -> exception() ) );
            }

            UTF_CHECK( seen -> seen().empty() );

            /*
             * The control: an ordinary timeout is no obstacle
             */

            const auto served = makeTask( time::seconds( 60 ) );

            facade::runTask( om::qi< Task >( served ) );

            UTF_CHECK( ! om::qi< Task >( served ) -> isFailed() );
            UTF_CHECK_EQUAL( seen -> seen().size(), 1U );
        }
        );

    /*
     * A millisecond is a timeout already, which the request gets as it is
     */

    const auto probe = facaderequests::RequestProbe::createInstance();

    probe -> setTimeout( time::time_duration( time::milliseconds( 1 ) ) );

    UTF_CHECK_EQUAL( probe -> requestTimeout(), time::time_duration( time::milliseconds( 1 ) ) );

    probe -> setTimeout( time::time_duration( time::pos_infin ) );

    UTF_CHECK_EQUAL( probe -> requestTimeout(), time::time_duration( time::milliseconds( 0 ) ) );
}

/**
 * @brief The port in what the facade says of its request is made of digits alone, under every locale
 */

UTF_AUTO_TEST_CASE( SimpleHttp2_NoLocaleReachesThePortTests )
{
    using namespace utest;

    std::string endpoint;
    std::string url;

    {
        /*
         * Which writes 8443 as 8,443
         */

        const ascii::GlobalLocaleGuard guard( responserules::groupingLocale() );

        const auto probe = facaderequests::RequestProbe::createInstance();

        endpoint = probe -> getRemoteEndpointId();
        url = probe -> urlOfAFailure();
    }

    UTF_CHECK_EQUAL( endpoint, std::string( "localhost:8443" ) );
    UTF_CHECK_EQUAL( url, std::string( "https://localhost:8443/" ) );
}

#endif /* __UTEST_TESTSIMPLEHTTP2REQUESTS_H_ */
