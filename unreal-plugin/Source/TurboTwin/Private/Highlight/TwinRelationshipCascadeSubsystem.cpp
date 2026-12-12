// Copyright 2026 Arvikasoft.

#include "Highlight/TwinRelationshipCascadeSubsystem.h"
#include "Highlight/TwinHighlightSubsystem.h"
#include "TurboTwinToolsFrameworkSubsystem.h"
#include "TurboTwinSubsystem.h"
#include "TwinActor.h"
#include "STDBConnectionManager.h"
#include "Helpers/STDBHelperUtilities.h"
#include "ModuleBindings/Tables/TTcRelationshipCascadeRuleTable.g.h"
#include "ModuleBindings/Types/TTcCascadeDirectionType.g.h"
#include "ModuleBindings/Types/TTcCascadeEffectType.g.h"
#include "ModuleBindings/Types/TTcCascadeTriggerType.g.h"
#include "ModuleBindings/Types/TTcRgbaColorType.g.h"
#include "Helpers/DtdlHelperFunctionLibrary.h"
#include "Components/TwinVisualModelComponent.h"
#include "System/TurboTwinPointCloud.h"
#include "Components/MeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogTwinCascade, Log, All);

namespace
{
	/**
	 * True if any mesh renders through Nanite: it carries Nanite data and its component
	 * has not opted out (bDisallowNanite, or bForceDisableNanite as set by
	 * tt.CookedMesh.DisableNanite=1); an opted-out component renders the non-Nanite
	 * proxy, where the wireframe material works. Checks the mesh data and the flags,
	 * not the current materials, so a target already slot-swapped to a translucent
	 * MID still counts.
	 */
	bool HasNaniteMesh(const TArray<UMeshComponent*>& Meshes)
	{
		const auto RendersNanite = [](const auto* Comp)
		{
			return Comp->HasValidNaniteData() && !Comp->IsDisallowNanite() && !Comp->IsForceDisableNanite();
		};
		return Meshes.ContainsByPredicate([&RendersNanite](const UMeshComponent* MeshComp)
		{
			if (const UStaticMeshComponent* StaticComp = Cast<UStaticMeshComponent>(MeshComp))
			{
				return RendersNanite(StaticComp);
			}
			if (const USkinnedMeshComponent* SkinnedComp = Cast<USkinnedMeshComponent>(MeshComp))
			{
				return RendersNanite(SkinnedComp);
			}
			return false;
		});
	}

}

namespace TwinSlotSwap
{
	/** Swap every material slot of a mesh component to a single MID. */
	void SwapAllSlotsToMID(UMeshComponent* MeshComp, UMaterialInstanceDynamic* SwapMID)
	{
		if (!MeshComp) return;
		const int32 NumSlots = MeshComp->GetNumMaterials();
		for (int32 SlotIdx = 0; SlotIdx < NumSlots; ++SlotIdx)
		{
			MeshComp->SetMaterial(SlotIdx, SwapMID);
		}
	}

	/** The material @p MeshComp draws during @p State's swap: the point cloud fade for a cloud. */
	UMaterialInstanceDynamic* SwapMIDFor(const UMeshComponent* MeshComp, const FSlotSwapTargetState& State)
	{
		return TurboTwinPointCloud::IsCloudComponent(MeshComp) ? State.ActivePointCloudMID.Get() : State.ActiveSwapMID.Get();
	}

	/** Swap @p MeshComp's slots to its material for @p State, or leave it when it has none it can draw. */
	bool ApplySwap(UMeshComponent* MeshComp, const FSlotSwapTargetState& State)
	{
		UMaterialInstanceDynamic* SwapMID = SwapMIDFor(MeshComp, State);
		if (!MeshComp || !SwapMID || TurboTwinPointCloud::RefusesMaterial(MeshComp, SwapMID))
		{
			return false;
		}
		SwapAllSlotsToMID(MeshComp, SwapMID);
		return true;
	}

	/**
	 * Snapshot @p MeshComp's slots into @p State, then swap them. False, with nothing changed, for a
	 * component without slots or with no material it can draw for this swap (a point cloud under a
	 * Wireframe swap). A cloud's snapshot is its assigned material, not the internal instance that
	 * GetMaterial returns, so the restore puts it back exactly.
	 */
	bool SnapshotAndSwap(UMeshComponent* MeshComp, FSlotSwapTargetState& State)
	{
		const int32 NumSlots = MeshComp ? MeshComp->GetNumMaterials() : 0;
		UMaterialInstanceDynamic* SwapMID = NumSlots > 0 ? SwapMIDFor(MeshComp, State) : nullptr;
		if (!SwapMID || TurboTwinPointCloud::RefusesMaterial(MeshComp, SwapMID))
		{
			if (NumSlots > 0)
			{
				UE_LOG(LogTwinCascade, Verbose, TEXT("%s: left as is, no material it can draw for this swap."), *MeshComp->GetName());
			}
			return false;
		}
		FCachedMeshMaterials& Cached = State.OriginalMaterials.AddDefaulted_GetRef();
		Cached.MeshComp = MeshComp;
		if (TurboTwinPointCloud::IsCloudComponent(MeshComp))
		{
			Cached.OriginalMaterials.Add(TurboTwinPointCloud::GetAssignedMaterial(*MeshComp));
		}
		else
		{
			Cached.OriginalMaterials.Reserve(NumSlots);
			for (int32 SlotIdx = 0; SlotIdx < NumSlots; ++SlotIdx)
			{
				Cached.OriginalMaterials.Add(MeshComp->GetMaterial(SlotIdx));
			}
		}
		SwapAllSlotsToMID(MeshComp, SwapMID);
		return true;
	}

	/** Restore the true original per-slot materials snapshotted in a slot-swap target state. */
	void RestoreSlotSwapState(const FSlotSwapTargetState& State)
	{
		for (const FCachedMeshMaterials& Cached : State.OriginalMaterials)
		{
			UMeshComponent* MeshComp = Cached.MeshComp.Get();
			if (!MeshComp)
			{
				continue;
			}
			// Guard against a mesh whose slot count changed between apply and clear.
			const int32 NumSlots = FMath::Min(MeshComp->GetNumMaterials(), Cached.OriginalMaterials.Num());
			for (int32 SlotIdx = 0; SlotIdx < NumSlots; ++SlotIdx)
			{
				MeshComp->SetMaterial(SlotIdx, Cached.OriginalMaterials[SlotIdx]);
			}
		}
	}

	void RefreshSwap(FSlotSwapTargetState& State, const TArray<UMeshComponent*>& Meshes)
	{
		State.OriginalMaterials.RemoveAll([](const FCachedMeshMaterials& Cached) { return !Cached.MeshComp.IsValid(); });
		TSet<const UMeshComponent*> Known;
		for (const FCachedMeshMaterials& Cached : State.OriginalMaterials)
		{
			Known.Add(Cached.MeshComp.Get());
		}
		for (UMeshComponent* MeshComp : Meshes)
		{
			if (!Known.Contains(MeshComp))
			{
				SnapshotAndSwap(MeshComp, State);
			}
		}
	}

