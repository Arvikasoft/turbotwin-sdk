// Copyright 2026 Arvikasoft.

#include "System/AssetDownloadSubsystem.h"

#include "Containers/Ticker.h"
#include "Dom/JsonObject.h"
#include "Helpers/STDBHelperUtilities.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "STDBConnectionManager.h"
#include "Engine/Engine.h"

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinAssetDownload, Log, All);

void UTurboTwinAssetDownloadSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USTDBConnectionManager* ConnManager = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr)
	{
		ConnManager->OnAssetModuleConnected.AddDynamic(this, &UTurboTwinAssetDownloadSubsystem::HandleAssetConnectionReady);
	}
	UE_LOG(LogTurboTwinAssetDownload, Log, TEXT("UTurboTwinAssetDownloadSubsystem initialized."));
}

void UTurboTwinAssetDownloadSubsystem::Deinitialize()
{
	if (USTDBConnectionManager* ConnManager = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr)
	{
		ConnManager->OnAssetModuleConnected.RemoveDynamic(this, &UTurboTwinAssetDownloadSubsystem::HandleAssetConnectionReady);
	}

	// Drain any in-flight waiters so dangling callbacks don't fire after the
	// GameInstance tears down. The HTTP completion lambdas already capture a
	// TWeakObjectPtr to this and no-op once we're gone.
	const TArray<uint8> Empty;
	for (TPair<FString, FInFlightDownload>& Pair : InFlight)
	{
		for (FOnAssetBytesReady& Waiter : Pair.Value.Waiters)
		{
			Waiter.ExecuteIfBound(false, Empty);
		}
	}
	InFlight.Empty();
	Cache.Empty();
	FailedUrls.Empty();
	// Drop presign waiters: their weak Owner makes any late procedure reply a no-op.
	PresignWaiters.Empty();

	Super::Deinitialize();
}

void UTurboTwinBytesPresignWaiter::OnComplete(const FTTaProcedureEventContext& /*Context*/, const FString& Result, bool bSuccess)
{
	if (UTurboTwinAssetDownloadSubsystem* S = Owner.Get())
	{
		S->HandlePresignResult(BlobPath, Result, bSuccess);
	}
}

void UTurboTwinAssetDownloadSubsystem::SetAuthHeaderProvider(FAssetAuthHeaderProvider Provider)
{
	AuthHeaderProvider = MoveTemp(Provider);
}

void UTurboTwinAssetDownloadSubsystem::RequestBytes(const FString& Url, FOnAssetBytesReady Callback)
{
	if (Url.IsEmpty())
	{
		const TArray<uint8> Empty;
		Callback.ExecuteIfBound(false, Empty);
		return;
	}

	// Fast path: already cached.
	if (const TArray<uint8>* Cached = Cache.Find(Url))
	{
		Callback.ExecuteIfBound(true, *Cached);
		return;
	}

	// Dedup: piggyback on an existing in-flight request for the same URL.
	if (FInFlightDownload* Existing = InFlight.Find(Url))
	{
		Existing->Waiters.Add(MoveTemp(Callback));
		return;
	}

	// Fresh request. Clear any prior Failed mark so an explicit re-request retries.
	FailedUrls.Remove(Url);
	FInFlightDownload& Slot = InFlight.Add(Url);
	Slot.Waiters.Add(MoveTemp(Callback));
	Slot.StartTimeSeconds = FPlatformTime::Seconds();

	UE_LOG(LogTurboTwinAssetDownload, Verbose, TEXT("RequestBytes: starting download of %s"), *Url);
	StartRequest(Url);
}

