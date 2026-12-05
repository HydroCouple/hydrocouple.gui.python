# @file run_app_test.cmake
# @brief Run the real SWMMVis with SWMMVis Automation and its test driver; keep everything.
# @details Each run gets its own folder under EVIDENCE/runs with isolated settings, the
# application log, stdout, stderr and the driver's report.json. SCENARIO selects the driver's
# scenario; MODEL, when given, is copied into the run folder and opened at startup; SCRIPT is the
# script the scenario runs and SCRIPTS the folder of scripts it runs. The test fails unless the application exits 0 and the report says ok.
# @author Caleb Buahin <caleb.buahin@gmail.com>
# @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
# SPDX-License-Identifier: GPL-3.0-or-later

foreach(_required APP PLUGIN_DIR DRIVER_DIR EVIDENCE)
    if(NOT ${_required})
        message(FATAL_ERROR "run_app_test.cmake needs -D${_required}=...")
    endif()
endforeach()
string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef _run_id)
set(_run "${EVIDENCE}/runs/${_run_id}")
file(MAKE_DIRECTORY "${_run}")
file(WRITE "${EVIDENCE}/last-run.txt" "${_run}\n")
if(WIN32)
    set(_separator ";")
else()
    set(_separator ":")
endif()
if(NOT QT_PLATFORM_PLUGINS)
    set(QT_PLATFORM_PLUGINS "$ENV{QT_QPA_PLATFORM_PLUGIN_PATH}")
endif()
file(WRITE "${_run}/settings-scope.json" "{\"defaults\":{\"outDir\":\"${_run}\"},\"figures\":[]}")
if(NOT SCENARIO)
    set(SCENARIO first-use)
endif()
if(NOT TIMEOUT)
    set(TIMEOUT 120)
endif()
set(_timeout ${TIMEOUT})
set(_open "")
if(MODEL)
    file(COPY "${MODEL}" DESTINATION "${_run}")
    get_filename_component(_model_name "${MODEL}" NAME)
    set(_open "SWMMVIS_OPEN_ON_STARTUP=${_run}/${_model_name}")
endif()
# The bundled runtime must not change when Python runs (plan §8: the base is never modified).
function(_snapshot dir out)
    file(GLOB_RECURSE _files LIST_DIRECTORIES false "${dir}/*")
    list(SORT _files)
    set(_lines "")
    foreach(_file IN LISTS _files)
        file(TIMESTAMP "${_file}" _time "%Y-%m-%dT%H:%M:%S" UTC)
        file(SIZE "${_file}" _size)
        string(APPEND _lines "${_size} ${_time} ${_file}\n")
    endforeach()
    set(${out} "${_lines}" PARENT_SCOPE)
endfunction()
if(RUNTIME_DIR)
    _snapshot("${RUNTIME_DIR}" _runtime_before)
    file(WRITE "${_run}/runtime-before.txt" "${_runtime_before}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E env
    "QT_QPA_PLATFORM=offscreen"
    "QT_QPA_PLATFORM_PLUGIN_PATH=${QT_PLATFORM_PLUGINS}"
    "SWMMVIS_GUI_EXTENSION_PATH=${PLUGIN_DIR}${_separator}${DRIVER_DIR}"
    "SWMMVIS_CAPTURE_MANIFEST=${_run}/settings-scope.json"
    "SWMM_LOG_FILE=${_run}/application.log"
    "AUTOMATION_TEST_REPORT=${_run}/report.json"
    "AUTOMATION_TEST_SCENARIO=${SCENARIO}"
    "AUTOMATION_TEST_SCRIPT=${SCRIPT}"
    "AUTOMATION_TEST_SCRIPTS=${SCRIPTS}"
    ${_open}
    "${APP}"
    RESULT_VARIABLE _result TIMEOUT ${_timeout}
    OUTPUT_FILE "${_run}/stdout.log" ERROR_FILE "${_run}/stderr.log")
file(WRITE "${_run}/exit.txt" "${_result}\n")
if(RUNTIME_DIR)
    _snapshot("${RUNTIME_DIR}" _runtime_after)
    file(WRITE "${_run}/runtime-after.txt" "${_runtime_after}")
    if(NOT _runtime_after STREQUAL _runtime_before)
        message(FATAL_ERROR "The run changed the bundled runtime; compare runtime-before.txt and "
            "runtime-after.txt in ${_run}")
    endif()
endif()
set(_report "")
if(EXISTS "${_run}/report.json")
    file(READ "${_run}/report.json" _report)
endif()
if(NOT _result EQUAL 0 OR _report STREQUAL "")
    file(READ "${_run}/stderr.log" _stderr)
    string(LENGTH "${_stderr}" _length)
    if(_length GREATER 6000)
        math(EXPR _start "${_length} - 6000")
        string(SUBSTRING "${_stderr}" ${_start} -1 _stderr)
    endif()
    message(FATAL_ERROR "SWMMVis Automation in-application test failed (${_result}).\n"
        "${_report}\n${_stderr}\nEvidence: ${_run}")
endif()
string(JSON _ok GET "${_report}" ok)
if(NOT _ok)
    message(FATAL_ERROR "The driver's report is not ok.\n${_report}\nEvidence: ${_run}")
endif()
message(STATUS "SWMMVis Automation in-application checks passed. Evidence: ${_run}")
