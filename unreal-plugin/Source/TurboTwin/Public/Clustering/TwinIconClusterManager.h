// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "Containers/Ticker.h"
#include "Clustering/TwinIconClusterTypes.h"
#include "UI/Markers/MarkerDisplayState.h"
#include "TwinIconClusterManager.generated.h"

DECLARE_MULTICAST_DELEGATE(FOnClustersRecomputed);

class AMarkerActor;
class UTurboTwinSubsystem;
class UClusterExpandedGridWidget;
class UClusterSpiderfyLinesWidget;
class UDefaultIconWidget;
class IInputProcessor;
struct FPointerEvent;

/** Result of an occlusion evaluation for a single twin marker. */
enum class EMarkerOcclusion : uint8
{
	Visible,    // Definitively on-screen / unoccluded.
	Occluded,   // Definitively behind geometry.
	Undecided   // Could not evaluate this tick (line-trace budget exhausted); keep prior state.
};

/**
 * Manages screen-space clustering of twin icons to prevent visual overlap.
 *
 * Detects when twin icons overlap on screen (due to camera distance/angle),
 * merges them into cluster indicators showing twin count.
 *
 * On click-expand: small clusters (≤ N) use spiderfy fan-out with connecting lines,
 * large clusters (> N) show a filterable grid popup.
 * Clicking a grid item fires the native TwinIconClicked/TwinIconRightClicked path.
 *
 * Its input is every AMarkerActor registered through RegisterMarker: UTurboTwinSubsystem
 * registers each twin from its twin registry, and other markers (globe project pins)
 * register themselves.
 *
 * Owned by UTurboTwinSubsystem: created by UTurboTwinSubsystem::EnsureClusterManager (the
 * bootstrap map, or session ready, whichever comes first), shut down on session end and
 * world cleanup.
 */
UCLASS()
class TURBOTWIN_API UTwinIconClusterManager : public UObject
{
	GENERATED_BODY()

public:
	/** Initialize the cluster manager. Call after twins are spawned. */
	void Initialize(UTurboTwinSubsystem* InOwnerSubsystem);

	/** Shutdown and clean up all cluster state. Registered markers are kept, so a
	 *  re-Initialize (reconnect, PIE restart) picks the surviving ones up again. */
	void Shutdown();

	/** True between Initialize and Shutdown (the update timer is running). */
	bool IsInitialized() const { return OwnerSubsystem != nullptr; }

	/**
	 * A mouse press anywhere (fed by the manager's input preprocessor, before any widget).
	 * A left press where the last representative click landed, moments ago, is the second
	 * click of a double click on that badge: collapse the cluster and fly to frame every
	 * member. Returns true to consume it, so it does not also select the fanned-out member
	 * or grid row under the cursor.
	 */
	bool HandleSecondClick(const FPointerEvent& MouseEvent);

	/** Swallows the release of a press HandleSecondClick took, so nothing under the
	 *  cursor sees half a click. */
	bool ConsumeSecondClickRelease(const FPointerEvent& MouseEvent);

	/** Mark clusters as dirty (e.g., twin added/deleted). Forces recompute on next tick. */
	void MarkDirty();

	/**
	 * @brief Add a marker to the clustering input. Idempotent.
	 *
	 * Only markers in the manager's world are clustered, so registering an actor of another
	 * world is harmless. The manager holds a weak reference: a destroyed marker drops out.
	 * @param Marker The marker to cluster.
	 */
	void RegisterMarker(AMarkerActor* Marker);

	/**
	 * @brief Remove a marker from the clustering input.
	 *
	 * Its icon is left as it is. A marker that was clustered away is shown once more by the
	 * next split unless it is actor-hidden, so hide or destroy a marker that must disappear.
	 * @param Marker The marker to stop clustering.
	 */
	void UnregisterMarker(AMarkerActor* Marker);

	//~ Begin Marker Display Controls (user-driven)

	/** Hide/show every marker icon. Re-applies final visibility immediately. */
	void SetHideAllMarkers(bool bHide);
	bool GetHideAllMarkers() const { return bHideAllMarkers; }

