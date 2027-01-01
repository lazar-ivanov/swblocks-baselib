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

#ifndef __UTEST_TESTRESTSERVERREPLIES_H_
#define __UTEST_TESTRESTSERVERREPLIES_H_

#include <baselib/examples/echoserver/EchoServerProcessingContext.h>

#include <baselib/rest/BaseRestServerProcessingContext.h>
#include <baselib/rest/RestUtils.h>

#include <baselib/messaging/BrokerErrorCodes.h>
#include <baselib/messaging/MessagingUtils.h>

#include <baselib/data/models/Http.h>
#include <baselib/data/models/JsonMessaging.h>
#include <baselib/data/DataBlock.h>
#include <baselib/data/DataModelObject.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/Logging.h>
#include <baselib/core/ObjModel.h>
#include <baselib/core/OS.h>
#include <baselib/core/Uuid.h>
#include <baselib/core/Utils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <exception>
#include <functional>
#include <new>
#include <string>
#include <utility>

#include <utests/baselib/LoggerUtils.h>
#include <utests/baselib/RestBridgeTestUtils.h>
#include <utests/baselib/Utf.h>

/************************************************************************
 * WHAT A REST SERVER BEHIND THE GATEWAY REPLIES, without a broker - findings 37 and 38 and N24 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-40 of
 * notes/plans/http2-full-review-implementation-plan.md
 */

namespace utest
{
    namespace restserver
    {
        typedef bl::dm::messaging::BrokerProtocol                               BrokerProtocol;
        typedef bl::dm::http::HttpResponseMetadata                              HttpResponseMetadata;
        typedef bl::om::ObjPtrCopyable< bl::data::DataBlock >                   block_t;

        /**
         * @brief A REST server whose processor is a case's, and which processes a request where it is called
         */

        template
        <
            typename E = void
        >
        class ServerProbeT : public bl::rest::BaseRestServerProcessingContext< ServerProbeT< E > >
        {
            BL_DECLARE_OBJECT_IMPL( ServerProbeT )

        public:

            typedef std::function< bl::om::ObjPtr< HttpResponseMetadata > ( SAA_in const block_t& block ) > processor_t;

        protected:

            typedef bl::rest::BaseRestServerProcessingContext< ServerProbeT< E > >  base_type;

            const processor_t                                                   m_processor;

            ServerProbeT(
                SAA_in          const processor_t&                              processor,
                SAA_in          const bool                                      isGraphQLServer,
                SAA_in          std::string&&                                   requiredContentType
                )
                :
                base_type(
                    isGraphQLServer,
                    false                                                       /* isAuthnticationAlwaysRequired */,
                    BL_PARAM_FWD( requiredContentType ),
                    bl::data::datablocks_pool_type::createInstance(),
                    bl::om::ProxyImpl::createInstance< bl::om::Proxy >( false /* strongRef */ ),
                    std::string()                                               /* tokenType */
                    ),
                m_processor( processor )
            {
            }

        public:

            auto processingSync(
                SAA_in          const bl::om::ObjPtr< BrokerProtocol >&         brokerProtocol,
                SAA_in          const block_t&                                  block
                )
                -> bl::om::ObjPtr< HttpResponseMetadata >
            {
                BL_UNUSED( brokerProtocol );

                return m_processor( block );
            }

            void process( SAA_in const bl::om::ObjPtr< BrokerProtocol >& brokerProtocol, SAA_in const block_t& block )
            {
                base_type::processingImpl( brokerProtocol, block );
            }
        };

        typedef bl::om::ObjectImpl< ServerProbeT<> >                            ServerProbe;

        inline auto blockOf( SAA_in const std::string& content ) -> block_t
        {
            const auto block = bl::data::DataBlock::createInstance();

            block -> reset();
            block -> write( content.data(), content.size() );
            block -> setOffset1( block -> size() );

            return block_t( block );
        }

