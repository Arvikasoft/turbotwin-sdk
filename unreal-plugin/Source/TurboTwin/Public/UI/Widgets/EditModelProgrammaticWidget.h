// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Shared/Models/WBP_EditModel

#pragma once

#include "CoreMinimal.h"
#include "Containers/List.h"
#include "Blueprint/UserWidget.h"
#include "Components/EditableTextBox.h"
#include "Components/ComboBoxString.h"
#include "Components/CheckBox.h"
#include "Handlers/LogHandler.h"
#include "StructsEnum/BlueprintConvertedTypes.h"
#include "StructsEnums/DTDLModel.h"
#include "StructsEnums/UIStructsEnums.h"
#include "ModuleBindings/TTcReducerBase.g.h"
#include "ModuleBindings/Types/TTcDtdlModelType.g.h"
#include "ModuleBindings/Types/TTcDtdlInterfaceType.g.h"
#include "ModuleBindings/Types/TTcDtdlPropertyType.g.h"
#include "ModuleBindings/Types/TTcDtdlTelemetryType.g.h"
#include "ModuleBindings/Types/TTcDtdlRelationshipType.g.h"
#include "ModuleBindings/Types/TTcDtdlComponentType.g.h"
#include "ModuleBindings/Types/TTcLocalizableStringType.g.h"
#include "ModuleBindings/Optionals/StdbCoreModuleBindingsOptionalString.g.h"
#include "Widgets/Views/SListView.h"
#include "EditModelProgrammaticWidget.generated.h"

// Forward declarations
class UOverlay;
class UVerticalBox;
class UHorizontalBox;
class UScrollBox;
class UWidgetSwitcher;
class UButton;
class UTextBlock;
class UImage;
class UEditableTextBox;
class UBorder;
class USizeBox;
class UUnifiedContentEditWidget;
class UJsonViewerWidget;
class UExtendsModelListWidget;
class UWorkspaceItemWidget;
class SComboButton;

// Dialog event delegates broadcast by this widget to notify callers of save/close outcomes.
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCloseDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnEditPropertyDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnAddPropertyClickDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSaveAndCloseDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSaveSuccessDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSaveFailedDelegate, const FString&, Error);
// Prefixed 'Programmatic' to avoid a name collision with the same delegate in the legacy EditModelWidget.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FEditModelProgrammaticJsonViewerDelegate, FString, Value);

// NOTE: This enum is superseded by EModelContentType (UIStructsEnums.h), which also carries
// the Inherited variants (PropertiesInherited, etc.) used throughout this widget.
// Kept for any Blueprint callers that reference it directly.
UENUM(BlueprintType)
enum class EEditModelContentType : uint8
{
    Property      UMETA(DisplayName = "Property"),
    Relationship  UMETA(DisplayName = "Relationship"),
    Component     UMETA(DisplayName = "Component"),
    Telemetry     UMETA(DisplayName = "Telemetry"),
    Geospatial    UMETA(DisplayName = "Geospatial")
};

/**
 * View-model for a single row in any of the local or inherited content SListViews.
 * Only the data field that matches ContentType is populated; the others remain default.
 */
USTRUCT(BlueprintType)
struct TURBOTWIN_API FModelContentItem
{
    GENERATED_BODY()

    /** Which tab/list this item belongs to (Properties, Relationships, Components, Telemetry, Geospatial, or their Inherited variants). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    EModelContentType ContentType = EModelContentType::Properties;

    /** Position of this item in its backing Spacetime array, used to address it on edit/delete. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    int32 Index = INDEX_NONE;

    /** True when the item comes from a parent model; inherited items are shown read-only. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    bool bIsInherited = false;

    /** Populated when ContentType is Properties, PropertiesInherited, Geospatial, or GeospatialInherited. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    FTTcDtdlPropertyType PropertyData;

    /** Populated when ContentType is Relationships or RelationshipsInherited. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    FTTcDtdlRelationshipType RelationshipData;

    /** Populated when ContentType is Components or ComponentsInherited. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    FTTcDtdlComponentType ComponentData;

    /** Populated when ContentType is Telemetry or TelemetryInherited. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    FTTcDtdlTelemetryType TelemetryData;
};


/**
* Programmatic C++ implementation of WBP_EditModel
* (source: /TurboTwin/Blueprints/UI/Widgets/Shared/Models/WBP_EditModel).
*
* Presents a modal-style dialog for creating or editing a DTDL Interface (model).
* Content is split into two sections:
*   - Local   � items that belong directly to the model being edited.
*   - Inherited � read-only items pulled from parent models via the Extends chain.
*
* Each section shows up to five tabs driven by a UWidgetSwitcher:
*   Properties | Relationships | Components | Telemetry | Geospatial
*
* Tabs are hidden when empty and automatically shown by EnableTab() when items are added.
* All list rows are rendered with Slate SListViews hosted inside UNativeWidgetHosts so
* that hover-dependent edit/delete buttons work correctly.
*
* Typical usage:
*   - Add mode  : call ResetModel(), ClearUI(), SetModelMode(Add), then populate Spacetime arrays.
*   - Edit mode : call LoadModel(ConnectionName, Dtmi) which fills all arrays from Spacetime.
*   - Read-only : call LoadModel() followed by SetModelMode(ReadOnly).
*
* On Save the widget calls USTDBFunctionLibrary::AddSTDBModel or UpdateSTDBModel and
* broadcasts OnSaveSuccess / OnSaveFailed. On cancel it broadcasts OnClose.
*/
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UEditModelProgrammaticWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    /**
     * @brief Construct the programmatic edit model widget.
     * @param ObjectInitializer Standard Unreal object initializer.
     */
    UEditModelProgrammaticWidget(const FObjectInitializer& ObjectInitializer);

