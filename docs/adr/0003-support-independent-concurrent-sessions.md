# ADR-0003: Support multiple independent concurrent game-streaming sessions

## Status

**Proposed** — 2026-12-21

| Field | Value |
|---|---|
| Proposed pull request | PR 3 — Independent concurrent streaming sessions |
| Suggested branch | `feature/independent-gaming-sessions` |
| Target | CouchPlay upstream |
| Depends on | [ADR-0001](0001-extract-reusable-couchplay-core.md), [ADR-0002](0002-add-couchplay-daemon-and-dbus-api.md) |
| Baseline reviewed | CouchPlay v0.7.1, commit `844f0c2b215615a82e80f89fcebd3357b31bdec5` |
| Indicative effort | 24–42 implementation hours, including focused concurrency tests |

## Context

The Selfhosting gaming host should allow different authenticated household users to play different installed Steam or GOG/Heroic games concurrently, each through a separate Moonlight client. A user must be able to start and stop their own game without disrupting another user's gameplay. The host should reuse installed game binaries where supported while maintaining isolated player-specific writable state.

CouchPlay already supports several instances in one split-screen session, per-player Bubblewrap homes, virtual gamepads, independent Sunshine streams and player-specific pairing state. This is a useful basis, but a composite session is not the same as independently scheduled sessions.

Specific current constraints identified in the reviewed source:

- `SessionManager::setInstanceCount()` clamps the composite profile to 2–4 instances. Device and layout handling also assumes bounded local player slots.
- `SessionRunner::start()` guards against an already active runner and holds session-wide profile, lifecycle, hook and resource state. The existing `SessionRuntimeSnapshot` is a useful starting point for immutable per-session configuration.
- `VirtualDisplayManager` uses names such as `Virtual-couchplay-p1`; `StreamAudio` uses names such as `couchplay-stream-p1`. Multiple runners using instance index zero would collide.
- Streams use identity-based Sunshine ports, certificates and configuration. Temporary pairing uses a fixed internal player slot and refuses to coexist with an active session.
- Steam IPC ports, gamepad ownership, host display/window operations, global shortcuts, screensaver inhibition, audio defaults and teardown all require host-wide coordination.
- Sunshine's generated configuration currently enables keyboard and mouse; remote keyboard/mouse events act on the desktop seat. This is incompatible with assuming isolated remote keyboard/mouse control across sessions.
- Players are rootless directories and sandboxes under the same desktop account, not distinct Linux security principals.

The quality drivers are predictable resource ownership, independent lifecycle, preserved local split-screen behavior, reuse of game installations, safe failure recovery, and a stable public management contract.

## Decision

We will introduce a session coordinator and a host-wide resource coordinator while retaining the existing SessionRunner as the unit of game-session lifecycle management.

Each independent session will receive an immutable runtime configuration, a stable session ID and exclusive ownership of the resources assigned to its game instances. The existing split-screen mode remains supported as a composite session. A single-player streaming session must not require creating a dummy second player.

The initial supported multi-user mode will target independent streaming sessions on a single, trusted household Linux/Plasma host. Session-specific gamepads are the initial input-isolation target; simultaneous independent remote keyboard/mouse input must remain disabled or explicitly unsupported until correctly isolated and demonstrated.

The daemon exposes independent management through the versioned API from ADR-0002. User authentication and game entitlement policies remain in the management server. The game runtime will not be rewritten in .NET.

### Proposed architecture

```mermaid
flowchart TD
    API["Daemon · Sessions1 / Pairing1"] --> COORD["SessionCoordinator"]
    COORD --> A["Session A · SessionRunner"]
    COORD --> B["Session B · SessionRunner"]
    COORD --> P["Temporary pairing"]
    A --> RES["ResourceCoordinator · host-wide leases"]
    B --> RES
    P --> RES
    RES --> HOST["Displays, audio, ports, pads, window/seat services"]
    A --> GAMEA["Game A + Sunshine A"]
    B --> GAMEB["Game B + Sunshine B"]
    GAMEA --> M1["Moonlight A"]
    GAMEB --> M2["Moonlight B"]
    GAMEA --> LIB["Shared game binaries · read-only where supported"]
    GAMEB --> LIB
```

Per-player persistent state is separate from per-session resource ownership. Sunshine pairing identity should normally survive session restarts; transient audio/display/process resources must not.

### Proposed source changes

