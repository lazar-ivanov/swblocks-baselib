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

#define UTF_TEST_MODULE utf_baselib_h2core2
#include <utests/baselib/UtfMain.h>

/*
 * A numbered sibling of utf_baselib_h2core - see src/utests/AGENTS.md for the numbering scheme.
 * Created by change-set L7-D of the HTTP/2 client's layer L7, browser impersonation, for the cases
 * of http2/Fingerprint.h: the HTTP/2 fingerprint of the frames a session produced
 * (notes/plans/http2-l7-execution-plan.md 4.2; notes/plans/http2-design.md 6.4 and 6.6)
 *
 * None of these cases touches a socket, so the module runs in parallel with everything else
 *
 * WHY THIS MODULE EXISTS, and it is the size policy. The fingerprint's cases need the protocol
 * core and a Session, which utf_baselib_h2core compiles already, but that module is past the
 * 40 MB target - 44.6 MB (46,771,144 bytes) at a64 gcc debug - and takes no further cases
 *
 * WHAT THIS MODULE PAYS FOR, beyond the harness every module compiles (UtfMain.h, which brings
 * OpenSSL and the TLS stream wrapper): the sans-I/O protocol core - the frame codec, HPACK, and
 * the Session engine which several of the cases drive - and the fingerprint over it. No socket, no
 * driver and no OpenSSL code of its own
 *
 * SIZE, WITH THE REASON RECORDED, as src/utests/AGENTS.md asks: 24.5 MB clang debug (a64) with its
 * thirty-six cases at CS-26 of the full review of 2026-12-27, nine of them that change-set's
 * (twenty-seven were 23.8 MB, 24,950,680 bytes, at CS-12, twenty-one 24,649,768 with the shared
 * raiser, and nineteen 24,529,640 at 9af9dd4). Its x86 size is the Windows section's to measure:
 * 28.2 to 30.6 MB by the measured 1.15 to 1.25, inferred, not measured. Under the 40 MB target: room
 * for more cases
 *
 * The module is devenv7+ only, as utf_baselib_h2core is: the devenv7_only marker next to this
 * file is what keeps it out of the build on devenv2-6 (projects/make/common.mk). Headers never
 * test BL_DEVENV_VERSION; they guard on the capability they need - BOOST_VERSION,
 * OPENSSL_VERSION_NUMBER - with a clear #error
 *
 * APPEND CONVENTION - a change-set adds its own Test<Feature>.h files in THIS directory and appends
 * their #include lines at the END of the include block below, never reordering or editing another
 * change-set's; and it appends a notes.txt recipe per case it adds, since notes.txt declares
 * itself a complete index
 */

#include <baselib/http2/PreCompiled.h>

/*
 * Test headers - appended at the end
 */

#include "TestHttp2Fingerprint.h"
#include "TestHpackBlockBounds.h"
#include "TestHttp2ErrorRaisers.h"
#include "TestHttp2ProfileStreamIds.h"
#include "TestSessionEngineRules.h"
#include "TestSessionCloseReasons.h"
#include "TestHttp2ClientProfileRules.h"
#include "TestSessionRequestShape.h"
