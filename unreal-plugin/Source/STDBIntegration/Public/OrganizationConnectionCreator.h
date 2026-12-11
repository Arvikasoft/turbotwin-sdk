// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

// Forward declarations
class UTToDbConnection;

/**
 * Helper function to create an Organization module connection without exposing delegate conflicts.
 * This is in a separate file to avoid including both Admin and Core/Telemetry binding headers in the same TU.
 */
UTToDbConnection* CreateOrganizationConnection(
    const FString& Uri,
    const FString& ModuleName,
    const FString& Token,
    UObject* CallbackTarget,
    const FName& OnConnectFunctionName,
    const FName& OnDisconnectFunctionName);

// Helper functions to call methods on UTToDbConnection without including the full header
bool IsOrganizationConnectionActive(UTToDbConnection* Connection);
void DisconnectOrganizationConnection(UTToDbConnection* Connection);
