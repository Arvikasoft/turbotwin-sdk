// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief Loopback HTTP server that lets a stock 3D Tiles client stream packed tileset archives.
 *
 * It serves http://127.0.0.1:<port>/tt3d/<key>/<entry path> on its own socket and threads. Each request
 * becomes one range read on the archive's read URL. A new read URL is minted when the old one expires.
 * Every request must carry the secret header.
 *
 * Call every member on the game thread, and destroy the object there. Requests are served on worker
 * threads, also while the game thread is blocked; only minting a read URL and the OnOpen callback need
 * the game thread.
 */
class FTurboTwinTilesetProxy
{
public:
	using FOnUrl = TFunction<void(bool bOk, const FString& Url, double ExpiresInSeconds)>;
	/**
	 * Mints a read URL for a blob path. The proxy calls it on the game thread, from a frame tick.
	 * It may call OnDone late, twice or never: the proxy has a timeout.
	 */
	using FMintUrl = TFunction<void(const FString& BlobPath, FOnUrl OnDone)>;
	/** Status 206 = the bytes asked for. 0 = no complete answer. Else the HTTP status of the blob host. */
	using FOnRange = TFunction<void(int32 Status, TArray<uint8>&& Body)>;
	/**
	 * Reads bytes [First, Last] of Url. The proxy calls it on a worker thread, several at once; it must
	 * return without waiting. OnDone may run on any thread, possibly before this returns; only its first call counts.
	 */
	using FRangeRead = TFunction<void(const FString& Url, uint64 First, uint64 Last, FOnRange OnDone)>;
	using FOnOpen = TFunction<void(bool bOk, const FString& TilesetUrl, const FString& Error)>;

	explicit FTurboTwinTilesetProxy(FMintUrl InMintUrl);
	/** Calls Stop(). */
	~FTurboTwinTilesetProxy();

	FTurboTwinTilesetProxy(const FTurboTwinTilesetProxy&) = delete;
	FTurboTwinTilesetProxy& operator=(const FTurboTwinTilesetProxy&) = delete;

	/** @brief Name of the request header that must carry GetSecret(). Lower case. */
	static const TCHAR* GetSecretHeaderName();
	const FString& GetSecret() const;

	/**
	 * @brief Open the archive at @p BlobPath, or join one that is open or opening.
	 * OnOpen runs exactly once on the game thread. It runs inside this call when the archive is open and
	 * its read URL lasts, and when the open fails at once; else in a later frame or inside Stop().
	 * A read URL lasts when it has at least 30 seconds left, or was minted in the last 30 seconds (a URL
	 * that young is never replaced). The open reports success only after it found such a URL, so the
	 * first request needs nothing from the game thread. The first call starts the listener and its threads.
	 * @param SizeBytes Size of the blob, from its file row.
	 */
	void Open(const FString& BlobPath, int64 SizeBytes, FOnOpen OnOpen);

	/**
	 * @brief Close the listener, end every request (503 or a closed connection) and every open (false), and join the threads.
	 * Blocks until the threads have ended, normally under half a second. Idempotent.
	 * Do not call it from a progress or header callback of an HTTP request.
	 */
	void Stop();

	/** @brief Tests only, before the first Open: replace the HTTP range read. */
	void SetRangeRead(FRangeRead InRangeRead);
	/** @brief Tests only, before the first Open: replace the clock (seconds). It is called from several threads and must not block. */
	void SetClock(TFunction<double()> InClock);

private:
	/** Defined in the .cpp, so no socket, thread or HTTP type is in this header. */
	TSharedRef<struct FTurboTwinTilesetProxyState> State;
};
