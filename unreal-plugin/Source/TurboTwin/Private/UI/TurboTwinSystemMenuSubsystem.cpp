// Copyright 2026 Arvikasoft.

#include "UI/TurboTwinSystemMenuSubsystem.h"

#include "UI/Widgets/TurboTwinSystemMenuWidget.h"
#include "UI/Widgets/TurboTwinControlsWidget.h"
#include "UI/Widgets/TurboTwinGraphicsSettingsWidget.h"
#include "Camera/TurboTwinCameraController.h"
#include "Clustering/TwinIconClusterManager.h"
#include "GenericUtilityFunctions.h"
#include "TurboTwinSubsystem.h"
#include "TurboTwinToolsFrameworkSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

void UTurboTwinSystemMenuSubsystem::Deinitialize()
{
	RemoveOverlay();
	Super::Deinitialize();
}

void UTurboTwinSystemMenuSubsystem::PlayerControllerChanged(APlayerController* NewPlayerController)
{
	Super::PlayerControllerChanged(NewPlayerController);
	// A travel replaced the controller under an open menu. Raw Slate viewport content
	// survives the map change, so take it down; the new controller sets its own input mode.
	RemoveOverlay();
}

void UTurboTwinSystemMenuSubsystem::Open()
{
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	// The viewport comes from the local player, not the controller: the startup screen
	// may have no player controller yet, and the menu still has to open there.
	APlayerController* PC = LocalPlayer ? LocalPlayer->PlayerController.Get() : nullptr;
	UGameViewportClient* GameViewport = LocalPlayer ? LocalPlayer->ViewportClient.Get() : nullptr;
	UWorld* World = LocalPlayer ? LocalPlayer->GetWorld() : nullptr;
	if (IsOpen() || !GameViewport || !World)
	{
		UE_LOG(LogTemp, Log, TEXT("TurboTwinSystemMenu: not opened (open=%d, viewport=%d, world=%d)"),
			IsOpen() ? 1 : 0, GameViewport ? 1 : 0, World ? 1 : 0);
		return;
	}
	if (!MenuWidget)
	{
		MenuWidget = NewObject<UTurboTwinSystemMenuWidget>(this);
		MenuWidget->OnCloseRequested.BindUObject(this, &UTurboTwinSystemMenuSubsystem::Close);
		MenuWidget->OnDisconnectRequested.BindUObject(this, &UTurboTwinSystemMenuSubsystem::Disconnect);
		MenuWidget->OnQuitRequested.BindUObject(this, &UTurboTwinSystemMenuSubsystem::Quit);

		ControlsWidget = NewObject<UTurboTwinControlsWidget>(this);
		ControlsWidget->Theme = Theme;
		MenuWidget->SetPage(ETurboTwinSystemMenuPage::Controls, ControlsWidget->TakeWidget());

		GetSettingsPage()->Theme = Theme;
		MenuWidget->SetPage(ETurboTwinSystemMenuPage::Settings, SettingsWidget->TakeWidget());
	}
	MenuWidget->Theme = Theme;
	ControlsWidget->BindCamera(Cast<ATurboTwinCameraController>(PC));
	// Each opening shows the saved settings; edits left unapplied last time are dropped.
	SettingsWidget->RefreshDraft();

	const TSharedRef<SWidget> MenuRoot = MenuWidget->TakeWidget();
	// Above the startup screen (200) and the load bar (150); the bug report dialog stays at 100.
	// Not registered with UTurboTwinUIVisibilitySubsystem: the menu has to open over a hidden
	// or held HUD (H, the project selector), and H cannot fire under its UI only input anyway.
	constexpr int32 SystemMenuZOrder = 250;
	ViewportContainer = UGenericUtilityFunctions::AddToViewport(MenuRoot, HAlign_Fill, VAlign_Fill, FMargin(0.f), SystemMenuZOrder);
	if (!ViewportContainer.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinSystemMenu: AddToViewport failed"));
		return;
	}

	bSavedIgnoreInput = GameViewport->IgnoreInput();
	bSavedHideCursorDuringCapture = GameViewport->HideCursorDuringCapture();
	SavedCaptureMode = GameViewport->GetMouseCaptureMode();
	SavedLockMode = GameViewport->GetMouseLockMode();

	if (PC)
	{
		bSavedShowMouseCursor = PC->bShowMouseCursor;

		// UI only input ignores new key events, so a key held now would never see its release
		// and the camera would keep moving under the menu. Release everything first.
		PC->FlushPressedKeys();

		FInputModeUIOnly UIOnly;
		UIOnly.SetWidgetToFocus(MenuRoot);
		UIOnly.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(UIOnly);
		PC->SetShowMouseCursor(true);
	}
	else
	{
		// No controller (startup screen): the overlay is plain Slate, give it the keyboard directly.
		FSlateApplication::Get().SetKeyboardFocus(MenuRoot, EFocusCause::SetDirectly);
	}

	UE_LOG(LogTemp, Log, TEXT("TurboTwinSystemMenu: opened%s"), PC ? TEXT("") : TEXT(" (no player controller)"));
}

