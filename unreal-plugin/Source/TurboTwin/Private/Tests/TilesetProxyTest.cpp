// Copyright 2026 Arvikasoft.

#include "System/TurboTwinTilesetProxy.h"
#include "Misc/AutomationTest.h"
#include "Tileset3tzFixture.inl"
#include "Async/Async.h"
#include "SocketSubsystem.h"
#include "Sockets.h"
#include "IPAddress.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/ScopeLock.h"

#include <atomic>

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTilesetProxyRoundTripTest, "TurboTwin.Runtime.TilesetProxy.RoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTilesetProxyHttpRangeReadTest, "TurboTwin.Runtime.TilesetProxy.HttpRangeRead",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

namespace
{
	// Layout of Tileset3tzFixture::Archive (see the fixture file): tileset.json is the first entry, 98 bytes
	// with its local header, and its 56 bytes of data start at offset 42.
	constexpr int32 TilesetProxyTestArchiveSize = static_cast<int32>(UE_ARRAY_COUNT(Tileset3tzFixture::Archive));
	constexpr int32 TilesetProxyTestTilesetDataAt = 42;
	constexpr int32 TilesetProxyTestTilesetDataSize = 56;
	static_assert(TilesetProxyTestArchiveSize == 575, "The ranges this test expects are those of the 575-byte fixture.");

	/** Longest wait for something that needs frames (an open, a mint). */
	constexpr double TilesetProxyTestFrameCapSeconds = 20.0;

	enum class ETilesetProxyTestMode : uint8
	{
		/** The fake range read answers inside the call with the fixture's bytes. */
		Serve,
		/** It keeps OnDone and does not answer. */
		Hold,
		/** It answers 403 once, then serves. */
		Refuse
	};

	/** Bytes as text (the test's requests and replies are UTF-8). */
	FString TilesetProxyTestText(const TArray<uint8>& Bytes)
	{
		if (Bytes.Num() == 0)
		{
			return FString();
		}
		const FUTF8ToTCHAR Conv((const ANSICHAR*)Bytes.GetData(), Bytes.Num());
		return FString::ConstructFromPtrSize(Conv.Get(), Conv.Length());
	}

	bool TilesetProxyTestBytesAre(const TArray<uint8>& Bytes, const ANSICHAR* Expected)
	{
		const int32 Len = FCStringAnsi::Strlen(Expected);
		return Bytes.Num() == Len && FMemory::Memcmp(Bytes.GetData(), Expected, static_cast<SIZE_T>(Len)) == 0;
	}

	/** Sleeps until @p IsDone or the cap. It ticks nothing: inside a latent Update this is a blocked game thread. */
	bool TilesetProxyTestWaitFor(TFunctionRef<bool()> IsDone, double Seconds)
	{
		const double Deadline = FPlatformTime::Seconds() + Seconds;
		while (!IsDone())
		{
			if (FPlatformTime::Seconds() > Deadline)
			{
				return false;
			}
			FPlatformProcess::Sleep(0.005f);
		}
		return true;
	}

	/** Writes all of @p Data to a socket; false when the peer went away or does not read. */
	bool TilesetProxyTestSend(FSocket& Socket, const uint8* Data, int32 Num)
	{
		int32 Sent = 0;
		while (Sent < Num)
		{
			int32 Wrote = 0;
			if (!Socket.Wait(ESocketWaitConditions::WaitForWrite, FTimespan::FromSeconds(5.0)) || !Socket.Send(Data + Sent, Num - Sent, Wrote) || Wrote <= 0)
			{
				return false;
			}
			Sent += Wrote;
		}
		return true;
	}

	/** What the fake mint and the fake range read share. It holds no proxy, so the proxy may hold it. */
	struct FTilesetProxyTestFakes
	{
		std::atomic<int32> Mints{0};
		std::atomic<double> Now{1000.0};
		std::atomic<ETilesetProxyTestMode> Mode{ETilesetProxyTestMode::Serve};
		FCriticalSection Mutex;
		/** Under Mutex. */
		TArray<FTurboTwinTilesetProxy::FOnRange> HeldReads;
		/** Game thread only: the time each mint was asked for, and its reply. */
		TArray<TPair<double, FTurboTwinTilesetProxy::FOnUrl>> HeldMints;
		/** Game thread only: the URL every mint answers; empty = a new fake URL per mint. */
		FString BlobUrl;

		/** The fake mint (game thread): counts and keeps the reply. A late answer is the real shape. */
		void Mint(FTurboTwinTilesetProxy::FOnUrl OnDone)
		{
			++Mints;
			HeldMints.Emplace(FPlatformTime::Seconds(), MoveTemp(OnDone));
		}

		/** Game thread, every frame of a step that runs over frames: answer each kept mint once it is 0.1 s old. */
		void AnswerMints()
		{
			const double Old = FPlatformTime::Seconds() - 0.1;
			for (int32 i = HeldMints.Num() - 1; i >= 0; --i)
			{
				if (HeldMints[i].Key <= Old)
				{
					const FTurboTwinTilesetProxy::FOnUrl OnDone = MoveTemp(HeldMints[i].Value);
					HeldMints.RemoveAt(i);
					// Built at run time: no URL with a query is in this file. 120 s = valid for 60 s in the proxy.
					const FString FakeUrl = FString::Printf(TEXT("%s://blobs.invalid/archive.3tz?mint=%d"), TEXT("https"), Mints.load());
					OnDone(true, BlobUrl.IsEmpty() ? FakeUrl : BlobUrl, 120.0);
				}
			}
		}

		/** The fake range read (any thread). */
		void RangeRead(uint64 First, uint64 Last, FTurboTwinTilesetProxy::FOnRange OnDone)
		{
			ETilesetProxyTestMode Expected = ETilesetProxyTestMode::Refuse;
			if (Mode.compare_exchange_strong(Expected, ETilesetProxyTestMode::Serve))
			{
				OnDone(403, TArray<uint8>());
				return;
			}
			if (Mode.load() == ETilesetProxyTestMode::Hold)
			{
				FScopeLock Lock(&Mutex);
				HeldReads.Add(MoveTemp(OnDone));
				return;
			}
			if (First > Last || Last >= static_cast<uint64>(TilesetProxyTestArchiveSize))
			{
				OnDone(416, TArray<uint8>());
				return;
			}
			OnDone(206, TArray<uint8>(Tileset3tzFixture::Archive + First, static_cast<int32>(Last - First + 1)));
		}

		int32 HeldReadCount()
		{
			FScopeLock Lock(&Mutex);
			return HeldReads.Num();
		}
	};

