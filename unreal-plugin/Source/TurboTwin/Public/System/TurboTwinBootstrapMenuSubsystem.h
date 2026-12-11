// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/EngineTypes.h" // FTimerHandle
#include "Containers/Ticker.h"
#include "TurboTwinSubsystem.h" // FTurboTwinProjectInfo, ETurboTwinBootstrapStage
#include "TurboTwinBootstrapMenuSubsystem.generated.h"

class AProjectPinActor;
class IInputProcessor;
class STurboTwinBootstrapMenu;
class SWidget;
class UTurboTwinUIVisibilitySubsystem;
struct FKeyEvent;
struct FTurboTwinBootstrapStatus;

/**
 * @brief Shows the bootstrap menu over the bootstrap world while a session starts.
 *
 * Reads UTurboTwinSubsystem::GetBootstrapStatus on every OnBootstrapStatusChanged
 * and on a 4 Hz poll (download progress and rate), and shows, updates or removes
 * STurboTwinBootstrapMenu: shown on the project selector path from sign-in on (SignIn,
 * WaitingForBrowser, Connecting, ProjectSelect, SignInFailed), while loading the project,
 * checking, downloading or opening the startup-map level, while the ground surfaces load
 * (LoadingSurfaces), and when that level is missing or failed; hidden when Idle or
 * Ready. The startup-map travel destroys the bootstrap world and this subsystem with
 * it; the level world's own instance shows the menu again for LoadingSurfaces. Other
 * stages never show it in the startup map's own world (DidOpenStartupMap). While
 * shown it collapses the direct-login widget (UTurboTwinSubsystem::ActiveLoginWidget) and
 * hides the HUD (UTurboTwinUIVisibilitySubsystem), and restores both when it hides.
 *
 * Owns the globe project selector of this world while the stage is ProjectSelect: one
 * AProjectPinActor per located project in the icon-cluster manager, the single selection
 * (arrows, pin clicks and spider legs all set it; the pin is highlighted and the Earth
 * Orbit camera turns to it), and Confirm, which removes the pins and connects.
 *
 * Kill switch: CVar `tt.BootstrapMenu` 0.
 *
 * UWorldSubsystem (game worlds only), like UTurboTwinVisualLoadQueueSubsystem.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinBootstrapMenuSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	//~ Begin Project Selector (called by STurboTwinBootstrapMenu)

	/** @brief Select the next project west (Direction < 0) or east (> 0), wrapping around. */
	void StepProjectSelection(int32 Direction);

	/** @brief Select a project by module name; ignored when it is not in the selector. */
	void SelectProject(const FString& ModuleName);

	/** @brief Remove the pins, then connect to the selected project (UTurboTwinSubsystem::ConfirmProjectSelection). */
	void ConfirmSelectedProject();

	/** @brief The selected project, or null while the selector has no projects. */
	const FTurboTwinProjectInfo* GetSelectedProject() const;

	/** @brief Number of projects in the selector (placed and not). */
	int32 GetSelectorProjectCount() const { return SelectorProjects.Num(); }

	/** @brief The selector's projects: the placed ones west to east, then those without a location, by name. */
	const TArray<FTurboTwinProjectInfo>& GetSelectorProjects() const { return SelectorProjects; }

	/** @brief Number of projects with a location: the ones the arrows step through. */
	int32 GetPlacedProjectCount() const;

	/** @brief The selected project's index among the placed ones, or INDEX_NONE when it has no location. */
	int32 GetSelectedPlacedIndex() const;

	/** @brief The project an arrow would select (Direction < 0 west, > 0 east), or null when it would not move. */
	const FTurboTwinProjectInfo* GetStepTarget(int32 Direction) const;

	/** @brief True while the org is still answering where the projects are (get_project_locations, retries included). */
	bool AreProjectLocationsPending() const;

	/** @brief True while the camera dives toward a confirmed project or climbs back after a failure (the menu stops dimming the world). */
	bool IsDiving() const { return DivePhase != EGlobeDivePhase::None; }

	/** @brief Selector keys (Left/Right/Enter) from the input preprocessor, ahead of focus and the pawn's input. @return true when used. */
	bool HandleSelectorKey(const FKeyEvent& InKeyEvent);

	/** @brief Any real input (from the input preprocessor): restarts the idle clock and stops an idle globe turn. */
	void NoteUserInput();

	//~ End Project Selector

	/** The ^ on the ground screen: hide the menu and give the HUD (its load bar) back for the rest of LoadingSurfaces. */
	void MinimizeGroundScreen();