        inline auto requestWith(
            SAA_in          const bl::http::HeadersMap&                         headers,
            SAA_in_opt      const std::string&                                  urlPath = "/page",
            SAA_in_opt      const std::string&                                  method = "POST"
            )
            -> bl::om::ObjPtr< BrokerProtocol >
        {
            const auto metadata = bl::dm::http::HttpRequestMetadata::createInstance();

            metadata -> method( bl::cpp::copy( method ) );
            metadata -> urlPath( bl::cpp::copy( urlPath ) );

            for( const auto& header : headers )
            {
                metadata -> headersLvalue()[ header.first ] = header.second;
            }

            const auto payload = bl::dm::http::HttpRequestMetadataPayload::createInstance();

            payload -> httpRequestMetadata( bl::om::copy( metadata ) );

            auto protocol = bl::messaging::MessagingUtils::createBrokerProtocolMessage(
                bl::messaging::MessageType::AsyncRpcDispatch,
                bl::uuids::create()                                             /* conversationId */,
                std::string()                                                   /* tokenType */,
                std::string()                                                   /* tokenData */
                );

            protocol -> targetPeerId( bl::uuids::uuid2string( bl::uuids::create() ) );
            protocol -> passThroughUserData( bl::dm::DataModelUtils::castTo< bl::dm::Payload >( payload ) );

            return protocol;
        }

        /**
         * @brief A reply as the gateway reads it
         */

        struct Reply
        {
            int                                                                 status;
            std::string                                                         contentType;
            std::size_t                                                         headers;
            std::string                                                         content;
            block_t                                                             message;
        };

        inline Reply replyOf(
            SAA_in          const ServerProbe::processor_t&                     processor,
            SAA_in_opt      const bool                                          isGraphQLServer = false,
            SAA_in_opt      const std::string&                                  requiredContentType = std::string(),
            SAA_in_opt      const bl::om::ObjPtr< BrokerProtocol >&             request =
                                requestWith( bl::http::HeadersMap() ),
            SAA_in_opt      const bool                                          isRedacted = true
            )
        {
            using namespace bl;

            const auto server = om::lockDisposable(
                ServerProbe::createInstance( processor, isGraphQLServer, cpp::copy( requiredContentType ) )
                );

            server -> redactErrorResponses( isRedacted );

            const auto block = blockOf( "the request" );

            server -> process( request, block );

            const auto protocol =
                messaging::MessagingUtils::deserializeBlockToObjects( block, true /* brokerProtocolOnly */ ).first;

            const auto payload = dm::DataModelUtils::castTo< dm::http::HttpResponseMetadataPayload >(
                protocol -> passThroughUserData()
                );

            const auto& metadata = payload -> httpResponseMetadata();

            UTF_REQUIRE( metadata );

            Reply reply;

            reply.status = metadata -> httpStatusCode();
            reply.contentType = metadata -> contentType();
            reply.headers = metadata -> headers().size();
            reply.content.assign( block -> begin(), block -> begin() + block -> offset1() );
            reply.message = block;

            return reply;
        }

        inline auto okMetadata() -> bl::om::ObjPtr< HttpResponseMetadata >
        {
            auto metadata = HttpResponseMetadata::createInstance();

            metadata -> httpStatusCode( 200 );
            metadata -> contentType( "text/plain" );

            return metadata;
        }

        inline bool has( SAA_in const std::string& text, SAA_in const std::string& what )
        {
            return std::string::npos != text.find( what );
        }

        /**
         * @brief A type which derives from one of those the library throws for bad input
         */

        class DerivedUserMessageException : public bl::UserMessageException
        {
        };

    } // restserver

} // utest

/**
 * @brief A reply which does not fit a block is replaced by a short one which says so
 */

