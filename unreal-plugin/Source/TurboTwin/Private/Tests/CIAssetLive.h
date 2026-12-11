// Copyright 2026 Arvikasoft.
//
// Shared by the live TurboTwin.CI.* asset tests (CIAssetPaksTest.cpp, CIAssetRenditionsTest.cpp):
// the game's mount subsystem and the lookup of a test asset by name in the signed-in session.

#pragma once

#include "CoreMinimal.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Helpers/STDBHelperUtilities.h"
#include "ModuleBindings/Tables/TTaMyAssetTable.g.h"
#include "System/AssetMountSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CIAssetLive
{
	/** Sign-in, the project connection and the asset tables' first snapshot. */
	constexpr double ConnectTimeoutSeconds = 180.0;

	inline UTurboTwinAssetMountSubsystem* FindMountSubsystem()
	{
		if (!GEngine)
		{
			return nullptr;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::Game && Context.OwningGameInstance)
			{
				return Context.OwningGameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>();
			}
		}
		return nullptr;
	}

	/** The asset_id of the my_asset row named Name, or -1 when the CI user sees none. */
	inline int64 FindAssetId(const FString& Name, int32& OutMatches)
	{
		OutMatches = 0;
		UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
		if (!Conn || !Conn->Db || !Conn->Db->MyAsset)
		{
			return -1;
		}
		int64 Found = -1;
		for (const FTTaAssetType& Row : Conn->Db->MyAsset->Iter())
		{
			if (Row.Name.Equals(Name, ESearchCase::CaseSensitive))
			{
				Found = static_cast<int64>(Row.AssetId);
				++OutMatches;
			}
		}
		return Found;
	}
}

#endif
