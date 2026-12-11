// Copyright 2026 Arvikasoft.

#include "System/TurboTwinSurfaceSubsystem.h"

#include "Actors/SurfaceActor.h"
#include "TwinActor.h"
#include "System/AssetMountSubsystem.h"
#include "System/TurboTwinPointCloud.h"
#include "System/TurboTwinTileset.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "TurboTwinSubsystem.h"
#include "Helpers/STDBHelperUtilities.h"
#include "ModuleBindings/Tables/TTcProjectSurfaceTable.g.h"
#include "ModuleBindings/Tables/TTcProjectSurfaceClientStateTable.g.h"
#include "ModuleBindings/Tables/TTaMyAssetRenditionTable.g.h"
#include "ModuleBindings/Tables/TTaRenditionPreferenceTable.g.h"
#include "STDBConnectionManager.h"
#include "GeoreferencingFunctionLib.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinSurfaces, Log, All);

const FName UTurboTwinSurfaceSubsystem::TerrainDecorationTag(TEXT("TurboTwin.TerrainDecoration"));

namespace
{
	/**
	 * Hide/show an actor AND everything attached beneath it.
	 *
	 * Hidden does cover components on the actor itself — which is where PCG puts
	 * its generated ISMs — but it does NOT propagate across attachment
	 * (ASurfaceActor::ApplyVisibility hand-propagates for the same reason), and a
	 * PCG graph can be configured to spawn into separate generated actors instead.
	 * Walking the tree covers both without this having to know which mode a graph
	 * uses.
	 *
	 * @return True if anything actually changed — so a reconcile that decides
	 *         nothing does not log.
	 */
	bool SetActorTreeHidden(AActor* Root, bool bHidden)
	{
		bool bChanged = false;

		TArray<AActor*> Stack;
		Stack.Add(Root);
		while (Stack.Num() > 0)
		{
			AActor* Current = Stack.Pop();
			if (!IsValid(Current))
			{
				continue;
			}

			TArray<AActor*> Attached;
			Current->GetAttachedActors(Attached);
			Stack.Append(Attached);

			if (Current->IsHidden() == bHidden)
			{
				continue;
			}
			Current->SetActorHiddenInGame(bHidden);
			// Invisible scenery must stop blocking traces, or twins go on clamping
			// onto shrubs nobody can see — the same trap ASurfaceActor closes for the
			// terrain mesh itself. Components that are NoCollision by design stay
			// that way; this only gates at the actor level.
			Current->SetActorEnableCollision(!bHidden);
			bChanged = true;
		}

		return bChanged;
	}
}

bool UTurboTwinSurfaceSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	// Game and PIE worlds only — editor preview/inactive worlds have no session
	// and would otherwise spawn surface actors into thumbnail scenes.
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

void UTurboTwinSurfaceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (UTurboTwinSubsystem* TTSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
	{
		TTSubsystem->OnSessionReady.AddDynamic(this, &UTurboTwinSurfaceSubsystem::HandleSessionReady);
	}
	else
	{
		UE_LOG(LogTurboTwinSurfaces, Error,
			TEXT("[Surfaces] UTurboTwinSubsystem not found — project surfaces will NOT render."));
	}

	// The geometry side. A surface's renditions live on the ASSET connection,
	// which comes up on its own schedule — bind now and again on (re)connect.
	if (USTDBConnectionManager* ConnManager = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr)
	{
		ConnManager->OnAssetModuleConnected.AddDynamic(this, &UTurboTwinSurfaceSubsystem::HandleAssetModuleConnected);
		if (ConnManager->IsAssetConnected())
		{
			BindRenditionDelegates();
		}
	}
}

void UTurboTwinSurfaceSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	// The OnSessionReady bound in Initialize has already fired when this world
	// arrives by travel mid-session, so catch up. Next tick, not inline: this runs
	// inside LoadMap before PostLoadMapWithWorld (HandleStartupMapLoaded) and the
	// game mode's EnsureFreshPlaySessionSetup re-run geo-ref for this world, and a
	// surface is placed only once, at spawn. Needs the core connection too:
	// HandleSessionReady subscribes on it.
	InWorld.GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			UTurboTwinSubsystem* TTSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
			if (TTSubsystem && TTSubsystem->IsSessionReady() && FSTDBHelperUtilities::GetCoreConnection(FString()))
			{
				UE_LOG(LogTurboTwinSurfaces, Log, TEXT("[Surfaces] session already up at world start, subscribing now."));
				HandleSessionReady(TTSubsystem->GetCurrentConnectionName());
			}
		}));
}

void UTurboTwinSurfaceSubsystem::Deinitialize()
{
	if (GEngine)
	{
		if (UTurboTwinSubsystem* TTSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
		{
			TTSubsystem->OnSessionReady.RemoveDynamic(this, &UTurboTwinSurfaceSubsystem::HandleSessionReady);
		}
		if (USTDBConnectionManager* ConnManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>())
		{
			ConnManager->OnAssetModuleConnected.RemoveDynamic(this, &UTurboTwinSurfaceSubsystem::HandleAssetModuleConnected);
		}
	}

	// The mount subsystem is per-GameInstance and outlives this world subsystem,
	// so a left-behind binding would fire into a destroyed object.
	if (CorrectionChangedHandle.IsValid())
	{
		const UWorld* World = GetWorld();
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		if (UTurboTwinAssetMountSubsystem* Mount =
			GameInstance ? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>() : nullptr)
		{
			Mount->OnRenditionCorrectionChanged.Remove(CorrectionChangedHandle);
		}
		CorrectionChangedHandle.Reset();
	}

	// End this instance's project_surface subscription, so the next world's instance
	// (travel, PIE restart on a reused connection) subscribes on its own and gets its
	// own OnApplied instead of stacking a duplicate. On a dead connection the send is
	// a no-op.
	for (TWeakObjectPtr<UTTcSubscriptionHandle>* Weak : { &SurfaceSubHandle, &ClientStateSubHandle })
	{
		if (UTTcSubscriptionHandle* Handle = Weak->Get())
		{
			if (!Handle->IsEnded() && !Handle->IsUnsubscribeCalled())
			{
				Handle->Unsubscribe();
			}
		}
		Weak->Reset();
	}
	// The hold timer lives on the GameInstance's timer manager and outlives this
	// world; left behind it loops forever as a dead weak delegate.
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StartupMapHoldTimer);
	}
	DestroyAllSurfaces();
	Super::Deinitialize();
}

