// Copyright 2026 Arvikasoft.

#include "Tools/TwinSelectionToolBase.h"

#include "InteractiveToolManager.h"
#include "TurboTwinToolsFrameworkSubsystem.h"
#include "TwinActor.h"
#include "TurboTwinSubsystem.h"
#include "Tools/TwinInteractionInterface.h"
#include "STDBMultiplayerSubsystem.h"
#include "STDBFunctionLibrary.h"
#include "Helpers/STDBHelperUtilities.h"
#include "Camera/TurboTwinCameraController.h"

#include "Drawing/PreviewGeometryActor.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "Framework/Application/SlateApplication.h"

#include "Components/RelationshipVisualiserComponent.h"
#include "Components/Geospatial/GeoLineStringVisualActor.h"
#include "Slate/SRelationshipLinkTooltip.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Blueprint/WidgetLayoutLibrary.h"

#if WITH_EDITOR
#include "Editor.h"
#endif

/** Same window as the Bevy viewer's DOUBLE_CLICK_WINDOW (400 ms). */
static constexpr double IconDoubleClickWindowSec = 0.4;

// -----  Setup / Shutdown  -----

void UTwinSelectionToolBase::Setup()
{
	Super::Setup();

	// Register left-click behavior
	FTestIfHitByClickDelegate SingleClickHitDelegate;
	SingleClickHitDelegate.BindDynamic(this, &UTwinSelectionToolBase::TestSingleClickHit);

	FOnHitByClickDelegate SingleClickDelegate;
	SingleClickDelegate.BindDynamic(this, &UTwinSelectionToolBase::OnSingleClick);

	FMouseBehaviorModiferCheckDelegate ModifierCheckDelegate;
	ModifierCheckDelegate.BindDynamic(this, &UTwinSelectionToolBase::CheckModifiers);

	AddSingleClickBehavior(SingleClickHitDelegate, SingleClickDelegate, ModifierCheckDelegate, 100,
		EScriptableToolMouseButton::LeftButton, true);

	// Double-click on a twin mesh flies the camera to it (the first click of the pair has
	// already selected it through the single-click behavior above).
	FTestIfHitByClickDelegate DoubleClickHitDelegate;
	DoubleClickHitDelegate.BindDynamic(this, &UTwinSelectionToolBase::TestDoubleClickHit);
	FOnHitByClickDelegate DoubleClickDelegate;
	DoubleClickDelegate.BindDynamic(this, &UTwinSelectionToolBase::OnDoubleClick);
	FMouseBehaviorModiferCheckDelegate DoubleClickModifierDelegate;
	DoubleClickModifierDelegate.BindDynamic(this, &UTwinSelectionToolBase::CheckDoubleClickModifiers);
	AddDoubleClickBehavior(DoubleClickHitDelegate, DoubleClickDelegate, DoubleClickModifierDelegate, 90,
		EScriptableToolMouseButton::LeftButton, true);

	// Right-click on a twin mesh opens the same context menu as right-clicking its marker icon.
	FTestIfHitByClickDelegate RightClickHitDelegate;
	RightClickHitDelegate.BindDynamic(this, &UTwinSelectionToolBase::TestRightClickHit);
	FOnHitByClickDelegate RightClickDelegate;
	RightClickDelegate.BindDynamic(this, &UTwinSelectionToolBase::OnRightClick);
	FMouseBehaviorModiferCheckDelegate RightClickModifierDelegate;
	RightClickModifierDelegate.BindDynamic(this, &UTwinSelectionToolBase::CheckRightClickModifiers);
	AddSingleClickBehavior(RightClickHitDelegate, RightClickDelegate, RightClickModifierDelegate, 100,
		EScriptableToolMouseButton::RightButton, true);

	// Register hover behavior that drives the relationship-link tooltip and geo-line hover
	// (brighten + twin name). It only captures hover while the cursor is over a relationship
	// line or geo line (TestRelationshipHover), so it never interferes with other interactions.
	FBeginHoverSequenceHitTestDelegate HoverHitDelegate;
	HoverHitDelegate.BindDynamic(this, &UTwinSelectionToolBase::TestRelationshipHover);
	FOnBeginHoverDelegate HoverBeginDelegate;
	HoverBeginDelegate.BindDynamic(this, &UTwinSelectionToolBase::OnRelationshipHoverBegin);
	FOnUpdateHoverDelegate HoverUpdateDelegate;
	HoverUpdateDelegate.BindDynamic(this, &UTwinSelectionToolBase::OnRelationshipHoverUpdate);
	FOnEndHoverDelegate HoverEndDelegate;
	HoverEndDelegate.BindDynamic(this, &UTwinSelectionToolBase::OnRelationshipHoverEnd);
	FMouseBehaviorModiferCheckDelegate HoverModifierDelegate;
	HoverModifierDelegate.BindDynamic(this, &UTwinSelectionToolBase::CheckHoverModifiers);
	AddMouseHoverBehavior(HoverHitDelegate, HoverBeginDelegate, HoverUpdateDelegate, HoverEndDelegate,
		HoverModifierDelegate, 100);

	// Register F key for camera focus
	FOnKeyStateToggleDelegate FocusKeyPressedDelegate;
	FocusKeyPressedDelegate.BindDynamic(this, &UTwinSelectionToolBase::OnFocusKeyPressed);

	FOnKeyStateToggleDelegate FocusKeyReleasedDelegate;
	FOnForceEndCaptureDelegate_ScriptableTools FocusForceEndDelegate;

	FMouseBehaviorModiferCheckDelegate FocusModifierCheckDelegate;
	FocusModifierCheckDelegate.BindDynamic(this, &UTwinSelectionToolBase::CheckFocusKeyModifiers);
	AddSingleKeyInputBehavior(FocusKeyPressedDelegate, FocusKeyReleasedDelegate, FocusForceEndDelegate,
		EKeys::F, FocusModifierCheckDelegate, 40);

	// Register ESC key for clearing selection
	FOnKeyStateToggleDelegate EscKeyPressedDelegate;
	EscKeyPressedDelegate.BindDynamic(this, &UTwinSelectionToolBase::OnEscKeyPressed);
	FOnKeyStateToggleDelegate EscKeyReleasedDelegate;
	FOnForceEndCaptureDelegate_ScriptableTools EscForceEndDelegate;

	FMouseBehaviorModiferCheckDelegate EscModifierCheckDelegate;
	EscModifierCheckDelegate.BindDynamic(this, &UTwinSelectionToolBase::CheckFocusKeyModifiers);
	AddSingleKeyInputBehavior(EscKeyPressedDelegate, EscKeyReleasedDelegate, EscForceEndDelegate,
		EKeys::Escape, EscModifierCheckDelegate, 30);

	// Bind MP selection sync
	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (World)
	{
		UTurboTwinToolsFrameworkSubsystem* ToolsSub = Cast<UTurboTwinToolsFrameworkSubsystem>(
			UToolsFrameworkSubsystem::GetForWorld(World));

		if (ToolsSub)
		{
			MpSelectionSyncHandle = ToolsSub->OnSelectionModified.AddLambda(
				[](UTurboTwinToolsFrameworkSubsystem* Sub)
				{
					if (!Sub || !Sub->GetWorld()) return;

					UGameInstance* GI = Sub->GetWorld()->GetGameInstance();
					USTDBMultiplayerSubsystem* MpSub = GI ? GI->GetSubsystem<USTDBMultiplayerSubsystem>() : nullptr;
					if (!MpSub || !MpSub->IsPresenceReady()) return;

					TArray<FString> TwinIds;
					for (AActor* Actor : Sub->GetSelection())
					{
						ATwinActor* TA = Cast<ATwinActor>(Actor);
						if (TA)
						{
							FString Id = TA->GetTwinId();
							if (!Id.IsEmpty())
							{
								TwinIds.Add(Id);
							}
						}
					}
					MpSub->SyncSelectionToMP(TwinIds);
				});
		}
	}
}

