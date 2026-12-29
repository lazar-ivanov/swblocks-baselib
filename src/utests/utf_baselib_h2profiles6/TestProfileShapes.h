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

#ifndef __UTEST_TESTPROFILESHAPES_H_
#define __UTEST_TESTPROFILESHAPES_H_

#include <baselib/httpclient/impersonation/BrowserProfiles.h>
#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/Logging.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/HttpClientSessionTlsTestUtils.h>
#include <utests/baselib/ProfileVectorTestUtils.h>
#include <utests/baselib/TlsWirePeer.h>
#include <utests/baselib/Utf.h>

/*
 * What each built-in browser profile sends for ordinary requests (CS-23 of
 * notes/plans/http2-full-review-implementation-plan.md)
 *
 * ProfileVectors_* of utf_baselib_h2profiles5 pins a connection's opening and three bare GET
 * requests. These cases pin what a session sends after that: requests with a body and with none, with
 * cookies, with the caller's own fields and behind a redirect, one after another, over HTTP/2 on one
 * connection, so that the state of the HPACK table shows; and over HTTP/2 what follows a cancel. Each
 * holds what a loopback wire peer received to its family's file, data/shapes-<family>.txt:
 *
 *  - profile: the profile's id
 *  - <protocol>.<kind>.<request>: over HTTP/2 each request's HEADERS frame - flags, priority and the
 *    header block's representation - then its fields, then each of its DATA frames; over HTTP/1.1 the
 *    head as it came, and the body
 *  - http2.fetch.cancelled: the frames which came for the cancelled stream, and any PING or GOAWAY
 *
 * SETTINGS, its acknowledgement, WINDOW_UPDATE and PING are left out of the requests' sections, since
 * where they fall between the requests depends on timing; any other frame there fails the case.
 *
 * How an HTTP/1.1 connection ends behind a cancel is not in the files, because it is not always the
 * same: when the cancel comes before the driver has learned that its write is complete, a TLS
 * close_notify goes out in some runs, and otherwise none does. CS-32 of the plan makes that certain and
 * adds the section. Until then a case only holds that the connection ends
 *
 * THE FILES ARE HOW A CHANGE TO THE CLIENT SHOWS WHAT IT DOES TO A PROFILE. A change which should send
 * nothing else leaves them as they are; one which should commits the lines which moved, each with its
 * source. Given --output-path, after the -- which Boost.Test needs to leave it alone, a case writes its
 * file there instead, and fails (scripts/impersonation/refreshing-the-builtin-profiles.md)
 */

namespace utest
{
    namespace profileshapes
    {
        using profilevectors::Kind;
        using profilevectors::lines_t;
        using profilevectors::section_t;
        using profilevectors::sections_t;

        /**
         * @brief The wire peer's answers: a 303 to the kind's own /after for the redirected POST,
         * nothing for the request which is cancelled, and an empty 200 for every other one
         */

        inline auto answerOf(
            SAA_in      const std::string&                                      /* method */,
            SAA_in      const std::string&                                      path
            )
            -> sessionprofile::WireAnswer
        {
            static const std::string redirected( "/redirected-post" );

            sessionprofile::WireAnswer answer;

            const auto pos = path.find( redirected );

            if( "/cancelled" == path )
            {
                answer.kind = sessionprofile::WireAnswerKind::None;
            }
            else if( std::string::npos != pos )
            {
                answer.kind = sessionprofile::WireAnswerKind::SeeOther;
                answer.location = path.substr( 0U, pos ) + "/after";
            }

            return answer;
        }

        /**
         * @brief What the peer received from one session, and the port it listened on
         */

        struct Seen
        {
            std::vector< sessionprofile::WireConnection >                       connections;
            std::string                                                         port;
        };

        inline auto preferenceOf( SAA_in const bool isHttp2 ) -> std::vector< std::string >
        {
            return
                isHttp2 ?
                    std::vector< std::string >{ "h2", "http/1.1" } :
                    std::vector< std::string >{ "http/1.1" };
        }

        /**
         * @brief A session under the profile which follows redirects, and which sends the profile's
         * accept-encoding although it has no decoder: strict content encoding says so
         *
         * The pool may hold one HTTP/1.1 connection for a server at a time, as it may for HTTP/2 by
         * default, so that the order of the connections is the order of the requests
         */