void UTurboTwinAssetDownloadSubsystem::StartRequest(const FString& Url)
{
	FInFlightDownload* Slot = InFlight.Find(Url);
	if (!Slot)
	{
		return; // resolved / drained between scheduling and firing
	}
	Slot->Attempts++;

	// Blob columns store bare storage paths under the presign-at-fetch model
	// (the embedded account SAS is retired), so a
	// scheme-less "URL" is a blob path that must be presigned before it can be
	// fetched — GETting it raw makes libcurl parse the first segment as a
	// hostname ("Could not resolve host: thumbnails"). Presign per
	// attempt: the SAS is short-lived and a retry may outlive it.
	if (!Url.StartsWith(TEXT("http://")) && !Url.StartsWith(TEXT("https://")))
	{
		StartPresign(Url);
		return;
	}

	DispatchHttpGet(Url, Url);
}

void UTurboTwinAssetDownloadSubsystem::DispatchHttpGet(const FString& Key, const FString& FetchUrl)
{
	FHttpModule& Http = FHttpModule::Get();
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = Http.CreateRequest();
	Req->SetVerb(TEXT("GET"));
	Req->SetURL(FetchUrl);
	Req->SetTimeout(HttpTimeoutSeconds);

	// Single auth-header attach point (unbound for blob paths — auth is the presign).
	if (AuthHeaderProvider.IsBound())
	{
		const TMap<FString, FString> Headers = AuthHeaderProvider.Execute(FetchUrl);
		for (const TPair<FString, FString>& Header : Headers)
		{
			Req->SetHeader(Header.Key, Header.Value);
		}
	}

	TWeakObjectPtr<UTurboTwinAssetDownloadSubsystem> Self(this);
	const FString KeyCopy = Key;

	Req->OnProcessRequestComplete().BindLambda(
		[Self, KeyCopy](FHttpRequestPtr, FHttpResponsePtr Response, bool bSucceeded)
		{
			if (!Self.IsValid())
			{
				return; // subsystem torn down; nothing to resolve
			}

			const bool bConnectedOk = bSucceeded && Response.IsValid();
			const int32 Code = Response.IsValid() ? Response->GetResponseCode() : 0;
			static const TArray<uint8> EmptyBytes;
			const TArray<uint8>& Bytes = Response.IsValid() ? Response->GetContent() : EmptyBytes;
			const FString ConnError = bConnectedOk ? FString() : TEXT("HTTP request failed (no/invalid response)");

			Self.Get()->HandleResponse(KeyCopy, bConnectedOk, Bytes, Code, ConnError);
		});

	Req->ProcessRequest();
}

void UTurboTwinAssetDownloadSubsystem::StartPresign(const FString& BlobPath)
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Procedures)
	{
		// Route through the normal retry/fail machinery: the asset connection can
		// lag the first thumbnail requests at session start, and a later attempt
		// may find it live.
		static const TArray<uint8> Empty;
		HandleResponse(BlobPath, false, Empty, 0, TEXT("no asset-module connection to mint a blob presign"));
		return;
	}

	UTurboTwinBytesPresignWaiter* Waiter = NewObject<UTurboTwinBytesPresignWaiter>(this);
	Waiter->BlobPath = BlobPath;
	Waiter->Owner = this;
	PresignWaiters.Add(BlobPath, Waiter);

	FTTaOnGetBlobDownloadUrlComplete Callback;
	Callback.BindDynamic(Waiter, &UTurboTwinBytesPresignWaiter::OnComplete);

	UE_LOG(LogTurboTwinAssetDownload, Verbose, TEXT("RequestBytes: minting read presign for blob path %s"), *BlobPath);
	Conn->Procedures->GetBlobDownloadUrl(BlobPath, Callback);
}

