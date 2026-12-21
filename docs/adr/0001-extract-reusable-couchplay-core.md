# ADR-0001: Extract the CouchPlay runtime into a reusable C++ core

## Status

**Proposed** — 2026-12-21

| Field | Value |
|---|---|
| Proposed pull request | PR 1 — Extract reusable core and application controller |
| Suggested branch | `refactor/reusable-core` |
| Target | CouchPlay upstream |
| Dependencies | None |
| Enables | [ADR-0002](0002-add-couchplay-daemon-and-dbus-api.md), [ADR-0003](0003-support-independent-concurrent-sessions.md) |
| Baseline reviewed | CouchPlay v0.7.1, commit `844f0c2b215615a82e80f89fcebd3357b31bdec5` |
| Indicative effort | 9–15 implementation hours, including focused regression tests |

## Context

The Selfhosting project intends to provide centralized, multi-user game streaming management through an ASP.NET Core web application, initially on an openSUSE Tumbleweed/KDE Plasma host. CouchPlay already implements substantial Linux-specific functionality for launching games, maintaining per-player environments, assigning peripherals, creating virtual displays and audio sinks, managing Sunshine processes, and pairing Moonlight clients.

Reimplementing that functionality in .NET would duplicate behavior and require independently maintaining its interaction with Gamescope, Bubblewrap, KWin, PipeWire, uinput, Sunshine, Steam and Heroic. The alternative is to reuse the existing Qt/C++ implementation without depending on the graphical CouchPlay interface.

The reviewed source already has a separation between `src/core/` and `src/qml/`, but the build and runtime composition are not completely separated:

- `src/CMakeLists.txt` defines a static `couchplay_core` containing only CommandVerifier, Logging, PlayerFiles, SandboxCommand and SteamCompatToolMapping.
- Most runtime managers are built into the GUI executable; the tests separately list many of those manager implementations.
- `src/qml/Main.qml` constructs and connects managers and participates in initialization, profile loading, command-line launches, device assignment, pairing and shutdown orchestration.
- Core classes expose Qt meta-object properties, methods and signals using `Q_OBJECT`, `Q_PROPERTY`, `Q_INVOKABLE` and QML registration macros. They need Qt, but their game orchestration does not inherently require a QML engine.
- Qt GUI facilities remain relevant: screen discovery, KWin integration and window-related operations must still function in a graphical host session.

The main quality drivers are minimal upstream disruption, reuse of tested functionality, consistent lifecycle behavior, small maintenance overhead, and the ability to add different front ends.

## Decision

We will expand the existing `couchplay_core` static library into the single reusable runtime implementation, move shared application composition out of QML, and keep the existing Kirigami GUI as its first consumer.

We will preserve Qt/KF6, the current native and Flatpak launch behavior, existing persisted profile/player formats, and the existing graphical-session dependency. Reusable means independent of a QML engine, not independent of Qt or KDE.

This PR will introduce no new remote-control protocol and no new concurrent-session behavior.

### Target architecture

```mermaid
flowchart TD
    GUI["Existing CouchPlay GUI · QML/Kirigami"] --> Controller["ApplicationController · C++"]
    Tests["QtTest"] --> Controller
    Controller --> Core["couchplay_core · Qt/KF6"]
    Core --> Catalog["Players, profiles, Steam, Heroic"]
    Core --> Runtime["SessionRunner, devices, displays, audio"]
    Runtime --> Host["Host tools · KWin, Gamescope, bwrap, Sunshine"]
```

Future executables will reuse the controller and library rather than creating a second implementation.

### Proposed source changes

