// Copyright 2026 Arvikasoft.

#include "System/TurboTwinGameUserSettings.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/UserInterfaceSettings.h"
#include "Engine/World.h"
#include "GeoreferencingFunctionLib.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "RHI.h"
#include "RHIStats.h"
#include "Styling/CoreStyle.h"
#include "Styles/TurboTwinIcons.h"
#include "UnrealClient.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "TurboTwinGameUserSettings"

namespace
{
	constexpr int32 HighQualityLevel = 2;

	/** True on a card whose dedicated video memory cannot hold the scene above Low. The
	 *  benchmark measures fill rate, not memory: a 4 GB laptop GPU scored High, ran 3.7 to
	 *  4.7 GB against a 3.3 GB local budget and hung the device within seconds.
	 *  Low is the tier that clamps the streaming pool to the adapter and
	 *  shrinks the virtual texture pools.
	 *  One threshold: a Medium band would need a measured 6 GB card first. */
	bool IsBelowVideoMemoryFloor()
	{
		if (!GDynamicRHI)
		{
			return false;
		}
		FTextureMemoryStats Stats;
		RHIGetTextureMemoryStats(Stats);
		constexpr int64 FloorBytes = 6LL * 1024 * 1024 * 1024;
		return Stats.DedicatedVideoMemory > 0 && Stats.DedicatedVideoMemory < FloorBytes;
	}

	/** Below the floor the game viewport renders at most this many pixels and stretches the
	 *  result to the window. Low alone was not enough: a 4 GB card on Low at a 3840 x 1080
	 *  window still ran 3.2 to 3.7 GB against a 2.9 GB local budget and hung the device after
	 *  five minutes. Every output-sized target (TSR history and output, post process) scales
	 *  with the window, not with the resolution scale slider.
	 *  One pixel budget (1080p); a lower one would need a measured 4 GB card first. */
	constexpr int64 MaxViewportPixelsBelowFloor = 1920LL * 1080;

	/** Caps the game viewport's render size below the floor through the secondary screen
	 *  percentage, which works in every window mode (borderless fullscreen ignores the
	 *  Resolution setting). The settings page's resolution scale then applies on top. */
	void ApplyVideoMemoryResolutionCap()
	{
		static IConsoleVariable* SecondaryPercentage = IConsoleManager::Get().FindConsoleVariable(TEXT("r.SecondaryScreenPercentage.GameViewport"));
		const FViewport* Viewport = GEngine && GEngine->GameViewport ? GEngine->GameViewport->Viewport : nullptr;
		if (GIsEditor || !SecondaryPercentage || !Viewport || !IsBelowVideoMemoryFloor())
		{
			return;
		}
		const FIntPoint Size = Viewport->GetSizeXY();
		const int64 Pixels = static_cast<int64>(Size.X) * Size.Y;
		// 0 is the engine default (follow the DPI scale), so an uncapped window keeps it.
		const float Percent = Pixels > MaxViewportPixelsBelowFloor
			? 100.f * FMath::Sqrt(static_cast<double>(MaxViewportPixelsBelowFloor) / Pixels) : 0.f;
		if (SecondaryPercentage->GetFloat() != Percent)
		{
			// Game-setting priority: a console or ini value set by hand still wins.
			SecondaryPercentage->Set(Percent, ECVF_SetByGameSetting);
			UE_LOG(LogTemp, Log, TEXT("TurboTwinGameUserSettings: viewport %dx%d below the video memory floor, secondary screen percentage %.1f"),
				Size.X, Size.Y, Percent);
		}
	}

