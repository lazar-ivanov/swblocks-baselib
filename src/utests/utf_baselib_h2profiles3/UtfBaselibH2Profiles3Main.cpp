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

#define UTF_TEST_MODULE utf_baselib_h2profiles3
#include <utests/baselib/UtfMain.h>

/*
 * A numbered sibling of utf_baselib_h2profiles - see src/utests/AGENTS.md for the numbering scheme.
 * Created by L7-E (notes/plans/issues/l7-e-builtin-profiles-design.md 3.8 and 6), the module the L7
 * plan reserved for the source data and the vectors: the built-in browser profiles' sources, stored
 * in data/ byte for byte with the MIT notices of lexiforest/curl-impersonate and of the original
 * lwthiker/curl-impersonate, their PROVENANCE, and a README.md telling where they came from; and the
 * match check which holds each built-in profile to them. The rules which every header profile is held to
 * have their cases here as well (CS-34 of notes/plans/http2-full-review-implementation-plan.md)
 *
 * data/ is written by scripts/impersonation/builtin_profiles.py's import, never by hand, and the
 * .gitattributes beside this file keeps any checkout from converting its line ends. The same script
 * generates httpclient/impersonation/BuiltinProfileDocuments.h from it; the match check here is a
 * second derivation from the same files, independent of the script's, so that the two must agree
 *
 * WHAT THIS MODULE PAYS FOR: the browser profile loader, BrowserProfiles.h, which brings the HTTP/2
 * engine with it for the rules which it asks of its result, and a reader of the stored sources. It names
 * no client session, driver or TLS context, so it stays near the ~21 MB floor
 *
 * OpenSSL: the loader makes no OpenSSL call and the cases here apply no profile, so they run on every
 * flavor the module builds on
 *
 * The module is devenv7+ only, as utf_baselib_h2profiles is: the devenv7_only marker next to this
 * file is what keeps it out of the build on devenv2-6 (projects/make/common.mk)
 *
 * APPEND CONVENTION - a change-set adds its own Test<Feature>.h files in THIS directory and appends
 * their #include lines at the END of the include block below, never reordering or editing another
 * change-set's; and it appends a notes.txt recipe per case it adds, since notes.txt declares
 * itself a complete index
 */

#include <baselib/httpclient/PreCompiled.h>

/*
 * Test headers - appended at the end
 */

#include "TestBuiltinProfileSources.h"
#include "TestHeaderProfileRules.h"
#include "TestChromiumHeaderOrder.h"
