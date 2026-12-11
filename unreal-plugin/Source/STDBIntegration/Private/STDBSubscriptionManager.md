# USTDBSubscriptionManager

Manages data subscriptions and real-time synchronization with SpacetimeDB.

## Overview

The Subscription Manager handles:
- Subscribing to twin, model, and telemetry data
- Managing active subscriptions lifecycle
- Processing incoming data updates
- Distributing changes to event handlers

## Key Responsibilities

1. **Subscription Lifecycle** - Create, update, and teardown subscriptions
2. **Data Synchronization** - Keep local cache in sync with database
3. **Event Distribution** - Route updates to appropriate handlers
4. **Query Management** - Handle subscription queries and filters

## Quick Reference

### Get Subscription Manager
```cpp
USTDBBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<USTDBBackendSubsystem>();
USTDBSubscriptionManager* SubManager = Backend->GetSubscriptionManager();
```

### Subscribe to Data
```cpp
// Subscribe to all twins of a model type
SubManager->SubscribeToTwinsByModel("dtmi:example:Building;1");

// Subscribe to specific twin
SubManager->SubscribeToTwin(TwinId);

// Subscribe to telemetry
SubManager->SubscribeToTelemetry(TwinId);
```

### Check Subscription Status
```cpp
bool bSubscribed = SubManager->IsSubscribedToTwin(TwinId);
TArray<FString> ActiveSubs = SubManager->GetActiveSubscriptions();
```

## Related Classes

| Class | Description |
|-------|-------------|
| `USTDBBackendSubsystem` | Parent subsystem that owns the subscription manager |
| `USTDBCoreTwinEventHandler` | Receives twin updates from subscriptions |
| `USTDBPropertyEventHandler` | Receives property updates |
| `USTDBTelemetryEventHandler` | Receives telemetry updates |
