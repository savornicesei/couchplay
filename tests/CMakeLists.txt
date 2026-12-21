# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2025 CouchPlay Contributors

# Enable testing
enable_testing()

# WindowManager's generated KWin scripts are evaluated by QJSEngine in its test only.
find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
find_package(Qt6Qml 6.5 QUIET)

# Include directories for tests
set(TEST_INCLUDE_DIRS
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/core
    ${CMAKE_CURRENT_BINARY_DIR}
    ${PROJECT_BINARY_DIR}
)

# Function to create a test executable
function(add_couchplay_test TEST_NAME)
    add_executable(${TEST_NAME} ${TEST_NAME}.cpp)

    target_link_libraries(${TEST_NAME} PRIVATE couchplay_core Qt6::Test)

    target_include_directories(${TEST_NAME} PRIVATE ${TEST_INCLUDE_DIRS})

    # Enable automoc for QtTest
    set_target_properties(${TEST_NAME} PROPERTIES
        AUTOMOC ON
        AUTORCC ON
    )

    # Register with CTest
    add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
endfunction()



add_couchplay_test(test_applicationcontroller)
if(COUCHPLAY_BUILD_GUI)
    add_couchplay_test(test_qmlsmoke)
    ecm_add_qml_module(test_qmlsmoke
        URI io.github.hikaps.couchplay VERSION 1.0
        OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/qml/io/github/hikaps/couchplay
    )
    target_sources(test_qmlsmoke PRIVATE ../src/qml/QmlTypes.h)
    target_include_directories(test_qmlsmoke PRIVATE ../src/qml)
    target_link_libraries(test_qmlsmoke PRIVATE Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Widgets)
    target_compile_definitions(test_qmlsmoke PRIVATE TEST_QML_DIR="${PROJECT_SOURCE_DIR}/src/qml")
    set_tests_properties(test_qmlsmoke PROPERTIES ENVIRONMENT "QT_QUICK_BACKEND=software")
endif()
add_couchplay_test(test_commandlineoptions)
add_couchplay_test(test_signalbridge)
add_couchplay_test(test_logredactor)
# Add test executables
add_couchplay_test(test_steamshortcutmanager)
add_couchplay_test(test_steamregistration)
add_couchplay_test(test_steamconfigmanager)
add_couchplay_test(test_audiomanager)
add_couchplay_test(test_commandverifier)
add_couchplay_test(test_devicemanager)
add_couchplay_test(test_gamescopeinstance)
add_couchplay_test(test_heroicconfigmanager)
add_couchplay_test(test_monitormanager)
# A fractional scale makes QScreen::size() (logical) differ from the physical size, which the test checks.
set_tests_properties(test_monitormanager PROPERTIES ENVIRONMENT "QT_SCALE_FACTOR=2.5")
add_couchplay_test(test_presetmanager)
if(TARGET Qt6::Qml)
    add_couchplay_test(test_windowmanager)
    target_link_libraries(test_windowmanager PRIVATE Qt6::Qml)
else()
    message(STATUS "Skipping test_windowmanager: its KWin JavaScript checks require Qt QML")
endif()
add_couchplay_test(test_presetmanager_integration)
add_couchplay_test(test_scanapplications)
add_couchplay_test(test_sessionmanager)
add_couchplay_test(test_sessionrunner)
add_couchplay_test(test_streamaudio)
add_couchplay_test(test_streaming_config)
add_couchplay_test(test_streaming_session)
add_couchplay_test(test_pairingsession)
add_couchplay_test(test_streammanager)
add_couchplay_test(test_sunshine_api)
target_compile_definitions(test_sunshine_api PRIVATE TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
add_couchplay_test(test_sunshine_config)
add_couchplay_test(test_steamcompattoolmapping)
add_couchplay_test(test_updatechecker)
add_couchplay_test(test_virtualdisplaymanager)
add_couchplay_test(test_sandboxcommand)
add_couchplay_test(test_playerstore)
add_couchplay_test(test_playerfiles)
add_couchplay_test(test_hoststatus)
add_couchplay_test(test_logging)

# couchplay-padfwd's pure translation/chord logic (C), tested without uinput
add_executable(test_padmap
    test_padmap.cpp
    ../tools/padfwd/padmap.c
)
target_link_libraries(test_padmap PRIVATE Qt6::Core Qt6::Test)
target_include_directories(test_padmap PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tools/padfwd)
set_target_properties(test_padmap PROPERTIES AUTOMOC ON)
add_test(NAME test_padmap COMMAND test_padmap)
