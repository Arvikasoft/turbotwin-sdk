// Copyright 2026 Arvikasoft.

#include "Clustering/TwinIconClusterManager.h"
#include "TurboTwinSubsystem.h"
#include "TurboTwinToolsFrameworkSubsystem.h"
#include "ToolsFrameworkSubsystem.h"
#include "TwinActor.h"
#include "Tools/AddRelationshipTool.h"
#include "InteractiveTool.h"
#include "Components/WidgetComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "CollisionQueryParams.h"
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"

// Toggle: `tt.MarkerOcclusion.Debug` selects a twin marker occlusion debug mode.
//   0 = off.
//   1 = per evaluated twin, a screen-space label at the twin coloured by verdict
//       (green = visible, red = occluded, yellow = undecided) plus the twin id.
//       Drawn in screen space (always on top) so the verdict is readable even for
//       a twin inside a building, whose world-space marker would be hidden by the
//       wall in front of it.
//   2 = a steady green dot at the marker location of every twin whose last trace
//       was CLEAR (no hit between camera and twin). Redrawn every update tick so
//       it stays put as the camera moves. A green dot on a twin inside a building
//       means the trace is wrongly passing through the wall (missing/incomplete
//       collision on the occluder): exactly the failure to look for.
// In any non-zero mode the per-tick line-trace budget is lifted so every twin is
// evaluated each tick.
static TAutoConsoleVariable<int32> CVarMarkerOcclusionDebug(
	TEXT("tt.MarkerOcclusion.Debug"),
	0,
	TEXT("Twin marker occlusion debug (0=off, 1=screen-space verdict labels, 2=steady green dot at the trace target of twins whose trace was clear/unblocked)."),
	ECVF_Default);
#include "UI/Widgets/ClusterExpandedGridWidget.h"
#include "UI/Widgets/ClusterSpiderfyLinesWidget.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "GenericUtilityFunctions.h"
#include "UI/Widgets/DefaultIconWidget.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "HAL/PlatformTime.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/TurboTwinCameraController.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"

namespace
{
	/** A left press this close (Slate px) to the last representative click, at most this
	 *  many seconds after it, is the second click of a double click on that badge. Matched
	 *  on the press itself (and on Slate's double-click event, whichever the platform
	 *  sends for the second press), so it does not depend on how the OS reports it. */
	constexpr float ClusterDoubleClickSlopPx = 12.0f;
	constexpr double ClusterDoubleClickWindowS = 0.5;

	/** Framing for a cluster fly-to: the members' bounding sphere fits the narrower
	 *  half field of view with this margin, from no closer than the floor (cm). Same
	 *  fit as the Bevy viewer's frameTwins (about 15 % margin, 15 m floor). */
	constexpr float ClusterFrameMargin = 1.15f;
	constexpr float ClusterFrameMinDistanceCm = 1500.0f;

	/** Forwards mouse presses to the cluster manager before any widget sees them, so the
	 *  second click of a double click on a cluster badge can be taken (and swallowed, with
	 *  its release) whatever lies under the cursor by then. */
	class FClusterDoubleClickProcessor : public IInputProcessor
	{
	public:
		explicit FClusterDoubleClickProcessor(UTwinIconClusterManager* InOwner) : Owner(InOwner) {}

		virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

		virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
		{
			UTwinIconClusterManager* Manager = Owner.Get();
			return Manager && Manager->HandleSecondClick(MouseEvent);
		}

		// The OS may report the second press as a double click instead of a press.
		virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
		{
			UTwinIconClusterManager* Manager = Owner.Get();
			return Manager && Manager->HandleSecondClick(MouseEvent);
		}

		virtual bool HandleMouseButtonUpEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
		{
			UTwinIconClusterManager* Manager = Owner.Get();
			return Manager && Manager->ConsumeSecondClickRelease(MouseEvent);
		}

		virtual const TCHAR* GetDebugName() const override { return TEXT("TurboTwinClusterDoubleClick"); }

	private:
		TWeakObjectPtr<UTwinIconClusterManager> Owner;
	};
}

void UTwinIconClusterManager::Initialize(UTurboTwinSubsystem* InOwnerSubsystem)
{
	OwnerSubsystem = InOwnerSubsystem;
	bDirty = true;

	// Watch for a double click on a cluster badge (see HandleSecondClick).
	if (FSlateApplication::IsInitialized())
	{
		if (DoubleClickProcessor.IsValid())
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(DoubleClickProcessor);
		}
		DoubleClickProcessor = MakeShared<FClusterDoubleClickProcessor>(this);
		const bool bRegistered = FSlateApplication::Get().RegisterInputPreProcessor(DoubleClickProcessor);
		UE_LOG(LogTemp, Log, TEXT("Cluster double click: input preprocessor %s"),
			bRegistered ? TEXT("registered") : TEXT("NOT registered"));
	}

	// Markers of a torn-down world (PIE stop, level travel) never unregister; drop them
	// here so the set does not grow with every session.
	for (auto It = RegisteredMarkers.CreateIterator(); It; ++It)
	{
		if (!It->IsValid())
		{
			It.RemoveCurrent();
		}
	}

	// Load configurable parameters from project settings
	if (const UTurboTwinSettings* Settings = UTurboTwinSettings::Get())
	{
		ClusterMergeDistance = Settings->ClusterMergeDistance;
		ClusterSplitDistance = Settings->ClusterSplitDistance;
		UpdateInterval = Settings->ClusterUpdateInterval;
		CameraMovementThreshold = Settings->ClusterCameraMovementThreshold;
		FarDistanceThreshold = Settings->FarDistanceThreshold;
		CloseDistanceThreshold = Settings->CloseDistanceThreshold;
		FarIconDrawSize = Settings->FarIconDrawSize;
		MidIconDrawSize = Settings->MidIconDrawSize;
		CloseIconDrawSize = Settings->CloseIconDrawSize;
		FarIconColor = Settings->FarIconColor;
		MidIconColor = Settings->MidIconColor;
		CloseIconColor = Settings->CloseIconColor;
		ClusterAnimationDuration = Settings->ClusterAnimationDuration;
		RepresentativeDrawSizeMultiplier = Settings->ClusterRepresentativeDrawSizeMultiplier;
		ClusterProximityRadius = Settings->ClusterProximityRadius;
		SpiderfyMaxCount = Settings->SpiderfyMaxCount;
		SpiderfyRadius = Settings->SpiderfyRadius;
		SpiderfyLineColor = Settings->SpiderfyLineColor;
		SpiderfyLineThickness = Settings->SpiderfyLineThickness;
		SpiderfyAnimDuration = Settings->SpiderfyAnimationDuration;
		SpiderfyIconDrawSize = Settings->SpiderfyIconDrawSize;
		MaxOcclusionTracesPerTick = Settings->MaxOcclusionTracesPerTick;
		ExpandedClusterDimOpacity = Settings->ExpandedClusterDimOpacity;
	}

	// Capture the (settings-seeded) thresholds as the baseline that SetDistanceScale
	// multiplies, so repeated scale changes never drift.
	BaseFarDistanceThreshold = FarDistanceThreshold;
	BaseCloseDistanceThreshold = CloseDistanceThreshold;

	StoreCameraState();

	UWorld* World = GetWorld();
	if (!World) return;

	// Start periodic update timer
	World->GetTimerManager().SetTimer(
		UpdateTimerHandle,
		FTimerDelegate::CreateUObject(this, &UTwinIconClusterManager::UpdateClusters),
		UpdateInterval,
		true // bLoop
	);

	// Unbind previous selection listener if any (makes Initialize idempotent across PIE restarts)
	if (SelectionChangedHandle.IsValid())
	{
		UTurboTwinToolsFrameworkSubsystem* OldToolsSub = Cast<UTurboTwinToolsFrameworkSubsystem>(
			UToolsFrameworkSubsystem::GetForWorld(World));
		if (OldToolsSub)
		{
			OldToolsSub->OnSelectionModified.Remove(SelectionChangedHandle);
		}
		SelectionChangedHandle.Reset();
	}

	// Listen for selection changes to recompute clusters (selected twins are excluded)
	UTurboTwinToolsFrameworkSubsystem* ToolsSub = Cast<UTurboTwinToolsFrameworkSubsystem>(
		UToolsFrameworkSubsystem::GetForWorld(World));
	if (ToolsSub)
	{
		SelectionChangedHandle = ToolsSub->OnSelectionModified.AddLambda(
			[this](UTurboTwinToolsFrameworkSubsystem*)
			{
				// Collapse expanded cluster on selection change, but ignore changes
				// that happen immediately after expansion (same-frame click propagation)
				if (ExpandedClusterIndex != INDEX_NONE
					&& FPlatformTime::Seconds() - LastExpandTime > 0.15)
				{
					CollapseExpandedCluster(/*bImmediate=*/ true);
				}
				MarkDirty();
			});
	}

	// Restore the user's persisted marker-display preferences (held durably on the
	// subsystem so they survive this manager being recreated across sessions/PIE).
	if (OwnerSubsystem)
	{
		ApplyMarkerDisplayState(OwnerSubsystem->GetMarkerDisplayState());
	}
}

void UTwinIconClusterManager::Shutdown()
{
	if (DoubleClickProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(DoubleClickProcessor);
	}
	DoubleClickProcessor.Reset();
	LastRepClickMembers.Empty();

	// Stop timer and unbind selection listener
	UWorld* World = GetWorld();
	if (World)
	{
		World->GetTimerManager().ClearTimer(UpdateTimerHandle);
		World->GetTimerManager().ClearTimer(HoverGraceTimerHandle);

		if (SelectionChangedHandle.IsValid())
		{
			UTurboTwinToolsFrameworkSubsystem* ToolsSub = Cast<UTurboTwinToolsFrameworkSubsystem>(
				UToolsFrameworkSubsystem::GetForWorld(World));
			if (ToolsSub)
			{
				ToolsSub->OnSelectionModified.Remove(SelectionChangedHandle);
			}
			SelectionChangedHandle.Reset();
		}
	}

	// Cancel any in-flight animations, spiderfy, and size interpolation
	CancelAllAnimations();
	StopSpiderfyTicker();
	StopExpandedDismissTicker();
	StopSizeInterpTicker();
	TargetDrawSizes.Empty();
	CurrentDrawSizes.Empty();

	// Drop all manager-attached icon widgets (they are recreated on demand by the
	// next session's cluster manager; keeping them would leak per-session widgets).
	for (AMarkerActor* Twin : SnapshotRegisteredTwins())
	{
		ReleaseIconWidget(Twin);
	}

	// Collapse any expanded cluster (restores icon positions)
	CollapseExpandedCluster();

	// Restore all hidden twins
	for (const TWeakObjectPtr<AMarkerActor>& WeakTwin : HiddenTwins)
	{
		if (AMarkerActor* Twin = WeakTwin.Get())
		{
			ShowTwinIcon(Twin);
		}
	}
	HiddenTwins.Empty();

	// Clear all representative badges and delegates
	for (const TWeakObjectPtr<AMarkerActor>& WeakRep : CurrentRepresentatives)
	{
		if (AMarkerActor* Rep = WeakRep.Get())
		{
			ClearRepresentativeDelegates(Rep);
		}
	}
	CurrentRepresentatives.Empty();
	ProximityRepresentatives.Empty();

	ActiveClusters.Empty();
	PreviousClusterMap.Empty();
	PreviousDetailLevels.Empty();
	PreviousRepresentativeMap.Empty();
	OwnerSubsystem = nullptr;
}

void UTwinIconClusterManager::MarkDirty()
{
	bDirty = true;
}

void UTwinIconClusterManager::RegisterMarker(AMarkerActor* Marker)
{
	if (!Marker) return;

	bool bAlreadyRegistered = false;
	RegisteredMarkers.Add(Marker, &bAlreadyRegistered);
	if (!bAlreadyRegistered)
	{
		MarkDirty();
	}
}

void UTwinIconClusterManager::UnregisterMarker(AMarkerActor* Marker)
{
	if (!Marker || RegisteredMarkers.Remove(Marker) == 0) return;

	// Cluster state is left alone, exactly as when a twin used to drop out of the twin
	// registry: a marker that was clustered away gets one last split on the next pass
	// (ShowTwinIcon, which skips actor-hidden markers). A twin whose id changes is
	// unregistered and re-registered, and must not lose its marker on the way.
	MarkDirty();
}

void UTwinIconClusterManager::ForEachTwinIcon(TFunctionRef<void(UDefaultIconWidget*)> Fn) const
{
	if (!OwnerSubsystem) return;

	for (AMarkerActor* Twin : SnapshotRegisteredTwins())
	{
		if (!Twin || !Twin->ActorUI) continue;
		if (UDefaultIconWidget* IconWidget = Cast<UDefaultIconWidget>(Twin->ActorUI->GetUserWidgetObject()))
		{
			Fn(IconWidget);
		}
	}
}

void UTwinIconClusterManager::SetSelectedIconColor(const FLinearColor& NewColor)
{
	SelectedIconColor = NewColor;
	ForEachTwinIcon([&NewColor](UDefaultIconWidget* Icon) { Icon->SetSelectedColor(NewColor); });
}

int32 UTwinIconClusterManager::FindClusterForTwin(const AMarkerActor* TwinActor) const
{
	for (int32 i = 0; i < ActiveClusters.Num(); ++i)
	{
		for (const TObjectPtr<AMarkerActor>& Member : ActiveClusters[i].Members)
		{
			if (Member == TwinActor)
			{
				return i;
			}
		}
	}
	return INDEX_NONE;
}

void UTwinIconClusterManager::ExpandCluster(int32 ClusterIndex, bool bKeepOpenOnLeave)
{
	if (ClusterIndex == ExpandedClusterIndex)
	{
		// Already expanded at this index — toggle collapse
		CollapseExpandedCluster();
		return;
	}

	// Collapse previous immediately (switching clusters — no fan-in animation)
	CollapseExpandedCluster(/*bImmediate=*/ true);
	bKeepExpandedOnLeave = bKeepOpenOnLeave;

	if (!ActiveClusters.IsValidIndex(ClusterIndex))
	{
		return;
	}

	const FTwinCluster& Cluster = ActiveClusters[ClusterIndex];
	int32 MemberCount = Cluster.Members.Num();

	if (MemberCount <= SpiderfyMaxCount)
	{
		ExpandAsSpiderfy(ClusterIndex);
	}
	else
	{
		ExpandAsGrid(ClusterIndex);
	}

	// Focus mode: dim every icon outside the expanded cluster so the fan-out /
	// popup reads clearly against surrounding markers.
	ApplyExpandedClusterDim();
}

