// Copyright 2026 Arvikasoft.

#include "System/TurboTwinVisualLoadQueueSubsystem.h"

#include "Components/DownloadBoundsBoxComponent.h"
#include "Components/TwinVisualModelComponent.h"
#include "System/AssetMountSubsystem.h"
#include "System/TurboTwinSurfaceSubsystem.h"
#include "Helpers/STDBHelperUtilities.h"
#include "ModuleBindings/Tables/TTcDigitalTwinTable.g.h"
#include "TurboTwinSubsystem.h"
#include "TwinActor.h"
#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "Actors/SurfaceActor.h"
#include "TurboTwinLoadBar.h"
#include "UI/TurboTwinUIVisibilitySubsystem.h"
#include "Widgets/Layout/SBox.h"

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinLoadQueue, Log, All);

static TAutoConsoleVariable<int32> CVarVisualLoadQueue(
	TEXT("tt.VisualLoadQueue"), 1,
	TEXT("1 (default): twin visual models load through the ordered queue (terrain first, biggest bounds first).\n")
	TEXT("0: components load immediately on resolve — the pre-queue behavior."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarVisualLoadQueueConcurrency(
	TEXT("tt.VisualLoadQueue.Concurrency"), 3,
	TEXT("Max visual-model loads in flight at once (min 1). A single blob GET rarely fills the pipe, ")
	TEXT("so a few parallel downloads use the whole bandwidth while dispatch order stays biggest-first."),
	ECVF_Default);

void UTurboTwinQueuedLoadWaiter::OnLoaded()
{
	if (UTurboTwinVisualLoadQueueSubsystem* Queue = Owner.Get())
	{
		Queue->HandleLoadComplete(Component.Get(), /*bSuccess=*/true);
	}
}

void UTurboTwinQueuedLoadWaiter::OnFailed()
{
	if (UTurboTwinVisualLoadQueueSubsystem* Queue = Owner.Get())
	{
		Queue->HandleLoadComplete(Component.Get(), /*bSuccess=*/false);
	}
}

bool UTurboTwinVisualLoadQueueSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	// Game and PIE worlds only, matching UTurboTwinSurfaceSubsystem — the gate
	// reads it, and editor preview worlds have no session to load models from.
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

bool UTurboTwinVisualLoadQueueSubsystem::IsQueueEnabled()
{
	return CVarVisualLoadQueue.GetValueOnGameThread() != 0;
}

void UTurboTwinVisualLoadQueueSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	// Heartbeat, not event wiring: the gate depends on three independent async
	// sources (surface subscription, asset tables, per-surface load chains), and
	// every one already has its own retry idiom at this cadence (the component's
	// resolve gate, the bounds re-read). One poll replaces N notify hooks.
	InWorld.GetTimerManager().SetTimer(PollTimerHandle,
		FTimerDelegate::CreateUObject(this, &UTurboTwinVisualLoadQueueSubsystem::Poll),
		0.5f, /*bLoop=*/true);
}

void UTurboTwinVisualLoadQueueSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PollTimerHandle);
	}
	// Copy: ReleaseWaiter mutates Active.
	TArray<TObjectPtr<UTurboTwinQueuedLoadWaiter>> Waiters = Active;
	for (UTurboTwinQueuedLoadWaiter* Waiter : Waiters)
	{
		ReleaseWaiter(Waiter);
	}
	Active.Empty();
	Pending.Empty();
	RemoveLoadBar();
	Tracked.Empty();
	Super::Deinitialize();
}

int32 UTurboTwinVisualLoadQueueSubsystem::FindActiveIndex(const UTwinVisualModelComponent* Component) const
{
	return Active.IndexOfByPredicate([Component](const TObjectPtr<UTurboTwinQueuedLoadWaiter>& Waiter)
	{
		return Waiter && Waiter->Component.Get() == Component;
	});
}

