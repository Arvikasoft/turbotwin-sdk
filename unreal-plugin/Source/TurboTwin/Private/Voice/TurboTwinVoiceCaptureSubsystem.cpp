// Copyright 2026 Arvikasoft.

#include "Voice/TurboTwinVoiceCaptureSubsystem.h"

#include "AudioCapture.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HttpModule.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TimerManager.h"

#include "ProjectSettings/TurboTwinSettings.h"
#include "STDBMultiplayerSubsystem.h"
#include "ModuleBindings/Tables/TmpMySessionParticipantsTable.g.h"
#include "ModuleBindings/Tables/TmpPresenceStateTable.g.h"
#include "Voice/TurboTwinVoicePcm.h"

namespace
{
	const TCHAR* PcmMimeType = TEXT("audio/pcm;rate=16000");
	/** Upload plus the reducer round trip; a stuck leg must not wedge the button. */
	constexpr float SubmitTimeoutSeconds = 30.0f;

	TAutoConsoleVariable<int32> CVarSaveClips(
		TEXT("TurboTwin.Voice.SaveClips"),
		0,
		TEXT("1: also write every push-to-talk utterance to Saved/TurboTwin/VoiceClips/ as <time>.pcm ")
		TEXT("(16 kHz mono PCM16 little-endian, the exact bytes uploaded) and <time>.wav. For checking the ")
		TEXT("format and transcription offline; works even when the upload fails."));

	/** Write the clip pair when TurboTwin.Voice.SaveClips is on. */
	void SaveClipIfEnabled(const TArray<uint8>& Pcm)
	{
		if (CVarSaveClips.GetValueOnGameThread() == 0 || Pcm.Num() == 0)
		{
			return;
		}
		const FString Base = FPaths::ProjectSavedDir() / TEXT("TurboTwin/VoiceClips") / FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S"));
		const bool bOk = FFileHelper::SaveArrayToFile(Pcm, *(Base + TEXT(".pcm")))
			&& FFileHelper::SaveArrayToFile(TurboTwinVoice::WrapWav(Pcm), *(Base + TEXT(".wav")));
		UE_LOG(LogTemp, Log, TEXT("[VoiceCapture] %s clip %s.pcm/.wav (%d bytes, 16 kHz mono PCM16)"),
			bOk ? TEXT("Saved") : TEXT("Could not save"), *FPaths::ConvertRelativePathToFull(Base), Pcm.Num());
	}
}

void UTurboTwinVoiceCaptureSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UGameInstance* GI = GetGameInstance();
	MpSub = GI ? GI->GetSubsystem<USTDBMultiplayerSubsystem>() : nullptr;
}

void UTurboTwinVoiceCaptureSubsystem::Deinitialize()
{
	if (AudioCapture)
	{
		// The stream stays open between push-to-talk presses, and the engine's
		// WASAPI stream asserts on a stop while it is open but not capturing.
		if (AudioCapture->IsCapturingAudio())
		{
			AudioCapture->StopCapturingAudio();
		}
		AudioCapture->RemoveGeneratorDelegate(GeneratorHandle);
		AudioCapture = nullptr;
	}
	if (UTmpDbConnection* Conn = SubmitConnection.Get(); Conn && Conn->Reducers)
	{
		Conn->Reducers->OnSubmitVoiceMessage.RemoveDynamic(this, &UTurboTwinVoiceCaptureSubsystem::HandleVoiceMessageSubmitted);
	}
	MpSub = nullptr;
	Super::Deinitialize();
}

bool UTurboTwinVoiceCaptureSubsystem::IsVoiceInputEnabled()
{
	const UTurboTwinSettings* Settings = GetDefault<UTurboTwinSettings>();
	return Settings && Settings->bVoiceInputEnabled;
}

bool UTurboTwinVoiceCaptureSubsystem::CanTalkToAgent() const
{
	if (!IsVoiceInputEnabled() || !MpSub || MpSub->GetPresenceId() == 0)
	{
		return false;
	}
	const uint64 ChatSessionId = static_cast<uint64>(MpSub->GetChatSessionId());
	const UTmpDbConnection* Conn = MpSub->GetMpConnection();
	if (ChatSessionId == 0 || !Conn || !Conn->Db || !Conn->Db->MySessionParticipants || !Conn->Db->PresenceState)
	{
		return false;
	}
	// my_session_participants lists every participant of the rooms we are in, so an agent
	// shows up here as soon as it joins ours. Agents keep no active_session_id across a
	// reconnect, so "connected" is the only presence filter that holds for them.
	for (const FTmpSessionParticipantType& Participant : Conn->Db->MySessionParticipants->Iter())
	{
		if (Participant.SessionId != ChatSessionId || Participant.PresenceId == 0)
		{
			continue;
		}
		const FTmpPresenceStateType Presence = Conn->Db->PresenceState->PresenceId->Find(Participant.PresenceId);
		if (Presence.ActorType == ETmpActorTypeType::Agent && Presence.IsConnected)
		{
			return true;
		}
	}
	return false;
}

