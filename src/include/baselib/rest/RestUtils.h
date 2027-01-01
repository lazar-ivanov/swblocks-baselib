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

#ifndef __BL_REST_RESTUTILS_H_
#define __BL_REST_RESTUTILS_H_

#include <baselib/messaging/BackendProcessingBase.h>
#include <baselib/messaging/BrokerErrorCodes.h>
#include <baselib/messaging/GraphQLErrorHelpers.h>

#include <baselib/httpserver/ServerBackendProcessing.h>
#include <baselib/httpserver/Response.h>

#include <baselib/tasks/Task.h>
#include <baselib/tasks/TaskBase.h>
#include <baselib/tasks/TasksUtils.h>

#include <baselib/data/eh/ServerErrorHelpers.h>
#include <baselib/data/models/Http.h>
#include <baselib/data/DataBlock.h>

#include <baselib/http/HeaderList.h>

#include <baselib/core/Uuid.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/StringUtils.h>
#include <baselib/core/Utils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <exception>
#include <string>

namespace bl
{
    namespace rest
    {
        template
        <
            typename E = void
        >
        class RestUtilsT
        {
            BL_DECLARE_STATIC( RestUtilsT )

        public:

            typedef http::Parameters::HttpStatusCode                HttpStatusCode;

            enum : std::size_t
            {
                /*
                 * What a message leaves free in its block. The broker hands it on in a block of the same size and
                 * writes into the protocol part first: the ids of both peers, which take 108 octets, and who the
                 * sender is, in place of its token
                 */

                BROKER_RESERVED_SIZE = 1024U,
            };

            /**
             * @brief Whether an HttpServerException names the status of the answer, from 400 to 599, and which
             *
             * Any other exception with a status got it from a server which was asked, and that says nothing here
             */

            static bool tryGetNamedStatus(
                SAA_in              const std::exception&           exception,
                SAA_inout           HttpStatusCode&                 httpStatusCode
                )
            {
                const auto* const serverException = dynamic_cast< const HttpServerException* >( &exception );
                const auto* const status = serverException ? serverException -> httpStatusCode() : nullptr;

                if( ! status || *status < 400 || *status > 599 )
                {
                    return false;
                }

                httpStatusCode = static_cast< HttpStatusCode >( *status );

                return true;
            }

            static void updateHttpStatusFromException(
                SAA_inout           std::exception&                 exception,
                SAA_inout           HttpStatusCode&                 httpStatusCode
                )
            {
                using namespace bl::messaging;

                if( tryGetNamedStatus( exception, httpStatusCode /* INOUT */ ) )
                {
                    /*
                     * Whoever names the status means it, whatever error code goes along
                     */

                    return;
                }

                /*
                 * Try to map the generic error codes to meaningful HTTP statuses
                 */

                int errorCodeValue = 0;

                const auto* ec = eh::get_error_info< eh::errinfo_error_code >( exception );

                if( ec && ec -> category() == eh::generic_category() )
                {
                    errorCodeValue = ec -> value();
                }
                else
                {
                    const auto* errNo = eh::get_error_info< eh::errinfo_errno >( exception );

                    if( errNo )
                    {
                        errorCodeValue = *errNo;
                    }
                }

                if( errorCodeValue )
                {
                    switch( static_cast< eh::errc::errc_t >( errorCodeValue ) )
                    {
                        default:
                            break;

                        case BrokerErrorCodes::AuthorizationFailed:
                            httpStatusCode = http::Parameters::HTTP_CLIENT_ERROR_UNAUTHORIZED;
                            break;

                        /*
                         * Both are a state of the other side which passes, so another try is worth it, and a full
                         * queue is an overload (decision D4 in notes/plans/http2-branch-review-implementation-plan.md)
                         */

                        case BrokerErrorCodes::TargetPeerNotFound:
                        case BrokerErrorCodes::TargetPeerQueueFull:
                            httpStatusCode = http::Parameters::HTTP_SERVER_ERROR_SERVICE_UNAVAILABLE;
                            break;

                        /*
                         * The server has written the message which the broker cannot read, so the fault is its own
                         */

                        case BrokerErrorCodes::ProtocolValidationFailed:
                            httpStatusCode = http::Parameters::HTTP_SERVER_ERROR_INTERNAL;
                            break;

                        case eh::errc::no_such_file_or_directory:
                            httpStatusCode = http::Parameters::HTTP_CLIENT_ERROR_NOT_FOUND;
                            break;

                        case eh::errc::operation_not_supported:
                            httpStatusCode = http::Parameters::HTTP_SERVER_ERROR_NOT_IMPLEMENTED;
                            break;

                        case eh::errc::operation_not_permitted:
                            httpStatusCode = http::Parameters::HTTP_CLIENT_ERROR_FORBIDDEN;
                            break;

                    }
                }
            }