void UTwinIconClusterManager::ApplyExpandedClusterDim()
{
	if (ExpandedClusterDimOpacity >= 1.0f || !OwnerSubsystem ||
		ExpandedClusterIndex == INDEX_NONE || !ActiveClusters.IsValidIndex(ExpandedClusterIndex))
	{
		return;
	}

	// Membership set of the expanded cluster — these keep full opacity (the
	// spiderfy fan-out animation owns the members' opacity anyway).
	const FTwinCluster& Cluster = ActiveClusters[ExpandedClusterIndex];
	TSet<const AMarkerActor*> Keep;
	for (const TObjectPtr<AMarkerActor>& Member : Cluster.Members)
	{
		Keep.Add(Member.Get());
	}
	Keep.Add(Cluster.Representative.Get());

	for (AMarkerActor* Twin : SnapshotRegisteredTwins())
	{
		if (!Twin || !Twin->ActorUI || Keep.Contains(Twin))
		{
			continue;
		}
		if (!Twin->ActorUI->IsVisible())
		{
			continue; // hidden by clustering/occlusion — nothing to dim
		}
		if (UWidget* Widget = Twin->ActorUI->GetUserWidgetObject())
		{
			Widget->SetRenderOpacity(ExpandedClusterDimOpacity);
			DimmedTwins.Add(Twin);
		}
	}
}

void UTwinIconClusterManager::ClearExpandedClusterDim()
{
	for (const TWeakObjectPtr<AMarkerActor>& WeakTwin : DimmedTwins)
	{
		AMarkerActor* Twin = WeakTwin.Get();
		if (!Twin || !Twin->ActorUI)
		{
			continue;
		}
		if (UWidget* Widget = Twin->ActorUI->GetUserWidgetObject())
		{
			Widget->SetRenderOpacity(1.0f);
		}
	}
	DimmedTwins.Empty();
}

void UTwinIconClusterManager::ExpandAsSpiderfy(int32 ClusterIndex)
{
	APlayerController* PC = GetPlayerController();
	if (!PC) return;

	ExpandedClusterIndex = ClusterIndex;
	bIsSpiderfyExpansion = true;
	LastExpandTime = FPlatformTime::Seconds();
	ActiveClusters[ClusterIndex].bIsExpanded = true;

	const FTwinCluster& Cluster = ActiveClusters[ClusterIndex];

	// Compute the screen-space centroid to use as circle center
	FVector2D CentroidScreenPos = FVector2D::ZeroVector;
	{
		int32 ProjectedCount = 0;
		for (const TObjectPtr<AMarkerActor>& MemberPtr : Cluster.Members)
		{
			AMarkerActor* Member = MemberPtr.Get();
			if (!Member || !Member->ActorUI) continue;
			FVector2D MemberScreen;
			if (PC->ProjectWorldLocationToScreen(Member->ActorUI->GetComponentLocation(), MemberScreen, true))
			{
				CentroidScreenPos += MemberScreen;
				ProjectedCount++;
			}
		}
		if (ProjectedCount > 0) CentroidScreenPos /= static_cast<float>(ProjectedCount);
	}

	// Determine the detail level for all spiderfied members based on representative distance
	ETwinIconDetailLevel SpiderfyDetailLevel = ETwinIconDetailLevel::Far;
	{
		FVector CamLoc;
		FRotator CamRot;
		PC->GetPlayerViewPoint(CamLoc, CamRot);
		if (Cluster.Representative && Cluster.Representative->ActorUI)
		{
			float Dist = FVector::Distance(CamLoc, Cluster.Representative->ActorUI->GetComponentLocation());
			if (Dist < CloseDistanceThreshold)
				SpiderfyDetailLevel = ETwinIconDetailLevel::Close;
			else if (Dist < FarDistanceThreshold)
				SpiderfyDetailLevel = ETwinIconDetailLevel::Mid;
		}
	}

	// Show each member (including representative) at opacity 0 with translation to centroid
	for (const TObjectPtr<AMarkerActor>& MemberPtr : Cluster.Members)
	{
		AMarkerActor* Member = MemberPtr.Get();
		if (!Member || !Member->ActorUI) continue;

		// Non-rep members are hidden — show them
		if (Member != Cluster.Representative)
		{
			ShowTwinIcon(Member);
		}

		// Force correct detail level on all members (non-reps were hidden at Far)
		UDefaultIconWidget* IconWidget = Cast<UDefaultIconWidget>(Member->ActorUI->GetUserWidgetObject());
		if (IconWidget)
		{
			IconWidget->SetDetailLevelColors(FarIconColor, MidIconColor, CloseIconColor);
			IconWidget->SetSelectedColor(SelectedIconColor);
			IconWidget->ForceDetailLevel(SpiderfyDetailLevel);
		}

		if (UWidget* Widget = Member->ActorUI->GetUserWidgetObject())
		{
			Widget->SetRenderOpacity(0.0f);
			// Position at centroid until animation starts
			FVector MemberWorldPos = Member->ActorUI->GetComponentLocation();
			FVector2D MemberScreenPos;
			if (PC->ProjectWorldLocationToScreen(MemberWorldPos, MemberScreenPos, true))
			{
				// Render transforms are in DPI-scaled Slate units, not viewport pixels
				Widget->SetRenderTranslation((CentroidScreenPos - MemberScreenPos) / GetViewportDpiScale());
			}
		}

		// If AddRelationshipTool is active, apply disabled visual on applicable members
		if (UToolsFrameworkSubsystem* ToolsSub = UToolsFrameworkSubsystem::GetForWorld(GetWorld()))
		{
			UAddRelationshipTool* AddRelTool = Cast<UAddRelationshipTool>(ToolsSub->GetActiveTool());
			// Only twins can be relationship targets; any other marker is never disabled.
			ATwinActor* MemberTwin = Cast<ATwinActor>(Member);
			if (AddRelTool && MemberTwin && AddRelTool->ShouldDisableClusterItem(MemberTwin))
			{
				UDefaultIconWidget* MemberWidget = Cast<UDefaultIconWidget>(Member->ActorUI->GetUserWidgetObject());
				if (MemberWidget) MemberWidget->SetDisabledVisual(true);
			}
		}

		// Bind spiderfy hover callbacks for grace timer on all members
		UDefaultIconWidget* MemberWidget = Cast<UDefaultIconWidget>(Member->ActorUI->GetUserWidgetObject());
		if (MemberWidget)
		{
			MemberWidget->OnSpiderfyMemberHovered = [this]()
			{
				UWorld* W = GetWorld();
				if (W) W->GetTimerManager().ClearTimer(HoverGraceTimerHandle);
			};
			MemberWidget->OnSpiderfyMemberUnhovered = [this]()
			{
				// Don't start grace timer while fan-out animation is still playing
				// (icons sliding away from cursor would trigger false unhover)
				if (bSpiderfyAnimating || bKeepExpandedOnLeave) return;

				UWorld* W = GetWorld();
				if (W)
				{
					W->GetTimerManager().SetTimer(
						HoverGraceTimerHandle,
						FTimerDelegate::CreateLambda([this]() { CollapseExpandedCluster(); }),
						0.3f,
						false
					);
				}
			};
		}
	}

	// Compute circular layout and build spiderfy entries
	ComputeSpiderfyLayout(Cluster, PC);

	// Create lines overlay widget
	SpiderfyLinesWidget = CreateWidget<UClusterSpiderfyLinesWidget>(PC, UClusterSpiderfyLinesWidget::StaticClass());
	if (SpiderfyLinesWidget)
	{
		SpiderfyLinesWidget->LineColor = SpiderfyLineColor;
		SpiderfyLinesWidget->LineThickness = SpiderfyLineThickness;
		// Below the markers. Screen-space widget components draw in a player layer at their
		// LayerZOrder (engine default -100), and the player canvas sits UNDER every viewport
		// widget (SGameLayerManager), so AddToViewport put the legs over the icons whatever
		// its Z-order. One step below the marker layer keeps them on top of the world only.
		SpiderfyLinesWidget->AddToPlayerScreen(-101);
	}

	// Start spiderfy animation ticker
	bSpiderfyAnimating = true;
	EnsureSpiderfyTickerActive();

	// Record where the wheel was opened (for the never-hovered auto-dismiss in
	// TickSpiderfy) and arm click-outside/Escape dismissal
	{
		float MouseX = 0.0f, MouseY = 0.0f;
		PC->GetMousePosition(MouseX, MouseY);
		SpiderfyOpenMousePos = FVector2D(MouseX, MouseY);
	}
	EnsureExpandedDismissTickerActive();

	// Set all members to the uniform spiderfy draw size
	for (const TObjectPtr<AMarkerActor>& MemberPtr : Cluster.Members)
	{
		AMarkerActor* Member = MemberPtr.Get();
		if (!Member || !Member->ActorUI) continue;

		Member->ActorUI->SetDrawAtDesiredSize(false);
		Member->ActorUI->SetDrawSize(FVector2D(SpiderfyIconDrawSize, SpiderfyIconDrawSize));

		// Invalidate caches so ApplyDistanceScaling doesn't override during expansion
		PreviousDetailLevels.Remove(Member);
		TargetDrawSizes.Remove(Member);
		CurrentDrawSizes.Remove(Member);
	}

	// Hide representative's cluster badge while expanded
	if (Cluster.Representative && Cluster.Representative->ActorUI)
	{
		UDefaultIconWidget* RepWidget = Cast<UDefaultIconWidget>(Cluster.Representative->ActorUI->GetUserWidgetObject());
		if (RepWidget) RepWidget->SetClusterBadge(0);
	}
}

void UTwinIconClusterManager::ExpandAsGrid(int32 ClusterIndex)
{
	APlayerController* PC = GetPlayerController();
	if (!PC) return;

	ExpandedClusterIndex = ClusterIndex;
	bIsSpiderfyExpansion = false;
	LastExpandTime = FPlatformTime::Seconds();
	ActiveClusters[ClusterIndex].bIsExpanded = true;

	const FTwinCluster& Cluster = ActiveClusters[ClusterIndex];

	// Create the popup grid widget
	ExpandedGridWidget = CreateWidget<UClusterExpandedGridWidget>(PC, UClusterExpandedGridWidget::StaticClass());
	if (!ExpandedGridWidget) return;

	// If AddRelationshipTool is active, bind the filtering delegate for disabled items
	if (UToolsFrameworkSubsystem* ToolsSub = UToolsFrameworkSubsystem::GetForWorld(GetWorld()))
	{
		UAddRelationshipTool* AddRelTool = Cast<UAddRelationshipTool>(ToolsSub->GetActiveTool());
		if (AddRelTool)
		{
			ExpandedGridWidget->IsItemDisabledCheck.BindUObject(AddRelTool, &UAddRelationshipTool::ShouldDisableClusterItem);
		}
	}

	ExpandedGridWidget->PopulateFromCluster(Cluster, this);

	// Bind mouse enter/leave delegates for grace timer management
	ExpandedGridWidget->OnPopupMouseEnter.BindLambda([this]()
	{
		UWorld* W = GetWorld();
		if (W) W->GetTimerManager().ClearTimer(HoverGraceTimerHandle);
	});

	ExpandedGridWidget->OnPopupMouseLeave.BindLambda([this]()
	{
		UWorld* W = GetWorld();
		if (W && !bKeepExpandedOnLeave)
		{
			W->GetTimerManager().SetTimer(
				HoverGraceTimerHandle,
				FTimerDelegate::CreateLambda([this]() { CollapseExpandedCluster(); }),
				0.3f,
				false
			);
		}
	});

	// Add to viewport at high Z-order
	ExpandedGridWidget->AddToViewport(100);

	// Position at the representative's projected screen position, offset slightly below
	FVector2D ScreenPos = Cluster.ScreenCentroid;
	if (Cluster.Representative && Cluster.Representative->ActorUI)
	{
		FVector RepWorldPos = Cluster.Representative->ActorUI->GetComponentLocation();
		FVector2D RepScreenPos;
		if (PC->ProjectWorldLocationToScreen(RepWorldPos, RepScreenPos, true))
		{
			ScreenPos = RepScreenPos;
		}
	}
	ScreenPos.Y += 20.0f; // Offset below the cluster icon

	// Clamp to the viewport so a popup opened near an edge stays fully on screen
	// (its height is already capped by the widget's own scroll SizeBox).
	{
		int32 ViewX = 0, ViewY = 0;
		PC->GetViewportSize(ViewX, ViewY);
		ExpandedGridWidget->ForceLayoutPrepass();
		const FVector2D PopupSize = ExpandedGridWidget->GetDesiredSize() * GetViewportDpiScale();
		ScreenPos.X = FMath::Clamp(ScreenPos.X, 0.0, FMath::Max(0.0, static_cast<double>(ViewX) - PopupSize.X));
		ScreenPos.Y = FMath::Clamp(ScreenPos.Y, 0.0, FMath::Max(0.0, static_cast<double>(ViewY) - PopupSize.Y));
	}
	ExpandedGridWidget->SetPositionInViewport(ScreenPos);

	// The representative keeps its count badge while the grid is open (the grid sits below
	// it): it still reads "16", and a click on it closes the grid again instead of selecting
	// the representative twin. Spiderfy has to clear it, since the representative fans out
	// with the other members.

	// Arm click-outside/Escape dismissal (the popup otherwise only closes after a
	// hover enter/leave round-trip on the panel itself)
	EnsureExpandedDismissTickerActive();
}

void UTwinIconClusterManager::CollapseExpandedCluster(bool bImmediate)
{
	if (ExpandedClusterIndex == INDEX_NONE)
	{
		return;
	}

	// Focus mode ends: restore full opacity on the icons dimmed for this expansion
	// (members animate home separately; their opacity is owned by the spiderfy path).
	ClearExpandedClusterDim();

	if (bIsSpiderfyExpansion)
	{
		if (bImmediate || SpiderfyEntries.Num() == 0)
		{
			// Immediate collapse — skip fan-in animation
			FinalizeSpiderfyCollapse();
		}
		else
		{
			// Check if already collapsing
			bool bAlreadyCollapsing = true;
			for (FSpiderfyEntry& Entry : SpiderfyEntries)
			{
				if (Entry.bFanningOut)
				{
					bAlreadyCollapsing = false;
					break;
				}
			}

			if (bAlreadyCollapsing)
			{
				// Already collapsing — finalize immediately
				FinalizeSpiderfyCollapse();
			}
			else
			{
				// Reverse animations for fan-in
				for (FSpiderfyEntry& Entry : SpiderfyEntries)
				{
					Entry.bFanningOut = false;
					Entry.ElapsedTime = 0.0f;
				}
				EnsureSpiderfyTickerActive();
				// Don't clear ExpandedClusterIndex yet — TickSpiderfy will finalize on completion
			}
		}
	}
	else
	{
		// Grid mode — remove popup widget
		if (ExpandedGridWidget)
		{
			ExpandedGridWidget->RemoveFromParent();
			ExpandedGridWidget = nullptr;
		}

		// Restore badge on the representative
		if (ActiveClusters.IsValidIndex(ExpandedClusterIndex))
		{
			FTwinCluster& Cluster = ActiveClusters[ExpandedClusterIndex];
			Cluster.bIsExpanded = false;

			if (Cluster.Representative && Cluster.Representative->ActorUI)
			{
				UDefaultIconWidget* RepWidget = Cast<UDefaultIconWidget>(Cluster.Representative->ActorUI->GetUserWidgetObject());
				if (RepWidget)
				{
					RepWidget->SetClusterBadge(Cluster.Members.Num(), ExpandedClusterIndex);
				}
			}
		}

		ExpandedClusterIndex = INDEX_NONE;
	}

	UWorld* World = GetWorld();
	if (World)
	{
		World->GetTimerManager().ClearTimer(HoverGraceTimerHandle);
	}
}

