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

#define UTF_TEST_MODULE utf_baselib_h2client8
#include <utests/baselib/UtfMain.h>

/*
 * The HTTP/2 REQUEST BOUNDARY, read from the wire - what one ClientRequest becomes once the
 * driver has normalized it and a real http2::Session has encoded it. Astra's second review, D6 and
 * D7 (notes/plans/issues/astra-second-review-decisions.md section 3). And one case from the other
 * direction: the block a DATA frame is delivered in
 *
 * WHY THERE IS AN EIGHTH MODULE, and it is the size policy rather than a preference. The first case
 * at this boundary, H2Driver_RequestHeadersAreNormalizedTests, lives in utf_baselib_h2client2,
 * at or over the 40 MB target, and must not grow. The request cases here need no peer and no
 * socket: toSessionRequest( ) is static and pure, and the header block a client session produces
 * for its result is decoded in memory. A numbered sibling needs no makefile change;
 * src/utests/AGENTS.md has the checklist
 *
 * TWO CASES HERE RUN A DRIVER, AND THEY ARE MOST OF WHAT THIS MODULE WEIGHS. The block the driver
 * makes on its strand and hands to a sink is what H2Driver_DataBlockIsSizedToItsPayloadTests and
 * H2Driver_PooledDataBlockIsUsedOrReplacedTests are about, so they need a real cleartext driver
 * and a RawFrameScriptPeer to put DATA frames on the wire. Every module which already carried that
 * driver was at or near the target: utf_baselib_h2client2, where the cases would naturally go, and
 * utf_baselib_h2client6, its teardown sibling, at 35.07 MB a64 clang debug with its room kept for
 * the owed teardown cases. This module was comfortably under, at 23.05 MB. The first case cost it
 * 12.24 MB and the second, which shares its driver, 0.16 MB: it measured 35.45 MB (10^6 bytes) a64
 * clang debug with both, which puts it near the target too. After CS-13 it is 35,355,472 B,
 * 33.72 MiB, and about 38.8 to 42.1 MiB on win-x86-*-debug by the L7 plan's 1.15 to 1.25
 * (inferred). So a further case which needs more than the module already instantiates goes to a
 * numbered sibling. CS-13's pure case at the request boundary needs nothing more, and cost
 * 43,392 B here (taken by the maintainer on 2026-12-22)
 *
 * Sockets: those two cases use loopback and ephemeral ports, so they do not take the machine
 * global test lock
 *
 * The module is devenv7+ only: the devenv7_only marker next to this file is what keeps it out of
 * the build on devenv2-6 (projects/make/common.mk). Headers never test BL_DEVENV_VERSION; they
 * guard on the capability they need - BOOST_VERSION, OPENSSL_VERSION_NUMBER - with a clear #error
 *
 * APPEND CONVENTION - read this before adding to this file
 * (notes/plans/http2-implementation-plan.md section 0)
 *
 *   A slice adds its own Test<Feature>.h in THIS directory and appends EXACTLY ONE #include line
 *   at the END of the include block below. It does not reorder, edit or remove another slice's
 *   line, and it does not include a test header from another module's directory
 *   (src/utests/AGENTS.md). Different slices then append different lines, so two lanes landing at
 *   once is a trivial merge rather than a conflict
 *
 *   Sibling files a slice may also add here: a notes.txt line carrying its --run_test= recipe,
 *   and a data/ file if it needs one - data/ is never shared between modules
 */

#include <baselib/http2/PreCompiled.h>
#include <baselib/httpclient/PreCompiled.h>

/*
 * Test headers - one appended line per slice, at the end
 */

#include "TestHttp2RequestBoundary.h"
#include "TestHttp2DataBlockCapacity.h"
#include "TestHttp2RequestFields.h"
