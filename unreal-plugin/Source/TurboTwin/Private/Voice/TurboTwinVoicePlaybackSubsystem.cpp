// Copyright 2026 Arvikasoft.

#include "Voice/TurboTwinVoicePlaybackSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/ConfigCacheIni.h"

#include "Voice/TurboTwinVoicePlayer.h"
#include "System/AssetDownloadSubsystem.h"
#include "STDBMultiplayerSubsystem.h"
#include "ModuleBindings/Tables/TmpChatAudioEventTable.g.h"

void UTurboTwinVoicePlaybackSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// Restore the persisted TTS volume before any audio can play.
	if (GConfig)
	{
		float SavedVolume = 1.0f;
		if (GConfig->GetFloat(TEXT("TurboTwin.Voice"), TEXT("Volume"), SavedVolume, GGameUserSettingsIni))
		{
			Volume = FMath::Clamp(SavedVolume, 0.0f, 1.0f);
		}
	}

	UGameInstance* GI = GetGameInstance();
	if (!GI) return;

	MpSub = GI->GetSubsystem<USTDBMultiplayerSubsystem>();
	if (!MpSub)
	{
		UE_LOG(LogTemp, Warning, TEXT("[VoicePlayback] No multiplayer subsystem. TTS playback disabled."));
		return;
	}

	// Re-subscribe whenever the user joins, leaves, or switches sessions.
	MpSub->OnSessionJoined.AddDynamic(this, &UTurboTwinVoicePlaybackSubsystem::HandleSessionJoined);
	MpSub->OnSessionLeft.AddDynamic(this, &UTurboTwinVoicePlaybackSubsystem::HandleSessionLeft);

	// If a session is already active (e.g. subsystem came up after session join), subscribe now.
	const int64 ExistingSessionId = MpSub->GetSessionId();
	if (ExistingSessionId != 0)
	{
		SubscribeToSession(ExistingSessionId);
	}

	UE_LOG(LogTemp, Log, TEXT("[VoicePlayback] Initialized. Waiting for session join."));
}

void UTurboTwinVoicePlaybackSubsystem::Deinitialize()
{
	TearDownSubscription();

	if (MpSub)
	{
		MpSub->OnSessionJoined.RemoveDynamic(this, &UTurboTwinVoicePlaybackSubsystem::HandleSessionJoined);
		MpSub->OnSessionLeft.RemoveDynamic(this, &UTurboTwinVoicePlaybackSubsystem::HandleSessionLeft);
		MpSub = nullptr;
	}

	if (VoicePlayer)
	{
		VoicePlayer->Shutdown();
		VoicePlayer = nullptr;
	}

	Super::Deinitialize();
}

void UTurboTwinVoicePlaybackSubsystem::HandleSessionJoined(int64 SessionId)
{
	UE_LOG(LogTemp, Log, TEXT("[VoicePlayback] Session joined (id=%lld). Subscribing to chat audio."), SessionId);
	SubscribeToSession(SessionId);
}

void UTurboTwinVoicePlaybackSubsystem::HandleSessionLeft()
{
	UE_LOG(LogTemp, Log, TEXT("[VoicePlayback] Session left. Tearing down chat audio subscription."));
	TearDownSubscription();
}

