// Copyright 2026 Arvikasoft.

#include "ProjectSettings/TurboTwinProjectConfigSubsystem.h"

#include "ProjectSettings/TurboTwinSettings.h"
#include "TurboTwinSubsystem.h"
#include "Helpers/STDBHelperUtilities.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTcUeProjectConfigTable.g.h"
#include "Engine/Engine.h"

void UTurboTwinProjectConfigSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Collection.InitializeDependency<UTurboTwinSubsystem>();
	if (UTurboTwinSubsystem* TTSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
	{
		TTSubsystem->OnSessionReady.AddDynamic(this, &UTurboTwinProjectConfigSubsystem::HandleSessionReady);
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("[UeProjectConfig] UTurboTwinSubsystem not found, ue_project_config overrides will NOT apply"));
	}
}

void UTurboTwinProjectConfigSubsystem::Deinitialize()
{
	if (GEngine)
	{
		if (UTurboTwinSubsystem* TTSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
		{
			TTSubsystem->OnSessionReady.RemoveDynamic(this, &UTurboTwinProjectConfigSubsystem::HandleSessionReady);
		}
	}
	Super::Deinitialize();
}

void UTurboTwinProjectConfigSubsystem::HandleSessionReady(const FString& ConnectionName)
{
	BindTableDelegates();
	Reapply();
}

void UTurboTwinProjectConfigSubsystem::BindTableDelegates()
{
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(FString());
	if (!Conn || !Conn->Db || !Conn->Db->UeProjectConfig)
	{
		UE_LOG(LogTemp, Warning, TEXT("[UeProjectConfig] Core connection or table handle unavailable, cannot bind"));
		return;
	}

	// Rebind per connection object: after a disconnect/reconnect the previous
	// UTTcDbConnection (and its delegates) are gone, so a once-only flag would
	// silently stop live updates.
	if (BoundConnection.Get() == Conn)
	{
		return;
	}

	Conn->Db->UeProjectConfig->OnInsert.AddDynamic(this, &UTurboTwinProjectConfigSubsystem::HandleConfigRowChanged);
	Conn->Db->UeProjectConfig->OnUpdate.AddDynamic(this, &UTurboTwinProjectConfigSubsystem::HandleConfigUpdate);
	Conn->Db->UeProjectConfig->OnDelete.AddDynamic(this, &UTurboTwinProjectConfigSubsystem::HandleConfigRowChanged);
	BoundConnection = Conn;
	UE_LOG(LogTemp, Log, TEXT("[UeProjectConfig] Bound to ue_project_config table events"));
}

void UTurboTwinProjectConfigSubsystem::HandleConfigRowChanged(const FTTcEventContext& Context, const FTTcUeProjectConfigType& Row)
{
	Reapply();
}

void UTurboTwinProjectConfigSubsystem::HandleConfigUpdate(const FTTcEventContext& Context, const FTTcUeProjectConfigType& OldRow, const FTTcUeProjectConfigType& NewRow)
{
	Reapply();
}

void UTurboTwinProjectConfigSubsystem::Reapply()
{
	UTurboTwinSettings* Settings = GetMutableDefault<UTurboTwinSettings>();

	// Base: the plugin defaults (same values as the Effective* field initialisers; Settings
	// IS the CDO, so they have to be restated here). Only Transient fields are written.
	// Never write a field the graphics tier sets (UTurboTwinGameUserSettings::ApplyPluginTier):
	// the tier wins, and a reapply here runs after it on every session-ready.
	Settings->EffectiveSceneYawOffsetDegrees = 90.0;
	Settings->bEffectiveAutoTeleportPlayerToProjectOrigin = true;
	Settings->bEffectiveClampDynamicTwinsToTerrain = false;
	Settings->bEffectiveClampStaticTwinsToTerrain = false;

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(FString());
	if (!Conn || !Conn->Db || !Conn->Db->UeProjectConfig)
	{
		return;
	}

	const TArray<FTTcUeProjectConfigType> Rows = Conn->Db->UeProjectConfig->Iter();
	if (Rows.Num() == 0)
	{
		UE_LOG(LogTemp, Log, TEXT("[UeProjectConfig] No ue_project_config row, plugin defaults apply"));
		return;
	}

	const FTTcUeProjectConfigType& Row = Rows[0];
	if (Row.SceneYawOffsetDeg.IsSet())
	{
		Settings->EffectiveSceneYawOffsetDegrees = Row.SceneYawOffsetDeg.Value;
	}
	if (Row.AutoTeleportPlayerToProjectOrigin.IsSet())
	{
		Settings->bEffectiveAutoTeleportPlayerToProjectOrigin = Row.AutoTeleportPlayerToProjectOrigin.Value;
	}
	if (Row.ClampDynamicTwinsToTerrain.IsSet())
	{
		Settings->bEffectiveClampDynamicTwinsToTerrain = Row.ClampDynamicTwinsToTerrain.Value;
	}
	if (Row.ClampStaticTwinsToTerrain.IsSet())
	{
		Settings->bEffectiveClampStaticTwinsToTerrain = Row.ClampStaticTwinsToTerrain.Value;
	}

	UE_LOG(LogTemp, Log,
		TEXT("[UeProjectConfig] Applied ue_project_config: YawDeg=%f AutoTeleport=%s ClampTerrain=%s ClampStatic=%s"),
		Settings->EffectiveSceneYawOffsetDegrees,
		Settings->bEffectiveAutoTeleportPlayerToProjectOrigin ? TEXT("true") : TEXT("false"),
		Settings->bEffectiveClampDynamicTwinsToTerrain ? TEXT("true") : TEXT("false"),
		Settings->bEffectiveClampStaticTwinsToTerrain ? TEXT("true") : TEXT("false"));
}
