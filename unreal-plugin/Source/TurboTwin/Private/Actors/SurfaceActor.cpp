// Copyright 2026 Arvikasoft.

#include "Actors/SurfaceActor.h"

#include "Components/DownloadBoundsBoxComponent.h"
#include "System/AssetMountSubsystem.h"
#include "System/TurboTwinGltf.h"
#include "System/TurboTwinPointCloud.h"
#include "System/TurboTwinSurfaceSubsystem.h"
#include "System/TurboTwinTileset.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "GeoreferencingFunctionLib.h"
#include "CookedMeshCache.h"
#include "TwinAssetActor.h"
#include "USDMeshCacheTypes.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinSurface, Log, All);

/**
 * Force the ground-terrain collision policy onto a spawned component, whatever the
 * author set on the mesh asset: the plugin's "TurboTwinTerrain" profile (defined in
 * Config/Engine.ini: QueryAndPhysics, WorldStatic, per-channel responses).
 *
 * ATwinAssetActor::SetupMeshComponent already gives every spawned mesh, ground or
 * twin model, Use Complex Collision As Simple and a query-only Pawn block, so the walk-mode
 * capsule hits real triangles everywhere. What ground adds on top is physics collision and
 * the TerrainTrace block that twins clamp to.
 */
static void ApplyGroundCollisionSettings(UPrimitiveComponent* Primitive)
{
	// Static meshes only: skeletal and point cloud components keep the spawn default.
	if (Primitive->IsA<UStaticMeshComponent>())
	{
		Primitive->SetCollisionProfileName(TEXT("TurboTwinTerrain"));
	}
}

ASurfaceActor::ASurfaceActor()
{
	PrimaryActorTick.bCanEverTick = false;

	AnchorRoot = CreateDefaultSubobject<USceneComponent>(TEXT("AnchorRoot"));
	SetRootComponent(AnchorRoot);

	// Terrain is scenery, not gameplay: it never replicates and never ticks.
	bReplicates = false;
	SetCanBeDamaged(false);
}

void ASurfaceActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// AActor::Destroy() detaches attached actors, it does not destroy them. The
	// cooked mesh is its own ATwinAssetActor, so without this it outlives
	// the surface and every re-enable leaves another copy behind.
	// A tileset that is still loading belongs to its load: cancelling destroys it.
	TurboTwinTileset::Cancel(TilesetLoad);
	if (MeshActor)
	{
		MeshActor->Destroy();
		MeshActor = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void ASurfaceActor::SetSurfaceVisible(bool bVisible)
{
	if (bSurfaceVisible == bVisible)
	{
		return;
	}
	bSurfaceVisible = bVisible;
	ApplyVisibility();

	// Re-showing a ground surface re-enables its TerrainTraceChannel collision —
	// twins that spawned while it was hidden clamped to nothing and need a re-run.
	if (bVisible && bIsGround && MeshActor)
	{
		NotifyGroundTerrainReady();
	}

	UE_LOG(LogTurboTwinSurface, Log, TEXT("[Surface %llu] %s."),
		SurfaceId, bVisible ? TEXT("shown") : TEXT("hidden"));
}

void ASurfaceActor::ApplyVisibility()
{
	SetActorHiddenInGame(!bSurfaceVisible);

	// Hidden does NOT propagate to attached actors (the twin path propagates it
	// by hand too), and the mesh arrives asynchronously — so this is called
	// again once it lands.
	if (MeshActor)
	{
		// Hiding the mesh actor also turns its collision off, so a hidden ground surface
		// stops blocking TerrainTraceChannel and twins do not clamp to terrain nobody sees.
		MeshActor->SetActorHiddenInGame(!bSurfaceVisible);
		// A hidden surface is a flag, never a despawn, and a tileset streams from its
		// tick whether or not it is hidden. So a tileset nobody sees stops ticking;
		// the tiles it has stay loaded for the next show.
		if (TurboTwinTileset::IsFormat(Format))
		{
			MeshActor->SetActorTickEnabled(bSurfaceVisible);
		}
	}
}

void ASurfaceActor::InitializeFromRow(const FTTcProjectSurfaceType& Row, const FString& InFormat)
{
	SurfaceId = Row.SurfaceId;
	AssetId = static_cast<int64>(Row.AssetId);
	LayerOrder = Row.LayerOrder;
	bIsGround = Row.IsGround;
	AssetRef = Row.AssetRef;
	Format = InFormat;

	Tags.AddUnique(TEXT("TurboTwin.Surface"));

	// Placement from the row's OWN georeference — the one thing that makes this
	// a surface rather than a twin's visual. Same two calls a twin uses, so a
	// surface and a twin at identical coordinates land in the same spot.
	// The scene elevation offset is NOT baked into GeoToUnreal — every twin call
	// site adds it by hand (TurboTwinSubsystem.cpp:1665/1847/2171/2330,
	// TwinActor.cpp:1544/1690/1790), so a surface must too or it sits in a
	// different Z frame from the twins standing on it. Since twins clamp to
	// terrain, that mismatch reads as every dynamic twin floating or sinking by
	// exactly this offset.
	//
	// Scene YAW is deliberately absent here: GeoOrientationToUnreal below applies
	// it to the rotation, and GeoToUnreal documents that it must never be applied
	// to a position derived from lat/lon.

	FGeographicCoordinates GeoCoord;
	GeoCoord.Longitude = Row.GeoOriginLon;
	GeoCoord.Latitude = Row.GeoOriginLat;
	GeoCoord.Altitude = Row.GeoOriginAlt;

	const FVector WorldPos = UCoordinateConversionLibrary::GeoToUnreal(this, GeoCoord);
	const FRotator WorldRot = UCoordinateConversionLibrary::GeoOrientationToUnreal(
		this, GeoCoord, static_cast<float>(Row.GeoHeadingDeg));

	SetActorLocationAndRotation(WorldPos, WorldRot);

	UE_LOG(LogTurboTwinSurface, Log,
		TEXT("[Surface %llu] '%s' placed at lon=%.6f lat=%.6f alt=%.2f heading=%.1f (order %d, ground=%s) -> %s"),
		SurfaceId, *Row.Name, Row.GeoOriginLon, Row.GeoOriginLat, Row.GeoOriginAlt,
		Row.GeoHeadingDeg, LayerOrder, bIsGround ? TEXT("yes") : TEXT("no"), *WorldPos.ToString());

	// A surface places from its row and NEVER terrain-snaps (a ground surface
	// snapping to the ground is circular — it IS the ground). So unlike a twin,
	// whose OnLocationAppliedFromMetadata snap quietly hides a bad altitude,
	// a bad georeference here is fully visible as floating or buried geometry.
	// Say so at load rather than letting someone find it in the viewport.
	if (FMath::IsNearlyZero(Row.GeoOriginLon) && FMath::IsNearlyZero(Row.GeoOriginLat))
	{
		UE_LOG(LogTurboTwinSurface, Warning,
			TEXT("[Surface %llu] '%s' (%s) has a NULL georeference (lon=0, lat=0). Its asset most likely has no "
			     "rendition georeference, so whatever created this row had no coordinates to copy. It will render "
			     "in the wrong place. Set the rendition georeference, or remove the surface row."),
			SurfaceId, *Row.Name, *AssetRef);
	}
	else if (FMath::IsNearlyZero(Row.GeoOriginAlt))
	{
		UE_LOG(LogTurboTwinSurface, Warning,
			TEXT("[Surface %llu] '%s' has lon/lat but altitude 0 — if this site is not at sea level the surface "
			     "will float or sink by the site elevation. promote_twin_to_surface defaults altitude to 0 when "
			     "the twin has no twin_position row."),
			SurfaceId, *Row.Name);
	}

	UTurboTwinAssetMountSubsystem* MountSubsystem = GetMountSubsystem();
	if (!MountSubsystem)
	{
		UE_LOG(LogTurboTwinSurface, Error,
			TEXT("[Surface %llu] AssetMountSubsystem unavailable — cannot load geometry for %s."),
			SurfaceId, *AssetRef);
		MarkGeometrySettled();
		return;
	}

	// Download affordance: the same bounds-fill box + "NN%" readout twins get,
	// so a multi-GB terrain is visible WHILE it downloads instead of appearing
	// out of nowhere minutes in. Bounds are the rendition's own AABB scaled by
	// its correction (offset/rotation land on the mesh, as in
	// ApplyRenditionCorrection — the box only needs the size). No bounds row →
	// no box; the download still runs.
	FVector BoundsMin, BoundsMax;
	if (MountSubsystem->TryGetBounds(AssetId, BoundsMin, BoundsMax, Format))
	{
		FTransform Correction = FTransform::Identity;
		MountSubsystem->TryGetRenditionCorrection(AssetId, Format, Correction);
		const FVector Scale = Correction.GetScale3D();
		BoundsMin *= Scale;
		BoundsMax *= Scale;
		DownloadBox = NewObject<UDownloadBoundsBoxComponent>(this);
		DownloadBox->RegisterComponent();
		// Neutral tint: surfaces have no DTMI to derive a model color from.
		// Footprint only: mark the area on the ground, no site-sized volume.
		DownloadBox->Show(BoundsMin, BoundsMax, AssetId, FLinearColor(0.2f, 0.8f, 1.0f, 1.0f), /*bInFootprintOnly=*/true);
	}
	else
	{
		UE_LOG(LogTurboTwinSurface, Verbose,
			TEXT("[Surface %llu] no bounds for asset_id=%lld — downloading without a bounds box."),
			SurfaceId, AssetId);
	}

	// A 3D Tiles rendition streams: nothing is mounted and no file lands on disk. The
	// tileset is this surface's geometry from its first loaded view on, so until then
	// HasGeometry() is false and a ground surface holds the twins' visual-load gate.
	if (TurboTwinTileset::IsFormat(Format))
	{
		FTransform TilesetCorrection = FTransform::Identity;
		MountSubsystem->TryGetRenditionCorrection(AssetId, Format, TilesetCorrection);

		TurboTwinTileset::FRequest Request;
		Request.AssetId = AssetId;
		Request.AttachParent = this;
		Request.RelativeTransform = TilesetCorrection;
		Request.bGround = bIsGround;

		// Load can run the callback before it returns; it then returns null, so the
		// assignment below never keeps a load that has already ended.
		// A visibility change while the load waits for its first view (at most 10 s)
		// reaches the tileset only at the handover: a surface hidden in the wait shows tiles, and a
		// ground still blocks the terrain channel; a surface shown again in the wait stays empty.
		// ApplyVisibility sets both right at the handover. Upgrade: pass each visibility change to
		// the load.
		TilesetLoad = TurboTwinTileset::Load(Request,
			[WeakThis = TWeakObjectPtr<ASurfaceActor>(this)](AActor* Tileset, const FString& Error)
			{
				ASurfaceActor* Self = WeakThis.Get();
				if (!Self)
				{
					return;
				}
				Self->TilesetLoad.Reset();
				if (!Tileset)
				{
					// The Warning and the settle of a failed mount: a terrain that
					// failed must not hold the visual-load gate shut.
					Self->HandleMountReady(false, Error);
					return;
				}
				// The tileset carries its own collision policy from its spawn, and its tiles
				// come and go, so there are no components to set the terrain policy on here.
				Self->FinishGeometry(Tileset, false);
				UE_LOG(LogTurboTwinSurface, Log,
					TEXT("[Surface %llu] geometry attached: a streamed tileset (asset_id=%lld)."),
					Self->SurfaceId, Self->AssetId);
			});
		return;
	}

	// RequestMount dedupes by asset_id, so two surfaces sharing one asset (or a
	// surface sharing an asset with a twin) mount the pak exactly once.
	FOnAssetMountReady Callback;
	Callback.BindUObject(this, &ASurfaceActor::HandleMountReady);
	if (TurboTwinPointCloud::IsFileFormat(Format))
	{
		MountSubsystem->RequestPointCloud(AssetId, Format, Callback);
	}
	else if (UTurboTwinAssetMountSubsystem::IsUsdFormat(Format))
	{
		MountSubsystem->RequestUsdMeshes(AssetId, Format, Callback);
	}
	else if (TurboTwinGltf::IsFormat(Format))
	{
		// Combined: ground and other surfaces have no use for per-node parts, and are the largest meshes.
		MountSubsystem->RequestGltfMesh(AssetId, Format, Callback, /*bCombined=*/true);
	}
	else
	{
		MountSubsystem->RequestMount(AssetId, Callback);
	}
}

void ASurfaceActor::MarkGeometrySettled()
{
	bGeometrySettled = true;
	if (DownloadBox)
	{
		DownloadBox->Hide();
	}
}

void ASurfaceActor::HandleMountReady(bool bSuccess, const FString& Error)
{
	if (!bSuccess)
	{
		UE_LOG(LogTurboTwinSurface, Warning,
			TEXT("[Surface %llu] %s load failed for %s (asset_id=%lld): %s. Trying the next loadable format, if any."),
			SurfaceId, *Format, *AssetRef, AssetId, *Error);
		MarkGeometrySettled();
		if (UTurboTwinSurfaceSubsystem* Surfaces = GetWorld() ? GetWorld()->GetSubsystem<UTurboTwinSurfaceSubsystem>() : nullptr)
		{
			Surfaces->HandleSurfaceLoadFailed(AssetId, Format);
		}
		return;
	}

	// A decoded point cloud or an opened USD stage: geometry is ready.
	const bool bPointCloud = TurboTwinPointCloud::IsFileFormat(Format);
	if (bPointCloud || UTurboTwinAssetMountSubsystem::IsUsdFormat(Format))
	{
		UTurboTwinAssetMountSubsystem* MountSubsystem = GetMountSubsystem();
		FUSDMeshData MeshData;
		if (MountSubsystem && (bPointCloud ? MountSubsystem->GetLoadedPointCloud(AssetId, MeshData) : MountSubsystem->GetLoadedUsdMeshes(AssetId, Format, MeshData)))
		{
			AttachGeometry(MeshData);
		}
		else
		{
			MarkGeometrySettled();
		}
		return;
	}
	if (TurboTwinGltf::IsFormat(Format))
	{
		// The imported glb/gltf: the same attach as a pak, so the rendition correction and
		// the terrain collision apply. Interchange's default collision at runtime is complex
		// as simple with CPU access, so twins clamp to a glb ground surface.
		UTurboTwinAssetMountSubsystem* MountSubsystem = GetMountSubsystem();
		FUSDMeshData MeshData;
		if (MountSubsystem && MountSubsystem->GetLoadedGltfMesh(AssetId, Format, MeshData, /*bCombined=*/true))
		{
			AttachGeometry(MeshData);
		}
		else
		{
			MarkGeometrySettled();
		}
		return;
	}
	LoadCookedMesh();
}

void ASurfaceActor::LoadCookedMesh()
{
#if WITH_USD_SUPPORT
	UTurboTwinAssetMountSubsystem* MountSubsystem = GetMountSubsystem();
	FString RootPath;
	if (!MountSubsystem || !MountSubsystem->GetMountedPakRootPath(AssetId, RootPath))
	{
		UE_LOG(LogTurboTwinSurface, Warning,
			TEXT("[Surface %llu] pak mounted but its UFS root is unknown (asset_id=%lld) — no geometry."),
			SurfaceId, AssetId);
		MarkGeometrySettled();
		return;
	}

	UCookedMeshCache* Cache = GEngine ? GEngine->GetEngineSubsystem<UCookedMeshCache>() : nullptr;
	if (!Cache)
	{
		UE_LOG(LogTurboTwinSurface, Error,
			TEXT("[Surface %llu] CookedMeshCache subsystem unavailable."), SurfaceId);
		MarkGeometrySettled();
		return;
	}

	// The registered UFS root already points at <Models>/<stem>/<stem>/ with a
	// trailing slash; the CookedManifest sits directly under it. Same object
	// naming the twin path resolves.
	const FString ManifestObjPath = (RootPath / TEXT("CookedManifest")) + TEXT(".CookedManifest");

	TWeakObjectPtr<ASurfaceActor> WeakThis(this);
	Cache->BeginLoadManifest(ManifestObjPath,
		FOnCookedManifestLoaded::CreateLambda([WeakThis](bool bOk, const FUSDMeshData& MeshData)
		{
			ASurfaceActor* Self = WeakThis.Get();
			if (!Self)
			{
				return; // reconciled away mid-load
			}
			if (!bOk || !MeshData.bIsValid || (MeshData.MeshEntries.Num() == 0 && MeshData.PointClouds.Num() == 0))
			{
				UE_LOG(LogTurboTwinSurface, Warning,
					TEXT("[Surface %llu] cooked manifest load failed or empty (asset_id=%lld) — re-cook required."),
					Self->SurfaceId, Self->AssetId);
				Self->MarkGeometrySettled();
				if (UTurboTwinAssetMountSubsystem* Mount = Self->GetMountSubsystem())
				{
					Mount->NoteLoadFailed(Self->AssetId, Self->Format); // a missing manifest is permanent
				}
				if (UTurboTwinSurfaceSubsystem* Surfaces = Self->GetWorld() ? Self->GetWorld()->GetSubsystem<UTurboTwinSurfaceSubsystem>() : nullptr)
				{
					Surfaces->HandleSurfaceLoadFailed(Self->AssetId, Self->Format);
				}
				return;
			}
			Self->AttachGeometry(MeshData);
		}));
#else
	UE_LOG(LogTurboTwinSurface, Warning,
		TEXT("[Surface %llu] built without USD support — cooked pak surfaces cannot render."), SurfaceId);
	MarkGeometrySettled();
#endif
}

void ASurfaceActor::AttachGeometry(const FUSDMeshData& MeshData)
{
	if (MeshActor)
	{
		MarkGeometrySettled();
		return; // a re-entrant load beat us here
	}

	ATwinAssetActor* Instance = ATwinAssetActor::SpawnInstance(this, MeshData, GetActorTransform());
	if (!Instance)
	{
		UE_LOG(LogTurboTwinSurface, Error,
			TEXT("[Surface %llu] SpawnInstance failed (asset_id=%lld)."), SurfaceId, AssetId);
		MarkGeometrySettled();
		return;
	}
	TurboTwinPointCloud::AddComponents(*Instance, MeshData);

	Instance->AttachToActor(this, FAttachmentTransformRules::SnapToTargetNotIncludingScale);

	FinishGeometry(Instance, true);

	UE_LOG(LogTurboTwinSurface, Log,
		TEXT("[Surface %llu] geometry attached: %d mesh entries, %d point clouds."),
		SurfaceId, MeshData.MeshEntries.Num(), MeshData.PointClouds.Num());

	// A cloud has no collision until BuildCollision runs, which needs an actor in the
	// world as its outer, or a pak cooked with it. Until then this ground only draws, with the warning below.
	if (bIsGround && MeshData.PointClouds.Num() > 0 && MeshData.MeshEntries.Num() == 0)
	{
		UE_LOG(LogTurboTwinSurface, Warning,
			TEXT("[Surface %llu] ground surface '%s' is a point cloud with no collision: twins will not clamp to it and walk mode falls through."),
			SurfaceId, *AssetRef);
	}
}

void ASurfaceActor::FinishGeometry(AActor* Geometry, bool bWalkCollision)
{
	MeshActor = Geometry;
	MarkGeometrySettled();
	ApplyRenditionCorrection();
	if (bWalkCollision)
	{
		ApplyTerrainCollision(Geometry);
	}
	// The mesh can land after a hide (the pak download outlives a quick
	// toggle), so re-apply rather than assuming it spawns visible.
	ApplyVisibility();

	// Only now is there geometry to fill a clipping surface's hole in the
	// Cesium terrain, ground or not.
	if (UTurboTwinSurfaceSubsystem* Surfaces = GetWorld() ? GetWorld()->GetSubsystem<UTurboTwinSurfaceSubsystem>() : nullptr)
	{
		Surfaces->ReconcileTerrainClip();
	}

	// The terrain pak streams in at runtime, so twin models routinely load
	// (and one-shot clamp against nothing) before this ground exists.
	if (bIsGround && bSurfaceVisible)
	{
		NotifyGroundTerrainReady();
	}
}

void ASurfaceActor::ApplyRenditionCorrection()
{
	if (!MeshActor)
	{
		return; // geometry still loading; the load path calls this when it lands
	}

	// The FULL correction transform, not just its scale: correction_* is a
	// per-RENDITION units/pivot fix-up for that asset's geometry, so its offset
	// and rotation matter exactly as much as its scale. The bevy client applies
	// the whole transform to surfaces too (`corrections.correction_for` -> the
	// scene child's local transform); taking scale only would render a
	// pivot-corrected asset misaligned in Unreal while it is correct on the web.
	//
	// It rides the MESH, never the anchor — the anchor keeps meaning exactly one
	// thing, the georeference.
	FTransform Correction = FTransform::Identity;
	if (UTurboTwinAssetMountSubsystem* Mount = GetMountSubsystem())
	{
		Mount->TryGetRenditionCorrection(AssetId, Format, Correction);
	}
	MeshActor->SetActorRelativeTransform(Correction);

	UE_LOG(LogTurboTwinSurface, Verbose,
		TEXT("[Surface %llu] correction applied: %s"), SurfaceId, *Correction.ToString());
}

void ASurfaceActor::ApplyTerrainCollision(AActor* InMeshActor) const
{
	const UTurboTwinSettings* Settings = GetDefault<UTurboTwinSettings>();
	if (!InMeshActor || !Settings || Settings->TerrainTraceChannel == ECC_MAX)
	{
		return;
	}

	const ECollisionChannel Channel = Settings->TerrainTraceChannel;
	// Ground surfaces ARE the terrain twins clamp to (ClampToTerrain sweeps this
	// channel). A non-ground surface — a georeferenced building, a conveyor —
	// must not become something trucks ride on, so it explicitly ignores it.
	const ECollisionResponse Response = bIsGround ? ECR_Block : ECR_Ignore;

	TArray<UPrimitiveComponent*> Primitives;
	InMeshActor->GetComponents<UPrimitiveComponent>(Primitives);
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		if (!Primitive)
		{
			continue;
		}

		// Ground is forced onto the TurboTwinTerrain profile; non-ground surfaces keep the
		// spawn default (query-only, solid to the walker like any twin model).
		if (bIsGround)
		{
			ApplyGroundCollisionSettings(Primitive);
		}

		// Terrain channel is app policy either way, applied last so it wins over the asset.
		Primitive->SetCollisionResponseToChannel(Channel, Response);
	}
}

UTurboTwinAssetMountSubsystem* ASurfaceActor::GetMountSubsystem() const
{
	const UWorld* World = GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>() : nullptr;
}

void ASurfaceActor::NotifyGroundTerrainReady() const
{
	if (UWorld* World = GetWorld())
	{
		if (UTurboTwinSurfaceSubsystem* Surfaces = World->GetSubsystem<UTurboTwinSurfaceSubsystem>())
		{
			Surfaces->NotifyGroundTerrainReady(SurfaceId);
		}
	}
}
