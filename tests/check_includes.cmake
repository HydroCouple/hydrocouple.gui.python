# @file check_includes.cmake
# @brief Fail when plugin code includes anything but the SDK, Qt, CPython, engine public C
# headers, the C/C++ standard library, platform loader headers or this repository's own headers.
# @details Run with -DSOURCE_DIR=<repository>. Prints each offending line.
# @author Caleb Buahin <caleb.buahin@gmail.com>
# @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
# SPDX-License-Identifier: GPL-3.0-or-later

file(GLOB_RECURSE _files RELATIVE "${SOURCE_DIR}"
    "${SOURCE_DIR}/src/*.cpp" "${SOURCE_DIR}/src/*.hpp" "${SOURCE_DIR}/src/*.h"
    "${SOURCE_DIR}/tests/*.cpp" "${SOURCE_DIR}/tests/*.hpp" "${SOURCE_DIR}/tests/*.h")
# Test evidence is not code (and is not committed).
list(FILTER _files EXCLUDE REGEX "^tests/verification/")
# Angle-bracket includes that are allowed. Everything else in angle brackets is refused.
set(_allowed
    "^sdk/"                          # installed GUI SDK
    "^Q[A-Za-z]*$" "^Qt[A-Za-z]*/"   # Qt
    "^Python\\.h$"                   # CPython
    "^openswmm_[a-z0-9_]+\\.h$"      # engine public C headers
    "^[a-z_]+$"                      # C++ standard library
    "^(assert|ctype|errno|float|limits|math|stdarg|stddef|stdint|stdio|stdlib|string|time)\\.h$"
    "^mach-o/dyld\\.h$" "^dlfcn\\.h$" "^link\\.h$" "^windows\\.h$" "^psapi\\.h$")
set(_bad "")
set(_count 0)
foreach(_file IN LISTS _files)
    file(STRINGS "${SOURCE_DIR}/${_file}" _lines REGEX "^[ \t]*#[ \t]*include")
    get_filename_component(_dir "${SOURCE_DIR}/${_file}" DIRECTORY)
    foreach(_line IN LISTS _lines)
        math(EXPR _count "${_count} + 1")
        if(_line MATCHES "<([^>]+)>")
            set(_header "${CMAKE_MATCH_1}")
            set(_ok FALSE)
            foreach(_pattern IN LISTS _allowed)
                if(_header MATCHES "${_pattern}")
                    set(_ok TRUE)
                endif()
            endforeach()
        elseif(_line MATCHES "\"([^\"]+)\"")
            # Quoted includes must name a file in this repository (or a generated moc file).
            set(_header "${CMAKE_MATCH_1}")
            set(_ok FALSE)
            if(EXISTS "${_dir}/${_header}" OR EXISTS "${SOURCE_DIR}/src/${_header}" OR
               _header MATCHES "\\.moc$")
                set(_ok TRUE)
            endif()
        else()
            set(_ok FALSE)
        endif()
        if(NOT _ok)
            string(APPEND _bad "  ${_file}: ${_line}\n")
        endif()
    endforeach()
endforeach()
if(_bad)
    message(FATAL_ERROR "Includes outside the SDK, Qt, CPython and engine public headers:\n${_bad}")
endif()
message(STATUS "Checked ${_count} include lines in ${SOURCE_DIR}: SDK, Qt, CPython, engine public, standard and own headers only.")