void UTurboTwinVisualLoadQueueSubsystem::Enqueue(UTwinVisualModelComponent* Component)
{
	if (!Component || FindActiveIndex(Component) != INDEX_NONE || Pending.Contains(Component))
	{
		return;
	}
	Pending.Add(Component);

	// Disk-sourced assets (id -1) stay off the load bar: they have no download to show.
	const int64 AssetId = Component->GetResolvedAssetModuleAssetId();
	if (AssetId >= 0)
	{
		FTrackedAsset& Entry = Tracked.FindOrAdd(AssetId);
		Entry.Components.Add(Component);
		Entry.bUnloadable = false;
	}

	UE_LOG(LogTurboTwinLoadQueue, Verbose, TEXT("[LoadQueue] enqueued %s (pending=%d, active=%d, gate=%s)"),
		*Component->GetPathName(), Pending.Num(), Active.Num(), bGateOpen ? TEXT("open") : TEXT("closed"));

	if (bGateOpen)
	{
		ScheduleDispatch();
	}
}

void UTurboTwinVisualLoadQueueSubsystem::Remove(UTwinVisualModelComponent* Component)
{
	if (!Component)
	{
		return;
	}
	Pending.RemoveAll([Component](const TWeakObjectPtr<UTwinVisualModelComponent>& Entry)
	{
		return !Entry.IsValid() || Entry.Get() == Component;
	});
	const int32 ActiveIdx = FindActiveIndex(Component);
	if (ActiveIdx != INDEX_NONE)
	{
		ReleaseWaiter(Active[ActiveIdx]);
		ScheduleDispatch();
	}
}

void UTurboTwinVisualLoadQueueSubsystem::Poll()
{
	UpdateLoadBar();

	if (bGateOpen)
	{
		// Reclaim slots whose component died without EndPlay reaching Remove
		// (level teardown ordering) — corpses must not hold the queue's slots.
		bool bFreedSlot = false;
		for (int32 i = Active.Num() - 1; i >= 0; --i)
		{
			UTurboTwinQueuedLoadWaiter* Waiter = Active[i];
			if (!Waiter || !Waiter->Component.IsValid())
			{
				ReleaseWaiter(Waiter);
				bFreedSlot = true;
			}
		}
		if (bFreedSlot && Pending.Num() > 0)
		{
			ScheduleDispatch();
		}
		return;
	}

	if (ShouldOpenGate())
	{
		bGateOpen = true;
		UE_LOG(LogTurboTwinLoadQueue, Log,
			TEXT("[LoadQueue] terrain gate open — dispatching %d queued visual model load(s), biggest bounds first."),
			Pending.Num());
		ScheduleDispatch();
	}
}

bool UTurboTwinVisualLoadQueueSubsystem::ShouldOpenGate()
{
	// Same "asset module in play" definition as the component's resolve gate:
	// evaluating renderability before the rendition rows applied would read a
	// not-yet-synced terrain as "no terrain" and open early.
	const UWorld* World = GetWorld();

	// Level first: a pending startup-map travel is about to destroy this world, so it
	// dispatches nothing. The level world's own queue opens by itself; this one opens
	// if the travel is abandoned.
	const UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (Twins && Twins->IsStartupMapTravelPending(World))
	{
		return false;
	}

	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	UTurboTwinAssetMountSubsystem* Mount =
		GameInstance ? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>() : nullptr;
	if (Mount)
	{
		const bool bAssetModuleInPlay =
			FSTDBHelperUtilities::GetAssetConnection() != nullptr || Mount->IsAssetModuleExpected();
		if (bAssetModuleInPlay && !Mount->AreAssetTablesApplied())
		{
			if (++TablesUnappliedPolls < 120)
			{
				return false;
			}
			UE_LOG(LogTurboTwinLoadQueue, Warning,
				TEXT("[LoadQueue] asset tables never applied (~60s) — opening the gate on whatever surface data exists."));
		}
	}

	UTurboTwinSurfaceSubsystem* Surfaces =
		World ? World->GetSubsystem<UTurboTwinSurfaceSubsystem>() : nullptr;
	return !Surfaces || Surfaces->AreGroundSurfacesSettled();
}

