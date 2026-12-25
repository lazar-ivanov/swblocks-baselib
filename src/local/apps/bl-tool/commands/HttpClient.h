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

#ifndef __BL_APPS_BL_TOOL_COMMANDS_HTTPCLIENT_H_
#define __BL_APPS_BL_TOOL_COMMANDS_HTTPCLIENT_H_

#include <apps/bl-tool/GlobalOptions.h>

#include <baselib/httpclient/impersonation/BrowserProfiles.h>
#include <baselib/httpclient/impersonation/FidelityReport.h>
#include <baselib/httpclient/ClientSession.h>
#include <baselib/httpclient/ClientTypes.h>

#include <baselib/cmdline/CommandBase.h>

#include <baselib/http/HeaderList.h>
#include <baselib/http/Globals.h>

#include <baselib/tasks/TcpSslStrandedStreams.h>
#include <baselib/tasks/TcpStrandedStreams.h>
#include <baselib/tasks/Algorithms.h>
#include <baselib/tasks/ExecutionQueue.h>
#include <baselib/tasks/Task.h>

#include <baselib/crypto/TrustedRoots.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/FsUtils.h>
#include <baselib/core/FileEncoding.h>
#include <baselib/core/StringUtils.h>
#include <baselib/core/Uri.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <algorithm>
#include <cstring>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

/*
 * S8.2, the bl-tool command over the HTTP client (notes/plans/issues/l8-s8-2-bl-tool-command-design.md)
 *
 * INCLUDED BY src/apps/bl-tool/HttpClientCommand.cpp AND BY THE TESTS ALONE, NEVER BY CmdLine.h. The client doubles
 * whatever translation unit includes it (the note's 2.3), so bl-tool attaches this group to its command tree at run
 * time, from a second translation unit of its own (the note's 3.7, HttpClientAttach.h). For the same reason this
 * header never includes CmdLine.h, whose CmdLineStrings.h defines two pointers with external linkage which a second
 * translation unit would duplicate
 */

namespace bltool
{
    namespace commands
    {
        /**
         * @brief The transports a request is run over: both, for bl-tool
         *
         * THE RUN IS SPLIT BY TRANSPORT HERE. Each session doubles a unit by itself (the note's 2.3 and 6), so a
         * unit which names a policy of one transport alone, as each test module does, makes that session alone.
         * A policy is a class with one static run( ), which hands the request to the command's runOver< STREAM >( )
         */

        template
        <
            typename E = void
        >
        class HttpClientBothTransportsT
        {
            BL_DECLARE_STATIC( HttpClientBothTransportsT )

        public:

            template
            <
                typename COMMAND
            >
            static auto run(
                SAA_inout       COMMAND&                                        command,
                SAA_in          const bool                                      isTls,
                SAA_in          const bl::httpclient::ClientRequest&            request
                )
                -> bl::httpclient::ClientResponse
            {
                return isTls ?
                    command.template runOver< bl::tasks::TcpSslSocketAsyncStrandedBase >( request )
                    :
                    command.template runOver< bl::tasks::TcpSocketAsyncStrandedBase >( request );
            }
        };

        typedef HttpClientBothTransportsT<> HttpClientBothTransports;

        /**
         * @brief The TLS transport alone, which makes the TLS session alone
         */

        template
        <
            typename E = void
        >
        class HttpClientTlsTransportT
        {
            BL_DECLARE_STATIC( HttpClientTlsTransportT )

        public:

            template
            <
                typename COMMAND
            >
            static auto run(
                SAA_inout       COMMAND&                                        command,
                SAA_in          const bool                                      isTls,
                SAA_in          const bl::httpclient::ClientRequest&            request
                )
                -> bl::httpclient::ClientResponse
            {
                BL_CHK_USER(
                    false,
                    isTls,
                    BL_MSG()
                        << "This build of the command makes TLS requests only"
                    );

                return command.template runOver< bl::tasks::TcpSslSocketAsyncStrandedBase >( request );
            }
        };

        typedef HttpClientTlsTransportT<> HttpClientTlsTransport;

        /**
         * @brief The cleartext transport alone, which makes the cleartext session alone
         */

        template
        <
            typename E = void
        >
        class HttpClientTcpTransportT
        {
            BL_DECLARE_STATIC( HttpClientTcpTransportT )

        public:

