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

#define UTF_TEST_MODULE utf_baselib_apps3
#include <utests/baselib/UtfMain.h>

/*
 * A numbered sibling of utf_baselib_apps - see src/utests/AGENTS.md for the numbering scheme.
 * Created by S8.2, the bl-tool command over the HTTP client (notes/plans/issues/l8-s8-2-bl-tool-command-design.md
 * 6): 'httpclient request' over TLS, run against the h2 peer and the HTTP/1.1 peer over TLS. Its cases over
 * cleartext, and those which need no peer, are utf_baselib_apps4's: split by transport, so that each module makes
 * one session
 *
 * WHY THIS MODULE EXISTS, and it is the size policy: the client doubles whatever translation unit includes it (the
 * note's 2.3), so the command lives in a header the tree of utf_baselib_apps never includes, and its tests here. One
 * module with both transports measured 60.93 MiB at a64 clang debug, about 70 to 76 MiB on win-x86-*-debug, past
 * the 63.5 MiB line (the note's 6)
 *
 * Sockets: loopback; every peer listens on an ephemeral port
 *
 * The module is devenv7+ only: the stranded policies #error on a Boost older than 1.72, and the devenv7_only
 * marker next to this file is what keeps it out of the build on devenv2-6 (projects/make/common.mk)
 *
 * APPEND CONVENTION - a change-set adds its own Test<Feature>.h files in THIS directory and appends their #include
 * lines at the END of the include block below, never reordering or editing another change-set's; and it appends a
 * notes.txt recipe per case it adds
 *
 * BUT THIS MODULE TAKES NO NEW CASE until the Windows section measures it: its x86 estimate, about 61.8 to 67.2 MiB,
 * straddles the 63.5 MiB line (the note's 6, T12). A case over cleartext or with no peer belongs in
 * utf_baselib_apps4
 */

/*
 * Test headers - appended at the end
 */

#include "TestHttpClientCommandTls.h"
