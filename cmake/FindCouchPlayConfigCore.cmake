# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 CouchPlay Contributors

# KConfig exports Core, Gui and Qml in one package, with unconditional Qt QML
# discovery when the distribution built ConfigQml. Core itself only exports a
# Qt Core link interface. Use the public headers/library without loading that
# aggregate package when building CouchPlay without QML.
find_path(CouchPlayConfigCore_INCLUDE_DIR
    NAMES KConfig
    PATH_SUFFIXES KF6/KConfigCore
)
find_path(CouchPlayConfigCore_VERSION_INCLUDE_DIR
    NAMES kconfig_version.h
    PATH_SUFFIXES KF6/KConfig
)
find_library(CouchPlayConfigCore_LIBRARY NAMES KF6ConfigCore)

if(CouchPlayConfigCore_VERSION_INCLUDE_DIR)
    file(STRINGS "${CouchPlayConfigCore_VERSION_INCLUDE_DIR}/kconfig_version.h" _kconfig_version_line
        REGEX "^#define KCONFIG_VERSION_STRING \"[0-9.]+\""
    )
    string(REGEX REPLACE ".*\"([0-9.]+)\".*" "\\1"
        CouchPlayConfigCore_VERSION "${_kconfig_version_line}"
    )
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(CouchPlayConfigCore
    REQUIRED_VARS CouchPlayConfigCore_LIBRARY CouchPlayConfigCore_INCLUDE_DIR
                  CouchPlayConfigCore_VERSION_INCLUDE_DIR CouchPlayConfigCore_VERSION
    VERSION_VAR CouchPlayConfigCore_VERSION
)

if(CouchPlayConfigCore_FOUND AND NOT TARGET CouchPlay::ConfigCore)
    add_library(CouchPlay::ConfigCore UNKNOWN IMPORTED)
    set_target_properties(CouchPlay::ConfigCore PROPERTIES
        IMPORTED_LOCATION "${CouchPlayConfigCore_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${CouchPlayConfigCore_VERSION_INCLUDE_DIR};${CouchPlayConfigCore_INCLUDE_DIR}"
        INTERFACE_LINK_LIBRARIES Qt6::Core
    )
endif()

mark_as_advanced(CouchPlayConfigCore_LIBRARY CouchPlayConfigCore_INCLUDE_DIR CouchPlayConfigCore_VERSION_INCLUDE_DIR)
