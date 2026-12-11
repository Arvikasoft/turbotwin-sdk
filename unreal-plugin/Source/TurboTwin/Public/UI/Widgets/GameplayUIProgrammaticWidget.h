// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Runtime/Gameplay/WBP_GameplayUI
// Note: Auth/Sync dialog sections skipped (user request)

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Widgets/LogListWidget.h"  // For FLogEntry
#include "GameplayUIProgrammaticWidget.generated.h"

class UCanvasPanel;
class UScaleBox;
class UMainMenuWidget;
class UWorldDialogWidget;
class UWorkspaceWidget;
class UTwinManagerProgrammaticWidget;
class ULogRuntimeWidget;
class ULogProgrammaticWidget;

/**
 * Programmatic C++ implementation of WBP_GameplayUI.
 * Main gameplay UI containing the top menu bar and managing dialog widgets.
 *
 * Note: AuthWidget, SyncWidget, and related ADT/Git connection testing
 * functionality has been skipped per user request.
 *
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Runtime/Gameplay/WBP_GameplayUI
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UGameplayUIProgrammaticWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UGameplayUIProgrammaticWidget(const FObjectInitializer& ObjectInitializer);

	// ============================================
	// Member Variables (from JSON memberVariables)
	// Note: AuthWidget and SyncWidget skipped (user request)
	// ============================================

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TObjectPtr<UWorldDialogWidget> WorldWidget;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TObjectPtr<UWorkspaceWidget> WorkspaceWiidget;  // Note: typo preserved from BP

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TObjectPtr<UTwinManagerProgrammaticWidget> TwinsWidget;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TObjectPtr<ULogRuntimeWidget> LogWidget;

	/** Cached log entries for reload handling */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<FLogEntry> LogEntries;

	// ============================================
	// Functions (from JSON functions)
	// ============================================

	/** Unhighlight all menu buttons by setting active button to nullptr */
	UFUNCTION(BlueprintCallable, Category = "GameplayUI")
	void UnhighlightMainMenuButtons();

	/** Close all open dialog panels (Twins, Models, World). */
	UFUNCTION(BlueprintCallable, Category = "GameplayUI")
	void CloseAllDialogs();

	/** Clear the log widget entries. */
	UFUNCTION(BlueprintCallable, Category = "GameplayUI")
	void ClearLog();

	/**
	 * Initialize the log widget.
	 * Creates LogWidget, adds to viewport, and binds to ReloadRequested delegate.
	 */
	UFUNCTION(BlueprintCallable, Category = "GameplayUI")
	void InitLog();

	/** Show or hide the admin menu bar (World, Models, Twins) and the log panel.
	 *  On by default; ATurboTwinHUD turns it off unless UTurboTwinSettings::bEnableAdminUI. */
	UFUNCTION(BlueprintCallable, Category = "GameplayUI")
	void SetAdminMenuVisible(bool bVisible);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildWidgetTree();

	// ============================================
	// MainMenu Button Click Handlers
	// Note: Authenticate and Sync button handlers skipped (user request)
	// ============================================

	UFUNCTION()
	void HandleWorldButtonClicked();

	UFUNCTION()
	void HandleModelsButtonClicked();

	UFUNCTION()
	void HandleTwinsButtonClicked();

	// ============================================
	// Dialog Close Handlers (custom events from BP)
	// ============================================

	UFUNCTION()
	void HandleWorldDialogClosed();

	UFUNCTION()
	void HandleWorkspaceDialogClosed();

	UFUNCTION()
	void HandleTwinManagerHideSignal(bool bIsVisible);

	// ============================================
	// Log Reload Handler (from JSON custom events)
	// ============================================

	UFUNCTION()
	void HandleLogReloadRequested();

	UFUNCTION()
	void HandleSessionDisconnected(const FString& ConnectionName);

	UFUNCTION()
	void HandleSessionReady(const FString& ConnectionName);

	/**
	 * Notify all dialogs that a main menu dialog has been activated.
	 * Dialogs implementing IBIMainMenuRadiobuttonLogicInterface will hide themselves if not the active dialog.
	 */
	void NotifyMainMenuDialogCalled(TSubclassOf<UWidget> ActiveDialog);

	// ============================================
	// Widget References (from JSON namedWidgets)
	// ============================================

	UPROPERTY()
	TObjectPtr<UCanvasPanel> CanvasPanel_21;

	UPROPERTY()
	TObjectPtr<UScaleBox> ScaleBox_0;

	UPROPERTY()
	TObjectPtr<UMainMenuWidget> WBP_MainMenu;

	bool bWidgetTreeBuilt = false;

	/** Applies bSessionLive and bAdminMenuVisible to this widget, the menu bar and the log. */
	void ApplyVisibility();

	bool bAdminMenuVisible = true;
	bool bSessionLive = false;
};
