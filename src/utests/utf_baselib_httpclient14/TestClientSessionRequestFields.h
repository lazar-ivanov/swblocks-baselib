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

#ifndef __UTEST_TESTCLIENTSESSIONREQUESTFIELDS_H_
#define __UTEST_TESTCLIENTSESSIONREQUESTFIELDS_H_

#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/HeaderProfile.h>

#include <baselib/http2/Globals.h>

#include <baselib/http/HeaderList.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>
#include <baselib/tasks/TcpStrandedStreams.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/Uri.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/Http1DriverTestUtils.h>
#include <utests/baselib/Http2DirectedPeer.h>
#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * What a session makes of a caller's fields, on both protocols - findings 10, 11, 14 and 24 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-30 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * Every case reads what reached the server. The rules which it follows from are pure, and have cases of their
 * own in utf_baselib_httpclient11
 */

namespace utest
{
    namespace sessionfields
    {
        typedef bl::httpclient::ClientSessionImplT< bl::tasks::TcpSocketAsyncStrandedBase >
            PlainSessionImpl;

        typedef std::vector< std::string >                                      values_t;

        /**
         * @brief What the server answers one request with: an empty 200, a redirect to 'location', or over HTTP/2
         * a REFUSED_STREAM, after which the same request comes again
         */

        struct Answer
        {
            std::string                                                         status;
            std::string                                                         location;
            bool                                                                isRefused;

            /*
             * Over HTTP/1.1 alone: the other fields, the empty line and the content
             */

            std::string                                                         remainder;
        };

        inline auto noContent() -> std::string
        {
            return "Content-Length: 0\r\n\r\n";
        }

        inline auto ok( SAA_in_opt const std::string& remainder = noContent() ) -> Answer
        {
            return Answer{ "200 OK", std::string(), false, remainder };
        }

        inline auto seeOther( SAA_in const std::string& location ) -> Answer
        {
            return Answer{ "303 See Other", location, false, noContent() };
        }

        inline auto temporaryRedirect( SAA_in const std::string& location ) -> Answer
        {
            return Answer{ "307 Temporary Redirect", location, false, noContent() };
        }

        inline auto refused() -> Answer
        {
            return Answer{ std::string(), std::string(), true, std::string() };
        }

        /**
         * @brief One request as it came: its method, and its fields with their names in lower case
         */

        struct Received
        {
            std::string                                                         method;
            std::vector< std::pair< std::string, std::string > >                fields;

            auto all( SAA_in const std::string& name ) const -> values_t
            {
                values_t result;

                for( const auto& field : fields )
                {
                    if( name == field.first )
                    {
                        result.push_back( field.second );
                    }
                }

                return result;
            }

            /**
             * @brief The names in their order, without the ones which are not the caller's or a profile's
             */

            auto names() const -> std::string
            {
                std::string result;

                for( const auto& field : fields )
                {
                    if( ':' != field.first[ 0U ] && "host" != field.first )
                    {
                        result += field.first + "|";
                    }
                }

                return result;
            }
        };

        /**
         * @brief A server over HTTP/1.1 which gives each request a connection of its own, one after the other
         */

        class Http1Peer
        {
            BL_NO_COPY_OR_MOVE( Http1Peer )

        public:

            explicit Http1Peer( SAA_in const std::vector< Answer >& answers )
                :
                m_acceptor(
                    m_ioService,
                    bl::asio::ip::tcp::endpoint( bl::asio::ip::address_v4::loopback(), 0 /* ephemeral */ )
                    ),
                m_port( m_acceptor.local_endpoint().port() ),
                m_answers( answers )
            {
                m_thread.reset( new bl::os::thread( bl::cpp::bind( &Http1Peer::run, this ) ) );
            }

            ~Http1Peer() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                {
                    /*
                     * One which still waits for a connection gets this one. The overload which throws, since
                     * the join below would wait for good without it
                     */

                    bl::asio::io_service ioService;
                    bl::asio::ip::tcp::socket socket( ioService );

                    socket.connect(
                        bl::asio::ip::tcp::endpoint( bl::asio::ip::address_v4::loopback(), m_port )
                        );
                }

                bl::os::safeThreadJoin( *m_thread );

                BL_NOEXCEPT_END()
            }

            bl::os::port_t port() const NOEXCEPT
            {
                return m_port;
            }

            auto received() const -> std::vector< Received >
            {
                BL_MUTEX_GUARD( m_lock );

                return m_received;
            }

        private:

            typedef utest::http1driver::ScriptedPeer                            script_peer_t;

