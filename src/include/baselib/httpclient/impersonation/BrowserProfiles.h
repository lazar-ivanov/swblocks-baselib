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

#ifndef __BL_HTTPCLIENT_IMPERSONATION_BROWSERPROFILES_H_
#define __BL_HTTPCLIENT_IMPERSONATION_BROWSERPROFILES_H_

#include <baselib/httpclient/impersonation/BrowserProfile.h>
#include <baselib/httpclient/HeaderProfile.h>
#include <baselib/httpclient/HeaderProfileRules.h>

#include <baselib/http2/Globals.h>
#include <baselib/http2/Http2Profile.h>
#include <baselib/http2/Session.h>
#include <baselib/http/HeaderList.h>

#include <baselib/httpclient/impersonation/TlsNameRules.h>
#include <baselib/httpclient/impersonation/TlsClientProfile.h>
#include <baselib/httpclient/impersonation/BuiltinProfileDocuments.h>

/*
 * No core/Utils.h ahead of the data model any more. Until CS-11 the property
 * macros of data/DataModelObjectDefs.h used bl::utils::lexical_cast without including
 * core/Utils.h, so a translation unit which included a data model first did not compile, and
 * this header included core/Utils.h first to work around it. DataModelObjectDefs.h includes it
 * now, utf_baselib_data/TestDataModelSelfContainment.cpp keeps it so, and nothing here uses
 * core/Utils.h itself - so the include went with the workaround
 */

#include <baselib/data/models/HttpClientProfiles.h>
#include <baselib/data/DataModelObject.h>

