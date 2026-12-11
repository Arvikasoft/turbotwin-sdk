// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Runtime/Gameplay/WBP_GameplayUI

#include "UI/Widgets/GameplayUIProgrammaticWidget.h"
#include "UI/Widgets/MainMenuWidget.h"
#include "UI/Widgets/WorldDialogWidget.h"
#include "UI/Widgets/WorkspaceWidget.h"
#include "UI/Widgets/TwinManagerProgrammaticWidget.h"
#include "UI/Widgets/LogRuntimeWidget.h"
#include "UI/Widgets/LogProgrammaticWidget.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Blueprint/WidgetTree.h"
#include "TurboTwinSubsystem.h"

UGameplayUIProgrammaticWidget::UGameplayUIProgrammaticWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TSharedRef<SWidget> UGameplayUIProgrammaticWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}
	return Super::RebuildWidget();
}

void UGameplayUIProgrammaticWidget::BuildWidgetTree()
{
	// Create root CanvasPanel
	CanvasPanel_21 = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CanvasPanel_21"));
	CanvasPanel_21->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetTree->RootWidget = CanvasPanel_21;

	// Create ScaleBox
	ScaleBox_0 = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("ScaleBox_0"));
	ScaleBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	// From JSON: Stretch=ScaleToFit
	ScaleBox_0->SetStretch(EStretch::ScaleToFit);
	ScaleBox_0->SetStretchDirection(EStretchDirection::Both);

	CanvasPanel_21->AddChild(ScaleBox_0);

	// Configure ScaleBox slot from JSON:
	// LayoutData: Offsets=(Top=2.0, Right=800.0, Bottom=50.0), Anchors=(0.5,0)/(0.5,0), Alignment=(0.5,0)
	if (UCanvasPanelSlot* ScaleBoxSlot = Cast<UCanvasPanelSlot>(ScaleBox_0->Slot))
	{
		// Anchors at top center
		FAnchorData Anchors;
		Anchors.Anchors = FAnchors(0.5f, 0.0f, 0.5f, 0.0f);
		Anchors.Offsets = FMargin(0.0f, 2.0f, 800.0f, 50.0f);  // Left, Top, Right(Width), Bottom(Height)
		Anchors.Alignment = FVector2D(0.5f, 0.0f);
		ScaleBoxSlot->SetLayout(Anchors);
		ScaleBoxSlot->SetAutoSize(false);
		ScaleBoxSlot->SetZOrder(0);
	}

	// Create MainMenu widget
	WBP_MainMenu = CreateWidget<UMainMenuWidget>(this, UMainMenuWidget::StaticClass());
	if (WBP_MainMenu)
	{
		WBP_MainMenu->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		ScaleBox_0->AddChild(WBP_MainMenu);

		// Configure MainMenu slot from JSON: HAlign_Center, VAlign_Center
		if (UScaleBoxSlot* MainMenuSlot = Cast<UScaleBoxSlot>(WBP_MainMenu->Slot))
		{
			MainMenuSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
			MainMenuSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
		}
	}
}

void UGameplayUIProgrammaticWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Bind MainMenu button click delegates (AddUniqueDynamic to prevent duplicate bindings if NativeConstruct fires multiple times)
	if (WBP_MainMenu)
	{
		WBP_MainMenu->WorldButtonClicked.AddUniqueDynamic(this, &UGameplayUIProgrammaticWidget::HandleWorldButtonClicked);
		WBP_MainMenu->ModelsButtonClicked.AddUniqueDynamic(this, &UGameplayUIProgrammaticWidget::HandleModelsButtonClicked);
		WBP_MainMenu->TwinsButtonClicked.AddUniqueDynamic(this, &UGameplayUIProgrammaticWidget::HandleTwinsButtonClicked);
		// Note: SyncButtonClicked and AuthenticateButtonClicked skipped (user request)
	}

	// Bind to session disconnected for cleanup
	if (UTurboTwinSubsystem* TwinSub = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
	{
		TwinSub->OnSessionDisconnected.AddUniqueDynamic(
			this, &UGameplayUIProgrammaticWidget::HandleSessionDisconnected);

		// Bind to session ready for showing UI
		TwinSub->OnSessionReady.AddUniqueDynamic(
			this, &UGameplayUIProgrammaticWidget::HandleSessionReady);
	}

	// Create LogWidget and add to viewport
	// From JSON Event Construct: Create WBP_LogRuntime → Add to Viewport → Bind ReloadRequested
	InitLog();

	// Hidden until a session is established; shown at once when one already is
	// (e.g. widget created after login).
	const UTurboTwinSubsystem* LiveSub = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();
	bSessionLive = LiveSub && !LiveSub->GetCurrentConnectionName().IsEmpty();
	ApplyVisibility();
}

