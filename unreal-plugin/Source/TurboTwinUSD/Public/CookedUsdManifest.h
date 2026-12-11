// Copyright 2026 Arvikasoft.

// WIRE CONTRACT: every cooked TurboTwin pak imports /Script/TurboTwinUSD.CookedUsdManifest. A
// packaged game resolves that import by its exact path; CoreRedirects do not apply there. Never
// rename this module, never move or rename UCookedUsdManifest or its three structs
// (FCookedUsdPrimEntry, FCookedSkeletalPrimEntry, FCookedDofEntry), and never add a dependency
// on another TurboTwin module. Pinned by TurboTwin.Assets.CookedManifestContract.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "UObject/SoftObjectPtr.h"
#include "CookedUsdManifest.generated.h"

class UStaticMesh;
class USkeletalMesh;
class UMaterialInterface;
class UAnimSequence;
class AActor;

/**
 * One prim-equivalent entry produced by USDToNaniteCommandlet. The commandlet
 * currently derives entries from the factory's imported UStaticMeshes (no USD
 * re-parse), so PrimPath is synthetic ("/<assetName>"); the fields still give
 * the loader enough to spawn one component per mesh and address them
 * individually for material overrides / highlighting.
 *
 * Invariant: `Mesh` is always populated. `TranslucentMesh` is optional and only
 * set when the source prim was split for Nanite (opaque slots → Mesh,
 * translucent slots → TranslucentMesh). When TranslucentMesh is set,
 * TurboTwinCookedManifest::ToMeshData() emits a second FUSDMeshEntry with the same PrimPath +
 * RelativeTransform, so the spawner creates two components for the prim.
 *
 * For all-translucent prims, the (Nanite-off) mesh lives in `Mesh` and
 * `TranslucentMesh` stays empty. The Nanite settings are baked into the
 * UStaticMesh asset itself, so the spawner doesn't branch on which case it
 * is looking at.
 *
 * Schema is additive — old paks deserialize with the new fields at default
 * (empty soft pointer / empty array), reproducing pre-split behavior.
 * "Additive" is only true POSITIONALLY: paks cook with unversioned property
 * serialization, so new fields must be APPENDED after the last property of
 * the struct/class they extend (see the schema rule on SkeletalPrimEntries).
 */
USTRUCT(BlueprintType)
struct TURBOTWINUSD_API FCookedUsdPrimEntry
{
	GENERATED_BODY()

	/** Addressable key for per-prim operations downstream. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	FString PrimPath;

	/** Cooked static mesh. Soft so the manifest loads cheaply. Always
	 *  populated for valid entries (see struct invariant above). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	TSoftObjectPtr<UStaticMesh> Mesh;

	/** Transform applied to the spawned component. Identity when the factory
	 *  baked world-space positions into vertex data. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	FTransform RelativeTransform = FTransform::Identity;

	/** Per-slot material override for `Mesh`. Leave empty to inherit slots. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	TArray<TSoftObjectPtr<UMaterialInterface>> Materials;

	/** Optional translucent half from a Nanite split. When non-null,
	 *  TurboTwinCookedManifest::ToMeshData() emits a second FUSDMeshEntry with the same PrimPath +
	 *  RelativeTransform so the runtime spawns two components for the prim. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	TSoftObjectPtr<UStaticMesh> TranslucentMesh;

	/** Per-slot material override for `TranslucentMesh`. Empty when there
	 *  is no translucent half. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	TArray<TSoftObjectPtr<UMaterialInterface>> TranslucentMaterials;
};

/**
 * One skeletal-mesh entry. Additive (old paks deserialize with the array
 * empty); produced by BuildExportManifest when an imported object is a
 * USkeletalMesh. Spawned in reference pose; animation clips travel separately
 * as DofSequences and drive the component through
 * UTwinDofAnimInstance rather than being listed per entry here.
 * The skeleton and physics asset ride the cook's dependency closure via the
 * mesh's hard references; nothing lists them here.
 */
USTRUCT(BlueprintType)
struct TURBOTWINUSD_API FCookedSkeletalPrimEntry
{
	GENERATED_BODY()

