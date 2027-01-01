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

#ifndef __UTEST_TESTSESSIONPROFILEHELPERS_H_
#define __UTEST_TESTSESSIONPROFILEHELPERS_H_

#include <baselib/httpclient/impersonation/TlsClientHello.h>
#include <baselib/httpclient/impersonation/BrowserProfile.h>
#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/HeaderProfile.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/http2/Http2Profile.h>
#include <baselib/http2/Globals.h>

#include <baselib/crypto/CryptoBase.h>

#include <baselib/core/AsioSSL.h>
#include <baselib/core/OS.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <utests/baselib/HttpClientSessionTlsTestUtils.h>
#include <utests/baselib/Http2TlsTestServer.h>
#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/RawFrameScriptPeer.h>
#include <utests/baselib/TlsWirePeer.h>
#include <utests/baselib/UtfCrypto.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * What the cases of a browser profile on a session share - the L7-F note
 * (notes/plans/issues/l7-f-wiring-design.md), its section 5
 *
 * The wire peer and the readers of what it saw are utests/baselib/TlsWirePeer.h's, in the shared
 * tree since L7-E's composing case, in utf_baselib_h2profiles4, uses them too.
 */

namespace utest
{
    namespace sessionprofile
    {
        inline auto makeSetting(
            SAA_in          const std::uint16_t                                 id,
            SAA_in          const std::uint32_t                                 value
            )
            -> bl::http2::Http2Setting
        {
            bl::http2::Http2Setting setting;

            setting.id = id;
            setting.value = value;

            return setting;
        }

        inline auto listOf( SAA_in const std::string& value ) -> std::vector< std::string >
        {
            std::vector< std::string > list;

            list.push_back( value );

            return list;
        }

        inline auto listOf(
            SAA_in          const std::string&                                  first,
            SAA_in          const std::string&                                  second
            )
            -> std::vector< std::string >
        {
            auto list = listOf( first );

            list.push_back( second );

            return list;
        }

        /**
         * @brief The TLS 1.3 suites of a ClientHello, in the order sent - OpenSSL sends them
         * ahead of its TLS 1.2 ones
         */

        inline auto tls13SuitesOf( SAA_in const bl::httpclient::impersonation::TlsClientHelloInfo& info )
            -> std::vector< std::uint16_t >
        {
            std::vector< std::uint16_t > suites;

            for( std::size_t i = 0U; i < info.cipherSuites.size(); ++i )
            {
                if( 0x13U == ( info.cipherSuites[ i ] >> 8 ) )
                {
                    suites.push_back( info.cipherSuites[ i ] );
                }
            }

            return suites;
        }

        /**
         * @brief A browser profile built in code, as a caller may build one: each layer set apart
         * from the defaults by something a peer observes, and the rest left to the defaults
         *
         * The TLS 1.3 suites in an order OpenSSL does not use (it sends 1302, 1303, 1301), the
         * ALPN list of a browser, SETTINGS a browser sends, with ENABLE_PUSH in its own position,
         * and a connection WINDOW_UPDATE. The header layer is empty: a case which reads headers
         * gives it its own
         */

        inline auto makeBrowserProfile( SAA_in const std::string& id )
            -> bl::httpclient::impersonation::BrowserProfile
        {
            using namespace bl;

            httpclient::impersonation::BrowserProfile profile;

            profile.id = id;
            profile.family = "test";

            profile.tls.cipherSuitesTls13.push_back( "TLS_CHACHA20_POLY1305_SHA256" );
            profile.tls.cipherSuitesTls13.push_back( "TLS_AES_128_GCM_SHA256" );
            profile.tls.cipherSuitesTls13.push_back( "TLS_AES_256_GCM_SHA384" );

            profile.tls.alpnProtocols = listOf( "h2", "http/1.1" );

            profile.http2.settings.push_back( makeSetting( http2::Globals::SETTINGS_HEADER_TABLE_SIZE, 65536U ) );
            profile.http2.settings.push_back( makeSetting( http2::Globals::SETTINGS_ENABLE_PUSH, 0U ) );
            profile.http2.settings.push_back( makeSetting( http2::Globals::SETTINGS_INITIAL_WINDOW_SIZE, 6291456U ) );
            profile.http2.settings.push_back( makeSetting( http2::Globals::SETTINGS_MAX_HEADER_LIST_SIZE, 262144U ) );

            profile.http2.connectionWindowUpdateIncrement = 15663105U;

            return profile;
        }

        /**
         * @brief A session configuration whose own ALPN offer is the one given
         */

        inline auto configOffering( SAA_in const std::vector< std::string >& offer )
            -> bl::httpclient::ClientSessionConfig
        {
            bl::httpclient::ClientSessionConfig config;

            config.connectionConfig.alpnOffer = offer;

            return config;
        }

        /**
         * @brief A header profile with one kind, Fetch - ClientRequest's default kind
         */

