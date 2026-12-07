# @file StageRuntime.cmake
# @brief Download, verify and unpack the base runtime, then install the protected wheels offline.
# @details Script mode; BaseRuntime.cmake passes every value. The runtime folder is rebuilt from
# the archive each time, so it never carries packages from an earlier build. The protected wheels
# are also copied to wheels/ beside python/, the folder environments install from offline. pip runs isolated
# (-I) with no index. The build fails when the openswmm wheel names a different engine ABI tag
# than the SDK manifest. PySide6 and shiboken6 are installed into the base but not copied to
# wheels/, so no environment can install the full wheel; their own Qt and every module but
# QtCore, QtGui and QtWidgets are removed, and on macOS the build fails if what is kept links
# another Qt framework. debugpy loses pydevd's attach-by-pid helpers and compiled modules, so its
# install is pure Python. On macOS and Linux the openswmm wheel is first copied without the build
# machine's library paths (strip_wheel_rpaths.py, in WORK_DIR; on Linux with PATCHELF); the base
# and wheels/ get that copy. On Linux the runtime's own ELF files lose theirs first. Last,
# write_notices.py writes licenses/ beside python/: the license texts of the runtime and of every
# package in it, with THIRD_PARTY_NOTICES.txt. CPython's texts come from the same build's full
# archive, of which only python/PYTHON.json and python/licenses are unpacked.
# @author Caleb Buahin <caleb.buahin@gmail.com>
# @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
# SPDX-License-Identifier: GPL-3.0-or-later

file(MAKE_DIRECTORY "${DOWNLOAD_DIR}" "${LOG_DIR}")
function(_fetch url sha256 out)
    string(REGEX REPLACE "^.*/" "" _name "${url}")
    string(REPLACE "%2B" "+" _name "${_name}")
    set(_file "${DOWNLOAD_DIR}/${_name}")
    # An existing file with the expected hash is not downloaded again.
    file(DOWNLOAD "${url}" "${_file}" EXPECTED_HASH SHA256=${sha256} STATUS _status TLS_VERIFY ON)
    list(GET _status 0 _code)
    if(NOT _code EQUAL 0)
        message(FATAL_ERROR "Download of ${url} failed: ${_status}")
    endif()
    set(${out} "${_file}" PARENT_SCOPE)
endfunction()
_fetch("${RUNTIME_URL}" "${RUNTIME_SHA256}" _archive)
_fetch("${LICENSES_URL}" "${LICENSES_SHA256}" _full_archive)
_fetch("${NUMPY_URL}" "${NUMPY_SHA256}" _numpy)
_fetch("${RUFF_URL}" "${RUFF_SHA256}" _ruff)
_fetch("${DEBUGPY_URL}" "${DEBUGPY_SHA256}" _debugpy)
_fetch("${PYSIDE6_URL}" "${PYSIDE6_SHA256}" _pyside6)
_fetch("${SHIBOKEN6_URL}" "${SHIBOKEN6_SHA256}" _shiboken6)
# LANGUAGE_SERVER_WHEELS: URL|SHA-256|URL|SHA-256|...
string(REPLACE "|" ";" _pairs "${LANGUAGE_SERVER_WHEELS}")
set(_language_server)
while(_pairs)
    list(POP_FRONT _pairs _url _sha256)
    _fetch("${_url}" "${_sha256}" _file)
    list(APPEND _language_server "${_file}")
endwhile()

file(REMOVE_RECURSE "${RUNTIME_DIR}/python")
file(MAKE_DIRECTORY "${RUNTIME_DIR}")
# The archive holds one top-level folder, python/.
file(ARCHIVE_EXTRACT INPUT "${_archive}" DESTINATION "${RUNTIME_DIR}")
set(_python "${RUNTIME_DIR}/python/${PYTHON_RELATIVE}")
if(NOT EXISTS "${_python}")
    message(FATAL_ERROR "The runtime archive has no ${PYTHON_RELATIVE}")
