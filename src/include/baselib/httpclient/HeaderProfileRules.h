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

#ifndef __BL_HTTPCLIENT_HEADERPROFILERULES_H_
#define __BL_HTTPCLIENT_HEADERPROFILERULES_H_

#include <baselib/httpclient/impersonation/ChromiumHeaderOrder.h>
#include <baselib/httpclient/HeaderProfile.h>

#include <baselib/http/HeaderList.h>

#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <string>
#include <vector>

namespace bl
{
    namespace httpclient
    {
        /**
         * @brief class HeaderProfileRulesT - what every header profile is held to, whether a document or a program
         * made it
         *
         * A rule is here when breaking it would send a credential where it does not belong, or make requests which
         * no server may accept. The session asks for them where it takes a profile, and the loader of the browser
         * profiles ( impersonation::BrowserProfiles::load( ) ) on what it has made. The rules for the marks
         * ( ProfileHeaderPlace ) and for the headerMap are here as well, since a session can do nothing with one which
         * breaks them.
         *
         * THE OTHER RULES OF THE LOADER ARE ITS ALONE. They are there to catch a slip in a document, or because a
         * document is untrusted input, and a program's profile may go further:
         *
         *   - a kind of request which it leaves out: such a request gets no defaults
         *   - a name which is not in lower case: it is compared without case, and goes out over HTTP/1.1 as it is
         *     written where the case map has nothing for it
         *   - 'host' with a value of its own: without isComputed the value goes out, and both drivers refuse one
         *     which does not name the URL's authority; with isComputed the authority goes out
         *   - 'accept-encoding' with a value or without isComputed: the session computes it all the same. But it has no
         *     place in a headerMap, where the caller's own value, or the profile's, would go out past the session
         *   - 'user-agent', 'sec-ch-ua' or 'sec-ch-ua-platform' with a value: it goes out. A document has the parts
         *     of these in one place, which is all that a refresh changes
         *   - 'accept-language' or 'sec-fetch-site' without isComputed: the value goes out, whatever there is to
         *     compute one from. With isComputed and without a value: nothing goes out where there is nothing to
         *     compute it from
         *   - a computed 'accept-language' without a ladder: one language goes out by itself, and for more the value
         *   - 'connection', 'te' or 'sec-ch-ua-mobile' with any value, or isComputed on a name which the session does
         *     not compute: the value goes out, as far as the driver sends the field at all
         *   - an anchor which names no entry of the list: the caller's fields are appended ( CallerHeaderPlacement ).
         *     An anchor beside another placement: it is not read
         *   - a key of the case map which is not a token in lower case: it never matches
         *   - a coding twice: it goes out twice
         *   - how many there are of anything, and how long they are
         *
         * The same goes for the HTTP/2 layer: http2::Session::chkClientProfile( ) has its shared rules, and in its
         * note what stays the loader's alone
         */

        template
        <
            typename E = void
        >
        class HeaderProfileRulesT
        {
            BL_DECLARE_STATIC( HeaderProfileRulesT )

        public:

            /**
             * @brief Whether a default with a value may not have this name, in any case
             *
             * Such a field is the session's or a driver's: cookies, which the session merges; credentials, which a
             * default would send to every origin; the framing; what RFC 9113 8.2.2 forbids; and 'expect', which
             * announces a body, where a default goes out with every request of its kind
             */

            static bool isOwnedByTheSessionOrTransport( SAA_in const std::string& name ) NOEXCEPT
            {
                return
                    is( name, "cookie" ) ||
                    is( name, "authorization" ) ||
                    is( name, "proxy-authorization" ) ||
                    is( name, "content-length" ) ||
                    is( name, "transfer-encoding" ) ||
                    is( name, "keep-alive" ) ||
                    is( name, "proxy-connection" ) ||
                    is( name, "upgrade" ) ||
                    is( name, "expect" );
            }

