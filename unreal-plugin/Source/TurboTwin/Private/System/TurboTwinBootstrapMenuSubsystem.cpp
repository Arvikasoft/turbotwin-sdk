// Copyright 2026 Arvikasoft.

#include "System/TurboTwinBootstrapMenuSubsystem.h"

#include "TurboTwinBootstrapMenu.h"
#include "TurboTwinSubsystem.h"
#include "UI/TurboTwinUIVisibilitySubsystem.h"
#include "Actors/ProjectPinActor.h"
#include "Camera/TurboTwinCameraController.h"
#include "Camera/TurboTwinCameraEarthOrbitComponent.h"
#include "Camera/TurboTwinCameraPawn.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "Clustering/TwinIconClusterManager.h"
#include "GeoreferencingFunctionLib.h"
#include "STDBOrganizationSubsystem.h"
#include "Components/Widget.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "TimerManager.h"

static TAutoConsoleVariable<int32> CVarBootstrapMenu(
	TEXT("tt.BootstrapMenu"), 1,
	TEXT("1 (default): show the bootstrap menu (project launch, site level and ground surface download, missing level) over the bootstrap world.\n")
	TEXT("0: never show it."),
	ECVF_Default);

namespace
{
	/**
	 * Hands Left/Right/Enter to the project selector before focus routing and the pawn's
	 * input see them. Keyboard focus is unreliable here: a click on the globe moves it to
	 * the game viewport, and the controller's input mode can take it at BeginPlay.
	 */
	class FSelectorKeyProcessor : public IInputProcessor
	{
	public:
		explicit FSelectorKeyProcessor(UTurboTwinBootstrapMenuSubsystem* InOwner) : Owner(InOwner) {}

		virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

		virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
		{
			UTurboTwinBootstrapMenuSubsystem* Subsystem = Owner.Get();
			if (!Subsystem)
			{
				return false;
			}
			Subsystem->NoteUserInput();
			return !IsTyping(SlateApp, InKeyEvent) && Subsystem->HandleSelectorKey(InKeyEvent);
		}

		// Any other input only resets the idle clock (the globe turns after a quiet spell);
		// none of it is consumed.
		virtual bool HandleMouseMoveEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
		{
			if (!MouseEvent.GetCursorDelta().IsNearlyZero())
			{
				Note();
			}
			return false;
		}
		virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override { Note(); return false; }
		virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& SlateApp, const FPointerEvent& InWheelEvent, const FPointerEvent* InGestureEvent) override { Note(); return false; }

		virtual const TCHAR* GetDebugName() const override { return TEXT("TurboTwinSelectorKeys"); }

	private:
		void Note() const
		{
			if (UTurboTwinBootstrapMenuSubsystem* Subsystem = Owner.Get())
			{
				Subsystem->NoteUserInput();
			}
		}

		/** A focused text field keeps its arrow keys and Enter (an editor panel during PIE, a host's own UI). */
		static bool IsTyping(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent)
		{
			const TSharedPtr<SWidget> Focused = SlateApp.GetUserFocusedWidget(InKeyEvent.GetUserIndex());
			if (!Focused.IsValid())
			{
				return false;
			}
			const FName Type = Focused->GetType();
			return Type == TEXT("SEditableText") || Type == TEXT("SMultiLineEditableText");
		}

		TWeakObjectPtr<UTurboTwinBootstrapMenuSubsystem> Owner;
	};
}

bool UTurboTwinBootstrapMenuSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	// Game and PIE worlds only, matching UTurboTwinVisualLoadQueueSubsystem.
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

void UTurboTwinBootstrapMenuSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	if (UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
	{
		StatusChangedHandle = Twins->OnBootstrapStatusChanged.AddUObject(this, &UTurboTwinBootstrapMenuSubsystem::Refresh);
	}
	InWorld.GetTimerManager().SetTimer(PollTimerHandle,
		FTimerDelegate::CreateUObject(this, &UTurboTwinBootstrapMenuSubsystem::Refresh),
		0.25f, /*bLoop=*/true);
	LastUserInputTime = FPlatformTime::Seconds();
	if (FSlateApplication::IsInitialized())
	{
		SelectorKeyProcessor = MakeShared<FSelectorKeyProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(SelectorKeyProcessor);
	}
	Refresh();
}

bool UTurboTwinBootstrapMenuSubsystem::HandleSelectorKey(const FKeyEvent& InKeyEvent)
{
	return Menu.IsValid() && !IsDiving() && Menu->HandleSelectorKey(InKeyEvent);
}

void UTurboTwinBootstrapMenuSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PollTimerHandle);
	}
	if (UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
	{
		Twins->OnBootstrapStatusChanged.Remove(StatusChangedHandle);
	}
	StatusChangedHandle.Reset();
	if (SelectorKeyProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(SelectorKeyProcessor);
	}
	SelectorKeyProcessor.Reset();
	if (DiveTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(DiveTickerHandle);
		DiveTickerHandle.Reset();
	}
	if (IsDiving())
	{
		// The world goes with the camera. The dive's travel opens now unless the fade already
		// has it (a released dive ends exactly here, through its own OpenLevel).
		if (UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
		{
			Twins->SetGlobeDiveActive(false);
		}
		DivePhase = EGlobeDivePhase::None;
	}
	ClearPins();
	HideMenu();
	HoldHud(false);
	Super::Deinitialize();
}

void UTurboTwinBootstrapMenuSubsystem::Refresh()
{
	const UWorld* World = GetWorld();
	const UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!World || !Twins || CVarBootstrapMenu.GetValueOnGameThread() == 0)
	{
		SyncSelector(ETurboTwinBootstrapStage::Idle);
		HideMenu();
		HoldHud(false);
		return;
	}

	const FTurboTwinBootstrapStatus Status = Twins->GetBootstrapStatus();
	// LoadingSurfaces shows in the startup map's own world too: the site is not usable
	// until its ground is in. The two startup-map hides below are for Opening.
	const bool bLoadingSurfaces = Status.Stage == ETurboTwinBootstrapStage::LoadingSurfaces;
	bGroundScreenMinimized &= bLoadingSurfaces;
	// The HUD (chat, players, orientations, load bar) is for a usable site: hidden on
	// the project selector, the menu and the ground download alike, back at Ready.
	// The ^ on the ground screen gives it back early: its load bar then shows the ground.
	HoldHud(Status.Stage != ETurboTwinBootstrapStage::Ready && !bGroundScreenMinimized);
	// The sign-in and selector stages run before any project connects, so a startup map
	// an earlier session opened (DidOpenStartupMap stays set until the next connect) does
	// not hide them; the startup map's own world is still excluded by name below.
	const bool bSelectorStage = Status.Stage == ETurboTwinBootstrapStage::SignIn
		|| Status.Stage == ETurboTwinBootstrapStage::WaitingForBrowser
		|| Status.Stage == ETurboTwinBootstrapStage::Connecting
		|| Status.Stage == ETurboTwinBootstrapStage::ProjectSelect
		|| Status.Stage == ETurboTwinBootstrapStage::SignInFailed;
	if (Twins->DidOpenStartupMap() && !bLoadingSurfaces && !bSelectorStage)
	{
		SyncSelector(ETurboTwinBootstrapStage::Idle);
		HideMenu();
		return;
	}
	bool bShow = false;
	switch (Status.Stage)
	{
	case ETurboTwinBootstrapStage::SignIn:
	case ETurboTwinBootstrapStage::WaitingForBrowser:
	case ETurboTwinBootstrapStage::ProjectSelect:
	case ETurboTwinBootstrapStage::SignInFailed:
	case ETurboTwinBootstrapStage::Connecting:
	case ETurboTwinBootstrapStage::LoadingProject:
	case ETurboTwinBootstrapStage::LevelCheck:
	case ETurboTwinBootstrapStage::Downloading:
	case ETurboTwinBootstrapStage::Opening:
	case ETurboTwinBootstrapStage::NoLevel:
	case ETurboTwinBootstrapStage::LevelAppeared:
	case ETurboTwinBootstrapStage::Error:
	case ETurboTwinBootstrapStage::NoRole:
	case ETurboTwinBootstrapStage::RoleGranted:
		bShow = true;
		break;
	case ETurboTwinBootstrapStage::LoadingSurfaces:
		bShow = !bGroundScreenMinimized;
		break;
	default:
		break;
	}
	// The startup map's own world begins play while the stage still says Opening
	// (DidOpenStartupMap turns true a moment later, at PostLoadMapWithWorld).
	if (!bLoadingSurfaces && !Status.StartupMapPackage.IsEmpty()
		&& UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()).Equals(Status.StartupMapPackage, ESearchCase::IgnoreCase))
	{
		bShow = false;
	}
	// The globe pins live while the selector shows, in this world only.
	SyncSelector(bShow ? Status.Stage : ETurboTwinBootstrapStage::Idle);
	if (!bShow)
	{
		HideMenu();
		return;
	}

	const double BytesPerSecond = SampleDownloadRate(Status);
	if (!Menu.IsValid())
	{
		ShowMenu();
	}
	// Screen 1 replaces the direct-login panel while the menu is up; HideMenu gives it
	// back, e.g. for its error panel. (The project selector has no widget of its own.)
	const TSharedPtr<SWidget> Login = Twins->ActiveLoginWidget ? Twins->ActiveLoginWidget->GetCachedWidget() : TSharedPtr<SWidget>();
	if (Menu.IsValid() && Login.IsValid() && Login != HiddenLoginWidget.Pin())
	{
		Login->SetVisibility(EVisibility::Collapsed);
		HiddenLoginWidget = Login;
	}
	if (Menu.IsValid())
	{
		Menu->SetStatus(Status, BytesPerSecond);
	}
}

double UTurboTwinBootstrapMenuSubsystem::SampleDownloadRate(const FTurboTwinBootstrapStatus& Status)
{
	constexpr double RateWindowSeconds = 4.0;
	// The level pak while Downloading, the ground surface paks while LoadingSurfaces.
	double Bytes = -1.0;
	int64 Source = 0;
	if (Status.Stage == ETurboTwinBootstrapStage::Downloading && Status.DownloadProgress >= 0.f && Status.LevelSizeBytes > 0)
	{
		Bytes = static_cast<double>(Status.DownloadProgress) * static_cast<double>(Status.LevelSizeBytes);
		Source = Status.LevelAssetId;
	}
	else if (Status.Stage == ETurboTwinBootstrapStage::LoadingSurfaces && Status.SurfaceBytesTotal > 0)
	{
		Bytes = static_cast<double>(Status.SurfaceBytesDone);
		Source = -1;
	}
	if (Bytes < 0.0)
	{
		RateSamples.Reset();
		return -1.0;
	}
	const double Now = FPlatformTime::Seconds();
	if (Source != RateSource || (RateSamples.Num() > 0 && Bytes < RateSamples.Last().Bytes))
	{
		RateSamples.Reset(); // another stage or asset, or a restarted download
	}
	RateSource = Source;
	RateSamples.Add({ Now, Bytes });
	while (RateSamples.Num() > 2 && Now - RateSamples[0].Time > RateWindowSeconds)
	{
		RateSamples.RemoveAt(0);
	}
	const double Dt = Now - RateSamples[0].Time;
	return (RateSamples.Num() >= 2 && Dt > 0.0) ? (Bytes - RateSamples[0].Bytes) / Dt : -1.0;
}

void UTurboTwinBootstrapMenuSubsystem::MinimizeGroundScreen()
{
	// Safe from the menu's own button: the click's widget path keeps the menu alive past HideMenu.
	bGroundScreenMinimized = true;
	Refresh();
}

void UTurboTwinBootstrapMenuSubsystem::ShowMenu()
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport)
	{
		return;
	}
	Menu = SNew(STurboTwinBootstrapMenu).World(World);
	// Above the load bar (150): the menu dims the world and the HUD under it.
	Viewport->AddViewportWidgetContent(Menu.ToSharedRef(), 200);
}

void UTurboTwinBootstrapMenuSubsystem::HideMenu()
{
	if (Menu.IsValid())
	{
		UWorld* World = GetWorld();
		if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
		{
			Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
		}
	}
	Menu.Reset();
	RateSamples.Reset();
	if (const TSharedPtr<SWidget> Login = HiddenLoginWidget.Pin())
	{
		Login->SetVisibility(EVisibility::SelfHitTestInvisible); // as UTurboTwinSubsystem::ShowLoginUI adds it
	}
	HiddenLoginWidget.Reset();
}

void UTurboTwinBootstrapMenuSubsystem::HoldHud(bool bHold)
{
	if (bHold)
	{
		if (!HeldUI.IsValid())
		{
			const UWorld* World = GetWorld();
			if (UTurboTwinUIVisibilitySubsystem* UIVis = World ? World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>() : nullptr)
			{
				UIVis->SetUIHeld(true);
				HeldUI = UIVis;
			}
		}
		// Owners that show their overlays directly (e.g. chat on session join) are hidden again.
		if (UTurboTwinUIVisibilitySubsystem* UIVis = HeldUI.Get())
		{
			UIVis->ReapplyHide();
		}
		return;
	}
	if (UTurboTwinUIVisibilitySubsystem* UIVis = HeldUI.Get())
	{
		UIVis->SetUIHeld(false);
	}
	HeldUI.Reset();
}

//~ Begin Project Selector

namespace TurboTwinProjectSelector
{
	/** Camera-to-pin distance (cm) below which pins draw at full detail. Above any Earth Orbit
	 *  distance, so labels, the selection ring and the highlight show at orbit range. */
	constexpr float GlobeMarkerDetailDistance = 1.0e10f;

	/** Orbit yaw/pitch gap (degrees) under which a refocus counts as arrived. */
	constexpr float SettledAngleDegrees = 0.5f;

