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

#define UTF_TEST_MODULE utf_baselib_httpclient14
#include <utests/baselib/UtfMain.h>

/*
 * The client session against a raw HTTP/2 peer - a numbered sibling of utf_baselib_httpclient, see
 * src/utests/AGENTS.md for the numbering scheme. Created by CS-28 of
 * notes/plans/http2-full-review-implementation-plan.md. It is the module for further cases on a session,
 * since utf_baselib_httpclient4 is at 51.5 MB
 *
 * WHAT THIS MODULE PAYS FOR, and why it is over the 40 MB target from its first case: 42.3 MB clang
 * debug (a64) with it, 43.4 MB with five, 44.0 MB with thirteen, and 45.2 MB with 22. A session names both
 * drivers, the pool and the request task, and that is all of it. A split would pay for the same in both halves,
 * as utf_baselib_httpclient4 measured. The peers are raw ones, and not the server of the test library or the
 * library's own, which would come on top. The maintainer has allowed the cases of
 * notes/plans/http2-branch-review-implementation-plan.md here (2027-01-01)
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

#include "TestClientSessionSilentConnection.h"
#include "TestClientSessionRequestFields.h"
#include "TestClientSessionRequestLife.h"
#include "TestSessionHeadersLocale.h"
#include "TestClientSessionProfileRules.h"
#include "TestSessionHeaderPlaces.h"
#include "TestClientSessionRequestStart.h"