            template
            <
                typename COMMAND
            >
            static auto run(
                SAA_inout       COMMAND&                                        command,
                SAA_in          const bool                                      isTls,
                SAA_in          const bl::httpclient::ClientRequest&            request
                )
                -> bl::httpclient::ClientResponse
            {
                BL_CHK_USER(
                    true,
                    isTls,
                    BL_MSG()
                        << "This build of the command makes cleartext requests only"
                    );

                return command.template runOver< bl::tasks::TcpSocketAsyncStrandedBase >( request );
            }
        };

        typedef HttpClientTcpTransportT<> HttpClientTcpTransport;

        /**
         * @brief class HttpClientRequest - an HTTP request through the HTTP client
         *
         * Every option of 'http request' (HttpRequest.h), with the same name, short form and meaning, and four of
         * its own: --profile, --alpn, --h2c and --report (the note's 3.2 and 3.3). Each run makes a session of its
         * own, and disposes it before the command returns, whichever way it returns
         *
         * A 2xx status succeeds. Any other fails the command once the body is written, so that a script keeps the
         * old command's rule that only a success succeeds, widened from its 200 alone (the note's 3.5)
         *
         * TRANSPORTS is a policy above: both for bl-tool, and one for a test module
         */

        template
        <
            typename TRANSPORTS = HttpClientBothTransports
        >
        class HttpClientRequestT : public bl::cmdline::CommandBase
        {
            const GlobalOptions& m_globalOptions;

        public:

            BL_CMDLINE_OPTION( m_host,      StringOption,       "host,h",       "The host name",        bl::cmdline::Required )
            BL_CMDLINE_OPTION( m_path,      StringOption,       "path",         "The relative path",    bl::cmdline::Required )
            BL_CMDLINE_OPTION( m_port,      UShortOption,       "port,p",       "The port (optional)" )
            BL_CMDLINE_OPTION( m_isSsl,     BoolSwitch,         "ssl,s",        "Use SSL connection" )
            BL_CMDLINE_OPTION( m_out,       StringOption,       "out,o",        "Output file to store the response" )
            BL_CMDLINE_OPTION( m_in,        StringOption,       "in,i",         "Input file to load the request from" )
            BL_CMDLINE_OPTION( m_method,    StringOption,       "method,m",     "Method - GET/PUT/POST/DELETE (default: GET)", "GET" /* default */ )
            BL_CMDLINE_OPTION( m_cookies,   StringOption,       "cookies,c",    "The request cookies" )
            BL_CMDLINE_OPTION( m_headers,   MultiStringOption,  "headers",      "Custom headers in format: name1=value1 name2=value2", bl::cmdline::MultiValue )
            BL_CMDLINE_OPTION( m_agent,     StringOption,       "agent,a",      "The user agent string to use" )

            BL_CMDLINE_OPTION(
                m_verifyRootCA,
                StringOption,
                "verify-root-ca",
                "An additional root CA to be used"
                )

            BL_CMDLINE_OPTION( m_profile,   StringOption,       "profile",      "A built-in browser profile, by its id or its family (TLS only)" )
            BL_CMDLINE_OPTION( m_alpn,      StringOption,       "alpn",         "The ALPN offer, comma-separated in order of preference: h2, http/1.1 (TLS only)" )
            BL_CMDLINE_OPTION( m_h2c,       BoolSwitch,         "h2c",          "Speak HTTP/2 by prior knowledge (cleartext only)" )
            BL_CMDLINE_OPTION( m_report,    BoolSwitch,         "report",       "Log the fidelity report of a request made under --profile" )

            HttpClientRequestT(
                SAA_inout    bl::cmdline::CommandBase*          parent,
                SAA_in       const GlobalOptions&               globalOptions
                )
                :
                bl::cmdline::CommandBase( parent, "request", "bl-tool @FULLNAME@ [options]" ),
                m_globalOptions( globalOptions )
            {
                addOption(
                    m_host,
                    m_path,
                    m_port,
                    m_isSsl,
                    m_out
                    );

                addOption(
                    m_in,
                    m_method,
                    m_cookies,
                    m_headers,
                    m_agent,
                    m_verifyRootCA
                    );

                addOption(
                    m_profile,
                    m_alpn,
                    m_h2c,
                    m_report
                    );

                setHelpMessage(
                    "Execute HTTP request through the HTTP client - HTTP/2 over TLS where the server offers it,\n"
                    "HTTP/1.1 otherwise - and return the result.\n"
                    "\nUsage: @CAPTION@\n"
                    "\nOptions:\n"
                    "@OPTIONS@\n"
                    );
            }

