# @file StageSwmmvis.cmake
# @brief Copy the pure-Python swmmvis package into the base runtime's site-packages.
# @details Script mode; BaseRuntime.cmake passes every value. Removes the previous copy, copies
# python/swmmvis, writes a minimal dist-info (so importlib.metadata and pip see the package) and
# compiles the bytecode, so importing swmmvis never writes into the runtime. Then writes
# CONSTRAINTS: the protected packages pinned to the versions in the base, which every
# environment's pip applies.
# @author Caleb Buahin <caleb.buahin@gmail.com>
# @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
# SPDX-License-Identifier: GPL-3.0-or-later

file(GLOB _old "${SITE}/swmmvis" "${SITE}/swmmvis-*.dist-info")
if(_old)
    file(REMOVE_RECURSE ${_old})
endif()
file(COPY "${SOURCE}/swmmvis" DESTINATION "${SITE}" PATTERN "__pycache__" EXCLUDE)
set(_info "${SITE}/swmmvis-${VERSION}.dist-info")
file(WRITE "${_info}/METADATA" "Metadata-Version: 2.1\nName: swmmvis\nVersion: ${VERSION}\n"
    "Summary: SWMMVis Automation's Python interface to the running application\n"
    "License: GPL-3.0-or-later\n")
file(WRITE "${_info}/INSTALLER" "swmmvis-build\n")
file(GLOB_RECURSE _files RELATIVE "${SITE}" "${SITE}/swmmvis/*.py")
list(SORT _files)
set(_record "")
foreach(_file IN LISTS _files)
    string(APPEND _record "${_file},,\n")
endforeach()
string(APPEND _record "swmmvis-${VERSION}.dist-info/METADATA,,\n"
    "swmmvis-${VERSION}.dist-info/INSTALLER,,\nswmmvis-${VERSION}.dist-info/RECORD,,\n")
file(WRITE "${_info}/RECORD" "${_record}")
execute_process(COMMAND "${PYTHON}" -I -m compileall -q "${SITE}/swmmvis"
    RESULT_VARIABLE _compiled)
if(NOT _compiled EQUAL 0)
    message(FATAL_ERROR "Compiling ${SITE}/swmmvis failed")
endif()
set(_pins "# SWMMVis Automation: the base runtime's protected packages. Environments cannot replace them.\n")
foreach(_name IN ITEMS openswmm swmmvis numpy pip ruff debugpy jedi_language_server
                       pyside6_essentials shiboken6)
    file(GLOB _info LIST_DIRECTORIES true "${SITE}/${_name}-*.dist-info")
    list(LENGTH _info _count)
    if(NOT _count EQUAL 1)
        message(FATAL_ERROR "Expected one ${_name} dist-info in ${SITE}, found ${_count}")
    endif()
    get_filename_component(_stem "${_info}" NAME)
    string(REGEX REPLACE "^${_name}-(.*)\\.dist-info$" "\\1" _version "${_stem}")
    string(APPEND _pins "${_name}==${_version}\n")
endforeach()
file(WRITE "${CONSTRAINTS}" "${_pins}")
file(WRITE "${STAMP}" "${VERSION}\n")
