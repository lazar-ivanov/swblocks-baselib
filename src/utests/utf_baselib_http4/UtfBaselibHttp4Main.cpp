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

#define UTF_TEST_MODULE utf_baselib_http4
#include <utests/baselib/UtfMain.h>

/*
 * A numbered sibling of utf_baselib_http - see src/utests/AGENTS.md for the numbering scheme. Created
 * by CS-27 of notes/plans/http2-full-review-implementation-plan.md for the timers of the HTTP server's
 * receive and send tasks. It is the module for further cases on the server, since utf_baselib_http is
 * over the size target and utf_baselib_http3 takes no more
 *
 * Sockets: loopback only, on ephemeral ports, so no machine global test lock is needed
 *
 * APPEND CONVENTION - a change-set adds its own Test<Feature>.h files in THIS directory and appends
 * their #include lines at the END of the include block below, never reordering or editing another
 * change-set's; and it appends a notes.txt recipe per case it adds
 */

/*
 * Test headers - appended at the end
 */

#include "TestHttpServerReceiveTimer.h"
#include "TestHttpServerSendTimer.h"
#include "TestHttpServerParserRules.h"
#include "TestHttpServerAnswers.h"
#include "TestHttpServerToken.h"