            /**
             * @brief The request's URL, as the facade builds its own (SimpleHttp2Task.h, createRequestUrl( )): the
             * host - an IPv6 literal in brackets - and the port only where it is not the scheme's default, so that
             * Host and :authority carry no port a browser would not send (the note's 3.2)
             */

            static auto requestUrl(
                SAA_in          const bool                                      isTls,
                SAA_in          const std::string&                              host,
                SAA_in          const bl::os::port_t                            port,
                SAA_in          const std::string&                              path
                )
                -> bl::net::Uri
            {
                using namespace bl;

                BL_CHK_USER(
                    false,
                    ! path.empty() && '/' == path[ 0 ],
                    BL_MSG()
                        << "The path of an HTTP request must begin with '/'"
                    );

                cpp::SafeOutputStringStream url;

                url
                    << ( isTls ? "https" : "http" )
                    << "://";

                if( std::string::npos != host.find( ':' ) )
                {
                    url
                        << "["
                        << host
                        << "]";
                }
                else
                {
                    url
                        << host;
                }

                if( port != ( isTls ? 443U : 80U ) )
                {
                    url
                        << ":"
                        << port;
                }

                url
                    << path;

                return net::Uri::parse( url.str() );
            }

            /**
             * @brief --alpn's list, comma-separated in order of preference: h2 and http/1.1 only, each at most once
             *
             * The list is the caller's and is not echoed
             */

            static auto alpnOffer( SAA_in const std::string& list ) -> std::vector< std::string >
            {
                using namespace bl;

                std::vector< std::string > offer;

                std::string::size_type begin = 0U;

                for( ;; )
                {
                    const auto end = list.find( ',', begin );

                    auto identifier =
                        list.substr( begin, std::string::npos == end ? std::string::npos : end - begin );

                    str::trim( identifier );

                    BL_CHK_USER(
                        false,
                        "h2" == identifier || "http/1.1" == identifier,
                        BL_MSG()
                            << "The ALPN offer may name h2 and http/1.1 only"
                        );

                    BL_CHK_USER(
                        true,
                        offer.end() != std::find( offer.begin(), offer.end(), identifier ),
                        BL_MSG()
                            << "The ALPN offer names a protocol twice"
                        );

                    offer.push_back( std::move( identifier ) );

                    if( std::string::npos == end )
                    {
                        break;
                    }

                    begin = end + 1U;
                }

                return offer;
            }

            static auto protocolName( SAA_in const bl::httpclient::ClientResponse& response ) -> std::string
            {
                using namespace bl::httpclient;

                std::string name;

                switch( response.protocol() )
                {
                    case HttpProtocol::Http11:
                        name = "HTTP/1.1";
                        break;

                    case HttpProtocol::Http2:
                        name = "HTTP/2";
                        break;

                    default:
                        name = "an unknown protocol";
                        break;
                }

                const auto& alpn = response.negotiatedAlpn();

                name += alpn.empty() ? std::string( ", with no ALPN" ) : ", ALPN " + alpn;

                return name;
            }

            static auto bodyOf( SAA_in const bl::httpclient::ClientResponse& response ) -> std::string
            {
                const auto& body = response.body();

                if( ! body )
                {
                    return std::string();
                }

                return std::string( body -> begin() + body -> offset1(), body -> begin() + body -> size() );
            }

            /**
             * @brief The body, exactly as it was received
             *
             * The old command's saveResponse( ) writes a body line by line, which ends one that
             * lacks a final newline with one, as most binary bodies do. --out is opened "wb", so
             * its file holds the body alone, exact on every platform. Standard output also holds
             * the command's own lines, the banner and the status line before the body, since
             * bl-tool logs there; and it keeps the C runtime's text mode on Windows, unless a
             * program sets it to binary, which this one does not
             */

            static void writeBody(
                SAA_in              const std::string&                  body,
                SAA_inout           std::ostream&                       os
                )
            {
                os.write( body.data(), static_cast< std::streamsize >( body.size() ) );
                os.flush();
            }

