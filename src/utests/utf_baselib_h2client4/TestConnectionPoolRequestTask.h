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

#ifndef __UTEST_TESTCONNECTIONPOOLREQUESTTASK_H_
#define __UTEST_TESTCONNECTIONPOOLREQUESTTASK_H_

#include <baselib/httpclient/HttpClientRequestTask.h>
#include <baselib/httpclient/ConnectionPool.h>
#include <baselib/httpclient/ClientConnection.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/http/RequestFields.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/TaskBase.h>
#include <baselib/tasks/Task.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include <utests/baselib/Utf.h>

/************************************************************************
 * CS-13 - a submit( ) which throws is the request's fault, shown on the real request task over the
 * real pool (notes/plans/issues/cs13-rider-host-refusal-design.md, section 6)
 *
 * BOTH DRIVERS NOW DEPEND ON ONE catch. Each refuses a request no connection can carry - a method
 * which is not a token, a Host which is not the URL's authority - with a throw out of submit( ),
 * and the request task's catch around that call is what turns the throw into the outcome: the
 * request fails, it is not retried, its slot goes back to the pool and the connection stays the
 * pool's. Until this case, no case ran that catch: the request task's probes refuse with an invalid
 * handle or take the request, the HTTP/2 refusals are pinned on toSessionRequest( ) itself, and the
 * HTTP/1.1 ones on the driver.
 *
 * THE CONNECTION IS A STUB, AND ITS REFUSAL IS THE REAL RULE: its submit( ) calls http::RequestFields
 * exactly as both drivers do, first, so what reaches the request task is the exception a driver
 * throws. It reports each protocol in turn, since the catch must not care which. Everything else is
 * real - HttpClientRequestTaskImpl, and the pool whose numbers are the assertions - and it speaks no
 * protocol, which is this module's rule: the request task, like the pool, talks to ClientConnection.
 *
 * The catch is older than CS-13, and this case pins it rather than changing it, so it has no red at
 * the parent - nor could it build there, since its stub calls http::RequestFields. Its negative
 * controls are the catch made to answer retryable, and made to answer ConnectionUnusable, each of
 * which reds it.
 */

namespace utest
{
    namespace pooledrequest
    {
        /**
         * @brief A connection whose submit( ) keeps http::RequestFields, as both drivers do
         *
         * A request the rule lets through is refused with an invalid handle rather than taken: no
         * case here sends one, and a stub which accepted it would leave the request task waiting
         * on a stream nobody drives, where a refusal ends the case on its assertions
         */

        template
        <
            typename E = void
        >
        class RuleKeepingConnectionT : public bl::httpclient::ClientConnection
        {
            BL_DECLARE_OBJECT_IMPL_ONEIFACE( RuleKeepingConnectionT, bl::httpclient::ClientConnection )

        protected:

            const bl::httpclient::NegotiatedProtocol                            m_negotiated;

            std::atomic< std::size_t >                                          m_submitted;
            std::atomic< std::size_t >                                          m_thrown;

            RuleKeepingConnectionT( SAA_in const bl::httpclient::NegotiatedProtocol& negotiated )
                :
                m_negotiated( negotiated ),
                m_submitted( 0U ),
                m_thrown( 0U )
            {
            }

        public:

            std::size_t submitted() const NOEXCEPT
            {
                return m_submitted.load();
            }

            std::size_t thrown() const NOEXCEPT
            {
                return m_thrown.load();
            }

            virtual auto submit(
                SAA_in          const bl::httpclient::ClientRequest&            request,
                SAA_in          const bl::om::ObjPtr< bl::httpclient::ClientStreamEventSink >& eventSink
                )
                -> bl::httpclient::stream_handle_t OVERRIDE
            {
                BL_UNUSED( eventSink );

                ++m_submitted;

                try
                {
                    bl::http::RequestFields::chkRequestMethod( request.method() );
                    bl::http::RequestFields::chkRequestUrl( request.url() );
                    bl::http::RequestFields::chkTraceRequest(
                        request.method(),
                        request.headers(),
                        request.hasContent()
                        );
                    bl::http::RequestFields::chkRequestHost( request.url(), request.headers() );
                }
                catch( std::exception& )
                {
                    ++m_thrown;

                    throw;
                }

                return bl::httpclient::ClientConnection::INVALID_STREAM_HANDLE;
            }

