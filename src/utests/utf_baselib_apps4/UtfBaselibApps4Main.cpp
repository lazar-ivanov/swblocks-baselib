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

#define UTF_TEST_MODULE utf_baselib_apps4
#include <utests/baselib/UtfMain.h>

/*
 * A numbered sibling of utf_baselib_apps - see src/utests/AGENTS.md for the numbering scheme.
 * Created by S8.2, the bl-tool command over the HTTP client (notes/plans/issues/l8-s8-2-bl-tool-command-design.md
 * 6): 'httpclient request' over cleartext, run against the HTTP/1.1 scripted peer and the h2 peer by prior
 * knowledge; and its cases which need no peer - the refusals, the status rule's failure, the URL, the ALPN list and
 * the tree. Its cases over TLS are utf_baselib_apps3's: split by transport, so that each module makes one session
 *
 * WHY THIS MODULE EXISTS, and it is the size policy: see utf_baselib_apps3's main
 *
 * Sockets: loopback; every peer listens on an ephemeral port
 *
 * The module is devenv7+ only: the stranded policies #error on a Boost older than 1.72, and the devenv7_only
 * marker next to this file is what keeps it out of the build on devenv2-6 (projects/make/common.mk)
 *
 * APPEND CONVENTION - a change-set adds its own Test<Feature>.h files in THIS directory and appends their #include
 * lines at the END of the include block below, never reordering or editing another change-set's; and it appends a
 * notes.txt recipe per case it adds
 */

/*
 * Test headers - appended at the end
 */

#include "TestHttpClientCommandTcp.h"