void UTurboTwinSurfaceSubsystem::HandleSessionReady(const FString& ConnectionName)
{
	const UTurboTwinSettings* Settings = GetDefault<UTurboTwinSettings>();
	if (Settings && !Settings->bSpawnProjectSurfaces)
	{
		UE_LOG(LogTurboTwinSurfaces, Log,
			TEXT("[Surfaces] bSpawnProjectSurfaces is off — not subscribing."));
		return;
	}

	SubscribeSurfaceTable();
	BindTableDelegates();

	// Level first: this world is about to be replaced by the startup map, whose own
	// surface subsystem starts in OnWorldBeginPlay. The rows are subscribed above so
	// the bootstrap menu can count them, but Reconcile spawns nothing and mounts no
	// pak while the travel is pending. Re-check on a timer: a travel that is abandoned
	// (level asset missing, mount failure) clears the flag, and then this world gets
	// its surfaces after all.
	UWorld* World = GetWorld();
	const UTurboTwinSubsystem* TTSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (World && TTSubsystem && TTSubsystem->IsStartupMapTravelPending(World))
	{
		if (!World->GetTimerManager().IsTimerActive(StartupMapHoldTimer))
		{
			UE_LOG(LogTurboTwinSurfaces, Log,
				TEXT("[Surfaces] startup map travel pending; counting rows only in this world, the level spawns its own."));
			World->GetTimerManager().SetTimer(StartupMapHoldTimer, FTimerDelegate::CreateWeakLambda(this, [this, ConnectionName]()
			{
				const UTurboTwinSubsystem* TT = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
				if (TT && TT->IsStartupMapTravelPending(GetWorld()))
				{
					return;
				}
				// ClearTimer on the timer that is executing removes its FTimerData right
				// away (FTimerManager::InternalClearTimer, Executing case), destroying the
				// delegate and this closure with it. Copy the captures out first and touch
				// nothing captured after the clear (a freed `this` was once read here).
				UTurboTwinSurfaceSubsystem* const Self = this;
				const FString Name = ConnectionName;
				if (UWorld* HoldWorld = Self->GetWorld())
				{
					HoldWorld->GetTimerManager().ClearTimer(Self->StartupMapHoldTimer);
				}
				if (TT && TT->IsSessionReady())
				{
					Self->HandleSessionReady(Name);
				}
			}), 1.0f, /*bLoop=*/true);
		}
		return;
	}

	Reconcile();
}

void UTurboTwinSurfaceSubsystem::SubscribeSurfaceTable()
{
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(FString());
	if (!Conn)
	{
		UE_LOG(LogTurboTwinSurfaces, Warning, TEXT("[Surfaces] no core connection — cannot subscribe."));
		return;
	}
	if (SubscribedConnection.Get() == Conn)
	{
		return; // already subscribed on this connection object
	}

	// Own builder, deliberately isolated. An org core module that predates
	// project surfaces rejects this query, and a rejected query fails its WHOLE
	// subscription set — on a shared builder that would take the twin tables
	// down with it. Also NOT part of the pre-batch join gating session-ready:
	// surfaces must never delay or fail bring-up.
	if (UTTcSubscriptionBuilder* Builder = Conn->SubscriptionBuilder())
	{
		FTTcOnSubscriptionApplied Applied;
		Applied.BindDynamic(this, &UTurboTwinSurfaceSubsystem::HandleSurfaceSubApplied);
		FTTcOnSubscriptionError Failed;
		Failed.BindDynamic(this, &UTurboTwinSurfaceSubsystem::HandleSurfaceSubError);

		Builder->OnApplied(Applied);
		Builder->OnError(Failed);
		SurfaceSubHandle = Builder->Subscribe({ TEXT("SELECT * FROM project_surface") });
		SubscribedConnection = Conn;

		UE_LOG(LogTurboTwinSurfaces, Log, TEXT("[Surfaces] subscribed to project_surface (isolated)."));
	}

	// The per-client defaults, isolated again: a core module that has surfaces but
	// predates this table must not lose its surfaces with it.
	if (UTTcSubscriptionBuilder* Builder = Conn->SubscriptionBuilder())
	{
		FTTcOnSubscriptionApplied Applied;
		Applied.BindDynamic(this, &UTurboTwinSurfaceSubsystem::HandleClientStateSubApplied);
		FTTcOnSubscriptionError Failed;
		Failed.BindDynamic(this, &UTurboTwinSurfaceSubsystem::HandleClientStateSubError);

		Builder->OnApplied(Applied);
		Builder->OnError(Failed);
		ClientStateSubHandle = Builder->Subscribe({ TEXT("SELECT * FROM project_surface_client_state") });
	}
}

void UTurboTwinSurfaceSubsystem::HandleClientStateSubApplied(FTTcSubscriptionEventContext /*Context*/)
{
	UE_LOG(LogTurboTwinSurfaces, Log, TEXT("[Surfaces] project_surface_client_state subscription applied."));
	Reconcile();
}

void UTurboTwinSurfaceSubsystem::HandleClientStateSubError(FTTcErrorContext Context)
{
	// A core module not yet republished: surfaces follow their own Enabled.
	UE_LOG(LogTurboTwinSurfaces, Warning,
		TEXT("[Surfaces] project_surface_client_state unavailable — Unreal defaults fall back to each surface's Enabled: %s"),
		*Context.Error);
}