            virtual void cancel(
                SAA_in          const bl::httpclient::stream_handle_t           handle,
                SAA_in          const bl::eh::error_code&                       errorCode
                ) NOEXCEPT OVERRIDE
            {
                BL_UNUSED( handle );
                BL_UNUSED( errorCode );
            }

            virtual void consumed(
                SAA_in          const bl::httpclient::stream_handle_t           handle,
                SAA_in          const std::size_t                               bytes
                ) OVERRIDE
            {
                BL_UNUSED( handle );
                BL_UNUSED( bytes );
            }

            virtual void provideBody(
                SAA_in          const bl::httpclient::stream_handle_t           handle,
                SAA_in_opt      const bl::om::ObjPtr< bl::data::DataBlock >&    data,
                SAA_in          const bool                                      endStream
                ) OVERRIDE
            {
                BL_UNUSED( handle );
                BL_UNUSED( data );
                BL_UNUSED( endStream );
            }

            virtual std::size_t freeStreamSlots() const NOEXCEPT OVERRIDE
            {
                return 1U;
            }

            virtual auto state() const NOEXCEPT -> bl::httpclient::ConnectionState OVERRIDE
            {
                return bl::httpclient::ConnectionState::Ready;
            }

            virtual auto negotiated() const NOEXCEPT
                -> const bl::httpclient::NegotiatedProtocol& OVERRIDE
            {
                return m_negotiated;
            }
        };

        typedef bl::om::ObjectImpl< RuleKeepingConnectionT<> >                  RuleKeepingConnection;

        /**
         * @brief A factory which hands the pool this one connection behind a task which is done at
         * once, and counts how often it was asked - the bare-task shape bareTaskFactoryOf( ) has
         */

        inline auto factoryFor(
            SAA_in          const bl::om::ObjPtr< bl::httpclient::ClientConnection >& connection,
            SAA_in          const std::shared_ptr< std::atomic< std::size_t > >& established
            )
            -> bl::httpclient::connection_factory_t
        {
            const bl::om::ObjPtrCopyable< bl::httpclient::ClientConnection > held( connection );

            return [ held, established ](
                SAA_in          const bl::httpclient::ConnectionKey&            key,
                SAA_in          const bl::httpclient::ConnectionPoolPolicy&     policy
                )
                -> bl::httpclient::ConnectionAttempt
            {
                BL_UNUSED( key );
                BL_UNUSED( policy );

                ++( *established );

                bl::httpclient::ConnectionAttempt attempt;

                attempt.task = bl::om::ObjPtrCopyable< bl::tasks::Task >(
                    bl::tasks::SimpleTaskImpl::createInstance< bl::tasks::Task >()
                    );

                attempt.driver = [ held ]() -> bl::om::ObjPtr< bl::httpclient::ClientConnection >
                {
                    return bl::om::copy( held );
                };

                return attempt;
            };
        }

        inline auto failureOf( SAA_in const bl::om::ObjPtr< bl::tasks::Task >& task ) -> std::string
        {
            if( ! task -> exception() )
            {
                return std::string();
            }

            try
            {
                bl::cpp::safeRethrowException( task -> exception() );
            }
            catch( bl::ArgumentException& e )
            {
                return "ArgumentException: " + std::string( e.what() );
            }
            catch( std::exception& e )
            {
                return "another exception: " + std::string( e.what() );
            }

            return std::string();
        }

    } // pooledrequest

} // utest

/**
 * @brief A submit( ) which throws fails the request, not retried, and keeps the connection - CS-13
 *
 * For each protocol a connection can report: one request whose Host names another authority goes
 * through the real request task and the real pool to a connection which keeps the rule. The
 * request fails with the rule's own exception, Failed and not retryable; the pool dispatched once
 * and was released once, holds no slot, retired nothing and still has the connection; and the next
 * acquire for the key is answered with that same connection, which nothing established again.
 */