	/** Hide/show marker name labels globally (icons unaffected). */
	void SetHideLabels(bool bHide);
	bool GetHideLabels() const;

	/** Scale the close/far distance thresholds that drive marker sizing (1.0 = default). */
	void SetDistanceScale(float Scale);
	float GetDistanceScale() const { return DistanceScale; }

	/** Choose what hides a marker behind it: nothing, terrain only, or everything. */
	void SetOcclusionMode(EMarkerOcclusionMode Mode);
	EMarkerOcclusionMode GetOcclusionMode() const { return OcclusionMode; }

	/** Bulk-apply a full marker display state (used to restore persisted prefs on Initialize). */
	void ApplyMarkerDisplayState(const FMarkerDisplayState& State);

	//~ End Marker Display Controls

	/** Get the active clusters. */
	const TArray<FTwinCluster>& GetActiveClusters() const { return ActiveClusters; }

	/** Find which cluster a twin belongs to, or INDEX_NONE if unclustered. */
	int32 FindClusterForTwin(const AMarkerActor* TwinActor) const;

	/**
	 * Expand a cluster: small clusters (≤ SpiderfyMaxCount) fan out in a circle,
	 * large clusters show a filterable grid popup. Collapses any previous expansion.
	 * @param bKeepOpenOnLeave The expansion ignores the cursor leaving it (a programmatic
	 *        expand, e.g. the project selector's selection); Escape and a click outside still close it.
	 */
	void ExpandCluster(int32 ClusterIndex, bool bKeepOpenOnLeave = false);

	/** Collapse the currently expanded cluster (restore icon positions, rehide). */
	void CollapseExpandedCluster(bool bImmediate = false);

	/** Get the currently expanded cluster index, or INDEX_NONE. */
	int32 GetExpandedClusterIndex() const { return ExpandedClusterIndex; }

	/** Check if a twin is currently hidden by clustering. */
	bool IsTwinHiddenByCluster(const AMarkerActor* TwinActor) const;

	/** Whether any merge/split animations are currently in-flight. */
	bool HasActiveAnimations() const;

	/** Broadcast after clusters are recomputed and distance scaling applied. */
	FOnClustersRecomputed OnClustersRecomputed;

	//~ Begin Configurable Parameters

	/** Screen distance threshold to merge icons into a cluster (pixels). */
	float ClusterMergeDistance = 40.0f;

	/** Screen distance threshold to split icons from a cluster (pixels). Hysteresis. */
	float ClusterSplitDistance = 60.0f;

	/** Timer interval for cluster updates (seconds). */
	float UpdateInterval = 0.25f;

	/** Minimum camera movement (in world units) to trigger a cluster recompute. */
	float CameraMovementThreshold = 5.0f;

	/** Draw size multiplier for cluster representative icons. */
	float RepresentativeDrawSizeMultiplier = 1.3f;

	/** World-space radius within which twins are always clustered regardless of camera distance. */
	float ClusterProximityRadius = 50.0f;

	//~ Begin Distance-Adaptive Scaling Parameters

	/** Beyond this distance, icons use Far detail level (small dot). */
	float FarDistanceThreshold = 5000.0f;

	/** Within this distance, icons use Close detail level (full widget). */
	float CloseDistanceThreshold = 1000.0f;

	/** Draw size for Far detail level. */
	float FarIconDrawSize = 24.0f;

	/** Draw size for Mid detail level. */
	float MidIconDrawSize = 32.0f;

	/** Draw size for Close detail level. */
	float CloseIconDrawSize = 50.0f;

	//~ End Distance-Adaptive Scaling Parameters

	//~ Begin Icon Colors

	/** Icon color at Far distance. Also used for cluster indicators. */
	FLinearColor FarIconColor = FLinearColor::Red;

	/** Icon color at Mid distance. */
	FLinearColor MidIconColor = FLinearColor::Yellow;

	/** Icon color at Close distance. */
	FLinearColor CloseIconColor = FLinearColor::Green;

