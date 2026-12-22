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

#define UTF_TEST_MODULE utf_baselib_h2client12
#include <utests/baselib/UtfMain.h>

/*
 * A numbered sibling of utf_baselib_h2client - see src/utests/AGENTS.md for the numbering scheme.
 * Created by CS-12, L7-F's core change-set (notes/plans/issues/l7-f-wiring-design.md 7, step 1),
 * for a connection's TLS client context and the one fallback a connection refuses
 *
 * THE TLS-SIDE CONTINUATION OF utf_baselib_h2client3, as that module's main asks a sibling to
 * say: its subject is this one's - the ALPN outcomes, and the TLS profiles of design 3.3 - but it
 * is 39.4 MB clang debug with two cases and takes no more, and utf_baselib_h2client, beside whose
 * H2Connect_TlsWithNoAlpnSelectionFallsBackTests the refusal would otherwise go, is closed to new
 * slices since S4.1
 *
 * WHAT THIS MODULE PAYS FOR. The connection task over the stranded TLS policy, and the TLS peer of
 * utests/baselib/Http2TlsTestServer.h, whose server-role HTTP/2 engine is the largest part. Not the
 * HTTP/2 driver: every case that connects ends on HTTP/1.1, through the fallback driver of
 * utests/baselib/Http2DriverTestUtils.h, or fails before a driver exists
 *
 * SIZE, WITH THE REASON RECORDED, as src/utests/AGENTS.md asks: 36.9 MB clang debug (a64),
 * 38,708,560 bytes with its four cases, at CS-12 - under the 40 MB target here, and about 42.5 to
 * 46.1 MB on win-x86-*-debug by the measured 1.15 to 1.25 (inferred, not measured), over the
 * target there. The weight is what is named above, the connection task over the stranded TLS
 * policy and the TLS peer's server-role engine. Every case that connects needs both, and the one
 * that does not costs next to nothing, so a split cannot lower it. The Windows round measures it
 * with the others
 *
 * Sockets: loopback, ephemeral ports, so these cases do not take the machine global test lock.
 *
 * The module is devenv7+ only: the stranded policies #error on a Boost older than 1.72, and the
 * devenv7_only marker next to this file is what keeps it out of the build on devenv2-6
 * (projects/make/common.mk)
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

#include "TestConnectionClientContext.h"