void UTurboTwinSurfaceSubsystem::HandleSurfaceSubApplied(FTTcSubscriptionEventContext /*Context*/)
{
	UE_LOG(LogTurboTwinSurfaces, Log, TEXT("[Surfaces] project_surface subscription applied."));
	bSurfaceSubApplied = true;
	BindTableDelegates();
	Reconcile();
}

void UTurboTwinSurfaceSubsystem::HandleSurfaceSubError(FTTcErrorContext Context)
{
	// Expected on a core module deployed before project surfaces. Degrade to no
	// surfaces; everything else in the session is unaffected by design.
	UE_LOG(LogTurboTwinSurfaces, Warning,
		TEXT("[Surfaces] project_surface subscription unavailable (core module not republished?) — no surfaces this session: %s"),
		*Context.Error);
	bSurfaceSubErrored = true;
}

void UTurboTwinSurfaceSubsystem::BindTableDelegates()
{
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(FString());
	if (!Conn || !Conn->Db || !Conn->Db->ProjectSurface)
	{
		return;
	}
	if (BoundConnection.Get() == Conn)
	{
		return; // already bound to this connection object
	}

	Conn->Db->ProjectSurface->OnInsert.AddDynamic(this, &UTurboTwinSurfaceSubsystem::HandleSurfaceRowChanged);
	Conn->Db->ProjectSurface->OnUpdate.AddDynamic(this, &UTurboTwinSurfaceSubsystem::HandleSurfaceRowUpdated);
	Conn->Db->ProjectSurface->OnDelete.AddDynamic(this, &UTurboTwinSurfaceSubsystem::HandleSurfaceRowChanged);
	if (Conn->Db->ProjectSurfaceClientState)
	{
		Conn->Db->ProjectSurfaceClientState->OnInsert.AddDynamic(this, &UTurboTwinSurfaceSubsystem::HandleClientStateRowChanged);
		Conn->Db->ProjectSurfaceClientState->OnUpdate.AddDynamic(this, &UTurboTwinSurfaceSubsystem::HandleClientStateRowUpdated);
		Conn->Db->ProjectSurfaceClientState->OnDelete.AddDynamic(this, &UTurboTwinSurfaceSubsystem::HandleClientStateRowChanged);
	}
	BoundConnection = Conn;

	UE_LOG(LogTurboTwinSurfaces, Log, TEXT("[Surfaces] bound to project_surface table events."));
}

void UTurboTwinSurfaceSubsystem::HandleSurfaceRowChanged(const FTTcEventContext& /*Context*/, const FTTcProjectSurfaceType& /*Row*/)
{
	Reconcile();
}

void UTurboTwinSurfaceSubsystem::HandleSurfaceRowUpdated(const FTTcEventContext& /*Context*/, const FTTcProjectSurfaceType& /*OldRow*/, const FTTcProjectSurfaceType& /*NewRow*/)
{
	Reconcile();
}

void UTurboTwinSurfaceSubsystem::HandleClientStateRowChanged(const FTTcEventContext& /*Context*/, const FTTcProjectSurfaceClientStateType& /*Row*/)
{
	Reconcile();
}

void UTurboTwinSurfaceSubsystem::HandleClientStateRowUpdated(const FTTcEventContext& /*Context*/, const FTTcProjectSurfaceClientStateType& /*OldRow*/, const FTTcProjectSurfaceClientStateType& /*NewRow*/)
{
	Reconcile();
}

void UTurboTwinSurfaceSubsystem::HandleAssetModuleConnected(UTTaDbConnection* /*Connection*/, FSpacetimeDBIdentity /*Identity*/)
{
	BindRenditionDelegates();
	Reconcile();
}

void UTurboTwinSurfaceSubsystem::BindRenditionDelegates()
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Db || !Conn->Db->MyAssetRendition)
	{
		return;
	}
	if (BoundAssetConnection.Get() == Conn)
	{
		return;
	}

	Conn->Db->MyAssetRendition->OnInsert.AddDynamic(this, &UTurboTwinSurfaceSubsystem::HandleRenditionRowChanged);
	Conn->Db->MyAssetRendition->OnUpdate.AddDynamic(this, &UTurboTwinSurfaceSubsystem::HandleRenditionRowUpdated);
	if (Conn->Db->RenditionPreference)
	{
		Conn->Db->RenditionPreference->OnInsert.AddDynamic(this, &UTurboTwinSurfaceSubsystem::HandleRenditionPreferenceChanged);
		Conn->Db->RenditionPreference->OnUpdate.AddDynamic(this, &UTurboTwinSurfaceSubsystem::HandleRenditionPreferenceUpdated);
		Conn->Db->RenditionPreference->OnDelete.AddDynamic(this, &UTurboTwinSurfaceSubsystem::HandleRenditionPreferenceChanged);
	}
	BoundAssetConnection = Conn;

	// A correction edit (the webclient's alignment tool) must move the surface
	// live, not on next session — this is the delegate 8368259a1 added for
	// exactly that, mirroring bevy's reapply_dirty_corrections.
	if (!CorrectionChangedHandle.IsValid())
	{
		const UWorld* World = GetWorld();
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		if (UTurboTwinAssetMountSubsystem* Mount =
			GameInstance ? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>() : nullptr)
		{
			CorrectionChangedHandle = Mount->OnRenditionCorrectionChanged.AddUObject(
				this, &UTurboTwinSurfaceSubsystem::HandleRenditionCorrectionChanged);
		}
	}

	UE_LOG(LogTurboTwinSurfaces, Log, TEXT("[Surfaces] bound to my_asset_rendition table events."));
}

void UTurboTwinSurfaceSubsystem::HandleRenditionRowChanged(const FTTaEventContext& /*Context*/, const FTTaAssetRenditionType& Row)
{
	// Cheap filter: only wake the reconcile for assets a surface actually uses.
	// Every twin's renditions land on this same table.
	for (const FTTcProjectSurfaceType& Surface : AllRows())
	{
		if (Surface.AssetId == Row.AssetId)
		{
			Reconcile();
			return;
		}
	}
}

