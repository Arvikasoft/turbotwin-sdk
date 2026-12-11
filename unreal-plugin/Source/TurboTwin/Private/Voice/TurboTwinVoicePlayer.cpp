// Copyright 2026 Arvikasoft.

#include "Voice/TurboTwinVoicePlayer.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"

void UTurboTwinVoicePlayer::SetWorldContext(UWorld* InWorld)
{
	BoundWorld = InWorld;
}

void UTurboTwinVoicePlayer::SetVolume(float InVolume)
{
	Volume = FMath::Clamp(InVolume, 0.0f, 1.0f);
	for (auto& Kvp : AudioByMessage)
	{
		if (IsValid(Kvp.Value))
		{
			Kvp.Value->SetVolumeMultiplier(Volume);
		}
	}
}

void UTurboTwinVoicePlayer::StopAll(bool bFinalizeCaptions)
{
	// Collect the message ids first — after Empty() there's nothing to notify,
	// and OnNarrationFinished listeners must not see the maps mutate mid-iteration.
	TArray<int64> StoppedIds;
	AudioByMessage.GetKeys(StoppedIds);
	for (const auto& Kvp : Streams)
	{
		StoppedIds.AddUnique(Kvp.Key);
	}

	for (auto& Kvp : AudioByMessage)
	{
		if (IsValid(Kvp.Value))
		{
			Kvp.Value->OnAudioFinished.RemoveAll(this);
			Kvp.Value->Stop();
		}
	}
	AudioByMessage.Empty();
	WavesByMessage.Empty();
	Streams.Empty();
	FinishDelegateBound.Empty();

	// Teardown (session leave/switch/shutdown) must tell the subtitle UI each
	// message's narration ended — StopAll otherwise skips the OnNarrationFinished
	// that FinalizeMessage broadcasts, leaving a caption stuck on screen (it can
	// even overlap the next session's caption). Mute passes false to keep the
	// caption visible while silenced.
	if (bFinalizeCaptions)
	{
		for (int64 Id : StoppedIds)
		{
			OnNarrationFinished.Broadcast(Id);
		}
	}

	// Supersede everything stopped, including the currently-active message: a late
	// row for it (e.g. a blob download completing after a session leave or mute)
	// would pass the `Mid < ActiveMessageId` gate and resurrect the stream. A
	// stopped message never resumes; the next real message has a higher id anyway.
	if (ActiveMessageId >= 0)
	{
		ActiveMessageId++;
	}
}

void UTurboTwinVoicePlayer::Shutdown()
{
	StopAll(/*bFinalizeCaptions=*/true);
	BoundWorld = nullptr;
}

USoundWaveProcedural* UTurboTwinVoicePlayer::MakeWave(int32 SampleRate)
{
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(SampleRate);
	Wave->NumChannels = 1;
	Wave->SoundGroup = SOUNDGROUP_Voice;
	Wave->bLooping = false;
	return Wave;
}

bool UTurboTwinVoicePlayer::EnsureStream(int64 Mid, uint32 SampleRate)
{
	// One narration at a time. message_id is auto-increment on the mp module's
	// chat_message table, so a higher id means a newer message: it interrupts
	// anything still playing, and rows for older ids (e.g. a slow blob download
	// completing after the interrupt) are dropped instead of resurrecting the
	// superseded stream.
	if (Mid < ActiveMessageId)
	{
		UE_LOG(LogTemp, Log,
			TEXT("[VoicePlayer] Dropping row for superseded msg %lld (active msg %lld)"),
			Mid, ActiveMessageId);
		return false;
	}
	if (Mid > ActiveMessageId)
	{
		InterruptOlderMessages(Mid);
		ActiveMessageId = Mid;
	}

	if (WavesByMessage.Contains(Mid))
	{
		return true;
	}

	UWorld* World = BoundWorld.Get();
	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("[VoicePlayer] No world context — dropping msg %lld"), Mid);
		return false;
	}

	USoundWaveProcedural* Wave = MakeWave(static_cast<int32>(SampleRate));
	WavesByMessage.Add(Mid, Wave);

	UAudioComponent* Ac = UGameplayStatics::SpawnSound2D(
		World, Wave, /*VolumeMultiplier=*/Volume, /*PitchMultiplier=*/1.0f,
		/*StartTime=*/0.0f, /*ConcurrencySettings=*/nullptr,
		/*bPersistAcrossLevelTransition=*/false, /*bAutoDestroy=*/false);
	if (!Ac)
	{
		UE_LOG(LogTemp, Warning, TEXT("[VoicePlayer] SpawnSound2D returned null for msg %lld"), Mid);
		WavesByMessage.Remove(Mid);
		return false;
	}
	Ac->bAllowSpatialization = false;
	Ac->bIsUISound = true;
	AudioByMessage.Add(Mid, Ac);
	UE_LOG(LogTemp, Log,
		TEXT("[VoicePlayer] Spawned audio component for msg %lld (sampleRate=%u)"),
		Mid, SampleRate);
	return true;
}

