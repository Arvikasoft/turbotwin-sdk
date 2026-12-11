// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

class UTTcDbConnection;
class UTTtDbConnection;
class UTTaDbConnection;

/**
 * Shared utility functions for helper function libraries.
 *
 * Provides common connection resolution and retrieval logic used by
 * DtdlHelperFunctionLibrary, ComponentHelperFunctionLibrary, and
 * TelemetryHelperFunctionLibrary.
 */
class STDBINTEGRATION_API FSTDBHelperUtilities
{
public:
	/**
	 * Resolves the connection name to use.
	 * If OptionalConnectionName is empty, returns STDBBackendSubsystem::GetCurrentConnectionName().
	 * Otherwise returns the provided OptionalConnectionName.
	 *
	 * @param OptionalConnectionName The connection name to resolve (empty = use default)
	 * @return Resolved connection name
	 */
	static FString ResolveConnectionName(const FString& OptionalConnectionName);

	/**
	 * Gets the Core module DB connection, resolving the connection name if needed.
	 *
	 * @param OptionalConnectionName Connection name override. If empty, uses the current
	 *                               active connection from STDBBackendSubsystem.
	 * @return The DB connection, or nullptr if not available
	 */
	static UTTcDbConnection* GetCoreConnection(const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Gets the Telemetry module DB connection, resolving the connection name if needed.
	 *
	 * @param OptionalConnectionName Connection name override. If empty, uses the current
	 *                               active connection from STDBBackendSubsystem.
	 * @return The DB connection, or nullptr if not available
	 */
	static UTTtDbConnection* GetTelemetryConnection(const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Gets the per-org Asset module DB connection.
	 *
	 * Unlike core/telemetry/multiplayer, the asset module is not in the
	 * ConnectionId-keyed map — it's a singleton lifecycle owned by
	 * USTDBConnectionManager (mirrors the bug-report shape). Returns nullptr
	 * when the asset module has not been connected yet (the caller must have
	 * called USTDBConnectionManager::ConnectAssetModule first).
	 *
	 * @return The connection, or nullptr if not yet connected.
	 */
	static UTTaDbConnection* GetAssetConnection();
};
