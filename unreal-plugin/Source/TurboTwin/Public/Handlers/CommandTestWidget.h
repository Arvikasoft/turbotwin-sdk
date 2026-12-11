// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "GeographicCoordinates.h"
#include "Styling/SlateColor.h"
#include "ModuleBindings/TmpSpacetimeDBClient.g.h"
#include "CommandTestWidget.generated.h"

class USTDBMultiplayerSubsystem;
class UTmpDbConnection;
class SVerticalBox;
class SEditableTextBox;
class STextBlock;
class SWrapBox;
class SWidget;
struct FSlateBrush;
template <typename OptionType> class SComboBox;

/** One entry in the "Fly Twin LineString" dropdown: a twin + the LineString property to fly. */
struct FFlyPathTwinOption
{
	FString TwinId;
	FName PropertyName;
	FString Label; // what the dropdown shows (TwinId, or "TwinId (property)" when ambiguous)
};

/** One entry in the command dropdown: a command (index into the command table) or a group header (INDEX_NONE). */
struct FCommandTestOption
{
	int32 CommandIndex = INDEX_NONE;
	FText Label;
};

/**
 * @brief Runtime Slate widget for testing PlayerCommandEvent reducers during PIE.
 *
 * Builds its own UI programmatically using Slate. Toggle with C key via
 * TurboTwinCameraController. One dropdown picks the command; only that
 * command's argument rows are shown (each row's visibility follows the
 * command table in CommandTestWidget.cpp), and every twin argument is a
 * dropdown of the twins in the scene.
 */
UCLASS()
class TURBOTWIN_API UCommandTestWidget : public UWidget
{
	GENERATED_BODY()

public:
	UCommandTestWidget();

	//~ Begin UWidget Interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	//~ End UWidget Interface

	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void RefreshSessionState();

	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendHighlightTwin();

	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendHighlightGeo();

	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendFlyToTwin();

	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendFlyToLocation();

	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendLookAtTwin();

	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendLookAtLocation();

	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendFlyAndLookAt();

	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendOrbitTwin();

	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendFollowTwin();

	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendStopCamera();

	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendSelectTwins();

	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendClearSelection();

	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendSetTransparency();

	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendRestoreTransparency();

	/** Sends cmd_play_effect: the typed effect name, at most one picked twin, the place unless latitude and longitude are 0, and the message as caption. */
	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendPlayEffect();

	/**
	 * Fly the LOCAL camera along a generated Catmull-Rom spline (an S-curve built
	 * from the current camera position/facing). Unlike the other buttons this does
	 * NOT go through an MP reducer -- the multiplayer module has no client-callable
	 * FlyAlongPath reducer, so this exercises the real spline flight locally, the
	 * same way the `tt.FlyAlongPath` console command does.
	 */
	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendFlyAlongPath();

	/** Fly the local camera along a twin's LineString geospatial property (resolved from the live scene). */
	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendFlyAlongPathFromTwin();

	/** Fly the local camera along an explicit list of geo waypoints ("lat,lon,alt; lat,lon,alt; ..."). */
	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendFlyAlongPathFromLocations();

	/** Local test driver for ShowTwinInfo: reads the Twin ID + the two comma-sep
	 *  name fields and calls UTwinInfoPanelSubsystem directly (no reducer). */
	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendShowTwinInfoLocal();

	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendHideTwinInfo();

	/** Local test driver for ShowRelationships: reads the comma-sep Twin IDs field
	 *  (empty = every twin) and draws each twin's relationship lines directly via
	 *  the twin actors / UTurboTwinSubsystem (no reducer). */
	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendShowRelationshipsLocal();

	/** Local test driver for HideRelationships: clears relationship lines for the
	 *  comma-sep Twin IDs (empty = every twin). */
	UFUNCTION(BlueprintCallable, Category = "Command Test")
	void SendHideRelationshipsLocal();

private:
	/** The player controller cast to the TurboTwin camera controller (nullptr if not in a play world). */
	class ATurboTwinCameraController* GetCameraController() const;

	// -------------------------------------------------------------------------
	// Content Builders
	// -------------------------------------------------------------------------