            void run() NOEXCEPT
            {
                BL_NOEXCEPT_BEGIN()

                for( const auto& answer : m_answers )
                {
                    bl::asio::ip::tcp::socket socket( m_ioService );

                    m_acceptor.accept( socket );

                    const auto request = script_peer_t::readRequest( socket );

                    if( request.empty() )
                    {
                        return;
                    }

                    {
                        BL_MUTEX_GUARD( m_lock );

                        m_received.push_back( parsed( request ) );
                    }

                    script_peer_t::send(
                        socket,
                        "HTTP/1.1 " + answer.status + "\r\n" +
                        ( answer.location.empty() ? "" : "Location: " + answer.location + "\r\n" ) +
                        "Connection: close\r\n" + answer.remainder
                        );

                    script_peer_t::closeSocket( socket );
                }

                BL_NOEXCEPT_END()
            }

            static auto parsed( SAA_in const std::string& request ) -> Received
            {
                Received result;

                result.method = request.substr( 0U, request.find( ' ' ) );

                for( auto begin = request.find( "\r\n" ) + 2U; ; )
                {
                    const auto end = request.find( "\r\n", begin );
                    const auto line = request.substr( begin, end - begin );

                    if( line.empty() )
                    {
                        return result;
                    }

                    const auto colon = line.find( ": " );

                    result.fields.push_back(
                        std::make_pair(
                            script_peer_t::toLowerAscii( line.substr( 0U, colon ) ),
                            line.substr( colon + 2U )
                            )
                        );

                    begin = end + 2U;
                }
            }

            bl::asio::io_service                                                m_ioService;
            bl::asio::ip::tcp::acceptor                                         m_acceptor;
            const bl::os::port_t                                                m_port;
            const std::vector< Answer >                                         m_answers;

            mutable bl::os::mutex                                               m_lock;
            std::vector< Received >                                             m_received;

            bl::cpp::SafeUniquePtr< bl::os::thread >                            m_thread;
        };

        /**
         * @brief One request of a caller's, to be sent to whatever port the server has
         */

        struct Request
        {
            typedef std::vector< std::pair< std::string, std::string > >        fields_t;

            std::string                                                         method;
            fields_t                                                            fields;
            std::string                                                         body;

            /*
             * Over HTTP/2 alone: a body which is read while it is sent, and which has not ended when the
             * answer comes
             */

            bool                                                                isStreamed;

            Request(
                SAA_in          const std::string&                              methodIn,
                SAA_in_opt      const fields_t&                                 fieldsIn = fields_t(),
                SAA_in_opt      const std::string&                              bodyIn = std::string(),
                SAA_in_opt      const bool                                      isStreamedIn = false
                )
                :
                method( methodIn ),
                fields( fieldsIn ),
                body( bodyIn ),
                isStreamed( isStreamedIn )
            {
            }
        };

        /**
         * @brief What came of the requests: what the server received, and the message of the failure, if any
         */

        struct Outcome
        {
            std::vector< Received >                                             received;
            std::string                                                         failure;
        };

        inline auto literalField(
            SAA_in          const std::string&                                  name,
            SAA_in          const std::string&                                  value
            )
            -> std::string
        {
            return
                h2peer::rawOctets( { 0x00, static_cast< int >( name.size() ) } ) + name +
                h2peer::rawOctets( { static_cast< int >( value.size() ) } ) + value;
        }

        inline void answerOver2(
            SAA_inout       h2driver::DirectedPeer&                             peer,
            SAA_in          const std::uint32_t                                 streamId,
            SAA_in          const Answer&                                       answer,
            SAA_in          const bool                                          isStreamed
            )
        {
            using bl::http2::Globals;

            const auto resetOf = [ streamId ]( SAA_in const std::uint32_t errorCode ) -> std::string
            {
                return h2peer::frameOctets(
                    Globals::FRAME_TYPE_RST_STREAM,
                    0U,
                    streamId,
                    h2peer::uint32Octets( errorCode )
                    );
            };

            if( answer.isRefused )
            {
                peer.send( resetOf( Globals::ERROR_CODE_REFUSED_STREAM ) );
            }
            else if( answer.location.empty() )
            {
                peer.answer( streamId );

                if( isStreamed )
                {
                    /*
                     * It does not want the rest of the body (RFC 9113 8.1)
                     */

                    peer.send( resetOf( Globals::ERROR_CODE_NO_ERROR ) );
                }
            }
            else
            {
                peer.send(
                    h2peer::frameOctets(
                        Globals::FRAME_TYPE_HEADERS,
                        static_cast< std::uint8_t >( Globals::FRAME_FLAG_END_HEADERS | Globals::FRAME_FLAG_END_STREAM ),
                        streamId,
                        literalField( ":status", answer.status.substr( 0U, 3U ) ) +
                            literalField( "location", answer.location )
                        )
                    );
            }
        }

