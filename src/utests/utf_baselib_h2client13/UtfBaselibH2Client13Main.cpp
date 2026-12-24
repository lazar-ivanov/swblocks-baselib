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

#define UTF_TEST_MODULE utf_baselib_h2client13
#include <utests/baselib/UtfMain.h>

/*
 * A numbered sibling of utf_baselib_h2client - see src/utests/AGENTS.md for the numbering scheme.
 * Created by change-set CS-16, L7-G's core change-set, for its cases: what a connection captures of
 * its own opening, and how it publishes that record (notes/plans/issues/l7-g-fidelity-report-design.md,
 * 3.2 and 6)
 *
 * Sockets: loopback only, on ephemeral ports, so no machine global test lock is needed
 *
 * WHY THIS MODULE EXISTS, and it is the size policy. These cases need the HTTP/2 driver over TLS with
 * the connection task under it, the HTTP/1.1 driver it falls back to, and the request task over a
 * driver. The modules which carry that - utf_baselib_h2client, 2 and 11 - are at 36.7 to 38.0 MB,
 * near the 40 MB target, and take no further cases
 *
 * WHAT THIS MODULE PAYS FOR. The HTTP/2 driver over the stranded TLS policy, the HTTP/1.1 driver over
 * the same policy, the request task over a test pool of one connection, and the session's connection
 * factory, whose one case is that it asks for the capture on a shaped key only. The TLS peers are
 * utests/baselib/TlsWirePeer.h, which records a client's ClientHello and frames, and one in this
 * module's test header which drops the first connection so that the client retries
 *
 * SIZE, WITH THE REASON RECORDED, as src/utests/AGENTS.md asks: 42.37 MiB clang debug (a64),
 * 44,426,296 bytes with its ten cases, when CS-16 landed - over the 40 MB target from its first
 * case. Every module which names the TLS session is over 30 MB from its first case (the L7-F note's
 * 6), and these cases need the HTTP/2 driver over TLS, the HTTP/1.1 driver it falls back to, the
 * request task and the session's factory together, since the record is carried from one to the next.
 * By the measured 1.15 to 1.25 over a64 clang debug that is about 48.7 to 53.0 MiB on
 * win-x86-*-debug (inferred, not measured), under the 75 MB ceiling. This module takes no further
 * cases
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

#include "TestConnectionOpening.h"