void UTurboTwinVoicePlayer::PlayAudioRow(const FTmpChatAudioEventType& Row)
{
	UE_LOG(LogTemp, Log,
		TEXT("[VoicePlayer] Row session=%llu msg=%llu idx=%u total=%u bytes=%d final=%d"),
		Row.SessionId, Row.MessageId, Row.SentenceIndex, Row.TotalSentences,
		Row.AudioBytes.Num(), Row.IsFinal ? 1 : 0);

	const int64 Mid = static_cast<int64>(Row.MessageId);
	if (!EnsureStream(Mid, Row.SampleRate))
	{
		return;
	}

	FMessageStream& S = Streams.FindOrAdd(Mid);
	if (Row.IsFinal)
	{
		S.bFinalSeen = true;
		S.TotalSentences = Row.TotalSentences;
	}
	else
	{
		S.Pending.Add(Row.SentenceIndex, Row.AudioBytes);
	}

	FeedReady(Mid, S);
}

void UTurboTwinVoicePlayer::EnqueueSentence(const FTmpChatAudioEventType& Row, const TArray<uint8>& Bytes)
{
	UE_LOG(LogTemp, Log,
		TEXT("[VoicePlayer] Blob sentence session=%llu msg=%llu idx=%u bytes=%d"),
		Row.SessionId, Row.MessageId, Row.SentenceIndex, Bytes.Num());

	const int64 Mid = static_cast<int64>(Row.MessageId);
	if (!EnsureStream(Mid, Row.SampleRate))
	{
		return;
	}

	FMessageStream& S = Streams.FindOrAdd(Mid);
	S.Pending.Add(Row.SentenceIndex, Bytes);
	FeedReady(Mid, S);
}

void UTurboTwinVoicePlayer::SkipSentence(const FTmpChatAudioEventType& Row)
{
	UE_LOG(LogTemp, Warning,
		TEXT("[VoicePlayer] Skipping failed sentence session=%llu msg=%llu idx=%u"),
		Row.SessionId, Row.MessageId, Row.SentenceIndex);

	const int64 Mid = static_cast<int64>(Row.MessageId);
	// Ensure the stream exists even if this failure lands before the final
	// marker (or before any successful sentence) created it — otherwise the gap
	// would be dropped and the message could still stall.
	if (!EnsureStream(Mid, Row.SampleRate))
	{
		return;
	}

	// Empty payload = silence: FeedReady advances NextToPlay past it without
	// queuing audio, so downstream sentences and completion are unblocked.
	FMessageStream& S = Streams.FindOrAdd(Mid);
	S.Pending.Add(Row.SentenceIndex, TArray<uint8>());
	FeedReady(Mid, S);
}

