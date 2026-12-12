// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "TurboTwinInterface.h"
#include "TurboTwinHUD.generated.h"

class UGameplayUIProgrammaticWidget;
class UTurboTwinCameraPanelWidget;
class UTurboTwinMarkerPanelWidget;
class UTurboTwinHudOptionsWidget;
class SWidget;

/**
 * TurboTwin HUD with integrated ToolsFramework support for runtime tool HUD rendering.
 *
 * Owns the top-right "Report Bug" trigger widget. The bug-report form widget + Spacetime
 * connection live in the TurboTwinBugReport module, reached through `FTurboTwinBugReportHook`. The HUD is not involved in either.
 */
UCLASS()
class TURBOTWIN_API ATurboTwinHUD : public AHUD, public ITurboTwinInterface
{
	GENERATED_BODY()

public:
	//~ Begin AActor Interface
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	//~ End AActor Interface

	//~ Begin AHUD Interface
	virtual void DrawHUD() override;
	//~ End AHUD Interface

protected:
	/** Cached reference to ToolsFramework subsystem */
	UPROPERTY(Transient)
	TObjectPtr<class UToolsFrameworkSubsystem> ToolsSubsystem;

	/** Initialize subsystem reference if needed */
	void EnsureToolsSubsystemReference();

private:
	UFUNCTION()
	void HandleSessionReady(const FString& ConnectionName);

	UFUNCTION()
	void HandleSessionDisconnected(const FString& ConnectionName);

	/** Adds the "Report Bug" trigger to the viewport (idempotent). */
	void ShowBugReportTrigger();

	/** Removes the "Report Bug" trigger from the viewport (idempotent). */
	void HideBugReportTrigger();

	/** Adds the camera mode selection dropdown to the viewport (idempotent). */
	void ShowCameraPanelWidget();

	/** Removes the camera mode selection dropdown from the viewport (idempotent). */
	void HideCameraPanelWidget();

	/** Adds the marker-display controls panel to the viewport (idempotent). */
	void ShowMarkerPanelWidget();

	/** Removes the marker-display controls panel from the viewport (idempotent). */
	void HideMarkerPanelWidget();

	/** Adds the collapsible HUD menu to the viewport (idempotent). */
	void ShowHudOptions();

	/** Removes the collapsible HUD menu from the viewport (idempotent). */
	void HideHudOptions();

	/** Toggle the camera controls panel. */
	void ToggleCameraPanel();

	/** Toggle the marker controls panel. */
	void ToggleMarkerPanel();

private:
	UFUNCTION()
	void HandleBugReportTriggerClicked();

	UFUNCTION()
	void HandleCameraTriggerClicked();

	UFUNCTION()
	void HandleMarkerTriggerClicked();

	UFUNCTION()
	void HandleCameraDialogClosed();

	UFUNCTION()
	void HandleMarkerDialogClosed();

	UFUNCTION()
	void HandleBugReportClosed();


	/** UMG GameplayUI widget */
	UPROPERTY()
	TObjectPtr<UGameplayUIProgrammaticWidget> GameplayUIProgrammaticWidget;

	/** Top-left camera mode selection dropdown — shown only while a project session is active. */
	UPROPERTY(Transient)
	TObjectPtr<UTurboTwinCameraPanelWidget> CameraPanelWidget;

	/** Slate container retained so the camera mode widget can be removed on EndPlay. */
	TSharedPtr<SWidget> CameraPanelContainer;

	/** Top-right marker-display controls panel — shown only while a project session is active. */
	UPROPERTY(Transient)
	TObjectPtr<UTurboTwinMarkerPanelWidget> MarkerPanelWidget;

	/** Slate container retained so the marker panel can be removed on EndPlay. */
	TSharedPtr<SWidget> MarkerPanelContainer;

	/** Top-right collapsible menu wrapping bug-report, camera, and markers. */
	UPROPERTY(Transient)
	TObjectPtr<UTurboTwinHudOptionsWidget> HudOptionsMenuWidget;

	/** Slate container retained so the menu can be removed on EndPlay. */
	TSharedPtr<SWidget> HudOptionsContainer;
};
