# Connection Recovery & Subscription Replay

How the STDBIntegration module detects dropped SpacetimeDB connections, reconnects each
module independently, and rebuilds the subscriptions the server lost while the socket was down.

## Overview

A TurboTwin session is not a single connection. Each SpacetimeDB module (Core, Telemetry,
Multiplayer) is its own websocket with its own generated binding type
(`UTTcDbConnection`, `UTTtDbConnection`, `UTmpDbConnection`). They can drop and recover
independently, so recovery has to be reasoned about per module, not per session.

Two facts drive the whole design:

1. **A reconnect always opens a brand-new socket.** Both the network-drop path and the
   token-refresh path tear the old connection down and build a fresh one. The server keeps
   **no** subscription state for the new socket, so every subscription that was live on the
   old socket has to be re-issued.
2. **Auto-reconnect does not re-fire `OnConnected`.** The full-connection event only fires
   from `CheckAndBroadcastFullConnection`, which needs a `PendingConnections` entry created
   by `ConnectToSpacetimeDB`. `AttemptModuleReconnect` does not create one, so on a reconnect
   only the per-module `OnModuleReconnected` delegate fires. Recovery therefore hangs off
   `OnModuleReconnected`, not `OnConnected`.

## Architecture

```mermaid
flowchart TD
    Drop["Module socket drops<br/>On{Core,Telemetry,MP}Disconnect"] --> Sched["ScheduleModuleReconnect(id, kind)"]
    Sched --> Backoff["USTDBReconnectController<br/>backoff + ticker + retry state, max 10 tries"]
    Backoff --> Attempt["AttemptModuleReconnect(id, kind)"]
    Attempt -->|"fresh token + switch(kind)"| Create["Create{Core,Telemetry,MP}Connection"]
    Create --> OK["On{Core,Telemetry,MP}Connect"]
    OK --> RB["OnModuleReconnected.Broadcast(id, kind)"]
    RB --> Backend["USTDBBackendSubsystem::HandleModuleReconnected"]
    Backend --> Health{"ModuleHealth<br/>IsFullyConnected?"}
    Health -->|"prior state = Error<br/>(all modules had dropped)"| FullRec["RecoverCoreSubscriptionsAfterReconnect"]
    Health -->|"prior state = Degraded<br/>+ Core dropped"| FullRec
    Health -->|"prior state = Degraded<br/>+ Telemetry dropped, Core did not"| TelRec["RecoverTelemetrySubscriptionsAfterReconnect"]
    Health -->|"prior state = Degraded<br/>+ only Multiplayer dropped"| MP["restore Ready<br/>(MP reattached via OnModuleTransportReconnected)"]
```

## The reconnect state machine

