// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

// Forward declarations
class UTTtDbConnection;

/**
 * Helper function to create a Telemetry module connection without exposing delegate conflicts.
 * This is in a separate file to avoid including both Core and Telemetry binding headers in the same TU.
 */
UTTtDbConnection* CreateTelemetryConnection(
    const FString& Uri,
    const FString& ModuleName,
    const FString& Token,
    UObject* CallbackTarget,
    const FName& OnConnectFunctionName,
    const FName& OnDisconnectFunctionName,
    const FName& OnConnectErrorFunctionName = NAME_None);

// Helper functions to call methods on UTTtDbConnection without including the full header
bool IsTelemetryConnectionActive(UTTtDbConnection* Connection);
void DisconnectTelemetryConnection(UTTtDbConnection* Connection);
