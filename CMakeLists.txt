# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
# SWMMVis Automation: an SDK-only SWMMVis plugin that embeds a bundled CPython.
cmake_minimum_required(VERSION 3.21)
project(SwmmvisAutomation VERSION 0.1.0 LANGUAGES C CXX)
if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build configuration" FORCE)
endif()
# In a SWMMVis source build (cmake/FetchSwmmvisAutomation.cmake there), the build's own SDK;
# otherwise the installed package, with its compatibility checks.
if(TARGET OpenSWMMVis::Sdk)
    if(NOT COMMAND openswmmvis_add_extension OR NOT EXISTS "${OpenSWMMVisSdk_MANIFEST}")
        message(FATAL_ERROR "The parent SDK must provide openswmmvis_add_extension and "
            "OpenSWMMVisSdk_MANIFEST")
    endif()
    file(READ "${OpenSWMMVisSdk_MANIFEST}" _swmmvis_sdk_manifest)
    string(JSON _swmmvis_sdk_api GET "${_swmmvis_sdk_manifest}" sdkApiVersion)
    if(_swmmvis_sdk_api VERSION_LESS "1.13" OR NOT _swmmvis_sdk_api VERSION_LESS "2.0")
        message(FATAL_ERROR "SWMMVis Automation needs GUI SDK 1.13 or a later 1.x API; the parent "
            "has ${_swmmvis_sdk_api}")
    endif()
else()
    find_package(OpenSWMMVisSdk 1.13 CONFIG REQUIRED)
endif()
find_package(Qt6 REQUIRED COMPONENTS Widgets Svg Network)
include(cmake/BaseRuntime.cmake)

