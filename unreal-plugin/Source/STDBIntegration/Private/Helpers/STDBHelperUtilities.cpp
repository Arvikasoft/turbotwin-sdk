// Copyright 2026 Arvikasoft.

#include "Helpers/STDBHelperUtilities.h"
#include "STDBConnectionManager.h"
#include "STDBBackendSubsystem.h"
#include "Engine/Engine.h"

FString FSTDBHelperUtilities::ResolveConnectionName(const FString& OptionalConnectionName)
{
	if (!OptionalConnectionName.IsEmpty())
	{
		return OptionalConnectionName;
	}

	// Fall back to STDBBackendSubsystem's current connection
	USTDBBackendSubsystem* BackendSubsystem = GEngine->GetEngineSubsystem<USTDBBackendSubsystem>();
	if (BackendSubsystem)
	{
		return BackendSubsystem->GetCurrentConnectionName();
	}

	// No connection available - return empty (callers will handle gracefully)
	return FString();
}

UTTcDbConnection* FSTDBHelperUtilities::GetCoreConnection(const FString& OptionalConnectionName)
{
	const FString EffectiveConnectionName = ResolveConnectionName(OptionalConnectionName);
	if (EffectiveConnectionName.IsEmpty())
	{
		return nullptr;
	}

	USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
	if (!ConnectionManager)
	{
		return nullptr;
	}

	return ConnectionManager->GetCoreConnection(EffectiveConnectionName);
}

UTTtDbConnection* FSTDBHelperUtilities::GetTelemetryConnection(const FString& OptionalConnectionName)
{
	const FString EffectiveConnectionName = ResolveConnectionName(OptionalConnectionName);
	if (EffectiveConnectionName.IsEmpty())
	{
		return nullptr;
	}

	USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
	if (!ConnectionManager)
	{
		return nullptr;
	}

	return ConnectionManager->GetTelemetryConnection(EffectiveConnectionName);
}

UTTaDbConnection* FSTDBHelperUtilities::GetAssetConnection()
{
	USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
	if (!ConnectionManager)
	{
		return nullptr;
	}

	// The asset module is a per-org singleton (no ConnectionId-keyed lookup);
	// the manager exposes the live UTTaDbConnection* directly.
	return ConnectionManager->GetAssetConnection();
}
