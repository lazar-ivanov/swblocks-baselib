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

#define UTF_TEST_MODULE utf_baselib_h2profiles4
#include <utests/baselib/UtfMain.h>

/*
 * A numbered sibling of utf_baselib_h2profiles - see src/utests/AGENTS.md for the numbering scheme.
 * Created by L7-E (notes/plans/issues/l7-e-builtin-profiles-design.md 3.9 and 6) for the composing
 * case: each built-in browser profile, loaded, applied to a TLS session and observed at a loopback
 * wire peer, over HTTP/2 and over HTTP/1.1 (L7-F's CP1-2)
 *
 * WHAT THIS MODULE PAYS FOR. The TLS session, ClientSessionT over the stranded TLS policy, with
 * both of its drivers; a browser profile's TLS context, TlsProfileContext::create( ); the profile
 * loader; and utests/baselib/TlsWirePeer.h's wire peer, shared with utf_baselib_h2profiles2. It is
 * over the 40 MB target from its first case, with the reason recorded here as src/utests/AGENTS.md
 * asks: a translation unit which names the TLS session is 30.09 MB clang debug (a64) before any
 * case (utf_baselib_h2profiles2's measure), and every case here needs the session and the peer, so
 * no split could make it smaller. Its sizes are the L7-E note's As built
 *
 * Sockets: loopback, ephemeral ports, so these cases do not take the machine global test lock.
 *
 * OpenSSL: every case applies a browser profile, whose context needs 3.5, so on a build below it
 * every case fails by design, as notes/plans/issues/openssl-1x-flavor-deferral.md records. The
 * 1.1.1w flavor is deferred, not tested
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

#include "TestBuiltinProfileComposition.h"
