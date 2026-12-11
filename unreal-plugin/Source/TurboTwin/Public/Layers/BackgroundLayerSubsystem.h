// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ModuleBindings/Types/TTcProjectBackgroundLayerType.g.h"
#include "ModuleBindings/Types/TTcProjectBackgroundLayerKeyType.g.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "BackgroundLayerSubsystem.generated.h"

/**
 * @brief Shows the project's background layers (core table `project_background_layer`) in this world.
 *
 * Every enabled Tiles3D or Google 3D Tiles row becomes a from-URL Cesium tileset, and
 * follows its row live: a new or enabled row spawns one, a disabled or deleted row
 * destroys it, a changed URL or key replaces it. The enabled imagery row is draped over
 * the level's ground tileset. The same rows drive the web viewer. A provider key comes
 * from the view `my_project_background_layer_keys`.
 *
 * A Tiles3D row made from an asset (`asset:<asset id>`) streams the asset's packed
 * tileset through the session's loopback proxy (UTurboTwinAssetMountSubsystem::OpenTileset).
 *
 * The attribution text of the shown rows goes on screen through Cesium's credit system.
 *
 * Not shown yet: a row's opacity. A Google row's daily request cap is
 * not enforced here. Terrain rows (raster elevation tiles) have no Cesium equivalent.
 * Does nothing when Cesium is not compiled in.
 */
UCLASS()
class TURBOTWIN_API UBackgroundLayerSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/**
	 * Layer id (the row's selection id) to tileset URL, for the rows this client shows.
	 * A Google 3D Tiles row needs its key in @p KeyBySelectionId and carries it in the URL.
	 */
	static TMap<FString, FString> TilesetLayersOf(const TArray<FTTcProjectBackgroundLayerType>& Rows,
		const TMap<uint64, FString>& KeyBySelectionId = {});

	/**
	 * The tile URL template of the imagery row to show: the enabled one, the lowest
	 * layer order first. Empty when there is none, or when it needs a key that is missing.
	 */
	static FString ImageryTemplateOf(const TArray<FTTcProjectBackgroundLayerType>& Rows,
		const TMap<uint64, FString>& KeyBySelectionId, int32& OutMaxZoom);

	/** The attribution texts of the enabled rows of the kinds this client shows: no empty one, none twice, sorted. */
	static TArray<FString> AttributionsOf(const TArray<FTTcProjectBackgroundLayerType>& Rows);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	UFUNCTION()
	void HandleSessionReady(const FString& ConnectionName);

	UFUNCTION()
	void HandleLayerInsert(const FTTcEventContext& Context, const FTTcProjectBackgroundLayerType& NewRow);

	UFUNCTION()
	void HandleLayerUpdate(const FTTcEventContext& Context, const FTTcProjectBackgroundLayerType& OldRow, const FTTcProjectBackgroundLayerType& NewRow);

	UFUNCTION()
	void HandleLayerDelete(const FTTcEventContext& Context, const FTTcProjectBackgroundLayerType& DeletedRow);

	UFUNCTION()
	void HandleKeyInsert(const FTTcEventContext& Context, const FTTcProjectBackgroundLayerKeyType& NewRow);

	UFUNCTION()
	void HandleKeyUpdate(const FTTcEventContext& Context, const FTTcProjectBackgroundLayerKeyType& OldRow, const FTTcProjectBackgroundLayerKeyType& NewRow);

	UFUNCTION()
	void HandleKeyDelete(const FTTcEventContext& Context, const FTTcProjectBackgroundLayerKeyType& DeletedRow);

	/** Reads every row of the table and makes the world's layer tilesets and imagery equal them. */
	void Sync();

	/** The asset's "3dtiles" rendition got a new version: its layer is opened again. */
	void HandleAssetVersionChanged(int64 AssetId, const FString& Format);

	/** An `asset:` row's tileset behind the loopback proxy. Url is empty until the open answers. */
	struct FAssetLayer
	{
		int64 AssetId = 0;
		FString Url;
		TMap<FString, FString> RequestHeaders;
	};

	/** The opened `asset:` rows, by selection id. */
	TMap<uint64, FAssetLayer> AssetLayers;

	/** The connection whose table events are bound: a reconnect makes a new one. */
	TWeakObjectPtr<UTTcDbConnection> BoundConnection;
};