void UTwinSelectionToolBase::Shutdown(EToolShutdownType ShutdownType)
{
	// Unbind MP sync
	if (MpSelectionSyncHandle.IsValid())
	{
		UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
		if (World)
		{
			UTurboTwinToolsFrameworkSubsystem* ToolsSub = Cast<UTurboTwinToolsFrameworkSubsystem>(
				UToolsFrameworkSubsystem::GetForWorld(World));
			if (ToolsSub)
			{
				ToolsSub->OnSelectionModified.Remove(MpSelectionSyncHandle);
			}
		}
		MpSelectionSyncHandle.Reset();
	}

	// Remove the relationship-link tooltip from the viewport if it's still up.
	HideRelationshipTooltip();

	Super::Shutdown(ShutdownType);
}

void UTwinSelectionToolBase::BeginDestroy()
{
	// Live Coding's hot-reload garbage-collects the old class instance without
	// calling Shutdown(). UScriptableInteractiveTool::ToolDrawableGeometry's
	// destructor ensures ParentActor==nullptr, so we proactively Disconnect()
	// it here in case Shutdown() never ran.
	if (ToolDrawableGeometry && ToolDrawableGeometry->ParentActor)
	{
		ToolDrawableGeometry->Disconnect();
	}

	// Live Coding GC can bypass Shutdown(); make sure the tooltip widget is gone.
	HideRelationshipTooltip();

	Super::BeginDestroy();
}

// -----  OnTick  -----

void UTwinSelectionToolBase::OnTick(float DeltaTime)
{
	Super::OnTick(DeltaTime);

	// Process deferred selection clearing
	if (bPendingClearSelection)
	{
		bPendingClearSelection = false;
		ClearPickedTwinId();

		UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
		if (World)
		{
			UTurboTwinToolsFrameworkSubsystem* ToolsSub = Cast<UTurboTwinToolsFrameworkSubsystem>(
				UToolsFrameworkSubsystem::GetForWorld(World));

			if (ToolsSub && ToolsSub->GetSelection().Num() > 0)
			{
				// Notify subclass for each deselected actor before clearing
				for (AActor* Actor : ToolsSub->GetSelection())
				{
					OnTwinDeselected(Actor);
				}
				ToolsSub->ClearSelection();
			}
		}
	}

	TrackRightPressTravel();

	// (Camera focus is driven by ATurboTwinCameraController::FlyToTwin, see FocusOnActors.
	//  The flight component handles per-tick interpolation, obstacle avoidance, and the
	//  FlyTo mode transition; no per-tick work needed here.)
}

