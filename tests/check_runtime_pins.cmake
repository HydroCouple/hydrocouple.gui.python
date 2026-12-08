# @file check_runtime_pins.cmake
# @brief Every platform's base runtime table is complete, and the PySide6 trim keeps the same
# modules from each platform's wheel.
# @details Script mode: cmake -DSOURCE_DIR=<repository> -P tests/check_runtime_pins.cmake. Each
# table in cmake/RuntimePins.cmake must have every key, https URLs, SHA-256 sums, and files that
# name its platform and the pinned Python and PySide6 versions; the license texts must come from
# the full archive of the runtime's own build; the debugpy pin must be the pure-Python wheel of
# the pinned version; no URL holds a percent sign (the Windows batch file that runs the staging
# command eats it). The trim rule
# (cmake/PySide6Keep.cmake) is applied to the PySide6 folder of each wheel, as listed in
# tests/data/pyside6-6.9.3; only the package core, the QtCore, QtGui and QtWidgets bindings, the
# library they link and, on Windows, the C++ runtime may stay, never the wheel's own Qt.
# @author Caleb Buahin <caleb.buahin@gmail.com>
# @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
# SPDX-License-Identifier: GPL-3.0-or-later

include("${SOURCE_DIR}/cmake/RuntimePins.cmake")
include("${SOURCE_DIR}/cmake/PySide6Keep.cmake")
set(_errors)

set(_platforms macos_arm64 macos_x86_64 linux_x86_64 windows_x64)
if(NOT SWMMVIS_RUNTIME_PLATFORMS STREQUAL "${_platforms}")
    list(JOIN SWMMVIS_RUNTIME_PLATFORMS ", " _have)
    list(JOIN _platforms ", " _want)
    list(APPEND _errors "the platforms are ${_have}, not ${_want}")
endif()
# Each platform's python-build-standalone triple and the end of its wheels' names.
set(_triple_macos_arm64 "aarch64-apple-darwin")
set(_wheel_macos_arm64 "_(arm64|universal2)\\.whl$")
set(_triple_macos_x86_64 "x86_64-apple-darwin")
set(_wheel_macos_x86_64 "_(x86_64|universal2)\\.whl$")
set(_triple_linux_x86_64 "x86_64-unknown-linux-gnu")
set(_wheel_linux_x86_64 "-manylinux[0-9_]+x86_64(\\.manylinux[0-9_]+x86_64)?\\.whl$")
set(_triple_windows_x64 "x86_64-pc-windows-msvc")
set(_wheel_windows_x64 "-win_amd64\\.whl$")
string(REPLACE "." "" _cp "cp${SWMMVIS_BASE_PYTHON_VERSION}")

foreach(_platform IN LISTS _platforms)
    foreach(_key IN LISTS SWMMVIS_RUNTIME_PIN_KEYS)
        set(_value "${SWMMVIS_PIN_${_platform}_${_key}}")
        if(_value STREQUAL "")
            list(APPEND _errors "${_platform}: ${_key} is not set")
        elseif(_key MATCHES "_URL$" AND NOT _value MATCHES "^https://")
            list(APPEND _errors "${_platform}: ${_key} is not an https URL: ${_value}")
        elseif(_key MATCHES "_SHA256$" AND NOT _value MATCHES "^[0-9a-f]+$")
            list(APPEND _errors "${_platform}: ${_key} is not a SHA-256 sum: ${_value}")
        elseif(_key MATCHES "_SHA256$")
            string(LENGTH "${_value}" _length)
            if(NOT _length EQUAL 64)
                list(APPEND _errors "${_platform}: ${_key} has ${_length} digits, not 64")
            endif()
        endif()
    endforeach()
    set(_runtime "${SWMMVIS_PIN_${_platform}_PYTHON_RUNTIME_URL}")
    if(NOT _runtime MATCHES "/cpython-${SWMMVIS_BASE_PYTHON_VERSION}\\.[0-9]+\\+[0-9]+-${_triple_${_platform}}-install_only\\.tar\\.gz$")
        list(APPEND _errors "${_platform}: the runtime is not the ${_triple_${_platform}} "
            "install_only build of CPython ${SWMMVIS_BASE_PYTHON_VERSION}: ${_runtime}")
    endif()
    # The license texts come from the same build's full archive.
    string(REGEX REPLACE "install_only\\.tar\\.gz$" "" _build "${_runtime}")
    set(_full "${SWMMVIS_PIN_${_platform}_PYTHON_LICENSES_URL}")
    string(FIND "${_full}" "${_build}" _at)
    if(NOT _at EQUAL 0 OR NOT _full MATCHES "-(pgo\\+lto|pgo)-full\\.tar\\.zst$")
        list(APPEND _errors "${_platform}: the license texts are not from the runtime's full "
            "archive: ${_full}")
    endif()
    foreach(_wheel NUMPY RUFF PYSIDE6 SHIBOKEN6)
        set(_url "${SWMMVIS_PIN_${_platform}_${_wheel}_WHEEL_URL}")
        if(NOT _url MATCHES "${_wheel_${_platform}}")
            list(APPEND _errors "${_platform}: the ${_wheel} wheel is not built for it: ${_url}")
        endif()
    endforeach()
    if(NOT SWMMVIS_PIN_${_platform}_NUMPY_WHEEL_URL MATCHES "-${_cp}-${_cp}-")
        list(APPEND _errors "${_platform}: the NumPy wheel is not built for ${_cp}")
    endif()
    foreach(_wheel PYSIDE6 SHIBOKEN6)
        if(NOT SWMMVIS_PIN_${_platform}_${_wheel}_WHEEL_URL MATCHES
                "-${SWMMVIS_PYSIDE6_VERSION}-cp39-abi3-")
            list(APPEND _errors "${_platform}: the ${_wheel} wheel is not ${SWMMVIS_PYSIDE6_VERSION}")
        endif()
    endforeach()