# The bridge is the only target that links CPython. It sits in the runtime folder and finds
# libpython beside it; the plugin loads it on first use.
add_library(swmmvis_python_bridge SHARED src/bridge/swmmvis_bridge.cpp src/bridge/swmmvis_bridge.h)
target_compile_features(swmmvis_python_bridge PRIVATE cxx_std_20)
target_include_directories(swmmvis_python_bridge PRIVATE "${SWMMVIS_PYTHON_INCLUDE_DIR}")
target_link_libraries(swmmvis_python_bridge PRIVATE "${SWMMVIS_PYTHON_LINK_LIBRARY}")
set_target_properties(swmmvis_python_bridge PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${SWMMVIS_PYTHON_RUNTIME_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${SWMMVIS_PYTHON_RUNTIME_DIR}"
    C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN YES)
# Only the runtime beside the bridge, never the build machine's paths. On Windows the plugin has
# loaded python313.dll by its full path before it loads the bridge.
if(APPLE)
    set_target_properties(swmmvis_python_bridge PROPERTIES BUILD_WITH_INSTALL_RPATH YES
        INSTALL_RPATH "@loader_path/python/lib")
elseif(UNIX)
    set_target_properties(swmmvis_python_bridge PROPERTIES BUILD_WITH_INSTALL_RPATH YES
        INSTALL_RPATH "$ORIGIN/python/lib")
endif()
add_dependencies(swmmvis_python_bridge swmmvis_python_runtime)

# REQUIRES_ENGINE_ABI: the bundled bindings are compiled against one engine ABI, so a host with
# another engine refuses this plugin at load.
openswmmvis_add_extension(swmmvis_python
    ID org.hydrocouple.swmmvis.python CAPTION "SWMMVis Automation" VERSION ${PROJECT_VERSION}
    VENDOR "HydroCouple" LICENSE "GPL-3.0-or-later" REQUIRES_ENGINE_ABI
    SOURCES src/Extension.cpp src/PythonSession.cpp src/PythonSession.hpp
            src/HostApi.cpp src/HostApi.hpp src/Participants.cpp src/Participants.hpp src/PythonExtensions.cpp src/PythonExtensions.hpp src/RunController.cpp src/RunController.hpp
            src/ConsoleModel.cpp src/ConsoleModel.hpp src/ConsolePanel.cpp src/ConsolePanel.hpp
            src/Preflight.cpp src/Preflight.hpp src/RuntimeLayout.cpp src/RuntimeLayout.hpp
            src/EnvironmentModel.cpp src/EnvironmentModel.hpp src/EnvironmentController.cpp
            src/EnvironmentController.hpp src/EnvironmentPreferences.cpp
            src/EnvironmentPreferences.hpp src/WorkspaceModel.cpp src/WorkspaceModel.hpp
            src/WorkspacePanel.cpp src/WorkspacePanel.hpp
            src/ScriptDocument.cpp src/ScriptDocument.hpp src/CodeEdit.cpp src/CodeEdit.hpp
            src/EditorView.cpp src/EditorView.hpp src/EditorController.cpp src/EditorController.hpp
            src/LanguageClient.cpp src/LanguageClient.hpp
            src/BreakpointModel.cpp src/BreakpointModel.hpp src/DebugAdapter.cpp
            src/DebugAdapter.hpp src/DebugSession.cpp src/DebugSession.hpp
            src/DebugVariables.cpp src/DebugVariables.hpp src/DebugPanel.cpp src/DebugPanel.hpp
            src/PanelHeading.hpp
            src/ToolCatalog.cpp src/ToolCatalog.hpp
            src/ToolPanel.cpp src/ToolPanel.hpp
            src/PythonStatusItem.cpp src/PythonStatusItem.hpp src/PythonStatusText.cpp
            src/PythonStatusText.hpp
            src/AutomationIcons.cpp src/AutomationIcons.hpp
            resources/swmmvis_automation_icons.qrc
            src/bridge/swmmvis_bridge.h)
target_compile_features(swmmvis_python PRIVATE cxx_std_20)
target_compile_definitions(swmmvis_python PRIVATE
    SWMMVIS_PYTHON_VERSION="${PROJECT_VERSION}"
    SWMMVIS_BRIDGE_FILE_NAME="$<TARGET_FILE_NAME:swmmvis_python_bridge>"
    SWMMVIS_LIBPYTHON_RELATIVE="${SWMMVIS_PYTHON_LIBRARY_RELATIVE}"
    SWMMVIS_SITE_RELATIVE="${SWMMVIS_PYTHON_SITE_RELATIVE}"
    SWMMVIS_BASE_PYTHON_VERSION="${SWMMVIS_BASE_PYTHON_VERSION}")
target_link_libraries(swmmvis_python PRIVATE Qt6::Svg Qt6::Network ${CMAKE_DL_LIBS})
set_target_properties(swmmvis_python PROPERTIES AUTORCC ON
    LIBRARY_OUTPUT_DIRECTORY "${SWMMVIS_PYTHON_PLUGIN_DIR}"
    CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN YES)
add_dependencies(swmmvis_python swmmvis_python_bridge)
# A restaged runtime or swmmvis package relinks the plugin, so an application that deploys the
# plugin with its runtime (SWMMVis's FetchSwmmvisAutomation.cmake) deploys it again.
set_property(TARGET swmmvis_python APPEND PROPERTY LINK_DEPENDS "${_swmmvis_python_stamp}"
    "${_swmmvis_package_stamp}")

option(SWMMVIS_PYTHON_BUILD_TESTS "Build the plugin's tests" ${PROJECT_IS_TOP_LEVEL})
if(SWMMVIS_PYTHON_BUILD_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    set(_evidence "${PROJECT_SOURCE_DIR}/tests/verification/automation_2026-12/2-p0")
    file(MAKE_DIRECTORY "${_evidence}")

    add_executable(test_preflight tests/test_preflight.cpp src/Preflight.cpp src/RuntimeLayout.cpp)
    set_target_properties(test_preflight PROPERTIES AUTOMOC ON)
    target_compile_features(test_preflight PRIVATE cxx_std_20)
    target_include_directories(test_preflight PRIVATE src)
    target_link_libraries(test_preflight PRIVATE Qt6::Test ${CMAKE_DL_LIBS})
    target_compile_definitions(test_preflight PRIVATE
        SWMMVIS_TEST_VERIFICATION_DIRECTORY="${_evidence}/preflight")
    add_test(NAME automation_preflight COMMAND test_preflight)
    set_tests_properties(automation_preflight PROPERTIES LABELS unit)

    # Unit tier: the plugin's models and controllers without the application (label `unit`).
    # tests/unit/test_<name>.cpp; evidence in tests/verification/automation_2026-12/unit/<name>.
    function(swmmvis_unit_test name)
        cmake_parse_arguments(PARSE_ARGV 1 _unit "" "" "SOURCES;LIBRARIES")
        add_executable(test_${name} tests/unit/test_${name}.cpp ${_unit_SOURCES})
        set_target_properties(test_${name} PROPERTIES AUTOMOC ON AUTORCC ON)
        target_compile_features(test_${name} PRIVATE cxx_std_20)
        target_include_directories(test_${name} PRIVATE src tests/unit)
        target_link_libraries(test_${name} PRIVATE Qt6::Test ${_unit_LIBRARIES})
        target_compile_definitions(test_${name} PRIVATE
            SWMMVIS_SITE_RELATIVE="${SWMMVIS_PYTHON_SITE_RELATIVE}"
            SWMMVIS_BASE_PYTHON_VERSION="${SWMMVIS_BASE_PYTHON_VERSION}"
            SWMMVIS_TEST_VERIFICATION_DIRECTORY="${PROJECT_SOURCE_DIR}/tests/verification/automation_2026-12/unit/${name}")
        add_test(NAME automation_unit_${name} COMMAND test_${name})
        set_tests_properties(automation_unit_${name} PROPERTIES LABELS unit TIMEOUT 60
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endfunction()
    set(_fakes tests/unit/fakes/FakeHost.hpp tests/unit/fakes/FakeProject.hpp
        tests/unit/fakes/FakeSettings.hpp)
    swmmvis_unit_test(environment_model SOURCES src/EnvironmentModel.cpp ${_fakes}
        LIBRARIES OpenSWMMVis::Sdk)
    swmmvis_unit_test(automation_icons
        SOURCES src/AutomationIcons.cpp resources/swmmvis_automation_icons.qrc
        LIBRARIES Qt6::Widgets Qt6::Svg)
    swmmvis_unit_test(console_model SOURCES src/ConsoleModel.cpp)
    swmmvis_unit_test(workspace_model SOURCES src/WorkspaceModel.cpp src/EnvironmentModel.cpp
        ${_fakes} LIBRARIES OpenSWMMVis::Sdk)
    swmmvis_unit_test(tool_catalog
        SOURCES src/ToolCatalog.cpp src/WorkspaceModel.cpp src/EnvironmentModel.cpp ${_fakes}
        LIBRARIES OpenSWMMVis::Sdk Qt6::Widgets)
    swmmvis_unit_test(python_status SOURCES src/PythonStatusText.cpp)
    swmmvis_unit_test(breakpoints SOURCES src/BreakpointModel.cpp src/CodeEdit.cpp
        tests/unit/fakes/FakeSettings.hpp LIBRARIES OpenSWMMVis::Sdk Qt6::Widgets)
    swmmvis_unit_test(debug_variables SOURCES src/DebugVariables.cpp)
    swmmvis_unit_test(debug_adapter
        SOURCES src/DebugAdapter.cpp src/DebugSession.cpp src/DebugVariables.cpp
        src/BreakpointModel.cpp src/ConsoleModel.cpp ${_fakes}
        LIBRARIES OpenSWMMVis::Sdk Qt6::Widgets Qt6::Network)

    add_test(NAME automation_includes COMMAND "${CMAKE_COMMAND}"
        "-DSOURCE_DIR=${PROJECT_SOURCE_DIR}" -P "${PROJECT_SOURCE_DIR}/tests/check_includes.cmake")
    add_test(NAME automation_runtime_pins COMMAND "${CMAKE_COMMAND}"
        "-DSOURCE_DIR=${PROJECT_SOURCE_DIR}" -P "${PROJECT_SOURCE_DIR}/tests/check_runtime_pins.cmake")
    add_test(NAME automation_runtime_notices COMMAND "${CMAKE_COMMAND}"
        "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}" "-DSITE_RELATIVE=${SWMMVIS_PYTHON_SITE_RELATIVE}"
        -P "${PROJECT_SOURCE_DIR}/tests/check_runtime_notices.cmake")
    if(APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
        # Mach-O files are read with otool, ELF files with readelf.
        set(_swmmvis_readelf)
        if(NOT APPLE)
            find_program(SWMMVIS_READELF readelf REQUIRED)
            set(_swmmvis_readelf "-DREADELF=${SWMMVIS_READELF}")
        endif()
        add_test(NAME automation_runtime_rpaths COMMAND "${CMAKE_COMMAND}"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}" "-DWORK_DIR=${CMAKE_BINARY_DIR}/rpath-check"
            ${_swmmvis_readelf} -P "${PROJECT_SOURCE_DIR}/tests/check_runtime_rpaths.cmake")
    endif()

    # The real application with this plugin and a test driver beside it.
    openswmmvis_add_extension(automation_test_driver
        ID org.hydrocouple.swmmvis.python.test-driver CAPTION "Automation test driver"
        VERSION ${PROJECT_VERSION} VENDOR "HydroCouple" LICENSE "GPL-3.0-or-later"
        SOURCES tests/app/driver.cpp)
    target_compile_features(automation_test_driver PRIVATE cxx_std_20)
    set_target_properties(automation_test_driver PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/test-plugins")
    set(SWMMVIS_APP "" CACHE FILEPATH "SWMMVis executable for the in-application tests")
    set(SWMMVIS_QT_PLATFORM_PLUGINS "" CACHE PATH "Qt platforms plugin folder for offscreen runs")
    set(SWMMVIS_ENGINE_IMAGE "" CACHE FILEPATH
        "Engine library for automation_read_guard; empty takes the one in SWMMVIS_APP's bundle")

    # Tests that need the bundled Python runtime but not the application, so CI runs them too.
    set(_evidence_2a "${PROJECT_SOURCE_DIR}/tests/verification/automation_2026-12/2a")
    set(_evidence_2t "${PROJECT_SOURCE_DIR}/tests/verification/automation_2026-12/2t")
    set(_evidence_2k "${PROJECT_SOURCE_DIR}/tests/verification/automation_2026-12/2k")
    set(_evidence_2d "${PROJECT_SOURCE_DIR}/tests/verification/automation_2026-12/2d")
    set(_evidence_debug "${PROJECT_SOURCE_DIR}/tests/verification/automation_2026-12/debugger")
    set(_evidence_w1 "${PROJECT_SOURCE_DIR}/tests/verification/automation_2026-12/ui-alignment/w1")
    add_test(NAME automation_environments COMMAND
        "${SWMMVIS_PYTHON_HOME}/${SWMMVIS_PYTHON_EXECUTABLE_RELATIVE}" -I -B
        "${PROJECT_SOURCE_DIR}/tests/python/test_environments.py"
        --evidence "${PROJECT_SOURCE_DIR}/tests/verification/automation_2026-12/2b/environments")
    set_tests_properties(automation_environments PROPERTIES TIMEOUT 600)
    # Package 2a: the engine image is SWMMVIS_ENGINE_IMAGE, or the application's own.
    set(_engine_image "${SWMMVIS_ENGINE_IMAGE}")
    if(NOT _engine_image AND SWMMVIS_APP)
        get_filename_component(_app_contents "${SWMMVIS_APP}" DIRECTORY)
        file(GLOB _engine_image "${_app_contents}/../Frameworks/libopenswmm.engine.*.dylib")
    endif()
    if(_engine_image)
        list(GET _engine_image 0 _engine_image)
        add_test(NAME automation_read_guard COMMAND
            "${SWMMVIS_PYTHON_HOME}/${SWMMVIS_PYTHON_EXECUTABLE_RELATIVE}" -I
            "${PROJECT_SOURCE_DIR}/tests/python/test_read_guard.py"
            --engine "${_engine_image}"
            --model "${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            --evidence "${_evidence_2a}/read-guard")
    endif()
    # Package 2t.
    add_test(NAME automation_toolscan COMMAND
        "${SWMMVIS_PYTHON_HOME}/${SWMMVIS_PYTHON_EXECUTABLE_RELATIVE}" -I -B
        "${PROJECT_SOURCE_DIR}/tests/python/test_toolscan.py"
        --evidence "${_evidence_2t}/toolscan")
    set_tests_properties(automation_toolscan PROPERTIES TIMEOUT 120)
    # Package 2k.
    add_test(NAME automation_coupling_templates COMMAND
        "${SWMMVIS_PYTHON_HOME}/${SWMMVIS_PYTHON_EXECUTABLE_RELATIVE}" -I -B
        "${PROJECT_SOURCE_DIR}/tests/python/test_coupling_templates.py"
        --evidence "${_evidence_2k}/templates")
    set_tests_properties(automation_coupling_templates PROPERTIES TIMEOUT 120)
    # Package 2d: PySide6 on SWMMVis's own Qt, and the refusal of foreign Qt bindings.
    add_test(NAME automation_qtguard COMMAND
        "${SWMMVIS_PYTHON_HOME}/${SWMMVIS_PYTHON_EXECUTABLE_RELATIVE}" -I -B
        "${PROJECT_SOURCE_DIR}/tests/python/test_qtguard.py"
        --evidence "${_evidence_2d}/qtguard")
    set_tests_properties(automation_qtguard PROPERTIES TIMEOUT 120)
    # Workspace imports (W1): a run's import path, packages and fresh modules.
    add_test(NAME automation_imports COMMAND
        "${SWMMVIS_PYTHON_HOME}/${SWMMVIS_PYTHON_EXECUTABLE_RELATIVE}" -I -B
        "${PROJECT_SOURCE_DIR}/tests/python/test_imports.py"
        --evidence "${_evidence_w1}/imports")
    set_tests_properties(automation_imports PROPERTIES TIMEOUT 120)
    # Debugger D4: the helpers of the in-process debugger, without SWMMVis or debugpy running.
    add_test(NAME automation_debug_module COMMAND
        "${SWMMVIS_PYTHON_HOME}/${SWMMVIS_PYTHON_EXECUTABLE_RELATIVE}" -I -B
        "${PROJECT_SOURCE_DIR}/tests/python/test_debug.py"
        --evidence "${_evidence_debug}/module")
    set_tests_properties(automation_debug_module PROPERTIES TIMEOUT 120)

    if(SWMMVIS_APP)
        add_test(NAME automation_first_use_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${_evidence}/app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_first_use_in_app PROPERTIES TIMEOUT 150)

        add_test(NAME automation_section4_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${_evidence_2a}/section4"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=section4
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPT=${PROJECT_SOURCE_DIR}/tests/scripts/section4_example.py"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_section4_in_app PROPERTIES TIMEOUT 150)
        add_test(NAME automation_modes_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${_evidence_2a}/modes"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=modes -DTIMEOUT=240
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_modes_in_app PROPERTIES TIMEOUT 270)
        # Debugger D2: an isolated run pauses at a breakpoint, steps, continues to a complete
        # record; Stop while paused ends the child.
        add_test(NAME automation_debug_isolated_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${_evidence_debug}/isolated-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=debug-isolated -DTIMEOUT=300
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPT=${PROJECT_SOURCE_DIR}/tests/scripts/debug_probe.py"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_debug_isolated_in_app PROPERTIES TIMEOUT 360)
        # Debugger D3: the Debug dock shows the paused stack and variables and evaluates
        # expressions; it appears at the first pause and hides when the session ends.
        add_test(NAME automation_debug_dock_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${_evidence_debug}/dock-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=debug-dock -DTIMEOUT=300
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPT=${PROJECT_SOURCE_DIR}/tests/scripts/debug_probe.py"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_debug_dock_in_app PROPERTIES TIMEOUT 360)
        # Debugger D4: a job pauses on its worker while the GUI thread keeps running; a plain job
        # afterwards runs through; a second debug job attaches again and Stop ends it paused; a
        # callback sent to the GUI thread with a breakpoint inside runs unpaused and is reported.
        add_test(NAME automation_debug_job_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${_evidence_debug}/job-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=debug-job -DTIMEOUT=300
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPT=${PROJECT_SOURCE_DIR}/tests/scripts/debug_job_probe.py"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_debug_job_in_app PROPERTIES TIMEOUT 360)
        add_test(NAME automation_console_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${_evidence_2a}/console"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=console -DTIMEOUT=180
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_console_in_app PROPERTIES TIMEOUT 210)
        add_test(NAME automation_environments_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${PROJECT_SOURCE_DIR}/tests/verification/automation_2026-12/2b/environments-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=environments -DTIMEOUT=600
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_environments_in_app PROPERTIES TIMEOUT 660)
        add_test(NAME automation_workspaces_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${PROJECT_SOURCE_DIR}/tests/verification/automation_2026-12/2c/workspaces-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=workspaces -DTIMEOUT=300 -DREOPEN=weir_model.oswp
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_workspaces_in_app PROPERTIES TIMEOUT 660)
        add_test(NAME automation_editor_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${PROJECT_SOURCE_DIR}/tests/verification/automation_2026-12/2c/editor-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=editor -DTIMEOUT=300 -DREOPEN=weir_model.oswp
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_editor_in_app PROPERTIES TIMEOUT 660)
        add_test(NAME automation_close_guard_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${PROJECT_SOURCE_DIR}/tests/verification/automation_2026-12/2c/close-guard-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=close-guard -DTIMEOUT=180
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_close_guard_in_app PROPERTIES TIMEOUT 240)
        add_test(NAME automation_language_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${PROJECT_SOURCE_DIR}/tests/verification/automation_2026-12/2c/language-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=language -DTIMEOUT=600
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_language_in_app PROPERTIES TIMEOUT 660)

        # Package 2t.
        add_test(NAME automation_tools_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${_evidence_2t}/tools-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=tools -DTIMEOUT=420
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_tools_in_app PROPERTIES TIMEOUT 480)
        add_test(NAME automation_tools_run_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${_evidence_2t}/tools-run-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=tools-run -DTIMEOUT=600
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_tools_run_in_app PROPERTIES TIMEOUT 660)
        add_test(NAME automation_tools_compose_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${_evidence_2t}/tools-compose-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=tools-compose -DTIMEOUT=600 -DREOPEN=weir_model.oswp
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_tools_compose_in_app PROPERTIES TIMEOUT 1260)

        # Package 2k.
        add_test(NAME automation_coupling_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${_evidence_2k}/coupling-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=coupling -DTIMEOUT=600
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_coupling_in_app PROPERTIES TIMEOUT 660)
        add_test(NAME automation_coupling_templates_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${_evidence_2k}/templates-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=coupling-templates -DTIMEOUT=900
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_coupling_templates_in_app PROPERTIES TIMEOUT 960)
        # Workspace imports (W1).
        add_test(NAME automation_imports_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${_evidence_w1}/imports-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=imports -DTIMEOUT=600
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_imports_in_app PROPERTIES TIMEOUT 660)
        # The design mockup's layout (UI-1).
        add_test(NAME automation_ui_layout_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${PROJECT_SOURCE_DIR}/tests/verification/automation_2026-12/ui-alignment/ui1/ui-layout-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=ui-layout -DTIMEOUT=300
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_ui_layout_in_app PROPERTIES TIMEOUT 360)
        # UI-2.1 (W2): the Workspace dock's files, by kind, and their commands.
        add_test(NAME automation_workspace_files_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${PROJECT_SOURCE_DIR}/tests/verification/automation_2026-12/ui-alignment/ui2/workspace-files-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=workspace-files -DTIMEOUT=300
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_workspace_files_in_app PROPERTIES TIMEOUT 360)
        add_test(NAME automation_pyside_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${_evidence_2d}/pyside-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=pyside -DTIMEOUT=180
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_pyside_in_app PROPERTIES TIMEOUT 240)
        add_test(NAME automation_extensions_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${_evidence_2d}/extensions-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=extensions -DTIMEOUT=300 -DREOPEN=weir_model.inp
            -DREOPEN2=weir_model.inp
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_extensions_in_app PROPERTIES TIMEOUT 960)
        # Package 2k mode B: Python participants in the application's own runs.
        add_test(NAME automation_participant_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${_evidence_2k}/participant-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=participant -DTIMEOUT=600
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_participant_in_app PROPERTIES TIMEOUT 660)
        add_test(NAME automation_participant_dock_in_app COMMAND "${CMAKE_COMMAND}"
            "-DAPP=${SWMMVIS_APP}"
            "-DPLUGIN_DIR=${SWMMVIS_PYTHON_PLUGIN_DIR}"
            "-DDRIVER_DIR=${CMAKE_BINARY_DIR}/test-plugins"
            "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
            "-DEVIDENCE=${_evidence_2k}/participant-dock-in-app"
            "-DQT_PLATFORM_PLUGINS=${SWMMVIS_QT_PLATFORM_PLUGINS}"
            -DSCENARIO=participant-dock -DTIMEOUT=300
            "-DMODEL=${PROJECT_SOURCE_DIR}/tests/data/weir_model.inp"
            "-DSCRIPTS=${PROJECT_SOURCE_DIR}/tests/scripts"
            -P "${PROJECT_SOURCE_DIR}/tests/app/run_app_test.cmake")
        set_tests_properties(automation_participant_dock_in_app PROPERTIES TIMEOUT 360)
    endif()

    # Tiers: each test is `unit` (labelled above: no application, no Python), `in_app` (the
    # application with the test driver) or `offline` (Python and checks without the application).
    get_property(_tests DIRECTORY PROPERTY TESTS)
    foreach(_test IN LISTS _tests)
        get_test_property(${_test} LABELS _labels)
        if(_labels)
            continue()
        elseif(_test MATCHES "_in_app$")
            set_tests_properties(${_test} PROPERTIES LABELS in_app)
        else()
            set_tests_properties(${_test} PROPERTIES LABELS offline)
        endif()
    endforeach()
endif()
