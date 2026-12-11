// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ModuleBindings/TTaSpacetimeDBClient.g.h" // FTTaProcedureEventContext (waiter delegate parameter)
#include "AssetDownloadSubsystem.generated.h"

class UTurboTwinAssetDownloadSubsystem;

/**
 * @brief Fired once when a RequestBytes call resolves (success or failure).
 *
 * @param bSuccess True when @p Bytes holds the fetched payload.
 * @param Bytes    The downloaded bytes on success; an empty array on failure.
 *                 Valid only for the duration of the callback — copy if retained.
 */
DECLARE_DELEGATE_TwoParams(FOnAssetBytesReady, bool /*bSuccess*/, const TArray<uint8>& /*Bytes*/);

/** HTTP header name -> value map. Aliased so the comma stays out of the delegate macro. */
using FAssetHttpHeaderMap = TMap<FString, FString>;

/**
 * @brief Provides extra HTTP headers (e.g. Authorization) for a given URL.
 *
 * The single, asset-type-agnostic place where auth is attached. Bound by a
 * consumer that needs authenticated transport (e.g. the future cooked-pak
 * download). Thumbnails leave it unbound: blob access is a per-blob read
 * presign minted on demand (see RequestBytes), so no header is required.
 *
 * @return Map of header name -> value applied verbatim to the request.
 */
DECLARE_DELEGATE_RetVal_OneParam(FAssetHttpHeaderMap, FAssetAuthHeaderProvider, const FString& /*Url*/);

/**
 * @brief Keeps one get_blob_download_url round-trip alive and correlated.
 *
 * The generated procedure callback is a dynamic delegate carrying only
 * (Context, Result, bSuccess) — no request correlation — so each presign call
 * binds its own waiter that remembers the blob path it was minted for. Held in
 * a UPROPERTY map on the subsystem for the duration of the round-trip (the
 * bound dynamic delegate is only a weak ref); the weak Owner makes a reply
 * that lands after teardown a no-op.
 */
UCLASS()
class UTurboTwinBytesPresignWaiter : public UObject
{
	GENERATED_BODY()

public:
	/** The scheme-less blob path this presign round-trip is for (the dedup key). */
	FString BlobPath;

	/** Owning subsystem; weak so a late reply after teardown no-ops. */
	TWeakObjectPtr<UTurboTwinAssetDownloadSubsystem> Owner;

	UFUNCTION()
	void OnComplete(const FTTaProcedureEventContext& Context, const FString& Result, bool bSuccess);
};

/** Lifecycle state of a URL inside the download cache/queue. */
UENUM()
enum class EAssetDownloadState : uint8
{
	/** Never requested, or evicted. */
	NotRequested,
	/** An HTTP request is in flight (or a retry is scheduled). */
	Downloading,
	/** Bytes are cached and available synchronously. */
	Ready,
	/** The last request sequence exhausted its retries without success. */
	Failed
};

/**
 * @brief Generic, asset-type-agnostic byte download manager.
 *
 * Knows ONLY about URLs, bytes, caching, in-flight dedup, retries, and auth.
 * It does NOT know about textures, meshes, or paks — consumers decode/use the
 * bytes. The thumbnail texture layer is the first consumer; the
 * future cooked-pak 3D asset download is intended to reuse the same transport
 * for shared caching/dedup/retry/auth.
 *
 * Responsibilities:
 *  - Async fetch with @c FHttpModule (modelled on UTurboTwinAssetMountSubsystem).
 *  - In-flight dedup: concurrent RequestBytes for the same URL share one GET.
 *  - Result caching by URL (suitable for SMALL payloads such as thumbnails;
 *    a streaming/to-disk variant is the right shape for large pak downloads).
 *  - Bounded retry with exponential backoff on transient failure.
 *  - A single auth-header attach point (@c SetAuthHeaderProvider).
 *
 * Threading: @c FHttpModule completions and the retry ticker both fire on the
 * game thread, so the internal maps need no locking.
 *
 * Lifetime: UGameInstanceSubsystem — available in PIE and packaged builds,
 * matching UTurboTwinAssetMountSubsystem.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinAssetDownloadSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	//~ Begin USubsystem interface
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	//~ End USubsystem interface

	/**
	 * @brief Request the bytes at @p Url, invoking @p Callback when they resolve.
	 *
	 * - Cache hit: @p Callback fires synchronously (this call frame) with the
	 *   cached bytes.
	 * - In flight: @p Callback is appended to the existing request's waiter list.
	 * - Otherwise: a new HTTP GET is started; @p Callback fires when it resolves.
	 *
	 * Re-requesting a previously-Failed URL starts a fresh download (the Failed
	 * mark is cleared). An empty @p Url fails immediately.
	 *
	 * @param Url      Either an absolute, directly-fetchable URL (any auth
	 *                 embedded or supplied via SetAuthHeaderProvider), or a
	 *                 scheme-less blob-storage path (e.g. "thumbnails/x/y.png"):
	 *                 those are presigned per attempt through the asset module's
	 *                 get_blob_download_url before the GET, since blob columns
	 *                 store bare paths under the presign-at-fetch model. Cache
	 *                 and dedup stay keyed by the stable path, never the
	 *                 short-lived presigned URL.
	 * @param Callback Fired exactly once. May be unbound (fire-and-forget).
	 */
	void RequestBytes(const FString& Url, FOnAssetBytesReady Callback);

	/** @return The current state of @p Url (see EAssetDownloadState). */
	EAssetDownloadState GetState(const FString& Url) const;

	/**
	 * @brief Copy the cached bytes for @p Url, if Ready.
	 * @return True and fills @p OutBytes when @p Url is cached; false otherwise.
	 */
	bool GetCachedBytes(const FString& Url, TArray<uint8>& OutBytes) const;

	/**
	 * @brief Set (or clear) the single auth-header attach point.
	 *
	 * Pass an unbound delegate to clear. Applied to every subsequent request.
	 */
	void SetAuthHeaderProvider(FAssetAuthHeaderProvider Provider);

