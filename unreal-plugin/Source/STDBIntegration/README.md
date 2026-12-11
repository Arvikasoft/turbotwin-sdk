# STDBIntegration

SpacetimeDB connectivity for the Unreal client: connection management,
subscriptions, and event handling for the Core, Telemetry, and Multiplayer
modules. Auth lives in the separate **WorkOSAuth** module
(`Source/WorkOSAuth/`).

## Connection recovery

Each module (Core, Telemetry, Multiplayer) reconnects **independently** with
exponential backoff, and the subscriptions the server drops on a lost socket are
replayed on the fresh connection. State machine and replay flow:
[Reconnection.md](Reconnection.md).

## Related docs

- [Reconnection & subscription replay](Reconnection.md)
- [Subscription Manager deep-dive](Private/STDBSubscriptionManager.md)
