# @file run_app_test.cmake
# @brief Run the real SWMMVis with SWMMVis Automation and its test driver; keep everything.
# @details Each run gets its own folder under EVIDENCE/runs with isolated settings, the
# application log, stdout, stderr and the driver's report.json. SCENARIO selects the driver's
# scenario; MODEL, when given, is copied into the run folder and opened at startup; SCRIPT is the
# script the scenario runs and SCRIPTS the folder of scripts it runs. The test fails unless the application exits 0 and the report says ok.
# REOPEN, when given, names a file in the run folder (such as the project the first launch saved):
# after the first launch passes, the application starts again in the same run folder with that file
# opened and scenario <SCENARIO>-reopen; its files are prefixed reopen- and its report must say ok.
# The application clears a test run's settings at each start, so the second launch loads the driver
# before the plugin: the driver puts back the plugin's settings the first launch ended with.
# REOPEN2, with REOPEN, starts a third launch the same way (scenario <SCENARIO>-reopen2, files
# prefixed reopen2-), for checks that need a second restart.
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
# Start the application once; prefix names its files in the run folder.
function(_launch prefix scenario open extensions)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env
        "QT_QPA_PLATFORM=offscreen"
        "QT_QPA_PLATFORM_PLUGIN_PATH=${QT_PLATFORM_PLUGINS}"
        "SWMMVIS_GUI_EXTENSION_PATH=${extensions}"
        "SWMMVIS_CAPTURE_MANIFEST=${_run}/settings-scope.json"
        "SWMMVIS_PYTHON_ENVIRONMENTS=${_run}/envs"
        "SWMM_LOG_FILE=${_run}/${prefix}application.log"
        "AUTOMATION_TEST_REPORT=${_run}/${prefix}report.json"
        "AUTOMATION_TEST_SCENARIO=${scenario}"
        "AUTOMATION_TEST_SCRIPT=${SCRIPT}"
        "AUTOMATION_TEST_SCRIPTS=${SCRIPTS}"
        ${open}
        "${APP}"
        RESULT_VARIABLE _result TIMEOUT ${_timeout}
        OUTPUT_FILE "${_run}/${prefix}stdout.log" ERROR_FILE "${_run}/${prefix}stderr.log")
    file(WRITE "${_run}/${prefix}exit.txt" "${_result}\n")
    set(_report "")
    if(EXISTS "${_run}/${prefix}report.json")
        file(READ "${_run}/${prefix}report.json" _report)
    endif()
    if(NOT _result EQUAL 0 OR _report STREQUAL "")
        file(READ "${_run}/${prefix}stderr.log" _stderr)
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
endfunction()
# Check after each launch that the bundled runtime did not change.
function(_check_runtime suffix)
    if(RUNTIME_DIR)
        _snapshot("${RUNTIME_DIR}" _runtime_after)
        file(WRITE "${_run}/runtime-after${suffix}.txt" "${_runtime_after}")
        if(NOT _runtime_after STREQUAL _runtime_before)
            message(FATAL_ERROR "The run changed the bundled runtime; compare runtime-before.txt and "
                "runtime-after${suffix}.txt in ${_run}")
        endif()
    endif()
endfunction()
_launch("" "${SCENARIO}" "${_open}" "${PLUGIN_DIR}${_separator}${DRIVER_DIR}")
_check_runtime("")
if(REOPEN)
    _launch("reopen-" "${SCENARIO}-reopen" "SWMMVIS_OPEN_ON_STARTUP=${_run}/${REOPEN}"
        "${DRIVER_DIR}${_separator}${PLUGIN_DIR}")
    _check_runtime("-reopen")
endif()
# A third launch, after the reopen, for checks that need a second restart.
if(REOPEN AND REOPEN2)
    _launch("reopen2-" "${SCENARIO}-reopen2" "SWMMVIS_OPEN_ON_STARTUP=${_run}/${REOPEN2}"
        "${DRIVER_DIR}${_separator}${PLUGIN_DIR}")
    _check_runtime("-reopen2")
endif()
message(STATUS "SWMMVis Automation in-application checks passed. Evidence: ${_run}")
