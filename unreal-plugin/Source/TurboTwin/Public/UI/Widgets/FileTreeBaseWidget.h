// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Shared/Workspace/WBP_FileTreeBase

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UtilStructsEnums.h"
#include "ModuleBindings/Types/TTcDtdlInterfaceType.g.h"
#include "FileTreeBaseWidget.generated.h"

// Forward declarations
class UBorder;
class UVerticalBox;
class UHorizontalBox;
class USizeBox;
class UScrollBox;
class UListToolsPanelWidget;
class UModelListButtonsWidget;
class UWorkspaceItemWidget;  // Forward declare for circular dependency

/** Delegate for selection change - includes AnyObjectSelected, RightCenterAnchor, Item, and DTMI */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnSelectionChangeSignal, bool, AnyObjectSelected, UWidget*, RightCenterAnchor, UWorkspaceItemWidget*, Item, const FString&, Dtmi);

/** Delegate for model edited - includes ConnectionName, WorkspaceItemRef, STDBModelRef */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnModelEditedSignal, const FString&, ConnectionName, UWorkspaceItemWidget*, WorkspaceItemRef, const FTTcDtdlInterfaceType&, STDBModelRef);

/** Delegate for remove clicked - includes FilePath */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnFileTreeRemoveClickedSignal, const FString&, FilePath);

/** Delegate for add button clicked */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnAddButtonClickedSignal);

/** Delegate for add base model button clicked */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnAddBaseModelButtonClickedSignal);

/** Delegate for add component button clicked */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnAddComponentButtonClickedSignal);

/** Delegate for workspace item drag cancelled - passes widget and model data */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnWorkspaceItemDragCancelledSignal, UWorkspaceItemWidget*, WidgetRef, const FTTcDtdlInterfaceType&, STDBModelData);

/** Delegate for on selected */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnFileTreeSelectedSignal);

/** Delegate for expand/collapse call */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCallExpandCollapseSignal);