        inline auto makeSession(
            SAA_in      const bl::httpclient::impersonation::BrowserProfile&    profile,
            SAA_in      const bool                                              isHttp2
            )
            -> bl::om::ObjPtr< sessiontls::TlsSessionImpl >
        {
            bl::httpclient::ClientSessionConfig config;

            config.isStrictContentEncoding = true;
            config.poolPolicy.maxConnectionsPerKeyHttp11 = 1U;

            if( ! isHttp2 )
            {
                config.connectionConfig.alpnOffer = std::vector< std::string >{ "http/1.1" };
            }

            auto session = sessiontls::makeSession( config );

            session -> profile( profile );
            session -> redirectPolicy().isEnabled( true );

            return session;
        }

        inline void requireAnswered(
            SAA_in      const bl::om::ObjPtr< sessiontls::TlsSessionImpl >&    session,
            SAA_in      const bl::httpclient::ClientRequest&                    request,
            SAA_in      const bool                                              isHttp2
            )
        {
            const auto task = sessiontls::runRequest( session, request );

            UTF_REQUIRE_EQUAL( task -> response().status(), 200U );
            UTF_REQUIRE_EQUAL( task -> response().negotiatedAlpn(), std::string( isHttp2 ? "h2" : "http/1.1" ) );
        }

        inline auto seenBy( SAA_in const sessionprofile::WirePeer& peer ) -> Seen
        {
            UTF_REQUIRE_EQUAL( peer.failure(), std::string() );

            Seen seen;

            seen.connections = peer.connections();
            seen.port = std::to_string( peer.port() );

            return seen;
        }

        inline auto requireOneConnection( SAA_in const Seen& seen ) -> const sessionprofile::WireConnection&
        {
            UTF_REQUIRE_EQUAL( seen.connections.size(), 1U );

            return seen.connections[ 0U ];
        }

        inline auto withBody( SAA_in bl::httpclient::ClientRequest request ) -> bl::httpclient::ClientRequest
        {
            const std::string payload( "hello" );

            request.body(
                bl::om::ObjPtrCopyable< bl::data::DataBlock >(
                    bl::data::DataBlock::copy( payload.data(), payload.size() )
                    )
                );

            return request;
        }

        /**
         * @brief The names of the sections of one kind, in the order their requests are sent. The
         * last one holds two requests, the POST and the GET its redirect becomes
         */

        inline auto requestNames() -> std::vector< std::string >
        {
            return
            {
                "plain",
                "post-body",
                "post-empty",
                "put-empty",
                "patch-empty",
                "cookies",
                "caller-fields",
                "redirected-post",
            };
        }

        /**
         * @brief One session which sends the requests of one kind, each after the answer to the one
         * before, so that a connection's header blocks are always the same ones in the same order
         */

        inline auto runRequests(
            SAA_in      const bl::httpclient::impersonation::BrowserProfile&    profile,
            SAA_in      const bool                                              isHttp2,
            SAA_in      const Kind&                                             kind
            )
            -> Seen
        {
            using namespace bl;

            sessionprofile::WirePeer peer( preferenceOf( isHttp2 ), sessionprofile::head_responder_t(), &answerOf );

            const auto session = makeSession( profile, isHttp2 );

            BL_SCOPE_EXIT_WARN_ON_FAILURE(
                {
                    session -> dispose();
                },
                "utest::profileshapes::runRequests"
                );

            const auto requestOf = [ &peer, &kind ](
                SAA_in          const std::string&                              name,
                SAA_in          const std::string&                              method
                )
                -> httpclient::ClientRequest
            {
                auto request = sessiontls::makeRequest( peer.port(), "/" + kind.name + "/" + name, method );

                request.kind( kind.kind );

                return request;
            };

            requireAnswered( session, requestOf( "plain", "GET" ), isHttp2 );

            {
                auto request = withBody( requestOf( "post-body", "POST" ) );

                request.headers().append( "content-type", "text/plain" );

                requireAnswered( session, request, isHttp2 );
            }

            requireAnswered( session, requestOf( "post-empty", "POST" ), isHttp2 );
            requireAnswered( session, requestOf( "put-empty", "PUT" ), isHttp2 );
            requireAnswered( session, requestOf( "patch-empty", "PATCH" ), isHttp2 );

            {
                /*
                 * One pair below the 20 octets from which Chromium indexes a cookie, and one above.
                 * The jar holds them for this request alone
                 */

                const auto request = requestOf( "cookies", "GET" );

                auto& jar = session -> cookieJar();

                UTF_REQUIRE( httpclient::CookieStoreResult::Stored == jar.setCookie( request.url(), "id=1; Path=/" ) );

                UTF_REQUIRE(
                    httpclient::CookieStoreResult::Stored ==
                    jar.setCookie( request.url(), "session=0123456789abcdef0123456789abcdef; Path=/" )
                    );

                requireAnswered( session, request, isHttp2 );

                jar.clear();
            }

            {
                auto request = requestOf( "caller-fields", "GET" );

                request.headers().append( "origin", "https://caller.example" );
                request.headers().append( "referer", "https://caller.example/page" );
                request.headers().append( "authorization", "Bearer 0123456789abcdef" );
                request.headers().append( "x-own", "1" );

                requireAnswered( session, request, isHttp2 );
            }

            {
                auto request = withBody( requestOf( "redirected-post", "POST" ) );

                request.headers().append( "content-language", "en" );

                requireAnswered( session, request, isHttp2 );
            }

            sessionprofile::waitForAnsweredOf( peer, requestNames().size() + 1U );

            return seenBy( peer );
        }

