// Copyright 2026 Arvikasoft.

#include "TwinAssetActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "PhysicsEngine/BodySetup.h"
#include "Materials/MaterialInterface.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "TwinDofAnimInstance.h"
#include "HAL/IConsoleManager.h"

// Workaround toggle for an engine crash in the Nanite scene-proxy constructor
// (Nanite::FSceneProxy::FSceneProxy) hit when registering some cooked-pak meshes.
// When 1, force-disable Nanite on cooked mesh components so the engine builds a
// regular static-mesh proxy from the fallback LOD instead — sidesteps the crash.
// Default 0 (keep Nanite); a consumer project can set it to 1 via DefaultEngine.ini until the
// cook-side root cause is fixed.
static TAutoConsoleVariable<int32> CVarCookedMeshDisableNanite(
	TEXT("tt.CookedMesh.DisableNanite"),
	0,
	TEXT("1 = force-disable Nanite on cooked-pak mesh components (workaround for a Nanite scene-proxy crash on some cooked meshes); 0 = keep Nanite."),
	ECVF_Default);

ATwinAssetActor::ATwinAssetActor()
{
	// Ticks only while a rigid glTF clip moves (WakeRigid); asleep otherwise.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

void ATwinAssetActor::SetupMeshComponent(UMeshComponent* MeshComp, const FString& PrimPath, const FTransform& RelativeTransform)
{
	MeshComp->SetRelativeTransform(RelativeTransform);
	MeshComp->SetMobility(EComponentMobility::Movable);

	// Every model is a click target (Visibility, TwinSelectionToolBase resolves the hit to
	// the owning twin) and solid to whatever sweeps on Pawn. The pawn decides whether it
	// collides: the walk-mode capsule sweeps, the fly and orbit cameras have no body.
	// Query-only is enough, character movement sweeps are queries. TerrainTrace stays
	// ignored, or twins would clamp onto each other's models.
	// Skeletal components only produce hits when the mesh has a physics asset.
	MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	MeshComp->SetCollisionResponseToAllChannels(ECR_Ignore);
	MeshComp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	MeshComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);

	// Use Complex Collision As Simple: a cooked mesh carries an auto-generated convex hull
	// as simple collision, which turns a tunnel or a building into a solid lump. The flag
	// lives on the mesh asset's body setup; every component of a runtime-loaded mesh comes
	// through here before it registers, so no physics state has to be rebuilt.
	if (const UStaticMeshComponent* StaticComp = Cast<UStaticMeshComponent>(MeshComp))
	{
		const UStaticMesh* Mesh = StaticComp->GetStaticMesh();
		if (UBodySetup* Body = Mesh ? Mesh->GetBodySetup() : nullptr)
		{
			Body->CollisionTraceFlag = CTF_UseComplexAsSimple;
			// Traces and sweeps skip back-facing triangles unless the body is double sided.
			// A laser scan has mixed winding, so half of a tunnel wall let the marker
			// occlusion trace (and a click, and the walker) straight through.
			Body->bDoubleSidedGeometry = true;
		}
	}

	// Exclude runtime-loaded USD meshes from the ray tracing acceleration
	// structure. These non-Nanite meshes can blow the RT always-resident
	// memory budget on some hardware. Shadows still work via Virtual Shadow
	// Maps, and Lumen falls back to software tracing for GI/reflections.
	MeshComp->bVisibleInRayTracing = false;

	MeshComp->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
	MeshComp->RegisterComponent();

	// Tag the component with its full USD prim path so consumers in other
	// modules (e.g. TurboTwin's highlight subsystem) can map a twin to its
	// sub-region of this model by prim path WITHOUT a hard dependency on
	// TurboTwinAssets. The component name only carries the leaf filename, which
	// isn't enough for hierarchical prefix/segment matching.
	if (!PrimPath.IsEmpty())
	{
		MeshComp->ComponentTags.AddUnique(FName(*PrimPath));
	}

	// Append to the per-prim component list. Most prims map to one
	// component, but the Nanite translucent split produces two halves
	// (opaque + translucent) sharing the same PrimPath.
	PrimPathToComponents.FindOrAdd(PrimPath).Add(MeshComp);
}