	/** Tells the user once per run why the image is softer and quality is locked to Low:
	 *  a banner over the game viewport that removes itself. */
	void ShowVideoMemoryFloorNotice()
	{
		static bool bShown = false;
		UGameViewportClient* ViewportClient = GEngine ? GEngine->GameViewport : nullptr;
		if (bShown || GIsEditor || !ViewportClient || !IsBelowVideoMemoryFloor())
		{
			return;
		}
		bShown = true;

		static const FSlateBrush WarningBrush = TurboTwinIcons::Sized(TurboTwinIcons::Status::Warning(), FVector2D(20.f, 20.f));
		const TSharedRef<SWidget> Notice = SNew(SBorder)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Top)
			.Padding(FMargin(0.f, 24.f))
			.BorderImage(FCoreStyle::Get().GetBrush("NoBorder"))
			.Visibility(EVisibility::HitTestInvisible)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.8f))
				.Padding(FMargin(16.f, 10.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SNew(SImage)
						.Image(&WarningBrush)
						.ColorAndOpacity(FLinearColor(1.f, 0.8f, 0.2f, 1.f))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
						.ColorAndOpacity(FLinearColor::White)
						.WrapTextAt(720.f)
						.Text(LOCTEXT("VideoMemoryFloorNotice",
							"This graphics card has less than 6 GB of video memory. To keep it from crashing, graphics are locked to Low "
							"and the image is rendered at no more than 1920 x 1080 and stretched to the window. "
							"Large sites can still crash the graphics driver on this computer."))
					]
				]
			];
		ViewportClient->AddViewportWidgetContent(Notice, 1000);

		const TWeakObjectPtr<UGameViewportClient> WeakClient = ViewportClient;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakClient, Notice](float)
		{
			if (UGameViewportClient* Client = WeakClient.Get())
			{
				Client->RemoveViewportWidgetContent(Notice);
			}
			return false; // one shot
		}), 20.f);
	}

	/** The project's own values of everything the plugin tier writes, captured before the
	 *  first tier write. Low and Medium cap these; High and Epic put them back. */
	struct FPluginTierProjectValues
	{
		bool bRelationshipFlow = true;
		int32 RelationshipFlowPulses = 3;
		bool bRelationshipArcs = false;
		int32 TrailGhosts = 0;
		int32 OcclusionTraces = 0;
		float ClusterUpdateInterval = 0.f;
		float TwinSpawnBudgetMs = 0.f;
		float GeoLineSegmentCm = 0.f;
		float GeoLineCullCm = 0.f;
		int32 VisualLoadConcurrency = 3;
	};
}

void UTurboTwinGameUserSettings::RunFirstLaunchBenchmarkIfNeeded()
{
	if (bFirstRunBenchmarkDone)
	{
		return;
	}

	// RunHardwareBenchmark overwrites ScalabilityQuality with its verdict; keep the
	// fresh-install levels to put back when the verdict is not applied.
	const Scalability::FQualityLevels FreshInstallLevels = ScalabilityQuality;
	RunHardwareBenchmark();

	// The benchmark sets each sg.* group from its own threshold, so the groups often
	// disagree (overall level -1). The weakest group is the verdict: one group below High
	// means the machine is below High. A non-positive GPU index means the GPU part did
	// not run; that is inconclusive and keeps the default.
	const int32 Verdict = IsBelowVideoMemoryFloor() ? 0 : ScalabilityQuality.GetMinQualityLevel();
	const bool bApply = GetLastGPUBenchmarkResult() > 0.f && Verdict >= 0 && Verdict < HighQualityLevel;
	UE_LOG(LogTemp, Log, TEXT("TurboTwinGameUserSettings: first-run benchmark CPU %.1f GPU %.1f, verdict level %d, %s"),
		GetLastCPUBenchmarkResult(), GetLastGPUBenchmarkResult(), Verdict, bApply ? TEXT("applied") : TEXT("default kept"));

	if (bApply)
	{
		// One uniform level so the settings page shows a preset, not Custom.
		SetOverallScalabilityLevel(Verdict);
		ApplyHardwareBenchmarkResults(); // applies the sg.* levels and saves
	}
	else
	{
		ScalabilityQuality = FreshInstallLevels;
	}

	bFirstRunBenchmarkDone = true;
	SaveSettings();
}

void UTurboTwinGameUserSettings::ResetToDetected()
{
	// From High, so a verdict that is not applied lands on the default, not on the
	// user's current choice.
	SetOverallScalabilityLevel(HighQualityLevel);
	bFirstRunBenchmarkDone = false;
	RunFirstLaunchBenchmarkIfNeeded(); // saves
	ApplyNonResolutionSettings();      // scalability and the plugin tier
}

void UTurboTwinGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();

	// Cesium tile loads cannot sustain 60 fps. Only reached on a fresh or wiped ini;
	// a saved FrameRateLimit wins through LoadConfig.
	FrameRateLimit = 40.f;
	HudScale = 1.f;
	HudOpacity = 1.f;
}

