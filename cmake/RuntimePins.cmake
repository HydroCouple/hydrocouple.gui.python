# @file RuntimePins.cmake
# @brief The base Python runtime's pins and layout on each platform the plugin builds for.
# @details For each platform in SWMMVIS_RUNTIME_PLATFORMS, SWMMVIS_PIN_<platform>_<key> holds
# every key of SWMMVIS_RUNTIME_PIN_KEYS: the python-build-standalone CPython archive, the same
# build's full archive, the NumPy, ruff, PySide6 and shiboken6 wheels (URL and SHA-256), and where
# the unpacked archive puts libpython, the library the bridge links, the headers, the interpreter
# and site-packages. Only the license texts of CPython and of the libraries linked into it are
# read from the full archive; the install_only archive leaves them out. The debugpy wheel is pure
# Python, so it is one pin for every platform.
# BaseRuntime.cmake sets SWMMVIS_<key> from this build's platform;
# tests/check_runtime_pins.cmake checks that every table is complete.
# @author Caleb Buahin <caleb.buahin@gmail.com>
# @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
# SPDX-License-Identifier: GPL-3.0-or-later

set(SWMMVIS_BASE_PYTHON_VERSION "3.13")
# PySide6 runs on SWMMVis's own Qt, whose version it must equal (owner, 2026-12-06).
set(SWMMVIS_PYSIDE6_VERSION "6.9.3")
# debugpy (MIT), the editor's debugger: the pure-Python wheel on every platform. Its platform
# wheels need macOS 15 and glibc 2.34, above the runtime's floors, and pydevd runs on
# sys.monitoring on 3.12+, so the C speedups are not needed (D0 spike, 2026-12-07).
set(SWMMVIS_DEBUGPY_VERSION "1.8.22")
set(SWMMVIS_DEBUGPY_WHEEL_URL
    "https://files.pythonhosted.org/packages/56/3d/c7dc9f35bc9e22cdb53679f844bee40fd5cff871862f60595869a433400d/debugpy-1.8.22-py2.py3-none-any.whl")
set(SWMMVIS_DEBUGPY_WHEEL_SHA256
    "a9e9d3550e15ca479c59333e90845029190531f0cacfedab3b815a57bd913947")
set(SWMMVIS_RUNTIME_PLATFORMS macos_arm64 macos_x86_64 linux_x86_64 windows_x64)
set(SWMMVIS_RUNTIME_PIN_KEYS
    PYTHON_RUNTIME_URL PYTHON_RUNTIME_SHA256 PYTHON_LICENSES_URL PYTHON_LICENSES_SHA256
    NUMPY_WHEEL_URL NUMPY_WHEEL_SHA256
    RUFF_WHEEL_URL RUFF_WHEEL_SHA256 PYSIDE6_WHEEL_URL PYSIDE6_WHEEL_SHA256
    SHIBOKEN6_WHEEL_URL SHIBOKEN6_WHEEL_SHA256
    PYTHON_LIBRARY_RELATIVE PYTHON_LINK_LIBRARY_RELATIVE PYTHON_INCLUDE_RELATIVE
    PYTHON_EXECUTABLE_RELATIVE PYTHON_SITE_RELATIVE)

# swmmvis_runtime_pins(<platform> <key> <value> ...) sets SWMMVIS_PIN_<platform>_<key>.
function(swmmvis_runtime_pins platform)
    set(_pairs ${ARGN})
    while(_pairs)
        list(POP_FRONT _pairs _key _value)
        set(SWMMVIS_PIN_${platform}_${_key} "${_value}" PARENT_SCOPE)
    endwhile()
endfunction()

