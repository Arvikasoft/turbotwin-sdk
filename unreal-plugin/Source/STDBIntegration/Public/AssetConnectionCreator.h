// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

// Forward declaration — the asset bindings header is included only in the .cpp to
// avoid delegate-name conflicts with the other Spacetime bindings (same isolation
// pattern as CoreConnectionCreator / TelemetryConnectionCreator /
// BugReportConnectionCreator).
class UTTaDbConnection;

/**
 * Build a connection to the per-org `{org_slug}-assets` module.
 *
 * @param Uri                        Server URI (e.g. `wss://<your instance>`).
 * @param ModuleName                 Per-org asset module database name, e.g. `"myorg-assets"`.
 * @param Token                      WorkOS JWT with the org_id claim the asset module expects.
 * @param CallbackTarget             UObject receiving the connect/disconnect UFUNCTION callbacks.
 * @param OnConnectFunctionName      Name of the `UFUNCTION void(UTTaDbConnection*, FSpacetimeDBIdentity, const FString&)` handler.
 * @param OnDisconnectFunctionName   Name of the `UFUNCTION void(UTTaDbConnection*, const FString&)` handler.
 * @param OnConnectErrorFunctionName Optional `UFUNCTION void(const FString&)` handler for a failed handshake.
 */
STDBINTEGRATION_API UTTaDbConnection* CreateAssetConnection(
    const FString& Uri,
    const FString& ModuleName,
    const FString& Token,
    UObject* CallbackTarget,
    const FName& OnConnectFunctionName,
    const FName& OnDisconnectFunctionName,
    const FName& OnConnectErrorFunctionName = NAME_None);

/** True if the connection is non-null and currently active. */
STDBINTEGRATION_API bool IsAssetConnectionActive(UTTaDbConnection* Connection);

/** Closes the connection if it's live. Safe to pass nullptr. */
STDBINTEGRATION_API void DisconnectAssetConnection(UTTaDbConnection* Connection);
