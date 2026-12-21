# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2024 hikaps

cmake_minimum_required(VERSION 3.20)

project(couchplay VERSION 0.7.1 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find ECM (Extra CMake Modules)
find_package(ECM 6.0.0 REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake ${ECM_MODULE_PATH})

# Include KDE CMake settings
include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(ECMSetupVersion)
include(FeatureSummary)

# Setup version
ecm_setup_version(${PROJECT_VERSION}
    VARIABLE_PREFIX COUCHPLAY
    VERSION_HEADER ${CMAKE_CURRENT_BINARY_DIR}/couchplay-version.h
)

# Optional build identifier (e.g. beta-<commit>) shown next to the version so
# pre-release users can tell which build they run; version comparisons keep
# using the plain project version
set(COUCHPLAY_BUILD_ID "" CACHE STRING "Build identifier shown next to the version, e.g. beta-1a2b3c4")
if(COUCHPLAY_BUILD_ID STREQUAL "")
    set(COUCHPLAY_DISPLAY_VERSION "${PROJECT_VERSION}")
elseif(COUCHPLAY_BUILD_ID MATCHES "^[A-Za-z0-9._+-]+$")
    set(COUCHPLAY_DISPLAY_VERSION "${PROJECT_VERSION} (${COUCHPLAY_BUILD_ID})")
else()
    message(FATAL_ERROR "COUCHPLAY_BUILD_ID may only contain letters, digits, '.', '_', '+' and '-'")
endif()
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/couchplay-buildinfo.h
    CONTENT "#pragma once\n#define COUCHPLAY_DISPLAY_VERSION \"@COUCHPLAY_DISPLAY_VERSION@\"\n"
    @ONLY)

# The runtime needs Gui for screens and Widgets through KGlobalAccel, but no QML engine.
option(COUCHPLAY_BUILD_GUI "Build the Kirigami application" ON)
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets DBus Network)
find_package(KF6 6.0 REQUIRED COMPONENTS I18n GlobalAccel)

if(COUCHPLAY_BUILD_GUI)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Qml Quick QuickControls2)
    find_package(KF6 6.0 REQUIRED COMPONENTS Config Kirigami CoreAddons IconThemes QQC2DesktopStyle DBusAddons)
    add_library(CouchPlay::ConfigCore ALIAS KF6::ConfigCore)
    include(ECMFindQmlModule)
    include(ECMQmlModule)
    ecm_find_qmlmodule(org.kde.kirigami REQUIRED)
else()
    # KConfig's aggregate CMake package also requires its QML component on some distros.
    # Discover only the installed ConfigCore library/headers for QML-free consumers.
    find_package(CouchPlayConfigCore 6.0 REQUIRED)
endif()

# Build for the beta release channel: enables verbose + rotating-file logging.
# Declared before add_subdirectory(src) because that is where it is consumed.
# Prod (default) builds stay quiet (warnings only). QT_LOGGING_RULES still overrides.
option(COUCHPLAY_BETA "Build a beta release with verbose/file logging" OFF)

# Add subdirectories
add_subdirectory(src)
add_subdirectory(tools/vdisplay)
add_subdirectory(tools/padfwd)

# Enable testing
option(BUILD_TESTING "Build the testing tree." ON)
if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()

if(COUCHPLAY_BUILD_GUI)
    # Install desktop file
    install(PROGRAMS data/io.github.hikaps.couchplay.desktop
        DESTINATION ${KDE_INSTALL_APPDIR}
    )

    # Install metainfo
    install(FILES data/io.github.hikaps.couchplay.metainfo.xml
        DESTINATION ${KDE_INSTALL_METAINFODIR}
    )

    # Install icons
    install(FILES data/icons/io.github.hikaps.couchplay.png
        DESTINATION ${KDE_INSTALL_ICONDIR}/hicolor/512x512/apps
    )

    # Install Game Mode launcher script
    install(PROGRAMS scripts/couchplay-gamemode.sh
        DESTINATION ${KDE_INSTALL_BINDIR}
        RENAME couchplay-gamemode
    )
endif()

# Summary
feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)

# Linting targets (optional)
find_program(CLANG_FORMAT_EXE NAMES clang-format)
find_program(CLANG_TIDY_EXE NAMES clang-tidy)

if(CLANG_FORMAT_EXE)
    file(GLOB_RECURSE ALL_CPP_FILES
        ${CMAKE_SOURCE_DIR}/src/*.cpp
        ${CMAKE_SOURCE_DIR}/src/*.h
        ${CMAKE_SOURCE_DIR}/tools/*.c
        ${CMAKE_SOURCE_DIR}/tests/*.cpp
    )
    add_custom_target(format
        COMMAND ${CLANG_FORMAT_EXE} -i ${ALL_CPP_FILES}
        COMMENT "Running clang-format on all source files"
    )
endif()

if(CLANG_TIDY_EXE)
    file(GLOB_RECURSE SOURCE_CPP_FILES
        ${CMAKE_SOURCE_DIR}/src/core/*.cpp
        ${CMAKE_SOURCE_DIR}/tools/*.c
    )
    add_custom_target(tidy
        COMMAND ${CLANG_TIDY_EXE} -p ${CMAKE_BINARY_DIR} ${SOURCE_CPP_FILES}
        COMMENT "Running clang-tidy on source files (not tests)"
    )
endif()
