// Copyright 2026 Arvikasoft.


#include "TurboTwinHUD.h"
#include "UI/Widgets/GameplayUIProgrammaticWidget.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "TurboTwinSubsystem.h"
#include "ToolsFrameworkSubsystem.h"
#include "ToolsFrameworkRenderAPI.h"
#include "InteractiveToolManager.h"
#include "ScriptableInteractiveTool.h"
#include "Engine/Canvas.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "SceneView.h"
#include "Components/InputComponent.h"
#include "InputCoreTypes.h"
#include "UI/Camera/TurboTwinCameraPanelWidget.h"
#include "UI/Markers/TurboTwinMarkerPanelWidget.h"
#include "UI/Widgets/TurboTwinHudOptionsWidget.h"
#include "UI/Widgets/TurboTwinHudTriggerButtonWidget.h"
#include "UI/TurboTwinUIVisibilitySubsystem.h"
#include "UI/TurboTwinBugReportHook.h"
#include "GenericUtilityFunctions.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

void ATurboTwinHUD::BeginPlay()
{
	Super::BeginPlay();

	// Create UMG GameplayUI widget and add to viewport
	APlayerController* PC = GetOwningPlayerController();
	if (PC)
	{
		GameplayUIProgrammaticWidget = CreateWidget<UGameplayUIProgrammaticWidget>(PC, UGameplayUIProgrammaticWidget::StaticClass());
		if (GameplayUIProgrammaticWidget)
		{
			GameplayUIProgrammaticWidget->SetAdminMenuVisible(GetDefault<UTurboTwinSettings>()->bEnableAdminUI);
			GameplayUIProgrammaticWidget->AddToViewport();
			if (UWorld* World = GetWorld())
			{
				if (UTurboTwinUIVisibilitySubsystem* UIVis = World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>())
				{
					UIVis->RegisterUserWidget(GameplayUIProgrammaticWidget);
				}
			}
		}
	}

	// Bind to session lifecycle. The "Report Bug" trigger is shown only while a
	// project session is active — created in HandleSessionReady, removed in
	// HandleSessionDisconnected. Without a live project we can't tag the report
	// with the right project, so we hide entry into bug-report entirely.
	if (UTurboTwinSubsystem* TwinSub = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
	{
		TwinSub->OnSessionReady.AddUniqueDynamic(this, &ATurboTwinHUD::HandleSessionReady);
		TwinSub->OnSessionDisconnected.AddUniqueDynamic(this, &ATurboTwinHUD::HandleSessionDisconnected);

		// Race: session may already be ready by the time HUD spawns (level reload
		// during an active session). Show session-gated UI immediately in that case.
		if (!TwinSub->GetCurrentConnectionName().IsEmpty())
		{
			ShowHudOptions();
		}
	}
}

void ATurboTwinHUD::HandleSessionReady(const FString& ConnectionName)
{
	ShowHudOptions();
}

void ATurboTwinHUD::HandleSessionDisconnected(const FString& ConnectionName)
{
	HideHudOptions();
}

void ATurboTwinHUD::ShowHudOptions()
{
	if (HudOptionsContainer.IsValid())
	{
		return;
	}

	HudOptionsMenuWidget = NewObject<UTurboTwinHudOptionsWidget>(this);
	if (HudOptionsMenuWidget)
	{
		HudOptionsMenuWidget->InitializeMenu();

		// Bind trigger clicks
		if (HudOptionsMenuWidget->BugReportTrigger)
		{
			HudOptionsMenuWidget->BugReportTrigger->OnClicked.AddUniqueDynamic(this, &ATurboTwinHUD::HandleBugReportTriggerClicked);
		}
		if (HudOptionsMenuWidget->CameraTrigger)
		{
			HudOptionsMenuWidget->CameraTrigger->OnClicked.AddUniqueDynamic(this, &ATurboTwinHUD::HandleCameraTriggerClicked);
		}
		if (HudOptionsMenuWidget->MarkerTrigger)
		{
			HudOptionsMenuWidget->MarkerTrigger->OnClicked.AddUniqueDynamic(this, &ATurboTwinHUD::HandleMarkerTriggerClicked);
		}

		// Also bind to bug report closed to reset trigger state
		FTurboTwinBugReportHook::OnClosed.AddUObject(this, &ATurboTwinHUD::HandleBugReportClosed);

		HudOptionsContainer = UGenericUtilityFunctions::AddToViewport(
			HudOptionsMenuWidget->TakeWidget(),
			EHorizontalAlignment::HAlign_Right,
			EVerticalAlignment::VAlign_Top,
			FMargin(0, 10, 10, 0)); // Same padding as Report Bug button

		if (UWorld* World = GetWorld())
		{
			if (UTurboTwinUIVisibilitySubsystem* UIVis = World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>())
			{
				UIVis->RegisterViewportWidget(HudOptionsContainer);
			}
		}
	}
}

void ATurboTwinHUD::HideHudOptions()
{
	if (HudOptionsContainer.IsValid())
	{
		if (UWorld* World = GetWorld())
		{
			if (UTurboTwinUIVisibilitySubsystem* UIVis = World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>())
			{
				UIVis->UnregisterViewportWidget(HudOptionsContainer);
			}
		}
		UGenericUtilityFunctions::RemoveFromViewport(HudOptionsContainer);
		HudOptionsContainer.Reset();
	}

	// Also clean up panels
	HideCameraPanelWidget();
	HideMarkerPanelWidget();

	// Clean up delegates
	FTurboTwinBugReportHook::OnClosed.RemoveAll(this);

	HudOptionsMenuWidget = nullptr;
}

void ATurboTwinHUD::HandleBugReportTriggerClicked()
{
	if (FTurboTwinBugReportHook::Open.ExecuteIfBound() && HudOptionsMenuWidget)
	{
		HudOptionsMenuWidget->SetBugReportActive(true);
	}
}

void ATurboTwinHUD::HandleBugReportClosed()
{
	if (HudOptionsMenuWidget)
	{
		HudOptionsMenuWidget->SetBugReportActive(false);
	}
}

void ATurboTwinHUD::HandleCameraTriggerClicked()
{
	ToggleCameraPanel();
}

void ATurboTwinHUD::HandleMarkerTriggerClicked()
{
	ToggleMarkerPanel();
}

void ATurboTwinHUD::HandleCameraDialogClosed()
{
	HideCameraPanelWidget();
	if (HudOptionsMenuWidget)
	{
		HudOptionsMenuWidget->SetCameraControlsActive(false);
	}
}

void ATurboTwinHUD::HandleMarkerDialogClosed()
{
	HideMarkerPanelWidget();
	if (HudOptionsMenuWidget)
	{
		HudOptionsMenuWidget->SetMarkersActive(false);
	}
}

void ATurboTwinHUD::ToggleCameraPanel()
{
	if (CameraPanelContainer.IsValid())
	{
		HideCameraPanelWidget();
	}
	else
	{
		ShowCameraPanelWidget();
	}

	if (HudOptionsMenuWidget)
	{
		HudOptionsMenuWidget->SetCameraControlsActive(CameraPanelContainer.IsValid());
	}
}

void ATurboTwinHUD::ToggleMarkerPanel()
{
	if (MarkerPanelContainer.IsValid())
	{
		HideMarkerPanelWidget();
	}
	else
	{
		ShowMarkerPanelWidget();
	}

	if (HudOptionsMenuWidget)
	{
		HudOptionsMenuWidget->SetMarkersActive(MarkerPanelContainer.IsValid());
	}
}

void ATurboTwinHUD::ShowCameraPanelWidget()
{
	if (CameraPanelContainer.IsValid()) return;

	CameraPanelWidget = NewObject<UTurboTwinCameraPanelWidget>(this);
	if (CameraPanelWidget)
	{
		// Bind close delegate
		CameraPanelWidget->OnClosed.AddUniqueDynamic(this, &ATurboTwinHUD::HandleCameraDialogClosed);

		// Position below the main options menu
		CameraPanelContainer = UGenericUtilityFunctions::AddToViewport(
			CameraPanelWidget->TakeWidget(),
			EHorizontalAlignment::HAlign_Right,
			EVerticalAlignment::VAlign_Top,
			FMargin(0, 50, 60, 0));

		if (UWorld* World = GetWorld())
		{
			if (UTurboTwinUIVisibilitySubsystem* UIVis = World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>())
			{
				UIVis->RegisterViewportWidget(CameraPanelContainer);
			}
		}
	}
}

void ATurboTwinHUD::HideCameraPanelWidget()
{
	if (CameraPanelContainer.IsValid())
	{
		if (CameraPanelWidget)
		{
			CameraPanelWidget->OnClosed.RemoveDynamic(this, &ATurboTwinHUD::HandleCameraDialogClosed);
		}

		if (UWorld* World = GetWorld())
		{
			if (UTurboTwinUIVisibilitySubsystem* UIVis = World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>())
			{
				UIVis->UnregisterViewportWidget(CameraPanelContainer);
			}
		}
		UGenericUtilityFunctions::RemoveFromViewport(CameraPanelContainer);
		CameraPanelContainer.Reset();
	}
	CameraPanelWidget = nullptr;
}

void ATurboTwinHUD::ShowMarkerPanelWidget()
{
	if (MarkerPanelContainer.IsValid()) return;

	MarkerPanelWidget = NewObject<UTurboTwinMarkerPanelWidget>(this);
	if (MarkerPanelWidget)
	{
		// Bind close delegate
		MarkerPanelWidget->OnClosed.AddUniqueDynamic(this, &ATurboTwinHUD::HandleMarkerDialogClosed);

		// Position below the main options menu (stacked)
		MarkerPanelContainer = UGenericUtilityFunctions::AddToViewport(
			MarkerPanelWidget->TakeWidget(),
			EHorizontalAlignment::HAlign_Right,
			EVerticalAlignment::VAlign_Top,
			FMargin(0, 50, 60, 0));

		if (UWorld* World = GetWorld())
		{
			if (UTurboTwinUIVisibilitySubsystem* UIVis = World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>())
			{
				UIVis->RegisterViewportWidget(MarkerPanelContainer);
			}
		}
	}
}

void ATurboTwinHUD::HideMarkerPanelWidget()
{
	if (MarkerPanelContainer.IsValid())
	{
		if (MarkerPanelWidget)
		{
			MarkerPanelWidget->OnClosed.RemoveDynamic(this, &ATurboTwinHUD::HandleMarkerDialogClosed);
		}

		if (UWorld* World = GetWorld())
		{
			if (UTurboTwinUIVisibilitySubsystem* UIVis = World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>())
			{
				UIVis->UnregisterViewportWidget(MarkerPanelContainer);
			}
		}
		UGenericUtilityFunctions::RemoveFromViewport(MarkerPanelContainer);
		MarkerPanelContainer.Reset();
	}
	MarkerPanelWidget = nullptr;
}


void ATurboTwinHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Unbind session delegates
	if (UTurboTwinSubsystem* TwinSub = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
	{
		TwinSub->OnSessionReady.RemoveDynamic(this, &ATurboTwinHUD::HandleSessionReady);
		TwinSub->OnSessionDisconnected.RemoveDynamic(this, &ATurboTwinHUD::HandleSessionDisconnected);
	}

	// Remove UMG GameplayUI widget
	if (GameplayUIProgrammaticWidget)
	{
		if (UWorld* World = GetWorld())
		{
			if (UTurboTwinUIVisibilitySubsystem* UIVis = World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>())
			{
				UIVis->UnregisterUserWidget(GameplayUIProgrammaticWidget);
			}
		}
		GameplayUIProgrammaticWidget->RemoveFromParent();
		GameplayUIProgrammaticWidget = nullptr;
	}

	HideHudOptions();

	Super::EndPlay(EndPlayReason);
}

void ATurboTwinHUD::DrawHUD()
{
	Super::DrawHUD();

	EnsureToolsSubsystemReference();

	// Only draw tools HUD if subsystem exists and has an active tool
	if (!ToolsSubsystem || !ToolsSubsystem->ToolsContext || !ToolsSubsystem->ToolsContext->ToolManager)
	{
		return;
	}

	UInteractiveToolManager* ToolManager = ToolsSubsystem->ToolsContext->ToolManager;

	// Get the active tool
	UInteractiveTool* ActiveTool = ToolManager->GetActiveTool(EToolSide::Left);
	if (!ActiveTool)
	{
		return;
	}

	// Check if it's a ScriptableInteractiveTool that supports DrawHUD
	UScriptableInteractiveTool* ScriptableTool = Cast<UScriptableInteractiveTool>(ActiveTool);
	if (!ScriptableTool)
	{
		return;
	}

	// Create RenderAPI for HUD drawing - we need a SceneView for world-to-pixel transformations
	const FSceneView* SceneView = nullptr;
	UWorld* World = GetWorld();
	if (World)
	{
		APlayerController* PC = World->GetFirstPlayerController();
		if (PC && PC->GetLocalPlayer())
		{
			ULocalPlayer* LocalPlayer = PC->GetLocalPlayer();
			if (LocalPlayer && LocalPlayer->ViewportClient && LocalPlayer->ViewportClient->Viewport)
			{
				// Create a temporary SceneView for this HUD draw call
				FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(
					LocalPlayer->ViewportClient->Viewport,
					World->Scene,
					LocalPlayer->ViewportClient->EngineShowFlags)
					.SetRealtimeUpdate(true));

				FVector ViewLocation;
				FRotator ViewRotation;
				PC->GetPlayerViewPoint(ViewLocation, ViewRotation);

				SceneView = LocalPlayer->CalcSceneView(&ViewFamily, ViewLocation, ViewRotation, LocalPlayer->ViewportClient->Viewport);
			}
		}
	}

	if (!SceneView)
	{
		return;
	}

	// Create RenderAPI with null PDI (HUD doesn't use PDI)
	FViewCameraState CameraState;
	CameraState.Position = SceneView->ViewLocation;
	CameraState.Orientation = SceneView->ViewRotation.Quaternion();
	CameraState.HorizontalFOVDegrees = SceneView->FOV;
	CameraState.AspectRatio = SceneView->UnscaledViewRect.Width() / (float)FMath::Max(1, SceneView->UnscaledViewRect.Height());
	CameraState.bIsOrthographic = false;
	CameraState.bIsVR = false;

	FToolsFrameworkRenderImpl RenderAPI(nullptr, SceneView, CameraState);

	// Get the underlying FCanvas from UCanvas
	FCanvas* FCanvasPtr = Canvas ? Canvas->Canvas : nullptr;
	if (FCanvasPtr)
	{
		// Call the tool's DrawHUD method
		ScriptableTool->DrawHUD(FCanvasPtr, &RenderAPI);
	}
}

void ATurboTwinHUD::EnsureToolsSubsystemReference()
{
	if (!ToolsSubsystem)
	{
		UWorld* World = GetWorld();
		if (World)
		{
			ToolsSubsystem = World->GetSubsystem<UToolsFrameworkSubsystem>();
		}
	}
}