float UTurboTwinVoiceCaptureSubsystem::GetCaptureSeconds() const
{
	return bCapturing ? static_cast<float>(FPlatformTime::Seconds() - CaptureStartTime) : 0.0f;
}

bool UTurboTwinVoiceCaptureSubsystem::EnsureMicrophone()
{
	if (AudioCapture)
	{
		return true;
	}
	UAudioCapture* Capture = NewObject<UAudioCapture>(this);
	if (!Capture->OpenDefaultAudioStream())
	{
		return false;
	}
	DeviceRate = Capture->GetSampleRate();
	DeviceChannels = Capture->GetNumChannels();
	if (DeviceRate <= 0 || DeviceChannels <= 0)
	{
		return false;
	}
	MaxCapturedSamples = FMath::CeilToInt(MaxCaptureSeconds * DeviceRate) * DeviceChannels;
	// Runs on the capture thread. Stops growing at the cap even if the cap timer is late.
	GeneratorHandle = Capture->AddGeneratorDelegate([this](const float* Audio, int32 NumSamples)
	{
		FScopeLock Lock(&BufferLock);
		const int32 Room = MaxCapturedSamples - Captured.Num();
		if (Room > 0)
		{
			Captured.Append(Audio, FMath::Min(NumSamples, Room));
		}
	});
	AudioCapture = Capture;
	return true;
}

bool UTurboTwinVoiceCaptureSubsystem::StartCapture()
{
	if (bCapturing)
	{
		return true;
	}
	if (!IsVoiceInputEnabled())
	{
		Fail(TEXT("voice input is off (TurboTwin settings, Voice Input)"));
		return false;
	}
	if (bSubmitting)
	{
		Fail(TEXT("the previous voice message is still uploading"));
		return false;
	}
	if (!CanTalkToAgent())
	{
		Fail(TEXT("no agent in this chat room"));
		return false;
	}
	if (!EnsureMicrophone())
	{
		Fail(TEXT("no microphone could be opened"));
		return false;
	}

	{
		FScopeLock Lock(&BufferLock);
		Captured.Reset();
	}
	CapturePresenceId = static_cast<uint64>(MpSub->GetPresenceId());
	CaptureSessionId = static_cast<uint64>(MpSub->GetChatSessionId());
	CaptureStartTime = FPlatformTime::Seconds();
	bCapturing = true;
	AudioCapture->StartCapturingAudio();

	if (UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr)
	{
		World->GetTimerManager().SetTimer(CapTimer,
			FTimerDelegate::CreateUObject(this, &UTurboTwinVoiceCaptureSubsystem::StopCaptureAndSubmit),
			MaxCaptureSeconds, false);
	}
	UE_LOG(LogTemp, Log, TEXT("[VoiceCapture] Recording (%d Hz, %d ch) for session %llu."), DeviceRate, DeviceChannels, CaptureSessionId);
	return true;
}

TArray<float> UTurboTwinVoiceCaptureSubsystem::StopDevice()
{
	bCapturing = false;
	if (UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr)
	{
		World->GetTimerManager().ClearTimer(CapTimer);
	}
	if (AudioCapture && AudioCapture->IsCapturingAudio())
	{
		AudioCapture->StopCapturingAudio();
	}
	FScopeLock Lock(&BufferLock);
	return MoveTemp(Captured);
}

void UTurboTwinVoiceCaptureSubsystem::CancelCapture()
{
	if (!bCapturing)
	{
		return;
	}
	StopDevice();
	OnCaptureStopped.Broadcast(false);
}

void UTurboTwinVoiceCaptureSubsystem::StopCaptureAndSubmit()
{
	if (!bCapturing)
	{
		return;
	}
	const TArray<float> Samples = StopDevice();
	const int32 Frames = Samples.Num() / DeviceChannels;
	const float Seconds = static_cast<float>(Frames) / DeviceRate;
	if (Seconds < MinCaptureSeconds)
	{
		OnCaptureStopped.Broadcast(false);
		return;
	}

	// Converts on the game thread: about 10 ms for 30 s of 48 kHz
	// stereo, once per recording, so a task is not worth it.
	PendingPcm = TurboTwinVoice::ToMonoPcm16(Samples.GetData(), Samples.Num(), DeviceChannels, DeviceRate);
	SaveClipIfEnabled(PendingPcm);

	UTmpDbConnection* Conn = MpSub ? MpSub->GetMpConnection() : nullptr;
	if (!Conn || !Conn->Procedures || !Conn->Reducers)
	{
		PendingPcm.Reset();
		OnCaptureStopped.Broadcast(false);
		Fail(TEXT("not connected to the multiplayer module"));
		return;
	}

	PendingDurationMs = FMath::Min(static_cast<uint32>(Seconds * 1000.0f), static_cast<uint32>(MaxCaptureSeconds * 1000.0f));
	bSubmitting = true;
	OnCaptureStopped.Broadcast(true);

	if (UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr)
	{
		World->GetTimerManager().SetTimer(SubmitTimeout,
			FTimerDelegate::CreateUObject(this, &UTurboTwinVoiceCaptureSubsystem::HandleSubmitTimeout),
			SubmitTimeoutSeconds, false);
	}

	if (SubmitConnection.Get() != Conn)
	{
		if (UTmpDbConnection* Old = SubmitConnection.Get(); Old && Old->Reducers)
		{
			Old->Reducers->OnSubmitVoiceMessage.RemoveDynamic(this, &UTurboTwinVoiceCaptureSubsystem::HandleVoiceMessageSubmitted);
		}
		Conn->Reducers->OnSubmitVoiceMessage.AddUniqueDynamic(this, &UTurboTwinVoiceCaptureSubsystem::HandleVoiceMessageSubmitted);
		SubmitConnection = Conn;
	}

	FTmpOnGetVoiceUploadUrlComplete Callback;
	Callback.BindDynamic(this, &UTurboTwinVoiceCaptureSubsystem::HandleUploadUrl);
	Conn->Procedures->GetVoiceUploadUrl(CapturePresenceId, CaptureSessionId, PcmMimeType, Callback);
}