        /**
         * @brief Sends the requests through one session, which follows redirects, to a server which gives these
         * answers in this order
         */

        inline auto exchange(
            SAA_in          const bool                                          isHttp2,
            SAA_in          const bl::httpclient::HeaderProfile&                profile,
            SAA_in          const std::vector< Request >&                       requests,
            SAA_in          const std::vector< Answer >&                        answers
            )
            -> Outcome
        {
            using namespace bl;
            using namespace bl::tasks;

            Outcome outcome;

            h2driver::DirectedPeer peer2;
            Http1Peer peer1( isHttp2 ? std::vector< Answer >() : answers );

            httpclient::ClientSessionConfig config;

            if( isHttp2 )
            {
                config.connectionConfig = h2driver::cleartextHttp2Config();
            }

            config.headerProfile = profile;

            const auto session = PlainSessionImpl::createInstance( std::move( config ) );

            session -> redirectPolicy().isEnabled( true );

            const auto port = isHttp2 ? peer2.port() : peer1.port();

            std::size_t answered = 0U;

            for( const auto& what : requests )
            {
                httpclient::ClientRequest request;

                request.method( cpp::copy( what.method ) );
                request.url( net::Uri::parse( "http://127.0.0.1:" + std::to_string( port ) + "/" ) );

                for( const auto& field : what.fields )
                {
                    request.headers().append( cpp::copy( field.first ), cpp::copy( field.second ) );
                }

                if( ! what.body.empty() )
                {
                    request.body( om::ObjPtrCopyable< data::DataBlock >( h2driver::blockOf( what.body ) ) );
                }

                if( what.isStreamed )
                {
                    request.bodySource(
                        om::ObjPtrCopyable< httpclient::BodySource >(
                            om::qi< httpclient::BodySource >( h2driver::StubBodySource::createInstance() )
                            )
                        );
                }

                const auto requestTask = session -> createRequestTask( request );
                const auto task = om::qi< Task >( requestTask );

                scheduleAndExecuteInParallel(
                    [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                    {
                        eq -> setOptions( ExecutionQueue::OptionKeepAll );

                        eq -> push_back( task );

                        while( isHttp2 && answered < answers.size() )
                        {
                            const auto& answer = answers[ answered ];

                            UTF_REQUIRE( peer2.waitForRequests( ++answered ) );

                            answerOver2(
                                peer2,
                                peer2.seen().requests[ answered - 1U ].streamId,
                                answer,
                                what.isStreamed
                                );

                            if( answer.location.empty() && ! answer.isRefused )
                            {
                                /*
                                 * That was the last one of this chain
                                 */

                                break;
                            }
                        }

                        eq -> wait( task );
                    }
                    );

                if( task -> isFailed() )
                {
                    outcome.failure = h2driver::exceptionMessageOf( task );
                }
            }

            session -> dispose();

            UTF_REQUIRE_EQUAL( peer2.failure(), std::string() );

            if( ! isHttp2 )
            {
                outcome.received = peer1.received();

                return outcome;
            }

            for( const auto& request : peer2.seen().requests )
            {
                Received received;

                received.method = request.method;

                for( const auto& field : request.fields )
                {
                    received.fields.push_back( std::make_pair( field.name(), field.value() ) );
                }

                outcome.received.push_back( received );
            }

            return outcome;
        }

        inline auto exchangeOne(
            SAA_in          const bool                                          isHttp2,
            SAA_in          const bl::httpclient::HeaderProfile&                profile,
            SAA_in          const Request&                                      request
            )
            -> Received
        {
            const auto outcome = exchange( isHttp2, profile, { request }, { ok() } );

            UTF_REQUIRE_EQUAL( outcome.failure, std::string() );
            UTF_REQUIRE_EQUAL( outcome.received.size(), 1U );

            return outcome.received[ 0U ];
        }

        inline auto profileHeader(
            SAA_in          const std::string&                                  name,
            SAA_in          const std::string&                                  value,
            SAA_in_opt      const bool                                          isComputed = false
            )
            -> bl::httpclient::ProfileHeader
        {
            bl::httpclient::ProfileHeader header;

            header.name = name;
            header.value = value;
            header.isComputed = isComputed;

            return header;
        }

        /**
         * @brief A program's own profile for the kind which a request has by default
         */

        inline auto profileOf( SAA_in const std::vector< bl::httpclient::ProfileHeader >& headers )
            -> bl::httpclient::HeaderProfile
        {
            bl::httpclient::HeaderProfile profile;

            profile.byRequestKind[ bl::httpclient::HttpRequestKind::Fetch ].defaultHeaders = headers;

            return profile;
        }

        inline auto protocolName( SAA_in const bool isHttp2 ) -> std::string
        {
            return isHttp2 ? "over HTTP/2" : "over HTTP/1.1";
        }

        inline void chkValues( SAA_in const values_t& actual, SAA_in const values_t& expected )
        {
            UTF_CHECK_EQUAL_COLLECTIONS( actual.begin(), actual.end(), expected.begin(), expected.end() );
        }

    } // sessionfields

} // utest