void UTurboTwinVisualLoadQueueSubsystem::ScheduleDispatch()
{
	if (bDispatchScheduled)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	bDispatchScheduled = true;
	World->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateUObject(this, &UTurboTwinVisualLoadQueueSubsystem::DispatchNext));
}

void UTurboTwinVisualLoadQueueSubsystem::DispatchNext()
{
	bDispatchScheduled = false;
	if (!bGateOpen)
	{
		return;
	}

	const int32 MaxConcurrent = FMath::Max(1, CVarVisualLoadQueueConcurrency.GetValueOnGameThread());
	while (Active.Num() < MaxConcurrent && Pending.Num() > 0)
	{
		// Highest scaled-bounds volume wins; volume is re-read here so bounds
		// that landed after enqueue sort right. Linear scan per pop — the queue
		// holds at most one entry per twin in the level.
		int32 BestIdx = INDEX_NONE;
		double BestVolume = -1.0;
		for (int32 i = Pending.Num() - 1; i >= 0; --i)
		{
			UTwinVisualModelComponent* Comp = Pending[i].Get();
			if (!Comp)
			{
				Pending.RemoveAt(i);
				continue;
			}
			const double Volume = Comp->GetQueuedBoundsVolume();
			// >= with the reverse iteration = ties and unknown bounds dispatch FIFO.
			if (Volume >= BestVolume)
			{
				BestVolume = Volume;
				BestIdx = i;
			}
		}
		if (BestIdx == INDEX_NONE)
		{
			return;
		}

		UTwinVisualModelComponent* Next = Pending[BestIdx].Get();
		Pending.RemoveAt(BestIdx);
		if (FTrackedAsset* Entry = Tracked.Find(Next->GetResolvedAssetModuleAssetId()))
		{
			if (Entry->DispatchOrder == 0)
			{
				Entry->DispatchOrder = ++NextDispatchOrder;
			}
		}

		// Completion is delegate-driven: every terminal path in the component
		// broadcasts one of these (a sync-false LoadVisualAsset included, via
		// StartQueuedLoad). The per-dispatch waiter tells us WHICH component
		// finished; unbound in ReleaseWaiter.
		UTurboTwinQueuedLoadWaiter* Waiter = NewObject<UTurboTwinQueuedLoadWaiter>(this);
		Waiter->Component = Next;
		Waiter->Owner = this;
		Active.Add(Waiter);
		Next->OnVisualModelLoaded.AddDynamic(Waiter, &UTurboTwinQueuedLoadWaiter::OnLoaded);
		Next->OnVisualModelLoadFailed.AddDynamic(Waiter, &UTurboTwinQueuedLoadWaiter::OnFailed);

		UE_LOG(LogTurboTwinLoadQueue, Log, TEXT("[LoadQueue] dispatch %s (bounds volume %.0f cm3, %d active, %d left)"),
			*Next->GetPathName(), BestVolume, Active.Num(), Pending.Num());

		// May complete synchronously — OnDone -> HandleLoadComplete shrinks
		// Active while we're inside this loop, which is fine: the loop just
		// fills the freed slot on its next pass.
		Next->StartQueuedLoad();
	}
}

void UTurboTwinVisualLoadQueueSubsystem::HandleLoadComplete(UTwinVisualModelComponent* Component, bool bSuccess)
{
	if (Component)
	{
		if (FTrackedAsset* Entry = Tracked.Find(Component->GetResolvedAssetModuleAssetId()))
		{
			++(bSuccess ? Entry->Succeeded : Entry->Failed);
		}
	}
	const int32 ActiveIdx = FindActiveIndex(Component);
	if (ActiveIdx != INDEX_NONE)
	{
		ReleaseWaiter(Active[ActiveIdx]);
	}
	ScheduleDispatch();
}