bool UTwinIconClusterManager::IsTwinHiddenByCluster(const AMarkerActor* TwinActor) const
{
	return HiddenTwins.Contains(const_cast<AMarkerActor*>(TwinActor));
}

void UTwinIconClusterManager::UpdateClusters()
{
	// Bail without clearing dirty if the player controller isn't available yet.
	// This avoids a startup race where the first timer tick fires before the
	// controller is ready — ComputeClusters/ApplyDistanceScaling silently
	// return early but bDirty was cleared, leaving icons at their default size.
	APlayerController* PC = GetPlayerController();
	if (!PC)
	{
		return;
	}

	// The (potentially expensive) clustering recompute stays gated on dirty/camera
	// movement. The cheap occlusion + visibility pass below runs every tick so a
	// self-moving dynamic twin that drives behind a hill self-hides even when the
	// camera is static.
	const bool bNeedsRecompute = bDirty || HasCameraMovedSignificantly();
	const bool bCanRecompute = (ExpandedClusterIndex == INDEX_NONE) && !HasActiveAnimations();

	// One registry snapshot per tick, shared by every pass below.
	const TArray<AMarkerActor*> AllTwins = SnapshotRegisteredTwins();

	if (bNeedsRecompute && bCanRecompute)
	{
		ComputeClusters(AllTwins);
		ApplyClusterState();
		const bool bAllTwinsReady = ApplyDistanceScaling(AllTwins);
		StoreCameraState();

		// Only clear dirty when every twin had a finalized position. If any were
		// still at their spawn origin we keep bDirty=true so the next timer tick
		// retries once the geo-referenced transforms land, without waiting for
		// camera input.
		if (bAllTwinsReady)
		{
			bDirty = false;
		}

		OnClustersRecomputed.Broadcast();
	}
	else if (bNeedsRecompute)
	{
		// Expanded or animating: preserve prior behaviour (store camera, clear dirty
		// without recomputing) so the in-flight interaction is not disturbed.
		StoreCameraState();
		bDirty = false;
	}

	// Always: enforce occlusion + composed visibility (no-op in the default config).
	UpdateOcclusionAndVisibility(AllTwins);
}

TArray<AMarkerActor*> UTwinIconClusterManager::SnapshotRegisteredTwins() const
{
	TArray<AMarkerActor*> AllTwins;
	if (OwnerSubsystem)
	{
		// Same world filter the twin registry applied (PIE safety); no world = all.
		const UWorld* World = GetWorld();
		AllTwins.Reserve(RegisteredMarkers.Num());
		for (const TWeakObjectPtr<AMarkerActor>& WeakMarker : RegisteredMarkers)
		{
			AMarkerActor* Marker = WeakMarker.Get();
			if (Marker && (!World || Marker->GetWorld() == World))
			{
				AllTwins.Add(Marker);
			}
		}
	}
	return AllTwins;
}

void UTwinIconClusterManager::ComputeClusters(const TArray<AMarkerActor*>& AllTwins)
{
	APlayerController* PC = GetPlayerController();
	if (!PC || !OwnerSubsystem) return;

	if (AllTwins.Num() == 0)
	{
		ActiveClusters.Empty();
		return;
	}

	// Get selected twins to exclude from clustering
	TSet<AMarkerActor*> SelectedTwins;
	UWorld* World = GetWorld();
	if (World)
	{
		UTurboTwinToolsFrameworkSubsystem* ToolsSub = Cast<UTurboTwinToolsFrameworkSubsystem>(
			UToolsFrameworkSubsystem::GetForWorld(World));
		if (ToolsSub)
		{
			for (AActor* Selected : ToolsSub->GetSelection())
			{
				if (AMarkerActor* SelectedTwin = Cast<AMarkerActor>(Selected))
				{
					SelectedTwins.Add(SelectedTwin);
				}
			}
		}
	}

	// Get camera position for distance check
	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);

	// Project all twin icon positions to screen space
	// Include ALL twins (not just Far) to support proximity clustering
	struct FTwinScreenData
	{
		AMarkerActor* Actor;
		FVector2D ScreenPos;
		FVector WorldPos;
		float CameraDistance;
		bool bValidProjection;
	};

	TArray<FTwinScreenData> ScreenData;
	ScreenData.Reserve(AllTwins.Num());

	for (AMarkerActor* Twin : AllTwins)
	{
		if (!Twin || !Twin->ActorUI) continue;

		// Skip twins with no physical location (their icons are hidden in BeginPlay)
		if (!Twin->IsMarkerPositioned()) continue;

		// If twin is moving then we shouldn't cluster it.
		if (Twin->IsMarkerMoving())
			continue;

		// Skip hidden twins (e.g. Dynamic twins awaiting first location update)
		if (Twin->IsHidden()) continue;

		// Skip selected twins (always show individually)
		if (SelectedTwins.Contains(Twin)) continue;

		// Skip occlusion-culled twins. Their marker is hidden (e.g. the twin is
		// underground / behind a hill), so they must not contribute to a cluster
		// or its member count, otherwise a cluster badge counts a marker the user
		// can never see or select.
		if (OccludedTwins.Contains(Twin)) continue;

		// The RESTING anchor, not the live component: a representative's ActorUI is
		// parked at its cluster's centroid (ApplyClusterState), and reading that
		// back would pull the next centroid toward it pass after pass.
		FVector IconWorldPos = Twin->GetStableMarkerWorldLocation();
		float Distance = FVector::Distance(CamLoc, IconWorldPos);
		FVector2D IconScreenPos;
		bool bProjected = PC->ProjectWorldLocationToScreen(IconWorldPos, IconScreenPos, true);

		if (bProjected)
		{
			ScreenData.Add({ Twin, IconScreenPos, IconWorldPos, Distance, true });
		}
	}

	if (ScreenData.Num() == 0)
	{
		ActiveClusters.Empty();
		return;
	}

	// Union-Find clustering with two criteria:
	// 1. Far twins: screen-space overlap (existing behavior)
	// 2. Any twins within ClusterProximityRadius: world-space proximity
	FUnionFind UF;
	UF.Init(ScreenData.Num());

	// Both criteria run as hash-grid passes instead of an O(n^2) pairwise sweep:
	// every pair that could possibly be within its threshold shares a cell or sits
	// in a neighbouring one, so only those are distance-tested. Per-pair logic is
	// unchanged.

	// Dense-cell cap K=48: a cell holding more than this unions its whole
	// contents and skips the pairwise scan, which is what bounds the degenerate pile
	// (thousands of twins on one spot, e.g. an import with unset positions). At that
	// density one cluster is the right output anyway. Upgrade path if cluster fidelity
	// at extreme density ever matters: exact pairwise inside a mega-cell.
	// Cross-cell neighbour scans are deliberately NOT capped: sampling a dense cell
	// against its neighbours would silently drop merges. Revisit only if measurement
	// on the real 10k project shows a pile straddling a cell boundary is a problem.
	const int32 DenseCellCap = 48;

	// Pass 1: screen-space overlap clustering for ALL twins (previously gated to
	// both-Far). Icons that visually overlap merge regardless of camera distance,
	// so a dense mid/close group clusters instead of stacking.
	{
		// Cell size is pinned to the LARGER threshold. A pair sitting between
		// ClusterMergeDistance and ClusterSplitDistance is still a merge candidate
		// under hysteresis, so it must land within neighbour range or previously
		// merged clusters pop apart: never "optimize" this down to
		// ClusterMergeDistance. Max() also covers a degenerate/misconfigured size.
		const float CellSize = FMath::Max3(ClusterSplitDistance, ClusterMergeDistance, 1.0f);

		TMap<FIntPoint, TArray<int32>> Grid;
		Grid.Reserve(ScreenData.Num());
		for (int32 i = 0; i < ScreenData.Num(); ++i)
		{
			const FIntPoint Cell(
				FMath::FloorToInt32(ScreenData[i].ScreenPos.X / CellSize),
				FMath::FloorToInt32(ScreenData[i].ScreenPos.Y / CellSize));
			Grid.FindOrAdd(Cell).Add(i);
		}

		auto TryUnionPair = [&](int32 A, int32 B)
		{
			// Hysteresis: use larger split distance if twins were previously in the same cluster
			float Threshold = ClusterMergeDistance;
			const int32* PrevClusterA = PreviousClusterMap.Find(ScreenData[A].Actor);
			const int32* PrevClusterB = PreviousClusterMap.Find(ScreenData[B].Actor);
			if (PrevClusterA && PrevClusterB && *PrevClusterA == *PrevClusterB)
			{
				Threshold = ClusterSplitDistance;
			}

			if (FVector2D::Distance(ScreenData[A].ScreenPos, ScreenData[B].ScreenPos) < Threshold)
			{
				UF.Union(A, B);
			}
		};

		// Forward half of the 8 neighbours: for any two adjacent cells exactly one
		// of them lists the other, so every unordered cross-cell pair is tested once.
		static const FIntPoint ForwardNeighbours[] = { { 0, 1 }, { 1, -1 }, { 1, 0 }, { 1, 1 } };

		for (const TPair<FIntPoint, TArray<int32>>& Bin : Grid)
		{
			const TArray<int32>& Cell = Bin.Value;

			if (Cell.Num() > DenseCellCap)
			{
				for (int32 n = 1; n < Cell.Num(); ++n)
				{
					UF.Union(Cell[0], Cell[n]);
				}
			}
			else
			{
				for (int32 a = 0; a < Cell.Num(); ++a)
				{
					for (int32 b = a + 1; b < Cell.Num(); ++b)
					{
						TryUnionPair(Cell[a], Cell[b]);
					}
				}
			}

			for (const FIntPoint& Offset : ForwardNeighbours)
			{
				const TArray<int32>* Neighbour = Grid.Find(Bin.Key + Offset);
				if (!Neighbour) continue;

				for (int32 A : Cell)
				{
					for (int32 B : *Neighbour)
					{
						TryUnionPair(A, B);
					}
				}
			}
		}
	}

	// Pass 2: world-space proximity clustering for any distance.
	if (ClusterProximityRadius > 0.0f)
	{
		const float CellSize = FMath::Max(ClusterProximityRadius, 1.0f);

		TMap<FIntVector, TArray<int32>> Grid;
		Grid.Reserve(ScreenData.Num());
		for (int32 i = 0; i < ScreenData.Num(); ++i)
		{
			const FIntVector Cell(
				FMath::FloorToInt32(ScreenData[i].WorldPos.X / CellSize),
				FMath::FloorToInt32(ScreenData[i].WorldPos.Y / CellSize),
				FMath::FloorToInt32(ScreenData[i].WorldPos.Z / CellSize));
			Grid.FindOrAdd(Cell).Add(i);
		}

		auto TryUnionPair = [&](int32 A, int32 B)
		{
			if (FVector::Distance(ScreenData[A].WorldPos, ScreenData[B].WorldPos) <= ClusterProximityRadius)
			{
				UF.Union(A, B);
			}
		};

		// Forward half of the 26 neighbours (lexicographically positive offsets),
		// same visit-each-unordered-cell-pair-once rule as the screen grid.
		static const FIntVector ForwardNeighbours[] = {
			{ 0, 0, 1 }, { 0, 1, -1 }, { 0, 1, 0 }, { 0, 1, 1 },
			{ 1, -1, -1 }, { 1, -1, 0 }, { 1, -1, 1 },
			{ 1, 0, -1 }, { 1, 0, 0 }, { 1, 0, 1 },
			{ 1, 1, -1 }, { 1, 1, 0 }, { 1, 1, 1 }
		};

		for (const TPair<FIntVector, TArray<int32>>& Bin : Grid)
		{
			const TArray<int32>& Cell = Bin.Value;

			// Same dense-cell cap as the screen pass. Co-located twins land in one world
			// cell, so without this the pile is still O(n^2) here even though the screen
			// pass capped it.
			if (Cell.Num() > DenseCellCap)
			{
				for (int32 n = 1; n < Cell.Num(); ++n)
				{
					UF.Union(Cell[0], Cell[n]);
				}
			}
			else
			{
				for (int32 a = 0; a < Cell.Num(); ++a)
				{
					for (int32 b = a + 1; b < Cell.Num(); ++b)
					{
						TryUnionPair(Cell[a], Cell[b]);
					}
				}
			}

			for (const FIntVector& Offset : ForwardNeighbours)
			{
				const TArray<int32>* Neighbour = Grid.Find(Bin.Key + Offset);
				if (!Neighbour) continue;

				for (int32 A : Cell)
				{
					for (int32 B : *Neighbour)
					{
						TryUnionPair(A, B);
					}
				}
			}
		}
	}

	// Extract connected components
	TMap<int32, TArray<int32>> Components;
	for (int32 i = 0; i < ScreenData.Num(); ++i)
	{
		int32 Root = UF.Find(i);
		Components.FindOrAdd(Root).Add(i);
	}

	// Build clusters (only groups with >1 member)
	TArray<FTwinCluster> NewClusters;
	TMap<TWeakObjectPtr<AMarkerActor>, int32> NewClusterMap;

	int32 ClusterIdx = 0;
	for (auto& Pair : Components)
	{
		if (Pair.Value.Num() <= 1)
		{
			continue; // Singleton - not a cluster
		}

		FTwinCluster Cluster;
		Cluster.ClusterId = ClusterIdx;
		Cluster.ScreenCentroid = FVector2D::ZeroVector;
		Cluster.WorldCentroid = FVector::ZeroVector;

		for (int32 MemberIdx : Pair.Value)
		{
			const FTwinScreenData& Data = ScreenData[MemberIdx];
			Cluster.Members.Add(Data.Actor);
			Cluster.ScreenCentroid += Data.ScreenPos;
			Cluster.WorldCentroid += Data.WorldPos;
			NewClusterMap.Add(Data.Actor, ClusterIdx);
		}

		Cluster.ScreenCentroid /= static_cast<float>(Cluster.Members.Num());
		Cluster.WorldCentroid /= static_cast<float>(Cluster.Members.Num());

		// Select representative: prefer previous representative for stability
		AMarkerActor* ChosenRep = nullptr;
		for (const TObjectPtr<AMarkerActor>& Member : Cluster.Members)
		{
			if (CurrentRepresentatives.Contains(Member.Get()))
			{
				ChosenRep = Member.Get();
				break;
			}
		}
		// Otherwise pick member closest to screen centroid
		if (!ChosenRep)
		{
			float BestDist = TNumericLimits<float>::Max();
			for (int32 MemberIdx : Pair.Value)
			{
				const FTwinScreenData& Data = ScreenData[MemberIdx];
				float Dist = FVector2D::DistSquared(Data.ScreenPos, Cluster.ScreenCentroid);
				if (Dist < BestDist)
				{
					BestDist = Dist;
					ChosenRep = Data.Actor;
				}
			}
		}
		Cluster.Representative = ChosenRep;

		// Mark as proximity cluster if the representative is within Far distance
		if (ChosenRep)
		{
			for (int32 MemberIdx : Pair.Value)
			{
				if (ScreenData[MemberIdx].Actor == ChosenRep)
				{
					Cluster.bIsProximityCluster = ScreenData[MemberIdx].CameraDistance <= FarDistanceThreshold;
					break;
				}
			}
		}

		NewClusters.Add(MoveTemp(Cluster));
		ClusterIdx++;
	}

	ActiveClusters = MoveTemp(NewClusters);
	PreviousClusterMap = MoveTemp(NewClusterMap);
}