            /**
             * @brief The status which a REST server answers a failed request with
             *
             * In this order:
             *
             *  - the status which an HttpServerException names, so that a processor can choose it - see
             *    tryGetNamedStatus( )
             *  - what updateHttpStatusFromException( ) makes of the error codes it knows
             *  - a 400 for the types which this library throws when it reads or checks input. In a processor that is
             *    mostly the request. The type does not prove it: one which reads a broken file of its own answers 400
             *    as well, unless it says otherwise
             *  - a 500, since nobody knows whose fault it is
             */

            static auto httpStatusFromException( SAA_inout std::exception& exception ) -> HttpStatusCode
            {
                const bool isAboutInput =
                    dynamic_cast< const JsonException* >( &exception ) ||
                    dynamic_cast< const UserMessageException* >( &exception ) ||
                    dynamic_cast< const InvalidDataFormatException* >( &exception ) ||
                    dynamic_cast< const ArgumentException* >( &exception ) ||
                    dynamic_cast< const utils::bad_lexical_cast* >( &exception );

                auto result = isAboutInput ?
                    http::Parameters::HTTP_CLIENT_ERROR_BAD_REQUEST : http::Parameters::HTTP_SERVER_ERROR_INTERNAL;

                updateHttpStatusFromException( exception, result /* INOUT */ );

                return result;
            }

            /**
             * @brief Whether a message with a content of this size and this protocol part gets through the broker in
             * the given block
             */

            static bool fitsBlock(
                SAA_in              const om::ObjPtr< data::DataBlock >&    block,
                SAA_in              const std::size_t                       contentSize,
                SAA_in              const std::string&                      protocolData
                ) NOEXCEPT
            {
                return contentSize + protocolData.size() + BROKER_RESERVED_SIZE <= block -> capacity();
            }

            /**
             * @brief Whether a text is valid UTF-8 (RFC 3629 4): whole sequences, none longer than it has to
             * be, no surrogate and nothing above U+10FFFF
             */

            static bool isUtf8( SAA_in const std::string& text ) NOEXCEPT
            {
                const auto octetAt = [ &text ]( SAA_in const std::size_t pos ) -> unsigned
                {
                    return pos < text.size() ? static_cast< unsigned char >( text[ pos ] ) : 0U;
                };

                for( std::size_t pos = 0U; pos < text.size(); )
                {
                    const auto lead = octetAt( pos );

                    if( lead < 0x80U )
                    {
                        ++pos;

                        continue;
                    }

                    const std::size_t size =
                        lead >= 0xC2U && lead <= 0xDFU ? 2U :
                        lead >= 0xE0U && lead <= 0xEFU ? 3U :
                        lead >= 0xF0U && lead <= 0xF4U ? 4U : 0U;

                    /*
                     * What the second octet may be depends on the first one
                     */

                    const auto second = octetAt( pos + 1U );

                    if(
                        0U == size ||
                        second < ( 0xE0U == lead ? 0xA0U : 0xF0U == lead ? 0x90U : 0x80U ) ||
                        second > ( 0xEDU == lead ? 0x9FU : 0xF4U == lead ? 0x8FU : 0xBFU )
                        )
                    {
                        return false;
                    }

                    for( std::size_t i = 2U; i < size; ++i )
                    {
                        const auto next = octetAt( pos + i );

                        if( next < 0x80U || next > 0xBFU )
                        {
                            return false;
                        }
                    }

                    pos += size;
                }

                return true;
            }

            /**
             * @brief Whether two values of Content-Type name the same media type, whatever their parameters and their
             * case (RFC 9110 8.3.1)
             */