void UTurboTwinGameUserSettings::ApplyNonResolutionSettings()
{
	// The memory floor outranks the benchmark and the settings page: any level above Low,
	// saved or just chosen, is applied as Low.
	if (IsBelowVideoMemoryFloor() && GetOverallScalabilityLevel() != 0)
	{
		UE_LOG(LogTemp, Log, TEXT("TurboTwinGameUserSettings: dedicated video memory below the floor, scalability capped at Low"));
		SetOverallScalabilityLevel(0);
	}
	Super::ApplyNonResolutionSettings();
	ApplyPluginTier(GetPluginTierLevel());
	ApplyHudScale();
}

float UTurboTwinGameUserSettings::GetHudOpacity()
{
	const UTurboTwinGameUserSettings* Settings = GEngine ? Cast<UTurboTwinGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
	return Settings ? FMath::Clamp(Settings->HudOpacity, 0.1f, 1.f) : 1.f;
}

void UTurboTwinGameUserSettings::ApplyHudScale()
{
	UUserInterfaceSettings* UISettings = GetMutableDefault<UUserInterfaceSettings>();
	// The project's own scale, captured before the first write; the game layer manager's
	// DPI scaler reads ApplicationScale live (in PIE too), so the write shows next frame.
	static const float ProjectScale = UISettings->ApplicationScale;
	UISettings->ApplicationScale = ProjectScale * FMath::Clamp(HudScale, 0.75f, 1.5f);
#if WITH_EDITOR
	// The write lands on the CDO a Project Settings save would bake into DefaultEngine.ini,
	// so the project's value goes back the moment PIE ends.
	static const FDelegateHandle RestoreOnPieEnd = FWorldDelegates::OnPIEEnded.AddLambda([](UGameInstance*)
	{
		GetMutableDefault<UUserInterfaceSettings>()->ApplicationScale = ProjectScale;
	});
#endif
}

void UTurboTwinGameUserSettings::ApplyPluginTierToLoadedWorld(UWorld* World)
{
	ApplyPluginTier(GetPluginTierLevel(), World);

	// The game viewport exists from the first level load on. The cap follows every resize
	// (window mode or resolution change, a windowed drag), so it hooks the resize event once.
	static const FDelegateHandle ResizeHandle = FViewport::ViewportResizedEvent.AddLambda([](FViewport* Viewport, uint32)
	{
		if (GEngine && GEngine->GameViewport && Viewport == GEngine->GameViewport->Viewport)
		{
			ApplyVideoMemoryResolutionCap();
		}
	});
	ApplyVideoMemoryResolutionCap();
	ShowVideoMemoryFloorNotice();
}

int32 UTurboTwinGameUserSettings::GetPluginTierLevel() const
{
	// Custom (-1, groups differ) follows the weakest group: a user who lowered one group
	// is asking for less cost, and the plugin tier should not outspend it. Cinematic (4)
	// runs the Epic tier.
	int32 Level = GetOverallScalabilityLevel();
	if (Level < 0)
	{
		Level = ScalabilityQuality.GetMinQualityLevel();
	}
	return FMath::Clamp(Level, 0, 3);
}