        /**
         * @brief Each request of a session over HTTP/2, all of them on one connection, as its
         * section shows it
         */

        inline auto http2RequestsOf( SAA_in const Seen& seen ) -> std::vector< lines_t >
        {
            using sessionprofile::WirePeer;

            const auto& connection = requireOneConnection( seen );

            const auto representations = profilevectors::headersLinesOf( connection );
            const auto fields = fidelityreport::fieldsOf( connection );

            UTF_REQUIRE_EQUAL( representations.size(), fields.size() );

            std::vector< lines_t > requests;
            std::map< std::uint32_t, std::size_t > requestByStream;

            for( const auto& frame : connection.frames )
            {
                const auto streamId = frame.streamId.value();

                switch( frame.type.value() )
                {
                    case WirePeer::FRAME_HEADERS:
                        {
                            const auto index = requests.size();

                            UTF_REQUIRE( requestByStream.insert( std::make_pair( streamId, index ) ).second );

                            auto lines = representations[ index ];

                            for( const auto& field : fields[ index ] )
                            {
                                lines.push_back(
                                    profilevectors::withPortWritten( field.first + ": " + field.second, seen.port )
                                    );
                            }

                            requests.push_back( std::move( lines ) );
                        }
                        break;

                    case WirePeer::FRAME_DATA:
                        {
                            const auto pos = requestByStream.find( streamId );

                            UTF_REQUIRE( pos != requestByStream.end() );

                            requests[ pos -> second ].push_back(
                                "DATA: length " + std::to_string( frame.payload.size() ) + ", flags 0x" +
                                profilevectors::hexOf( profilevectors::octetsOf( frame.flags.value(), 1U ) )
                                );
                        }
                        break;

                    case WirePeer::FRAME_SETTINGS:
                    case WirePeer::FRAME_WINDOW_UPDATE:
                    case WirePeer::FRAME_PING:
                        break;

                    default:
                        UTF_FAIL(
                            "the client sent a frame of type " + std::to_string( frame.type.value() ) +
                            " among its ordinary requests"
                            );
                }
            }

            return requests;
        }

        /**
         * @brief Each request of a session over HTTP/1.1: the lines of its head, and its body as the
         * number of its octets and the octets
         *
         * They can be on more than one connection. The driver gives a connection up when a response
         * is complete before it has learned that its own write of the request is, which a peer on
         * loopback is quick enough to bring about now and then (Http1ConnectionTask.h's
         * finishStream( )). Nothing of a request depends on the ones before it over HTTP/1.1
         */