    // ============================================
    // Delegates
    // ============================================
    /** Bind these to react to save/close outcomes without subclassing. */

    UPROPERTY(BlueprintAssignable, Category = "EditModel")
    FOnCloseDelegate OnClose;

    UPROPERTY(BlueprintAssignable, Category = "EditModel")
    FOnEditPropertyDelegate OnEditProperty;

    UPROPERTY(BlueprintAssignable, Category = "EditModel")
    FOnAddPropertyClickDelegate OnAddPropertyClick;

    UPROPERTY(BlueprintAssignable, Category = "EditModel")
    FOnSaveAndCloseDelegate OnSaveAndClose;

    UPROPERTY(BlueprintAssignable, Category = "EditModel")
    FOnSaveSuccessDelegate OnSaveSuccess;

    UPROPERTY(BlueprintAssignable, Category = "EditModel")
    FOnSaveFailedDelegate OnSaveFailed;

    // ============================================
    // Configuration & State
    // ============================================
    /** Public model data and mode flags; exposed to Blueprints for easy inspection and testing. */

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    FDTDLModel ModelRef;

    /** True when the dialog was opened to create a new model (no existing DTMI). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    bool bIsNew = false;

    /** True when the in-memory STDBModel has not yet been committed to Spacetime. Used by SaveModel() to choose Add vs Update reducer. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    bool bIsNewSTDBModel = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    TObjectPtr<UWorkspaceItemWidget> WorkspaceItemRef;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    FString JSONData;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    bool bIsEditorMode = false;

    /** Model-level mode - controls whether this is Add Model, Edit Model, or View Model */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    EContentWidgetMode ModelMode = EContentWidgetMode::Add;

    // ============================================
    // Local Content Arrays
    // ============================================
    /**
     * Live editing buffers for the model's own content.
     * Updated whenever the user adds, edits, or deletes an item in any tab.
     * Flushed into STDBModel by UpdateModelInternal() before each save.
     */

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    TArray<FTTcDtdlPropertyType> STDBProperties;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    TArray<FTTcDtdlTelemetryType> STDBTelemetries;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    TArray<FTTcDtdlRelationshipType> STDBRelationships;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    TArray<FTTcDtdlComponentType> STDBComponents;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    TArray<FTTcDtdlPropertyType> STDBGeospatials;

    // ============================================
    // Inherited Content Arrays
    // ============================================
    /**
     * Read-only content pulled from parent models via the Extends chain.
     * Populated by LoadModel() or HandleExtendsModelSelected().
     * Never written to Spacetime; used only to render the Inherited section.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    TArray<FTTcDtdlPropertyType> InheritedSTDBGeospatials;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    TArray<FTTcDtdlPropertyType> InheritedSTDBProperties;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    TArray<FTTcDtdlTelemetryType> InheritedSTDBTelemetries;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    TArray<FTTcDtdlRelationshipType> InheritedSTDBRelationships;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    TArray<FTTcDtdlComponentType> InheritedSTDBComponents;

    // ============================================
    // Edit State Tracking
    // ============================================
    /**
     * Index of the item currently open in WBP_EditContent (-1 when none).
     * Reset to -1 after apply or cancel so that the next Add operation
     * does not accidentally overwrite an existing item.
     */

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    int32 EditingPropertyIndex = -1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    int32 EditingRelationshipIndex = -1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    int32 EditingComponentIndex = -1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EditModel")
    int32 EditingTelemetryIndex = -1;

    // ============================================
    // Public API
    // ============================================

    /**
     * @brief Switch widget into editor mode (adjusts padding/font/style for the Unreal Editor environment).
     * Call this when hosting the widget inside an EditorUtilityWidget or similar editor panel.
     */
    UFUNCTION(BlueprintCallable, Category = "EditModel")
    void SetEditorMode();

    /** Initialize any runtime styles required by the widget. */
    UFUNCTION(BlueprintCallable, Category = "EditModel")
    void InitStyle();

    /** Switch the active local tab (Properties/Relationships/Components/Telemetry/Geospatial). */
    UFUNCTION(BlueprintCallable, Category = "EditModel")
    void HandleTabSwitch(int32 TabIndex);

    /** Update tab button styling for the active tab. */
    UFUNCTION(BlueprintCallable, Category = "EditModel")
    void HandleTabSwitchStyle(int32 TabIndex);

