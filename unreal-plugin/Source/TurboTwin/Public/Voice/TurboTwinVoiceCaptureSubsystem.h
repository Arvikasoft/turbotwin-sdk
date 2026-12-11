// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Generators/AudioGenerator.h"
#include "HAL/CriticalSection.h"
#include "ModuleBindings/TmpSpacetimeDBClient.g.h"
#include "TurboTwinVoiceCaptureSubsystem.generated.h"

class UAudioCapture;
class USTDBMultiplayerSubsystem;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTurboTwinVoiceSubmitted);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTurboTwinVoiceFailed, const FString&, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTurboTwinVoiceCaptureStopped, bool, bSubmitting);

/**
 * @brief Push-to-talk voice messages into the chat room the user sees
 * (USTDBMultiplayerSubsystem::GetChatSessionId), while an agent is there.
 *
 * StartCapture opens the default microphone; StopCaptureAndSubmit converts the
 * utterance to 16 kHz mono PCM16, uploads it through a presigned URL from the
 * multiplayer module (`get_voice_upload_url`) and announces it with
 * `submit_voice_message`. The session's agent transcribes it and posts the text
 * as a chat message from this user, so the transcript arrives through the
 * normal chat subscription. No audio enters the database.
 *
 * One utterance at a time: StartCapture refuses while a previous one uploads.
 * Capture stops and submits by itself at MaxCaptureSeconds. Off unless
 * UTurboTwinSettings::bVoiceInputEnabled is set.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinVoiceCaptureSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** @brief Longest utterance; the multiplayer module refuses longer ones. */
	static constexpr float MaxCaptureSeconds = 30.0f;
	/** @brief Shorter holds are treated as an accidental tap and dropped. */
	static constexpr float MinCaptureSeconds = 0.3f;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** @brief Start recording from the default microphone. False (with OnVoiceFailed)
	 *  when CanTalkToAgent is false, no microphone opens, or a previous utterance
	 *  is still uploading. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Voice")
	bool StartCapture();

	/** @brief Stop recording and send the utterance. No-op when not recording. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Voice")
	void StopCaptureAndSubmit();

	/** @brief Stop recording and discard the utterance. No-op when not recording. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Voice")
	void CancelCapture();

	UFUNCTION(BlueprintPure, Category = "TurboTwin|Voice")
	bool IsCapturing() const { return bCapturing; }

	/** @brief True from StopCaptureAndSubmit until OnVoiceSubmitted or OnVoiceFailed. */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Voice")
	bool IsSubmitting() const { return bSubmitting; }

	/** @brief Seconds recorded so far in the current capture (0 when not recording). */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Voice")
	float GetCaptureSeconds() const;

	/** @brief Whether the project enabled voice input (UTurboTwinSettings::bVoiceInputEnabled). */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Voice")
	static bool IsVoiceInputEnabled();

	/** @brief Voice input is on and a connected agent takes part in the chat room
	 *  (USTDBMultiplayerSubsystem::GetChatSessionId), so someone will transcribe and
	 *  answer. Show the push-to-talk control only while this holds; StartCapture
	 *  refuses otherwise. Polled, cheap enough per frame. */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Voice")
	bool CanTalkToAgent() const;

	/** @brief Recording ended: by Stop (bSubmitting true), Cancel, or the time cap (true). */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Voice")
	FTurboTwinVoiceCaptureStopped OnCaptureStopped;

	/** @brief The module accepted the utterance; the agent's transcript follows as a chat message. */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Voice")
	FTurboTwinVoiceSubmitted OnVoiceSubmitted;

	/** @brief Capture or upload failed; Reason is for logs, not for display. */
	UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Voice")
	FTurboTwinVoiceFailed OnVoiceFailed;

protected:
	UFUNCTION()
	void HandleUploadUrl(const FTmpProcedureEventContext& Context, const FString& Result, bool bSuccess);

	UFUNCTION()
	void HandleVoiceMessageSubmitted(const FTmpReducerEventContext& Context, uint64 PresenceId, uint64 SessionId,
		const FString& BlobPath, const FString& MimeType, uint32 SampleRate, uint32 DurationMs);

private:
	bool EnsureMicrophone();
	/** Stop the device and take what it recorded. */
	TArray<float> StopDevice();
	void Fail(const FString& Reason);
	void FinishSubmit();
	void HandleSubmitTimeout();
	void PutClip(const FString& Url, const FString& BlobPath);

	UPROPERTY()
	TObjectPtr<UAudioCapture> AudioCapture;

	UPROPERTY()
	TObjectPtr<USTDBMultiplayerSubsystem> MpSub;

	FAudioGeneratorHandle GeneratorHandle;

	/** Audio-thread buffer, guarded by BufferLock. */
	FCriticalSection BufferLock;
	TArray<float> Captured;
	int32 MaxCapturedSamples = 0;

	int32 DeviceRate = 0;
	int32 DeviceChannels = 0;
	double CaptureStartTime = 0.0;
	bool bCapturing = false;
	bool bSubmitting = false;

	/** Presence and session the utterance belongs to, taken at StartCapture. */
	uint64 CapturePresenceId = 0;
	uint64 CaptureSessionId = 0;

	TArray<uint8> PendingPcm;
	uint32 PendingDurationMs = 0;
	FString PendingBlobPath;
	TWeakObjectPtr<UTmpDbConnection> SubmitConnection;

	FTimerHandle CapTimer;
	FTimerHandle SubmitTimeout;
};