	/** Icon color when selected. */
	FLinearColor SelectedIconColor = FLinearColor(0.250006f, 1.0f, 0.0f, 1.0f);

	/** Update the selected icon color and refresh all existing icons. */
	void SetSelectedIconColor(const FLinearColor& NewColor);

	//~ End Icon Colors

	//~ End Configurable Parameters

private:
	/** The main clustering update function, called on timer. */
	void UpdateClusters();

	/**
	 * Snapshot of the registered markers (RegisterMarker), filtered to this manager's
	 * world. One set copy replaces a full-world actor scan; UpdateClusters takes it
	 * once per tick and hands the same array to every pass below.
	 */
	TArray<AMarkerActor*> SnapshotRegisteredTwins() const;

	/** Compute clusters from scratch using current twin positions. */
	void ComputeClusters(const TArray<AMarkerActor*>& AllTwins);

	/** Apply cluster state: hide/show individual icons, create/update cluster widgets. */
	void ApplyClusterState();

	/** Show a twin's individual icon (ActorUI). */
	void ShowTwinIcon(AMarkerActor* TwinActor);

	/** Hide a twin's individual icon (ActorUI). */
	void HideTwinIcon(AMarkerActor* TwinActor);

	/**
	 * Apply distance-based scaling to all visible twin icons.
	 * @return true if every twin had a finalized world position. Returns false
	 *         when a not-yet-positioned twin (still at spawn origin while the
	 *         camera is far from origin) was encountered on its first
	 *         appearance: caller should keep bDirty=true so the next tick
	 *         retries without needing camera input.
	 */
	bool ApplyDistanceScaling(const TArray<AMarkerActor*>& AllTwins);

	/**
	 * Write a twin's marker visibility composing every gate:
	 * visible = twin-ready && !bHideAllMarkers && !ClusteredAway && !Occluded.
	 * The single authority for ActorUI visibility outside the merge/split
	 * transition. Reads HiddenTwins, so only call when it is up to date.
	 */
	void ApplyFinalVisibility(AMarkerActor* Twin);

	/** Per-tick entry: recompute occlusion (if enabled) and re-apply final visibility. */
	void UpdateOcclusionAndVisibility(const TArray<AMarkerActor*>& AllTwins);

	/** Recompute the occluded set and re-apply final visibility to every twin. */
	void RecomputeOcclusionAndApply(const TArray<AMarkerActor*>& AllTwins);

	/**
	 * Evaluate whether a twin's marker is occluded from the camera: one
	 * camera->marker line trace on the channel OcclusionMode picks (TerrainTraceChannel
	 * for Terrain, Visibility for All). Decrements TraceBudget and returns Undecided
	 * when the budget is exhausted.
	 */
	EMarkerOcclusion EvaluateOcclusion(AMarkerActor* Twin, const FVector& CamLoc, int32& TraceBudget) const;

	/** True when a twin currently has a marker to show (positioned, not None-location). */
	static bool IsReadyTwin(const AMarkerActor* Twin);

	/** Run a function over every twin's DefaultIconWidget in the scene. */
	void ForEachTwinIcon(TFunctionRef<void(UDefaultIconWidget*)> Fn) const;

	//~ Begin Marker Widgets (created on demand, no reuse pool)

	/** Attach a fresh UDefaultIconWidget to the twin's ActorUI if it has none. Marker
	 *  widgets exist only while the marker is on screen, so 10k twins never hold 10k
	 *  live UMG widgets. No-op when a widget is already attached, or when the component
	 *  carries its own WidgetClass (a Blueprint subclass managing its own widget). */
	void EnsureIconWidget(AMarkerActor* TwinActor);

	/** Detach (and let GC drop) a manager-attached icon widget. Only touches widgets on
	 *  class-less components, so Blueprint-supplied widgets are never released. A fresh
	 *  widget is created on the next EnsureIconWidget, which re-applies all state; no
	 *  reuse pool, so no stale-state resets to maintain. */
	void ReleaseIconWidget(AMarkerActor* TwinActor);

	//~ End Marker Widgets