	/** The selected pin's ring: the bootstrap menu accent (sRGB 224, 112, 18). */
	static FLinearColor AccentColor() { return FLinearColor::FromSRGBColor(FColor(224, 112, 18)); }

	static UTurboTwinCameraEarthOrbitComponent* GetEarthOrbit(const UWorld* World, ATurboTwinCameraController*& OutController)
	{
		OutController = World ? Cast<ATurboTwinCameraController>(World->GetFirstPlayerController()) : nullptr;
		const ATurboTwinCameraPawn* Pawn = OutController ? Cast<ATurboTwinCameraPawn>(OutController->GetPawn()) : nullptr;
		return Pawn ? Pawn->EarthOrbitComponent.Get() : nullptr;
	}

	/** Orbit interpolation speed that turns the camera in about Seconds: FInterpTo leaves e^-4.5 (about 1%) after that long. */
	static float RefocusInterpSpeed(float Seconds) { return 4.5f / FMath::Max(Seconds, 0.1f); }

	//~ Globe dive. DiveT runs 0..1 through three segments: the fly-in (a turn to straight down
	//~ at the camera's height) up to DiveTopT, the loading descent up to DiveBottomT, the final
	//~ approach up to 1.

	constexpr float DiveTopT = 0.2f;
	constexpr float DiveBottomT = 0.8f;

	/** The slow turn around the site while the descent waits on a stalled download. */
	constexpr float DiveHeadingDegPerSecond = 2.f;

	/** Descent pacing: the opening speed covers the whole descent in this many seconds (until a
	 *  download rate is known). Longer than the slowest level download seen (about 14 min). */
	constexpr float DiveSlowStartSeconds = 1200.f;

	/** Fraction of the download's own pace the descent runs at, so it lags rather than waits. */
	constexpr float DiveSpeedFactor = 0.85f;

	/** A new pace replaces the current one only when it differs by more than this fraction. */
	constexpr float DiveSpeedHysteresis = 0.15f;

	/** Seconds the rest of the descent takes once the level is loaded. */
	constexpr float DiveFinishSeconds = 4.f;

	/** Longest frame the dive advances by, so a hitch does not jump it. */
	constexpr float MaxDiveStepSeconds = 1.f / 30.f;

	/** Loading progress in [0, 1] for the descent: the project connect, then the level pak download, then a held travel. */
	static float DiveLoadProgress(const FTurboTwinBootstrapStatus& Status)
	{
		switch (Status.Stage)
		{
		case ETurboTwinBootstrapStage::LevelCheck:
			return 0.2f;
		case ETurboTwinBootstrapStage::Downloading:
			return 0.2f + 0.8f * FMath::Clamp(Status.DownloadProgress, 0.f, 1.f);
		case ETurboTwinBootstrapStage::Opening:
			return 1.f;
		default:
			return 0.1f; // connecting to the project
		}
	}

	/** Stages that end a dive: a failure screen, or the selector again (a timed-out connect).
	 *  Idle and other transient stages (a reconnect blip during a long load) keep it going. */
	static bool IsDiveFailureStage(ETurboTwinBootstrapStage Stage)
	{
		return Stage == ETurboTwinBootstrapStage::SignIn
			|| Stage == ETurboTwinBootstrapStage::ProjectSelect
			|| Stage == ETurboTwinBootstrapStage::SignInFailed
			|| Stage == ETurboTwinBootstrapStage::NoLevel
			|| Stage == ETurboTwinBootstrapStage::LevelAppeared
			|| Stage == ETurboTwinBootstrapStage::Error
			|| Stage == ETurboTwinBootstrapStage::NoRole
			|| Stage == ETurboTwinBootstrapStage::RoleGranted;
	}

	static double LogLerp(double A, double B, double Alpha)
	{
		return FMath::Exp(FMath::Lerp(FMath::Loge(FMath::Max(A, 1.0)), FMath::Loge(FMath::Max(B, 1.0)), FMath::Clamp(Alpha, 0.0, 1.0)));
	}

	/**
	 * The site's local frame in Unreal space: origin at the site, Z up (ellipsoid normal), X north.
	 * Recomputed every tick, so it follows a georeference origin move (session ready re-places it).
	 */
	static bool GetSiteFrame(const UWorld* World, double Latitude, double Longitude, double Altitude, FTransform& OutFrame)
	{
		const FVector Site = UCoordinateConversionLibrary::GeoToUnreal(World, FGeographicCoordinates(Longitude, Latitude, Altitude));
		const FVector Above = UCoordinateConversionLibrary::GeoToUnreal(World, FGeographicCoordinates(Longitude, Latitude, Altitude + 1000.0));
		const double NorthStep = Latitude < 89.0 ? 0.01 : -0.01; // step south at the pole, and flip it
		const FVector NorthPoint = UCoordinateConversionLibrary::GeoToUnreal(World, FGeographicCoordinates(Longitude, Latitude + NorthStep, Altitude));
		const FVector Up = (Above - Site).GetSafeNormal();
		const FVector North = ((NorthPoint - Site) * FMath::Sign(NorthStep)).GetSafeNormal();
		if (Site.IsZero() || Up.IsNearlyZero() || North.IsNearlyZero())
		{
			return false;
		}
		OutFrame = FTransform(FRotationMatrix::MakeFromZX(Up, North).ToQuat(), Site);
		return true;
	}
}

void UTurboTwinBootstrapMenuSubsystem::SyncSelector(ETurboTwinBootstrapStage Stage)
{
	UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (Stage != ETurboTwinBootstrapStage::ProjectSelect || !Twins)
	{
		ClearPins();
		SelectorProjects.Reset();
		if (bIdleRotating)
		{
			SetIdleRotation(false);
		}
		if (bOrbitSpeedOverridden)
		{
			// The orbit's own speed, as its LoadSettingsDefaults read it at BeginPlay.
			ATurboTwinCameraController* Controller = nullptr;
			const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
			if (UTurboTwinCameraEarthOrbitComponent* Orbit = TurboTwinProjectSelector::GetEarthOrbit(GetWorld(), Controller); Orbit && Settings)
			{
				Orbit->PositionInterpSpeed = Settings->EarthOrbitPositionInterpSpeed;
			}
			bOrbitSpeedOverridden = false;
		}
		return;
	}

	// Rebuild when the list changed: a project came or went, or the late location answer
	// (get_project_locations) moved one onto the globe.
	const TArray<FTurboTwinProjectInfo>& Available = Twins->GetAvailableProjects();
	bool bSame = Available.Num() == SelectorProjects.Num();
	for (int32 i = 0; bSame && i < Available.Num(); ++i)
	{
		const FTurboTwinProjectInfo& Want = Available[i];
		const FTurboTwinProjectInfo* Known = SelectorProjects.FindByPredicate([&Want](const FTurboTwinProjectInfo& P) { return P.ModuleName == Want.ModuleName; });
		bSame = Known && Known->bHasLocation == Want.bHasLocation
			&& Known->Latitude == Want.Latitude && Known->Longitude == Want.Longitude
			&& Known->DisplayName == Want.DisplayName;
	}
	if (!bSame)
	{
		RebuildSelector(Available);
	}

	UpdatePendingSpider();
	UpdateIdleRotation();
}

