// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief Asset thumbnail-URL resolver for twin markers and model UI.
 *
 * The thumbnail is a property of the ASSET (`my_asset.thumbnail_url`), so the
 * only thing a caller needs is the asset it cares about. Two entry points,
 * in preference order:
 *
 * 1. `ResolveThumbnailUrlForAsset(AssetId)` — the direct, correct lookup for
 *    anything that has already resolved an asset. A twin's visual model does
 *    exactly that (`UTwinVisualModelComponent::GetResolvedAssetModuleAssetId`,
 *    which honours the full twin-binding -> model-binding ladder), so twin
 *    markers must use this. Re-deriving the asset from the DTMI would silently
 *    miss every per-twin-bound twin.
 *
 * 2. `ResolveThumbnailUrl(Dtmi)` — the model-level fallback, a C++ analog of
 *    the webclient `useModelThumbnails` hook:
 *      `dtmi` -> `model_asset_binding.asset_module_asset_id`
 *        -> `my_asset.thumbnail_url`
 *    Correct only where there is no twin instance to ask (model-browsing UI) or
 *    the twin has no asset-module visual at all.
 *
 * Reuses the already-subscribed core (`model_asset_binding`) and asset
 * (`my_asset`) connections via FSTDBHelperUtilities — it opens no new
 * subscriptions. Returns an empty string when there is no connection, no
 * binding, or no thumbnail (e.g. the asset row hasn't arrived over the
 * subscription yet — callers should retry when subscription data changes).
 */
class FModelThumbnailResolver
{
public:
	/**
	 * @brief Resolve the thumbnail URL for an asset-module asset directly.
	 *
	 * The preferred entry point: the thumbnail hangs off the asset, so a caller
	 * that already knows its asset needs no binding join at all.
	 *
	 * @param AssetModuleAssetId  asset_module `Asset.asset_id`. Negative values
	 *                            (the unresolved / disk-sourced sentinel) return
	 *                            empty without touching the connection.
	 * @return                    A directly-fetchable thumbnail URL (SAS embedded),
	 *                            or empty string when unresolved.
	 */
	static FString ResolveThumbnailUrlForAsset(int64 AssetModuleAssetId);

	/**
	 * @brief Model-level fallback: resolve via @p Dtmi, or empty string if none.
	 *
	 * Prefer ResolveThumbnailUrlForAsset() whenever an asset id is available —
	 * this path only sees twins bound at the MODEL level.
	 *
	 * @param Dtmi                The twin's model DTMI.
	 * @param CoreConnectionName  Optional core-connection name (empty = default,
	 *                            as used by FSTDBHelperUtilities::GetCoreConnection).
	 * @return                    A directly-fetchable thumbnail URL (SAS embedded),
	 *                            or empty string when unresolved.
	 */
	static FString ResolveThumbnailUrl(const FString& Dtmi, const FString& CoreConnectionName = TEXT(""));
};
