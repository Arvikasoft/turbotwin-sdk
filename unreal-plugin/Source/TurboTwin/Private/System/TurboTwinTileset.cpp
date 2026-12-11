// Copyright 2026 Arvikasoft.

#include "System/TurboTwinTileset.h"

#include "System/AssetMountSubsystem.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "Containers/Ticker.h"
#include "Engine/EngineTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#if GEOREF_AVAILABLE
#include "GeoreferencingFunctionLib.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinTileset, Log, All);

namespace TurboTwinTileset
{
	/** The asset mount subsystem of @p Actor's game world, or null. */
	static UTurboTwinAssetMountSubsystem* FindMount(const AActor* Actor)
	{
		const UWorld* World = Actor ? Actor->GetWorld() : nullptr;
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>() : nullptr;
	}

	/**
	 * One load: the archive opens, the tileset spawns, then a ticker waits for the first view.
	 * The consumer's handle is the only strong reference; the open callback and the ticker hold weak ones.
	 */
	class FLoad : public TSharedFromThis<FLoad>
	{
	public:
		/** Seconds between two looks at the load progress. */
		static constexpr float PollSeconds = 0.25f;
		// One fixed wait for every tileset and link. A root that needs longer is handed over
		// empty and fills in as its tiles arrive; a root that fails after the hand-over is not reported
		// (the proxy can take longer than this wait to give up on a request). Upgrade: make the wait a
		// project setting, or keep watching the load progress after the hand-over.
		/** Longest wait for the first view before the tileset is handed over as it is. */
		static constexpr double MaxWaitSeconds = 10.0;

		FOnLoaded OnDone;
		FRequest Request;
		/** Set from the spawn until the hand-over: a tileset in here is still ours to destroy. */
		TWeakObjectPtr<AActor> Tileset;
		FTSTicker::FDelegateHandle TickerHandle;
		/** When the wait for the first view began. */
		double StartSeconds = 0.0;
		/** The tileset URL and request headers from the open, kept for the one retry of a failed root. */
		FString Url;
		TMap<FString, FString> Headers;
		/** The failed root was asked for once more. */
		bool bRetried = false;
		/** The load is over: OnDone ran, or it will never run. */
		bool bDone = false;

		~FLoad()
		{
			Abort();
		}

		/** @brief End the load with no callback: no ticker, and no tileset that was not handed over. */
		void Abort()
		{
			bDone = true;
			OnDone = nullptr;
			FTSTicker::RemoveTicker(TickerHandle);
			TickerHandle.Reset();
			// A handle that dies with its UObject can be destroyed off the game thread, where no actor
			// may be touched; the tileset then stays until its world ends. Consumers cancel in EndPlay, so this
			// is a backstop. Upgrade: queue the destroy to the game thread.
			if (AActor* Actor = IsInGameThread() ? Tileset.Get() : nullptr)
			{
				Actor->Destroy();
			}
			Tileset.Reset();
		}

		/** @brief End the load and tell the consumer, once. A non-null @p Result is handed over, not destroyed. */
		void Finish(AActor* Result, const FString& Error)
		{
			if (bDone)
			{
				return;
			}
			// Moved out first: the consumer may drop its handle inside the callback.
			FOnLoaded Callback = MoveTemp(OnDone);
			if (Result)
			{
				Tileset.Reset();
			}
			Abort();
			if (Callback)
			{
				Callback(Result, Error);
			}
		}

