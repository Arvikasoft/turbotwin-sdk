// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPtr.h"
#include "USDMeshCacheTypes.generated.h"

class UAnimSequence;
class AActor;

class USkeletalMesh;
namespace TurboTwinRigid { struct FClipSet; }

/**
 * One mesh component extracted from a USD file.
 */
USTRUCT(BlueprintType)
struct TURBOTWINASSETS_API FUSDMeshEntry
{
	GENERATED_BODY()

	/** Source USD prim path (e.g., "/Root/Body/Chassis") */
	UPROPERTY(BlueprintReadOnly, Category = "USD")
	FString PrimPath;

	/** Shared mesh asset pointer (owned by the hidden source AUsdStageActor) */
	UPROPERTY(BlueprintReadOnly, Category = "USD")
	TObjectPtr<UStaticMesh> StaticMesh = nullptr;

	/** Transform relative to stage root */
	UPROPERTY(BlueprintReadOnly, Category = "USD")
	FTransform RelativeTransform = FTransform::Identity;

	/** Original materials assigned to this mesh */
	UPROPERTY(BlueprintReadOnly, Category = "USD")
	TArray<TObjectPtr<UMaterialInterface>> Materials;

	/** Runtime glTF only: index of the glTF node this part was baked from, for its rigid clips. */
	int32 GltfNode = INDEX_NONE;
};

/**
 * One skeletal mesh component from a cooked-pak manifest. Only the cooked-pak
 * path produces these (the runtime USD path is static-only); spawned in
 * reference pose; animation control is a planned follow-up.
 */
USTRUCT(BlueprintType)
struct TURBOTWINASSETS_API FUSDSkeletalMeshEntry
{
	GENERATED_BODY()

	/** Source USD prim path / mesh name (same addressing scheme as FUSDMeshEntry) */
	UPROPERTY(BlueprintReadOnly, Category = "USD")
	FString PrimPath;

	/** Shared skeletal mesh asset pointer */
	UPROPERTY(BlueprintReadOnly, Category = "USD")
	TObjectPtr<USkeletalMesh> SkeletalMesh = nullptr;

	/** Transform relative to stage root */
	UPROPERTY(BlueprintReadOnly, Category = "USD")
	FTransform RelativeTransform = FTransform::Identity;

	/** Original materials assigned to this mesh */
	UPROPERTY(BlueprintReadOnly, Category = "USD")
	TArray<TObjectPtr<UMaterialInterface>> Materials;
};

/**
 * All meshes extracted from one USD file.
 */
USTRUCT(BlueprintType)
struct TURBOTWINASSETS_API FUSDMeshData
{
	GENERATED_BODY()

	/** Source file: its resolved absolute path from the runtime USD loader, only its name from a cooked pak. */
	UPROPERTY(BlueprintReadOnly, Category = "USD")
	FString SourceFilePath;

	/** All mesh entries extracted from the stage */
	UPROPERTY(BlueprintReadOnly, Category = "USD")
	TArray<FUSDMeshEntry> MeshEntries;

	/** Prim path to metadata string mapping */
	UPROPERTY(BlueprintReadOnly, Category = "USD")
	TMap<FString, FString> PrimMetadata;

	/** Whether the data was successfully extracted */
	UPROPERTY(BlueprintReadOnly, Category = "USD")
	bool bIsValid = false;

	/** Skeletal mesh entries (cooked-pak path only; empty from the runtime USD
	 *  path). Kept LAST: unversioned cooked serialization is positional — new
	 *  properties append at the end (see UCookedUsdManifest's schema rule). */
	UPROPERTY(BlueprintReadOnly, Category = "USD")
	TArray<FUSDSkeletalMeshEntry> SkeletalMeshEntries;

	/** Payload actor classes from the cooked manifest (empty from the runtime
	 *  USD path). Spawned by UTwinVisualModelComponent behind the payload
	 *  policy gate. Appended after SkeletalMeshEntries (schema rule). */
	UPROPERTY(BlueprintReadOnly, Category = "USD")
	TArray<TSoftClassPtr<AActor>> PayloadActorClasses;

	/** Clip name -> resolved animation clip (cooked-pak path only; empty from
	 *  the runtime USD path and, like skeletal entries, in editor sessions —
	 *  cooked sequences cannot load through the extract path). Feeds
	 *  UTwinDofAnimInstance via ATwinAssetActor. Appended last. */
	UPROPERTY(BlueprintReadOnly, Category = "USD")
	TMap<FString, TObjectPtr<UAnimSequence>> DofSequences;

	/** Runtime glTF only: the model's rigid node clips (RigidNodeClips.h), played on the parts by
	 *  ATwinAssetActor. Shared by every twin of the model; null when the file has none. */
	TSharedPtr<const TurboTwinRigid::FClipSet> RigidClips;

	/** Point clouds to draw (ULidarPointCloud, typed UObject because this module builds without
	 *  Epic's LiDAR plugin): from a cooked manifest, or one decoded from a downloaded file.
	 *  TurboTwinPointCloud::AddComponents spawns them. Appended last. */
	UPROPERTY(BlueprintReadOnly, Category = "USD")
	TArray<TObjectPtr<UObject>> PointClouds;
};

/** Delegate broadcast when async mesh loading completes. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnUSDMeshesLoaded, bool, bSuccess, const FUSDMeshData&, MeshData);