        inline auto fetchProfileOf( SAA_in bl::httpclient::HeaderProfileForKind kindProfile )
            -> bl::httpclient::HeaderProfile
        {
            bl::httpclient::HeaderProfile profile;

            profile.byRequestKind[ bl::httpclient::HttpRequestKind::Fetch ] = BL_PARAM_FWD( kindProfile );

            return profile;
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

        inline auto urlFor(
            SAA_in          const bl::os::port_t                                port,
            SAA_in          const std::string&                                  path
            )
            -> std::string
        {
            return "https://localhost:" + bl::utils::lexical_cast< std::string >( port ) + path;
        }

        inline auto originOf( SAA_in const bl::os::port_t port ) -> std::string
        {
            return "https://localhost:" + bl::utils::lexical_cast< std::string >( port );
        }

        /**
         * @brief An HTTP/1.1 redirect to a URL, for a head responder
         */

        inline auto redirectTo( SAA_in const std::string& url ) -> std::string
        {
            return "HTTP/1.1 302 Found\r\nLocation: " + url + "\r\nContent-Length: 0\r\n\r\n";
        }

        /**
         * @brief What an HTTP/2 peer's responder saw of one request, kept for the case to read
         */

        struct SeenRequest
        {
            std::string                                                         where;
            std::string                                                         path;
            std::string                                                         authority;

            bl::http2::HpackFieldList                                           fields;
        };

        /**
         * @brief The requests the HTTP/2 peers of one case saw, in the order their responders ran
         *
         * A responder runs on an I/O thread and must not assert, so it records here, under a lock,
         * and the case reads after its request task has finished - every responder had run by
         * then, because each one's answer is what the next hop or the task's end waited for
         */

        class SeenRequests
        {
            BL_NO_COPY_OR_MOVE( SeenRequests )

        public:

            SeenRequests()
            {
            }

            void add(
                SAA_in          const std::string&                              where,
                SAA_in          const h2peer::Http2TestRequest&                 request
                )
            {
                SeenRequest seen;

                seen.where = where;
                seen.path = request.path;
                seen.authority = request.authority;
                seen.fields = request.fields;

                BL_MUTEX_GUARD( m_lock );

                m_items.push_back( std::move( seen ) );
            }

            auto items() const -> std::vector< SeenRequest >
            {
                BL_MUTEX_GUARD( m_lock );

                return m_items;
            }

        private:

            mutable bl::os::mutex                                               m_lock;
            std::vector< SeenRequest >                                          m_items;
        };

        /**
         * @brief The value of every field of a name, in order - an HTTP/2 field list's names are
         * lower case on the wire
         */

        inline auto valuesOf(
            SAA_in          const bl::http2::HpackFieldList&                    fields,
            SAA_in          const std::string&                                  name
            )
            -> std::vector< std::string >
        {
            std::vector< std::string > values;

            for( std::size_t i = 0U; i < fields.size(); ++i )
            {
                if( fields[ i ].name() == name )
                {
                    values.push_back( fields[ i ].value() );
                }
            }

            return values;
        }

        /**
         * @brief The regular field names of a request, in order - the pseudo-headers left out
         */

        inline auto regularNamesOf( SAA_in const bl::http2::HpackFieldList& fields ) -> std::string
        {
            std::string names;

            for( std::size_t i = 0U; i < fields.size(); ++i )
            {
                const auto& name = fields[ i ].name();

                if( ! name.empty() && ':' == name[ 0 ] )
                {
                    continue;
                }

                if( ! names.empty() )
                {
                    names += ",";
                }

                names += name;
            }

            return names;
        }

        /**
         * @brief An HTTP/2 peer whose responder records each request and answers it with the
         * response 'respond' gives for its path
         */

        inline auto makeRecordingPeer(
            SAA_in          const std::string&                                  where,
            SAA_in          const std::shared_ptr< SeenRequests >&              seen,
            SAA_in          const bl::cpp::function< h2peer::Http2ResponseScript ( SAA_in const std::string& path ) >& respond
            )
            -> bl::om::ObjPtr< h2peer::TlsHttp2TestServer >
        {
            auto peer = h2peer::makeTlsPeer( listOf( "h2", "http/1.1" ) );

            peer -> setResponder(
                [ where, seen, respond ]( SAA_in const h2peer::Http2TestRequest& request )
                    -> h2peer::Http2ResponseScript
                {
                    seen -> add( where, request );

                    return respond( request.path );
                }
                );

            return peer;
        }

        inline auto okScript() -> h2peer::Http2ResponseScript
        {
            return h2peer::Http2ResponseScript().headers( 200U, bl::http2::HpackFieldList(), true /* endStream */ );
        }

        inline auto redirectScript( SAA_in const std::string& location ) -> h2peer::Http2ResponseScript
        {
            bl::http2::HpackFieldList fields;

            fields.push_back( bl::http2::HpackField( std::string( "location" ), bl::cpp::copy( location ) ) );

            return h2peer::Http2ResponseScript().headers( 302U, fields, true /* endStream */ );
        }

        /**
         * @brief Runs one request through a session and hands back its task, failed or not
         */

        inline auto runToEnd(
            SAA_in          const bl::om::ObjPtr< sessiontls::TlsSessionImpl >& session,
            SAA_in          const bl::httpclient::ClientRequest&                request
            )
            -> bl::om::ObjPtr< bl::httpclient::ClientRequestTask >
        {
            auto requestTask = session -> createRequestTask( request );

            sessiontls::runSessionTask( bl::om::qi< bl::tasks::Task >( requestTask ) );

            return requestTask;
        }

        inline bool isFailed( SAA_in const bl::om::ObjPtr< bl::httpclient::ClientRequestTask >& task )
        {
            return bl::om::qi< bl::tasks::Task >( task ) -> isFailed();
        }

    } // sessionprofile

} // utest

#endif /* __UTEST_TESTSESSIONPROFILEHELPERS_H_ */
