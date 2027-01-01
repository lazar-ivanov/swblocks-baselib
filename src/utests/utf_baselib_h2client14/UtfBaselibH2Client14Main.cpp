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

#define UTF_TEST_MODULE utf_baselib_h2client14
#include <utests/baselib/UtfMain.h>

/*
 * A numbered sibling of utf_baselib_h2client - see src/utests/AGENTS.md for the numbering scheme.
 * Created by S8.1, the compatibility facade, for its cases over TLS (notes/plans/issues/l8-s8-1-
 * compatibility-facade-design.md 7): its TLS types against the peer of design 8.2, which settles h2,
 * each mapped behaviour, the request fields of the note's 3.6, the pooling and the retry. Its cases over
 * cleartext are utf_baselib_h2client15's: split by transport, so that each module instantiates one
 * session only
 *
 * Sockets: loopback only, on ephemeral ports, so no machine global test lock is needed
 *
 * WHY THIS MODULE EXISTS, and it is the size policy. The facade's cases need the TLS session and a
 * loopback peer, about 30 MB of floor, and every existing sibling is between 28 and 42 MB at clang
 * debug, near or past the 40 MB target (the note's 5)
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

#include "TestSimpleHttp2SslTask.h"
