// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 CouchPlay Contributors

#pragma once

#include "AudioManager.h"
#include "CommandLineOptions.h"
#include "DeviceManager.h"
#include "HeroicConfigManager.h"
#include "HostStatus.h"
#include "MonitorManager.h"
#include "PairingSession.h"
#include "PlayerStore.h"
#include "PresetManager.h"
#include "SessionManager.h"
#include "SessionRunner.h"
#include "SettingsManager.h"
#include "SteamConfigManager.h"
#include "SteamShortcutManager.h"
#include "UpdateChecker.h"

#include <QObject>
#include <QTimer>

/**
 * Shared application composition. Requires a QGuiApplication and the application's
 * identity/paths to be set before construction, but does not require a QML engine.
 *
 * Construct, connect front-end notifications, then initialize(). Managers retain their
 * existing constructor-time discovery; initialize() performs the remaining catalog refreshes.
 * Call requestShutdown() while the event loop is still running and wait for exitRequested()
 * so session post-hooks and pairing teardown finish before destroying the controller.
 */
class ApplicationController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool initialized READ isInitialized NOTIFY initializedChanged)
    Q_PROPERTY(bool shuttingDown READ isShuttingDown NOTIFY shuttingDownChanged)
    Q_PROPERTY(SettingsManager *settingsManager READ settingsManager CONSTANT)
    Q_PROPERTY(DeviceManager *deviceManager READ deviceManager CONSTANT)
    Q_PROPERTY(SessionManager *sessionManager READ sessionManager CONSTANT)
    Q_PROPERTY(SessionRunner *sessionRunner READ sessionRunner CONSTANT)
    Q_PROPERTY(PairingSession *pairingSession READ pairingSession CONSTANT)
    Q_PROPERTY(PlayerStore *playerStore READ playerStore CONSTANT)
    Q_PROPERTY(HostStatus *hostStatus READ hostStatus CONSTANT)
    Q_PROPERTY(MonitorManager *monitorManager READ monitorManager CONSTANT)
    Q_PROPERTY(PresetManager *presetManager READ presetManager CONSTANT)
    Q_PROPERTY(HeroicConfigManager *heroicConfigManager READ heroicConfigManager CONSTANT)
    Q_PROPERTY(SteamConfigManager *steamConfigManager READ steamConfigManager CONSTANT)
    Q_PROPERTY(SteamShortcutManager *steamShortcutManager READ steamShortcutManager CONSTANT)
    Q_PROPERTY(AudioManager *audioManager READ audioManager CONSTANT)
    Q_PROPERTY(UpdateChecker *updateChecker READ updateChecker CONSTANT)

public:
    explicit ApplicationController(QObject *parent = nullptr);
    ~ApplicationController() override;

    bool isInitialized() const
    {
        return m_initialized;
    }
    bool isShuttingDown() const
    {
        return m_shuttingDown;
    }
    SettingsManager *settingsManager() const
    {
        return m_settingsManager;
    }
    DeviceManager *deviceManager() const
    {
        return m_deviceManager;
    }
    SessionManager *sessionManager() const
    {
        return m_sessionManager;
    }
    SessionRunner *sessionRunner() const
    {
        return m_sessionRunner;
    }
    PairingSession *pairingSession() const
    {
        return m_pairingSession;
    }
    PlayerStore *playerStore() const
    {
        return m_playerStore;
    }
    HostStatus *hostStatus() const
    {
        return m_hostStatus;
    }
    MonitorManager *monitorManager() const
    {
        return m_monitorManager;
    }
    PresetManager *presetManager() const
    {
        return m_presetManager;
    }
    HeroicConfigManager *heroicConfigManager() const
    {
        return m_heroicConfigManager;
    }
    SteamConfigManager *steamConfigManager() const
    {
        return m_steamConfigManager;
    }
    SteamShortcutManager *steamShortcutManager() const
    {
        return m_steamShortcutManager;
    }
    AudioManager *audioManager() const
    {
        return m_audioManager;
    }
    UpdateChecker *updateChecker() const
    {
        return m_updateChecker;
    }

    void initialize();
    // Initial CLI failures request exit code 1; rejected forwarded launches leave the app open.
    bool handleLaunchRequest(const CommandLineRequest &request, bool initialRequest = false);
    Q_INVOKABLE bool prepareQuickSession(int playerCount);
    // A second request or the 30-second deadline forces exit, matching the GUI's existing behavior.
    Q_INVOKABLE void requestShutdown();

Q_SIGNALS:
    void initializedChanged();
    void shuttingDownChanged();
    void errorOccurred(const QString &message);
    void sessionSetupRequested();
    void exitRequested(int exitCode);

private:
    void wireManagers();
    void updateDefaultRefreshRate();
    void updateDeviceAssignment(int instanceIndex);
    void finishShutdownIfIdle();
    void requestExit(int exitCode);

    SettingsManager *m_settingsManager;
    DeviceManager *m_deviceManager;
    SessionManager *m_sessionManager;
    PlayerStore *m_playerStore;
    HostStatus *m_hostStatus;
    MonitorManager *m_monitorManager;
    HeroicConfigManager *m_heroicConfigManager;
    SteamConfigManager *m_steamConfigManager;
    PresetManager *m_presetManager;
    SteamShortcutManager *m_steamShortcutManager;
    AudioManager *m_audioManager;
    UpdateChecker *m_updateChecker;
    SessionRunner *m_sessionRunner;
    PairingSession *m_pairingSession;
    QTimer m_shutdownTimer;
    bool m_initialized = false;
    bool m_shuttingDown = false;
    bool m_exitOnStartupFailure = false;
    bool m_exitAfterActiveSession = false;
    bool m_exitRequested = false;
};
