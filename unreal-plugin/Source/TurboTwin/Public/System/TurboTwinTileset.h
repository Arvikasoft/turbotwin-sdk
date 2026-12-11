// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

class AActor;

/**
 * @brief Streams an asset's packed 3D Tiles rendition as an actor under a twin or a surface.
 * The tileset actor is a plain AActor here, so the callers build with or without Cesium for Unreal.
 */
namespace TurboTwinTileset
{
	/** @brief Can this build and session stream a tileset rendition? Cesium for Unreal compiled in and enabled. */
	TURBOTWIN_API bool IsAvailable();

	/** @brief Is @p Format the packed 3D Tiles rendition ("3dtiles", any case)? */
	TURBOTWIN_API bool IsFormat(const FString& Format);

	struct FRequest
	{
		/** asset_module Asset.asset_id. */
		int64 AssetId = -1;
		/** The twin or surface actor the tileset hangs under. */
		TWeakObjectPtr<AActor> AttachParent;
		/** The rendition correction, in Unreal's frame. */
		FTransform RelativeTransform = FTransform::Identity;
		/** Ground: solid, and twins clamp onto it. Otherwise a click target only. */
		bool bGround = false;
	};

	/** One load in progress. Dropping the handle cancels it. */
	class FLoad;

	/** Tileset: the actor, owned by the caller from now on. Null: the load failed, and Error says why. */
	using FOnLoaded = TFunction<void(AActor* Tileset, const FString& Error)>;

	/**
	 * @brief Open the asset's current archive, spawn its tileset under AttachParent and wait for the first view.
	 * OnDone runs at most once, on the game thread; never after Cancel, and never after the parent died.
	 * @return The load, or null when OnDone already ran inside this call.
	 */
	TURBOTWIN_API TSharedPtr<FLoad> Load(const FRequest& Request, FOnLoaded OnDone);

	/** @brief OnDone never runs after this, and a tileset that was not handed over is destroyed. Null-safe; resets @p Load. */
	TURBOTWIN_API void Cancel(TSharedPtr<FLoad>& Load);
}
