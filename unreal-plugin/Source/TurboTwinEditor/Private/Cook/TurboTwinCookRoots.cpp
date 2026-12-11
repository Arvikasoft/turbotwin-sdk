// Copyright 2026 Arvikasoft.

#include "Cook/TurboTwinCookRoots.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "GameDelegates.h"
#include "Interfaces/IPluginManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinCookRoots, Log, All);

namespace TurboTwinCookRoots
{
	struct FCookRoot
	{
		const TCHAR* ContentRoot;
		const TCHAR* PluginName; // the row is skipped unless this plugin is enabled
	};

	/**
	 * Runtime Interchange parents each glTF material instance to an asset it names only by path
	 * (/InterchangeAssets/gltf/M_Default and its siblings, InterchangeGLTFMaterial.h), so without
	 * this a packaged app draws every runtime glb in the default grey. The whole folder, not a list
	 * of names, so a parent added in a later engine still ships.
	 * The runtime USD phase appends { TEXT("/USDCore/Materials"), TEXT("USDCore") }.
	 */
	static const FCookRoot GTurboTwinCookRoots[] =
	{
		{ TEXT("/InterchangeAssets/gltf"), TEXT("InterchangeAssets") },
		// The generic Interchange material parents (PBRSurfaceMaterial_MR and its siblings). Runtime
		// imports without a glTF parent fall back to them, and so do editor imports that kept a
		// material instance; a packaged build without them logs "Skipped package
		// /InterchangeAssets/Materials/..." and draws the mesh grey.
		{ TEXT("/InterchangeAssets/Materials"), TEXT("InterchangeAssets") },
		// The vertex colour material TurboTwinGltf gives a glTF primitive that has no material.
		{ TEXT("/TurboTwin/Materials/Gltf"), TEXT("TurboTwin") },
	};

	static FDelegateHandle GModifyCookHandle;

	static void AddCookRoots(TConstArrayView<const ITargetPlatform*> /*TargetPlatforms*/, TArray<FName>& InOutPackagesToCook, TArray<FName>& /*InOutPackagesToNeverCook*/)
	{
		IAssetRegistry* AssetRegistry = IAssetRegistry::Get();
		if (!AssetRegistry)
		{
			UE_LOG(LogTurboTwinCookRoots, Warning, TEXT("No asset registry, so no TurboTwin cook roots were added."));
			return;
		}

		for (const FCookRoot& Root : GTurboTwinCookRoots)
		{
			if (!IPluginManager::Get().FindEnabledPlugin(Root.PluginName).IsValid())
			{
				UE_LOG(LogTurboTwinCookRoots, Log, TEXT("%s: plugin %s is not enabled, skipped."), Root.ContentRoot, Root.PluginName);
				continue;
			}

			// The cook has usually scanned everything already, then this returns at once.
			AssetRegistry->ScanPathsSynchronous({ FString(Root.ContentRoot) });
			TArray<FAssetData> Assets;
			AssetRegistry->GetAssetsByPath(FName(Root.ContentRoot), Assets, /*bRecursive=*/true, /*bIncludeOnlyOnDiskAssets=*/true);

			int32 Added = 0;
			for (const FAssetData& Asset : Assets)
			{
				if (!InOutPackagesToCook.Contains(Asset.PackageName))
				{
					InOutPackagesToCook.Add(Asset.PackageName);
					++Added;
				}
			}
			UE_LOG(LogTurboTwinCookRoots, Display, TEXT("%s: %d packages found, %d added to the cook."), Root.ContentRoot, Assets.Num(), Added);
			if (Assets.Num() == 0)
			{
				UE_LOG(LogTurboTwinCookRoots, Warning, TEXT("%s holds no packages: runtime-loaded content that names it falls back to defaults in a packaged build."), Root.ContentRoot);
			}
		}
	}

	void Register()
	{
		if (!GModifyCookHandle.IsValid())
		{
			GModifyCookHandle = FGameDelegates::Get().GetModifyCookDelegate().AddStatic(&AddCookRoots);
		}
	}

	void Unregister()
	{
		if (GModifyCookHandle.IsValid())
		{
			FGameDelegates::Get().GetModifyCookDelegate().Remove(GModifyCookHandle);
			GModifyCookHandle.Reset();
		}
	}
}