        inline auto http11RequestsOf( SAA_in const Seen& seen ) -> std::vector< lines_t >
        {
            std::vector< lines_t > requests;

            for( const auto& connection : seen.connections )
            {
                const auto& heads = connection.heads;
                const auto& bodies = connection.bodies;

                UTF_REQUIRE_EQUAL( heads.size(), bodies.size() );

                for( std::size_t i = 0U; i < heads.size(); ++i )
                {
                    lines_t lines( 1U, heads[ i ].substr( 0U, heads[ i ].find( "\r\n" ) ) );

                    for( const auto& line : sessionprofile::fieldLinesOf( heads[ i ] ) )
                    {
                        lines.push_back( profilevectors::withPortWritten( line, seen.port ) );
                    }

                    lines.push_back(
                        "body: " + std::to_string( bodies[ i ].size() ) +
                        ( bodies[ i ].empty() ? std::string() : " " + profilevectors::hexOf( bodies[ i ] ) )
                        );

                    requests.push_back( std::move( lines ) );
                }
            }

            return requests;
        }

        /**
         * @brief A frame which came for the cancelled stream, or about the connection. A HEADERS
         * frame's block is left out, since it holds the peer's port, and the fetch's own section
         * shows one
         */

        inline auto frameLine( SAA_in const sessionprofile::WireFrame& frame ) -> std::string
        {
            const auto type = frame.type.value();

            std::string line =
                "frame type 0x" + profilevectors::hexOf( profilevectors::octetsOf( type, 1U ) ) + ", flags 0x" +
                profilevectors::hexOf( profilevectors::octetsOf( frame.flags.value(), 1U ) );

            if( sessionprofile::WirePeer::FRAME_HEADERS != type )
            {
                line += ", payload " + ( frame.payload.empty() ? "none" : profilevectors::hexOf( frame.payload ) );
            }

            return line;
        }

        /**
         * @brief One session whose fetch is not answered, and is cancelled once the peer has read it
         *
         * Over HTTP/2 a second fetch follows on the same connection, and its answer is what says
         * that everything before it has arrived. Over HTTP/1.1 the connection cannot be used again,
         * so the case waits for its end
         */