	void BuildContent();
	TSharedRef<SWidget> BuildSeparator();
	TSharedRef<SWidget> MakeField(const FString& Label, TSharedPtr<SEditableTextBox>& OutBox, const FString& DefaultValue = TEXT(""));
	/** Styled button that runs an arbitrary callback (for per-row waypoint actions). */
	TSharedRef<SWidget> MakeActionButton(const FText& Label, TFunction<void()> OnClick);
	TSharedRef<SWidget> MakeReadOnlyRow(const FString& Label, TSharedPtr<STextBlock>& OutValue);
	/** Square button showing a vocabulary icon (tinted by Tint) that runs OnClick. */
	TSharedRef<SWidget> MakeIconButton(const FSlateBrush* Icon, const FText& ToolTip, TFunction<void()> OnClick,
		TAttribute<FSlateColor> Tint = TAttribute<FSlateColor>());
	/** Wraps Content in a box that is only visible while the current command uses one of the FieldMask bits. */
	TSharedRef<SWidget> MakeFieldRow(uint32 FieldMask, TSharedRef<SWidget> Content);
	/** Dropdown of the scene's twins. Single mode writes the pick into *Target; multi mode adds it to SelectedTwinIds. */
	TSharedRef<SWidget> MakeTwinPicker(FString* Target, bool bMulti);

	// -------------------------------------------------------------------------
	// Command selection
	// -------------------------------------------------------------------------

	/** Index into the command table of the command whose arguments are shown. */
	int32 CurrentCommand = 0;
	TArray<TSharedPtr<FCommandTestOption>> CommandOptions;
	TSharedPtr<SComboBox<TSharedPtr<FCommandTestOption>>> CommandCombo;
	/** The command-table field bits of the current command. */
	uint32 CurrentFields() const;
	bool IsCurrentCommandLocal() const;
	void RunCurrentCommand(bool bUndo);

	// -------------------------------------------------------------------------
	// Session State
	// -------------------------------------------------------------------------

	UTmpDbConnection* GetMpConnection() const;
	USTDBMultiplayerSubsystem* GetMpSubsystem() const;
	FString ResolveProjectId() const;
	int64 ResolveSessionId() const;
	UWorld* ResolveWorld() const;

	static TArray<FString> ParseCommaSeparated(const FString& Input);
	void SetStatus(const FString& Msg);

	// -------------------------------------------------------------------------
	// Reducer Callbacks
	// -------------------------------------------------------------------------

	UFUNCTION()
	void OnHighlightTwinCallback(
		const FTmpReducerEventContext& Context,
		uint64 SessionId,
		FStdbMultiplayerModuleBindingsOptionalUInt64 TargetPresenceId,
		const TArray<FString>& TwinIds,
		FStdbMultiplayerModuleBindingsOptionalUInt32 DurationMs,
		const FStdbMultiplayerModuleBindingsOptionalString& Message);

	// -------------------------------------------------------------------------
	// Slate Widgets
	// -------------------------------------------------------------------------

	TSharedPtr<SWidget> RootWidget;
	TSharedPtr<SVerticalBox> ContentBox;

	// Status / read-only displays
	TSharedPtr<STextBlock> StatusTextBlock;
	TSharedPtr<STextBlock> ProjectIdTextBlock;
	TSharedPtr<STextBlock> SessionIdTextBlock;
	TSharedPtr<STextBlock> PresenceIdTextBlock;

	// Delivery fields (multiplayer commands)
	TSharedPtr<SEditableTextBox> TargetPresenceIdBox;
	TSharedPtr<SEditableTextBox> MessageBox;
	TSharedPtr<SEditableTextBox> DurationMsBox;

	// Twin arguments, picked from dropdowns and shared across commands, so a twin picked
	// for Fly To stays picked for Orbit.
	FString SelectedTwinId;           // single twin: FlyTo, LookAt, FlyAndLookAt (fly target), Orbit, Follow, ShowTwinInfo
	FString LookAtTwinId;             // FlyAndLookAt look-at target
	TArray<FString> SelectedTwinIds;  // several twins: Highlight, Select, Transparency, Relationships (empty = all there)
	TSharedPtr<SWrapBox> TwinChipsBox;
	void RebuildTwinChips();
	/** The first twin actor flagged selected in the scene, or empty. */
	FString FindSelectedSceneTwin() const;

