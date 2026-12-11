// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "Engine/EngineBaseTypes.h"
#include "UI/Styles/TurboTwinTheme.h"
#include "TurboTwinSystemMenuSubsystem.generated.h"

class SWidget;
class UTurboTwinControlsWidget;
class UTurboTwinGraphicsSettingsWidget;
class UTurboTwinSystemMenuWidget;

/**
 * @brief Owns the system menu (UTurboTwinSystemMenuWidget) for one local player.
 *
 * Open hosts the menu as a full viewport overlay above the HUD and the startup screen
 * (it ignores the HUD's hidden state, so it opens over the project selector) and
 * switches to UI only input (cursor shown, camera input blocked); Close restores the
 * input mode that was active before. The world keeps
 * running: sessions are multiplayer and telemetry driven, so nothing pauses. Opened from
 * the HUD rail's Menu trigger (Toggle) and from Escape (OpenFromEscape).
 */
UCLASS()
class TURBOTWIN_API UTurboTwinSystemMenuSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	//~ Begin ULocalPlayerSubsystem interface
	virtual void Deinitialize() override;
	virtual void PlayerControllerChanged(APlayerController* NewPlayerController) override;
	//~ End ULocalPlayerSubsystem interface

	void Open();
	void Close();
	void Toggle();
	bool IsOpen() const { return ViewportContainer.IsValid(); }

	/**
	 * Escape in the camera mapping context. Four systems already use Escape (cancel a tool,
	 * exit an orbit or a flight, collapse an expanded cluster, clear the selection) and none
	 * reports that it consumed it, so the menu opens only when none of them has anything to
	 * do, judged by state. Logs which one kept the menu closed.
	 */
	void OpenFromEscape();

	/** The Settings page, created on the first call. A host project appends its own rows
	 *  here (UTurboTwinGraphicsSettingsWidget::AddRow) before the menu first opens. */
	UTurboTwinGraphicsSettingsWidget* GetSettingsPage();

	/** Colors of the menu. The HUD rail passes its own theme on. */
	UPROPERTY(Transient)
	FTurboTwinTheme Theme;

private:
	/** Why Escape belongs to another system right now, or nullptr when the menu may open. */
	const TCHAR* FindEscapeConsumer() const;

	/** Take the overlay off the viewport. Leaves the input mode alone. */
	void RemoveOverlay();

	void Disconnect();
	void Quit();

	UPROPERTY(Transient)
	TObjectPtr<UTurboTwinSystemMenuWidget> MenuWidget;

	/** The Controls page, built once and plugged into MenuWidget. */
	UPROPERTY(Transient)
	TObjectPtr<UTurboTwinControlsWidget> ControlsWidget;

	/** The Settings page, see GetSettingsPage. */
	UPROPERTY(Transient)
	TObjectPtr<UTurboTwinGraphicsSettingsWidget> SettingsWidget;

	/** The viewport container while open. */
	TSharedPtr<SWidget> ViewportContainer;

	// Input state from before Open, restored by Close.
	bool bSavedIgnoreInput = false;
	bool bSavedHideCursorDuringCapture = false;
	bool bSavedShowMouseCursor = true;
	EMouseCaptureMode SavedCaptureMode = EMouseCaptureMode::CaptureDuringMouseDown;
	EMouseLockMode SavedLockMode = EMouseLockMode::DoNotLock;
};