void UGameplayUIProgrammaticWidget::SetAdminMenuVisible(bool bVisible)
{
	bAdminMenuVisible = bVisible;
	if (!bVisible)
	{
		CloseAllDialogs();
	}
	ApplyVisibility();
}

void UGameplayUIProgrammaticWidget::ApplyVisibility()
{
	// The widget itself stays up for the whole session even with the admin menu off:
	// twin context menus are parented to it.
	SetVisibility(bSessionLive ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);

	const ESlateVisibility Admin = (bSessionLive && bAdminMenuVisible)
		? ESlateVisibility::SelfHitTestInvisible
		: ESlateVisibility::Collapsed;
	if (WBP_MainMenu)
	{
		WBP_MainMenu->SetVisibility(Admin);
	}
	if (LogWidget)
	{
		LogWidget->SetVisibility(Admin);
	}
}

void UGameplayUIProgrammaticWidget::NativeDestruct()
{
	// Unbind session delegates
	if (UTurboTwinSubsystem* TwinSub = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
	{
		TwinSub->OnSessionDisconnected.RemoveDynamic(
			this, &UGameplayUIProgrammaticWidget::HandleSessionDisconnected);
		TwinSub->OnSessionReady.RemoveDynamic(
			this, &UGameplayUIProgrammaticWidget::HandleSessionReady);
	}

	// Unbind MainMenu delegates
	if (WBP_MainMenu)
	{
		WBP_MainMenu->WorldButtonClicked.RemoveDynamic(this, &UGameplayUIProgrammaticWidget::HandleWorldButtonClicked);
		WBP_MainMenu->ModelsButtonClicked.RemoveDynamic(this, &UGameplayUIProgrammaticWidget::HandleModelsButtonClicked);
		WBP_MainMenu->TwinsButtonClicked.RemoveDynamic(this, &UGameplayUIProgrammaticWidget::HandleTwinsButtonClicked);
	}

	// Unbind dialog close delegates if widgets exist
	if (WorldWidget)
	{
		WorldWidget->DialogClosed.RemoveDynamic(this, &UGameplayUIProgrammaticWidget::HandleWorldDialogClosed);
	}
	if (WorkspaceWiidget)
	{
		WorkspaceWiidget->OnCloseWorkspace.RemoveDynamic(this, &UGameplayUIProgrammaticWidget::HandleWorkspaceDialogClosed);
	}
	if (TwinsWidget)
	{
		TwinsWidget->TwinManagerVisibilityToggledSignal.RemoveDynamic(this, &UGameplayUIProgrammaticWidget::HandleTwinManagerHideSignal);
	}

	// Unbind and remove LogWidget from viewport
	if (LogWidget)
	{
		if (ULogProgrammaticWidget* WBP_Log = LogWidget->GetLogWidget())
		{
			WBP_Log->ReloadRequested.RemoveDynamic(this, &UGameplayUIProgrammaticWidget::HandleLogReloadRequested);
		}
		LogWidget->RemoveFromParent();
	}

	Super::NativeDestruct();
}

void UGameplayUIProgrammaticWidget::UnhighlightMainMenuButtons()
{
	// From JSON function: calls WBP_MainMenu->SetActiveButton(nullptr)
	if (WBP_MainMenu)
	{
		WBP_MainMenu->SetActiveButton(nullptr);
	}
}

void UGameplayUIProgrammaticWidget::HandleWorldButtonClicked()
{
	// From JSON: Branch on IsActive, if true -> create WorldWidget, add to viewport, bind DialogClosed
	// The BP checks IsActive which comes from the radio button logic
	// In our simplified version, we just toggle visibility

	if (WorldWidget && WorldWidget->IsInViewport())
	{
		// Already showing - remove it
		WorldWidget->RemoveFromParent();
		return;
	}

	// Create WorldWidget if needed
	if (!WorldWidget)
	{
		WorldWidget = CreateWidget<UWorldDialogWidget>(this, UWorldDialogWidget::StaticClass());
		if (WorldWidget)
		{
			WorldWidget->DialogClosed.AddDynamic(this, &UGameplayUIProgrammaticWidget::HandleWorldDialogClosed);
		}
	}

	if (WorldWidget)
	{
		WorldWidget->AddToViewport();
	}

	// Notify all dialogs that WorldDialogWidget is now active (so they hide themselves)
	NotifyMainMenuDialogCalled(UWorldDialogWidget::StaticClass());

	UnhighlightMainMenuButtons();
}

void UGameplayUIProgrammaticWidget::HandleModelsButtonClicked()
{
	// From JSON: Branch on IsActive, if true -> create WorkspaceWidget, add to viewport, bind OnCloseWorkspace

	if (WorkspaceWiidget && WorkspaceWiidget->IsInViewport())
	{
		// Already showing - remove it
		WorkspaceWiidget->RemoveFromParent();
		return;
	}

	// Create WorkspaceWidget if needed
	if (!WorkspaceWiidget)
	{
		WorkspaceWiidget = CreateWidget<UWorkspaceWidget>(this, UWorkspaceWidget::StaticClass());
		if (WorkspaceWiidget)
		{
			WorkspaceWiidget->OnCloseWorkspace.AddDynamic(this, &UGameplayUIProgrammaticWidget::HandleWorkspaceDialogClosed);
		}
	}

	if (WorkspaceWiidget)
	{
		WorkspaceWiidget->AddToViewport();
		// Ensure visibility is reset (may have been Collapsed when hidden by MainMenuDialogCalled)
		WorkspaceWiidget->ToggleDialogVisibility(true);
	}

	// Notify all dialogs that WorkspaceWidget is now active (so they hide themselves)
	NotifyMainMenuDialogCalled(UWorkspaceWidget::StaticClass());

	UnhighlightMainMenuButtons();
}

void UGameplayUIProgrammaticWidget::HandleTwinsButtonClicked()
{
	// From JSON: Branch on IsActive, if true -> create TwinsWidget, add to viewport, bind TwinManagerVisibilityToggledSignal

	if (TwinsWidget && TwinsWidget->IsInViewport())
	{
		// Already showing - remove it
		TwinsWidget->RemoveFromParent();
		return;
	}

	// Create TwinsWidget if needed
	if (!TwinsWidget)
	{
		TwinsWidget = CreateWidget<UTwinManagerProgrammaticWidget>(this, UTwinManagerProgrammaticWidget::StaticClass());
		if (TwinsWidget)
		{
			TwinsWidget->TwinManagerVisibilityToggledSignal.AddDynamic(this, &UGameplayUIProgrammaticWidget::HandleTwinManagerHideSignal);
		}
	}

	if (TwinsWidget)
	{
		TwinsWidget->AddToViewport();
		// Ensure visibility is reset (may have been Collapsed when hidden by MainMenuDialogCalled)
		TwinsWidget->ToggleListVisibility(true);
	}

	// Notify all dialogs that TwinManagerProgrammaticWidget is now active (so they hide themselves)
	NotifyMainMenuDialogCalled(UTwinManagerProgrammaticWidget::StaticClass());

	UnhighlightMainMenuButtons();
}

void UGameplayUIProgrammaticWidget::HandleWorldDialogClosed()
{
	// From JSON custom event: Remove widget from parent, unhighlight menu buttons
	if (WorldWidget)
	{
		WorldWidget->RemoveFromParent();
	}
	UnhighlightMainMenuButtons();
}

void UGameplayUIProgrammaticWidget::HandleWorkspaceDialogClosed()
{
	// From JSON custom event: Remove widget from parent, unhighlight menu buttons
	if (WorkspaceWiidget)
	{
		WorkspaceWiidget->RemoveFromParent();
	}
	UnhighlightMainMenuButtons();
}

void UGameplayUIProgrammaticWidget::HandleTwinManagerHideSignal(bool bIsVisible)
{
	// From JSON custom event: Handle visibility toggled, remove if not visible
	if (!bIsVisible && TwinsWidget)
	{
		TwinsWidget->RemoveFromParent();
	}
	UnhighlightMainMenuButtons();
}

void UGameplayUIProgrammaticWidget::InitLog()
{
	// From JSON function: Create WBP_LogRuntime → Add to Viewport → Bind ReloadRequested
	LogWidget = CreateWidget<ULogRuntimeWidget>(this, ULogRuntimeWidget::StaticClass());
	if (LogWidget)
	{
		LogWidget->AddToViewport();

		// Bind to WBP_Log->ReloadRequested for reload handling
		if (ULogProgrammaticWidget* WBP_Log = LogWidget->GetLogWidget())
		{
			WBP_Log->ReloadRequested.AddDynamic(this, &UGameplayUIProgrammaticWidget::HandleLogReloadRequested);
		}
	}
}

void UGameplayUIProgrammaticWidget::HandleLogReloadRequested()
{
	// From JSON custom event: Handle Log Reload Requested
	// Step 1: Get log entries from WBP_Log before destroying
	if (LogWidget)
	{
		if (ULogProgrammaticWidget* WBP_Log = LogWidget->GetLogWidget())
		{
			LogEntries = WBP_Log->GetLogEntries();
		}

		// Step 2: Unbind from current LogWidget and remove it
		if (ULogProgrammaticWidget* WBP_Log = LogWidget->GetLogWidget())
		{
			WBP_Log->ReloadRequested.RemoveDynamic(this, &UGameplayUIProgrammaticWidget::HandleLogReloadRequested);
		}
		LogWidget->RemoveFromParent();
		LogWidget = nullptr;
	}

	// Step 3: Create new LogWidget via InitLog
	InitLog();
	ApplyVisibility();

	// Step 4: Populate the new log with cached entries
	if (LogWidget)
	{
		if (ULogProgrammaticWidget* WBP_Log = LogWidget->GetLogWidget())
		{
			WBP_Log->PopulateLog(LogEntries);
		}
	}
}

void UGameplayUIProgrammaticWidget::CloseAllDialogs()
{
	if (WorldWidget && WorldWidget->IsInViewport())
		WorldWidget->RemoveFromParent();
	if (WorkspaceWiidget && WorkspaceWiidget->IsInViewport())
		WorkspaceWiidget->RemoveFromParent();
	if (TwinsWidget && TwinsWidget->IsInViewport())
		TwinsWidget->RemoveFromParent();
	UnhighlightMainMenuButtons();
}

void UGameplayUIProgrammaticWidget::ClearLog()
{
	if (LogWidget)
	{
		if (ULogProgrammaticWidget* WBP_Log = LogWidget->GetLogWidget())
		{
			WBP_Log->ClearLog_Implementation();
		}
	}
	LogEntries.Empty();
}


void UGameplayUIProgrammaticWidget::HandleSessionReady(const FString& ConnectionName)
{
	bSessionLive = true;
	ApplyVisibility();
}

void UGameplayUIProgrammaticWidget::HandleSessionDisconnected(const FString& ConnectionName)
{
	// Destroy all dialog widgets so they start fresh on next connection.
	// Just closing (RemoveFromParent) isn't enough - they retain internal state
	// like EditModel view, old connection names, etc.
	if (WorldWidget)
	{
		WorldWidget->DialogClosed.RemoveDynamic(this, &UGameplayUIProgrammaticWidget::HandleWorldDialogClosed);
		WorldWidget->RemoveFromParent();
		WorldWidget = nullptr;
	}
	if (WorkspaceWiidget)
	{
		WorkspaceWiidget->OnCloseWorkspace.RemoveDynamic(this, &UGameplayUIProgrammaticWidget::HandleWorkspaceDialogClosed);
		WorkspaceWiidget->RemoveFromParent();
		WorkspaceWiidget = nullptr;
	}
	if (TwinsWidget)
	{
		TwinsWidget->TwinManagerVisibilityToggledSignal.RemoveDynamic(this, &UGameplayUIProgrammaticWidget::HandleTwinManagerHideSignal);
		TwinsWidget->RemoveFromParent();
		TwinsWidget = nullptr;
	}
	UnhighlightMainMenuButtons();

	ClearLog();

	// Hide self and log until next session
	bSessionLive = false;
	ApplyVisibility();
}

void UGameplayUIProgrammaticWidget::NotifyMainMenuDialogCalled(TSubclassOf<UWidget> ActiveDialog)
{
	// Notify all dialogs that implement IBIMainMenuRadiobuttonLogicInterface
	// Each dialog will check if it's the active one, and hide itself if not

	if (WorkspaceWiidget)
	{
		IBIMainMenuRadiobuttonLogicInterface::Execute_MainMenuDialogCalled(WorkspaceWiidget, ActiveDialog);
	}

	if (TwinsWidget)
	{
		IBIMainMenuRadiobuttonLogicInterface::Execute_MainMenuDialogCalled(TwinsWidget, ActiveDialog);
	}

	// Note: WorldWidget should also implement the interface for full mutual exclusion
	// For now, we handle WorldWidget separately via its DialogClosed delegate
}
