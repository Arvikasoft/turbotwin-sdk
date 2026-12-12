// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/EngineTypes.h" // FTimerHandle
#include "TurboTwinVisualLoadQueueSubsystem.generated.h"

class UTwinVisualModelComponent;
class UTurboTwinVisualLoadQueueSubsystem;
class STurboTwinLoadBar;
class SWidget;

/** Where one asset stands, as the load bar shows it. */
enum class ETurboTwinLoadStage : uint8
{
	Waiting,     // in the queue (or behind the terrain gate)
	Downloading, // pak transfer running; Progress is the byte fraction
	Unpacking,   // download done or cached: mount / extract / manifest load
	Loaded,
	Failed,      // load failed, or no rendition UE can load
};

inline bool IsLoadBusy(ETurboTwinLoadStage Stage)
{
	return Stage == ETurboTwinLoadStage::Waiting || Stage == ETurboTwinLoadStage::Downloading
		|| Stage == ETurboTwinLoadStage::Unpacking;
}

/** One load-bar segment: an asset, not a twin (twins sharing an asset share a segment). */
struct FTurboTwinLoadEntry
{
	int64 AssetId = -1;
	FString Name;
	FLinearColor Color = FLinearColor(0.2f, 0.8f, 1.0f, 1.0f);
	double Weight = 0.0; // pak size; sizes the segment only, never shown
	int32 TwinCount = 0;
	ETurboTwinLoadStage Stage = ETurboTwinLoadStage::Waiting;
	float Progress = 0.f;
	bool bSurface = false;
};

/**
 * @brief Per-dispatch completion waiter for the visual-load queue.
 *
 * The component's OnVisualModelLoaded / OnVisualModelLoadFailed are
 * parameterless dynamic delegates, so with several loads in flight a single
 * shared handler cannot tell which component finished. One waiter per active
 * dispatch remembers its component and forwards the completion. Kept alive by
 * the subsystem's Active array (a UPROPERTY) for the duration of the load.
 */
UCLASS()
class UTurboTwinQueuedLoadWaiter : public UObject
{
	GENERATED_BODY()

public:
	/** The component this dispatch is waiting on. */
	TWeakObjectPtr<UTwinVisualModelComponent> Component;

	/** Queue to notify; weak so a torn-down subsystem makes this a no-op. */
	TWeakObjectPtr<UTurboTwinVisualLoadQueueSubsystem> Owner;

	/** Bound to Component's OnVisualModelLoaded. */
	UFUNCTION()
	void OnLoaded();

	/** Bound to Component's OnVisualModelLoadFailed. */
	UFUNCTION()
	void OnFailed();
};

/**
 * @brief Orders every twin visual-model load: terrain first, then biggest bounds.
 *
 * Without it, every UTwinVisualModelComponent kicks its download/mount/spawn the
 * moment its twin resolves — so on a cold cache the site's interiors race its
 * buildings for bandwidth, and on a warm cache dozens of pak mounts land in the
 * same few frames. This subsystem makes components enqueue instead
 * (UTwinVisualModelComponent::LoadVisualModel) and dispatches at most
 * `tt.VisualLoadQueue.Concurrency` (default 3) loads at a time: biggest first,
 * and a slot frees only when its component broadcasts OnVisualModelLoaded /
 * OnVisualModelLoadFailed (or dies). A few parallel connections are what
 * actually fill the pipe — a single blob GET is capped well below most lines —
 * while the bounded slot count keeps the big things starting first and spaces
 * game-thread mounts out. One queue covers both the cold- and warm-cache
 * paths, so the appearance order is the same either way.
 *
 * # Terrain gate
 *
 * Nothing dispatches until UTurboTwinSurfaceSubsystem::AreGroundSurfacesSettled —
 * every visible, renderable ground surface has its geometry attached or has
 * terminally failed. Deliberately NOT gated on a bare OnGroundTerrainReady: a
 * project with no terrain rows, a terrain with no rendition this build can
 * load (glb-only, for one), an older
 * core module without surfaces, or a failed terrain download must all open the
 * gate rather than hold every model hostage. The gate is only evaluated after
 * the asset-module tables applied (mirroring the component's own resolve gate,
 * with the same bounded degrade) so "no renderable ground rows" is a real
 * answer, not a not-yet-synced cache. Once open it never re-closes.
 *
 * # Priority
 *
 * Highest scaled-AABB volume first (UTwinVisualModelComponent::
 * GetQueuedBoundsVolume — the same Spacetime rendition bounds the download box is
 * drawn from). Re-read at every pop, so bounds that land after enqueue still
 * sort correctly. Assets with no bounds (disk USD, missing .bounds.json) read
 * as 0 and go last, FIFO among themselves.
 *
 * Kill switch: CVar `tt.VisualLoadQueue` 0 — components load directly, exactly
 * the pre-queue behavior.
 *
 * UWorldSubsystem (game worlds only): queue and gate reset per level, matching
 * the surface subsystem the gate reads.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinVisualLoadQueueSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Is the queue enabled (CVar tt.VisualLoadQueue)? Checked by the component
	 *  before enqueueing; off = direct load, the pre-queue behavior. */
	static bool IsQueueEnabled();

	/**
	 * @brief Add a component to the load queue. Idempotent: a component already
	 * pending or currently dispatched is not added again.
	 *
	 * The component must have its queued asset info captured (LoadVisualModel
	 * does this) — its StartQueuedLoad() is what gets called on dispatch.
	 */
	void Enqueue(UTwinVisualModelComponent* Component);

	/** Drop a component from the queue (its EndPlay). If it held an active
	 *  slot, the slot frees and the next entry dispatches. Safe when not queued. */
	void Remove(UTwinVisualModelComponent* Component);

	/**
	 * Load-bar snapshot, in display order: surfaces, then assets in dispatch
	 * order, then waiting ones in queue order, then ones that cannot load.
	 * One entry per asset. Disk-sourced assets are not tracked.
	 */
	void GetLoadEntries(TArray<FTurboTwinLoadEntry>& Out) const;

	/** "X/Y twins ready": Y is the core digital_twin row count (0 until the global
	 *  subscription lands), X the spawned actors in this world with IsReady(). */
	void GetTwinReadiness(int32& OutReady, int32& OutTotal) const;

	/** Terrain gate state; the bar says "Waiting for the landscape" while closed. */
	bool IsGateOpen() const { return bGateOpen; }

	/** A twin is bound to an asset with no rendition UE can load. Such twins are
	 *  never enqueued, so this is how the load bar learns about them. */
	void NoteUnloadable(UTwinVisualModelComponent* Component, int64 AssetId);

	/** Asset under the cursor in the load bar (-1 when none). Set by the bar;
	 *  read by UDownloadBoundsBoxComponent to highlight that asset's boxes. */
	void SetHoveredAssetId(int64 AssetId) { HoveredAssetId = AssetId; }
	int64 GetHoveredAssetId() const { return HoveredAssetId; }

