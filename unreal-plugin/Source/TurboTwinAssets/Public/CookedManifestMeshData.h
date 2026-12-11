// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"
#include "USDMeshCacheTypes.h"

class UCookedUsdManifest;

/** Turns a cooked pak's manifest into the mesh data the asset actor spawns from. Kept out of
 *  UCookedUsdManifest so that class stays plain data: its path is a contract of every cooked pak. */
namespace TurboTwinCookedManifest
{
	/** Resolve soft pointers and build an FUSDMeshData for
	 *  ATwinAssetActor::SpawnInstance. Entries whose mesh fails to
	 *  resolve are skipped. In editor sessions, skeletal entries are skipped
	 *  entirely (see CanLoadCookedSkeletalMeshes). */
	TURBOTWINASSETS_API FUSDMeshData ToMeshData(const UCookedUsdManifest& Manifest);

	/** Cooked USkeletalMesh render data cannot be deserialized through the
	 *  editor's extract-based loose-file pak path (UE 5.8: the LOD render
	 *  data's inline-lazy bulk hits FAsyncArchive::PrecacheInternal's
	 *  split-file offset assert; the resilient PIE variant instead misreads
	 *  garbage buffer sizes and allocates multi-GB until OOM).
	 *  Verified independent of LOD-streaming settings. Packaged builds load
	 *  through real pak mounts (whole-file offsets) and are unaffected, so
	 *  editor sessions skip skeletal entries and log once. Full-fidelity
	 *  editor preview via a pak-overlay mount is a planned follow-up. */
	inline bool CanLoadCookedSkeletalMeshes()
	{
#if WITH_EDITOR
		return !GIsEditor;
#else
		return true;
#endif
	}

	/** Can this session load a skeletal mesh, animation clip or point cloud at @p Path? Editor
	 *  sessions load the LOOSE ones on the authoring machine (the extract mount is skipped when
	 *  loose content exists) but not cooked ones, decided per entry from the on-disk package
	 *  flags. A cooked cloud's points are read later with no error path, and that read has never
	 *  been tested through the extract, so clouds take the same gate. */
	TURBOTWINASSETS_API bool CanLoadPath(const FSoftObjectPath& Path);
}