UTF_AUTO_TEST_CASE( RestServer_AReplyWhichDoesNotFitTests )
{
    using namespace bl;
    using namespace utest::restserver;

    const auto capacity = data::DataBlock::createInstance() -> capacity();

    const auto withContent = []( SAA_in const std::size_t size ) -> ServerProbe::processor_t
    {
        return [ size ]( SAA_in const block_t& block ) -> om::ObjPtr< HttpResponseMetadata >
        {
            const std::string content( size, 'c' );

            block -> reset();
            block -> write( content.data(), content.size() );

            auto metadata = okMetadata();

            metadata -> headersLvalue()[ "X-Of-The-Processor" ] = "1";

            return metadata;
        };
    };

    const auto withHeader = [ capacity ]( SAA_in const block_t& block ) -> om::ObjPtr< HttpResponseMetadata >
    {
        block -> reset();

        auto metadata = okMetadata();

        metadata -> headersLvalue()[ "X-Of-The-Processor" ] = std::string( capacity - 16U, 'h' );

        return metadata;
    };

    /*
     * A server logs a 500 as an error
     */

    const Logging::LineLoggerPusher pushLogger( &utest::errorToDebugLineLogger );

    for( const auto isGraphQLServer : { false, true } )
    {
        for( const auto& reply :
            {
                replyOf( withContent( capacity - 16U ), isGraphQLServer ),
                replyOf( withContent( capacity ), isGraphQLServer ),
                replyOf( withHeader, isGraphQLServer ),
            } )
        {
            UTF_CHECK_EQUAL( reply.status, 500 );
            UTF_CHECK_EQUAL( reply.contentType, http::HttpHeader::g_contentTypeJsonUtf8 );
            UTF_CHECK_EQUAL( reply.headers, 0U );
            UTF_CHECK( has( reply.content, "The response is too large" ) );
            UTF_CHECK_EQUAL( has( reply.content, "\"errors\"" ), isGraphQLServer );
        }

        /*
         * One which the processor itself could not write
         */

        const auto tooLarge = replyOf( withContent( capacity + 1U ), isGraphQLServer );

        UTF_CHECK_EQUAL( tooLarge.status, 500 );
        UTF_CHECK_EQUAL( tooLarge.headers, 0U );

        const auto large = replyOf( withContent( capacity - 8U * 1024U ), isGraphQLServer );

        UTF_CHECK_EQUAL( large.status, 200 );
        UTF_CHECK_EQUAL( large.headers, 1U );
        UTF_CHECK_EQUAL( large.content.size(), capacity - 8U * 1024U );
    }

    /*
     * The largest one which goes out as it is has room for what the broker adds. Without it the broker would refuse the
     * reply, and nobody would hear of it
     */

    std::size_t sent = capacity - 8U * 1024U;

    for( std::size_t replaced = capacity; replaced - sent > 1U; )
    {
        const auto size = sent + ( replaced - sent ) / 2U;

        ( 200 == replyOf( withContent( size ) ).status ? sent : replaced ) = size;
    }

    UTF_CHECK_NO_THROW( utest::restbridge::writeAsTheBroker( replyOf( withContent( sent ) ).message ) );
}

/**
 * @brief The text of a failure can have any size too. Its document says so if it does not fit, and the status stays
 */

UTF_AUTO_TEST_CASE( RestServer_AFailureWhichDoesNotFitTests )
{
    using namespace bl;
    using namespace utest::restserver;

    const auto capacity = data::DataBlock::createInstance() -> capacity();

    for( const auto isGraphQLServer : { false, true } )
    {
        for( const auto size : { capacity / 3U, capacity, 2U * capacity } )
        {
            const auto reply = replyOf(
                [ size ]( SAA_in const block_t& ) -> om::ObjPtr< HttpResponseMetadata >
                {
                    BL_THROW_USER( BL_MSG() << "It is wrong: " << std::string( size, 'w' ) );

                    return nullptr;
                },
                isGraphQLServer
                );

            /*
             * The JSON document has the text three times, and the one for GraphQL once
             */

            const bool isWhole = isGraphQLServer && size < capacity;

            UTF_CHECK_EQUAL( reply.status, 400 );
            UTF_CHECK_EQUAL( reply.contentType, http::HttpHeader::g_contentTypeJsonUtf8 );
            UTF_CHECK_EQUAL( has( reply.content, "It is wrong: " ), isWhole );
            UTF_CHECK_EQUAL( has( reply.content, "What describes the failure is too large" ), ! isWhole );
        }
    }

    /*
     * And the dump, where the answers are not redacted. A server logs a 500 as an error
     */

    const Logging::LineLoggerPusher pushLogger( &utest::errorToDebugLineLogger );

    const auto reply = replyOf(
        [ capacity ]( SAA_in const block_t& ) -> om::ObjPtr< HttpResponseMetadata >
        {
            BL_THROW( UnexpectedException(), BL_MSG() << std::string( capacity, 'w' ) );

            return nullptr;
        },
        false                                                                   /* isGraphQLServer */,
        std::string()                                                           /* requiredContentType */,
        requestWith( http::HeadersMap() ),
        false                                                                   /* isRedacted */
        );

    UTF_CHECK_EQUAL( reply.status, 500 );
    UTF_CHECK( has( reply.content, "What describes the failure is too large" ) );
}