void UTurboTwinBootstrapMenuSubsystem::RebuildSelector(const TArray<FTurboTwinProjectInfo>& Available)
{
	using namespace TurboTwinProjectSelector;
	ClearPins();

	if (SelectorProjects.IsEmpty() && !Available.IsEmpty())
	{
		SelectorShownTime = FPlatformTime::Seconds();
	}

	// Arrow order: west to east by longitude, so the arrow matches the camera's turn;
	// projects without a location follow, by name.
	SelectorProjects = Available;
	SelectorProjects.StableSort([](const FTurboTwinProjectInfo& A, const FTurboTwinProjectInfo& B)
	{
		if (A.bHasLocation != B.bHasLocation)
		{
			return A.bHasLocation;
		}
		if (A.bHasLocation && A.Longitude != B.Longitude)
		{
			return A.Longitude < B.Longitude;
		}
		return A.DisplayName < B.DisplayName;
	});

	// Keep the selection across rebuilds; otherwise start on the last-used project.
	UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	auto Has = [this](const FString& Module)
	{
		return SelectorProjects.ContainsByPredicate([&Module](const FTurboTwinProjectInfo& P) { return P.ModuleName == Module; });
	};
	if (!Has(SelectedModule))
	{
		const FString LastUsed = Twins ? Twins->GetLastUsedProject() : FString();
		SelectedModule = Has(LastUsed) ? LastUsed : (SelectorProjects.Num() > 0 ? SelectorProjects[0].ModuleName : FString());
	}

	UWorld* World = GetWorld();
	if (World && Twins)
	{
		for (const FTurboTwinProjectInfo& Project : SelectorProjects)
		{
			if (!Project.bHasLocation)
			{
				continue;
			}
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			// BeginPlay registers the pin with the cluster manager (EnsureClusterManager).
			if (AProjectPinActor* Pin = World->SpawnActor<AProjectPinActor>(AProjectPinActor::StaticClass(), FTransform::Identity, Params))
			{
				Pin->SetupPin(Project.ModuleName, FText::FromString(Project.DisplayName), Project.Latitude, Project.Longitude, Project.Altitude);
				Pin->OnPinClicked.AddUObject(this, &UTurboTwinBootstrapMenuSubsystem::HandlePinClicked);
				Pins.Add(Pin);
			}
		}

		// The marker tuning is for twins at site scale. While pins show: full detail at orbit
		// range, the menu accent for the selected ring, and no occlusion trace (a pin sits on
		// the globe tiles, not above them). ClearPins restores all of it.
		if (Pins.Num() > 0)
		{
			UTwinIconClusterManager* ClusterManager = Twins->EnsureClusterManager();
			if (!bClusterOverridden)
			{
				SavedSelectedIconColor = ClusterManager->SelectedIconColor;
				bClusterOverridden = true;
			}
			ClusterManager->CloseDistanceThreshold = GlobeMarkerDetailDistance;
			ClusterManager->FarDistanceThreshold = GlobeMarkerDetailDistance;
			ClusterManager->SetSelectedIconColor(AccentColor());
			ClusterManager->SetOcclusionMode(EMarkerOcclusionMode::None);
			ClusterManager->SetHideLabels(false); // the project name is the point of a pin; ClearPins restores the user's choice
			ClusterManager->MarkDirty();
		}
	}

	ApplySelection();
}

void UTurboTwinBootstrapMenuSubsystem::StepProjectSelection(int32 Direction)
{
	if (const FTurboTwinProjectInfo* Target = GetStepTarget(Direction))
	{
		SelectProject(Target->ModuleName);
	}
}

int32 UTurboTwinBootstrapMenuSubsystem::GetPlacedProjectCount() const
{
	// RebuildSelector sorts the placed projects first.
	int32 Count = 0;
	while (Count < SelectorProjects.Num() && SelectorProjects[Count].bHasLocation)
	{
		++Count;
	}
	return Count;
}

int32 UTurboTwinBootstrapMenuSubsystem::GetSelectedPlacedIndex() const
{
	const int32 Index = SelectorProjects.IndexOfByPredicate([this](const FTurboTwinProjectInfo& P) { return P.ModuleName == SelectedModule; });
	return Index != INDEX_NONE && SelectorProjects[Index].bHasLocation ? Index : INDEX_NONE;
}

const FTurboTwinProjectInfo* UTurboTwinBootstrapMenuSubsystem::GetStepTarget(int32 Direction) const
{
	const int32 Placed = GetPlacedProjectCount();
	if (Placed == 0)
	{
		return nullptr;
	}
	// From a project without a location, the arrows enter the placed run at either end.
	const int32 Current = GetSelectedPlacedIndex();
	const int32 From = Current != INDEX_NONE ? Current : (Direction < 0 ? 0 : -1);
	const FTurboTwinProjectInfo& Target = SelectorProjects[(From + (Direction < 0 ? -1 : 1) + Placed) % Placed];
	return Target.ModuleName == SelectedModule ? nullptr : &Target;
}

bool UTurboTwinBootstrapMenuSubsystem::AreProjectLocationsPending() const
{
	const USTDBOrganizationSubsystem* Org = GEngine ? GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>() : nullptr;
	return Org && Org->IsProjectLocationsPending();
}

void UTurboTwinBootstrapMenuSubsystem::SelectProject(const FString& ModuleName)
{
	if (ModuleName == SelectedModule
		|| !SelectorProjects.ContainsByPredicate([&ModuleName](const FTurboTwinProjectInfo& P) { return P.ModuleName == ModuleName; }))
	{
		return;
	}
	SelectedModule = ModuleName;
	ApplySelection();
}

const FTurboTwinProjectInfo* UTurboTwinBootstrapMenuSubsystem::GetSelectedProject() const
{
	return SelectorProjects.FindByPredicate([this](const FTurboTwinProjectInfo& P) { return P.ModuleName == SelectedModule; });
}