// -----  Click Behavior Callbacks  -----

FInputRayHit UTwinSelectionToolBase::TestSingleClickHit(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton)
{
	FHitResult HitResult;
	AActor* HitActor = PerformTwinRaycast(ClickPos.WorldRay, HitResult);
	const bool bTwinHit = HitActor && HitActor->Implements<UTwinInteractionInterface>();
	const float TwinDist = bTwinHit ? HitResult.Distance : TNumericLimits<float>::Max();

	// Also capture clicks that land on a relationship line, even when a twin mesh sits
	// behind it. Report the closer of the two so the depth sort (here and vs other
	// behaviors) matches what OnSingleClick actually selects.
	float LineRayDist;
	const bool bLineHit = FindRelationshipLineAtCursor(ClickPos, LineRayDist) != nullptr;

	// And clicks on a geo line (selects the twin that owns it).
	float GeoRayDist;
	const bool bGeoHit = FindGeoLineAtCursor(ClickPos, GeoRayDist) != nullptr;

	float Best = TNumericLimits<float>::Max();
	if (bTwinHit) Best = FMath::Min(Best, TwinDist);
	if (bLineHit) Best = FMath::Min(Best, LineRayDist);
	if (bGeoHit) Best = FMath::Min(Best, GeoRayDist);

	return (bTwinHit || bLineHit || bGeoHit) ? FInputRayHit(Best) : FInputRayHit();
}

void UTwinSelectionToolBase::OnSingleClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton)
{
	if (MouseButton != EScriptableToolMouseButton::LeftButton)
	{
		return;
	}

	FHitResult HitResult;
	AActor* HitActor = PerformTwinRaycast(ClickPos.WorldRay, HitResult);
	const bool bTwinHit = HitActor && HitActor->Implements<UTwinInteractionInterface>();
	const float TwinDist = bTwinHit ? HitResult.Distance : TNumericLimits<float>::Max();

	// A relationship line may also lie under the cursor. Lines are drawn floating between
	// marker icons and frequently pass in front of a large twin mesh (e.g. a stacker), so
	// the twin raycast can "hit through" the line. Prefer whichever is closer to the camera
	// instead of always favouring the twin — otherwise clicking a line over a big mesh just
	// re-selects that mesh's twin and the navigation appears to do nothing.
	float LineRayDist;
	AActor* FarActor = FindRelationshipLineAtCursor(ClickPos, LineRayDist);
	const bool bLineHit = FarActor != nullptr;

	float GeoRayDist;
	AGeoLineStringVisualActor* GeoLine = FindGeoLineAtCursor(ClickPos, GeoRayDist);
	const float GeoDist = GeoLine ? GeoRayDist : TNumericLimits<float>::Max();

	if (bLineHit && LineRayDist <= TwinDist && LineRayDist <= GeoDist)
	{
		TrySelectTwinFromRelationshipLine(ClickPos);
		return;
	}

	// A geo line in front of the twin mesh selects the twin that owns the line.
	if (GeoLine && GeoDist < TwinDist)
	{
		SelectTwinActor(GeoLine->GetOwner());
		return;
	}

	if (bTwinHit)
	{
		SelectTwinActor(HitActor);
	}
}

bool UTwinSelectionToolBase::CheckModifiers(const FInputDeviceState& InputDeviceState)
{
	// Update modifier key states
	if (SupportsMultiSelect())
	{
		bAddToSelectionEnabled = FInputDeviceState::IsShiftKeyDown(InputDeviceState);
		bToggleSelectionEnabled = !bAddToSelectionEnabled;
	}
	else
	{
		bAddToSelectionEnabled = false;
		bToggleSelectionEnabled = true; // Always replace
	}

	// Only process left-click; let right-click pass through to camera
	if (InputDeviceState.Mouse.Right.bPressed)
	{
		return false;
	}

	if (InputDeviceState.Mouse.Left.bPressed)
	{
		FHitResult HitResult;
		AActor* HitActor = PerformTwinRaycast(InputDeviceState.Mouse.WorldRay, HitResult);

		if (HitActor && HitActor->Implements<UTwinInteractionInterface>())
		{
			return true;
		}

		// A click on a relationship line should be handled too (selects the far twin),
		// so let the behavior capture rather than treating it as an empty-space click.
		FInputDeviceRay LineRay(InputDeviceState.Mouse.WorldRay);
		float LineRayDist;
		if (FindRelationshipLineAtCursor(LineRay, LineRayDist) != nullptr)
		{
			return true;
		}
		float GeoRayDist;
		if (FindGeoLineAtCursor(LineRay, GeoRayDist) != nullptr)
		{
			return true;
		}

		// Clicked on empty space — defer clearing to OnTick
		UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
		if (World)
		{
			UTurboTwinToolsFrameworkSubsystem* ToolsSub = Cast<UTurboTwinToolsFrameworkSubsystem>(
				UToolsFrameworkSubsystem::GetForWorld(World));
			if ((ToolsSub && ToolsSub->GetSelection().Num() > 0) || !PickedTwinIdWithoutActor.IsEmpty())
			{
				bPendingClearSelection = true;
			}
		}

		return false;
	}

	return false;
}