/**
 * @brief Every value goes out of a field which the caller gave more than once: the cookies joined in one field, the
 * others in the caller's order and in the profile's place. Two Host fields are refused
 */

UTF_AUTO_TEST_CASE( ClientSession_RepeatedCallerFieldsAllGoOutTests )
{
    using namespace bl;
    using namespace utest::sessionfields;

    const auto profile = profileOf(
        {
            profileHeader( "host", "", true ),
            profileHeader( "x-first", "1" ),
            profileHeader( "x-a", "the profile's" ),
            profileHeader( "x-last", "1" ),

            /*
             * Only a profile built in code can name a field twice. The caller's values go to the first place
             */

            profileHeader( "x-a", "the profile's again" ),
        }
        );

    const Request request
    {
        "GET",
        { { "Cookie", "a=1" }, { "X-A", "one" }, { "X-B", "1" }, { "Cookie", "b=2; c=3" }, { "X-A", "two" } }
    };

    const Request twoHosts( "GET", { { "Host", "127.0.0.1" }, { "Host", "127.0.0.1" } } );

    for( const auto isHttp2 : { false, true } )
    {
        for( const auto isProfiled : { false, true } )
        {
            UTF_MESSAGE( protocolName( isHttp2 ) + ( isProfiled ? ", under a profile" : "" ) );

            const auto received = exchangeOne( isHttp2, isProfiled ? profile : httpclient::HeaderProfile(), request );

            chkValues( received.all( "cookie" ), { "a=1; b=2; c=3" } );
            chkValues( received.all( "x-a" ), { "one", "two" } );

            UTF_CHECK_EQUAL(
                received.names(),
                std::string( isProfiled ? "x-first|x-a|x-a|x-last|x-b|cookie|" : "x-a|x-b|x-a|cookie|" )
                );

            const auto outcome =
                exchange( isHttp2, isProfiled ? profile : httpclient::HeaderProfile(), { twoHosts }, {} );

            UTF_CHECK( std::string::npos != outcome.failure.find( "more than one Host field" ) );
            UTF_CHECK_EQUAL( outcome.received.size(), 0U );
        }
    }
}

/**
 * @brief A request without a body says that it has none where a server may ask for a length, and nowhere else. Under a
 * profile that is the profile's to say
 */

UTF_AUTO_TEST_CASE( ClientSession_ABodilessPostSaysItsLengthTests )
{
    using namespace bl;
    using namespace utest::sessionfields;

    struct Row
    {
        Request                                                                 request;
        values_t                                                                lengths;
    };

    const Row rows[] =
    {
        { Request( "POST" ),                                    { "0" } },
        { Request( "PUT" ),                                     { "0" } },
        { Request( "PATCH" ),                                   { "0" } },
        { Request( "POST", { { "Content-Length", "5" } } ),     { "0" } },
        { Request( "POST", Request::fields_t(), "hello" ),      { "5" } },
        { Request( "DELETE" ),                                  {} },
        { Request( "GET" ),                                     {} },
    };

    for( const auto isHttp2 : { false, true } )
    {
        for( const auto& row : rows )
        {
            UTF_MESSAGE( row.request.method + " " + protocolName( isHttp2 ) );

            chkValues(
                exchangeOne( isHttp2, httpclient::HeaderProfile(), row.request ).all( "content-length" ),
                row.lengths
                );
        }

        /*
         * Under a profile nothing is added, and a zero which the caller wrote stays. One which has nothing for the
         * kind of this request is none for it
         */

        const auto profile = profileOf( { profileHeader( "host", "", true ), profileHeader( "accept", "*/*" ) } );

        const Request withZero( "POST", { { "Content-Length", "0" } } );

        chkValues( exchangeOne( isHttp2, profile, rows[ 0U ].request ).all( "content-length" ), {} );
        chkValues( exchangeOne( isHttp2, profile, withZero ).all( "content-length" ), { "0" } );

        httpclient::HeaderProfile ofAnotherKind;

        ofAnotherKind.byRequestKind[ httpclient::HttpRequestKind::Navigation ].defaultHeaders =
            { profileHeader( "accept", "*/*" ) };

        chkValues( exchangeOne( isHttp2, ofAnotherKind, rows[ 0U ].request ).all( "content-length" ), { "0" } );
    }

    /*
     * Of a streamed body only the caller knows how long it is, and it is not to be called empty
     */

    const Request streamed( "PUT", Request::fields_t(), std::string(), true /* isStreamed */ );
    const Request withLength( "PUT", { { "Content-Length", "5" } }, std::string(), true /* isStreamed */ );

    const httpclient::HeaderProfile none;

    chkValues( exchangeOne( true /* isHttp2 */, none, streamed ).all( "content-length" ), {} );
    chkValues( exchangeOne( true /* isHttp2 */, none, withLength ).all( "content-length" ), { "5" } );
}