void ATwinAssetActor::SetActorHiddenInGame(bool bNewHidden)
{
	Super::SetActorHiddenInGame(bNewHidden);
	SetActorEnableCollision(!bNewHidden);
}

void ATwinAssetActor::InitFromMeshData(const FUSDMeshData& MeshData)
{
	CachedMeshData = MeshData;

	// Rigid glTF clips: the parts a clip can move, and each node's inverse rest global.
	RigidClips = MeshData.RigidClips;
	TBitArray<> MovedNodes;
	if (RigidClips.IsValid())
	{
		MovedNodes = RigidClips->MovedNodes();
		RigidStates.SetNum(RigidClips->Clips.Num());
		TArray<float> RestTimes;
		RestTimes.Init(-1.f, RigidClips->Clips.Num());
		RigidClips->Pose(RestTimes, RigidRestInverse);
		for (FMatrix& Rest : RigidRestInverse)
		{
			Rest = Rest.Inverse();
		}
	}

	for (int32 i = 0; i < MeshData.MeshEntries.Num(); ++i)
	{
		const FUSDMeshEntry& Entry = MeshData.MeshEntries[i];
		if (!Entry.StaticMesh)
		{
			continue;
		}

		// Create a unique component name
		FName CompName = *FString::Printf(TEXT("Mesh_%d_%s"), i, *FPaths::GetCleanFilename(Entry.PrimPath));

		UStaticMeshComponent* MeshComp = NewObject<UStaticMeshComponent>(this, CompName);
		MeshComp->SetStaticMesh(Entry.StaticMesh);

		// Optionally force-disable Nanite BEFORE RegisterComponent (must be set
		// before the render state / scene proxy is created). Workaround for an
		// engine crash in Nanite::FSceneProxy on some cooked meshes — see CVar.
		if (CVarCookedMeshDisableNanite.GetValueOnGameThread() != 0)
		{
			MeshComp->SetForceDisableNanite(true);
		}

		// Apply original materials
		for (int32 MatIdx = 0; MatIdx < Entry.Materials.Num(); ++MatIdx)
		{
			if (Entry.Materials[MatIdx])
			{
				MeshComp->SetMaterial(MatIdx, Entry.Materials[MatIdx]);
			}
		}

		SetupMeshComponent(MeshComp, Entry.PrimPath, Entry.RelativeTransform);
		if (MovedNodes.IsValidIndex(Entry.GltfNode) && MovedNodes[Entry.GltfNode])
		{
			RigidParts.Add({ MeshComp, Entry.GltfNode, Entry.RelativeTransform });
		}
	}

	// Skeletal entries spawn in reference pose; when the manifest carries animation
	// clips for the mesh's skeleton, a UTwinDofAnimInstance is installed so
	// SetDofValue/SetDofRate drive every clip simultaneously.
	for (int32 i = 0; i < MeshData.SkeletalMeshEntries.Num(); ++i)
	{
		const FUSDSkeletalMeshEntry& Entry = MeshData.SkeletalMeshEntries[i];
		if (!Entry.SkeletalMesh)
		{
			continue;
		}

		FName CompName = *FString::Printf(TEXT("SkelMesh_%d_%s"), i, *FPaths::GetCleanFilename(Entry.PrimPath));

		USkeletalMeshComponent* MeshComp = NewObject<USkeletalMeshComponent>(this, CompName);
		MeshComp->SetSkeletalMesh(Entry.SkeletalMesh);

		for (int32 MatIdx = 0; MatIdx < Entry.Materials.Num(); ++MatIdx)
		{
			if (Entry.Materials[MatIdx])
			{
				MeshComp->SetMaterial(MatIdx, Entry.Materials[MatIdx]);
			}
		}

		// Clips whose skeleton matches this mesh drive this component. Two
		// components sharing a skeleton each get every matching clip (correct
		// for the supplier's single-rig vehicles).
		TMap<FString, TObjectPtr<UAnimSequence>> MatchingDofs;
		const USkeleton* MeshSkeleton = Entry.SkeletalMesh->GetSkeleton();
		for (const auto& DofKV : MeshData.DofSequences)
		{
			if (DofKV.Value && MeshSkeleton && DofKV.Value->GetSkeleton() == MeshSkeleton)
			{
				MatchingDofs.Add(DofKV.Key, DofKV.Value);
			}
		}
		if (MatchingDofs.Num() > 0)
		{
			// Class before registration; the instance OBJECT only exists after
			// RegisterComponent (inside SetupMeshComponent) runs InitAnim.
			MeshComp->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			MeshComp->SetAnimInstanceClass(UTwinDofAnimInstance::StaticClass());
			// Fleet-scale guard: offscreen twins skip pose evaluation entirely.
			MeshComp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
		}

		SetupMeshComponent(MeshComp, Entry.PrimPath, Entry.RelativeTransform);

		if (MatchingDofs.Num() > 0)
		{
			if (UTwinDofAnimInstance* DofInstance = Cast<UTwinDofAnimInstance>(MeshComp->GetAnimInstance()))
			{
				DofInstance->SetDofSequences(MatchingDofs);
				DofInstances.Add(DofInstance);
				UE_LOG(LogTemp, Log, TEXT("[TwinAssetActor] %s: %d animation clip(s) installed on %s"),
					*FPaths::GetBaseFilename(MeshData.SourceFilePath), MatchingDofs.Num(), *CompName.ToString());
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("[TwinAssetActor] %s: animation instance failed to initialize on %s"),
					*FPaths::GetBaseFilename(MeshData.SourceFilePath), *CompName.ToString());
			}
		}
	}

	int32 TotalComponents = 0;
	for (const auto& KV : PrimPathToComponents) { TotalComponents += KV.Value.Num(); }
	UE_LOG(LogTemp, Log, TEXT("[TwinAssetActor] Initialized with %d mesh component(s) across %d prim path(s) from: %s"),
		TotalComponents, PrimPathToComponents.Num(), *MeshData.SourceFilePath);

	// Editor-only: rename the actor after the loaded asset's stem so the
	// World Outliner shows useful identity instead of TwinAssetActor_C_N.
	// SourceFilePath is populated by both load paths (runtime USD via
	// USDMeshCache::ExtractMeshData and cooked-pak via UCookedUsdManifest),
	// so GetBaseFilename produces the canonical stem either way.
	const FString Stem = FPaths::GetBaseFilename(MeshData.SourceFilePath);
	if (!Stem.IsEmpty())
	{
#if WITH_EDITOR
		SetActorLabel(Stem);
#endif
	}

	// Populate Details-panel diagnostic fields. The multimap itself can't be
	// reflected (UnrealHeaderTool doesn't handle TMap<X, TArray<TWeakObjectPtr<Y>>>),
	// so mirror the useful summary into reflected scalars + a list of split prims.
	DebugSourceStem = Stem;
	DebugNumComponents = TotalComponents;
	DebugNumPrimPaths = PrimPathToComponents.Num();
	DebugSplitPrimPaths.Reset();
	for (const TPair<FString, TArray<TWeakObjectPtr<UMeshComponent>>>& KV : PrimPathToComponents)
	{
		if (KV.Value.Num() > 1)
		{
			DebugSplitPrimPaths.Add(KV.Key);
		}
	}
}