/**
 * @brief A reply which cannot be sent, whatever is wrong with it, is answered as a failure of the server's. Without an
 * answer the client would wait until its request times out
 */

UTF_AUTO_TEST_CASE( RestServer_AReplyWhichCannotBeSentTests )
{
    using namespace bl;
    using namespace utest::restserver;

    const auto with = [](
        SAA_in          const bool                                              hasStatus,
        SAA_in          const std::string&                                      contentType,
        SAA_in_opt      const std::string&                                      header
        )
        -> ServerProbe::processor_t
    {
        return [ = ]( SAA_in const block_t& ) -> om::ObjPtr< HttpResponseMetadata >
        {
            auto metadata = HttpResponseMetadata::createInstance();

            if( hasStatus )
            {
                metadata -> httpStatusCode( 201 );
            }

            metadata -> contentType( contentType );
            metadata -> headersLvalue()[ "X-Of-The-Processor" ] = header;

            return metadata;
        };
    };

    /*
     * A server logs a 500 as an error
     */

    const Logging::LineLoggerPusher pushLogger( &utest::errorToDebugLineLogger );

    for( const auto isGraphQLServer : { false, true } )
    {
        for( const auto& reply :
            {
                /*
                 * What the model does not write
                 */

                replyOf( with( false, "text/plain", "1" ), isGraphQLServer ),
                replyOf( with( true, "", "1" ), isGraphQLServer ),

                /*
                 * What the broker does not read: Latin-1 in a document of JSON
                 */

                replyOf( with( true, "text/plain", "caf\xE9" ), isGraphQLServer ),
                replyOf( with( true, "text/pl\xE4in", "1" ), isGraphQLServer ),
            } )
        {
            UTF_CHECK_EQUAL( reply.status, 500 );
            UTF_CHECK_EQUAL( reply.contentType, http::HttpHeader::g_contentTypeJsonUtf8 );
            UTF_CHECK_EQUAL( reply.headers, 0U );
            UTF_CHECK_EQUAL( has( reply.content, "\"errors\"" ), isGraphQLServer );
        }

        const auto sent = replyOf( with( true, "text/plain", "caf\xC3\xA9" ), isGraphQLServer );

        UTF_CHECK_EQUAL( sent.status, 201 );
        UTF_CHECK_EQUAL( sent.headers, 1U );
        UTF_CHECK_EQUAL( sent.content, "the request" );
    }
}

/**
 * @brief A message which does not say what is requested is a bad request, and reaches no processor
 */

UTF_AUTO_TEST_CASE( RestServer_ARequestWithoutItsMetadataTests )
{
    using namespace bl;
    using namespace utest::restserver;

    for( const std::string userData :
        {
            "",
            "{ \"another\": 1 }",
            "{ \"httpRequestMetadata\": 1 }",
            "{ \"httpRequestMetadata\": { \"urlPath\": \"/page\" } }",
        } )
    {
        const auto request = requestWith( http::HeadersMap() );

        request -> passThroughUserData(
            userData.empty() ?
                om::ObjPtr< dm::Payload >() : dm::DataModelUtils::loadFromJsonText< dm::Payload >( userData )
            );

        bool isProcessed = false;

        const auto reply = replyOf(
            [ &isProcessed ]( SAA_in const block_t& ) -> om::ObjPtr< HttpResponseMetadata >
            {
                isProcessed = true;

                return okMetadata();
            },
            false                                                               /* isGraphQLServer */,
            std::string()                                                       /* requiredContentType */,
            request
            );

        if( 400 != reply.status || isProcessed )
        {
            UTF_ERROR_MESSAGE( "A request with '" + userData + "' is answered with " + std::to_string( reply.status ) );
        }
    }
}

