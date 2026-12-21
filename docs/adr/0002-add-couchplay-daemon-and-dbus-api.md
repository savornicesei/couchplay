# ADR-0002: Expose CouchPlay through an optional graphical-session daemon and a versioned D-Bus API

## Status

**Proposed** — 2026-12-21

| Field | Value |
|---|---|
| Proposed pull request | PR 2 — CouchPlay daemon and management API |
| Suggested branch | `feature/dbus-daemon` |
| Target | CouchPlay upstream; .NET consumption demonstrated separately |
| Depends on | [ADR-0001](0001-extract-reusable-couchplay-core.md) |
| Enables | [ADR-0003](0003-support-independent-concurrent-sessions.md) |
| Baseline reviewed | CouchPlay v0.7.1, commit `844f0c2b215615a82e80f89fcebd3357b31bdec5` |
| Indicative effort | 16–26 implementation hours, including API/integration tests |

## Context

The Selfhosting management application needs to enumerate installed games and profiles, provision player environments, start/stop sessions, manage Moonlight pairing, and observe streaming status without automating the CouchPlay GUI.

The management server will initially be deployed either natively on the gaming host or in a container on that same host. The game runtime must continue to execute in the logged-in Plasma/Wayland user's environment with the host's GPU, displays, audio, peripherals and game libraries available.

CouchPlay already uses D-Bus, but this is not an existing management API:

| Current use | Source |
|---|---|
| GUI single-instance activation and command-line forwarding (`com.github.CouchPlay` through KDBusService) | `src/main.cpp`, Flatpak manifest |
| KWin querying, window operations and scripting | `src/core/WindowManager.cpp` |
| Screensaver inhibition | `src/core/SessionRunner.cpp` |
| Documents portal lookup | `src/core/PresetManager.cpp` |

There is no reviewed CouchPlay-specific management interface defining the full runtime operations, nor a corresponding set of interface XML files. Rootless player sandboxing must not be confused with a privileged management D-Bus service.

The primary drivers are API stability, small native footprint, reuse of CouchPlay's existing behavior, least-privilege host access, and compatibility with standard D-Bus clients including .NET.

## Decision

We will add an optional `couchplayd` executable that reuses the C++ core from ADR-0001 and exposes a deliberately narrow, versioned D-Bus contract on the host's session bus.

The daemon will run as the graphical-session user, not as root, and will not instantiate a QML engine or show the GUI. It may initially retain QApplication because existing runtime classes use Qt GUI/Widgets and KDE session services. This is a UI-less service in an existing graphical session, not a fully headless graphics stack.

The ASP.NET Core management server will consume the daemon directly through a .NET D-Bus client. No separate .NET host agent is required for the initial native-host or local-container deployment. Remote execution on other hosts is explicitly deferred.

### Deployment architecture

```mermaid
flowchart TD
    Admin["Admin/player browser"] --> Web["ASP.NET Core · authentication, authorization, catalog policy"]
    Web -->|Native: D-Bus client| Daemon["couchplayd · Qt/KF6"]
    Web -->|Container: restricted Unix socket| Proxy["Host D-Bus proxy"]
    Proxy --> Daemon
    Daemon --> Core["CouchPlay core"]
    Core --> Games["Gamescope / bwrap / Steam / Heroic"]
    Core --> Sunshine["Per-player Sunshine"]
    Sunshine <-->|GameStream video, audio, input| Moonlight["Moonlight clients"]
    Core --> Devices["Host GPU, KWin, PipeWire, uinput"]
```

The two web-to-daemon paths are alternative deployment modes. The web server coordinates management only; it does not relay live video/audio or emulate input.

### Proposed source changes

| Source area | Change |
|---|---|
| `src/daemon/main.cpp` (new) | Initialize Qt and application identity, claim unique runtime ownership, initialize the controller, export objects, run the event loop and perform graceful cleanup. |
| `src/daemon/DaemonService.{h,cpp}` (new) | Own API objects, map operations to core classes, track asynchronous work, normalize errors and manage service lifetime. |
| `src/daemon/interfaces/*.{h,cpp}` (new) | Explicit Qt D-Bus boundary, grouped by domain. Validate data and export only intended methods/properties/signals. |
| `src/daemon/interfaces/*.xml` or generated build directory | Versioned contract for introspection, client generation and ABI checks. |
| `src/main.cpp` and shared startup code | Coordinate exclusive runtime ownership across GUI and daemon, preserving existing GUI activation behavior. |
| `src/CMakeLists.txt`, top-level CMake | Optional daemon target and D-Bus interface XML generation/installation. Default GUI build remains enabled. |
| `data/systemd/user/couchplayd.service` (new) | Optional native systemd user unit associated with the graphical session. |
| `io.github.hikaps.couchplay.json` | If packaged in Flatpak, add only required own-name permissions and document deployment/storage semantics. |
| `tests/test_dbus_api.cpp` (new) | Private-bus integration tests for methods, signals, error paths, schema and ownership. |