            /**
             * @brief qvalue = ( "0" [ "." 0*3DIGIT ] ) / ( "1" [ "." 0*3("0") ] ) - RFC 9110 12.4.2
             */

            static bool isQValue( SAA_in const std::string& text ) NOEXCEPT
            {
                if( text.empty() || text.size() > 5U || ( '0' != text[ 0 ] && '1' != text[ 0 ] ) )
                {
                    return false;
                }

                if( 1U == text.size() )
                {
                    return true;
                }

                if( '.' != text[ 1 ] )
                {
                    return false;
                }

                for( std::size_t i = 2U; i < text.size(); ++i )
                {
                    const bool isAllowed = '0' == text[ 0 ] ?
                        ( text[ i ] >= '0' && text[ i ] <= '9' ) :
                        '0' == text[ i ];

                    if( ! isAllowed )
                    {
                        return false;
                    }
                }

                return true;
            }

            /**
             * @brief What is wrong with a mark ( ProfileHeaderPlace ), or an empty text. It reads behind "a header
             * profile has"
             */

            static auto faultOfMark( SAA_in const ProfileHeader& header ) -> std::string
            {
                const bool isPlaceForName = ProfileHeaderPlace::Field == header.place ?
                    is( header.name, "cookie" ) || is( header.name, "origin" ) || is( header.name, "referer" ) :
                    is( header.name, "content-length" );

                if( ! isPlaceForName )
                {
                    return "a mark for '" + header.name + "' which this field cannot have";
                }

                if( ! header.value.empty() || header.isComputed )
                {
                    return "a mark for '" + header.name + "' with a value of its own";
                }

                return std::string();
            }

            /**
             * @brief Whether two entries of a list are for the same thing. Only the two marks for content-length may
             * share a name, since no request has a use for both
             */

            static bool isSameEntry(
                SAA_in          const ProfileHeader&                            first,
                SAA_in          const ProfileHeader&                            second
                ) NOEXCEPT
            {
                const bool isLengthsPair =
                    is( first.name, "content-length" ) && first.place.value() != second.place.value();

                return http::HeaderList::equalsIgnoreCase( first.name, second.name ) && ! isLengthsPair;
            }

            /**
             * @brief What is wrong with a kind's headerMap, or an empty text, as faultOfMark( )'s
             *
             * The defaults it names have to stand in the list as the table gives them back when the caller has no
             * field of its own. So the list reads as such a request does, and a slip in either of them is found
             */

            static auto faultOfHeaderMap( SAA_in const HeaderProfileForKind& profile ) -> std::string
            {
                if( CallerHeaderPlacement::ChromiumMap != profile.callerHeaderPlacement )
                {
                    return profile.headerMap.empty() ? "" : "a headerMap without the placement ChromiumMap";
                }

                if( profile.headerMap.empty() )
                {
                    return "the placement ChromiumMap without a headerMap";
                }

                for( const auto& name : profile.headerMap )
                {
                    if( http::HeaderList::equalsIgnoreCase( name, "accept-encoding" ) )
                    {
                        return "a headerMap with accept-encoding, which the session computes";
                    }
                }

                const auto names = impersonation::ChromiumHeaderOrder::order(
                    std::vector< std::string >() /* callerNames */,
                    profile.headerMap
                    );

                const auto& headers = profile.defaultHeaders;

                /*
                 * The table gives back each name once and an empty one never, so fewer than went in, or none, for a
                 * headerMap which has such names
                 */

                bool isInOrder = names.size() == profile.headerMap.size();

                std::size_t first = 0U;

                while(
                    isInOrder &&
                    first < headers.size() &&
                    ! http::HeaderList::equalsIgnoreCase( headers[ first ].name, names[ 0 ] )
                    )
                {
                    ++first;
                }

                isInOrder = isInOrder && names.size() <= headers.size() - first;

                for( std::size_t i = 0U; isInOrder && i < names.size(); ++i )
                {
                    const auto& header = headers[ first + i ];

                    /*
                     * A mark has no value
                     */

                    isInOrder =
                        http::HeaderList::equalsIgnoreCase( header.name, names[ i ] ) && ! header.value.empty();
                }

                return isInOrder ? "" :
                    "a headerMap whose names are not defaults with a value, side by side and in the table's order";
            }