| Source area | Change |
|---|---|
| `src/CMakeLists.txt` | Move all shared runtime implementations and their QObject headers into the existing library. Keep GUI entry point, QML registration and UI resources in the executable. |
| Top-level `CMakeLists.txt` | Separate runtime dependency requirements from GUI-only ones where feasible. Preserve supported Qt/KF6 versions and feature flags. |
| `src/core/ApplicationController.{h,cpp}` (new) | Own or compose shared managers with explicit dependencies and a well-defined initialization/shutdown sequence. |
| `src/core/*.h` | Preserve QObject interfaces. Move QML-specific registration into a GUI adapter where it simplifies the boundary; preserve enum, singleton and notification behavior. |
| `src/main.cpp` | Construct the common controller, keep existing application identity, CLI parsing and single-instance activation, and inject the controller/managers into QML. |
| `src/qml/Main.qml` | Bind to injected managers instead of creating a second object graph. Keep dialogs, presentation, navigation and user interaction in QML. |
| `tests/CMakeLists.txt` | Link existing implementation tests to the core library rather than recompiling manager sources into several targets. |
| `tests/test_applicationcontroller.cpp` (new) | Verify initialization, dependency composition, error propagation and orderly shutdown without loading a QML engine. |

### Implementation example: CMake

The following is an illustrative extract, not a complete replacement for the existing CMake file. Include all shared headers, generated configuration dependencies and required link targets in the final implementation.

```cmake
add_library(couchplay_core STATIC
    core/ApplicationController.cpp
    core/ApplicationController.h
    core/SessionManager.cpp
    core/SessionManager.h
    core/SessionRunner.cpp
    core/SessionRunner.h
    core/PlayerStore.cpp
    core/PlayerStore.h
    core/StreamManager.cpp
    core/StreamManager.h
    # Retain the five original implementations and add
    # the remaining shared runtime sources and headers.
)

set_target_properties(couchplay_core PROPERTIES AUTOMOC ON)
target_link_libraries(couchplay_core PUBLIC
    Qt6::Core Qt6::Gui Qt6::DBus Qt6::Network
    # Existing required KF6 targets, plus other dependencies
    # identified by the real compile/link audit.
)

add_executable(couchplay main.cpp)
target_link_libraries(couchplay PRIVATE
    couchplay_core Qt6::Qml Qt6::Quick Qt6::QuickControls2
    # Keep other existing GUI dependencies.
)
# Retain the existing ecm_add_qml_module(...) configuration.
```

Do not remove Qt Widgets or KF6 dependencies until the actual source and link audit establishes that they are GUI-only. A clean core-only configuration must not depend on running a QML application.

### Implementation example: dependency composition

Use existing setters initially rather than rewriting the managers.

```cpp
// Proposed method inside ApplicationController.
// Managers are initialized/owned by the controller.
void ApplicationController::wireManagers()
{
    m_runner->setSessionManager(m_sessions);
    m_runner->setDeviceManager(m_devices);
    m_runner->setPlayerStore(m_players);
    m_runner->setPresetManager(m_presets);
    m_runner->setSteamConfigManager(m_steam);
    m_runner->setHeroicConfigManager(m_heroic);
    m_runner->setSettingsManager(m_settings);
    m_runner->setMonitorManager(m_monitors);

    m_pairing->setSessionManager(m_sessions);
    m_pairing->setSessionRunner(m_runner);
    m_pairing->setSettingsManager(m_settings);

    // Reproduce current initialization and signal connections
    // after auditing Main.qml, including refresh ordering.
}
```

Keep user interactions such as the stale-host-tools confirmation dialog in the GUI. A controller can report a condition; front ends decide how to present or respond to it. Maintain the difference between session startup, active state, running state and cleanup completion.

Where QML registration currently uses `QML_ELEMENT` or `QML_SINGLETON`, evaluate GUI-side foreign registrations (e.g. `QML_FOREIGN`) or explicit type registration. Do not lose existing singleton lifetime, type names, enum access, or QML bindings. Perform this change incrementally if registration refactoring complicates the first PR.

### Alternatives considered

