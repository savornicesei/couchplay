// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 CouchPlay Contributors

#include "ApplicationController.h"
#include "WindowManager.h"

#include <KLocalizedContext>
#include <KLocalizedString>
#include <QApplication>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlIncubationController>
#include <QQuickStyle>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QWindow>

#include <memory>
#include <optional>

class TestQmlSmoke : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        // Only this test process uses these paths. No live desktop settings or players are touched.
        QVERIFY(m_home.isValid());
        for (const char *name : {"HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "FLATPAK_ID"}) {
            m_environment.insert(name,
                                 qEnvironmentVariableIsSet(name) ? std::optional<QByteArray>(qgetenv(name))
                                                                 : std::nullopt);
        }
        qputenv("HOME", m_home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", m_home.filePath(QStringLiteral("config")).toUtf8());
        qputenv("XDG_DATA_HOME", m_home.filePath(QStringLiteral("data")).toUtf8());
        qputenv("XDG_CACHE_HOME", m_home.filePath(QStringLiteral("cache")).toUtf8());
        qunsetenv("FLATPAK_ID");
        KLocalizedString::setApplicationDomain("couchplay");
        QQuickStyle::setStyle(QStringLiteral("Basic"));
        SettingsManager settings;
        settings.setCheckForUpdatesAutomatically(false);
    }

    void cleanupTestCase()
    {
        for (auto it = m_environment.cbegin(); it != m_environment.cend(); ++it) {
            if (it.value()) {
                qputenv(it.key().constData(), *it.value());
            } else {
                qunsetenv(it.key().constData());
            }
        }
    }

    void init()
    {
        m_controller = std::make_unique<ApplicationController>();
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_engine->rootContext()->setContextObject(new KLocalizedContext(m_engine.get()));
        m_engine->setInitialProperties(
            {{QStringLiteral("applicationController"), QVariant::fromValue(m_controller.get())}});
        m_engine->load(QUrl::fromLocalFile(QStringLiteral(TEST_QML_DIR "/Main.qml")));
        QVERIFY2(!m_engine->rootObjects().isEmpty(), "The real Main.qml must load with the GUI foreign registrations");
        m_root = m_engine->rootObjects().first();
        auto *window = qobject_cast<QWindow *>(m_root);
        QVERIFY(window);
        window->resize(1280, 800);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QVERIFY(m_engine->incubationController());
        QTRY_COMPARE(m_engine->incubationController()->incubatingObjectCount(), 0);
        m_controller->initialize();
    }

    void cleanup()
    {
        m_root = nullptr;
        m_engine.reset();
        m_controller.reset();
    }

    void injectedManagersAndNavigation()
    {
        QCOMPARE(m_root->property("sessionManager").value<QObject *>(), m_controller->sessionManager());
        QCOMPARE(m_root->property("sessionRunner").value<QObject *>(), m_controller->sessionRunner());
        QCOMPARE(m_root->property("pairingSession").value<QObject *>(), m_controller->pairingSession());
        for (const char *method : {"pushHomePage",
                                   "pushSessionSetupPage",
                                   "pushProfilesPage",
                                   "pushPlayersPage",
                                   "pushSettingsPage",
                                   "pushDeviceAssignmentPage"}) {
            QVERIFY(QMetaObject::invokeMethod(m_root, method));
            QTRY_COMPARE(m_engine->incubationController()->incubatingObjectCount(), 0);
            QVERIFY(m_root->findChildren<PresetManager *>().isEmpty());
        }
        // Navigating does not create another controller or replace the injected managers.
        QCOMPARE(m_root->property("sessionManager").value<QObject *>(), m_controller->sessionManager());
    }

    void enumAndSingletonRegistration()
    {
        QQmlComponent component(m_engine.get());
        component.setData(
            "import QtQml\nimport io.github.hikaps.couchplay 1.0\n"
            "QtObject { property int ready: PairingSession.Ready; property var windows: WindowManager }",
            QUrl());
        std::unique_ptr<QObject> object(component.create());
        QVERIFY2(object, qPrintable(component.errorString()));
        QCOMPARE(object->property("ready").toInt(), int(PairingSession::Ready));
        auto *windowManager = object->property("windows").value<WindowManager *>();
        QVERIFY(windowManager);
        QCOMPARE(windowManager,
                 m_engine->singletonInstance<WindowManager *>("io.github.hikaps.couchplay", "WindowManager"));
        QPointer<WindowManager> lifetime(windowManager);
        object.reset();
        m_engine.reset();
        QVERIFY(lifetime.isNull());
    }

    void profileEditingAndLaunchErrors()
    {
        auto *sessions = m_controller->sessionManager();
        sessions->setCurrentLayout(QStringLiteral("vertical"));
        QVERIFY(sessions->saveProfile(QStringLiteral("GUI smoke")));
        sessions->setCurrentLayout(QStringLiteral("horizontal"));
        CommandLineRequest request;
        request.profileName = QStringLiteral("GUI smoke");
        QVERIFY(m_controller->handleLaunchRequest(request));
        QCOMPARE(sessions->currentLayout(), QStringLiteral("vertical"));
        // The edit-only request navigates through Main.qml's controller connection.
        QObject *stack = m_root->property("pageStack").value<QObject *>();
        QVERIFY(stack);
        QObject *page = stack->property("currentItem").value<QObject *>();
        QVERIFY(page);
        QCOMPARE(page->property("sessionManager").value<QObject *>(), sessions);

        m_controller->sessionRunner()->setToolFinderForTesting([](const QString &) {
            return QString();
        });
        QSignalSpy errors(m_controller.get(), &ApplicationController::errorOccurred);
        QVERIFY(!m_controller->sessionRunner()->start());
        QVERIFY(!errors.isEmpty());
        m_controller->sessionRunner()->stop();
        QVERIFY(!m_controller->sessionRunner()->isActive());
    }

    void staleToolDialogRemainsInteractive()
    {
        QObject *dialog = m_root->findChild<QObject *>(QStringLiteral("dialogStaleTools"));
        QVERIFY(dialog);
        Q_EMIT m_controller->sessionRunner()->staleToolsDetected({QStringLiteral("Proton smoke")});
        QTRY_VERIFY(dialog->property("visible").toBool());
        QVERIFY(dialog->property("subtitle").toString().contains(QStringLiteral("Proton smoke")));
        QObject *startAnyway = m_root->findChild<QObject *>(QStringLiteral("actionStartAnyway"));
        QVERIFY(startAnyway);
        m_controller->sessionRunner()->setToolFinderForTesting([](const QString &) {
            return QString();
        });
        QSignalSpy errors(m_controller.get(), &ApplicationController::errorOccurred);
        QVERIFY(QMetaObject::invokeMethod(startAnyway, "trigger"));
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QVERIFY(!errors.isEmpty());
    }

    void pairingAndWindowShutdown()
    {
        QVERIFY(QMetaObject::invokeMethod(m_root, "pushPlayersPage"));
        auto *pairing = m_controller->pairingSession();
        pairing->start(QString());
        QCOMPARE(pairing->state(), PairingSession::Failed);
        QSignalSpy exit(m_controller.get(), &ApplicationController::exitRequested);
        auto *window = qobject_cast<QWindow *>(m_root);
        QVERIFY(window);
        window->close();
        QTRY_COMPARE(exit.count(), 1);
        QCOMPARE(exit.first().first().toInt(), 0);
        QCOMPARE(pairing->state(), PairingSession::Idle);
        QVERIFY(!pairing->busy());
    }

private:
    QTemporaryDir m_home;
    QMap<QByteArray, std::optional<QByteArray>> m_environment;
    std::unique_ptr<ApplicationController> m_controller;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QObject *m_root = nullptr;
};

QTEST_MAIN(TestQmlSmoke)
#include "test_qmlsmoke.moc"