// -----  Double-Click Behavior Callbacks  -----

FInputRayHit UTwinSelectionToolBase::TestDoubleClickHit(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton)
{
	FHitResult HitResult;
	AActor* HitActor = PerformTwinRaycast(ClickPos.WorldRay, HitResult);
	return (HitActor && HitActor->Implements<UTwinInteractionInterface>()) ? FInputRayHit(HitResult.Distance) : FInputRayHit();
}

void UTwinSelectionToolBase::OnDoubleClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton)
{
	if (MouseButton != EScriptableToolMouseButton::LeftButton) return;

	FHitResult HitResult;
	AActor* HitActor = PerformTwinRaycast(ClickPos.WorldRay, HitResult);
	if (HitActor && HitActor->Implements<UTwinInteractionInterface>())
	{
		FocusOnActors({ HitActor });
	}
}

// -----  Right-Click Behavior Callbacks  -----

FInputRayHit UTwinSelectionToolBase::TestRightClickHit(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton)
{
	FHitResult HitResult;
	AActor* HitActor = PerformTwinRaycast(ClickPos.WorldRay, HitResult);
	return (HitActor && HitActor->Implements<UTwinInteractionInterface>()) ? FInputRayHit(HitResult.Distance) : FInputRayHit();
}

void UTwinSelectionToolBase::OnRightClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton)
{
	if (MouseButton != EScriptableToolMouseButton::RightButton) return;

	// The mouse moved: the press turned the camera, it was not a click.
	if (RightPressTravel > FSlateApplication::Get().GetDragTriggerDistance()) return;

	FHitResult HitResult;
	AActor* HitActor = PerformTwinRaycast(ClickPos.WorldRay, HitResult);
	if (HitActor && HitActor->Implements<UTwinInteractionInterface>())
	{
		OnTwinRightClicked(HitActor);
	}
}

bool UTwinSelectionToolBase::CheckRightClickModifiers(const FInputDeviceState& InputDeviceState)
{
	FHitResult HitResult;
	AActor* HitActor = PerformTwinRaycast(InputDeviceState.Mouse.WorldRay, HitResult);
	return HitActor && HitActor->Implements<UTwinInteractionInterface>();
}

void UTwinSelectionToolBase::TrackRightPressTravel()
{
	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerInput)
	{
		return;
	}

	if (PC->WasInputKeyJustPressed(EKeys::RightMouseButton))
	{
		RightPressTravel = 0.0f;
	}
	if (PC->IsInputKeyDown(EKeys::RightMouseButton))
	{
		// Raw values: GetInputMouseDelta applies the legacy mouse sensitivity (0.07), which
		// would make the threshold 14x larger.
		RightPressTravel += FVector2D(PC->PlayerInput->GetRawKeyValue(EKeys::MouseX),
			PC->PlayerInput->GetRawKeyValue(EKeys::MouseY)).Size();
	}
}

bool UTwinSelectionToolBase::CheckDoubleClickModifiers(const FInputDeviceState& InputDeviceState)
{
	// A modifier click is set editing, never navigation (same rule as the Bevy viewer).
	return !FInputDeviceState::IsShiftKeyDown(InputDeviceState) && !FInputDeviceState::IsCtrlKeyDown(InputDeviceState);
}

// -----  Relationship-line click selection  -----

AActor* UTwinSelectionToolBase::FindRelationshipLineAtCursor(const FInputDeviceRay& CursorPos, float& OutRayDistance)
{
	const FVector RayOrigin = CursorPos.WorldRay.Origin;
	const FVector RayDir = CursorPos.WorldRay.Direction.GetSafeNormal();

	FVector CamLoc = RayOrigin;
	GetViewCameraLocation(CamLoc); // best-effort; falls back to the ray origin

	URelationshipVisualiserComponent::FHoveredRelationship Hit;
	if (URelationshipVisualiserComponent::FindHoveredLineGlobal(RayOrigin, RayDir, CamLoc, Hit))
	{
		OutRayDistance = Hit.RayDistance;
		return Hit.FarActor.Get();
	}

	OutRayDistance = 0.0f;
	return nullptr;
}