endif()
# On Linux python-build-standalone's Tcl/Tk libraries lose its build's /tools/deps/lib RUNPATH.
if(PATCHELF)
    execute_process(COMMAND "${_python}" -I "${CMAKE_CURRENT_LIST_DIR}/strip_wheel_rpaths.py"
            --folder "${RUNTIME_DIR}/python" "${PATCHELF}"
        RESULT_VARIABLE _strip OUTPUT_FILE "${LOG_DIR}/strip-runtime-rpaths.log"
        ERROR_FILE "${LOG_DIR}/strip-runtime-rpaths.log")
    if(NOT _strip EQUAL 0)
        message(FATAL_ERROR "Removing the runtime's build-machine RUNPATHs failed; see "
            "${LOG_DIR}/strip-runtime-rpaths.log")
    endif()
endif()
# On macOS and Linux the openswmm wheel's modules lose the build machine's library paths (the
# engine install's lib/, Homebrew's libomp) before the wheel is installed or copied to wheels/.
set(_openswmm "${OPENSWMM_WHEEL}")
if(APPLE OR PATCHELF)
    execute_process(COMMAND "${_python}" -I "${CMAKE_CURRENT_LIST_DIR}/strip_wheel_rpaths.py"
            "${OPENSWMM_WHEEL}" "${WORK_DIR}/wheel" "${WORK_DIR}/rpaths" ${PATCHELF}
        RESULT_VARIABLE _strip OUTPUT_FILE "${LOG_DIR}/strip-wheel-rpaths.log"
        ERROR_FILE "${LOG_DIR}/strip-wheel-rpaths.log")
    if(NOT _strip EQUAL 0)
        message(FATAL_ERROR "Removing the openswmm wheel's build-machine library paths failed; "
            "see ${LOG_DIR}/strip-wheel-rpaths.log")
    endif()
    get_filename_component(_name "${OPENSWMM_WHEEL}" NAME)
    set(_openswmm "${WORK_DIR}/wheel/${_name}")
endif()
execute_process(COMMAND "${_python}" -I -m pip install --no-index --no-cache-dir
        --disable-pip-version-check --no-warn-script-location "${_numpy}" "${_ruff}"
        "${_debugpy}" ${_language_server} "${_openswmm}" "${_pyside6}" "${_shiboken6}"
    RESULT_VARIABLE _pip OUTPUT_FILE "${LOG_DIR}/runtime-pip.log"
    ERROR_FILE "${LOG_DIR}/runtime-pip.log")
if(NOT _pip EQUAL 0)
    message(FATAL_ERROR "Installing the protected wheels failed; see ${LOG_DIR}/runtime-pip.log")
endif()
# PySide6: keep the package core and the QtCore, QtGui and QtWidgets bindings; the rest, and the
# wheel's own Qt, go (PySide6Keep.cmake). SWMMVis's Qt is the one these run on.
include("${CMAKE_CURRENT_LIST_DIR}/PySide6Keep.cmake")
set(_pyside "${RUNTIME_DIR}/python/${SITE_RELATIVE}/PySide6")
file(GLOB _entries RELATIVE "${_pyside}" "${_pyside}/*")
foreach(_entry IN LISTS _entries)
    if(NOT _entry MATCHES "${SWMMVIS_PYSIDE6_KEEP}")
        file(REMOVE_RECURSE "${_pyside}/${_entry}")
    endif()
endforeach()
file(GLOB _own_qt "${_pyside}/Qt" "${_pyside}/Qt6*")
if(_own_qt)
    message(FATAL_ERROR "PySide6's own Qt is still in ${_pyside}: ${_own_qt}")
endif()
# The wheels' command launchers (pyside6-designer, pyside6-uic, ...; Scripts/ on Windows) start
# the removed tools.
file(GLOB _launchers "${RUNTIME_DIR}/python/bin/pyside6-*" "${RUNTIME_DIR}/python/bin/shiboken6*"
    "${RUNTIME_DIR}/python/Scripts/pyside6-*" "${RUNTIME_DIR}/python/Scripts/shiboken6*")
if(_launchers)
    file(REMOVE ${_launchers})