    /** Update inherited-tabs styling for the active inherited tab. */
    UFUNCTION(BlueprintCallable, Category = "EditModel")
    void HandleInheritedTabSwitchStyle(int32 TabIndex);

    /** Editor-mode specific padding adjustments. */
    UFUNCTION(BlueprintCallable, Category = "EditModel")
    void SetEditorModePadding();

    /** Editor-mode specific font adjustments. */
    UFUNCTION(BlueprintCallable, Category = "EditModel")
    void SetEditorModeFont();

    /** Editor-mode specific style adjustments. */
    UFUNCTION(BlueprintCallable, Category = "EditModel")
    void SetEditorModeStyle();

    /**
     * @brief Resets the internal model state to an empty new model.
     */
    UFUNCTION(BlueprintCallable, Category = "EditModel")
    void ResetModel();

    /**
     * @brief Clears all UI elements (text boxes, lists) to initial state for creating a new model.
     */
    UFUNCTION(BlueprintCallable, Category = "EditModel")
    void ClearUI();

    /**
     * @brief Set the model-level mode - controls dialog title and field editability.
     * @param InMode Add (new model), Edit (existing model), or ReadOnly (view only)
     */
    UFUNCTION(BlueprintCallable, Category = "EditModel")
    void SetModelMode(EContentWidgetMode InMode);

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "EditModel")
    void EnableTab(const EModelContentType& ModelContentType);
    virtual void EnableTab_Implementation(const EModelContentType& ModelContentType);

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "EditModel")
    void AddPropertyToList(const FTTcDtdlPropertyType& PropertyRef, int32 Index, const UScrollBox* ListRef, bool bIsInherited);
    virtual void AddPropertyToList_Implementation(const FTTcDtdlPropertyType& PropertyRef, int32 Index, const UScrollBox* ListRef, bool bIsInherited);

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "EditModel")
    void AddRelationshipToList(const FTTcDtdlRelationshipType& RelationshipRef, int32 Index, const UScrollBox* ListRef, bool bIsInherited);
    virtual void AddRelationshipToList_Implementation(const FTTcDtdlRelationshipType& RelationshipRef, int32 Index, const UScrollBox* ListRef, bool bIsInherited);

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "EditModel")
    void AddComponentToList(const FTTcDtdlComponentType& ComponentRef, int32 Index, const UScrollBox* ListRef, bool bIsInherited);
    virtual void AddComponentToList_Implementation(const FTTcDtdlComponentType& ComponentRef, int32 Index, const UScrollBox* ListRef, bool bIsInherited);

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "EditModel")
    void AddTelemetryToList(const FTTcDtdlTelemetryType& TelemetryRef, int32 Index, const UScrollBox* ListRef, bool bIsInherited);
    virtual void AddTelemetryToList_Implementation(const FTTcDtdlTelemetryType& TelemetryRef, int32 Index, const UScrollBox* ListRef, bool bIsInherited);

    /** Spacetime reducer callback bound when SaveModel() calls AddSTDBModel. Fires OnAddModelSuccess or OnAddModelFailed. */
    UFUNCTION()
    void OnAddModelHandler(const FTTcReducerEventContext& Context, const FTTcDtdlModelType& ModelData);

    /** Spacetime reducer callback bound when SaveModel() calls UpdateSTDBModel. Fires OnUpdateModelSuccess or OnUpdateModelFailed. */
    UFUNCTION()
    void OnUpdateModelHandler(
        const FTTcReducerEventContext& Context,
        const FString& Dtmi,
        const FTTcLocalizableStringType& DisplayName,
        const FTTcLocalizableStringType& Description,
        const FStdbCoreModuleBindingsOptionalString& Comment);

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "EditModel")
    void OnAddModelSuccess();
    virtual void OnAddModelSuccess_Implementation();

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "EditModel")
    void OnAddModelFailed(const FString& Error);
    virtual void OnAddModelFailed_Implementation(const FString& Error);

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "EditModel")
    void OnUpdateModelSuccess();
    virtual void OnUpdateModelSuccess_Implementation();

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "EditModel")
    void OnUpdateModelFailed(const FString& Error);
    virtual void OnUpdateModelFailed_Implementation(const FString& Error);

    /**
     * @brief Populate the widget from an existing Spacetime model.
     * Fetches the interface, local and inherited content from Spacetime and fills all arrays and list views.
     * Also locks ID_Edit and disables the Add-content combo (editing an existing model does not allow structural adds).
     * @param ConnectionName  Named Spacetime connection to query.
     * @param Dtmi            DTMI of the model to load.
     */
    UFUNCTION(BlueprintCallable, Category = "EditModel")
    virtual void LoadModel(const FString& ConnectionName, const FString& Dtmi);

    /** Apply field editability rules that match the current ModelMode (called after external mode changes). */
    UFUNCTION(BlueprintCallable, Category = "EditModel")
    virtual void SetModelEditable();

    // ============================================
    // Widget Accessors
    // ============================================
    // Dummy UScrollBox references kept in the widget tree hierarchy so that
    // GetWidgetFromName() calls (e.g. from automation tests) can resolve them by name.
    // The visible lists are Slate SListViews hosted inside UNativeWidgetHosts.

    UFUNCTION(BlueprintCallable, Category = "EditModel")
    UScrollBox* GetPropertyList() const { return PropertyList; }

    UFUNCTION(BlueprintCallable, Category = "EditModel")
    UScrollBox* GetRelationshipList() const { return RelationshipList; }

    UFUNCTION(BlueprintCallable, Category = "EditModel")
    UScrollBox* GetComponentList() const { return ComponentList; }

    UFUNCTION(BlueprintCallable, Category = "EditModel")
    UScrollBox* GetTelemetryList() const { return TelemetryList; }

    UFUNCTION(BlueprintCallable, Category = "EditModel")
    UScrollBox* GetGeospatialList() const { return GeospatialList; }