        inline auto runCancelled(
            SAA_in      const bl::httpclient::impersonation::BrowserProfile&    profile,
            SAA_in      const bool                                              isHttp2
            )
            -> Seen
        {
            using namespace bl;
            using namespace bl::tasks;

            sessionprofile::WirePeer peer( preferenceOf( isHttp2 ), sessionprofile::head_responder_t(), &answerOf );

            const auto session = makeSession( profile, isHttp2 );

            BL_SCOPE_EXIT_WARN_ON_FAILURE(
                {
                    session -> dispose();
                },
                "utest::profileshapes::runCancelled"
                );

            const auto fetchOf = [ &peer ]( SAA_in const std::string& path ) -> httpclient::ClientRequest
            {
                auto request = sessiontls::makeRequest( peer.port(), path );

                request.kind( httpclient::HttpRequestKind::Fetch );

                return request;
            };

            const auto requestTask = session -> createRequestTask( fetchOf( "/cancelled" ) );
            const auto task = om::qi< Task >( requestTask );

            bool isRead = false;

            scheduleAndExecuteInParallel(
                [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                {
                    eq -> setOptions( ExecutionQueue::OptionKeepAll );

                    eq -> push_back( task );

                    isRead = peer.waitForRead( 1U );

                    task -> requestCancel();

                    eq -> wait( task );
                }
                );

            UTF_REQUIRE( isRead );
            UTF_REQUIRE( task -> isFailed() );

            if( isHttp2 )
            {
                requireAnswered( session, fetchOf( "/after" ), isHttp2 );

                sessionprofile::waitForAnsweredOf( peer, 1U );
            }
            else
            {
                UTF_REQUIRE( peer.waitForEnded( 0U ) );
            }

            return seenBy( peer );
        }

        /**
         * @brief The frames which came for the cancelled stream, the first on its connection, and any
         * PING or GOAWAY
         */

        inline auto cancelledLinesOf( SAA_in const Seen& seen ) -> lines_t
        {
            using sessionprofile::WirePeer;

            enum : std::uint8_t
            {
                FRAME_GOAWAY                    = 0x07U,
            };

            const auto& connection = requireOneConnection( seen );

            const auto* const cancelled = sessionprofile::firstFrameOf( connection, WirePeer::FRAME_HEADERS );

            UTF_REQUIRE( cancelled );

            lines_t lines;

            for( const auto& frame : connection.frames )
            {
                const bool isOfConnection =
                    WirePeer::FRAME_PING == frame.type.value() || FRAME_GOAWAY == frame.type.value();

                if( isOfConnection || cancelled -> streamId.value() == frame.streamId.value() )
                {
                    lines.push_back( frameLine( frame ) );
                }
            }

            return lines;
        }

        /**
         * @brief Holds that the cancelled request's HTTP/1.1 connection ended by our side, with a
         * close_notify or without one, and logs which it was and the code which said so
         */

        inline void requireEndingKnown( SAA_in const Seen& seen )
        {
            const auto& connection = requireOneConnection( seen );

            const auto code =
                bl::eh::errorCodeToString( connection.endCode ) + " (" + connection.endCode.message() + ")";

            if( connection.ending.empty() )
            {
                UTF_FAIL( "the cancelled request's connection ended in no way which endingOf( ) knows: " + code );
            }

            BL_LOG(
                bl::Logging::debug(),
                BL_MSG()
                    << "The cancelled request's HTTP/1.1 connection ended with "
                    << connection.ending
                    << ", by "
                    << code
                );
        }

        /**
         * @brief A family's file, from its eight sessions: for each protocol one for each kind, and
         * one for the cancel
         */

        inline auto shapesOf( SAA_in const bl::httpclient::impersonation::BrowserProfile& profile ) -> sections_t
        {
            sections_t sections;

            sections.push_back( section_t( "profile", lines_t( 1U, profile.id ) ) );

            const auto names = requestNames();

            for( const bool isHttp2 : { true, false } )
            {
                const std::string protocol = isHttp2 ? "http2." : "http11.";

                for( const auto& kind : profilevectors::kinds() )
                {
                    const auto seen = runRequests( profile, isHttp2, kind );
                    const auto requests = isHttp2 ? http2RequestsOf( seen ) : http11RequestsOf( seen );

                    UTF_REQUIRE_EQUAL( requests.size(), names.size() + 1U );

                    for( std::size_t i = 0U; i < names.size(); ++i )
                    {
                        sections.push_back( section_t( protocol + kind.name + "." + names[ i ], requests[ i ] ) );
                    }

                    auto& last = sections.back().second;

                    last.push_back( "and the request which follows it:" );
                    last.insert( last.end(), requests.back().begin(), requests.back().end() );
                }

                const auto cancelled = runCancelled( profile, isHttp2 );

                if( isHttp2 )
                {
                    sections.push_back( section_t( protocol + "fetch.cancelled", cancelledLinesOf( cancelled ) ) );
                }
                else
                {
                    requireEndingKnown( cancelled );
                }
            }

            return sections;
        }

        /**
         * @brief The case for one built-in profile, by its family's name, with its data file named
         * whole by the caller, as tier 1's C7 knows a data file only by its quoted name
         */

        inline void requireShapes(
            SAA_in      const std::string&                                      family,
            SAA_in      const std::string&                                      file
            )
        {
            const auto sections = shapesOf( bl::httpclient::impersonation::BrowserProfiles::get( family ) );

            const auto text = profilevectors::vectorFileText(
                "# The ordinary requests of the built-in " + family + " profile: what the library sends for each, read "
                "off the wire\n"
                "# by utf_baselib_h2profiles6's ProfileShapes_ cases, which hold every run to this file. Written by "
                "their pin mode,\n"
                "# never by hand (scripts/impersonation/refreshing-the-builtin-profiles.md); {port} is the wire "
                "peer's port\n",
                sections
                );

            profilevectors::holdToFile( file, text, sections );
        }

    } // profileshapes

} // utest

UTF_AUTO_TEST_CASE( ProfileShapes_ChromeTests )
{
    utest::profileshapes::requireShapes( "chrome", "shapes-chrome.txt" );
}

UTF_AUTO_TEST_CASE( ProfileShapes_EdgeTests )
{
    utest::profileshapes::requireShapes( "edge", "shapes-edge.txt" );
}

UTF_AUTO_TEST_CASE( ProfileShapes_FirefoxTests )
{
    utest::profileshapes::requireShapes( "firefox", "shapes-firefox.txt" );
}

UTF_AUTO_TEST_CASE( ProfileShapes_SafariTests )
{
    utest::profileshapes::requireShapes( "safari", "shapes-safari.txt" );
}

#endif /* __UTEST_TESTPROFILESHAPES_H_ */
