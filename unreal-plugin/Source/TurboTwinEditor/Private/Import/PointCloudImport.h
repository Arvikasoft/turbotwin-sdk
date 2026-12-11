// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

/**
 * Point cloud import through Epic's LiDAR Point Cloud plugin. The plugin is opt-in per project
 * (TurboTwinEditor.Build.cs), so a project without it can download these files but not import them.
 *
 * A NAMED namespace for the unity-build reason in Export/PakCookShared.h.
 */
namespace TurboTwinPointCloudImport
{
	/** True when this build linked the plugin. */
	bool IsAvailable();

	/**
	 * Import a .las/.laz file into one ULidarPointCloud named after the DestPath folder, replacing
	 * the cloud from an earlier import. Synchronous. The asset comes back unsaved, for the caller's
	 * save pass.
	 *
	 * Do not call this twice for one DestPath in the same frame. The plugin's import workers queue
	 * progress updates for the game thread with a raw pointer to a notification the old cloud owns,
	 * and replacing that cloud frees it before they run (access violation in
	 * FLidarPointCloudNotification::UpdateStatus at frame end). The Assets tab never does: it gates
	 * in-flight imports per asset and advances its sync queue on a later tick.
	 *
	 * @param SourceFile  File to read. The plugin picks its reader from the extension alone.
	 * @param DestPath    Long package path of the asset's folder, e.g. /Game/Imports/Site_7.
	 * @param OutError    Set when this returns null.
	 * @return            The imported cloud, or null on failure.
	 */
	UObject* ImportFile(const FString& SourceFile, const FString& DestPath, FString& OutError);

	/**
	 * Read a point cloud's bounds in centimeters, in the space the plugin draws it.
	 *
	 * @return False when Object is not a point cloud, or this build did not link the plugin.
	 */
	bool TryGetBounds(const UObject* Object, FBox& OutBoundsCm);
}