/**
 * File tree base widget for displaying and managing model hierarchy.
 * Displays a tree of workspace items with editing capabilities.
 *
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Shared/Workspace/WBP_FileTreeBase
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UFileTreeBaseWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    UFileTreeBaseWidget(const FObjectInitializer& ObjectInitializer);

    // ============================================
    // Delegates (from JSON delegates section)
    // ============================================

    /** Called when selection changes */
    UPROPERTY(BlueprintAssignable, Category = "FileTreeBase")
    FOnSelectionChangeSignal OnSelectionChange;

    /** Called when model is edited */
    UPROPERTY(BlueprintAssignable, Category = "FileTreeBase")
    FOnModelEditedSignal OnModelEdited;

    /** Called when remove is clicked */
    UPROPERTY(BlueprintAssignable, Category = "FileTreeBase")
    FOnFileTreeRemoveClickedSignal OnRemoveClicked;

    /** Called when add button is clicked */
    UPROPERTY(BlueprintAssignable, Category = "FileTreeBase")
    FOnAddButtonClickedSignal AddButtonClicked;

    /** Called when add base model button is clicked */
    UPROPERTY(BlueprintAssignable, Category = "FileTreeBase")
    FOnAddBaseModelButtonClickedSignal AddBaseModelButtonClicked;

    /** Called when add component button is clicked */
    UPROPERTY(BlueprintAssignable, Category = "FileTreeBase")
    FOnAddComponentButtonClickedSignal AddComponentButtonClicked;

    /** Called when workspace item drag is cancelled */
    UPROPERTY(BlueprintAssignable, Category = "FileTreeBase")
    FOnWorkspaceItemDragCancelledSignal WorkspaceItemDragCancelled;

    /** Called when item is selected */
    UPROPERTY(BlueprintAssignable, Category = "FileTreeBase")
    FOnFileTreeSelectedSignal OnSelected;

    /** Called when expand/collapse is triggered */
    UPROPERTY(BlueprintAssignable, Category = "FileTreeBase")
    FOnCallExpandCollapseSignal OnCallExpandCollapse;

    // ============================================
    // Member Variables (from JSON memberVariables)
    // ============================================

    /** Data source for the file tree */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default", meta = (ExposeOnSpawn = "true"))
    EDataSource DataSource = EDataSource::STDB;

    /** Currently selected workspace item */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
    TObjectPtr<UWorkspaceItemWidget> SelectedWorkspaceItem;

    /** Whether to show edit buttons */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
    bool bShowEditButtons = true;

    /** Whether the widget has been initiated */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
    bool Initiated = false;

    /** Local current workspace item reference */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
    TObjectPtr<UWorkspaceItemWidget> L_CurrentWorkspaceItem;

    /** Root level widgets array */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
    TArray<TObjectPtr<UWorkspaceItemWidget>> RootLevelWidgets;

    /** Whether to always hide item buttons */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default", meta = (ExposeOnSpawn = "true"))
    bool AlwaysHideItemButtons = false;

    /** Whether in editor mode */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
    bool IsEditorMode = false;

    /** Whether a model has been added */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
    bool IsModelAdded = false;

    /** Whether the tree is expanded */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
    bool IsExpanded = false;

    /** Temporary workspace item variable */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
    TObjectPtr<UWorkspaceItemWidget> NewVar;

    /** Parent workspace item reference */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
    TObjectPtr<UWorkspaceItemWidget> ParentWorkspaceItem;

    /** Current connection name for Spacetime operations */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
    FString ConnectionName;

    /** All models currently in the tree (for Spacetime mode) */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
    TArray<FTTcDtdlInterfaceType> AllModels;

    /** Map of DTMI to workspace item (for Spacetime mode) */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
    TMap<FString, TObjectPtr<UWorkspaceItemWidget>> DtmiToWorkspaceItem;

    // ============================================
    // Change Tracking (from Slate version)
    // ============================================

    /** Set of DTMIs that have been added since last view (shows "+") */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChangeTracking")
    TSet<FString> AddedDtmis;

    /** Set of DTMIs that have been modified since last view (shows "*") */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChangeTracking")
    TSet<FString> ModifiedDtmis;

    // ============================================
    // Auto-Refresh (from Slate version)
    // ============================================

    /** Whether auto-refresh is enabled */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoRefresh")
    bool bAutoRefreshEnabled = false;

    // ============================================
    // Search/Filter (from Slate version)
    // ============================================

    /** Current search text */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Search")
    FString SearchText;

    // ============================================
    // Expand State (from Slate version)
    // ============================================

    /** Whether all items are expanded */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ExpandState")
    bool bAllExpanded = true;

    /** Saved expand states before rebuild */
    UPROPERTY()
    TMap<FString, bool> SavedExpandStates;

    // ============================================
    // Functions (from JSON functions section)
    // ============================================

    /** Initialize the file tree base widget */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void InitiateFileTreeBase();

    /** Called when a new workspace item is selected */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void NewWorkspaceItemSelected(UWorkspaceItemWidget* InWorkspaceItem);

    /** Clear the file tree */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void Clear();

    /** Called when an item is removed - broadcasts OnRemoveClicked with DTMI */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void OnItemRemove(const FString& Dtmi);

    /** Called when an item is clicked */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void OnItemClick();

    /** Fully refresh the file tree */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void FullRefresh();

    /** Add a child widget to root */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void AddChildToRoot(UWidget* InChild);

    /** Set the list width */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void SetListWidth(float InWidth);

    /** Revert clicked on row state */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void RevertClickedOnRow();

    /** Set editor mode */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void SetEditorMode(bool bInEditorMode);

    /** Update with new model */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void UpdateNewModel();

    /** Update an existing model */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void UpdateExistingModel();

    /** Update when a model is deleted */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void UpdateDeletedModel();

    /** Expand all items in the tree */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void ExpandAll();

    /** Get the list tools panel widget */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    UListToolsPanelWidget* GetListToolsPanelWidget() const { return ListToolsPanelFileTree; }

    /** Get the model list buttons widget */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    UModelListButtonsWidget* GetModelListButtonsWidget() const { return ModelListButtonsWidget; }

    /**
     * Populate the tree with models from Spacetime.
     * This bypasses the FileTree system and directly creates workspace items from the provided models.
     * Used when DataSource is STDB-based.
     */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void PopulateModels(const FString& InConnectionName, const TArray<FTTcDtdlInterfaceType>& Models);

    /** Refresh models from Spacetime database */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void RefreshFromDatabase();

    // ============================================
    // Change Tracking Functions (from Slate version)
    // ============================================

    /** Calculate change count for a parent DTMI (counts children in added/modified sets) */
    UFUNCTION(BlueprintCallable, Category = "ChangeTracking")
    int32 CalculateChangeCount(const FString& ParentDtmi) const;

    /** Clear all change tracking */
    UFUNCTION(BlueprintCallable, Category = "ChangeTracking")
    void ClearChangedModels();

    // ============================================
    // Auto-Refresh Functions (from Slate version)
    // ============================================

    /** Enable auto-refresh on model changes from Spacetime */
    UFUNCTION(BlueprintCallable, Category = "AutoRefresh")
    void EnableAutoRefresh();

    /** Disable auto-refresh */
    UFUNCTION(BlueprintCallable, Category = "AutoRefresh")
    void DisableAutoRefresh();

    /** Check if auto-refresh is enabled */
    UFUNCTION(BlueprintCallable, Category = "AutoRefresh")
    bool IsAutoRefreshEnabled() const { return bAutoRefreshEnabled; }

    // ============================================
    // Search/Filter Functions (from Slate version)
    // ============================================

    /** Filter the list by search text */
    UFUNCTION(BlueprintCallable, Category = "Search")
    void FilterBySearchText(const FString& InSearchText);

    /** Get the current search text */
    UFUNCTION(BlueprintCallable, Category = "Search")
    FString GetSearchText() const { return SearchText; }

    /** Clear the search filter (show all) */
    UFUNCTION(BlueprintCallable, Category = "Search")
    void ClearSearchFilter();

    // ============================================
    // Expand/Collapse Functions (from Slate version)
    // ============================================

    /** Collapse all items in the tree */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void CollapseAll();

    /** Toggle expand/collapse all */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    void ToggleExpandCollapseAll();

    /** Check if all items are expanded */
    UFUNCTION(BlueprintCallable, Category = "FileTreeBase")
    bool AreAllExpanded() const { return bAllExpanded; }

    /** Handle workspace item clicked event - receives the clicked item (public for child item binding) */
    UFUNCTION()
    void HandleWorkspaceItemClicked(UWorkspaceItemWidget* ClickedItem);

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativePreConstruct() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

    // ============================================
    // Event Handlers for Custom Events (from JSON delegates)
    // ============================================

    /** Handle workspace item drag cancelled event */
    UFUNCTION()
    void HandleWorkspaceItemDragCancelled(UWorkspaceItemWidget* WidgetRef, const FTTcDtdlInterfaceType& STDBModelData);

    /** Handle model edit event */
    UFUNCTION()
    void HandleOnModelEdit(const FString& InConnectionName, UWorkspaceItemWidget* WorkspaceItemRef, const FTTcDtdlInterfaceType& STDBModelRef);

    /** Handle item clicked event */
    UFUNCTION()
    void HandleItemClicked(const FString& InConnectionName, const FString& InDtmi, UWorkspaceItemWidget* ParentRef, const FTTcDtdlInterfaceType& STDBModelRef);

    /** Handle add new model event */
    UFUNCTION()
    void HandleAddNewModel(const FTTcDtdlInterfaceType& STDBModelRef, const FString& InConnectionName);

    /** Handle delete model event */
    UFUNCTION()
    void HandleOnDeleteModel(UWorkspaceItemWidget* WorkspaceItem, const FTTcDtdlInterfaceType& STDBModelRef);