void UTurboTwinVoiceCaptureSubsystem::HandleUploadUrl(const FTmpProcedureEventContext& /*Context*/, const FString& Result, bool bSuccess)
{
	if (!bSubmitting)
	{
		return; // timed out meanwhile
	}
	// Envelope: {"success":bool,"data":{"url":..,"blob_path":..,"expires_in":..},"error":..}
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Result);
	const TSharedPtr<FJsonObject>* Data = nullptr;
	if (!bSuccess || !FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()
		|| !Root->GetBoolField(TEXT("success")) || !Root->TryGetObjectField(TEXT("data"), Data) || !Data)
	{
		Fail(FString::Printf(TEXT("get_voice_upload_url failed: %s"), *Result));
		FinishSubmit();
		return;
	}
	PutClip((*Data)->GetStringField(TEXT("url")), (*Data)->GetStringField(TEXT("blob_path")));
}

void UTurboTwinVoiceCaptureSubsystem::PutClip(const FString& Url, const FString& BlobPath)
{
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetVerb(TEXT("PUT"));
	Req->SetURL(Url);
	Req->SetHeader(TEXT("x-ms-blob-type"), TEXT("BlockBlob"));
	Req->SetHeader(TEXT("Content-Type"), TEXT("application/octet-stream"));
	Req->SetContent(MoveTemp(PendingPcm));
	Req->SetTimeout(SubmitTimeoutSeconds);

	TWeakObjectPtr<UTurboTwinVoiceCaptureSubsystem> Self(this);
	Req->OnProcessRequestComplete().BindLambda([Self, BlobPath](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
	{
		UTurboTwinVoiceCaptureSubsystem* This = Self.Get();
		if (!This || !This->bSubmitting)
		{
			return;
		}
		const int32 Code = Response.IsValid() ? Response->GetResponseCode() : 0;
		UTmpDbConnection* Conn = This->SubmitConnection.Get();
		if (!bOk || Code < 200 || Code >= 300 || !Conn || !Conn->Reducers)
		{
			This->Fail(FString::Printf(TEXT("clip upload failed (HTTP %d)"), Code));
			This->FinishSubmit();
			return;
		}
		This->PendingBlobPath = BlobPath;
		Conn->Reducers->SubmitVoiceMessage(This->CapturePresenceId, This->CaptureSessionId, BlobPath, PcmMimeType,
			static_cast<uint32>(TurboTwinVoice::UploadSampleRate), This->PendingDurationMs);
	});
	Req->ProcessRequest();
}

void UTurboTwinVoiceCaptureSubsystem::HandleVoiceMessageSubmitted(const FTmpReducerEventContext& Context, uint64 /*PresenceId*/,
	uint64 /*SessionId*/, const FString& BlobPath, const FString& /*MimeType*/, uint32 /*SampleRate*/, uint32 /*DurationMs*/)
{
	if (!bSubmitting || BlobPath != PendingBlobPath)
	{
		return; // not our pending utterance
	}
	if (Context.Event.Status.IsFailed())
	{
		Fail(FString::Printf(TEXT("submit_voice_message refused: %s"), *Context.Event.Status.GetAsFailed()));
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[VoiceCapture] Voice message submitted (%u ms): %s"), PendingDurationMs, *BlobPath);
		OnVoiceSubmitted.Broadcast();
	}
	FinishSubmit();
}

void UTurboTwinVoiceCaptureSubsystem::HandleSubmitTimeout()
{
	if (bSubmitting)
	{
		Fail(TEXT("voice message timed out"));
		FinishSubmit();
	}
}

void UTurboTwinVoiceCaptureSubsystem::FinishSubmit()
{
	bSubmitting = false;
	PendingPcm.Reset();
	PendingBlobPath.Reset();
	if (UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr)
	{
		World->GetTimerManager().ClearTimer(SubmitTimeout);
	}
}

void UTurboTwinVoiceCaptureSubsystem::Fail(const FString& Reason)
{
	UE_LOG(LogTemp, Warning, TEXT("[VoiceCapture] %s"), *Reason);
	OnVoiceFailed.Broadcast(Reason);
}
