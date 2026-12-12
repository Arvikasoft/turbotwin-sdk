// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/EditTwinWidget.h"
#include "StructsEnums/UIStructsEnums.h"
#include "Components/Border.h"
#include "Components/Overlay.h"
#include "Components/VerticalBox.h"
#include "Components/HorizontalBox.h"
#include "Components/TextBlock.h"
#include "Components/EditableTextBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Button.h"
#include "Components/WidgetSwitcher.h"
#include "Components/Image.h"
#include "Components/ComboBoxString.h"
#include "ModuleBindings/Types/TTcLocationModeType.g.h"
#include "Widgets/TwinPropertiesButtonsWidget.h"
#include "Widgets/TwinPropertyListWidget.h"
#include "Widgets/RelationshipWidget.h"
#include "Types/Builtins.h"  // For FSpacetimeDBTimestamp
#include "ModuleBindings/Types/TTcTurboTwinMetadataType.g.h"
#include "ModuleBindings/Types/TTcTwinPositionType.g.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"  // For FTTcEventContext
#include "TurboTwinListener.h"  // For ITurboTwinListener interface
#include "EditTwinCoreProgrammaticWidget.generated.h"

class UTwinItemProgrammaticWidget;
class ATwinActor;

// Delegate signatures from JSON
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCloseClickedDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCancelDispatcherDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSaveTwinCompletedDispatcherDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSaveButtonClickedDelegate);

// Field change delegates (migrated from Slate SEditTwinCoreWidget)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTwinIdChangedDelegate, const FString&, NewTwinId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCoordinateChangedDelegate, double, NewValue);