/**
 * @brief The status of a request whose processor throws: what the exception says itself, then what its error code says,
 * then a 400 for bad input, and a 500 for everything else
 */

UTF_AUTO_TEST_CASE( RestServer_TheStatusSaysWhoseFaultItIsTests )
{
    using namespace bl;
    using namespace bl::messaging;
    using namespace utest::restserver;

    const auto thrown = []( SAA_in const std::function< void () >& throwIt ) -> std::exception_ptr
    {
        try
        {
            throwIt();
        }
        catch( std::exception& )
        {
            return std::current_exception();
        }

        return nullptr;
    };

    const auto withCode = []( SAA_in const eh::errc::errc_t code ) -> std::exception_ptr
    {
        return std::make_exception_ptr(
            SystemException::create( eh::errc::make_error_code( code ), BL_SYSTEM_ERROR_DEFAULT_MSG )
            );
    };

    const auto withStatus = []( SAA_in const int status ) -> std::exception_ptr
    {
        return std::make_exception_ptr( HttpServerException() << eh::errinfo_http_status_code( status ) );
    };

    struct Row
    {
        std::string                                                             what;
        std::exception_ptr                                                      exception;
        int                                                                     status;
    };

    const Row rows[] =
    {
        /*
         * About input
         */

        { "JsonException", std::make_exception_ptr( JsonException() ), 400 },
        { "UserMessageException", std::make_exception_ptr( UserMessageException() ), 400 },
        { "InvalidDataFormatException", std::make_exception_ptr( InvalidDataFormatException() ), 400 },
        { "ArgumentException", std::make_exception_ptr( ArgumentException() ), 400 },
        {
            "bad_lexical_cast",
            thrown( []() -> void { ( void ) utils::lexical_cast< int >( std::string( "x" ) ); } ),
            400
        },
        { "derived from UserMessageException", std::make_exception_ptr( DerivedUserMessageException() ), 400 },
        { "UserAuthenticationException", std::make_exception_ptr( UserAuthenticationException() ), 400 },

        /*
         * Nobody knows
         */

        { "UnexpectedException", std::make_exception_ptr( UnexpectedException() ), 500 },
        { "TimeoutException", std::make_exception_ptr( TimeoutException() ), 500 },
        { "BufferTooSmallException", std::make_exception_ptr( BufferTooSmallException() ), 500 },
        { "NotFoundException", std::make_exception_ptr( NotFoundException() ), 500 },
        { "bad_alloc", std::make_exception_ptr( std::bad_alloc() ), 500 },
        {
            "an error code of another category",
            std::make_exception_ptr(
                SystemException::create( asio::error::host_not_found, BL_SYSTEM_ERROR_DEFAULT_MSG )
                ),
            500
        },
        { "an error code without a meaning", withCode( eh::errc::io_error ), 500 },

        /*
         * The error codes, also where the type speaks of input
         */

        { "AuthorizationFailed", withCode( BrokerErrorCodes::AuthorizationFailed ), 401 },
        { "TargetPeerNotFound", withCode( BrokerErrorCodes::TargetPeerNotFound ), 503 },
        { "TargetPeerQueueFull", withCode( BrokerErrorCodes::TargetPeerQueueFull ), 503 },
        { "ProtocolValidationFailed", withCode( BrokerErrorCodes::ProtocolValidationFailed ), 500 },
        { "no_such_file_or_directory", withCode( eh::errc::no_such_file_or_directory ), 404 },
        { "operation_not_supported", withCode( eh::errc::operation_not_supported ), 501 },
        { "operation_not_permitted", withCode( eh::errc::operation_not_permitted ), 403 },
        {
            "a JsonException with an error code",
            std::make_exception_ptr( JsonException() << eh::errinfo_errno( eh::errc::no_such_file_or_directory ) ),
            404
        },

        /*
         * What a processor says
         */

        { "HttpServerException, 404", withStatus( 404 ), 404 },
        { "HttpServerException, 503", withStatus( 503 ), 503 },
        { "HttpServerException, 400", withStatus( 400 ), 400 },
        { "HttpServerException, 599", withStatus( 599 ), 599 },
        { "HttpServerException, 200", withStatus( 200 ), 500 },
        { "HttpServerException, 399", withStatus( 399 ), 500 },
        { "HttpServerException, 600", withStatus( 600 ), 500 },
        { "HttpServerException, none", std::make_exception_ptr( HttpServerException() ), 500 },
        {
            "HttpServerException, 409 and an error code",
            std::make_exception_ptr(
                HttpServerException() << eh::errinfo_http_status_code( 409 ) <<
                    eh::errinfo_errno( eh::errc::no_such_file_or_directory )
                ),
            409
        },
        {
            "HttpException, 404",
            std::make_exception_ptr( HttpException() << eh::errinfo_http_status_code( 404 ) ),
            500
        },
    };

    /*
     * A server logs a 500 as an error
     */

    const Logging::LineLoggerPusher pushLogger( &utest::errorToDebugLineLogger );

    for( const auto isGraphQLServer : { false, true } )
    {
        for( const auto& row : rows )
        {
            const auto reply = replyOf(
                [ &row ]( SAA_in const block_t& ) -> om::ObjPtr< HttpResponseMetadata >
                {
                    cpp::safeRethrowException( row.exception );

                    return nullptr;
                },
                isGraphQLServer
                );

            if( reply.status != row.status )
            {
                UTF_ERROR_MESSAGE(
                    row.what + " is answered with " + std::to_string( reply.status ) + ", and not with " +
                    std::to_string( row.status )
                    );
            }

            UTF_CHECK_EQUAL( reply.contentType, http::HttpHeader::g_contentTypeJsonUtf8 );
            UTF_CHECK( ! reply.content.empty() );
        }
    }
}

