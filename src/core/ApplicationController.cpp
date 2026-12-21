// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 CouchPlay Contributors

#include "ApplicationController.h"

#include <KLocalizedString>

ApplicationController::ApplicationController(QObject *parent)
    : QObject(parent)
    , m_settingsManager(new SettingsManager(this))
    , m_deviceManager(new DeviceManager(this))
    , m_sessionManager(new SessionManager(this))
    , m_playerStore(new PlayerStore(this))
    , m_hostStatus(new HostStatus(this))
    , m_monitorManager(new MonitorManager(this))
    , m_heroicConfigManager(new HeroicConfigManager(this))
    , m_steamConfigManager(new SteamConfigManager(this))
    , m_presetManager(new PresetManager(this))
    , m_steamShortcutManager(new SteamShortcutManager(this))
    , m_audioManager(new AudioManager(this))
    , m_updateChecker(new UpdateChecker(this))
    , m_sessionRunner(new SessionRunner(this))
    , m_pairingSession(new PairingSession(this))
{
    wireManagers();
    m_shutdownTimer.setSingleShot(true);
    m_shutdownTimer.setInterval(30000);
    connect(&m_shutdownTimer, &QTimer::timeout, this, [this]() {
        requestExit(0);
    });
}

ApplicationController::~ApplicationController()
{
    // Runtime owners must die before their injected dependencies. Normal shutdown
    // already drained them; their destructors remain the fallback on a forced exit.
    disconnect(m_pairingSession, nullptr, this, nullptr);
    disconnect(m_sessionRunner, nullptr, this, nullptr);
    delete m_pairingSession;
    delete m_sessionRunner;
}

void ApplicationController::wireManagers()
{
    m_deviceManager->setSettingsManager(m_settingsManager);
    m_sessionManager->setPresetManager(m_presetManager);
    m_presetManager->setHeroicConfigManager(m_heroicConfigManager);
    m_presetManager->setSteamConfigManager(m_steamConfigManager);
    m_steamShortcutManager->setSessionManager(m_sessionManager);

    m_sessionRunner->setSessionManager(m_sessionManager);
    m_sessionRunner->setDeviceManager(m_deviceManager);
    m_sessionRunner->setPlayerStore(m_playerStore);
    m_sessionRunner->setPresetManager(m_presetManager);
    m_sessionRunner->setSteamConfigManager(m_steamConfigManager);
    m_sessionRunner->setHeroicConfigManager(m_heroicConfigManager);
    m_sessionRunner->setSettingsManager(m_settingsManager);
    m_sessionRunner->setMonitorManager(m_monitorManager);

    m_pairingSession->setSessionManager(m_sessionManager);
    m_pairingSession->setSessionRunner(m_sessionRunner);
    m_pairingSession->setSettingsManager(m_settingsManager);

    connect(m_sessionManager, &SessionManager::errorOccurred, this, &ApplicationController::errorOccurred);
    connect(m_sessionRunner, &SessionRunner::errorOccurred, this, &ApplicationController::errorOccurred);
    connect(m_monitorManager, &MonitorManager::monitorsChanged, this, &ApplicationController::updateDefaultRefreshRate);
    updateDefaultRefreshRate();

    connect(m_deviceManager,
            &DeviceManager::deviceAssigned,
            this,
            [this](int, int instanceIndex, int previousInstanceIndex) {
                updateDeviceAssignment(instanceIndex);
                if (previousInstanceIndex != instanceIndex) {
                    updateDeviceAssignment(previousInstanceIndex);
                }
            });
    connect(m_sessionManager, &SessionManager::profileLoaded, this, [this](const QVariantMap &devices) {
        m_deviceManager->unassignAll();
        for (auto it = devices.cbegin(); it != devices.cend(); ++it) {
            const QVariantMap info = it.value().toMap();
            const QStringList stableIds = info.value(QStringLiteral("stableIds")).toStringList();
            if (!stableIds.isEmpty()) {
                m_deviceManager->restoreAssignmentsFromStableIds(it.key().toInt(),
                                                                 stableIds,
                                                                 info.value(QStringLiteral("names")).toStringList());
            }
        }
    });

    connect(m_sessionRunner, &SessionRunner::sessionStopped, this, [this]() {
        m_exitOnStartupFailure = false;
        if (m_exitAfterActiveSession && !m_shuttingDown) {
            m_exitAfterActiveSession = false;
            requestShutdown();
        }
        finishShutdownIfIdle();
    });
    connect(m_sessionRunner, &SessionRunner::sessionStartFailed, this, [this]() {
        m_exitAfterActiveSession = false;
        if (m_exitOnStartupFailure) {
            m_exitOnStartupFailure = false;
            requestExit(1);
        }
        finishShutdownIfIdle();
    });
    // stop() changes state before it starts process teardown. Observe the settled busy
    // state on the event loop, not that transient Idle notification.
    connect(m_pairingSession,
            &PairingSession::busyChanged,
            this,
            &ApplicationController::finishShutdownIfIdle,
            Qt::QueuedConnection);
}

