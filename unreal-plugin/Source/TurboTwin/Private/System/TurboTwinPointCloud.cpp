// Copyright 2026 Arvikasoft.

#include "System/TurboTwinPointCloud.h"

#include "USDMeshCacheTypes.h"
#include "TwinAssetActor.h"
#include "Components/MeshComponent.h"
#include "Materials/MaterialInterface.h"

#if WITH_TURBOTWIN_POINT_CLOUD
#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "LidarPointCloud.h"
#include "LidarPointCloudComponent.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinPointCloud, Log, All);

namespace TurboTwinPointCloud
{
	bool IsAvailable()
	{
		return WITH_TURBOTWIN_POINT_CLOUD != 0;
	}

	bool RefusesMaterial(const UMeshComponent* Component, const UMaterialInterface* Material)
	{
#if WITH_TURBOTWIN_POINT_CLOUD
		// GetUsageByFlag only reads the flag. CheckMaterialUsage(_Concurrent) would, in the editor, set
		// it on the shared base material and recompile it.
		return Component && Material && Component->IsA<ULidarPointCloudComponent>()
			&& !Material->GetUsageByFlag(MATUSAGE_LidarPointCloud);
#else
		return false;
#endif
	}

	bool IsCloudComponent(const UMeshComponent* Component)
	{
#if WITH_TURBOTWIN_POINT_CLOUD
		return Component && Component->IsA<ULidarPointCloudComponent>();
#else
		return false;
#endif
	}

	UMaterialInterface* GetAssignedMaterial(const UMeshComponent& Component)
	{
#if WITH_TURBOTWIN_POINT_CLOUD
		// The plugin keeps it in a private UPROPERTY with no getter.
		static const FObjectPropertyBase* Property =
			FindFProperty<FObjectPropertyBase>(ULidarPointCloudComponent::StaticClass(), TEXT("CustomMaterial"));
		if (Property && Component.IsA<ULidarPointCloudComponent>())
		{
			return Cast<UMaterialInterface>(Property->GetObjectPropertyValue_InContainer(&Component));
		}
#endif
		return nullptr;
	}

	bool IsFileFormat(const FString& Format)
	{
		return Format.Equals(TEXT("laz"), ESearchCase::IgnoreCase) || Format.Equals(TEXT("las"), ESearchCase::IgnoreCase);
	}

	bool IsFileSizeAllowed(int64 SizeBytes)
	{
		// One fixed limit for every machine, on file size because that is known before the
		// download. A 2 GB laz could still be about 170M points and 7 GB of RAM (measured 590 MB and
		// 2 GB of RAM at 50M points). Base it on point count and free memory if viewers still struggle.
		constexpr int64 MaxFileBytes = 2LL * 1024 * 1024 * 1024;
		return SizeBytes <= MaxFileBytes;
	}

	UObject* LoadFile(const FString& FilePath, TFunction<void(bool)> OnComplete, FString& OutError)
	{
#if WITH_TURBOTWIN_POINT_CLOUD
		// The plugin only calls back when the file exists at the moment it looks.
		if (!IFileManager::Get().FileExists(*FilePath))
		{
			OutError = FString::Printf(TEXT("%s does not exist."), *FilePath);
			return nullptr;
		}
		// The plugin narrows the path it gives laszip to ANSI, so a Windows user name with
		// non-ASCII letters in the cache path cannot open; this refuses such a path with a clear error.
		if (!FCString::IsPureAnsi(*FilePath))
		{
			OutError = FString::Printf(TEXT("the LiDAR plugin cannot open a path with non-ASCII letters: %s"), *FilePath);
			return nullptr;
		}

		// This runs on the plugin's worker thread with the cloud's locks held, and the plugin has
		// game-thread work queued behind them, so hand off and return rather than do anything here.
		const auto Complete = [OnComplete = MoveTemp(OnComplete)](bool bSuccess)
		{
			AsyncTask(ENamedThreads::GameThread, [OnComplete, bSuccess]() { OnComplete(bSuccess); });
		};
		return ULidarPointCloud::CreateFromFile(FilePath, FLidarPointCloudAsyncParameters(/*bUseAsync=*/true, nullptr, Complete));
#else
		OutError = TEXT("this build has no LidarPointCloud plugin.");
		return nullptr;
#endif
	}

	bool HasPoints(const UObject* Cloud)
	{
#if WITH_TURBOTWIN_POINT_CLOUD
		const ULidarPointCloud* LidarCloud = Cast<ULidarPointCloud>(Cloud);
		return LidarCloud && LidarCloud->GetNumPoints() > 0;
#else
		return false;
#endif
	}

	FVector GetFileOriginOffset(const UObject* Cloud)
	{
#if WITH_TURBOTWIN_POINT_CLOUD
		const ULidarPointCloud* LidarCloud = Cast<ULidarPointCloud>(Cloud);
		if (!LidarCloud)
		{
			return FVector::ZeroVector;
		}

		// MAX_ABS_COORD_M in bevy-client's point_cloud/loader.rs.
		constexpr double MaxRecentredCm = 200000.0 * 100.0;

		// LocationOffset is OriginalCoordinates when a project turns the plugin's auto-centre off.
		const FVector Offset = LidarCloud->OriginalCoordinates - LidarCloud->LocationOffset;
		if (Offset.GetAbsMax() > MaxRecentredCm)
		{
			UE_LOG(LogTurboTwinPointCloud, Warning,
				TEXT("%s: file coordinates %s cm are not recentred, so it was never through pc_ingest (the web viewer refuses it). Drawing it centred on its origin."),
				*LidarCloud->GetName(), *Offset.ToString());
			return FVector::ZeroVector;
		}
		return Offset;
#else
		return FVector::ZeroVector;
#endif
	}

	void AddComponents(ATwinAssetActor& Instance, const FUSDMeshData& MeshData)
	{
#if WITH_TURBOTWIN_POINT_CLOUD
		for (UObject* Object : MeshData.PointClouds)
		{
			if (ULidarPointCloud* Cloud = Cast<ULidarPointCloud>(Object))
			{
				ULidarPointCloudComponent* Component = NewObject<ULidarPointCloudComponent>(&Instance);
				Component->SetPointCloud(Cloud);
				Instance.SetupMeshComponent(Component, Cloud->GetName(), FTransform(GetFileOriginOffset(Cloud)));
				Component->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore); // a point cloud is never a wall
			}
		}
#endif
	}
}
