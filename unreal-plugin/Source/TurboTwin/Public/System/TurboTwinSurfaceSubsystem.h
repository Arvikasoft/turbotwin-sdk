// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/EngineTypes.h" // FTimerHandle
#include "ModuleBindings/Types/TTcProjectSurfaceType.g.h"
#include "ModuleBindings/Types/TTcProjectSurfaceClientStateType.g.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/TTaSpacetimeDBClient.g.h"
#include "TurboTwinSurfaceSubsystem.generated.h"

class ASurfaceActor;
class UTTcDbConnection;
class UTTaDbConnection;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnProjectSurfacesChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnGroundTerrainReady);

/**
 * @brief Renders `core.project_surface` — the project's ordered stack of
 *        georeferenced geometry that no twin places.
 *
 * A dumb adapter, mirroring the bevy client's `reconcile_surfaces`: for each
 * visible row, spawn / despawn / re-spec. No policy lives here — layer order,
 * enabled, clipping and footprint are all row data.
 *
 * # Subscription
 *
 * `project_surface` rides its OWN SubscriptionBuilder, exactly like the
 * webclient's `useOptionalSubscription(SURFACE_QUERIES)` and this codebase's
 * own `rendition_preference` precedent in UTurboTwinAssetMountSubsystem. An org
 * core module deployed before project surfaces has no such table, and a
 * rejected query fails its WHOLE subscription set — isolating it means a
 * lagging module loses surfaces and nothing else. It is deliberately NOT part
 * of the pre-batch join that gates session-ready: surfaces must never delay or
 * fail bring-up.
 *
 * # Local visibility (the Unreal client's own view)
 *
 * `row.Enabled` is shared project state — a webclient user toggling a layer
 * writes it for everyone, in every renderer. That is right for scene
 * composition ("this survey is part of the project") and wrong for a viewer
 * preference ("hide the pit shell while I look at the floor").
 *
 * So the row is the DEFAULT and this client keeps a local override on top.
 * Between the two sits the project's Unreal-specific default: a
 * `project_surface_client_state` row with client_type "unreal", set by a writer
 * in the webclient's Layers → Defaults dialog (Unreal often has its own terrain,
 * so it needs different defaults from the web viewer):
 * IsVisible() = override ?? unreal default ?? row.Enabled. Touch nothing and
 * Unreal shows what the admin chose for it, including newly added surfaces.
 * Flip an override and only this client changes — no reducer call, nobody
 * else's scene moves. Session-scoped by design; a restart returns to the
 * defaults. The web viewer applies the same rule with "web".
 */