void UTwinIconClusterManager::ApplyClusterState()
{
	// Build the set of twins to hide: all cluster members EXCEPT representatives
	TSet<TWeakObjectPtr<AMarkerActor>> NewHiddenTwins;
	TSet<TWeakObjectPtr<AMarkerActor>> NewRepresentatives;

	for (const FTwinCluster& Cluster : ActiveClusters)
	{
		for (const TObjectPtr<AMarkerActor>& Member : Cluster.Members)
		{
			if (Member && Member != Cluster.Representative)
			{
				NewHiddenTwins.Add(Member);
			}
		}
		if (Cluster.Representative)
		{
			NewRepresentatives.Add(Cluster.Representative);
		}
	}

	// Collect twins that need to split (were hidden, now should be shown)
	TArray<AMarkerActor*> TwinsToSplit;
	for (const TWeakObjectPtr<AMarkerActor>& WeakTwin : HiddenTwins)
	{
		if (!NewHiddenTwins.Contains(WeakTwin))
		{
			if (AMarkerActor* Twin = WeakTwin.Get())
			{
				TwinsToSplit.Add(Twin);
			}
		}
	}

	// Collect twins that need to merge (not hidden before, now should be hidden)
	// Group by representative for batched animation starts
	TMap<AMarkerActor*, TArray<AMarkerActor*>> MergeGroups;
	for (const TWeakObjectPtr<AMarkerActor>& WeakTwin : NewHiddenTwins)
	{
		if (!HiddenTwins.Contains(WeakTwin))
		{
			if (AMarkerActor* Twin = WeakTwin.Get())
			{
				// Find this twin's representative from the new clusters
				AMarkerActor* Rep = nullptr;
				for (const FTwinCluster& Cluster : ActiveClusters)
				{
					if (Cluster.Members.Contains(Twin) && Cluster.Representative)
					{
						Rep = Cluster.Representative;
						break;
					}
				}
				if (Rep)
				{
					MergeGroups.FindOrAdd(Rep).Add(Twin);
				}
				else
				{
					// No representative found — hide instantly
					HideTwinIcon(Twin);
				}
			}
		}
	}

	// Build the previous representative map for future split lookups
	TMap<TWeakObjectPtr<AMarkerActor>, TWeakObjectPtr<AMarkerActor>> NewPreviousRepMap;
	for (const FTwinCluster& Cluster : ActiveClusters)
	{
		for (const TObjectPtr<AMarkerActor>& Member : Cluster.Members)
		{
			if (Member && Member != Cluster.Representative)
			{
				NewPreviousRepMap.Add(Member, Cluster.Representative);
			}
		}
	}

	// Start split animations (twins sliding out from representative)
	if (TwinsToSplit.Num() > 0 && ClusterAnimationDuration > 0.0f)
	{
		// Group splitting twins by their previous representative
		TMap<AMarkerActor*, TArray<AMarkerActor*>> SplitGroups;
		for (AMarkerActor* Twin : TwinsToSplit)
		{
			TWeakObjectPtr<AMarkerActor>* PrevRep = PreviousRepresentativeMap.Find(Twin);
			AMarkerActor* Rep = PrevRep ? PrevRep->Get() : nullptr;
			if (Rep)
			{
				SplitGroups.FindOrAdd(Rep).Add(Twin);
			}
			else
			{
				// No previous representative — show instantly
				ShowTwinIcon(Twin);
			}
		}
		for (auto& Pair : SplitGroups)
		{
			StartSplitAnimations(Pair.Value, Pair.Key);
		}
	}
	else
	{
		// No animation — show instantly
		for (AMarkerActor* Twin : TwinsToSplit)
		{
			ShowTwinIcon(Twin);
		}
	}

	// Start merge animations (twins sliding into representative)
	if (ClusterAnimationDuration > 0.0f)
	{
		for (auto& Pair : MergeGroups)
		{
			StartMergeAnimations(Pair.Value, Pair.Key);
		}
	}
	else
	{
		// No animation — hide instantly
		for (auto& Pair : MergeGroups)
		{
			for (AMarkerActor* Twin : Pair.Value)
			{
				HideTwinIcon(Twin);
			}
		}
	}

	PreviousRepresentativeMap = MoveTemp(NewPreviousRepMap);
	HiddenTwins = MoveTemp(NewHiddenTwins);

	// Clear delegates on twins that are no longer representatives, and put their
	// marker back on their own anchor (it was parked at the cluster centroid).
	for (const TWeakObjectPtr<AMarkerActor>& WeakRep : CurrentRepresentatives)
	{
		if (!NewRepresentatives.Contains(WeakRep))
		{
			if (AMarkerActor* Rep = WeakRep.Get())
			{
				ClearRepresentativeDelegates(Rep);
				if (Rep->ActorUI)
				{
					Rep->ActorUI->SetRelativeLocation(Rep->MarkerRestRelativeLocation);
				}
			}
		}
	}

	// Setup delegates and badges on new or updated representatives
	TSet<TWeakObjectPtr<AMarkerActor>> NewProximityRepresentatives;
	for (int32 i = 0; i < ActiveClusters.Num(); ++i)
	{
		const FTwinCluster& Cluster = ActiveClusters[i];
		if (!Cluster.Representative) continue;

		if (Cluster.bIsProximityCluster)
		{
			NewProximityRepresentatives.Add(Cluster.Representative);
		}

		// A representative's marker is visible by definition, but its widget may not
		// exist yet on the pass that promotes it: widget creation otherwise happens
		// later in the update (ShowTwinIcon transitions, ApplyDistanceScaling's
		// steady-state ensure), which is AFTER this wiring runs. Create it here or
		// SetupRepresentativeDelegates silently no-ops on the null widget and the
		// cluster icon becomes unclickable.
		EnsureIconWidget(Cluster.Representative);

		// The badge sits at the MIDPOINT of the members' anchors, not on the
		// representative's own building: six buildings in a row with the "6" on
		// the end one read as "that building is six twins". The
		// spiderfy fan owns the component while the cluster is expanded, so only
		// park it when collapsed; FinalizeSpiderfyCollapse re-parks it.
		if (Cluster.Representative->ActorUI && !Cluster.bIsExpanded)
		{
			Cluster.Representative->ActorUI->SetWorldLocation(Cluster.WorldCentroid);
		}

		bool bWasRepresentative = CurrentRepresentatives.Contains(Cluster.Representative);
		if (!bWasRepresentative)
		{
			// Invalidate detail level cache so ApplyDistanceScaling applies the correct
			// distance-based styling (with draw size multiplier for badge readability)
			PreviousDetailLevels.Remove(Cluster.Representative);
		}

		// (Re)bind EVERY pass, not only for newly promoted reps: the binds are
		// single-cast (overwrite semantics, idempotent), and a bind skipped once
		// because the widget was missing, or dropped with a released widget, would
		// otherwise never retry since the rep stays in CurrentRepresentatives.
		SetupRepresentativeDelegates(Cluster.Representative, i);

		// Always update the badge count (cluster membership may have changed)
		if (Cluster.Representative->ActorUI)
		{
			UDefaultIconWidget* RepWidget = Cast<UDefaultIconWidget>(Cluster.Representative->ActorUI->GetUserWidgetObject());
			if (RepWidget)
			{
				RepWidget->SetClusterBadge(Cluster.Members.Num(), i);
			}
		}
	}

	CurrentRepresentatives = MoveTemp(NewRepresentatives);
	ProximityRepresentatives = MoveTemp(NewProximityRepresentatives);

	// If expanded cluster was dissolved, collapse
	if (ExpandedClusterIndex != INDEX_NONE && !ActiveClusters.IsValidIndex(ExpandedClusterIndex))
	{
		CollapseExpandedCluster();
	}
}

bool UTwinIconClusterManager::IsReadyTwin(const AMarkerActor* Twin)
{
	// Dynamic twins awaiting their first transform are actor-hidden, and
	// None-location twins have no marker.
	return Twin && !Twin->IsHidden() && Twin->IsMarkerPositioned();
}

void UTwinIconClusterManager::EnsureIconWidget(AMarkerActor* TwinActor)
{
	if (!TwinActor || !TwinActor->ActorUI) return;
	if (TwinActor->ActorUI->GetUserWidgetObject()) return;
	// A consumer-supplied widget class means the component manages its own widget
	// (Blueprint subclasses); pooling only serves class-less components.
	if (TwinActor->ActorUI->GetWidgetClass() != nullptr) return;

	APlayerController* PC = GetPlayerController();
	if (!PC) return;

	UDefaultIconWidget* Widget = CreateWidget<UDefaultIconWidget>(PC, UDefaultIconWidget::StaticClass());
	if (!Widget) return;
	TwinActor->ActorUI->SetWidget(Widget);
	// In Screen space SetWidget only registers with the screen layer if the component
	// is visible right now; otherwise the component's tick retries. The tick is off
	// while no widget is attached (idle-tick fix), so turn it back on here: callers
	// attach before, after, or without a visibility change (representative
	// promotion, steady-state ensure). ReleaseIconWidget turns it off again.
	TwinActor->ActorUI->SetComponentTickEnabled(true);

	// Push twin state (name, DTMI tint, location-mode shape, thumbnail) ...
	TwinActor->NotifyIconWidgetAcquired();

	// ... then manager state, and force a detail-level re-apply on the next
	// scaling pass so size/visibility bands land on the fresh widget.
	Widget->SetDetailLevelColors(FarIconColor, MidIconColor, CloseIconColor);
	Widget->SetSelectedColor(SelectedIconColor);
	PreviousDetailLevels.Remove(TwinActor);
}

void UTwinIconClusterManager::ReleaseIconWidget(AMarkerActor* TwinActor)
{
	if (!TwinActor || !TwinActor->ActorUI) return;
	// Only widgets this manager attached (class-less components) are ours to drop.
	if (TwinActor->ActorUI->GetWidgetClass() != nullptr) return;
	if (!TwinActor->ActorUI->GetUserWidgetObject()) return;

	TwinActor->ActorUI->SetWidget(nullptr);
	// SetWidget re-enabled the tick for the "widget changed" redraw; a screen-space
	// component with no widget never disables itself again, so do it here.
	TwinActor->ActorUI->SetComponentTickEnabled(false);
}

void UTwinIconClusterManager::ShowTwinIcon(AMarkerActor* TwinActor)
{
	// Clustering wants this icon shown (it is NOT clustered away). Honour the
	// remaining global gates: the twin's own readiness, hide-all and occlusion.
	// Deliberately does not read HiddenTwins, because this is also called during
	// the merge/split transition (before HiddenTwins is updated).
	if (!TwinActor || !TwinActor->ActorUI) return;

	const bool bOccluded = OccludedTwins.Contains(TwinActor);
	const bool bShow = IsReadyTwin(TwinActor) && !bHideAllMarkers && !bOccluded;
	// Visibility BEFORE the widget attach: SetWidget only registers with the screen
	// layer when the component is already visible, and otherwise waits for the
	// component's tick, which is off while no widget is attached.
	TwinActor->ActorUI->SetVisibility(bShow);
	if (bShow)
	{
		EnsureIconWidget(TwinActor);
	}
}

void UTwinIconClusterManager::HideTwinIcon(AMarkerActor* TwinActor)
{
	if (TwinActor && TwinActor->ActorUI)
	{
		TwinActor->ActorUI->SetVisibility(false);
		ReleaseIconWidget(TwinActor);
	}

	// Remove from caches so it gets re-evaluated when unclustered
	PreviousDetailLevels.Remove(TwinActor);
	TargetDrawSizes.Remove(TwinActor);
	CurrentDrawSizes.Remove(TwinActor);
}

void UTwinIconClusterManager::ApplyFinalVisibility(AMarkerActor* Twin)
{
	if (!Twin || !Twin->ActorUI) return;

	const bool bClustered = HiddenTwins.Contains(Twin);
	const bool bOccluded = OccludedTwins.Contains(Twin);
	const bool bShow = IsReadyTwin(Twin) && !bHideAllMarkers && !bClustered && !bOccluded;
	// Visibility first, for the same reason as ShowTwinIcon.
	Twin->ActorUI->SetVisibility(bShow);
	if (bShow)
	{
		EnsureIconWidget(Twin);
	}
	else
	{
		ReleaseIconWidget(Twin);
	}
}

void UTwinIconClusterManager::UpdateOcclusionAndVisibility(const TArray<AMarkerActor*>& AllTwins)
{
	// Nothing hides markers (no occlusion, no hide-all): clustering already owns
	// every icon's visibility, so there is nothing to enforce and no trace to pay for.
	if (OcclusionMode == EMarkerOcclusionMode::None && !bHideAllMarkers)
	{
		if (!OccludedTwins.IsEmpty()) { OccludedTwins.Empty(); }
		// Force a full re-sweep if occlusion is later re-enabled.
		StaticsSettledSinceCameraMove.Reset();
		bOcclusionCamStateInit = false;
		return;
	}

	RecomputeOcclusionAndApply(AllTwins);
}