/** Slot-name → slot-index lookup that works for both mesh component kinds.
 *  Slot names live on the mesh ASSET (FStaticMaterial::MaterialSlotName vs
 *  FSkeletalMaterial::MaterialSlotName), not on the component. */
static int32 FindMaterialSlotIndex(const UMeshComponent* Comp, FName SlotName)
{
	if (const UStaticMeshComponent* StaticComp = Cast<UStaticMeshComponent>(Comp))
	{
		if (const UStaticMesh* Mesh = StaticComp->GetStaticMesh())
		{
			return Mesh->GetMaterialIndex(SlotName);
		}
	}
	else if (const USkeletalMeshComponent* SkelComp = Cast<USkeletalMeshComponent>(Comp))
	{
		if (const USkeletalMesh* Mesh = SkelComp->GetSkeletalMeshAsset())
		{
			const TArray<FSkeletalMaterial>& Slots = Mesh->GetMaterials();
			for (int32 i = 0; i < Slots.Num(); ++i)
			{
				if (Slots[i].MaterialSlotName == SlotName)
				{
					return i;
				}
			}
		}
	}
	return INDEX_NONE;
}

bool ATwinAssetActor::SetMaterialOverride(const FString& PrimPath, int32 MaterialIndex, UMaterialInterface* Material)
{
	const TArray<UMeshComponent*> Comps = GetAllComponentsByPrimPath(PrimPath);
	if (Comps.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinAssetActor] SetMaterialOverride: No component for prim path: %s"), *PrimPath);
		return false;
	}

	// Index-based override is fundamentally ambiguous for split prims —
	// slot N might exist on the opaque half OR the translucent half but
	// not both. Operate on the first matching component for back-compat;
	// log a warning so callers can migrate to the name-based form.
	if (Comps.Num() > 1)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[TwinAssetActor] SetMaterialOverride(index): prim '%s' has %d components (likely a Nanite translucent split). Applying to first match only; prefer SetMaterialOverrideByName for split-aware code."),
			*PrimPath, Comps.Num());
	}

	UMeshComponent* Comp = Comps[0];
	if (MaterialIndex < 0 || MaterialIndex >= Comp->GetNumMaterials())
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinAssetActor] SetMaterialOverride: Invalid material index %d for prim: %s"),
			MaterialIndex, *PrimPath);
		return false;
	}

	Comp->SetMaterial(MaterialIndex, Material);
	return true;
}

