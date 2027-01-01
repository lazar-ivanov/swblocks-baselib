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
#ifndef __UTEST_TESTHTTP2UPLOADQUEUE_H_
#define __UTEST_TESTHTTP2UPLOADQUEUE_H_

#include <baselib/http2/Http2ConnectionTask.h>

#include <baselib/data/DataBlock.h>

#include <baselib/core/ObjModel.h>
#include <baselib/core/BaseIncludes.h>

#include <cstddef>
#include <cstdint>
#include <string>

#include <utests/baselib/Http2DriverTestUtils.h>
#include <utests/baselib/Utf.h>

/**
 * @brief The queue in which the HTTP/2 driver keeps an upload hands out the caller's own octets and never
 * a copy of them - finding 3 of notes/plans/issues/http2-full-review-2026-12-27-record.md, CS-24 of
 * notes/plans/http2-full-review-implementation-plan.md
 *
 * Two blocks, each with octets ahead of its data which are not part of it, taken in steps across the
 * boundary between them. What front( ) returns is held to the ADDRESS in the block it came from
 */

UTF_AUTO_TEST_CASE( H2Driver_UploadQueueNeverCopiesTests )
{
    using namespace bl;

    typedef om::ObjPtrCopyable< data::DataBlock >                               block_t;

    const block_t first( utest::h2driver::blockOf( "##abcdef" ) );
    const block_t second( utest::h2driver::blockOf( "#ghij" ) );
    const block_t empty( utest::h2driver::blockOf( "###" ) );

    first -> setOffset1( 2U );
    second -> setOffset1( 1U );
    empty -> setOffset1( 3U );

    tasks::detail::UploadQueue queue;

    const auto requireFront = [ &queue ](
        SAA_in          const char*                                             expected,
        SAA_in          const std::size_t                                       left,
        SAA_in          const std::size_t                                       size
        ) -> void
    {
        const auto front = queue.front();

        UTF_REQUIRE( reinterpret_cast< const std::uint8_t* >( expected ) == front.first );
        UTF_REQUIRE_EQUAL( front.second, left );
        UTF_REQUIRE_EQUAL( queue.size(), size );
        UTF_REQUIRE_EQUAL( queue.empty(), 0U == size );
    };

    requireFront( nullptr, 0U, 0U );

    queue.push( nullptr );
    queue.push( empty );

    requireFront( nullptr, 0U, 0U );

    queue.push( first );
    queue.push( empty );
    queue.push( second );

    requireFront( first -> begin() + 2U, 6U, 10U );

    queue.consume( 0U );
    queue.consume( 4U );

    requireFront( first -> begin() + 6U, 2U, 6U );

    /*
     * Never more than the first block has left
     */

    UTF_REQUIRE_THROW( queue.consume( 3U ), UnexpectedException );

    requireFront( first -> begin() + 6U, 2U, 6U );

    queue.consume( 2U );

    requireFront( second -> begin() + 1U, 4U, 4U );

    /*
     * Behind a block which is partly taken, and again when the queue has run dry
     */

    queue.consume( 1U );
    queue.push( first );

    requireFront( second -> begin() + 2U, 3U, 9U );

    queue.consume( 3U );

    requireFront( first -> begin() + 2U, 6U, 6U );

    queue.consume( 6U );

    requireFront( nullptr, 0U, 0U );

    queue.push( second );

    requireFront( second -> begin() + 1U, 4U, 4U );

    /*
     * And the blocks are as they were
     */

    UTF_REQUIRE_EQUAL( std::string( first -> begin(), first -> size() ), std::string( "##abcdef" ) );
    UTF_REQUIRE_EQUAL( std::string( second -> begin(), second -> size() ), std::string( "#ghij" ) );
    UTF_REQUIRE_EQUAL( first -> offset1(), 2U );
}

#endif /* __UTEST_TESTHTTP2UPLOADQUEUE_H_ */