void UTurboTwinVisualLoadQueueSubsystem::ReleaseWaiter(UTurboTwinQueuedLoadWaiter* Waiter)
{
	if (!Waiter)
	{
		Active.Remove(nullptr);
		return;
	}
	if (UTwinVisualModelComponent* Component = Waiter->Component.Get())
	{
		Component->OnVisualModelLoaded.RemoveDynamic(Waiter, &UTurboTwinQueuedLoadWaiter::OnLoaded);
		Component->OnVisualModelLoadFailed.RemoveDynamic(Waiter, &UTurboTwinQueuedLoadWaiter::OnFailed);
	}
	Active.Remove(Waiter);
}

// --- Load bar ---

void UTurboTwinVisualLoadQueueSubsystem::NoteUnloadable(UTwinVisualModelComponent* Component, int64 AssetId)
{
	if (!Component || AssetId < 0)
	{
		return;
	}
	FTrackedAsset& Entry = Tracked.FindOrAdd(AssetId);
	Entry.Components.Add(Component);
	Entry.bUnloadable = true;
}

void UTurboTwinVisualLoadQueueSubsystem::DescribeAsset(int64 AssetId, FTurboTwinLoadEntry& Entry) const
{
	if (const FAssetDescription* Cached = DescriptionCache.Find(AssetId))
	{
		Entry.Name = Cached->Name;
		Entry.Weight = Cached->Weight;
		return;
	}
	const UWorld* World = GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const UTurboTwinAssetMountSubsystem* Mount =
		GameInstance ? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>() : nullptr;
	if (!Mount)
	{
		return;
	}
	Entry.Name = Mount->GetAssetName(AssetId);
	Entry.Weight = static_cast<double>(Mount->GetPakSizeBytes(AssetId));
	if (!Entry.Name.IsEmpty() && Entry.Weight > 0.0)
	{
		DescriptionCache.Add(AssetId, { Entry.Name, Entry.Weight }); // rows are in; stop re-scanning the views
	}
}

