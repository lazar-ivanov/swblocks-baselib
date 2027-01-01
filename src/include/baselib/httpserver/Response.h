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

#ifndef __BL_HTTPSERVER_RESPONSE_H_
#define __BL_HTTPSERVER_RESPONSE_H_

#include <baselib/httpserver/detail/ParserHelpers.h>

#include <baselib/http/HeaderList.h>
#include <baselib/http/Globals.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/StringUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>

namespace bl
{
    namespace httpserver
    {
        /**
         * @brief class HttpResponse
         *
         * A 204, a 205 and a 304 have no content, whatever they were given: they go out without it, and without the
         * headers which describe one (RFC 9110 15.3.5, 15.3.6 and 15.4.5), but a 205 says that its length is zero. An
         * answer to HEAD goes out without its content as well, but with the headers it would have. That is for whoever
         * sends it, by headSize( )
         */

        template
        <
            typename E = void
        >
        class ResponseT : public om::ObjectDefaultBase
        {
        public:

            typedef http::Parameters::HttpHeader                                HttpHeader;
            typedef http::HeadersMap                                            HeadersMap;
            typedef http::Parameters::HttpStatusCode                            HttpStatusCode;

        private:

            enum : int
            {
                /*
                 * The status which asks the client to start over (RFC 9110 15.3.6). It has no name in http/Globals.h
                 */

                HTTP_SUCCESS_RESET_CONTENT = 205,
            };

            const HttpStatusCode                                                m_status;

            const std::string                                                   m_content;

            HeadersMap                                                          m_headers;

            std::string                                                         m_serialized;
            std::size_t                                                         m_headSize;

            static bool canHaveContent( SAA_in const HttpStatusCode status ) NOEXCEPT
            {
                return
                    HttpStatusCode::HTTP_SUCCESS_NO_CONTENT != status &&
                    HttpStatusCode::HTTP_REDIRECT_NOT_MODIFIED != status &&
                    ! isResetContent( status );
            }

            static bool isResetContent( SAA_in const HttpStatusCode status ) NOEXCEPT
            {
                return HTTP_SUCCESS_RESET_CONTENT == static_cast< int >( status );
            }

            static auto getRequiredHeaders(
                SAA_in      const HttpStatusCode                                status,
                SAA_in      const std::string&                                  content,
                SAA_in      std::string&&                                       contentType
                )
                -> HeadersMap
            {
                HeadersMap headers;

                if( canHaveContent( status ) )
                {
                    /*
                     * The type can come from a remote backend, like the custom headers
                     */

                    BL_CHK(
                        false,
                        isValidContentType( contentType ),
                        BL_MSG()
                            << "Invalid characters in the content type of a response"
                        );

                    headers.emplace(
                        HttpHeader::g_contentType,
                        BL_PARAM_FWD( contentType )
                        );

                    headers.emplace(
                        HttpHeader::g_contentLength,
                        std::to_string( content.size() )
                        );
                }
                else if( isResetContent( status ) )
                {
                    /*
                     * A client knows of a 204 and of a 304 that no content follows, but not of this one (RFC 9112 6.3)
                     */

                    headers.emplace( HttpHeader::g_contentLength, "0" );
                }

                /*
                 * Currently the HTTP server implementation does not support HTTP 1.1
                 * persistent connections (Keep-Alive) and pipelining, so we request
                 * that the connection is closed
                 */

                headers.emplace(
                    HttpHeader::g_connection,
                    cpp::copy( HttpHeader::g_close )
                    );

                return headers;
            }

        public:

            /**
             * @brief Whether a response takes this as its content type
             */

            static bool isValidContentType( SAA_in const std::string& contentType ) NOEXCEPT
            {
                return httpserver::detail::ParserHelpers::isValidValue( contentType );
            }

            /**
             * @brief Whether the response writes the header of this name itself, in any case
             */

            static bool isGeneratedHeader( SAA_in const std::string& name ) NOEXCEPT
            {
                return
                    http::HeaderList::equalsIgnoreCase( name, HttpHeader::g_contentType )      ||
                    http::HeaderList::equalsIgnoreCase( name, HttpHeader::g_contentLength )    ||
                    http::HeaderList::equalsIgnoreCase( name, HttpHeader::g_transferEncoding ) ||
                    http::HeaderList::equalsIgnoreCase( name, HttpHeader::g_connection );
            }

            /**
             * @brief Whether a response takes this as a custom header
             */

            static bool isValidCustomHeader(
                SAA_in      const std::string&                                  name,
                SAA_in      const std::string&                                  value
                ) NOEXCEPT
            {
                return
                    httpserver::detail::ParserHelpers::isValidName( name ) &&
                    httpserver::detail::ParserHelpers::isValidValue( value ) &&
                    ! isGeneratedHeader( name );
            }