		/** @brief The mount subsystem's answer: spawn the tileset and start the wait. */
		void HandleOpened(bool bOk, const FString& InUrl, const TMap<FString, FString>& InHeaders, const FString& Error)
		{
			if (bDone)
			{
				return;
			}
			if (!Request.AttachParent.IsValid())
			{
				Abort();
				return;
			}
			if (!bOk)
			{
				Finish(nullptr, Error);
				return;
			}
			Url = InUrl;
			Headers = InHeaders;
			if (Spawn())
			{
				TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
					[WeakLoad = AsWeak()](float /*DeltaTime*/)
					{
						// Pinned for the whole run: the consumer may drop its handle inside the callback.
						const TSharedPtr<FLoad> Pinned = WeakLoad.Pin();
						return Pinned.IsValid() && Pinned->Poll();
					}), PollSeconds);
			}
		}

		/** @brief Spawn the tileset under the live parent and start the wait clock. @return False when the load is over. */
		bool Spawn()
		{
			AActor* Parent = Request.AttachParent.Get();
			if (!Parent)
			{
				Abort();
				return false;
			}
			AActor* Spawned = nullptr;
#if GEOREF_AVAILABLE
			// Ground takes the collision policy of a ground surface. A twin's tileset collides like a
			// pak twin's mesh (BlockAllDynamic): pawns walk on it and bump into it, clicks hit it, and
			// the terrain trace ignores it, so other twins never clamp onto it.
			const UTurboTwinSettings* Settings = GetDefault<UTurboTwinSettings>();
			Spawned = UCoordinateConversionLibrary::SpawnLocalFrameTileset(Parent, Request.RelativeTransform, Url, Headers,
				Request.bGround ? FName(TEXT("TurboTwinTerrain")) : FName(TEXT("BlockAllDynamic")),
				Request.bGround ? Settings->TerrainTraceChannel.GetValue() : ECC_MAX);
#endif
			if (!Spawned)
			{
				Finish(nullptr, TEXT("Cesium could not spawn the tileset"));
				return false;
			}
			Spawned->SetActorHiddenInGame(Parent->IsHidden());

			Tileset = Spawned;
			if (!bRetried)
			{
				// The retry keeps the first spawn's clock, so the whole wait stays within MaxWaitSeconds.
				StartSeconds = FPlatformTime::Seconds();
			}
			return true;
		}

		/** @brief One look at the load progress. @return True to look again. */
		bool Poll()
		{
			if (bDone)
			{
				return false;
			}
			if (!Request.AttachParent.IsValid())
			{
				// Nobody is left to tell.
				Abort();
				return false;
			}
			AActor* Actor = Tileset.Get();
			if (!Actor)
			{
				Finish(nullptr, TEXT("the tileset actor was destroyed"));
				return false;
			}

			float Progress = -1.f;
#if GEOREF_AVAILABLE
			Progress = UCoordinateConversionLibrary::GetTilesetLoadProgress(Actor);
#endif
			if (Progress < 0.f)
			{
				if (!bRetried)
				{
					// One retry; a root lost to a game-thread stall (the proxy answers 503 then) is asked
					// for once more. A root that fails twice is a failed load. Upgrade: retry with a backoff.
					bRetried = true;
					Actor->Destroy();
					Tileset.Reset();
					return Spawn();
				}
				// The root failed twice: a tileset.json that cannot be read is a failure for good, noted
				// before the answer so the caller's resolve walks on to the next format.
				// An archive whose index cannot be parsed fails in the proxy open and is not
				// noted (the open's answer is a string), so that twin keeps its proxy box. Upgrade: a
				// bPermanent flag on FTurboTwinTilesetProxy::FOnOpen.
				if (UTurboTwinAssetMountSubsystem* Mount = FindMount(Request.AttachParent.Get()))
				{
					Mount->NoteLoadFailed(Request.AssetId, TEXT("3dtiles"));
				}
				Finish(nullptr, TEXT("the tileset root did not load"));
				return false;
			}

			const double WaitedSeconds = FPlatformTime::Seconds() - StartSeconds;
			if (Progress < 100.f && WaitedSeconds < MaxWaitSeconds)
			{
				return true;
			}
			if (Progress <= 0.f)
			{
				// Progress 0 at the deadline: the root, or its first tiles, never arrived. A root request that
				// never connected is not reported as a failure, so the deadline is the only sign.
				UE_LOG(LogTurboTwinTileset, Warning,
					TEXT("Asset %lld: nothing of the tileset has loaded after %.0f s; if no tile ever appears, check that 127.0.0.1 is exempt from the system HTTP proxy."),
					Request.AssetId, WaitedSeconds);
			}
			UE_LOG(LogTurboTwinTileset, Verbose, TEXT("Asset %lld: tileset handed over at %.0f%% after %.1f s."),
				Request.AssetId, Progress, WaitedSeconds);
			Finish(Actor, FString());
			return false;
		}
	};

	bool IsAvailable()
	{
#if GEOREF_AVAILABLE
		return UCoordinateConversionLibrary::IsCesiumGeoReferencingAvailable();
#else
		return false;
#endif
	}

	bool IsFormat(const FString& Format)
	{
		return Format.Equals(TEXT("3dtiles"), ESearchCase::IgnoreCase);
	}

	TSharedPtr<FLoad> Load(const FRequest& Request, FOnLoaded OnDone)
	{
		AActor* Parent = Request.AttachParent.Get();
		UTurboTwinAssetMountSubsystem* Mount = FindMount(Parent);

		const TCHAR* Refusal = nullptr;
		if (!Parent)
		{
			Refusal = TEXT("the actor to attach the tileset to is gone");
		}
		else if (!Mount)
		{
			Refusal = TEXT("the actor is in no game world with an asset mount subsystem");
		}
		else if (!IsAvailable())
		{
			Refusal = TEXT("Cesium for Unreal is not available in this build or project");
		}
		if (Refusal)
		{
			if (OnDone)
			{
				OnDone(nullptr, Refusal);
			}
			return nullptr;
		}

		const TSharedRef<FLoad> NewLoad = MakeShared<FLoad>();
		NewLoad->Request = Request;
		NewLoad->OnDone = MoveTemp(OnDone);
		Mount->OpenTileset(Request.AssetId,
			[WeakLoad = NewLoad->AsWeak()](bool bOk, const FString& TilesetUrl, const TMap<FString, FString>& RequestHeaders, const FString& Error)
			{
				// A dropped handle is a cancelled load.
				if (const TSharedPtr<FLoad> Pinned = WeakLoad.Pin())
				{
					Pinned->HandleOpened(bOk, TilesetUrl, RequestHeaders, Error);
				}
			});

		if (NewLoad->bDone)
		{
			return nullptr;
		}
		return NewLoad;
	}

	void Cancel(TSharedPtr<FLoad>& Handle)
	{
		// Taken out first (the move leaves Handle null), so nothing that runs below finds the handle still set.
		const TSharedPtr<FLoad> Taken = MoveTemp(Handle);
		if (Taken.IsValid())
		{
			Taken->Abort();
		}
	}
}
