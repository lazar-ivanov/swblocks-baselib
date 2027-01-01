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

#ifndef __UTEST_TESTSESSIONREQUESTSHAPE_H_
#define __UTEST_TESTSESSIONREQUESTSHAPE_H_

#include <baselib/http2/HpackEncoder.h>
#include <baselib/http2/Http2Profile.h>
#include <baselib/http2/Session.h>

#include <baselib/core/BaseIncludes.h>

#include <cstdint>
#include <string>
#include <vector>

#include <utests/baselib/Utf.h>

#include "TestSessionEngineRules.h"

/************************************************************************
 * WHAT A PROFILE GIVES THE HEADER BLOCK OF A REQUEST, beside its fields: the weight of its priority, and how its
 * pseudo-headers are written (CS-35 of notes/plans/http2-full-review-implementation-plan.md)
 */

namespace utest
{
    namespace h2requestshape
    {
        using bl::http2::HpackEncoder;
        using bl::http2::HpackPseudoHeaders;
        using utest::h2rules::field;
        using utest::h2rules::fieldsOf;

        /**
         * @brief How the fields of a request go out, one letter for each: I for an index alone, T for a literal
         * which enters the table, L for one without indexing and N for one which is never indexed (RFC 7541 6)
         */

        inline std::string formsOf( SAA_inout HpackEncoder& encoder )
        {
            std::string result;

            for( const auto& sent :
                {
                    field( ":method", "GET" ),
                    field( ":path", "/" ),
                    field( ":method", "PUT" ),
                    field( ":path", "/x" ),
                    field( ":scheme", "https" ),
                    field( ":authority", "a.example" ),
                    field( "x-own", "1" ),
                } )
            {
                std::string block;

                encoder.encode( fieldsOf( { sent } ), block );

                UTF_REQUIRE( ! block.empty() );

                const auto first = static_cast< unsigned char >( block[ 0U ] );

                result +=
                    0U != ( first & 0x80U ) ? 'I' :
                    0U != ( first & 0x40U ) ? 'T' :
                    0U != ( first & 0x10U ) ? 'N' : 'L';
            }

            return result;
        }

    } // h2requestshape

} // utest

/**
 * @brief Chromium keeps every pseudo-header but :authority out of the table, and still writes one by its index where
 * a table has it whole. Firefox never writes :path by an index
 */

UTF_AUTO_TEST_CASE( HpackEncoder_PseudoHeadersTests )
{
    using namespace utest::h2requestshape;

    const auto formsUnder = []( SAA_in const HpackPseudoHeaders pseudoHeaders ) -> std::string
    {
        HpackEncoder encoder;
        HpackEncoder::Policy policy;

        policy.pseudoHeaders = pseudoHeaders;

        encoder.setPolicy( policy );

        const auto first = formsOf( encoder );

        return first + " " + formsOf( encoder );
    };

    UTF_CHECK_EQUAL( formsUnder( HpackPseudoHeaders::IndexAsAnyOther ), "IITTITT IIIIIII" );
    UTF_CHECK_EQUAL( formsUnder( HpackPseudoHeaders::OnlyAuthority ), "IILLITT IILLIII" );
    UTF_CHECK_EQUAL( formsUnder( HpackPseudoHeaders::PathIsLiteral ), "ILTLITT ILILIII" );

    /*
     * The policy for every field still holds where it says less
     */

    HpackEncoder encoder;
    HpackEncoder::Policy policy;

    policy.pseudoHeaders = HpackPseudoHeaders::OnlyAuthority;
    policy.indexingPolicy = bl::http2::HpackIndexingPolicy::NeverIndexed;

    encoder.setPolicy( policy );

    UTF_CHECK_EQUAL( formsOf( encoder ), "NNNNNNN" );
}

/**
 * @brief A request's own weight goes into the priority of its HEADERS frame, where the profile has one at all. The
 * next request without a weight has the profile's again
 */

UTF_AUTO_TEST_CASE( Session_TheWeightFollowsTheRequestTests )
{
    using namespace utest::h2rules;

    const auto weightsUnder = []( SAA_in const bool isSet ) -> std::string
    {
        const auto now = baseTime();

        Http2Profile profile;

        profile.headersPriority.isSet = isSet;
        profile.headersPriority.weight = isSet ? 255U : 0U;
        profile.headersPriority.exclusive = isSet;

        Session session( StreamRole::Client, now, profile );

        for( const auto weight : { 219U, 146U, 0U } )
        {
            auto request = makeRequest();

            request.headersWeight = static_cast< std::uint8_t >( weight );

            ( void ) session.submitRequest( request );
        }

        std::string result;

        for( const auto& frame : framesOfType( produceText( session, now ), Globals::FRAME_TYPE_HEADERS ) )
        {
            result += result.empty() ? "" : " ";

            if( 0U == ( frame.flags & Globals::FRAME_FLAG_PRIORITY ) )
            {
                result += "none";

                continue;
            }

            /*
             * The exclusive bit and the stream which it depends on come before it
             */

            UTF_CHECK_EQUAL( uint32At( frame.payload, 0U ), 0x80000000U );

            result += std::to_string( octetAt( frame.payload, 4U ) );
        }

        return result;
    };

    UTF_CHECK_EQUAL( weightsUnder( true /* isSet */ ), "219 146 255" );
    UTF_CHECK_EQUAL( weightsUnder( false /* isSet */ ), "none none none" );
}

#endif /* __UTEST_TESTSESSIONREQUESTSHAPE_H_ */