	/** Bind click/hover delegates on a representative twin's DefaultIconWidget. */
	void SetupRepresentativeDelegates(AMarkerActor* Rep, int32 ClusterIndex);

	/** Unbind delegates and clear the cluster badge on a representative. */
	void ClearRepresentativeDelegates(AMarkerActor* Rep);

	/** Called when a representative's icon is clicked — toggles expand/collapse, and
	 *  remembers the click so a double click can fly to the cluster. */
	void HandleRepresentativeClicked(int32 ClusterIndex);


	/** Fly the camera so the bounding sphere of Members fits the view, keeping its heading. */
	void FlyToMembers(const TArray<TWeakObjectPtr<AMarkerActor>>& Members);

	/** Expand cluster as spiderfy fan-out (small clusters). */
	void ExpandAsSpiderfy(int32 ClusterIndex);

	/** Expand cluster as filterable grid popup (large clusters). */
	void ExpandAsGrid(int32 ClusterIndex);

	/** Compute circular layout positions for spiderfy members. */
	void ComputeSpiderfyLayout(const FTwinCluster& Cluster, APlayerController* PC);

	/** Tick callback for spiderfy fan-out/fan-in animations. Returns true to keep ticking. */
	bool TickSpiderfy(float DeltaTime);

	/** Activate the spiderfy ticker if not already active. */
	void EnsureSpiderfyTickerActive();

	/** Deactivate the spiderfy ticker. */
	void StopSpiderfyTicker();

	/** Finalize spiderfy collapse (hide members, remove lines, restore badge). */
	void FinalizeSpiderfyCollapse();

	/** Clear spiderfy callbacks from a member's DefaultIconWidget. */
	void ClearSpiderfyMemberCallbacks(AMarkerActor* Member);

	/** True when the cursor is over the expanded cluster UI: the grid popup (or the
	    representative's own icon, so clicks on it reach the toggle handler instead of
	    the click-outside dismissal) in grid mode, or any fanned member in spiderfy mode. */
	bool IsCursorOverExpandedUI() const;

	/** Tick callback while a cluster is expanded: collapses on any mouse click outside
	    the expanded UI or on Escape. Self-stops once nothing is expanded. */
	bool TickExpandedDismiss(float DeltaTime);

	/** Activate the expanded-dismiss ticker if not already active. */
	void EnsureExpandedDismissTickerActive();

	/** Deactivate the expanded-dismiss ticker. */
	void StopExpandedDismissTicker();

	/** Tick callback for active merge/split animations. Returns true to keep ticking. */
	bool TickAnimations(float DeltaTime);

	/** Start merge animations: twins slide toward the representative and fade out. */
	void StartMergeAnimations(const TArray<AMarkerActor*>& TwinsToHide, AMarkerActor* Representative);

	/** Start split animations: twins appear at the representative and slide to their real position. */
	void StartSplitAnimations(const TArray<AMarkerActor*>& TwinsToShow, AMarkerActor* Representative);

	/** Cancel all in-flight animations, immediately applying final state. */
	void CancelAllAnimations();

	/** Activate the FTSTicker callback if not already active. */
	void EnsureAnimationTickerActive();

	/** Deactivate the FTSTicker callback. */
	void StopAnimationTicker();

	/** Tick callback for per-frame draw size interpolation. Returns true to keep ticking. */
	bool TickSizeInterpolation(float DeltaTime);

	/** Activate the size interpolation ticker if not already active. */
	void EnsureSizeInterpTickerActive();

	/** The single thumbnail-eligible, non-representative, visible twin whose marker
	    is under the cursor RIGHT NOW (nearest center wins), or nullptr. Hit-tested
	    against each marker's RESTING base size (never the live enlarged size).
	    Recomputed every frame by TickSizeInterpolation — the hover state is never
	    cached, so a missed Slate enter/leave self-corrects on the next frame and a
	    marker can never get stuck enlarged. */
	AMarkerActor* FindTwinUnderCursor() const;

	/** Dim every twin icon that is NOT part of the expanded cluster (focus mode), so
	    the fan-out / popup reads clearly against surrounding markers. Records what it
	    dimmed for exact restore. No-op when ExpandedClusterDimOpacity >= 1. */
	void ApplyExpandedClusterDim();

