# @file StageRuntime.cmake
# @brief Download, verify and unpack the base runtime, then install the protected wheels offline.
# @details Script mode; BaseRuntime.cmake passes every value. The runtime folder is rebuilt from
# the archive each time, so it never carries packages from an earlier build. The protected wheels
# are also copied to wheels/ beside python/, the folder environments install from offline. pip runs isolated
# (-I) with no index. The build fails when the openswmm wheel names a different engine ABI tag
# than the SDK manifest.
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
_fetch("${NUMPY_URL}" "${NUMPY_SHA256}" _numpy)
_fetch("${RUFF_URL}" "${RUFF_SHA256}" _ruff)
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
execute_process(COMMAND "${_python}" -I -m pip install --no-index --no-cache-dir
        --disable-pip-version-check --no-warn-script-location "${_numpy}" "${_ruff}"
        ${_language_server} "${OPENSWMM_WHEEL}"
    RESULT_VARIABLE _pip OUTPUT_FILE "${LOG_DIR}/runtime-pip.log"
    ERROR_FILE "${LOG_DIR}/runtime-pip.log")
if(NOT _pip EQUAL 0)
    message(FATAL_ERROR "Installing the protected wheels failed; see ${LOG_DIR}/runtime-pip.log")
endif()
file(REMOVE_RECURSE "${RUNTIME_DIR}/wheels")
file(COPY "${_numpy}" "${_ruff}" ${_language_server} "${OPENSWMM_WHEEL}"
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
file(WRITE "${STAMP}" "${RUNTIME_URL}\n${NUMPY_URL}\n${RUFF_URL}\n${LANGUAGE_SERVER_WHEELS}\n"
    "${OPENSWMM_WHEEL}\n${_wheel_tag}\n")
message(STATUS "Base runtime staged in ${RUNTIME_DIR}/python (engine ABI ${_wheel_tag})")