bool ATwinAssetActor::SetMaterialOverrideByName(const FString& PrimPath, FName MaterialSlotName, UMaterialInterface* Material)
{
	const TArray<UMeshComponent*> Comps = GetAllComponentsByPrimPath(PrimPath);
	if (Comps.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinAssetActor] SetMaterialOverrideByName: No component for prim path: %s"), *PrimPath);
		return false;
	}

	bool bAnyApplied = false;
	for (UMeshComponent* Comp : Comps)
	{
		const int32 SlotIdx = FindMaterialSlotIndex(Comp, MaterialSlotName);
		if (SlotIdx == INDEX_NONE)
		{
			continue;
		}
		Comp->SetMaterial(SlotIdx, Material);
		bAnyApplied = true;
	}
	if (!bAnyApplied)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[TwinAssetActor] SetMaterialOverrideByName: no component on prim '%s' has slot named '%s'"),
			*PrimPath, *MaterialSlotName.ToString());
	}
	return bAnyApplied;
}

void ATwinAssetActor::ClearMaterialOverrides(const FString& PrimPath)
{
	const TArray<UMeshComponent*> Comps = GetAllComponentsByPrimPath(PrimPath);
	if (Comps.Num() == 0)
	{
		return;
	}

	// Each component is restored from its own matching cached entry. After
	// the Nanite translucent split, two components share a PrimPath and each
	// maps to a different entry (opaque slots vs translucent slots), so we
	// have to pair them up by mesh asset, not just by PrimPath.
	for (UMeshComponent* Comp : Comps)
	{
		if (UStaticMeshComponent* StaticComp = Cast<UStaticMeshComponent>(Comp))
		{
			for (const FUSDMeshEntry& Entry : CachedMeshData.MeshEntries)
			{
				if (Entry.PrimPath != PrimPath) continue;
				if (Entry.StaticMesh != StaticComp->GetStaticMesh()) continue;
				for (int32 i = 0; i < Entry.Materials.Num(); ++i)
				{
					StaticComp->SetMaterial(i, Entry.Materials[i]);
				}
				break;
			}
		}
		else if (USkeletalMeshComponent* SkelComp = Cast<USkeletalMeshComponent>(Comp))
		{
			for (const FUSDSkeletalMeshEntry& Entry : CachedMeshData.SkeletalMeshEntries)
			{
				if (Entry.PrimPath != PrimPath) continue;
				if (Entry.SkeletalMesh != SkelComp->GetSkeletalMeshAsset()) continue;
				for (int32 i = 0; i < Entry.Materials.Num(); ++i)
				{
					SkelComp->SetMaterial(i, Entry.Materials[i]);
				}
				break;
			}
		}
	}
}

