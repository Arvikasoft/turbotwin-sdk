// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ModuleBindings/Types/TTcPrimitiveSchemaTypeType.g.h"
#include "ModuleBindings/Types/TTcDtdlPropertyType.g.h"
#include "ModuleBindings/Types/TTcDtdlRelationshipType.g.h"
#include "ModuleBindings/Types/TTcDtdlComponentType.g.h"
#include "StructsEnums/UIStructsEnums.h"
// Slate includes for the dynamic Enum rows
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "UnifiedContentEditWidget.generated.h"

// Struct to track dynamic Enum Slate rows
struct FEnumSlateRow
{
    TSharedPtr<class SHorizontalBox> RowWidget;
    TSharedPtr<class SEditableTextBox> NameBox;
    TSharedPtr<class SEditableTextBox> ValueBox;
};

// Forward declare multiline widget
class UMultiLineEditableTextBox;

// --- Delegate Declarations ---
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnPropertyApplyClicked, const FTTcDtdlPropertyType&, PropertyData, bool, bIsNewItem, int32, ItemIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRelationshipApplyClicked, const FTTcDtdlRelationshipType&, RelationshipData, bool, bIsNewItem, int32, ItemIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnComponentApplyClicked, const FTTcDtdlComponentType&, ComponentData, bool, bIsNewItem, int32, ItemIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCancelClicked);

/**
 * @brief Unified editor widget used for editing multiple content types (Property, Telemetry, Relationship,
 * Component and Geospatial) using a single adaptive UI.
 *
 * The widget builds a dynamic UI based on the selected content type and exposes apply/cancel delegates
 * so callers can respond to edits without owning the internal widget implementation.
 */
UCLASS()
class TURBOTWIN_API UUnifiedContentEditWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    /**
     * @brief Construct the widget.
     * @param ObjectInitializer Standard Unreal object initializer.
     */
    UUnifiedContentEditWidget(const FObjectInitializer& ObjectInitializer);

    /**
     * @brief Change the widget editability mode (Add / Edit / ReadOnly).
     */
    void SetWidgetMode(EContentWidgetMode InMode);

    /**
     * @brief Mark whether the currently edited item is new (affects dialog title/behavior).
     */
    void SetIsNew(bool bIsNew);

    /**
     * @brief Populate the UI with property data for editing.
     * @param PropertyData Property data to edit.
     * @param ItemIndex Index of the item being edited (or append index).
     */
    void FillPropertyParameters(const FTTcDtdlPropertyType& PropertyData, int32 ItemIndex);

    /**
     * @brief Populate the UI for telemetry editing (telemetry mapped to property layout).
     */
    void FillTelemetryParameters(const FTTcDtdlPropertyType& TelemetryData, int32 ItemIndex);

    /**
     * @brief Populate the UI with relationship data for editing.
     */
    void FillRelationshipParameters(const FTTcDtdlRelationshipType& RelationshipData, int32 ItemIndex);

    /**
     * @brief Populate the UI with component data for editing.
     */
    void FillComponentParameters(const FTTcDtdlComponentType& ComponentData, int32 ItemIndex);

    /**
     * @brief Populate the UI with geospatial property data for editing.
     */
    void FillGeospatialParameters(const FTTcDtdlPropertyType& GeospatialData, int32 ItemIndex);

    // --- Delegate Instances ---
    UPROPERTY(BlueprintAssignable, Category = "Events")
    FOnPropertyApplyClicked PropertyApplyButtonClickedSignal;

    UPROPERTY(BlueprintAssignable, Category = "Events")
    FOnPropertyApplyClicked TelemetryApplyButtonClickedSignal;

    UPROPERTY(BlueprintAssignable, Category = "Events")
    FOnPropertyApplyClicked PropertyTelemetryApplyButtonClickedSignal;

    UPROPERTY(BlueprintAssignable, Category = "Events")
    FOnRelationshipApplyClicked RelationshipApplyButtonClickedSignal;

    UPROPERTY(BlueprintAssignable, Category = "Events")
    FOnComponentApplyClicked ComponentApplyButtonClickedSignal;

    UPROPERTY(BlueprintAssignable, Category = "Events")
    FOnCancelClicked CancelButtonClickedSignal;