| Source area | Required change |
|---|---|
| `src/core/SessionCoordinator.{h,cpp}` (new) | Maintain sessions keyed by UUID, create/own runners, resolve requests, report state and isolate start/stop/failure. |
| `src/core/ResourceCoordinator.{h,cpp}` (new) | Reserve/release host-wide exclusive resources, prevent same-player concurrent use and manage shared-resource reference counts. |
| `src/core/SessionRunner.{h,cpp}` | Accept immutable launch requests and resource leases; remove reliance on a mutable global active profile for runtime decisions and hooks. Audit callbacks and every rollback/teardown path. Preserve the existing GUI-facing start() behavior as an adapter. |
| `src/core/SessionManager.{h,cpp}`, `LaunchTypes.h` | Separate persisted/editable profile data from validated runtime requests. Allow one-player remote execution without breaking local layout constraints. |
| `src/core/VirtualDisplayManager.{h,cpp}`, `tools/vdisplay/` | Pass unique allocated names for outputs. Existing helper naming capability should be reused where possible. Associate readiness and deletion with the requesting session. |
| `src/core/StreamAudio.{h,cpp}`, `AudioManager.{h,cpp}` | Allocate unique sinks, explicitly route per-instance audio, coordinate or avoid global default-sink changes. Remove only owned sinks. |
| `src/core/StreamManager.{h,cpp}`, `SunshineConfig.{h,cpp}` | Separate stable player identity from transient slot index. Allocate complete port bundles, persist identity safely and isolate process/config lifecycle. |
| `src/core/PairingSession.{h,cpp}` | Replace fixed slot and global active-session exclusion with resource/identity exclusion. Allow unrelated-player pairing where feasible, with bounded timeout and cleanup. |
| `src/core/DeviceManager.{h,cpp}`, `PadForwarder.{h,cpp}` | Centralize device ownership. Ensure reliable attribution of simultaneously created Sunshine virtual pads and one owned forwarding process per instance. |
| `src/core/GamescopeInstance.{h,cpp}`, `SandboxCommand.{h,cpp}`, `HostProcess.{h,cpp}` | Verify each process, mount, Steam IPC endpoint and environment is owned by the correct session. Confirm cleanup does not kill unrelated processes. |
| `src/core/WindowManager.{h,cpp}` | Route queries, layout requests and window cleanup by session/instance and process identity; coordinate global KWin resources. |
| `src/core/PlayerStore.{h,cpp}`, Steam/Heroic config managers | Prevent conflicting writes to the same player, preserve private writable state, and explicitly define shared installation/mount behavior. |
| `src/daemon/` | Bind Sessions1, Streaming1, Pairing1 and Host1 operations to the new coordinator while preserving the PR 2 wire contract. Expose concurrency capability and resource-exhausted errors. |
| `tests/` | Add deterministic allocator, overlapping start/stop, pairing concurrency, failure isolation and resource-reclamation tests. |

### Implementation example: immutable session requests and leases

These are proposed C++ types; adapt naming and include dependencies to the existing codebase.

```cpp
struct SessionRequest {
    QUuid sessionId;
    SessionProfile profile;        // Copy validated at admission.
    // Include immutable launch overrides, hook policy and mode.
};

struct InstanceLease {
    QUuid sessionId;
    QUuid instanceId;
    QString playerIdentity;
    QString virtualDisplayName;
    QString audioSinkName;
    quint16 sunshineBasePort = 0;
    quint16 steamIpcPort = 0;
    // Track the entire Sunshine port bundle, device ownership,
    // process ownership and all acquired resources separately.
};
```

A proposed coordinator owns one runner and its lease set per admitted session. Conceptual admission flow:

```cpp
// Pseudocode, not a compilable replacement for existing classes.
OperationId SessionCoordinator::start(SessionRequest request)
{
    validate(request);
    auto leases = m_resources->tryReserve(request);
    if (!leases)
        return rejectResourceConflict(request.sessionId);

    auto *runner = createRunner(request, *leases);
    trackSession(request.sessionId, runner, *leases);

    // Begin work using Qt's event loop. Connect finalization before
    // starting so early failures cannot leak reserved resources.
    enqueueStart(runner);
    return operationFor(request.sessionId);
}
```

Use all-or-nothing resource admission with rollback if acquisition fails partway through. Qt event-loop serialization is sufficient initially if reentrancy is controlled and state transitions are atomic from the coordinator's perspective. Do not start a parallel thread per session without auditing QObject affinity, host interactions and callbacks.

Release a lease only after the relevant process/resource has actually stopped, not when the stop request is accepted. Cleanup must remain idempotent and attributable to an owner.

### Host-wide allocation and collision handling