UStaticMeshComponent* ATwinAssetActor::GetMeshComponentByPrimPath(const FString& PrimPath) const
{
	if (const TArray<TWeakObjectPtr<UMeshComponent>>* Found = PrimPathToComponents.Find(PrimPath))
	{
		for (const TWeakObjectPtr<UMeshComponent>& Weak : *Found)
		{
			if (UStaticMeshComponent* Comp = Cast<UStaticMeshComponent>(Weak.Get()))
			{
				return Comp;
			}
		}
	}
	return nullptr;
}

TArray<UStaticMeshComponent*> ATwinAssetActor::GetMeshComponentsByPrimPath(const FString& PrimPath) const
{
	TArray<UStaticMeshComponent*> Out;
	if (const TArray<TWeakObjectPtr<UMeshComponent>>* Found = PrimPathToComponents.Find(PrimPath))
	{
		Out.Reserve(Found->Num());
		for (const TWeakObjectPtr<UMeshComponent>& Weak : *Found)
		{
			if (UStaticMeshComponent* Comp = Cast<UStaticMeshComponent>(Weak.Get()))
			{
				Out.Add(Comp);
			}
		}
	}
	return Out;
}

TArray<UMeshComponent*> ATwinAssetActor::GetAllComponentsByPrimPath(const FString& PrimPath) const
{
	TArray<UMeshComponent*> Out;
	if (const TArray<TWeakObjectPtr<UMeshComponent>>* Found = PrimPathToComponents.Find(PrimPath))
	{
		Out.Reserve(Found->Num());
		for (const TWeakObjectPtr<UMeshComponent>& Weak : *Found)
		{
			if (UMeshComponent* Comp = Weak.Get())
			{
				Out.Add(Comp);
			}
		}
	}
	return Out;
}

FString ATwinAssetActor::GetPrimMetadata(const FString& PrimPath) const
{
	if (const FString* Found = CachedMeshData.PrimMetadata.Find(PrimPath))
	{
		return *Found;
	}
	return FString();
}

ATwinAssetActor* ATwinAssetActor::SpawnInstance(
	UObject* WorldContext,
	const FUSDMeshData& MeshData,
	const FTransform& Transform)
{
	if (!WorldContext)
	{
		UE_LOG(LogTemp, Error, TEXT("[TwinAssetActor] SpawnInstance: WorldContext is null"));
		return nullptr;
	}

	UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::LogAndReturnNull);
	if (!World)
	{
		UE_LOG(LogTemp, Error, TEXT("[TwinAssetActor] SpawnInstance: Could not get world from context"));
		return nullptr;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	ATwinAssetActor* Instance = World->SpawnActor<ATwinAssetActor>(
		ATwinAssetActor::StaticClass(),
		Transform,
		SpawnParams);

	if (Instance)
	{
		Instance->InitFromMeshData(MeshData);
	}

	return Instance;
}