swmmvis_runtime_pins(macos_arm64
    PYTHON_RUNTIME_URL "https://github.com/astral-sh/python-build-standalone/releases/download/20261201/cpython-3.13.18%2B20261201-aarch64-apple-darwin-install_only.tar.gz"
    PYTHON_RUNTIME_SHA256 "2b0c3a141c5af9ea19383ecfc42fd52158e9ef74cfdaf5a18050534436bf27b1"
    PYTHON_LICENSES_URL "https://github.com/astral-sh/python-build-standalone/releases/download/20261201/cpython-3.13.18%2B20261201-aarch64-apple-darwin-pgo%2Blto-full.tar.zst"
    PYTHON_LICENSES_SHA256 "f0c9f1fd14eb4d934d5c7630a9003eabdcc6002ccaa82347709725ac0d7d10ed"
    NUMPY_WHEEL_URL "https://files.pythonhosted.org/packages/03/bd/a1a721ab8da5632c811caf56b7735646a440eddbbf6e57817ae1a900c9c9/numpy-2.5.5-cp313-cp313-macosx_14_0_arm64.whl"
    NUMPY_WHEEL_SHA256 "e0cf407a83118faf0463ade48a4533982f1737c7c58aac29e08855f7d9ad2977"
    RUFF_WHEEL_URL "https://files.pythonhosted.org/packages/ba/d4/c31391b36c729cd9fafa65b7a52a58850b99afb2b65da6be4263a53302f2/ruff-0.17.6-py3-none-macosx_11_0_arm64.whl"
    RUFF_WHEEL_SHA256 "9fbddc08577592e283c265d865e0182de6e33db185494db7b06290d989d888e5"
    PYSIDE6_WHEEL_URL "https://files.pythonhosted.org/packages/80/a9/51549844900837c70e5c89cbd840956c2533732ef4f05c2b656e35ca8182/pyside6_essentials-6.9.3-cp39-abi3-macosx_12_0_universal2.whl"
    PYSIDE6_WHEEL_SHA256 "ad3664ff0ced9f92ed7872e512c86328894d29f262e6c3400400232a36dda357"
    SHIBOKEN6_WHEEL_URL "https://files.pythonhosted.org/packages/6b/ed/eac552326349629f8c3a89b57a754a860d9665aea78c172777395905d36b/shiboken6-6.9.3-cp39-abi3-macosx_12_0_universal2.whl"
    SHIBOKEN6_WHEEL_SHA256 "e9b240828790b8e21a50e66449a5aa8b99f9b8a538c80c1a325fa04f8364985e"
    PYTHON_LIBRARY_RELATIVE "lib/libpython3.13.dylib"
    PYTHON_LINK_LIBRARY_RELATIVE "lib/libpython3.13.dylib"
    PYTHON_INCLUDE_RELATIVE "include/python3.13"
    PYTHON_EXECUTABLE_RELATIVE "bin/python3"
    PYTHON_SITE_RELATIVE "lib/python3.13/site-packages")