protected:
// ============================================
// Convenience aliases (set in NativeConstruct)
// ============================================
// These mirror the private widget pointers under the names expected by
// legacy callers. They must
// remain in sync with their private counterparts.

UPROPERTY()
UEditableTextBox* IdTextBox;

UPROPERTY()
UEditableTextBox* ExtendsEditableTextBox;

UPROPERTY()
UEditableTextBox* DisplayNameTextBox;

UPROPERTY()
UScrollBox* PropertyListRef;

    UPROPERTY()
    UScrollBox* RelationshipListRef;

    UPROPERTY()
    UScrollBox* ComponentListRef;

    UPROPERTY()
    UScrollBox* TelemetryListRef;

    UPROPERTY()
    UScrollBox* GeospatialListRef;

    UPROPERTY()
    UScrollBox* PropertyListInheritedRef;

    UPROPERTY()
    UScrollBox* RelationshipListInheritedRef;

    UPROPERTY()
    UScrollBox* ComponentListInheritedRef;

    UPROPERTY()
    UScrollBox* TelemetryListInheritedRef;

    UPROPERTY()
    UScrollBox* GeospatialListInheritedRef;

    /** In-progress model being built or edited. Assembled from the Spacetime arrays by UpdateModelInternal() before each save. */
    UPROPERTY()
    FTTcDtdlModelType STDBModel;

    /** Rebuilds the underlying Slate widget tree when required. Called once; guarded by bWidgetTreeBuilt. */
    virtual TSharedRef<SWidget> RebuildWidget() override;

    /** Called when the UUserWidget is constructed at runtime. Bind dynamic delegates here. */
    virtual void NativeConstruct() override;

    /** Called when the UUserWidget is being destroyed. Unbind delegates and cleanup. */
    virtual void NativeDestruct() override;

