// Copyright 2026 Arvikasoft.

#include "System/TurboTwinTilesetProxy.h"

#include "System/Tileset3tz.h"
#include "Containers/ArrayView.h"
#include "Containers/Ticker.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HAL/Event.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "IPAddress.h"
#include "Misc/Guid.h"
#include "Misc/IQueuedWork.h"
#include "Misc/QueuedThreadPool.h"
#include "Misc/ScopeExit.h"
#include "Misc/ScopeLock.h"
#include "SocketSubsystem.h"
#include "Sockets.h"

#include <atomic>

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinTilesetProxy, Log, All);

namespace
{
	// The numbers to tune after the first run. No console variable.
	constexpr int32 TilesetProxyConnectionWorkers = 16;        // the engine's HTTP client opens at most 16 connections per host; also the cap on accepted connections
	constexpr int32 TilesetProxyMaxOpens = 2;                  // archives whose index or first read URL is fetched at the same time
	constexpr uint32 TilesetProxyWorkerStackBytes = 256 * 1024;
	constexpr int32 TilesetProxyListenBacklog = 64;
	constexpr uint32 TilesetProxySliceMs = 100;                // longest wait before a thread looks at the stop flag
	constexpr uint32 TilesetProxyCancelWaitMs = 1000;          // at stop: longest wait for the completion of a cancelled read
	constexpr int32 TilesetProxyHeadLimitBytes = 16 * 1024;
	// Any local program can hold a worker for TilesetProxyHeadSeconds per connection without the secret; 16 such
	// connections delay tiles (during a stop each is cut after TilesetProxyStopHeadSeconds). Upgrade: a shorter head timeout.
	constexpr double TilesetProxyHeadSeconds = 5.0;
	constexpr double TilesetProxyWriteIdleSeconds = 15.0;
	constexpr double TilesetProxyStopHeadSeconds = 0.2;        // after the stop flag: longest further read of a request
	constexpr double TilesetProxyStopWriteSeconds = 0.5;       // after the stop flag: longest further write of a response
	constexpr double TilesetProxyReadDeadlineSeconds = 20.0;
	constexpr double TilesetProxySilentReadSeconds = 9.0;      // below the engine's 10 s queue warning and its 30 s default activity timeout; both log the URL
	constexpr double TilesetProxyStallSeconds = 2.0;           // game thread silent for this long = stalled
	constexpr double TilesetProxyHardStallSeconds = 5.0;       // stalled for this long: no tile read runs any more
	constexpr double TilesetProxyMintTimeoutSeconds = 10.0;
	constexpr double TilesetProxyUrlMinAgeSeconds = 30.0;      // a read URL younger than this is never replaced by a new mint
	constexpr double TilesetProxyStopQuietSeconds = 0.05;      // at stop: leave when no connection was open for this long ...
	constexpr double TilesetProxyStopGraceSeconds = 2.0;       // ... and at the latest after this long
	constexpr double TilesetProxyOpenReadSeconds = 120.0;      // longest read of the archive index, trickling or not

/** One archive the proxy serves. Shared by the maps and by the workers that read it. */
// An open index stays in RAM until the proxy stops (32 bytes per tile): small next to the tiles,
// unless a session opens thousands of asset versions.
struct FTilesetProxyArchive
{
	FTilesetProxyArchive(const FString& InBlobPath, const FString& InKey, uint64 InSize) : BlobPath(InBlobPath), Key(InKey), Size(InSize) {}
	const FString BlobPath;
	const FString Key;
	const uint64 Size;
	// Under Mutex:
	FString Url;
	double UrlExpiresAt = 0.0, UrlMintedAt = 0.0;
	bool bReady = false;                            // false while the index is read
	bool bRangeIgnored = false;                     // the blob host answered 200 to a range read: never read this blob again
	int32 UrlWaiters = 0;                           // workers inside WaitForUrl
	// Written once under Mutex before bReady is set; read without the lock by a thread that saw bReady under Mutex.
	TurboTwin3tz::FIndex Index;
};

/** One upstream read. The HTTP delegates share it, so a late delegate touches only this. */
struct FTilesetProxyUpstream
{
	FEventRef Done{EEventMode::ManualReset};
	std::atomic<bool> bDone{false};
	std::atomic<int32> Seen{0};                     // status code seen so far
	std::atomic<uint32> Activity{0};                // counted up by the status and progress delegates
	int32 Status = 0;                               // written before Done is triggered, read after Wait returned true
	TArray<uint8> Body;
};

/** One piece of pool work. Not TAsyncQueuedWork: this one must free its captures when abandoned. */
struct FTilesetProxyWork final : public IQueuedWork
{
	explicit FTilesetProxyWork(TUniqueFunction<void()> InBody) : Body(MoveTemp(InBody)) {}
	virtual void DoThreadedWork() override { Body(); delete this; }
	virtual void Abandon() override { delete this; }    // pool shutdown: a captured FUniqueSocket closes its connection
	TUniqueFunction<void()> Body;
};
}

/**
 * Everything behind FTurboTwinTilesetProxy: the listen socket, the accept thread (this runnable), the worker
 * pool and the archives.
 *
 * The lock rule: Mutex guards memory only. It is never held across MintUrl, an OnOpen callback, a range read,
 * socket I/O, a wait or sleep, a pool call or a join. It is the only lock, so there is no lock order.
 *
 * Three clocks: Clock() for URL expiry, URL age and the mint gate; RunSeconds (the proxy's own run time, which
 * a debugger pause or a sleeping machine does not move) for the stall test, the read deadline and the silence
 * test of an upstream read; FPlatformTime::Seconds() for the socket limits.
 *
 * No UObject is touched here. MintUrl and the OnOpen callbacks are stored, called and destroyed on the game
 * thread only.
 */
struct FTurboTwinTilesetProxyState : public FRunnable, public TSharedFromThis<FTurboTwinTilesetProxyState>
{
	// Set on the game thread before the threads start, then read only:
	FString Secret;                                 // made in the constructor
	FString HostValue;                              // "127.0.0.1:<Port>"
	int32 Port = 0;
	FTurboTwinTilesetProxy::FRangeRead RangeRead;   // empty = the built-in HTTP read
	TFunction<double()> Clock;                      // default FPlatformTime::Seconds; must not block
	ISocketSubsystem* Sockets = nullptr;
	FSocket* Listen = nullptr;
	FQueuedThreadPool* Pool = nullptr;

	// Game thread only:
	FTurboTwinTilesetProxy::FMintUrl MintUrl;
	TMap<FString, TArray<FTurboTwinTilesetProxy::FOnOpen>> OpenWaiters;     // by archive key; a key is here while its archive is in the open queue
	FRunnableThread* AcceptThread = nullptr;
	FTSTicker::FDelegateHandle Ticker;