            static bool isSameMediaType(
                SAA_in              const std::string&              first,
                SAA_in              const std::string&              second
                )
            {
                const auto mediaTypeOf = []( SAA_in const std::string& contentType ) -> std::string
                {
                    return str::ascii::trim_ws_copy( contentType.substr( 0U, contentType.find( ';' ) ) );
                };

                return http::HeaderList::equalsIgnoreCase( mediaTypeOf( first ), mediaTypeOf( second ) );
            }

            /**
             * @brief Formats an exception as a simple JSON server error response body
             *
             * The response of an HTTP gateway goes out to a client which may be untrusted, so
             * the first entry point below - the one every caller uses by default - returns the
             * redacted document; the unredacted variant is the explicit opt-out for an internal
             * deployment which scrapes the full diagnostics over HTTP
             */

            static auto formatEhResponseSimpleJson(
                SAA_in              const HttpStatusCode            httpStatusCode,
                SAA_in              const std::exception_ptr&       eptr
                )
                -> om::ObjPtr< httpserver::Response >
            {
                return formatEhResponseSimpleJsonImpl(
                    httpStatusCode,
                    eptr,
                    true                                                    /* redactErrorResponses */
                    );
            }

            static auto formatEhResponseSimpleJsonUnredacted(
                SAA_in              const HttpStatusCode            httpStatusCode,
                SAA_in              const std::exception_ptr&       eptr
                )
                -> om::ObjPtr< httpserver::Response >
            {
                return formatEhResponseSimpleJsonImpl(
                    httpStatusCode,
                    eptr,
                    false                                                   /* redactErrorResponses */
                    );
            }

            /**
             * @brief The JSON server error document a REST server places in a response body
             *
             * @param redactErrorResponses when 'true' (the default of every caller) the
             * properties which disclose the internals of the server are removed
             */

            static auto getServerErrorAsJson(
                SAA_in              const std::exception_ptr&                   eptr,
                SAA_in              const bool                                  redactErrorResponses,
                SAA_in_opt          const eh::void_exception_callback_t&        exceptionCallback =
                    dm::ServerErrorHelpers::defaultEhCallback()
                )
                -> std::string
            {
                return redactErrorResponses ?
                    dm::ServerErrorHelpers::getRedactedServerErrorAsJson( eptr, exceptionCallback ) :
                    dm::ServerErrorHelpers::getServerErrorAsJson( eptr, exceptionCallback );
            }

            static auto formatEhResponseGraphQL(
                SAA_in              const HttpStatusCode            httpStatusCode,
                SAA_in              const std::exception_ptr&       eptr
                )
                -> om::ObjPtr< httpserver::Response >
            {
                using namespace bl::messaging;

                auto httpStatusCodeActual = httpStatusCode;

                auto contentJson = GraphQLErrorHelpers::getServerErrorAsGraphQL(
                    eptr,
                    cpp::bind(
                        &updateHttpStatusFromException,
                        _1,
                        cpp::ref( httpStatusCodeActual )
                        )
                    );

                return httpserver::Response::createInstance(
                    httpStatusCodeActual                                    /* httpStatusCode */,
                    std::move( contentJson )                                /* content */,
                    cpp::copy( http::HttpHeader::g_contentTypeJsonUtf8 )    /* contentType */
                    );
            }

        private:

            static auto formatEhResponseSimpleJsonImpl(
                SAA_in              const HttpStatusCode            httpStatusCode,
                SAA_in              const std::exception_ptr&       eptr,
                SAA_in              const bool                      redactErrorResponses
                )
                -> om::ObjPtr< httpserver::Response >
            {
                using namespace bl::messaging;

                auto httpStatusCodeActual = httpStatusCode;

                auto contentJson = getServerErrorAsJson(
                    eptr,
                    redactErrorResponses,
                    cpp::bind(
                        &updateHttpStatusFromException,
                        _1,
                        cpp::ref( httpStatusCodeActual )
                        )
                    );

                return httpserver::Response::createInstance(
                    httpStatusCodeActual                                    /* httpStatusCode */,
                    std::move( contentJson )                                /* content */,
                    cpp::copy( http::HttpHeader::g_contentTypeJsonUtf8 )    /* contentType */
                    );
            }
        };

        typedef RestUtilsT<> RestUtils;

    } // rest

} // bl

#endif /* __BL_REST_RESTUTILS_H_ */