	/** The result of one Open. */
	struct FTilesetProxyTestOpen
	{
		int32 Calls = 0;
		bool bOk = false;
		FString Url;
		FString Error;
	};

	/** The result of one GET by the engine's HTTP client. Its fields are written before bDone is set. */
	struct FTilesetProxyTestGet
	{
		std::atomic<bool> bDone{false};
		int32 Code = 0;
		TArray<uint8> Body;
		FString CacheControl;

		/** The status, 0 for no answer, -1 while the request runs. */
		int32 DoneCode() const
		{
			return bDone ? Code : -1;
		}
	};

	/**
	 * A GET as the tile client makes it: the engine's HTTP client, completed on the HTTP thread, so it ends
	 * while the game thread is blocked. The completion captures only its own result, never the proxy: the
	 * last reference to the proxy must be dropped on the game thread.
	 */
	TSharedRef<FTilesetProxyTestGet> TilesetProxyTestGet(const FString& Url, const FString& SecretValue)
	{
		TSharedRef<FTilesetProxyTestGet> Result = MakeShared<FTilesetProxyTestGet>();
		const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
		Request->SetVerb(TEXT("GET"));
		Request->SetURL(Url);
		if (!SecretValue.IsEmpty())
		{
			Request->SetHeader(FTurboTwinTilesetProxy::GetSecretHeaderName(), SecretValue);
		}
		Request->SetDelegateThreadPolicy(EHttpRequestDelegateThreadPolicy::CompleteOnHttpThread);
		Request->OnProcessRequestComplete().BindLambda([Result](FHttpRequestPtr, FHttpResponsePtr Response, bool bProcessed)
		{
			if (bProcessed && Response.IsValid())
			{
				Result->Code = Response->GetResponseCode();
				Result->Body = Response->GetContent();
				Result->CacheControl = Response->GetHeader(TEXT("Cache-Control"));
			}
			Result->bDone = true;
		});
		Request->ProcessRequest();
		return Result;
	}

	/**
	 * A raw client: connects to 127.0.0.1:@p Port, sends @p Request and returns the reply up to the close.
	 * @param bInTwoHalves Send the request in two halves 50 ms apart.
	 */
	FString TilesetProxyTestRaw(int32 Port, const FString& Request, bool bInTwoHalves = false)
	{
		ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
		if (!Sockets)
		{
			return FString();
		}
		const FName Protocol = FNetworkProtocolTypes::IPv4;
		const FUniqueSocket Client(Sockets->CreateSocket(NAME_Stream, TEXT("TilesetProxyTest client"), Protocol), FSocketDeleter(Sockets));
		TSharedRef<FInternetAddr> Addr = Sockets->CreateInternetAddr(Protocol);
		bool bValid = false;
		Addr->SetIp(TEXT("127.0.0.1"), bValid);
		Addr->SetPort(Port);
		if (!Client || !bValid || !Client->Connect(*Addr))
		{
			return FString();
		}
		const FTCHARToUTF8 Utf8(*Request);
		const uint8* Data = (const uint8*)Utf8.Get();
		const int32 FirstPart = bInTwoHalves ? Utf8.Length() / 2 : Utf8.Length();
		if (!TilesetProxyTestSend(*Client, Data, FirstPart))
		{
			return FString();
		}
		if (bInTwoHalves)
		{
			FPlatformProcess::Sleep(0.05f);
			if (!TilesetProxyTestSend(*Client, Data + FirstPart, Utf8.Length() - FirstPart))
			{
				return FString();
			}
		}
		TArray<uint8> Reply;
		uint8 Chunk[1024];
		const double Deadline = FPlatformTime::Seconds() + 10.0;
		while (FPlatformTime::Seconds() < Deadline)
		{
			if (!Client->Wait(ESocketWaitConditions::WaitForRead, FTimespan::FromMilliseconds(100.0)))
			{
				continue;
			}
			int32 Read = 0;
			if (!Client->Recv(Chunk, static_cast<int32>(sizeof(Chunk)), Read))
			{
				break;      // the proxy closed the connection: the reply is whole
			}
			Reply.Append(Chunk, Read);
		}
		return TilesetProxyTestText(Reply);
	}

	/**
	 * A small blob host on 127.0.0.1: one thread that accepts, reads one request, records its Range and
	 * Accept-Encoding lines, answers 206 with those bytes of the fixture (or 200 with all of them), and closes.
	 */
	struct FTilesetProxyTestBlobHost
	{
		ISocketSubsystem* Sockets = nullptr;
		FSocket* Listen = nullptr;
		int32 Port = 0;
		std::atomic<bool> bStop{false};
		/** Answer 200 with the whole blob, as a host that ignores range requests. */
		std::atomic<bool> bIgnoreRange{false};
		std::atomic<int32> Hits{0};
		FCriticalSection Mutex;
		/** Under Mutex: the value of the Range line of each request, in order. */
		TArray<FString> Ranges;
		/** Under Mutex: the value of the Accept-Encoding line of each request, in order. */
		TArray<FString> Encodings;
		TFuture<void> Thread;

		~FTilesetProxyTestBlobHost()
		{
			Stop();
		}

		bool Start()
		{
			const FName Protocol = FNetworkProtocolTypes::IPv4;
			Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
			Listen = Sockets ? Sockets->CreateSocket(NAME_Stream, TEXT("TilesetProxyTest blob host"), Protocol) : nullptr;
			if (!Listen)
			{
				return false;
			}
			TSharedRef<FInternetAddr> Addr = Sockets->CreateInternetAddr(Protocol);
			bool bValid = false;
			Addr->SetIp(TEXT("127.0.0.1"), bValid);
			Addr->SetPort(0);
			// Non-blocking, so that an Accept after the connection vanished returns null and Stop() can join the thread.
			if (!bValid || !Listen->Bind(*Addr) || !Listen->Listen(8) || !Listen->SetNonBlocking(true))
			{
				return false;
			}
			Port = Listen->GetPortNo();
			if (Port <= 0)
			{
				return false;
			}
			Thread = Async(EAsyncExecution::Thread, [this]() { Run(); });
			return true;
		}

		/** Ends the thread, waits for it, then closes the listen socket. */
		void Stop()
		{
			bStop = true;
			if (Thread.IsValid())
			{
				Thread.Wait();
				Thread = TFuture<void>();
			}
			if (Listen)
			{
				Sockets->DestroySocket(Listen);
				Listen = nullptr;
			}
		}

