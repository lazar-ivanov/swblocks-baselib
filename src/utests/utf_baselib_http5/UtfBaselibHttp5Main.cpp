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

#define UTF_TEST_MODULE utf_baselib_http5
#include <utests/baselib/UtfMain.h>

/*
 * A numbered sibling of utf_baselib_http - see src/utests/AGENTS.md for the numbering scheme. Created
 * by CS-38 of notes/plans/http2-full-review-implementation-plan.md for what the old client,
 * http/SimpleHttpTask.h, puts into a request and how it judges a response. It is the module for further
 * cases on that client, since utf_baselib_http is over the size target and utf_baselib_http3 takes no more
 *
 * WHAT THIS MODULE PAYS FOR: SimpleHttpTask over the cleartext and TLS policies, against
 * utests/baselib/RawHttpResponder.h and TlsEndingPeer.h. No server and no HTTP/2 - 33.9 MB clang debug
 * (a64) with its first nine cases
 *
 * Sockets: loopback only, on ephemeral ports, so no machine global test lock is needed
 *
 * The module is devenv7+ only - the devenv7_only marker next to this file keeps it out of the build
 * on devenv2-6 (projects/make/common.mk) - because it was written and verified against devenv7 alone
 *
 * APPEND CONVENTION - a change-set adds its own Test<Feature>.h files in THIS directory and appends
 * their #include lines at the END of the include block below, never reordering or editing another
 * change-set's; and it appends a notes.txt recipe per case it adds
 */

/*
 * Test headers - appended at the end
 */

#include "TestSimpleHttpRequestParts.h"
#include "TestSimpleHttpResponseEnds.h"