            static void logReport( SAA_in const bl::httpclient::ClientResponse& response )
            {
                using namespace bl;

                const auto report = response.impersonationReport() ?
                    om::tryQI< httpclient::impersonation::FidelityReport >( response.impersonationReport() )
                    :
                    om::ObjPtr< httpclient::impersonation::FidelityReport >();

                if( report )
                {
                    BL_LOG_MULTILINE(
                        Logging::notify(),
                        BL_MSG()
                            << report -> render()
                        );
                }
                else
                {
                    BL_LOG(
                        Logging::notify(),
                        BL_MSG()
                            << "The response carries no fidelity report: only a request made under --profile has one"
                        );
                }
            }

            /**
             * @brief The refusals of a contradictory command line, before anything is made (the note's 3.4)
             */

            void chkOptions( SAA_in const bool isTls ) const
            {
                BL_CHK_USER(
                    false,
                    isTls || ! m_alpn.hasValue(),
                    BL_MSG()
                        << "--alpn applies to a TLS request only: ALPN is a TLS extension"
                    );

                BL_CHK_USER(
                    false,
                    isTls || ! m_profile.hasValue(),
                    BL_MSG()
                        << "--profile applies to a TLS request only: a browser profile's TLS and HTTP/2 layers need TLS"
                    );

                BL_CHK_USER(
                    false,
                    ! isTls || ! m_h2c.hasValue(),
                    BL_MSG()
                        << "--h2c applies to a cleartext request only: over TLS, ALPN settles the protocol"
                    );
            }

            auto createRequest(
                SAA_in          const bool                                      isTls,
                SAA_in          const bl::os::port_t                            port
                )
                -> bl::httpclient::ClientRequest
            {
                using namespace bl;
                using namespace bl::http;

                const auto content = m_in.hasValue() ? encoding::readTextFile( m_in.getValue() ) : std::string();

                HeadersMap headers;

                if( m_headers.hasValue() )
                {
                    headers = str::parsePropertiesList( cpp::copy( m_headers.getValue() ) );
                }

                if( m_cookies.hasValue() )
                {
                    headers[ Parameters::HttpHeader::g_cookie ] = m_cookies.getValue();
                }

                if( ! content.empty() )
                {
                    /*
                     * We assume the content is UTF8 encoded text, as the old command does
                     */

                    headers[ Parameters::HttpHeader::g_contentType ] =
                        Parameters::HttpHeader::g_contentTypePlainTextUtf8;
                }

                if( m_agent.hasValue() )
                {
                    /*
                     * A field of the request, rather than the process's default the old command replaces for its
                     * run: the session takes the caller's fields as they are, and a profile's place for the field
                     * goes to it as it goes to any caller's value (the note's 3.2)
                     */

                    headers[ Parameters::HttpHeader::g_userAgent ] = m_agent.getValue();
                }

                httpclient::ClientRequest request;

                request.method( m_method.getValue( "GET" ) );

                request.url(
                    requestUrl(
                        isTls,
                        m_host.getValue(),
                        port,
                        str::uriEncodeUnsafeOnly( m_path.getValue(), false /* escapePercent */ )
                        )
                    );

                request.headers( HeaderList::fromMap( headers ) );

                if( ! content.empty() )
                {
                    auto body = data::DataBlock::createInstance( content.size() );

                    std::memcpy( body -> pv(), content.data(), content.size() );

                    request.body( om::ObjPtrCopyable< data::DataBlock >( std::move( body ) ) );
                }

                return request;
            }

            /**
             * @brief The request, on a session of its own of the STREAM's transport, disposed on the way out; a
             * TRANSPORTS policy calls it, and names the STREAM
             *
             * Every refusal profile( ) documents (ClientSession.h) is rethrown as a UserMessageException carrying
             * its message, since CmdLineAppBase prints only a message meant for a user, and none of these is marked
             * so (the note's 3.3)
             */