private:
    /** Constructs the entire UMG/Slate widget hierarchy programmatically. Called once from RebuildWidget(). */
    void BuildWidgetTree();
    /** Applies active/inactive rounded-box brush styling to a tab button. */
    void ConfigureTabButtonStyle(UButton* Button, bool bIsActive = false);
    /** Applies the shared 9pt label font and muted text color to a tab label. */
    void ConfigureTabLabelStyle(UTextBlock* TextBlock);

    /** Appends a telemetry item to the appropriate content-item array and requests a list refresh. */
    void AddSTDBTelemetryToListInternal(const FTTcDtdlTelemetryType& TelemetryRef, int32 Index, UScrollBox* ListRef, bool bIsInherited);

    /** Appends a relationship item to the appropriate content-item array and requests a list refresh. */
    void AddSTDBRelationshipToListInternal(const FTTcDtdlRelationshipType& RelationshipRef, int32 Index, UScrollBox* ListRef, bool bIsInherited);

    /** Appends a component item to the appropriate content-item array and requests a list refresh. */
    void AddSTDBComponentToListInternal(const FTTcDtdlComponentType& ComponentRef, int32 Index, UScrollBox* ListRef, bool bIsInherited);

    /** Appends a geospatial property item to the appropriate content-item array and requests a list refresh. */
    void AddSTDBGeospatialToListInternal(const FTTcDtdlPropertyType& GeospatialRef, int32 Index, UScrollBox* ListRef, bool bIsInherited);

    /** Returns the DTMI from STDBModel if set, otherwise reads it from ID_Edit. Used to set ParentDtmi on new content items. */
    FString GetCurrentModelDtmi() const;

    // ============================================
    // Button Click Handlers
    // ============================================

    /** Handle the Save model button click (initiates SaveModel). */
    UFUNCTION()
    void HandleSaveButtonClicked();

    /** Handle the Cancel button click (close dialog). */
    UFUNCTION()
    void HandleCancelButtonClicked();


    /** Open the extends model selection context list. */
    UFUNCTION()
    void HandleExtendsSelectClicked();

    /** Clear the selected extends model field. */
    UFUNCTION()
    void HandleExtendsClearClicked();

    /** Switch to Properties tab. */
    UFUNCTION()
    void HandlePropertiesTabClicked();

    /** Switch to Relationships tab. */
    UFUNCTION()
    void HandleRelationshipsTabClicked();

    /** Switch to Components tab. */
    UFUNCTION()
    void HandleComponentsTabClicked();

    /** Switch to Telemetry tab. */
    UFUNCTION()
    void HandleTelemetryTabClicked();

    /** Switch to Geospatial tab. */
    UFUNCTION()
    void HandleGeospatialTabClicked();

    /** Switch to Inherited Properties tab. */
    UFUNCTION()
    void HandlePropertiesInheritedTabClicked();

    /** Switch to Inherited Relationships tab. */
    UFUNCTION()
    void HandleRelationshipsInheritedTabClicked();

    /** Switch to Inherited Components tab. */
    UFUNCTION()
    void HandleComponentsInheritedTabClicked();

    /** Switch to Inherited Telemetry tab. */
    UFUNCTION()
    void HandleTelemetryInheritedTabClicked();

    /** Switch to Inherited Geospatial tab. */
    UFUNCTION()
    void HandleGeospatialInheritedTabClicked();

    /** Receive a JSON content update request and update the JSON viewer. */
    UFUNCTION()
    void HandleJsonContentUpdateRequest(FString Value);

    /** Called when an extends model is selected from the context list. */
    UFUNCTION()
    void HandleExtendsModelSelected(const FString& ExtendsDtmi, const FTTcDtdlInterfaceType& STDBModelRef, const TArray<FTTcDtdlPropertyType>& InLocalProperties, const TArray<FTTcDtdlPropertyType>& InInheritedProperties);

    /** Called when the extends model context list is closed. */
    UFUNCTION()
    void HandleExtendsCloseClicked();

    // ============================================
    // Add Button Dropdown Menu Handlers
    // ============================================

    /** Build the Add combo button menu content */
    TSharedRef<SWidget> CreateAddMenuContent();

    /** Handle Add Property clicked from dropdown */
    UFUNCTION()
    void HandleAddPropertyFromDropdown();

    /** Handle Add Telemetry clicked from dropdown */
    UFUNCTION()
    void HandleAddTelemetryFromDropdown();

    /** Handle Add Relationship clicked from dropdown */
    UFUNCTION()
    void HandleAddRelationshipFromDropdown();

    /** Handle Add Component clicked from dropdown */
    UFUNCTION()
    void HandleAddComponentFromDropdown();

    /** Handle Add Geospatial clicked from dropdown */
    UFUNCTION()
    void HandleAddGeospatialFromDropdown();

    /** Close the Add button dropdown menu */
    void CloseAddButtonDropdownMenu();

    /** Slate combo button for the '+' Add-content dropdown. Stored so it can be enabled/disabled when ModelMode changes. */
    TSharedPtr<SComboButton> AddModelComboButton;

    // ============================================
    // Edit Dialog Cancel / Apply Handlers
    // ============================================

    /** Collapses WBP_EditContent and resets all editing indices to -1. */
    UFUNCTION()
    void HandleUnifiedContentCancelClicked();

    /** Handle apply button clicked on Property editor - updates STDBProperties and refreshes the list. */
    // Apply handlers are bound to WBP_EditContent signals in NativeConstruct.
    UFUNCTION()
    void HandleEditPropertyApplyClicked(const FTTcDtdlPropertyType& PropertyRef, bool bIsNewItem, int32 Index);

    /** Handle apply button clicked on Telemetry editor */
    UFUNCTION()
    void HandleEditTelemetryApplyClicked(const FTTcDtdlPropertyType& PropertyRef, bool bIsNewItem, int32 Index);

    /** Handle apply button clicked on Relationship editor */
    UFUNCTION()
    void HandleEditRelationshipApplyClicked(const FTTcDtdlRelationshipType& RelationshipRef, bool bIsNewItem, int32 Index);

    /** Handle apply button clicked on Component editor */
    UFUNCTION()
    void HandleEditComponentApplyClicked(const FTTcDtdlComponentType& ComponentRef, bool bIsNewItem, int32 Index);

    /** Handle apply button clicked on Geospatial editor (uses Property type) */
    UFUNCTION()
    void HandleEditGeospatialApplyClicked(const FTTcDtdlPropertyType& GeospatialRef, bool bIsNewItem, int32 Index);

    // ============================================
    // Inline Row Action Handlers
    // ============================================
    // Called from lambdas inside GenerateContentListRow() when the hover-visible
    // Edit or Delete buttons on a list row are clicked.

    /** Opens WBP_EditContent pre-filled with the selected property/telemetry/geospatial. */
    // ContentTypeSubtype distinguishes between Properties, Telemetry, and Geospatial
    // because all three reuse FTTcDtdlPropertyType as their data carrier.
    // Handle edit button clicked on a property item in the list
    UFUNCTION()
    void HandlePropertyEditButtonClicked(const FTTcDtdlPropertyType& PropertyRef, int32 Index, EModelContentType ContentTypeSubtype);

    /** Handle edit button clicked on a component item in the list */
    UFUNCTION()
    void HandleComponentEditButtonClicked(const FTTcDtdlComponentType& ComponentRef, int32 Index);

    /** Handle edit button clicked on a relationship item in the list */
    UFUNCTION()
    void HandleRelationshipEditButtonClicked(const FTTcDtdlRelationshipType& RelationshipRef, int32 Index);

    // Delete handlers - invoked from inline lambdas in GenerateContentListRow().
    // Each removes the item at Index from its backing Spacetime array and refreshes the list.

    /** Removes STDBProperties[Index] and refreshes the Properties list. */
    UFUNCTION()
    void HandlePropertyDeleteButtonClicked(int32 Index);

    /** Handle delete button clicked on a telemetry item in the list */
    UFUNCTION()
    void HandleTelemetryDeleteButtonClicked(int32 Index);

    /** Handle delete button clicked on a geospatial item in the list */
    UFUNCTION()
    void HandleGeospatialDeleteButtonClicked(int32 Index);

    /** Handle delete button clicked on a relationship item in the list */
    UFUNCTION()
    void HandleRelationshipDeleteButtonClicked(int32 Index);

    /** Handle delete button clicked on a component item in the list */
    UFUNCTION()
    void HandleComponentDeleteButtonClicked(int32 Index);

    // Rebuild the FModelContentItem arrays from the corresponding Spacetime arrays and
    // call RequestListRefresh() on the Slate view. Also shows/hides the relevant tab.
    void RefreshPropertyListUI();
    void RefreshTelemetryListUI();
    void RefreshGeospatialListUI();
    void RefreshRelationshipListUI();
    void RefreshComponentListUI();

    /** Switch to the first visible tab that has content */
    void SwitchToFirstVisibleLocalTab();

    // NOTE: RefreshPropertyListView and GeneratePropertyListRow are currently unused stubs.
    // All five content types share GenerateContentListRow() instead.
    void RefreshPropertyListView();
    TSharedRef<ITableRow> GeneratePropertyListRow(TSharedPtr<FModelContentItem> Item, const TSharedRef<STableViewBase>& OwnerTable);

    // ============================================
    // Widget References
    // ============================================
    // All widgets below are constructed in BuildWidgetTree().
    // Named to match the original blueprint widget names for test-script compatibility.

    // Outer rounded border (1 px black); InnerBorder sits inside with panel color and ClipToBounds.
    UPROPERTY()
    TObjectPtr<UBorder> OuterBorder;

    UPROPERTY()
    TObjectPtr<UBorder> InnerBorder;

    // Root overlay: VerticalBox_68 (main content) + WBP_EditContent (fill, collapsed by default).
    UPROPERTY()
    TObjectPtr<UOverlay> Overlay_0;

    // Top-level vertical stack: SizeBox_0 (min-width wrapper) -> VerticalBox_158 (all content).
    UPROPERTY()
    TObjectPtr<UVerticalBox> VerticalBox_68;

    // SizeBox wrapper for minimum width constraint
    UPROPERTY()
    TObjectPtr<USizeBox> SizeBox_0;

    // Inner vertical stack holding: Parameters section, local tab header, local lists,
    // inherited tab header, inherited lists, and the Save/Cancel button row.
    UPROPERTY()
    TObjectPtr<UVerticalBox> VerticalBox_158;

    // Parameters section (Model ID, Extends, Display Name input fields)
    UPROPERTY()
    TObjectPtr<UBorder> ParametersBorder;

    UPROPERTY()
    TObjectPtr<UVerticalBox> ParametersBox;

    UPROPERTY()
    TObjectPtr<UTextBlock> ParametersLabel;

    UPROPERTY()
    TObjectPtr<UTextBlock> ModelIDLabel;

    UPROPERTY()
    TObjectPtr<UEditableTextBox> ID_Edit;

    UPROPERTY()
    TObjectPtr<UTextBlock> ExtendsLabel;

    UPROPERTY()
    TObjectPtr<UHorizontalBox> HorizontalBox_2;

    UPROPERTY()
    TObjectPtr<UEditableTextBox> Extends_Edit;

    UPROPERTY()
    TObjectPtr<UButton> ExtendsSelect;

    UPROPERTY()
    TObjectPtr<UImage> Image_124;

    UPROPERTY()
    TObjectPtr<UButton> ExtendsClear;

    UPROPERTY()
    TObjectPtr<UImage> Image_ExtendsClear;

    UPROPERTY()
    TObjectPtr<UTextBlock> DisplayNameLabel;

    UPROPERTY()
    TObjectPtr<UEditableTextBox> DisplayName_Edit;

    // Local contents section - min-height size box wrapping the local tab + list area.
    UPROPERTY()
    TObjectPtr<USizeBox> ContentsLocalSizeBox;

    UPROPERTY()
    TObjectPtr<UBorder> ContentsLocalBorder;

    UPROPERTY()
    TObjectPtr<UVerticalBox> VerticalBox_72;

    UPROPERTY()
    TObjectPtr<UHorizontalBox> HorizontalBox_1;

    UPROPERTY()
    TObjectPtr<UTextBlock> ContentsLocalLabel;

    UPROPERTY()
    TObjectPtr<class UNativeWidgetHost> AddModelComboHost;

    // Tab buttons - local
    UPROPERTY()
    TObjectPtr<UHorizontalBox> HorizontalBox_55;

    UPROPERTY()
    TObjectPtr<UButton> PropertiesTabButton;

    UPROPERTY()
    TObjectPtr<UTextBlock> PropertiesTabLabel;

    UPROPERTY()
    TObjectPtr<UButton> RelationshipsTabButton;

    UPROPERTY()
    TObjectPtr<UTextBlock> RelationshipsTabLabel;

    UPROPERTY()
    TObjectPtr<UButton> ComponentsTabButton;

    UPROPERTY()
    TObjectPtr<UTextBlock> ComponentsTabLabel;

    UPROPERTY()
    TObjectPtr<UButton> TelemetryTabButton;

    UPROPERTY()
    TObjectPtr<UTextBlock> TelemetryTabLabel;

    UPROPERTY()
    TObjectPtr<UButton> GeospatialTabButton;

    UPROPERTY()
    TObjectPtr<UTextBlock> GeospatialTabLabel;

    // Bordered container for the local WidgetSwitcher (index 0=Properties, 1=Relationships, 2=Components, 3=Telemetry, 4=Geospatial).
    UPROPERTY()
    TObjectPtr<UBorder> Border_1;

    UPROPERTY()
    TObjectPtr<UWidgetSwitcher> WidgetSwitcher;

    // Dummy UScrollBoxes kept in a collapsed DummyContainer so GetWidgetFromName() can resolve
    // them by name from test scripts. The actual visible lists are *ListViewSlate members below.
    UPROPERTY()
    TObjectPtr<UScrollBox> PropertyList;

    UPROPERTY()
    TObjectPtr<UScrollBox> RelationshipList;

    UPROPERTY()
    TObjectPtr<UScrollBox> ComponentList;

    UPROPERTY()
    TObjectPtr<UScrollBox> TelemetryList;

    UPROPERTY()
    TObjectPtr<UScrollBox> GeospatialList;

    // Inherited contents section - collapsed by default; shown when an Extends model is set.
    UPROPERTY()
    TObjectPtr<USizeBox> ContentsInheritedSizeBox;

    UPROPERTY()
    TObjectPtr<UBorder> ContentsInheritedBorder;

    UPROPERTY()
    TObjectPtr<UHorizontalBox> HorizontalBox_InheritedHeader;

    UPROPERTY()
    TObjectPtr<UVerticalBox> VerticalBox_150;

    UPROPERTY()
    TObjectPtr<UTextBlock> ContentsInheritedLabel;

    UPROPERTY()
    TObjectPtr<UImage> Image_2;

    // Tab buttons - inherited
    UPROPERTY()
    TObjectPtr<UHorizontalBox> HorizontalBox;

    UPROPERTY()
    TObjectPtr<UButton> PropertiesInheritedTabButton;

    UPROPERTY()
    TObjectPtr<UTextBlock> PropertiesInTabLabel;

    UPROPERTY()
    TObjectPtr<UButton> RelationshipsInheritedTabButton;

    UPROPERTY()
    TObjectPtr<UTextBlock> RelationshipsInTabLabel;

    UPROPERTY()
    TObjectPtr<UButton> ComponentsInheritedTabButton;

    UPROPERTY()
    TObjectPtr<UTextBlock> ComponentsInTabLabel;

    UPROPERTY()
    TObjectPtr<UButton> TelemetryInheritedTabButton;

    UPROPERTY()
    TObjectPtr<UTextBlock> TelemetryInTabLabel;

    UPROPERTY()
    TObjectPtr<UButton> GeospatialInheritedTabButton;

    UPROPERTY()
    TObjectPtr<UTextBlock> GeospatialInTabLabel;

    // Bordered container for the inherited WidgetSwitcher (same index mapping as local).
    UPROPERTY()
    TObjectPtr<UBorder> Border;

    UPROPERTY()
    TObjectPtr<UWidgetSwitcher> WidgetSwitcherInherited;

    UPROPERTY()
    TObjectPtr<UScrollBox> PropertyListInherited;

    UPROPERTY()
    TObjectPtr<UScrollBox> RelationshipListInherited;

    UPROPERTY()
    TObjectPtr<UScrollBox> ComponentListInherited;

    UPROPERTY()
    TObjectPtr<UScrollBox> TelemetryListInherited;

    UPROPERTY()
    TObjectPtr<UScrollBox> GeospatialListInherited;

    // Bottom buttons
    UPROPERTY()
    TObjectPtr<UHorizontalBox> HorizontalBox_59;

    UPROPERTY()
    TObjectPtr<UButton> SaveModelButton;

    UPROPERTY()
    TObjectPtr<UTextBlock> SaveLabel;

    UPROPERTY()
    TObjectPtr<UButton> CancelButton;

    UPROPERTY()
    TObjectPtr<UTextBlock> CancelLabel;

    // Legacy row-container references retained for potential Blueprint override compatibility.
    // Not constructed or used by BuildWidgetTree(); effectively null at runtime.
    UPROPERTY()
    class UVerticalBox* SchemaRowBox;

    UPROPERTY()
    class UVerticalBox* TargetDtmiRowBox;

    UPROPERTY()
    class UVerticalBox* SchemaDtmiRowBox;

    UPROPERTY()
    class UHorizontalBox* WritableRowBox;

    // Optional JSON preview pane (not constructed by default; set externally if needed).
    UPROPERTY()
    TObjectPtr<UJsonViewerWidget> WBP_JsonViewer;

    /** Broadcast by callers to push updated JSON text into WBP_JsonViewer. Handled by HandleJsonContentUpdateRequest(). */
    UPROPERTY(BlueprintAssignable, Category = "JSON")
    FEditModelProgrammaticJsonViewerDelegate JsonContentUpdateRequested;

    // Unified content edit dialog (overlay child, visibility collapsed by default)
    UPROPERTY()
    TObjectPtr<UUnifiedContentEditWidget> WBP_EditContent;

    // Tracks the currently visible tab in each WidgetSwitcher so style can be restored after list refreshes.
    int32 ActiveLocalTabIndex = 0;
    int32 ActiveInheritedTabIndex = 0;

    // Guards BuildWidgetTree() so it only runs once across RebuildWidget() and NativeConstruct().
    bool bWidgetTreeBuilt = false;

    // Extends model list widget reference (context menu spawned widget)
    UPROPERTY()
    TObjectPtr<UExtendsModelListWidget> ExtendsModelListRef;

    // Current connection name for Spacetime operations
    UPROPERTY()
    FString CurrentConnectionName;

    /** Legacy FDTDLProperty geospatial array mirrored alongside STDBGeospatials. Used only by HandleEditGeospatialApplyClicked() for backwards-compat JSON export. */
    TArray<FDTDLProperty> Geospatials;

    /** Save the model to Spacetime. Returns true on success. */
    bool SaveModel();

    /** Reads all UI fields and Spacetime arrays and assembles them into STDBModel ready for the save reducer call. */
    void UpdateModelInternal();

    /** Appends to STDBProperties and calls RefreshPropertyListUI(). */
    void AddPropertyToModel(const FTTcDtdlPropertyType& Property);

    /** Appends to STDBTelemetries and calls RefreshTelemetryListUI(). */
    void AddTelemetryToModel(const FTTcDtdlTelemetryType& Telemetry);

    /** Appends to STDBRelationships and calls RefreshRelationshipListUI(). */
    void AddRelationshipToModel(const FTTcDtdlRelationshipType& Relationship);

    /** Appends to STDBComponents and calls RefreshComponentListUI(). */
    void AddComponentToModel(const FTTcDtdlComponentType& Component);