		void Run()
		{
			while (!bStop)
			{
				bool bPending = false;
				if (!Listen->WaitForPendingConnection(bPending, FTimespan::FromMilliseconds(50.0)))
				{
					FPlatformProcess::Sleep(0.01f);
					continue;
				}
				if (!bPending)
				{
					continue;
				}
				const FUniqueSocket Conn(Listen->Accept(TEXT("TilesetProxyTest blob host connection")), FSocketDeleter(Sockets));
				if (Conn)
				{
					Answer(*Conn);
				}
			}
		}

		void Answer(FSocket& Conn)
		{
			TArray<uint8> Head;
			uint8 Chunk[1024];
			bool bWhole = false;
			const double Deadline = FPlatformTime::Seconds() + 5.0;
			while (!bWhole)
			{
				if (bStop || FPlatformTime::Seconds() > Deadline)
				{
					return;
				}
				if (!Conn.Wait(ESocketWaitConditions::WaitForRead, FTimespan::FromMilliseconds(50.0)))
				{
					continue;
				}
				int32 Read = 0;
				if (!Conn.Recv(Chunk, static_cast<int32>(sizeof(Chunk)), Read))
				{
					return;
				}
				Head.Append(Chunk, Read);
				bWhole = Head.Num() >= 4 && FMemory::Memcmp(Head.GetData() + Head.Num() - 4, "\r\n\r\n", 4) == 0;
			}

			TArray<FString> Lines;
			TilesetProxyTestText(Head).ParseIntoArray(Lines, TEXT("\r\n"), true);
			FString Range;
			FString Encoding;
			for (const FString& Line : Lines)
			{
				FString Name;
				FString Value;
				if (!Line.Split(TEXT(":"), &Name, &Value))
				{
					continue;
				}
				if (Name.Equals(TEXT("range"), ESearchCase::IgnoreCase))
				{
					Range = Value.TrimStartAndEnd();
				}
				else if (Name.Equals(TEXT("accept-encoding"), ESearchCase::IgnoreCase))
				{
					// Every such line counts: the HTTP library could add one of its own.
					Encoding += Value.TrimStartAndEnd() + TEXT(" ");
				}
			}
			{
				FScopeLock Lock(&Mutex);
				Ranges.Add(Range);
				Encodings.Add(Encoding);
			}
			++Hits;

			// "bytes=<first>-<last>"; anything else is answered as the whole blob.
			const int64 Size = TilesetProxyTestArchiveSize;
			int64 First = 0;
			int64 Last = Size - 1;
			FString FirstText;
			FString LastText;
			const bool bRange = !bIgnoreRange && Range.StartsWith(TEXT("bytes="), ESearchCase::CaseSensitive)
				&& Range.RightChop(6).Split(TEXT("-"), &FirstText, &LastText);
			if (bRange)
			{
				Last = FMath::Clamp<int64>(FCString::Atoi64(*LastText), 0, Size - 1);
				First = FMath::Clamp<int64>(FCString::Atoi64(*FirstText), 0, Last);
			}
			const FString HeadText = bRange
				? FString::Printf(TEXT("HTTP/1.1 206 Partial Content\r\nContent-Range: bytes %lld-%lld/%lld\r\nContent-Length: %lld\r\nConnection: close\r\n\r\n"),
					First, Last, Size, Last - First + 1)
				: FString::Printf(TEXT("HTTP/1.1 200 OK\r\nContent-Length: %lld\r\nConnection: close\r\n\r\n"), Size);
			const FTCHARToUTF8 Utf8(*HeadText);
			// The proxy cancels a 200, so a failed send is not an error here.
			if (TilesetProxyTestSend(Conn, (const uint8*)Utf8.Get(), Utf8.Length()))
			{
				TilesetProxyTestSend(Conn, Tileset3tzFixture::Archive + First, static_cast<int32>(Last - First + 1));
			}
		}
	};

	/** What the steps of one test share. Every member is used on the game thread only. */
	struct FTilesetProxyTestContext
	{
		explicit FTilesetProxyTestContext(FAutomationTestBase* InTest)
			: Test(InTest)
			, Fakes(MakeShared<FTilesetProxyTestFakes>())
			, Proxy(MakeShared<FTurboTwinTilesetProxy>([InFakes = Fakes](const FString&, FTurboTwinTilesetProxy::FOnUrl OnDone) { InFakes->Mint(MoveTemp(OnDone)); }))
		{
		}

		FAutomationTestBase* Test;
		TSharedRef<FTilesetProxyTestFakes> Fakes;
		TSharedRef<FTurboTwinTilesetProxy> Proxy;
		/** Only in the test of the built-in range read. */
		TSharedPtr<FTilesetProxyTestBlobHost> Host;
		/** From the first OnOpen. */
		FString TilesetUrl;
		int32 Port = 0;
		/** An earlier step failed in a way that makes the later ones pointless; the last step still stops the proxy. */
		bool bAbort = false;

		// Scratch of the step that runs.
		int32 Stage = 0;
		double StageAt = 0.0;
		int32 Mark = 0;
		TSharedPtr<FTilesetProxyTestOpen> Opened;
		TSharedPtr<FTilesetProxyTestGet> Pending;
		/** The step sent its GET once more after a 503 (TilesetProxyTestAskAgain). */
		bool bAskedAgain = false;

		void Enter(int32 NewStage)
		{
			Stage = NewStage;
			StageAt = FPlatformTime::Seconds();
		}

		double InStage() const
		{
			return FPlatformTime::Seconds() - StageAt;
		}

		/** Every step ends with this, so the next one starts in stage 0 with its own clock. */
		bool Done()
		{
			bAskedAgain = false;
			Enter(0);
			return true;
		}

		bool Abort(const TCHAR* Why)
		{
			Test->AddError(Why);
			bAbort = true;
			return Done();
		}

		TSharedRef<FTilesetProxyTestOpen> Open(const TCHAR* BlobPath)
		{
			TSharedRef<FTilesetProxyTestOpen> Result = MakeShared<FTilesetProxyTestOpen>();
			Proxy->Open(BlobPath, TilesetProxyTestArchiveSize, [Result](bool bOk, const FString& Url, const FString& Error)
			{
				++Result->Calls;
				Result->bOk = bOk;
				Result->Url = Url;
				Result->Error = Error;
			});
			return Result;
		}

		FString EntryUrl(const TCHAR* Key, const TCHAR* Entry) const
		{
			return FString::Printf(TEXT("http://127.0.0.1:%d/tt3d/%s/%s"), Port, Key, Entry);
		}

		/** A GET of an entry of the first archive, with the secret. */
		TSharedRef<FTilesetProxyTestGet> Get(const TCHAR* Entry) const
		{
			return TilesetProxyTestGet(EntryUrl(TEXT("1"), Entry), Proxy->GetSecret());
		}