endif()
if(APPLE)
    file(GLOB _bindings "${_pyside}/*.so" "${_pyside}/*.dylib"
        "${RUNTIME_DIR}/python/${SITE_RELATIVE}/shiboken6/*.so"
        "${RUNTIME_DIR}/python/${SITE_RELATIVE}/shiboken6/*.dylib")
    foreach(_binding IN LISTS _bindings)
        execute_process(COMMAND otool -L "${_binding}" OUTPUT_VARIABLE _links RESULT_VARIABLE _otool)
        if(NOT _otool EQUAL 0)
            message(FATAL_ERROR "otool -L ${_binding} failed")
        endif()
        string(REGEX MATCHALL "@rpath/Qt[A-Za-z0-9]+\\.framework" _frameworks "${_links}")
        foreach(_framework IN LISTS _frameworks)
            if(NOT _framework MATCHES "^@rpath/Qt(Core|Gui|Widgets)\\.framework$")
                message(FATAL_ERROR "${_binding} links ${_framework}, which the kept PySide6 "
                    "modules must not need")
            endif()
        endforeach()
    endforeach()
endif()
# debugpy: the pure wheel also carries pydevd's attach-by-pid injection helpers, prebuilt for three
# platforms (19 MB), and two cp39 Windows modules. The debuggee connects and is never attached by
# pid, and on 3.12+ pydevd runs on sys.monitoring and loads no helper library, so they go; what
# stays is pure Python.
set(_debugpy_site "${RUNTIME_DIR}/python/${SITE_RELATIVE}/debugpy")
file(REMOVE_RECURSE "${_debugpy_site}/_vendored/pydevd/pydevd_attach_to_process")
file(GLOB_RECURSE _stale "${_debugpy_site}/*.pyd")
if(_stale)
    file(REMOVE ${_stale})
endif()
file(REMOVE_RECURSE "${RUNTIME_DIR}/wheels")
file(COPY "${_numpy}" "${_ruff}" "${_debugpy}" ${_language_server} "${_openswmm}"
    DESTINATION "${RUNTIME_DIR}/wheels")
# Read the tag the wheel was compiled against without loading any engine library.
execute_process(COMMAND "${_python}" -I -c
        "import importlib.util,pathlib;s=importlib.util.find_spec('openswmm');p=pathlib.Path(s.submodule_search_locations[0],'_external_engine.py');n={};exec(p.read_text(),n);print(n['ENGINE_ABI_TAG'])"
    RESULT_VARIABLE _read OUTPUT_VARIABLE _wheel_tag ERROR_VARIABLE _read_error
    OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT _read EQUAL 0)
    message(FATAL_ERROR "The openswmm wheel is not an external-engine build: ${_read_error}")
endif()
if(NOT _wheel_tag STREQUAL HOST_ABI_TAG)
    message(FATAL_ERROR "The openswmm wheel was built for engine ABI '${_wheel_tag}'; the SDK "
        "names '${HOST_ABI_TAG}'")
endif()
file(REMOVE_RECURSE "${WORK_DIR}/notices")
file(ARCHIVE_EXTRACT INPUT "${_full_archive}" DESTINATION "${WORK_DIR}/notices"
    PATTERNS "python/PYTHON.json" "python/licenses/*")
execute_process(COMMAND "${_python}" -I "${CMAKE_CURRENT_LIST_DIR}/write_notices.py"
        "${RUNTIME_DIR}" "${SITE_RELATIVE}" "${WORK_DIR}/notices/python"
        "${CMAKE_CURRENT_LIST_DIR}/.."
    RESULT_VARIABLE _notices OUTPUT_FILE "${LOG_DIR}/write-notices.log"
    ERROR_FILE "${LOG_DIR}/write-notices.log")
if(NOT _notices EQUAL 0)
    message(FATAL_ERROR "Writing the runtime's license notices failed; see "
        "${LOG_DIR}/write-notices.log")
endif()
file(WRITE "${STAMP}" "${RUNTIME_URL}\n${LICENSES_URL}\n${NUMPY_URL}\n${RUFF_URL}\n"
    "${DEBUGPY_URL}\n${LANGUAGE_SERVER_WHEELS}\n${OPENSWMM_WHEEL}\n${PYSIDE6_URL}\n${SHIBOKEN6_URL}\n"
    "${_wheel_tag}\n")
message(STATUS "Base runtime staged in ${RUNTIME_DIR}/python (engine ABI ${_wheel_tag})")