void UTurboTwinAssetDownloadSubsystem::HandleAssetConnectionReady(UTTaDbConnection* /*Connection*/, FSpacetimeDBIdentity /*Identity*/)
{
	// Same hole as UTurboTwinAssetMountSubsystem::HandleAssetConnectionReady: the
	// SDK discards a closed socket's pending procedure callbacks without calling
	// them, so a presign still waiting here never replies and its URL would stay
	// in flight (every later request piggybacking on it) for the session. Re-send
	// on the new connection; the old waiter is silenced against a stray reply.
	TMap<FString, TObjectPtr<UTurboTwinBytesPresignWaiter>> Lost = MoveTemp(PresignWaiters);
	for (const TPair<FString, TObjectPtr<UTurboTwinBytesPresignWaiter>>& Pair : Lost)
	{
		if (Pair.Value)
		{
			Pair.Value->Owner.Reset();
		}
		if (InFlight.Contains(Pair.Key))
		{
			UE_LOG(LogTurboTwinAssetDownload, Warning,
				TEXT("RequestBytes: presign reply for %s lost to an asset-module disconnect — re-sending."), *Pair.Key);
			StartPresign(Pair.Key);
		}
	}
}

void UTurboTwinAssetDownloadSubsystem::HandlePresignResult(const FString& BlobPath, const FString& Result, bool bSuccess)
{
	PresignWaiters.Remove(BlobPath);

	if (!InFlight.Contains(BlobPath))
	{
		return; // drained (Deinitialize) between call and reply
	}

	static const TArray<uint8> Empty;
	if (!bSuccess)
	{
		HandleResponse(BlobPath, false, Empty, 0, TEXT("get_blob_download_url call failed (no reply)"));
		return;
	}

	// Unwrap the module's {success, data:{url}} envelope — same shape the asset
	// mount path, bevy's presign::parse_envelope, and the launcher decode. The
	// envelope is NOT the URL.
	FString Url;
	FString EnvelopeError;
	TSharedPtr<FJsonObject> JsonObj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Result);
	if (FJsonSerializer::Deserialize(Reader, JsonObj) && JsonObj.IsValid())
	{
		bool bEnvelopeOk = false;
		if (JsonObj->TryGetBoolField(TEXT("success"), bEnvelopeOk) && bEnvelopeOk)
		{
			const TSharedPtr<FJsonObject>* Data = nullptr;
			if (JsonObj->TryGetObjectField(TEXT("data"), Data) && Data && Data->IsValid())
			{
				(*Data)->TryGetStringField(TEXT("url"), Url);
			}
		}
		else
		{
			JsonObj->TryGetStringField(TEXT("error"), EnvelopeError);
		}
	}

	if (Url.IsEmpty())
	{
		HandleResponse(BlobPath, false, Empty, 0, FString::Printf(
			TEXT("get_blob_download_url returned no URL%s%s"),
			EnvelopeError.IsEmpty() ? TEXT("") : TEXT(": "), *EnvelopeError));
		return;
	}

	DispatchHttpGet(BlobPath, Url);
}

void UTurboTwinAssetDownloadSubsystem::HandleResponse(const FString& Url, bool bConnectedOk, const TArray<uint8>& Bytes, int32 ResponseCode, const FString& ConnError)
{
	FInFlightDownload* Slot = InFlight.Find(Url);
	if (!Slot)
	{
		return; // already resolved (e.g. via Deinitialize drain)
	}

	const bool bHttpOk = bConnectedOk && ResponseCode >= 200 && ResponseCode < 300;
	if (bHttpOk)
	{
		UE_LOG(LogTurboTwinAssetDownload, Verbose, TEXT("RequestBytes: %s -> %d bytes (HTTP %d)"), *Url, Bytes.Num(), ResponseCode);
		ResolveInFlight(Url, true, Bytes);
		return;
	}

	const FString Reason = bConnectedOk
		? FString::Printf(TEXT("HTTP %d"), ResponseCode)
		: (ConnError.IsEmpty() ? TEXT("connection failed") : ConnError);

	// Retry with backoff while attempts remain.
	if (Slot->Attempts < MaxAttempts)
	{
		UE_LOG(LogTurboTwinAssetDownload, Warning, TEXT("RequestBytes: %s attempt %d/%d failed (%s) — retrying"),
			*Url, Slot->Attempts, MaxAttempts, *Reason);
		ScheduleRetry(Url);
		return;
	}

	UE_LOG(LogTurboTwinAssetDownload, Warning, TEXT("RequestBytes: %s failed after %d attempts (%s)"),
		*Url, Slot->Attempts, *Reason);
	const TArray<uint8> Empty;
	ResolveInFlight(Url, false, Empty);
}