bool UTwinSelectionToolBase::TrySelectTwinFromRelationshipLine(const FInputDeviceRay& ClickPos)
{
	const FVector RayOrigin = ClickPos.WorldRay.Origin;
	const FVector RayDir = ClickPos.WorldRay.Direction.GetSafeNormal();

	FVector CamLoc = RayOrigin;
	GetViewCameraLocation(CamLoc); // best-effort; falls back to the ray origin

	URelationshipVisualiserComponent::FHoveredRelationship Hit;
	if (!URelationshipVisualiserComponent::FindHoveredLineGlobal(RayOrigin, RayDir, CamLoc, Hit))
	{
		return false;
	}

	AActor* FarActor = Hit.FarActor.Get();
	if (!FarActor)
	{
		return false;
	}

	// Hide the source twin's relationships before navigating away. The clicked line
	// belongs to the source (near) twin; once we jump to the far twin its links would
	// otherwise linger. We clear it here rather than relying on a consumer's selection
	// bookkeeping, because relationships can be lit without that twin being the
	// "selected" one (e.g. shown straight from the context menu).
	if (ATwinActor* NearTwin = Cast<ATwinActor>(Hit.NearActor.Get()))
	{
		if (NearTwin != FarActor && NearTwin->IsRelationshipsHighlighted())
		{
			NearTwin->RemoveRelationshipVisuals();
		}
	}

	// Show the far twin's own relationships first, then select it. Visualizing before
	// selecting lets a consumer's OnTwinSelected handler (e.g. an info panel)
	// read IsRelationshipsHighlighted() and reflect the lit state on its toggle button.
	if (ATwinActor* FarTwin = Cast<ATwinActor>(FarActor))
	{
		FarTwin->VisualizeRelationships(/*bSingleTwin=*/false);
	}

	SelectTwinActor(FarActor);
	return true;
}

// -----  Hover Behavior Callbacks (relationship link tooltip)  -----

FInputRayHit UTwinSelectionToolBase::TestRelationshipHover(FInputDeviceRay HoverPos, FScriptableToolModifierStates Modifiers)
{
	const FVector RayOrigin = HoverPos.WorldRay.Origin;
	const FVector RayDir = HoverPos.WorldRay.Direction.GetSafeNormal();

	FVector CamLoc = RayOrigin;
	GetViewCameraLocation(CamLoc); // best-effort; falls back to the ray origin

	float Best = TNumericLimits<float>::Max();
	URelationshipVisualiserComponent::FHoveredRelationship Hit;
	if (URelationshipVisualiserComponent::FindHoveredLineGlobal(RayOrigin, RayDir, CamLoc, Hit))
	{
		Best = Hit.RayDistance;
	}
	float GeoRayDist;
	if (FindGeoLineAtCursor(HoverPos, GeoRayDist))
	{
		Best = FMath::Min(Best, GeoRayDist);
	}

	// Capture the hover so OnRelationshipHover* fire, depth-sorted by the hit distance.
	// Not over a line: don't capture, leave other interactions untouched.
	return Best < TNumericLimits<float>::Max() ? FInputRayHit(Best) : FInputRayHit();
}

void UTwinSelectionToolBase::OnRelationshipHoverBegin(FInputDeviceRay HoverPos, FScriptableToolModifierStates Modifiers)
{
	UpdateRelationshipTooltip(HoverPos);
}

bool UTwinSelectionToolBase::OnRelationshipHoverUpdate(FInputDeviceRay HoverPos, FScriptableToolModifierStates Modifiers)
{
	// Returning false ends the hover sequence (cursor moved off every line).
	return UpdateRelationshipTooltip(HoverPos);
}

void UTwinSelectionToolBase::OnRelationshipHoverEnd()
{
	HideRelationshipTooltip();
}

bool UTwinSelectionToolBase::CheckHoverModifiers(const FInputDeviceState& InputDeviceState)
{
	// No modifier requirement — hover is always eligible; TestRelationshipHover gates capture.
	return true;
}

