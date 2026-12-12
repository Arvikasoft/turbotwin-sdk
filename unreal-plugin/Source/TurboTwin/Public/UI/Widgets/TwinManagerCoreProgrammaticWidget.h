// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Shared/Twins/WBP_TwinManagerCore

#pragma once

#include "CoreMinimal.h"
#include "Widgets/TwinManagerWidget.h"
#include "UtilStructsEnums.h"
#include "ModuleBindings/Types/TTcDtdlInterfaceType.g.h"
#include "ModuleBindings/Types/TTcDtdlPropertyType.g.h"
#include "ModuleBindings/Types/TTcDigitalTwinType.g.h"
#include "TwinManagerCoreProgrammaticWidget.generated.h"

class UVerticalBox;
class UHorizontalBox;
class UWidgetSwitcher;
class UScrollBox;
class UBorder;
class UListToolsPanelWidget;
class UTwinListButtonsWidget;
class UOrphanedTwinListWidget;
class UTwinGroupProgrammaticWidget;
class UEditTwinCoreProgrammaticWidget;
class UTextBlock;
class UExtendsModelListWidget;
class UTransformProxy;
class UCombinedTransformGizmo;

/** Delegate for Twin Manager Visibility Toggled */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTwinManagerVisibilityToggledSignal);

/** Delegate for Create New Twin */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCreateNewTwinDispatcher);

/** Delegate for Duplicate Twin */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDuplicateTwinSignal);