### API proposal

Well-known service: `io.github.hikaps.couchplay.Daemon`.

Object namespace: `/io/github/hikaps/couchplay`.

All interface names below use the prefix `io.github.hikaps.couchplay.` plus the indicated suffix. These are **proposed** interfaces, not existing upstream contracts.

| Object suffix | Interface suffix | Proposed methods (illustrative) | Core integration |
|---|---|---|---|
| `/Host` | `Host1` | `GetCapabilities() → a{sv}`, `GetStatus() → a{sv}` | HostStatus, CommandVerifier, controller |
| `/Players` | `Players1` | `ListPlayers() → as`, `CreatePlayer(s) → s`, `DeletePlayer(s) → s` | PlayerStore |
| `/Catalog` | `Catalog1` | `ListGames() → aa{sv}`, `Refresh() → s` | PresetManager, Steam/Heroic discovery |
| `/Profiles` | `Profiles1` | `ListProfiles() → as`, `GetProfile(s) → a{sv}` | SessionManager |
| `/Sessions` | `Sessions1` | `StartSession(a{sv}) → s`, `StopSession(s) → s`, `ListSessions() → aa{sv}`, `GetSession(s) → a{sv}` | SessionManager, SessionRunner |
| `/Operations` | `Operations1` | `GetOperation(s) → a{sv}`, `ListOperations() → aa{sv}` | New operation registry |
| `/Streaming` | `Streaming1` | `ListStreams() → aa{sv}`, `GetStream(s) → a{sv}` | StreamManager, filtered Sunshine metadata |
| `/Pairing` | `Pairing1` | `BeginPairing(s) → s`, `SubmitPin(s,s,s) → s`, `CancelPairing(s) → s`, `ListClients(s) → aa{sv}`, `UnpairClient(s,s) → s` | PairingSession, StreamManager, SunshineApiClient |

D-Bus signatures: `s` is a string, `as` an array of strings, `a{sv}` a string-keyed dictionary of variants, and `aa{sv}` an array of those dictionaries.

The API will define required dictionary keys, allowed values and versioning rules in a separate contract specification; use explicit typed fields when the schema is stable. Opaque identifiers identify operations, sessions and streams. Player names must be validated by CouchPlay and must not be accepted as arbitrary filesystem paths.

Read-only queries return bounded snapshots. Mutating operations return operation IDs after validation/acceptance; the operation state and result distinguish starting, ready, failed and stopped rather than implying success from the immediate RPC result. `StartSession` eventually yields a session ID. `BeginPairing` yields a pairing ID when ready. PR 2 supports only the existing composite-session concurrency model; concurrent independent sessions arrive in PR 3.

Expose change signals such as `OperationChanged(s,a{sv})` and `SessionChanged(s,a{sv})`. Snapshot methods allow reconnect/resynchronization after signal loss or service restart. Document that blocking operations in the current core require further event-loop testing; do not make D-Bus handlers wait for a game or encoder to become ready.

Use stable error names such as `io.github.hikaps.couchplay.Error.InvalidArgument`, `Busy`, `NotFound`, `Forbidden` and `HostUnavailable`. Never leak credentials, PINs, raw Sunshine config/private keys, arbitrary command strings or unredacted environment values through the API.

### Implementation example: Qt interface and generated XML

```cpp
// Proposed SessionsInterface.h
class SessionsInterface : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface",
                "io.github.hikaps.couchplay.Sessions1")

public:
    // The implementation validates requests, creates an operation,
    // and queues work against the existing runtime.
    Q_SCRIPTABLE QString StartSession(const QVariantMap &request);
    Q_SCRIPTABLE QString StopSession(const QString &sessionId);
    Q_SCRIPTABLE QVariantMap GetSession(const QString &sessionId);

Q_SIGNALS:
    Q_SCRIPTABLE void SessionChanged(const QString &sessionId,
                                     const QVariantMap &snapshot);
};
```

Use a dedicated QObject or explicit adaptor, not wholesale export of `SessionRunner` or every `Q_INVOKABLE` method. Register with explicit scriptable export options and check each registration result. Where appropriate, use QDBusContext to send structured errors and inspect sender details.

