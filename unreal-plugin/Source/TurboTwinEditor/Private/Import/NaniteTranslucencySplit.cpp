// Copyright 2026 Arvikasoft.

#include "Import/NaniteTranslucencySplit.h"

#include "Algo/Count.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "Import/TurboTwinImportRecord.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/EngineVersionComparison.h"
#include "Misc/PackageName.h"
#include "ObjectTools.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshCompiler.h"
#include "StaticMeshOperations.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinNaniteSplit, Log, All);

namespace TurboTwinNaniteSplit
{
	/** True for blend modes Nanite can't rasterize, which trigger a per-slot
	 *  split. Masked stays opaque-side because Nanite supports it. Other
	 *  Nanite-incompatible material features (TwoSidedFoliage, SingleLayerWater,
	 *  WPO/PDO edge cases) are deferred until non-USD upload paths surface them.
	 *
	 *  Named distinctly from MaterialShared.h's ENGINE_API IsTranslucentBlendMode
	 *  (which has the same arity and would collide via ADL inside this TU). */
	bool IsBlendModeForNaniteSplit(EBlendMode BM)
	{
		return BM == BLEND_Translucent
			|| BM == BLEND_Additive
			|| BM == BLEND_Modulate
			|| BM == BLEND_AlphaComposite;
	}

	void ClassifyMaterialSlots(UStaticMesh* Mesh, TArray<bool>& OutTranslucent)
	{
		OutTranslucent.Reset();
		if (!Mesh)
		{
			return;
		}
		const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
		OutTranslucent.SetNumZeroed(Slots.Num());
		for (int32 i = 0; i < Slots.Num(); ++i)
		{
			UMaterialInterface* MI = Slots[i].MaterialInterface;
			if (!MI)
			{
				continue;
			}
			OutTranslucent[i] = IsBlendModeForNaniteSplit(MI->GetBlendMode());
		}
	}

