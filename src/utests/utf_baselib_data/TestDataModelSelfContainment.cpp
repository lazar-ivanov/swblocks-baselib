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

/*
 * This is a second translation unit of the utf_baselib_data module - projects/make/common.mk
 * picks it up automatically through the wildcard over every .cpp in this directory - and it
 * exists for one reason which a Test*.h header included from UtfBaselibDataMain.cpp could not
 * serve: SELF-CONTAINMENT OF THE DATA MODEL HEADERS. UtfBaselibDataMain.cpp includes
 * <utests/baselib/UtfMain.h> first, and core/Utils.h with it, so a data model included after it
 * cannot fail on an include of its own that is missing. Here a data model comes first and
 * <utests/baselib/Utf.h> comes last, on the pattern of utf_baselib/TestPublicHeaderInstantiation.cpp
 *
 * WHAT IT GUARDS. The property macros of data/DataModelObjectDefs.h name bl::utils::lexical_cast,
 * which core/Utils.h declares, and the header did not include core/Utils.h until CS-11: a
 * translation unit which included a data model first failed to compile at the first property
 * that expands BL_DM_DECLARE_SIMPLE_VECTOR_PROPERTY - data/models/ServicesConfig.h:49. The name
 * is qualified and not dependent, so a compiler with two-phase name lookup - gcc, and clang
 * outside Windows - looks it up where the macro expands, and the compile fails without anything
 * being instantiated, which is why this file needs no test case. cl.exe without /permissive-,
 * and clang-cl below C++20, parse a template's member bodies only when one is instantiated, and
 * nothing here instantiates one: on Windows this file guards nothing, and the Linux builds carry
 * the check
 *
 * ORDER IS LOAD BEARING. Do not move <utests/baselib/Utf.h> up and do not add any other include
 * above the data model - either silently disarms the check. Only the first header below is
 * compiled with nothing in scope; proving another data model standalone needs a translation unit
 * of its own
 *
 * ServicesConfig.h is the data model this guards because it is built wherever this module is,
 * which is every devenv, and it expands the macro which names lexical_cast
 */

#include <baselib/data/models/ServicesConfig.h>

#include <utests/baselib/Utf.h>