# PySide6 and shiboken6 are universal2 wheels, the same files as for macos_arm64.
swmmvis_runtime_pins(macos_x86_64
    PYTHON_RUNTIME_URL "https://github.com/astral-sh/python-build-standalone/releases/download/20261201/cpython-3.13.18%2B20261201-x86_64-apple-darwin-install_only.tar.gz"
    PYTHON_RUNTIME_SHA256 "2ed9f2af4634f6bf424ef4b0f931a8df5fca11c5f2bf102f1663b7c10dc5b423"
    PYTHON_LICENSES_URL "https://github.com/astral-sh/python-build-standalone/releases/download/20261201/cpython-3.13.18%2B20261201-x86_64-apple-darwin-pgo%2Blto-full.tar.zst"
    PYTHON_LICENSES_SHA256 "eceae0dfd3afa9850bf90d31cf4b889a1d70222b83a57ec39f12fcd21014a993"
    NUMPY_WHEEL_URL "https://files.pythonhosted.org/packages/9c/63/eb5311935b313926d9127ec59632cc74bdf1fa815089fba4dbee9c6dd90c/numpy-2.5.5-cp313-cp313-macosx_14_0_x86_64.whl"
    NUMPY_WHEEL_SHA256 "ac910558645a4b006f70596b450712b8564730c1b2ac10291fcedd656d321ec0"
    RUFF_WHEEL_URL "https://files.pythonhosted.org/packages/a2/ed/fd35261049920a4888ef7c787a5c27089502077a4910f6ca8f1213157d6d/ruff-0.17.6-py3-none-macosx_10_12_x86_64.whl"
    RUFF_WHEEL_SHA256 "9d44ef2140402043fd6f689ef541858b80883a8b0a02e38539ef0614ebe57d0c"
    PYSIDE6_WHEEL_URL "${SWMMVIS_PIN_macos_arm64_PYSIDE6_WHEEL_URL}"
    PYSIDE6_WHEEL_SHA256 "${SWMMVIS_PIN_macos_arm64_PYSIDE6_WHEEL_SHA256}"
    SHIBOKEN6_WHEEL_URL "${SWMMVIS_PIN_macos_arm64_SHIBOKEN6_WHEEL_URL}"
    SHIBOKEN6_WHEEL_SHA256 "${SWMMVIS_PIN_macos_arm64_SHIBOKEN6_WHEEL_SHA256}"
    PYTHON_LIBRARY_RELATIVE "lib/libpython3.13.dylib"
    PYTHON_LINK_LIBRARY_RELATIVE "lib/libpython3.13.dylib"
    PYTHON_INCLUDE_RELATIVE "include/python3.13"
    PYTHON_EXECUTABLE_RELATIVE "bin/python3"
    PYTHON_SITE_RELATIVE "lib/python3.13/site-packages")

swmmvis_runtime_pins(linux_x86_64
    PYTHON_RUNTIME_URL "https://github.com/astral-sh/python-build-standalone/releases/download/20261201/cpython-3.13.18%2B20261201-x86_64-unknown-linux-gnu-install_only.tar.gz"
    PYTHON_RUNTIME_SHA256 "74476ed07c13f985dec8d55715c71154c1b2e88c9bcd0ef3c3ed39e8e14fef0c"
    PYTHON_LICENSES_URL "https://github.com/astral-sh/python-build-standalone/releases/download/20261201/cpython-3.13.18%2B20261201-x86_64-unknown-linux-gnu-pgo%2Blto-full.tar.zst"
    PYTHON_LICENSES_SHA256 "8c200ab9c362f1644fbe385b64dff5f77afb73626c3e549071dd7e9d4d956c75"
    NUMPY_WHEEL_URL "https://files.pythonhosted.org/packages/40/d6/68dd5a83914bbcaf32b3165993f7955979916708cb0156d1e28231e18803/numpy-2.5.5-cp313-cp313-manylinux_2_27_x86_64.manylinux_2_28_x86_64.whl"
    NUMPY_WHEEL_SHA256 "824025655df929268bfe6b47ed91a00d14209a6f760847cf150be446829e1ce4"
    RUFF_WHEEL_URL "https://files.pythonhosted.org/packages/be/48/3df7d81249fd69ee6a49519b149fb5d11e13118fd7d0e8d65329a237087b/ruff-0.17.6-py3-none-manylinux_2_17_x86_64.manylinux2014_x86_64.whl"
    RUFF_WHEEL_SHA256 "aa3b08254a732acba246891089a152c47c5733dc36b8ecb76ce8602f8326e5e4"
    PYSIDE6_WHEEL_URL "https://files.pythonhosted.org/packages/85/e8/9396cf11a60f80175bb3c5c1d498d84e87b7af653ab4ea001acf821a3981/pyside6_essentials-6.9.3-cp39-abi3-manylinux_2_28_x86_64.whl"
    PYSIDE6_WHEEL_SHA256 "c70d5544e892b201a677b615156fab6a0fef865e7fc287f55a0eae00a682e83f"
    SHIBOKEN6_WHEEL_URL "https://files.pythonhosted.org/packages/be/82/c1c6932f9849bc5e75c93c38a29419505a6e3e0037261e28f3e7ecbf2751/shiboken6-6.9.3-cp39-abi3-manylinux_2_28_x86_64.whl"
    SHIBOKEN6_WHEEL_SHA256 "f3f5337a3a8fc660ba1462265bd9a2bdda9588f8d90fbc3d5ac4ce3134c11e59"
    PYTHON_LIBRARY_RELATIVE "lib/libpython3.13.so.1.0"
    PYTHON_LINK_LIBRARY_RELATIVE "lib/libpython3.13.so.1.0"
    PYTHON_INCLUDE_RELATIVE "include/python3.13"
    PYTHON_EXECUTABLE_RELATIVE "bin/python3"
    PYTHON_SITE_RELATIVE "lib/python3.13/site-packages")

