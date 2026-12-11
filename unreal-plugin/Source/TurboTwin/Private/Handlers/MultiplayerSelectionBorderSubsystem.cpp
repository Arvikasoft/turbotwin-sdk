// Copyright 2026 Arvikasoft.

#include "Handlers/MultiplayerSelectionBorderSubsystem.h"
#include "STDBMultiplayerSubsystem.h"
#include "TurboTwinSubsystem.h"
#include "TwinActor.h"
#include "Clustering/TwinIconClusterManager.h"
#include "Components/WidgetComponent.h"
#include "UI/Widgets/DefaultIconWidget.h"

DEFINE_LOG_CATEGORY_STATIC(LogMPSelectionBorders, Log, All);

void UMultiplayerSelectionBorderSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// Defer binding until MP subsystem is ready — use a one-frame timer
	// to let other subsystems initialize first
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &UMultiplayerSelectionBorderSubsystem::BindDelegates));
	}
}

void UMultiplayerSelectionBorderSubsystem::Deinitialize()
{
	UnbindDelegates();
	ClearAllBorders();
	Super::Deinitialize();
}

void UMultiplayerSelectionBorderSubsystem::BindDelegates()
{
	if (bDelegatesBound) return;

	// Get MP subsystem (GameInstance subsystem)
	if (UGameInstance* GI = GetWorld()->GetGameInstance())
	{
		MpSubsystem = GI->GetSubsystem<USTDBMultiplayerSubsystem>();
	}

	if (!MpSubsystem) return;

	MpSubsystem->OnPlayerFocusChanged.AddDynamic(this, &UMultiplayerSelectionBorderSubsystem::HandleFocusChanged);
	MpSubsystem->OnMultiplayerDisconnected.AddDynamic(this, &UMultiplayerSelectionBorderSubsystem::HandleMultiplayerDisconnected);

	// Get TurboTwin subsystem (engine subsystem)
	if (UTurboTwinSubsystem* TTS = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
	{
		TurboTwinSub = TTS;

		if (UTwinIconClusterManager* CM = TTS->GetClusterManager())
		{
			ClusterMgr = CM;
			ClustersRecomputedHandle = CM->OnClustersRecomputed.AddUObject(this, &UMultiplayerSelectionBorderSubsystem::HandleClustersRecomputed);
		}
	}

	bDelegatesBound = true;

	UE_LOG(LogMPSelectionBorders, Log, TEXT("BindDelegates: Bound to MP focus + cluster delegates"));
}

void UMultiplayerSelectionBorderSubsystem::UnbindDelegates()
{
	if (!bDelegatesBound) return;

	if (MpSubsystem)
	{
		MpSubsystem->OnPlayerFocusChanged.RemoveAll(this);
		MpSubsystem->OnMultiplayerDisconnected.RemoveAll(this);
	}

	if (UTwinIconClusterManager* CM = ClusterMgr.Get())
	{
		CM->OnClustersRecomputed.Remove(ClustersRecomputedHandle);
	}
	ClustersRecomputedHandle.Reset();

	bDelegatesBound = false;
	MpSubsystem = nullptr;
}

void UMultiplayerSelectionBorderSubsystem::HandleFocusChanged()
{
	// Late-bind cluster manager if it wasn't available during initial BindDelegates
	if (!ClusterMgr.IsValid() && TurboTwinSub.IsValid())
	{
		if (UTwinIconClusterManager* CM = TurboTwinSub->GetClusterManager())
		{
			ClusterMgr = CM;
			ClustersRecomputedHandle = CM->OnClustersRecomputed.AddUObject(this, &UMultiplayerSelectionBorderSubsystem::HandleClustersRecomputed);
			UE_LOG(LogMPSelectionBorders, Log, TEXT("HandleFocusChanged: Late-bound to ClusterManager"));
		}
	}

	RefreshAllBorders();
}

void UMultiplayerSelectionBorderSubsystem::HandleClustersRecomputed()
{
	RefreshAllBorders();
}

void UMultiplayerSelectionBorderSubsystem::HandleMultiplayerDisconnected()
{
	ClearAllBorders();
	TwinIdToRings.Empty();
}

void UMultiplayerSelectionBorderSubsystem::RefreshAllBorders()
{
	if (!MpSubsystem) return;

	UTurboTwinSubsystem* TTS = TurboTwinSub.Get();
	if (!TTS) return;

	// Build new TwinIdToRings from player focus states
	TMap<FString, TArray<FSelectionRingInfo>> NewTwinIdToRings;

	const uint64 LocalPresenceId = static_cast<uint64>(MpSubsystem->GetPresenceId());
	TArray<FPlayerFocusInfo> AllFocus = MpSubsystem->GetAllPlayerFocusStates();

	UE_LOG(LogMPSelectionBorders, Verbose, TEXT("RefreshAllBorders: %d focus states, LocalPresenceId=%llu"), AllFocus.Num(), LocalPresenceId);

	for (const FPlayerFocusInfo& Focus : AllFocus)
	{
		FSelectionRingInfo Ring;
		Ring.PresenceId = Focus.PresenceId;
		Ring.bIsLocalPlayer = (Focus.PresenceId == LocalPresenceId);

		// Parse avatar color
		if (!Focus.AvatarColor.IsEmpty())
		{
			FColor ParsedColor = FColor::FromHex(Focus.AvatarColor);
			Ring.Color = FLinearColor(ParsedColor);
		}

		for (const FString& TwinId : Focus.SelectedTwinIds)
		{
			NewTwinIdToRings.FindOrAdd(TwinId).Add(Ring);
		}
	}

	// Collect all twin IDs that had or now have rings (union of old and new keys)
	TSet<FString> AffectedTwinIds;
	for (const auto& Pair : TwinIdToRings) { AffectedTwinIds.Add(Pair.Key); }
	for (const auto& Pair : NewTwinIdToRings) { AffectedTwinIds.Add(Pair.Key); }

	TwinIdToRings = MoveTemp(NewTwinIdToRings);

	UTwinIconClusterManager* CM = ClusterMgr.Get();
	const int32 ExpandedIdx = CM ? CM->GetExpandedClusterIndex() : INDEX_NONE;

	// Track which representatives get aggregated rings this frame
	TSet<ATwinActor*> RepresentativesWithRings;
	// Track which representatives had rings previously (to clear stale ones)
	TSet<ATwinActor*> PreviousRepresentativesWithRings = MoveTemp(ActiveRepresentatives);

	// Apply rings to affected twins
	for (const FString& TwinId : AffectedTwinIds)
	{
		ATwinActor* TwinActor = nullptr;
		if (!TTS->GetTwinActorInSceneById(TwinId, TwinActor) || !TwinActor)
		{
			continue;
		}

		const TArray<FSelectionRingInfo>* Rings = TwinIdToRings.Find(TwinId);

		// Check if twin is hidden by clustering (but NOT if its cluster is expanded/spiderfied)
		if (CM && CM->IsTwinHiddenByCluster(TwinActor))
		{
			int32 ClusterIdx = CM->FindClusterForTwin(TwinActor);

			// If this twin's cluster is currently expanded, treat it as visible
			if (ClusterIdx == ExpandedIdx)
			{
				// Fall through to visible twin path below
			}
			else if (ClusterIdx != INDEX_NONE)
			{
				// Twin is hidden in a collapsed cluster — aggregate rings onto representative
				const TArray<FTwinCluster>& Clusters = CM->GetActiveClusters();
				// Cluster members are markers; selection rings only exist on twins.
				ATwinActor* Rep = Clusters.IsValidIndex(ClusterIdx) ? Cast<ATwinActor>(Clusters[ClusterIdx].Representative.Get()) : nullptr;
				if (Rep)
				{
					TArray<FSelectionRingInfo> AggregatedRings;
					for (const TObjectPtr<AMarkerActor>& MemberMarker : Clusters[ClusterIdx].Members)
					{
						const ATwinActor* Member = Cast<ATwinActor>(MemberMarker.Get());
						if (!Member) continue;
						if (const TArray<FSelectionRingInfo>* MemberRings = TwinIdToRings.Find(Member->TwinId))
						{
							for (const FSelectionRingInfo& R : *MemberRings)
							{
								bool bAlreadyAdded = false;
								for (const FSelectionRingInfo& Existing : AggregatedRings)
								{
									if (Existing.PresenceId == R.PresenceId)
									{
										bAlreadyAdded = true;
										break;
									}
								}
								if (!bAlreadyAdded)
								{
									AggregatedRings.Add(R);
								}
							}
						}
					}

					if (AggregatedRings.Num() > 0)
					{
						ApplyBordersToTwin(Rep, AggregatedRings);
						RepresentativesWithRings.Add(Rep);
					}
				}
				continue;
			}
		}

		// Twin is visible — apply directly
		if (Rings && Rings->Num() > 0)
		{
			ApplyBordersToTwin(TwinActor, *Rings);
		}
		else
		{
			ClearBordersFromTwin(TwinActor);
		}
	}

	// Clear rings from representatives that no longer have aggregated selections
	for (ATwinActor* OldRep : PreviousRepresentativesWithRings)
	{
		if (OldRep && !RepresentativesWithRings.Contains(OldRep))
		{
			ClearBordersFromTwin(OldRep);
		}
	}

	ActiveRepresentatives = MoveTemp(RepresentativesWithRings);
}

void UMultiplayerSelectionBorderSubsystem::ApplyBordersToTwin(ATwinActor* TwinActor, const TArray<FSelectionRingInfo>& Rings)
{
	if (!TwinActor || !TwinActor->ActorUI) return;

	if (UDefaultIconWidget* IconWidget = Cast<UDefaultIconWidget>(TwinActor->ActorUI->GetUserWidgetObject()))
	{
		IconWidget->SetSelectionBorders(Rings);
	}
}

void UMultiplayerSelectionBorderSubsystem::ClearBordersFromTwin(ATwinActor* TwinActor)
{
	if (!TwinActor || !TwinActor->ActorUI) return;

	if (UDefaultIconWidget* IconWidget = Cast<UDefaultIconWidget>(TwinActor->ActorUI->GetUserWidgetObject()))
	{
		IconWidget->ClearSelectionBorders();
	}
}

void UMultiplayerSelectionBorderSubsystem::ClearAllBorders()
{
	UTurboTwinSubsystem* TTS = TurboTwinSub.Get();
	if (!TTS) return;

	TArray<ATwinActor*> AllTwins;
	TTS->GetAllTwinActorsInScene(AllTwins);

	for (ATwinActor* Twin : AllTwins)
	{
		ClearBordersFromTwin(Twin);
	}

	TwinIdToRings.Empty();
}
