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

#define UTF_TEST_MODULE utf_baselib_httpclient15
#include <utests/baselib/UtfMain.h>

/*
 * A numbered sibling of utf_baselib_httpclient - see src/utests/AGENTS.md for the numbering scheme.
 * The request task between a pool and a connection which the case plays: what
 * notes/plans/http2-full-review-implementation-plan.md adds to it from CS-25 on. That module is at its
 * size target, and the stubs which both use are in utests/baselib/HttpClientRequestTaskTestUtils.h
 *
 * WHAT THIS MODULE PAYS FOR. The request task, the session's own task around it and the stubs: 28.4 MB
 * clang debug (a64) with its first three cases, 29.1 MB with ten, and 30.2 MB with 14. No driver and no socket, so
 * these cases do not take the machine global test lock
 *
 * The module is devenv7+ only: the devenv7_only marker next to this file is what keeps it out of
 * the build on devenv2-6 (projects/make/common.mk). Headers never test BL_DEVENV_VERSION; they
 * guard on the capability they need - BOOST_VERSION, OPENSSL_VERSION_NUMBER - with a clear #error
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

#include "TestHttpClientRequestTaskWaiting.h"
#include "TestHttpClientRequestTaskSubmit.h"
#include "TestHttpClientRequestTaskTimeout.h"
#include "TestHttpClientRequestTaskLife.h"
#include "TestHttpClientRequestTaskCause.h"
#include "TestOwnFailure.h"
#include "TestHttpClientRequestTaskLimits.h"
#include "TestHttpClientRequestTaskNoResponse.h"