# The bridge links the import library; the plugin loads the DLL.
swmmvis_runtime_pins(windows_x64
    PYTHON_RUNTIME_URL "https://github.com/astral-sh/python-build-standalone/releases/download/20261201/cpython-3.13.18%2B20261201-x86_64-pc-windows-msvc-install_only.tar.gz"
    PYTHON_RUNTIME_SHA256 "f8d22ea1ca7274e0f48910911c0082b5b0562b1dd254d1aafa56887a2b4eee10"
    PYTHON_LICENSES_URL "https://github.com/astral-sh/python-build-standalone/releases/download/20261201/cpython-3.13.18%2B20261201-x86_64-pc-windows-msvc-pgo-full.tar.zst"
    PYTHON_LICENSES_SHA256 "87ff3df2a1b7311f1fe831dc7f705c8102dd01377a44c9de9b30d9d3aa4f5969"
    NUMPY_WHEEL_URL "https://files.pythonhosted.org/packages/45/74/bb9161943fb65caf24e4bb04c788f5c7815e6cb78ac595e7f46781033c82/numpy-2.5.5-cp313-cp313-win_amd64.whl"
    NUMPY_WHEEL_SHA256 "e0608d1585557b68dcb6a70a41654f7536567960afad79d91752d2863b242b68"
    RUFF_WHEEL_URL "https://files.pythonhosted.org/packages/4b/9d/18ba9730addfc7554c70d6f171fb8dc2c08e774d9fb2b98e7946ef845c59/ruff-0.17.6-py3-none-win_amd64.whl"
    RUFF_WHEEL_SHA256 "9cd2fd9923e9806b8b6b67a3469e2258e84bd4d21e45d5a1a690afdfb9c8e57d"
    PYSIDE6_WHEEL_URL "https://files.pythonhosted.org/packages/a0/52/b558c79bc32310361a37d1e894c2251a3557daec380be5f6d2a9223e8ef3/pyside6_essentials-6.9.3-cp39-abi3-win_amd64.whl"
    PYSIDE6_WHEEL_SHA256 "21f98077c135864473089e59a6a0bd828e64c6644b3dd7267b102da4a2ee8f21"
    SHIBOKEN6_WHEEL_URL "https://files.pythonhosted.org/packages/50/be/f6bb3fc89623dd01ac67cd6be357e585ea5081536b275008b6c8d6fa7c28/shiboken6-6.9.3-cp39-abi3-win_amd64.whl"
    SHIBOKEN6_WHEEL_SHA256 "f1498176d2d5bcade7d662e1fc5143980fb008b6c78b966289d29a4ae86cd0c6"
    PYTHON_LIBRARY_RELATIVE "python313.dll"
    PYTHON_LINK_LIBRARY_RELATIVE "libs/python313.lib"
    PYTHON_INCLUDE_RELATIVE "include"
    PYTHON_EXECUTABLE_RELATIVE "python.exe"
    PYTHON_SITE_RELATIVE "Lib/site-packages")