void UTurboTwinSurfaceSubsystem::HandleRenditionRowUpdated(const FTTaEventContext& Context, const FTTaAssetRenditionType& /*OldRow*/, const FTTaAssetRenditionType& NewRow)
{
	HandleRenditionRowChanged(Context, NewRow);
}

void UTurboTwinSurfaceSubsystem::HandleRenditionPreferenceChanged(const FTTaEventContext& /*Context*/, const FTTaRenditionPreferenceType& /*Row*/)
{
	// Any client type's row: cheap (one reconcile per preference edit) and
	// GetFormatPriority already decides which row applies.
	Reconcile();
}

void UTurboTwinSurfaceSubsystem::HandleRenditionPreferenceUpdated(const FTTaEventContext& /*Context*/, const FTTaRenditionPreferenceType& /*OldRow*/, const FTTaRenditionPreferenceType& /*NewRow*/)
{
	Reconcile();
}

void UTurboTwinSurfaceSubsystem::HandleRenditionCorrectionChanged(int64 InAssetId, const FString& InFormat)
{
	// Re-apply in place. Deliberately NOT a reconcile: the correction is not in
	// the spec, so a respawn here would detach and reload the whole terrain for
	// what is a local transform edit. (Putting the correction in the spec is the
	// mistake that made bevy re-stream its entire terrain mid-session.)
	for (const TPair<uint64, FSpawnedSurface>& Pair : Spawned)
	{
		ASurfaceActor* Actor = Pair.Value.Actor.Get();
		if (Actor && Actor->GetAssetId() == InAssetId && Actor->GetFormat().Equals(InFormat, ESearchCase::IgnoreCase))
		{
			Actor->ApplyRenditionCorrection();
		}
	}
}

FString UTurboTwinSurfaceSubsystem::DescribeUnloadable(uint64 AssetId) const
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Db || !Conn->Db->MyAssetRendition)
	{
		return TEXT("the asset-module connection is not up yet");
	}

	const TArray<FTTaAssetRenditionType> All = Conn->Db->MyAssetRendition->Iter();
	TArray<FString> Visible;
	TArray<FString> Unpublished;
	for (const FTTaAssetRenditionType& R : All)
	{
		if (R.AssetId != AssetId)
		{
			continue;
		}
		Visible.Add(R.Format);
		if (!R.CurrentVersionId.bHasValue || R.CurrentVersionId.Value == 0)
		{
			Unpublished.Add(R.Format);
		}
	}

	if (Visible.Num() == 0)
	{
		return FString::Printf(
			TEXT("no rendition rows visible for this asset (%d row(s) in my_asset_rendition overall) — either they have not synced yet, or this UE token has no grant on the asset's scope"),
			All.Num());
	}
	if (Unpublished.Num() > 0)
	{
		return FString::Printf(TEXT("visible formats [%s], but [%s] have no published current_version_id"),
			*FString::Join(Visible, TEXT(", ")), *FString::Join(Unpublished, TEXT(", ")));
	}
	const FString* NoLoader = Visible.FindByPredicate(
		[](const FString& Format) { return !UTurboTwinAssetMountSubsystem::CanLoadRendition(Format); });
	const FString NoLoaderNote = NoLoader
		? FString::Printf(TEXT(" ('%s' has no loader in this build)"), **NoLoader)
		: FString();

	// Published, but a load of it failed in this session (NoteLoadFailed).
	TArray<FString> Failed;
	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	if (const UTurboTwinAssetMountSubsystem* Mount =
		GameInstance ? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>() : nullptr)
	{
		for (const FString& Format : Visible)
		{
			if (Mount->HasLoadFailed(static_cast<int64>(AssetId), Format))
			{
				Failed.Add(Format);
			}
		}
	}
	const FString FailedNote = Failed.Num() > 0
		? FString::Printf(TEXT(" ([%s] failed to load in this session)"), *FString::Join(Failed, TEXT(", ")))
		: FString();

	return FString::Printf(TEXT("visible formats [%s], none of which are in the unreal rendition priority and loadable by this build%s%s"),
		*FString::Join(Visible, TEXT(", ")),
		*NoLoaderNote,
		*FailedNote);
}

TArray<FTTcProjectSurfaceType> UTurboTwinSurfaceSubsystem::AllRows() const
{
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(FString());
	if (!Conn || !Conn->Db || !Conn->Db->ProjectSurface)
	{
		return TArray<FTTcProjectSurfaceType>();
	}

	// The SDK table cache IS the row store — no second copy of the rows to
	// drift out of sync with the subscription.
	TArray<FTTcProjectSurfaceType> Rows = Conn->Db->ProjectSurface->Iter();
	Rows.Sort([](const FTTcProjectSurfaceType& A, const FTTcProjectSurfaceType& B)
	{
		return A.LayerOrder != B.LayerOrder ? A.LayerOrder < B.LayerOrder : A.SurfaceId < B.SurfaceId;
	});
	return Rows;
}

TArray<FTTcProjectSurfaceType> UTurboTwinSurfaceSubsystem::Ordered() const
{
	TArray<FTTcProjectSurfaceType> Rows = AllRows();
	Rows.RemoveAll([this](const FTTcProjectSurfaceType& Row) { return !IsVisible(Row); });
	return Rows;
}

bool UTurboTwinSurfaceSubsystem::CanRender(const FTTcProjectSurfaceType& Row) const
{
	if (!ResolveFormat(Row).IsEmpty())
	{
		return true;
	}

	// Loaded already: the asset module is momentarily unreadable (socket down, or its
	// subscription re-applying), not the rendition genuinely missing. Reconcile keeps the
	// actor alive across that window, so the toggle must stay live with it.
	const FSpawnedSurface* Live = Spawned.Find(Row.SurfaceId);
	return Live && Live->Actor.IsValid();
}