private:
	/** Per-URL state captured for the duration of an in-flight download. */
	struct FInFlightDownload
	{
		/** Callbacks waiting on this URL — all fire on resolve. */
		TArray<FOnAssetBytesReady> Waiters;
		/** Number of HTTP attempts already started for this URL (1-based once started). */
		int32 Attempts = 0;
		/** FPlatformTime::Seconds() when the fresh request started; used to report total wall-clock (includes retries) on resolve. */
		double StartTimeSeconds = 0.0;
	};

	/** Start one attempt for @p Url: direct GET for absolute URLs, presign-then-GET
	 *  for scheme-less blob paths. Increments the attempt counter either way. */
	void StartRequest(const FString& Url);

	/** Build + dispatch one HTTP GET of @p FetchUrl, attributing the response to @p Key. */
	void DispatchHttpGet(const FString& Key, const FString& FetchUrl);

	/** Mint a read presign for @p BlobPath via the asset module's get_blob_download_url. */
	void StartPresign(const FString& BlobPath);

	/** Presign reply: unwrap the {success, data:{url}} envelope and GET, or route the
	 *  failure into the normal retry/fail machinery. */
	void HandlePresignResult(const FString& BlobPath, const FString& Result, bool bSuccess);

	/** Hooked into USTDBConnectionManager::OnAssetModuleConnected: re-sends any
	 *  presign whose reply died with the previous socket (the SDK drops those
	 *  callbacks uncalled, so nothing else would ever resolve them). */
	UFUNCTION()
	void HandleAssetConnectionReady(UTTaDbConnection* Connection, FSpacetimeDBIdentity Identity);

	/** Waiters forward get_blob_download_url replies back into HandlePresignResult. */
	friend class UTurboTwinBytesPresignWaiter;

	/** Game-thread completion handler for an attempt on @p Url. */
	void HandleResponse(const FString& Url, bool bConnectedOk, const TArray<uint8>& Bytes, int32 ResponseCode, const FString& ConnError);

	/** Schedule a backed-off retry of @p Url via the core ticker. */
	void ScheduleRetry(const FString& Url);

	/** Fire + clear all waiters for @p Url; cache bytes on success, mark Failed otherwise. */
	void ResolveInFlight(const FString& Url, bool bSuccess, const TArray<uint8>& Bytes);

	/** Maximum TOTAL HTTP attempts (initial try + retries) before resolving as failed. */
	static constexpr int32 MaxAttempts = 3;
	/** First retry delay (seconds); doubles each subsequent retry. */
	static constexpr float BaseRetryDelaySeconds = 0.5f;
	/** Per-request HTTP timeout (seconds). */
	static constexpr float HttpTimeoutSeconds = 30.0f;

	/** Active dedup registry: URL -> waiters + attempt count. */
	TMap<FString, FInFlightDownload> InFlight;

	/** Completed downloads: URL -> bytes. Bounded by distinct small assets in use. */
	TMap<FString, TArray<uint8>> Cache;

	/** URLs whose last request sequence failed after exhausting retries. */
	TSet<FString> FailedUrls;

	/** In-flight presign waiters, blob path -> waiter. Keeps each per-call UObject
	 *  alive across the get_blob_download_url round-trip; entry removed when the
	 *  reply lands, whole map cleared on teardown. Entries still here on an asset
	 *  reconnect lost their reply and are re-sent (HandleAssetConnectionReady). */
	UPROPERTY()
	TMap<FString, TObjectPtr<UTurboTwinBytesPresignWaiter>> PresignWaiters;

	/** Optional single auth-header attach point (unbound by default). */
	FAssetAuthHeaderProvider AuthHeaderProvider;
};
