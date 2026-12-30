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
#ifndef __UTEST_TESTCHROMIUMHEADERORDER_H_
#define __UTEST_TESTCHROMIUMHEADERORDER_H_

#include <baselib/httpclient/impersonation/ChromiumHeaderOrder.h>

#include <baselib/core/BaseIncludes.h>

#include <cstdint>
#include <string>
#include <vector>

#include <utests/baselib/Utf.h>

/**
 * @brief The hashes and the orders of Appendix B.2 of notes/plans/http2-full-review-implementation-plan.md
 *
 * They were worked out from Chromium's source by a script which is not this library's. For the browser's own four
 * fields and 'content-type' the record has the order which a real browser sent
 */

UTF_AUTO_TEST_CASE( ChromiumHeaderOrder_VectorsTests )
{
    using bl::httpclient::impersonation::ChromiumHeaderOrder;

    const struct
    {
        std::string                                                             name;
        std::uint32_t                                                           hash;
    }
    hashes[] =
    {
        { "a",                                                                  0x64635eU },
        { "te",                                                                 0x951ffcU },
        { "x-a",                                                                0x3c604dU },
        { "accept",                                                             0x592219U },
        { "x-own",                                                              0x720da6U },
        { "user-agent",                                                         0xc21178U },
        { "sec-ch-ua",                                                          0x33f009U },
        { "content-type",                                                       0x7cd99bU },
        { "x-" + std::string( 46U, 'a' ),                                       0x4864e8U },
        { "authorization",                                                      0xb67284U },
        { "accept-language",                                                    0x520828U },
        { "sec-ch-ua-mobile",                                                   0x9b488dU },
        { "x-requested-with",                                                   0x0f8c57U },
        { "sec-ch-ua-platform",                                                 0xffbec3U },
        { "x-forwarded-for-and-more",                                           0x516814U },
        { "x-a-name-of-twenty-five-c",                                          0xfa352cU },
        { "x-a-header-name-which-takes-the-long-path-of-the-hash-function",     0xa109ceU },
        { "x-" + std::string( 70U, 'a' ),                                       0x9853fbU },
    };

    for( const auto& row : hashes )
    {
        UTF_MESSAGE( BL_MSG() << row.name );

        UTF_CHECK_EQUAL( ChromiumHeaderOrder::hashOf( row.name ), row.hash );
    }

    const auto orderWith = []( SAA_in const std::vector< std::string >& callerNames ) -> std::string
    {
        std::string result;

        for( const auto& name :
            ChromiumHeaderOrder::order(
                callerNames,
                { "sec-ch-ua", "sec-ch-ua-mobile", "sec-ch-ua-platform", "user-agent" }
                )
            )
        {
            result += name + " ";
        }

        return result;
    };

    const struct
    {
        std::vector< std::string >                                              callerNames;
        std::string                                                             order;
    }
    orders[] =
    {
        {
            {},
            "sec-ch-ua-platform user-agent sec-ch-ua sec-ch-ua-mobile "
        },
        {
            { "content-type" },
            "sec-ch-ua-platform user-agent sec-ch-ua content-type sec-ch-ua-mobile "
        },
        {
            { "content-type", "x-own" },
            "sec-ch-ua-platform x-own user-agent sec-ch-ua content-type sec-ch-ua-mobile "
        },
        {
            { "authorization", "content-type", "x-requested-with" },
            "sec-ch-ua-platform authorization x-requested-with user-agent sec-ch-ua content-type sec-ch-ua-mobile "
        },
        {
            { "accept" },
            "sec-ch-ua-platform user-agent accept sec-ch-ua sec-ch-ua-mobile "
        },
        {
            { "accept", "content-type" },
            "sec-ch-ua-platform user-agent accept sec-ch-ua content-type sec-ch-ua-mobile "
        },
        {
            { "accept", "accept-language" },
            "sec-ch-ua-platform accept-language accept sec-ch-ua user-agent sec-ch-ua-mobile "
        },

        /*
         * A table of 32 buckets, and one of 64
         */

        {
            { "x-a", "x-b", "x-c", "x-d" },
            "x-d sec-ch-ua-platform x-c sec-ch-ua x-a sec-ch-ua-mobile user-agent x-b "
        },
        {
            {
                "authorization", "content-type", "x-a", "x-b", "x-c", "x-d", "x-e", "x-f", "x-g", "x-h", "x-i", "x-j",
            },
            "x-g sec-ch-ua-platform authorization sec-ch-ua x-a x-e sec-ch-ua-mobile content-type x-b x-h x-d x-c x-f "
            "x-i x-j user-agent "
        },

        /*
         * These two come out otherwise when the browser's own go in as they come out of a table of their own
         */

        {
            { "accept-language" },
            "sec-ch-ua-platform accept-language sec-ch-ua user-agent sec-ch-ua-mobile "
        },
        {
            { "x-26" },
            "sec-ch-ua-platform x-26 sec-ch-ua user-agent sec-ch-ua-mobile "
        },
    };

    for( const auto& row : orders )
    {
        UTF_CHECK_EQUAL( orderWith( row.callerNames ), row.order );
    }

    /*
     * Neither the case nor the order of the page's own names counts, and one of the browser's which the page has given
     * keeps the place it got with them
     */

    UTF_CHECK_EQUAL( orderWith( { "X-Own", "Content-Type" } ), orderWith( { "content-type", "x-own" } ) );
    UTF_CHECK_EQUAL( orderWith( { "User-Agent" } ), orderWith( {} ) );
}

#endif /* __UTEST_TESTCHROMIUMHEADERORDER_H_ */
