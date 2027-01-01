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

#define UTF_TEST_MODULE utf_baselib_h2profiles2
#include <utests/baselib/UtfMain.h>

/*
 * A numbered sibling of utf_baselib_h2profiles - see src/utests/AGENTS.md for the numbering scheme.
 * Created by L7-F (notes/plans/issues/l7-f-wiring-design.md 5 and 7, step 2), the module the L7
 * plan reserved for it, for a browser profile on a session: ClientSession::profile( BrowserProfile ),
 * the session's profile registry, and what the session computes for a profile's marked names
 *
 * WHAT THIS MODULE PAYS FOR. The TLS session, ClientSessionT over the stranded TLS policy, with
 * both of its drivers; a browser profile's TLS context, TlsProfileContext::create( ); and two TLS
 * peers - utests/baselib/Http2TlsTestServer.h's, whose server-role HTTP/2 engine is the largest
 * part, and TestSessionProfileHelpers.h's wire peer, which reads frames raw. The cleartext session
 * is deliberately not named: a second policy instantiates every layer twice (the note's 6), and
 * TestSessionBrowserProfile.h says how the cleartext refusal is asserted without it
 *
 * SIZE, WITH THE REASON RECORDED, as src/utests/AGENTS.md asks: 51.2 MB clang debug (a64),
 * 53,637,848 bytes with its 26 cases, at L7-F. It is over the 40 MB target from its first case, as
 * the note's 6 says, because a translation unit which names the TLS session is 30.09 MB clang debug
 * (a64) before any case, and the two TLS peers and the profile path come on top. By the measured
 * 1.15 to 1.25 over a64 clang debug that is about 58.8 to 63.9 MB on win-x86-*-debug (inferred,
 * not measured) - above the note's 50 to 59 MB estimate, and under the 75 MB ceiling. Every case
 * that connects needs the session and a peer, and the pure ones cost next to nothing, so a split
 * would pay the session twice. The Windows round measures it
 *
 * CLOSED TO NEW SLICES: it is over the 40 MB target from its first case. A slice whose cases need
 * the TLS session and a peer opens a numbered sibling, as L7-G's row in the L7 plan says
 * (notes/plans/http2-l7-execution-plan.md)
 *
 * Sockets: loopback, ephemeral ports, so these cases do not take the machine global test lock.
 *
 * OpenSSL: a case which applies a browser profile needs 3.5 to build its context, and on a build
 * below it fails by design, as notes/plans/issues/openssl-1x-flavor-deferral.md records;
 * ClientSessionTls_BrowserProfileAnswersAsTheBuildSupportsTests is the case which answers either
 * way. The 1.1.1w flavor is deferred, not tested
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
 * Test headers - appended at the end. TestSessionProfileHelpers.h is the module's shared helpers
 * and comes first: the headers after it use them
 */

#include "TestSessionProfileHelpers.h"
#include "TestSessionProfileRegistry.h"
#include "TestSessionHeaderValues.h"
#include "TestSessionBrowserProfile.h"
#include "TestSessionProfileWire.h"
#include "TestSessionHeaderWire.h"
#include "TestSessionFetchSite.h"