endforeach()

# The staging command's arguments pass through a Windows batch file (CMake writes a long Ninja
# custom command to one), where % starts a parameter: %2B became B on CI (2026-12-07). No URL
# holds a percent sign; GitHub serves the release assets with a literal +.
foreach(_pins cmake/RuntimePins.cmake cmake/BaseRuntime.cmake)
    file(STRINGS "${SOURCE_DIR}/${_pins}" _lines REGEX "https://[^\"]*%")
    foreach(_line IN LISTS _lines)
        string(STRIP "${_line}" _line)
        list(APPEND _errors "${_pins}: a URL holds a percent sign, which the batch file eats: ${_line}")
    endforeach()
endforeach()

# debugpy, the editor's debugger: one pure-Python wheel, the same on every platform.
if(NOT SWMMVIS_DEBUGPY_WHEEL_URL MATCHES
        "^https://.*/debugpy-${SWMMVIS_DEBUGPY_VERSION}-(py2\\.py3|py3)-none-any\\.whl$")
    list(APPEND _errors "the debugpy wheel is not the pure-Python ${SWMMVIS_DEBUGPY_VERSION} "
        "wheel: ${SWMMVIS_DEBUGPY_WHEEL_URL}")
endif()
string(LENGTH "${SWMMVIS_DEBUGPY_WHEEL_SHA256}" _length)
if(NOT SWMMVIS_DEBUGPY_WHEEL_SHA256 MATCHES "^[0-9a-f]+$" OR NOT _length EQUAL 64)
    list(APPEND _errors "the debugpy wheel's SHA-256 is not 64 hex digits: "
        "${SWMMVIS_DEBUGPY_WHEEL_SHA256}")
endif()

# The trim rule on each wheel's PySide6 folder.
set(_core QtCore.pyi QtGui.pyi QtWidgets.pyi __init__.py _config.py _git_pyside_version.py
    py.typed support)
set(_kept_macosx_12_0_universal2 ${_core} QtCore.abi3.so QtGui.abi3.so QtWidgets.abi3.so
    libpyside6.abi3.6.9.dylib)
set(_kept_manylinux_2_28_x86_64 ${_core} QtCore.abi3.so QtGui.abi3.so QtWidgets.abi3.so
    libpyside6.abi3.so.6.9)
set(_kept_win_amd64 ${_core} QtCore.pyd QtGui.pyd QtWidgets.pyd pyside6.abi3.dll concrt140.dll
    msvcp140.dll msvcp140_1.dll msvcp140_2.dll msvcp140_codecvt_ids.dll vcruntime140.dll
    vcruntime140_1.dll)
foreach(_tag macosx_12_0_universal2 manylinux_2_28_x86_64 win_amd64)
    file(STRINGS "${SOURCE_DIR}/tests/data/pyside6-6.9.3/${_tag}.txt" _entries)
    set(_kept)
    foreach(_entry IN LISTS _entries)
        if(_entry MATCHES "${SWMMVIS_PYSIDE6_KEEP}")
            list(APPEND _kept "${_entry}")
        endif()
    endforeach()
    list(SORT _kept)
    set(_expected ${_kept_${_tag}})
    list(SORT _expected)
    if(NOT _kept STREQUAL _expected)
        list(JOIN _kept ", " _have)
        list(JOIN _expected ", " _want)
        list(APPEND _errors "the trim keeps ${_have} of the ${_tag} wheel, not ${_want}")
    endif()
endforeach()

if(_errors)
    list(JOIN _errors "\n  " _report)
    message(FATAL_ERROR "Runtime pins:\n  ${_report}")
endif()
list(LENGTH _platforms _count)
message(STATUS "Runtime pins: ${_count} platforms complete; the PySide6 trim keeps the same "
    "modules from each wheel")
