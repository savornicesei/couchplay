# Reusing the CouchPlay runtime

`couchplay_core` is the static Qt/KF6 runtime library used by the GUI and implementation tests.
It includes every implementation in `src/core/`. QML type registration lives in
`src/qml/QmlTypes.h`; the core does not link Qt QML or Quick. Qt Gui remains
required for screen discovery and window integration, and KGlobalAccel requires Qt Widgets.
The runtime requires a Linux graphical session; this extraction does not add headless-server or Windows support.

The regular build still produces the Kirigami application and both host tools. To build
only the runtime without the GUI's dependency checks or QML generation:

```sh
cmake -S . -B build/core-only -DCOUCHPLAY_BUILD_GUI=OFF -DBUILD_TESTING=OFF
cmake --build build/core-only --target couchplay_core --parallel 2
```

The core-only configuration finds KConfigCore's public headers and library directly, because
the aggregate KConfig CMake package requires QML on distributions that build ConfigQml.
It retains the KF6 minimum-version check and works without installed QML packages.

Consumers in the CMake build link `couchplay_core`. There is no installed SDK or stable ABI
in this extraction. Tests link the same library instead of compiling their own manager
implementations. `test_windowmanager` additionally links Qt QML to evaluate generated KWin
JavaScript and is skipped when QML is unavailable; `test_qmlsmoke` is built only when the GUI
is enabled. The controller and remaining implementation tests work without QML.

## Controller lifecycle

Create a `QGuiApplication` (or `QApplication`), set the existing application identity and
configuration paths, and then construct `ApplicationController`. It owns the shared
settings, catalog, devices, session runner and pairing managers and wires their dependencies.
Connect front-end notifications before calling the idempotent `initialize()` method. Existing
manager constructors still perform some discovery; initialization finishes Heroic/Steam
refreshes and honors the automatic update-check setting.

```cpp
ApplicationController controller;
QObject::connect(&controller, &ApplicationController::errorOccurred,
                 &app, [](const QString &message) { qWarning().noquote() << message; });
QObject::connect(&controller, &ApplicationController::exitRequested,
                 &app, &QCoreApplication::exit);
controller.initialize();
```

`handleLaunchRequest()` accepts the existing `CommandLineRequest`, restores saved profile
devices or creates a quick session, and applies transient launcher/game overrides. An
edit-only profile request emits `sessionSetupRequested()` for front-end navigation. Initial
CLI failures request exit code 1; rejected single-instance forwarded requests leave the
application open. CLI launches retain the logged stale-tool warning and bypass its GUI
confirmation, while interactive starts still use `SessionRunner::start()` and
`staleToolsDetected()`.

Use the exposed managers for their existing editing and runtime APIs. `SessionRunner::active`
continues to include startup, hooks and teardown; `running` describes live game instances.
Call `requestShutdown()` while the event loop is running. The controller stops pairing and
the session, then emits `exitRequested(0)` after their cleanup and the session post-hook.
A second shutdown request or the existing 30-second deadline forces exit. Destroy the QML
engine before the controller; manager properties are borrowed from the controller.

No persisted formats, application IDs, host-tool paths, sandbox ordering, streaming protocol,
or concurrent-session behavior change. Native and Flatpak launches use the existing paths.

## Validation

Run the full test suite with a private session bus and isolated runtime directory as described
in `AGENTS.md`. `test_applicationcontroller` uses a Qt GUI application without a QML engine
and covers initialization, manager ownership, profile/device wiring, launch failures,
transient overrides, and cleanup during startup, post-hooks and pairing.
`test_qmlsmoke` loads the real QML pages and checks injection, navigation, profile editing,
enums, singleton lifetime, stale-tool confirmation, pairing and window-close wiring.

Offscreen tests do not establish that physical input/audio isolation, KWin placement, or
Sunshine capture works on a real host. Before release, repeat the native/Flatpak Plasma/Wayland
manual checks in `AGENTS.md`, including Steam registration and Moonlight pairing/streaming.