void UTurboTwinBootstrapMenuSubsystem::ConfirmSelectedProject()
{
	const FTurboTwinProjectInfo* Selected = GetSelectedProject();
	UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!Selected || !Twins)
	{
		return;
	}
	// The last-used project is preselected, so a click or Enter that lands while the window
	// opens (meant for the browser or launcher) would enter it unseen. Seen in a packaged run:
	// confirmed 0.84 s after the selector appeared.
	constexpr double ConfirmGraceSeconds = 1.5;
	if (FPlatformTime::Seconds() - SelectorShownTime < ConfirmGraceSeconds)
	{
		UE_LOG(LogTemp, Log, TEXT("[TurboTwin] Selector: ignored a confirm in the first %.1f s"), ConfirmGraceSeconds);
		return;
	}
	const FTurboTwinProjectInfo Project = *Selected;

	// An idle turn or an unfinished refocus may have the site off screen: turn back onto it.
	// The dive's fly-in waits until the camera arrived (EGlobeDivePhase::Refocus).
	FocusCameraOnSelection();

	// Load-bearing: session ready re-initializes the shared cluster manager and registers
	// the project's twins while this world is still current, so the pins must be gone
	// first or twins and pins cluster together.
	ClearPins();
	SelectorProjects.Reset();

	// Before the connect: the dive must hold the travel from the first session ready on.
	StartDive(Project);
	Twins->ConfirmProjectSelection(Project.ModuleName);
}

void UTurboTwinBootstrapMenuSubsystem::HandlePinClicked(AProjectPinActor* Pin)
{
	if (Pin)
	{
		SelectProject(Pin->GetProjectId());
	}
}

void UTurboTwinBootstrapMenuSubsystem::ApplySelection()
{
	for (const TWeakObjectPtr<AProjectPinActor>& Weak : Pins)
	{
		if (AProjectPinActor* Pin = Weak.Get())
		{
			Pin->SetPinSelected(Pin->GetProjectId() == SelectedModule);
		}
	}

	FocusCameraOnSelection();

	// Open the selected pin's cluster as a spider once the camera has arrived there
	// (UpdatePendingSpider): clusters are screen-space, so they change while it turns.
	const FTurboTwinProjectInfo* Selected = GetSelectedProject();
	bSpiderPending = Selected && Selected->bHasLocation;
}

void UTurboTwinBootstrapMenuSubsystem::NoteUserInput()
{
	LastUserInputTime = FPlatformTime::Seconds();
	if (bIdleRotating)
	{
		SetIdleRotation(false); // stop at once, not at the next 4 Hz refresh
	}
}

void UTurboTwinBootstrapMenuSubsystem::UpdateIdleRotation()
{
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	const double Delay = Settings ? Settings->GlobeIdleRotateDelaySeconds : 5.0;
	const bool bIdle = FPlatformTime::Seconds() - LastUserInputTime >= Delay;
	if (bIdle != bIdleRotating && !IsDiving())
	{
		SetIdleRotation(bIdle);
	}
}

void UTurboTwinBootstrapMenuSubsystem::SetIdleRotation(bool bRotate)
{
	using namespace TurboTwinProjectSelector;
	bIdleRotating = bRotate;
	ATurboTwinCameraController* Controller = nullptr;
	UTurboTwinCameraEarthOrbitComponent* Orbit = GetEarthOrbit(GetWorld(), Controller);
	if (!Orbit)
	{
		return;
	}
	if (bRotate)
	{
		// A spider is laid out in screen space when it opens; on a turning globe its legs
		// would stay put while its pins rotate away behind the globe.
		UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
		UTwinIconClusterManager* ClusterManager = Twins ? Twins->GetClusterManager() : nullptr;
		if (ClusterManager && ClusterManager->GetExpandedClusterIndex() != INDEX_NONE)
		{
			ClusterManager->CollapseExpandedCluster();
		}
		bSpiderPending = false;
	}
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	Orbit->SetAutoRotateSpeed(bRotate ? (Settings ? Settings->GlobeIdleRotateSpeed : 2.f) : 0.f);

	// A zoomed-in camera eases back out to the start-of-play distance while idle. The orbit
	// interpolates yaw, pitch and zoom at one speed, so the idle turn runs it slowly; input
	// stops the zoom where it is and gives the selector's refocus speed back.
	if (bRotate)
	{
		Orbit->PositionInterpSpeed = RefocusInterpSpeed(Settings ? Settings->GlobeIdleZoomOutSeconds : 10.f);
		bOrbitSpeedOverridden = true;
		if (Orbit->TargetDistance < Orbit->DefaultDistance)
		{
			Orbit->TargetDistance = Orbit->DefaultDistance;
		}
	}
	else
	{
		Orbit->PositionInterpSpeed = RefocusInterpSpeed(Settings ? Settings->GlobeRefocusSeconds : 1.5f);
		Orbit->TargetDistance = Orbit->CurrentDistance;
	}
}

void UTurboTwinBootstrapMenuSubsystem::FocusCameraOnSelection()
{
	using namespace TurboTwinProjectSelector;
	if (IsDiving())
	{
		return; // the dive has the camera; a climb back refocuses when it ends
	}
	UWorld* World = GetWorld();
	ATurboTwinCameraController* Controller = nullptr;
	UTurboTwinCameraEarthOrbitComponent* Orbit = GetEarthOrbit(World, Controller);
	if (!Controller || !Orbit)
	{
		return; // the host uses another camera; the pins still work
	}
	if (Controller->GetTurboTwinCameraMode() != ETurboTwinCameraMode::EarthOrbit)
	{
		Controller->EnterEarthOrbitMode();
	}
	if (!Orbit->IsActive())
	{
		return; // no georeference in this world
	}
	// Browse from orbit range even if the camera started close to the ground.
	if (Orbit->TargetDistance < Orbit->MinDistance)
	{
		Orbit->TargetDistance = Orbit->DefaultDistance;
	}

	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	// The refocus turn takes GlobeRefocusSeconds; the selector ending restores the orbit's own speed (SyncSelector).
	Orbit->PositionInterpSpeed = RefocusInterpSpeed(Settings ? Settings->GlobeRefocusSeconds : 1.5f);
	bOrbitSpeedOverridden = true;

	const FTurboTwinProjectInfo* Selected = GetSelectedProject();
	if (!Selected || !Selected->bHasLocation)
	{
		return; // nowhere to turn to; the camera stays (the idle turn is UpdateIdleRotation's)
	}

	// An Earth Orbit retarget at the current distance: point the orbit's yaw/pitch (the
	// camera's direction from the Earth center, where the orbit keeps the pawn) at the site
	// and let the orbit interpolate there. No flight, so no terrain or obstacle traces.
	const APawn* Pawn = Controller->GetPawn();
	const FVector Site = UCoordinateConversionLibrary::GeoToUnreal(World, FGeographicCoordinates(Selected->Longitude, Selected->Latitude, Selected->Altitude));
	const FVector Direction = (Site - Pawn->GetActorLocation()).GetSafeNormal();
	if (Site.IsZero() || Direction.IsNearlyZero())
	{
		return;
	}
	const float Yaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X)));
	const float Pitch = static_cast<float>(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Direction.Z, -1.0, 1.0))));
	Orbit->TargetYaw = Orbit->CurrentYaw + FMath::FindDeltaAngleDegrees(Orbit->CurrentYaw, Yaw); // the short way round
	Orbit->TargetPitch = Pitch;
}

