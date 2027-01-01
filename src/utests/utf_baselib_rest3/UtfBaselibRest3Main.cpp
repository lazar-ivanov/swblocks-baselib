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

#define UTF_TEST_MODULE utf_baselib_rest3
#include <utests/baselib/UtfMain.h>

/*
 * A numbered sibling of utf_baselib_rest - see src/utests/AGENTS.md for the numbering scheme. Created by
 * CS-47 of notes/plans/http2-branch-review-implementation-plan.md out of utf_baselib_rest2, for the REST server
 * behind the gateway, without a broker: what it replies, and what it does with a failure
 *
 * WHAT THIS MODULE PAYS FOR: the REST server, the echo example and the data model of their messages, 28.9 MB clang
 * debug (a64) with its first thirteen cases. It does not include utests/baselib/TestRestUtils.h, which stands a
 * broker and a gateway up and needs ImplTestMessagingUtils.cpp
 *
 * No port and no machine global test lock are needed
 *
 * APPEND CONVENTION - a change-set adds its own Test<Feature>.h files in THIS directory and appends
 * their #include lines at the END of the include block below, never reordering or editing another
 * change-set's; and it appends a notes.txt recipe per case it adds
 */

/*
 * Test headers - appended at the end
 */

#include "TestRestServerReplies.h"
#include "TestRestServerFailures.h"