/**
 * @brief The content type which a server requires is the configured one, whatever the case and the parameters of the
 * request's
 */

UTF_AUTO_TEST_CASE( RestServer_TheRequiredContentTypeTests )
{
    using namespace bl;
    using namespace utest::restserver;

    const auto replyTo = []( SAA_in const std::string& required, SAA_in const std::string& given ) -> Reply
    {
        http::HeadersMap headers;

        headers.emplace( "content-type", given );

        return replyOf(
            []( SAA_in const block_t& ) -> om::ObjPtr< HttpResponseMetadata >
            {
                return okMetadata();
            },
            false /* isGraphQLServer */,
            required,
            requestWith( headers )
            );
    };

    for( const std::string required : { "application/json", "Application/JSON; charset=UTF-8" } )
    {
        for( const std::string given :
            { "application/json", "Application/JSON; charset=utf-8", "application/json ;x=1", "application/json;" } )
        {
            UTF_CHECK_EQUAL( replyTo( required, given ).status, 200 );
        }

        for( const std::string given :
            { "application/json-patch+json", "application/jso", "text/xml", "", ";application/json" } )
        {
            const auto reply = replyTo( required, given );

            UTF_CHECK_EQUAL( reply.status, 400 );
            UTF_CHECK( has( reply.content, "Unsupported" ) && has( reply.content, required ) );
        }
    }

    UTF_CHECK_EQUAL( replyTo( "text/xml", "text/xml; charset=UTF-8" ).status, 200 );
    UTF_CHECK_EQUAL( replyTo( "text/xml", "application/json" ).status, 400 );
}

/**
 * @brief The echo server refuses a content type without a content whether or not it writes to the log, and what it
 * writes there fails no request
 */