void ATwinAssetActor::SetDofValue(const FString& DofName, float Normalized, float TransitionSeconds)
{
	if (const int32 Clip = RigidClips.IsValid() ? RigidClips->FindClip(DofName) : INDEX_NONE; Clip != INDEX_NONE)
	{
		TurboTwinRigid::SetValue(RigidStates[Clip], Normalized, TransitionSeconds, RigidClips->Clips[Clip].Duration);
		WakeRigid();
	}
	for (const TWeakObjectPtr<UTwinDofAnimInstance>& Weak : DofInstances)
	{
		if (UTwinDofAnimInstance* Instance = Weak.Get(); Instance && Instance->HasDof(DofName))
		{
			Instance->SetDofValue(DofName, Normalized, TransitionSeconds);
		}
	}
}

void ATwinAssetActor::SetDofRate(const FString& DofName, float Rate, float IdleTimeoutSeconds)
{
	if (const int32 Clip = RigidClips.IsValid() ? RigidClips->FindClip(DofName) : INDEX_NONE; Clip != INDEX_NONE)
	{
		TurboTwinRigid::SetRate(RigidStates[Clip], Rate, IdleTimeoutSeconds);
		WakeRigid();
	}
	for (const TWeakObjectPtr<UTwinDofAnimInstance>& Weak : DofInstances)
	{
		if (UTwinDofAnimInstance* Instance = Weak.Get(); Instance && Instance->HasDof(DofName))
		{
			Instance->SetDofRate(DofName, Rate, IdleTimeoutSeconds);
		}
	}
}

TArray<FString> ATwinAssetActor::GetDofNames() const
{
	TArray<FString> Names;
	for (const TWeakObjectPtr<UTwinDofAnimInstance>& Weak : DofInstances)
	{
		if (const UTwinDofAnimInstance* Instance = Weak.Get())
		{
			for (const FString& Name : Instance->GetDofNames())
			{
				Names.AddUnique(Name);
			}
		}
	}
	if (RigidClips.IsValid())
	{
		for (const TurboTwinRigid::FClip& Clip : RigidClips->Clips)
		{
			Names.AddUnique(Clip.Key);
		}
	}
	Names.Sort();
	return Names;
}

void ATwinAssetActor::WakeRigid()
{
	// The pose of a snap (no transition, no rate) lands now; a moving clip keeps the tick on.
	ApplyRigidPose();
	SetActorTickEnabled(true);
}

void ATwinAssetActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!RigidClips.IsValid())
	{
		SetActorTickEnabled(false);
		return;
	}
	bool bMoving = false;
	for (int32 Clip = 0; Clip < RigidStates.Num(); ++Clip)
	{
		bMoving |= TurboTwinRigid::Advance(RigidStates[Clip], DeltaSeconds, RigidClips->Clips[Clip].Duration);
	}
	ApplyRigidPose();
	if (!bMoving)
	{
		SetActorTickEnabled(false); // settled: asleep until the next SetDofValue or SetDofRate
	}
}

void ATwinAssetActor::ApplyRigidPose()
{
	if (!RigidClips.IsValid() || RigidParts.IsEmpty())
	{
		return;
	}
	// A clip nobody drove yet stays out of the pose: the part rests where the file puts it.
	TArray<float> Times;
	Times.Reserve(RigidStates.Num());
	for (const TurboTwinRigid::FDofState& State : RigidStates)
	{
		Times.Add(State.bActive ? State.CurrentTime : -1.f);
	}
	TArray<FMatrix> Global;
	RigidClips->Pose(Times, Global);
	for (const FRigidPart& Part : RigidParts)
	{
		if (UStaticMeshComponent* Component = Part.Component.Get(); Component && Global.IsValidIndex(Part.Node))
		{
			// FTransform holds no shear, so a non-uniform scale under a rotated rest
			// ancestor is approximated. Exact for the rigs we have (rest rotations sit above
			// uniform scale); move to a per-part matrix if a rig needs it.
			Component->SetRelativeTransform(FTransform(RigidRestInverse[Part.Node] * Global[Part.Node]) * Part.Base);
		}
	}
}
