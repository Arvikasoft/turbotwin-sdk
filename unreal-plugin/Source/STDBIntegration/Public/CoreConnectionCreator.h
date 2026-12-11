// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

// Forward declarations
class UTTcDbConnection;

/**
 * Helper function to create a Core module connection without exposing delegate conflicts.
 * This is in a separate file to avoid including both Core and Telemetry binding headers in the same TU.
 */
STDBINTEGRATION_API UTTcDbConnection* CreateCoreConnection(
    const FString& Uri,
    const FString& ModuleName,
    const FString& Token,
    UObject* CallbackTarget,
    const FName& OnConnectFunctionName,
    const FName& OnDisconnectFunctionName,
    const FName& OnConnectErrorFunctionName = NAME_None);