		FString HostLine() const
		{
			return FString::Printf(TEXT("Host: 127.0.0.1:%d\r\n"), Port);
		}

		FString SecretLine() const
		{
			return FString::Printf(TEXT("%s: %s\r\n"), FTurboTwinTilesetProxy::GetSecretHeaderName(), *Proxy->GetSecret());
		}

		/** @param Lines Header lines, each with its CRLF. */
		FString Request(const TCHAR* Method, const TCHAR* Target, const FString& Lines) const
		{
			return FString::Printf(TEXT("%s %s HTTP/1.1\r\n%s\r\n"), Method, Target, *Lines);
		}

		/** Sends a raw request and checks how the reply starts. Returns the reply. */
		FString ExpectRaw(const TCHAR* What, const FString& RawRequest, const TCHAR* ReplyStart, bool bInTwoHalves = false) const
		{
			const FString Reply = TilesetProxyTestRaw(Port, RawRequest, bInTwoHalves);
			Test->TestTrue(FString::Printf(TEXT("%s (the reply starts with \"%s\")"), What, *Reply.Left(12)), Reply.StartsWith(ReplyStart, ESearchCase::CaseSensitive));
			return Reply;
		}
	};

	/** One step of a test: a latent command that runs a function every frame until it returns true. */
	class FTilesetProxyTestStep : public IAutomationLatentCommand
	{
	public:
		explicit FTilesetProxyTestStep(TFunction<bool()> InBody)
			: Body(MoveTemp(InBody))
		{
		}

		virtual bool Update() override
		{
			return Body();
		}

	private:
		TFunction<bool()> Body;
	};

	/** Over frames, stage 0 of the step that follows an Open: wait until OnOpen ran. True when it did. */
	bool TilesetProxyTestOpenRan(FTilesetProxyTestContext& Ctx, bool& bOutGiveUp)
	{
		bOutGiveUp = false;
		if (Ctx.Opened->Calls > 0)
		{
			return true;
		}
		bOutGiveUp = Ctx.InStage() > TilesetProxyTestFrameCapSeconds;
		return false;
	}

	/** Over frames: wait until the pending GET is done. True when it is. */
	bool TilesetProxyTestGetRan(FTilesetProxyTestContext& Ctx, bool& bOutGiveUp)
	{
		bOutGiveUp = false;
		if (Ctx.Pending->bDone)
		{
			return true;
		}
		bOutGiveUp = Ctx.InStage() > TilesetProxyTestFrameCapSeconds;
		return false;
	}

	/**
	 * A request that waits for a mint is answered 503 when one editor frame in that wait runs over 2 s: the stall
	 * rule runs on the proxy's real run time, which SetClock does not move. Send the same GET once more. The first
	 * mint's reply is stored, so the mint counts stay. True when it was sent.
	 */
	bool TilesetProxyTestAskAgain(FTilesetProxyTestContext& Ctx, const TCHAR* Entry)
	{
		if (Ctx.Pending->DoneCode() != 503 || Ctx.bAskedAgain)
		{
			return false;
		}
		Ctx.bAskedAgain = true;
		Ctx.Pending = Ctx.Get(Entry);
		Ctx.Enter(Ctx.Stage);
		return true;
	}

	/** Round trip, step 1 (over frames): the open, and no second mint for it. */
	bool TilesetProxyTestRoundTripOpen(FTilesetProxyTestContext& Ctx)
	{
		FAutomationTestBase& Test = *Ctx.Test;
		Ctx.Fakes->AnswerMints();
		if (Ctx.Stage == 0)
		{
			bool bGiveUp = false;
			if (!TilesetProxyTestOpenRan(Ctx, bGiveUp))
			{
				return bGiveUp ? Ctx.Abort(TEXT("OnOpen did not run within 20 s.")) : false;
			}
			Test.TestTrue(FString::Printf(TEXT("The archive opens (%s)."), *Ctx.Opened->Error), Ctx.Opened->bOk);
			Test.TestEqual(TEXT("OnOpen runs once."), Ctx.Opened->Calls, 1);
			const FString UrlStart = TEXT("http://127.0.0.1:");
			Test.TestTrue(TEXT("The tileset URL is on the loopback address."), Ctx.Opened->Url.StartsWith(UrlStart, ESearchCase::CaseSensitive));
			Test.TestTrue(TEXT("The first archive has key 1."), Ctx.Opened->Url.EndsWith(TEXT("/tt3d/1/tileset.json"), ESearchCase::CaseSensitive));
			Ctx.TilesetUrl = Ctx.Opened->Url;
			Ctx.Port = FCString::Atoi(*Ctx.TilesetUrl.RightChop(UrlStart.Len()));
			if (!Ctx.Opened->bOk || Ctx.Port <= 0)
			{
				return Ctx.Abort(TEXT("No tileset URL: the later steps are skipped."));
			}
			Ctx.Enter(1);
			return false;
		}
		if (Ctx.InStage() < 0.3)
		{
			return false;
		}
		// The waiter queued its key on every poll while the mint was in flight; a second mint is the double-mint fault.
		Test.TestEqual(TEXT("The open minted one read URL."), Ctx.Fakes->Mints.load(), 1);
		return Ctx.Done();
	}