	// Highlight
	TSharedPtr<SEditableTextBox> HighlightPropertyNamesBox;

	// Geo location
	TSharedPtr<SEditableTextBox> LatitudeBox;
	TSharedPtr<SEditableTextBox> LongitudeBox;
	TSharedPtr<SEditableTextBox> AltitudeBox;

	// FlyAndLookAt
	TSharedPtr<SEditableTextBox> LookAtBlendStartBox;

	// Orbit
	TSharedPtr<SEditableTextBox> OrbitDistanceBox;
	TSharedPtr<SEditableTextBox> OrbitPitchBox;
	TSharedPtr<SEditableTextBox> OrbitRotateSpeedBox;
	TSharedPtr<SEditableTextBox> OrbitDurationMsBox;

	// Follow
	TSharedPtr<SEditableTextBox> FollowDistanceBox;
	TSharedPtr<SEditableTextBox> FollowPitchBox;

	// Transparency
	TSharedPtr<SEditableTextBox> OpacityBox;

	// Play Effect
	TSharedPtr<SEditableTextBox> EffectNameBox;

	// Fly Along Path (local camera test). Shared duration + three path sources:
	// an S-curve generated from the live camera, a twin's LineString, or a
	// typed list of geo waypoints.
	TSharedPtr<SEditableTextBox> FlyPathDurationBox;
	TSharedPtr<SEditableTextBox> FlyPathEyeHeightBox; // metres lifted above the geo path (twin / locations)
	TSharedPtr<SEditableTextBox> FlyPathNumPointsBox;
	TSharedPtr<SEditableTextBox> FlyPathSpacingBox;
	TSharedPtr<SEditableTextBox> FlyPathLateralBox;
	// "Fly Location Array": an editable list of geo waypoints, each pickable from
	// the terrain and focusable. FlyPathLocationsList is the rebuilt row container.
	TArray<FGeographicCoordinates> FlyPathWaypoints;
	TSharedPtr<SVerticalBox> FlyPathLocationsList;
	void RebuildLocationsList();
	void AddWaypoint();
	void RemoveWaypoint(int32 Index);
	void FocusWaypoint(int32 Index);

	// Terrain-pick: while armed, a short timer watches for the next left-click and
	// traces the terrain under the cursor to set waypoint FlyPathPickIndex.
	int32 FlyPathPickIndex = INDEX_NONE;
	bool bFlyPathPrevMouseDown = false;
	FTimerHandle FlyPathPickTimer;
	void BeginPickWaypoint(int32 Index);
	void PollWaypointPick();

	// "Fly Twin LineString" dropdown, populated from the LineString visuals in the
	// live scene (refreshed whenever the dropdown opens, since twins load async).
	TArray<TSharedPtr<FFlyPathTwinOption>> FlyPathTwinOptions;
	TSharedPtr<FFlyPathTwinOption> FlyPathSelectedTwin;
	TSharedPtr<SComboBox<TSharedPtr<FFlyPathTwinOption>>> FlyPathTwinCombo;
	/** Rebuild FlyPathTwinOptions from the scene's LineString actors and refresh the combo. */
	void RefreshTwinOptions();

	// Show Twin Info (local, drives UTwinInfoPanelSubsystem directly, no reducer). Target = SelectedTwinId.
	TSharedPtr<SEditableTextBox> ShowInfoPropertyNamesBox;
	TSharedPtr<SEditableTextBox> ShowInfoTelemetryNamesBox;

	// Twin ids in the scene, shared by every twin dropdown (refreshed when one opens, since twins load async).
	TArray<TSharedPtr<FString>> TwinIdOptions;
	TArray<TWeakPtr<SComboBox<TSharedPtr<FString>>>> TwinCombos;
	/** Rebuild TwinIdOptions from the scene's twin actors and refresh every twin dropdown. */
	void RefreshTwinIdOptions();

	// -------------------------------------------------------------------------
	// Timers
	// -------------------------------------------------------------------------

	/** Polls the session state every second while the panel exists, so the IDs follow session switches. */
	FTimerHandle AutoRefreshTimer;
	void StartAutoRefresh();
	void StopAutoRefresh();
};