	/** Restore full opacity on every icon dimmed by ApplyExpandedClusterDim. */
	void ClearExpandedClusterDim();

	/** Pull every spiderfied member's widget component toward the camera along its
	    view ray. The screen projection is invariant along the ray, but the depth
	    drops to SpiderfyZBoostDistance — and the engine z-orders screen-space
	    widget components by view depth (Slate.WorldWidgetZOrder), so the fanned-out
	    members always draw ABOVE surrounding markers. Re-applied every TickSpiderfy
	    so camera and twin movement keep the pull on the current ray; undone on collapse
	    by restoring the marker's AMarkerActor::MarkerRestRelativeLocation. */
	void PullSpiderfyMembersToCamera();

	/** Deactivate the size interpolation ticker. */
	void StopSizeInterpTicker();

	/** Viewport DPI scale for converting ProjectWorldLocationToScreen pixel deltas
	    into Slate-local units before SetRenderTranslation. Render transforms apply in
	    DPI-scaled widget space, so feeding raw viewport pixels overshoots by this
	    factor (ClusterSpiderfyLinesWidget already does the equivalent correction). */
	float GetViewportDpiScale() const;

	/** Check if camera has moved significantly since last update. */
	bool HasCameraMovedSignificantly() const;

	/** Store current camera state for movement detection. */
	void StoreCameraState();

	/** Get the player controller for screen projection. */
	APlayerController* GetPlayerController() const;

	/** Get the world for timer management. */
	UWorld* GetWorld() const;

	//~ Begin State

	UPROPERTY()
	TObjectPtr<UTurboTwinSubsystem> OwnerSubsystem;

	/** Clustering input, filled by RegisterMarker/UnregisterMarker. Insertion ordered. */
	TSet<TWeakObjectPtr<AMarkerActor>> RegisteredMarkers;

	/** Current active clusters. */
	TArray<FTwinCluster> ActiveClusters;

	/** Previous frame's cluster mapping: TwinActor → ClusterIndex (for hysteresis). */
	TMap<TWeakObjectPtr<AMarkerActor>, int32> PreviousClusterMap;

	/** Set of twins currently hidden by clustering. */
	TSet<TWeakObjectPtr<AMarkerActor>> HiddenTwins;

	/** Twins currently acting as cluster representatives. */
	TSet<TWeakObjectPtr<AMarkerActor>> CurrentRepresentatives;

	/** Subset of CurrentRepresentatives that are proximity-cluster reps (not Far distance). */
	TSet<TWeakObjectPtr<AMarkerActor>> ProximityRepresentatives;

	/** Index of currently expanded cluster, or INDEX_NONE. */
	int32 ExpandedClusterIndex = INDEX_NONE;

	/** The popup grid widget shown when a large cluster is expanded. */
	UPROPERTY()
	TObjectPtr<UClusterExpandedGridWidget> ExpandedGridWidget;

	/** Whether the current expansion is spiderfy mode (vs grid mode). */
	bool bIsSpiderfyExpansion = false;

	/** Line-drawing overlay for spiderfy mode. */
	UPROPERTY()
	TObjectPtr<UClusterSpiderfyLinesWidget> SpiderfyLinesWidget;

	/** Active spiderfy entries (one per non-representative member). */
	TArray<FSpiderfyEntry> SpiderfyEntries;

	/** Ticker handle for per-frame spiderfy animation. */
	FTSTicker::FDelegateHandle SpiderfyTickerHandle;

	/** FWorldDelegates::OnWorldPostActorTick binding that runs PullSpiderfyMembersToCamera while a spider is open. */
	FDelegateHandle SpiderfyPostTickHandle;

	/** After the world updated the camera: pull the open spider's members with the camera this frame renders with. */
	void HandleSpiderfyPostActorTick(UWorld* InWorld, ELevelTick TickType, float DeltaSeconds);

	/** Whether the spiderfy ticker is currently registered. */
	bool bSpiderfyTickerActive = false;

