# @file BaseRuntime.cmake
# @brief The pinned base Python runtime and the target that stages it beside the plugin.
# @details The base is a python-build-standalone CPython 3.13 "install_only" build (relocatable,
# with a shared libpython for embedding). Its protected packages are installed offline from
# pinned wheels: NumPy, ruff (the editor's formatter and linter, MIT) and jedi-language-server
# with its dependencies (the editor's completion; pure Python; MIT, Apache-2.0, PSF-2.0 and, for
# docstring-to-markdown, LGPL-2.1-or-later) from PyPI, and the engine's external-engine (E5)
# openswmm wheel, which links the engine image the application loads and ships none. From
# package 2d, PySide6 (QtCore, QtGui, QtWidgets) and shiboken6 from the official wheels of the
# application's Qt version, with their own Qt removed: they run on the application's Qt.
# Every download is checked against its SHA-256. RuntimePins.cmake pins them for macOS arm64 and
# x86_64, Linux x86_64 and Windows x64. The runtime's licenses/ folder holds the license texts of
# all of it (write_notices.py).
# @author Caleb Buahin <caleb.buahin@gmail.com>
# @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
# SPDX-License-Identifier: GPL-3.0-or-later

# This build's platform, and its pins and layout from RuntimePins.cmake as SWMMVIS_<key>.
include("${CMAKE_CURRENT_LIST_DIR}/RuntimePins.cmake")
if(APPLE AND CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
    set(_swmmvis_platform macos_arm64)
elseif(APPLE AND CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")
    set(_swmmvis_platform macos_x86_64)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")
    set(_swmmvis_platform linux_x86_64)
elseif(WIN32 AND CMAKE_SYSTEM_PROCESSOR STREQUAL "AMD64")
    set(_swmmvis_platform windows_x64)
else()
    message(FATAL_ERROR "No base Python runtime is pinned for ${CMAKE_SYSTEM_NAME} "
        "${CMAKE_SYSTEM_PROCESSOR}; cmake/RuntimePins.cmake lists the platforms that are.")
endif()
foreach(_key IN LISTS SWMMVIS_RUNTIME_PIN_KEYS)
    set(SWMMVIS_${_key} "${SWMMVIS_PIN_${_swmmvis_platform}_${_key}}")
endforeach()

# jedi-language-server 0.47.0 and the wheels pip resolves for it: URL, SHA-256 pairs. Pure Python,
# so the same on every platform.
set(SWMMVIS_LANGUAGE_SERVER_WHEELS
        "https://files.pythonhosted.org/packages/05/e1/ad4afa632b4ea58f422391d11e86b5100b5578879af6bf04bf5aaf4beede/jedi_language_server-0.47.0-py3-none-any.whl"
        "0e00d5af41c1a966c9ec73221e81b1af3b8c0243d29477e5441c661d5b61ec3e"
        "https://files.pythonhosted.org/packages/56/7b/af3d0da15bed3a8665419bb3a630585756920f4ad67abfdfef26240ebcc0/docstring_to_markdown-0.17-py3-none-any.whl"
        "fd7d5094aa83943bf5f9e1a13701866b7c452eac19765380dead666e36d3711c"
        "https://files.pythonhosted.org/packages/be/c7/71eb0d51cdcbb63b857c931aa4e9218b078b5d9f8ecd383b234f28fe7b0f/jedi-0.20.1-py2.py3-none-any.whl"
        "0fb16d86c4a4c73c37ba518c77419975e30fcc620658a8d14fbb5720cdd34142"
        "https://files.pythonhosted.org/packages/99/5d/8268b644392ee874ee82a635cd0df1773de230bde356c38de28e298392cc/parso-0.8.7-py2.py3-none-any.whl"
        "a8926eb2a1b915486941fdbd31e86a4baf88fe8c210f25f2f35ecec5b574ca1c"
        "https://files.pythonhosted.org/packages/fd/1a/208293b6c350f5abea6941d5606080d4a492644052504f5312e5de30a902/pygls-2.1.1-py3-none-any.whl"
        "510a6dea2476177230c7d851125e5948efdf3fdb9ebfd8543fc434972f8faed4"
        "https://files.pythonhosted.org/packages/7b/f0/92f2d609d6642b5f30cb50a885d2bf1483301c69d5786286500d15651ef2/lsprotocol-2025.0.0-py3-none-any.whl"
        "f9d78f25221f2a60eaa4a96d3b4ffae011b107537facee61d3da3313880995c7"
        "https://files.pythonhosted.org/packages/64/b4/17d4b0b2a2dc85a6df63d1157e028ed19f90d4cd97c36717afef2bc2f395/attrs-26.1.0-py3-none-any.whl"
        "c647aa4a12dfbad9333ca4e71fe62ddc36f4e63b2d260a37a8b83d2f043ac309"
        "https://files.pythonhosted.org/packages/e8/cf/22794a399d99480486120e26e879ef008e21f5e85274c2ed591d568bb326/cattrs-26.2.1-py3-none-any.whl"
        "a12aaa3453dc8f633a815293179f08b7421ed18d2575c459c3c736f840beac24"
        "https://files.pythonhosted.org/packages/7f/61/0c0fae37eb561d8fddb788cbae0f227051628d70d67498a8a116c1f547d7/importlib_metadata-10.2.0-py3-none-any.whl"
        "c7a4bf1c7479601f6b8e437cfc14f4f77028ba62a8f34ae95cd93d9774dfba51"
        "https://files.pythonhosted.org/packages/0a/28/7ded071d0975dcc6d5d106ffbf7b3ca420f7caa3b8a235fa604b6e37032a/lazy_importer-0.1.0-py3-none-any.whl"
        "bd93fab7bef18e842eea02b839410954d37889140dc64ca4d9680aec6880c739"
        "https://files.pythonhosted.org/packages/49/d3/b8441a820a491ddfc024b0b0cf0393375b75ea13866d9c66727e54c2fc80/typing_extensions-4.16.0-py3-none-any.whl"
        "481caa481374e813c1b176ada14e97f1f67a4539ce9cfeb3f350d78d6370c2e8"
        "https://files.pythonhosted.org/packages/b8/44/7bd2007260da11cccca29ba2d4c345f1287aa663db38ee7cefeabf6386a5/zipp-4.1.2-py3-none-any.whl"
        "b30cb6cd253122169c47de245ca24a86bac2a5d3802ba15bf7ba6414eb9e144d")
string(REPLACE ";" "|" _swmmvis_language_server_wheels "${SWMMVIS_LANGUAGE_SERVER_WHEELS}")

set(SWMMVIS_OPENSWMM_WHEEL "" CACHE FILEPATH
    "External-engine (E5) openswmm wheel built against the engine this SDK names")
if(NOT EXISTS "${SWMMVIS_OPENSWMM_WHEEL}")
    message(FATAL_ERROR "Set SWMMVIS_OPENSWMM_WHEEL to the external-engine openswmm wheel "
        "(openswmm.engine python/scripts/build_external_engine_wheel.py)")
endif()
# PySide6 runs on the application's Qt, so the two versions must be equal (owner, 2026-12-06): the
# build takes the PySide6 pinned for its Qt.
if(NOT Qt6_VERSION IN_LIST SWMMVIS_PYSIDE6_VERSIONS)
    list(JOIN SWMMVIS_PYSIDE6_VERSIONS ", " _swmmvis_pinned)
    message(FATAL_ERROR "PySide6 is pinned for Qt ${_swmmvis_pinned} but this build uses Qt "
        "${Qt6_VERSION}; PySide6 runs on SWMMVis's own Qt, so the two must be equal")
endif()
foreach(_key IN LISTS SWMMVIS_PYSIDE6_PIN_KEYS)
    set(SWMMVIS_${_key} "${SWMMVIS_PIN_${_swmmvis_platform}_qt${Qt6_VERSION}_${_key}}")
endforeach()
set(SWMMVIS_PYTHON_DOWNLOAD_DIR "${PROJECT_BINARY_DIR}/downloads" CACHE PATH
    "Folder for the pinned runtime downloads")
# On Linux, patchelf removes the build machine's RUNPATH entries (strip_wheel_rpaths.py).
set(_swmmvis_patchelf)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_program(SWMMVIS_PATCHELF patchelf REQUIRED)
    set(_swmmvis_patchelf "${SWMMVIS_PATCHELF}")
endif()

file(READ "${OpenSWMMVisSdk_MANIFEST}" _swmmvis_python_manifest)
string(JSON SWMMVIS_PYTHON_HOST_ABI_TAG GET "${_swmmvis_python_manifest}" engineAbiTag)

set(SWMMVIS_PYTHON_PLUGIN_DIR "${PROJECT_BINARY_DIR}/plugins/gui")
set(SWMMVIS_PYTHON_RUNTIME_DIR "${SWMMVIS_PYTHON_PLUGIN_DIR}/swmmvis_python")
set(SWMMVIS_PYTHON_HOME "${SWMMVIS_PYTHON_RUNTIME_DIR}/python")
set(SWMMVIS_PYTHON_LIBRARY "${SWMMVIS_PYTHON_HOME}/${SWMMVIS_PYTHON_LIBRARY_RELATIVE}")
set(SWMMVIS_PYTHON_LINK_LIBRARY "${SWMMVIS_PYTHON_HOME}/${SWMMVIS_PYTHON_LINK_LIBRARY_RELATIVE}")
set(SWMMVIS_PYTHON_INCLUDE_DIR "${SWMMVIS_PYTHON_HOME}/${SWMMVIS_PYTHON_INCLUDE_RELATIVE}")
set(_swmmvis_python_stamp "${PROJECT_BINARY_DIR}/swmmvis_python_runtime.stamp")
set(_swmmvis_python_outputs "${_swmmvis_python_stamp}" "${SWMMVIS_PYTHON_LIBRARY}"
    "${SWMMVIS_PYTHON_LINK_LIBRARY}")
list(REMOVE_DUPLICATES _swmmvis_python_outputs)
add_custom_command(OUTPUT ${_swmmvis_python_outputs}
    COMMAND "${CMAKE_COMMAND}"
        "-DRUNTIME_URL=${SWMMVIS_PYTHON_RUNTIME_URL}"
        "-DRUNTIME_SHA256=${SWMMVIS_PYTHON_RUNTIME_SHA256}"
        "-DLICENSES_URL=${SWMMVIS_PYTHON_LICENSES_URL}"
        "-DLICENSES_SHA256=${SWMMVIS_PYTHON_LICENSES_SHA256}"
        "-DNUMPY_URL=${SWMMVIS_NUMPY_WHEEL_URL}"
        "-DNUMPY_SHA256=${SWMMVIS_NUMPY_WHEEL_SHA256}"
        "-DRUFF_URL=${SWMMVIS_RUFF_WHEEL_URL}"
        "-DRUFF_SHA256=${SWMMVIS_RUFF_WHEEL_SHA256}"
        "-DLANGUAGE_SERVER_WHEELS=${_swmmvis_language_server_wheels}"
        "-DDEBUGPY_URL=${SWMMVIS_DEBUGPY_WHEEL_URL}"
        "-DDEBUGPY_SHA256=${SWMMVIS_DEBUGPY_WHEEL_SHA256}"
        "-DOPENSWMM_WHEEL=${SWMMVIS_OPENSWMM_WHEEL}"
        "-DPYSIDE6_URL=${SWMMVIS_PYSIDE6_WHEEL_URL}"
        "-DPYSIDE6_SHA256=${SWMMVIS_PYSIDE6_WHEEL_SHA256}"
        "-DSHIBOKEN6_URL=${SWMMVIS_SHIBOKEN6_WHEEL_URL}"
        "-DSHIBOKEN6_SHA256=${SWMMVIS_SHIBOKEN6_WHEEL_SHA256}"
        "-DSITE_RELATIVE=${SWMMVIS_PYTHON_SITE_RELATIVE}"
        "-DHOST_ABI_TAG=${SWMMVIS_PYTHON_HOST_ABI_TAG}"
        "-DDOWNLOAD_DIR=${SWMMVIS_PYTHON_DOWNLOAD_DIR}"
        "-DRUNTIME_DIR=${SWMMVIS_PYTHON_RUNTIME_DIR}"
        "-DPYTHON_RELATIVE=${SWMMVIS_PYTHON_EXECUTABLE_RELATIVE}"
        "-DLOG_DIR=${PROJECT_BINARY_DIR}/logs"
        "-DWORK_DIR=${PROJECT_BINARY_DIR}/staging"
        "-DSTAMP=${_swmmvis_python_stamp}"
        "-DPATCHELF=${_swmmvis_patchelf}"
        -P "${PROJECT_SOURCE_DIR}/cmake/StageRuntime.cmake"
    DEPENDS "${PROJECT_SOURCE_DIR}/cmake/StageRuntime.cmake" "${SWMMVIS_OPENSWMM_WHEEL}"
            "${PROJECT_SOURCE_DIR}/cmake/BaseRuntime.cmake"
            "${PROJECT_SOURCE_DIR}/cmake/RuntimePins.cmake"
            "${PROJECT_SOURCE_DIR}/cmake/PySide6Keep.cmake"
            "${PROJECT_SOURCE_DIR}/cmake/strip_wheel_rpaths.py"
            "${PROJECT_SOURCE_DIR}/cmake/write_notices.py"
            "${PROJECT_SOURCE_DIR}/LICENSE" "${PROJECT_SOURCE_DIR}/NOTICE"
            "${PROJECT_SOURCE_DIR}/LICENSES/LGPL-3.0-only.txt"
    COMMENT "Staging the base Python runtime beside the plugin"
    VERBATIM)

# The pure-Python swmmvis package, staged after the runtime and again whenever it changes.
file(GLOB_RECURSE _swmmvis_python_sources CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/python/swmmvis/*.py"
    "${PROJECT_SOURCE_DIR}/python/swmmvis/*.json")
set(_swmmvis_package_stamp "${PROJECT_BINARY_DIR}/swmmvis_package.stamp")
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