The backoff/ticker/retry-state logic lives in a generic, binding-agnostic helper,
`USTDBReconnectController`, so it is **not** duplicated per module (and can be reused by
customer-side connection subsystems, e.g. a customer's own module manager). `USTDBConnectionManager`
owns one controller and supplies the only module-specific step (rebuilding the typed
connection) as a callback.

### `USTDBReconnectController` (generic, in STDBIntegration)

Knows nothing about any binding type. Keyed by an opaque `FName`.

| Member | Role |
|--------|------|
| `ScheduleReconnect(Key, TFunction<bool()> AttemptFn, TFunction<void()> AbandonFn = nullptr)` | Arms a one-shot `FTSTicker` after the backoff delay. Gives up at `MaxRetries`. On fire, runs `AttemptFn`; advances the retry count only if it returns `true`, and then arms a handshake watchdog (`HandshakeTimeoutSeconds`, 15s): with no `NotifyConnected` / reschedule / `Cancel` by then, it calls `AbandonFn` and schedules the next attempt. |
| `RetryNow(Key, AttemptFn, AbandonFn)` | Resets Key's retry state and attempts on the next tick (backs `ReconnectNow`). |
| `HasGivenUp(Key)` | True once Key ran out of retry or deferral budget. |
| `NotifyConnected(Key)` | Clears retry state + timer on success. Returns whether the key was actively reconnecting (so the caller knows whether to fire a "reconnected" event). |
| `Cancel(Key)` / `CancelAll()` | Cancel pending timers + state. |
| `SetSuspended(bool)` | Gate scheduling during intentional teardown. |
| backoff | `min(BaseSeconds * 2^RetryCount, MaxDelaySeconds)`, defaults `2s`/`30s` -> 2s, 4s, 8s, 16s, 30s, 30s ...; `MaxRetries = 10`. |

!!! note "Deferred vs. real attempts"
    `AttemptFn` returns `true` only when it issued a real connection attempt. A deferred
    attempt (e.g. no auth token yet) returns `false`, which leaves the retry count unchanged
    and re-arms at the same delay - so a token outage keeps retrying at the current cadence
    instead of backing off and giving up. This preserves the original platform behavior.

### `USTDBConnectionManager` (platform glue)

| Piece | Role |
|-------|------|
| `ESTDBModuleKind` | `{ Core, Telemetry, Multiplayer, BugReport }` - composed with the connection id into the controller `Key` via `MakeReconnectKey`. |
| `ScheduleModuleReconnect` | Sets the reconnect reason, then calls `ReconnectController->ScheduleReconnect(Key, [this]{ return AttemptModuleReconnect(...); })`. |
| `AttemptModuleReconnect` | Fetches a fresh token, then `switch (Module)` -> `Create{Core,Telemetry,MP}Connection`. Returns `true` on a real attempt, `false` when deferred/skipped. The only per-module branch. |
| `On{Core,Telemetry,MP}Connect` | On success, `ReconnectController->NotifyConnected(Key)`; if it was reconnecting, broadcast `OnModuleReconnected`. |

`bDisconnectingIntentionally` + `CancelReconnects()` suppress auto-reconnect during an
intentional teardown, so closing a session does not trigger retries. A token refresh
(`OnAuthTokenUpdated`) disconnects all and reconnects with the new token, tagging
`CurrentReconnectReason = TokenRefresh` so downstream consumers can treat it as a transient
blip (Degraded) rather than an error.

!!! tip "Reusing the controller for a new module"
    A customer-side connection subsystem can own its own `USTDBReconnectController` and drive
    it identically: build a stable `Key`, call `ScheduleReconnect` from its disconnect handler
    with a callback that rebuilds its typed connection + pulls a token from
    `UWorkOSAuthSubsystem`, and call `NotifyConnected` on success. No reconnect logic is copied.

## Subscription recovery (`USTDBBackendSubsystem`)

`HandleModuleDisconnected` clears the module's `ModuleHealth` flag and **records the drop**
(`bCoreRecoveryPending` / `bTelemetryRecoveryPending`; Multiplayer is not recorded, it
reattaches itself). `HandleModuleReconnected` updates `ModuleHealth`, broadcasts
`OnModuleTransportReconnected` (the per-module "fresh socket, no server state" signal that the
Multiplayer subsystem listens to for its own `HardReattachMp`), and once **every** module is
connected again, recovers based on prior session state and which sockets dropped - not on
which module happened to come back last:

```mermaid
stateDiagram-v2
    [*] --> Ready
    Ready --> Degraded: some (not all) modules drop
    Ready --> Error: all modules drop
    Degraded --> Subscribing: all back, Core had dropped<br/>RecoverCoreSubscriptionsAfterReconnect
    Degraded --> Ready: all back, Core had not dropped<br/>(replay telemetry if it dropped)
    Error --> Subscribing: all reconnected<br/>RecoverCoreSubscriptionsAfterReconnect
    Subscribing --> Ready: HandleInitialStateSynced
```

| Prior state | Recorded drops (not yet recovered) | Recovery |
|-------------|------------------------------------|----------|
| **Error** (full drop) | all | `RecoverCoreSubscriptionsAfterReconnect` - every socket is fresh |
| **Degraded** | Core (with or without others) | `RecoverCoreSubscriptionsAfterReconnect` (also replays telemetry if that socket was replaced) |
| **Degraded** | Telemetry, not Core | `RecoverTelemetrySubscriptionsAfterReconnect` + restore Ready |
| **Degraded** | none (Multiplayer only) | restore Ready (MP already reattached via `OnModuleTransportReconnected`) |

A drop is recorded until a recovery consumes it, not just for one Degraded episode: a socket
that dropped while the session was Subscribing (which never enters Degraded) is rebuilt at the
next Degraded recovery. The record is deliberately not cleared when `HandleInitialStateSynced`
declares Ready, because a sync still queued from a socket that has since closed would erase a
real drop.

!!! warning "Recover what dropped, not the module that came back last"
    Drops overlap: Core and Telemetry can be down together, with Core back first. Keying on
    the last module back (Telemetry) replayed telemetry only and declared Ready over a fresh,
    unsubscribed core socket, so everything read from the core cache at session-ready came
    back empty. Recovering only the recorded drops still avoids double-binding: a partial drop
    replaces **only** the dropped sockets, and `BindDelegates` rebinds wholesale with
    non-unique `AddDynamic`, so it must only run against a core socket that was replaced.

!!! note "Why recovery waits for every module"
    A core rebuild re-registers every dynamic twin's transform stream. While the telemetry
    socket is down, `SubscribeToTransformStream` returns early and the stream drops out of the
    replay list, so a core rebuild must not start before telemetry is back.

### `RecoverCoreSubscriptionsAfterReconnect`

Runs the full rebuild, in order:

1. **`UpdateConnectionHandler`** - repoint the SubscriptionManager's `PrimarySTDBConnection` /
   `PrimaryTelemetryConnection` at the fresh sockets. This is the critical step: because
   `OnConnected` does not re-fire on reconnect (see Overview), the cached pointers still point
   at the dead socket. It only swaps when the cached pointer is null/inactive, so it is a
   no-op when already current.
2. **`BindDelegates`** - rebind core table event delegates to the new socket's table objects.
3. **`StartProjectSubscriptions`** - re-issue the base subscriptions (digital_twin, properties,
   models, ...). Drives the session back to Ready via `HandleInitialStateSynced`.
4. **`ResubscribeAllExtraTables`** - replay explicit per-twin extra tables.
5. **`ResubscribeAllTelemetry`** - replay telemetry if that socket was replaced too (full drop,
   or Core and Telemetry both dropped). It skips the replay when the telemetry socket survived.

### `RecoverTelemetrySubscriptionsAfterReconnect`

For a partial drop where Telemetry dropped but Core did not. Repoints the telemetry connection (core stays untouched,
still active) and calls `ResubscribeAllTelemetry`. The core data path is not disturbed.

## Subscription replay (`USTDBSubscriptionManager`)

Both replay functions follow the same "drop stale, re-issue from remembered state" pattern.
The handles from the old socket are dropped **locally** (no unsubscribe message - the socket
is gone), then re-created from the authoritative "what should be subscribed" maps.

| Function | Replays | Source of truth |
|----------|---------|-----------------|
| `ResubscribeAllExtraTables` | Explicit per-twin tables from `SubscribeToTablesForTwin` | `ExtraTablesByTwin` |
| `ResubscribeAllTelemetry` | Per-twin telemetry, named streams, per-stream transforms | `RequiredTablesByTwin`, `ActiveStreamSubscriptions`, `ActiveTransformStreamSubscriptions` |

!!! note "Snapshot before re-subscribing"
    The subscribe helpers (`SubscribeToPerTwinTelemetry`, etc.) re-populate the very maps
    being iterated, so `ResubscribeAllTelemetry` snapshots the twin/stream keys first to avoid
    mutating a container mid-iteration. The helpers are also idempotent (they short-circuit on
    an existing entry), so any concurrent `OnSessionReady`-driven re-subscription no-ops rather
    than duplicating.

!!! note "Per-twin model data is also re-driven by OnSessionReady"
    `SubscribeToTwinData` (the two-stage, model-driven per-twin path) is rebuilt indirectly:
    `OnSessionReady` re-broadcasts up through `TurboTwinSubsystem`, and its listeners (HUD,
    twin actors, cascade subsystem) re-scan actors and re-call `SubscribeToTwinData`. The
    explicit `ResubscribeAll*` functions cover the subscriptions that have no such listener.

## What is intentionally not replayed directly

- **`ActiveTelemetryLinkSubscriptions`** live on the **core** connection (`UTTcSubscriptionHandle`),
  so a telemetry-only drop does not lose them.
- **`ActiveTelemetrySubscription`** (the legacy global `twin_transform` subscription) is not
  replayed by `ResubscribeAllTelemetry`; per-stream transforms are covered instead.

## Related Files

| File | Description |
|------|-------------|
| `Public/STDBReconnectController.h` / `Private/STDBReconnectController.cpp` | Generic, binding-agnostic backoff/ticker/retry-state scheduler. Reusable by any connection owner. |
| `Public/STDBConnectionManager.h` / `Private/STDBConnectionManager.cpp` | Owns the controller, per-module connect/disconnect, `MakeReconnectKey`, `AttemptModuleReconnect` |
| `Public/STDBBackendSubsystem.h` / `Private/STDBBackendSubsystem.cpp` | `HandleModuleReconnected`, `RecoverCoreSubscriptionsAfterReconnect`, `RecoverTelemetrySubscriptionsAfterReconnect` |
| `Public/STDBSubscriptionManager.h` / `Private/STDBSubscriptionManager.cpp` | `ResubscribeAllExtraTables`, `ResubscribeAllTelemetry`, per-twin/stream subscribe helpers |
| `Private/STDBSubscriptionManager.md` | Subscription manager deep-dive |