bool UTurboTwinBootstrapMenuSubsystem::IsCameraSettled() const
{
	using namespace TurboTwinProjectSelector;
	ATurboTwinCameraController* Controller = nullptr;
	const UTurboTwinCameraEarthOrbitComponent* Orbit = GetEarthOrbit(GetWorld(), Controller);
	return !Orbit || !Orbit->IsActive()
		|| (FMath::Abs(Orbit->TargetYaw - Orbit->CurrentYaw) < SettledAngleDegrees
			&& FMath::Abs(Orbit->TargetPitch - Orbit->CurrentPitch) < SettledAngleDegrees);
}

void UTurboTwinBootstrapMenuSubsystem::UpdatePendingSpider()
{
	if (!bSpiderPending || !IsCameraSettled())
	{
		return;
	}
	bSpiderPending = false;

	UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	UTwinIconClusterManager* ClusterManager = Twins ? Twins->GetClusterManager() : nullptr;
	const TWeakObjectPtr<AProjectPinActor>* Found = Pins.FindByPredicate([this](const TWeakObjectPtr<AProjectPinActor>& Weak)
	{
		return Weak.IsValid() && Weak->GetProjectId() == SelectedModule;
	});
	if (!ClusterManager || !Found)
	{
		return;
	}

	// Same-site projects stay clustered at orbit range: open the selected one's cluster as
	// a spider (SetPinSelected highlights its own leg), and close any other one.
	const int32 Cluster = ClusterManager->FindClusterForTwin(Found->Get());
	if (Cluster != INDEX_NONE && ClusterManager->GetExpandedClusterIndex() != Cluster)
	{
		ClusterManager->ExpandCluster(Cluster, /*bKeepOpenOnLeave=*/ true); // stays while the cursor goes to the arrows or Confirm
	}
	else if (Cluster == INDEX_NONE && ClusterManager->GetExpandedClusterIndex() != INDEX_NONE)
	{
		ClusterManager->CollapseExpandedCluster();
	}
}

void UTurboTwinBootstrapMenuSubsystem::ClearPins()
{
	UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	UTwinIconClusterManager* ClusterManager = Twins ? Twins->GetClusterManager() : nullptr;
	if (ClusterManager && Pins.Num() > 0 && ClusterManager->GetExpandedClusterIndex() != INDEX_NONE)
	{
		ClusterManager->CollapseExpandedCluster(/*bImmediate=*/ true); // the spider holds the pins
	}

	const UWorld* World = GetWorld();
	const bool bTearingDown = !World || World->bIsTearingDown;
	for (const TWeakObjectPtr<AProjectPinActor>& Weak : Pins)
	{
		if (AProjectPinActor* Pin = Weak.Get())
		{
			Pin->OnPinClicked.RemoveAll(this);
			if (ClusterManager)
			{
				ClusterManager->UnregisterMarker(Pin);
			}
			if (!bTearingDown)
			{
				Pin->Destroy(); // a world in teardown destroys them itself
			}
		}
	}
	Pins.Reset();
	bSpiderPending = false;

	if (bClusterOverridden && ClusterManager && Twins)
	{
		// Back to the user's marker preferences (thresholds, occlusion) and selection color.
		// A shut-down manager (world cleanup) gets them from its next Initialize anyway.
		if (ClusterManager->IsInitialized())
		{
			ClusterManager->ApplyMarkerDisplayState(Twins->GetMarkerDisplayState());
		}
		ClusterManager->SetSelectedIconColor(SavedSelectedIconColor);
	}
	bClusterOverridden = false;
}

//~ End Project Selector

//~ Begin Globe Dive

void UTurboTwinBootstrapMenuSubsystem::StartDive(const FTurboTwinProjectInfo& Project)
{
	using namespace TurboTwinProjectSelector;
	UWorld* World = GetWorld();
	UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	ATurboTwinCameraController* Controller = nullptr;
	const UTurboTwinCameraEarthOrbitComponent* Orbit = GetEarthOrbit(World, Controller);
	ATurboTwinCameraPawn* Pawn = Controller ? Cast<ATurboTwinCameraPawn>(Controller->GetPawn()) : nullptr;
	FTransform Frame;
	if (IsDiving() || !Project.bHasLocation || !Twins || !Pawn || !Pawn->CameraArm || !Pawn->ViewCamera
		|| !Orbit || !Orbit->IsActive()
		|| !GetSiteFrame(World, Project.Latitude, Project.Longitude, Project.Altitude, Frame))
	{
		return; // no site or no globe camera: the level opens as it always did, without a dive
	}

	DiveLatitude = Project.Latitude;
	DiveLongitude = Project.Longitude;
	DiveSiteAltitude = Project.Altitude;

	// Earth Orbit keeps the camera until it is over the site (TickDive starts the fly-in then).
	DivePhase = EGlobeDivePhase::Refocus;
	DivePhaseSeconds = 0.f;
	DiveT = 0.f;
	DiveLastReported = -1.f;
	DiveReportTime = 0.0;
	DiveProgressRate = 0.f;
	DiveDesiredSpeed = (TurboTwinProjectSelector::DiveBottomT - TurboTwinProjectSelector::DiveTopT) / TurboTwinProjectSelector::DiveSlowStartSeconds;
	DiveSpeed = DiveDesiredSpeed;
	DiveFinishSpeed = -1.f;
	DiveHeadingDeg = 0.f;
	DiveHeadingSpeed = 0.f;
	Twins->SetGlobeDiveActive(true);
	DiveTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UTurboTwinBootstrapMenuSubsystem::TickDive));
	UE_LOG(LogTemp, Log, TEXT("TurboTwinBootstrapMenu: globe dive toward '%s' (%.5f, %.5f)"), *Project.ModuleName, DiveLatitude, DiveLongitude);
}

void UTurboTwinBootstrapMenuSubsystem::BeginFlyIn()
{
	using namespace TurboTwinProjectSelector;
	UWorld* World = GetWorld();
	ATurboTwinCameraController* Controller = nullptr;
	GetEarthOrbit(World, Controller);
	ATurboTwinCameraPawn* Pawn = Controller ? Cast<ATurboTwinCameraPawn>(Controller->GetPawn()) : nullptr;
	FTransform Frame;
	if (!Pawn || !Pawn->CameraArm || !Pawn->ViewCamera
		|| !GetSiteFrame(World, DiveLatitude, DiveLongitude, DiveSiteAltitude, Frame))
	{
		return;
	}

	// Leaving Earth Orbit puts the pawn where the camera is (arm length 0). The dive then sets
	// the arm's rotation itself: the view leans with the site's horizon, far from the world
	// axes, and FreeLook's control rotation would clamp its pitch and roll.
	bDiveSavedNavigationLock = Controller->IsUserNavigationLocked();
	Controller->SetUserNavigationLocked(true);
	const FQuat StartRotation = Controller->GetControlRotation().Quaternion();
	Controller->SetTurboTwinCameraMode(ETurboTwinCameraMode::FreeLook);
	Pawn->CameraArm->bUsePawnControlRotation = false;
	Pawn->CameraArm->SetUsingAbsoluteRotation(true);

	DiveStartLocal = Frame.InverseTransformPosition(Pawn->GetActorLocation());
	DiveStartLocalRotation = Frame.InverseTransformRotation(StartRotation);
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	DiveStartHeight = FMath::Max(DiveStartLocal.Z / 100.0, Settings ? static_cast<double>(Settings->GlobeDiveBottomAltitude) : 2000.0);
	DiveStartFov = Pawn->ViewCamera->FieldOfView;

	DivePhase = EGlobeDivePhase::FlyIn;
	DivePhaseSeconds = 0.f;
}