	/** Round trip, step 2 (one Update: the game thread is blocked for all of it). */
	bool TilesetProxyTestRoundTripBlocked(FTilesetProxyTestContext& Ctx)
	{
		if (Ctx.bAbort)
		{
			return true;
		}
		FAutomationTestBase& Test = *Ctx.Test;
		const FString Secret = Ctx.Proxy->GetSecret();
		// A wrong secret of the right length, made at run time.
		FString WrongSecret = Secret;
		WrongSecret[0] = WrongSecret[0] == TEXT('0') ? TEXT('1') : TEXT('0');

		// Tiles are served while the game thread does not tick.
		TArray<TSharedRef<FTilesetProxyTestGet>> Gets;
		Gets.Add(TilesetProxyTestGet(Ctx.EntryUrl(TEXT("1"), TEXT("tileset.json")), FString()));
		Gets.Add(TilesetProxyTestGet(Ctx.EntryUrl(TEXT("1"), TEXT("tileset.json")), WrongSecret));
		Gets.Add(Ctx.Get(TEXT("tileset.json")));
		Gets.Add(Ctx.Get(TEXT("content/r_0.glb")));
		Gets.Add(Ctx.Get(TEXT("content/r.glb")));
		Gets.Add(Ctx.Get(TEXT("content/none.glb")));
		Gets.Add(TilesetProxyTestGet(Ctx.EntryUrl(TEXT("7"), TEXT("tileset.json")), Secret));
		const bool bAllDone = TilesetProxyTestWaitFor([&Gets]()
		{
			for (const TSharedRef<FTilesetProxyTestGet>& Each : Gets)
			{
				if (!Each->bDone)
				{
					return false;
				}
			}
			return true;
		}, 10.0);
		Test.TestTrue(TEXT("Seven requests are answered while the game thread is blocked."), bAllDone);
		Test.TestEqual(TEXT("A request without the secret header is refused."), Gets[0]->DoneCode(), 403);
		Test.TestEqual(TEXT("A request with a wrong secret is refused."), Gets[1]->DoneCode(), 403);
		Test.TestEqual(TEXT("tileset.json is served."), Gets[2]->DoneCode(), 200);
		if (Gets[2]->DoneCode() == 200)
		{
			Test.TestTrue(TEXT("tileset.json is the entry's bytes, untouched."), Gets[2]->Body.Num() == TilesetProxyTestTilesetDataSize
				&& FMemory::Memcmp(Gets[2]->Body.GetData(), Tileset3tzFixture::Archive + TilesetProxyTestTilesetDataAt, TilesetProxyTestTilesetDataSize) == 0);
			Test.TestEqual(TEXT("A tile answer is not cached."), Gets[2]->CacheControl, FString(TEXT("no-store")));
		}
		Test.TestEqual(TEXT("content/r_0.glb is served."), Gets[3]->DoneCode(), 200);
		Test.TestTrue(TEXT("content/r_0.glb gives its own bytes."), Gets[3]->bDone && TilesetProxyTestBytesAre(Gets[3]->Body, "abc"));
		Test.TestEqual(TEXT("content/r.glb is served."), Gets[4]->DoneCode(), 200);
		Test.TestTrue(TEXT("content/r.glb gives its own bytes."), Gets[4]->bDone && TilesetProxyTestBytesAre(Gets[4]->Body, "glTFroot"));
		Test.TestEqual(TEXT("An entry that is not in the archive is not found."), Gets[5]->DoneCode(), 404);
		Test.TestEqual(TEXT("A key that is not open is not found."), Gets[6]->DoneCode(), 404);
		Test.TestEqual(TEXT("Serving tiles mints nothing."), Ctx.Fakes->Mints.load(), 1);

		// The request parser, with a raw client.
		const TCHAR* Tileset = TEXT("/tt3d/1/tileset.json");
		const FString Usual = Ctx.HostLine() + Ctx.SecretLine();
		Ctx.ExpectRaw(TEXT("Garbage is a bad request."), TEXT("garbage\r\n\r\n"), TEXT("HTTP/1.1 400"));
		Ctx.ExpectRaw(TEXT("A request that arrives in two parts is served."), Ctx.Request(TEXT("GET"), Tileset, Usual), TEXT("HTTP/1.1 200"), /*bInTwoHalves*/ true);
		Ctx.ExpectRaw(TEXT("The secret header's name is matched without case."),
			Ctx.Request(TEXT("GET"), Tileset, Ctx.HostLine() + FString::Printf(TEXT("X-TT-Tileset-Key: %s\r\n"), *Secret)), TEXT("HTTP/1.1 200"));
		const FString Encoded = Ctx.ExpectRaw(TEXT("A percent-encoded path with a query is served."),
			Ctx.Request(TEXT("GET"), TEXT("/tt3d/1/content/r%5F0.glb?v=1"), Usual), TEXT("HTTP/1.1 200"));
		Test.TestTrue(TEXT("The decoded path names content/r_0.glb."), Encoded.EndsWith(TEXT("\r\n\r\nabc"), ESearchCase::CaseSensitive));
		Ctx.ExpectRaw(TEXT("A path that decodes to a control character names no entry."),
			Ctx.Request(TEXT("GET"), TEXT("/tt3d/1/content/r%0A.glb"), Usual), TEXT("HTTP/1.1 404"));
		Ctx.ExpectRaw(TEXT("Two secret lines are refused."), Ctx.Request(TEXT("GET"), Tileset, Usual + Ctx.SecretLine()), TEXT("HTTP/1.1 403"));
		Ctx.ExpectRaw(TEXT("Another host name is refused."), Ctx.Request(TEXT("GET"), Tileset, TEXT("Host: example.test\r\n") + Ctx.SecretLine()), TEXT("HTTP/1.1 403"));
		Ctx.ExpectRaw(TEXT("A request without a Host line is refused."), Ctx.Request(TEXT("GET"), Tileset, Ctx.SecretLine()), TEXT("HTTP/1.1 403"));
		Ctx.ExpectRaw(TEXT("An absolute URL as the target is a bad request."),
			Ctx.Request(TEXT("GET"), *FString::Printf(TEXT("%s://127.0.0.1%s"), TEXT("http"), Tileset), Usual), TEXT("HTTP/1.1 400"));
		Ctx.ExpectRaw(TEXT("A request with a body is a bad request."), Ctx.Request(TEXT("GET"), Tileset, Usual + TEXT("Content-Length: 1\r\n")), TEXT("HTTP/1.1 400"));
		const FString Preflight = Ctx.ExpectRaw(TEXT("A browser's preflight is not allowed."), Ctx.Request(TEXT("OPTIONS"), Tileset, Ctx.HostLine()
			+ FString::Printf(TEXT("Origin: %s://example.test\r\n"), TEXT("http")) + TEXT("Access-Control-Request-Headers: x-tt-tileset-key\r\n")), TEXT("HTTP/1.1 405"));
		Test.TestFalse(TEXT("No answer grants a browser anything."), Preflight.Contains(TEXT("Access-Control-"), ESearchCase::IgnoreCase));

		// The read URL expires. A request that needs a mint while the game thread is blocked ends by itself
		// (the stall rule), and no mint starts.
		Ctx.Fakes->Now = Ctx.Fakes->Now.load() + 600.0;
		const TSharedRef<FTilesetProxyTestGet> NeedsMint = Ctx.Get(TEXT("content/r.glb"));
		Test.TestTrue(TEXT("A request that needs a mint ends while the game thread is blocked."), TilesetProxyTestWaitFor([&NeedsMint]() { return NeedsMint->bDone.load(); }, 8.0));
		Test.TestEqual(TEXT("It is answered 503."), NeedsMint->DoneCode(), 503);
		Test.TestEqual(TEXT("No mint starts while the game thread is blocked."), Ctx.Fakes->Mints.load(), 1);
		return Ctx.Done();
	}