void UTurboTwinAssetDownloadSubsystem::ScheduleRetry(const FString& Url)
{
	const FInFlightDownload* Slot = InFlight.Find(Url);
	if (!Slot)
	{
		return;
	}

	// Exponential backoff: Base * 2^(attempts-1). attempts is 1-based here.
	const float Delay = BaseRetryDelaySeconds * FMath::Pow(2.0f, static_cast<float>(Slot->Attempts - 1));

	TWeakObjectPtr<UTurboTwinAssetDownloadSubsystem> Self(this);
	const FString UrlCopy = Url;

	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
		[Self, UrlCopy](float) -> bool
		{
			if (Self.IsValid())
			{
				UTurboTwinAssetDownloadSubsystem* SelfPtr = Self.Get();
				// Only retry if still wanted (not drained/resolved meanwhile).
				if (SelfPtr->InFlight.Contains(UrlCopy))
				{
					SelfPtr->StartRequest(UrlCopy);
				}
			}
			return false; // one-shot
		}), Delay);
}

void UTurboTwinAssetDownloadSubsystem::ResolveInFlight(const FString& Url, bool bSuccess, const TArray<uint8>& Bytes)
{
	FInFlightDownload Resolved;
	if (!InFlight.RemoveAndCopyValue(Url, Resolved))
	{
		return;
	}

	// Report total wall-clock for the download (from the fresh request, so any
	// retries are included). Covers every asset that flows through this transport:
	// TTS audio, 3D model paks, thumbnails, etc.
	const double ElapsedMs = (FPlatformTime::Seconds() - Resolved.StartTimeSeconds) * 1000.0;
	if (bSuccess)
	{
		UE_LOG(LogTurboTwinAssetDownload, Log,
			TEXT("Asset download complete: %d bytes in %.0f ms (%d attempt(s)) — %s"),
			Bytes.Num(), ElapsedMs, Resolved.Attempts, *Url);
	}
	else
	{
		UE_LOG(LogTurboTwinAssetDownload, Log,
			TEXT("Asset download failed after %.0f ms (%d attempt(s)) — %s"),
			ElapsedMs, Resolved.Attempts, *Url);
	}

	if (bSuccess)
	{
		FailedUrls.Remove(Url);
		const TArray<uint8>& Stored = Cache.Add(Url, Bytes);
		for (FOnAssetBytesReady& Waiter : Resolved.Waiters)
		{
			Waiter.ExecuteIfBound(true, Stored);
		}
	}
	else
	{
		FailedUrls.Add(Url);
		const TArray<uint8> Empty;
		for (FOnAssetBytesReady& Waiter : Resolved.Waiters)
		{
			Waiter.ExecuteIfBound(false, Empty);
		}
	}
}

EAssetDownloadState UTurboTwinAssetDownloadSubsystem::GetState(const FString& Url) const
{
	if (Cache.Contains(Url))
	{
		return EAssetDownloadState::Ready;
	}
	if (InFlight.Contains(Url))
	{
		return EAssetDownloadState::Downloading;
	}
	if (FailedUrls.Contains(Url))
	{
		return EAssetDownloadState::Failed;
	}
	return EAssetDownloadState::NotRequested;
}

bool UTurboTwinAssetDownloadSubsystem::GetCachedBytes(const FString& Url, TArray<uint8>& OutBytes) const
{
	if (const TArray<uint8>* Cached = Cache.Find(Url))
	{
		OutBytes = *Cached;
		return true;
	}
	return false;
}