/**
 * Programmatic C++ implementation of WBP_TwinManagerCore.
 * Twin manager widget for displaying and managing twins.
 *
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Shared/Twins/WBP_TwinManagerCore
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UTwinManagerCoreProgrammaticWidget : public UTwinManagerWidget
{
	GENERATED_BODY()

public:
	UTwinManagerCoreProgrammaticWidget(const FObjectInitializer& ObjectInitializer);

	// ============================================
	// Delegates (from JSON delegates section)
	// ============================================

	/** Called when visibility is toggled */
	UPROPERTY(BlueprintAssignable, Category = "TwinManagerCore")
	FOnTwinManagerVisibilityToggledSignal TwinManagerVisibilityToggledSignal;

	/** Called when creating a new twin */
	UPROPERTY(BlueprintAssignable, Category = "TwinManagerCore")
	FOnCreateNewTwinDispatcher CreateNewTwinDispatcher;

	/** Called when duplicating a twin */
	UPROPERTY(BlueprintAssignable, Category = "TwinManagerCore")
	FOnDuplicateTwinSignal DuplicateTwin;

	// ============================================
	// Member Variables (from JSON memberVariables)
	// ============================================

	/** Whether the list is visible */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinManagerCore")
	bool bIsVisible = false;

	/** Data source for the twin manager */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinManagerCore")
	EDataSource DataSource = EDataSource::STDB;

	/** Whether in editor mode */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinManagerCore")
	bool bIsEditorMode = false;

	/** Temp twin ID */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinManagerCore")
	FString TempTwinId;

	/** Selected twin ID */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinManagerCore")
	FString SelectedTwinId;

	/** Whether commit is in progress */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TwinManagerCore")
	bool bCommitInProgress = false;

	// ============================================
	// Functions (from JSON functions section)
	// ============================================

	/** Toggle list visibility */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore")
	void ToggleListVisibility(bool InIsVisible);

	/** Set editor mode */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore")
	void SetEditorMode();

	/** Mark local twin changes */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore")
	void MarkLocalTwinChanges();

	/** Refresh the twin list */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore")
	void Refresh();

	/** Select twin by twin ID */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore")
	void SelectTwinByTwinId(const FString& TwinId);

	/** Add a new twin group */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore")
	void AddNewGroup(const FString& GroupName);

	/** Collapse all groups */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore")
	void CollapseGroups();

	/** Create new temp twin */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore")
	void CreateNewTempTwin(const FString& ModelId);

	/** Create new twin */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore")
	void CreateNewTwin(const FString& ModelId);

	/** Remove twin by twin ID */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore")
	void RemoveTwinByTwinId(const FString& TwinId);

	/**
	 * @brief Opens the new twin edit dialog for a model (shared by toolbar add, group add and viewport drop).
	 * @param ModelId DTMI of the model for the new twin
	 * @param ExistingTempActor Temporary actor to adopt (a viewport drop spawns one); nullptr spawns one in front of the camera
	 */
	void CreateNewTwinWithModel(const FString& ModelId, ATwinActor* ExistingTempActor = nullptr);

	/** Select and focus camera on a twin actor by TwinId */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore")
	void SelectAndFocusTwinActor(const FString& TwinId);

	// ============================================
	// Widget Accessors
	// ============================================

	/** Get the outer border widget */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore")
	UBorder* GetOuterBorder() const { return OuterBorder; }

	/** Get the inner border widget */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore")
	UBorder* GetInnerBorder() const { return InnerBorder; }

	/** Get the twin group list scroll box */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore")
	UScrollBox* GetTwinGroupList() const { return TwinGroupList; }

	/** Select a twin item in the list by TwinId */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore")
	void SelectTwinItemInList(const FString& TwinId);

	/** Deselect all twin items in the list */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore")
	void DeselectAllTwinItems();

	/** Get the widget switcher */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore")
	UWidgetSwitcher* GetWidgetSwitcher() const { return WidgetSwitcher; }

	/** Test helper to populate the list without requiring live data */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore|Testing")
	void FillTwinGroupsForTesting(const TArray<FTwinGroup>& InTwinGroups);

	// ============================================
	// Twin Change Tracking
	// ============================================

	/** Enable twin change tracking (subscribes to Spacetime twin events) */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore|ChangeTracking")
	void EnableTwinChangeTracking();

	/** Disable twin change tracking (unsubscribes from Spacetime twin events) */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore|ChangeTracking")
	void DisableTwinChangeTracking();

	/** Clear all tracked twin changes */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore|ChangeTracking")
	void ClearTwinChanges();

	/** Check if a twin has been added since tracking started */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore|ChangeTracking")
	bool IsTwinAdded(const FString& InTwinId) const { return AddedTwinIds.Contains(InTwinId); }

	/** Check if a twin has been modified since tracking started */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore|ChangeTracking")
	bool IsTwinModified(const FString& InTwinId) const { return ModifiedTwinIds.Contains(InTwinId); }

	/** Calculate the number of changes for twins in a specific model group */
	UFUNCTION(BlueprintCallable, Category = "TwinManagerCore|ChangeTracking")
	int32 CalculateTwinChangeCount(const FString& ModelDtmi) const;

	/** Override from base class - fills twin groups */
	virtual void FillTwinGroups(const TArray<FTwinGroup>& InTwinGroups) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildWidgetTree();

	/** Handler for OnCreateNewTwin from TwinGroupProgrammaticWidget */
	UFUNCTION()
	void HandleGroupOnCreateNewTwin(const FString& ModelId);

	/** Handler for toolbar Add button click */
	UFUNCTION()
	void HandleToolbarAddButtonClicked();

	/** Handler for edit dialog cancel/close */
	UFUNCTION()
	void HandleNewTwinDialogClosed();

	/** Handler for edit dialog save completed - closes dialog and refreshes list */
	UFUNCTION()
	void HandleNewTwinSaveCompleted();

	/** Handler for search text changed from toolbar */
	UFUNCTION()
	void HandleSearchTextChanged(const FText& SearchText);

	/** Handler for model selected from model list popup */
	UFUNCTION()
	void HandleModelSelectedForNewTwin(const FString& ExtendsDtmi, const FTTcDtdlInterfaceType& STDBModelRef,
		const TArray<FTTcDtdlPropertyType>& LocalProperties, const TArray<FTTcDtdlPropertyType>& InheritedProperties);

	/** Handler for model list close/cancel */
	UFUNCTION()
	void HandleModelListCloseClicked();

	/** Handler for edit twin in-place request from TwinGroup - takes TwinId and Dtmi */
	UFUNCTION()
	void HandleRequestEditTwinInPlace(const FString& TwinId, const FString& Dtmi);

	/** Handler for twin item clicked from TwinGroup - triggers camera focus */
	UFUNCTION()
	void HandleTwinItemClicked(const FString& TwinId);

	/** Handler for group expanded - clears change tracking for that group */
	UFUNCTION()
	void HandleGroupExpanded(const FString& ModelDtmi);

	/** Handler for scene selection changes from TwinInteractionTool */
	void HandleSceneSelectionChanged(class UTurboTwinToolsFrameworkSubsystem* TwinToolsSubsystem);

	/** Show edit dialog for existing twin by TwinId in-place */
	void ShowEditDialogForTwinById(const FString& TwinId);

	/** Get spawn coordinates from camera position (600 units in front) */
	bool GetSpawnCoordinatesFromCamera(double& OutLongitude, double& OutLatitude, double& OutElevation);

	// Edit dialog for new twin (popup)
	UPROPERTY()
	TObjectPtr<UEditTwinCoreProgrammaticWidget> NewTwinEditDialog;

	// Temporary twin actor spawned when creating new twin (destroyed on cancel, kept on save)
	UPROPERTY()
	TWeakObjectPtr<ATwinActor> SpawnedTempTwinActor;

	/** Spawn a temporary twin actor in the scene (not in Spacetime) */
	ATwinActor* SpawnTemporaryTwinActor(const FString& ModelId);

	/** Destroy the temporary twin actor (called on cancel) */
	void DestroyTemporaryTwinActor();

	/** Create transform gizmo for the temporary twin actor */
	void CreateGizmoForTempActor();

	/** Destroy the transform gizmo */
	void DestroyGizmo();

	/** Called when gizmo transform changes - updates coordinates in edit dialog */
	void OnGizmoTransformChanged(UTransformProxy* Proxy, FTransform NewTransform);

	/** Transform proxy for connecting gizmo to actor */
	UPROPERTY()
	TObjectPtr<UTransformProxy> TransformProxy;

	/** The transform gizmo for positioning the spawned twin */
	UPROPERTY()
	TObjectPtr<UCombinedTransformGizmo> TransformGizmo;

	// Model list widget for selecting parent model when creating new twin
	UPROPERTY()
	TObjectPtr<UExtendsModelListWidget> ModelListWidgetRef;

	// Widget references (names match blueprint widget tree)
	UPROPERTY()
	TObjectPtr<UVerticalBox> ListContainer;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_0;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> HorizontalBox_2;

	UPROPERTY()
	TObjectPtr<UListToolsPanelWidget> ListToolsPanelTwinList;

	UPROPERTY()
	TObjectPtr<UTwinListButtonsWidget> TwinListButtonsWidget;

	UPROPERTY()
	TObjectPtr<UWidgetSwitcher> WidgetSwitcher;

	UPROPERTY()
	TObjectPtr<UScrollBox> TwinGroupList;

	UPROPERTY()
	TObjectPtr<UOrphanedTwinListWidget> OrphanedTwinListWidget;

	UPROPERTY()
	TObjectPtr<UBorder> OuterBorder;

	UPROPERTY()
	TObjectPtr<UBorder> InnerBorder;

	// Dynamic twin group widgets (created at runtime)
	UPROPERTY()
	TArray<TObjectPtr<UTwinGroupProgrammaticWidget>> TwinGroupWidgets;

	// Empty state placeholder (shown when no twin groups exist)
	UPROPERTY()
	TObjectPtr<UTextBlock> EmptyStatePlaceholder;

	bool bWidgetTreeBuilt = false;

	// ============================================
	// Camera Focus Interpolation (migrated from STwinManagerWidget)
	// ============================================

	/** Start smooth camera interpolation to target location/rotation */
	void StartCameraInterpolation(APawn* InPawn, APlayerController* InController,
		const FVector& TargetLocation, const FRotator& TargetRotation);

	/** Timer callback for updating camera interpolation */
	void UpdateCameraInterpolation();

	// Camera interpolation state
	TWeakObjectPtr<APawn> InterpPawn;
	TWeakObjectPtr<APlayerController> InterpController;
	FVector InterpStartLocation;
	FVector InterpTargetLocation;
	FRotator InterpStartRotation;
	FRotator InterpTargetRotation;
	float InterpElapsedTime = 0.0f;
	float InterpDuration = 1.2f; // Duration in seconds
	FTimerHandle CameraInterpTimerHandle;

	// ============================================
	// Twin Actor Tracking for Coordinate Updates
	// ============================================

	/** Start tracking a twin actor for coordinate updates */
	void SetTrackedTwinActor(ATwinActor* InTwinActor);

	/** Stop tracking the twin actor */
	void ClearTrackedTwinActor();

	/** Timer callback for polling twin actor position */
	void PollTrackedTwinActorPosition();

	// Tracked twin actor state
	TWeakObjectPtr<ATwinActor> TrackedTwinActor;
	FVector LastTrackedLocation;
	FTimerHandle TwinTrackingTimerHandle;

	// ============================================
	// Scene Selection Sync (TwinInteractionTool -> UI)
	// ============================================

	/** Delegate handle for scene selection changes */
	FDelegateHandle SceneSelectionChangedHandle;

	// ============================================
	// Twin Change Tracking State
	// ============================================

	/** Set of twin IDs that have been added since tracking started */
	TSet<FString> AddedTwinIds;

	/** Set of twin IDs that have been modified since tracking started */
	TSet<FString> ModifiedTwinIds;

	/** Set of twin IDs that existed at initial load (to filter out false "new" events from Spacetime subscription) */
	TSet<FString> InitialTwinIds;

	/** Whether change tracking is currently enabled */
	bool bChangeTrackingEnabled = false;

	/** Handler for twin added events from Spacetime */
	UFUNCTION()
	void HandleTwinAdded(const FTTcDigitalTwinType& NewTwin);

	/** Handler for twin updated events from Spacetime */
	UFUNCTION()
	void HandleTwinUpdated(const FTTcDigitalTwinType& OldTwin, const FTTcDigitalTwinType& NewTwin);

	/** Handler for twin deleted events from Spacetime */
	UFUNCTION()
	void HandleTwinDeleted(const FTTcDigitalTwinType& DeletedTwin);
};