void UTurboTwinVoicePlayer::FeedReady(int64 MessageId, FMessageStream& S)
{
	USoundWaveProcedural* Wave = WavesByMessage.FindRef(MessageId);
	UAudioComponent*      Ac   = AudioByMessage.FindRef(MessageId);
	if (!Wave || !Ac) return;

	while (TArray<uint8>* Bytes = S.Pending.Find(S.NextToPlay))
	{
		const int32 NumBytes = Bytes->Num();
		if (NumBytes > 0)
		{
			// QueueAudio's second arg is BYTE count (not sample count); the
			// engine asserts `BufferSize % sizeof(int16) == 0` which only makes
			// sense in bytes. Samples = bytes / 2 for 16-bit mono PCM — logged
			// for reference only.
			const int32 NumSamples = NumBytes / 2;
			Wave->QueueAudio(Bytes->GetData(), NumBytes);
			UE_LOG(LogTemp, Log,
				TEXT("[VoicePlayer] Queued msg=%lld sentence=%u bytes=%d samples=%d"),
				MessageId, S.NextToPlay, NumBytes, NumSamples);

			if (!Ac->IsPlaying())
			{
				Ac->Play();
				UE_LOG(LogTemp, Log, TEXT("[VoicePlayer] Started playback for msg %lld"), MessageId);
			}
		}
		else
		{
			// Empty payload = a failed/skipped sentence (see SkipSentence). Don't
			// queue silence; just advance so the gap doesn't stall the buffer.
			UE_LOG(LogTemp, Verbose,
				TEXT("[VoicePlayer] Skipped silent sentence msg=%lld sentence=%u"),
				MessageId, S.NextToPlay);
		}

		S.Pending.Remove(S.NextToPlay);
		S.NextToPlay++;
	}

	if (S.bFinalSeen && S.NextToPlay >= S.TotalSentences && S.Pending.IsEmpty())
	{
		if (Ac->IsPlaying())
		{
			// Audio is still draining: let the component's natural finish sweep it.
			if (!FinishDelegateBound.Contains(MessageId))
			{
				Ac->OnAudioFinished.AddDynamic(this, &UTurboTwinVoicePlayer::HandleAudioFinished);
				FinishDelegateBound.Add(MessageId);
			}
		}
		else
		{
			// Nothing is (or ever will be) playing — e.g. every sentence failed to
			// download, or the audio already drained before the final marker closed
			// the gate. OnAudioFinished won't fire, so finalize directly to release
			// the stream and still signal OnNarrationFinished. NOTE: this removes
			// the stream `S` from the map, so it must be the last use of `S` here.
			FinalizeMessage(MessageId);
		}
	}
}

void UTurboTwinVoicePlayer::InterruptOlderMessages(int64 KeepMessageId)
{
	TArray<int64> ToStop;
	for (const auto& Kvp : AudioByMessage)
	{
		if (Kvp.Key != KeepMessageId)
		{
			ToStop.Add(Kvp.Key);
		}
	}
	// Cover streams whose audio component failed to spawn (bookkeeping only).
	for (const auto& Kvp : Streams)
	{
		if (Kvp.Key != KeepMessageId)
		{
			ToStop.AddUnique(Kvp.Key);
		}
	}

	for (int64 Mid : ToStop)
	{
		UE_LOG(LogTemp, Log,
			TEXT("[VoicePlayer] Interrupting msg %lld (superseded by msg %lld)"),
			Mid, KeepMessageId);
		// FinalizeMessage stops the audio and broadcasts OnNarrationFinished, so
		// listeners (e.g. caption UI) close out the interrupted message normally.
		FinalizeMessage(Mid);
	}
}

void UTurboTwinVoicePlayer::HandleAudioFinished()
{
	UE_LOG(LogTemp, Log, TEXT("[VoicePlayer] HandleAudioFinished — sweeping drained streams"));

	TArray<int64> Finished;
	for (const auto& Kvp : AudioByMessage)
	{
		if (!IsValid(Kvp.Value) || Kvp.Value->IsPlaying()) continue;
		const FMessageStream* S = Streams.Find(Kvp.Key);
		if (S && S->bFinalSeen && S->Pending.IsEmpty())
		{
			Finished.Add(Kvp.Key);
		}
	}

	for (int64 Mid : Finished)
	{
		FinalizeMessage(Mid);
	}
}

void UTurboTwinVoicePlayer::FinalizeMessage(int64 MessageId)
{
	if (UAudioComponent* Ac = AudioByMessage.FindRef(MessageId))
	{
		Ac->OnAudioFinished.RemoveAll(this);
		Ac->Stop();
	}
	AudioByMessage.Remove(MessageId);
	WavesByMessage.Remove(MessageId);
	Streams.Remove(MessageId);
	FinishDelegateBound.Remove(MessageId);

	// Notify listeners (e.g. the subtitle UI) that this message's narration has ended.
	OnNarrationFinished.Broadcast(MessageId);
}
