// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "TurboTwinGameUserSettings.generated.h"

class UWorld;

/**
 * Per-machine graphics settings for TurboTwin clients. A host project opts in with
 * GameUserSettingsClassName=/Script/TurboTwin.TurboTwinGameUserSettings under
 * [/Script/Engine.Engine] in its DefaultEngine.ini.
 *
 * Never touch Version / IsVersionValid / UpdateVersion here: a version mismatch makes
 * ValidateSettings delete the whole GameUserSettings ini branch, the auth token included.
 */
UCLASS(config=GameUserSettings, configdonotcheckdefaults)
class TURBOTWIN_API UTurboTwinGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	/**
	 * Runs the hardware benchmark once per machine (bFirstRunBenchmarkDone). Applies the
	 * verdict only when it lands below High; otherwise the fresh-install default stays.
	 * Clear the flag in GameUserSettings.ini to force a re-run.
	 */
	void RunFirstLaunchBenchmarkIfNeeded();

	/** The settings page's "Reset to detected": back to the High default, clear the flag,
	 *  benchmark again by the same rules, then apply and save the result. */
	void ResetToDetected();

	virtual void SetToDefaults() override;
	virtual void ApplyNonResolutionSettings() override;

	/** Re-applies the plugin tier after World initialised (a level load), the Cesium raster
	 *  overlay texture size included. Below the video memory floor it also caps the game
	 *  viewport's render size (kept on every resize) and shows the user a notice once. */
	void ApplyPluginTierToLoadedWorld(UWorld* World);

	/** HUD size: a multiplier on the project's UI scale, 0.75 .. 1.5. Applied with the other
	 *  non-resolution settings through UUserInterfaceSettings::ApplicationScale, so every
	 *  viewport widget follows it, the system menu included. */
	UPROPERTY(config)
	float HudScale = 1.f;

	/** Opacity of the HUD panels at rest, 0.1 .. 1. Not applied here: a host reads it each frame
	 *  for the panels it owns (GetHudOpacity) and keeps a hovered panel fully opaque. */
	UPROPERTY(config)
	float HudOpacity = 1.f;

	/** HudOpacity of the engine's settings object, 1 when the host did not configure this class. */
	static float GetHudOpacity();

protected:
	/** Writes HudScale into the engine's UI settings. In the editor the project's value is
	 *  put back when PIE ends, so a Project Settings save cannot bake the scaled one in. */
	void ApplyHudScale();

	/**
	 * Applies the plugin's own runtime tier (systems no sg.* group reaches), 0 Low .. 3 Epic.
	 * Low and Medium cap the project's UTurboTwinSettings values; High and Epic restore them.
	 * LoadedWorld null is a live change: every game world's tilesets, never the
	 * overlay texture size (that setter re-downloads the imagery).
	 */
	void ApplyPluginTier(int32 Level, UWorld* LoadedWorld = nullptr);

	/** Overall level, Custom mapped to the weakest group, clamped to 0..3. */
	int32 GetPluginTierLevel() const;

	UPROPERTY(config)
	bool bFirstRunBenchmarkDone = false;
};
