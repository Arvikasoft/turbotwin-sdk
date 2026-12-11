// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
struct FTurboTwinImportedMeshPlacement;

/**
 * Nanite cannot draw translucent blend modes (r.Nanite.AllowTranslucency is off and
 * experimental in 5.8), and one translucent slot rejects Nanite for the WHOLE mesh, which then
 * renders its coarse fallback. These helpers give the glass its own non-Nanite mesh so it stays
 * see-through while the rest of the model keeps full Nanite detail. Used by
 * USDToNaniteCommandlet and by the Assets tab import (UTurboTwinAssetImportSubsystem).
 *
 * A NAMED namespace for the unity-build reason in Export/PakCookShared.h.
 */
namespace TurboTwinNaniteSplit
{
	/** Walk the mesh's material slots and bucket each by blend mode. OutTranslucent[i]
	 *  is true iff slot i's material has a translucent blend mode. Sized to match
	 *  GetStaticMaterials().Num(). Empty/null materials count as opaque. */
	void ClassifyMaterialSlots(UStaticMesh* Mesh, TArray<bool>& OutTranslucent);

	/** Per-half output of SplitMeshByTranslucency. */
	struct FMeshSplitResult
	{
		UStaticMesh* OpaqueHalf = nullptr;
		UStaticMesh* TranslucentHalf = nullptr;
		/** Maps source-mesh slot index → new mesh slot index, or INDEX_NONE if
		 *  the slot is not present on this half. Sized to match source slots. */
		TArray<int32> OpaqueOldToNewSlot;
		TArray<int32> TranslucentOldToNewSlot;
	};

	/** Split a source mesh into opaque + translucent halves based on the per-slot
	 *  translucency bitmask. Each half is a new persistent UStaticMesh in MeshDir.
	 *  Materials slots are sliced to each half's subset; FStaticMaterial entries
	 *  (including MaterialSlotName) are copied so the runtime name-based override
	 *  API works on either side. UStaticMesh-level fields (lightmap settings,
	 *  BodySetup, BuildSettings) are copied from source to each half.
	 *
	 *  Implementation: deep-copies the source's FMeshDescription into each half
	 *  via Append, then deletes the polygons that don't belong on that half,
	 *  then Compact() drops unreferenced verts/edges/vertex-instances.
	 *
	 *  The source mesh is left untouched. Caller is responsible for not saving
	 *  it and for replacing references to it with references to the halves. */
	bool SplitMeshByTranslucency(
		UStaticMesh* SourceMesh,
		const TArray<bool>& IsSlotTranslucent,
		const FString& MeshDir,
		const FString& BaseName,
		FMeshSplitResult& Out);

	/** The Assets tab import's version of USDToNaniteCommandlet's split, for every format:
	 *  an all-translucent Nanite mesh turns Nanite off; a mixed one is split into a Nanite
	 *  opaque half and a non-Nanite translucent half (`<Mesh>_Opaque` / `<Mesh>_Translucent`
	 *  next to it). The halves replace the source in @p Objects, so the import record, the
	 *  save pass and the export manifest see them, and in @p Placements; the source mesh is
	 *  deleted. Rebuilds every mesh it changed. Run it before the material usage pass, so the
	 *  opaque half's materials get the Nanite flag. */
	void SplitTranslucentNaniteMeshes(TArray<UObject*>& Objects, TArray<FTurboTwinImportedMeshPlacement>& Placements);
}