| Resource | Required policy |
|---|---|
| Player identity and home | Exclusive while a session/pairing operation owns conflicting writable state. Never reuse index zero as identity. |
| Virtual display | Unique output name per active instance, stable enough for Sunshine to capture the correct output. Handle delayed KWin creation, removal and failures. |
| Audio sink | Unique name per active instance, capture and route explicitly. Avoid setting one global default for competing sessions. |
| Sunshine networking | Reserve the entire set of TCP/UDP ports required by the configured Sunshine version; detect host conflicts, not just duplicate base ports. Persist a stable per-player identity/endpoint where possible; advertise the actual endpoint. |
| Sunshine state | One owner for a player's credential/configuration directory; do not overwrite or expose keys. Pairing must remain usable across restarts. |
| Steam IPC | Reserve distinct loopback endpoints across sessions; handle the race between temporary socket reservation and actual bind. The host network is shared by bwrap sandboxes. |
| Virtual controllers | Assign a device to one instance, reliably identify newly created remote pads, and avoid timing-only attribution during simultaneous launches. If needed, serialize the sensitive attribution phase until a stronger identification scheme is available. |
| Physical controllers | Exclusive claim where applicable. Do not release another session's controller or stop its game. |
| Windows and shortcuts | Scope window operations by exact runtime identity. Associate stop chords with the originating session, preserving composite-group behavior. Coordinate host-global shortcuts and screensaver inhibit state. |
| GPU and encoder | Admit according to configured limits and observed host capabilities. Encoder/render resource sharing is not guaranteed by creating separate processes. Return a clear resource exhaustion error if admission fails. |
| Processes, mounts, cleanup | Track owned resources and process lifetime. Avoid broad process-name kills or deleting resources based only on player index. Recover stale state safely after restart. |

### Pairing and session lifecycle

Pairing currently creates a temporary virtual display and Sunshine stream outside active sessions. Replace the global exclusion with per-player and resource conflicts.

- A third player should be able to pair while two unrelated users play, provided GPU/encoder capacity and unique resources are available.
- Reject pairing requests that conflict with an existing session for the same player, or route them to that user's live stream only when the Sunshine operation is supported safely.
- For temporary pairing, acquire the same stable player identity and compatible endpoint that future gameplay uses. Tear down only temporary resources when pairing completes, fails or times out.
- Map pairing and game lifecycle updates to the existing operation IDs and session/stream IDs in ADR-0002.
- Publish ready only once the stream is actually available; process creation alone is insufficient.

### Shared installed games and input isolation

The initial host will have Steam and Heroic/GOG game installations managed by an administrator. A library such as `/mnt/games` can be mounted read-only into player sandboxes where the title and launcher permit. Writable saves, caches, compatibility prefixes, launcher config, Steam user data and Sunshine credentials must be player-specific.

Some games and launchers write into their installation directory or require per-user files. Such games require validated writable overlays, a supported per-player arrangement, or exclusion from shared-library use. Do not promise zero duplication for every title. Concurrent install/update operations require locking or a maintenance window; a self-service install/update API is outside this PR.

Neither the sandbox nor sharing installed files bypasses Steam/GOG license, DRM, account or concurrent-use requirements. Each user must have the necessary rights/account access.

The baseline Sunshine config enables keyboard and mouse; the current runtime leaves these events to the desktop seat. In independent mode, default to verified per-player controller routing and disable remote keyboard/mouse if they cannot be isolated. Future keyboard/mouse support requires a proven per-session input/seat path. Do not equate separate video outputs with separate input seats.

### Alternatives considered

| Alternative | Evaluation |
|---|---|
| Use one large composite split-screen session | Already works for group gaming, but session-wide lifecycle and startup block independently scheduled users. |
| Run multiple unmodified CouchPlay GUI/daemon processes | Resource-name collisions, pairing conflicts, shared user data and uncontrolled teardown make this unsafe without host-wide coordination. |
| One full VM per user | Stronger isolation and flexible OS support, but duplicates runtime resources and complicates GPU sharing and shared storage. May suit untrusted users or Windows games later. |
| Container per player with a different streaming stack | Viable design, but would diverge from CouchPlay's existing rootless sandbox/runtime and require additional lifecycle and GPU/input integration. |
| Rewrite the complete game-session runtime in .NET | Duplicates the substantial existing Linux integration and introduces a second codebase to maintain. |

## Consequences

### Positive

- Independent users can start and stop their own supported streams without controlling the entire composite session.
- Resource ownership and cleanup become explicit, addressing known collisions.
- Existing split-screen sessions and single-install libraries are retained where compatible.
- The web management application can schedule users without implementing host orchestration itself.

### Negative and trade-offs

- This is the most invasive of the three PRs. Concurrency failures can be nondeterministic and hardware-dependent.
- Existing per-slot assumptions, global device/audio/window state and mutable profiles require substantial audit.
- Capacity depends on the real graphics driver, GPU, encoder, resolution, codec, game workload and host resources. No fixed number of simultaneously playable games is guaranteed.
- Rootless Bubblewrap under a shared desktop account is not a robust boundary for mutually hostile tenants.
- Independent keyboard/mouse, cross-platform hosts, remote-worker scheduling and automatic game installation are deferred.

### Acceptance criteria

