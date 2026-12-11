// Copyright 2026 Arvikasoft.

#include "CookedManifestMeshData.h"

#include "CookedUsdManifest.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#include "Animation/AnimSequence.h"
#if WITH_EDITOR
#include "AssetRegistry/IAssetRegistry.h"
#endif

namespace TurboTwinCookedManifest
{
	FUSDMeshData ToMeshData(const UCookedUsdManifest& Manifest)
	{
		FUSDMeshData Out;
		Out.SourceFilePath = Manifest.SourceUsdPath;
		Out.PrimMetadata = Manifest.PrimMetadata;

		// Each prim entry expands to one or two FUSDMeshEntry: the primary mesh
		// always emits an entry; if TranslucentMesh is set (Nanite split), a
		// second entry is emitted with the same PrimPath and RelativeTransform
		// so the spawner creates two components for the prim.
		Out.MeshEntries.Reserve(Manifest.PrimEntries.Num());
		for (const FCookedUsdPrimEntry& In : Manifest.PrimEntries)
		{
			if (UStaticMesh* Mesh = In.Mesh.LoadSynchronous())
			{
				FUSDMeshEntry Entry;
				Entry.PrimPath = In.PrimPath;
				Entry.StaticMesh = Mesh;
				Entry.RelativeTransform = In.RelativeTransform;
				Entry.Materials.Reserve(In.Materials.Num());
				for (const TSoftObjectPtr<UMaterialInterface>& SoftMat : In.Materials)
				{
					Entry.Materials.Add(SoftMat.LoadSynchronous());
				}
				Out.MeshEntries.Add(MoveTemp(Entry));
			}

			if (UStaticMesh* TransMesh = In.TranslucentMesh.LoadSynchronous())
			{
				FUSDMeshEntry Entry;
				Entry.PrimPath = In.PrimPath;
				Entry.StaticMesh = TransMesh;
				Entry.RelativeTransform = In.RelativeTransform;
				Entry.Materials.Reserve(In.TranslucentMaterials.Num());
				for (const TSoftObjectPtr<UMaterialInterface>& SoftMat : In.TranslucentMaterials)
				{
					Entry.Materials.Add(SoftMat.LoadSynchronous());
				}
				Out.MeshEntries.Add(MoveTemp(Entry));
			}
		}

		Out.SkeletalMeshEntries.Reserve(Manifest.SkeletalPrimEntries.Num());
		int32 NumSkippedCooked = 0;
		for (const FCookedSkeletalPrimEntry& In : Manifest.SkeletalPrimEntries)
		{
			if (!CanLoadPath(In.Mesh.ToSoftObjectPath()))
			{
				++NumSkippedCooked;
				continue;
			}
			if (USkeletalMesh* Mesh = In.Mesh.LoadSynchronous())
			{
				FUSDSkeletalMeshEntry Entry;
				Entry.PrimPath = In.PrimPath;
				Entry.SkeletalMesh = Mesh;
				Entry.RelativeTransform = In.RelativeTransform;
				Entry.Materials.Reserve(In.Materials.Num());
				for (const TSoftObjectPtr<UMaterialInterface>& SoftMat : In.Materials)
				{
					Entry.Materials.Add(SoftMat.LoadSynchronous());
				}
				Out.SkeletalMeshEntries.Add(MoveTemp(Entry));
			}
		}
		if (NumSkippedCooked > 0)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[CookedUsdManifest] %s: skipped %d cooked skeletal entries — cooked skeletal meshes cannot load through the editor's extract-based pak path (engine limitation; they render in packaged builds)."),
				*Manifest.SourceUsdPath, NumSkippedCooked);
		}

		// Class refs pass through as-is: the spawner streams and policy-gates them
		// (UTwinVisualModelComponent::SpawnPayloadActors), not this resolver.
		Out.PayloadActorClasses = Manifest.PayloadActorClasses;

		// Animation clips gate exactly like skeletal meshes, so in-editor binding iteration works.
		for (const FCookedDofEntry& Clip : Manifest.DofSequences)
		{
			if (Clip.DofName.IsEmpty() || Clip.Sequence.IsNull() || !CanLoadPath(Clip.Sequence.ToSoftObjectPath()))
			{
				continue;
			}
			if (UAnimSequence* Sequence = Clip.Sequence.LoadSynchronous())
			{
				Out.DofSequences.Add(Clip.DofName, Sequence);
			}
		}

		for (const TSoftObjectPtr<UObject>& Cloud : Manifest.PointClouds)
		{
			if (!Cloud.IsNull() && CanLoadPath(Cloud.ToSoftObjectPath()))
			{
				if (UObject* Loaded = Cloud.LoadSynchronous())
				{
					Out.PointClouds.Add(Loaded);
				}
				else
				{
					// A pak cannot supply a class, so this is usually an app built without the plugin.
					UE_LOG(LogTemp, Warning,
						TEXT("[CookedUsdManifest] %s: point cloud %s did not load. Is the LidarPointCloud plugin enabled in this app's project?"),
						*Manifest.SourceUsdPath, *Cloud.ToString());
				}
			}
		}

		// A payload-only pak (Blueprints, no meshes) is valid: the spawner's payload-only
		// branch (UTwinVisualModelComponent::SpawnCookedVisualInstance) needs bIsValid set.
		Out.bIsValid = Out.MeshEntries.Num() > 0 || Out.SkeletalMeshEntries.Num() > 0 || Out.PointClouds.Num() > 0
			|| Out.PayloadActorClasses.Num() > 0;
		return Out;
	}

	bool CanLoadPath(const FSoftObjectPath& Path)
	{
#if WITH_EDITOR
		if (!CanLoadCookedSkeletalMeshes())
		{
			IAssetRegistry* AR = IAssetRegistry::Get();
			const FAssetData AD = AR
				? AR->GetAssetByObjectPath(Path, /*bIncludeOnlyOnDiskAssets=*/true)
				: FAssetData();
			return AD.IsValid() && !(AD.PackageFlags & PKG_Cooked);
		}
#endif
		return true;
	}
}
