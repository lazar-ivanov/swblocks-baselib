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

#define UTF_TEST_MODULE utf_baselib_h2client15
#include <utests/baselib/UtfMain.h>

/*
 * A numbered sibling of utf_baselib_h2client - see src/utests/AGENTS.md for the numbering scheme.
 * Created by S8.1, the compatibility facade, for its cases over cleartext (notes/plans/issues/l8-s8-1-
 * compatibility-facade-design.md 7): its cleartext types at HTTP/1.1 against a scripted loopback peer,
 * the equivalence of the old task and the facade against the library's own HTTP server, the charset
 * rule, a truncated body, and the default sessions' teardown. Its cases over TLS are
 * utf_baselib_h2client14's: split by transport, so that each module instantiates one session only
 *
 * Sockets: loopback; the scripted peers listen on ephemeral ports, and the equivalence case runs the
 * library's HTTP server on the UTF port under the machine global test lock, as the old task's cases do
 *
 * WHY THIS MODULE EXISTS, and it is the size policy: see utf_baselib_h2client14's main
 *
 * WHAT THIS MODULE PAYS FOR, and why it is over the 40 MB target: 51.2 MB clang debug (a64), for a whole client
 * with both drivers, which a split would pay for twice. The maintainer has allowed the case of
 * TestSimpleHttp2RefusedHost.h here (2027-01-01)
 *
 * The module is devenv7+ only: the stranded policies #error on a Boost older than 1.72, and the
 * devenv7_only marker next to this file is what keeps it out of the build on devenv2-6
 * (projects/make/common.mk)
 *
 * APPEND CONVENTION - a change-set adds its own Test<Feature>.h files in THIS directory and appends
 * their #include lines at the END of the include block below, never reordering or editing another
 * change-set's; and it appends a notes.txt recipe per case it adds
 */

/*
 * Test headers - appended at the end
 */

#include "TestSimpleHttp2Task.h"
#include "TestSimpleHttp2RefusedHost.h"