void UTwinIconClusterManager::RecomputeOcclusionAndApply(const TArray<AMarkerActor*>& AllTwins)
{
	APlayerController* PC = GetPlayerController();
	if (!PC || !OwnerSubsystem) return;

	// While a cluster is expanded the icons are laid out by the spiderfy/grid
	// machinery; leave their visibility alone.
	if (ExpandedClusterIndex != INDEX_NONE) return;

	FVector CamLoc; FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);

	// Twins mid merge/split animation manage their own opacity/visibility; skip them.
	TSet<AMarkerActor*> Animating;
	for (const FClusterAnimation& Anim : ActiveAnimations)
	{
		if (AMarkerActor* T = Anim.TwinActor.Get()) { Animating.Add(T); }
	}

	// Recompute the occluded set.
	TSet<TWeakObjectPtr<AMarkerActor>> NewOccluded;
	if (OcclusionMode != EMarkerOcclusionMode::None)
	{
		// Static twins only change occlusion when the CAMERA moves; dynamic twins move
		// themselves and must be re-traced every tick. So when the camera has not moved
		// since the last pass, skip static twins already traced this settle (their
		// result is still valid) and spend traces only on dynamic twins. A camera move
		// clears the settled set, forcing a fresh full sweep.
		const bool bCamMoved = !bOcclusionCamStateInit
			|| FVector::Distance(CamLoc, LastOcclusionCamLoc) > CameraMovementThreshold
			|| (CamRot - LastOcclusionCamRot).GetNormalized().GetManhattanDistance(FRotator::ZeroRotator) > 1.0f;
		LastOcclusionCamLoc = CamLoc;
		LastOcclusionCamRot = CamRot;
		bOcclusionCamStateInit = true;
		if (bCamMoved) { StaticsSettledSinceCameraMove.Reset(); }

		// Lift the line-trace budget while debugging so every twin draws each tick.
		int32 TraceBudget = (CVarMarkerOcclusionDebug.GetValueOnGameThread() > 0)
			? MAX_int32 : MaxOcclusionTracesPerTick;
		const int32 Count = AllTwins.Num();
		// Offset (into the cursor-relative scan) of the last twin that actually
		// consumed a trace this tick. Used to advance the cursor past the batch we
		// processed so the NEXT tick continues the rotation, instead of re-tracing
		// the same leading twins every tick.
		int32 LastTracedOffset = -1;
		for (int32 i = 0; i < Count; ++i)
		{
			// Round-robin start so the line-trace budget rotates across the whole set.
			AMarkerActor* Twin = AllTwins[(OcclusionTraceCursor + i) % Count];
			if (!Twin || !Twin->ActorUI) continue;
			// Mid merge/split: keep the prior verdict. Dropping it would un-occlude the
			// twin, re-cluster it, animate it again and flip clusters with a still camera.
			if (Animating.Contains(Twin))
			{
				if (OccludedTwins.Contains(Twin)) { NewOccluded.Add(Twin); }
				continue;
			}
			if (!IsReadyTwin(Twin)) continue;

			const bool bDynamic = Twin->IsMarkerDynamic();
			// Static twin already traced since the camera last moved, at the same anchor:
			// its occlusion cannot have changed, so keep its previous state without
			// re-tracing. Debug modes bypass this so every twin is evaluated each tick.
			const FVector* SettledAnchor = bDynamic ? nullptr : StaticsSettledSinceCameraMove.Find(Twin);
			if (SettledAnchor && CVarMarkerOcclusionDebug.GetValueOnGameThread() == 0
				&& SettledAnchor->Equals(Twin->GetStableMarkerWorldLocation()))
			{
				if (OccludedTwins.Contains(Twin)) { NewOccluded.Add(Twin); }
				continue;
			}

			const int32 BudgetBefore = TraceBudget;
			const EMarkerOcclusion Result = EvaluateOcclusion(Twin, CamLoc, TraceBudget);
			if (TraceBudget < BudgetBefore)
			{
				LastTracedOffset = i; // a trace was spent here
				if (!bDynamic) { StaticsSettledSinceCameraMove.Add(Twin, Twin->GetStableMarkerWorldLocation()); }
			}

			switch (Result)
			{
			case EMarkerOcclusion::Occluded:
				NewOccluded.Add(Twin);
				break;
			case EMarkerOcclusion::Visible:
				break;
			case EMarkerOcclusion::Undecided:
				// Out of trace budget this tick: keep prior state so it does not flicker.
				if (OccludedTwins.Contains(Twin)) { NewOccluded.Add(Twin); }
				break;
			}
		}
		// Advance the cursor to just past the last twin we traced, so the next tick
		// picks up where this one left off (uniform round-robin). If nothing was
		// traced, leave the cursor put.
		if (Count > 0 && LastTracedOffset >= 0)
		{
			OcclusionTraceCursor = (OcclusionTraceCursor + LastTracedOffset + 1) % Count;
		}
	}

	// Detect any change in the occluded set. A change in EITHER direction needs a
	// clustering recompute: newly occluded twins must drop out of clustering (so a
	// cluster badge stops counting a hidden marker), and newly un-occluded twins
	// rejoin clustering and need a re-scale (clear their detail-level cache).
	// A size difference covers pure adds/removes; the removal loop covers the
	// equal-size case where one twin left and another entered.
	bool bOcclusionChanged = (OccludedTwins.Num() != NewOccluded.Num());
	for (const TWeakObjectPtr<AMarkerActor>& Weak : OccludedTwins)
	{
		if (!NewOccluded.Contains(Weak))
		{
			if (AMarkerActor* T = Weak.Get()) { PreviousDetailLevels.Remove(T); }
			bOcclusionChanged = true;
		}
	}

	OccludedTwins = MoveTemp(NewOccluded);

	// Re-apply composed visibility to every twin (skipping the animating ones).
	for (AMarkerActor* Twin : AllTwins)
	{
		if (!Twin || Animating.Contains(Twin)) continue;
		ApplyFinalVisibility(Twin);
	}

	// Debug mode 2: a steady green dot at the trace target of every twin whose
	// last trace was CLEAR (no hit between camera and twin, i.e. NOT in the
	// occluded set). A green dot on a twin inside a building means the trace is
	// wrongly passing through the wall: exactly the failure we want to spot.
	// Drawn here, off the cached set rather than at trace time, so it persists for
	// twins that were not re-traced this tick. Lifetime spans a couple of update
	// intervals so it stays put between passes instead of blinking. Drawn in the
	// foreground depth-priority group (SDPG_Foreground) so the dot renders on top
	// of geometry and stays readable through walls.
	if (CVarMarkerOcclusionDebug.GetValueOnGameThread() == 2)
	{
		if (UWorld* World = GetWorld())
		{
			const float DotLifetime = FMath::Max(UpdateInterval * 2.5f, 0.5f);
			for (AMarkerActor* Twin : AllTwins)
			{
				if (!Twin || !Twin->ActorUI) continue;
				if (!IsReadyTwin(Twin)) continue;
				if (OccludedTwins.Contains(Twin)) continue; // last trace was a hit
				DrawDebugPoint(World, Twin->GetStableMarkerWorldLocation(), 20.0f, FColor::Green, false, DotLifetime, SDPG_Foreground);
			}
		}
	}

	if (bOcclusionChanged) { MarkDirty(); }
}

EMarkerOcclusion UTwinIconClusterManager::EvaluateOcclusion(AMarkerActor* Twin, const FVector& CamLoc, int32& TraceBudget) const
{
	if (!Twin) return EMarkerOcclusion::Visible;

	UWorld* World = GetWorld();
	if (!World) return EMarkerOcclusion::Visible;

	// Debug draw helper: a screen-space label at the twin coloured by verdict
	// (green = visible, red = occluded, yellow = undecided). Drawn with
	// DrawDebugString rather than DrawDebugPoint so it renders in screen space,
	// always on top of geometry: a world-space point sits at the twin's location
	// and is itself occluded by the building walls, so you can't see the verdict
	// for a twin that is inside a building. The screen-space label stays visible
	// through walls, and includes the twin id so you can tell which twin a stray
	// "occluded"/"visible" verdict belongs to.
	// Mode 1 only: the steady-dot mode (2) draws its own marks in the per-tick pass.
	const bool bDebug = CVarMarkerOcclusionDebug.GetValueOnGameThread() == 1;
	auto DrawDbg = [World, bDebug, Twin](const FVector& Target, EMarkerOcclusion R)
	{
		if (!bDebug) return;
		const FColor Col = (R == EMarkerOcclusion::Occluded) ? FColor::Red
			: (R == EMarkerOcclusion::Visible) ? FColor::Green : FColor::Yellow;
		const TCHAR* Verdict = (R == EMarkerOcclusion::Occluded) ? TEXT("OCC")
			: (R == EMarkerOcclusion::Visible) ? TEXT("VIS") : TEXT("?");
		const FString Text = FString::Printf(TEXT("%s  %s"), Verdict, *Twin->GetMarkerId());
		DrawDebugString(World, Target, Text, /*TestBaseActor=*/ nullptr, Col, 0.3f, /*bDrawShadow=*/ true);
	};

	// Occlusion is decided by a camera->object line trace against COMPLEX (per-triangle)
	// collision. We previously used engine render-visibility (GetLastRenderTimeOnScreen)
	// to avoid needing collision, but it does NOT reflect occlusion for Nanite meshes:
	// the USD->Nanite twin models read as "on screen" even when behind terrain, so they
	// never got hidden. Tracing is reliable but requires occluders to have collision that
	// blocks the traced channel: Visibility for All (terrain, buildings, other twins),
	// the project's TerrainTraceChannel for Terrain (ground only).
	ECollisionChannel Channel = ECC_Visibility;
	if (OcclusionMode == EMarkerOcclusionMode::Terrain)
	{
		const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
		// No terrain channel configured: nothing counts as terrain, so nothing hides.
		if (!Settings || Settings->TerrainTraceChannel == ECC_MAX) return EMarkerOcclusion::Visible;
		Channel = Settings->TerrainTraceChannel;
	}

	// Trace to the marker itself: the question is whether the icon is visible. The
	// RESTING anchor, not the live component, because a cluster representative's
	// ActorUI is parked at its cluster's centroid.
	const FVector Target = Twin->GetStableMarkerWorldLocation();
	// The marker's own geometry (a twin's visual model) must not occlude its icon.
	const AActor* VisualActor = Twin->GetOcclusionIgnoreActor();

	// Budget the traces per tick (round-robin in the caller) for very large scenes.
	if (TraceBudget <= 0) return EMarkerOcclusion::Undecided;
	--TraceBudget;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(MarkerOcclusion), /*bTraceComplex=*/ true);
	Params.AddIgnoredActor(Twin);
	if (VisualActor && VisualActor != Twin) { Params.AddIgnoredActor(VisualActor); }
	if (APlayerController* PC = GetPlayerController())
	{
		if (APawn* Pawn = PC->GetPawn()) { Params.AddIgnoredActor(Pawn); }
	}

	FHitResult Hit;
	const bool bBlocked = World->LineTraceSingleByChannel(Hit, CamLoc, Target, Channel, Params);
	const EMarkerOcclusion R = bBlocked ? EMarkerOcclusion::Occluded : EMarkerOcclusion::Visible;
	DrawDbg(Target, R);
	return R;
}

void UTwinIconClusterManager::SetHideAllMarkers(bool bHide)
{
	if (bHideAllMarkers == bHide) return;
	bHideAllMarkers = bHide;
	// Always re-apply across all twins (covers turning the toggle OFF, where the
	// per-tick pass would otherwise early-return without re-showing anything).
	RecomputeOcclusionAndApply(SnapshotRegisteredTwins());
}

void UTwinIconClusterManager::SetHideLabels(bool bHide)
{
	if (UDefaultIconWidget::bGlobalLabelsSuppressed == bHide) return;
	UDefaultIconWidget::bGlobalLabelsSuppressed = bHide;

	// Labels are drawn in NativePaint; nudge every icon to repaint.
	ForEachTwinIcon([](UDefaultIconWidget* Icon) { Icon->RefreshLabelVisibility(); });
}

bool UTwinIconClusterManager::GetHideLabels() const
{
	return UDefaultIconWidget::bGlobalLabelsSuppressed;
}

void UTwinIconClusterManager::SetDistanceScale(float Scale)
{
	DistanceScale = FMath::Clamp(Scale, 0.1f, 5.0f);
	CloseDistanceThreshold = BaseCloseDistanceThreshold * DistanceScale;
	FarDistanceThreshold = BaseFarDistanceThreshold * DistanceScale;
	// Force every twin to re-bucket its size band, and re-run clustering (which
	// also reads FarDistanceThreshold).
	PreviousDetailLevels.Empty();
	MarkDirty();
}

void UTwinIconClusterManager::SetOcclusionMode(EMarkerOcclusionMode Mode)
{
	if (OcclusionMode == Mode) return;
	OcclusionMode = Mode;
	// Force a full re-sweep on the next pass whatever the change: a new mode traces
	// another channel, so every settled verdict is stale, and None must start clean
	// when a mode is picked again later.
	StaticsSettledSinceCameraMove.Reset();
	bOcclusionCamStateInit = false;
	if (Mode == EMarkerOcclusionMode::None)
	{
		// Clear the occluded set so everything re-buckets, then re-show.
		for (const TWeakObjectPtr<AMarkerActor>& Weak : OccludedTwins)
		{
			if (AMarkerActor* T = Weak.Get()) { PreviousDetailLevels.Remove(T); }
		}
		OccludedTwins.Empty();
		MarkDirty();
	}
	RecomputeOcclusionAndApply(SnapshotRegisteredTwins());
}

void UTwinIconClusterManager::ApplyMarkerDisplayState(const FMarkerDisplayState& State)
{
	// Re-seed the global label flag (a static that survives PIE), rescale from the
	// freshly captured base thresholds, then restore hide-all and occlusion.
	SetHideLabels(State.bHideLabels);
	SetDistanceScale(State.DistanceScale);
	bHideAllMarkers = State.bHideAllMarkers;
	if (OcclusionMode != State.OcclusionMode)
	{
		OcclusionMode = State.OcclusionMode;
		// Another channel: the settled static verdicts are stale (see SetOcclusionMode).
		StaticsSettledSinceCameraMove.Reset();
		bOcclusionCamStateInit = false;
	}
	RecomputeOcclusionAndApply(SnapshotRegisteredTwins());
}