	/** Round trip, step 3 (over frames): after the stall a request mints once and is served. */
	bool TilesetProxyTestRoundTripMintAgain(FTilesetProxyTestContext& Ctx)
	{
		if (Ctx.bAbort)
		{
			return true;
		}
		FAutomationTestBase& Test = *Ctx.Test;
		Ctx.Fakes->AnswerMints();
		if (Ctx.Stage == 0)
		{
			// Two latent commands can run in one frame, so let frames pass first: the game thread ticks again,
			// and the key the blocked request queued is dropped because it has no waiter.
			if (Ctx.InStage() < 0.2)
			{
				return false;
			}
			Test.TestEqual(TEXT("A queued key without a waiter mints nothing."), Ctx.Fakes->Mints.load(), 1);
			Ctx.Pending = Ctx.Get(TEXT("content/r.glb"));
			Ctx.Enter(1);
			return false;
		}
		if (Ctx.Stage == 1)
		{
			bool bGiveUp = false;
			if (!TilesetProxyTestGetRan(Ctx, bGiveUp))
			{
				return bGiveUp ? Ctx.Abort(TEXT("A request that needs a mint was not answered within 20 s.")) : false;
			}
			if (TilesetProxyTestAskAgain(Ctx, TEXT("content/r.glb")))
			{
				return false;
			}
			Test.TestEqual(TEXT("With frames running, a request that needs a mint is served."), Ctx.Pending->DoneCode(), 200);
			Test.TestTrue(TEXT("It gives the entry's bytes."), TilesetProxyTestBytesAre(Ctx.Pending->Body, "glTFroot"));
			Ctx.Enter(2);
			return false;
		}
		if (Ctx.InStage() < 0.3)
		{
			return false;
		}
		Test.TestEqual(TEXT("The expired read URL was minted once."), Ctx.Fakes->Mints.load(), 2);
		// The usual second Open: the archive is open and its read URL is fresh.
		const TSharedRef<FTilesetProxyTestOpen> Joined = Ctx.Open(TEXT("owner/whole/fixture.3tz"));
		Test.TestEqual(TEXT("An open archive with a fresh read URL is answered inside Open."), Joined->Calls, 1);
		Test.TestTrue(TEXT("It succeeds."), Joined->bOk);
		Test.TestEqual(TEXT("It gives the same tileset URL."), Joined->Url, Ctx.TilesetUrl);
		Test.TestEqual(TEXT("It mints nothing."), Ctx.Fakes->Mints.load(), 2);
		return Ctx.Done();
	}

	/** Round trip, step 4 (over frames): an open archive with an expired read URL is opened again with a fresh one. */
	bool TilesetProxyTestRoundTripReopen(FTilesetProxyTestContext& Ctx)
	{
		if (Ctx.bAbort)
		{
			return true;
		}
		FAutomationTestBase& Test = *Ctx.Test;
		Ctx.Fakes->AnswerMints();
		if (Ctx.Stage == 0)
		{
			Ctx.Fakes->Now = Ctx.Fakes->Now.load() + 600.0;
			Ctx.Opened = Ctx.Open(TEXT("owner/whole/fixture.3tz"));
			Test.TestEqual(TEXT("An open archive whose read URL expired is not answered inside Open."), Ctx.Opened->Calls, 0);
			Ctx.Enter(1);
			return false;
		}
		bool bGiveUp = false;
		if (!TilesetProxyTestOpenRan(Ctx, bGiveUp))
		{
			return bGiveUp ? Ctx.Abort(TEXT("OnOpen of the second Open did not run within 20 s.")) : false;
		}
		Test.TestTrue(FString::Printf(TEXT("The second Open succeeds (%s)."), *Ctx.Opened->Error), Ctx.Opened->bOk);
		Test.TestEqual(TEXT("It gives the same tileset URL."), Ctx.Opened->Url, Ctx.TilesetUrl);
		Test.TestEqual(TEXT("It minted a fresh read URL."), Ctx.Fakes->Mints.load(), 3);
		return Ctx.Done();
	}

	/** Round trip, step 5 (over frames): a 403 from the blob host re-presigns once, and only an old URL. */
	bool TilesetProxyTestRoundTripRefused(FTilesetProxyTestContext& Ctx)
	{
		if (Ctx.bAbort)
		{
			return true;
		}
		FAutomationTestBase& Test = *Ctx.Test;
		Ctx.Fakes->AnswerMints();
		if (Ctx.Stage == 0)
		{
			// The read URL is now older than 30 s and still valid.
			Ctx.Fakes->Now = Ctx.Fakes->Now.load() + 40.0;
			Ctx.Fakes->Mode = ETilesetProxyTestMode::Refuse;
			Ctx.Pending = Ctx.Get(TEXT("content/r.glb"));
			Ctx.Enter(1);
			return false;
		}
		bool bGiveUp = false;
		if (!TilesetProxyTestGetRan(Ctx, bGiveUp))
		{
			return bGiveUp ? Ctx.Abort(TEXT("A request whose read was refused was not answered within 20 s.")) : false;
		}
		if (Ctx.Stage == 1)
		{
			if (TilesetProxyTestAskAgain(Ctx, TEXT("content/r.glb")))
			{
				return false;
			}
			Test.TestEqual(TEXT("A 403 on an old read URL is served after a new mint."), Ctx.Pending->DoneCode(), 200);
			Test.TestEqual(TEXT("The 403 minted once."), Ctx.Fakes->Mints.load(), 4);
			Ctx.Fakes->Mode = ETilesetProxyTestMode::Refuse;
			Ctx.Pending = Ctx.Get(TEXT("content/r_0.glb"));
			Ctx.Enter(2);
			return false;
		}
		Test.TestEqual(TEXT("A 403 on a fresh read URL is a failed tile."), Ctx.Pending->DoneCode(), 502);
		Test.TestEqual(TEXT("A read URL younger than 30 s is not minted again."), Ctx.Fakes->Mints.load(), 4);
		Ctx.Fakes->Mode = ETilesetProxyTestMode::Serve;
		return Ctx.Done();
	}

