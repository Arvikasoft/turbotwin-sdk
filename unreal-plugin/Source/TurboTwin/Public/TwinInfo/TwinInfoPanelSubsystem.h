// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/TimerHandle.h"
#include "TwinInfoPanelSubsystem.generated.h"

class ATwinActor;
class STwinInfoPanel;
class SConstraintCanvas;
struct FSpacetimeDBTimestamp;

/** Fired by ShowTwinInfo when an external renderer is registered (e.g. a host
 *  project supplies its own richer DTDL+telemetry panel with sparklines). Carries
 *  the twin id, the chosen property/telemetry names, and the auto-hide duration (s).
 *  Fired once per twin: a renderer keeps one panel per twin id. */
DECLARE_MULTICAST_DELEGATE_FourParams(FOnShowTwinInfoRequested, const FString& /*TwinId*/, const TArray<FString>& /*PropertyNames*/, const TArray<FString>& /*TelemetryNames*/, float /*DurationSeconds*/);
/** Fired by HideTwinInfo so an external renderer can tear every panel down. */
DECLARE_MULTICAST_DELEGATE(FOnHideTwinInfoRequested);
/** Fired by HideTwinInfoFor (and a panel's auto-hide) so an external renderer can
 *  tear down the one panel of that twin. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnHideTwinInfoForTwinRequested, const FString& /*TwinId*/);

/** One shown panel: its twin, chosen rows, live values and (built-in path) widgets. */
struct FTwinInfoPanelEntry
{
	TWeakObjectPtr<ATwinActor> Twin;
	FString TwinId;
	TArray<FString> PropertyNames;
	TArray<FString> TelemetryNames;
	/** True when both name lists were empty: every property/telemetry is shown. */
	bool bShowAll = false;

	/** Latest display strings keyed by the chosen name. */
	TMap<FString, FString> PropertyValues;
	TMap<FString, FString> TelemetryValues;

	FDelegateHandle PropertyHandle;
	FDelegateHandle TelemetryHandle;

	/** Built-in path only; null when an external renderer draws the panel. */
	TSharedPtr<SConstraintCanvas> Host;
	TSharedPtr<STwinInfoPanel> Panel;

	/** Auto-hide timer armed when ShowTwinInfo is given a positive duration. */
	FTimerHandle AutoHideTimer;
};

/**
 * Drives the world-anchored ShowTwinInfo panels: floats an STwinInfoPanel above
 * each chosen twin showing selected property + telemetry values (the Unreal
 * analogue of the web/bevy ShowTwinInfo widget).
 *
 * One panel per twin (a beat showing four vehicles' info used to show
 * one). ShowTwinInfo adds or updates its twin's panel and keeps the others;
 * HideTwinInfoFor removes one; HideTwinInfo removes them all. The orientation
 * agent hides them all at each new beat (the module's cmd_hide_twin_info, a
 * ShowTwinInfo command with no twin), so a beat's panels go with it.
 *
 * Each panel is positioned by projecting its twin's marker world location to the
 * screen each paint (via its host SConstraintCanvas slot's offset attribute), so
 * it tracks the twin as the camera moves. Property values are seeded from the
 * twin's Spacetime cache and kept live via ATwinActor::OnPropertyUpdated; telemetry
 * values arrive via ATwinActor::OnTelemetryUpdated.
 *
 * Driven by the PlayerCommandDispatcher ShowTwinInfo case and, locally, by
 * UCommandTestWidget.
 */
UCLASS()
class TURBOTWIN_API UTwinInfoPanelSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;

	/** Show (or refresh) the panel for TwinId with the chosen property/telemetry
	 *  names, keeping the other twins' panels. An empty TwinId clears every panel;
	 *  both name lists empty shows every property and telemetry of the twin
	 *  (mirrors the web viewer). DurationSeconds > 0 auto-hides this panel after
	 *  that many seconds (matches the command's duration_ms); <= 0 shows it
	 *  indefinitely. */
	UFUNCTION(BlueprintCallable, Category = "Twin Info")
	void ShowTwinInfo(const FString& TwinId, const TArray<FString>& PropertyNames, const TArray<FString>& TelemetryNames, float DurationSeconds = 0.0f);

	/** Hide and tear down every panel. */
	UFUNCTION(BlueprintCallable, Category = "Twin Info")
	void HideTwinInfo();

	/** Hide and tear down the panel of one twin (no-op if it has none). */
	UFUNCTION(BlueprintCallable, Category = "Twin Info")
	void HideTwinInfoFor(const FString& TwinId);

	/** The twins that have a panel, in no particular order. */
	TArray<FString> GetShownTwinIds() const;

	/** When bound, ShowTwinInfo/HideTwinInfo delegate rendering to these handlers
	 *  (the host project's own twin-info panel) instead of the built-in STwinInfoPanel;
	 *  this subsystem still owns each panel's auto-hide duration. A host project
	 *  binds these to float its own DTDL+telemetry+sparkline panel over each twin.
	 *  A renderer that binds only OnHideTwinInfoRequested (one panel at a time)
	 *  still hears it when the last panel goes. */
	FOnShowTwinInfoRequested OnShowTwinInfoRequested;
	FOnHideTwinInfoRequested OnHideTwinInfoRequested;
	FOnHideTwinInfoForTwinRequested OnHideTwinInfoForTwinRequested;

private:
	/** (Re)arm a panel's auto-hide timer: DurationSeconds > 0 hides it after that long; else clears it. */
	void ArmAutoHide(FTwinInfoPanelEntry& Entry, float DurationSeconds);

	/** Remove a panel's widget, bindings and timer (does not broadcast). */
	void TearDown(FTwinInfoPanelEntry& Entry);

	void UnbindTwin(FTwinInfoPanelEntry& Entry);
	void SeedPropertyValues(FTwinInfoPanelEntry& Entry);
	void RebuildPanelContent(FTwinInfoPanelEntry& Entry);

	/** A twin's marker world location projected to DPI-scaled slate units; false
	 *  when the twin is behind the camera / off-screen / unresolved. */
	bool ComputePanelScreenPos(const ATwinActor* Actor, FVector2D& OutPos) const;

	/** The shown panels, keyed by twin id. */
	TMap<FString, TSharedPtr<FTwinInfoPanelEntry>> Panels;
};