private:
	friend class UTurboTwinQueuedLoadWaiter;

	/** A dispatched component's load resolved — free its slot, record the outcome. */
	void HandleLoadComplete(UTwinVisualModelComponent* Component, bool bSuccess);

	/** Show the load bar while anything is busy; remove it once settled + faded.
	 *  Driven by the 0.5s Poll heartbeat. */
	void UpdateLoadBar();
	void AddLoadBar();
	void RemoveLoadBar();

	/** Name + pak size for an entry, cached once my_asset has the row. */
	void DescribeAsset(int64 AssetId, FTurboTwinLoadEntry& Entry) const;

	/** 0.5s heartbeat: evaluates the terrain gate while closed; reclaims slots
	 *  held by silently-dead components while open. */
	void Poll();

	/** Terrain-gate condition — see class comment. Non-const: counts polls spent
	 *  blocked on the asset tables for the bounded degrade. */
	bool ShouldOpenGate();

	/** Fill free slots with the highest-priority pending loads. */
	void DispatchNext();

	/** Coalesced next-tick DispatchNext — keeps a burst of synchronous
	 *  completions iterative instead of recursive, and spaces warm-cache mounts
	 *  across frames. */
	void ScheduleDispatch();

	/** Unbind a waiter's completion handlers from its component and drop it
	 *  from Active. Safe when the component is already gone. */
	void ReleaseWaiter(UTurboTwinQueuedLoadWaiter* Waiter);

	/** Index into Active for @p Component, or INDEX_NONE. */
	int32 FindActiveIndex(const UTwinVisualModelComponent* Component) const;

	/** Components waiting to load. Popped by priority, not index order. */
	TArray<TWeakObjectPtr<UTwinVisualModelComponent>> Pending;

	/** One waiter per in-flight dispatch (≤ the concurrency CVar). The
	 *  UPROPERTY keeps the waiters alive — their delegate bindings are weak. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTurboTwinQueuedLoadWaiter>> Active;

	/** Latched open — see class comment. */
	bool bGateOpen = false;

	/** A DispatchNext is already scheduled for next tick. */
	bool bDispatchScheduled = false;

	/** Polls spent waiting on AreAssetTablesApplied. At 120 (~60s, matching the
	 *  spirit of the component's 10s resolve gate but sized for a whole-session
	 *  wedge) the tables condition is dropped with a warning — the components'
	 *  own resolves degraded long before, so waiting longer protects nothing. */
	int32 TablesUnappliedPolls = 0;

	FTimerHandle PollTimerHandle;

	/** Per-asset load record for the bar (the queue itself forgets finished loads). */
	struct FTrackedAsset
	{
		TSet<TWeakObjectPtr<UTwinVisualModelComponent>> Components;
		int32 DispatchOrder = 0; // 0 = not dispatched yet
		int32 Succeeded = 0;
		int32 Failed = 0;
		bool bUnloadable = false;
		bool bColorResolved = false;
		FLinearColor Color = FLinearColor(0.2f, 0.8f, 1.0f, 1.0f);
	};
	/** Mutable: GetLoadEntries resolves colors lazily (the DTMI row can land late). */
	mutable TMap<int64, FTrackedAsset> Tracked;
	int32 NextDispatchOrder = 0;

	struct FAssetDescription
	{
		FString Name;
		double Weight = 0.0;
	};
	mutable TMap<int64, FAssetDescription> DescriptionCache;

	TSharedPtr<STurboTwinLoadBar> LoadBar;
	TSharedPtr<SWidget> LoadBarSlot;
	double SettledSince = 0.0;
	int64 HoveredAssetId = -1;
};