	UMaterialInstanceDynamic* MakePointCloudFadeMID(const UMaterialInstanceDynamic* SwapMID, const UMaterialInterface* TransparentBase,
		UMaterialInterface* FadeMaterial, UObject* Outer)
	{
		// Only a Transparent swap fades clouds. A Wireframe swap (another parent) leaves them as they
		// are, and a colour override fades them at the swap's opacity but keeps their own colours:
		// the fade material has no Color parameter.
		if (!SwapMID || !TransparentBase || !FadeMaterial || SwapMID->Parent != TransparentBase)
		{
			return nullptr;
		}
		UMaterialInstanceDynamic* FadeMID = UMaterialInstanceDynamic::Create(FadeMaterial, Outer);
		float Opacity = 1.f;
		if (FadeMID && SwapMID->GetScalarParameterValue(FName(TEXT("Opacity")), Opacity))
		{
			FadeMID->SetScalarParameterValue(TEXT("Opacity"), Opacity);
		}
		return FadeMID;
	}
}

using namespace TwinSlotSwap;

namespace
{
	/** Restore the original visibility snapshotted in a hide target state. */
	void RestoreHideState(const FHideTargetState& State)
	{
		if (AActor* VisualActor = State.VisualModelActor.Get())
		{
			VisualActor->SetActorHiddenInGame(!State.bWasVisible);
		}
	}
}

void UTwinRelationshipCascadeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// NOTE: Delegate binding is deferred to OnWorldBeginPlay because UWorldSubsystem
	// Initialize ordering is not guaranteed — the Highlight and ToolsFramework subsystems
	// may not exist yet at this point. Binding here was silently failing.
	UE_LOG(LogTwinCascade, Log, TEXT("TwinRelationshipCascadeSubsystem initialized (binding deferred to OnWorldBeginPlay)"));
}

void UTwinRelationshipCascadeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	// Bind to highlight subsystem
	if (UTwinHighlightSubsystem* HighlightSub = InWorld.GetSubsystem<UTwinHighlightSubsystem>())
	{
		HighlightCreatedHandle = HighlightSub->OnHighlightCreated.AddUObject(
			this, &UTwinRelationshipCascadeSubsystem::OnHighlightCreated);
		HighlightClearedHandle = HighlightSub->OnHighlightCleared.AddUObject(
			this, &UTwinRelationshipCascadeSubsystem::OnHighlightCleared);
		UE_LOG(LogTwinCascade, Log, TEXT("Bound to UTwinHighlightSubsystem (world=%s)"), *InWorld.GetName());
	}
	else
	{
		UE_LOG(LogTwinCascade, Error,
			TEXT("UTwinHighlightSubsystem not found in world '%s' — Highlight-triggered cascades will NOT fire"),
			*InWorld.GetName());
	}

	// Bind to selection subsystem
	if (UTurboTwinToolsFrameworkSubsystem* ToolsSub = InWorld.GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
	{
		SelectionModifiedHandle = ToolsSub->OnSelectionModified.AddUObject(
			this, &UTwinRelationshipCascadeSubsystem::OnSelectionModified);
		UE_LOG(LogTwinCascade, Log, TEXT("Bound to UTurboTwinToolsFrameworkSubsystem (world=%s)"), *InWorld.GetName());
	}
	else
	{
		UE_LOG(LogTwinCascade, Error,
			TEXT("UTurboTwinToolsFrameworkSubsystem not found in world '%s' — Select-triggered cascades will NOT fire"),
			*InWorld.GetName());
	}

	// Bind to TurboTwin session-ready for Spacetime rule loading
	if (UTurboTwinSubsystem* TTSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
	{
		TTSubsystem->OnSessionReady.AddDynamic(this, &UTwinRelationshipCascadeSubsystem::HandleSessionReady);
		UE_LOG(LogTwinCascade, Log, TEXT("Bound to UTurboTwinSubsystem::OnSessionReady for cascade rule loading"));

		// This is a per-world subsystem: when the project map arrives by travel after
		// the session came up (startup map -> project map), OnSessionReady has already
		// fired and ActiveRules would stay empty forever. Catch up now.
		if (TTSubsystem->IsSessionReady() && FSTDBHelperUtilities::GetCoreConnection(FString()))
		{
			UE_LOG(LogTwinCascade, Log, TEXT("Session already up at world start, loading cascade rules now"));
			HandleSessionReady(TTSubsystem->GetCurrentConnectionName());
		}
	}
	else
	{
		UE_LOG(LogTwinCascade, Error, TEXT("UTurboTwinSubsystem not found — cascade rules will NOT load from Spacetime"));
	}
}

void UTwinRelationshipCascadeSubsystem::Deinitialize()
{
	// Unbind delegates
	if (UTwinHighlightSubsystem* HighlightSub = GetWorld()->GetSubsystem<UTwinHighlightSubsystem>())
	{
		HighlightSub->OnHighlightCreated.Remove(HighlightCreatedHandle);
		HighlightSub->OnHighlightCleared.Remove(HighlightClearedHandle);
	}

	if (UTurboTwinToolsFrameworkSubsystem* ToolsSub = GetWorld()->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
	{
		ToolsSub->OnSelectionModified.Remove(SelectionModifiedHandle);
	}

	if (UTurboTwinSubsystem* TTSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
	{
		TTSubsystem->OnSessionReady.RemoveDynamic(this, &UTwinRelationshipCascadeSubsystem::HandleSessionReady);
	}

	// Clear all active cascades (each ClearCascadedEffect releases its shared
	// slot-swap / hide reference).
	for (auto& Pair : HighlightCascades)
	{
		ClearCascadeGroup(Pair.Value);
	}
	HighlightCascades.Empty();

	for (auto& Pair : SelectionCascades)
	{
		ClearCascadeGroup(Pair.Value);
	}
	SelectionCascades.Empty();

	// Cancel command-fade timers and release their slot-swap references.
	UWorld* World = GetWorld();
	for (auto& Pair : CommandTransparencies)
	{
		if (World)
		{
			World->GetTimerManager().ClearTimer(Pair.Value);
		}
		ReleaseSlotSwap(Pair.Key);
	}
	CommandTransparencies.Empty();
	if (World)
	{
		World->GetTimerManager().ClearTimer(SlotSwapRefreshTimer);
	}

	// Defensive teardown: this subsystem mutates world state (material slots, actor
	// visibility) that outlives its bookkeeping, so always restore it here. With
	// balanced acquire/release the stores are already empty; any leftover entry is a
	// refcount imbalance (caught loudly in dev via ensureMsgf) that we still restore.
	ensureMsgf(SlotSwapTargets.Num() == 0 && HideTargets.Num() == 0,
		TEXT("TwinRelationshipCascadeSubsystem: %d slot-swap and %d hide target(s) still referenced at teardown (acquire/release imbalance)"),
		SlotSwapTargets.Num(), HideTargets.Num());

	for (const auto& Pair : SlotSwapTargets)
	{
		RestoreSlotSwapState(Pair.Value);
	}
	SlotSwapTargets.Empty();

	for (const auto& Pair : HideTargets)
	{
		RestoreHideState(Pair.Value);
	}
	HideTargets.Empty();

	Super::Deinitialize();
}

void UTwinRelationshipCascadeSubsystem::SetCommandTransparency(const FString& TwinId, float Opacity, float DurationSeconds)
{
	// Re-apply cleanly if this command already faded the twin: releases the
	// command's own slot-swap reference (cascade references on the same twin are
	// untouched), then re-acquires below at the new opacity.
	ClearCommandTransparency(TwinId);

	const float ClampedOpacity = FMath::Clamp(Opacity, 0.0f, 1.0f);

	// Build a command-owned transparent MID (opacity-only override), then take a
	// reference on the same shared slot-swap store cascade fades use.
	UMaterialInstanceDynamic* SwapMID =
		MakeTransparentSwapMID(/*bOverrideOpacity*/ true, ClampedOpacity, /*bOverrideColor*/ false, FLinearColor::White);
	if (!SwapMID || !AcquireSlotSwap(TwinId, SwapMID))
	{
		// Base material unset, or twin not in scene / no meshes — nothing to track.
		UE_LOG(LogTwinCascade, Verbose,
			TEXT("SetCommandTransparency: no effect applied to twin '%s' (opacity=%.2f)"), *TwinId, ClampedOpacity);
		return;
	}

	FTimerHandle ClearTimer;
	if (DurationSeconds > 0.0f)
	{
		if (UWorld* World = GetWorld())
		{
			FTimerDelegate TimerDel;
			TimerDel.BindWeakLambda(this, [this, TwinId]()
			{
				// Pass a copy: ClearCommandTransparency clears this very timer, which
				// destroys the lambda and its captured TwinId while the call is running.
				ClearCommandTransparency(FString(TwinId));
			});
			World->GetTimerManager().SetTimer(ClearTimer, TimerDel, DurationSeconds, false);
		}
	}

	CommandTransparencies.Add(TwinId, ClearTimer);

	UE_LOG(LogTwinCascade, Log,
		TEXT("SetCommandTransparency: faded twin '%s' to opacity %.2f (%s)"),
		*TwinId, ClampedOpacity,
		DurationSeconds > 0.0f ? *FString::Printf(TEXT("%.1fs"), DurationSeconds) : TEXT("indefinite"));
}

void UTwinRelationshipCascadeSubsystem::ClearCommandTransparency(const FString& TwinId)
{
	FTimerHandle* ClearTimer = CommandTransparencies.Find(TwinId);
	if (!ClearTimer)
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(*ClearTimer);
	}

	// Drop the tracking entry first, then release the command's reference into the
	// shared slot-swap store (restores the twin only if no cascade still holds it).
	CommandTransparencies.Remove(TwinId);
	ReleaseSlotSwap(TwinId);

	UE_LOG(LogTwinCascade, Log, TEXT("ClearCommandTransparency: released command fade on twin '%s'"), *TwinId);
}

// --- Spacetime Table Subscription ---

void UTwinRelationshipCascadeSubsystem::HandleSessionReady(const FString& ConnectionName)
{
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(FString());
	if (!Conn || !Conn->Db)
	{
		UE_LOG(LogTwinCascade, Error, TEXT("HandleSessionReady: Core connection not resolved from helper"));
		return;
	}

	// Load initial rules from the table cache
	RebuildActiveRules();

	// Bind table events for live updates, once per connection object. A once-only flag
	// left them on a dead connection: the startup level opens the session, this world
	// binds to it, then the login widget's AutoConnect replaces the core connection, so
	// a rule edit only showed after a reconnect (same pattern as UeProjectConfig).
	if (BoundConnection.Get() != Conn && Conn->Db->RelationshipCascadeRule)
	{
		Conn->Db->RelationshipCascadeRule->OnInsert.AddDynamic(
			this, &UTwinRelationshipCascadeSubsystem::HandleCascadeRuleInsert);
		Conn->Db->RelationshipCascadeRule->OnUpdate.AddDynamic(
			this, &UTwinRelationshipCascadeSubsystem::HandleCascadeRuleUpdate);
		Conn->Db->RelationshipCascadeRule->OnDelete.AddDynamic(
			this, &UTwinRelationshipCascadeSubsystem::HandleCascadeRuleDelete);
		BoundConnection = Conn;
		UE_LOG(LogTwinCascade, Log, TEXT("Bound to RelationshipCascadeRule table events"));
	}
}

void UTwinRelationshipCascadeSubsystem::HandleCascadeRuleInsert(
	const FTTcEventContext& Context, const FTTcRelationshipCascadeRuleType& NewRow)
{
	RebuildActiveRules();
}

void UTwinRelationshipCascadeSubsystem::HandleCascadeRuleUpdate(
	const FTTcEventContext& Context, const FTTcRelationshipCascadeRuleType& OldRow,
	const FTTcRelationshipCascadeRuleType& NewRow)
{
	RebuildActiveRules();
}

void UTwinRelationshipCascadeSubsystem::HandleCascadeRuleDelete(
	const FTTcEventContext& Context, const FTTcRelationshipCascadeRuleType& DeletedRow)
{
	RebuildActiveRules();
}

void UTwinRelationshipCascadeSubsystem::RebuildActiveRules()
{
	ActiveRules.Empty();

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(FString());
	if (!Conn || !Conn->Db || !Conn->Db->RelationshipCascadeRule) return;

	TArray<FTTcRelationshipCascadeRuleType> Rows = Conn->Db->RelationshipCascadeRule->Iter();
	ActiveRules.Reserve(Rows.Num());

	for (const FTTcRelationshipCascadeRuleType& Row : Rows)
	{
		ActiveRules.Add(MarshalCascadeRule(Row));
	}

	UE_LOG(LogTwinCascade, Log, TEXT("Loaded %d cascade rules from Spacetime"), ActiveRules.Num());
}

FCascadeRule UTwinRelationshipCascadeSubsystem::MarshalCascadeRule(const FTTcRelationshipCascadeRuleType& Row)
{
	FCascadeRule Rule;
	Rule.RelationshipName = Row.RelationshipName;
	Rule.TriggerDtmi = Row.TriggerDtmi.bHasValue ? Row.TriggerDtmi.Value : FString();
	Rule.Opacity = Row.Opacity;
	Rule.bUseOverrideOpacity = Row.UseOverrideOpacity;
	Rule.OverrideColor = FLinearColor(Row.OverrideColor.R, Row.OverrideColor.G, Row.OverrideColor.B, Row.OverrideColor.A);
	Rule.bUseOverrideColor = Row.UseOverrideColor;
	Rule.MaxDepth = Row.MaxDepth;

	// Direction
	switch (Row.Direction)
	{
	case ETTcCascadeDirectionType::All:      Rule.Direction = ERelationshipTargetingType::All; break;
	case ETTcCascadeDirectionType::Outgoing: Rule.Direction = ERelationshipTargetingType::Outgoing; break;
	case ETTcCascadeDirectionType::Incoming: Rule.Direction = ERelationshipTargetingType::Incoming; break;
	// No relationship is followed. Direction keeps a value only because the DTDL
	// targeting enum has no "self"; EvaluateCascadeRules branches on bSelfOnly.
	case ETTcCascadeDirectionType::SelfOnly: Rule.Direction = ERelationshipTargetingType::All; Rule.bSelfOnly = true; break;
	}

	// Effect
	switch (Row.Effect)
	{
	case ETTcCascadeEffectType::Transparent: Rule.Effect = ECascadeEffect::Transparent; break;
	case ETTcCascadeEffectType::Highlight:   Rule.Effect = ECascadeEffect::Highlight; break;
	case ETTcCascadeEffectType::Hide:        Rule.Effect = ECascadeEffect::Hide; break;
	case ETTcCascadeEffectType::Wireframe:   Rule.Effect = ECascadeEffect::Wireframe; break;
	}

	// Triggers
	Rule.Triggers.Reserve(Row.Triggers.Num());
	for (const ETTcCascadeTriggerType& Trigger : Row.Triggers)
	{
		switch (Trigger)
		{
		case ETTcCascadeTriggerType::Highlight: Rule.Triggers.Add(ECascadeTrigger::Highlight); break;
		case ETTcCascadeTriggerType::Select:    Rule.Triggers.Add(ECascadeTrigger::Select); break;
		}
	}

	return Rule;
}

// --- Trigger Handlers ---

void UTwinRelationshipCascadeSubsystem::OnHighlightCreated(int32 Handle, const FString& TwinId)
{
	// Cascaded highlights never reach here: ApplyHighlightEffect sets bSuppressCascade.
	FCascadeGroup Group = EvaluateCascadeRules(TwinId, ECascadeTrigger::Highlight);
	if (Group.Effects.Num() > 0)
	{
		HighlightCascades.Add(Handle, MoveTemp(Group));
		UE_LOG(LogTwinCascade, Log, TEXT("Created %d cascade effects for highlight %d on twin '%s'"),
			HighlightCascades[Handle].Effects.Num(), Handle, *TwinId);
	}
}

void UTwinRelationshipCascadeSubsystem::OnHighlightCleared(int32 Handle, const FString& TwinId)
{
	if (FCascadeGroup* Group = HighlightCascades.Find(Handle))
	{
		UE_LOG(LogTwinCascade, Log, TEXT("Clearing %d cascade effects for highlight %d"),
			Group->Effects.Num(), Handle);
		ClearCascadeGroup(*Group);
		HighlightCascades.Remove(Handle);
	}
}

void UTwinRelationshipCascadeSubsystem::OnSelectionModified(UTurboTwinToolsFrameworkSubsystem* ToolsSub)
{
	if (!ToolsSub) return;

	// Build current selected twin ID set
	TSet<FString> CurrentSelectedTwinIds;
	for (AActor* Actor : ToolsSub->GetSelection())
	{
		if (ATwinActor* TwinActor = Cast<ATwinActor>(Actor))
		{
			CurrentSelectedTwinIds.Add(TwinActor->GetTwinId());
		}
	}

	// Clear cascades for deselected twins
	TArray<FString> ToRemove;
	for (auto& Pair : SelectionCascades)
	{
		if (!CurrentSelectedTwinIds.Contains(Pair.Key))
		{
			ClearCascadeGroup(Pair.Value);
			ToRemove.Add(Pair.Key);
		}
	}
	for (const FString& Key : ToRemove)
	{
		SelectionCascades.Remove(Key);
	}

	// Create cascades for newly selected twins
	for (const FString& TwinId : CurrentSelectedTwinIds)
	{
		if (!PreviousSelectedTwinIds.Contains(TwinId) && !SelectionCascades.Contains(TwinId))
		{
			FCascadeGroup Group = EvaluateCascadeRules(TwinId, ECascadeTrigger::Select);
			if (Group.Effects.Num() > 0)
			{
				UE_LOG(LogTwinCascade, Log, TEXT("Created %d cascade effects for selection on twin '%s'"),
					Group.Effects.Num(), *TwinId);
				SelectionCascades.Add(TwinId, MoveTemp(Group));
			}
			else
			{
				UE_LOG(LogTwinCascade, Verbose, TEXT("No cascade effects produced for selection on twin '%s'"), *TwinId);
			}
		}
	}

	PreviousSelectedTwinIds = MoveTemp(CurrentSelectedTwinIds);
}

// --- Core Logic ---

FCascadeGroup UTwinRelationshipCascadeSubsystem::EvaluateCascadeRules(
	const FString& TriggerTwinId, ECascadeTrigger ActiveTrigger)
{
	FCascadeGroup Group;

	if (ActiveRules.Num() == 0)
	{
		return Group;
	}

	// Resolve the trigger twin's DTMI for specificity scoring
	FString TriggerDtmi;
	if (ATwinActor* TriggerActor = ResolveTwinActor(TriggerTwinId))
	{
		bool bSuccess = false;
		FTTcDigitalTwinType TwinData = TriggerActor->GetTwinData(bSuccess);
		if (bSuccess)
		{
			TriggerDtmi = TwinData.Dtmi;
		}
	}

	// --- DTMI Specificity: group by (RelationshipName, Direction), keep best match ---

	// Key: "RelationshipName|Direction"
	struct FScoredRule
	{
		const FCascadeRule* Rule;
		int32 Score;
	};
	TMap<FString, FScoredRule> BestRulePerGroup;

	for (const FCascadeRule& Rule : ActiveRules)
	{
		// Filter by trigger type
		if (!Rule.Triggers.Contains(ActiveTrigger))
		{
			continue;
		}

		// Score DTMI specificity
		const int32 Score = GetDtmiMatchDepth(TriggerDtmi, Rule.TriggerDtmi);
		if (Score < 0)
		{
			continue; // No match — rule's TriggerDtmi doesn't cover this twin
		}

		// Group key
		// bSelfOnly is part of the key: a SelfOnly rule maps to Direction All and must
		// never share a group with a relationship rule.
		const FString GroupKey = FString::Printf(TEXT("%s|%d|%d"), *Rule.RelationshipName, (int32)Rule.Direction, Rule.bSelfOnly ? 1 : 0);

		// Keep highest score per group (first wins on tie)
		if (FScoredRule* Existing = BestRulePerGroup.Find(GroupKey))
		{
			if (Score > Existing->Score)
			{
				Existing->Rule = &Rule;
				Existing->Score = Score;
			}
		}
		else
		{
			BestRulePerGroup.Add(GroupKey, FScoredRule{ &Rule, Score });
		}
	}

	// --- Evaluate only the winning rules ---

	for (const auto& Pair : BestRulePerGroup)
	{
		const FCascadeRule& Rule = *Pair.Value.Rule;

		// Traverse relationships to find target twins
		TSet<FString> Visited;
		Visited.Add(TriggerTwinId);
		TArray<FString> TargetTwinIds;

		if (Rule.bSelfOnly)
		{
			// The one case where the trigger twin is a target: the rule restyles it.
			TargetTwinIds.Add(TriggerTwinId);
		}
		else
		{
			TraverseRelationships(TriggerTwinId, Rule, Visited, 0, TargetTwinIds);
		}

		if (TargetTwinIds.Num() == 0)
		{
			UE_LOG(LogTwinCascade, Log,
				TEXT("Rule '%s' (dir=%d, dtmi='%s', score=%d) matched trigger on '%s' but found no related twins"),
				*Rule.RelationshipName, (int32)Rule.Direction, *Rule.TriggerDtmi, Pair.Value.Score, *TriggerTwinId);
			continue;
		}

		UE_LOG(LogTwinCascade, Verbose,
			TEXT("Rule '%s' (dir=%d, dtmi='%s', score=%d) found %d target twin(s) from trigger '%s'"),
			*Rule.RelationshipName, (int32)Rule.Direction, *Rule.TriggerDtmi, Pair.Value.Score,
			TargetTwinIds.Num(), *TriggerTwinId);

		// Determine color for Highlight/Wireframe
		const FLinearColor Color = Rule.bUseOverrideColor ? Rule.OverrideColor : FLinearColor::White;

		// Apply effects to all target twins
		for (const FString& TargetId : TargetTwinIds)
		{
			FCascadedEffect Effect;
			switch (Rule.Effect)
			{
			case ECascadeEffect::Transparent:
				Effect = ApplyTransparentEffect(TargetId, Rule);
				break;
			case ECascadeEffect::Highlight:
				Effect = ApplyHighlightEffect(TargetId, Color);
				break;
			case ECascadeEffect::Hide:
				Effect = ApplyHideEffect(TargetId);
				break;
			case ECascadeEffect::Wireframe:
				// Nanite ignores the material Wireframe flag and drops translucency, so
				// a Nanite target gets the Highlight glow (as the web viewer does) only when the
				// configured material cannot draw on it. A Nanite-safe material (an opaque or
				// masked grid) keeps the slot swap. Real edges on Nanite would need a stencil
				// edge pass (the PP_SelectionOutline pattern).
				if (!WireframeMaterialRendersOnNanite(GetWireframeBaseMaterial())
					&& HasNaniteMesh(GetVisualModelMeshes(ResolveTwinActor(TargetId))))
				{
					static bool bLoggedNaniteWireframe = false;
					if (!bLoggedNaniteWireframe)
					{
						bLoggedNaniteWireframe = true;
						UE_LOG(LogTwinCascade, Log, TEXT("Wireframe cascade renders as Highlight on Nanite meshes: CascadeWireframeMaterial is unset, uses the Wireframe flag or is translucent"));
					}
					Effect = ApplyHighlightEffect(TargetId, Color);
				}
				else
				{
					Effect = ApplyWireframeEffect(TargetId, Rule);
				}
				break;
			}

			if (!Effect.TwinId.IsEmpty())
			{
				Group.Effects.Add(MoveTemp(Effect));
			}
		}
	}

	return Group;
}

int32 UTwinRelationshipCascadeSubsystem::GetDtmiMatchDepth(
	const FString& TwinDtmi, const FString& RuleDtmi) const
{
	// Global rule (empty TriggerDtmi) matches everything
	if (RuleDtmi.IsEmpty())
	{
		return 0;
	}

	// Exact match
	if (RuleDtmi == TwinDtmi)
	{
		return INT32_MAX;
	}

	// Check ancestor chain. GetModelAncestors uses the default connection when
	// passed an empty name (FSTDBHelperUtilities falls back to the backend's current).
	TArray<FString> Ancestors = UDtdlHelperFunctionLibrary::GetModelAncestors(TwinDtmi);
	const int32 AncestorIdx = Ancestors.IndexOfByKey(RuleDtmi);
	if (AncestorIdx != INDEX_NONE)
	{
		// Higher score for closer ancestors (Ancestors.Num() - Index)
		return Ancestors.Num() - AncestorIdx;
	}

	// No match
	return -1;
}

void UTwinRelationshipCascadeSubsystem::TraverseRelationships(
	const FString& StartTwinId,
	const FCascadeRule& Rule,
	TSet<FString>& Visited,
	int32 CurrentDepth,
	TArray<FString>& OutTargetTwinIds)
{
	// Breadth-first over the shared Visited set. The previous depth-first walk
	// could mark a twin visited along a LONG path at a depth where its own
	// neighbours were no longer expanded, then skip the SHORT path that would
	// have expanded them, so twins two hops away went missing depending on
	// relationship iteration order (any diamond-shaped graph at a finite
	// MaxDepth >= 1). BFS reaches every twin at its shortest depth first, which
	// makes the depth cut exact. Semantics otherwise unchanged: MaxDepth 0 =
	// direct neighbours only, N = N + 1 hops, -1 = unlimited. The bevy viewer's
	// `cascade_targets` (bevy-client/src/plugins/cascade_rules.rs) is the same
	// walk; its unit tests are the fixture numbers this must match.
	TArray<TPair<FString, int32>> Queue;
	Queue.Emplace(StartTwinId, CurrentDepth);
	Visited.Add(StartTwinId);

	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		// Copies: Queue may reallocate when neighbours are appended below.
		const FString TwinId = Queue[Head].Key;
		const int32 Depth = Queue[Head].Value;

		// Depth check: MaxDepth 0 means single hop only, -1 means unlimited
		if (Rule.MaxDepth >= 0 && Depth > Rule.MaxDepth)
		{
			continue;
		}

		// Safety cap to prevent runaway traversal
		if (Visited.Num() >= MaxTraversalNodes)
		{
			UE_LOG(LogTwinCascade, Warning, TEXT("Traversal hit safety cap of %d nodes for relationship '%s'"),
				MaxTraversalNodes, *Rule.RelationshipName);
			break;
		}

		ATwinActor* TwinActor = ResolveTwinActor(TwinId);
		if (!TwinActor) continue;

		bool bSuccess = false;
		TArray<FTTcTwinRelationshipInstanceType> Relationships =
			TwinActor->GetRelationshipsByName(Rule.RelationshipName, Rule.Direction, bSuccess);

		if (!bSuccess) continue;

		for (const FTTcTwinRelationshipInstanceType& Rel : Relationships)
		{
			// Determine the "other end" twin ID
			const FString& OtherTwinId = (Rel.SourceTwinId == TwinId)
				? Rel.TargetTwinId : Rel.SourceTwinId;

			// Loop detection: skip already-visited twins
			if (Visited.Contains(OtherTwinId))
			{
				continue;
			}

			Visited.Add(OtherTwinId);
			OutTargetTwinIds.Add(OtherTwinId);
			Queue.Emplace(OtherTwinId, Depth + 1);
		}
	}
}

// --- Effect Application ---

UMaterialInstanceDynamic* UTwinRelationshipCascadeSubsystem::MakePointCloudFadeMID(const UMaterialInstanceDynamic* SwapMID)
{
#if WITH_TURBOTWIN_POINT_CLOUD
	// Loaded here, on the first Transparent swap, and only in a build with the LiDAR plugin: the
	// material is a copy of that plugin's point material, so nothing else may reference it.
	if (!PointCloudFadeMaterial && SwapMID && TransparentSwapMaterial && SwapMID->Parent == TransparentSwapMaterial)
	{
		PointCloudFadeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/TurboTwin/Materials/M_PointCloudFade.M_PointCloudFade"));
		if (!PointCloudFadeMaterial)
		{
			UE_LOG(LogTwinCascade, Warning, TEXT("M_PointCloudFade is missing, so point clouds are not faded."));
		}
	}
	return TwinSlotSwap::MakePointCloudFadeMID(SwapMID, TransparentSwapMaterial, PointCloudFadeMaterial, this);
#else
	return nullptr;
#endif
}

UMaterialInstanceDynamic* UTwinRelationshipCascadeSubsystem::MakeTransparentSwapMID(
	bool bOverrideOpacity, float Opacity, bool bOverrideColor, const FLinearColor& Color)
{
	// Lazy-load the Transparent cascade base material on first use.
	// Configurable via Project Settings > Plugins > TurboTwin > Materials > Cascade Effects.
	// Unset (None) means "no swap" -- the caller skips the slot swap entirely.
	if (!TransparentSwapMaterial)
	{
		const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
		if (!Settings || Settings->CascadeTransparentMaterial.IsNull())
		{
			UE_LOG(LogTwinCascade, Verbose, TEXT("MakeTransparentSwapMID: CascadeTransparentMaterial is unset; no swap"));
			return nullptr;
		}
		TransparentSwapMaterial = Settings->CascadeTransparentMaterial.LoadSynchronous();
		if (!TransparentSwapMaterial)
		{
			UE_LOG(LogTwinCascade, Error,
				TEXT("MakeTransparentSwapMID: CascadeTransparentMaterial path is set but failed to load: %s"),
				*Settings->CascadeTransparentMaterial.ToString());
			return nullptr;
		}
	}

	// Only forward Opacity and Color when the matching override flag is set —
	// otherwise the MID keeps whatever values are authored on M_Transparant.
	UMaterialInstanceDynamic* SwapMID = UMaterialInstanceDynamic::Create(TransparentSwapMaterial, this);
	if (!SwapMID)
	{
		UE_LOG(LogTwinCascade, Error, TEXT("MakeTransparentSwapMID: failed to create MID from M_Transparant"));
		return nullptr;
	}
	if (bOverrideOpacity)
	{
		SwapMID->SetScalarParameterValue(TEXT("Opacity"), Opacity);
	}
	if (bOverrideColor)
	{
		SwapMID->SetVectorParameterValue(TEXT("Color"), Color);
	}
	return SwapMID;
}

FCascadedEffect UTwinRelationshipCascadeSubsystem::ApplyTransparentEffect(
	const FString& TwinId, const FCascadeRule& Rule)
{
	UMaterialInstanceDynamic* SwapMID =
		MakeTransparentSwapMID(Rule.bUseOverrideOpacity, Rule.Opacity, Rule.bUseOverrideColor, Rule.OverrideColor);
	if (!SwapMID)
	{
		return FCascadedEffect();
	}

	// Apply (or bump) the ref-counted slot-swap on this target. The shared store
	// owns the snapshot and restore, so overlapping triggers cannot invert it.
	if (!AcquireSlotSwap(TwinId, SwapMID))
	{
		return FCascadedEffect();
	}

	FCascadedEffect Effect;
	Effect.TwinId = TwinId;
	Effect.EffectType = ECascadeEffect::Transparent;

	UE_LOG(LogTwinCascade, Verbose,
		TEXT("Applied Transparent effect to twin '%s' (overrideColor=%s, overrideOpacity=%s) via ref-counted slot swap"),
		*TwinId,
		Rule.bUseOverrideColor ? TEXT("true") : TEXT("false"),
		Rule.bUseOverrideOpacity ? TEXT("true") : TEXT("false"));

	return Effect;
}

FCascadedEffect UTwinRelationshipCascadeSubsystem::ApplyHighlightEffect(
	const FString& TwinId, const FLinearColor& Color)
{
	FCascadedEffect Effect;
	Effect.TwinId = TwinId;
	Effect.EffectType = ECascadeEffect::Highlight;

	UTwinHighlightSubsystem* HighlightSub = GetWorld()->GetSubsystem<UTwinHighlightSubsystem>();
	if (!HighlightSub) return FCascadedEffect();

	FHighlightParams Params;
	Params.Color = Color;
	Params.DurationMs = 0; // Indefinite — cleared when cascade clears
	Params.bPulse = true;
	Params.PulseFrequencyHz = 0.75f; // match agent HighlightTwin breath rate
	// A cascaded highlight must not fire OnHighlightCreated: its handle is not in
	// HighlightCascades/SelectionCascades yet, so the rules would run again on the
	// target and recurse (a Highlight trigger with direction All, or any cycle).
	Params.bSuppressCascade = true;

	Effect.HighlightHandle = HighlightSub->HighlightTwin(TwinId, Params);
	if (Effect.HighlightHandle < 0) return FCascadedEffect();

	UE_LOG(LogTwinCascade, Verbose, TEXT("Applied Highlight cascade effect to twin '%s' (handle=%d)"),
		*TwinId, Effect.HighlightHandle);

	return Effect;
}

FCascadedEffect UTwinRelationshipCascadeSubsystem::ApplyHideEffect(const FString& TwinId)
{
	// Hide is ref-counted per target so overlapping Hide cascades do not invert
	// each other: the original visibility is captured once and restored once.
	if (!AcquireHide(TwinId))
	{
		return FCascadedEffect();
	}

	FCascadedEffect Effect;
	Effect.TwinId = TwinId;
	Effect.EffectType = ECascadeEffect::Hide;
	return Effect;
}

FCascadedEffect UTwinRelationshipCascadeSubsystem::ApplyWireframeEffect(
	const FString& TwinId, const FCascadeRule& Rule)
{
	// Build a wireframe MID. When bUseOverrideColor is false, leave the material at its
	// authored default (same semantics as Transparent).
	// Configurable via Project Settings > Plugins > TurboTwin > Materials > Cascade Effects.
	// Unset (None) means "no swap" -- skip the slot swap entirely.
	UMaterialInstanceDynamic* SwapMID = nullptr;
	if (Rule.bUseOverrideColor)
	{
		SwapMID = CreateWireframeMID(Rule.OverrideColor);
	}
	else
	{
		// Load the base material (same lazy path CreateWireframeMID uses) and wrap as a MID
		// without touching its parameters.
		if (!WireframeBaseMaterial)
		{
			const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
			if (Settings && !Settings->CascadeWireframeMaterial.IsNull())
			{
				WireframeBaseMaterial = Settings->CascadeWireframeMaterial.LoadSynchronous();
			}
		}
		if (WireframeBaseMaterial)
		{
			SwapMID = UMaterialInstanceDynamic::Create(WireframeBaseMaterial, this);
		}
	}

	if (!SwapMID)
	{
		UE_LOG(LogTwinCascade, Verbose,
			TEXT("ApplyWireframeEffect: CascadeWireframeMaterial unset or unavailable; skipping slot swap on twin '%s'"), *TwinId);
		return FCascadedEffect();
	}

	// Wireframe shares the ref-counted slot-swap store with Transparent (both swap
	// all slots on the target's meshes), so overlapping triggers cannot invert it.
	if (!AcquireSlotSwap(TwinId, SwapMID))
	{
		return FCascadedEffect();
	}

	FCascadedEffect Effect;
	Effect.TwinId = TwinId;
	Effect.EffectType = ECascadeEffect::Wireframe;

	UE_LOG(LogTwinCascade, Verbose,
		TEXT("Applied Wireframe effect to twin '%s' (overrideColor=%s) via ref-counted slot swap"),
		*TwinId, Rule.bUseOverrideColor ? TEXT("true") : TEXT("false"));

	return Effect;
}

// --- Effect Cleanup ---

void UTwinRelationshipCascadeSubsystem::ClearCascadeGroup(FCascadeGroup& Group)
{
	for (FCascadedEffect& Effect : Group.Effects)
	{
		ClearCascadedEffect(Effect);
	}
	Group.Effects.Empty();
}

void UTwinRelationshipCascadeSubsystem::ClearCascadedEffect(FCascadedEffect& Effect)
{
	switch (Effect.EffectType)
	{
	case ECascadeEffect::Transparent:
	case ECascadeEffect::Wireframe:
		// Both effects share the ref-counted slot-swap store; release one
		// reference. The shared store restores the true originals only once the
		// last trigger on this twin is gone.
		ReleaseSlotSwap(Effect.TwinId);
		break;

	case ECascadeEffect::Highlight:
		if (Effect.HighlightHandle >= 0)
		{
			if (UTwinHighlightSubsystem* HighlightSub = GetWorld()->GetSubsystem<UTwinHighlightSubsystem>())
			{
				HighlightSub->ClearHighlight(Effect.HighlightHandle);
			}
		}
		break;

	case ECascadeEffect::Hide:
		// Release one reference into the ref-counted hide store (restores
		// visibility only when the last hide on this twin is released).
		ReleaseHide(Effect.TwinId);
		break;
	}

	UE_LOG(LogTwinCascade, Verbose, TEXT("Cleared %s effect on twin '%s'"),
		*UEnum::GetValueAsString(Effect.EffectType), *Effect.TwinId);
}

// --- Ref-counted shared target state ---
//
// NOTE: SlotSwapTargets is keyed by twin id, so Transparent and Wireframe on the
// same twin share ONE ref-counted override (both swap every material slot, so
// they cannot coexist visually anyway). The last writer wins on the visible MID;
// the true originals are restored once the refcount returns to 0. This is the
// fix for the inverted/orphaned state that arose when each trigger snapshotted
// the already-swapped material as if it were the original.

bool UTwinRelationshipCascadeSubsystem::AcquireSlotSwap(const FString& TwinId, UMaterialInstanceDynamic* SwapMID)
{
	if (!SwapMID)
	{
		return false;
	}

	// Already swapped by another trigger: bump the refcount and re-apply the new
	// MID (last writer wins on the visible result) WITHOUT re-snapshotting, so the
	// stored OriginalMaterials stay the true pre-swap state.
	if (FSlotSwapTargetState* State = SlotSwapTargets.Find(TwinId))
	{
		++State->RefCount;
		State->ActiveSwapMID = SwapMID;
		State->ActivePointCloudMID = MakePointCloudFadeMID(SwapMID);
		for (const FCachedMeshMaterials& Cached : State->OriginalMaterials)
		{
			ApplySwap(Cached.MeshComp.Get(), *State);
		}
		UE_LOG(LogTwinCascade, Verbose,
			TEXT("AcquireSlotSwap: twin '%s' refcount %d->%d (reused existing swap)"),
			*TwinId, State->RefCount - 1, State->RefCount);
		return true;
	}

	// First trigger on this twin: resolve meshes, snapshot the TRUE originals, swap.
	ATwinActor* TwinActor = ResolveTwinActor(TwinId);
	if (!TwinActor)
	{
		UE_LOG(LogTwinCascade, Warning,
			TEXT("AcquireSlotSwap: could not resolve ATwinActor for twin '%s' (not spawned in scene?)"), *TwinId);
		return false;
	}

	TArray<UMeshComponent*> Meshes = GetVisualModelMeshes(TwinActor);
	if (Meshes.Num() == 0)
	{
		UE_LOG(LogTwinCascade, Warning,
			TEXT("AcquireSlotSwap: twin '%s' has no visual model meshes — effect cannot be applied (visual model not loaded?)"), *TwinId);
		return false;
	}

	FSlotSwapTargetState NewState;
	NewState.ActiveSwapMID = SwapMID;
	NewState.ActivePointCloudMID = MakePointCloudFadeMID(SwapMID);

	for (UMeshComponent* MeshComp : Meshes)
	{
		SnapshotAndSwap(MeshComp, NewState);
	}

	if (NewState.OriginalMaterials.Num() == 0)
	{
		UE_LOG(LogTwinCascade, Warning,
			TEXT("AcquireSlotSwap: twin '%s' had %d mesh components but none could take the swap material (no slots, or point clouds)"),
			*TwinId, Meshes.Num());
		return false;
	}

	NewState.RefCount = 1;
	const FSlotSwapTargetState& Added = SlotSwapTargets.Add(TwinId, MoveTemp(NewState));
	UWorld* World = GetWorld();
	if (World && !World->GetTimerManager().IsTimerActive(SlotSwapRefreshTimer))
	{
		// A fixed half-second poll, so a streamed tile can draw without its slot swap for up to
		// half a second. The tileset's tile-loaded event would close that gap.
		World->GetTimerManager().SetTimer(SlotSwapRefreshTimer, this, &UTwinRelationshipCascadeSubsystem::RefreshSlotSwaps, 0.5f, true);
	}

	UE_LOG(LogTwinCascade, Verbose,
		TEXT("AcquireSlotSwap: twin '%s' refcount 0->1 (snapshotted %d mesh(es))"),
		*TwinId, Added.OriginalMaterials.Num());
	return true;
}

void UTwinRelationshipCascadeSubsystem::ReleaseSlotSwap(const FString& TwinId)
{
	FSlotSwapTargetState* State = SlotSwapTargets.Find(TwinId);
	if (!State)
	{
		return;
	}

	--State->RefCount;
	if (State->RefCount > 0)
	{
		UE_LOG(LogTwinCascade, Verbose,
			TEXT("ReleaseSlotSwap: twin '%s' refcount %d->%d (still swapped)"),
			*TwinId, State->RefCount + 1, State->RefCount);
		return;
	}

	// Last reference gone: restore the true originals snapshotted at acquire.
	RestoreSlotSwapState(*State);
	SlotSwapTargets.Remove(TwinId);
	if (SlotSwapTargets.Num() == 0)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(SlotSwapRefreshTimer);
		}
	}
	UE_LOG(LogTwinCascade, Verbose, TEXT("ReleaseSlotSwap: twin '%s' refcount 1->0 (restored originals)"), *TwinId);
}

