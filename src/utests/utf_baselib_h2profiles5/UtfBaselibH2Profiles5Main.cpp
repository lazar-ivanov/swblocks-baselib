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

#define UTF_TEST_MODULE utf_baselib_h2profiles5
#include <utests/baselib/UtfMain.h>

/*
 * A numbered sibling of utf_baselib_h2profiles - see src/utests/AGENTS.md for the numbering scheme.
 * Created by L7-G, the fidelity report (notes/plans/issues/l7-g-fidelity-report-design.md 3.3 to 3.7
 * and 6), for its cases: the report on each response of a session with a browser profile, built
 * from what the connection sent, and observed against what a loopback wire peer received. L7-H
 * adds the vectors (notes/plans/issues/l7-h-vectors-and-refresh-design.md 3.1 to 3.3 and 6): what
 * each built-in profile sends, held to the committed files in data/, which the .gitattributes
 * beside this file keeps from line-end conversion
 *
 * WHAT THIS MODULE PAYS FOR. The TLS session, ClientSessionT over the stranded TLS policy, with
 * both of its drivers; a browser profile's TLS context; the profile loader; the report with both of
 * its readers, the ClientHello parser and L7-D's HTTP/2 fingerprint; and utests/baselib/TlsWirePeer.h's
 * wire peer, shared with utf_baselib_h2profiles2 and 4. It is over the 40 MB target from its first
 * case, with the reason recorded here as src/utests/AGENTS.md asks: a translation unit which names
 * the TLS session is 30.09 MB clang debug (a64) before any case (utf_baselib_h2profiles2's measure),
 * and every case here but one needs the session and the peer, so no split could make it smaller.
 * Its sizes are the L7-G and L7-H notes' As built
 *
 * Sockets: loopback, ephemeral ports, so these cases do not take the machine global test lock.
 *
 * Logging: two cases push the global log level and a line logger of their own, to read the
 * report's debug line; each restores both before it ends
 *
 * OpenSSL: sixteen of the eighteen cases apply a browser profile, whose context needs 3.5, so on a
 * build below it those fail by design, as notes/plans/issues/openssl-1x-flavor-deferral.md records,
 * and the other two pass there. The 1.1.1w flavor is deferred, not tested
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

#include "TestFidelityReport.h"
#include "TestProfileVectors.h"
