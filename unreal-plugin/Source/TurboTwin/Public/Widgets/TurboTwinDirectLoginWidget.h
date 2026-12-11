// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "ModuleBindings/Types/TTcModuleRoleType.g.h"
#include "STDBBackendSubsystem.h"
#include "TurboTwinDirectLoginWidget.generated.h"

class UTurboTwinSubsystem;
class SThrobber;
class SBorder;

/** Connection state shown by UTurboTwinDirectLoginWidget. */
UENUM(BlueprintType)
enum class ETurboTwinConnectionState : uint8
{
	/** Not connected */
	Disconnected,
	/** Connecting to server */
	Connecting,
	/** Connected and authenticated */
	Connected,
	/** Connected but one or more modules have dropped */
	Degraded,
	/** Connection failed */
	Error
};

/**
 * @brief Auto-connect login widget for TurboTwin projects.
 *
 * Connects to the default SpacetimeDB module on startup with no project selection.
 * Useful for any TurboTwin project that wants a simple direct-connect experience.
 *
 * Set TitleText to customize the displayed title (defaults to "TurboTwin").
 *
 * UI States:
 * - Disconnected: Centered panel with title, status, Connect + Quit buttons
 * - Connecting: Centered panel with title, throbber, status, Cancel + Quit buttons
 * - Connected: nothing — the widget gets out of the way. The live-session strip
 *   (name, role, Disconnect) is UTurboTwinConnectionStatusWidget, placed by the host.
 * - Error: Centered panel with error message, Retry + Quit buttons
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UTurboTwinDirectLoginWidget : public UWidget
{
	GENERATED_BODY()

public:
	UTurboTwinDirectLoginWidget();

	//~ Begin UWidget Interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	//~ End UWidget Interface

	/** Title text displayed in the login panel header. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TurboTwin|Login")
	FText TitleText;

	/** Auto-connects to the default module from TurboTwin settings. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Login")
	void AutoConnect();

	/** Disconnects from the current session. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Login")
	void Disconnect();

	/** Gets the current connection state. */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Login")
	ETurboTwinConnectionState GetConnectionState() const { return ConnectionState; }

protected:
	//~ Begin Subsystem Event Handlers
	UFUNCTION()
	void HandleUserAuthenticated(ETTcModuleRoleType RoleType, bool bSuccess, bool bHasRole);

	UFUNCTION()
	void HandleSessionReady(const FString& ConnectionName);

	UFUNCTION()
	void HandleSessionDisconnected(const FString& ConnectionName);

	UFUNCTION()
	void HandleSessionError(const FString& ErrorMessage);

	UFUNCTION()
	void HandleSessionErrorDetailed(ESTDBSessionErrorKind ErrorKind, const FString& ErrorMessage);
	//~ End Subsystem Event Handlers

	/** Sets the connection state and updates UI. */
	void SetConnectionState(ETurboTwinConnectionState NewState);

	/** Sets the status message displayed to the user. */
	void SetStatusMessage(const FString& Message, bool bIsError = false);

private:
	//~ Begin Widget Building
	TSharedRef<SWidget> BuildCenterPanel();
	//~ End Widget Building

	/** Called when a module's connection state changes (bound via native delegate). */
	void HandleModuleHealthChanged(ESTDBModuleKind Module, bool bConnected);

	//~ Begin Button Handlers
	FReply OnRetryButtonClicked();
	FReply OnConnectButtonClicked();
	FReply OnQuitButtonClicked();
	FReply OnReauthButtonClicked();
	FReply OnCancelButtonClicked();
	//~ End Button Handlers

	/** Binds to TurboTwinSubsystem delegates. */
	void BindSubsystemDelegates();

	/** Unbinds from TurboTwinSubsystem delegates. */
	void UnbindSubsystemDelegates();

private:
	//~ Begin State
	ETurboTwinConnectionState ConnectionState = ETurboTwinConnectionState::Disconnected;
	FString StatusMessage;
	bool bStatusIsError = false;
	FString ConnectedModuleName;
	FString ConnectedServerURL;
	FString UserRole;
	FSTDBModuleHealthState ModuleHealth;
	/** Classification of the last session error; controls whether the re-auth button is shown. */
	ESTDBSessionErrorKind LastErrorKind = ESTDBSessionErrorKind::None;
	//~ End State

	//~ Begin Subsystem Reference
	UPROPERTY()
	TObjectPtr<UTurboTwinSubsystem> TwinSubsystem;
	bool bDelegatesBound = false;
	//~ End Subsystem Reference

	//~ Begin Connection Timeout
	FTimerHandle ConnectionTimeoutHandle;
	static constexpr float ConnectionTimeoutSeconds = 30.0f;
	void StartConnectionTimeout();
	void ClearConnectionTimeout();
	void OnConnectionTimeout();
	//~ End Connection Timeout

	//~ Begin Slate Widgets
	TSharedPtr<SWidget> RootWidget;
	TSharedPtr<SWidget> CenterPanel;
	TSharedPtr<SThrobber> LoadingThrobber;
	TSharedPtr<class STextBlock> StatusText;
	//~ End Slate Widgets
};