void UTurboTwinSystemMenuSubsystem::Close()
{
	if (!IsOpen())
	{
		return;
	}
	RemoveOverlay();

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	APlayerController* PC = LocalPlayer ? LocalPlayer->PlayerController.Get() : nullptr;
	if (!PC)
	{
		return;
	}

	// Rebuild the mode Open replaced from the viewport state it saved: UI only ignores
	// input, Game only captures the mouse permanently, Game and UI is everything else.
	if (bSavedIgnoreInput)
	{
		FInputModeUIOnly Mode;
		Mode.SetLockMouseToViewportBehavior(SavedLockMode);
		PC->SetInputMode(Mode);
	}
	else if (SavedCaptureMode == EMouseCaptureMode::CapturePermanently
		|| SavedCaptureMode == EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown)
	{
		FInputModeGameOnly Mode;
		Mode.SetConsumeCaptureMouseDown(SavedCaptureMode == EMouseCaptureMode::CapturePermanently);
		PC->SetInputMode(Mode);
	}
	else
	{
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(SavedLockMode);
		Mode.SetHideCursorDuringCapture(bSavedHideCursorDuringCapture);
		PC->SetInputMode(Mode);
	}
	PC->SetShowMouseCursor(bSavedShowMouseCursor);

	UE_LOG(LogTemp, Log, TEXT("TurboTwinSystemMenu: closed"));
}

void UTurboTwinSystemMenuSubsystem::Toggle()
{
	if (IsOpen())
	{
		Close();
	}
	else
	{
		Open();
	}
}

void UTurboTwinSystemMenuSubsystem::OpenFromEscape()
{
	if (IsOpen())
	{
		return;
	}
	if (const TCHAR* Consumer = FindEscapeConsumer())
	{
		UE_LOG(LogTemp, Log, TEXT("TurboTwinSystemMenu: Escape left to %s, menu not opened"), Consumer);
		return;
	}
	Open();
}

UTurboTwinGraphicsSettingsWidget* UTurboTwinSystemMenuSubsystem::GetSettingsPage()
{
	if (!SettingsWidget)
	{
		SettingsWidget = NewObject<UTurboTwinGraphicsSettingsWidget>(this);
	}
	return SettingsWidget;
}

const TCHAR* UTurboTwinSystemMenuSubsystem::FindEscapeConsumer() const
{
	// Runs from the Enhanced Input action, which fires before the tools framework's legacy
	// Escape key binding (legacy delegates dispatch after the whole input stack) and before
	// the cluster manager's ticker polls the key, so this sees the state those act on.
	// The camera controller binds this action ahead of its exit orbit action for the same reason.
	const UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!Twins || Twins->GetSessionFlowState() != ESessionFlowState::Connected)
	{
		return TEXT("no session (the startup screen has its own menu)");
	}

	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const APlayerController* PC = LocalPlayer ? LocalPlayer->PlayerController.Get() : nullptr;
	if (const ATurboTwinCameraController* Camera = Cast<ATurboTwinCameraController>(PC))
	{
		switch (Camera->GetTurboTwinCameraMode())
		{
		case ETurboTwinCameraMode::EarthOrbit:
		case ETurboTwinCameraMode::ActorOrbit:
		case ETurboTwinCameraMode::FreeOrbit:
			return TEXT("the camera (exit orbit)");
		case ETurboTwinCameraMode::FlyTo:
			return TEXT("the camera (cancel flight)");
		default:
			break;
		}
		// Mouse look runs in game only input; the menu's mode switch would flush the held
		// right button and its release handler would put game input back under the menu.
		if (Camera->bRightMouseHeld)
		{
			return TEXT("the camera (mouse look)");
		}
	}

	if (UTurboTwinToolsFrameworkSubsystem* Tools = PC && PC->GetWorld() ? PC->GetWorld()->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>() : nullptr)
	{
		if (Tools->HasCancellableTool())
		{
			return TEXT("the active tool (cancel)");
		}
		if (Tools->GetSelection().Num() > 0)
		{
			return TEXT("the selection (clear)");
		}
	}

	if (const UTwinIconClusterManager* Clusters = Twins->GetClusterManager())
	{
		if (Clusters->GetExpandedClusterIndex() != INDEX_NONE)
		{
			return TEXT("the expanded cluster (collapse)");
		}
	}
	return nullptr;
}

void UTurboTwinSystemMenuSubsystem::RemoveOverlay()
{
	if (!ViewportContainer.IsValid())
	{
		return;
	}
	UGenericUtilityFunctions::RemoveFromViewport(ViewportContainer);
	ViewportContainer.Reset();
}

void UTurboTwinSystemMenuSubsystem::Disconnect()
{
	Close();
	// The connection strip's Disconnect: clear the twins, then end the session, which
	// travels to the startup map and shows the project selector.
	if (UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
	{
		if (UWorld* World = GetLocalPlayer() ? GetLocalPlayer()->GetWorld() : nullptr)
		{
			Twins->ClearTwins(World);
		}
		Twins->DisconnectFromProject();
	}
}

void UTurboTwinSystemMenuSubsystem::Quit()
{
	Close();
	if (UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
	{
		Twins->QuitApplication(GetLocalPlayer());
	}
}