	/** Addressable key for per-prim operations downstream. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	FString PrimPath;

	/** Cooked skeletal mesh. Soft so the manifest loads cheaply. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	TSoftObjectPtr<USkeletalMesh> Mesh;

	/** Transform applied to the spawned component. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	FTransform RelativeTransform = FTransform::Identity;

	/** Per-slot material override. Leave empty to inherit slots. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	TArray<TSoftObjectPtr<UMaterialInterface>> Materials;
};

/** One driveable degree of freedom: a named animation clip cooked into the
 *  pak. DofName is the SUPPLIER'S clip name verbatim
 *  (only our import pipeline's cache-stem prefix is stripped): no naming
 *  convention is required, and human-friendly labels live in a separate
 *  portal-authored catalog, keyed by this raw name. The sequence's skeleton
 *  decides which spawned skeletal component it drives. */
USTRUCT(BlueprintType)
struct TURBOTWINUSD_API FCookedDofEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	FString DofName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	TSoftObjectPtr<UAnimSequence> Sequence;
};

/**
 * Sidecar data asset written next to the cooked static meshes. When present,
 * the CookedPak loader spawns ATwinAssetActor (one component per entry)
 * instead of the single-mesh fallback — parity with the runtime USD path for
 * per-prim highlighting / material overrides / memory sharing.
 */
UCLASS(BlueprintType)
class TURBOTWINUSD_API UCookedUsdManifest : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Source file's name at cook time (informational). Name only: this ships in the pak, and
	 *  its folders would be the exporting machine's layout. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	FString SourceUsdPath;

	/** One entry per imported static mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	TArray<FCookedUsdPrimEntry> PrimEntries;

	/** Prim path → opaque metadata, mirroring FUSDMeshData::PrimMetadata. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	TMap<FString, FString> PrimMetadata;

	/** One entry per imported skeletal mesh (additive; empty in old paks).
	 *
	 *  SCHEMA RULE (learned the hard way): paks cook with
	 *  UNVERSIONED PROPERTY SERIALIZATION, which matches properties by schema
	 *  POSITION, not name. New UPROPERTYs on this class (or on any struct
	 *  already shipped inside cooked paks) must be APPENDED AFTER the last
	 *  existing property — inserting mid-class shifts every later property's
	 *  index and makes ALL previously cooked manifests misparse (garbage
	 *  container lengths → multi-GB allocations → editor OOM). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	TArray<FCookedSkeletalPrimEntry> SkeletalPrimEntries;

	/** Payload actor classes cooked into this pak ("pak as prefab",
	 *  payload actors). Blueprint classes derived from
	 *  ATwinPayloadActor, name-sorted; the runtime spawns each one attached
	 *  to the twin AFTER the policy gate + IsChildOf check pass. Soft class
	 *  ptrs so the manifest loads cheaply and the cook's soft-reference
	 *  follow pulls the Blueprints (and their dependency closure) into the
	 *  pak. Appended LAST per the unversioned-schema rule above. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	TArray<TSoftClassPtr<AActor>> PayloadActorClasses;

	/** Driveable animation clips cooked into this pak, name-sorted
	 *  (DoF bindings). Soft refs pull the sequences into the cook
	 *  closure, so animated paks need no payload hard refs. Appended LAST per
	 *  the unversioned-schema rule above. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	TArray<FCookedDofEntry> DofSequences;

	/** Point clouds cooked into this pak (ULidarPointCloud, from Epic's LiDAR plugin). Typed
	 *  UObject because that plugin is opt-in per project and this module builds without it.
	 *  Soft refs pull the clouds into the cook closure. Appended LAST per the
	 *  unversioned-schema rule above, although model paks now cook VERSIONED (see
	 *  FTurboTwinPakLoader::IsReadablePackageFile): an app built before this field skips its
	 *  tag, finds an empty manifest and fails softly, keeping the proxy box. Tested with a
	 *  packaged build without the field. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "USD")
	TArray<TSoftObjectPtr<UObject>> PointClouds;
};
