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

#define UTF_TEST_MODULE utf_baselib_io
#include <utests/baselib/UtfMain.h>

/*
 * This module takes no further case. It has 53.7 MB at clang debug (a64), which is about 72.5 MB on
 * win-x86-ccl16-debug, where an object over 75 MB fails the build. It has been the largest one of the suite there - see
 * notes/plans/issues/windows-matrix-2026-09-21-module-sizes-record.md
 */

#include "TestIO.h"