protected:
    /**
     * @brief Rebuild the underlying Slate widget tree when UMG needs it.
     * Override builds the widget tree programmatically on first call.
     */
    virtual TSharedRef<SWidget> RebuildWidget() override;

    /**
     * @brief Called when the UUserWidget is constructed (runtime). Wire up delegates here.
     */
    virtual void NativeConstruct() override;

    /**
     * @brief Called when the UUserWidget is about to be destroyed. Remove dynamic bindings here.
     */
    virtual void NativeDestruct() override;

    // --- Complex Schema Dynamic Containers ---
    UPROPERTY(Transient) class UVerticalBox* ComplexSchemaContainerBox;

    // Array UI
    UPROPERTY(Transient) class UVerticalBox* ArrayContainer;
    UPROPERTY(Transient) class UComboBoxString* ArrayElementTypeComboBox;

    // Map UI
    UPROPERTY(Transient) class UVerticalBox* MapContainer;
    UPROPERTY(Transient) class UEditableTextBox* MapKeyNameEdit;
    UPROPERTY(Transient) class UEditableTextBox* MapValueNameEdit;
    UPROPERTY(Transient) class UComboBoxString* MapValueTypeComboBox;

    // Enum UI
    UPROPERTY(Transient) class UVerticalBox* EnumContainer;
    UPROPERTY(Transient) class UComboBoxString* EnumValueTypeComboBox;
    UPROPERTY(Transient) class UButton* AddEnumRowButton;
    UPROPERTY(Transient) class UNativeWidgetHost* EnumRowsHost;

    // Native Slate variables for Enum tracking
    TSharedPtr<class SVerticalBox> EnumRowsSlateContainer;
    TArray<TSharedPtr<FEnumSlateRow>> ActiveEnumRows;

    // Event Handlers
    /** Handler invoked when the Apply button is clicked. Collects UI data and broadcasts apply delegates. */
    UFUNCTION() void HandleApplyButtonClicked();

    /** Handler invoked when the Cancel button is clicked. Broadcasts cancel delegate. */
    UFUNCTION() void HandleCancelButtonClicked();

    /**
     * @brief Called when the Schema combobox selection changes.
     * @param SelectedItem The newly selected option string.
     * @param SelectionType How the selection was made.
     */
    UFUNCTION() void HandleSchemaSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

    /** Handler for the Add Enum Row (+) button in the Enum editor. */
    UFUNCTION() void HandleAddEnumRowClicked();

    // Helper functions (DE-DUPLICATED)
    /** Update labels/visibility based on the currently selected content type. */
    void UpdateUIForContentType();

    /** Show/hide complex schema panels (Array/Map/Enum) depending on selected schema name. */
    void UpdateDynamicSchemaPanels(const FString& SelectedItem);

    /** Validate current UI input. Returns true if valid. */
    bool ValidateInputData();

    /** Read UI widgets and populate cached data structs for broadcasting. */
    void CollectDataFromUI();

    /** Fill a primitive-type combobox with options based on the primitive enum. */
    void PopulatePrimitiveComboBox(class UComboBoxString* ComboBox);

    /** Add a single enum row to the slate Enum rows host. */
    void AddEnumRow(const FString& Name, const FString& Value);

    /** Remove all dynamic enum rows from the slate container. */
    void ClearEnumRows();

    /** Convert a string option into the primitive enum value. */
    ETTcPrimitiveSchemaTypeType GetPrimitiveTypeFromString(const FString& TypeString);

    // --- UI Elements ---
    UPROPERTY(Transient) class UTextBlock* TitleLabel;
    UPROPERTY(Transient) class UEditableTextBox* NameEdit;
    UPROPERTY(Transient) class UEditableTextBox* DisplayNameEdit;
    UPROPERTY(Transient) class UMultiLineEditableTextBox* DescriptionEdit;
    UPROPERTY(Transient) class UMultiLineEditableTextBox* CommentEdit;

    UPROPERTY(Transient) class UVerticalBox* SchemaRowBox;
    UPROPERTY(Transient) class UTextBlock* SchemaLabel;
    UPROPERTY(Transient) class UComboBoxString* SchemaComboBox;

    UPROPERTY(Transient) class UHorizontalBox* WritableRowBox;
    UPROPERTY(Transient) class UCheckBox* WritableCheckbox;

    UPROPERTY(Transient) class UButton* ApplyButton;
    UPROPERTY(Transient) class UButton* CancelButton;

    // State Variables
    EModelContentType CurrentContentType;
    EContentWidgetMode CurrentWidgetMode;
    int32 EditingItemIndex;
    bool bIsNewItem;
    bool bUIInitialized;

    FTTcDtdlPropertyType CachedPropertyData;
    FTTcDtdlRelationshipType CachedRelationshipData;
    FTTcDtdlComponentType CachedComponentData;
};