void UTwinRelationshipCascadeSubsystem::RefreshSlotSwaps()
{
	for (TPair<FString, FSlotSwapTargetState>& Pair : SlotSwapTargets)
	{
		RefreshSwap(Pair.Value, GetVisualModelMeshes(ResolveTwinActor(Pair.Key)));
	}
}

bool UTwinRelationshipCascadeSubsystem::AcquireHide(const FString& TwinId)
{
	// Already hidden by another trigger: just bump the refcount.
	if (FHideTargetState* State = HideTargets.Find(TwinId))
	{
		++State->RefCount;
		UE_LOG(LogTwinCascade, Verbose,
			TEXT("AcquireHide: twin '%s' refcount %d->%d (already hidden)"),
			*TwinId, State->RefCount - 1, State->RefCount);
		return true;
	}

	ATwinActor* TwinActor = ResolveTwinActor(TwinId);
	if (!TwinActor)
	{
		UE_LOG(LogTwinCascade, Warning,
			TEXT("AcquireHide: could not resolve ATwinActor for twin '%s'"), *TwinId);
		return false;
	}

	AActor* VisualModelActor = TwinActor->GetVisualModelActor();
	if (!VisualModelActor)
	{
		UE_LOG(LogTwinCascade, Warning,
			TEXT("AcquireHide: twin '%s' has no visual model actor (visual model not loaded?)"), *TwinId);
		return false;
	}

	const bool bWasVisible = !VisualModelActor->IsHidden();

	FHideTargetState NewState;
	NewState.VisualModelActor = VisualModelActor;
	NewState.bWasVisible = bWasVisible;
	NewState.RefCount = 1;
	VisualModelActor->SetActorHiddenInGame(true);
	HideTargets.Add(TwinId, MoveTemp(NewState));

	UE_LOG(LogTwinCascade, Log,
		TEXT("AcquireHide: twin '%s' refcount 0->1 (VisualActor='%s', bWasVisible=%s)"),
		*TwinId, *GetNameSafe(VisualModelActor),
		bWasVisible ? TEXT("true") : TEXT("false"));
	return true;
}