bool UTwinIconClusterManager::ApplyDistanceScaling(const TArray<AMarkerActor*>& AllTwins)
{
	APlayerController* PC = GetPlayerController();
	if (!PC || !OwnerSubsystem) return false;

	// Track whether every twin we visited had a finalized world position. Returned
	// to UpdateClusters so it can keep bDirty=true and retry on the next timer
	// tick (no camera input required) when something wasn't ready yet.
	bool bAllTwinsReady = true;

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);

	// DEBUG: Log camera position and twin count on first few calls to diagnose scaling issues
	static int32 DebugCallCount = 0;
	if (DebugCallCount < 10)
	{
		UE_LOG(LogTemp, Warning, TEXT("ApplyDistanceScaling[%d]: CamLoc=(%.1f, %.1f, %.1f) Twins=%d FarThresh=%.0f CloseThresh=%.0f"),
			DebugCallCount, CamLoc.X, CamLoc.Y, CamLoc.Z, AllTwins.Num(), FarDistanceThreshold, CloseDistanceThreshold);

		for (int32 i = 0; i < FMath::Min(3, AllTwins.Num()); ++i)
		{
			if (AllTwins[i] && AllTwins[i]->ActorUI)
			{
				FVector TwinLoc = AllTwins[i]->ActorUI->GetComponentLocation();
				float Dist = FVector::Distance(CamLoc, TwinLoc);
				FVector2D CurrentSize = AllTwins[i]->ActorUI->GetDrawSize();
				bool bVisible = AllTwins[i]->ActorUI->IsVisible();
				bool bDesiredSize = AllTwins[i]->ActorUI->GetDrawAtDesiredSize();
				UE_LOG(LogTemp, Warning, TEXT("  Twin[%d] '%s': Loc=(%.1f, %.1f, %.1f) Dist=%.1f DrawSize=(%.1f, %.1f) Visible=%d DesiredSize=%d WidgetSpace=%d"),
					i, *AllTwins[i]->GetName(), TwinLoc.X, TwinLoc.Y, TwinLoc.Z, Dist,
					CurrentSize.X, CurrentSize.Y, bVisible, bDesiredSize,
					static_cast<int32>(AllTwins[i]->ActorUI->GetWidgetSpace()));
			}
		}
		DebugCallCount++;
	}

	// Build set of spiderfied twins to skip (their draw size is managed by ExpandAsSpiderfy)
	TSet<TWeakObjectPtr<AMarkerActor>> SpiderfiedTwins;
	if (bIsSpiderfyExpansion && ExpandedClusterIndex != INDEX_NONE)
	{
		for (const FSpiderfyEntry& Entry : SpiderfyEntries)
		{
			SpiderfiedTwins.Add(Entry.TwinActor);
		}
	}

	for (AMarkerActor* Twin : AllTwins)
	{
		// Steady-state widget creation: an unclustered twin's component is visible by
		// default and never receives a Show transition, so this is where its marker
		// widget first comes to life (throttled by the cluster update interval).
		if (Twin && Twin->ActorUI && IsReadyTwin(Twin) && !bHideAllMarkers
			&& !HiddenTwins.Contains(Twin) && !OccludedTwins.Contains(Twin))
		{
			EnsureIconWidget(Twin);
		}

		if (!Twin || !Twin->ActorUI || !Twin->ActorUI->IsVisible()) continue;

		// Skip spiderfied twins — they use uniform SpiderfyIconDrawSize
		if (SpiderfiedTwins.Contains(Twin)) continue;

		const FVector IconWorldPos = Twin->ActorUI->GetComponentLocation();

		// Detect twins whose geo-referenced transform hasn't landed yet: their
		// icon component still sits at the spawn origin while the camera has
		// already teleported far away. Only kicks in on the FIRST appearance
		// (no cache entry) so a twin that legitimately sits near world origin
		// is treated normally once we've processed it once.
		// NOTE: deliberately tested against the ICON, not the actor. Twins whose geometry is
		// authored relative to a shared USD scene root legitimately sit at the world origin
		// forever — an actor-based test would classify every one of them as "not ready", skip
		// the TargetDrawSizes/PreviousDetailLevels writes below, and hold bDirty high on every
		// update. The icon anchor rises above the geometry (and, when displaced, moves out over
		// it), so it clears the threshold exactly when the twin is genuinely ready to draw.
		if (!PreviousDetailLevels.Contains(Twin))
		{
			const bool bIconNearOrigin = IconWorldPos.SizeSquared() < (100.0f * 100.0f);
			const bool bCamFarFromOrigin = CamLoc.SizeSquared() > (5000.0f * 5000.0f);
			if (bIconNearOrigin && bCamFarFromOrigin)
			{
				bAllTwinsReady = false;
				continue;
			}
		}

		bool bIsRep = CurrentRepresentatives.Contains(Twin);

		float Distance = FVector::Distance(CamLoc, IconWorldPos);

		// Determine detail level from distance
		ETwinIconDetailLevel Level;
		float DrawSize;
		if (Distance > FarDistanceThreshold)
		{
			Level = ETwinIconDetailLevel::Far;
			DrawSize = FarIconDrawSize;
		}
		else if (Distance < CloseDistanceThreshold)
		{
			Level = ETwinIconDetailLevel::Close;
			DrawSize = CloseIconDrawSize;
		}
		else
		{
			Level = ETwinIconDetailLevel::Mid;
			DrawSize = MidIconDrawSize;
		}

		// All representatives get multiplied draw size for badge readability
		if (bIsRep)
		{
			DrawSize *= RepresentativeDrawSizeMultiplier;
		}

		// Record the RESTING detail-level size as this twin's base draw size, for
		// EVERY twin and every pass — ABOVE the unchanged-level early-continue so the
		// per-frame ticker (which overlays the hover size) always has a fresh base.
		// The actual draw size, plus any hover enlargement, are applied by
		// TickSizeInterpolation as a pure function of the current cursor position.
		TargetDrawSizes.Add(Twin, DrawSize);
		EnsureSizeInterpTickerActive();

		// Skip the per-level widget work (visibility/colors/label) when the detail
		// level is unchanged — the base size above is still refreshed regardless.
		ETwinIconDetailLevel* PreviousLevel = PreviousDetailLevels.Find(Twin);
		if (PreviousLevel && *PreviousLevel == Level && !bIsRep) continue;

		// Apply detail level to widget (visibility/color changes at threshold boundaries)
		UDefaultIconWidget* IconWidget = Cast<UDefaultIconWidget>(Twin->ActorUI->GetUserWidgetObject());
		if (IconWidget)
		{
			IconWidget->SetDetailLevelColors(FarIconColor, MidIconColor, CloseIconColor);
			IconWidget->SetSelectedColor(SelectedIconColor);
			IconWidget->SetDetailLevel(Level);
		}

		PreviousDetailLevels.Add(Twin, Level);
	}

	return bAllTwinsReady;
}

void UTwinIconClusterManager::SetupRepresentativeDelegates(AMarkerActor* Rep, int32 ClusterIndex)
{
	if (!Rep || !Rep->ActorUI) return;

	UDefaultIconWidget* RepWidget = Cast<UDefaultIconWidget>(Rep->ActorUI->GetUserWidgetObject());
	if (!RepWidget) return;

	// Click-to-expand: bind click delegate on the representative
	RepWidget->OnClusterRepresentativeClicked.BindUObject(this, &UTwinIconClusterManager::HandleRepresentativeClicked);

	// Hover on representative still cancels/starts grace timer when expanded
	RepWidget->OnClusterRepresentativeHovered.BindLambda([this](int32 /*ClusterIndex*/)
	{
		if (ExpandedClusterIndex != INDEX_NONE)
		{
			UWorld* W = GetWorld();
			if (W) W->GetTimerManager().ClearTimer(HoverGraceTimerHandle);
		}
	});
	RepWidget->OnClusterRepresentativeUnhovered.BindLambda([this]()
	{
		if (ExpandedClusterIndex != INDEX_NONE && bIsSpiderfyExpansion && !bSpiderfyAnimating && !bKeepExpandedOnLeave)
		{
			UWorld* W = GetWorld();
			if (W)
			{
				W->GetTimerManager().SetTimer(
					HoverGraceTimerHandle,
					FTimerDelegate::CreateLambda([this]() { CollapseExpandedCluster(); }),
					0.3f,
					false
				);
			}
		}
	});

	// Draw size is managed by ApplyDistanceScaling with multiplier for all reps
}

void UTwinIconClusterManager::ClearRepresentativeDelegates(AMarkerActor* Rep)
{
	if (!Rep || !Rep->ActorUI) return;

	UDefaultIconWidget* RepWidget = Cast<UDefaultIconWidget>(Rep->ActorUI->GetUserWidgetObject());
	if (!RepWidget) return;

	RepWidget->OnClusterRepresentativeClicked.Unbind();
	RepWidget->OnClusterRepresentativeHovered.Unbind();
	RepWidget->OnClusterRepresentativeUnhovered.Unbind();
	RepWidget->SetClusterBadge(0);

	// Invalidate detail level cache so ApplyDistanceScaling recalculates the correct size
	PreviousDetailLevels.Remove(Rep);
}

void UTwinIconClusterManager::HandleRepresentativeClicked(int32 ClusterIndex)
{
	// Remember the click for HandleSecondClick: by the second click a spiderfied representative has
	// lost its badge and the cluster index may have been rebuilt, so keep the members.
	LastRepClickMembers.Reset();
	if (ActiveClusters.IsValidIndex(ClusterIndex))
	{
		for (const TObjectPtr<AMarkerActor>& Member : ActiveClusters[ClusterIndex].Members)
		{
			LastRepClickMembers.Add(Member.Get());
		}
	}
	LastRepClickTime = FPlatformTime::Seconds();
	LastRepClickPos = FSlateApplication::IsInitialized()
		? FVector2D(FSlateApplication::Get().GetCursorPos())
		: FVector2D::ZeroVector;

	ExpandCluster(ClusterIndex);
}

bool UTwinIconClusterManager::HandleSecondClick(const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || LastRepClickMembers.IsEmpty())
	{
		return false;
	}
	const double SinceClick = FPlatformTime::Seconds() - LastRepClickTime;
	if (SinceClick > ClusterDoubleClickWindowS)
	{
		// Too late for a double click: forget the record so a later press near the badge
		// spot is an ordinary click.
		LastRepClickMembers.Reset();
		return false;
	}
	const float FromClick = FVector2D::Distance(FVector2D(MouseEvent.GetScreenSpacePosition()), LastRepClickPos);
	if (FromClick > ClusterDoubleClickSlopPx)
	{
		UE_LOG(LogTemp, Log, TEXT("Cluster double click: press %.0f px from the badge click (limit %.0f), not a double click"),
			FromClick, ClusterDoubleClickSlopPx);
		return false;
	}

	// The first click opened the fan or grid; close it before flying (no fan-in animation,
	// the camera is about to move anyway).
	TArray<TWeakObjectPtr<AMarkerActor>> Members = MoveTemp(LastRepClickMembers);
	LastRepClickMembers.Reset();
	bSwallowNextLeftRelease = true;
	UE_LOG(LogTemp, Log, TEXT("Cluster double click: flying to %d members (%.2f s, %.0f px after the badge click)"),
		Members.Num(), SinceClick, FromClick);
	CollapseExpandedCluster(/*bImmediate=*/ true);
	FlyToMembers(Members);
	return true;
}

bool UTwinIconClusterManager::ConsumeSecondClickRelease(const FPointerEvent& MouseEvent)
{
	if (!bSwallowNextLeftRelease || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return false;
	}
	bSwallowNextLeftRelease = false;
	return true;
}

void UTwinIconClusterManager::FlyToMembers(const TArray<TWeakObjectPtr<AMarkerActor>>& Members)
{
	ATurboTwinCameraController* CameraPC = Cast<ATurboTwinCameraController>(GetPlayerController());
	if (!CameraPC)
	{
		return;
	}

	// Members' geometry centres (not pivots: a USD shared-root asset's pivot can sit far
	// from its meshes), the same point FlyToTwin frames.
	FBox Bounds(ForceInit);
	for (const TWeakObjectPtr<AMarkerActor>& WeakMember : Members)
	{
		if (const AMarkerActor* Member = WeakMember.Get())
		{
			const ATwinActor* Twin = Cast<ATwinActor>(Member);
			Bounds += Twin ? Twin->GetGeometryCentreWorldLocation() : Member->GetActorLocation();
		}
	}
	if (!Bounds.IsValid)
	{
		return;
	}
	const FVector Center = Bounds.GetCenter();
	const float Radius = Bounds.GetExtent().Size();

	// Keep the current heading and tilt: framing a group is "show me these", not a swing
	// around them. Stand back far enough that the sphere fits the narrower half fov
	// (PlayerCameraManager reports the horizontal fov).
	FVector ViewLoc;
	FRotator ViewRot;
	CameraPC->GetPlayerViewPoint(ViewLoc, ViewRot);
	const float HFovDeg = CameraPC->PlayerCameraManager ? CameraPC->PlayerCameraManager->GetFOVAngle() : 90.0f;
	int32 ViewW = 0, ViewH = 0;
	CameraPC->GetViewportSize(ViewW, ViewH);
	const float Aspect = (ViewW > 0 && ViewH > 0) ? static_cast<float>(ViewW) / static_cast<float>(ViewH) : 16.0f / 9.0f;
	const float HalfH = FMath::DegreesToRadians(HFovDeg) * 0.5f;
	const float HalfV = FMath::Atan(FMath::Tan(HalfH) / Aspect);
	const float HalfNarrow = FMath::Max(FMath::Min(HalfH, HalfV), KINDA_SMALL_NUMBER);
	const float Distance = FMath::Max(Radius / FMath::Sin(HalfNarrow) * ClusterFrameMargin, ClusterFrameMinDistanceCm);

	// Duration 0 = derived from the distance; look-at blend 0 = aim at the centre all the way.
	CameraPC->FlyToLocationWithLookAt(Center - ViewRot.Vector() * Distance, Center, /*Duration=*/ 0.0f, /*LookAtBlendStart=*/ 0.0f);
}

void UTwinIconClusterManager::ComputeSpiderfyLayout(const FTwinCluster& Cluster, APlayerController* PC)
{
	SpiderfyEntries.Empty();
	if (!PC) return;

	int32 TotalCount = Cluster.Members.Num();
	if (TotalCount == 0) return;

	// Compute screen-space centroid as circle center
	FVector2D CentroidScreen = FVector2D::ZeroVector;
	int32 ProjectedCount = 0;
	for (const TObjectPtr<AMarkerActor>& MemberPtr : Cluster.Members)
	{
		AMarkerActor* Member = MemberPtr.Get();
		if (!Member || !Member->ActorUI) continue;
		FVector2D MemberScreen;
		if (PC->ProjectWorldLocationToScreen(Member->ActorUI->GetComponentLocation(), MemberScreen, true))
		{
			CentroidScreen += MemberScreen;
			ProjectedCount++;
		}
	}
	if (ProjectedCount == 0) return;
	CentroidScreen /= static_cast<float>(ProjectedCount);

	// All members fan out in a circle around the centroid
	int32 SlotIndex = 0;
	for (const TObjectPtr<AMarkerActor>& MemberPtr : Cluster.Members)
	{
		AMarkerActor* Member = MemberPtr.Get();
		if (!Member || !Member->ActorUI) continue;

		float Angle = static_cast<float>(SlotIndex) * 2.0f * PI / static_cast<float>(TotalCount);
		FVector2D SlotScreenPos = CentroidScreen + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * SpiderfyRadius;

		FVector MemberWorldPos = Member->ActorUI->GetComponentLocation();
		FVector2D MemberScreenPos;
		if (!PC->ProjectWorldLocationToScreen(MemberWorldPos, MemberScreenPos, true))
		{
			MemberScreenPos = CentroidScreen; // fallback
		}

		FSpiderfyEntry Entry;
		Entry.TwinActor = Member;
		Entry.TargetScreenOffset = SlotScreenPos - MemberScreenPos;
		Entry.ElapsedTime = 0.0f;
		Entry.Duration = SpiderfyAnimDuration;
		Entry.bFanningOut = true;
		SpiderfyEntries.Add(MoveTemp(Entry));

		SlotIndex++;
	}

	// The members' widget components are pulled toward the camera (depth-based screen
	// z-order above all surrounding markers; the fan-out is a render translation only)
	// by HandleSpiderfyPostActorTick, after this frame's camera update.
}

void UTwinIconClusterManager::HandleSpiderfyPostActorTick(UWorld* InWorld, ELevelTick /*TickType*/, float /*DeltaSeconds*/)
{
	if (InWorld == GetWorld() && bIsSpiderfyExpansion && ExpandedClusterIndex != INDEX_NONE)
	{
		PullSpiderfyMembersToCamera();
	}
}

void UTwinIconClusterManager::PullSpiderfyMembersToCamera()
{
	APlayerController* PC = GetPlayerController();
	if (!PC)
	{
		return;
	}

	// Runs from OnWorldPostActorTick, after UpdateCameraManager: this is the camera the
	// frame renders with. (It used to run on the core ticker, before the camera update; a
	// member pulled to 1 m along the previous frame's ray landed behind the camera on the
	// first frame of any move, so an arrow-key refocus made the open spider flicker.)
	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const double BoostDepth = SpiderfyZBoostDistance;

	for (const FSpiderfyEntry& Entry : SpiderfyEntries)
	{
		AMarkerActor* Member = Entry.TwinActor.Get();
		if (!Member || !Member->ActorUI)
		{
			continue;
		}

		// Anchor = where the marker would sit if not pulled, so dynamic twins keep tracking their
		// actor. Uses the twin's own stable-anchor accessor rather than re-deriving from the
		// value captured at fan-out, so a model that finishes loading mid-spiderfy re-anchors
		// the fan-out too instead of pinning it to the pre-load spot.
		const FVector Anchor = Member->GetStableMarkerWorldLocation();

		const FVector ToAnchor = Anchor - CamLoc;
		const double Dist = ToAnchor.Size();
		if (Dist <= BoostDepth)
		{
			// Already nearer than the boost depth: sit on the anchor
			// (also undoes an earlier pull; nothing else re-anchors a spiderfied member).
			Member->ActorUI->SetWorldLocation(Anchor);
			continue;
		}

		// Same view ray => identical screen projection; only the depth changes. The selected
		// member goes a little nearer still, so it draws above its overlapping siblings.
		const double Depth = Member->IsMarkerSelected() ? BoostDepth * 0.5 : BoostDepth;
		Member->ActorUI->SetWorldLocation(CamLoc + ToAnchor * (Depth / Dist));
	}
}