bool UTurboTwinSurfaceSubsystem::IsVisible(const FTTcProjectSurfaceType& Row) const
{
	if (const bool* Override = LocalVisibility.Find(Row.SurfaceId))
	{
		return *Override;
	}
	// The project's default for Unreal ("{surface_id}:unreal" — the row key the
	// core module writes). Not found = an empty Key, so fall through.
	const UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(FString());
	if (Conn && Conn->Db && Conn->Db->ProjectSurfaceClientState)
	{
		const FTTcProjectSurfaceClientStateType Default =
			Conn->Db->ProjectSurfaceClientState->Key->Find(FString::Printf(TEXT("%llu:unreal"), Row.SurfaceId));
		if (!Default.Key.IsEmpty())
		{
			return Default.Enabled;
		}
	}
	return Row.Enabled;
}

void UTurboTwinSurfaceSubsystem::SetLocalVisible(uint64 SurfaceId, bool bVisible)
{
	LocalVisibility.Add(SurfaceId, bVisible);
	UE_LOG(LogTurboTwinSurfaces, Log,
		TEXT("[Surfaces] local override: surface %llu -> %s (this client only, no DB write)."),
		SurfaceId, bVisible ? TEXT("visible") : TEXT("hidden"));
	Reconcile();
}

void UTurboTwinSurfaceSubsystem::ClearLocalOverride(uint64 SurfaceId)
{
	if (LocalVisibility.Remove(SurfaceId) > 0)
	{
		Reconcile();
	}
}

FString UTurboTwinSurfaceSubsystem::MakeSpec(const FTTcProjectSurfaceType& Row, const FString& Format)
{
	return FString::Printf(TEXT("%llu|%s|%.7f|%.7f|%.2f|%.2f"),
		Row.AssetId, *Format,
		Row.GeoOriginLon, Row.GeoOriginLat, Row.GeoOriginAlt, Row.GeoHeadingDeg);
}

FString UTurboTwinSurfaceSubsystem::ResolveFormat(const FTTcProjectSurfaceType& Row) const
{
	const UWorld* World = GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	UTurboTwinAssetMountSubsystem* Mount =
		GameInstance ? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>() : nullptr;
	if (!Mount)
	{
		return FString();
	}

	// Never a hardcoded format list: the priority comes from the asset module's
	// rendition_preference("unreal") row, falling back to the compiled default
	// inside GetFormatPriority. A surface with no rendition this build can load
	// resolves to nothing here and is skipped: a point cloud needs the LiDAR
	// plugin, a 3dtiles rendition loads only with Cesium for Unreal enabled, and a
	// usd only with USD support. glb and gltf always load (runtime Interchange).
	TArray<FString> Priority;
	Mount->GetFormatPriority(Priority);
	const int64 AssetId = static_cast<int64>(Row.AssetId);
	return UTurboTwinAssetMountSubsystem::ChooseStoreFormat(Priority,
		[Mount, AssetId](const FString& Format) { return Mount->HasUsableRendition(AssetId, Format); },
		TurboTwinPointCloud::IsAvailable(), TurboTwinTileset::IsAvailable());
}