private:
// ItemsSource arrays passed directly to each SListView as the backing data store.
// Rebuilt in bulk by the Refresh*ListUI() helpers whenever the Spacetime arrays change.
TArray<TSharedPtr<FModelContentItem>> PropertyContentItems;
TArray<TSharedPtr<FModelContentItem>> RelationshipContentItems;
TArray<TSharedPtr<FModelContentItem>> ComponentContentItems;
TArray<TSharedPtr<FModelContentItem>> TelemetryContentItems;
TArray<TSharedPtr<FModelContentItem>> GeospatialContentItems;

TArray<TSharedPtr<FModelContentItem>> InheritedPropertyContentItems;
TArray<TSharedPtr<FModelContentItem>> InheritedRelationshipContentItems;
TArray<TSharedPtr<FModelContentItem>> InheritedComponentContentItems;
TArray<TSharedPtr<FModelContentItem>> InheritedTelemetryContentItems;
TArray<TSharedPtr<FModelContentItem>> InheritedGeospatialContentItems;

// Slate list views - one per tab for local content, one per tab for inherited content.
// Created in BuildWidgetTree() and hosted inside UNativeWidgetHosts in the WidgetSwitchers.
TSharedPtr<SListView<TSharedPtr<FModelContentItem>>> PropertyListViewSlate;
TSharedPtr<SListView<TSharedPtr<FModelContentItem>>> RelationshipListViewSlate;
TSharedPtr<SListView<TSharedPtr<FModelContentItem>>> ComponentListViewSlate;
TSharedPtr<SListView<TSharedPtr<FModelContentItem>>> TelemetryListViewSlate;
TSharedPtr<SListView<TSharedPtr<FModelContentItem>>> GeospatialListViewSlate;

TSharedPtr<SListView<TSharedPtr<FModelContentItem>>> InheritedPropertyListViewSlate;
TSharedPtr<SListView<TSharedPtr<FModelContentItem>>> InheritedRelationshipListViewSlate;
TSharedPtr<SListView<TSharedPtr<FModelContentItem>>> InheritedComponentListViewSlate;
TSharedPtr<SListView<TSharedPtr<FModelContentItem>>> InheritedTelemetryListViewSlate;
TSharedPtr<SListView<TSharedPtr<FModelContentItem>>> InheritedGeospatialListViewSlate;

/**
 * Shared row generator used by all ten SListViews.
 * Renders a two-column row (display name | schema/target) with hover-visible Edit and Delete
 * buttons whose visibility and enabled state depend on ModelMode and bIsInherited.
 */
TSharedRef<ITableRow> GenerateContentListRow(TSharedPtr<FModelContentItem> Item, const TSharedRef<STableViewBase>& OwnerTable);
};
