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
#ifndef __UTEST_TESTHTTP2CLIENTPROFILERULES_H_
#define __UTEST_TESTHTTP2CLIENTPROFILERULES_H_

#include <baselib/http2/Globals.h>
#include <baselib/http2/Http2Profile.h>
#include <baselib/http2/Session.h>

#include <baselib/core/ErrorHandling.h>
#include <baselib/core/BaseIncludes.h>

#include <cstdint>
#include <functional>
#include <string>

#include <utests/baselib/Utf.h>

/************************************************************************
 * The rules which the HTTP/2 layer of a client's profile is held to whoever made it - finding 31 of
 * notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-34 of
 * notes/plans/http2-full-review-implementation-plan.md
 */

namespace utest
{
    namespace h2profilerules
    {
        using bl::http2::Globals;
        using bl::http2::Http2PriorityFrame;
        using bl::http2::Http2Profile;
        using bl::http2::Http2PseudoHeader;
        using bl::http2::Http2Setting;
        using bl::http2::Session;
        using bl::http2::StreamRole;

        typedef std::function< void ( Http2Profile& profile ) >                 change_t;

        inline auto changed( SAA_in const change_t& change ) -> Http2Profile
        {
            Http2Profile profile;

            change( profile );

            return profile;
        }

        inline auto withSetting( SAA_in const std::uint32_t id, SAA_in const std::uint32_t value ) -> Http2Profile
        {
            return changed(
                [ & ]( SAA_inout Http2Profile& profile ) -> void
                {
                    Http2Setting setting;

                    setting.id = static_cast< std::uint16_t >( id );
                    setting.value = value;

                    profile.settings.push_back( setting );
                }
                );
        }

        inline auto withPriority(
            SAA_in          const std::uint32_t                                 streamId,
            SAA_in          const std::uint32_t                                 dependency,
            SAA_in_opt      const bool                                          isTwice = false
            )
            -> Http2Profile
        {
            return changed(
                [ & ]( SAA_inout Http2Profile& profile ) -> void
                {
                    Http2PriorityFrame frame;

                    frame.streamId = streamId;
                    frame.streamDependency = dependency;

                    profile.idleStreamPriorities.push_back( frame );

                    if( isTwice )
                    {
                        profile.idleStreamPriorities.push_back( frame );
                    }
                }
                );
        }

        inline auto withOrder( SAA_in const std::vector< Http2PseudoHeader >& order ) -> Http2Profile
        {
            return changed(
                [ & ]( SAA_inout Http2Profile& profile ) -> void
                {
                    profile.pseudoHeaderOrder = order;
                }
                );
        }

        /**
         * @brief Holds that the profile is refused before there is an engine, and by the engine
         */

        inline void chkRefused( SAA_in const Http2Profile& profile )
        {
            UTF_CHECK_THROW( Session::chkClientProfile( profile ), bl::UnexpectedException );

            UTF_CHECK_THROW(
                Session( StreamRole::Client, bl::time::microsec_clock::universal_time(), profile ),
                bl::UnexpectedException
                );
        }

        inline void chkTaken( SAA_in const Http2Profile& profile )
        {
            UTF_CHECK_NO_THROW( Session::chkClientProfile( profile ) );

            UTF_CHECK_NO_THROW( Session( StreamRole::Client, bl::time::microsec_clock::universal_time(), profile ) );
        }

    } // h2profilerules

} // utest

UTF_AUTO_TEST_CASE( Session_AClientProfileIsCheckedWholeTests )
{
    using namespace utest::h2profilerules;

    const auto method = Http2PseudoHeader::Method;
    const auto authority = Http2PseudoHeader::Authority;
    const auto scheme = Http2PseudoHeader::Scheme;
    const auto path = Http2PseudoHeader::Path;

    chkTaken( Http2Profile() );

    /*
     * Each limit from both sides
     */

    chkTaken( withSetting( Globals::SETTINGS_ENABLE_PUSH, 0U ) );
    chkRefused( withSetting( Globals::SETTINGS_ENABLE_PUSH, 1U ) );

    chkTaken( withSetting( Globals::SETTINGS_INITIAL_WINDOW_SIZE, 0x7FFFFFFFU ) );
    chkRefused( withSetting( Globals::SETTINGS_INITIAL_WINDOW_SIZE, 0x80000000U ) );

    chkTaken( withSetting( Globals::SETTINGS_MAX_FRAME_SIZE, 16384U ) );
    chkTaken( withSetting( Globals::SETTINGS_MAX_FRAME_SIZE, 16777215U ) );
    chkRefused( withSetting( Globals::SETTINGS_MAX_FRAME_SIZE, 16383U ) );
    chkRefused( withSetting( Globals::SETTINGS_MAX_FRAME_SIZE, 16777216U ) );

    const auto withThreshold = []( SAA_in const std::uint32_t threshold ) -> Http2Profile
    {
        return changed(
            [ threshold ]( SAA_inout Http2Profile& profile ) -> void
            {
                profile.windowUpdateThreshold = threshold;
            }
            );
    };

    chkTaken( withThreshold( 0x7FFFFFFFU ) );
    chkRefused( withThreshold( 0x80000000U ) );

    chkTaken( withPriority( 3U, 0U ) );
    chkRefused( withPriority( 0U, 3U ) );
    chkRefused( withPriority( 3U, 3U ) );

    chkTaken( withOrder( { path, scheme, authority, method } ) );
    chkRefused( withOrder( { method, authority, scheme } ) );
    chkRefused( withOrder( { method, authority, scheme, scheme } ) );
    chkRefused( withOrder( { method, authority, scheme, path, path } ) );

    /*
     * What the loader refuses in a document, and a program's profile may have: a dependency of the HEADERS frame
     * which the profile does not set up, two PRIORITY frames for one stream, priority fields which are not
     * switched on, and a header table and a header list above the loader's bounds
     */

    chkTaken(
        changed(
            []( SAA_inout Http2Profile& profile ) -> void
            {
                profile.headersPriority.isSet = true;
                profile.headersPriority.streamDependency = 7U;
            }
            )
        );

    chkTaken( withPriority( 3U, 0U, true /* isTwice */ ) );

    chkTaken(
        changed(
            []( SAA_inout Http2Profile& profile ) -> void
            {
                profile.headersPriority.streamDependency = 1000U;
            }
            )
        );

    chkTaken( withSetting( Globals::SETTINGS_HEADER_TABLE_SIZE, 0x100000U ) );
    chkTaken( withSetting( Globals::SETTINGS_MAX_HEADER_LIST_SIZE, 0x100000U ) );
}

#endif /* __UTEST_TESTHTTP2CLIENTPROFILERULES_H_ */