UTF_AUTO_TEST_CASE( H2Pool_ASubmitWhichThrowsFailsTheRequestAndKeepsTheConnectionTests )
{
    using namespace bl;
    using namespace bl::httpclient;
    using namespace bl::tasks;
    using namespace utest::connpool;
    using namespace utest::pooledrequest;

    const NegotiatedProtocol protocols[] =
    {
        NegotiatedProtocol::fromAlpn( "h2" ),
        NegotiatedProtocol::withoutAlpn( HttpProtocol::Http11 ),
    };

    for( std::size_t i = 0U; i < sizeof( protocols ) / sizeof( protocols[ 0 ] ); ++i )
    {
        UTF_MESSAGE(
            std::string( "A connection reporting " ) +
            ( HttpProtocol::Http2 == protocols[ i ].protocol() ? "HTTP/2" : "HTTP/1.1" )
            );

        const auto connection = RuleKeepingConnection::createInstance( protocols[ i ] );
        const auto asConnection = om::qi< ClientConnection >( connection );

        const auto established = std::make_shared< std::atomic< std::size_t > >( 0U );

        const auto pool = pool_impl_t::createInstance(
            factoryFor( asConnection, established ),
            ConnectionPoolPolicy()
            );

        PoolGuard guard( pool );

        auto request = makeRequest();

        request.headers().append( "Host", "attacker.example" );

        const auto taskImpl = HttpClientRequestTaskImpl::createInstance(
            std::move( request ),
            makeKey(),
            om::qi< ConnectionPool >( pool )
            );

        const auto task = om::qi< Task >( taskImpl );

        scheduleAndExecuteInParallel(
            [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
            {
                eq -> setOptions( ExecutionQueue::OptionKeepAll );

                eq -> push_back( task );

                eq -> wait( task );
            }
            );

        const auto failure = failureOf( task );

        UTF_CHECK( task -> isFailed() );
        UTF_CHECK_EQUAL(
            failure,
            std::string(
                "ArgumentException: A request carries a Host field which names a different authority "
                "than its URL"
                )
            );

        UTF_CHECK_EQUAL( connection -> submitted(), 1U );
        UTF_CHECK_EQUAL( connection -> thrown(), 1U );

        /*
         * The request's fault: Failed rather than ConnectionUnusable, and not retryable, since a
         * retry would meet the same rule on any connection. The pool's numbers are read without a
         * rendezvous, because releaseStream( ) is one of the deferred actions of the drain which
         * failed the request, and the drain runs them all before it notifies completion
         */

        UTF_CHECK( RequestOutcome::Failed == taskImpl -> outcome() );
        UTF_CHECK( ! taskImpl -> isRetryable() );

        const auto stats = pool -> stats();

        UTF_CHECK_EQUAL( stats.dispatched.value(), 1U );
        UTF_CHECK_EQUAL( stats.released.value(), 1U );
        UTF_CHECK_EQUAL( stats.connectionsRetired.value(), 0U );

        UTF_CHECK_EQUAL( pool -> slotsInUse( asConnection ), 0U );
        UTF_CHECK_EQUAL( pool -> connectionCount(), 1U );

        /*
         * Still the pool's to hand out: the next acquire for the key is answered with the same
         * connection, and the factory is not asked for another
         */

        const auto answers = std::make_shared< Answers >();

        acquireInto( pool, makeKey(), makeRequest(), answers, 0U );

        UTF_REQUIRE( answers -> waitFor( 1U ) );

        const auto records = answers -> records();

        UTF_REQUIRE_EQUAL( records.size(), 1U );
        UTF_CHECK( ! records[ 0 ].exception );
        UTF_CHECK( records[ 0 ].connection.get() == asConnection.get() );

        UTF_CHECK_EQUAL( established -> load(), 1U );

        pool -> releaseStream( asConnection, 1U, RequestOutcome::Completed );
    }
}

#endif /* __UTEST_TESTCONNECTIONPOOLREQUESTTASK_H_ */
