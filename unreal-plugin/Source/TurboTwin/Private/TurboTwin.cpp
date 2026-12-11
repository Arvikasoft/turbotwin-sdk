// Copyright 2026 Arvikasoft.

#include "TurboTwin.h"
#include "Misc/EngineVersionComparison.h"

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"
#include "Misc/CoreDelegates.h"
#include "Engine/GameEngine.h"
#include "Framework/Application/SlateApplication.h"
#include "RenderingThread.h"
#include "Containers/Ticker.h"
#include "DynamicRHI.h"
#include "RHIStats.h"

#define LOCTEXT_NAMESPACE "FTurboTwinModule"

DEFINE_LOG_CATEGORY_STATIC(LogSimplePlugin, Log, All);
DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinVideoMemory, Log, All);

static const FName TabName("Turbo Twin");

static FDelegateHandle GameWindowBeingDestroyedHandle;
static FTSTicker::FDelegateHandle VideoMemoryTickerHandle;

/**
 * One log line a minute with the OS video memory budget and usage, so a crash report's
 * session.log shows the curve that led up to a GPU hang (the D3D12 crash handler logs
 * only the last frame). Sampled every second, so each line also carries the minute's
 * peak: over-budget spells that collapse the frame rate last seconds, not minutes.
 */
static bool SampleVideoMemory(float)
{
	static uint64 PeakUsedLocal = 0;
	static uint64 PeakDemotedLocal = 0;
	static double NextLogSeconds = 0.0;

	if (!GDynamicRHI)
	{
		return true;
	}
	FRHIMemoryStats Stats;
	RHIGetMemoryStats(Stats);
	if (!Stats.IsValid())
	{
		return true;
	}
	PeakUsedLocal = FMath::Max(PeakUsedLocal, Stats.UsedLocal);
	PeakDemotedLocal = FMath::Max(PeakDemotedLocal, Stats.DemotedLocal);

	const double Now = FPlatformTime::Seconds();
	if (Now >= NextLogSeconds)
	{
		constexpr double MB = 1024.0 * 1024.0;
		UE_LOG(LogTurboTwinVideoMemory, Log, TEXT("Local used %.0f MB (minute peak %.0f) of budget %.0f MB, demoted peak %.0f MB; system used %.0f of %.0f MB"),
			Stats.UsedLocal / MB, PeakUsedLocal / MB, Stats.BudgetLocal / MB, PeakDemotedLocal / MB,
			Stats.UsedSystem / MB, Stats.BudgetSystem / MB);
		PeakUsedLocal = 0;
		PeakDemotedLocal = 0;
		NextLogSeconds = Now + 60.0;
	}
	return true;
}

/**
 * UE 5.8 race on closing the game window (Alt-F4): Slate's render thread pins the
 * window's weak viewport while drawing the last frame. When UGameEngine::OnGameWindowClosed
 * then drops its strong ref, that pin is the last one and ~FSceneViewport runs on the
 * render thread, tripping check(IsInGameThread()). This fires just before that release,
 * so draining the render thread here keeps the destructor on the game thread.
 */
static void DrainRenderThreadBeforeGameWindowCloses(const SWindow& Window)
{
	const UGameEngine* GameEngine = Cast<UGameEngine>(GEngine);
	if (GameEngine && GameEngine->GameViewportWindow.Pin().Get() == &Window)
	{
		FlushRenderingCommands();
	}
}

void FTurboTwinModule::StartupModule()
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwin runtime module started successfully!"));

	if (!GIsEditor)
	{
		VideoMemoryTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateStatic(&SampleVideoMemory), 1.0f);
	}

	// Drive the shared pak-mount + asset-registry + shader-library bring-up
	// for both editor and packaged builds. Editor-only extraction (running
	// UnrealPak.exe to materialize cooked assets on disk) is layered on top
	// by FTurboTwinEditorPakLoader.
#if UE_VERSION_OLDER_THAN(5, 8, 0)
	FSimpleMulticastDelegate& PostEngineInitDelegate = FCoreDelegates::OnPostEngineInit;
#else
	FSimpleMulticastDelegate& PostEngineInitDelegate = FCoreDelegates::GetOnPostEngineInit();
#endif
	PostEngineInitHandle = PostEngineInitDelegate.AddLambda([]()
	{
		if (FSlateApplication::IsInitialized())
		{
			GameWindowBeingDestroyedHandle = FSlateApplication::Get().OnWindowBeingDestroyed().AddStatic(
				&DrainRenderThreadBeforeGameWindowCloses);
		}

		// No startup bulk mount: each twin mounts its own pak on spawn via
		// UTurboTwinPakRuntime::AcquirePakForStem (refcounted, unmounts on EndPlay).
	});
}

void FTurboTwinModule::ShutdownModule()
{
	FTSTicker::GetCoreTicker().RemoveTicker(VideoMemoryTickerHandle);
#if UE_VERSION_OLDER_THAN(5, 8, 0)
	FCoreDelegates::OnPostEngineInit.Remove(PostEngineInitHandle);
#else
	FCoreDelegates::GetOnPostEngineInit().Remove(PostEngineInitHandle);
#endif
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().OnWindowBeingDestroyed().Remove(GameWindowBeingDestroyedHandle);
	}
	UE_LOG(LogTemp, Log, TEXT("TurboTwin runtime module shutdown."));
}



#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FTurboTwinModule, TurboTwin)