UCLASS()
class TURBOTWIN_API UTurboTwinSurfaceSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/**
	 * Self-start when the session is already up. OnSessionReady fires once per
	 * session, so a world that begins play after it (the startup-map travel, any
	 * later travel) would otherwise never subscribe and the visual-load queue's
	 * terrain gate in that world would never open. Here rather than in
	 * Initialize because Reconcile spawns surface actors, and deferred one tick
	 * so the new world's geo-ref (run after BeginPlay) is in place first.
	 */
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/**
	 * Visible rows, ascending by (layer_order, surface_id).
	 *
	 * Clipping by layer needs this order, so it lives here rather than being
	 * re-derived per consumer; nothing in the plugin reads it for clipping yet.
	 * Ties break by surface_id,
	 * matching bevy's `SceneSurfaces::ordered` and the webclient's sort.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Surfaces")
	TArray<FTTcProjectSurfaceType> Ordered() const;

	/** Every subscribed row, visible or not — what a layers panel lists. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Surfaces")
	TArray<FTTcProjectSurfaceType> AllRows() const;

	/** Is this row rendered right now: local override, else the project's
	 *  "unreal" default (`project_surface_client_state`), else the row's Enabled. */
	bool IsVisible(const FTTcProjectSurfaceType& Row) const;

	/** False when this build can load none of this asset's renditions (glb-only,
	 *  a 3dtiles rendition without Cesium for Unreal, or nothing synced yet) —
	 *  the row exists but cannot be
	 *  shown, which a layers panel needs in order to disable its toggle
	 *  instead of offering one that silently does nothing.
	 *
	 *  A surface that is already spawned stays renderable regardless: format
	 *  resolution reads the live rendition cache, which empties while the asset
	 *  module is down or re-subscribing, and a toggle that greys out under a
	 *  surface the user can still see is just wrong. */
	bool CanRender(const FTTcProjectSurfaceType& Row) const;

	/** Show/hide a surface in THIS client only. No reducer call, no DB write. */
	void SetLocalVisible(uint64 SurfaceId, bool bVisible);

	/** Drop the local override so the defaults apply again. */
	void ClearLocalOverride(uint64 SurfaceId);

	/** True when this surface has a local override differing from the row. */
	bool HasLocalOverride(uint64 SurfaceId) const { return LocalVisibility.Contains(SurfaceId); }

	/**
	 * Tag a level-placed actor with this and it hides and shows with the terrain.
	 *
	 * For scenery that only makes sense while the ground it sits on is there: a
	 * PCG scatter volume, foliage, hand-placed props. Scattered vegetation has its
	 * positions baked at generation time, so with the pit hidden it hangs in mid
	 * air over the basemap — which is the whole reason this exists.
	 *
	 * Opt-in by design: an untagged actor is never touched, so nothing in a host
	 * game mode's level can be surprised by this. Deliberately typed to AActor and
	 * matched by tag rather than to APCGVolume — TurboTwin must not take a PCG
	 * module dependency (PCG is not enabled in every project that builds this
	 * plugin), and the same mechanism then covers anything else worth linking.
	 */
	static const FName TerrainDecorationTag;

	/** Fires after any row change or local-visibility flip has been applied. */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Surfaces")
	FOnProjectSurfacesChanged OnSurfacesChanged;

	/**
	 * A ground surface just became traceable on TerrainTraceChannel — its
	 * pak-streamed geometry landed, or it was re-shown (collision re-enabled).
	 *
	 * Terrain paks load at runtime, so twin models routinely finish loading
	 * BEFORE the ground exists and their one-shot post-load clamp traces
	 * nothing. This subsystem re-clamps every ATwinActor itself (next tick,
	 * coalesced); the delegate is for consumer projects that do their own
	 * snapping (ManagesOwnTerrainSnap) and need the same "ground arrived" cue.
	 */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Surfaces")
	FOnGroundTerrainReady OnGroundTerrainReady;

	/** Called by ASurfaceActor when its ground geometry lands or is re-shown. */
	void NotifyGroundTerrainReady(uint64 SurfaceId);

	/** Called by ASurfaceActor when its rendition fails to load: reconciles next tick, so after a
	 *  permanent failure (noted by the mount subsystem or the actor) the surface respawns on the
	 *  next loadable format, if any. */
	void HandleSurfaceLoadFailed(int64 InAssetId, const FString& InFormat);

	/** @brief The last load of the surface asset @p AssetId failed and no surface actor has been
	 *  spawned for it since. A layers row shows it, so a failure does not read as a slow install.
	 *  Cleared when the surface respawns (on the next format, or on a new version). */
	bool HasLoadFailed(int64 AssetId) const { return FailedAssetLoads.Contains(AssetId); }

	/**
	 * Cut the world's Cesium terrain to the footprints of the surfaces that fill a
	 * hole right now: visible here, ClipsGround with a footprint, geometry loaded.
	 * One Cesium polygon per footprint, so two terrains side by side get two holes,
	 * and a toggle or a footprint edit in the webclient moves the cut live.
	 *
	 * Loaded, not just visible — never cut a hole that nothing fills (the bevy client
	 * learned this in twin mode): while a pak downloads the Cesium ground stays.
	 *
	 * Runs on every reconcile and when a surface's geometry lands (ASurfaceActor),
	 * but re-applies only when that set changes: each apply rebuilds the clip
	 * raster. Owns the level's clipping overlay from this world's first snapshot on,
	 * so a hand-placed level polygon cuts only until then (and in the editor).
	 */
	void ReconcileTerrainClip();

	/**
	 * Exterior rings of a footprint (GeoJSON Polygon or MultiPolygon, WGS84), as
	 * X = longitude, Y = latitude, closing point dropped. Holes are ignored — a
	 * Cesium polygon is one ring. Rings under 3 points are skipped.
	 *
	 * @return False when nothing usable was appended (bad JSON, other type, no ring).
	 */
	static bool ParseFootprintRings(const FString& GeoJson, TArray<TArray<FVector2D>>& OutRings);

	/**
	 * Has every visible, UE-renderable ground surface reached a terminal load
	 * state (geometry attached OR failed for good)? The visual-load queue's
	 * terrain gate: twin models wait on this so the ground appears before the
	 * things standing on it.
	 *
	 * Deterministically true — never a deadlock — when surfaces cannot happen at
	 * all: the bSpawnProjectSurfaces kill switch is off, or the project_surface
	 * subscription errored (core module predates project surfaces). False while
	 * the core connection is absent or the subscription hasn't applied yet:
	 * "no rows" only means "no terrain" after the snapshot landed, and nothing
	 * can enqueue without core either, so waiting starves no one.
	 * Callers should only consult this once the asset tables have applied, or a
	 * ground row whose renditions haven't synced reads as unrenderable and gets
	 * skipped.
	 */
	bool AreGroundSurfacesSettled() const;

	/**
	 * Ground surface counts for the load bar's Surfaces stage. @p OutTotal is
	 * the visible, UE-renderable ground rows (the set AreGroundSurfacesSettled
	 * waits on); @p OutSettled is those whose actor reached a terminal load
	 * state (ASurfaceActor::IsGeometrySettled: geometry attached or failed for
	 * good). Both 0 when the bSpawnProjectSurfaces kill switch is off or no
	 * rows are cached. Unlike AreGroundSurfacesSettled this cannot tell "no
	 * rows" from "not subscribed yet", so read it next to the load queue's gate.
	 */
	void GetGroundSurfaceCounts(int32& OutSettled, int32& OutTotal) const;

	/**
	 * Download bytes of the ground surfaces GetGroundSurfaceCounts counts (visible,
	 * UE-renderable ground rows), for the bootstrap menu's ground surface bar.
	 *
	 * @param OutBytesDone  Bytes on this machine: the full size for a surface whose
	 *                      actor is settled or whose pak is in the download cache,
	 *                      else size times the running download's progress.
	 * @param OutBytesTotal Sum of the rows' current pak sizes; rows with no known
	 *                      size are left out of both. Both 0 when the kill switch
	 *                      is off or nothing is known yet.
	 */
	void GetGroundSurfaceDownload(int64& OutBytesDone, int64& OutBytesTotal) const;