```cmake
option(COUCHPLAY_BUILD_DAEMON "Build the management daemon" OFF)
if(COUCHPLAY_BUILD_DAEMON)
    add_executable(couchplayd
        daemon/main.cpp
        daemon/interfaces/SessionsInterface.h
        daemon/interfaces/SessionsInterface.cpp
        # Additional interface implementations.
    )
    target_link_libraries(couchplayd PRIVATE
        couchplay_core Qt6::DBus
        # Add runtime Qt/KF6 dependencies required by the entry point.
    )

    qt_generate_dbus_interface(
        "${CMAKE_CURRENT_SOURCE_DIR}/daemon/interfaces/SessionsInterface.h"
        "io.github.hikaps.couchplay.Sessions1.xml"
    )
    # Add an explicit generation target/dependency and install the
    # generated XML. Verify exact Qt-version/CMake behavior in CI.
endif()
```

Qt can generate interface XML from annotated C++ declarations at build time (qdbuscpp2xml / qt_generate_dbus_interface). Handwritten XML is not strictly necessary. A checked-in contract snapshot is nevertheless recommended for API review and accidental-breaking-change detection. Generate or validate against it in CI rather than duplicating definitions manually without a consistency check. Test runtime introspection against the intended exported surface:

```bash
busctl --user introspect io.github.hikaps.couchplay.Daemon \
  /io/github/hikaps/couchplay/Sessions
```

For the ASP.NET Core consumer, use Tmds.DBus.Protocol (optionally its generator for typed proxies from the XML). Generate the management client independently of Qt; a .NET-to-Qt binding is not needed for this process boundary. Inject a small managed client abstraction, e.g.:

```csharp
public interface ICouchPlayClient
{
    Task<string> StartSessionAsync(
        IReadOnlyDictionary<string, object> request,
        CancellationToken cancellationToken);
    Task<SessionSnapshot> GetSessionAsync(
        string sessionId, CancellationToken cancellationToken);
}
```

This is application-side interface pseudocode; implement the generated wire-level variant conversion and subscription handling in the adapter.

### Host lifecycle and ownership

- The GUI and daemon must not independently control the same player homes, Sunshine ports or devices. Introduce a common bus ownership name (e.g. `io.github.hikaps.couchplay.Owner`) acquired before runtime initialization by either process. Fail cleanly if another owner is active.
- Preserve the GUI's KDBusService command-line forwarding. Do not have a new GUI instance incorrectly reject activation to an already-running GUI.
- Preserve application identity and explicit data/config paths. Native and Flatpak storage is not automatically equivalent; do not silently share or migrate directories.
- Retain the existing SignalBridge behavior, bound shutdown time and cleanup of owned child processes. Publish readiness only after the management service is registered and the requested runtime initialization succeeds.
- For native installation, a user unit may use `Type=dbus`, `BusName=io.github.hikaps.couchplay.Daemon`, `PartOf=graphical-session.target`, `ExecStart=/usr/bin/couchplayd`, `Restart=on-failure`. Test the target and environment import on Plasma; avoid cyclic startup ordering. A Flatpak launch wrapper, permission changes and activation path require separate verification.

### Security and integration boundaries

**Native management server:** run native .NET with a supported connection to the gaming user's session bus. Do not solve cross-account access with root or by exposing the entire bus over TCP.

**Containerized management server:** prefer a host-side D-Bus proxy (for example xdg-dbus-proxy) filtering to the daemon service name, with a private Unix socket directory mounted into the container. Configure the client with the corresponding Unix socket address and verify UID mapping, socket permissions and filtering. A mounted socket marked read-only is still capable of issuing modifying RPCs; the API and proxy policy must be secure. A dedicated restricted bus is another option if the required proxy behavior cannot be validated.

- Do not give the management container privileged mode, GPU or uinput devices, the host desktop socket, or a full host session-bus mount merely to manage CouchPlay.
- ASP.NET Core owns SSO (OIDC/AD integration), application authorization, permitted games and mapping domain user IDs to CouchPlay player identities. The daemon must validate its inputs independently.
- Same-UID clients on a session bus are not isolated identities. The daemon is a trusted local control plane, not public multi-tenant infrastructure. Restrict its callers/deployment; do not allow untrusted users or games access to the management bus.
- Do not expose arbitrary launch commands, pre/post hooks, host mounts or filesystem deletion to ordinary game users. Conflicting player mutations must fail while in use. Pairing is sensitive and time-limited.
- Moonlight clients connect directly to their authorized Sunshine endpoint. Web authentication does not replace Sunshine pairing, and per-player pairing is not equivalent to Linux account isolation.

### Alternatives considered