#include <baselib/core/JsonUtils.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace bl
{
    namespace httpclient
    {
        namespace impersonation
        {
            /*
             * Browser profiles - notes/plans/http2-design.md 6.2, and 5.8 for the API
             *
             * A browser profile is a JSON document: its identity, its shape - a TLS, an HTTP/2 and a
             * header profile - and its version strings. load( ) turns one into a BrowserProfile,
             * through the data model of data/models/HttpClientProfiles.h, validating as it goes;
             * get( ) returns a built-in one by its id or by its family's name. Built-in profiles are
             * JSON literals (BuiltinProfileDocuments.h) which go through load( ) exactly as a supplied
             * one does (6.2), so there is one code path and one set of rules
             *
             * A LOADED PROFILE IS UNTRUSTED INPUT (6.2), and a document which breaks any rule below is
             * refused whole, with an InvalidDataFormatException which names the offending property by
             * its path in the document - never by echoing its value, which may carry the very CR or LF
             * a rule exists to stop. Nothing half-loaded is ever returned
             *
             *   - the document is at most MAX_DOCUMENT_SIZE bytes, checked before it is parsed, and
             *     nested no deeper than the JSON layer allows - 512 levels on Boost.JSON; json-spirit
             *     applies no bound, and there the size is the only one (core/JsonUtils.h); it is
             *     well-formed JSON of exactly the data model's shape: every value of its type, every
             *     required property present, and NO PROPERTY THE MODEL DOES NOT KNOW - a misspelled
             *     key would otherwise be dropped silently and its list read as empty, which for a
             *     suite list means "keep the library default". A member name repeated within one
             *     object is the JSON layer's to resolve and backend-defined (core/JsonUtils.h,
             *     readFromString): on Boost.JSON the last of them is kept and validated like any other
             *     value, and on json-spirit the document is refused
             *   - the identity: an id which is safe as a registry key and in a ConnectionKey (see
             *     isIdSafe( )), a family, one of the two grades, and deviations of printable ASCII
             *   - the TLS names by TlsNameRules - a plain name, and no anonymous or NULL suite
             *   - ALPN protocol ids of 1 to 255 bytes of visible ASCII (RFC 7301)
             *   - SETTINGS ids and values in range: an id is 16 bits and a value 32 (RFC 9113 6.5.1);
             *     the ids of 6.5.2 this library interprets are held to that section's ranges,
             *     SETTINGS_ENABLE_PUSH to zero, because this client never accepts a push (D11) and the
             *     session refuses a profile which says otherwise, and SETTINGS_HEADER_TABLE_SIZE and
             *     SETTINGS_MAX_HEADER_LIST_SIZE to MAX_ADVERTISED_HEADER_TABLE_SIZE and
             *     MAX_ADVERTISED_HEADER_LIST_SIZE, because the session raises its own HPACK decoding
             *     bound to what it advertises for either (http2/Session.h, SessionLimits), so a
             *     document could otherwise lift both; every other id passes through unread, as
             *     http2::Http2Profile allows. A repeated id is legal - 6.5.3 gives it a meaning, the
             *     later value, and the session implements exactly that. Those two ceilings are held at
             *     the largest value a browser is known to advertise rather than at a generous multiple
             *     of it: the decoder's work for each literal a peer sends grows with the table. The
             *     values are design 6.4's, which the captures confirm or raise; until a capture raises
             *     one, a supplied profile which advertises more is refused
             *   - the flow-control numbers the session casts or adds to a window, in range
             *   - priority fields in range: stream ids from 1 to MAX_PROFILE_STREAM_ID, 255, and
             *     dependencies from 0 to it - the engine's own bound, since a client opens its first
             *     request above every stream its profile names (http2::Globals) - a weight of 8 bits,
             *     the octet on the wire, so the fingerprint's weight 256 is 255 here - no PRIORITY on
             *     stream 0 and no stream depending on itself
             *   - header names as lower-case tokens and values as field values, by http::HeaderList's
             *     own rules, which are the rules the session applies when it builds a request: no
             *     control character but an inner horizontal tab - so no CR, LF or NUL - and no leading
             *     or trailing whitespace
             *   - no header the session or a driver owns: cookie and proxy-authorization, which the
             *     session merges or drops; authorization, a credential; content-length and
             *     transfer-encoding, the framing; keep-alive, proxy-connection and upgrade, which
             *     RFC 9113 8.2.2 forbids and no browser sends by default; and expect, which announces
             *     a body
             *   - a mark (ProfileHeaderPlace), which is an entry with a place and no value, for cookie,
             *     content-length, origin and referer alone; and a headerMap with ChromiumMap alone, whose
             *     names are defaults of the kind, side by side in the order in which Chromium's table
             *     gives them back (HeaderProfileRules has the rules for both)
             *   - every list and every string bounded - the MAX_ constants below, each but the two
             *     MAX_ADVERTISED_ ones and the three name sizes, which follow OpenSSL's own limits, a
             *     generous multiple of what a browser sends, because the point is a finite ceiling
             *     rather than a tight fit; each checked before any other work on what it bounds; and
             *     no list repeats an element where a repeat has no meaning on the wire
             *
             * WHAT A PROGRAM'S PROFILE IS HELD TO AS WELL is in HeaderProfileRules and in
             * http2::Session::chkClientProfile( ), which are asked here once more, on the result.
             * The rest is for documents alone, and the first of the two says why
             *
             * THE VERSION STRINGS (6.2). userAgent, secChUaBrands and platform change every few weeks
             * while the shape changes a few times a year, and a refresh must be an edit of those three
             * properties and nothing else. So a header list never carries their values: it carries
             * the header by NAME, WITH NO VALUE, at the position the browser sends it, and the loader
             * writes the composed value there -
             *
             *   - user-agent            <- userAgent, verbatim
             *   - sec-ch-ua             <- secChUaBrands, as a structured-field list (RFC 8941): each
             *                              brand a string with a 'v' parameter when it has a version,
             *                              in the order given, joined by ", ", and '"' and '\'
             *                              escaped - so a greased brand keeps its exact spelling
             *   - sec-ch-ua-platform    <- platform, as a structured-field string
             *
             * A list which carries one of these with a value of its own is refused, because that
             * value would survive a refresh. sec-ch-ua-mobile is not a version string - it is the
             * platform's and does not change on a refresh - so a profile which sends it carries it as
             * a literal, and the only literals it may carry are ?0 and ?1
             *
             * THE HTTP/1.1-ONLY HEADERS (the plan review's F6). There is one default list per request
             * kind, for both protocols. A browser's HTTP/1.1 request also carries Host, first, and
             * Connection: both sit in that one list at their HTTP/1.1 positions. 'host' is a marker:
             * isComputed, with no value, because its value is the authority of each request's URL -
             * and a captured Host naming the capture machine must never ship. 'connection' carries its
             * literal, keep-alive or close. HTTP/2 needs no mark of its own for either: the HTTP/2
             * driver removes Connection and every field it names (RFC 9113 8.2.2) and drops a Host
             * which agrees with :authority (8.3.1), without moving anything else. accept-encoding is
             * a marker too, isComputed with no value: its value is headers.acceptEncoding intersected
             * with the registered decoders, computed by the session per request (6.5). isComputed
             * means that the session computes the value (HeaderProfile.h), and the session computes
             * exactly four names, so exactly those four carry it: host and accept-encoding with no
             * value, and accept-language and sec-fetch-site with the value sent when the session has
             * nothing to compute from - the caller's languages, and the request's initiator; a
             * profile which marks accept-language carries a q-value ladder to render the caller's
             * languages with, each step a qvalue of RFC 9110 12.4.2. Every other header is sent as its
             * literal and may not carry it (the L7-F note, 3.7)
             *
             * OpenSSL. This header names no OpenSSL header and makes no OpenSSL call; nothing in it
             * depends on the OpenSSL version. The data model's base header includes crypto/ for its
             * object hashes (data/DataModelObject.h), so a translation unit including this one
             * compiles OpenSSL's headers - as every data model user does - and this header therefore
             * stays out of every PreCompiled.h (design 9). The type it produces, BrowserProfile, is in
             * BrowserProfile.h, which is free of OpenSSL and of JSON, for a caller which needs only the
             * type
             */

            /**
             * @brief Loads, validates and looks up browser profiles
             */

            template
            <
                typename E = void
            >
            class BrowserProfilesT FINAL
            {
                BL_DECLARE_STATIC( BrowserProfilesT )

            public:

                /*
                 * The bounds. Each but the two MAX_ADVERTISED_ ones and the three name sizes is a
                 * generous multiple of what a browser sends - Chrome offers about fifteen suites, four
                 * groups, eight signature algorithms and four SETTINGS, and sends about fifteen headers
                 * per request - so that a real profile never meets one, while a hostile document meets
                 * a finite ceiling on every list and every string it can grow
                 */

                enum : std::size_t
                {
                    MAX_DOCUMENT_SIZE                       = 256U * 1024U,
                    MAX_ID_SIZE                             = 64U,
                    MAX_DEVIATIONS                          = 64U,
                    MAX_CIPHER_SUITES_TLS12                 = 64U,
                    MAX_CIPHER_SUITES_TLS13                 = 16U,
                    MAX_GROUPS                              = 32U,
                    MAX_SIGNATURE_ALGORITHMS                = 32U,
                    MAX_ALPN_PROTOCOLS                      = 8U,
                    MAX_ALPN_PROTOCOL_SIZE                  = 255U,
                    MAX_SETTINGS                            = 32U,
                    MAX_IDLE_STREAM_PRIORITIES              = 16U,

                    /*
                     * Every stream a profile names - an idle PRIORITY frame's stream and its
                     * dependency, and so the HEADERS dependency too - is held to the engine's own
                     * bound: a client opens its first request above them all (http2::Globals)
                     */

                    MAX_PROFILE_STREAM_ID                   = http2::Globals::MAX_PROFILE_STREAM_ID,

                    MAX_DEFAULT_HEADERS                     = 64U,
                    MAX_CASE_MAP_ENTRIES                    = 64U,
                    MAX_ACCEPT_ENCODINGS                    = 16U,
                    MAX_ACCEPT_LANGUAGE_QVALUES             = 16U,
                    MAX_SEC_CH_UA_BRANDS                    = 8U,

                    /*
                     * The strings. The group and signature algorithm name bounds are OpenSSL 3.5's own:
                     * a longer group name is a syntax error to it (ssl/t1_lib.c, GROUP_NAME_BUFFER_LENGTH)
                     * and a longer signature algorithm name an error (TLS_MAX_SIGSTRING_LEN). The suite
                     * name bound sits below the 80 bytes at which it skips a TLS 1.3 suite name without a
                     * word (ssl/ssl_ciph.c) - refused here instead, each at its path. The rest are generous
                     * multiples of what a browser sends; a composed value, sec-ch-ua or
                     * sec-ch-ua-platform, is held to the header value bound too
                     */

                    MAX_CIPHER_SUITE_NAME_SIZE              = 64U,
                    MAX_GROUP_NAME_SIZE                     = 63U,
                    MAX_SIGNATURE_ALGORITHM_NAME_SIZE       = 39U,
                    MAX_HEADER_NAME_SIZE                    = 128U,
                    MAX_HEADER_VALUE_SIZE                   = 8U * 1024U,
                    MAX_DEVIATION_SIZE                      = 256U,

                    /*
                     * The session raises its own HPACK decoding bounds to what a profile advertises for
                     * SETTINGS_HEADER_TABLE_SIZE and SETTINGS_MAX_HEADER_LIST_SIZE,
                     * so these two are held at the largest value a browser is known to advertise
                     * rather than at a generous multiple of it: the decoder's work for each literal a
                     * peer sends grows with the table. Until a capture raises one, a supplied profile
                     * which advertises more is refused - see the class note
                     */

                    MAX_ADVERTISED_HEADER_TABLE_SIZE        = 65536U,
                    MAX_ADVERTISED_HEADER_LIST_SIZE         = 262144U,
                };

            private:

                /*
                 * The protocol numbers the rules are stated in - RFC 9113 6.5.2, 6.9 and 6.9.1
                 */

                enum : std::uint64_t
                {
                    MAX_SETTING_ID                          = 0xFFFFU,
                    MAX_SETTING_VALUE                       = 0xFFFFFFFFU,
                    MAX_WINDOW_SIZE                         = 0x7FFFFFFFU,
                    INITIAL_WINDOW_SIZE                     = 65535U,
                    MIN_MAX_FRAME_SIZE                      = 16384U,
                    MAX_MAX_FRAME_SIZE                      = 16777215U,
                    MAX_PRIORITY_WEIGHT                     = 255U,

                    SETTINGS_HEADER_TABLE_SIZE              = 0x1U,
                    SETTINGS_ENABLE_PUSH                    = 0x2U,
                    SETTINGS_INITIAL_WINDOW_SIZE            = 0x4U,
                    SETTINGS_MAX_FRAME_SIZE                 = 0x5U,
                    SETTINGS_MAX_HEADER_LIST_SIZE           = 0x6U,
                };

                typedef dm::httpclient::BrowserProfile                              model_t;

                /*************************************************************************************
                 * Refusal - the one way out of a rule
                 */

                SAA_noreturn
                static void refuse(
                    SAA_in          const std::string&                              path,
                    SAA_in          const std::string&                              reason
                    )
                {
                    BL_THROW(
                        InvalidDataFormatException()
                            << eh::errinfo_is_user_friendly( true ),
                        BL_MSG()
                            << "Invalid browser profile: "
                            << path
                            << " "
                            << reason
                        );
                }

                static std::string at(
                    SAA_in          const std::string&                              path,
                    SAA_in          const std::size_t                               index
                    )
                {
                    return path + "[" + std::to_string( index ) + "]";
                }

                static void chkBound(
                    SAA_in          const std::string&                              path,
                    SAA_in          const std::size_t                               size,
                    SAA_in          const std::size_t                               bound
                    )
                {
                    if( size > bound )
                    {
                        refuse( path, "has more than " + std::to_string( bound ) + " entries" );
                    }
                }

                static void chkSize(
                    SAA_in          const std::string&                              path,
                    SAA_in          const std::string&                              text,
                    SAA_in          const std::size_t                               bound
                    )
                {
                    if( text.size() > bound )
                    {
                        refuse( path, "is longer than " + std::to_string( bound ) + " bytes" );
                    }
                }

                /*************************************************************************************
                 * Character rules
                 */

                static bool equalsIgnoreCase(
                    SAA_in          const std::string&                              lhs,
                    SAA_in          const std::string&                              rhs
                    ) NOEXCEPT
                {
                    return http::HeaderList::equalsIgnoreCase( lhs, rhs );
                }

                static bool isPrintableAscii( SAA_in const char ch ) NOEXCEPT
                {
                    return ch >= 0x20 && ch <= 0x7E;
                }

                static bool isPrintableAscii( SAA_in const std::string& text ) NOEXCEPT
                {
                    for( std::size_t i = 0U; i < text.size(); ++i )
                    {
                        if( ! isPrintableAscii( text[ i ] ) )
                        {
                            return false;
                        }
                    }

                    return true;
                }

                static bool isLowerCaseToken( SAA_in const std::string& name ) NOEXCEPT
                {
                    if( ! http::HeaderList::isValidHeaderName( name ) )
                    {
                        return false;
                    }

                    for( std::size_t i = 0U; i < name.size(); ++i )
                    {
                        if( name[ i ] >= 'A' && name[ i ] <= 'Z' )
                        {
                            return false;
                        }
                    }

                    return true;
                }

                /*
                 * An identifier: 1 to MAX_ID_SIZE characters of letters, digits, '.', '_' and '-',
                 * beginning with a letter or a digit; lower case only when isLowerCaseOnly
                 */

                static bool isIdentifier(
                    SAA_in          const std::string&                              text,
                    SAA_in          const bool                                      isLowerCaseOnly
                    ) NOEXCEPT
                {
                    if( text.empty() || text.size() > MAX_ID_SIZE )
                    {
                        return false;
                    }

                    for( std::size_t i = 0U; i < text.size(); ++i )
                    {
                        const char ch = text[ i ];

                        const bool isAlphanumeric =
                            ( ch >= 'a' && ch <= 'z' ) ||
                            ( ch >= '0' && ch <= '9' ) ||
                            ( ! isLowerCaseOnly && ch >= 'A' && ch <= 'Z' );

                        if( isAlphanumeric )
                        {
                            continue;
                        }

                        if( 0U == i || ( '.' != ch && '_' != ch && '-' != ch ) )
                        {
                            return false;
                        }
                    }

                    return true;
                }

                /*
                 * A field value as the session's own http::HeaderList will accept it - RFC 9110 5.5
                 */

                static bool isFieldValue( SAA_in const std::string& value ) NOEXCEPT
                {
                    return http::HeaderList::isValidHeaderValue( value );
                }

                /*************************************************************************************
                 * The version strings - RFC 8941 serialization
                 */

                /*
                 * An sf-string (RFC 8941 4.1.6): the text between double quotes, with '"' and '\'
                 * escaped by '\'. The caller has already refused anything but printable ASCII, which is
                 * the one case in which that section fails serialization
                 */

                static std::string structuredFieldString( SAA_in const std::string& text )
                {
                    std::string result( 1U, '"' );

                    for( std::size_t i = 0U; i < text.size(); ++i )
                    {
                        if( '"' == text[ i ] || '\\' == text[ i ] )
                        {
                            result += '\\';
                        }

                        result += text[ i ];
                    }

                    result += '"';

                    return result;
                }

                /*
                 * The version strings, validated and composed once for every kind to use
                 */

                struct VersionStrings
                {
                    std::string                                                     userAgent;
                    std::string                                                     secChUa;
                    std::string                                                     secChUaPlatform;
                };

                static auto composeVersionStrings( SAA_in const model_t& model ) -> VersionStrings
                {
                    VersionStrings result;

                    chkSize( "userAgent", model.userAgent(), MAX_HEADER_VALUE_SIZE );

                    if( ! model.userAgent().empty() && ! isFieldValue( model.userAgent() ) )
                    {
                        refuse( "userAgent", "is not a valid field value" );
                    }

                    result.userAgent = model.userAgent();

                    const auto& brands = model.secChUaBrands();

                    chkBound( "secChUaBrands", brands.size(), MAX_SEC_CH_UA_BRANDS );

                    for( std::size_t i = 0U; i < brands.size(); ++i )
                    {
                        const auto& brand = *brands[ i ];

                        /*
                         * Not empty: brand is a required property of the data model, which refuses
                         * an empty string as not provided
                         */

                        if( ! isPrintableAscii( brand.brand() ) )
                        {
                            refuse(
                                at( "secChUaBrands", i ) + ".brand",
                                "carries a character outside printable ASCII"
                                );
                        }

                        if( ! isPrintableAscii( brand.version() ) )
                        {
                            refuse(
                                at( "secChUaBrands", i ) + ".version",
                                "carries a character outside printable ASCII"
                                );
                        }

                        for( std::size_t j = 0U; j < i; ++j )
                        {
                            if( brands[ j ] -> brand() == brand.brand() )
                            {
                                refuse( at( "secChUaBrands", i ) + ".brand", "repeats an earlier brand" );
                            }
                        }

                        if( ! result.secChUa.empty() )
                        {
                            result.secChUa += ", ";
                        }

                        result.secChUa += structuredFieldString( brand.brand() );

                        if( ! brand.version().empty() )
                        {
                            result.secChUa += ";v=";
                            result.secChUa += structuredFieldString( brand.version() );
                        }
                    }

                    /*
                     * The composed values are header values, held to the header value bound - refused
                     * at the property they are composed from, since that is what a refresh edits
                     */

                    if( result.secChUa.size() > MAX_HEADER_VALUE_SIZE )
                    {
                        refuse(
                            "secChUaBrands",
                            "composes a sec-ch-ua value longer than " +
                                std::to_string( static_cast< std::size_t >( MAX_HEADER_VALUE_SIZE ) ) + " bytes"
                            );
                    }

                    if( ! isPrintableAscii( model.platform() ) )
                    {
                        refuse( "platform", "carries a character outside printable ASCII" );
                    }

                    if( ! model.platform().empty() )
                    {
                        result.secChUaPlatform = structuredFieldString( model.platform() );
                    }

                    if( result.secChUaPlatform.size() > MAX_HEADER_VALUE_SIZE )
                    {
                        refuse(
                            "platform",
                            "composes a sec-ch-ua-platform value longer than " +
                                std::to_string( static_cast< std::size_t >( MAX_HEADER_VALUE_SIZE ) ) + " bytes"
                            );
                    }

                    return result;
                }

                /*************************************************************************************
                 * The document
                 */

                static std::string printableCopy( SAA_in const std::string& text )
                {
                    const std::size_t maxSize = 512U;

                    std::string result;

                    for( std::size_t i = 0U; i < text.size() && i < maxSize; ++i )
                    {
                        result += isPrintableAscii( text[ i ] ) ? text[ i ] : '?';
                    }

                    if( text.size() > maxSize )
                    {
                        result += "...";
                    }

                    return result;
                }

                SAA_noreturn
                static void refuseDocument( SAA_in const std::exception& cause )
                {
                    /*
                     * The data model's own message is kept because it names what failed - but made
                     * printable first, since one of its messages echoes an unrecognized property's
                     * name, which is the document's text and may carry CR or LF. For the same reason
                     * its exception is not nested in this one: details( ) renders every nested
                     * exception with its message, which would put that name back as it came
                     */

                    BL_THROW(
                        InvalidDataFormatException()
                            << eh::errinfo_is_user_friendly( true ),
                        BL_MSG()
                            << "Invalid browser profile: document is not a browser profile of the "
                            << "expected shape - "
                            << printableCopy( cause.what() )
                        );
                }

                /*
                 * JSON to the data model, strictly: DataModelUtils::loadFromJsonText( ) keeps an
                 * unrecognized property aside and carries on, which for untrusted input is the wrong
                 * answer, so the context here is asked to refuse one - at every level, because each
                 * nested object inherits the setting
                 */

                static auto loadModel( SAA_in const std::string& jsonText ) -> om::ObjPtr< model_t >
                {
                    if( jsonText.size() > MAX_DOCUMENT_SIZE )
                    {
                        refuse(
                            "document",
                            "is larger than " +
                                std::to_string( static_cast< std::size_t >( MAX_DOCUMENT_SIZE ) ) +
                                " bytes"
                            );
                    }

                    try
                    {
                        auto rootValue = json::readFromString( jsonText );

                        BL_CHK_T(
                            false,
                            rootValue.is_object(),
                            JsonException(),
                            "The JSON document must be an object at the top level"
                            );

                        dm::SerializationContextBase context( std::move( rootValue.as_object() ) );

                        context.detectUnknownProperties( true );

                        auto model = model_t::template createInstance<>();

                        model -> serializeProperties( context );

                        return model;
                    }
                    catch( JsonException& e )
                    {
                        refuseDocument( e );
                    }
                    catch( UserMessageException& e )
                    {
                        refuseDocument( e );
                    }
                }

                /*************************************************************************************
                 * The identity
                 */

                /*
                 * Lower-case letters, digits, '.', '_' and '-'. The id keys the registry, and a session
                 * which puts it into a ConnectionKey as its TLS and HTTP/2 profile ids appends
                 * "#h2-only" to mark a request which must not go over HTTP/1.1 and recognises the mark
                 * by that suffix (ClientSession.h, isH2OnlyKey( )). An id with a '#' in it could
                 * therefore pass for another profile's marked key; this rule has none
                 */

                static bool isIdSafe( SAA_in const std::string& id ) NOEXCEPT
                {
                    return isIdentifier( id, true /* isLowerCaseOnly */ );
                }

                static void convertIdentity(
                    SAA_in          const model_t&                                  model,
                    SAA_inout       BrowserProfile&                                 result
                    )
                {
                    if( ! isIdSafe( model.id() ) )
                    {
                        refuse(
                            "id",
                            "is not 1 to 64 characters of a-z, 0-9, '.', '_' and '-', beginning with "
                            "a letter or a digit"
                            );
                    }

                    if( ! isIdentifier( model.family(), false /* isLowerCaseOnly */ ) )
                    {
                        refuse(
                            "family",
                            "is not 1 to 64 characters of A-Z, a-z, 0-9, '.', '_' and '-', beginning "
                            "with a letter or a digit"
                            );
                    }

                    if( "Ja4Candidate" == model.grade() )
                    {
                        result.grade = BrowserProfileGrade::Ja4Candidate;
                    }
                    else if( "Approximate" == model.grade() )
                    {
                        result.grade = BrowserProfileGrade::Approximate;
                    }
                    else
                    {
                        refuse( "grade", "is neither Ja4Candidate nor Approximate" );
                    }

                    chkBound( "deviations", model.deviations().size(), MAX_DEVIATIONS );

                    for( std::size_t i = 0U; i < model.deviations().size(); ++i )
                    {
                        const auto& deviation = model.deviations()[ i ];

                        chkSize( at( "deviations", i ), deviation, MAX_DEVIATION_SIZE );

                        if( deviation.empty() || ! isPrintableAscii( deviation ) )
                        {
                            refuse(
                                at( "deviations", i ),
                                "is empty or carries a character outside printable ASCII"
                                );
                        }
                    }

                    result.id = model.id();
                    result.family = model.family();
                    result.deviations = model.deviations();
                }

                /*************************************************************************************
                 * The TLS shape
                 */

                static void convertSuites(
                    SAA_in          const std::string&                              path,
                    SAA_in          const std::vector< std::string >&               names,
                    SAA_in          const std::size_t                               bound,
                    SAA_inout       std::vector< std::string >&                     result
                    )
                {
                    chkBound( path, names.size(), bound );

                    for( std::size_t i = 0U; i < names.size(); ++i )
                    {
                        const auto& name = names[ i ];

                        chkSize( at( path, i ), name, MAX_CIPHER_SUITE_NAME_SIZE );

                        if( ! TlsNameRules::isNameSafe( name ) )
                        {
                            refuse( at( path, i ), "is not a plain suite name" );
                        }

                        if( TlsNameRules::isAnonymousCipherSuiteName( name ) )
                        {
                            refuse( at( path, i ), "names an anonymous cipher suite" );
                        }

                        if( TlsNameRules::isNullCipherSuiteName( name ) )
                        {
                            refuse( at( path, i ), "names a NULL cipher suite" );
                        }

                        for( std::size_t j = 0U; j < i; ++j )
                        {
                            if( equalsIgnoreCase( names[ j ], name ) )
                            {
                                refuse( at( path, i ), "repeats an earlier suite" );
                            }
                        }

                        BL_ASSERT( TlsNameRules::isCipherSuiteNameAllowed( name ) );
                    }

                    result = names;
                }

                static void convertTls(
                    SAA_in          const dm::httpclient::TlsClientProfile&        model,
                    SAA_inout       TlsClientProfile&                               result
                    )
                {
                    convertSuites(
                        "tls.cipherSuitesTls12",
                        model.cipherSuitesTls12(),
                        MAX_CIPHER_SUITES_TLS12,
                        result.cipherSuitesTls12
                        );

                    convertSuites(
                        "tls.cipherSuitesTls13",
                        model.cipherSuitesTls13(),
                        MAX_CIPHER_SUITES_TLS13,
                        result.cipherSuitesTls13
                        );

                    const auto& groups = model.groups();

                    chkBound( "tls.groups", groups.size(), MAX_GROUPS );

                    for( std::size_t i = 0U; i < groups.size(); ++i )
                    {
                        const auto& name = groups[ i ] -> name();

                        chkSize( at( "tls.groups", i ) + ".name", name, MAX_GROUP_NAME_SIZE );

                        if( ! TlsNameRules::isGroupNameAllowed( name ) )
                        {
                            refuse( at( "tls.groups", i ) + ".name", "is not a plain group name" );
                        }

                        for( std::size_t j = 0U; j < i; ++j )
                        {
                            if( equalsIgnoreCase( groups[ j ] -> name(), name ) )
                            {
                                refuse( at( "tls.groups", i ) + ".name", "repeats an earlier group" );
                            }
                        }

                        TlsGroup group;

                        group.name = name;
                        group.keyShare = groups[ i ] -> keyShare();

                        result.groups.push_back( std::move( group ) );
                    }

                    const auto& algorithms = model.signatureAlgorithms();

                    chkBound( "tls.signatureAlgorithms", algorithms.size(), MAX_SIGNATURE_ALGORITHMS );

                    for( std::size_t i = 0U; i < algorithms.size(); ++i )
                    {
                        chkSize( at( "tls.signatureAlgorithms", i ), algorithms[ i ], MAX_SIGNATURE_ALGORITHM_NAME_SIZE );

                        if( ! TlsNameRules::isSignatureAlgorithmNameAllowed( algorithms[ i ] ) )
                        {
                            refuse(
                                at( "tls.signatureAlgorithms", i ),
                                "is not a plain signature algorithm name"
                                );
                        }

                        for( std::size_t j = 0U; j < i; ++j )
                        {
                            if( equalsIgnoreCase( algorithms[ j ], algorithms[ i ] ) )
                            {
                                refuse(
                                    at( "tls.signatureAlgorithms", i ),
                                    "repeats an earlier signature algorithm"
                                    );
                            }
                        }
                    }

                    result.signatureAlgorithms = algorithms;

                    /*
                     * RFC 7301 lets an ALPN id be any 1 to 255 octets; every id IANA has registered is
                     * visible ASCII, and holding a profile to that keeps a control character out of the
                     * stream wrapper's own diagnostics, which quote the id
                     */

                    const auto& protocols = model.alpnProtocols();

                    chkBound( "tls.alpnProtocols", protocols.size(), MAX_ALPN_PROTOCOLS );

                    for( std::size_t i = 0U; i < protocols.size(); ++i )
                    {
                        const auto& protocol = protocols[ i ];

                        bool isVisibleAscii = ! protocol.empty() && protocol.size() <= MAX_ALPN_PROTOCOL_SIZE;

                        for( std::size_t k = 0U; isVisibleAscii && k < protocol.size(); ++k )
                        {
                            isVisibleAscii = protocol[ k ] > 0x20 && protocol[ k ] <= 0x7E;
                        }

                        if( ! isVisibleAscii )
                        {
                            refuse( at( "tls.alpnProtocols", i ), "is not 1 to 255 bytes of visible ASCII" );
                        }

                        for( std::size_t j = 0U; j < i; ++j )
                        {
                            if( protocols[ j ] == protocol )
                            {
                                refuse( at( "tls.alpnProtocols", i ), "repeats an earlier protocol" );
                            }
                        }
                    }

                    result.alpnProtocols = protocols;

                    result.sessionTicket = model.sessionTicket();
                    result.statusRequest = model.statusRequest();
                    result.signedCertificateTimestamp = model.signedCertificateTimestamp();
                    result.padding = model.padding();
                    result.encryptThenMac = model.encryptThenMac();
                }

                /*************************************************************************************
                 * The HTTP/2 shape
                 */

                static void convertSettings(
                    SAA_in          const dm::httpclient::Http2Profile&            model,
                    SAA_inout       http2::Http2Profile&                            result
                    )
                {
                    const auto& settings = model.settings();

                    chkBound( "http2.settings", settings.size(), MAX_SETTINGS );

                    for( std::size_t i = 0U; i < settings.size(); ++i )
                    {
                        const auto id = settings[ i ] -> id();
                        const auto value = settings[ i ] -> value();

                        if( id < 0 || static_cast< std::uint64_t >( id ) > MAX_SETTING_ID )
                        {
                            refuse( at( "http2.settings", i ) + ".id", "is outside 0 to 65535" );
                        }

                        if( value > MAX_SETTING_VALUE )
                        {
                            refuse( at( "http2.settings", i ) + ".value", "is outside 0 to 4294967295" );
                        }

                        const auto wireId = static_cast< std::uint64_t >( id );

                        if( SETTINGS_ENABLE_PUSH == wireId && 0U != value )
                        {
                            refuse(
                                at( "http2.settings", i ) + ".value",
                                "is not 0, and SETTINGS_ENABLE_PUSH must be: this client never "
                                "accepts a push"
                                );
                        }

                        if( SETTINGS_INITIAL_WINDOW_SIZE == wireId && value > MAX_WINDOW_SIZE )
                        {
                            refuse(
                                at( "http2.settings", i ) + ".value",
                                "is above 2147483647, the largest SETTINGS_INITIAL_WINDOW_SIZE "
                                "(RFC 9113 6.5.2)"
                                );
                        }

                        if(
                            SETTINGS_MAX_FRAME_SIZE == wireId &&
                            ( value < MIN_MAX_FRAME_SIZE || value > MAX_MAX_FRAME_SIZE )
                            )
                        {
                            refuse(
                                at( "http2.settings", i ) + ".value",
                                "is outside 16384 to 16777215, the range of SETTINGS_MAX_FRAME_SIZE "
                                "(RFC 9113 6.5.2)"
                                );
                        }

                        if( SETTINGS_HEADER_TABLE_SIZE == wireId && value > MAX_ADVERTISED_HEADER_TABLE_SIZE )
                        {
                            refuse(
                                at( "http2.settings", i ) + ".value",
                                "is above " +
                                    std::to_string( static_cast< std::size_t >( MAX_ADVERTISED_HEADER_TABLE_SIZE ) ) +
                                    ", the largest SETTINGS_HEADER_TABLE_SIZE a profile may advertise"
                                );
                        }

                        if( SETTINGS_MAX_HEADER_LIST_SIZE == wireId && value > MAX_ADVERTISED_HEADER_LIST_SIZE )
                        {
                            refuse(
                                at( "http2.settings", i ) + ".value",
                                "is above " +
                                    std::to_string( static_cast< std::size_t >( MAX_ADVERTISED_HEADER_LIST_SIZE ) ) +
                                    ", the largest SETTINGS_MAX_HEADER_LIST_SIZE a profile may advertise"
                                );
                        }

                        http2::Http2Setting setting;

                        setting.id = static_cast< std::uint16_t >( id );
                        setting.value = static_cast< std::uint32_t >( value );

                        result.settings.push_back( setting );
                    }
                }

                static void convertPriorities(
                    SAA_in          const dm::httpclient::Http2Profile&            model,
                    SAA_inout       http2::Http2Profile&                            result
                    )
                {
                    const auto& frames = model.idleStreamPriorities();

                    chkBound( "http2.idleStreamPriorities", frames.size(), MAX_IDLE_STREAM_PRIORITIES );

                    for( std::size_t i = 0U; i < frames.size(); ++i )
                    {
                        const auto& frame = *frames[ i ];
                        const auto path = at( "http2.idleStreamPriorities", i );

                        if( 0U == frame.streamId() || frame.streamId() > MAX_PROFILE_STREAM_ID )
                        {
                            refuse( path + ".streamId", "is outside 1 to 255" );
                        }

                        if( frame.streamDependency() > MAX_PROFILE_STREAM_ID )
                        {
                            refuse( path + ".streamDependency", "is above 255" );
                        }

                        if( frame.streamDependency() == frame.streamId() )
                        {
                            refuse( path + ".streamDependency", "is the stream itself" );
                        }

                        if( frame.weight() < 0 || static_cast< std::uint64_t >( frame.weight() ) > MAX_PRIORITY_WEIGHT )
                        {
                            refuse( path + ".weight", "is outside 0 to 255" );
                        }

                        for( std::size_t j = 0U; j < i; ++j )
                        {
                            if( frames[ j ] -> streamId() == frame.streamId() )
                            {
                                refuse( path + ".streamId", "repeats an earlier stream" );
                            }
                        }

                        http2::Http2PriorityFrame priority;

                        priority.streamId = static_cast< std::uint32_t >( frame.streamId() );
                        priority.streamDependency = static_cast< std::uint32_t >( frame.streamDependency() );
                        priority.weight = static_cast< std::uint8_t >( frame.weight() );
                        priority.exclusive = frame.exclusive();

                        result.idleStreamPriorities.push_back( priority );
                    }

                    /*
                     * The HEADERS priority is one fixed set of fields for every request, so the only
                     * dependency it can meaningfully name is none, stream 0, or one of the idle streams
                     * this profile sets up for exactly that purpose - a request's own stream id is not
                     * known when the profile is written, and a stream may not depend on itself
                     */

                    const auto& headersPriority = model.headersPriority();

                    if( ! headersPriority )
                    {
                        return;
                    }

                    if( ! headersPriority -> isSet() )
                    {
                        if(
                            0U != headersPriority -> streamDependency() ||
                            0 != headersPriority -> weight() ||
                            headersPriority -> exclusive()
                            )
                        {
                            refuse( "http2.headersPriority", "carries priority fields but isSet is false" );
                        }

                        return;
                    }

                    if(
                        headersPriority -> weight() < 0 ||
                        static_cast< std::uint64_t >( headersPriority -> weight() ) > MAX_PRIORITY_WEIGHT
                        )
                    {
                        refuse( "http2.headersPriority.weight", "is outside 0 to 255" );
                    }

                    bool isDependencyKnown = 0U == headersPriority -> streamDependency();

                    for( std::size_t i = 0U; ! isDependencyKnown && i < frames.size(); ++i )
                    {
                        isDependencyKnown = frames[ i ] -> streamId() == headersPriority -> streamDependency();
                    }

                    if( ! isDependencyKnown )
                    {
                        refuse(
                            "http2.headersPriority.streamDependency",
                            "is neither 0 nor the stream of one of idleStreamPriorities"
                            );
                    }

                    result.headersPriority.isSet = true;
                    result.headersPriority.streamDependency =
                        static_cast< std::uint32_t >( headersPriority -> streamDependency() );
                    result.headersPriority.weight = static_cast< std::uint8_t >( headersPriority -> weight() );
                    result.headersPriority.exclusive = headersPriority -> exclusive();
                }

                static void convertPseudoHeaderOrder(
                    SAA_in          const dm::httpclient::Http2Profile&            model,
                    SAA_inout       http2::Http2Profile&                            result
                    )
                {
                    /*
                     * All four or none: none is the RFC 9113 8.3.1 order, and anything between would
                     * leave out a pseudo-header every request needs, or send one twice - a malformed
                     * request either way (8.3)
                     */

                    const auto& order = model.pseudoHeaderOrder();

                    for( std::size_t i = 0U; i < order.size(); ++i )
                    {
                        auto pseudoHeader = http2::Http2PseudoHeader::Method;

                        if( "method" == order[ i ] )
                        {
                            pseudoHeader = http2::Http2PseudoHeader::Method;
                        }
                        else if( "authority" == order[ i ] )
                        {
                            pseudoHeader = http2::Http2PseudoHeader::Authority;
                        }
                        else if( "scheme" == order[ i ] )
                        {
                            pseudoHeader = http2::Http2PseudoHeader::Scheme;
                        }
                        else if( "path" == order[ i ] )
                        {
                            pseudoHeader = http2::Http2PseudoHeader::Path;
                        }
                        else
                        {
                            refuse(
                                at( "http2.pseudoHeaderOrder", i ),
                                "is none of method, authority, scheme and path"
                                );
                        }

                        for( std::size_t j = 0U; j < result.pseudoHeaderOrder.size(); ++j )
                        {
                            if( result.pseudoHeaderOrder[ j ] == pseudoHeader )
                            {
                                refuse( at( "http2.pseudoHeaderOrder", i ), "repeats an earlier pseudo-header" );
                            }
                        }

                        result.pseudoHeaderOrder.push_back( pseudoHeader );
                    }

                    if( ! result.pseudoHeaderOrder.empty() && 4U != result.pseudoHeaderOrder.size() )
                    {
                        refuse(
                            "http2.pseudoHeaderOrder",
                            "names only some of the four pseudo-headers; it must name all of them "
                            "or none"
                            );
                    }
                }

                static void convertHttp2(
                    SAA_in          const dm::httpclient::Http2Profile&            model,
                    SAA_inout       http2::Http2Profile&                            result
                    )
                {
                    convertSettings( model, result );

                    /*
                     * The connection window starts at 65,535 and the increment is added to it at once,
                     * so the sum must stay within 2^31-1 (6.9.1); the session refuses more when it is
                     * constructed. The threshold is held by the receive windows as a signed 32-bit
                     * number, and a larger one reads as negative
                     */

                    if( model.connectionWindowUpdateIncrement() > MAX_WINDOW_SIZE - INITIAL_WINDOW_SIZE )
                    {
                        refuse(
                            "http2.connectionWindowUpdateIncrement",
                            "is above 2147418112, which would take the connection window past 2^31-1"
                            );
                    }

                    result.connectionWindowUpdateIncrement =
                        static_cast< std::uint32_t >( model.connectionWindowUpdateIncrement() );

                    if( model.windowUpdateThreshold() > MAX_WINDOW_SIZE )
                    {
                        refuse( "http2.windowUpdateThreshold", "is above 2147483647" );
                    }

                    result.windowUpdateThreshold = static_cast< std::uint32_t >( model.windowUpdateThreshold() );

                    convertPriorities( model, result );

                    convertPseudoHeaderOrder( model, result );

                    if( model.hpackEncoderTableSize() > MAX_SETTING_VALUE )
                    {
                        refuse( "http2.hpackEncoderTableSize", "is above 4294967295" );
                    }

                    result.hpackEncoderTableSize = static_cast< std::uint32_t >( model.hpackEncoderTableSize() );

                    const auto& policy = model.hpackIndexingPolicy();

                    if( policy.empty() || "Incremental" == policy )
                    {
                        result.hpackIndexingPolicy = http2::HpackIndexingPolicy::Incremental;
                    }
                    else if( "WithoutIndexing" == policy )
                    {
                        result.hpackIndexingPolicy = http2::HpackIndexingPolicy::WithoutIndexing;
                    }
                    else if( "NeverIndexed" == policy )
                    {
                        result.hpackIndexingPolicy = http2::HpackIndexingPolicy::NeverIndexed;
                    }
                    else
                    {
                        refuse(
                            "http2.hpackIndexingPolicy",
                            "is none of Incremental, WithoutIndexing and NeverIndexed"
                            );
                    }

                    /*
                     * A document which does not say treats no field differently, as before the property
                     * was there
                     */

                    const auto& sensitive = model.hpackSensitiveFields();

                    if( sensitive.empty() || "IndexAsAnyOther" == sensitive )
                    {
                        result.hpackSensitiveFields = http2::HpackSensitiveFields::IndexAsAnyOther;
                    }
                    else if( "NeverIndex" == sensitive )
                    {
                        result.hpackSensitiveFields = http2::HpackSensitiveFields::NeverIndex;
                    }
                    else if( "NeverIndexShortCookies" == sensitive )
                    {
                        result.hpackSensitiveFields = http2::HpackSensitiveFields::NeverIndexShortCookies;
                    }
                    else
                    {
                        refuse(
                            "http2.hpackSensitiveFields",
                            "is none of NeverIndex, NeverIndexShortCookies and IndexAsAnyOther"
                            );
                    }

                    const auto& pseudoHeaders = model.hpackPseudoHeaders();

                    if( pseudoHeaders.empty() || "IndexAsAnyOther" == pseudoHeaders )
                    {
                        result.hpackPseudoHeaders = http2::HpackPseudoHeaders::IndexAsAnyOther;
                    }
                    else if( "OnlyAuthority" == pseudoHeaders )
                    {
                        result.hpackPseudoHeaders = http2::HpackPseudoHeaders::OnlyAuthority;
                    }
                    else if( "PathIsLiteral" == pseudoHeaders )
                    {
                        result.hpackPseudoHeaders = http2::HpackPseudoHeaders::PathIsLiteral;
                    }
                    else
                    {
                        refuse(
                            "http2.hpackPseudoHeaders",
                            "is none of OnlyAuthority, PathIsLiteral and IndexAsAnyOther"
                            );
                    }

                    result.cookieCrumbling = model.cookieCrumbling();

                    const auto& liveness = model.livenessCheck();

                    if( liveness.empty() || "CountingPing" == liveness )
                    {
                        result.livenessCheck = http2::LivenessCheck::CountingPing;
                    }
                    else if( "ZeroPing" == liveness )
                    {
                        result.livenessCheck = http2::LivenessCheck::ZeroPing;
                    }
                    else if( "NoPing" == liveness )
                    {
                        result.livenessCheck = http2::LivenessCheck::NoPing;
                    }
                    else
                    {
                        refuse( "http2.livenessCheck", "is none of CountingPing, ZeroPing and NoPing" );
                    }
                }

                /*************************************************************************************
                 * The header shape
                 */

                /*
                 * The value a version-string marker takes, or nullptr when the name is not one
                 */

                static const std::string* versionStringFor(
                    SAA_in          const std::string&                              name,
                    SAA_in          const VersionStrings&                           versionStrings,
                    SAA_out         const char**                                    source
                    ) NOEXCEPT
                {
                    if( "user-agent" == name )
                    {
                        *source = "userAgent";
                        return &versionStrings.userAgent;
                    }

                    if( "sec-ch-ua" == name )
                    {
                        *source = "secChUaBrands";
                        return &versionStrings.secChUa;
                    }

                    if( "sec-ch-ua-platform" == name )
                    {
                        *source = "platform";
                        return &versionStrings.secChUaPlatform;
                    }

                    return nullptr;
                }

                /*
                 * isComputed means that the session computes the value (HeaderProfile.h), so a header
                 * which is sent as the literal it carries may not be marked
                 */

                static void chkSentAsLiteral(
                    SAA_in          const std::string&                              path,
                    SAA_in          const std::string&                              name,
                    SAA_in          const dm::httpclient::ProfileHeader&           model
                    )
                {
                    if( model.isComputed() )
                    {
                        refuse( path, "is " + name + ", which is sent as its literal: it must not be isComputed" );
                    }
                }

                static void convertDefaultHeader(
                    SAA_in          const std::string&                              path,
                    SAA_in          const dm::httpclient::ProfileHeader&           model,
                    SAA_in          const VersionStrings&                           versionStrings,
                    SAA_inout       ProfileHeader&                                  result
                    )
                {
                    const auto& name = model.name();

                    chkSize( path + ".name", name, MAX_HEADER_NAME_SIZE );

                    if( ! isLowerCaseToken( name ) )
                    {
                        refuse( path + ".name", "is not a lower-case token" );
                    }

                    /*
                     * The name is a token from here, so it is safe to name in a message
                     */

                    chkSize( path + ".value", model.value(), MAX_HEADER_VALUE_SIZE );

                    if( ! isFieldValue( model.value() ) )
                    {
                        refuse(
                            path + ".value",
                            "is not a valid field value: it carries a control character, or begins "
                            "or ends with whitespace"
                            );
                    }

                    result.name = name;
                    result.value = model.value();
                    result.isComputed = model.isComputed();

                    const auto& place = model.place();

                    if( ! place.empty() )
                    {
                        if( "field" == place )
                        {
                            result.place = ProfileHeaderPlace::Field;
                        }
                        else if( "body" == place )
                        {
                            result.place = ProfileHeaderPlace::Body;
                        }
                        else if( "empty-body" == place )
                        {
                            result.place = ProfileHeaderPlace::EmptyBody;
                        }
                        else
                        {
                            refuse( path + ".place", "is none of field, body and empty-body" );
                        }

                        const auto fault = HeaderProfileRules::faultOfMark( result );

                        if( ! fault.empty() )
                        {
                            refuse( path, "is " + fault );
                        }

                        return;
                    }

                    if( HeaderProfileRules::isOwnedByTheSessionOrTransport( name ) )
                    {
                        refuse( path, "is " + name + ", which the session or the transport owns" );
                    }

                    const char* source = nullptr;

                    if( const auto* const composed = versionStringFor( name, versionStrings, &source ) )
                    {
                        if( ! model.value().empty() || model.isComputed() )
                        {
                            refuse(
                                path,
                                "is " + name + ", whose value is composed from " + source +
                                ": it must carry no value and not be isComputed"
                                );
                        }

                        if( composed -> empty() )
                        {
                            refuse( path, "is " + name + " but " + source + " is empty" );
                        }

                        result.value = *composed;
                    }
                    else if( "host" == name )
                    {
                        if( ! model.value().empty() || ! model.isComputed() )
                        {
                            refuse(
                                path,
                                "is host, which must be isComputed and carry no value: it is the "
                                "authority of each request's URL"
                                );
                        }
                    }
                    else if( "accept-encoding" == name )
                    {
                        if( ! model.value().empty() || ! model.isComputed() )
                        {
                            refuse(
                                path,
                                "is accept-encoding, whose value the session computes from "
                                "headers.acceptEncoding: it must be isComputed and carry no value"
                                );
                        }
                    }
                    else if( "connection" == name )
                    {
                        chkSentAsLiteral( path, name, model );

                        if(
                            ! equalsIgnoreCase( model.value(), "keep-alive" ) &&
                            ! equalsIgnoreCase( model.value(), "close" )
                            )
                        {
                            refuse( path + ".value", "is neither keep-alive nor close" );
                        }
                    }
                    else if( "te" == name )
                    {
                        chkSentAsLiteral( path, name, model );

                        if( ! equalsIgnoreCase( model.value(), "trailers" ) )
                        {
                            refuse(
                                path + ".value",
                                "is not trailers, the only value te may carry (RFC 9113 8.2.2)"
                                );
                        }
                    }
                    else if( "sec-ch-ua-mobile" == name )
                    {
                        chkSentAsLiteral( path, name, model );

                        if( "?0" != model.value() && "?1" != model.value() )
                        {
                            refuse( path + ".value", "is neither ?0 nor ?1" );
                        }
                    }
                    else if( "accept-language" == name || "sec-fetch-site" == name )
                    {
                        if( model.value().empty() || ! model.isComputed() )
                        {
                            refuse(
                                path,
                                "is " + name + ", whose value the session computes when it can: it must "
                                "be isComputed and carry the value sent when the session cannot"
                                );
                        }
                    }
                    else
                    {
                        chkSentAsLiteral( path, name, model );
                    }
                }

                static void convertKind(
                    SAA_in          const std::string&                              path,
                    SAA_in          const om::ObjPtr< dm::httpclient::HeaderProfileForKind >& model,
                    SAA_in          const VersionStrings&                           versionStrings,
                    SAA_inout       HeaderProfileForKind&                           result
                    )
                {
                    if( ! model )
                    {
                        refuse( path, "is missing" );
                    }

                    const auto& headers = model -> defaultHeaders();

                    chkBound( path + ".defaultHeaders", headers.size(), MAX_DEFAULT_HEADERS );

                    for( std::size_t i = 0U; i < headers.size(); ++i )
                    {
                        ProfileHeader header;

                        convertDefaultHeader(
                            at( path + ".defaultHeaders", i ),
                            *headers[ i ],
                            versionStrings,
                            header
                            );

                        for( std::size_t j = 0U; j < result.defaultHeaders.size(); ++j )
                        {
                            if( HeaderProfileRules::isSameEntry( result.defaultHeaders[ j ], header ) )
                            {
                                refuse( at( path + ".defaultHeaders", i ) + ".name", "repeats an earlier header" );
                            }
                        }

                        result.defaultHeaders.push_back( std::move( header ) );
                    }

                    const auto& placement = model -> callerHeaderPlacement();

                    if( placement.empty() || "Appended" == placement )
                    {
                        result.callerHeaderPlacement = CallerHeaderPlacement::Appended;
                    }
                    else if( "Prepended" == placement )
                    {
                        result.callerHeaderPlacement = CallerHeaderPlacement::Prepended;
                    }
                    else if( "BeforeAnchor" == placement )
                    {
                        result.callerHeaderPlacement = CallerHeaderPlacement::BeforeAnchor;
                    }
                    else if( "ChromiumMap" == placement )
                    {
                        result.callerHeaderPlacement = CallerHeaderPlacement::ChromiumMap;
                    }
                    else
                    {
                        refuse(
                            path + ".callerHeaderPlacement",
                            "is none of Appended, Prepended, BeforeAnchor and ChromiumMap"
                            );
                    }

                    const auto& anchor = model -> callerHeaderAnchor();

                    if( CallerHeaderPlacement::BeforeAnchor == result.callerHeaderPlacement.value() )
                    {
                        bool isAnchorPresent = false;

                        for( std::size_t i = 0U; ! isAnchorPresent && i < result.defaultHeaders.size(); ++i )
                        {
                            isAnchorPresent = result.defaultHeaders[ i ].name == anchor;
                        }

                        if( ! isAnchorPresent )
                        {
                            refuse( path + ".callerHeaderAnchor", "names no header of defaultHeaders" );
                        }
                    }
                    else if( ! anchor.empty() )
                    {
                        refuse( path + ".callerHeaderAnchor", "is set but callerHeaderPlacement is not BeforeAnchor" );
                    }

                    result.callerHeaderAnchor = anchor;

                    const auto& headerMap = model -> headerMap();

                    chkBound( path + ".headerMap", headerMap.size(), MAX_DEFAULT_HEADERS );

                    for( std::size_t i = 0U; i < headerMap.size(); ++i )
                    {
                        chkSize( at( path + ".headerMap", i ), headerMap[ i ], MAX_HEADER_NAME_SIZE );

                        if( ! isLowerCaseToken( headerMap[ i ] ) )
                        {
                            refuse( at( path + ".headerMap", i ), "is not a lower-case token" );
                        }
                    }

                    result.headerMap = headerMap;

                    const auto mapFault = HeaderProfileRules::faultOfHeaderMap( result );

                    if( ! mapFault.empty() )
                    {
                        refuse( path, "has " + mapFault );
                    }

                    if(
                        model -> http2HeadersWeight() < 0 ||
                        static_cast< std::uint64_t >( model -> http2HeadersWeight() ) > MAX_PRIORITY_WEIGHT
                        )
                    {
                        refuse( path + ".http2HeadersWeight", "is outside 0 to 255" );
                    }

                    result.http2HeadersWeight = static_cast< std::uint8_t >( model -> http2HeadersWeight() );
                    result.isEmptyBodySentAsData = model -> isEmptyBodySentAsData();

                    /*
                     * The case map renders a name's CASE over HTTP/1.1 and nothing else: a value which
                     * spelled another name would rename a header on the wire, so each value must be its
                     * own key in another case
                     */

                    const auto& caseMap = model -> http1CaseMap();

                    chkBound( path + ".http1CaseMap", caseMap.size(), MAX_CASE_MAP_ENTRIES );

                    for( auto it = caseMap.begin(); it != caseMap.end(); ++it )
                    {
                        if( it -> first.size() > MAX_HEADER_NAME_SIZE )
                        {
                            refuse(
                                path + ".http1CaseMap",
                                "has a key longer than " +
                                    std::to_string( static_cast< std::size_t >( MAX_HEADER_NAME_SIZE ) ) + " bytes"
                                );
                        }

                        if( ! isLowerCaseToken( it -> first ) )
                        {
                            refuse( path + ".http1CaseMap", "has a key which is not a lower-case token" );
                        }

                        if(
                            ! http::HeaderList::isValidHeaderName( it -> second ) ||
                            ! equalsIgnoreCase( it -> first, it -> second )
                            )
                        {
                            refuse(
                                path + ".http1CaseMap." + it -> first,
                                "is not a token spelling the same name as its key"
                                );
                        }
                    }

                    result.http1CaseMap = caseMap;
                }

                static void convertHeaders(
                    SAA_in          const dm::httpclient::HeaderProfile&           model,
                    SAA_in          const VersionStrings&                           versionStrings,
                    SAA_inout       HeaderProfile&                                  result
                    )
                {
                    convertKind(
                        "headers.navigation",
                        model.navigation(),
                        versionStrings,
                        result.byRequestKind[ HttpRequestKind::Navigation ]
                        );

                    convertKind(
                        "headers.fetch",
                        model.fetch(),
                        versionStrings,
                        result.byRequestKind[ HttpRequestKind::Fetch ]
                        );

                    convertKind(
                        "headers.subresource",
                        model.subresource(),
                        versionStrings,
                        result.byRequestKind[ HttpRequestKind::Subresource ]
                        );

                    const auto& codings = model.acceptEncoding();

                    chkBound( "headers.acceptEncoding", codings.size(), MAX_ACCEPT_ENCODINGS );

                    for( std::size_t i = 0U; i < codings.size(); ++i )
                    {
                        chkSize( at( "headers.acceptEncoding", i ), codings[ i ], MAX_HEADER_NAME_SIZE );

                        if( ! http::HeaderList::isValidHeaderName( codings[ i ] ) )
                        {
                            refuse( at( "headers.acceptEncoding", i ), "is not a token" );
                        }

                        for( std::size_t j = 0U; j < i; ++j )
                        {
                            if( equalsIgnoreCase( codings[ j ], codings[ i ] ) )
                            {
                                refuse( at( "headers.acceptEncoding", i ), "repeats an earlier coding" );
                            }
                        }
                    }

                    result.acceptEncoding = codings;

                    const auto& qValues = model.acceptLanguageQValues();

                    chkBound( "headers.acceptLanguageQValues", qValues.size(), MAX_ACCEPT_LANGUAGE_QVALUES );

                    for( std::size_t i = 0U; i < qValues.size(); ++i )
                    {
                        if( ! HeaderProfileRules::isQValue( qValues[ i ] ) )
                        {
                            refuse( at( "headers.acceptLanguageQValues", i ), "is not a qvalue (RFC 9110 12.4.2)" );
                        }
                    }

                    result.acceptLanguageQValues = qValues;

                    /*
                     * A marked accept-language is the caller's languages under this ladder (the
                     * L7-F note, 3.7 and 3.8), so a profile which marks it needs a step to render
                     * the second language with: with none, the session could only send the literal
                     * and drop the caller's languages
                     */

                    if( qValues.empty() && marksAcceptLanguage( result ) )
                    {
                        refuse(
                            "headers.acceptLanguageQValues",
                            "is empty while a kind marks accept-language, which is rendered from the "
                            "caller's languages with it"
                            );
                    }
                }

                static bool marksAcceptLanguage( SAA_in const HeaderProfile& profile )
                {
                    for( auto it = profile.byRequestKind.begin(); it != profile.byRequestKind.end(); ++it )
                    {
                        const auto& headers = it -> second.defaultHeaders;

                        for( std::size_t i = 0U; i < headers.size(); ++i )
                        {
                            if( headers[ i ].isComputed && equalsIgnoreCase( headers[ i ].name, "accept-language" ) )
                            {
                                return true;
                            }
                        }
                    }

                    return false;
                }

                /*************************************************************************************
                 * The built-in profiles
                 */

                /*
                 * The built-in profiles' JSON documents, one per family, in no particular order: derived
                 * from curl-impersonate's published data (D-L7-1), which stands for design 6.7's
                 * captures, by the script BuiltinProfileDocuments.h names
                 */

                static auto builtInDocuments() -> std::vector< const char* >
                {
                    std::vector< const char* > documents;

                    documents.push_back( BuiltinProfileDocuments::chrome() );
                    documents.push_back( BuiltinProfileDocuments::edge() );
                    documents.push_back( BuiltinProfileDocuments::firefox() );
                    documents.push_back( BuiltinProfileDocuments::safari() );

                    return documents;
                }

                static auto loadBuiltInProfiles() -> std::map< std::string, BrowserProfile >
                {
                    std::map< std::string, BrowserProfile > result;

                    const auto documents = builtInDocuments();

                    for( std::size_t i = 0U; i < documents.size(); ++i )
                    {
                        auto profile = load( documents[ i ] );

                        BL_CHK(
                            false,
                            result.find( profile.id ) == result.end(),
                            BL_MSG()
                                << "Two built-in browser profiles share an id"
                            );

                        /*
                         * get( ) takes a family's name for that family's one built-in profile, so each
                         * name it takes must name one profile: no two share a family, and no id is
                         * another's family
                         */

                        for( auto it = result.begin(); it != result.end(); ++it )
                        {
                            BL_CHK(
                                false,
                                it -> second.family != profile.family &&
                                    it -> second.family != profile.id &&
                                    it -> second.id != profile.family,
                                BL_MSG()
                                    << "Two built-in browser profiles answer to one name"
                                );
                        }

                        auto id = profile.id;

                        result.emplace( std::move( id ), std::move( profile ) );
                    }

                    return result;
                }

                /*
                 * Parsed at first use (6.2) and once: a function-local static is initialized exactly
                 * once even when first used from several threads at the same time, and is never
                 * written after
                 */

                static auto builtInProfiles() -> const std::map< std::string, BrowserProfile >&
                {
                    static const std::map< std::string, BrowserProfile > g_profiles = loadBuiltInProfiles();

                    return g_profiles;
                }

            public:

                /**
                 * @brief Loads and validates one browser profile from its JSON document
                 *
                 * @throw InvalidDataFormatException when the document breaks any rule of the class
                 * note, naming the property by its path; when it is the document's shape which is
                 * wrong, the message carries the data model's own, made printable
                 */

                static auto load( SAA_in const std::string& jsonText ) -> BrowserProfile
                {
                    const auto model = loadModel( jsonText );

                    BrowserProfile result;

                    convertIdentity( *model, result );

                    if( ! model -> tls() )
                    {
                        refuse( "tls", "is missing" );
                    }

                    convertTls( *model -> tls(), result.tls );

                    if( ! model -> http2() )
                    {
                        refuse( "http2", "is missing" );
                    }

                    convertHttp2( *model -> http2(), result.http2 );

                    const auto versionStrings = composeVersionStrings( *model );

                    if( ! model -> headers() )
                    {
                        refuse( "headers", "is missing" );
                    }

                    convertHeaders( *model -> headers(), versionStrings, result.headers );

                    /*
                     * Refused above already, with the path of the property, unless the two sets of rules
                     * have come apart
                     */

                    HeaderProfileRules::chkHeaderProfile( result.headers );
                    http2::Session::chkClientProfile( result.http2 );

                    return result;
                }

                /**
                 * @brief A built-in browser profile, by its id or by its family's name - design 5.8
                 *
                 * An id names one version of one browser, chrome-150-macos, and a family's name, chrome,
                 * that family's newest built-in profile, so that a caller which pins no version keeps
                 * working across a refresh, which renames the id (the L7-E note, 9's Q2). There is one
                 * built-in profile per family, which loadBuiltInProfiles( ) holds to, so the newest is
                 * the only one
                 *
                 * @throw NotFoundException when no built-in profile has that id or that family
                 */

                static auto get( SAA_in const std::string& name ) -> BrowserProfile
                {
                    const auto& profiles = builtInProfiles();

                    auto pos = profiles.find( name );

                    for( auto it = profiles.begin(); pos == profiles.end() && it != profiles.end(); ++it )
                    {
                        if( it -> second.family == name )
                        {
                            pos = it;
                        }
                    }

                    /*
                     * The name is the caller's and is not echoed, for the reason the class note gives
                     */

                    BL_CHK_T(
                        true,
                        pos == profiles.end(),
                        NotFoundException()
                            << eh::errinfo_is_user_friendly( true ),
                        BL_MSG()
                            << "There is no built-in browser profile with the id or family given"
                        );

                    return pos -> second;
                }
            };

            typedef BrowserProfilesT<> BrowserProfiles;

        } // impersonation

    } // httpclient

} // bl

#endif /* __BL_HTTPCLIENT_IMPERSONATION_BROWSERPROFILES_H_ */