	bool SplitMeshByTranslucency(
		UStaticMesh* SourceMesh,
		const TArray<bool>& IsSlotTranslucent,
		const FString& MeshDir,
		const FString& BaseName,
		FMeshSplitResult& Out)
	{
		Out = FMeshSplitResult{};
		if (!SourceMesh)
		{
			return false;
		}

		const FMeshDescription* SourceDesc = SourceMesh->GetMeshDescription(0);
		if (!SourceDesc)
		{
			return false;
		}

		const TArray<FStaticMaterial>& SrcSlots = SourceMesh->GetStaticMaterials();
		if (SrcSlots.Num() == 0 || SrcSlots.Num() != IsSlotTranslucent.Num())
		{
			return false;
		}

		// Slice slots into per-half subsets, preserving order. OldToNew maps tell
		// callers which new index corresponds to each source slot (INDEX_NONE if
		// the slot is absent from this half).
		TArray<int32> OpaqueOldToNew;       OpaqueOldToNew.Init(INDEX_NONE, SrcSlots.Num());
		TArray<int32> TranslucentOldToNew;  TranslucentOldToNew.Init(INDEX_NONE, SrcSlots.Num());
		TArray<FStaticMaterial> OpaqueSlots;
		TArray<FStaticMaterial> TranslucentSlots;
		for (int32 OldIdx = 0; OldIdx < SrcSlots.Num(); ++OldIdx)
		{
			if (IsSlotTranslucent[OldIdx])
			{
				TranslucentOldToNew[OldIdx] = TranslucentSlots.Num();
				TranslucentSlots.Add(SrcSlots[OldIdx]);
			}
			else
			{
				OpaqueOldToNew[OldIdx] = OpaqueSlots.Num();
				OpaqueSlots.Add(SrcSlots[OldIdx]);
			}
		}

		auto MakeHalf = [&](const FString& Suffix, const TArray<FStaticMaterial>& HalfSlots) -> UStaticMesh*
		{
			if (HalfSlots.Num() == 0)
			{
				return nullptr;
			}
			const FString HalfName = FString::Printf(TEXT("%s_%s"), *BaseName, *Suffix);
			const FString HalfPkgPath = MeshDir / HalfName;
			UPackage* HalfPkg = CreatePackage(*HalfPkgPath);
			if (!HalfPkg)
			{
				UE_LOG(LogTemp, Warning, TEXT("    SplitMesh: CreatePackage failed for %s"), *HalfPkgPath);
				return nullptr;
			}
			HalfPkg->FullyLoad();
			UStaticMesh* HalfMesh = NewObject<UStaticMesh>(HalfPkg, *HalfName, RF_Public | RF_Standalone);
			if (!HalfMesh)
			{
				return nullptr;
			}
			// UStaticMesh-level fields don't ride on FMeshDescription — copy
			// them explicitly so each half's Build() produces correct output.
			HalfMesh->SetLightMapResolution(SourceMesh->GetLightMapResolution());
			HalfMesh->SetLightMapCoordinateIndex(SourceMesh->GetLightMapCoordinateIndex());
			if (UBodySetup* SrcBody = SourceMesh->GetBodySetup())
			{
				HalfMesh->SetBodySetup(DuplicateObject<UBodySetup>(SrcBody, HalfMesh));
			}
			HalfMesh->SetStaticMaterials(HalfSlots);
			// Mirror SourceModel[0].BuildSettings so Nanite + lightmap UV builds
			// on each half match what the source would have produced.
			if (SourceMesh->GetNumSourceModels() > 0)
			{
				if (HalfMesh->GetNumSourceModels() == 0)
				{
					HalfMesh->AddSourceModel();
				}
				HalfMesh->GetSourceModel(0).BuildSettings = SourceMesh->GetSourceModel(0).BuildSettings;
			}
			return HalfMesh;
		};

		UStaticMesh* OpaqueMesh = MakeHalf(TEXT("Opaque"), OpaqueSlots);
		UStaticMesh* TransMesh  = MakeHalf(TEXT("Translucent"), TranslucentSlots);
		if (!OpaqueMesh && !TransMesh)
		{
			return false;
		}

		// Install a deep-copied + filtered MeshDescription on a half. We
		// Append the whole source first (cheap; Compact() drops the unused
		// elements after we delete the wrong-side polygons + groups), then
		// delete the polygons whose slot doesn't belong on this half.
		auto InstallHalfMeshDescription = [&](UStaticMesh* HalfMesh, bool bKeepTranslucent)
		{
			if (!HalfMesh)
			{
				return;
			}
			FMeshDescription* HalfDesc = HalfMesh->CreateMeshDescription(0);
			if (!HalfDesc)
			{
				return;
			}
			FStaticMeshAttributes(*HalfDesc).Register();

			// FMeshDescription has no Append method directly — append is provided
			// by FStaticMeshOperations as a static helper. Default settings
			// merge vertex colors and all UV channels with a zero pivot, which
			// is what we want for a clean copy.
			FStaticMeshOperations::FAppendSettings Appender;
			FStaticMeshOperations::AppendMeshDescription(*SourceDesc, *HalfDesc, Appender);

			FStaticMeshAttributes HalfAttrs(*HalfDesc);
			TPolygonGroupAttributesRef<FName> GroupSlotNames = HalfAttrs.GetPolygonGroupMaterialSlotNames();

			TArray<FPolygonGroupID> GroupsToDelete;
			GroupsToDelete.Reserve(HalfDesc->PolygonGroups().Num());
			for (FPolygonGroupID PGID : HalfDesc->PolygonGroups().GetElementIDs())
			{
				const FName SlotName = GroupSlotNames[PGID];
				const int32 OldSlotIdx = SourceMesh->GetMaterialIndex(SlotName);
				const bool bSlotTranslucent = IsSlotTranslucent.IsValidIndex(OldSlotIdx) && IsSlotTranslucent[OldSlotIdx];
				const bool bKeep = (bKeepTranslucent == bSlotTranslucent);
				if (bKeep)
				{
					continue;
				}
				// Snapshot the polygon list before deletion (DeletePolygon
				// invalidates the underlying TArrayView each call).
				const TArrayView<const FPolygonID> View = HalfDesc->GetPolygonGroupPolygonIDs(PGID);
				TArray<FPolygonID> PolysToDelete(View.GetData(), View.Num());
				for (FPolygonID PID : PolysToDelete)
				{
					HalfDesc->DeletePolygon(PID);
				}
				GroupsToDelete.Add(PGID);
			}
			for (FPolygonGroupID PGID : GroupsToDelete)
			{
				HalfDesc->DeletePolygonGroup(PGID);
			}

			// Drop unreferenced verts, vertex-instances, edges. Without this
			// each half ships every source vertex, half of them unreferenced.
			FElementIDRemappings _;
			HalfDesc->Compact(_);

			HalfMesh->CommitMeshDescription(0);
		};

		if (OpaqueMesh) { InstallHalfMeshDescription(OpaqueMesh, /*bKeepTranslucent=*/false); }
		if (TransMesh)  { InstallHalfMeshDescription(TransMesh,  /*bKeepTranslucent=*/true); }

		Out.OpaqueHalf = OpaqueMesh;
		Out.TranslucentHalf = TransMesh;
		Out.OpaqueOldToNewSlot = MoveTemp(OpaqueOldToNew);
		Out.TranslucentOldToNewSlot = MoveTemp(TranslucentOldToNew);
		return true;
	}

	namespace
	{
		void SetNaniteSettings(UStaticMesh* Mesh, const FMeshNaniteSettings& Settings)
		{
#if UE_VERSION_OLDER_THAN(5, 7, 0)
			Mesh->NaniteSettings = Settings;
#else
			Mesh->GetNaniteSettings() = Settings;
#endif
		}

