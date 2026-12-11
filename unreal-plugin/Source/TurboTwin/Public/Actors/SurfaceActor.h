// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ModuleBindings/Types/TTcProjectSurfaceType.g.h"
#include "SurfaceActor.generated.h"

class UTurboTwinAssetMountSubsystem;
class UDownloadBoundsBoxComponent;

namespace TurboTwinTileset { class FLoad; }

/**
 * @brief One `core.project_surface` row rendered in the world — terrain that no twin places.
 *
 * Deliberately a plain AActor and NEVER an ATwinActor. Selection, highlight,
 * clustering, the context menu and camera orbit all gate on `Cast<ATwinActor>`
 * (dozens of sites across many files), so a surface is invisible to
 * every one of them by construction. That is the whole "just visual, not
 * clickable, no properties panel" story — there is no code here that makes it
 * unselectable, it simply never opts in.
 *
 * Placement comes from the row's OWN georeference (`geo_origin_*` +
 * `geo_heading_deg`), not from a twin — mirroring the bevy client's
 * `surface_transform` so the two renderers put the same row in the same place.
 *
 * Lifecycle is owned by UTurboTwinSurfaceSubsystem: it spawns, respecs and
 * destroys these. Nothing else should construct one.
 */
UCLASS()
class TURBOTWIN_API ASurfaceActor : public AActor
{
	GENERATED_BODY()

public:
	ASurfaceActor();

	/**
	 * Place this actor from the row and begin loading its geometry.
	 *
	 * Position/rotation apply immediately; the mesh arrives asynchronously
	 * (pak mount -> cooked manifest load -> instance spawn, or a streamed
	 * tileset's first view), so the actor exists and is correctly located well
	 * before anything is visible.
	 */
	void InitializeFromRow(const FTTcProjectSurfaceType& Row, const FString& InFormat);

	/**
	 * Show/hide without unloading.
	 *
	 * A layer toggle must NOT destroy and respawn: mounting the pak and loading
	 * the cooked manifest is the expensive part, and tearing the actor down
	 * frees no mesh memory anyway — UCookedMeshCache holds the streamed
	 * packages alive until eviction regardless. So a toggle costs a visibility
	 * flag; only an identity change (different asset, format or georeference)
	 * justifies a reload.
	 */
	void SetSurfaceVisible(bool bVisible);
	bool IsSurfaceVisible() const { return bSurfaceVisible; }

	/** Re-read the rendition correction and push it onto the mesh. Called when
	 *  the geometry lands, and again whenever the correction row changes
	 *  (AssetMountSubsystem::OnRenditionCorrectionChanged) so an alignment edit
	 *  applies live rather than needing the surface re-added. */
	void ApplyRenditionCorrection();

	uint64 GetSurfaceId() const { return SurfaceId; }
	int64 GetAssetId() const { return AssetId; }
	const FString& GetFormat() const { return Format; }
	int32 GetLayerOrder() const { return LayerOrder; }
	bool IsGroundSurface() const { return bIsGround; }

	/**
	 * Has this surface's geometry load reached a terminal state — attached OR
	 * failed for good? Read by UTurboTwinSurfaceSubsystem::AreGroundSurfacesSettled
	 * (the visual-load queue's terrain gate): a failed terrain must count as
	 * settled or it would hold every twin's model download hostage.
	 */
	bool IsGeometrySettled() const { return bGeometrySettled; }

	/** Is the mesh actually attached (not merely settled — a failed load is
	 *  settled with no geometry)? Terrain decoration gates on this. */
	bool HasGeometry() const { return MeshActor != nullptr; }

protected:
	/** The mesh lives on a SEPARATE attached actor, and AActor::Destroy() does
	 *  not destroy attached actors — it detaches them. Without this the mesh
	 *  survives its surface and every re-enable stacks another copy in the
	 *  world. UTwinVisualModelComponent::EndPlay does the same for twins. */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Push bSurfaceVisible onto the actor and its (async-arriving) mesh. */
	void ApplyVisibility();

	/** A pak mount or a point cloud load ended, or a tileset load failed. On
	 *  failure warn and settle; on success go on to the cooked manifest or the
	 *  point cloud. */
	void HandleMountReady(bool bSuccess, const FString& Error);

	/** Record the terminal load state (see IsGeometrySettled) and tear down the
	 *  download bounds box. Every exit of the load chain routes through this. */
	void MarkGeometrySettled();

	/** Tell UTurboTwinSurfaceSubsystem this ground surface just became traceable
	 *  (geometry landed, or re-shown), so twins that clamped before it existed
	 *  get a re-clamp. */
	void NotifyGroundTerrainReady() const;

	/** Mounted pak -> UCookedUsdManifest -> AttachGeometry. */
	void LoadCookedMesh();

	/** Spawn the ATwinAssetActor under the anchor, for a pak's manifest or a decoded
	 *  point cloud file, and tell everything that waits for this surface's geometry. */
	void AttachGeometry(const struct FUSDMeshData& MeshData);

	/**
	 * @brief Take over an actor that is attached under the anchor as this surface's geometry:
	 *        settle the load, apply the correction and the visibility, and tell everything
	 *        that waits for this surface's geometry.
	 * @param bWalkCollision Also set the terrain collision policy on its components (ApplyTerrainCollision).
	 */
	void FinishGeometry(AActor* Geometry, bool bWalkCollision);

	/**
	 * Ground surfaces must BLOCK the configured TerrainTraceChannel or twins
	 * cannot clamp onto them (TwinActor.cpp's ClampToTerrain sphere-sweeps that
	 * channel). Non-ground surfaces must IGNORE it, or a georeferenced building
	 * becomes something trucks drive on top of.
	 */
	void ApplyTerrainCollision(AActor* MeshActor) const;

	UTurboTwinAssetMountSubsystem* GetMountSubsystem() const;

	uint64 SurfaceId = 0;
	int64 AssetId = 0;
	int32 LayerOrder = 0;
	bool bIsGround = false;
	bool bSurfaceVisible = true;
	/** See IsGeometrySettled(). Set at every terminal point of the load chain. */
	bool bGeometrySettled = false;
	FString AssetRef;
	FString Format;

	/** The georeference anchor. The mesh hangs beneath it so this transform
	 *  keeps meaning exactly one thing, as on the bevy side. */
	UPROPERTY()
	TObjectPtr<USceneComponent> AnchorRoot;

	/** The geometry, attached under AnchorRoot: a spawned ATwinAssetActor, or the
	 *  tileset actor of a streamed 3D Tiles rendition. */
	UPROPERTY()
	TObjectPtr<AActor> MeshActor;

	/** The tileset load in progress, for a 3D Tiles rendition: set from InitializeFromRow until
	 *  the tileset is handed over (it is MeshActor from then on) or the load fails. Cancelled
	 *  in EndPlay. */
	TSharedPtr<TurboTwinTileset::FLoad> TilesetLoad;

	/** Bounds-fill + "NN%" affordance while the pak downloads — a multi-GB
	 *  terrain must not be invisible until it lands. Torn down by
	 *  MarkGeometrySettled. */
	UPROPERTY()
	TObjectPtr<UDownloadBoundsBoxComponent> DownloadBox;
};
