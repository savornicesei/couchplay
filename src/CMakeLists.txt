# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2024 hikaps

# Shared runtime: no QML engine or GUI resources required.
add_library(couchplay_core STATIC
    core/ApplicationController.cpp
    core/ApplicationController.h
    core/HomePathMapping.h
    core/DeviceManager.cpp
    core/DeviceManager.h
    core/SessionManager.cpp
    core/CommandLineOptions.cpp
    core/CommandLineOptions.h
    core/CommandLineBridge.h
    core/SignalBridge.cpp
    core/SignalBridge.h
    core/SessionManager.h
    core/LaunchTypes.h
    core/SessionRunner.cpp
    core/SessionRunner.h
    core/GamescopeInstance.cpp
    core/GamescopeInstance.h
    core/MonitorManager.cpp
    core/MonitorManager.h
    core/AudioManager.cpp
    core/AudioManager.h
    core/WindowManager.cpp
    core/WindowManager.h
    core/PresetManager.cpp
    core/PresetManager.h
    core/HeroicConfigManager.cpp
    core/HeroicConfigManager.h
    core/SteamAccountDiscovery.cpp
    core/SteamAccountDiscovery.h
    core/SteamConfigManager.cpp
    core/SteamConfigManager.h
    core/SteamShortcutManager.cpp
    core/SteamShortcutManager.h
    core/SteamShortcutsVdf.cpp
    core/SteamShortcutsVdf.h
    core/SettingsManager.cpp
    core/SettingsManager.h
    core/SunshineConfig.cpp
    core/SunshineConfig.h
    core/StreamManager.cpp
    core/StreamManager.h
    core/SunshineApiClient.cpp
    core/SunshineApiClient.h
    core/HostProcess.cpp
    core/HostProcess.h
    core/VirtualDisplayManager.cpp
    core/VirtualDisplayManager.h
    core/PairingSession.cpp
    core/PairingSession.h
    core/StreamAudio.cpp
    core/StreamAudio.h
    core/UpdateChecker.cpp
    core/UpdateChecker.h
    core/PlayerStore.cpp
    core/PlayerStore.h
    core/HostStatus.cpp
    core/HostStatus.h
    core/PadForwarder.cpp
    core/PadForwarder.h
    core/CommandVerifier.cpp
    core/CommandVerifier.h
    core/Logging.cpp
    core/Logging.h
    core/PlayerFiles.cpp
    core/PlayerFiles.h
    core/SandboxCommand.cpp
    core/SandboxCommand.h
    core/SteamCompatToolMapping.cpp
    core/SteamCompatToolMapping.h
)

# Link libraries for core library
target_link_libraries(couchplay_core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::DBus
    Qt6::Network
    KF6::I18n
    CouchPlay::ConfigCore
    KF6::GlobalAccel
)

# Include directories for core library
target_include_directories(couchplay_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/core
    ${CMAKE_CURRENT_BINARY_DIR}
    ${PROJECT_BINARY_DIR}
)

# Enable AUTOMOC for core library
set_target_properties(couchplay_core PROPERTIES
    AUTOMOC ON
)
qt_extract_metatypes(couchplay_core)

# A core-only build skips QML generation and GUI dependencies.
if(NOT COUCHPLAY_BUILD_GUI)
    return()
endif()

# Create the executable
add_executable(couchplay)

if(COUCHPLAY_BETA)
    target_compile_definitions(couchplay PRIVATE COUCHPLAY_BETA)
endif()

# Create QML module
ecm_add_qml_module(couchplay
    URI io.github.hikaps.couchplay
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/pages/HomePage.qml
        qml/pages/SessionSetupPage.qml
        qml/pages/DeviceAssignmentPage.qml
        qml/pages/ProfilesPage.qml
        qml/pages/PlayersPage.qml
        qml/components/GameSelector.qml
        qml/pages/SettingsPage.qml
        qml/components/PresetSelector.qml
        qml/components/SelectableCard.qml
        qml/components/InfoCard.qml
        qml/components/MoonlightPairingSheet.qml
        qml/components/ActionCard.qml
        qml/components/dialogs/ResetSettingsDialog.qml
        qml/components/dialogs/EditPresetDialog.qml
        qml/components/dialogs/DeletePresetDialog.qml
        qml/components/dialogs/AddPresetDialog.qml
        qml/components/dialogs/AddToSteamDialog.qml
)

# GUI-side QML registration and entry point.
target_sources(couchplay PRIVATE main.cpp qml/QmlTypes.h)
target_include_directories(couchplay PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/qml)

# Link against core library
target_link_libraries(couchplay PRIVATE
    couchplay_core
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Widgets
    KF6::CoreAddons
    KF6::IconThemes
    KF6::DBusAddons
)

# Install the main executable
install(TARGETS couchplay
    DESTINATION ${CMAKE_INSTALL_BINDIR}
)