void UTurboTwinVoicePlaybackSubsystem::SubscribeToSession(int64 SessionId)
{
	if (SessionId == 0) return;
	if (!MpSub) return;

	// The MP connection object is replaced on reconnect (and on a host app's
	// EndSession + reconnect), so the same session id can sit on a new
	// connection whose table never got our subscription or OnInsert binding.
	UTmpDbConnection* MpConn = MpSub->GetMpConnection();
	if (SubscribedSessionId == SessionId && MpConn && SubscribedConnection.Get() == MpConn) return;

	if (SubscribedSessionId == SessionId)
	{
		// Same session on a new connection: move the subscription over and keep
		// whatever narration is already playing.
		DetachFromConnection();
	}
	else if (SubscribedSessionId != 0)
	{
		TearDownSubscription();
	}

	if (!MpConn || !MpConn->Db || !MpConn->Db->ChatAudioEvent)
	{
		UE_LOG(LogTemp, Warning, TEXT("[VoicePlayback] MP connection or chat_audio_event table not ready."));
		return;
	}

	UTmpSubscriptionBuilder* Builder = MpConn->SubscriptionBuilder();
	if (!Builder) return;

	FTmpOnSubscriptionError ErrorDelegate;
	ErrorDelegate.BindDynamic(this, &UTurboTwinVoicePlaybackSubsystem::HandleSubscriptionError);

	// Event tables don't support views, so we firewall cross-session playback at the
	// subscription layer: only rows for the user's current session_id cross the wire.
	const FString Sql = FString::Printf(
		TEXT("SELECT * FROM chat_audio_event WHERE session_id = %lld"), SessionId);
	AudioSubscription = Builder
		->OnError(ErrorDelegate)
		->Subscribe({ Sql });

	MpConn->Db->ChatAudioEvent->OnInsert.AddDynamic(
		this, &UTurboTwinVoicePlaybackSubsystem::HandleAudioInsert);
	SubscribedSessionId = SessionId;
	SubscribedConnection = MpConn;

	UE_LOG(LogTemp, Log, TEXT("[VoicePlayback] Subscribed to chat_audio_event for session %lld."), SessionId);
}

void UTurboTwinVoicePlaybackSubsystem::DetachFromConnection()
{
	// Unbind from the connection we subscribed on, not the current one. If that
	// connection is gone, skip Unsubscribe: the handle keeps a raw pointer to it.
	UTmpDbConnection* OldConn = SubscribedConnection.Get();
	if (OldConn && OldConn->Db && OldConn->Db->ChatAudioEvent)
	{
		OldConn->Db->ChatAudioEvent->OnInsert.RemoveDynamic(
			this, &UTurboTwinVoicePlaybackSubsystem::HandleAudioInsert);
	}

	if (AudioSubscription)
	{
		if (OldConn)
		{
			AudioSubscription->Unsubscribe();
		}
		AudioSubscription = nullptr;
	}
	SubscribedConnection.Reset();
}

void UTurboTwinVoicePlaybackSubsystem::TearDownSubscription()
{
	DetachFromConnection();

	// Narration is session-scoped: leaving (or switching) the session must also
	// silence whatever it was still saying, including audio already queued in the
	// player. StopAll additionally supersedes the stopped messages, so a TTS blob
	// download that completes after this point cannot resurrect them. Finalize
	// captions so a subtitle doesn't linger (or bleed into the next session).
	if (VoicePlayer)
	{
		VoicePlayer->StopAll(/*bFinalizeCaptions=*/true);
	}

	NarrationStartedIds.Reset();
	SubscribedSessionId = 0;
}

void UTurboTwinVoicePlaybackSubsystem::SetPlaybackEnabled(bool bEnabled)
{
	if (bPlaybackEnabled == bEnabled) return;
	bPlaybackEnabled = bEnabled;
	UE_LOG(LogTemp, Log, TEXT("[VoicePlayback] Playback %s."), bEnabled ? TEXT("enabled") : TEXT("disabled"));

	// Muting also halts the message currently being narrated, not just the next one.
	// Keep the caption on screen while silenced (bFinalizeCaptions defaults false).
	if (!bEnabled && VoicePlayer)
	{
		VoicePlayer->StopAll();
	}
}

