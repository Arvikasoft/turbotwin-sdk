// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

// Forward declarations
class UTmpDbConnection;

/**
 * Helper function to create a Multiplayer module connection without exposing delegate conflicts.
 * This is in a separate file to avoid including both Core/Telemetry/Multiplayer binding headers in the same TU.
 */
UTmpDbConnection* CreateMultiplayerConnection(
    const FString& Uri,
    const FString& ModuleName,
    const FString& Token,
    UObject* CallbackTarget,
    const FName& OnConnectFunctionName,
    const FName& OnDisconnectFunctionName,
    const FName& OnConnectErrorFunctionName = NAME_None);

// Helper functions to call methods on UTmpDbConnection without including the full header
bool IsMultiplayerConnectionActive(UTmpDbConnection* Connection);
void DisconnectMultiplayerConnection(UTmpDbConnection* Connection);
