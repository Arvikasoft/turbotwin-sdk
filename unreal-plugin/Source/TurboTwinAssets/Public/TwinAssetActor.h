// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RigidNodeClips.h"
#include "USDMeshCacheTypes.h"
#include "TwinAssetActor.generated.h"

class UMeshComponent;

/**
 * @brief Shows a twin's or a surface's asset: the meshes of a pak, a glb or gltf, a USD file
 * (editor only) and point clouds, with per-instance material overrides.
 *
 * Each instance creates its own mesh components but points them at shared UStaticMesh
 * assets (from the pak, the glTF import or the USDMeshCache), so 100 instances share one
 * copy of the mesh data while each can have its own material overrides.
 */
UCLASS(BlueprintType)
class TURBOTWINASSETS_API ATwinAssetActor : public AActor
{
	GENERATED_BODY()

public:
	ATwinAssetActor();

	/**
	 * Initialize this instance from cached mesh data.
	 * Creates one UStaticMeshComponent per FUSDMeshEntry and one
	 * USkeletalMeshComponent per FUSDSkeletalMeshEntry (reference pose;
	 * animation control is a deferred follow-up).
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD|Instance")
	void InitFromMeshData(const FUSDMeshData& MeshData);

	/**
	 * Override a material on a specific mesh component identified by prim path.
	 *
	 * Index-based form. Operates on the first component matching PrimPath.
	 * Prefer the FName slot-name overload below for split prims (Nanite
	 * translucent split): index N on the source mesh might land on the opaque
	 * half OR the translucent half after splitting, but slot names are
	 * preserved on each half.
	 *
	 * @param PrimPath      The USD prim path of the mesh to modify
	 * @param MaterialIndex Material slot index
	 * @param Material      The override material
	 * @return true if the override was applied
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD|Instance")
	bool SetMaterialOverride(const FString& PrimPath, int32 MaterialIndex, UMaterialInterface* Material);

	/**
	 * Override a material slot identified by name. Iterates every component
	 * matching PrimPath and applies the override to whichever one(s) own a
	 * slot with the given name. Preferred over the index-based form because
	 * slot names survive the Nanite translucent split unchanged.
	 *
	 * @param PrimPath          The USD prim path of the mesh to modify
	 * @param MaterialSlotName  Material slot name (FStaticMaterial::MaterialSlotName)
	 * @param Material          The override material
	 * @return true if any component had a matching slot and was updated
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD|Instance")
	bool SetMaterialOverrideByName(const FString& PrimPath, FName MaterialSlotName, UMaterialInterface* Material);

	/**
	 * Restore original materials on every mesh component matching PrimPath.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD|Instance")
	void ClearMaterialOverrides(const FString& PrimPath);

	/** Get the first STATIC mesh component matching the USD prim path (legacy
	 *  single-match form; skeletal components are not returned). */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD|Instance")
	UStaticMeshComponent* GetMeshComponentByPrimPath(const FString& PrimPath) const;

	/** Get all STATIC mesh components matching the USD prim path. After the
	 *  Nanite translucent split, a single PrimPath may map to two components
	 *  (opaque + translucent halves). Use this form for split-aware code.
	 *  Skeletal components are not returned (no consumer needs them yet). */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD|Instance")
	TArray<UStaticMeshComponent*> GetMeshComponentsByPrimPath(const FString& PrimPath) const;

	/** Get metadata for a prim path from the source USD file. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD|Instance")
	FString GetPrimMetadata(const FString& PrimPath) const;

	/**
	 * Convenience function: spawn an instance actor initialized with mesh data.
	 * @param WorldContext  Context object (automatic in Blueprint)
	 * @param MeshData     Cached mesh data to instantiate
	 * @param Transform    World transform for the new actor
	 * @return The spawned instance actor, or nullptr on failure
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD|Instance", meta = (WorldContext = "WorldContext"))
	static ATwinAssetActor* SpawnInstance(
		UObject* WorldContext,
		const FUSDMeshData& MeshData,
		const FTransform& Transform);

	/** @brief Scrub a named animation to Normalized [0..1] of its clip (tray, fill,
	 *  steering). Every skeletal component whose instance carries the clip is
	 *  driven; other DOFs keep animating. No-op when
	 *  the asset has no such animation. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD|Instance")
	void SetDofValue(const FString& DofName, float Normalized, float TransitionSeconds = 0.0f);

	/** @brief Loop a named animation Rate times per second (wheel_spin: one
	 *  loop = one revolution). 0 pauses, negative reverses. No-op when absent. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD|Instance")
	void SetDofRate(const FString& DofName, float Rate, float IdleTimeoutSeconds = 0.0f);

	/** @brief All animation names this instance can drive, sorted. Empty for
	 *  mesh-only assets and in editor sessions serving cooked-only clips. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|USD|Instance")
	TArray<FString> GetDofNames() const;

	/** A hidden model also stops colliding: no invisible wall for the walker, no click
	 *  target, nothing for traces to hit. */
	virtual void SetActorHiddenInGame(bool bNewHidden) override;