void UTurboTwinVoicePlaybackSubsystem::SetVolume(float InVolume)
{
	const float Clamped = FMath::Clamp(InVolume, 0.0f, 1.0f);
	if (FMath::IsNearlyEqual(Volume, Clamped)) return;
	Volume = Clamped;

	if (VoicePlayer)
	{
		VoicePlayer->SetVolume(Volume);
	}

	// Persist so the choice survives restarts. GameUserSettings.ini is small,
	// so flushing on every change is cheap enough even during slider drags.
	if (GConfig)
	{
		GConfig->SetFloat(TEXT("TurboTwin.Voice"), TEXT("Volume"), Volume, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

void UTurboTwinVoicePlaybackSubsystem::HandleAudioInsert(
	const FTmpEventContext& Context,
	const FTmpChatAudioEventType& NewRow)
{
	// Signal "narration started" on the first row for a message, BEFORE the mute gate.
	// The signal means "a voice track exists for this message" — mute-independent, so a
	// muted user still gets closed captions for voiced messages. Fired once per message.
	const int64 MessageId = static_cast<int64>(NewRow.MessageId);
	if (!NarrationStartedIds.Contains(MessageId))
	{
		NarrationStartedIds.Add(MessageId);
		OnNarrationStarted.Broadcast(MessageId);
	}

	if (!bPlaybackEnabled) return;

	if (!VoicePlayer)
	{
		UGameInstance* GI = GetGameInstance();
		UWorld* World = GI ? GI->GetWorld() : nullptr;
		if (!World)
		{
			UE_LOG(LogTemp, Warning, TEXT("[VoicePlayback] No world on first insert — dropping row."));
			return;
		}
		VoicePlayer = NewObject<UTurboTwinVoicePlayer>(this);
		VoicePlayer->SetWorldContext(World);
		VoicePlayer->SetVolume(Volume);
		VoicePlayer->OnNarrationFinished.AddDynamic(this, &UTurboTwinVoicePlaybackSubsystem::HandleNarrationFinished);
		UE_LOG(LogTemp, Log, TEXT("[VoicePlayback] Lazy-created voice player on first insert."));
	}

	// Blob-backed row: the PCM lives in the `tts-audio` blob, not inline. Download
	// it via the shared asset transport (same path used for 3D models/thumbnails;
	// the SAS is embedded in the URL so no auth header is needed), then feed the
	// bytes into the same sentence-ordered buffer. Inline/legacy rows and the final
	// marker (both carry an empty DownloadUrl) take the direct path.
	if (!NewRow.DownloadUrl.IsEmpty())
	{
		UGameInstance* GI = GetGameInstance();
		UTurboTwinAssetDownloadSubsystem* Downloader =
			GI ? GI->GetSubsystem<UTurboTwinAssetDownloadSubsystem>() : nullptr;
		if (!Downloader)
		{
			UE_LOG(LogTemp, Warning, TEXT("[VoicePlayback] No asset download subsystem — dropping blob row msg %llu."), NewRow.MessageId);
			return;
		}

		// The row reference is valid only for this callback; capture a copy.
		const FTmpChatAudioEventType RowCopy = NewRow;
		TWeakObjectPtr<UTurboTwinVoicePlayer> WeakPlayer = VoicePlayer;
		Downloader->RequestBytes(NewRow.DownloadUrl, FOnAssetBytesReady::CreateWeakLambda(this,
			[this, RowCopy, WeakPlayer](bool bSuccess, const TArray<uint8>& Bytes)
			{
				// Guard against teardown/mute between the request and its completion:
				// only touch the player if playback is still on and it is unchanged.
				if (!bPlaybackEnabled) return;
				UTurboTwinVoicePlayer* Player = WeakPlayer.Get();
				if (!Player || Player != VoicePlayer) return;

				if (!bSuccess || Bytes.Num() == 0)
				{
					UE_LOG(LogTemp, Warning,
						TEXT("[VoicePlayback] TTS download failed for msg %llu idx %u; skipping so the message can still complete."),
						RowCopy.MessageId, RowCopy.SentenceIndex);
					// Advance the ordered buffer past this sentence: one dropped
					// download must not stall (and leak) the rest of the message.
					Player->SkipSentence(RowCopy);
					return;
				}
				Player->EnqueueSentence(RowCopy, Bytes);
			}));
		return;
	}

	VoicePlayer->PlayAudioRow(NewRow);
}

void UTurboTwinVoicePlaybackSubsystem::HandleNarrationFinished(int64 MessageId)
{
	// Allow the same message id to re-signal "started" if it is ever narrated again.
	NarrationStartedIds.Remove(MessageId);
	OnNarrationFinished.Broadcast(MessageId);
}

void UTurboTwinVoicePlaybackSubsystem::HandleSubscriptionError(FTmpErrorContext Context)
{
	UE_LOG(LogTemp, Error, TEXT("[VoicePlayback] chat_audio_event subscription failed: %s"), *Context.Error);
}
