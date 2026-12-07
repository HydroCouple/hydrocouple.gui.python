# @file PySide6Keep.cmake
# @brief Which entries of the PySide6 package folder the base runtime keeps.
# @details SWMMVIS_PYSIDE6_KEEP matches the names that stay: the package core and the QtCore,
# QtGui and QtWidgets bindings (.abi3.so, or .pyd on Windows) with the pyside6 library they link
# and, on Windows, the C++ runtime the wheel ships beside them. Everything else goes, the wheel's
# own Qt included (Qt/ on macOS and Linux, Qt6*.dll on Windows). StageRuntime.cmake applies it;
# tests/check_runtime_pins.cmake checks it on each platform's wheel.
# @author Caleb Buahin <caleb.buahin@gmail.com>
# @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
# SPDX-License-Identifier: GPL-3.0-or-later

set(SWMMVIS_PYSIDE6_KEEP "^(__init__\\.py|_config\\.py|_git_pyside_version\\.py|py\\.typed|support|__pycache__|Qt(Core|Gui|Widgets)\\.(abi3\\.so|pyd|pyi)|libpyside6\\.abi3\\.(.+\\.dylib|so\\.[0-9.]+)|pyside6\\.abi3\\.dll|(msvcp140.*|vcruntime140.*|concrt140)\\.dll)$")