bool UTurboTwinBootstrapMenuSubsystem::TickDive(float DeltaTime)
{
	using namespace TurboTwinProjectSelector;
	UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	if (!Twins || !Settings || !IsDiving())
	{
		DiveTickerHandle.Reset();
		StopDive(/*bBackToOrbit=*/ false);
		return false;
	}
	const float Step = FMath::Min(DeltaTime, MaxDiveStepSeconds);
	const FTurboTwinBootstrapStatus Status = Twins->GetBootstrapStatus();

	if (DivePhase != EGlobeDivePhase::Climb)
	{
		if (Status.Stage == ETurboTwinBootstrapStage::LoadingSurfaces || Status.Stage == ETurboTwinBootstrapStage::Ready)
		{
			// No travel (the project has no startup map): it loads in this world. Stop here
			// and let the project origin teleport place the camera, as it does without a dive.
			Twins->SetGlobeDiveActive(false);
			DiveTickerHandle.Reset();
			StopDive(/*bBackToOrbit=*/ false);
			Twins->ApplyProjectStartPose(GetWorld());
			return false;
		}
		if (IsDiveFailureStage(Status.Stage))
		{
			// NoLevel, Error, NoRole, a timed-out connect...: back up to orbit. The Notice
			// screen (or the selector, after a timeout) shows meanwhile. No fade has started.
			UE_LOG(LogTemp, Log, TEXT("TurboTwinBootstrapMenu: globe dive stopped at stage %d; climbing back to orbit"), static_cast<int32>(Status.Stage));
			Twins->SetGlobeDiveActive(false);
			if (DivePhase == EGlobeDivePhase::Refocus)
			{
				DiveTickerHandle.Reset();
				StopDive(/*bBackToOrbit=*/ true); // the camera never left Earth Orbit: nothing to climb
				return false;
			}
			DivePhase = EGlobeDivePhase::Climb;
		}
	}

	switch (DivePhase)
	{
	case EGlobeDivePhase::Refocus:
		// Capped, so an orbit that never settles (a turn something else keeps driving) still dives.
		DivePhaseSeconds += Step;
		if (!IsCameraSettled() && DivePhaseSeconds < 2.f * Settings->GlobeRefocusSeconds)
		{
			return true;
		}
		BeginFlyIn(); // when it cannot place the site, ApplyDivePose cannot either and ends the dive
		break;
	case EGlobeDivePhase::FlyIn:
	{
		DivePhaseSeconds += Step;
		const float Alpha = FMath::Clamp(DivePhaseSeconds / FMath::Max(Settings->GlobeDiveFlyInSeconds, 0.1f), 0.f, 1.f);
		DiveT = DiveTopT * FMath::InterpEaseInOut(0.f, 1.f, Alpha, 2.f); // turn only: the height holds
		if (Alpha >= 1.f)
		{
			DivePhase = EGlobeDivePhase::Descent;
		}
		break;
	}
	case EGlobeDivePhase::Descent:
	{
		// One calm, constant speed rather than chasing the coarse progress reports (a pak
		// download reports every few percent; chasing them read as the app lagging). The
		// speed starts very slow, is re-picked only when a report changes it noticeably,
		// eases into each change, and always lands a bit behind the download's own pace.
		// The camera never passes the real progress: if it catches up (a stalled download)
		// it holds its height and eases into a slow turn around the site. Once loaded, the
		// rest of the descent goes in DiveFinishSeconds.
		const float Span = DiveBottomT - DiveTopT;
		const float Reported = DiveLoadProgress(Status);
		const bool bLoaded = Twins->IsStartupTravelHeld() || Reported >= 1.f;
		const double Now = FPlatformTime::Seconds();
		if (Reported != DiveLastReported)
		{
			const double SinceLast = Now - DiveReportTime;
			if (Status.Stage == ETurboTwinBootstrapStage::Downloading && DiveLastReported >= 0.f && Reported > DiveLastReported && SinceLast > 0.05)
			{
				const float Rate = static_cast<float>((Reported - DiveLastReported) / SinceLast);
				DiveProgressRate = DiveProgressRate > 0.f ? FMath::Lerp(DiveProgressRate, Rate, 0.5f) : Rate;
			}
			DiveLastReported = Reported;
			DiveReportTime = Now;

			if (!bLoaded && DiveProgressRate > 0.f)
			{
				const float SecondsLeft = FMath::Max((1.f - Reported) / DiveProgressRate, 1.f);
				const float Paced = DiveSpeedFactor * (DiveBottomT - DiveT) / SecondsLeft;
				if (FMath::Abs(Paced - DiveDesiredSpeed) > DiveSpeedHysteresis * DiveDesiredSpeed)
				{
					DiveDesiredSpeed = Paced;
				}
			}
		}

		if (bLoaded && DiveFinishSpeed < 0.f)
		{
			// Picked once, so the finish runs at one speed instead of creeping in asymptotically.
			DiveFinishSpeed = FMath::Max(DiveSpeed, (DiveBottomT - DiveT) / DiveFinishSeconds);
		}
		const float Want = bLoaded ? DiveFinishSpeed : DiveDesiredSpeed;
		DiveSpeed = FMath::FInterpTo(DiveSpeed, Want, Step, bLoaded ? 2.f : 0.4f);

		const float Next = DiveT + DiveSpeed * Step;
		const float Ceiling = bLoaded ? DiveBottomT : FMath::Min(DiveBottomT, DiveTopT + Span * Reported);
		const bool bHeld = !bLoaded && Next >= Ceiling;
		DiveT = FMath::Max(DiveT, FMath::Min(Next, Ceiling));

		DiveHeadingSpeed = FMath::FInterpTo(DiveHeadingSpeed, bHeld ? DiveHeadingDegPerSecond : 0.f, Step, 0.5f);
		DiveHeadingDeg += DiveHeadingSpeed * Step;
		if (Twins->IsStartupTravelHeld() && DiveT >= DiveBottomT - KINDA_SMALL_NUMBER)
		{
			DivePhase = EGlobeDivePhase::FinalApproach;
			DivePhaseSeconds = 0.f;
		}
		break;
	}
	case EGlobeDivePhase::FinalApproach:
	{
		DivePhaseSeconds += Step;
		DiveHeadingSpeed = FMath::FInterpTo(DiveHeadingSpeed, 0.f, Step, 0.5f); // a stall's turn winds down
		DiveHeadingDeg += DiveHeadingSpeed * Step;
		const float Alpha = FMath::Clamp(DivePhaseSeconds / FMath::Max(Settings->GlobeDiveFinalApproachSeconds, 0.1f), 0.f, 1.f);
		DiveT = DiveBottomT + (1.f - DiveBottomT) * FMath::InterpEaseInOut(0.f, 1.f, Alpha, 2.f); // braking
		if (Alpha >= 1.f)
		{
			DivePhase = EGlobeDivePhase::Released;
			Twins->ReleaseHeldStartupTravel(); // fade to black, then OpenLevel
		}
		break;
	}
	case EGlobeDivePhase::Climb:
		DiveT = FMath::Max(0.f, DiveT - Step / FMath::Max(Settings->GlobeDiveFlyInSeconds, 0.1f));
		break;
	default:
		break;
	}

	const bool bPosed = ApplyDivePose();
	if (!bPosed || (DivePhase == EGlobeDivePhase::Climb && DiveT <= 0.f))
	{
		DiveTickerHandle.Reset();
		StopDive(/*bBackToOrbit=*/ true);
		return false;
	}
	return true;
}

