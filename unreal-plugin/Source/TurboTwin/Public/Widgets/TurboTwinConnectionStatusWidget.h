// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "TurboTwinConnectionStatusWidget.generated.h"

class UTurboTwinSubsystem;

/**
 * @brief Compact "session | role | Disconnect" strip shown while a session is live.
 *
 * When a module drops after the session was Ready, the session name is replaced by a
 * "Connection lost, reconnecting..." banner, which turns into "Disconnected" plus a
 * Reconnect button once auto-reconnect gives up.
 *
 * Reads everything straight off UTurboTwinSubsystem, so it renders the same behind
 * either login widget (auto-connect or project selector) and keeps no session state
 * of its own. Collapses itself whenever there is no session.
 *
 * It has no placement opinion: whoever creates it decides where it goes. That is the
 * point of it living outside the login widgets, which used to own a copy each and
 * put them in different corners.
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UTurboTwinConnectionStatusWidget : public UWidget
{
	GENERATED_BODY()

public:
	//~ Begin UWidget Interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	//~ End UWidget Interface

private:
	/** One "Core / Telemetry / Multiplayer + dot + state" row for the status tooltip. */
	TSharedRef<SWidget> BuildModuleStatusLine(const FString& ModuleName, TFunction<bool()> IsConnected) const;

	/** Friendly project name when the org project list knows this database, else the database name. */
	FText GetSessionLabel() const;

	/** Role of the signed-in user on the current module ("Reader" / "Writer" / ...). */
	FText GetRoleLabel() const;

	/** True while a session is up (any module still connected) or a lost one is still held. */
	bool HasLiveSession() const;

	/** Banner text replacing the session name while the connection is lost, empty otherwise. */
	FText GetConnectionLostLabel() const;

	static UTurboTwinSubsystem* GetSubsystem();

	FReply OnDisconnectClicked();

	FReply OnReconnectClicked();

	TSharedPtr<SWidget> RootWidget;
};