void UTwinRelationshipCascadeSubsystem::ReleaseHide(const FString& TwinId)
{
	FHideTargetState* State = HideTargets.Find(TwinId);
	if (!State)
	{
		return;
	}

	--State->RefCount;
	if (State->RefCount > 0)
	{
		UE_LOG(LogTwinCascade, Verbose,
			TEXT("ReleaseHide: twin '%s' refcount %d->%d (still hidden)"),
			*TwinId, State->RefCount + 1, State->RefCount);
		return;
	}

	AActor* VisualActor = State->VisualModelActor.Get();
	RestoreHideState(*State);
	if (VisualActor)
	{
		UE_LOG(LogTwinCascade, Log,
			TEXT("ReleaseHide: twin '%s' refcount 1->0 (VisualActor='%s', restored hidden=%s)"),
			*TwinId, *GetNameSafe(VisualActor),
			!State->bWasVisible ? TEXT("true") : TEXT("false"));
	}
	else
	{
		UE_LOG(LogTwinCascade, Warning,
			TEXT("ReleaseHide: twin '%s' VisualModelActor weak ptr is stale — cannot restore visibility"), *TwinId);
	}

	HideTargets.Remove(TwinId);
}

// --- Helpers ---

ATwinActor* UTwinRelationshipCascadeSubsystem::ResolveTwinActor(const FString& TwinId) const
{
	if (!GEngine) return nullptr;

	UTurboTwinSubsystem* TTSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();
	if (!TTSubsystem) return nullptr;

	ATwinActor* TwinActor = nullptr;
	if (TTSubsystem->GetTwinActorInSceneById(TwinId, TwinActor))
	{
		return TwinActor;
	}
	return nullptr;
}

