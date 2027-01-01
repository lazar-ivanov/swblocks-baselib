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
#define UTF_TEST_MODULE utf_baselib_h2client17
#include <utests/baselib/UtfMain.h>

/*
 * How the HTTP/2 driver ends a connection, and its upload queue - a numbered sibling of
 * utf_baselib_h2client, see src/utests/AGENTS.md for the numbering scheme. Created by CS-24 of
 * notes/plans/http2-full-review-implementation-plan.md; CS-27 of that plan adds the case on the
 * connect timer
 *
 * WHAT THIS MODULE PAYS FOR. One HTTP/2 driver over the cleartext stranded policy, its fallback factory,
 * a raw peer, and the connection pool for one case. It is 38.0 MB clang debug (a64) with its first seven
 * cases, and so over the 40 MB target on win-x86 from the start, as utf_baselib_h2client6 is near it: a
 * translation unit which names the driver costs most of that before any case, so a split would not make
 * it smaller
 *
 * Sockets: loopback, ephemeral ports, so these cases do not take the machine global test lock.
 *
 * The module is devenv7+ only: the devenv7_only marker next to this file is what keeps it out of
 * the build on devenv2-6 (projects/make/common.mk). Headers never test BL_DEVENV_VERSION; they
 * guard on the capability they need - BOOST_VERSION, OPENSSL_VERSION_NUMBER - with a clear #error
 *
 * APPEND CONVENTION - a change-set adds its own Test<Feature>.h files in THIS directory and appends
 * their #include lines at the END of the include block below, never reordering or editing another
 * change-set's; and it appends a notes.txt recipe per case it adds, since notes.txt declares
 * itself a complete index
 */

#include <baselib/http2/PreCompiled.h>
#include <baselib/httpclient/PreCompiled.h>

/*
 * Test headers - appended at the end
 */

#include "TestHttp2DriverEndings.h"
#include "TestHttp2UploadQueue.h"
#include "TestConnectionPoolUnderTheLimit.h"
#include "TestHttp2ConnectTimer.h"