void UTurboTwinGameUserSettings::ApplyPluginTier(int32 Level, UWorld* LoadedWorld)
{
	// Never in the editor: these writes land on the UTurboTwinSettings CDO, which a Project
	// Settings save would bake into DefaultGame.ini, and the captured project values would
	// undo edits made there afterwards.
	UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	if (GIsEditor || !Settings)
	{
		return;
	}

	IConsoleVariable* LoadConcurrency = IConsoleManager::Get().FindConsoleVariable(TEXT("tt.VisualLoadQueue.Concurrency"));

	static TOptional<FPluginTierProjectValues> Captured;
	if (!Captured)
	{
		FPluginTierProjectValues& V = Captured.Emplace();
		V.bRelationshipFlow = Settings->bRelationshipFlowEnabled;
		V.RelationshipFlowPulses = Settings->RelationshipFlowPulseCount;
		V.bRelationshipArcs = Settings->bRelationshipArcedLines;
		V.TrailGhosts = Settings->LocationTrailMaxGhosts;
		V.OcclusionTraces = Settings->MaxOcclusionTracesPerTick;
		V.ClusterUpdateInterval = Settings->ClusterUpdateInterval;
		V.TwinSpawnBudgetMs = Settings->TwinSpawnTimeBudgetMs;
		V.GeoLineSegmentCm = Settings->GeoLineSegmentLengthCm;
		V.GeoLineCullCm = Settings->GeoLineCullDistanceCm;
		V.VisualLoadConcurrency = LoadConcurrency ? LoadConcurrency->GetInt() : 3;
	}
	const FPluginTierProjectValues& P = *Captured;
	const bool bLow = Level == 0;
	const bool bMedium = Level == 1;

	// Live objects read some of these once (the cluster manager at construction, geo lines
	// when they build), so a live change reaches them at their next rebuild or level load.
	Settings->bRelationshipFlowEnabled = P.bRelationshipFlow && !bLow;
	Settings->RelationshipFlowPulseCount = bMedium ? FMath::Min(P.RelationshipFlowPulses, 1) : P.RelationshipFlowPulses;
	Settings->bRelationshipArcedLines = P.bRelationshipArcs && !bLow;
	Settings->LocationTrailMaxGhosts = bLow ? 0 : bMedium ? FMath::Min(P.TrailGhosts, 2) : P.TrailGhosts;
	Settings->MaxOcclusionTracesPerTick = bLow ? FMath::Min(P.OcclusionTraces, 32) : P.OcclusionTraces;
	Settings->ClusterUpdateInterval = bLow ? FMath::Max(P.ClusterUpdateInterval, 0.5f) : P.ClusterUpdateInterval;
	Settings->TwinSpawnTimeBudgetMs = bLow ? FMath::Min(P.TwinSpawnBudgetMs, 1.5f) : P.TwinSpawnBudgetMs;
	Settings->GeoLineSegmentLengthCm = bLow ? FMath::Max(P.GeoLineSegmentCm, 2000.f)
		: bMedium ? FMath::Max(P.GeoLineSegmentCm, 1000.f) : P.GeoLineSegmentCm;
	const float TierCullCm = bLow ? 300000.f : bMedium ? 600000.f : 0.f;
	Settings->GeoLineCullDistanceCm = (TierCullCm > 0.f && (P.GeoLineCullCm <= 0.f || TierCullCm < P.GeoLineCullCm))
		? TierCullCm : P.GeoLineCullCm;

	if (LoadConcurrency)
	{
		// Game-setting priority: an ini, command line or console value set by hand wins.
		LoadConcurrency->Set(bLow ? FMath::Min(P.VisualLoadConcurrency, 1)
			: bMedium ? FMath::Min(P.VisualLoadConcurrency, 2) : P.VisualLoadConcurrency, ECVF_SetByGameSetting);
	}

	// Host cvars that lack ECVF_Scalability (r.Nanite.MaxPixelsPerEdge for one): the
	// engine refuses them from a [Group@N] section, so the host lists them under
	// [TurboTwinScalability@N] in its DefaultScalability.ini and we set them here at
	// scalability priority. A [SystemSettings] or command line value still wins.
	if (GConfig)
	{
		const FString SectionName = FString::Printf(TEXT("TurboTwinScalability@%d"), Level);
		if (const FConfigSection* Section = GConfig->GetSection(*SectionName, false, GScalabilityIni))
		{
			for (const TPair<FName, FConfigValue>& Entry : *Section)
			{
				if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(*Entry.Key.ToString()))
				{
					CVar->Set(*Entry.Value.GetValue(), ECVF_SetByScalability);
				}
				else
				{
					UE_LOG(LogTemp, Warning, TEXT("TurboTwinGameUserSettings: [%s] names unknown cvar %s"), *SectionName, *Entry.Key.ToString());
				}
			}
		}
	}

	if (LoadedWorld)
	{
		UCoordinateConversionLibrary::ApplyCesiumTier(LoadedWorld, Level, /*bLevelLoad=*/true);
	}
	else if (GEngine)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (World && World->IsGameWorld())
			{
				UCoordinateConversionLibrary::ApplyCesiumTier(World, Level, /*bLevelLoad=*/false);
			}
		}
	}

	UE_LOG(LogTemp, Log, TEXT("TurboTwinGameUserSettings: plugin tier %d applied%s"),
		Level, LoadedWorld ? TEXT(" on level load") : TEXT(""));
}

#undef LOCTEXT_NAMESPACE