bool UTwinSelectionToolBase::UpdateRelationshipTooltip(const FInputDeviceRay& DeviceRay)
{
	const FVector RayOrigin = DeviceRay.WorldRay.Origin;
	const FVector RayDir = DeviceRay.WorldRay.Direction.GetSafeNormal();

	FVector CamLoc = RayOrigin;
	GetViewCameraLocation(CamLoc);

	URelationshipVisualiserComponent::FHoveredRelationship Hit;
	const bool bRelHit = URelationshipVisualiserComponent::FindHoveredLineGlobal(RayOrigin, RayDir, CamLoc, Hit);
	float GeoRayDist;
	AGeoLineStringVisualActor* GeoLine = FindGeoLineAtCursor(DeviceRay, GeoRayDist);
	if (!bRelHit && !GeoLine)
	{
		HideRelationshipTooltip();
		return false;
	}
	// The closer line wins, same as click selection.
	if (bRelHit && (!GeoLine || Hit.RayDistance <= GeoRayDist))
	{
		GeoLine = nullptr;
	}
	SetHoveredGeoLine(GeoLine);

	UWorld* World = GetToolManager() && GetToolManager()->GetContextQueriesAPI()
		? GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld() : nullptr;
	if (!World)
	{
		HideRelationshipTooltip();
		return false;
	}

	// Create the floating tooltip + its viewport host on first use.
	if (!RelationshipTooltip.IsValid())
	{
		UGameViewportClient* Viewport = World->GetGameViewport();
		if (!Viewport)
		{
			// No game viewport (e.g. pure editor mode) — nowhere to draw; treat as no hover.
			return false;
		}

		SAssignNew(RelationshipTooltipHost, SConstraintCanvas)
		+ SConstraintCanvas::Slot()
		.Anchors(FAnchors(0.0f, 0.0f))
		.Alignment(FVector2D(0.0f, 0.0f))
		.AutoSize(true)
		.Offset(MakeAttributeLambda([this]()
		{
			return FMargin(RelationshipTooltipPos.X, RelationshipTooltipPos.Y, 0.0f, 0.0f);
		}))
		[
			SAssignNew(RelationshipTooltip, SRelationshipLinkTooltip)
		];

		Viewport->AddViewportWidgetContent(RelationshipTooltipHost.ToSharedRef(), 100);
	}

	if (GeoLine)
	{
		// Geo line: the owning twin's display name, in the line's current colour.
		const FString TwinId = GeoLine->GetTwinId();
		const FString DisplayName = USTDBFunctionLibrary::GetTwinDisplayName(TwinId);
		RelationshipTooltip->SetTitleOnly(
			FText::FromString(DisplayName.IsEmpty() ? TwinId : DisplayName),
			GeoLine->GetVisualizationColor().CopyWithNewOpacity(1.0f));
	}
	else
	{
		// Fill the panel. Endpoints show the resolved display name with the id in
		// parentheses when they differ.
		auto EndpointLabel = [](const FString& InTwinId) -> FText
		{
			const FString DisplayName = USTDBFunctionLibrary::GetTwinDisplayName(InTwinId);
			if (DisplayName.IsEmpty() || DisplayName == InTwinId)
			{
				return FText::FromString(InTwinId);
			}
			return FText::FromString(FString::Printf(TEXT("%s (%s)"), *DisplayName, *InTwinId));
		};
		const FText TitleText = FText::FromString(Hit.Data.Name.IsEmpty() ? TEXT("Relationship") : Hit.Data.Name);
		const FText SourceText = EndpointLabel(Hit.Data.SourceTwinId);
		const FText TargetText = EndpointLabel(Hit.Data.TargetTwinId);
		const FText DirText = FText::FromString(Hit.bIncoming ? TEXT("Direction: Incoming") : TEXT("Direction: Outgoing"));

		const FDateTime Created = Hit.Data.CreatedDateTime.ToFDateTime();
		const FText CreatedText = FText::FromString(
			FString::Printf(TEXT("Created %s"), *Created.ToString(TEXT("%Y-%m-%d %H:%M"))));

		RelationshipTooltip->SetInfo(TitleText, Hit.Color, SourceText, TargetText, DirText, CreatedText);
	}

	// Anchor the panel just below-right of the cursor. ScreenPosition is in pixels; the viewport
	// overlay works in DPI-scaled slate units, so divide by the viewport scale.
	if (DeviceRay.bHas2D)
	{
		const float DPIScale = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(World), 0.01f);
		RelationshipTooltipPos = FVector2D(
			DeviceRay.ScreenPosition.X / DPIScale + 16.0f,
			DeviceRay.ScreenPosition.Y / DPIScale + 12.0f);
	}

	return true;
}

AGeoLineStringVisualActor* UTwinSelectionToolBase::FindGeoLineAtCursor(const FInputDeviceRay& CursorPos, float& OutRayDistance) const
{
	UInteractiveToolManager* Manager = GetToolManager();
	const UWorld* World = (Manager && Manager->GetContextQueriesAPI())
		? Manager->GetContextQueriesAPI()->GetCurrentEditingWorld() : nullptr;

	FVector CamLoc = CursorPos.WorldRay.Origin;
	GetViewCameraLocation(CamLoc); // best-effort; falls back to the ray origin

	AGeoLineStringVisualActor* Line = AGeoLineStringVisualActor::FindHoveredLine(
		World, CursorPos.WorldRay.Origin, CursorPos.WorldRay.Direction, CamLoc, OutRayDistance);

	// Geo actors are owned (not attached) by their twin; only lines of a selectable twin count.
	const AActor* Owner = Line ? Line->GetOwner() : nullptr;
	return (Owner && Owner->Implements<UTwinInteractionInterface>()) ? Line : nullptr;
}

void UTwinSelectionToolBase::SetHoveredGeoLine(AGeoLineStringVisualActor* Line)
{
	AGeoLineStringVisualActor* Current = HoveredGeoLine.Get();
	if (Current == Line)
	{
		return;
	}
	if (Current)
	{
		Current->SetHovered(false);
	}
	if (Line)
	{
		Line->SetHovered(true);
	}
	HoveredGeoLine = Line;
}

void UTwinSelectionToolBase::HideRelationshipTooltip()
{
	SetHoveredGeoLine(nullptr);

	if (RelationshipTooltipHost.IsValid())
	{
		UWorld* World = GetToolManager() && GetToolManager()->GetContextQueriesAPI()
			? GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld() : nullptr;
		UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
		if (!Viewport && GEngine)
		{
			Viewport = GEngine->GameViewport;
		}
		if (Viewport)
		{
			Viewport->RemoveViewportWidgetContent(RelationshipTooltipHost.ToSharedRef());
		}
	}

	RelationshipTooltip.Reset();
	RelationshipTooltipHost.Reset();
}