private:
    void BuildWidgetTree();

    /** Build the hierarchy view from Spacetime models */
    void BuildHierarchyView();

    /** Save current expand states before rebuilding */
    void SaveExpandStates();

    /** Restore expand states after rebuilding */
    void RestoreExpandStates();

    // ============================================
    // Auto-Refresh Callbacks (from Slate version)
    // ============================================

    UFUNCTION()
    void HandleModelAdded(const FTTcDtdlInterfaceType& NewModel);

    UFUNCTION()
    void HandleModelUpdated(const FTTcDtdlInterfaceType& OldModel, const FTTcDtdlInterfaceType& NewModel);

    UFUNCTION()
    void HandleModelDeleted(const FTTcDtdlInterfaceType& DeletedModel);

    /** Internal helper to calculate change count recursively */
    int32 CalculateChangeCountInternal(const FString& ParentDtmi, const TMap<FString, TArray<FTTcDtdlInterfaceType>>& ParentToChildren) const;

    /** Recursively add children to a parent workspace item */
    void AddChildrenRecursive(UWorkspaceItemWidget* ParentItem, const FString& ParentDtmi,
        const TMap<FString, TArray<FTTcDtdlInterfaceType>>& ParentToChildren, TSet<FString>& ProcessedDtmis);

    /** Create a single workspace item from a Spacetime model */
    UWorkspaceItemWidget* CreateModelWorkspaceItem(const FTTcDtdlInterfaceType& Model, bool bIsParent);

    // Button click handlers
    UFUNCTION()
    void HandleAddButtonClicked();

    // Search text handler
    UFUNCTION()
    void HandleSearchTextChanged(const FText& InText);

    // Widget references (names match blueprint widget tree exactly)
    UPROPERTY()
    TObjectPtr<UBorder> OuterBorder;

    UPROPERTY()
    TObjectPtr<UBorder> InnerBorder;

    UPROPERTY()
    TObjectPtr<UVerticalBox> VerticalBox_0;

    UPROPERTY()
    TObjectPtr<UHorizontalBox> HorizontalBox_0;

    UPROPERTY()
    TObjectPtr<UListToolsPanelWidget> ListToolsPanelFileTree;

    UPROPERTY()
    TObjectPtr<UModelListButtonsWidget> ModelListButtonsWidget;

    UPROPERTY()
    TObjectPtr<USizeBox> SizeBox_0;

    UPROPERTY()
    TObjectPtr<UScrollBox> ScrollBox_0;

    UPROPERTY()
    TObjectPtr<UVerticalBox> ContentBox;

    bool bWidgetTreeBuilt = false;
};
