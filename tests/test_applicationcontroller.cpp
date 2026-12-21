// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 CouchPlay Contributors

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QPointer>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <memory>
#include <vector>

#define private public
#include "DeviceManager.h"
#include "GamescopeInstance.h"
#undef private
#include "ApplicationController.h"

namespace
{
class EnvironmentGuard
{
public:
    explicit EnvironmentGuard(const char *name)
        : m_name(name)
        , m_value(qgetenv(name))
        , m_wasSet(qEnvironmentVariableIsSet(name))
    {
    }
    ~EnvironmentGuard()
    {
        if (m_wasSet) {
            qputenv(m_name.constData(), m_value);
        } else {
            qunsetenv(m_name.constData());
        }
    }

private:
    QByteArray m_name;
    QByteArray m_value;
    bool m_wasSet;
};

bool writeFile(const QString &path, const QByteArray &contents, bool executable = false)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) || file.write(contents) != contents.size()) {
        return false;
    }
    file.close();
    return !executable || file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

class FakeInstance : public GamescopeInstance
{
public:
    using GamescopeInstance::GamescopeInstance;

    ~FakeInstance() override
    {
        stop();
    }

    bool start(const QVariantMap &config, int index, const QList<SandboxMount> &) override
    {
        m_index = index;
        m_player = config.value(QStringLiteral("player")).toString();
        m_process.start(QStringLiteral("sleep"), {QStringLiteral("30")});
        if (!m_process.waitForStarted(3000)) {
            return false;
        }
        m_launched = true;
        Q_EMIT started();
        return true;
    }

    void stop(int = 5000) override
    {
        if (!m_launched) {
            return;
        }
        m_stopping = true;
        m_process.kill();
        m_process.waitForFinished(2000);
        m_launched = false;
        m_stopping = false;
        Q_EMIT stopped();
    }
};
}