            /**
             * @brief Refuses a profile which breaks one of the rules
             *
             * @throw ArgumentException which names the kind of request and the field. It never has a value in it,
             * since that may be a credential, nor a name which is no token
             */

            static void chkHeaderProfile( SAA_in const HeaderProfile& profile )
            {
                for( const auto& kind : profile.byRequestKind )
                {
                    chkKind( nameOf( kind.first ), kind.second );
                }

                for( const auto& coding : profile.acceptEncoding )
                {
                    chk( http::HeaderList::isValidHeaderName( coding ), "a content coding which is not a token" );
                }

                for( const auto& qValue : profile.acceptLanguageQValues )
                {
                    chk( isQValue( qValue ), "a step of the language ladder which is not a qvalue" );
                }
            }

        private:

            static bool is(
                SAA_in          const std::string&                              name,
                SAA_in          const char* const                               expected
                ) NOEXCEPT
            {
                return http::HeaderList::equalsIgnoreCase( name, expected );
            }

            static auto nameOf( SAA_in const HttpRequestKind kind ) -> std::string
            {
                return
                    HttpRequestKind::Navigation == kind ? "navigation" :
                    HttpRequestKind::Fetch == kind ? "fetch" : "subresource";
            }

            static void chk(
                SAA_in          const bool                                      isKept,
                SAA_in          const std::string&                              what
                )
            {
                BL_CHK_T(
                    false,
                    isKept,
                    ArgumentException(),
                    BL_MSG()
                        << "A header profile has "
                        << what
                    );
            }

            static void chkKind(
                SAA_in          const std::string&                              kind,
                SAA_in          const HeaderProfileForKind&                     profile
                )
            {
                const auto forKind = " for the request kind '" + kind + "'";

                const auto& headers = profile.defaultHeaders;

                for( std::size_t i = 0U; i < headers.size(); ++i )
                {
                    const auto& name = headers[ i ].name;

                    chk( http::HeaderList::isValidHeaderName( name ), "a default whose name is not a token" + forKind );

                    chk(
                        http::HeaderList::isValidHeaderValue( headers[ i ].value ),
                        "a default '" + name + "' whose value is not a field value" + forKind
                        );

                    if( ProfileHeaderPlace::None == headers[ i ].place )
                    {
                        chk(
                            ! isOwnedByTheSessionOrTransport( name ),
                            "a default '" + name + "', which the session or the transport owns," + forKind
                            );
                    }
                    else
                    {
                        const auto fault = faultOfMark( headers[ i ] );

                        chk( fault.empty(), fault + forKind );
                    }

                    for( std::size_t j = 0U; j < i; ++j )
                    {
                        chk(
                            ! isSameEntry( headers[ j ], headers[ i ] ),
                            "the default '" + name + "' twice" + forKind
                            );
                    }
                }

                const auto fault = faultOfHeaderMap( profile );

                chk( fault.empty(), fault + forKind );

                for( const auto& entry : profile.http1CaseMap )
                {
                    /*
                     * The map gives a name its case over HTTP/1.1 and nothing else
                     */

                    const auto key =
                        http::HeaderList::isValidHeaderName( entry.first ) ? " '" + entry.first + "'" : std::string();

                    chk(
                        http::HeaderList::equalsIgnoreCase( entry.first, entry.second ),
                        "an entry of the case map which does not spell its own key" + key + forKind
                        );
                }
            }
        };

        typedef HeaderProfileRulesT<>                                           HeaderProfileRules;

    } // httpclient

} // bl

#endif /* __BL_HTTPCLIENT_HEADERPROFILERULES_H_ */
