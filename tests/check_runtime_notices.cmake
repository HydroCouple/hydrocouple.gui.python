# @file check_runtime_notices.cmake
# @brief The staged runtime carries the license texts of everything in it.
# @details Script mode: cmake -DRUNTIME_DIR=<plugins/gui/swmmvis_python> -DSITE_RELATIVE=<site>
# -P tests/check_runtime_notices.cmake. RUNTIME_DIR/licenses must hold the plugin's LICENSE and
# NOTICE, the LGPL-3.0 text PySide6 and shiboken6 are used under, and THIRD_PARTY_NOTICES.txt.
# There, every installed package but the plugin's own swmmvis has an entry "== <Name> <Version>",
# CPython and debugpy have one, and every entry names at least one file ("File: <path>") that
# exists. Every pinned runtime links OpenSSL into CPython (_ssl, _hashlib), so its text must be
# named too.
# @author Caleb Buahin <caleb.buahin@gmail.com>
# @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
# SPDX-License-Identifier: GPL-3.0-or-later

# Script mode sets no policies: without this, CMake before 4.0 reads IN_LIST as a plain word.
cmake_minimum_required(VERSION 3.21)

set(_licenses "${RUNTIME_DIR}/licenses")
set(_errors)
foreach(_file LICENSE NOTICE LICENSES/LGPL-3.0-only.txt THIRD_PARTY_NOTICES.txt)
    if(NOT EXISTS "${_licenses}/${_file}")
        list(APPEND _errors "licenses/${_file} is missing")
    endif()
endforeach()

set(_entries)
set(_named)
if(EXISTS "${_licenses}/THIRD_PARTY_NOTICES.txt")
    file(STRINGS "${_licenses}/THIRD_PARTY_NOTICES.txt" _lines)
    set(_entry "")
    set(_files 0)
    # A trailing "==" closes the last entry.
    foreach(_line IN LISTS _lines ITEMS "==")
        if(_line MATCHES "^==")
            if(NOT _entry STREQUAL "" AND _files EQUAL 0)
                list(APPEND _errors "the entry '${_entry}' names no file")
            endif()
            string(REGEX REPLACE "^== ?" "" _entry "${_line}")
            list(APPEND _entries "${_entry}")
            set(_files 0)
        elseif(_line MATCHES "^File: (.+)$")
            math(EXPR _files "${_files} + 1")
            list(APPEND _named "${CMAKE_MATCH_1}")
            if(NOT EXISTS "${_licenses}/${CMAKE_MATCH_1}")
                list(APPEND _errors "the entry '${_entry}' names ${CMAKE_MATCH_1}, which is missing")
            endif()
        endif()
    endforeach()
    list(FILTER _entries EXCLUDE REGEX "^$")
endif()

set(_cpython ${_entries})
list(FILTER _cpython INCLUDE REGEX "^CPython ")
if(EXISTS "${_licenses}/THIRD_PARTY_NOTICES.txt" AND NOT _cpython)
    list(APPEND _errors "THIRD_PARTY_NOTICES.txt has no CPython entry")
endif()
# The debugger's package is in every runtime, so it must be in the notices.
set(_debugpy ${_entries})
list(FILTER _debugpy INCLUDE REGEX "^debugpy ")
if(EXISTS "${_licenses}/THIRD_PARTY_NOTICES.txt" AND NOT _debugpy)
    list(APPEND _errors "THIRD_PARTY_NOTICES.txt has no debugpy entry")
endif()
foreach(_text python/LICENSE.cpython.txt python/LICENSE.openssl-3.txt)
    if(EXISTS "${_licenses}/THIRD_PARTY_NOTICES.txt" AND NOT _text IN_LIST _named)
        list(APPEND _errors "THIRD_PARTY_NOTICES.txt does not name ${_text}")
    endif()
endforeach()

file(GLOB _dists LIST_DIRECTORIES true "${RUNTIME_DIR}/python/${SITE_RELATIVE}/*.dist-info")
set(_listed 0)
foreach(_dist IN LISTS _dists)
    file(STRINGS "${_dist}/METADATA" _name REGEX "^Name: " LIMIT_COUNT 1)
    file(STRINGS "${_dist}/METADATA" _version REGEX "^Version: " LIMIT_COUNT 1)
    string(REGEX REPLACE "^Name: " "" _name "${_name}")
    string(REGEX REPLACE "^Version: " "" _version "${_version}")
    # The plugin's own package: LICENSE and NOTICE.
    if(_name STREQUAL "swmmvis")
        continue()
    endif()
    math(EXPR _listed "${_listed} + 1")
    if(NOT "${_name} ${_version}" IN_LIST _entries)
        list(APPEND _errors "${_name} ${_version} has no entry in THIRD_PARTY_NOTICES.txt")
    endif()
endforeach()
if(_listed EQUAL 0)
    list(APPEND _errors "no installed package in ${RUNTIME_DIR}/python/${SITE_RELATIVE}")
endif()

if(_errors)
    list(LENGTH _errors _count)
    list(JOIN _errors "\n  " _report)
    message(FATAL_ERROR "${_count} problems with the runtime's license notices:\n  ${_report}")
endif()
list(LENGTH _entries _count)
message(STATUS "Runtime notices: ${_count} entries, covering ${_listed} installed packages and "
    "CPython")