- [ ] One-player remote streaming works without inventing a second instance; 2–4 player composite GUI profiles still work.
- [ ] Two independent sessions can stream different entitled games simultaneously, each with its own stable identity, display, audio sink, Sunshine endpoint and correctly attributed controller.
- [ ] Start, stop, crash and failed startup of session A do not cause session B to stop, lose its controller, lose audio or change capture output.
- [ ] Busy player identities, port bundles and devices return predictable conflicts; failed acquisition rolls back without leaks.
- [ ] Temporary pairing for an unrelated player can coexist with running sessions when capacity permits; conflicting pairing is rejected safely.
- [ ] Player-specific credentials, saves, configuration and prefixes are not unintentionally shared; unsupported read-only library cases are documented.
- [ ] Remote keyboard/mouse cannot accidentally control another independent session in the initial supported mode.
- [ ] Shared host resources such as screensaver inhibition and global shortcuts remain correct on overlapping lifecycle transitions.
- [ ] Session IDs and operation/signal semantics remain consistent with ADR-0002; reconnect restores the client view.
- [ ] Existing QtTest and packaging regressions are checked; cleanup works after normal stop, startup failure and abrupt daemon exit/restart.

### Validation plan

| Scenario | Verification |
|---|---|
| Deterministic unit tests | Lease uniqueness, collision handling, rollback, idempotent cleanup, single-player validation and stable identity. |
| Qt/private-bus integration | Concurrent requests, operation/state signals, invalid identifiers, pairing conflicts and restart behavior. |
| Real openSUSE/KDE host | Two concurrent Moonlight clients, Steam and Heroic titles, unique video/audio streams, gamepad input and independent stopping. |
| Failure injection | Encoder/display creation failure, launcher crash, controller disconnect, Sunshine startup failure and PipeWire restart; measure impact on unrelated sessions. |
| Capacity and compatibility | Record actual host GPU/driver, codecs, resolution, frame rate, encoder sessions and affected game workloads. Establish supported concurrency empirically. |

Use the intended Ryzen 9 7900 gaming host with its actual installed GPU and drivers, not assumptions about a future GPU upgrade. Test real games with valid accounts and separate Moonlight clients.

### Estimated implementation work

| Work item | Hours |
|---|---:|
| Coordinator, immutable requests, single-player handling | 6–10 |
| Resource ownership, display/audio/ports/device isolation and hooks | 8–14 |
| Pairing and existing D-Bus API integration | 4–8 |
| Concurrency tests, real-host smoke tests and fixes | 6–10 |
| **Total** | **24–42** |

This estimate assumes the preceding PRs are merged and is a best-effort planning range for the initial supported mode, based on static source inspection. Reliable gamepad attribution, concurrent encoder limitations, global input isolation and real-host failure recovery may require additional investigation. Production hardening, arbitrary game compatibility, cross-platform support, upstream review and a complete management product are excluded.

### Rollout and rollback

Enable independent sessions behind an explicit capability/feature flag until verified on the target host. Preserve composite mode as the default fallback. If cross-session resource or input leakage occurs, disable independent mode, gracefully stop the affected sessions, reclaim owned resources and restore composite execution. No silent data format migration is intended.

## References

- [ADR conventions — Michael Nygard template](https://github.com/architecture-decision-record/architecture-decision-record/blob/main/locales/en-us/templates/decision-record-template-by-michael-nygard/index.md)
- [CouchPlay baseline](https://github.com/hikaps/couchplay/tree/844f0c2b215615a82e80f89fcebd3357b31bdec5)
- [SessionRunner implementation](https://github.com/hikaps/couchplay/blob/844f0c2b215615a82e80f89fcebd3357b31bdec5/src/core/SessionRunner.cpp)
- [SessionManager implementation](https://github.com/hikaps/couchplay/blob/844f0c2b215615a82e80f89fcebd3357b31bdec5/src/core/SessionManager.cpp)
- [VirtualDisplayManager](https://github.com/hikaps/couchplay/blob/844f0c2b215615a82e80f89fcebd3357b31bdec5/src/core/VirtualDisplayManager.cpp)
- [StreamAudio](https://github.com/hikaps/couchplay/blob/844f0c2b215615a82e80f89fcebd3357b31bdec5/src/core/StreamAudio.cpp)
- [SunshineConfig](https://github.com/hikaps/couchplay/blob/844f0c2b215615a82e80f89fcebd3357b31bdec5/src/core/SunshineConfig.cpp)
- [PairingSession](https://github.com/hikaps/couchplay/blob/844f0c2b215615a82e80f89fcebd3357b31bdec5/src/core/PairingSession.h)
- [Sunshine documentation](https://docs.lizardbyte.dev/projects/sunshine/latest/)
- [Bubblewrap](https://github.com/containers/bubblewrap)

---

**Record scope:** Proposed architecture, not accepted or implemented upstream. All concurrency, cleanup and security assertions above are design goals and acceptance criteria, not verified capabilities of the current code.