UTF_AUTO_TEST_CASE( EchoServer_ContentTypeWithoutContentTests )
{
    using namespace bl;
    using namespace utest::restserver;

    for( const auto isQuietMode : { false, true } )
    {
        const auto server = om::lockDisposable(
            echo::EchoServerProcessingContext::createInstance(
                isQuietMode,
                0UL                                                             /* maxProcessingDelayInMicroseconds */,
                false                                                           /* isGraphQLServer */,
                false                                                           /* isAuthnticationAlwaysRequired */,
                std::string()                                                   /* requiredContentType */,
                data::datablocks_pool_type::createInstance(),
                om::ProxyImpl::createInstance< om::Proxy >( false /* strongRef */ ),
                std::string()                                                   /* tokenType */,
                std::string()                                                   /* tokenData */
                )
            );

        for( const std::string name : { "Content-Type", "content-type", "CONTENT-TYPE" } )
        {
            http::HeadersMap headers;

            headers.emplace( name, http::HttpHeader::g_contentTypeJsonUtf8 );

            const auto request = requestWith( headers );

            /*
             * What it answers goes through the switch which decides on the failures of any REST server
             */

            for( const auto isRedacted : { true, false } )
            {
                server -> redactErrorResponses( isRedacted );

                const auto block = blockOf( "" );

                UTF_CHECK_EQUAL( server -> processingSync( request, block ) -> httpStatusCode(), 400 );

                UTF_CHECK_EQUAL(
                    has( std::string( block -> begin(), block -> begin() + block -> size() ), "<redacted>" ),
                    isRedacted
                    );
            }

            for( const std::string body : { "{ \"a\": 1 }", "not JSON", "{ \"a\": 1, \"a\": 2 }", "[ 1 ]" } )
            {
                const auto block = blockOf( body );

                UTF_CHECK_EQUAL( server -> processingSync( request, block ) -> httpStatusCode(), 200 );
                UTF_CHECK_EQUAL( std::string( block -> begin(), block -> begin() + block -> size() ), body );
            }
        }

        /*
         * Without a content type there is nothing to refuse
         */

        UTF_CHECK_EQUAL(
            server -> processingSync( requestWith( http::HeadersMap() ), blockOf( "" ) ) -> httpStatusCode(),
            200
            );
    }
}

/**
 * @brief The log of the echo server has each request, and no credential of the client's
 */

UTF_AUTO_TEST_CASE( EchoServer_NoCredentialReachesTheLogTests )
{
    using namespace bl;
    using namespace utest::restserver;

    const auto server = om::lockDisposable(
        echo::EchoServerProcessingContext::createInstance(
            false                                                               /* isQuietMode */,
            0UL                                                                 /* maxProcessingDelayInMicroseconds */,
            false                                                               /* isGraphQLServer */,
            false                                                               /* isAuthnticationAlwaysRequired */,
            std::string()                                                       /* requiredContentType */,
            data::datablocks_pool_type::createInstance(),
            om::ProxyImpl::createInstance< om::Proxy >( false /* strongRef */ ),
            std::string()                                                       /* tokenType */,
            std::string()                                                       /* tokenData */
            )
        );

    http::HeadersMap headers;

    headers.emplace( "cookie", "SECRET-1" );
    headers.emplace( "Authorization", "SECRET-2" );
    headers.emplace( "proxy-authorization", "SECRET-3" );
    headers.emplace( "x-own", "of the client" );

    const auto request = requestWith( headers );

    /*
     * A message which came through a broker has no token any more
     */

    const auto token = dm::messaging::AuthenticationToken::createInstance();

    token -> type( "cookies" );
    token -> data( "SECRET-4" );

    const auto identity = dm::messaging::PrincipalIdentityInfo::createInstance();

    identity -> authenticationToken( token );

    request -> principalIdentityInfo( identity );

    os::mutex lock;
    std::string logged;

    {
        const Logging::LineLoggerPusher logger(
            [ & ](
                SAA_in          const std::string&                              /* prefix */,
                SAA_in          const std::string&                              text,
                SAA_in          const bool                                      /* enableTimestamp */,
                SAA_in          const Logging::Level                            /* level */
                )
                -> void
            {
                BL_MUTEX_GUARD( lock );

                logged += text + "\n";
            }
            );

        ( void ) server -> processingSync( request, blockOf( "the body" ) );
    }

    BL_MUTEX_GUARD( lock );

    UTF_CHECK( has( logged, "\"/page\"" ) && has( logged, "of the client" ) );
    UTF_CHECK( ! has( logged, "SECRET" ) );

    UTF_CHECK_EQUAL( request -> principalIdentityInfo() -> authenticationToken() -> data(), "SECRET-4" );
}

#endif /* __UTEST_TESTRESTSERVERREPLIES_H_ */