	// Lock-free:
	std::atomic<bool> bStopping{false};
	std::atomic<int32> ActiveConnections{0};
	std::atomic<double> RunSeconds{0.0};            // time this proxy has run; only the accept thread writes it
	std::atomic<double> BeatAt{0.0};                // RunSeconds at the last game-thread tick

	// Under Mutex (the only lock):
	FCriticalSection Mutex;
	TMap<FString, TSharedPtr<FTilesetProxyArchive>> ByBlobPath, ByKey;
	uint32 NextKey = 0;
	TArray<TSharedPtr<FTilesetProxyArchive>> OpenQueue;
	int32 OpenWorkers = 0;
	TArray<TPair<FString, FString>> OpenResults;    // archive key, error text (empty = ok)
	TArray<FString> MintQueue;
	bool bMintInFlight = false;
	FString MintKey;
	double MintStartedAt = 0.0, MintNotBefore = 0.0, MintBackoff = 0.0;
	uint32 MintToken = 0;

	FTurboTwinTilesetProxyState()
		: Secret(FGuid::NewGuid().ToString(EGuidFormats::DigitsLower) + FGuid::NewGuid().ToString(EGuidFormats::DigitsLower))
		, Clock([] { return FPlatformTime::Seconds(); })
	{
	}

	/** Seconds of the proxy's run time since the game thread last ticked. */
	double StallAge() const { return RunSeconds.load() - BeatAt.load(); }

	/** The game thread is silent: nothing can mint a read URL, and a garbage-collection purge may wait on a tile request. */
	// The heartbeat cannot tell a purge from any other game-thread stall (a long synchronous load). A
	// tileset that lives through such a stall loses the tiles that in that window needed a mint, hit an upstream
	// error or were silent for TilesetProxyStallSeconds, and after TilesetProxyHardStallSeconds every tile still in flight; the client
	// does not ask again. Upgrade: refresh the surviving tilesets when the heartbeat comes back.
	bool Stalled() const { return StallAge() > TilesetProxyStallSeconds; }
	bool HardStalled() const { return StallAge() > TilesetProxyHardStallSeconds; }

	/**
	 * Lock held: the archive's read URL is good enough to report an open with. It is valid and has
	 * TilesetProxyUrlMinAgeSeconds left, or it is younger than that, and so cannot be replaced yet.
	 */
	// A read URL that lives under a minute can go out with less left than that. That does not
	// happen here: the mint answers with a lifetime of minutes.
	static bool UrlLasts(const FTilesetProxyArchive& A, double Now)
	{
		return Now < A.UrlExpiresAt && (A.UrlExpiresAt - Now >= TilesetProxyUrlMinAgeSeconds || Now - A.UrlMintedAt < TilesetProxyUrlMinAgeSeconds);
	}