	/** Round trip, step 6 (over frames): an open archive whose read URL is about to expire is opened again with a fresh one. */
	bool TilesetProxyTestRoundTripReopenEarly(FTilesetProxyTestContext& Ctx)
	{
		if (Ctx.bAbort)
		{
			return true;
		}
		FAutomationTestBase& Test = *Ctx.Test;
		Ctx.Fakes->AnswerMints();
		if (Ctx.Stage == 0)
		{
			// The read URL is now 50 s old and has 10 s left: valid for a tile, not enough for an open.
			Ctx.Fakes->Now = Ctx.Fakes->Now.load() + 50.0;
			Ctx.Opened = Ctx.Open(TEXT("owner/whole/fixture.3tz"));
			Test.TestEqual(TEXT("An open archive whose read URL is about to expire is not answered inside Open."), Ctx.Opened->Calls, 0);
			Ctx.Enter(1);
			return false;
		}
		bool bGiveUp = false;
		if (!TilesetProxyTestOpenRan(Ctx, bGiveUp))
		{
			return bGiveUp ? Ctx.Abort(TEXT("OnOpen of the Open with a nearly expired read URL did not run within 20 s.")) : false;
		}
		Test.TestTrue(FString::Printf(TEXT("The Open with a nearly expired read URL succeeds (%s)."), *Ctx.Opened->Error), Ctx.Opened->bOk);
		Test.TestEqual(TEXT("It minted a read URL before the old one expired."), Ctx.Fakes->Mints.load(), 5);
		return Ctx.Done();
	}

	/** Round trip, step 7 (one Update): Stop() ends a pending request, and nothing after it does harm. */
	bool TilesetProxyTestRoundTripStop(FTilesetProxyTestContext& Ctx)
	{
		if (Ctx.bAbort)
		{
			Ctx.Proxy->Stop();
			return true;
		}
		FAutomationTestBase& Test = *Ctx.Test;
		const TSharedRef<FTilesetProxyTestFakes> Fakes = Ctx.Fakes;
		Fakes->Mode = ETilesetProxyTestMode::Hold;
		const TSharedRef<FTilesetProxyTestGet> Held = Ctx.Get(TEXT("content/r_0.glb"));
		Test.TestTrue(TEXT("The request reaches the range read."), TilesetProxyTestWaitFor([&Fakes]() { return Fakes->HeldReadCount() == 1; }, 5.0));

		const double StopStart = FPlatformTime::Seconds();
		Ctx.Proxy->Stop();
		Test.TestTrue(TEXT("Stop() returns within 3 s."), FPlatformTime::Seconds() - StopStart < 3.0);
		Test.TestTrue(TEXT("Stop() ends a pending request without a tick."), TilesetProxyTestWaitFor([&Held]() { return Held->bDone.load(); }, 3.0));
		// 502 also passes: on a very slow machine the stall rule can answer first.
		Test.TestTrue(FString::Printf(TEXT("The pending request is answered 503 (got %d)."), Held->DoneCode()), Held->DoneCode() == 503 || Held->DoneCode() == 502);

		// A late answer of the range read, a second Stop() and an Open after it.
		TArray<FTurboTwinTilesetProxy::FOnRange> Late;
		{
			FScopeLock Lock(&Fakes->Mutex);
			Late = MoveTemp(Fakes->HeldReads);
			Fakes->HeldReads.Reset();
		}
		for (const FTurboTwinTilesetProxy::FOnRange& OnDone : Late)
		{
			OnDone(206, TArray<uint8>());
		}
		Ctx.Proxy->Stop();
		const TSharedRef<FTilesetProxyTestOpen> AfterStop = Ctx.Open(TEXT("owner/whole/fixture.3tz"));
		Test.TestEqual(TEXT("An Open after Stop() is answered inside the call."), AfterStop->Calls, 1);
		Test.TestFalse(TEXT("It fails."), AfterStop->bOk);
		return Ctx.Done();
	}

	/** Built-in range read, step 1 (over frames): the open, through the engine's HTTP client on a worker thread. */
	bool TilesetProxyTestHttpOpen(FTilesetProxyTestContext& Ctx)
	{
		FAutomationTestBase& Test = *Ctx.Test;
		Ctx.Fakes->AnswerMints();
		bool bGiveUp = false;
		if (!TilesetProxyTestOpenRan(Ctx, bGiveUp))
		{
			return bGiveUp ? Ctx.Abort(TEXT("OnOpen did not run within 20 s.")) : false;
		}
		Test.TestTrue(FString::Printf(TEXT("The archive opens through the built-in range read (%s)."), *Ctx.Opened->Error), Ctx.Opened->bOk);
		const FString UrlStart = TEXT("http://127.0.0.1:");
		Ctx.TilesetUrl = Ctx.Opened->Url;
		Ctx.Port = Ctx.TilesetUrl.StartsWith(UrlStart, ESearchCase::CaseSensitive) ? FCString::Atoi(*Ctx.TilesetUrl.RightChop(UrlStart.Len())) : 0;
		if (!Ctx.Opened->bOk || Ctx.Port <= 0)
		{
			return Ctx.Abort(TEXT("No tileset URL: the later steps are skipped."));
		}
		return Ctx.Done();
	}

	/** Built-in range read, step 2 (one Update): the ranges it asks for, and a host that ignores them. */
	bool TilesetProxyTestHttpRanges(FTilesetProxyTestContext& Ctx)
	{
		if (Ctx.bAbort)
		{
			return true;
		}
		FAutomationTestBase& Test = *Ctx.Test;
		FTilesetProxyTestBlobHost& Host = *Ctx.Host;

		const TSharedRef<FTilesetProxyTestGet> Tileset = Ctx.Get(TEXT("tileset.json"));
		Test.TestTrue(TEXT("A tile is read from the blob host while the game thread is blocked."), TilesetProxyTestWaitFor([&Tileset]() { return Tileset->bDone.load(); }, 10.0));
		Test.TestEqual(TEXT("tileset.json is served."), Tileset->DoneCode(), 200);
		Test.TestTrue(TEXT("tileset.json is the entry's bytes."), Tileset->bDone && Tileset->Body.Num() == TilesetProxyTestTilesetDataSize
			&& FMemory::Memcmp(Tileset->Body.GetData(), Tileset3tzFixture::Archive + TilesetProxyTestTilesetDataAt, TilesetProxyTestTilesetDataSize) == 0);
		TArray<FString> Ranges;
		TArray<FString> Encodings;
		{
			FScopeLock Lock(&Host.Mutex);
			Ranges = Host.Ranges;
			Encodings = Host.Encodings;
		}
		Test.TestEqual(TEXT("The blob host saw two reads: the index and the entry."), Ranges.Num(), 2);
		if (Ranges.Num() == 2 && Encodings.Num() == 2)
		{
			Test.TestEqual(TEXT("The index read is the tail of the archive, with both ends named."), Ranges[0], FString(TEXT("bytes=0-574")));
			Test.TestEqual(TEXT("The entry read is the entry's span."), Ranges[1], FString(TEXT("bytes=0-97")));
			Test.TestTrue(TEXT("The read asks for identity encoding."), Encodings[1].Contains(TEXT("identity")));
		}

		// From here the blob host answers 200 with the whole blob.
		Host.bIgnoreRange = true;
		const TSharedRef<FTilesetProxyTestGet> Ignored = Ctx.Get(TEXT("content/r.glb"));
		Test.TestTrue(TEXT("A read the blob host answers with 200 ends."), TilesetProxyTestWaitFor([&Ignored]() { return Ignored->bDone.load(); }, 10.0));
		Test.TestEqual(TEXT("A range the blob host ignores is a failed tile."), Ignored->DoneCode(), 502);
		const int32 HitsBefore = Host.Hits.load();
		const TSharedRef<FTilesetProxyTestGet> Again = Ctx.Get(TEXT("content/r.glb"));
		Test.TestTrue(TEXT("The next request for that archive ends."), TilesetProxyTestWaitFor([&Again]() { return Again->bDone.load(); }, 10.0));
		Test.TestEqual(TEXT("It fails too."), Again->DoneCode(), 502);
		Test.TestEqual(TEXT("That archive is never read again."), Host.Hits.load(), HitsBefore);
		const TSharedRef<FTilesetProxyTestOpen> Reopened = Ctx.Open(TEXT("a"));
		Test.TestEqual(TEXT("An Open of that archive is answered inside the call."), Reopened->Calls, 1);
		Test.TestFalse(TEXT("It fails."), Reopened->bOk);
		return Ctx.Done();
	}