/**
 * @brief A redirect which drops the body drops the fields which describe one, and no other field
 */

UTF_AUTO_TEST_CASE( RedirectPolicy_ARewriteDropsTheContentFieldsTests )
{
    using namespace bl;
    using namespace utest::sessionfields;

    const Request request
    {
        "POST",
        {
            { "X-Kept", "1" },
            { "Content-Encoding", "identity" },
            { "Content-Language", "en" },
            { "Content-Location", "/there" },
            { "Content-Type", "text/plain" },
            { "Content-Length", "5" },
            { "Digest", "sha-256=x" },
            { "Last-Modified", "Tue, 29 Dec 2026 00:00:00 GMT" },
            { "Expect", "100-continue" },
        },
        "hello"
    };

    for( const auto isHttp2 : { false, true } )
    {
        UTF_MESSAGE( protocolName( isHttp2 ) );

        const auto outcome =
            exchange( isHttp2, httpclient::HeaderProfile(), { request }, { seeOther( "/next" ), ok() } );

        UTF_REQUIRE_EQUAL( outcome.failure, std::string() );
        UTF_REQUIRE_EQUAL( outcome.received.size(), 2U );

        UTF_CHECK_EQUAL( outcome.received[ 0U ].method, std::string( "POST" ) );
        UTF_CHECK_EQUAL(
            outcome.received[ 0U ].names(),
            std::string(
                "x-kept|content-encoding|content-language|content-location|content-type|content-length|digest|"
                "last-modified|expect|"
                )
            );

        UTF_CHECK_EQUAL( outcome.received[ 1U ].method, std::string( "GET" ) );
        UTF_CHECK_EQUAL( outcome.received[ 1U ].names(), std::string( "x-kept|" ) );

        /*
         * The control: a redirect which keeps the body keeps its fields too
         */

        const auto kept =
            exchange( isHttp2, httpclient::HeaderProfile(), { request }, { temporaryRedirect( "/next" ), ok() } );

        UTF_REQUIRE_EQUAL( kept.failure, std::string() );
        UTF_REQUIRE_EQUAL( kept.received.size(), 2U );

        UTF_CHECK_EQUAL( kept.received[ 1U ].method, std::string( "POST" ) );
        UTF_CHECK_EQUAL( kept.received[ 1U ].names(), outcome.received[ 0U ].names() );
    }
}

/**
 * @brief Nor does a profile's default bring such a field back: not on the hop whose body was dropped, not on the next
 * one, and not when that is tried again. A direct request has it
 */

UTF_AUTO_TEST_CASE( ClientSession_ARewriteDropsAProfilesContentFieldsTooTests )
{
    using namespace bl;
    using namespace utest::sessionfields;

    const auto profile = profileOf(
        {
            profileHeader( "host", "", true ),
            profileHeader( "content-type", "text/plain" ),
            profileHeader( "x-kept", "1" ),
        }
        );

    const auto outcome = exchange(
        true /* isHttp2 */,
        profile,
        { Request( "POST", Request::fields_t(), "hello" ), Request( "GET" ) },
        { seeOther( "/one" ), seeOther( "/two" ), refused(), ok(), ok() }
        );

    UTF_REQUIRE_EQUAL( outcome.failure, std::string() );

    std::string received;

    for( const auto& request : outcome.received )
    {
        received += request.method + " " + request.names() + "\n";
    }

    UTF_CHECK_EQUAL(
        received,
        std::string(
            "POST content-type|x-kept|content-length|\n"
            "GET x-kept|\n"
            "GET x-kept|\n"
            "GET x-kept|\n"
            "GET content-type|x-kept|\n"
            )
        );
}

#endif /* __UTEST_TESTCLIENTSESSIONREQUESTFIELDS_H_ */