void UTurboTwinVisualLoadQueueSubsystem::GetLoadEntries(TArray<FTurboTwinLoadEntry>& Out) const
{
	Out.Reset();
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	UGameInstance* GameInstance = World->GetGameInstance();
	const UTurboTwinAssetMountSubsystem* Mount =
		GameInstance ? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>() : nullptr;

	// In flight: download progress < 1 is the transfer; 1 (done, or a cache hit)
	// means mount / extract / manifest load is running. -1 = size unknown.
	auto InFlight = [Mount](int64 AssetId, FTurboTwinLoadEntry& Entry)
	{
		const float Progress = Mount ? Mount->GetDownloadProgress(AssetId) : 0.f;
		Entry.Progress = FMath::Max(Progress, 0.f);
		Entry.Stage = Progress >= 1.f ? ETurboTwinLoadStage::Unpacking : ETurboTwinLoadStage::Downloading;
	};

	// Surfaces first: they bypass the queue and gate everything else.
	for (TActorIterator<ASurfaceActor> It(const_cast<UWorld*>(World)); It; ++It)
	{
		const ASurfaceActor* Surface = *It;
		FTurboTwinLoadEntry& Entry = Out.AddDefaulted_GetRef();
		Entry.AssetId = Surface->GetAssetId();
		Entry.bSurface = true;
		DescribeAsset(Entry.AssetId, Entry);
		if (Surface->IsGeometrySettled())
		{
			Entry.Stage = Surface->HasGeometry() ? ETurboTwinLoadStage::Loaded : ETurboTwinLoadStage::Failed;
			Entry.Progress = 1.f;
		}
		else
		{
			InFlight(Entry.AssetId, Entry);
		}
	}

	TMap<int64, double> PendingVolume; // asset -> biggest queued bounds (the queue's pop order)
	for (const TWeakObjectPtr<UTwinVisualModelComponent>& Weak : Pending)
	{
		if (const UTwinVisualModelComponent* Comp = Weak.Get())
		{
			double& Volume = PendingVolume.FindOrAdd(Comp->GetResolvedAssetModuleAssetId());
			Volume = FMath::Max(Volume, Comp->GetQueuedBoundsVolume());
		}
	}
	TSet<int64> ActiveAssets;
	for (const TObjectPtr<UTurboTwinQueuedLoadWaiter>& Waiter : Active)
	{
		if (Waiter && Waiter->Component.IsValid())
		{
			ActiveAssets.Add(Waiter->Component->GetResolvedAssetModuleAssetId());
		}
	}

	struct FSorted { FTurboTwinLoadEntry Entry; int32 Group; double Key; };
	TArray<FSorted> Rest;
	for (TPair<int64, FTrackedAsset>& Pair : Tracked)
	{
		const int64 AssetId = Pair.Key;
		FTrackedAsset& Record = Pair.Value;

		FTurboTwinLoadEntry Entry;
		Entry.AssetId = AssetId;
		for (const TWeakObjectPtr<UTwinVisualModelComponent>& Weak : Record.Components)
		{
			const UTwinVisualModelComponent* Comp = Weak.Get();
			if (!Comp)
			{
				continue;
			}
			++Entry.TwinCount;
			if (!Record.bColorResolved)
			{
				Record.bColorResolved = Comp->ResolveOwnerModelColor(Record.Color);
			}
		}
		Entry.Color = Record.Color;

		int32 Group;
		double Key;
		if (ActiveAssets.Contains(AssetId))
		{
			InFlight(AssetId, Entry);
			Group = 1;
			Key = Record.DispatchOrder;
		}
		else if (const double* Volume = PendingVolume.Find(AssetId))
		{
			Entry.Stage = ETurboTwinLoadStage::Waiting;
			Group = Record.DispatchOrder ? 1 : 2; // a twin of an already-dispatched asset keeps its slot
			Key = Record.DispatchOrder ? Record.DispatchOrder : -*Volume;
		}
		else if (Record.bUnloadable)
		{
			Entry.Stage = ETurboTwinLoadStage::Failed;
			Group = 3;
			Key = static_cast<double>(AssetId);
		}
		else if (Record.DispatchOrder > 0)
		{
			Entry.Stage = (Record.Succeeded == 0 && Record.Failed > 0) ? ETurboTwinLoadStage::Failed : ETurboTwinLoadStage::Loaded;
			Entry.Progress = 1.f;
			Group = 1;
			Key = Record.DispatchOrder;
		}
		else
		{
			continue; // its twins went away before loading
		}
		DescribeAsset(AssetId, Entry);
		Rest.Add({ MoveTemp(Entry), Group, Key });
	}
	Rest.Sort([](const FSorted& A, const FSorted& B) { return A.Group != B.Group ? A.Group < B.Group : A.Key < B.Key; });
	for (FSorted& Item : Rest)
	{
		Out.Add(MoveTemp(Item.Entry));
	}
}

