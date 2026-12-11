// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "UObject/WeakObjectPtr.h"
#include "Containers/Map.h"
#include "Containers/Set.h"
#include "Containers/Array.h"
#include "ModuleBindings/Types/TmpChatAudioEventType.g.h"
#include "TurboTwinVoicePlayer.generated.h"

class USoundWaveProcedural;
class UAudioComponent;

/** Fires when a message's TTS audio has finished playing to the end (NOT on StopAll / mute). MessageId = chat message id. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTurboTwinNarrationFinished, int64, MessageId);

/** Fires when a message's voice track begins (first chat_audio_event row arrives), independent of mute. MessageId = chat message id. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTurboTwinNarrationStarted, int64, MessageId);

/**
 * @brief Pure playback engine for agent TTS rows.
 *
 * Session-agnostic. Owned by `UTurboTwinVoicePlaybackSubsystem` (or any
 * dev harness) which feeds incoming `chat_audio_event` rows via
 * `PlayAudioRow`. Lazily creates a `USoundWaveProcedural` +
 * `SpawnSound2D`'d `UAudioComponent` per `message_id`, feeds sentences
 * in `sentence_index` order, cleans up on the final marker once the
 * audio finishes playing.
 *
 * One narration plays at a time: a row for a newer `message_id` (ids are
 * auto-increment) interrupts any still-playing older message, which is
 * finalized (fires `OnNarrationFinished`); late rows for superseded
 * messages are dropped.
 *
 * 2D non-spatialized: constant volume, no panning — like UI sound.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinVoicePlayer : public UObject
{
	GENERATED_BODY()

public:
	/** Set the world used for SpawnSound2D. Call before the first row. */
	void SetWorldContext(UWorld* InWorld);

	/**
	 * Play (or queue) one chat_audio_event row using its inline `AudioBytes`.
	 * Used for the final marker and legacy inline rows. For blob-backed rows the
	 * caller downloads the PCM first and feeds it via `EnqueueSentence`.
	 */
	void PlayAudioRow(const FTmpChatAudioEventType& Row);

	/**
	 * Queue one sentence with explicitly-supplied PCM bytes (e.g. downloaded from
	 * the `tts-audio` blob). Slots into the same `sentence_index`-ordered buffer as
	 * `PlayAudioRow`, so out-of-order download completion is handled transparently.
	 * Never a final marker (final markers carry no bytes/URL — use `PlayAudioRow`).
	 */
	void EnqueueSentence(const FTmpChatAudioEventType& Row, const TArray<uint8>& Bytes);

	/**
	 * Mark one sentence as failed (its blob download errored or the SAS expired).
	 * Records an empty (silent) entry at `Row.SentenceIndex` so the ordered buffer
	 * can advance past the gap: one dropped sentence must not stall (or leak) the
	 * rest of the message, and the message still reaches completion / fires
	 * `OnNarrationFinished` once every sentence is accounted for.
	 */
	void SkipSentence(const FTmpChatAudioEventType& Row);

	/**
	 * Set playback volume for all message streams (clamped 0.0 to 1.0).
	 * Applies immediately to in-flight audio components and to every stream
	 * spawned afterwards.
	 */
	void SetVolume(float InVolume);

	/** Stop all in-flight playback and drop all streams, but keep world context so the next row can spawn fresh audio.
	 *  Stopped messages are superseded: late rows for them (e.g. a blob download completing afterwards) are dropped, so a stopped message never resumes.
	 *  @param bFinalizeCaptions  When true (session leave/switch/shutdown teardown), broadcast OnNarrationFinished for each
	 *                            stopped message so subtitle UI closes — otherwise a caption stays on screen after the audio
	 *                            is killed. Mute passes false to keep the caption visible while silenced. */
	void StopAll(bool bFinalizeCaptions = false);

	/** Stop all playback, drop all streams, release world context. Safe to call repeatedly. */
	void Shutdown();

	/** Broadcast when a message's narration ends: natural finish or interruption by a newer message (not StopAll/mute). */
	FTurboTwinNarrationFinished OnNarrationFinished;

protected:
	UFUNCTION()
	void HandleAudioFinished();

private:
	struct FMessageStream
	{
		TMap<uint32, TArray<uint8>> Pending;
		uint32 NextToPlay = 0;
		bool   bFinalSeen = false;
		uint32 TotalSentences = 0;
	};

	void FeedReady(int64 MessageId, FMessageStream& Stream);
	USoundWaveProcedural* MakeWave(int32 SampleRate);

	/**
	 * Tear down one message's stream (stop + drop its audio component, wave, and
	 * buffer) and broadcast `OnNarrationFinished`. Shared by the natural
	 * audio-finished sweep and the "nothing left to play" completion path in
	 * `FeedReady` (e.g. when every sentence failed to download).
	 */
	void FinalizeMessage(int64 MessageId);

	/**
	 * Lazily create the procedural wave + 2D audio component for a message.
	 * Enforces one-narration-at-a-time: a newer message interrupts older
	 * streams; rows for superseded (older) messages are rejected.
	 * @return false when there is no world context or the message is
	 *         superseded by a newer one (row is dropped).
	 */
	bool EnsureStream(int64 MessageId, uint32 SampleRate);

	/** Stop and finalize every in-flight message except KeepMessageId. Each interrupted message fires OnNarrationFinished. */
	void InterruptOlderMessages(int64 KeepMessageId);

	UPROPERTY()
	TMap<int64, USoundWaveProcedural*> WavesByMessage;

	UPROPERTY()
	TMap<int64, UAudioComponent*> AudioByMessage;

	TMap<int64, FMessageStream> Streams;

	/** Messages whose `OnAudioFinished` we've already bound — prevents duplicates. */
	TSet<int64> FinishDelegateBound;

	/** Volume multiplier applied to every message's audio component (0.0 to 1.0). */
	float Volume = 1.0f;

	/** Highest message_id seen so far (ids are auto-increment, so higher = newer).
	 *  Rows below it belong to an interrupted message and are dropped. StopAll
	 *  bumps it past the active message so late blob downloads for stopped
	 *  messages stay dropped too. */
	int64 ActiveMessageId = -1;

	TWeakObjectPtr<UWorld> BoundWorld = nullptr;
};