void ApplicationController::initialize()
{
    if (m_initialized || m_shuttingDown) {
        return;
    }
    // All consumers are wired before discovery emits changes or an automatic check completes.
    m_heroicConfigManager->detectHeroicPaths();
    m_heroicConfigManager->loadGames();
    m_steamConfigManager->refreshSourceAccounts();
    m_initialized = true;
    Q_EMIT initializedChanged();
    if (m_settingsManager->checkForUpdatesAutomatically()) {
        m_updateChecker->checkForUpdatesOnStartup();
    }
}

void ApplicationController::updateDefaultRefreshRate()
{
    const QVariantList monitors = m_monitorManager->monitorsAsVariant();
    int refreshRate = monitors.isEmpty() ? 60 : monitors.first().toMap().value(QStringLiteral("refreshRate")).toInt();
    for (const QVariant &monitor : monitors) {
        const QVariantMap info = monitor.toMap();
        if (info.value(QStringLiteral("primary")).toBool()) {
            refreshRate = info.value(QStringLiteral("refreshRate")).toInt();
            break;
        }
    }
    m_sessionManager->setDefaultRefreshRate(refreshRate);
}

void ApplicationController::updateDeviceAssignment(int instanceIndex)
{
    if (instanceIndex >= 0) {
        m_sessionManager->setInstanceDeviceStableIds(instanceIndex,
                                                     m_deviceManager->getStableIdsForInstance(instanceIndex),
                                                     m_deviceManager->getDeviceNamesForInstance(instanceIndex));
    }
}

bool ApplicationController::prepareQuickSession(int playerCount)
{
    if (m_shuttingDown || m_sessionRunner->isActive() || playerCount < 2 || playerCount > 4) {
        return false;
    }
    QStringList players;
    for (int i = 1; i <= playerCount; ++i) {
        const QString name = QStringLiteral("player%1").arg(i);
        if (!m_playerStore->exists(name) && !m_playerStore->createPlayer(name)) {
            Q_EMIT errorOccurred(i18nc("@info", "Could not create player %1", name));
            return false;
        }
        players.append(name);
    }
    m_sessionManager->newQuickSession(players);
    m_deviceManager->unassignAll();
    m_deviceManager->setInstanceCount(playerCount);
    m_deviceManager->autoAssignControllers();
    return true;
}

bool ApplicationController::handleLaunchRequest(const CommandLineRequest &request, bool initialRequest)
{
    if (!m_initialized || m_shuttingDown || m_sessionRunner->isActive() || !request.requested()) {
        return false;
    }
    const bool prepared = request.quickPlayers > 0 ? prepareQuickSession(request.quickPlayers)
                                                   : m_sessionManager->loadProfile(request.profileName);
    if (!prepared) {
        if (initialRequest) {
            requestExit(1);
        }
        return false;
    }
    if (request.quickPlayers == 0 && !request.start) {
        Q_EMIT sessionSetupRequested();
        return true;
    }

    m_exitOnStartupFailure = initialRequest;
    m_exitAfterActiveSession = request.exitAfterSession;
    m_sessionRunner->setSkipPairingCheck(request.skipPairingCheck);
    m_sessionRunner->setGameOverride(request.game.toVariant());
    m_sessionRunner->setLauncherOverride(request.launcher);
    // CLI/Steam launches have nobody to confirm a dialog: retain the warning in the log.
    const bool started = m_sessionRunner->startIgnoringStaleTools();
    m_sessionRunner->setGameOverride({});
    m_sessionRunner->setLauncherOverride({});
    if (!started) {
        m_exitAfterActiveSession = false;
        if (m_exitOnStartupFailure) {
            m_exitOnStartupFailure = false;
            requestExit(1);
        }
    }
    return started;
}

void ApplicationController::requestShutdown()
{
    if (m_shuttingDown) {
        requestExit(0);
        return;
    }
    m_shuttingDown = true;
    Q_EMIT shuttingDownChanged();
    m_shutdownTimer.start();
    m_pairingSession->stop();
    if (m_sessionRunner->isActive()) {
        m_sessionRunner->stop();
    }
    finishShutdownIfIdle();
}

void ApplicationController::finishShutdownIfIdle()
{
    if (m_shuttingDown && !m_sessionRunner->isActive() && !m_pairingSession->busy()) {
        requestExit(0);
    }
}

void ApplicationController::requestExit(int exitCode)
{
    if (m_exitRequested) {
        return;
    }
    m_exitRequested = true;
    m_shutdownTimer.stop();
    // Let terminal runner/pairing signals finish before front ends destroy the object graph.
    QTimer::singleShot(0, this, [this, exitCode]() {
        Q_EMIT exitRequested(exitCode);
    });
}