	/** Built-in range read, step 3 (over frames): an archive whose first read is ignored stays known. */
	bool TilesetProxyTestHttpIgnoredOpen(FTilesetProxyTestContext& Ctx)
	{
		FTilesetProxyTestBlobHost& Host = *Ctx.Host;
		if (Ctx.bAbort)
		{
			Ctx.Proxy->Stop();
			Host.Stop();
			return true;
		}
		FAutomationTestBase& Test = *Ctx.Test;
		Ctx.Fakes->AnswerMints();
		if (Ctx.Stage == 0)
		{
			Ctx.Mark = Host.Hits.load();
			Ctx.Opened = Ctx.Open(TEXT("b"));
			Ctx.Enter(1);
			return false;
		}
		bool bGiveUp = false;
		if (!TilesetProxyTestOpenRan(Ctx, bGiveUp))
		{
			if (!bGiveUp)
			{
				return false;
			}
			Test.AddError(TEXT("OnOpen of the second archive did not run within 20 s."));
		}
		else
		{
			Test.TestFalse(TEXT("An archive whose first read is answered with 200 does not open."), Ctx.Opened->bOk);
			Test.TestEqual(TEXT("Its open read the blob host once."), Host.Hits.load(), Ctx.Mark + 1);
			const int32 MintsBefore = Ctx.Fakes->Mints.load();
			const TSharedRef<FTilesetProxyTestOpen> Reopened = Ctx.Open(TEXT("b"));
			Test.TestEqual(TEXT("The next Open of it is answered inside the call."), Reopened->Calls, 1);
			Test.TestFalse(TEXT("It fails."), Reopened->bOk);
			Test.TestEqual(TEXT("It does not read the blob host."), Host.Hits.load(), Ctx.Mark + 1);
			Test.TestEqual(TEXT("It does not mint."), Ctx.Fakes->Mints.load(), MintsBefore);
		}
		Ctx.Proxy->Stop();
		Host.Stop();
		return Ctx.Done();
	}
}

bool FTilesetProxyRoundTripTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FTilesetProxyTestContext> Ctx = MakeShared<FTilesetProxyTestContext>(this);
	const TSharedRef<FTilesetProxyTestFakes> Fakes = Ctx->Fakes;
	Ctx->Proxy->SetRangeRead([Fakes](const FString&, uint64 First, uint64 Last, FTurboTwinTilesetProxy::FOnRange OnDone)
	{
		Fakes->RangeRead(First, Last, MoveTemp(OnDone));
	});
	Ctx->Proxy->SetClock([Fakes]() { return Fakes->Now.load(); });
	Ctx->Opened = Ctx->Open(TEXT("owner/whole/fixture.3tz"));
	TestEqual(TEXT("A new archive is not answered inside Open."), Ctx->Opened->Calls, 0);
	Ctx->Enter(0);

	ADD_LATENT_AUTOMATION_COMMAND(FTilesetProxyTestStep([Ctx]() { return TilesetProxyTestRoundTripOpen(*Ctx); }));
	ADD_LATENT_AUTOMATION_COMMAND(FTilesetProxyTestStep([Ctx]() { return TilesetProxyTestRoundTripBlocked(*Ctx); }));
	ADD_LATENT_AUTOMATION_COMMAND(FTilesetProxyTestStep([Ctx]() { return TilesetProxyTestRoundTripMintAgain(*Ctx); }));
	ADD_LATENT_AUTOMATION_COMMAND(FTilesetProxyTestStep([Ctx]() { return TilesetProxyTestRoundTripReopen(*Ctx); }));
	ADD_LATENT_AUTOMATION_COMMAND(FTilesetProxyTestStep([Ctx]() { return TilesetProxyTestRoundTripRefused(*Ctx); }));
	ADD_LATENT_AUTOMATION_COMMAND(FTilesetProxyTestStep([Ctx]() { return TilesetProxyTestRoundTripReopenEarly(*Ctx); }));
	ADD_LATENT_AUTOMATION_COMMAND(FTilesetProxyTestStep([Ctx]() { return TilesetProxyTestRoundTripStop(*Ctx); }));
	return true;
}

bool FTilesetProxyHttpRangeReadTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FTilesetProxyTestContext> Ctx = MakeShared<FTilesetProxyTestContext>(this);
	Ctx->Host = MakeShared<FTilesetProxyTestBlobHost>();
	if (!TestTrue(TEXT("The test's blob host listens on the loopback address."), Ctx->Host->Start()))
	{
		return false;
	}
	// The proxy keeps its built-in range read and its own clock. Every mint answers the blob host's URL.
	Ctx->Fakes->BlobUrl = FString::Printf(TEXT("%s://127.0.0.1:%d/blob"), TEXT("http"), Ctx->Host->Port);
	Ctx->Opened = Ctx->Open(TEXT("a"));
	Ctx->Enter(0);

	ADD_LATENT_AUTOMATION_COMMAND(FTilesetProxyTestStep([Ctx]() { return TilesetProxyTestHttpOpen(*Ctx); }));
	ADD_LATENT_AUTOMATION_COMMAND(FTilesetProxyTestStep([Ctx]() { return TilesetProxyTestHttpRanges(*Ctx); }));
	ADD_LATENT_AUTOMATION_COMMAND(FTilesetProxyTestStep([Ctx]() { return TilesetProxyTestHttpIgnoredOpen(*Ctx); }));
	return true;
}

#endif