bool UTwinSelectionToolBase::GetViewCameraLocation(FVector& OutCamLoc) const
{
	UInteractiveToolManager* Manager = GetToolManager();
	UWorld* World = (Manager && Manager->GetContextQueriesAPI())
		? Manager->GetContextQueriesAPI()->GetCurrentEditingWorld() : nullptr;
	if (!World)
	{
		return false;
	}

	if (APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0))
	{
		if (PC->PlayerCameraManager)
		{
			OutCamLoc = PC->PlayerCameraManager->GetCameraLocation();
			return true;
		}
	}

	return false;
}

// -----  Key Behavior Callbacks  -----

bool UTwinSelectionToolBase::CheckFocusKeyModifiers(const FInputDeviceState& InputDeviceState)
{
	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (!World) return false;

	UTurboTwinToolsFrameworkSubsystem* ToolsSub = Cast<UTurboTwinToolsFrameworkSubsystem>(
		UToolsFrameworkSubsystem::GetForWorld(World));

	return ToolsSub && ToolsSub->GetSelection().Num() > 0;
}

void UTwinSelectionToolBase::OnFocusKeyPressed(FKey Key, FScriptableToolModifierStates Modifiers)
{
	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (!World) return;

	UTurboTwinToolsFrameworkSubsystem* ToolsSub = Cast<UTurboTwinToolsFrameworkSubsystem>(
		UToolsFrameworkSubsystem::GetForWorld(World));
	if (!ToolsSub) return;

	FocusOnActors(ToolsSub->GetSelection());
}

void UTwinSelectionToolBase::FocusOnActors(const TArray<AActor*>& Actors)
{
	if (Actors.Num() == 0) return;

	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (!World) return;

	// User-initiated camera focus is disabled while user navigation is locked
	// (e.g. guided orientation playback drives the camera via agent commands).
	if (const ATurboTwinCameraController* CC = Cast<ATurboTwinCameraController>(UGameplayStatics::GetPlayerController(World, 0)))
	{
		if (CC->IsUserNavigationLocked())
		{
			return;
		}
	}

#if WITH_EDITOR
	if (World->WorldType == EWorldType::Editor && GEditor)
	{
		GEditor->MoveViewportCamerasToActor(Actors, true);
	}
	else
#endif
	if (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE)
	{
		// Same path as the info panel's Focus button: FlyToTwin frames the twin's loaded
		// geometry (GetGeometryWorldBounds) with a proper approach, and a consumer's controller
		// override (e.g. DTDL radius stop distance) applies. Framing the actor's own component
		// bounds was wrong for twins whose model lives in the separate visual-model actor: it
		// framed the marker and flew away from the building. With several selected, fly to the
		// most recently selected one (the subsystem appends on shift-click).
		ATurboTwinCameraController* CC = Cast<ATurboTwinCameraController>(UGameplayStatics::GetPlayerController(World, 0));
		if (!CC) return;
		for (int32 i = Actors.Num() - 1; i >= 0; --i)
		{
			const ATwinActor* Twin = Cast<ATwinActor>(Actors[i]);
			if (Twin && !Twin->GetTwinId().IsEmpty())
			{
				CC->FlyToTwin(Twin->GetTwinId());
				return;
			}
		}
	}
}

void UTwinSelectionToolBase::OnEscKeyPressed(FKey Key, FScriptableToolModifierStates Modifiers)
{
	ClearTwinSelection();
}

void UTwinSelectionToolBase::ClearTwinSelection()
{
	ClearPickedTwinId();

	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (!World) return;

	UTurboTwinToolsFrameworkSubsystem* ToolsSub = Cast<UTurboTwinToolsFrameworkSubsystem>(
		UToolsFrameworkSubsystem::GetForWorld(World));
	if (!ToolsSub) return;

	TArray<AActor*> SelectedTwins = ToolsSub->GetSelection();
	if (SelectedTwins.Num() > 0)
	{
		for (AActor* Actor : SelectedTwins)
		{
			OnTwinDeselected(Actor);
		}
		ToolsSub->ClearSelection();
		UE_LOG(LogTemp, Log, TEXT("ClearTwinSelection: Cleared %d twin actor(s) from selection"), SelectedTwins.Num());
	}
}

// -----  Shared Methods  -----

AActor* UTwinSelectionToolBase::PerformTwinRaycast(const FRay& WorldRay, FHitResult& OutHitResult)
{
	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (!World)
	{
		return nullptr;
	}

	FVector RayStart = WorldRay.Origin;
	FVector RayEnd = RayStart + (WorldRay.Direction * 100000.0f);

	FCollisionQueryParams QueryParams;
	QueryParams.bTraceComplex = true;

	bool bHit = World->LineTraceSingleByChannel(
		OutHitResult,
		RayStart,
		RayEnd,
		ECC_Visibility,
		QueryParams
	);

	if (bHit)
	{
		AActor* HitActor = OutHitResult.GetActor();

		// Walk up the attachment hierarchy to find the owning twin actor —
		// USD mesh instances are attached as children of their twin.
		while (HitActor && !HitActor->Implements<UTwinInteractionInterface>())
		{
			HitActor = HitActor->GetAttachParentActor();
		}

		return HitActor;
	}

	return nullptr;
}