void UTurboTwinVisualLoadQueueSubsystem::GetTwinReadiness(int32& OutReady, int32& OutTotal) const
{
	OutReady = 0;
	OutTotal = 0;
	const UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection();
	if (Conn && Conn->Db && Conn->Db->DigitalTwin)
	{
		OutTotal = Conn->Db->DigitalTwin->Count();
	}
	// Walks every registered twin at the bar's 10 Hz poll; a ready count cached
	// on the twin subsystem would help if thousands of twins make this show.
	if (const UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
	{
		TArray<ATwinActor*> Actors;
		Twins->GetRegisteredTwinActors(GetWorld(), Actors);
		for (const ATwinActor* Actor : Actors)
		{
			OutReady += Actor->IsReady() ? 1 : 0;
		}
		OutReady += Twins->GetUnspawnableTwinIds().Num(); // no actor class: nothing more to wait for
	}
	OutReady = FMath::Min(OutReady, OutTotal); // a row can vanish while its actor is still tearing down
}

void UTurboTwinVisualLoadQueueSubsystem::UpdateLoadBar()
{
	TArray<FTurboTwinLoadEntry> Entries;
	GetLoadEntries(Entries);
	int32 TwinsReady, TwinsTotal;
	GetTwinReadiness(TwinsReady, TwinsTotal);
	const bool bBusy = TwinsReady < TwinsTotal
		|| Entries.ContainsByPredicate([](const FTurboTwinLoadEntry& E) { return IsLoadBusy(E.Stage); });
	// Failures hold the bar as long as the not-loaded boxes stay up, so the user can
	// hover a failed segment while its boxes are still there; then both fade together.
	const bool bFailures = Entries.ContainsByPredicate([](const FTurboTwinLoadEntry& E) { return E.Stage == ETurboTwinLoadStage::Failed; });
	const double Hold = bFailures ? UDownloadBoundsBoxComponent::FailedHoldSeconds : STurboTwinLoadBar::HoldSeconds;

	if (bBusy)
	{
		SettledSince = 0.0;
		if (!LoadBarSlot.IsValid())
		{
			AddLoadBar();
		}
		if (LoadBar.IsValid())
		{
			LoadBar->SetSettledSince(0.0);
		}
		return;
	}
	if (!LoadBarSlot.IsValid())
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	// Hovering holds the bar (and restarts the hold) so the user has time to
	// see what failed to load; the hold + fade run once the mouse leaves.
	if (SettledSince == 0.0 || (LoadBar.IsValid() && LoadBar->IsHovered()))
	{
		SettledSince = Now;
		LoadBar->SetSettledSince(Now, Hold);
	}
	else if (Now - SettledSince > Hold + STurboTwinLoadBar::FadeSeconds)
	{
		RemoveLoadBar(); // comes back on its own if more twins start loading
	}
}

void UTurboTwinVisualLoadQueueSubsystem::AddLoadBar()
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport)
	{
		return;
	}
	LoadBar = SNew(STurboTwinLoadBar).Queue(this);
	// Top-centre, clear of the corner widgets (connection panel top-left, menu
	// top-right): the bar only gets the width left between the side reserves and
	// shrinks on narrow viewports instead of overlapping them.
	// A fixed reserve sized to the current HUD: a change to the corner widgets'
	// layout needs this value changed too.
	constexpr float SideReserve = 380.f;
	LoadBarSlot = SNew(SBox)
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Top)
		.Padding(FMargin(SideReserve, 14.f, SideReserve, 0.f))
		.Visibility(EVisibility::SelfHitTestInvisible)
		[
			SNew(SBox)
			.HAlign(HAlign_Center)
			.Visibility(EVisibility::SelfHitTestInvisible)
			[
				LoadBar.ToSharedRef()
			]
		];
	Viewport->AddViewportWidgetContent(LoadBarSlot.ToSharedRef(), 150);
	// H / TurboTwin.ToggleUI only hides registered widgets; unregistered, the bar outlived the rest of the HUD.
	if (UTurboTwinUIVisibilitySubsystem* UIVis = World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>())
	{
		UIVis->RegisterViewportWidget(LoadBarSlot);
	}
}

void UTurboTwinVisualLoadQueueSubsystem::RemoveLoadBar()
{
	if (LoadBarSlot.IsValid())
	{
		UWorld* World = GetWorld();
		if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
		{
			Viewport->RemoveViewportWidgetContent(LoadBarSlot.ToSharedRef());
		}
		if (UTurboTwinUIVisibilitySubsystem* UIVis = World ? World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>() : nullptr)
		{
			UIVis->UnregisterViewportWidget(LoadBarSlot);
		}
	}
	LoadBarSlot.Reset();
	LoadBar.Reset();
	SettledSince = 0.0;
	HoveredAssetId = -1;
}
