// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2024 hikaps

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import io.github.hikaps.couchplay 1.0

import "pages"

Kirigami.ApplicationWindow {
    id: root

    title: i18nc("@title:window", "CouchPlay")
    minimumWidth: Kirigami.Units.gridUnit * 40
    minimumHeight: Kirigami.Units.gridUnit * 30

    required property ApplicationController applicationController

    readonly property var settingsManager: applicationController.settingsManager
    readonly property var deviceManager: applicationController.deviceManager
    readonly property var sessionManager: applicationController.sessionManager
    readonly property var sessionRunner: applicationController.sessionRunner
    readonly property var pairingSession: applicationController.pairingSession
    readonly property var playerStore: applicationController.playerStore
    readonly property var hostStatus: applicationController.hostStatus
    readonly property var monitorManager: applicationController.monitorManager
    readonly property var presetManager: applicationController.presetManager
    readonly property var heroicConfigManager: applicationController.heroicConfigManager
    readonly property var steamConfigManager: applicationController.steamConfigManager
    readonly property var steamShortcutManager: applicationController.steamShortcutManager
    readonly property var audioManager: applicationController.audioManager
    readonly property var updateChecker: applicationController.updateChecker

    onClosing: (close) => {
        close.accepted = false
        applicationController.requestShutdown()
    }

    Connections {
        target: root.applicationController
        function onErrorOccurred(message) {
            root.showPassiveNotification(message, "long")
        }
        function onSessionSetupRequested() {
            root.pushSessionSetupPage()
        }
    }

    Connections {
        target: root.deviceManager
        function onDeviceAutoRestored(name, instanceIndex) {
            root.showPassiveNotification(
                i18nc("@info", "%1 reconnected to Player %2", name, instanceIndex + 1))
        }
    }

    Connections {
        target: root.sessionRunner
        function onLibrarySharingDeferred(player) {
            root.showPassiveNotification(
                i18nc("@info", "Game library sharing for %1 starts next session: sign in to Steam now, then restart the session.", player), "long")
        }
        function onStaleToolsDetected(tools) {
            staleToolsDialog.tools = tools
            staleToolsDialog.open()
        }
        function onSessionStarted() {
            root.showPassiveNotification(
                i18nc("@info", "Session started with %1 instances", root.sessionRunner.runningInstanceCount))
        }
        function onSessionStopped() {
            root.showPassiveNotification(i18nc("@info", "Session stopped"))
        }
    }

    Kirigami.PromptDialog {
        id: staleToolsDialog
        objectName: "dialogStaleTools"
        property var tools: []
        preferredWidth: Kirigami.Units.gridUnit * 30
        title: i18nc("@title:dialog", "Steam tool update pending")
        subtitle: i18nc("@info %1 is a list of Steam tool names", "Steam on this computer has an update pending for: %1. Players may fail to launch games with a missing wineserver error until it finishes. Open Steam here, let the update complete, then start the session again.", tools.join(", "))
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action {
                objectName: "actionStartAnyway"
                text: i18nc("@action:button", "Start Anyway")
                icon.name: "media-playback-start"
                onTriggered: {
                    staleToolsDialog.close()
                    sessionRunner.startIgnoringStaleTools()
                }
            }
        ]
    }

    Connections {
        target: root.updateChecker
        // Only the automatic startup check notifies; manual checks show their result in Settings.
        function onCheckFinished(automatic, updateAvailable, latestVersion) {
            if (automatic && updateAvailable) {
                root.showPassiveNotification(
                    i18nc("@info", "CouchPlay %1 is available. Open Settings to update.", latestVersion), "long")
            }
        }
    }

    globalDrawer: Kirigami.GlobalDrawer {
        id: drawer
        title: i18nc("@title", "CouchPlay")
        titleIcon: "io.github.hikaps.couchplay"
        isMenu: false
        modal: !root.wideScreen

        actions: [
            Kirigami.Action {
                objectName: "actionHome"
                Accessible.role: Accessible.Button
                Accessible.name: i18nc("@action:button", "Home")
                Accessible.onPressAction: triggered()
                icon.name: "go-home"
                text: i18nc("@action:button", "Home")
                onTriggered: pushHomePage()
            },
            Kirigami.Action {
                objectName: "actionNewSession"
                Accessible.role: Accessible.Button
                Accessible.name: i18nc("@action:button", "New Session")
                Accessible.onPressAction: triggered()
                icon.name: "list-add"
                text: i18nc("@action:button", "New Session")
                onTriggered: pushSessionSetupPage()
            },
            Kirigami.Action {
                objectName: "actionProfiles"
                Accessible.role: Accessible.Button
                Accessible.name: i18nc("@action:button", "Profiles")
                Accessible.onPressAction: triggered()
                icon.name: "bookmark"
                text: i18nc("@action:button", "Profiles")
                onTriggered: pushProfilesPage()
            },
            Kirigami.Action {
                objectName: "actionPlayers"
                Accessible.role: Accessible.Button
                Accessible.name: i18nc("@action:button", "Players")
                Accessible.onPressAction: triggered()
                icon.name: "system-users"
                text: i18nc("@action:button", "Players")
                onTriggered: pushPlayersPage()
            },
            Kirigami.Action {
                objectName: "actionSettings"
                Accessible.role: Accessible.Button
                Accessible.name: i18nc("@action:button", "Settings")
                Accessible.onPressAction: triggered()
                icon.name: "configure"
                text: i18nc("@action:button", "Settings")
                onTriggered: pushSettingsPage()
            }
        ]
    }

    pageStack.initialPage: HomePage {
        sessionManager: root.sessionManager
        sessionRunner: root.sessionRunner
        deviceManager: root.deviceManager
        hostStatus: root.hostStatus
    }

    Component {
        id: homePage
        HomePage {}
    }

    Component {
        id: sessionSetupPage
        SessionSetupPage {}
    }

    Component {
        id: deviceAssignmentPage
        DeviceAssignmentPage {}
    }

    Component {
        id: profilesPage
        ProfilesPage {}
    }

    Component {
        id: playersPage
        PlayersPage {}
    }

    Component {
        id: settingsPage
        SettingsPage {}
    }

    function pushHomePage() {
        pageStack.clear()
        pageStack.push(homePage, {
            sessionManager: sessionManager,
            sessionRunner: sessionRunner,
            deviceManager: deviceManager,
            hostStatus: hostStatus
        })
    }

    function pushSessionSetupPage() {
        pageStack.clear()
        const page = pageStack.push(sessionSetupPage, {
            sessionManager: sessionManager,
            sessionRunner: sessionRunner,
            deviceManager: deviceManager,
            monitorManager: monitorManager,
            playerStore: playerStore,
            steamConfigManager: steamConfigManager,
            heroicConfigManager: heroicConfigManager,
            presetManager: presetManager,
            audioManager: audioManager
        })
        page.openPlayersRequested.connect(pushPlayersPage)
    }

    function pushDeviceAssignmentPage() {
        pageStack.clear()
        pageStack.push(deviceAssignmentPage, {
            deviceManager: deviceManager,
            sessionManager: sessionManager,
            instanceCount: sessionManager.instanceCount
        })
    }

    function pushProfilesPage() {
        pageStack.clear()
        pageStack.push(profilesPage, {
            sessionManager: sessionManager,
            sessionRunner: sessionRunner,
            steamShortcutManager: steamShortcutManager
        })
    }

    function pushPlayersPage() {
        pageStack.clear()
        pageStack.push(playersPage, {
            playerStore: playerStore,
            pairingSession: pairingSession,
            sessionRunner: sessionRunner
        })
    }

    function pushSettingsPage() {
        pageStack.clear()
        pageStack.push(settingsPage, {
            sessionRunner: sessionRunner,
            presetManager: presetManager,
            steamConfigManager: steamConfigManager,
            settingsManager: settingsManager,
            heroicConfigManager: heroicConfigManager,
            audioManager: audioManager,
            updateChecker: updateChecker
        })
    }
}
