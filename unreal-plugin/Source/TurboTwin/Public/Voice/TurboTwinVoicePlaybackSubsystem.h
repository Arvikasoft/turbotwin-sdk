// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ModuleBindings/Types/TmpChatAudioEventType.g.h"
#include "ModuleBindings/TmpSpacetimeDBClient.g.h"
#include "Voice/TurboTwinVoicePlayer.h" // FTurboTwinNarrationFinished
#include "TurboTwinVoicePlaybackSubsystem.generated.h"

class UTmpSubscriptionHandle;
class USTDBMultiplayerSubsystem;

/**
 * @brief Auto-managed agent TTS playback, scoped to the user's current session.
 *
 * Lives in the TurboTwin plugin, initialized with every GameInstance.
 * Subscribes to `chat_audio_event WHERE session_id = <current>` whenever the user
 * joins a session, tears down on leave, and re-subscribes on session switch.
 * Lazily spawns a `UTurboTwinVoicePlayer` on the first incoming row.
 *
 * Event tables don't support views, so cross-session firewalling happens at the
 * subscription layer: bytes for sessions the user isn't in never cross the wire.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinVoicePlaybackSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** @brief Enable or disable agent TTS playback at runtime. Disabling stops any in-flight audio immediately and drops incoming rows (not queued). */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Voice")
	void SetPlaybackEnabled(bool bEnabled);

	/** @brief Whether agent TTS playback is currently enabled. */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Voice")
	bool IsPlaybackEnabled() const { return bPlaybackEnabled; }

	/** @brief Whether agent TTS is muted (playback disabled). Convenience inverse of IsPlaybackEnabled. */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Voice")
	bool IsMuted() const { return !bPlaybackEnabled; }

	/** @brief Set agent TTS playback volume (clamped 0.0 to 1.0). Applies to in-flight audio immediately
	 *  and persists to GameUserSettings, so it survives restarts. Independent of the mute gate. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Voice")
	void SetVolume(float InVolume);

	/** @brief Current agent TTS playback volume (0.0 to 1.0). */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Voice")
	float GetVolume() const { return Volume; }

	/** @brief Fires when a message's voice track begins (first `chat_audio_event` row for that message
	 *  arrives). Broadcast BEFORE the mute gate, so a muted user still gets captions for voiced messages.
	 *  A message with no voice track (e.g. a plain informational answer) never fires this. */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Voice")
	FTurboTwinNarrationStarted OnNarrationStarted;

	/** @brief Fires when a message's narration ends: natural finish, or interruption because a newer
	 *  message started narrating (one narration plays at a time). Not fired on mute/stop. */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Voice")
	FTurboTwinNarrationFinished OnNarrationFinished;

protected:
	UFUNCTION()
	void HandleSessionJoined(int64 SessionId);

	/** Re-broadcasts the owned player's OnNarrationFinished as this subsystem's public event. */
	UFUNCTION()
	void HandleNarrationFinished(int64 MessageId);

	UFUNCTION()
	void HandleSessionLeft();

	UFUNCTION()
	void HandleAudioInsert(const FTmpEventContext& Context, const FTmpChatAudioEventType& NewRow);

	UFUNCTION()
	void HandleSubscriptionError(FTmpErrorContext Context);

private:
	/** Subscribe to chat_audio_event filtered by SessionId. Tears down any prior subscription first. No-op if already subscribed to this session. */
	void SubscribeToSession(int64 SessionId);

	/** Tear down the current subscription + OnInsert binding, and stop any in-flight
	 *  narration (audio is session-scoped, so leaving/switching silences it). Safe to call repeatedly. */
	void TearDownSubscription();

	/** Drop the chat_audio_event subscription and binding from the connection they were made on; narration keeps playing. */
	void DetachFromConnection();

	UPROPERTY()
	TObjectPtr<UTurboTwinVoicePlayer> VoicePlayer;

	UPROPERTY()
	TObjectPtr<UTmpSubscriptionHandle> AudioSubscription;

	UPROPERTY()
	TObjectPtr<USTDBMultiplayerSubsystem> MpSub;

	/** Session id of the active subscription, or 0 if not subscribed. */
	int64 SubscribedSessionId = 0;

	/** MP connection the subscription and OnInsert binding live on. Replaced on reconnect, so compared per subscribe. */
	TWeakObjectPtr<UTmpDbConnection> SubscribedConnection;

	/** Message ids that have already fired `OnNarrationStarted`, so each voice track signals once.
	 *  Pruned per-message on finish and cleared wholesale on subscription teardown. */
	TSet<int64> NarrationStartedIds;

	/** Runtime gate for TTS playback. Toggle via SetPlaybackEnabled. Defaults to enabled. */
	bool bPlaybackEnabled = true;

	/** TTS playback volume (0.0 to 1.0). Loaded from GameUserSettings on Initialize; set via SetVolume. */
	float Volume = 1.0f;
};