/**
 * Fully programmatic C++ version of WBP_EditTwinCore.
 * Creates all widgets in code without requiring a Blueprint asset.
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UEditTwinCoreProgrammaticWidget : public UEditTwinWidget, public ITurboTwinListener
{
	GENERATED_BODY()

public:
	UEditTwinCoreProgrammaticWidget(const FObjectInitializer& ObjectInitializer);

	// ====== ITurboTwinListener Interface Implementation ======

	/** Returns the TwinId for subscription filtering */
	virtual FString GetSubscriptionFilter() const override { return CurrentTwinId; }

	/** Handle string property update from Spacetime */
	virtual void OnStringPropertyChanged_Implementation(const FString& TwinId, FName PropertyName, const FString& NewValue) override;

	/** Handle double property update from Spacetime */
	virtual void OnDoublePropertyChanged_Implementation(const FString& TwinId, FName PropertyName, double NewValue) override;

	/** Handle complex Array property update */
	virtual void OnComplexPropertyArrayReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcArrayValueType& Value) override;

	/** Handle complex Enum property update */
	virtual void OnComplexPropertyEnumReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcEnumValueType& Value) override;

	/** Handle complex Map property update */
	virtual void OnComplexPropertyMapReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcMapValueType& Value) override;

	/** Handle complex Object property update */
	virtual void OnComplexPropertyObjectReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcObjectValueType& Value) override;

	/** Handle complex Geospatial property update */
	virtual void OnComplexPropertyGeospatialReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcGeospatialValueType& Value) override;

	/** Handle complex ScaledDecimal property update */
	virtual void OnComplexPropertyScaledDecimalReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcScaledDecimalValueType& Value) override;

	/** Handle twin data update */
	virtual void OnTwinDataUpdated_Implementation(const FTTcDigitalTwinType& InTwinData) override;

	/** Handle twin data delete */
	virtual void OnTwinDataDeleted_Implementation(const FTTcDigitalTwinType& OldData) override;

	/** Handle model inserted (new callback with Dtmi parameter) */
	virtual void OnModelInserted_Implementation(const FString& Dtmi, const FTTcDtdlInterfaceType& ModelData) override;

	/** Handle model updated (new callback with Dtmi parameter) */
	virtual void OnModelUpdated_Implementation(const FString& Dtmi, const FTTcDtdlInterfaceType& OldData, const FTTcDtdlInterfaceType& NewData) override;

	/** Handle model deleted (new callback with Dtmi parameter) */
	virtual void OnModelDeleted_Implementation(const FString& Dtmi, const FTTcDtdlInterfaceType& ModelData) override;

	/** Handle model added (legacy - deprecated) */
	virtual void OnModelAddedLegacy_Implementation(const FTTcDtdlInterfaceType& ModelData) override;

	/** Handle model updated (legacy - deprecated) */
	virtual void OnModelUpdatedLegacy_Implementation(const FTTcDtdlInterfaceType& OldData, const FTTcDtdlInterfaceType& NewData) override;

	/** Handle model deleted (legacy - deprecated) */
	virtual void OnModelDeletedLegacy_Implementation(const FTTcDtdlInterfaceType& ModelData) override;

	/** Handle twin drag cancelled */
	virtual void OnTwinDragCancelled_Implementation(const FTTcDtdlInterfaceType& ModelData) override;

	/** Handle twin property inserted */
	virtual void OnTwinPropertyInserted_Implementation(const FString& PropertyName, const FTTcSchemaValueType& SchemaType) override;

	/** Handle telemetry double received */
	virtual void OnTelemetryDoubleReceived_Implementation(const FString& TelemetryName, double Value, const FSpacetimeDBTimestamp& EventTime) override;

	/** Register this widget with STDBSubscriptionManager for ITurboTwinListener interface callbacks */
	void RegisterWithSTDBSubscriptionManager();

	/** Unregister this widget from STDBSubscriptionManager */
	void UnregisterFromSTDBSubscriptionManager();

	// ====== Delegates (from JSON "delegates" section) ======

	UPROPERTY(BlueprintAssignable, Category = "EditTwinCore|Events")
	FOnCloseClickedDelegate OnCloseClicked;

	UPROPERTY(BlueprintAssignable, Category = "EditTwinCore|Events")
	FOnCancelDispatcherDelegate OnCancelDispatcher;

	UPROPERTY(BlueprintAssignable, Category = "EditTwinCore|Events")
	FOnSaveTwinCompletedDispatcherDelegate OnSaveTwinCompletedDispatcher;

	UPROPERTY(BlueprintAssignable, Category = "EditTwinCore|Events")
	FOnSaveButtonClickedDelegate OnSaveButtonClicked;

	// Field change delegates (migrated from Slate SEditTwinCoreWidget)
	UPROPERTY(BlueprintAssignable, Category = "EditTwinCore|Events")
	FOnTwinIdChangedDelegate OnTwinIdChanged;

	UPROPERTY(BlueprintAssignable, Category = "EditTwinCore|Events")
	FOnCoordinateChangedDelegate OnLongitudeChanged;

	UPROPERTY(BlueprintAssignable, Category = "EditTwinCore|Events")
	FOnCoordinateChangedDelegate OnLatitudeChanged;

	UPROPERTY(BlueprintAssignable, Category = "EditTwinCore|Events")
	FOnCoordinateChangedDelegate OnElevationChanged;

	// ====== Variables (from JSON "variables.memberVariables") ======

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditTwinCore")
	FDTDLTwin TwinRef;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditTwinCore")
	int32 Index = 0;

	/** Is Editor Mode - exposeOnSpawn: true */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditTwinCore", meta = (ExposeOnSpawn = "true"))
	bool bIsEditorMode = false;

	/** TwinItemWidgetRef - exposeOnSpawn: true */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditTwinCore", meta = (ExposeOnSpawn = "true"))
	TObjectPtr<UTwinItemProgrammaticWidget> TwinItemWidgetRef;

	// ====== Functions (from JSON "functions") ======

	/** Set Editor Mode - configures the widget for editor mode display */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	void SetEditorMode();

	/** Fill Params - initializes the widget with twin data (legacy, uses FDTDLTwin) */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	void FillParams(const FDTDLTwin& InTwinRef, int32 InIndex);

	/** Initialize for a new twin - sets up the widget for creating a new twin with the given model.
	 * Replaces FillParams(FDTDLTwin) for new twin creation without legacy types.
	 * @param InTwinId - Generated twin ID for the new twin
	 * @param InModelId - Model DTMI to use as template
	 */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	void InitForNewTwin(const FString& InTwinId, const FString& InModelId);

	/** Fill Params By Id - initializes the widget by fetching twin data from Spacetime cache */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	void FillParamsById(const FString& InTwinId, int32 InIndex);

	/** Handle Twin Friend Selected - called when a friend twin is selected */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	void HandleTwinFriendSelected(const FDTDLTwin& InTwinRef);

	/** Unhighlight Twin List Items */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	void UnhighlightTwinListItems();

	// ====== Field Getters/Setters (migrated from Slate SEditTwinCoreWidget) ======

	/** Set the twin ID */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	void SetTwinId(const FString& InTwinId);

	/** Get the twin ID */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	FString GetTwinId() const;

	/** Set the base model */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	void SetBaseModel(const FString& InModel);

	/** Get the base model */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	FString GetBaseModel() const;

	/** Set longitude coordinate */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	void SetLongitude(double InLongitude);

	/** Get longitude coordinate */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	double GetLongitude() const;

	/** Set latitude coordinate */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	void SetLatitude(double InLatitude);

	/** Get latitude coordinate */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	double GetLatitude() const;

	/** Set elevation coordinate */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	void SetElevation(double InElevation);

	/** Get elevation coordinate */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	double GetElevation() const;

	/** Set location mode (Static, Dynamic, None) */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	void SetLocationMode(ETTcLocationModeType InLocationMode);

	/** Get location mode (override base class) */
	virtual ETTcLocationModeType GetLocationMode() const override;

	/** Set stream name (for Dynamic mode) */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	void SetStreamName(const FString& InStreamName);

	/** Get stream name (for Dynamic mode - override base class) */
	virtual FString GetStreamName() const override;

	/** Show/hide the relationships section */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	void SetRelationshipSectionVisible(bool bVisible);

	/** Notify that twin save completed (broadcasts OnSaveTwinCompletedDispatcher) */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	void NotifySaveTwinCompleted(const FString& InTwinId);

	/** Update read-only state of fields based on bIsNew flag */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	void UpdateReadOnlyState();

	// ====== Telemetry Tab (migrated from Slate SDesignTwinEditingWidget) ======

	/** Set the connection name for Spacetime queries */
	virtual void SetConnectionName(const FString& InConnectionName) override { ConnectionName = InConnectionName; }

	/** Get the connection name */
	virtual FString GetConnectionName() const override { return ConnectionName; }

	/** Load twin telemetries from Spacetime and populate the telemetry list */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore|Telemetry")
	void LoadTwinTelemetries(const FString& InTwinId);

	/** Load twin relationships from Spacetime and populate the relationship list
	 * @param InTwinId - The twin ID to load relationships for
	 * @param InModelId - Optional model DTMI (used for new twins that don't exist in Spacetime yet)
	 */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore|Relationships")
	void LoadTwinRelationships(const FString& InTwinId, const FString& InModelId = TEXT(""));

	/** Set the tracked twin actor for real-time telemetry updates */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore|Telemetry")
	void SetTrackedTwinActor(ATwinActor* InTwinActor);

	/** Stop tracking the current twin actor */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore|Telemetry")
	void ClearTrackedTwinActor();

	/** Set active tab (0=Properties, 1=Telemetry, 2=Relationships) */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	void SetActiveTab(int32 TabIndex);

	/** Get active tab index */
	UFUNCTION(BlueprintCallable, Category = "EditTwinCore")
	int32 GetActiveTab() const { return CurrentTabIndex; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildWidgetTree();
	void ConfigureEditableTextBoxStyle(UEditableTextBox* TextBox, bool bReadOnly);
	void ConfigureLabelStyle(UTextBlock* Label);
	FSlateFontInfo GetEditorModeFont() const;

	// ====== Event Handlers ======

	/** Handle revert from TwinItemWidget */
	UFUNCTION()
	void HandleOnRevert();

	/** Handle back/close button clicked */
	UFUNCTION()
	void HandleBackCloseButtonClicked();

	/** Handle copy from button clicked */
	UFUNCTION()
	void HandleCopyFromButtonClicked();

	/** Handle save button clicked */
	UFUNCTION()
	void HandleSaveButtonClicked();

	/** Handle unhighlight requested from parent delegate */
	UFUNCTION()
	void HandleUnhighlightRequested();

	// Field change handlers (migrated from Slate SEditTwinCoreWidget)
	UFUNCTION()
	void HandleTwinIdCommitted(const FText& Text, ETextCommit::Type CommitType);

	UFUNCTION()
	void HandleLongitudeCommitted(const FText& Text, ETextCommit::Type CommitType);

	UFUNCTION()
	void HandleLatitudeCommitted(const FText& Text, ETextCommit::Type CommitType);

	UFUNCTION()
	void HandleElevationCommitted(const FText& Text, ETextCommit::Type CommitType);

	UFUNCTION()
	void HandleLocationModeSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleStreamNameSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	/** Refreshes the stream name combo box with available streams from the telemetry module */
	void RefreshStreamNameOptions();

	// Telemetry subscription handlers
	void SubscribeToTelemetryUpdates();
	void UnsubscribeFromTelemetryUpdates();
	void HandleTelemetryUpdate(const FString& TelemetryName, double Value, const FSpacetimeDBTimestamp& EventTime);

	// Property subscription handlers
	void SubscribeToPropertyUpdates();
	void UnsubscribeFromPropertyUpdates();
	void HandlePropertyUpdate(const FString& PropertyName, const FString& NewValue);

	// twin_position subscription handlers (for coordinate updates). The pose
	// lives in twin_position, not in turbotwin_metadata's geo_location_* columns.
	void SubscribeToMetadataUpdates();
	void UnsubscribeFromMetadataUpdates();

	/** Rebinds the twin_position handlers when the core connection was replaced (reconnect). */
	UFUNCTION()
	void HandleSessionReady(const FString& InConnectionName);

	UFUNCTION()
	void HandleTwinPositionInsert(const FTTcEventContext& Context, const FTTcTwinPositionType& NewRow);

	UFUNCTION()
	void HandleTwinPositionUpdate(const FTTcEventContext& Context, const FTTcTwinPositionType& OldRow, const FTTcTwinPositionType& NewRow);

	// Transform subscription handlers (for dynamic location coordinate display)
	void SubscribeToTransformUpdates();
	void UnsubscribeFromTransformUpdates();
	void HandleTransformUpdate(double Latitude, double Longitude, double Elevation);

	// Spacetime data loading helpers
	void PopulatePropertiesFromSTDB(const FString& InTwinId, const FString& InModelId);

	/** Handle table subscription completion - refresh properties */
	UFUNCTION()
	void HandleTableSubscriptionApplied(const FString& SubscribedTwinId);

	/** Cached TwinId for property refresh */
	FString CachedTwinIdForRefresh;

	/** Cached ModelId for property refresh */
	FString CachedModelIdForRefresh;

	/** Cached ConnectionName for property refresh */
	FString CachedConnectionNameForRefresh;

	/** Whether we're subscribed to table subscription events */
	bool bSubscribedToTableSubscription = false;

	// Tab click handlers
	UFUNCTION()
	void HandlePropertiesTabClicked();

	UFUNCTION()
	void HandleTelemetryTabClicked();

	UFUNCTION()
	void HandleRelationshipsTabClicked();

	/** Updates tab visibility based on whether each tab has content */
	void UpdateTabVisibility();

	/** Update tab button styles based on active tab */
	void UpdateTabStyles();

	/** Save coordinates to Spacetime (called on Enter key in coordinate text boxes) */
	void SaveCoordinatesToSTDB();

	/** Set default coordinates from camera position (for new twins) */
	void SetDefaultCoordinatesFromCamera();

	/** Update visibility of coordinate/stream fields based on LocationMode */
	void UpdateLocationModeVisibility();

	// ====== Widget References (from JSON "widgetTree.namedWidgets") ======

	// Root
	UPROPERTY()
	TObjectPtr<UBorder> Border_0;

	UPROPERTY()
	TObjectPtr<UOverlay> Overlay_3;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox;

	// Twin Properties Buttons
	UPROPERTY()
	TObjectPtr<UTwinPropertiesButtonsWidget> TwinPropertiesButtonsWidget;

	// Twin ID Section
	UPROPERTY()
	TObjectPtr<UTextBlock> TwinIDLabel;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> Twin_ID_Edit;

	// Base Model Section
	UPROPERTY()
	TObjectPtr<UTextBlock> BaseModelLabel;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> Extends_Edit;

	// Location Mode Section (horizontal row)
	UPROPERTY()
	TObjectPtr<UHorizontalBox> LocationModeRow;

	UPROPERTY()
	TObjectPtr<UTextBlock> LocationModeLabel;

	UPROPERTY()
	TObjectPtr<UComboBoxString> LocationModeComboBox;

	// Stream Name Section (for Dynamic mode - horizontal row)
	UPROPERTY()
	TObjectPtr<UHorizontalBox> StreamNameRow;

	UPROPERTY()
	TObjectPtr<UTextBlock> StreamNameLabel;

	UPROPERTY()
	TObjectPtr<UComboBoxString> StreamNameComboBox;

	// Coordinates Section (for Static mode)
	UPROPERTY()
	TObjectPtr<UTextBlock> CoordinatesLabel;

	// Longitude
	UPROPERTY()
	TObjectPtr<UHorizontalBox> HorizontalBox_Longitude;

	UPROPERTY()
	TObjectPtr<UOverlay> Overlay_2;

	UPROPERTY()
	TObjectPtr<UTextBlock> LongitudeLabel;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> Coord_X_Edit;

	// Latitude
	UPROPERTY()
	TObjectPtr<UHorizontalBox> HorizontalBox_Latitude;

	UPROPERTY()
	TObjectPtr<UOverlay> Overlay_0;

	UPROPERTY()
	TObjectPtr<UTextBlock> LongitudeLabel_1;

	UPROPERTY()
	TObjectPtr<UTextBlock> LatitudeLabel;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> Coord_Y_Edit;

	// Elevation
	UPROPERTY()
	TObjectPtr<UHorizontalBox> HorizontalBox_Elevation;

	UPROPERTY()
	TObjectPtr<UOverlay> Overlay_1;

	UPROPERTY()
	TObjectPtr<UTextBlock> LongitudeLabel_2;

	UPROPERTY()
	TObjectPtr<UTextBlock> ElevationLabel;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> Coord_Z_Edit;

	// Properties Section
	UPROPERTY()
	TObjectPtr<UScrollBox> ScrollBox_0;

	UPROPERTY()
	TObjectPtr<UTwinPropertyListWidget> Property_List;

	// Relationships Section
	UPROPERTY()
	TObjectPtr<UTextBlock> CoordinatesLabel_1;

	UPROPERTY()
	TObjectPtr<USizeBox> SizeBox_0;

	UPROPERTY()
	TObjectPtr<UScrollBox> RelationshipBox;

	UPROPERTY()
	TObjectPtr<URelationshipWidget> RelationshipBoxWidget;

	// ====== Tab Bar and Widget Switcher ======

	/** Tab bar containing tab buttons */
	UPROPERTY()
	TObjectPtr<UHorizontalBox> TabBar;

	/** Properties tab button */
	UPROPERTY()
	TObjectPtr<UButton> PropertiesTabButton;

	/** Properties tab text */
	UPROPERTY()
	TObjectPtr<UTextBlock> PropertiesTabText;

	/** Telemetry tab button */
	UPROPERTY()
	TObjectPtr<UButton> TelemetryTabButton;

	/** Telemetry tab text */
	UPROPERTY()
	TObjectPtr<UTextBlock> TelemetryTabText;

	/** Relationships tab button */
	UPROPERTY()
	TObjectPtr<UButton> RelationshipsTabButton;

	/** Relationships tab text */
	UPROPERTY()
	TObjectPtr<UTextBlock> RelationshipsTabText;

	/** Widget switcher for tab content */
	UPROPERTY()
	TObjectPtr<UWidgetSwitcher> TabSwitcher;

	/** Telemetry list widget */
	UPROPERTY()
	TObjectPtr<UTwinPropertyListWidget> Telemetry_List;

	/** Gradient texture for text box backgrounds */
	UPROPERTY()
	TObjectPtr<UTexture2D> GradientTexture;

	// ====== Tab State ======

	/** Current active tab index (0=Properties, 1=Telemetry, 2=Relationships) */
	int32 CurrentTabIndex = 0;

	/** Connection name for Spacetime queries */
	FString ConnectionName;

	/** Current twin ID being edited */
	FString CurrentTwinId;

	/** Current model DTMI being edited (for relationship definition lookup) */
	FString CurrentModelId;

	/** Current location mode for the twin being created/edited */
	ETTcLocationModeType CurrentLocationMode = ETTcLocationModeType::Static;

	/** Tracked twin actor for real-time telemetry updates */
	TWeakObjectPtr<ATwinActor> TrackedTwinActor;

	/** Handle for telemetry update delegate subscription */
	FDelegateHandle TelemetryUpdateHandle;

	/** Handle for property update delegate subscription */
	FDelegateHandle PropertyUpdateHandle;

	/** Handle for transform update delegate subscription (dynamic location) */
	FDelegateHandle TransformUpdateHandle;

	/** Core connection the TwinPosition handlers are bound to (the connection is replaced on reconnect) */
	TWeakObjectPtr<UTTcDbConnection> BoundConnection;

	bool bWidgetTreeBuilt = false;

	// ====== Tab Content Counts (for visibility) ======
	int32 PropertyCount = 0;
	int32 TelemetryCount = 0;
	int32 RelationshipCount = 0;
	int32 AvailableRelationshipDefsCount = 0; // Number of relationship definitions in model (determines if Relationships tab is visible)

};