private:
	/** Where the globe dive is. Every phase drives the camera from the one scalar DiveT. */
	enum class EGlobeDivePhase : uint8
	{
		None,
		/** Earth Orbit still has the camera and turns it onto the site (Confirm may come mid-turn); the fly-in starts once it arrived. */
		Refocus,
		/** Time-driven ease-in from orbit to the top of the descent. */
		FlyIn,
		/** Loading progress drives the log-scale descent. */
		Descent,
		/** Level ready (travel held): time-driven approach to the final altitude and pitch. */
		FinalApproach,
		/** Fade and travel are with UTurboTwinSubsystem; the camera holds the final pose until the world goes. */
		Released,
		/** Loading failed: back up to the orbit pose the dive started from, then Earth Orbit again. */
		Climb
	};

	/** Start the dive toward Project after Confirm. Does nothing without a location, a camera pawn or an active Earth Orbit. */
	void StartDive(const FTurboTwinProjectInfo& Project);

	/** Refocus is over: take the camera from Earth Orbit and start the fly-in from where it is. Does nothing when the site cannot be placed. */
	void BeginFlyIn();

	/** Core ticker: advance DiveT from time or loading progress, then set the camera from it. */
	bool TickDive(float DeltaTime);

	/** Give the camera back: arm rotation, FOV and navigation lock; Earth Orbit again when bBackToOrbit. Drops the travel hold unless the dive was Released. */
	void StopDive(bool bBackToOrbit);

	/** Set pawn location, view rotation and FOV for DiveT. @return False when the site cannot be placed (no georeference). */
	bool ApplyDivePose();

	/** Run the project selector for @p Stage: pins and selection while ProjectSelect, none otherwise. */
	void SyncSelector(ETurboTwinBootstrapStage Stage);

	/** Take a new project list: arrow order, the selection to keep, one pin per located project. */
	void RebuildSelector(const TArray<FTurboTwinProjectInfo>& Available);

	/** Highlight the selected pin, turn the camera to it, and arm the spider for it. */
	void ApplySelection();

	/** Earth Orbit retarget onto the selected project at the current distance; slow auto-rotate without a location. */
	void FocusCameraOnSelection();

	/** True once the Earth Orbit camera has arrived at its target (or there is none). */
	bool IsCameraSettled() const;

	/** Open the selected pin's cluster as a spider once the camera settled (bSpiderPending). */
	void UpdatePendingSpider();

	/** Start the idle globe turn once the selector has had no input for GlobeIdleRotateDelaySeconds. */
	void UpdateIdleRotation();

	/** Start (closing any spider) or stop the idle globe turn. */
	void SetIdleRotation(bool bRotate);

	/** Last real input (key, mouse move, click, wheel), FPlatformTime seconds. */
	double LastUserInputTime = 0.0;

	/** True while the idle turn is running. */
	bool bIdleRotating = false;

	/** Unregister and destroy the pins and give the cluster manager back its marker settings. */
	void ClearPins();

	/** A pin's marker was clicked (a lone pin or a spider leg). */
	void HandlePinClicked(AProjectPinActor* Pin);

	/** Re-read the bootstrap status and show, update or hide the menu. */
	void Refresh();

	/** Add the menu to the game viewport (above the load bar). */
	void ShowMenu();

	/** Remove the menu from the game viewport, forget the rate samples, and give back the login dialog and the HUD. */
	void HideMenu();

	/**
	 * Hold the registered HUD hidden (UTurboTwinUIVisibilitySubsystem::SetUIHeld) or
	 * release it. Held from the first frame until the bootstrap stage is Ready, so the
	 * project selector, the menu and the ground download all run on a bare world. The
	 * hold is separate from the user's H toggle: H does nothing while held, and the
	 * release keeps the UI hidden if the user had hidden it. Re-applies the hide while
	 * held, for owners that show their overlays directly.
	 */
	void HoldHud(bool bHold);

	/**
	 * Record a download sample (the level pak in Downloading, the ground surface paks
	 * in LoadingSurfaces) and return the rate over the last few seconds.
	 * @return Bytes per second, or -1 while fewer than two samples exist or nothing downloads.
	 */
	double SampleDownloadRate(const FTurboTwinBootstrapStatus& Status);

	/** OnBootstrapStatusChanged binding on the engine subsystem. */
	FDelegateHandle StatusChangedHandle;

	/** 4 Hz Refresh heartbeat (download progress has no change event). */
	FTimerHandle PollTimerHandle;

	/** The menu while it is in the viewport. */
	TSharedPtr<STurboTwinBootstrapMenu> Menu;

	/** MinimizeGroundScreen was pressed; cleared by Refresh as soon as the stage is not LoadingSurfaces. */
	bool bGroundScreenMinimized = false;

	/** Slate input preprocessor feeding HandleSelectorKey, registered for this world's lifetime. */
	TSharedPtr<IInputProcessor> SelectorKeyProcessor;

	/** One download sample: when, and how many bytes were in by then. */
	struct FRateSample
	{
		double Time = 0.0;
		double Bytes = 0.0;
	};

	/** Samples of the current download, oldest first, within the rate window. */
	TArray<FRateSample> RateSamples;

	/** The login dialog's Slate root while the menu keeps it collapsed. */
	TWeakPtr<SWidget> HiddenLoginWidget;

	/** What the samples measure: the level asset id in Downloading, -1 for the ground surfaces in LoadingSurfaces. */
	int64 RateSource = 0;

	/** The visibility subsystem HoldHud holds; HoldHud(false) releases it. */
	TWeakObjectPtr<UTurboTwinUIVisibilitySubsystem> HeldUI;

	/** The selector's projects in arrow order (west to east, then those without a location). */
	TArray<FTurboTwinProjectInfo> SelectorProjects;

	/** Module name of the selected project. Kept across list rebuilds. */
	FString SelectedModule;

	/** FPlatformTime::Seconds when the selector got its projects; ConfirmSelectedProject ignores confirms shortly after. */
	double SelectorShownTime = 0.0;

	/** The globe pins this world spawned, one per located project. */
	TArray<TWeakObjectPtr<AProjectPinActor>> Pins;

	/** The selection changed and its cluster opens as a spider once the camera settles. */
	bool bSpiderPending = false;

	/** The cluster manager runs with the selector's marker settings (ClearPins restores them). */
	bool bClusterOverridden = false;

	/** The cluster manager's selected-icon color before the selector replaced it. */
	FLinearColor SavedSelectedIconColor = FLinearColor::White;

	/** The Earth Orbit runs at the selector's refocus speed (GlobeRefocusSeconds); restored when the selector ends. */
	bool bOrbitSpeedOverridden = false;

	//~ Begin Globe Dive

	EGlobeDivePhase DivePhase = EGlobeDivePhase::None;

	/** The dive's one scalar in [0, 1]: altitude, pitch and FOV are functions of it. */
	float DiveT = 0.f;

	/** Seconds into the current time-driven phase (FlyIn, FinalApproach). */
	float DivePhaseSeconds = 0.f;

	/** Descent pacing: the last reported load progress, when it came, and the measured rate
	 *  (progress per second), so the camera keeps moving between the coarse progress reports. */
	float DiveLastReported = -1.f;
	double DiveReportTime = 0.0;
	float DiveProgressRate = 0.f;

	/** Descent speed in DiveT per second, the pace it eases toward, and the finish speed (negative until loaded). */
	float DiveSpeed = 0.f;
	float DiveDesiredSpeed = 0.f;
	float DiveFinishSpeed = -1.f;

	/** Slow turn around the site while a stalled download holds the descent: angle and current speed (degrees, degrees/s). */
	float DiveHeadingDeg = 0.f;
	float DiveHeadingSpeed = 0.f;

	/** The site: degrees and meters, as in FTurboTwinProjectInfo. */
	double DiveLatitude = 0.0;
	double DiveLongitude = 0.0;
	double DiveSiteAltitude = 0.0;

	/** The orbit pose the dive started from, in the site's local frame (so a georeference origin move mid-dive does not jump). */
	FVector DiveStartLocal = FVector::ZeroVector;
	FQuat DiveStartLocalRotation = FQuat::Identity;

	/** Height above the site (m) the dive starts from, and the camera FOV then. */
	double DiveStartHeight = 0.0;
	float DiveStartFov = 90.f;

	/** The user navigation lock before the dive took the camera. */
	bool bDiveSavedNavigationLock = false;

	FTSTicker::FDelegateHandle DiveTickerHandle;

	//~ End Globe Dive
};