void UTurboTwinSurfaceSubsystem::Reconcile()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Level first: a pending startup-map travel is about to destroy this world, so the
	// rows are only counted here (GetGroundSurfaceCounts). The hold timer in
	// HandleSessionReady reconciles if the travel is abandoned.
	const UTurboTwinSubsystem* TTSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (TTSubsystem && TTSubsystem->IsStartupMapTravelPending(World))
	{
		if (!bTravelHoldLogged)
		{
			bTravelHoldLogged = true;
			UE_LOG(LogTurboTwinSurfaces, Log,
				TEXT("[Surfaces] startup map travel pending; not spawning surfaces in this world."));
		}
		return;
	}
	bTravelHoldLogged = false;

	const UTurboTwinSettings* Settings = GetDefault<UTurboTwinSettings>();
	if (Settings && !Settings->bSpawnProjectSurfaces)
	{
		DestroyAllSurfaces();
		// Still run this: the kill switch means this client renders no surfaces at
		// all, so it has no business holding the level's own vegetation hidden.
		ReconcileTerrainDecoration();
		ReconcileTerrainClip(); // closes holes cut before the switch flipped
		return;
	}

	// Not before this instance's own snapshot: rows already in the shared cache may
	// belong to the previous world's subscription, whose unsubscribe is still in
	// flight, and spawning from them destroys and respawns the ground once it lands.
	// HandleSurfaceSubApplied reconciles when the snapshot is in.
	if (!bSurfaceSubApplied)
	{
		return;
	}

	// Desired = every row we can load geometry for, REGARDLESS of visibility.
	//
	// Visibility is applied to the spawned actor further down, never by
	// spawning/despawning. A layer toggle that destroyed the actor would pay a
	// full pak re-mount and manifest re-load on every flip, and would free no
	// mesh memory doing it (UCookedMeshCache keeps the streamed packages until
	// eviction). Only an identity change earns a reload.
	//
	// Format resolution reads the asset module's rendition cache, which is EMPTY whenever
	// that socket is down or its subscription is mid-re-apply — indistinguishable, from
	// ResolveFormat's side, from "this asset has no pak". Treating the two the same is what
	// let a single dropped websocket destroy the terrain and grey out its layer toggle for
	// the rest of the session, so a loaded surface is held across the gap instead.
	UGameInstance* GameInstance = World->GetGameInstance();
	const UTurboTwinAssetMountSubsystem* Mount =
		GameInstance ? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>() : nullptr;
	const bool bRenditionsReadable = Mount && Mount->AreAssetTablesApplied();

	TMap<uint64, TPair<FTTcProjectSurfaceType, FString>> Desired;
	for (const FTTcProjectSurfaceType& Row : AllRows())
	{
		const FString Format = ResolveFormat(Row);
		if (Format.IsEmpty())
		{
			// Carry the live actor forward unchanged: same row, same format, so its spec
			// matches and the destroy pass below leaves it alone. Reconcile runs again when
			// the subscription re-applies, and a row that really did lose its rendition is
			// cleaned up then.
			const FSpawnedSurface* Live = Spawned.Find(Row.SurfaceId);
			if (!bRenditionsReadable && Live && Live->Actor.IsValid())
			{
				Desired.Add(Row.SurfaceId,
					TPair<FTTcProjectSurfaceType, FString>(Row, Live->Actor->GetFormat()));
				continue;
			}

			// Once per asset, not once per reconcile — renditions arrive on their
			// own subscription, so this would otherwise spam during bring-up.
			if (!WarnedUnloadable.Contains(Row.AssetId))
			{
				WarnedUnloadable.Add(Row.AssetId);
				UE_LOG(LogTurboTwinSurfaces, Warning,
					TEXT("[Surfaces] '%s' (%s) skipped: %s. Re-checked automatically when its renditions arrive."),
					*Row.Name, *Row.AssetRef, *DescribeUnloadable(Row.AssetId));
			}
			continue;
		}
		WarnedUnloadable.Remove(Row.AssetId);
		Desired.Add(Row.SurfaceId, TPair<FTTcProjectSurfaceType, FString>(Row, Format));
	}

	// Destroy: rows gone, hidden, unloadable, or whose spec changed. A spec
	// change is a destroy + respawn rather than an in-place edit — the mesh is
	// already attached and re-placing it means re-resolving the asset anyway.
	TArray<uint64> Stale;
	for (const TPair<uint64, FSpawnedSurface>& Pair : Spawned)
	{
		const TPair<FTTcProjectSurfaceType, FString>* Want = Desired.Find(Pair.Key);
		if (!Want || !Pair.Value.Actor.IsValid() || MakeSpec(Want->Key, Want->Value) != Pair.Value.Spec)
		{
			Stale.Add(Pair.Key);
		}
	}
	for (const uint64 StaleId : Stale)
	{
		if (FSpawnedSurface* Entry = Spawned.Find(StaleId))
		{
			if (ASurfaceActor* Actor = Entry->Actor.Get())
			{
				Actor->Destroy();
			}
			Spawned.Remove(StaleId);
		}
	}

	// Spawn: everything desired that is not already up.
	for (const TPair<uint64, TPair<FTTcProjectSurfaceType, FString>>& Pair : Desired)
	{
		if (Spawned.Contains(Pair.Key))
		{
			continue;
		}
		const FTTcProjectSurfaceType& Row = Pair.Value.Key;
		const FString& Format = Pair.Value.Value;

		// Lazy first load: never download a multi-GB terrain that has never been
		// shown. Once loaded it STAYS loaded and hiding is just a flag, so this
		// costs at most one slow toggle per surface per session.
		if (!IsVisible(Row))
		{
			continue;
		}

		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASurfaceActor* Actor = World->SpawnActor<ASurfaceActor>(
			ASurfaceActor::StaticClass(), FTransform::Identity, SpawnParams);
		if (!Actor)
		{
			UE_LOG(LogTurboTwinSurfaces, Error,
				TEXT("[Surfaces] failed to spawn actor for '%s'."), *Row.AssetRef);
			continue;
		}
#if WITH_EDITOR
		Actor->SetActorLabel(FString::Printf(TEXT("Surface_%s"), *Row.Name));
#endif
		FailedAssetLoads.Remove(static_cast<int64>(Row.AssetId)); // a new attempt; before the load, which may fail at once
		Actor->InitializeFromRow(Row, Format);

		FSpawnedSurface Entry;
		Entry.Actor = Actor;
		Entry.Spec = MakeSpec(Row, Format);
		Spawned.Add(Pair.Key, Entry);
	}

	// Visibility pass: show/hide what is already loaded. This is the toggle
	// path — no spawn, no despawn, no reload.
	int32 VisibleCount = 0;
	for (const TPair<uint64, TPair<FTTcProjectSurfaceType, FString>>& Pair : Desired)
	{
		const FSpawnedSurface* Entry = Spawned.Find(Pair.Key);
		ASurfaceActor* Actor = Entry ? Entry->Actor.Get() : nullptr;
		if (!Actor)
		{
			continue;
		}
		const bool bVisible = IsVisible(Pair.Value.Key);
		Actor->SetSurfaceVisible(bVisible);
		VisibleCount += bVisible ? 1 : 0;
	}

	UE_LOG(LogTurboTwinSurfaces, Log,
		TEXT("[Surfaces] reconciled: %d loaded (%d visible) of %d row(s)."),
		Spawned.Num(), VisibleCount, AllRows().Num());

	ReconcileTerrainDecoration();
	ReconcileTerrainClip();

	OnSurfacesChanged.Broadcast();
}

void UTurboTwinSurfaceSubsystem::ReconcileTerrainClip()
{
	// Not before this world's own snapshot: until then the level's own clipping
	// polygon, if it has one, keeps cutting as authored. Also never taken over with
	// the kill switch on from the start, since that never subscribes.
	if (!bSurfaceSubApplied)
	{
		return;
	}

	TArray<TArray<FVector2D>> Rings;
	TArray<FString> Unparsed;
	FString Key;
	for (const FTTcProjectSurfaceType& Row : AllRows())
	{
		if (!Row.ClipsGround || Row.FootprintGeojson.TrimStartAndEnd().IsEmpty() || !IsVisible(Row))
		{
			continue;
		}
		const FSpawnedSurface* Entry = Spawned.Find(Row.SurfaceId);
		const ASurfaceActor* Actor = Entry ? Entry->Actor.Get() : nullptr;
		if (!Actor || !Actor->HasGeometry())
		{
			continue; // nothing fills the hole yet; the geometry landing re-runs this
		}
		Key += FString::Printf(TEXT("%llu:%s|"), Row.SurfaceId, *Row.FootprintGeojson);
		if (!ParseFootprintRings(Row.FootprintGeojson, Rings))
		{
			Unparsed.Add(Row.Name);
		}
	}

	if (AppliedClipKey.IsSet() && AppliedClipKey.GetValue() == Key)
	{
		return;
	}
	AppliedClipKey = Key;

	for (const FString& Name : Unparsed)
	{
		UE_LOG(LogTurboTwinSurfaces, Warning,
			TEXT("[Surfaces] '%s' clips the ground but its footprint is not a usable GeoJSON Polygon/MultiPolygon — not cut."),
			*Name);
	}
	const int32 Overlays = UCoordinateConversionLibrary::SetTerrainClipFootprints(GetWorld(), Rings);
	UE_LOG(LogTurboTwinSurfaces, Log,
		TEXT("[Surfaces] terrain clip: %d footprint ring(s) on %d Cesium clipping overlay(s)."),
		Rings.Num(), Overlays);
}

