# @file check_runtime_rpaths.cmake
# @brief No Mach-O or ELF file of the staged runtime, or of the openswmm wheel environments
# install, carries a library search path of the machine that built it (macOS and Linux).
# @details Script mode: cmake -DRUNTIME_DIR=<plugins/gui/swmmvis_python> -DWORK_DIR=<folder>
# [-DREADELF=<readelf>] -P tests/check_runtime_rpaths.cmake. Every Mach-O and ELF file under
# RUNTIME_DIR, and in the openswmm wheel of RUNTIME_DIR/wheels (unpacked into WORK_DIR), is read:
# Mach-O files with otool -l, ELF files with READELF -d. An absolute LC_RPATH, such as the engine
# install's lib/ or Homebrew's libomp, fails the check: only @loader_path and @executable_path
# paths may ship. So does an ELF RUNPATH or RPATH entry that does not start with $ORIGIN, such as
# the engine install's lib/ on the CI machine. A runtime with neither kind of file fails too.
# @author Caleb Buahin <caleb.buahin@gmail.com>
# @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
# SPDX-License-Identifier: GPL-3.0-or-later

file(GLOB _wheels "${RUNTIME_DIR}/wheels/openswmm-*.whl")
list(LENGTH _wheels _wheel_count)
if(NOT _wheel_count EQUAL 1)
    message(FATAL_ERROR "Expected one openswmm wheel in ${RUNTIME_DIR}/wheels, found ${_wheel_count}")
endif()
get_filename_component(_wheel_name "${_wheels}" NAME)
file(REMOVE_RECURSE "${WORK_DIR}")
file(ARCHIVE_EXTRACT INPUT "${_wheels}" DESTINATION "${WORK_DIR}/wheel")

file(GLOB_RECURSE _files LIST_DIRECTORIES false "${RUNTIME_DIR}/*" "${WORK_DIR}/wheel/*")
list(FILTER _files EXCLUDE REGEX "(/__pycache__/|\\.(py|pyi|pyc|txt|json|h|whl)$)")
set(_checked 0)
set(_errors)
foreach(_file IN LISTS _files)
    if(IS_SYMLINK "${_file}")
        continue()
    endif()
    file(READ "${_file}" _magic LIMIT 4 HEX)
    string(REPLACE "${WORK_DIR}/wheel/" "${_wheel_name}!/" _name "${_file}")
    string(REPLACE "${RUNTIME_DIR}/" "" _name "${_name}")
    if(_magic STREQUAL "7f454c46")
        math(EXPR _checked "${_checked} + 1")
        if(NOT READELF)
            list(APPEND _errors "${_name} is an ELF file: pass -DREADELF=<readelf>")
            continue()
        endif()
        execute_process(COMMAND "${READELF}" -d "${_file}" OUTPUT_VARIABLE _dynamic
            RESULT_VARIABLE _readelf)
        if(NOT _readelf EQUAL 0)
            list(APPEND _errors "${READELF} -d failed on ${_file}")
            continue()
        endif()
        string(REGEX MATCHALL "\\((RUNPATH|RPATH)\\)[^\n]*\\[[^]\n]*\\]" _rpaths "${_dynamic}")
        foreach(_rpath IN LISTS _rpaths)
            string(REGEX REPLACE "^.*\\[(.*)\\]$" "\\1" _entries "${_rpath}")
            string(REPLACE ":" ";" _entries "${_entries}")
            foreach(_entry IN LISTS _entries)
                if(NOT _entry MATCHES "^\\$(ORIGIN|{ORIGIN})")
                    list(APPEND _errors "${_name}: ${_entry}")
                endif()
            endforeach()
        endforeach()
        continue()
    endif()
    # 64-bit, 32-bit (either byte order) and universal Mach-O files.
    if(NOT _magic MATCHES "^(cffaedfe|feedfacf|cefaedfe|feedface|cafebabe)$")
        continue()
    endif()
    math(EXPR _checked "${_checked} + 1")
    execute_process(COMMAND otool -l "${_file}" OUTPUT_VARIABLE _commands RESULT_VARIABLE _otool)
    if(NOT _otool EQUAL 0)
        list(APPEND _errors "otool -l failed on ${_file}")
        continue()
    endif()
    string(REGEX MATCHALL "cmd LC_RPATH\n[^\n]*\n[ ]*path [^\n]*" _rpaths "${_commands}")
    foreach(_rpath IN LISTS _rpaths)
        string(REGEX REPLACE ".*path (.*) \\(offset [0-9]+\\)$" "\\1" _path "${_rpath}")
        if(_path MATCHES "^/")
            list(APPEND _errors "${_name}: ${_path}")
        endif()
    endforeach()
endforeach()

if(_checked EQUAL 0)
    list(APPEND _errors "no Mach-O or ELF file in ${RUNTIME_DIR} or the openswmm wheel")
endif()
if(_errors)
    list(REMOVE_DUPLICATES _errors)
    list(LENGTH _errors _count)
    list(JOIN _errors "\n  " _report)
    message(FATAL_ERROR "${_count} build-machine library paths in ${_checked} Mach-O and ELF "
        "files:\n  ${_report}")
endif()
message(STATUS "No build-machine library path in ${_checked} Mach-O and ELF files of the runtime "
    "and the openswmm wheel")