private:
	UFUNCTION()
	void HandleSessionReady(const FString& ConnectionName);

	// By value, not const-ref: FTTcOnSubscriptionApplied / FTTcOnSubscriptionError
	// are DECLARE_DYNAMIC_DELEGATE_OneParam with a by-value context, and
	// BindDynamic type-checks the member pointer at compile time. (The
	// name-based BindUFunction used elsewhere in this codebase accepts a
	// const-ref handler and fails silently at runtime instead.)
	UFUNCTION()
	void HandleSurfaceSubApplied(FTTcSubscriptionEventContext Context);

	UFUNCTION()
	void HandleSurfaceSubError(FTTcErrorContext Context);

	UFUNCTION()
	void HandleSurfaceRowChanged(const FTTcEventContext& Context, const FTTcProjectSurfaceType& Row);

	UFUNCTION()
	void HandleSurfaceRowUpdated(const FTTcEventContext& Context, const FTTcProjectSurfaceType& OldRow, const FTTcProjectSurfaceType& NewRow);

	UFUNCTION()
	void HandleClientStateSubApplied(FTTcSubscriptionEventContext Context);

	UFUNCTION()
	void HandleClientStateSubError(FTTcErrorContext Context);

	/** A per-client default changed (any kind — IsVisible filters to "unreal"). */
	UFUNCTION()
	void HandleClientStateRowChanged(const FTTcEventContext& Context, const FTTcProjectSurfaceClientStateType& Row);

	UFUNCTION()
	void HandleClientStateRowUpdated(const FTTcEventContext& Context, const FTTcProjectSurfaceClientStateType& OldRow, const FTTcProjectSurfaceClientStateType& NewRow);

	/**
	 * A surface's geometry lives in the ASSET module — a different connection,
	 * whose `my_asset_rendition` subscription applies independently of (and
	 * routinely later than) the core `project_surface` one. Without these hooks
	 * a surface row evaluated before its renditions are visible is skipped
	 * FOREVER, because nothing ever asks again. Bevy has the same edge and
	 * handles it by re-running reconcile on `corrections.is_changed()`.
	 */
	UFUNCTION()
	void HandleAssetModuleConnected(UTTaDbConnection* Connection, FSpacetimeDBIdentity Identity);

	UFUNCTION()
	void HandleRenditionRowChanged(const FTTaEventContext& Context, const FTTaAssetRenditionType& Row);

	UFUNCTION()
	void HandleRenditionRowUpdated(const FTTaEventContext& Context, const FTTaAssetRenditionType& OldRow, const FTTaAssetRenditionType& NewRow);

	/** The format priority (rendition_preference "unreal") is a Reconcile input
	 *  that arrives on its own subscription, often after the rendition rows. A
	 *  surface resolved against the compiled default and never re-resolved
	 *  leaves AreGroundSurfacesSettled (which re-resolves every poll) waiting on
	 *  an actor Reconcile never spawned: the visual-load gate never opens. */
	UFUNCTION()
	void HandleRenditionPreferenceChanged(const FTTaEventContext& Context, const FTTaRenditionPreferenceType& Row);

	UFUNCTION()
	void HandleRenditionPreferenceUpdated(const FTTaEventContext& Context, const FTTaRenditionPreferenceType& OldRow, const FTTaRenditionPreferenceType& NewRow);

	/** An alignment edit changed a rendition's correction — push it onto any
	 *  spawned surface using that asset, live. Native (non-dynamic) delegate,
	 *  so this is a plain member, not a UFUNCTION. */
	void HandleRenditionCorrectionChanged(int64 InAssetId, const FString& InFormat);

	void SubscribeSurfaceTable();
	void BindTableDelegates();
	void BindRenditionDelegates();

	/** Handle for the OnRenditionCorrectionChanged binding, so Deinitialize can
	 *  drop it — the mount subsystem outlives this world subsystem. */
	FDelegateHandle CorrectionChangedHandle;

	/** Why this asset resolved no loadable format — names the actual cause
	 *  (renditions not visible yet / no published version / not in priority)
	 *  instead of one catch-all "cannot load". */
	FString DescribeUnloadable(uint64 AssetId) const;

	/** Spawn / despawn / re-spec actors to match the visible rows. */
	void Reconcile();

	/**
	 * Show/hide everything tagged TerrainDecorationTag to match the ground.
	 *
	 * Aggregate, not per-surface: decoration follows whether ANY ground surface is
	 * visible, because nothing in the row data says which surface a level-placed
	 * volume belongs to. Right for one terrain and one scatter volume, which is
	 * the shape that exists.
	 * A level with a second terrain would need per-surface matching (volume
	 * bounds against each surface's own footprint).
	 */
	void ReconcileTerrainDecoration();

	/** Destroy every spawned surface (kill switch, teardown, connection loss). */
	void DestroyAllSurfaces();

	/** Re-run the one-shot terrain clamp on every twin (each self-gates on the
	 *  per-mode clamp settings). Runs one tick after NotifyGroundTerrainReady so
	 *  freshly spawned ground collision is queryable, coalescing bursts. */
	void ReclampTwinsToTerrain();

	/** Pending next-tick reclamp, so a burst of mesh-landed events runs it once. */
	bool bReclampScheduled = false;

	/** The clip set last handed to Cesium (surface ids + footprints); unset until
	 *  this world first took over the clipping overlay. */
	TOptional<FString> AppliedClipKey;

	/** project_surface subscription outcome (see AreGroundSurfacesSettled). */
	bool bSurfaceSubApplied = false;
	bool bSurfaceSubErrored = false;

	/**
	 * The re-spawn key: identity + georeference only.
	 *
	 * Deliberately excludes the rendition correction. Bevy learned this the
	 * hard way — `asset_rendition` lands on its own subscription, routinely
	 * AFTER the row, so a correction in the spec re-attached and re-streamed
	 * the entire terrain. Identity changes respawn; corrections do not.
	 */
	static FString MakeSpec(const FTTcProjectSurfaceType& Row, const FString& Format);

	/** First format in the asset's `rendition_preference("unreal")` priority
	 *  that this asset actually has a usable rendition for. Empty = this build
	 *  can load none of them (glb-only, or a 3dtiles rendition without Cesium
	 *  for Unreal), so the row is skipped. */
	FString ResolveFormat(const FTTcProjectSurfaceType& Row) const;

	struct FSpawnedSurface
	{
		TWeakObjectPtr<ASurfaceActor> Actor;
		FString Spec;
	};

	TMap<uint64, FSpawnedSurface> Spawned;

	/** Surface assets whose last load failed. See HasLoadFailed. */
	TSet<int64> FailedAssetLoads;

	/** Per-client show/hide, layered over row.Enabled. Session-scoped. */
	TMap<uint64, bool> LocalVisibility;

	/** Rebind per connection object — after a reconnect the old UTTcDbConnection
	 *  and its delegates are gone, so a once-only flag stops live updates dead. */
	TWeakObjectPtr<UTTcDbConnection> BoundConnection;

	/** The connection project_surface is subscribed on, so a second
	 *  HandleSessionReady on the same connection (world-start catch-up, or a
	 *  Degraded to Ready recovery re-firing OnSessionReady) does not stack a
	 *  duplicate subscription. A reconnect brings a new connection object. */
	TWeakObjectPtr<UTTcDbConnection> SubscribedConnection;

	/** This instance's project_surface subscription (the connection holds it).
	 *  Deinitialize unsubscribes it, so the next world's instance on the same
	 *  connection subscribes afresh and gets its own OnApplied. */
	TWeakObjectPtr<UTTcSubscriptionHandle> SurfaceSubHandle;

	/** The per-client defaults subscription — its own builder, so a core module
	 *  that predates the table fails only this one and surfaces follow Enabled. */
	TWeakObjectPtr<UTTcSubscriptionHandle> ClientStateSubHandle;

	/** Looping re-check while a startup-map travel is pending (rows subscribed and
	 *  counted, nothing spawned); reconciles if that travel is abandoned and this
	 *  world stays. */
	FTimerHandle StartupMapHoldTimer;

	/** Reconcile logged its "travel pending, not spawning" line for the current hold. */
	bool bTravelHoldLogged = false;

	/** Same rebind rule for the asset-module connection. */
	TWeakObjectPtr<UTTaDbConnection> BoundAssetConnection;

	/** Assets we have already warned about being unloadable, so the log does not
	 *  repeat the same skip on every reconcile. */
	TSet<uint64> WarnedUnloadable;
};