	/** Ticker handle for click-outside/Escape dismissal while a cluster is expanded. */
	FTSTicker::FDelegateHandle ExpandedDismissTickerHandle;

	/** Whether the expanded-dismiss ticker is currently registered. */
	bool bExpandedDismissTickerActive = false;

	/** Viewport-pixel cursor position captured when the spiderfy wheel opened. A wheel
	    the cursor never entered auto-dismisses once the cursor moves well past it
	    (hover leave events are swallowed during the fan-out animation, so the
	    unhover-driven grace timer alone cannot be relied on). */
	FVector2D SpiderfyOpenMousePos = FVector2D::ZeroVector;

	/** Cursor travel slack (px) beyond SpiderfyRadius before a never-hovered spiderfy
	    starts the dismiss grace timer — keeps travel toward far-side members from
	    counting as leaving. */
	static constexpr float SpiderfyDismissMoveSlackPx = 60.0f;

	/** The current expansion ignores hover-leave and move-away dismissal (ExpandCluster bKeepOpenOnLeave). */
	bool bKeepExpandedOnLeave = false;

	/** Whether the spiderfy fan-out animation is still playing (suppresses grace timer). */
	bool bSpiderfyAnimating = false;

	/** Screen-space radius for spiderfy circle. */
	float SpiderfyRadius = 50.0f;

	/** Duration for spiderfy fan-out/fan-in animation. */
	float SpiderfyAnimDuration = 0.35f;

	/** Color of spiderfy connecting lines. */
	FLinearColor SpiderfyLineColor = FLinearColor(0.3f, 0.8f, 0.3f, 0.6f);

	/** Thickness of spiderfy connecting lines. */
	float SpiderfyLineThickness = 1.5f;

	/** Max cluster size for spiderfy (larger uses grid). */
	int32 SpiderfyMaxCount = 8;

	/** Uniform draw size for all icons when fanned out in spiderfy mode. */
	float SpiderfyIconDrawSize = 28.0f;

	/** Whether clusters need recomputation. */
	bool bDirty = true;

	//~ Begin Marker Display State (user-driven controls)

	/** Master "hide all markers" toggle. */
	bool bHideAllMarkers = false;

	/** What hides a marker behind it. Overwritten by ApplyMarkerDisplayState on Initialize. */
	EMarkerOcclusionMode OcclusionMode = EMarkerOcclusionMode::All;

	/** Current distance-threshold scale (multiplies the captured base thresholds). */
	float DistanceScale = 1.0f;

	/** Base thresholds captured in Initialize so repeated SetDistanceScale never drifts. */
	float BaseCloseDistanceThreshold = 1000.0f;
	float BaseFarDistanceThreshold = 5000.0f;

	/** Twins currently hidden because they are occluded by world geometry. */
	TSet<TWeakObjectPtr<AMarkerActor>> OccludedTwins;

	/** Round-robin cursor so only a budget of mesh-less twins line-trace per tick. */
	int32 OcclusionTraceCursor = 0;

	/** Max camera->twin line traces per occlusion pass (round-robin across ticks for larger scenes). Seeded from UTurboTwinSettings. */
	int32 MaxOcclusionTracesPerTick = 64;

	/** Static twins already occlusion-traced since the camera last moved. While the
	    camera is still, these are skipped (their occlusion cannot have changed) so only
	    dynamic twins are re-traced. Value is the marker anchor the trace targeted: a
	    static twin's anchor still moves when its lazily-loaded model lands, which
	    invalidates the verdict. Cleared whenever the camera moves or occlusion is
	    (re)enabled. */
	TMap<TWeakObjectPtr<AMarkerActor>, FVector> StaticsSettledSinceCameraMove;

	/** Camera transform at the previous occlusion pass (separate from the clustering
	    camera state, which is consumed by the recompute gate before occlusion runs). */
	FVector LastOcclusionCamLoc = FVector::ZeroVector;
	FRotator LastOcclusionCamRot = FRotator::ZeroRotator;
	bool bOcclusionCamStateInit = false;

	//~ End Marker Display State

