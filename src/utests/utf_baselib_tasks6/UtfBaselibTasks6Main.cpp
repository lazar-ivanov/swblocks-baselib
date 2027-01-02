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

#define UTF_TEST_MODULE utf_baselib_tasks6
#include <utests/baselib/UtfMain.h>

/*
 * A numbered sibling of utf_baselib_tasks - see src/utests/AGENTS.md for the numbering scheme. Created by
 * CS-54b of notes/plans/http2-branch-review-implementation-plan.md
 *
 * WHY THIS MODULE EXISTS. Its cases are those of utf_baselib_tasks5, which would be at the 40 MB target with them
 *
 * WHAT THIS MODULE PAYS FOR: the execution queue, the observables, the executor and the pinger, without any stream
 * policy: 30 MB clang debug (a64) with its first cases
 *
 * No socket, no port and no machine global test lock are needed
 *
 * APPEND CONVENTION - a change-set adds its own Test<Feature>.h files in THIS directory and appends their #include
 * lines at the END of the include block below, never reordering or editing another change-set's; and it appends a
 * notes.txt recipe per case it adds
 */

/*
 * Test headers - appended at the end
 */

#include "TestOwnFailure.h"
#include "TestObservableFailures.h"
#include "TestLostFailures.h"
#include "TestCancelEndsTheProcess.h"
#include "TestProcessPingerFailures.h"