| Alternative | Evaluation |
|---|---|
| Extend the GUI's existing D-Bus activation interface | Ties management availability to the GUI and conflates activation with runtime orchestration. |
| Qt/.NET in-process interop library | Requires loading Qt/KF6 and satisfying lifetime, ABI and graphical-session constraints inside the .NET process. |
| Always deploy a .NET host agent | Adds redundant IPC and deployment for a local web server; may become appropriate for remote hosts, strong identity separation or centralized scheduling. |
| HTTP/gRPC in CouchPlay itself | Possible, but adds network exposure, authentication responsibilities and dependencies to a local desktop-oriented upstream application. |
| Rewrite the CouchPlay runtime in .NET | Duplicates a substantial existing runtime and incurs ongoing porting work. |

## Consequences

### Positive

- Existing C++ functionality is available to any D-Bus client, independently of the QML GUI.
- One local daemon serves native or containerized management deployments.
- Contract XML supports client generation and compatibility testing.
- Sunshine and host device/audio/display operations remain outside the web container.

### Negative and trade-offs

- A graphical host session is still required; boot without login does not automatically produce a usable streaming server.
- The daemon becomes a control-plane dependency requiring packaging, startup, permissions, error handling and lifecycle maintenance.
- D-Bus API compatibility must be maintained; changes to signatures or required fields need deliberate versioning.
- The original composite-session limit persists until ADR-0003.
- Privilege separation between distinct hostile tenants is not provided by a session-bus proxy or same-UID player sandboxes.

### Acceptance criteria

- [ ] The normal GUI remains functional when the daemon option is disabled.
- [ ] The daemon builds, starts in Plasma/Wayland without displaying QML, and cleans up on shutdown.
- [ ] Runtime introspection and generated XML match the reviewed versioned surface; no unintended methods are exported.
- [ ] A test client lists games/profiles/players, requests a session, observes readiness/failure, stops it and performs authorized pairing operations.
- [ ] GUI and daemon cannot become simultaneous owners of the runtime; existing GUI activation forwarding still works.
- [ ] Invalid IDs/requests, denied operations, runtime failure, duplicate calls and reconnects are handled with documented errors/states.
- [ ] A native .NET sample consumes the API and a restricted-container proof of concept works without direct hardware access.
- [ ] The proxy rejects access to unrelated bus services and the management API does not expose secrets.
- [ ] The test suite verifies that existing session semantics and Flatpak/native behavior are not inadvertently changed.

### Estimated implementation work

| Work item | Hours |
|---|---:|
| Daemon entry point and build | 2–4 |
| D-Bus contract, Qt wrappers and errors | 5–8 |
| Interface generation and .NET connectivity example | 2–3 |
| Ownership, lifecycle, package/service and local proxy integration | 3–5 |
| Contract, failure and integration tests | 4–6 |
| **Total** | **16–26** |

This estimate assumes ADR-0001 has landed. It covers a focused integration proof of concept, not a production-ready ASP.NET management application, external security review, remote host agent or upstream review time.

### Rollout and rollback

Ship opt-in. The existing GUI is the default front end. Enable the daemon native service on a test host, then verify the container deployment; only afterward enable it on the production gaming host. To roll back, stop the daemon and disable its user unit before reopening the GUI. No profile/player format migration is intended.

## References

- [ADR conventions — Michael Nygard template](https://github.com/architecture-decision-record/architecture-decision-record/blob/main/locales/en-us/templates/decision-record-template-by-michael-nygard/index.md)
- [CouchPlay baseline](https://github.com/hikaps/couchplay/tree/844f0c2b215615a82e80f89fcebd3357b31bdec5)
- [SessionRunner](https://github.com/hikaps/couchplay/blob/844f0c2b215615a82e80f89fcebd3357b31bdec5/src/core/SessionRunner.h), [PairingSession](https://github.com/hikaps/couchplay/blob/844f0c2b215615a82e80f89fcebd3357b31bdec5/src/core/PairingSession.h), [Flatpak manifest](https://github.com/hikaps/couchplay/blob/844f0c2b215615a82e80f89fcebd3357b31bdec5/io.github.hikaps.couchplay.json)
- [Qt D-Bus XML generation](https://doc.qt.io/qt-6/qtdbus-cmake-qt-generate-dbus-interface.html)
- [Qt D-Bus export options](https://doc.qt.io/qt-6/qdbusconnection.html)
- [Tmds.DBus](https://github.com/tmds/Tmds.DBus)
- [D-Bus specification](https://dbus.freedesktop.org/doc/dbus-specification.html)
- [xdg-dbus-proxy](https://github.com/flatpak/xdg-dbus-proxy)
- [systemd graphical session targets](https://www.freedesktop.org/software/systemd/man/latest/systemd.special.html)

---

**Record scope:** Proposed architecture, not existing upstream functionality. Examples and API names need review, compilation and live integration testing; no implementation or security validation is claimed.
