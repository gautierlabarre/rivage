# SPDX-FileCopyrightText: 2026 Gautier LABARRE
# SPDX-License-Identifier: GPL-3.0-or-later

# Usage: cmake -DMETADATA=<metadata.json> -DMETAINFO=<*.metainfo.xml> -DEXPECTED=<version> -P check_plasmoid_version.cmake
file(READ "${METADATA}" json)
string(JSON version GET "${json}" KPlugin Version)
if(NOT version STREQUAL EXPECTED)
    message(FATAL_ERROR "metadata.json says ${version}, the project version is ${EXPECTED}")
endif()

file(READ "${METAINFO}" xml)
if(NOT xml MATCHES "<release version=\"${EXPECTED}\"")
    message(FATAL_ERROR "the AppStream metainfo has no release ${EXPECTED} first: add it before changing the version")
endif()