bool UTurboTwinSurfaceSubsystem::ParseFootprintRings(const FString& GeoJson, TArray<TArray<FVector2D>>& OutRings)
{
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(GeoJson), Root) || !Root.IsValid())
	{
		return false;
	}
	FString Type;
	const TArray<TSharedPtr<FJsonValue>>* Coordinates = nullptr;
	if (!Root->TryGetStringField(TEXT("type"), Type) || !Root->TryGetArrayField(TEXT("coordinates"), Coordinates))
	{
		return false;
	}

	// Polygon = [exterior, hole...]; MultiPolygon = [Polygon...].
	TArray<const TArray<TSharedPtr<FJsonValue>>*> Polygons;
	if (Type == TEXT("Polygon"))
	{
		Polygons.Add(Coordinates);
	}
	else if (Type == TEXT("MultiPolygon"))
	{
		for (const TSharedPtr<FJsonValue>& Polygon : *Coordinates)
		{
			const TArray<TSharedPtr<FJsonValue>>* Rings = nullptr;
			if (Polygon.IsValid() && Polygon->TryGetArray(Rings))
			{
				Polygons.Add(Rings);
			}
		}
	}
	else
	{
		return false;
	}

	const int32 Before = OutRings.Num();
	for (const TArray<TSharedPtr<FJsonValue>>* Polygon : Polygons)
	{
		const TArray<TSharedPtr<FJsonValue>>* Exterior = nullptr;
		if (Polygon->Num() == 0 || !(*Polygon)[0].IsValid() || !(*Polygon)[0]->TryGetArray(Exterior))
		{
			continue;
		}
		TArray<FVector2D> Ring;
		for (const TSharedPtr<FJsonValue>& Position : *Exterior)
		{
			const TArray<TSharedPtr<FJsonValue>>* LonLat = nullptr;
			double Lon = 0.0, Lat = 0.0;
			if (Position.IsValid() && Position->TryGetArray(LonLat) && LonLat->Num() >= 2
				&& (*LonLat)[0]->TryGetNumber(Lon) && (*LonLat)[1]->TryGetNumber(Lat))
			{
				Ring.Emplace(Lon, Lat);
			}
		}
		// GeoJSON closes a ring by repeating its first point; a Cesium polygon closes itself.
		if (Ring.Num() > 1 && Ring[0] == Ring.Last())
		{
			Ring.Pop();
		}
		if (Ring.Num() >= 3)
		{
			OutRings.Add(MoveTemp(Ring));
		}
	}
	return OutRings.Num() > Before;
}

void UTurboTwinSurfaceSubsystem::ReconcileTerrainDecoration()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// "Enabled or visible" in the row's own terms: IsVisible() is the local
	// override layered over row.Enabled, so a webclient enable and a local panel
	// toggle both land here.
	//
	// Rows that have never LOADED still count. A pit switched off at startup never
	// spawns an actor at all (Reconcile skips the lazy first load for a hidden
	// row), and its vegetation must still be hidden rather than left floating over
	// the basemap — which is exactly the case a spawned-actor scan would miss.
	bool bAnyGround = false;
	bool bAnyVisibleGround = false;
	for (const FTTcProjectSurfaceType& Row : AllRows())
	{
		if (!Row.IsGround)
		{
			continue;
		}
		bAnyGround = true;
		if (!IsVisible(Row))
		{
			continue;
		}
		// Visible is not enough: while the terrain pak is still DOWNLOADING the
		// scatter would float over the basemap — exactly the mid-air look this
		// system exists to prevent. Decoration shows when some visible ground
		// actually has geometry (NotifyGroundTerrainReady re-runs this when it
		// lands). A ground surface that can never load keeps it hidden, by the
		// same reasoning.
		const FSpawnedSurface* Entry = Spawned.Find(Row.SurfaceId);
		const ASurfaceActor* Actor = Entry ? Entry->Actor.Get() : nullptr;
		if (Actor && Actor->HasGeometry())
		{
			bAnyVisibleGround = true;
			break;
		}
	}

	// No ground rows at all = this client knows nothing about the ground, so it
	// does not get an opinion: show. Showing an already-visible actor is a no-op,
	// and that is what makes a level opened without a project, a dropped
	// connection and the kill switch all safe — none of them can strand the
	// vegetation hidden with no way back.
	const bool bHidden = bAnyGround && !bAnyVisibleGround;

	// Full actor iteration per reconcile, which is event-driven and not
	// per-tick. Cache the tagged set if a level ever makes this show up in a
	// profile — but a cache would go stale on level streaming, so not before.
	int32 Tagged = 0;
	int32 Changed = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!IsValid(Actor) || !Actor->ActorHasTag(TerrainDecorationTag))
		{
			continue;
		}
		++Tagged;
		Changed += SetActorTreeHidden(Actor, bHidden) ? 1 : 0;
	}

	if (Changed > 0)
	{
		UE_LOG(LogTurboTwinSurfaces, Log,
			TEXT("[Surfaces] terrain decoration %s: %d of %d actor(s) tagged '%s' changed."),
			bHidden ? TEXT("hidden") : TEXT("shown"),
			Changed, Tagged, *TerrainDecorationTag.ToString());
	}
}

void UTurboTwinSurfaceSubsystem::DestroyAllSurfaces()
{
	for (TPair<uint64, FSpawnedSurface>& Pair : Spawned)
	{
		if (ASurfaceActor* Actor = Pair.Value.Actor.Get())
		{
			Actor->Destroy();
		}
	}
	Spawned.Empty();
	FailedAssetLoads.Empty();
}

