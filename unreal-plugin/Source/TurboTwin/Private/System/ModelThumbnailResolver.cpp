// Copyright 2026 Arvikasoft.

#include "System/ModelThumbnailResolver.h"

#include "Helpers/STDBHelperUtilities.h"

// Core module bindings — model_asset_binding, the format-free
// DTMI -> asset_module_asset_id link and the only resolution source.
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTcModelAssetBindingTable.g.h"
#include "ModuleBindings/Types/TTcModelAssetBindingType.g.h"

// Asset module bindings — the `asset` table is private; read the caller-scoped
// `my_asset` view (asset_id -> thumbnail_url).
#include "ModuleBindings/TTaSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTaMyAssetTable.g.h"
#include "ModuleBindings/Types/TTaAssetType.g.h"

namespace
{
	/** Read a non-empty thumbnail URL for an asset_module asset_id, or "" if none/unknown. */
	FString LookupThumbnailUrl(UTTaDbConnection* AssetConn, uint64 AssetModuleAssetId)
	{
		if (!AssetConn || !AssetConn->Db || !AssetConn->Db->MyAsset)
		{
			return FString();
		}
		// `asset` is private; scan the caller-scoped `my_asset` view. Views expose
		// no index accessor in C++ (no PK support yet) — Iter + predicate.
		const TArray<FTTaAssetType> Assets = AssetConn->Db->MyAsset->Iter();
		const FTTaAssetType* Row = Assets.FindByPredicate(
			[AssetModuleAssetId](const FTTaAssetType& A) { return A.AssetId == AssetModuleAssetId; });
		if (!Row)
		{
			// Not (yet) in the subscription, or not in a scope the caller can read.
			return FString();
		}
		if (Row->ThumbnailUrl.IsSet() && !Row->ThumbnailUrl.Value.IsEmpty())
		{
			return Row->ThumbnailUrl.Value;
		}
		return FString();
	}

}

FString FModelThumbnailResolver::ResolveThumbnailUrlForAsset(int64 AssetModuleAssetId)
{
	if (AssetModuleAssetId < 0)
	{
		return FString(); // unresolved, or a disk-sourced visual with no asset row
	}

	UTTaDbConnection* AssetConn = FSTDBHelperUtilities::GetAssetConnection();
	if (!AssetConn)
	{
		return FString(); // no asset module -> no thumbnails
	}

	return LookupThumbnailUrl(AssetConn, static_cast<uint64>(AssetModuleAssetId));
}

FString FModelThumbnailResolver::ResolveThumbnailUrl(const FString& Dtmi, const FString& CoreConnectionName)
{
	if (Dtmi.IsEmpty())
	{
		return FString();
	}

	UTTcDbConnection* CoreConn = FSTDBHelperUtilities::GetCoreConnection(CoreConnectionName);
	if (!CoreConn || !CoreConn->Db)
	{
		return FString(); // core not subscribed yet
	}

	UTTaDbConnection* AssetConn = FSTDBHelperUtilities::GetAssetConnection();
	if (!AssetConn)
	{
		return FString(); // no asset module -> no thumbnails
	}

	// The format-free `model_asset_binding` is the ONLY resolution source
	// (the per-format legacy rows are no longer read). Mirrors the
	// webclient's binding-first thumbnail join and
	// TwinVisualModelComponent::ResolveVisualAsset.
	//
	// Bindings are also what make SHARED meshes work. A pak carries exactly one
	// `.dtmi.json` sidecar, so `package-on-demand`'s back-fill wrote exactly ONE
	// legacy `model_asset` row — naming just one of the DTMIs that reuse that
	// mesh. Every other sharer (e.g. BuildingRecreation reusing
	// building_dining_hall_v1_hi, MaintenanceShop reusing building_warehouse_v1_hi)
	// only ever gets a binding, so a legacy-only lookup left them with no icon
	// even though their mesh resolved fine.
	if (CoreConn->Db->ModelAssetBinding)
	{
		const FTTcModelAssetBindingType Binding = CoreConn->Db->ModelAssetBinding->Dtmi->Find(Dtmi);
		if (Binding.Dtmi == Dtmi
			&& Binding.AssetSource == ETTcVisualAssetSourceType::AssetModule
			&& Binding.AssetModuleAssetId.IsSet())
		{
			const FString BindingUrl = LookupThumbnailUrl(AssetConn, Binding.AssetModuleAssetId.Value);
			if (!BindingUrl.IsEmpty())
			{
				return BindingUrl;
			}
		}
	}

	return FString();
}