	/** Timer handle for periodic updates. */
	FTimerHandle UpdateTimerHandle;

	/** Last camera location for movement detection. */
	FVector LastCameraLocation = FVector::ZeroVector;

	/** Last camera rotation for movement detection. */
	FRotator LastCameraRotation = FRotator::ZeroRotator;

	/** Previous detail levels for each twin (to skip unchanged updates). */
	TMap<TWeakObjectPtr<AMarkerActor>, ETwinIconDetailLevel> PreviousDetailLevels;

	/** Active merge/split animations. */
	TArray<FClusterAnimation> ActiveAnimations;

	/** Ticker handle for per-frame animation updates. */
	FTSTicker::FDelegateHandle AnimationTickerHandle;

	/** Whether the animation ticker is currently registered. */
	bool bAnimationTickerActive = false;

	/** Duration of merge/split animations in seconds. */
	float ClusterAnimationDuration = 0.3f;

	/** Maps each hidden twin to the representative it was clustered under (for split animations). */
	TMap<TWeakObjectPtr<AMarkerActor>, TWeakObjectPtr<AMarkerActor>> PreviousRepresentativeMap;

	/** Resting detail-level base size per twin (set by ApplyDistanceScaling). The
	    per-frame ticker reads this and overlays HoverIconDrawSize on the single twin
	    under the cursor. Membership also defines the hover-poll candidate set
	    (spiderfied members are removed and excluded). */
	TMap<TWeakObjectPtr<AMarkerActor>, float> TargetDrawSizes;

	/** Current interpolated draw sizes per twin (lerped toward target each frame). */
	TMap<TWeakObjectPtr<AMarkerActor>, float> CurrentDrawSizes;

	/** Ticker handle for per-frame draw size interpolation. */
	FTSTicker::FDelegateHandle SizeInterpTickerHandle;

	/** Whether the size interpolation ticker is currently registered. */
	bool bSizeInterpTickerActive = false;

	/** Interpolation speed for draw size transitions. */
	static constexpr float SizeInterpSpeed = 8.0f;

	/** Screen draw size a marker grows to while the cursor is over it (enlarged
	    thumbnail). ~the composite resolution so the thumbnail renders close to 1:1. */
	float HoverIconDrawSize = 120.0f;

	/** Slack (px) added to a marker's RESTING half-size for the cursor-over test. */
	static constexpr float HoverHitMarginPx = 4.0f;

	/** Render opacity for non-member icons while a cluster is expanded (from settings). */
	float ExpandedClusterDimOpacity = 0.5f;

	/** View depth (cm) the spiderfied members' widget components are pulled to so
	    their depth-based screen z-order beats every other marker in the scene. */
	static constexpr float SpiderfyZBoostDistance = 100.0f;

	/** Icons dimmed by ApplyExpandedClusterDim, recorded for exact restore. */
	TArray<TWeakObjectPtr<AMarkerActor>> DimmedTwins;

	/** Grace timer for hover dismiss. */
	FTimerHandle HoverGraceTimerHandle;

	/** Timestamp of last expansion, used to ignore immediate selection changes. */
	double LastExpandTime = 0.0;

	/** The last representative click (time, cursor in Slate screen space, the cluster's
	 *  members), matched by HandleSecondClick. Members are copied because the cluster
	 *  index may be rebuilt before the second click. */
	double LastRepClickTime = 0.0;
	FVector2D LastRepClickPos = FVector2D::ZeroVector;
	TArray<TWeakObjectPtr<AMarkerActor>> LastRepClickMembers;

	/** Set when HandleSecondClick takes a press, cleared by the release it swallows. */
	bool bSwallowNextLeftRelease = false;

	/** Slate preprocessor that forwards mouse presses to HandleSecondClick. Needed because
	 *  on a spiderfied cluster the second click lands on a fanned-out member, never on the
	 *  badge: the representative fans out with the members and loses its badge. */
	TSharedPtr<IInputProcessor> DoubleClickProcessor;

	/** Delegate handle for selection changed event. */
	FDelegateHandle SelectionChangedHandle;

	//~ End State
};