bool UTwinIconClusterManager::TickSpiderfy(float DeltaTime)
{
	APlayerController* PC = GetPlayerController();
	if (!PC || ExpandedClusterIndex == INDEX_NONE || !ActiveClusters.IsValidIndex(ExpandedClusterIndex))
	{
		FinalizeSpiderfyCollapse();
		return false;
	}

	const FTwinCluster& Cluster = ActiveClusters[ExpandedClusterIndex];

	// Compute screen-space centroid each frame (handles camera movement)
	FVector2D CentroidScreen = FVector2D::ZeroVector;
	int32 ProjectedCount = 0;
	for (const FSpiderfyEntry& Entry : SpiderfyEntries)
	{
		AMarkerActor* Member = Entry.TwinActor.Get();
		if (!Member || !Member->ActorUI) continue;
		FVector2D MemberScreen;
		if (PC->ProjectWorldLocationToScreen(Member->ActorUI->GetComponentLocation(), MemberScreen, true))
		{
			CentroidScreen += MemberScreen;
			ProjectedCount++;
		}
	}
	if (ProjectedCount == 0)
	{
		FinalizeSpiderfyCollapse();
		return false;
	}
	CentroidScreen /= static_cast<float>(ProjectedCount);

	bool bAllComplete = true;
	TArray<FVector2D> MemberPositions;
	MemberPositions.Reserve(SpiderfyEntries.Num());

	const float DpiScale = GetViewportDpiScale();
	int32 TotalCount = SpiderfyEntries.Num();

	for (int32 i = 0; i < SpiderfyEntries.Num(); ++i)
	{
		FSpiderfyEntry& Entry = SpiderfyEntries[i];
		AMarkerActor* Member = Entry.TwinActor.Get();
		if (!Member || !Member->ActorUI)
		{
			MemberPositions.Add(CentroidScreen);
			continue;
		}

		Entry.ElapsedTime += DeltaTime;
		float Alpha = FMath::Clamp(Entry.ElapsedTime / Entry.Duration, 0.0f, 1.0f);

		// Ease-out cubic: 1 - (1 - t)^3
		float EasedAlpha = 1.0f - FMath::Pow(1.0f - Alpha, 3.0f);

		// Recalculate slot position each frame (camera movement)
		float Angle = static_cast<float>(i) * 2.0f * PI / static_cast<float>(TotalCount);
		FVector2D SlotScreenPos = CentroidScreen + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * SpiderfyRadius;

		FVector MemberWorldPos = Member->ActorUI->GetComponentLocation();
		FVector2D MemberScreenPos;
		if (!PC->ProjectWorldLocationToScreen(MemberWorldPos, MemberScreenPos, true))
		{
			MemberScreenPos = CentroidScreen;
		}

		FVector2D TargetOffset = SlotScreenPos - MemberScreenPos;
		FVector2D StartOffset = CentroidScreen - MemberScreenPos;

		FVector2D Translation;
		float Opacity;
		if (Entry.bFanningOut)
		{
			// Fan-out: from centroid to slot position
			Translation = FMath::Lerp(StartOffset, TargetOffset, EasedAlpha);
			Opacity = EasedAlpha;
		}
		else
		{
			// Fan-in: from slot position back to centroid
			Translation = FMath::Lerp(TargetOffset, StartOffset, EasedAlpha);
			Opacity = 1.0f - EasedAlpha;
		}

		if (UWidget* Widget = Member->ActorUI->GetUserWidgetObject())
		{
			// Render transforms are in DPI-scaled Slate units; Translation stays in
			// viewport pixels for the line positions below
			Widget->SetRenderTranslation(Translation / DpiScale);
			Widget->SetRenderOpacity(Opacity);
		}

		// Compute absolute position for line drawing
		FVector2D AbsPos = MemberScreenPos + Translation;
		MemberPositions.Add(AbsPos);

		if (Alpha < 1.0f)
		{
			bAllComplete = false;
		}
	}

	// Update lines widget
	if (SpiderfyLinesWidget)
	{
		SpiderfyLinesWidget->UpdateLines(CentroidScreen, MemberPositions);
	}

	if (bAllComplete)
	{
		if (SpiderfyEntries.Num() > 0 && !SpiderfyEntries[0].bFanningOut)
		{
			// Fan-in complete — finalize collapse
			FinalizeSpiderfyCollapse();
			return false;
		}
		// Fan-out complete — stop suppressing grace timer
		bSpiderfyAnimating = false;
	}

	// DISMISS GUARD for a wheel the cursor never entered: hover leave events are
	// swallowed while the fan-out plays (OnSpiderfyMemberUnhovered early-outs on
	// bSpiderfyAnimating), so a wheel opened and then abandoned would stay open until
	// a hover round-trip. Derive intent from current state each frame instead: cursor
	// over a member cancels the grace timer; cursor moved well past the wheel starts
	// it (same timer + collapse the unhover path uses).
	if (!bSpiderfyAnimating && !bKeepExpandedOnLeave && SpiderfyEntries.Num() > 0 && SpiderfyEntries[0].bFanningOut)
	{
		if (UWorld* World = GetWorld())
		{
			if (IsCursorOverExpandedUI())
			{
				World->GetTimerManager().ClearTimer(HoverGraceTimerHandle);
			}
			else if (!World->GetTimerManager().IsTimerActive(HoverGraceTimerHandle))
			{
				float MouseX = 0.0f, MouseY = 0.0f;
				const float DismissRadius = SpiderfyRadius + SpiderfyDismissMoveSlackPx;
				if (PC->GetMousePosition(MouseX, MouseY) &&
					FVector2D::Distance(FVector2D(MouseX, MouseY), SpiderfyOpenMousePos) > DismissRadius)
				{
					World->GetTimerManager().SetTimer(
						HoverGraceTimerHandle,
						FTimerDelegate::CreateLambda([this]() { CollapseExpandedCluster(); }),
						0.3f,
						false
					);
				}
			}
		}
	}

	return true; // Keep ticking
}

void UTwinIconClusterManager::EnsureSpiderfyTickerActive()
{
	if (!SpiderfyPostTickHandle.IsValid())
	{
		SpiderfyPostTickHandle = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &UTwinIconClusterManager::HandleSpiderfyPostActorTick);
	}
	if (bSpiderfyTickerActive) return;

	SpiderfyTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UTwinIconClusterManager::TickSpiderfy));
	bSpiderfyTickerActive = true;
}

bool UTwinIconClusterManager::IsCursorOverExpandedUI() const
{
	if (ExpandedClusterIndex == INDEX_NONE || !ActiveClusters.IsValidIndex(ExpandedClusterIndex))
	{
		return ExpandedGridWidget && ExpandedGridWidget->IsHovered();
	}

	const FTwinCluster& Cluster = ActiveClusters[ExpandedClusterIndex];

	if (!bIsSpiderfyExpansion)
	{
		if (ExpandedGridWidget && ExpandedGridWidget->IsHovered())
		{
			return true;
		}
		// The representative's own icon counts as UI: a click on it must reach the
		// existing toggle handler, not the click-outside dismissal (which would
		// collapse on mouse-down and let the button's click re-expand on mouse-up).
		if (Cluster.Representative && Cluster.Representative->ActorUI)
		{
			UUserWidget* RepWidget = Cluster.Representative->ActorUI->GetUserWidgetObject();
			return RepWidget && RepWidget->IsHovered();
		}
		return false;
	}

	// Spiderfy: any fanned member (the representative fans out with the members)
	for (const TObjectPtr<AMarkerActor>& MemberPtr : Cluster.Members)
	{
		AMarkerActor* Member = MemberPtr.Get();
		if (!Member || !Member->ActorUI) continue;
		UUserWidget* Widget = Member->ActorUI->GetUserWidgetObject();
		if (Widget && Widget->IsHovered())
		{
			return true;
		}
	}
	return false;
}

bool UTwinIconClusterManager::TickExpandedDismiss(float /*DeltaTime*/)
{
	if (ExpandedClusterIndex == INDEX_NONE)
	{
		// Nothing expanded anymore — let the ticker die
		ExpandedDismissTickerHandle.Reset();
		bExpandedDismissTickerActive = false;
		return false;
	}

	if (APlayerController* PC = GetPlayerController())
	{
		// Clicks consumed by UMG (grid items, member icons) never reach PlayerInput,
		// so this only sees clicks that fell through to the world/viewport.
		const bool bClickedAny = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton)
			|| PC->WasInputKeyJustPressed(EKeys::RightMouseButton)
			|| PC->WasInputKeyJustPressed(EKeys::MiddleMouseButton);

		if (PC->WasInputKeyJustPressed(EKeys::Escape) || (bClickedAny && !IsCursorOverExpandedUI()))
		{
			CollapseExpandedCluster();
		}
	}

	return true;
}

void UTwinIconClusterManager::EnsureExpandedDismissTickerActive()
{
	if (bExpandedDismissTickerActive) return;

	ExpandedDismissTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UTwinIconClusterManager::TickExpandedDismiss));
	bExpandedDismissTickerActive = true;
}

void UTwinIconClusterManager::StopExpandedDismissTicker()
{
	if (!bExpandedDismissTickerActive) return;

	FTSTicker::GetCoreTicker().RemoveTicker(ExpandedDismissTickerHandle);
	ExpandedDismissTickerHandle.Reset();
	bExpandedDismissTickerActive = false;
}

void UTwinIconClusterManager::StopSpiderfyTicker()
{
	if (SpiderfyPostTickHandle.IsValid())
	{
		FWorldDelegates::OnWorldPostActorTick.Remove(SpiderfyPostTickHandle);
		SpiderfyPostTickHandle.Reset();
	}
	if (!bSpiderfyTickerActive) return;

	FTSTicker::GetCoreTicker().RemoveTicker(SpiderfyTickerHandle);
	SpiderfyTickerHandle.Reset();
	bSpiderfyTickerActive = false;
}

void UTwinIconClusterManager::FinalizeSpiderfyCollapse()
{
	// Get the representative before clearing state
	AMarkerActor* Rep = nullptr;
	if (ActiveClusters.IsValidIndex(ExpandedClusterIndex))
	{
		Rep = ActiveClusters[ExpandedClusterIndex].Representative;
	}

	// Reset render state and hide all spiderfied members
	for (FSpiderfyEntry& Entry : SpiderfyEntries)
	{
		AMarkerActor* Member = Entry.TwinActor.Get();
		if (!Member || !Member->ActorUI) continue;

		// Undo the toward-camera depth pull (screen z-order boost).
		// Restore the twin's CURRENT resting anchor, not the one captured at fan-out: a model can
		// finish loading (OnDemand pak) while its cluster is expanded, which re-anchors the marker
		// and makes the captured value stale. Restoring the stale one would strand the marker at
		// its pre-load spot — historically a small Z error, but a permanent horizontal error now
		// that the anchor also carries XY.
		// The representative goes back to the cluster's centroid (where its badge
		// lives, see ApplyClusterState), every other member to its own anchor.
		if (Member == Rep && ActiveClusters.IsValidIndex(ExpandedClusterIndex))
		{
			Member->ActorUI->SetWorldLocation(ActiveClusters[ExpandedClusterIndex].WorldCentroid);
		}
		else
		{
			Member->ActorUI->SetRelativeLocation(Member->MarkerRestRelativeLocation);
		}

		if (UWidget* Widget = Member->ActorUI->GetUserWidgetObject())
		{
			Widget->SetRenderTranslation(FVector2D::ZeroVector);
			Widget->SetRenderOpacity(1.0f);
		}

		// Restore disabled visual if it was applied
		UDefaultIconWidget* MemberWidget = Cast<UDefaultIconWidget>(Member->ActorUI->GetUserWidgetObject());
		if (MemberWidget && MemberWidget->bIsDisabledVisual)
		{
			MemberWidget->SetDisabledVisual(false);
		}

		ClearSpiderfyMemberCallbacks(Member);

		// Hide non-representative members (they go back to being clustered)
		if (Member != Rep)
		{
			HideTwinIcon(Member);
		}
	}
	SpiderfyEntries.Empty();

	// Remove lines widget
	if (SpiderfyLinesWidget)
	{
		SpiderfyLinesWidget->RemoveFromParent();
		SpiderfyLinesWidget = nullptr;
	}

	StopSpiderfyTicker();

	// Restore badge, draw size, and detail level on the representative
	if (ActiveClusters.IsValidIndex(ExpandedClusterIndex))
	{
		FTwinCluster& Cluster = ActiveClusters[ExpandedClusterIndex];
		Cluster.bIsExpanded = false;

		if (Cluster.Representative && Cluster.Representative->ActorUI)
		{
			UDefaultIconWidget* RepWidget = Cast<UDefaultIconWidget>(Cluster.Representative->ActorUI->GetUserWidgetObject());
			if (RepWidget)
			{
				RepWidget->SetClusterBadge(Cluster.Members.Num(), ExpandedClusterIndex);
			}

			// Invalidate all caches so ApplyDistanceScaling restores correct
			// distance-based detail level and multiplied draw size
			PreviousDetailLevels.Remove(Cluster.Representative);
			TargetDrawSizes.Remove(Cluster.Representative);
			CurrentDrawSizes.Remove(Cluster.Representative);
		}
	}

	ExpandedClusterIndex = INDEX_NONE;
	bIsSpiderfyExpansion = false;
	bSpiderfyAnimating = false;

	// Force recompute on next update to restore correct sizes
	bDirty = true;
}

void UTwinIconClusterManager::ClearSpiderfyMemberCallbacks(AMarkerActor* Member)
{
	if (!Member || !Member->ActorUI) return;

	UDefaultIconWidget* Widget = Cast<UDefaultIconWidget>(Member->ActorUI->GetUserWidgetObject());
	if (Widget)
	{
		Widget->OnSpiderfyMemberHovered = nullptr;
		Widget->OnSpiderfyMemberUnhovered = nullptr;
	}
}

bool UTwinIconClusterManager::HasActiveAnimations() const
{
	return ActiveAnimations.Num() > 0;
}

