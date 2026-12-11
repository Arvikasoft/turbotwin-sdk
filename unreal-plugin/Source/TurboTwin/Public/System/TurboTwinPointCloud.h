// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

class ATwinAssetActor;
class UMaterialInterface;
class UMeshComponent;
struct FUSDMeshData;

/**
 * Everything at runtime that touches Epic's LiDAR plugin, which is opt-in per project (see
 * TurboTwin.Build.cs). Clouds are UObject* outside this file so the callers build either way.
 */
namespace TurboTwinPointCloud
{
	/** Was this build linked with the plugin? */
	TURBOTWIN_API bool IsAvailable();

	/** Is @p Format a rendition decoded from its file at runtime, rather than mounted? */
	TURBOTWIN_API bool IsFileFormat(const FString& Format);

	/**
	 * Is a point cloud file of @p SizeBytes small enough to decode at runtime? A viewer holds every
	 * point in RAM for as long as the cloud lives, so a huge raw upload could take down everyone
	 * looking at it. A cooked pak streams its points, so this does not apply to one.
	 */
	TURBOTWIN_API bool IsFileSizeAllowed(int64 SizeBytes);

	/**
	 * Start decoding a .las/.laz on the plugin's worker threads. @p OnComplete runs once, on the
	 * game thread, and false means no usable points. Returns the cloud, or null with @p OutError
	 * set and no callback coming.
	 *
	 * The caller holds the cloud in a UPROPERTY: collecting one mid-decode cancels the decode and
	 * blocks the game thread until it stops. The points stay in RAM for as long as the cloud lives,
	 * since the plugin only streams from saved bulk data.
	 */
	TURBOTWIN_API UObject* LoadFile(const FString& FilePath, TFunction<void(bool /*bSuccess*/)> OnComplete, FString& OutError);

	/** Does @p Cloud hold any points? */
	TURBOTWIN_API bool HasPoints(const UObject* Cloud);

	/**
	 * Add one cloud component per entry of @p MeshData.PointClouds to @p Instance, placed the way
	 * the web viewer places the same file: its coordinate zero on the instance's origin. See
	 * GetFileOriginOffset.
	 */
	TURBOTWIN_API void AddComponents(ATwinAssetActor& Instance, const FUSDMeshData& MeshData);

	/**
	 * Where a cloud's component sits relative to its actor so that the file's coordinate zero lands
	 * on the actor's origin (Unreal axes, cm). The plugin moves a cloud on import so the centre of
	 * its bounds is at zero and keeps the difference in OriginalCoordinates; the web viewer draws
	 * file coordinates as they are.
	 *
	 * Zero, with a warning, for a file past the web viewer's own coordinate limit: an upload that
	 * skipped pc_ingest still holds survey coordinates, which the web viewer refuses and which would
	 * put the cloud thousands of kilometres from its twin here.
	 */
	TURBOTWIN_API FVector GetFileOriginOffset(const UObject* Cloud);

	/**
	 * Would @p Component refuse @p Material? A cloud component drops a material that is not compiled
	 * for point clouds, and in the editor it opens a modal dialog saying so, so a material swap skips
	 * it. False for every other component.
	 */
	TURBOTWIN_API bool RefusesMaterial(const UMeshComponent* Component, const UMaterialInterface* Material);

	/** Is @p Component a cloud component? False when this build has no LiDAR plugin. */
	TURBOTWIN_API bool IsCloudComponent(const UMeshComponent* Component);

	/**
	 * The material set on a cloud component with SetMaterial, null when it draws the plugin's own.
	 * GetMaterial returns the component's internal instance instead, so a swap that must put the
	 * component back exactly snapshots this and restores it with SetMaterial (null included).
	 */
	TURBOTWIN_API UMaterialInterface* GetAssignedMaterial(const UMeshComponent& Component);
}