bool UTurboTwinSurfaceSubsystem::AreGroundSurfacesSettled() const
{
	const UTurboTwinSettings* Settings = GetDefault<UTurboTwinSettings>();
	if (Settings && !Settings->bSpawnProjectSurfaces)
	{
		return true; // kill switch: this client never spawns surfaces
	}
	if (bSurfaceSubErrored)
	{
		return true; // module has no project_surface table: no terrain this session
	}
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(FString());
	if (!Conn)
	{
		// NOT "no surfaces ever" — the session just isn't up yet. Treating this
		// as settled let the queue's first poll (t≈0.5s of PIE, nothing connected)
		// latch the gate open and dispatch every model before the terrain: the
		// bug this check fixes. Waiting starves nothing — twins cannot resolve
		// or enqueue without the same core connection.
		return false;
	}
	if (!bSurfaceSubApplied)
	{
		return false; // snapshot not in yet — "no rows" would be a lie
	}

	int32 Settled = 0, Total = 0;
	GetGroundSurfaceCounts(Settled, Total);
	return Settled == Total;
}

void UTurboTwinSurfaceSubsystem::GetGroundSurfaceCounts(int32& OutSettled, int32& OutTotal) const
{
	OutSettled = 0;
	OutTotal = 0;
	const UTurboTwinSettings* Settings = GetDefault<UTurboTwinSettings>();
	if (Settings && !Settings->bSpawnProjectSurfaces)
	{
		return; // kill switch: rows exist but never spawn, so there is nothing to count
	}
	for (const FTTcProjectSurfaceType& Row : AllRows())
	{
		if (!Row.IsGround || !IsVisible(Row))
		{
			continue; // hidden ground never loads (lazy first load), so nothing waits on it
		}
		if (ResolveFormat(Row).IsEmpty())
		{
			continue; // no rendition this build can load (glb-only, for one); Reconcile skips it too
		}
		++OutTotal;
		const FSpawnedSurface* Entry = Spawned.Find(Row.SurfaceId);
		const ASurfaceActor* Actor = Entry ? Entry->Actor.Get() : nullptr;
		OutSettled += (Actor && Actor->IsGeometrySettled()) ? 1 : 0;
	}
}

void UTurboTwinSurfaceSubsystem::GetGroundSurfaceDownload(int64& OutBytesDone, int64& OutBytesTotal) const
{
	OutBytesDone = 0;
	OutBytesTotal = 0;
	const UTurboTwinSettings* Settings = GetDefault<UTurboTwinSettings>();
	if (Settings && !Settings->bSpawnProjectSurfaces)
	{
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
	// Same rows as GetGroundSurfaceCounts.
	for (const FTTcProjectSurfaceType& Row : AllRows())
	{
		if (!Row.IsGround || !IsVisible(Row) || ResolveFormat(Row).IsEmpty())
		{
			continue;
		}
		const int64 AssetId = static_cast<int64>(Row.AssetId);
		const int64 Size = Mount->GetPakSizeBytes(AssetId);
		if (Size <= 0)
		{
			continue;
		}
		OutBytesTotal += Size;
		const FSpawnedSurface* Entry = Spawned.Find(Row.SurfaceId);
		const ASurfaceActor* Actor = Entry ? Entry->Actor.Get() : nullptr;
		const float Progress = Mount->GetDownloadProgress(AssetId);
		if (Actor && Actor->IsGeometrySettled())
		{
			OutBytesDone += Size;
		}
		else if (Progress > 0.f)
		{
			OutBytesDone += static_cast<int64>(static_cast<double>(Size) * FMath::Min(Progress, 1.f));
		}
		// IsPakCached stats a file on every poll for a row with no download
		// under way (the bootstrap world holds its surfaces); cache it per asset if a
		// project ever has many ground rows.
		else if (Mount->IsPakCached(AssetId))
		{
			OutBytesDone += Size;
		}
	}
}

void UTurboTwinSurfaceSubsystem::NotifyGroundTerrainReady(uint64 SurfaceId)
{
	UE_LOG(LogTurboTwinSurfaces, Log,
		TEXT("[Surfaces] ground surface %llu is now traceable — scheduling twin re-clamp."), SurfaceId);

	// The ground geometry just landed — decoration gates on that, not on rows.
	ReconcileTerrainDecoration();

	OnGroundTerrainReady.Broadcast();

	// Next tick, not inline: the ground's collision was set up this frame, and a
	// burst of mesh-landed notifications (several surfaces, or land + re-show)
	// should cost one sweep, not one per event.
	if (bReclampScheduled)
	{
		return;
	}
	bReclampScheduled = true;
	GetWorld()->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			bReclampScheduled = false;
			ReclampTwinsToTerrain();
		}));
}

void UTurboTwinSurfaceSubsystem::HandleSurfaceLoadFailed(int64 InAssetId, const FString& InFormat)
{
	FailedAssetLoads.Add(InAssetId);

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Next tick: this runs inside the surface actor's own load callback, and
	// Reconcile may destroy that actor. A permanent failure was noted already
	// (ResolveInFlight, or the actor's manifest callback), so ResolveFormat skips
	// that format, the spec changes and the surface respawns on the next one; with
	// none left, Reconcile skips the row with its once-per-asset warning. A transient
	// failure was not noted: the spec is unchanged and the actor stays as it is.
	World->GetTimerManager().SetTimerForNextTick(this, &UTurboTwinSurfaceSubsystem::Reconcile);
}

void UTurboTwinSurfaceSubsystem::ReclampTwinsToTerrain()
{
	int32 Count = 0;
	for (TActorIterator<ATwinActor> It(GetWorld()); It; ++It)
	{
		It->ReclampToTerrain();
		++Count;
	}
	UE_LOG(LogTurboTwinSurfaces, Log,
		TEXT("[Surfaces] re-clamped %d twin(s) after ground terrain became available."), Count);
}
