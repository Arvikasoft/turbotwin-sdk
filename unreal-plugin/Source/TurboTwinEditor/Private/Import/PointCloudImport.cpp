// Copyright 2026 Arvikasoft.

#include "Import/PointCloudImport.h"

#if WITH_TURBOTWIN_POINT_CLOUD_IMPORT
#include "AssetRegistry/AssetRegistryModule.h"
#include "LidarPointCloud.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#endif

namespace TurboTwinPointCloudImport
{
	bool IsAvailable()
	{
		return WITH_TURBOTWIN_POINT_CLOUD_IMPORT != 0;
	}

	UObject* ImportFile(const FString& SourceFile, const FString& DestPath, FString& OutError)
	{
#if WITH_TURBOTWIN_POINT_CLOUD_IMPORT
		const FString AssetName = FPackageName::GetShortName(DestPath);
		UPackage* Package = CreatePackage(*(DestPath / AssetName));
		if (!Package)
		{
			OutError = FString::Printf(TEXT("could not create a package for %s."), *(DestPath / AssetName));
			return nullptr;
		}
		// Loads an earlier import, so CreateFromFile replaces it in place.
		Package->FullyLoad();

		// Synchronous, so the editor freezes while it runs (2 s at 5M points, 11 s at 50M
		// on a fast machine). Saving during the plugin's async import silently writes an empty
		// asset, so going async means holding the save until the plugin releases its locks.
		bool bImported = false;
		ULidarPointCloud* Cloud = ULidarPointCloud::CreateFromFile(SourceFile,
			FLidarPointCloudAsyncParameters(false, nullptr, [&bImported](bool bSuccess) { bImported = bSuccess; }),
			nullptr, Package, FName(*AssetName), RF_Public | RF_Standalone);
		if (!Cloud || !bImported || Cloud->GetNumPoints() == 0)
		{
			OutError = FString::Printf(TEXT("the LiDAR plugin read no points from %s."), *SourceFile);
			return nullptr;
		}

		// The plugin saves this path into the asset and it survives the cook, so it would ship the
		// developer's disk layout in every pak. Reimports go through the Assets tab, not this path.
		Cloud->SetSourcePath(FString());

		FAssetRegistryModule::AssetCreated(Cloud);
		return Cloud;
#else
		OutError = TEXT("the LidarPointCloud plugin is not enabled in this project.");
		return nullptr;
#endif
	}

	bool TryGetBounds(const UObject* Object, FBox& OutBoundsCm)
	{
#if WITH_TURBOTWIN_POINT_CLOUD_IMPORT
		if (const ULidarPointCloud* Cloud = Cast<ULidarPointCloud>(Object))
		{
			OutBoundsCm = Cloud->GetBounds();
			return true;
		}
#endif
		return false;
	}
}