        private:

            /**
             * @brief Validates a caller / backend supplied response header
             *
             * The name must be a valid token, the value must carry no control characters
             * and the header must not be one of the headers which the response generates
             * itself (in any case) - otherwise the response would carry two framing headers
             * which HTTP clients and proxies resolve differently
             */

            void chkCustomHeader(
                SAA_in      const std::string&                                  name,
                SAA_in      const std::string&                                  value
                ) const
            {
                BL_CHK(
                    false,
                    httpserver::detail::ParserHelpers::isValidName( name ),
                    BL_MSG()
                        << "Invalid custom response header name: '"
                        << name
                        << "'"
                    );

                BL_CHK(
                    false,
                    httpserver::detail::ParserHelpers::isValidValue( value ),
                    BL_MSG()
                        << "Invalid characters in the value of custom response header '"
                        << name
                        << "'"
                    );

                BL_CHK(
                    true,
                    isGeneratedHeader( name ),
                    BL_MSG()
                        << "Custom response header '"
                        << name
                        << "' is generated by the server and can't be provided"
                    );
            }

            static std::string getStockResponse( HttpStatusCode status )
            {
                /*
                 * Not through a stream, for the reason in http::StatusStrings::getStatusLine( )
                 */

                return "{\"statusCode\" : " + std::to_string( static_cast< unsigned int >( status ) ) + "}";
            }

        protected:

            ResponseT( SAA_in const HttpStatusCode status )
                :
                m_status( status ),
                m_content( getStockResponse( status ) ),
                m_headers( getRequiredHeaders( m_status, m_content, cpp::copy( HttpHeader::g_contentTypeDefault ) ) ),
                m_headSize( 0U )
            {
                buildResponse();
            }

            ResponseT(
                SAA_in          const HttpStatusCode                            status,
                SAA_in          std::string&&                                   content,
                SAA_in_opt      std::string&&                                   contentType = std::string(),
                SAA_in_opt      HeadersMap&&                                    customHeaders = HeadersMap()
                )
                :
                m_status( status ),
                m_content( BL_PARAM_FWD( content ) ),
                m_headers(
                    getRequiredHeaders(
                        m_status,
                        m_content,
                        contentType.empty() ?
                            cpp::copy( HttpHeader::g_contentTypeDefault ) :
                            BL_PARAM_FWD( contentType )
                        )
                    ),
                m_headSize( 0U )
            {
                for( auto& header : customHeaders )
                {
                    /*
                     * The custom headers may come from a remote backend, so they must be
                     * validated before they are concatenated into the response - a value
                     * which carries CRLF would otherwise split the response, and a framing
                     * header in a different case would be emitted next to the generated one
                     */

                    chkCustomHeader( header.first /* name */, header.second /* value */ );

                    const auto pair = m_headers.emplace( std::move( header ) );

                    BL_CHK(
                        false,
                        pair.second,
                        BL_MSG()
                            << "Custom header matching an automatically generated header: '"
                            << pair.first -> first /* header name */
                            << HttpHeader::g_nameSeparator
                            << HttpHeader::g_space
                            << pair.first -> second /* header value */
                            << "'"
                        );
                }

                buildResponse();
            }

            void buildResponse()
            {
                cpp::SafeOutputStringStream oss;

                /*
                 * Get the string for the status code (the string ends with \r\n)
                 */

                oss << http::StatusStrings::getStatusLine( m_status );

                for( const auto& header : m_headers )
                {
                    oss
                        << header.first
                        << HttpHeader::g_nameSeparator
                        << HttpHeader::g_space
                        << header.second
                        << HttpHeader::g_crlf;
                }

                /*
                 * Add the empty line separating the headers from the content
                 */

                oss << HttpHeader::g_crlf;

                m_serialized = oss.str();
                m_headSize = m_serialized.size();

                if( canHaveContent( m_status ) )
                {
                    m_serialized += m_content;
                }
            }

        public:

            auto content() const NOEXCEPT -> const std::string&
            {
                return m_content;
            }

            auto status() const NOEXCEPT -> HttpStatusCode
            {
                return m_status;
            }

            auto headers() const NOEXCEPT -> const HeadersMap&
            {
                return m_headers;
            }

            auto getSerialized() const NOEXCEPT -> const std::string&
            {
                return m_serialized;
            }

            /**
             * @brief The size of the status line and the headers, with the blank line behind them: how much of
             * getSerialized( ) answers a HEAD
             */

            std::size_t headSize() const NOEXCEPT
            {
                return m_headSize;
            }
        };

        typedef om::ObjectImpl< ResponseT<> > Response;

    } // httpserver

} // bl

#endif /* __BL_HTTPSERVER_RESPONSE_H_ */
