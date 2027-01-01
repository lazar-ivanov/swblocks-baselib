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

#define UTF_TEST_MODULE utf_baselib_httpclient16
#include <utests/baselib/UtfMain.h>

/*
 * A numbered sibling of utf_baselib_httpclient - see src/utests/AGENTS.md for the numbering scheme.
 * The HTTP/1.1 driver over cleartext and over TLS, and its codec: what
 * notes/plans/http2-full-review-implementation-plan.md adds to them from CS-32 on. utf_baselib_httpclient12,
 * which has the driver's other cases over TLS, is at its size target
 *
 * WHAT THIS MODULE PAYS FOR. The driver over both transports, their establishers and the peers of the test
 * library: 38.2 MB clang debug (a64) with its first nine cases. Not the request task, the session, the pool or
 * the HTTP/2 driver: the cases speak to the driver directly
 *
 * Sockets: loopback, ephemeral ports, so these cases do not take the machine global test lock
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

#include "TestHttp1CodecStatusLine.h"
#include "TestHttp1DriverRequestEndings.h"
#include "TestHttp1DriverFailureCauses.h"