| Alternative | Evaluation |
|---|---|
| Reuse the current GUI executable with CLI arguments | Very small initial change, but does not provide a reusable runtime or robust programmatic lifecycle management. |
| Introduce a new shared library beside the existing static core | Adds a second boundary and migration/ABI concerns without an immediate need. |
| Rewrite the runtime in C# | Fits the management application, but duplicates Linux-specific implementation, tests and ongoing maintenance. |
| Split all managers into separate processes/services now | Overly invasive; makes IPC, ownership and recovery more complex before a usable integration exists. |

## Consequences

### Positive

- A single source of truth for GUI, tests and future daemon.
- The next PR can add a non-QML executable without duplicating game-management logic.
- Less duplication in test builds.
- A narrowly scoped change is easier for upstream maintainers to review.

### Negative and trade-offs

- Moving QObject implementations changes AUTOMOC/QML registration and linking behavior; subtle registration and runtime regressions are possible.
- Initialization order and QObject ownership currently implicit in QML must become explicit.
- The runtime still uses Linux/KDE facilities and may require a Qt GUI application object; this does not establish support for headless servers or Windows.
- No .NET management interface or independent concurrent sessions are delivered by this PR alone.

### Acceptance criteria

- [ ] The normal GUI builds and starts with its existing QML module, singleton registration, CLI profile launching and configuration paths.
- [ ] All shared manager implementations are compiled in one reusable library.
- [ ] A test executable constructs and initializes the controller without creating a QQmlEngine.
- [ ] Existing QtTest cases pass, including session lifecycle, pairing, Steam/Heroic discovery, player storage and streaming tests.
- [ ] GUI smoke tests cover profile editing, starting/stopping sessions, pairing, stale-tool warnings and shutdown.
- [ ] Native and Flatpak packaging retain their existing app identity, runtime access, helper paths, settings and player/profile data compatibility.
- [ ] No changes to session semantics, host privilege model or Sunshine protocol are introduced.

Run the existing test suite with an isolated XDG runtime directory and private session bus, as recommended by CouchPlay's repository guidance. Real streaming tests must run in a suitable Plasma/Wayland host session.

### Estimated implementation work

| Work item | Hours |
|---|---:|
| Build targets and dependency audit | 2–3 |
| Controller extraction and QML integration | 4–6 |
| Tests, GUI/packaging verification and fixes | 3–6 |
| **Total** | **9–15** |

The range is a planning estimate from static source inspection, not a measured implementation duration. It excludes upstream review waiting time and unexpected platform/dependency problems.

### Rollout and rollback

Merge as a behavior-preserving refactoring. Release the existing GUI with the same configuration locations. If a serious regression is found, revert the refactoring before merging dependent PRs; no data migration should be required.

## References

- [ADR conventions — Michael Nygard template](https://github.com/architecture-decision-record/architecture-decision-record/blob/main/locales/en-us/templates/decision-record-template-by-michael-nygard/index.md)
- [CouchPlay baseline](https://github.com/hikaps/couchplay/tree/844f0c2b215615a82e80f89fcebd3357b31bdec5)
- [Runtime build definition](https://github.com/hikaps/couchplay/blob/844f0c2b215615a82e80f89fcebd3357b31bdec5/src/CMakeLists.txt)
- [GUI entry point](https://github.com/hikaps/couchplay/blob/844f0c2b215615a82e80f89fcebd3357b31bdec5/src/main.cpp)
- [Current QML composition](https://github.com/hikaps/couchplay/blob/844f0c2b215615a82e80f89fcebd3357b31bdec5/src/qml/Main.qml)
- [Test build](https://github.com/hikaps/couchplay/blob/844f0c2b215615a82e80f89fcebd3357b31bdec5/tests/CMakeLists.txt)
- [Qt QML type registration](https://doc.qt.io/qt-6/qqml-h.html)

---

**Record scope:** Proposed architecture, not an accepted upstream decision. Code snippets and file names marked new are examples; no source changes or build/test results are claimed.