	/** Game thread, from every Open: make the listen socket, the pool, the accept thread and the ticker once. */
	bool EnsureStarted(FString& OutError)
	{
		if (bStopping) { OutError = TEXT("the tileset proxy stopped"); return false; }
		if (AcceptThread) { return true; }
		if (!FPlatformProcess::SupportsMultithreading()) { OutError = TEXT("the tileset proxy needs threads"); return false; }
		FHttpModule::Get();                                 // the first load must be on the game thread; no worker is ever the first caller
		const FName Protocol = FNetworkProtocolTypes::IPv4; // not the platform default, which is IPv6 on one platform
		Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
		// No address reuse and no linger option: a new socket has neither, and that is what the proxy wants.
		Listen = Sockets ? Sockets->CreateSocket(NAME_Stream, TEXT("TurboTwinTilesetProxy"), Protocol) : nullptr;
		bool bOk = Listen != nullptr;
		if (bOk)
		{
			TSharedRef<FInternetAddr> Addr = Sockets->CreateInternetAddr(Protocol);
			bool bValid = false;
			Addr->SetIp(TEXT("127.0.0.1"), bValid);
			Addr->SetPort(0);                               // the OS picks; no retry loop, port 0 cannot collide
			// Non-blocking, so that an Accept after the connection vanished returns null instead of blocking.
			bOk = bValid && Listen->Bind(*Addr) && Listen->Listen(TilesetProxyListenBacklog) && Listen->SetNonBlocking(true);
			Port = bOk ? Listen->GetPortNo() : 0;
			bOk = Port > 0;
			HostValue = FString::Printf(TEXT("127.0.0.1:%d"), Port);
		}
		if (bOk)
		{
			Pool = FQueuedThreadPool::Allocate();
			bOk = Pool->Create(uint32(TilesetProxyConnectionWorkers + TilesetProxyMaxOpens), TilesetProxyWorkerStackBytes, TPri_Normal, TEXT("TurboTwinTilesetProxy"));
		}
		if (bOk)
		{
			BeatAt = RunSeconds.load();
			AcceptThread = FRunnableThread::Create(this, TEXT("TurboTwinTilesetProxyAccept"), 128 * 1024);
			bOk = AcceptThread != nullptr;
		}
		if (!bOk)
		{
			if (Pool) { Pool->Destroy(); delete Pool; Pool = nullptr; }
			if (Listen) { Sockets->DestroySocket(Listen); Listen = nullptr; }
			OutError = TEXT("could not start the loopback listener");
			return false;                                   // a later Open tries again
		}
		Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak = AsWeak()](float)
		{
			if (TSharedPtr<FTurboTwinTilesetProxyState> S = Weak.Pin()) { S->GameTick(); return true; }   // the pin keeps the state alive through the tick
			return false;
		}), 0.0f);

		UE_LOG(LogTurboTwinTilesetProxy, Log, TEXT("The tileset proxy listens on 127.0.0.1:%d."), Port);
		// The engine sets an HTTP proxy only from its own setting, but the HTTP library falls back to the
		// environment by itself. The tile requests carry the secret header, so they must not go to a proxy.
		FHttpModule& HttpModule = FHttpModule::Get();
		const bool bProxySet = !HttpModule.GetProxyAddress().IsEmpty()
			|| !FPlatformMisc::GetEnvironmentVariable(TEXT("http_proxy")).IsEmpty()
			|| !FPlatformMisc::GetEnvironmentVariable(TEXT("all_proxy")).IsEmpty();
		if (bProxySet && !HttpModule.GetHttpNoProxy().Contains(TEXT("127.0.0.1")))
		{
			UE_LOG(LogTurboTwinTilesetProxy, Warning,
				TEXT("An HTTP proxy is set and 127.0.0.1 is not exempt from it, so tile requests may not reach the tileset proxy: add [HTTP] HttpNoProxy=127.0.0.1 to the project's DefaultEngine.ini."));
		}
		return true;
	}

	/** The accept thread. It is also the stall clock. */
	// It wakes every TilesetProxySliceMs for the life of the proxy, a negligible cost.
	virtual uint32 Run() override
	{
		double LastReal = FPlatformTime::Seconds(), StopAt = 0.0, LastBusy = 0.0;
		for (;;)
		{
			const double Real = FPlatformTime::Seconds();
			RunSeconds.store(RunSeconds.load() + FMath::Min(Real - LastReal, 0.25));    // a paused process adds at most 0.25 s
			LastReal = Real;
			if (ActiveConnections.load() > 0) { LastBusy = Real; }
			if (bStopping)
			{
				// The grace: keep accepting, so that requests that were still waiting inside the client get
				// their 503 from a worker and not a closed port.
				// A request that connects after the grace is refused by the OS, so the client fails it
				// at once and does not wait. That is fine at session end.
				if (StopAt == 0.0) { StopAt = Real; }
				if (Real - LastBusy > TilesetProxyStopQuietSeconds || Real - StopAt > TilesetProxyStopGraceSeconds) { break; }
			}
			// Every worker is busy: the next connection waits in the backlog. A connection is never accepted
			// and then closed unanswered, because a closed connection is a failed tile for good.
			if (ActiveConnections.load() >= TilesetProxyConnectionWorkers)
			{
				FPlatformProcess::SleepNoStats(0.002f);
				continue;
			}
			bool bPending = false;
			if (!Listen->WaitForPendingConnection(bPending, FTimespan::FromMilliseconds(bStopping ? 10.0 : double(TilesetProxySliceMs))))
			{
				FPlatformProcess::SleepNoStats(0.05f);
				continue;
			}
			if (!bPending) { continue; }
			FUniqueSocket Conn(Listen->Accept(TEXT("TurboTwinTilesetProxy connection")), FSocketDeleter(Sockets));
			if (!Conn) { continue; }
			++ActiveConnections;
			// Work is added to the pool from two places only: here and Open on the game thread. Never from a worker.
			Pool->AddQueuedWork(new FTilesetProxyWork([Self = AsShared(), Conn = MoveTemp(Conn)]() { Self->Serve(*Conn); --Self->ActiveConnections; }));
		}
		return 0;
	}

	/** Worker: one request on one connection, top to bottom. The socket closes when the work item is deleted. */
	// One connection per request ("Connection: close"); the server closes first, so the waiting state
	// of the closed pair is on this side. Watch about 130 tiles per second held for minutes. Upgrade: keep-alive,
	// a loop back to ReadHead until the client closes or 15 s idle; the pool has one worker per client connection.
	// No tile cache; N twins on one tiled asset read each tile N times. Upgrade: a byte-capped cache
	// keyed by (blob, offset).
	// A client that went away while its read runs is noticed at the write; the upstream read is not
	// cancelled. Upgrade: poll the socket in the wait loop of BlockingRangeRead.
	// The whole entry is read before the first byte is sent, so a tile whose transfer takes longer
	// than the activity timeout of the client's HTTP module (30 s by default) fails there. Upgrade: stream the
	// response while the upstream body arrives.
	void Serve(FSocket& Conn)
	{
		// An accepted socket inherits this on some platforms only. A socket that stays blocking could hold this
		// worker, and with it the join in Shutdown, for ever: it gets no answer.
		if (!Conn.SetNonBlocking(true))
		{
			UE_LOG(LogTurboTwinTilesetProxy, Verbose, TEXT("A connection could not be made non-blocking; it is closed without an answer."));
			return;
		}
		Conn.SetNoDelay(true);                              // head and body are two sends
		TArray<uint8> Head;
		int32 Code = ReadHead(Conn, Head);                  // 0, or 400 / 408 / 431 / 503; -1 = the peer went away: no answer
		if (Code < 0) { return; }
		FString Key, Entry;
		if (Code == 0) { Code = ParseRequest(Head, Key, Entry); }                       // 0, 400, 403, 404, 405
		TSharedPtr<FTilesetProxyArchive> Archive;
		uint64 Offset = 0, Length = 0;
		if (Code == 0) { Code = Locate(Key, Entry, Archive, Offset, Length); }          // 0, 404, 500
		TArray<uint8> Span;
		TConstArrayView<uint8> Data;
		if (Code == 0)
		{
			Code = ReadRange(*Archive, Offset, Offset + Length - 1, /*bTile*/ true, Span);  // 206, or the status to answer
			if (Code == 206)
			{
				FString Why;
				Code = TurboTwin3tz::ExtractEntry(Span, Entry, Data, Why) ? 200 : 500;
				if (Code != 200)
				{
					UE_LOG(LogTurboTwinTilesetProxy, Warning, TEXT("Entry %s of %s is not a stored archive entry: %s"), *Entry, *Archive->BlobPath, *Why);
				}
			}
		}
		if (Code >= 500)
		{
			UE_LOG(LogTurboTwinTilesetProxy, Log, TEXT("Tile request answered %d (blob %s, entry %s)."),
				Code, Archive.IsValid() ? *Archive->BlobPath : TEXT("-"), *Entry);
		}
		else if (Code != 200)
		{
			// Verbose: a port scanner or a cancelled tile must not fill the log.
			UE_LOG(LogTurboTwinTilesetProxy, Verbose, TEXT("Request answered %d (entry %s)."), Code, *Entry);
		}
		// Data is a view into Span and is sent straight from it: the tile is in RAM once.
		Respond(Conn, Code, Code == 200 ? Data : TConstArrayView<uint8>());
	}

	/** Worker: read the request head up to its blank line. 0, or 400 / 408 / 431 / 503; -1 = the peer went away. */
	int32 ReadHead(FSocket& Conn, TArray<uint8>& Out)
	{
		const double Start = FPlatformTime::Seconds();
		double StopSeenAt = 0.0;
		uint8 Chunk[2048];
		for (;;)
		{
			Conn.Wait(ESocketWaitConditions::WaitForRead, FTimespan::FromMilliseconds(TilesetProxySliceMs));
			int32 Read = 0;
			if (!Conn.Recv(Chunk, int32(sizeof(Chunk)), Read)) { return -1; }           // closed or reset
			if (Read > 0)
			{
				const int32 From = FMath::Max(Out.Num() - 3, 0);
				Out.Append(Chunk, Read);
				// Only CRLF counts: a bare-LF request never ends and runs into the 408.
				for (int32 i = From; i + 3 < Out.Num(); ++i)
				{
					if (Out[i] == '\r' && Out[i + 1] == '\n' && Out[i + 2] == '\r' && Out[i + 3] == '\n')
					{
						return i + 4 == Out.Num() ? 0 : 400;                                // bytes after the blank line: a body or a second request
					}
				}
				if (Out.Num() > TilesetProxyHeadLimitBytes) { return 431; }
			}
			// Both limits are tested on every pass, also after a pass that read bytes: a client that sends one byte
			// per pass must not hold a worker, or the join in Shutdown, for longer than these limits.
			// The read comes before the stop test on purpose: a request that connects during the stop grace is
			// read whole and then answered, so the close is clean and the client reads its 503.
			const double Now = FPlatformTime::Seconds();
			if (bStopping)
			{
				if (StopSeenAt == 0.0) { StopSeenAt = Now; }
				if (Read == 0 || Now - StopSeenAt > TilesetProxyStopHeadSeconds) { return 503; }
			}
			if (Now - Start > TilesetProxyHeadSeconds) { return 408; }
		}
	}

	/**
	 * Worker: check one request head (a GET with no body) and split its path. 0, or 400 / 403 / 404 / 405.
	 * The order of the checks is part of the contract: Host and the secret come before the path, so a caller
	 * without them learns nothing about keys.
	 */
	int32 ParseRequest(const TArray<uint8>& Head, FString& OutKey, FString& OutEntry)
	{
		// Control bytes. This also keeps a zero byte out of the conversion below.
		for (const uint8 HeadByte : Head)
		{
			if ((HeadByte < 0x20 && HeadByte != '\t' && HeadByte != '\r' && HeadByte != '\n') || HeadByte == 0x7F) { return 400; }
		}
		// UTF-8, not ASCII only: the client writes header values as UTF-8, and a User-Agent may hold a project name.
		const FUTF8ToTCHAR Conv((const ANSICHAR*)Head.GetData(), Head.Num());
		const FString HeadText = FString::ConstructFromPtrSize(Conv.Get(), Conv.Length());
		TArray<FString> Lines;
		HeadText.ParseIntoArray(Lines, TEXT("\r\n"), true);
		if (Lines.Num() == 0) { return 400; }
		for (const FString& Line : Lines)
		{
			int32 BreakAt = INDEX_NONE;
			if (Line.FindChar(TEXT('\r'), BreakAt) || Line.FindChar(TEXT('\n'), BreakAt)) { return 400; }
		}

		// The request line: the answer to garbage.
		TArray<FString> Parts;
		Lines[0].ParseIntoArray(Parts, TEXT(" "), false);
		if (Parts.Num() != 3 || Parts[0].IsEmpty() || Parts[1].IsEmpty()
			|| !(Parts[2].Equals(TEXT("HTTP/1.1"), ESearchCase::CaseSensitive) || Parts[2].Equals(TEXT("HTTP/1.0"), ESearchCase::CaseSensitive)))
		{
			return 400;
		}

		// The header lines. Names compare without case.
		int32 HostLines = 0, SecretLines = 0;
		FString HostLine, SecretLine;
		for (int32 LineAt = 1; LineAt < Lines.Num(); ++LineAt)
		{
			const FString& Line = Lines[LineAt];
			int32 ColonAt = INDEX_NONE;
			if (!Line.FindChar(TEXT(':'), ColonAt) || ColonAt == 0) { return 400; }
			const FString Name = Line.Left(ColonAt);
			int32 BlankAt = INDEX_NONE;
			if (Name.FindChar(TEXT(' '), BlankAt) || Name.FindChar(TEXT('\t'), BlankAt)) { return 400; }   // also a line that starts with a blank
			const FString Value = Line.RightChop(ColonAt + 1).TrimStartAndEnd();
			if (Name.Equals(TEXT("transfer-encoding"), ESearchCase::IgnoreCase)) { return 400; }
			if (Name.Equals(TEXT("content-length"), ESearchCase::IgnoreCase) && !Value.Equals(TEXT("0"), ESearchCase::CaseSensitive)) { return 400; }
			if (Name.Equals(TEXT("host"), ESearchCase::IgnoreCase)) { ++HostLines; HostLine = Value; }
			if (Name.Equals(FTurboTwinTilesetProxy::GetSecretHeaderName(), ESearchCase::IgnoreCase)) { ++SecretLines; SecretLine = Value; }
		}

		// So HEAD fails, and the OPTIONS preflight a browser sends for a custom header.
		if (!Parts[0].Equals(TEXT("GET"), ESearchCase::CaseSensitive)) { return 405; }
		// An absolute URL means somebody uses the port as a forward proxy.
		if (!Parts[1].StartsWith(TEXT("/"), ESearchCase::CaseSensitive)) { return 400; }
		// A web page that reached the port through DNS rebinding sends its own host name, so it is refused even
		// when it knows the secret (an uploaded tileset can make the client send the secret header to another host).
		if (HostLines != 1 || !HostLine.Equals(HostValue, ESearchCase::CaseSensitive)) { return 403; }
		// The secret: the same length, then a compare with no early exit.
		if (SecretLines != 1 || SecretLine.Len() != Secret.Len()) { return 403; }
		uint32 Difference = 0;
		for (int32 i = 0; i < Secret.Len(); ++i)
		{
			Difference |= uint32(SecretLine[i]) ^ uint32(Secret[i]);
		}
		if (Difference != 0) { return 403; }

		// The path: /tt3d/<key>/<entry path>. The entry is looked up by hash, so ".." reaches nothing.
		FString Target = Parts[1];
		int32 QueryAt = INDEX_NONE;
		if (Target.FindChar(TEXT('?'), QueryAt)) { Target.LeftInline(QueryAt); }
		if (!Target.StartsWith(TEXT("/tt3d/"), ESearchCase::CaseSensitive)) { return 404; }
		const FString KeyAndEntry = Target.RightChop(6);
		int32 SlashAt = INDEX_NONE;
		if (!KeyAndEntry.FindChar(TEXT('/'), SlashAt)) { return 404; }
		const FString EntryPart = KeyAndEntry.RightChop(SlashAt + 1);
		OutKey = KeyAndEntry.Left(SlashAt);
		OutEntry = TurboTwin3tz::NormalizePath(FGenericPlatformHttp::UrlDecode(EntryPart));
		// The decoding can bring back what the first check refused (%0D%0A), and the entry path is written to the
		// log: such a path names no entry, and the caller gets no text to log.
		bool bControlChar = false;
		for (const TCHAR EntryChar : OutEntry)
		{
			bControlChar |= EntryChar < 0x20 || EntryChar == 0x7F;
		}
		if (bControlChar) { OutEntry.Reset(); return 404; }
		return OutKey.IsEmpty() || OutEntry.IsEmpty() ? 404 : 0;
	}

	/** Worker: the archive of a key and the bytes of one entry in it. 0, or 404 / 500. */
	int32 Locate(const FString& Key, const FString& Entry, TSharedPtr<FTilesetProxyArchive>& OutArchive, uint64& OutOffset, uint64& OutLength)
	{
		{
			FScopeLock Lock(&Mutex);
			OutArchive = ByKey.FindRef(Key);
			if (!OutArchive.IsValid() || !OutArchive->bReady) { return 404; }
		}
		if (!TurboTwin3tz::FindEntry(OutArchive->Index, Entry, OutOffset, OutLength)) { return 404; }
		// Length 0 = over the entry size limit. The other two: an index that points outside its own archive.
		if (OutLength == 0 || OutOffset > OutArchive->Size || OutLength > OutArchive->Size - OutOffset) { return 500; }
		return 0;
	}

	/**
	 * Worker: write one response and nothing after it; the caller closes. One format for every status.
	 * No validator header (ETag, Last-Modified, Expires): with "no-store" the client's disk cache keeps nothing,
	 * so the port may change per run. One content type: the client picks a tile's converter by its magic bytes.
	 */
	void Respond(FSocket& Conn, int32 Code, TConstArrayView<uint8> Body)
	{
		const TCHAR* Reason = TEXT("Internal Server Error");
		switch (Code)
		{
		case 200: Reason = TEXT("OK"); break;
		case 400: Reason = TEXT("Bad Request"); break;
		case 403: Reason = TEXT("Forbidden"); break;
		case 404: Reason = TEXT("Not Found"); break;
		case 405: Reason = TEXT("Method Not Allowed"); break;
		case 408: Reason = TEXT("Request Timeout"); break;
		case 431: Reason = TEXT("Request Header Fields Too Large"); break;
		case 500: break;
		case 502: Reason = TEXT("Bad Gateway"); break;
		case 503: Reason = TEXT("Service Unavailable"); break;
		case 504: Reason = TEXT("Gateway Timeout"); break;
		default: Code = 500; break;
		}
		const TCHAR* TypeLine = Code == 200 ? TEXT("Content-Type: application/octet-stream\r\n") : TEXT("");
		const TCHAR* AllowLine = Code == 405 ? TEXT("Allow: GET\r\n") : TEXT("");
		const FString HeadText = FString::Printf(
			TEXT("HTTP/1.1 %d %s\r\n%sContent-Length: %d\r\nCache-Control: no-store\r\nConnection: close\r\n%s\r\n"),
			Code, Reason, TypeLine, Body.Num(), AllowLine);
		const FTCHARToUTF8 Utf8(*HeadText);
		// After the last byte the socket is destroyed, which closes it. No shutdown call, no linger: the default
		// close sends what is queued.
		if (!SendAll(Conn, (const uint8*)Utf8.Get(), Utf8.Length()) || !SendAll(Conn, Body.GetData(), Body.Num()))
		{
			UE_LOG(LogTurboTwinTilesetProxy, Verbose, TEXT("The client went away before its %d answer was written."), Code);
		}
	}

	/** Worker: write all of Data to a non-blocking socket. False when the peer went away, stalled, or the proxy stops. */
	// The only limit is idle time, so a local program that has the secret can hold a worker by reading
	// a large entry a few bytes at a time (a stop still cuts it). Upgrade: a total limit from a minimum rate.
	bool SendAll(FSocket& Conn, const uint8* Data, int64 Num)
	{
		int64 Sent = 0;
		double LastProgress = FPlatformTime::Seconds(), StopSeenAt = 0.0;
		while (Sent < Num)
		{
			Conn.Wait(ESocketWaitConditions::WaitForWrite, FTimespan::FromMilliseconds(TilesetProxySliceMs));
			int32 Wrote = 0;
			const bool bSent = Conn.Send(Data + Sent, int32(FMath::Min<int64>(Num - Sent, 1024 * 1024)), Wrote);
			if (!bSent && Sockets->GetLastErrorCode() != SE_EWOULDBLOCK) { return false; }  // on failure Wrote is below 0: never add it
			// Both limits are tested on every pass, also after a pass that wrote bytes.
			const double Now = FPlatformTime::Seconds();
			if (bSent && Wrote > 0) { Sent += Wrote; LastProgress = Now; }
			if (bStopping)
			{
				if (StopSeenAt == 0.0) { StopSeenAt = Now; }
				if (Now - StopSeenAt > TilesetProxyStopWriteSeconds) { return false; }
			}
			if (Now - LastProgress > TilesetProxyWriteIdleSeconds) { return false; }
		}
		return true;
	}

	/**
	 * Worker (the open and every tile): read bytes [First, Last] of the archive's blob. 206 + Out, or the status to answer.
	 * The deadline bounds the wait for a URL and the start of each attempt, not the body transfer. A read for an
	 * open (not bTile) also ends after TilesetProxyOpenReadSeconds, so an open always ends.
	 */
	int32 ReadRange(FTilesetProxyArchive& A, uint64 First, uint64 Last, bool bTile, TArray<uint8>& Out)
	{
		const double Deadline = RunSeconds.load() + TilesetProxyReadDeadlineSeconds;
		int32 Retries = 0;
		bool bRepresigned = false;
		for (;;)
		{
			FString Url;
			double MintedAt = 0.0;
			const int32 UrlCode = WaitForUrl(A, Deadline, bTile, Url, MintedAt);
			if (UrlCode != 0) { return UrlCode; }
			if (bTile && HardStalled()) { return 503; }                                 // a purge may wait on this request: start no read
			TArray<uint8> Body;
			const int32 Status = BlockingRangeRead(Url, First, Last, bTile, Body);
			if (Status == 206 && uint64(Body.Num()) == Last - First + 1) { Out = MoveTemp(Body); return 206; }
			if (Status == -1) { return 503; }                                           // the proxy stops
			if (Status == 200)                                                          // range ignored: one such answer is the whole blob
			{
				FScopeLock Lock(&Mutex);
				if (!A.bRangeIgnored)
				{
					A.bRangeIgnored = true;
					UE_LOG(LogTurboTwinTilesetProxy, Warning, TEXT("The blob host ignores range requests for %s; this archive is not read again."), *A.BlobPath);
				}
				return 502;
			}
			if (Status == 403)
			{
				if (bRepresigned || Clock() - MintedAt < TilesetProxyUrlMinAgeSeconds) { return 502; }  // a fresh URL that is refused is not an expiry
				bRepresigned = true;
				FScopeLock Lock(&Mutex);
				if (A.Url.Equals(Url, ESearchCase::CaseSensitive)) { A.UrlExpiresAt = 0.0; }  // 16 workers with the same 403 clear the same URL once
				continue;
			}
			const bool bRetryClass = Status == 0 || Status == 206 || Status == 408 || Status == 429 || (Status >= 500 && Status <= 599);
			if (!bRetryClass || Retries == 2 || (bTile && Stalled())) { return 502; }   // 206 here = wrong length; 404 = blob missing
			++Retries;
			for (double Left = Retries == 1 ? 0.3 : 1.2; Left > 0.0; Left -= 0.1)
			{
				if (bStopping) { return 503; }
				FPlatformProcess::SleepNoStats(0.1f);
			}
		}
	}

	/**
	 * Worker: wait until the archive has a read URL. 0 + the URL, or the status to answer.
	 * A tile takes any valid URL. An open (not bTile) takes only one that lasts, because the caller requests the
	 * root file as soon as the open reports success, maybe in a frame too long for the stall rule.
	 * The key is put into the mint queue on every poll. That is safe only because PumpMint mints for no archive
	 * whose URL lasts or is younger than TilesetProxyUrlMinAgeSeconds.
	 */
	// Polls every 20 ms; a mint happens about once per 4 to 14 minutes per archive, so a wait
	// here is short and rare.
	int32 WaitForUrl(FTilesetProxyArchive& A, double Deadline, bool bTile, FString& OutUrl, double& OutMintedAt)
	{
		if (bStopping) { return 503; }
		if (RunSeconds.load() > Deadline) { return 504; }
		{ FScopeLock Lock(&Mutex); ++A.UrlWaiters; }
		ON_SCOPE_EXIT { FScopeLock Lock(&Mutex); --A.UrlWaiters; };
		for (;;)
		{
			{
				FScopeLock Lock(&Mutex);
				if (A.bRangeIgnored) { return 502; }
				const double Now = Clock();
				if (bTile ? Now < A.UrlExpiresAt : UrlLasts(A, Now)) { OutUrl = A.Url; OutMintedAt = A.UrlMintedAt; return 0; }
				MintQueue.AddUnique(A.Key);                                             // the game tick starts the mint
			}
			// A tile request does not wait through a stall: only the game thread can mint.
			if (bStopping || (bTile && Stalled()) || RunSeconds.load() > Deadline) { return 503; }
			FPlatformProcess::SleepNoStats(0.02f);
		}
	}

	/**
	 * Worker: one range read, waited for in slices. The status, 0 for no complete answer, or -1 when the proxy stops.
	 * The three HTTP delegates run on the HTTP thread (or inside ProcessRequest on this thread) and touch only
	 * their FTilesetProxyUpstream; this thread dates the activity. The request and that struct do not keep each
	 * other alive: the delegates hold the struct, this thread holds the request.
	 */
	int32 BlockingRangeRead(const FString& Url, uint64 First, uint64 Last, bool bTile, TArray<uint8>& OutBody)
	{
		TSharedRef<FTilesetProxyUpstream> U = MakeShared<FTilesetProxyUpstream>();
		FTurboTwinTilesetProxy::FOnRange Finish = [U](int32 Status, TArray<uint8>&& Body)
		{
			if (!U->bDone.exchange(true)) { U->Status = Status; U->Body = MoveTemp(Body); U->Done->Trigger(); }   // only the first call counts
		};
		FHttpRequestPtr Req;
		if (RangeRead)
		{
			RangeRead(Url, First, Last, Finish);                                        // injected (tests)
		}
		else
		{
			Req = FHttpModule::Get().CreateRequest();
			Req->SetVerb(TEXT("GET"));
			Req->SetURL(Url);
			Req->SetHeader(TEXT("Range"), FString::Printf(TEXT("bytes=%llu-%llu"), First, Last));   // always start and end, never a suffix range
			Req->SetHeader(TEXT("Accept-Encoding"), TEXT("identity"));
			Req->SetDelegateThreadPolicy(EHttpRequestDelegateThreadPolicy::CompleteOnHttpThread);
			// A tile request waits on this read: it must not queue behind tile requests.
			// A tile request holds one of the engine's HTTP request slots from the moment the client
			// starts it. A burst of more tile requests than slots, in a moment in which no upstream read runs,
			// leaves these reads without a slot until the silence limit cuts them. Upgrade: when a tile's
			// upstream read has seen no status for 3 s, one worker at a time answers 503, which frees a slot.
			Req->SetPriority(EHttpRequestPriority::Highest);
			// No SetTimeout and no SetActivityTimeout: when an engine timeout fires, the engine logs the URL with its query.
			Req->OnStatusCodeReceived().BindLambda([U](FHttpRequestPtr Q, int32 Code)
			{
				U->Seen = Code;
				++U->Activity;
				if (Code == 200 && Q.IsValid()) { Q->CancelRequest(); }                 // range ignored: do not download the blob
			});
			Req->OnRequestProgress64().BindLambda([U](FHttpRequestPtr, uint64, uint64) { ++U->Activity; });
			Req->OnProcessRequestComplete().BindLambda([U, Finish](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
			{
				// A transfer that fails after the status line, and a cancelled read, report 0.
				const int32 Seen = U->Seen;
				const bool bWhole = bOk && Response.IsValid() && Seen != 200;
				Finish(Seen == 200 ? 200 : (bWhole ? Response->GetResponseCode() : 0), bWhole ? Response->TakeContent() : TArray<uint8>());
			});
			Req->ProcessRequest();                                                      // may complete inside the call (pre-check failure)
		}
		double LastActivity = RunSeconds.load(), CancelledAt = -1.0;
		const double StartedAt = LastActivity;
		uint32 SeenActivity = 0;
		for (;;)
		{
			if (U->Done->Wait(TilesetProxySliceMs)) { OutBody = MoveTemp(U->Body); return U->Status; }
			if (bStopping)
			{
				if (Req.IsValid()) { Req->CancelRequest(); U->Done->Wait(TilesetProxyCancelWaitMs); }   // so that no delegate of ours is left in the HTTP module
				return -1;
			}
			const double Now = RunSeconds.load();
			const uint32 Activity = U->Activity.load();
			if (Activity != SeenActivity) { SeenActivity = Activity; LastActivity = Now; }
			// A silent read is cut before the engine would log its URL. While the game thread is stalled a tile
			// read is cut sooner, and after a long stall every tile read is cut: a purge may wait on it.
			// With a dead blob host a level travel freezes for up to about TilesetProxyHardStallSeconds. Upgrade:
			// on the first cut read of a stall, answer every later tile request of that stall with 503 at once.
			const bool bStall = bTile && Stalled();
			// A tile read whose body keeps trickling is never cut (only silence is), so it holds its worker
			// until a stall. Upgrade: a total limit from a minimum rate. An open's read has a total cap: a 64 MiB index
			// needs about 0.5 MiB/s.
			const bool bCut = Now - LastActivity > (bStall ? TilesetProxyStallSeconds : TilesetProxySilentReadSeconds) || (bTile && HardStalled())
				|| (!bTile && Now - StartedAt > TilesetProxyOpenReadSeconds);
			if (bCut && CancelledAt < 0.0)
			{
				if (Req.IsValid()) { Req->CancelRequest(); }
				CancelledAt = Now;
			}
			if (CancelledAt >= 0.0 && (!Req.IsValid() || Now - CancelledAt > 5.0)) { return 0; }   // the engine promises a completion; a worker is not bet on it
		}
	}

	/** Game thread, every frame: the heartbeat, the open results, then the mint gate. */
	void GameTick()
	{
		BeatAt = RunSeconds.load();
		TArray<TPair<FString, FString>> Results;
		{ FScopeLock Lock(&Mutex); Results = MoveTemp(OpenResults); OpenResults.Reset(); }
		for (const TPair<FString, FString>& Result : Results)
		{
			TArray<FTurboTwinTilesetProxy::FOnOpen> Callbacks;
			OpenWaiters.RemoveAndCopyValue(Result.Key, Callbacks);
			for (const FTurboTwinTilesetProxy::FOnOpen& Callback : Callbacks)
			{
				// Tested per callback: an earlier callback may have called Stop().
				const bool bOk = Result.Value.IsEmpty() && !bStopping;
				Callback(bOk,
					bOk ? FString::Printf(TEXT("http://127.0.0.1:%d/tt3d/%s/tileset.json"), Port, *Result.Key) : FString(),
					bOk ? FString() : (bStopping ? FString(TEXT("the tileset proxy stopped")) : Result.Value));
			}
		}
		if (!bStopping) { PumpMint(); }
	}

	/** Game thread: start at most one mint. */
	// Single-blob mints, one after the other. Upgrade: a batch mint, with a split when a batch fails.
	// A mint starts at the next frame, not inside Open (one frame of latency, once per URL lifetime).
	// That is what keeps a mint out of a garbage-collection purge.
	void PumpMint()
	{
		FString Key, BlobPath;
		uint32 Token = 0;
		{
			FScopeLock Lock(&Mutex);
			const double Now = Clock();
			if (bMintInFlight)
			{
				if (Now - MintStartedAt < TilesetProxyMintTimeoutSeconds) { return; }
				MintFailed(Now);
				bMintInFlight = false;
			}
			if (Now < MintNotBefore) { return; }
			while (MintQueue.Num() > 0 && BlobPath.IsEmpty())
			{
				Key = MintQueue[0];
				MintQueue.RemoveAt(0);
				const TSharedPtr<FTilesetProxyArchive> A = ByKey.FindRef(Key);
				// The one gate every mint passes. A waiter queues its key on every poll, also in the 20 ms after
				// a reply arrived; without the two URL tests each mint would be made twice. The waiter test keeps
				// a still camera from minting: each mint costs a round trip and books the whole blob as egress.
				// The first URL test is the complement of UrlLasts: an open waits for a URL that lasts, so its
				// mint may start while the old URL still serves tiles.
				const bool bWanted = A.IsValid() && A->UrlWaiters > 0 && !A->bRangeIgnored && !UrlLasts(*A, Now)
					&& (A->Url.IsEmpty() || Now - A->UrlMintedAt >= TilesetProxyUrlMinAgeSeconds);
				if (bWanted) { BlobPath = A->BlobPath; }
			}
			if (BlobPath.IsEmpty()) { return; }
			bMintInFlight = true;
			MintStartedAt = Now;
			MintKey = Key;
			Token = ++MintToken;
		}
		const FTurboTwinTilesetProxy::FMintUrl Mint = MintUrl;     // a copy: the callee may call Stop(), which clears the member
		Mint(BlobPath, [Weak = AsWeak(), Key, Token](bool bOk, const FString& Url, double Expires)
		{
			if (TSharedPtr<FTurboTwinTilesetProxyState> S = Weak.Pin()) { S->OnUrl(Key, Token, bOk, Url, Expires); }
		});                                                         // may answer inside the call
	}

	/** The reply of a mint. Safe on any thread; the caller of Open makes it on the game thread. A late or second reply is stored too: it is a valid URL. */
	void OnUrl(const FString& Key, uint32 Token, bool bOk, const FString& Url, double Expires)
	{
		FScopeLock Lock(&Mutex);
		if (bStopping) { return; }
		const double Now = Clock();
		if (bOk && !Url.IsEmpty())
		{
			const TSharedPtr<FTilesetProxyArchive> A = ByKey.FindRef(Key);
			if (A.IsValid())
			{
				// Used until a minute before it expires, and for at least TilesetProxyUrlMinAgeSeconds: no mint
				// replaces it sooner.
				A->Url = Url;
				A->UrlMintedAt = Now;
				A->UrlExpiresAt = Now + FMath::Max((Expires <= 0.0 ? 300.0 : Expires) - 60.0, 30.0);
				MintBackoff = 0.0;
			}
		}
		else if (Token == MintToken && bMintInFlight)
		{
			MintFailed(Now);
		}
		if (Token == MintToken) { bMintInFlight = false; }      // the next game tick pumps again
	}

	/** Lock held: one shared exponential backoff, 2 to 60 s. Waiters are not failed here: each fails at its own deadline. */
	void MintFailed(double Now)
	{
		MintBackoff = FMath::Clamp(MintBackoff * 2.0, 2.0, 60.0);
		MintNotBefore = Now + MintBackoff;
		const TSharedPtr<FTilesetProxyArchive> A = ByKey.FindRef(MintKey);
		if (A.IsValid() && A->UrlWaiters > 0) { MintQueue.AddUnique(MintKey); }
		UE_LOG(LogTurboTwinTilesetProxy, Warning, TEXT("Could not mint a read URL for %s; the next mint waits %.1f s."),
			A.IsValid() ? *A->BlobPath : TEXT("a closed archive"), MintBackoff);
	}

	/**
	 * Game thread. An open archive whose read URL does not last (see UrlLasts) is not answered inside the call: it
	 * goes through the open queue, which only fetches a URL for it. The caller requests the root file inside
	 * OnOpen, and in a long first frame a root request that still needed a mint would fail by the stall rule.
	 */
	void Open(const FString& BlobPath, int64 SizeBytes, FTurboTwinTilesetProxy::FOnOpen OnOpen)
	{
		if (SizeBytes <= 0) { OnOpen(false, FString(), TEXT("file row has no size")); return; }
		FString StartError;
		if (!EnsureStarted(StartError)) { OnOpen(false, FString(), StartError); return; }
		bool bInline = false, bStartWorker = false;
		FString InlineUrl, InlineError;
		{
			FScopeLock Lock(&Mutex);
			TSharedPtr<FTilesetProxyArchive> A = ByBlobPath.FindRef(BlobPath);
			if (A.IsValid() && A->bRangeIgnored)
			{
				bInline = true;
				InlineError = TEXT("the blob host ignores range requests");
			}
			else if (A.IsValid() && A->bReady && UrlLasts(*A, Clock()))
			{
				bInline = true;
				InlineUrl = FString::Printf(TEXT("http://127.0.0.1:%d/tt3d/%s/tileset.json"), Port, *A->Key);
			}
			else
			{
				if (!A.IsValid())
				{
					A = MakeShared<FTilesetProxyArchive>(BlobPath, FString::FromInt(int32(++NextKey)), uint64(SizeBytes));
					ByBlobPath.Add(A->BlobPath, A);
					ByKey.Add(A->Key, A);
				}
				// Waiters are keyed by the archive key, not the blob path: a failed open and a new Open of the
				// same blob in one frame cannot mix their callbacks.
				const bool bQueued = OpenWaiters.Contains(A->Key);
				OpenWaiters.FindOrAdd(A->Key).Add(MoveTemp(OnOpen));
				if (!bQueued)
				{
					OpenQueue.Add(A);
					if (OpenWorkers < TilesetProxyMaxOpens) { ++OpenWorkers; bStartWorker = true; }
				}
			}
		}
		if (bInline)
		{
			OnOpen(InlineError.IsEmpty(), InlineUrl, InlineError);      // may destroy the proxy: nothing below touches a member
			return;
		}
		if (bStartWorker) { Pool->AddQueuedWork(new FTilesetProxyWork([Self = AsShared()]() { Self->OpenLoop(); })); }
	}

	/**
	 * Worker: open archives from the queue until it is empty. An open is exempt from the stall rule: nothing
	 * waits on it, and a long frame right after Open must not fail it.
	 */
	// An open whose read URL does not come within TilesetProxyReadDeadlineSeconds fails with a clear error, also
	// when the reason is a frame of that length right after Open. Upgrade: count only time in which the game
	// thread ran.
	void OpenLoop()
	{
		for (;;)
		{
			TSharedPtr<FTilesetProxyArchive> A;
			bool bWasReady = false;
			{
				FScopeLock Lock(&Mutex);
				if (bStopping || OpenQueue.Num() == 0) { --OpenWorkers; return; }           // same lock as the test in Open: no open is left behind
				A = OpenQueue[0];
				OpenQueue.RemoveAt(0);
				bWasReady = A->bReady;
			}
			TurboTwin3tz::FIndex Index;
			FString Why;
			bool bOk = false;
			if (bWasReady)                                                                  // an open archive: only a read URL that lasts is needed
			{
				FString Url;
				double MintedAt = 0.0;
				const int32 UrlCode = WaitForUrl(*A, RunSeconds.load() + TilesetProxyReadDeadlineSeconds, /*bTile*/ false, Url, MintedAt);
				bOk = UrlCode == 0;
				if (!bOk) { Why = FString::Printf(TEXT("could not get a read URL (status %d)"), UrlCode); }
			}
			else
			{
				bOk = ReadIndex(*A, Index, Why);
			}
			if (bOk)
			{
				UE_LOG(LogTurboTwinTilesetProxy, Log, TEXT("Opened tileset archive %s."), *A->BlobPath);
			}
			else if (!bStopping)                                                            // a stop is not a failed open
			{
				UE_LOG(LogTurboTwinTilesetProxy, Warning, TEXT("Could not open tileset archive %s: %s"), *A->BlobPath, *Why);
			}
			FScopeLock Lock(&Mutex);
			if (bOk && !bWasReady) { A->Index = MoveTemp(Index); A->bReady = true; }
			// A failed first open is forgotten, so a later Open tries again under a new key. Two archives stay:
			// one that is open, and one whose blob host ignored a range read (it must never be read again).
			if (!bOk && !bWasReady && !A->bRangeIgnored) { ByBlobPath.Remove(A->BlobPath); ByKey.Remove(A->Key); }
			OpenResults.Emplace(A->Key, bOk ? FString() : Why);
		}
	}

	/** Worker: read the end of the archive, and once or twice more of it when the index starts before that. */
	bool ReadIndex(FTilesetProxyArchive& A, TurboTwin3tz::FIndex& OutIndex, FString& OutError)
	{
		uint64 From = A.Size - FMath::Min<uint64>(uint64(TurboTwin3tz::TailBytes), A.Size);
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			TArray<uint8> Bytes;
			const int32 Status = ReadRange(A, From, A.Size - 1, /*bTile*/ false, Bytes);
			if (Status != 206)
			{
				OutError = FString::Printf(TEXT("could not read the archive index (status %d)"), Status);
				return false;
			}
			uint64 NeedFrom = 0;
			const TurboTwin3tz::EParse Parsed = TurboTwin3tz::ParseTail(Bytes, From, OutIndex, NeedFrom, OutError);
			if (Parsed == TurboTwin3tz::EParse::Ok) { return true; }
			if (Parsed == TurboTwin3tz::EParse::Error) { return false; }
			if (NeedFrom >= From || A.Size - NeedFrom > uint64(TurboTwin3tz::MaxEntrySpan))
			{
				OutError = TEXT("the archive index is too large");
				return false;
			}
			From = NeedFrom;
		}
		OutError = TEXT("the archive index needs too many reads");
		return false;
	}

	/**
	 * Game thread. Idempotent. Workers end within one slice once bStopping is set; the accept thread stays for a
	 * short grace. Nothing this waits for needs the game thread.
	 */
	void Shutdown()
	{
		if (bStopping.exchange(true)) { return; }                                           // a second call, on any thread, does nothing
		check(IsInGameThread());                                                            // every member of the class is game thread only
		const TSharedRef<FTurboTwinTilesetProxyState> Keep = AsShared();                    // a callback below may destroy the proxy
		FTSTicker::RemoveTicker(Ticker);                                                    // safe from inside the tick
		if (AcceptThread)
		{
			AcceptThread->Kill(true);                                                       // returns after the grace
			delete AcceptThread;
			AcceptThread = nullptr;
			UE_LOG(LogTurboTwinTilesetProxy, Log, TEXT("The tileset proxy on 127.0.0.1:%d stopped."), Port);
		}
		if (Listen) { Sockets->DestroySocket(Listen); Listen = nullptr; }                   // after the join: no thread uses it
		if (Pool) { Pool->Destroy(); delete Pool; Pool = nullptr; }                         // abandons queued work, joins the workers
		{ FScopeLock Lock(&Mutex); ByBlobPath.Empty(); ByKey.Empty(); OpenQueue.Empty(); OpenResults.Empty(); MintQueue.Empty(); }
		MintUrl = nullptr;                                                                  // before the callbacks: nothing below touches a member
		TMap<FString, TArray<FTurboTwinTilesetProxy::FOnOpen>> Waiters = MoveTemp(OpenWaiters);
		OpenWaiters.Reset();
		for (const TPair<FString, TArray<FTurboTwinTilesetProxy::FOnOpen>>& Pair : Waiters)
		{
			for (const FTurboTwinTilesetProxy::FOnOpen& Callback : Pair.Value) { Callback(false, FString(), TEXT("the tileset proxy stopped")); }
		}
	}
};

FTurboTwinTilesetProxy::FTurboTwinTilesetProxy(FMintUrl InMintUrl)
	: State(MakeShared<FTurboTwinTilesetProxyState>())
{
	State->MintUrl = MoveTemp(InMintUrl);
}

FTurboTwinTilesetProxy::~FTurboTwinTilesetProxy()
{
	Stop();
}

const TCHAR* FTurboTwinTilesetProxy::GetSecretHeaderName()
{
	return TEXT("x-tt-tileset-key");
}

const FString& FTurboTwinTilesetProxy::GetSecret() const
{
	return State->Secret;
}

void FTurboTwinTilesetProxy::Open(const FString& BlobPath, int64 SizeBytes, FOnOpen OnOpen)
{
	State->Open(BlobPath, SizeBytes, MoveTemp(OnOpen));
}

void FTurboTwinTilesetProxy::Stop()
{
	State->Shutdown();
}

void FTurboTwinTilesetProxy::SetRangeRead(FRangeRead InRangeRead)
{
	State->RangeRead = MoveTemp(InRangeRead);
}

void FTurboTwinTilesetProxy::SetClock(TFunction<double()> InClock)
{
	State->Clock = MoveTemp(InClock);
}