void UTwinSelectionToolBase::SelectTwinActor(AActor* TwinActor)
{
	if (!TwinActor) return;

	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (!World) return;

	UTurboTwinToolsFrameworkSubsystem* ToolsSub = Cast<UTurboTwinToolsFrameworkSubsystem>(
		UToolsFrameworkSubsystem::GetForWorld(World));
	if (!ToolsSub) return;

	// An actor pick replaces an actor-less one.
	ClearPickedTwinId();

	if (bAddToSelectionEnabled)
	{
		// Shift+Click: Add to selection
		ToolsSub->SetSelected(TwinActor, false, false);
	}
	else
	{
		// Default Click: Replace selection
		ToolsSub->SetSelected(TwinActor, false, true);
	}

	OnTwinSelected(TwinActor);
}

void UTwinSelectionToolBase::ClearPickedTwinId()
{
	if (PickedTwinIdWithoutActor.IsEmpty())
	{
		return;
	}
	const FString TwinId = MoveTemp(PickedTwinIdWithoutActor);
	PickedTwinIdWithoutActor.Reset();
	OnTwinDeselectedById(TwinId);
}

// -----  ITwinInteractionInterface  -----

void UTwinSelectionToolBase::TwinPickedById(const FString& TwinId)
{
	if (TwinId.IsEmpty())
	{
		return;
	}

	ATwinActor* TwinActor = nullptr;
	if (UTurboTwinSubsystem* TwinSub = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
	{
		TwinSub->GetTwinActorInSceneById(TwinId, TwinActor);
	}

	// A list pick is a plain replace-select: no modifier handling, and no
	// double-click tracking (the list closes on the first click).
	bAddToSelectionEnabled = false;
	bToggleSelectionEnabled = false;
	LastIconClickActor = nullptr;

	if (TwinActor)
	{
		SelectTwinActor(TwinActor);
		return;
	}

	if (PickedTwinIdWithoutActor == TwinId)
	{
		return;
	}

	// Actor-less twin: end whatever was selected, then hand the id to the subclass.
	ClearPickedTwinId();
	if (UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld())
	{
		if (UTurboTwinToolsFrameworkSubsystem* ToolsSub = Cast<UTurboTwinToolsFrameworkSubsystem>(
			UToolsFrameworkSubsystem::GetForWorld(World)))
		{
			for (AActor* Actor : ToolsSub->GetSelection())
			{
				OnTwinDeselected(Actor);
			}
			ToolsSub->ClearSelection();
		}
	}
	PickedTwinIdWithoutActor = TwinId;
	OnTwinSelectedById(TwinId);
}

void UTwinSelectionToolBase::TwinIconClicked(AActor* TwinActorRef, bool bSelected)
{
	if (!TwinActorRef || !TwinActorRef->Implements<UTwinInteractionInterface>())
	{
		return;
	}

	// Update modifier flags from keyboard state (icon clicks don't go through CheckModifiers)
	const FModifierKeysState ModifierKeys = FSlateApplication::Get().GetModifierKeys();
	if (SupportsMultiSelect())
	{
		bAddToSelectionEnabled = ModifierKeys.IsShiftDown();
		bToggleSelectionEnabled = !bAddToSelectionEnabled;
	}

	SelectTwinActor(TwinActorRef);

	// Double-click on the marker icon flies to the twin. The icon is a UMG button, which
	// fires OnClicked for both clicks of a double-click and has no double-click event, so
	// detect the pair here. A modifier click edits the selection set and never navigates.
	if (ModifierKeys.IsShiftDown() || ModifierKeys.IsControlDown())
	{
		LastIconClickActor = nullptr;
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (LastIconClickActor.Get() == TwinActorRef && Now - LastIconClickTime <= IconDoubleClickWindowSec)
	{
		LastIconClickActor = nullptr;
		FocusOnActors({ TwinActorRef });
		return;
	}
	LastIconClickActor = TwinActorRef;
	LastIconClickTime = Now;
}

void UTwinSelectionToolBase::TwinIconRightClicked(AActor* TwinActorRef)
{
	OnTwinRightClicked(TwinActorRef);
}

// -----  Virtual Hooks (default implementations)  -----

void UTwinSelectionToolBase::OnTwinSelected(AActor* TwinActor)
{
	// Notify the twin actor that it was selected
	ATwinActor* SelectedTwin = Cast<ATwinActor>(TwinActor);
	if (SelectedTwin)
	{
		SelectedTwin->OnTwinSelectedEvent(SelectedTwin->GetTwinId());
	}
}

void UTwinSelectionToolBase::OnTwinDeselected(AActor* TwinActor)
{
	// Default: no-op. Override for project-specific cleanup.
}

void UTwinSelectionToolBase::OnTwinRightClicked(AActor* TwinActor)
{
	// Default: no-op. Override for context menus.
}