            template
            <
                typename STREAM
            >
            auto runOver( SAA_in const bl::httpclient::ClientRequest& request ) -> bl::httpclient::ClientResponse
            {
                using namespace bl;
                using namespace bl::tasks;

                typedef httpclient::ClientSessionImplT< STREAM >                session_t;

                httpclient::ClientSessionConfig config;

                if( m_alpn.hasValue() )
                {
                    config.connectionConfig.alpnOffer = alpnOffer( m_alpn.getValue() );
                }

                if( m_h2c.hasValue() )
                {
                    config.connectionConfig.cleartextProtocol = httpclient::HttpProtocol::Http2;
                }

                const auto session =
                    om::lockDisposable( session_t::template createInstance< session_t >( std::move( config ) ) );

                if( m_profile.hasValue() )
                {
                    try
                    {
                        session -> profile( httpclient::impersonation::BrowserProfiles::get( m_profile.getValue() ) );
                    }
                    catch( UserMessageException& )
                    {
                        throw;
                    }
                    catch( std::exception& e )
                    {
                        BL_THROW_USER(
                            BL_MSG()
                                << e.what()
                            );
                    }
                }

                const auto requestTask = session -> createRequestTask( request );

                scheduleAndExecuteInParallel(
                    [ & ]( SAA_in const om::ObjPtr< ExecutionQueue >& eq ) -> void
                    {
                        eq -> push_back( om::qi< Task >( requestTask ) );
                        eq -> flush();
                    }
                    );

                return requestTask -> response();
            }

            virtual bl::cmdline::Result execute() OVERRIDE
            {
                using namespace bl;

                const bool isSsl = m_isSsl.hasValue() ? true : ( 443U == m_port.getValue() );

                const auto port = m_port.hasValue() ? m_port.getValue() : ( isSsl ? 443U : 80U );

                chkOptions( isSsl );

                if( m_verifyRootCA.hasValue() )
                {
                    /*
                     * An additional root CA was provided on command line (to be used / registered)
                     */

                    const fs::path verifyRootCAPath = m_verifyRootCA.getValue();

                    BL_LOG(
                        Logging::debug(),
                        BL_MSG()
                            << "Registering an additional root CA: "
                            << verifyRootCAPath
                        );

                    crypto::registerTrustedRoot(
                        encoding::readTextFile( fs::normalize( verifyRootCAPath ) ) /* certificatePemText */
                        );
                }

                /*
                 * A malformed host, path or header is the user's, and is said to the user as such
                 */

                httpclient::ClientRequest request;

                try
                {
                    request = createRequest( isSsl, port );
                }
                catch( UserMessageException& )
                {
                    throw;
                }
                catch( std::exception& e )
                {
                    BL_THROW_USER(
                        BL_MSG()
                            << e.what()
                        );
                }

                const auto response = TRANSPORTS::run( *this, isSsl, request );

                const auto status = response.status();

                BL_LOG(
                    Logging::notify(),
                    BL_MSG()
                        << "HTTP status "
                        << status
                        << " over "
                        << protocolName( response )
                    );

                const auto body = bodyOf( response );

                if( m_out.hasValue() )
                {
                    fs::SafeOutputFileStreamWrapper file( m_out.getValue() );
                    writeBody( body, file.stream() );
                    file.flushAndCheck();
                }
                else
                {
                    writeBody( body, std::cout );

                    BL_CHK_USER(
                        false,
                        ! std::cout.fail(),
                        BL_MSG()
                            << "The body could not be written to standard output"
                        );
                }

                if( m_report.hasValue() )
                {
                    logReport( response );
                }

                BL_CHK_USER(
                    false,
                    status >= 200U && status < 300U,
                    BL_MSG()
                        << "The server answered with HTTP status "
                        << status
                    );

                return 0;
            }
        };

        typedef HttpClientRequestT<> HttpClientRequest;

        /**
         * @brief class HttpClient - the command group for the HTTP client's commands, over a TRANSPORTS policy
         */

        template
        <
            typename TRANSPORTS = HttpClientBothTransports
        >
        class HttpClientT : public bl::cmdline::CommandBase
        {
            HttpClientRequestT< TRANSPORTS >                                    m_httpClientRequest;

        public:

            HttpClientT(
                SAA_inout       bl::cmdline::CommandBase*           parent,
                SAA_in          const GlobalOptions&                globalOptions
                )
                :
                bl::cmdline::CommandBase( parent, "httpclient" ),
                m_httpClientRequest( this, globalOptions )
            {
                setHelpMessage(
                    "Usage: @CAPTION@\n"
                    "Supported sub-commands:\n"
                    "@COMMANDS@\n"
                    );
            }
        };

        typedef HttpClientT<> HttpClient;

    } // commands

} // bltool

#endif /* __BL_APPS_BL_TOOL_COMMANDS_HTTPCLIENT_H_ */
