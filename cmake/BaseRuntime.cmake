# @file BaseRuntime.cmake
# @brief The pinned base Python runtime and the target that stages it beside the plugin.
# @details The base is a python-build-standalone CPython 3.13 "install_only" build (relocatable,
# with a shared libpython for embedding). Its protected packages are installed offline from
# pinned wheels: NumPy and ruff (the editor's formatter and linter, MIT) from PyPI and the
# engine's external-engine (E5) openswmm wheel, which links the engine image the application loads
# and ships none. Every download is checked
# against its SHA-256. Only macOS arm64 is pinned so far.
# @author Caleb Buahin <caleb.buahin@gmail.com>
# @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
# SPDX-License-Identifier: GPL-3.0-or-later

if(APPLE AND CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
    set(SWMMVIS_PYTHON_RUNTIME_URL
        "https://github.com/astral-sh/python-build-standalone/releases/download/20261201/cpython-3.13.18%2B20261201-aarch64-apple-darwin-install_only.tar.gz")
    set(SWMMVIS_PYTHON_RUNTIME_SHA256
        "2b0c3a141c5af9ea19383ecfc42fd52158e9ef74cfdaf5a18050534436bf27b1")
    set(SWMMVIS_NUMPY_WHEEL_URL
        "https://files.pythonhosted.org/packages/03/bd/a1a721ab8da5632c811caf56b7735646a440eddbbf6e57817ae1a900c9c9/numpy-2.5.5-cp313-cp313-macosx_14_0_arm64.whl")
    set(SWMMVIS_NUMPY_WHEEL_SHA256
        "e0cf407a83118faf0463ade48a4533982f1737c7c58aac29e08855f7d9ad2977")
    set(SWMMVIS_RUFF_WHEEL_URL
        "https://files.pythonhosted.org/packages/ba/d4/c31391b36c729cd9fafa65b7a52a58850b99afb2b65da6be4263a53302f2/ruff-0.17.6-py3-none-macosx_11_0_arm64.whl")
    set(SWMMVIS_RUFF_WHEEL_SHA256
        "9fbddc08577592e283c265d865e0182de6e33db185494db7b06290d989d888e5")
    set(SWMMVIS_PYTHON_LIBRARY_RELATIVE "lib/libpython3.13.dylib")
    set(SWMMVIS_PYTHON_INCLUDE_RELATIVE "include/python3.13")
    set(SWMMVIS_PYTHON_EXECUTABLE_RELATIVE "bin/python3")
    set(SWMMVIS_PYTHON_SITE_RELATIVE "lib/python3.13/site-packages")
else()
    message(FATAL_ERROR "No base Python runtime is pinned for ${CMAKE_SYSTEM_NAME} "
        "${CMAKE_SYSTEM_PROCESSOR} yet; only macOS arm64 is.")
endif()

set(SWMMVIS_OPENSWMM_WHEEL "" CACHE FILEPATH
    "External-engine (E5) openswmm wheel built against the engine this SDK names")
if(NOT EXISTS "${SWMMVIS_OPENSWMM_WHEEL}")
    message(FATAL_ERROR "Set SWMMVIS_OPENSWMM_WHEEL to the external-engine openswmm wheel "
        "(openswmm.engine python/scripts/build_external_engine_wheel.py)")
endif()
set(SWMMVIS_PYTHON_DOWNLOAD_DIR "${CMAKE_BINARY_DIR}/downloads" CACHE PATH
    "Folder for the pinned runtime downloads")

file(READ "${OpenSWMMVisSdk_MANIFEST}" _swmmvis_python_manifest)
string(JSON SWMMVIS_PYTHON_HOST_ABI_TAG GET "${_swmmvis_python_manifest}" engineAbiTag)

set(SWMMVIS_PYTHON_PLUGIN_DIR "${CMAKE_BINARY_DIR}/plugins/gui")
set(SWMMVIS_PYTHON_RUNTIME_DIR "${SWMMVIS_PYTHON_PLUGIN_DIR}/swmmvis_python")
set(SWMMVIS_PYTHON_HOME "${SWMMVIS_PYTHON_RUNTIME_DIR}/python")
set(SWMMVIS_PYTHON_LIBRARY "${SWMMVIS_PYTHON_HOME}/${SWMMVIS_PYTHON_LIBRARY_RELATIVE}")
set(SWMMVIS_PYTHON_INCLUDE_DIR "${SWMMVIS_PYTHON_HOME}/${SWMMVIS_PYTHON_INCLUDE_RELATIVE}")
set(_swmmvis_python_stamp "${CMAKE_BINARY_DIR}/swmmvis_python_runtime.stamp")
add_custom_command(OUTPUT "${_swmmvis_python_stamp}" "${SWMMVIS_PYTHON_LIBRARY}"
    COMMAND "${CMAKE_COMMAND}"
        "-DRUNTIME_URL=${SWMMVIS_PYTHON_RUNTIME_URL}"
        "-DRUNTIME_SHA256=${SWMMVIS_PYTHON_RUNTIME_SHA256}"
        "-DNUMPY_URL=${SWMMVIS_NUMPY_WHEEL_URL}"
        "-DNUMPY_SHA256=${SWMMVIS_NUMPY_WHEEL_SHA256}"
        "-DRUFF_URL=${SWMMVIS_RUFF_WHEEL_URL}"
        "-DRUFF_SHA256=${SWMMVIS_RUFF_WHEEL_SHA256}"
        "-DOPENSWMM_WHEEL=${SWMMVIS_OPENSWMM_WHEEL}"
        "-DHOST_ABI_TAG=${SWMMVIS_PYTHON_HOST_ABI_TAG}"
        "-DDOWNLOAD_DIR=${SWMMVIS_PYTHON_DOWNLOAD_DIR}"
        "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
        "-DPYTHON_RELATIVE=${SWMMVIS_PYTHON_EXECUTABLE_RELATIVE}"
        "-DLOG_DIR=${CMAKE_BINARY_DIR}/logs"
        "-DSTAMP=${_swmmvis_python_stamp}"
        -P "${PROJECT_SOURCE_DIR}/cmake/StageRuntime.cmake"
    DEPENDS "${PROJECT_SOURCE_DIR}/cmake/StageRuntime.cmake" "${SWMMVIS_OPENSWMM_WHEEL}"
            "${PROJECT_SOURCE_DIR}/cmake/BaseRuntime.cmake"
    COMMENT "Staging the base Python runtime beside the plugin"
    VERBATIM)

# The pure-Python swmmvis package, staged after the runtime and again whenever it changes.
file(GLOB_RECURSE _swmmvis_python_sources CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/python/swmmvis/*.py")
set(_swmmvis_package_stamp "${CMAKE_BINARY_DIR}/swmmvis_package.stamp")
add_custom_command(OUTPUT "${_swmmvis_package_stamp}"
    COMMAND "${CMAKE_COMMAND}"
        "-DSOURCE=${PROJECT_SOURCE_DIR}/python"
        "-DSITE=${SWMMVIS_PYTHON_HOME}/${SWMMVIS_PYTHON_SITE_RELATIVE}"
        "-DPYTHON=${SWMMVIS_PYTHON_HOME}/${SWMMVIS_PYTHON_EXECUTABLE_RELATIVE}"
        "-DVERSION=${PROJECT_VERSION}"
        "-DCONSTRAINTS=${SWMMVIS_PYTHON_RUNTIME_DIR}/constraints.txt"
        "-DSTAMP=${_swmmvis_package_stamp}"
        -P "${PROJECT_SOURCE_DIR}/cmake/StageSwmmvis.cmake"
    DEPENDS "${_swmmvis_python_stamp}" ${_swmmvis_python_sources}
            "${PROJECT_SOURCE_DIR}/cmake/StageSwmmvis.cmake"
    COMMENT "Staging the swmmvis package into the base runtime"
    VERBATIM)
add_custom_target(swmmvis_python_runtime DEPENDS "${_swmmvis_python_stamp}"
    "${_swmmvis_package_stamp}")