bool UTurboTwinBootstrapMenuSubsystem::ApplyDivePose()
{
	using namespace TurboTwinProjectSelector;
	UWorld* World = GetWorld();
	ATurboTwinCameraController* Controller = nullptr;
	GetEarthOrbit(World, Controller);
	ATurboTwinCameraPawn* Pawn = Controller ? Cast<ATurboTwinCameraPawn>(Controller->GetPawn()) : nullptr;
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	FTransform Frame;
	if (!Pawn || !Pawn->CameraArm || !Pawn->ViewCamera || !Settings
		|| !GetSiteFrame(World, DiveLatitude, DiveLongitude, DiveSiteAltitude, Frame))
	{
		return false;
	}

	// Height above the site (m): log scale through each segment of DiveT.
	const double Bottom = Settings->GlobeDiveBottomAltitude;
	const double Final = Settings->GlobeDiveFinalAltitude;
	const float FlyInAlpha = FMath::Clamp(DiveT / DiveTopT, 0.f, 1.f);
	const float DescentAlpha = FMath::Clamp((DiveT - DiveTopT) / (DiveBottomT - DiveTopT), 0.f, 1.f);
	const float FinalAlpha = FMath::Clamp((DiveT - DiveBottomT) / (1.f - DiveBottomT), 0.f, 1.f);
	const double Height = DiveT < DiveTopT ? DiveStartHeight
		: DiveT < DiveBottomT ? LogLerp(DiveStartHeight, Bottom, DescentAlpha)
		: LogLerp(Bottom, Final, FinalAlpha);

	// Straight down until the final approach, which tilts to GlobeDiveFinalPitch. The camera
	// backs off south so it keeps looking at the site: north is up on screen.
	const float Pitch = FMath::Lerp(-90.f, Settings->GlobeDiveFinalPitch, FinalAlpha);
	const double PitchRad = FMath::DegreesToRadians(static_cast<double>(Pitch));
	const double HeightCm = Height * 100.0;
	FVector LocalPosition(-HeightCm * FMath::Cos(PitchRad) / FMath::Max(-FMath::Sin(PitchRad), 0.01), 0.0, HeightCm);
	FQuat LocalRotation = FRotator(Pitch, 0.f, 0.f).Quaternion();

	// The slow turn around the site (0 through the fly-in): spin the pose about the local up axis.
	if (DiveHeadingDeg != 0.f)
	{
		const FQuat Spin(FVector::UpVector, FMath::DegreesToRadians(static_cast<double>(DiveHeadingDeg)));
		LocalPosition = Spin.RotateVector(LocalPosition);
		LocalRotation = Spin * LocalRotation;
	}

	// The fly-in blends out of the orbit pose it started from (its small sideways offset and its view).
	if (DiveT < DiveTopT)
	{
		LocalPosition += (1.f - FlyInAlpha) * FVector(DiveStartLocal.X, DiveStartLocal.Y, 0.0);
		LocalRotation = FQuat::Slerp(DiveStartLocalRotation, LocalRotation, FlyInAlpha);
	}

	// FOV kick: widens through the fly-in, holds through the descent, brakes back in the final approach.
	const float Fov = DiveT < DiveTopT ? FMath::Lerp(DiveStartFov, Settings->GlobeDiveFovMax, FlyInAlpha)
		: FMath::Lerp(Settings->GlobeDiveFovMax, Settings->GlobeDiveFovMin, FinalAlpha);

	Pawn->SetActorLocation(Frame.TransformPosition(LocalPosition));
	Pawn->CameraArm->SetWorldRotation(Frame.TransformRotation(LocalRotation));
	Pawn->ViewCamera->SetFieldOfView(Fov);
	return true;
}

void UTurboTwinBootstrapMenuSubsystem::StopDive(bool bBackToOrbit)
{
	using namespace TurboTwinProjectSelector;
	// A dive that ends without releasing its own travel (no pose, a climb) drops the travel
	// hold, so a held or later startup map opens as it would without a dive.
	if (DivePhase != EGlobeDivePhase::Released)
	{
		if (UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
		{
			Twins->SetGlobeDiveActive(false);
		}
	}
	const bool bTookCamera = DivePhase != EGlobeDivePhase::Refocus;
	DivePhase = EGlobeDivePhase::None;
	if (!bTookCamera)
	{
		// Earth Orbit still has the camera. Back on the selector, it turns to its selection.
		if (bBackToOrbit && SelectorProjects.Num() > 0)
		{
			FocusCameraOnSelection();
		}
		return;
	}
	ATurboTwinCameraController* Controller = nullptr;
	GetEarthOrbit(GetWorld(), Controller);
	ATurboTwinCameraPawn* Pawn = Controller ? Cast<ATurboTwinCameraPawn>(Controller->GetPawn()) : nullptr;
	if (!Controller || !Pawn)
	{
		return;
	}
	if (Pawn->CameraArm)
	{
		// FreeLook looks along the control rotation again, from where the dive left the view.
		Controller->SetControlRotation(Pawn->CameraArm->GetComponentRotation());
		Pawn->CameraArm->SetUsingAbsoluteRotation(false);
		Pawn->CameraArm->bUsePawnControlRotation = true;
	}
	if (Pawn->ViewCamera)
	{
		Pawn->ViewCamera->SetFieldOfView(DiveStartFov);
	}
	Controller->SetUserNavigationLocked(bDiveSavedNavigationLock);
	if (bBackToOrbit)
	{
		// The climb ended on the orbit pose the dive left: Earth Orbit picks up from there.
		Controller->EnterEarthOrbitMode();
		if (SelectorProjects.Num() > 0)
		{
			FocusCameraOnSelection(); // back on the selector (a timed-out connect): turn to its selection
		}
	}
}

//~ End Globe Dive