bool UTwinIconClusterManager::TickAnimations(float DeltaTime)
{
	APlayerController* PC = GetPlayerController();
	if (!PC)
	{
		CancelAllAnimations();
		return false;
	}

	for (int32 i = ActiveAnimations.Num() - 1; i >= 0; --i)
	{
		FClusterAnimation& Anim = ActiveAnimations[i];

		AMarkerActor* Twin = Anim.TwinActor.Get();
		AMarkerActor* Rep = Anim.RepresentativeActor.Get();
		if (!Twin || !Twin->ActorUI || !Rep || !Rep->ActorUI)
		{
			// Clean up widget state before removing
			if (Twin && Twin->ActorUI)
			{
				if (UWidget* Widget = Twin->ActorUI->GetUserWidgetObject())
				{
					Widget->SetRenderTranslation(FVector2D::ZeroVector);
					Widget->SetRenderOpacity(1.0f);
				}
				if (Anim.bIsMerge) HideTwinIcon(Twin);
			}
			ActiveAnimations.RemoveAtSwap(i);
			continue;
		}

		Anim.ElapsedTime += DeltaTime;
		float Alpha = FMath::Clamp(Anim.ElapsedTime / Anim.Duration, 0.0f, 1.0f);

		// Ease-out cubic: 1 - (1 - t)^3
		float EasedAlpha = 1.0f - FMath::Pow(1.0f - Alpha, 3.0f);

		// Project both positions to screen each frame (handles camera movement)
		FVector TwinWorldPos = Twin->ActorUI->GetComponentLocation();
		FVector RepWorldPos = Rep->ActorUI->GetComponentLocation();
		FVector2D TwinScreenPos, RepScreenPos;
		bool bTwinProj = PC->ProjectWorldLocationToScreen(TwinWorldPos, TwinScreenPos, true);
		bool bRepProj = PC->ProjectWorldLocationToScreen(RepWorldPos, RepScreenPos, true);

		FVector2D ScreenDelta = FVector2D::ZeroVector;
		if (bTwinProj && bRepProj)
		{
			ScreenDelta = RepScreenPos - TwinScreenPos;
		}

		// Merge: slide from own position (0,0) toward rep (delta)
		// Split: slide from rep (delta) toward own position (0,0)
		FVector2D Translation;
		if (Anim.bIsMerge)
		{
			Translation = ScreenDelta * EasedAlpha;
		}
		else
		{
			Translation = ScreenDelta * (1.0f - EasedAlpha);
		}

		float NewOpacity = FMath::Lerp(Anim.StartOpacity, Anim.EndOpacity, EasedAlpha);

		if (UWidget* Widget = Twin->ActorUI->GetUserWidgetObject())
		{
			// Render transforms are in DPI-scaled Slate units, not viewport pixels
			Widget->SetRenderTranslation(Translation / GetViewportDpiScale());
			Widget->SetRenderOpacity(NewOpacity);
		}

		// Animation complete
		if (Alpha >= 1.0f)
		{
			if (UWidget* Widget = Twin->ActorUI->GetUserWidgetObject())
			{
				Widget->SetRenderTranslation(FVector2D::ZeroVector);
				Widget->SetRenderOpacity(1.0f);
			}

			if (Anim.bIsMerge)
			{
				HideTwinIcon(Twin);
			}

			ActiveAnimations.RemoveAtSwap(i);
		}
	}

	if (ActiveAnimations.Num() == 0)
	{
		StopAnimationTicker();
		MarkDirty(); // Trigger recompute now that animations are done
		return false;
	}

	return true; // Keep ticking
}

void UTwinIconClusterManager::StartMergeAnimations(const TArray<AMarkerActor*>& TwinsToHide, AMarkerActor* Representative)
{
	if (!Representative || !Representative->ActorUI) return;

	for (AMarkerActor* Twin : TwinsToHide)
	{
		if (!Twin || !Twin->ActorUI) continue;

		// Cancel any existing animation on this twin (e.g., an in-progress split)
		for (int32 i = ActiveAnimations.Num() - 1; i >= 0; --i)
		{
			if (ActiveAnimations[i].TwinActor.Get() == Twin)
			{
				// Reset render translation from cancelled animation
				if (UWidget* Widget = Twin->ActorUI->GetUserWidgetObject())
				{
					Widget->SetRenderTranslation(FVector2D::ZeroVector);
				}
				ActiveAnimations.RemoveAtSwap(i);
				break;
			}
		}

		FClusterAnimation Anim;
		Anim.TwinActor = Twin;
		Anim.RepresentativeActor = Representative;
		Anim.StartOpacity = 1.0f;
		Anim.EndOpacity = 0.0f;
		Anim.Duration = ClusterAnimationDuration;
		Anim.bIsMerge = true;

		// Get current opacity if mid-animation
		if (UWidget* Widget = Twin->ActorUI->GetUserWidgetObject())
		{
			Anim.StartOpacity = Widget->GetRenderOpacity();
		}

		ActiveAnimations.Add(MoveTemp(Anim));
	}

	EnsureAnimationTickerActive();
}

void UTwinIconClusterManager::StartSplitAnimations(const TArray<AMarkerActor*>& TwinsToShow, AMarkerActor* Representative)
{
	if (!Representative || !Representative->ActorUI) return;

	APlayerController* PC = GetPlayerController();

	for (AMarkerActor* Twin : TwinsToShow)
	{
		if (!Twin || !Twin->ActorUI) continue;

		// Cancel any existing animation on this twin
		for (int32 i = ActiveAnimations.Num() - 1; i >= 0; --i)
		{
			if (ActiveAnimations[i].TwinActor.Get() == Twin)
			{
				if (UWidget* Widget = Twin->ActorUI->GetUserWidgetObject())
				{
					Widget->SetRenderTranslation(FVector2D::ZeroVector);
				}
				ActiveAnimations.RemoveAtSwap(i);
				break;
			}
		}

		// Make the twin visible (it was hidden) with initial opacity 0
		ShowTwinIcon(Twin);
		if (UWidget* Widget = Twin->ActorUI->GetUserWidgetObject())
		{
			Widget->SetRenderOpacity(0.0f);

			// Set initial screen-space offset so the icon appears at the representative's position
			if (PC)
			{
				FVector TwinWorldPos = Twin->ActorUI->GetComponentLocation();
				FVector RepWorldPos = Representative->ActorUI->GetComponentLocation();
				FVector2D TwinScreen, RepScreen;
				if (PC->ProjectWorldLocationToScreen(TwinWorldPos, TwinScreen, true) &&
					PC->ProjectWorldLocationToScreen(RepWorldPos, RepScreen, true))
				{
					// Render transforms are in DPI-scaled Slate units, not viewport pixels
					Widget->SetRenderTranslation((RepScreen - TwinScreen) / GetViewportDpiScale());
				}
			}
		}

		FClusterAnimation Anim;
		Anim.TwinActor = Twin;
		Anim.RepresentativeActor = Representative;
		Anim.StartOpacity = 0.0f;
		Anim.EndOpacity = 1.0f;
		Anim.Duration = ClusterAnimationDuration;
		Anim.bIsMerge = false;

		ActiveAnimations.Add(MoveTemp(Anim));
	}

	EnsureAnimationTickerActive();
}

void UTwinIconClusterManager::CancelAllAnimations()
{
	for (FClusterAnimation& Anim : ActiveAnimations)
	{
		AMarkerActor* Twin = Anim.TwinActor.Get();
		if (!Twin || !Twin->ActorUI) continue;

		// Reset render transform and opacity
		if (UWidget* Widget = Twin->ActorUI->GetUserWidgetObject())
		{
			Widget->SetRenderTranslation(FVector2D::ZeroVector);
			Widget->SetRenderOpacity(1.0f);
		}

		if (Anim.bIsMerge)
		{
			HideTwinIcon(Twin);
		}
	}

	ActiveAnimations.Empty();
	StopAnimationTicker();
}

void UTwinIconClusterManager::EnsureAnimationTickerActive()
{
	if (bAnimationTickerActive) return;

	AnimationTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UTwinIconClusterManager::TickAnimations));
	bAnimationTickerActive = true;
}

void UTwinIconClusterManager::StopAnimationTicker()
{
	if (!bAnimationTickerActive) return;

	FTSTicker::GetCoreTicker().RemoveTicker(AnimationTickerHandle);
	AnimationTickerHandle.Reset();
	bAnimationTickerActive = false;
}

bool UTwinIconClusterManager::TickSizeInterpolation(float DeltaTime)
{
	// PURE-FUNCTION HOVER: recompute which single twin is under the cursor RIGHT NOW,
	// every frame. Because nothing about the hover is remembered, a missed Slate
	// enter/leave self-corrects on the very next frame — a marker can never get
	// stuck enlarged. Each twin's target size is simply (hovered ? Hover : base).
	AMarkerActor* Hovered = FindTwinUnderCursor();

	for (auto It = TargetDrawSizes.CreateIterator(); It; ++It)
	{
		AMarkerActor* Twin = It.Key().Get();
		if (!Twin || !Twin->ActorUI || !Twin->ActorUI->IsVisible())
		{
			CurrentDrawSizes.Remove(It.Key());
			It.RemoveCurrent();
			continue;
		}

		const float BaseSize = It.Value();                                  // resting detail-level size
		const float TargetSize = (Twin == Hovered) ? HoverIconDrawSize : BaseSize;

		float* CurrentSizePtr = CurrentDrawSizes.Find(It.Key());
		if (!CurrentSizePtr)
		{
			// First appearance: snap to the resting base, then it can grow on hover.
			CurrentDrawSizes.Add(It.Key(), BaseSize);
			Twin->ActorUI->SetDrawAtDesiredSize(false);
			Twin->ActorUI->SetDrawSize(FVector2D(BaseSize, BaseSize));
			continue;
		}

		const float CurrentSize = *CurrentSizePtr;
		if (FMath::IsNearlyEqual(CurrentSize, TargetSize, 0.5f))
		{
			if (CurrentSize != TargetSize)
			{
				*CurrentSizePtr = TargetSize;
				Twin->ActorUI->SetDrawAtDesiredSize(false);
				Twin->ActorUI->SetDrawSize(FVector2D(TargetSize, TargetSize));
			}
			continue; // settled — no per-frame SetDrawSize churn
		}

		const float NewSize = FMath::FInterpTo(CurrentSize, TargetSize, DeltaTime, SizeInterpSpeed);
		*CurrentSizePtr = NewSize;
		Twin->ActorUI->SetDrawAtDesiredSize(false);
		Twin->ActorUI->SetDrawSize(FVector2D(NewSize, NewSize));
	}

	// The corrective loop runs continuously while any markers are tracked, so the
	// per-frame cursor poll above always runs (the keep-alive no longer depends on
	// any hover flag). It stops only when there are no tracked markers.
	if (TargetDrawSizes.Num() == 0)
	{
		StopSizeInterpTicker();
		return false;
	}
	return true;
}

void UTwinIconClusterManager::EnsureSizeInterpTickerActive()
{
	if (bSizeInterpTickerActive) return;

	SizeInterpTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UTwinIconClusterManager::TickSizeInterpolation));
	bSizeInterpTickerActive = true;
}

void UTwinIconClusterManager::StopSizeInterpTicker()
{
	if (!bSizeInterpTickerActive) return;

	FTSTicker::GetCoreTicker().RemoveTicker(SizeInterpTickerHandle);
	SizeInterpTickerHandle.Reset();
	bSizeInterpTickerActive = false;
}

float UTwinIconClusterManager::GetViewportDpiScale() const
{
	UWorld* World = GetWorld();
	const float Scale = World ? UWidgetLayoutLibrary::GetViewportScale(World) : 1.0f;
	return FMath::Max(Scale, KINDA_SMALL_NUMBER);
}

AMarkerActor* UTwinIconClusterManager::FindTwinUnderCursor() const
{
	APlayerController* PC = GetPlayerController();
	UWorld* World = GetWorld();
	if (!PC || !World || TargetDrawSizes.Num() == 0)
	{
		return nullptr;
	}

	// Cursor and marker centers are BOTH in DPI-aware viewport-local Slate space —
	// the same space as the screen-space marker's DrawSize. (Verified in UE 5.6:
	// GetMousePositionOnViewport and ProjectWorldLocationToWidgetPosition both
	// resolve through GetViewportWidgetHostGeometry().AbsoluteToLocal, so DPI is
	// baked in identically on both sides — do NOT divide by GetViewportScale.)
	const FVector2D MousePos = UWidgetLayoutLibrary::GetMousePositionOnViewport(World);

	AMarkerActor* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();

	// Iterating TargetDrawSizes (the tracked, resting-sized twins) naturally excludes
	// spiderfied members — ExpandAsSpiderfy removes them from this map and owns their
	// size separately, so they are never hover-enlarged.
	for (const TPair<TWeakObjectPtr<AMarkerActor>, float>& Pair : TargetDrawSizes)
	{
		AMarkerActor* Twin = Pair.Key.Get();
		if (!Twin || !Twin->ActorUI || !Twin->ActorUI->IsVisible())
		{
			continue;
		}
		// Cluster representatives show a count badge, not a thumbnail — never enlarge.
		if (CurrentRepresentatives.Contains(Twin))
		{
			continue;
		}
		// Only twins currently showing a model thumbnail are hover-enlargeable.
		UDefaultIconWidget* IconWidget = Cast<UDefaultIconWidget>(Twin->ActorUI->GetUserWidgetObject());
		if (!IconWidget || !IconWidget->IsThumbnailEligible())
		{
			continue;
		}

		FVector2D MarkerPos;
		if (!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, Twin->ActorUI->GetComponentLocation(), MarkerPos, /*bPlayerViewportRelative=*/false))
		{
			continue; // off-screen / behind camera
		}

		// Hit-test against the RESTING base half-extent (Pair.Value), NEVER the live
		// (possibly enlarged) DrawSize — so enlarging a marker can never widen its own
		// exit region. This is the linchpin of the no-stuck guarantee. The marker uses
		// the default centered pivot, so the symmetric +/- HalfExtent box is correct.
		const float HalfExtent = Pair.Value * 0.5f + HoverHitMarginPx;
		if (FMath::Abs(MousePos.X - MarkerPos.X) > HalfExtent ||
			FMath::Abs(MousePos.Y - MarkerPos.Y) > HalfExtent)
		{
			continue;
		}

		// Nearest marker center wins when two overlapping boxes both contain the cursor.
		const float DistSq = FVector2D::DistSquared(MousePos, MarkerPos);
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Twin;
		}
	}

	return Best;
}

bool UTwinIconClusterManager::HasCameraMovedSignificantly() const
{
	APlayerController* PC = GetPlayerController();
	if (!PC) return false;

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);

	float DistMoved = FVector::Distance(CamLoc, LastCameraLocation);
	float RotDelta = (CamRot - LastCameraRotation).GetNormalized().GetManhattanDistance(FRotator::ZeroRotator);

	return DistMoved > CameraMovementThreshold || RotDelta > 1.0f;
}

void UTwinIconClusterManager::StoreCameraState()
{
	APlayerController* PC = GetPlayerController();
	if (!PC) return;

	PC->GetPlayerViewPoint(LastCameraLocation, LastCameraRotation);
}

APlayerController* UTwinIconClusterManager::GetPlayerController() const
{
	UWorld* World = GetWorld();
	if (!World) return nullptr;
	return World->GetFirstPlayerController();
}

UWorld* UTwinIconClusterManager::GetWorld() const
{
	return UGenericUtilityFunctions::GetEditorOrGameWorld(OwnerSubsystem);
}