		/** Take @p Mesh out of the Content Browser and free its name, WITHOUT the garbage
		 *  collection a full editor delete runs: the GLB import calls in from Interchange's
		 *  completion callback, where a GC is not safe. The object lives on in the transient
		 *  package until the next GC, so anything still pointing at it stays valid.
		 *  A copy already saved to disk (the unsplit mesh of an earlier import) stays
		 *  there; the import record no longer lists it, so export never cooks it. */
		void RetireMesh(UStaticMesh* Mesh)
		{
			UPackage* Package = Mesh->GetOutermost();
			ObjectTools::DeleteSingleObject(Mesh, /*bPerformReferenceCheck=*/false);
			Mesh->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
			Package->SetDirtyFlag(false);
		}
	}

	void SplitTranslucentNaniteMeshes(TArray<UObject*>& Objects, TArray<FTurboTwinImportedMeshPlacement>& Placements)
	{
		TArray<UStaticMesh*> NaniteMeshes;
		for (UObject* Obj : Objects)
		{
			UStaticMesh* Mesh = Cast<UStaticMesh>(Obj);
			if (Mesh && Mesh->GetNaniteSettings().bEnabled)
			{
				NaniteMeshes.Add(Mesh);
			}
		}
		// The importer may still be building them asynchronously; the split reads their mesh descriptions.
		FStaticMeshCompilingManager::Get().FinishCompilation(NaniteMeshes);

		TArray<UStaticMesh*> ToBuild;
		for (UStaticMesh* Mesh : NaniteMeshes)
		{
			TArray<bool> Translucent;
			ClassifyMaterialSlots(Mesh, Translucent);
			const int32 NumTranslucent = static_cast<int32>(Algo::Count(Translucent, true));
			if (NumTranslucent == 0)
			{
				continue;
			}

			FMeshNaniteSettings NaniteOff = Mesh->GetNaniteSettings();
			NaniteOff.bEnabled = false;
			if (NumTranslucent == Translucent.Num())
			{
				SetNaniteSettings(Mesh, NaniteOff);
				ToBuild.Add(Mesh);
				UE_LOG(LogTurboTwinNaniteSplit, Log, TEXT("%s: every slot is translucent, Nanite turned off."), *Mesh->GetName());
				continue;
			}

			const FString MeshDir = FPackageName::GetLongPackagePath(Mesh->GetOutermost()->GetName());
			// A reimport lands in the same folder, where the last import's halves may still be
			// loaded (thumbnail, open editor). Retire them so the split builds new meshes instead
			// of constructing over live ones. Names follow SplitMeshByTranslucency's.
			for (const TCHAR* Suffix : { TEXT("Opaque"), TEXT("Translucent") })
			{
				const FString HalfName = FString::Printf(TEXT("%s_%s"), *Mesh->GetName(), Suffix);
				if (UStaticMesh* Stale = FindObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), *MeshDir, *HalfName, *HalfName)))
				{
					RetireMesh(Stale);
				}
			}

			FMeshSplitResult Halves;
			if (!SplitMeshByTranslucency(Mesh, Translucent, MeshDir, Mesh->GetName(), Halves)
				|| !Halves.OpaqueHalf || !Halves.TranslucentHalf)
			{
				UE_LOG(LogTurboTwinNaniteSplit, Warning,
					TEXT("%s: splitting off its translucent slots failed; it keeps them on Nanite and renders its fallback mesh in packaged builds."),
					*Mesh->GetName());
				continue;
			}
			SetNaniteSettings(Halves.OpaqueHalf, Mesh->GetNaniteSettings());
			SetNaniteSettings(Halves.TranslucentHalf, NaniteOff);
			ToBuild.Append({ Halves.OpaqueHalf, Halves.TranslucentHalf });

			Objects[Objects.Find(Mesh)] = Halves.OpaqueHalf;
			Objects.Add(Halves.TranslucentHalf);
			const FString SourcePath = Mesh->GetPathName();
			const int32 NumPlacements = Placements.Num();
			for (int32 i = 0; i < NumPlacements; ++i)
			{
				if (Placements[i].ObjectPath == SourcePath)
				{
					FTurboTwinImportedMeshPlacement TranslucentPlacement = Placements[i];
					TranslucentPlacement.ObjectPath = Halves.TranslucentHalf->GetPathName();
					Placements[i].ObjectPath = Halves.OpaqueHalf->GetPathName();
					Placements.Add(MoveTemp(TranslucentPlacement));
				}
			}

			UE_LOG(LogTurboTwinNaniteSplit, Log, TEXT("%s: split into %s (Nanite, %d slot(s)) and %s (no Nanite, %d translucent slot(s))."),
				*Mesh->GetName(), *Halves.OpaqueHalf->GetName(), Translucent.Num() - NumTranslucent,
				*Halves.TranslucentHalf->GetName(), NumTranslucent);
			RetireMesh(Mesh);
			FAssetRegistryModule::AssetCreated(Halves.OpaqueHalf);
			FAssetRegistryModule::AssetCreated(Halves.TranslucentHalf);
		}

		for (UStaticMesh* Mesh : ToBuild)
		{
			Mesh->Build(/*bSilent=*/true);
		}
		FStaticMeshCompilingManager::Get().FinishCompilation(ToBuild);
	}
}