class TestApplicationController : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_home = std::make_unique<QTemporaryDir>();
        QVERIFY(m_home->isValid());
        for (const char *name : {"HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "FLATPAK_ID"}) {
            m_environment.push_back(std::make_unique<EnvironmentGuard>(name));
        }
        qputenv("HOME", m_home->path().toUtf8());
        qputenv("XDG_CONFIG_HOME", m_home->filePath(QStringLiteral("config")).toUtf8());
        qputenv("XDG_DATA_HOME", m_home->filePath(QStringLiteral("data")).toUtf8());
        qputenv("XDG_CACHE_HOME", m_home->filePath(QStringLiteral("cache")).toUtf8());
        qunsetenv("FLATPAK_ID");
        QVERIFY(QDir().mkpath(m_home->filePath(QStringLiteral("config"))));
        SettingsManager settings;
        settings.setCheckForUpdatesAutomatically(false);

        const QString pad = m_home->filePath(QStringLiteral("padfwd"));
        QVERIFY(writeFile(pad, "#!/bin/sh\necho 'ready /dev/input/event90'\nwhile read line; do :; done\n", true));
        PadForwarder::setProgramOverrideForTesting(pad);
        m_controller = std::make_unique<ApplicationController>();
        m_controller->deviceManager()->setHotplugEnabled(false);
        m_controller->sessionRunner()->setToolFinderForTesting([](const QString &name) {
            return QStringLiteral("/usr/bin/") + name;
        });
        m_controller->sessionRunner()->setInstanceFactory([](QObject *parent) {
            return new FakeInstance(parent);
        });
    }

    void cleanup()
    {
        m_controller.reset();
        PadForwarder::setProgramOverrideForTesting({});
        m_environment.clear();
        m_home.reset();
    }

    void initializesOnceWithoutQml()
    {
        QVERIFY(!m_controller->isInitialized());
        QSignalSpy initialized(m_controller.get(), &ApplicationController::initializedChanged);
        QSignalSpy presets(m_controller->presetManager(), &PresetManager::presetsChanged);
        m_controller->initialize();
        QVERIFY(m_controller->isInitialized());
        QCOMPARE(initialized.count(), 1);
        const int refreshCount = presets.count();
        m_controller->initialize();
        QCOMPARE(initialized.count(), 1);
        QCOMPARE(presets.count(), refreshCount);
        QVERIFY(!m_controller->presetManager()->presets().isEmpty());

        const QVariantList monitors = m_controller->monitorManager()->monitorsAsVariant();
        int expectedHz =
            monitors.isEmpty() ? 60 : monitors.first().toMap().value(QStringLiteral("refreshRate")).toInt();
        for (const QVariant &monitor : monitors) {
            if (monitor.toMap().value(QStringLiteral("primary")).toBool()) {
                expectedHz = monitor.toMap().value(QStringLiteral("refreshRate")).toInt();
                break;
            }
        }
        QCOMPARE(m_controller->sessionManager()->defaultRefreshRate(), qBound(30, expectedHz, 240));
    }

    void composesOneOwnedGraph()
    {
        auto *runner = m_controller->sessionRunner();
        QCOMPARE(runner->sessionManager(), m_controller->sessionManager());
        QCOMPARE(runner->deviceManager(), m_controller->deviceManager());
        QCOMPARE(runner->playerStore(), m_controller->playerStore());
        QCOMPARE(runner->presetManager(), m_controller->presetManager());
        QCOMPARE(runner->steamConfigManager(), m_controller->steamConfigManager());
        QCOMPARE(runner->heroicConfigManager(), m_controller->heroicConfigManager());
        QCOMPARE(runner->settingsManager(), m_controller->settingsManager());
        QCOMPARE(runner->monitorManager(), m_controller->monitorManager());
        QCOMPARE(m_controller->sessionManager()->presetManager(), m_controller->presetManager());
        QCOMPARE(m_controller->deviceManager()->settingsManager(), m_controller->settingsManager());
        QCOMPARE(m_controller->steamShortcutManager()->sessionManager(), m_controller->sessionManager());
        QCOMPARE(m_controller->pairingSession()->sessionRunner(), runner);
        QCOMPARE(m_controller->pairingSession()->sessionManager(), m_controller->sessionManager());
        QCOMPARE(m_controller->pairingSession()->settingsManager(), m_controller->settingsManager());
        const auto managers = m_controller->findChildren<QObject *>(QString(), Qt::FindDirectChildrenOnly);
        QCOMPARE(managers.size(), 14);
        QList<QPointer<QObject>> owned;
        for (QObject *manager : managers) {
            owned.append(manager);
        }
        m_controller.reset();
        for (const auto &manager : owned) {
            QVERIFY(manager.isNull());
        }
    }

    void quickSessionCreatesPlayersAndAssignsControllers()
    {
        m_controller->initialize();
        auto *devices = m_controller->deviceManager();
        devices->m_devices = {device(90, "pad-one"), device(91, "pad-two")};
        QVERIFY(m_controller->prepareQuickSession(2));
        QVERIFY(m_controller->playerStore()->exists(QStringLiteral("player1")));
        QVERIFY(m_controller->playerStore()->exists(QStringLiteral("player2")));
        QCOMPARE(devices->getStableIdsForInstance(0), QStringList{QStringLiteral("pad-one")});
        QCOMPARE(devices->getStableIdsForInstance(1), QStringList{QStringLiteral("pad-two")});
        const auto profile = m_controller->sessionManager()->currentProfile();
        QCOMPARE(profile.instances.at(0).deviceStableIds, QStringList{QStringLiteral("pad-one")});
        QVERIFY(profile.instances.at(0).presetId.isEmpty());
        QVERIFY(!m_controller->prepareQuickSession(5));
    }

    void restoresProfilesAndTracksDeviceMoves()
    {
        m_controller->initialize();
        auto *devices = m_controller->deviceManager();
        auto *sessions = m_controller->sessionManager();
        devices->m_devices = {device(90, "pad-one"), device(91, "pad-two")};
        sessions->setInstanceDeviceStableIds(0, {QStringLiteral("pad-one")}, {QStringLiteral("First pad")});
        sessions->setInstanceDeviceStableIds(1, {QStringLiteral("missing-pad")}, {QStringLiteral("Offline pad")});
        QVERIFY(sessions->saveProfile(QStringLiteral("Controllers")));
        // Device edits auto-save an open profile. Switch to an unsaved session before
        // arranging different runtime assignments, so the saved fixture stays intact.
        sessions->newSession();
        QVERIFY(devices->assignDevice(91, 0));
        CommandLineRequest request;
        request.profileName = QStringLiteral("Controllers");
        QSignalSpy setup(m_controller.get(), &ApplicationController::sessionSetupRequested);
        QVERIFY(m_controller->handleLaunchRequest(request));
        QCOMPARE(setup.count(), 1);
        QCOMPARE(devices->getStableIdsForInstance(0), QStringList{QStringLiteral("pad-one")});
        QCOMPARE(devices->pendingDevicesAsVariant().first().toMap().value(QStringLiteral("stableId")).toString(),
                 QStringLiteral("missing-pad"));
        QVERIFY(devices->assignDevice(90, 1));
        QVERIFY(sessions->currentProfile().instances.at(0).deviceStableIds.isEmpty());
        QCOMPARE(sessions->currentProfile().instances.at(1).deviceStableIds, QStringList{QStringLiteral("pad-one")});
    }

    void missingProfileReportsErrorWithoutExitingForwardedRequest()
    {
        m_controller->initialize();
        QSignalSpy errors(m_controller.get(), &ApplicationController::errorOccurred);
        QSignalSpy exit(m_controller.get(), &ApplicationController::exitRequested);
        CommandLineRequest request;
        request.profileName = QStringLiteral("Absent");
        QVERIFY(!m_controller->handleLaunchRequest(request));
        QCOMPARE(errors.count(), 1);
        QCoreApplication::processEvents();
        QVERIFY(exit.isEmpty());
        QVERIFY(!m_controller->handleLaunchRequest(request, true));
        QTRY_COMPARE(exit.count(), 1);
        QCOMPARE(exit.first().first().toInt(), 1);
    }

    void startupFailure_data()
    {
        QTest::addColumn<bool>("initial");
        QTest::newRow("initial") << true;
        QTest::newRow("forwarded") << false;
    }

    void startupFailure()
    {
        QFETCH(bool, initial);
        configureSession();
        const QString pre = m_home->filePath(QStringLiteral("pre"));
        QVERIFY(writeFile(pre, "#!/bin/sh\nexit 7\n", true));
        m_controller->sessionManager()->setPreSessionExecutable(pre);
        QVERIFY(m_controller->sessionManager()->saveProfile(QStringLiteral("Fail")));
        CommandLineRequest request;
        request.profileName = QStringLiteral("Fail");
        request.start = true;
        request.exitAfterSession = true;
        QSignalSpy exit(m_controller.get(), &ApplicationController::exitRequested);
        QSignalSpy failed(m_controller->sessionRunner(), &SessionRunner::sessionStartFailed);
        QSignalSpy errors(m_controller.get(), &ApplicationController::errorOccurred);
        QVERIFY(m_controller->handleLaunchRequest(request, initial));
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(!m_controller->sessionRunner()->isActive());
        QVERIFY(!errors.isEmpty());
        if (initial) {
            QTRY_COMPARE(exit.count(), 1);
            QCOMPARE(exit.first().first().toInt(), 1);
        } else {
            QCoreApplication::processEvents();
            QVERIFY(exit.isEmpty());
            m_controller->sessionManager()->setPreSessionExecutable({});
            QVERIFY(m_controller->sessionRunner()->start());
            m_controller->sessionRunner()->stop();
            QTRY_VERIFY(!m_controller->sessionRunner()->isActive());
            QCoreApplication::processEvents();
            QVERIFY(exit.isEmpty());
        }
    }

    void launchOverridesAreTransientAndBusyRequestsAreRejected()
    {
        configureSession();
        auto *sessions = m_controller->sessionManager();
        sessions->setInstancePreset(0, {});
        sessions->setInstancePreset(1, {});
        QVERIFY(sessions->saveProfile(QStringLiteral("Launch")));
        CommandLineRequest request;
        request.profileName = QStringLiteral("Launch");
        request.start = true;
        request.launcher = m_preset;
        request.skipPairingCheck = true;
        QVERIFY(m_controller->handleLaunchRequest(request));
        QVERIFY(m_controller->sessionRunner()->isActive());
        QVERIFY(m_controller->sessionRunner()->launcherOverride().isEmpty());
        QVERIFY(GameSelection::fromVariant(m_controller->sessionRunner()->gameOverride()).isEmpty());
        QVERIFY(m_controller->sessionRunner()->skipPairingCheck());
        QVERIFY(sessions->currentProfile().instances.at(0).presetId.isEmpty());
        request.profileName = QStringLiteral("Absent");
        QVERIFY(!m_controller->handleLaunchRequest(request));
        QCOMPARE(sessions->currentProfileName(), QStringLiteral("Launch"));
        QSignalSpy exit(m_controller.get(), &ApplicationController::exitRequested);
        m_controller->requestShutdown();
        QTRY_COMPARE(exit.count(), 1);
        QVERIFY(!m_controller->sessionRunner()->isActive());
    }

    void shutdownWaitsForPostHook_data()
    {
        QTest::addColumn<bool>("exitAfterSession");
        QTest::newRow("window-close") << false;
        QTest::newRow("cli-exit-after-session") << true;
    }

    void shutdownWaitsForPostHook()
    {
        QFETCH(bool, exitAfterSession);
        configureSession();
        const QString post = m_home->filePath(QStringLiteral("post"));
        const QString gate = m_home->filePath(QStringLiteral("gate"));
        const QString started = m_home->filePath(QStringLiteral("post-started"));
        QVERIFY(writeFile(post,
                          "#!/bin/sh\ntouch '" + started.toUtf8() + "'\nwhile [ ! -e '" + gate.toUtf8()
                              + "' ]; do sleep 0.05; done\n",
                          true));
        m_controller->sessionManager()->setPostSessionExecutable(post);
        QVERIFY(m_controller->sessionManager()->saveProfile(QStringLiteral("Shutdown")));
        CommandLineRequest request;
        request.profileName = QStringLiteral("Shutdown");
        request.start = true;
        request.exitAfterSession = exitAfterSession;
        QSignalSpy exit(m_controller.get(), &ApplicationController::exitRequested);
        QSignalSpy stopped(m_controller->sessionRunner(), &SessionRunner::sessionStopped);
        QVERIFY(m_controller->handleLaunchRequest(request, true));
        if (exitAfterSession) {
            m_controller->sessionRunner()->stop();
        } else {
            m_controller->requestShutdown();
        }
        QTRY_VERIFY(QFile::exists(started));
        QVERIFY(m_controller->sessionRunner()->isActive());
        QVERIFY(stopped.isEmpty());
        QVERIFY(exit.isEmpty());
        QVERIFY(writeFile(gate, {}));
        QTRY_COMPARE(exit.count(), 1);
        QCOMPARE(stopped.count(), 1);
        QCOMPARE(exit.first().first().toInt(), 0);
        QVERIFY(!m_controller->sessionRunner()->isActive());
    }

    void shutdownCancelsStartup()
    {
        configureSession();
        const QString pre = m_home->filePath(QStringLiteral("pre"));
        QVERIFY(writeFile(pre, "#!/bin/sh\nexec sleep 30\n", true));
        m_controller->sessionManager()->setPreSessionExecutable(pre);
        QVERIFY(m_controller->sessionRunner()->start());
        QVERIFY(m_controller->sessionRunner()->isActive());
        QVERIFY(!m_controller->sessionRunner()->isRunning());
        QSignalSpy exit(m_controller.get(), &ApplicationController::exitRequested);
        m_controller->requestShutdown();
        QTRY_COMPARE(exit.count(), 1);
        QVERIFY(!m_controller->sessionRunner()->isActive());
        QVERIFY(!m_controller->prepareQuickSession(2));
    }

    void secondShutdownRequestForcesExit()
    {
        configureSession();
        const QString post = m_home->filePath(QStringLiteral("post"));
        QVERIFY(writeFile(post, "#!/bin/sh\nexec sleep 30\n", true));
        m_controller->sessionManager()->setPostSessionExecutable(post);
        QVERIFY(m_controller->sessionRunner()->start());
        QSignalSpy exit(m_controller.get(), &ApplicationController::exitRequested);
        m_controller->requestShutdown();
        QVERIFY(m_controller->sessionRunner()->isActive());
        QVERIFY(exit.isEmpty());
        m_controller->requestShutdown();
        QTRY_COMPARE(exit.count(), 1);
        QCOMPARE(exit.first().first().toInt(), 0);
        // The second request bypasses the unfinished post-hook; explicitly reap it in the test.
        QVERIFY(m_controller->sessionRunner()->isActive());
        m_controller->sessionRunner()->stop();
        QTRY_VERIFY(!m_controller->sessionRunner()->isActive());
    }

    void shutdownWaitsForPairingProcesses()
    {
        m_controller->initialize();
        auto *pairing = m_controller->pairingSession();
        const QString display = m_home->filePath(QStringLiteral("vdisplay"));
        QVERIFY(writeFile(display, "#!/bin/sh\necho 'READY 1'\nexec sleep 30\n", true));
        pairing->setVirtualDisplayProgramOverride(display);
        pairing->setScreenLookup(
            [](const QString &name, const QSize &size, const QSet<QString> &, QString *output, QRect *geometry) {
                *output = name;
                *geometry = QRect(QPoint(5000, 0), size);
                return true;
            });
        const QString sunshine = m_home->filePath(QStringLiteral("sunshine"));
        QVERIFY(writeFile(sunshine,
                          "#!/bin/sh\nconf=\"$1\"\ndir=$(dirname \"$conf\")\n"
                          "if [ \"$2\" = --creds ]; then echo '{}' > \"$dir/credentials.json\"; exit 0; fi\n"
                          "log=$(sed -n 's/^log_path = //p' \"$conf\")\n"
                          "echo 'Info: Configuration UI available at [https://localhost:48020]' >> \"$log\"\n"
                          "trap '' TERM\nexec sleep 30\n",
                          true));
        pairing->setSunshineProgramOverride(sunshine);
        pairing->start(QStringLiteral("player1"));
        QTRY_COMPARE_WITH_TIMEOUT(pairing->state(), PairingSession::Ready, 5000);
        QSignalSpy exit(m_controller.get(), &ApplicationController::exitRequested);
        bool busyAtExit = true;
        connect(m_controller.get(), &ApplicationController::exitRequested, this, [&]() {
            busyAtExit = pairing->busy() || pairing->streamManager()->hasOwnedPids();
        });
        m_controller->requestShutdown();
        QVERIFY(exit.isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(exit.count(), 1, 10000);
        QVERIFY(!busyAtExit);
        QVERIFY(!pairing->virtualDisplays()->hasDisplays());
    }

private:
    static InputDevice device(int eventNumber, const char *stableId)
    {
        InputDevice result;
        result.eventNumber = eventNumber;
        result.stableId = QString::fromLatin1(stableId);
        result.name = result.stableId;
        result.type = QStringLiteral("controller");
        return result;
    }

    void configureSession()
    {
        m_controller->initialize();
        QVERIFY(m_controller->prepareQuickSession(2));
        m_preset = m_controller->presetManager()->addCustomPreset(QStringLiteral("Test game"),
                                                                  QStringLiteral("/usr/bin/true"));
        QVERIFY(!m_preset.isEmpty());
        for (int i = 0; i < 2; ++i) {
            m_controller->sessionManager()->setInstancePreset(i, m_preset);
        }
    }

    std::vector<std::unique_ptr<EnvironmentGuard>> m_environment;
    std::unique_ptr<QTemporaryDir> m_home;
    std::unique_ptr<ApplicationController> m_controller;
    QString m_preset;
};

// Qt Test chooses QGuiApplication through the core's Gui dependency; no QML linkage or engine.
QTEST_MAIN(TestApplicationController)
#include "test_applicationcontroller.moc"