TArray<UMeshComponent*> UTwinRelationshipCascadeSubsystem::GetVisualModelMeshes(ATwinActor* TwinActor) const
{
	TArray<UMeshComponent*> Meshes;
	if (!TwinActor) return Meshes;

	AActor* VisualModelActor = TwinActor->GetVisualModelActor();
	if (VisualModelActor)
	{
		VisualModelActor->GetComponents<UMeshComponent>(Meshes);
	}
	return Meshes;
}

bool UTwinRelationshipCascadeSubsystem::WireframeMaterialRendersOnNanite(const UMaterialInterface* Material)
{
	const UMaterial* Base = Material ? Material->GetMaterial() : nullptr;
	if (!Base || Base->Wireframe)
	{
		return false;
	}
	// The instance's own blend mode: a material instance may override its parent's.
	const EBlendMode Blend = Material->GetBlendMode();
	return Blend == BLEND_Opaque || Blend == BLEND_Masked;
}

UMaterialInterface* UTwinRelationshipCascadeSubsystem::GetWireframeBaseMaterial()
{
	// Load wireframe base material on first use.
	// Configurable via Project Settings > Plugins > TurboTwin > Materials > Cascade Effects.
	// Unset (None) means "no swap" -- return null silently; callers skip.
	if (!WireframeBaseMaterial)
	{
		const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
		if (!Settings || Settings->CascadeWireframeMaterial.IsNull())
		{
			return nullptr;
		}
		WireframeBaseMaterial = Settings->CascadeWireframeMaterial.LoadSynchronous();
		if (!WireframeBaseMaterial)
		{
			UE_LOG(LogTwinCascade, Warning, TEXT("CascadeWireframeMaterial path is set but failed to load: %s"),
				*Settings->CascadeWireframeMaterial.ToString());
		}
	}
	return WireframeBaseMaterial;
}

UMaterialInstanceDynamic* UTwinRelationshipCascadeSubsystem::CreateWireframeMID(const FLinearColor& Color)
{
	UMaterialInterface* Base = GetWireframeBaseMaterial();
	if (!Base)
	{
		return nullptr;
	}

	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, this);
	if (MID)
	{
		MID->SetVectorParameterValue(TEXT("Color"), Color);
	}
	return MID;
}