	/** Plays the rigid glTF clips while one moves; the tick sleeps otherwise. */
	virtual void Tick(float DeltaSeconds) override;

	/** Shared setup for every spawned mesh component (static, skeletal, or a
	 *  point cloud spawned by a module that links the plugin this one does not):
	 *  transform, mobility, collision, RT exclusion, attach, register,
	 *  prim-path tag, lookup-map insert. */
	void SetupMeshComponent(UMeshComponent* MeshComp, const FString& PrimPath, const FTransform& RelativeTransform);

private:
	/** Animation instances installed on spawned skeletal components (one per
	 *  component whose skeleton matches at least one manifest clip). Weak:
	 *  the components own their instances. */
	TArray<TWeakObjectPtr<class UTwinDofAnimInstance>> DofInstances;

	/** A runtime glTF part some rigid clip can move, and the glTF node it was baked from. */
	struct FRigidPart
	{
		TWeakObjectPtr<UStaticMeshComponent> Component;
		int32 Node = INDEX_NONE;
		FTransform Base; // the entry's own RelativeTransform, which the clip moves from
	};
	/** Runtime glTF rigid clips (FUSDMeshData::RigidClips), their playback per clip, the parts
	 *  they move, and each node's inverse rest global (a part is baked at its rest global, so
	 *  it moves by RestInverse * Global(now)). */
	TSharedPtr<const TurboTwinRigid::FClipSet> RigidClips;
	TArray<TurboTwinRigid::FDofState> RigidStates;
	TArray<FRigidPart> RigidParts;
	TArray<FMatrix> RigidRestInverse;

	/** Wake the tick for a rigid clip that just got a value or a rate. */
	void WakeRigid();
	/** Put every moved part where the clips' current times say. */
	void ApplyRigidPose();

	/** All components (static AND skeletal) matching a prim path. */
	TArray<UMeshComponent*> GetAllComponentsByPrimPath(const FString& PrimPath) const;

	/** Prim path → list of components for quick lookup. Most prims map to a
	 *  single component, but the Nanite translucent split produces two (opaque
	 *  half + translucent half) sharing the same PrimPath, and mixed assets
	 *  add skeletal components. UPROPERTY doesn't support TMultiMap, so we
	 *  keep a list of components per key.
	 *
	 *  Not marked UPROPERTY: UnrealHeaderTool doesn't reflect nested template
	 *  containers (TMap with TArray value). The components are kept alive
	 *  through the actor's component hierarchy (AttachToComponent +
	 *  RegisterComponent), so this map is purely a lookup index. */
	TMap<FString, TArray<TWeakObjectPtr<UMeshComponent>>> PrimPathToComponents;

	/** Cached mesh data for material restore and metadata access. Marked
	 *  VisibleAnywhere/Transient so it shows up in the editor Details panel
	 *  for debugging without leaking into level/asset serialization. */
	UPROPERTY(VisibleAnywhere, Transient, Category = "TurboTwin|Debug")
	FUSDMeshData CachedMeshData;

	/** Stem of the source USD path (e.g. "grader_v1_hi") matching the
	 *  actor's editor label. Useful debug identity at a glance. */
	UPROPERTY(VisibleAnywhere, Transient, Category = "TurboTwin|Debug")
	FString DebugSourceStem;

	/** Total number of mesh components (static + skeletal) spawned by InitFromMeshData. */
	UPROPERTY(VisibleAnywhere, Transient, Category = "TurboTwin|Debug")
	int32 DebugNumComponents = 0;

	/** Distinct PrimPath count. Always <= DebugNumComponents; equal when
	 *  no Nanite translucent split fired. */
	UPROPERTY(VisibleAnywhere, Transient, Category = "TurboTwin|Debug")
	int32 DebugNumPrimPaths = 0;

	/** PrimPaths that have more than one component, i.e. where the Nanite
	 *  translucent split produced opaque + translucent halves. Empty for
	 *  models with no translucent materials. */
	UPROPERTY(VisibleAnywhere, Transient, Category = "TurboTwin|Debug")
	TArray<FString> DebugSplitPrimPaths;
};
