// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Shared/Workspace/WBP_WorkspaceItem

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "StructsEnums/DTDLModel.h"
#include "DTDLStructsEnums.h"
#include "ModuleBindings/Types/TTcDtdlInterfaceType.g.h"
#include "UtilStructsEnums.h"
#include "Engine/Texture2D.h"
#include "WorkspaceItemWidget.generated.h"

// Forward declarations
class UOverlay;
class UHorizontalBox;
class UVerticalBox;
class UWidgetSwitcher;
class UBorder;
class UButton;
class UCheckBox;
class UImage;
class URichTextBlock;
class UTextBlock;
class USpacer;
class UFileTreeBaseWidget;  // Forward declare for circular dependency
class UScriptableModularBehaviorTool;

/** Delegate for item clicked - passes the clicked workspace item */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnItemClickedSignal, UWorkspaceItemWidget*, ClickedItem);

/** Delegate for edit clicked - ConnectionName, WorkspaceItemRef, STDBModelRef */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnEditClickedSignal, const FString&, ConnectionName, UWorkspaceItemWidget*, WorkspaceItemRef, const FTTcDtdlInterfaceType&, STDBModelRef);

/** Delegate for remove clicked - WorkspaceItem, STDBModelRef */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnWorkspaceRemoveClickedSignal, UWorkspaceItemWidget*, WorkspaceItem, const FTTcDtdlInterfaceType&, STDBModelRef);

/** Delegate for drag cancelled - WidgetRef, STDBModelData */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDragCancelledSignal, UWorkspaceItemWidget*, WidgetRef, const FTTcDtdlInterfaceType&, STDBModelData);

/** Delegate for item selected - Dtmi, WidgetRef, STDBModelRef */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnWorkspaceSelectedSignal, const FString&, Dtmi, UWorkspaceItemWidget*, WidgetRef, const FTTcDtdlInterfaceType&, STDBModelRef);

/**
 * Workspace item widget representing a single item in the file tree.
 * Can represent either a directory (folder) or a file (model).
 * Supports selection, editing, and drag/drop operations.
 *
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Shared/Workspace/WBP_WorkspaceItem
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UWorkspaceItemWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UWorkspaceItemWidget(const FObjectInitializer& ObjectInitializer);

	// ============================================
	// Delegates (from JSON delegates section)
	// ============================================

	/** Called when item is clicked */
	UPROPERTY(BlueprintAssignable, Category = "WorkspaceItem")
	FOnItemClickedSignal OnItemClicked;

	/** Called when edit is clicked */
	UPROPERTY(BlueprintAssignable, Category = "WorkspaceItem")
	FOnEditClickedSignal OnEditClicked;

	/** Called when remove is clicked */
	UPROPERTY(BlueprintAssignable, Category = "WorkspaceItem")
	FOnWorkspaceRemoveClickedSignal OnRemoveClicked;

	/** Called when drag is cancelled */
	UPROPERTY(BlueprintAssignable, Category = "WorkspaceItem")
	FOnDragCancelledSignal OnWorkspaceDragCancelled;

	/** Called when item is selected */
	UPROPERTY(BlueprintAssignable, Category = "WorkspaceItem")
	FOnWorkspaceSelectedSignal OnSelected;

	// ============================================
	// Member Variables (from JSON memberVariables)
	// Category: Data
	// ============================================

	/** Model reference data */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Data")
	FDTDLModel ModelRef;

	/** Property reference data */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Data")
	FDTDLProperty PropertyRef;

	/** Reference to parent file tree base widget */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Data", meta = (ExposeOnSpawn = "true"))
	TObjectPtr<UFileTreeBaseWidget> FileTreeBase;

	/** Spacetime model reference */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Data", meta = (ExposeOnSpawn = "true"))
	FTTcDtdlInterfaceType STDBModelRef;

	/** Connection name */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default", meta = (ExposeOnSpawn = "true"))
	FString ConnectionName;

	/** DTMI identifier */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Dtmi;

	/** Child widgets list */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Data")
	TArray<TObjectPtr<UWorkspaceItemWidget>> WidgetList;

	// ============================================
	// Member Variables - Category: Behaviour
	// ============================================

	/** Whether this item is selected */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Behaviour", meta = (ExposeOnSpawn = "true"))
	bool IsSelected = false;

	/** Whether this item is collapsed */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Behaviour", meta = (ExposeOnSpawn = "true"))
	bool IsCollapsed = false;

	/** Whether the search term is found in this item */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Behaviour")
	bool IsSearchTermFound = false;

	/** Whether in editor mode */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Behaviour", meta = (ExposeOnSpawn = "true"))
	bool IsEditorMode = false;

	/** Whether edit button is visible */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Behaviour", meta = (ExposeOnSpawn = "true"))
	bool bEditButtonVisible = false;

	/** Whether to always hide buttons */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default", meta = (ExposeOnSpawn = "true"))
	bool AlwaysHideButtons = false;

	/** Whether this item is a parent/folder (shows directory mode) vs leaf/file (shows file mode) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Behaviour", meta = (ExposeOnSpawn = "true"))
	bool bIsParentItem = false;

	// ============================================
	// Member Variables - Category: Style
	// ============================================

	/** Default background color */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor DefaultBackroundColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);

	/** Selected background color */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor SelectBackroundColor = FLinearColor(0.967060f, 1.0f, 0.989879f, 1.0f);

	// ============================================
	// Member Variables - Change Tracking
	// ============================================

	/** Current change state (None, Added, Modified) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChangeTracking")
	EFileTreeChange CurrentChangeState = EFileTreeChange::None;

	/** Change count for directory items (number of changed children) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChangeTracking")
	int32 ChangeCount = 0;

	// ============================================
	// Member Variables - Other
	// ============================================

	/** Twin spawner tool reference */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TObjectPtr<UScriptableModularBehaviorTool> TwinSpawner;

	// ============================================
	// Functions (from JSON functions section)
	// ============================================

	/** Add content widget to this item */
	UFUNCTION(BlueprintCallable, Category = "WorkspaceItem")
	void AddContent(UWidget* Content, int32 Index);

	/** Initialize the workspace item */
	UFUNCTION(BlueprintCallable, Category = "WorkspaceItem")
	void InitWorkspaceItem();

	/** Update row visual appearance */
	UFUNCTION(BlueprintCallable, Category = "WorkspaceItem")
	void UpdateRowVisual();

	/** Set workspace item selected state */
	UFUNCTION(BlueprintCallable, Category = "WorkspaceItem")
	void SetWorkspaceItemSelected(bool bInSelected);

	/** Set change indicator state (legacy - use SetChangeStatus instead) */
	UFUNCTION(BlueprintCallable, Category = "WorkspaceItem")
	void SetChange(bool bHasChange);

	/** Set the change status and update visual indicators (+ / *) */
	UFUNCTION(BlueprintCallable, Category = "WorkspaceItem|ChangeTracking")
	void SetChangeStatus(EFileTreeChange InStatus);

	/** Set the change count badge for directory items */
	UFUNCTION(BlueprintCallable, Category = "WorkspaceItem|ChangeTracking")
	void SetChangeCount(int32 InCount);

	/** Set visibility on warning indicators */
	UFUNCTION(BlueprintCallable, Category = "WorkspaceItem")
	void SetVisiblilityOnWarning(bool bVisible);

	/** Remove this item from parent */
	UFUNCTION(BlueprintCallable, Category = "WorkspaceItem")
	void RemoveSelf();

	/** Check if this item is a file (not a directory) */
	UFUNCTION(BlueprintCallable, Category = "WorkspaceItem")
	bool GetIsFile() const;

	/** Recursively check if search text is found in any child */
	UFUNCTION(BlueprintCallable, Category = "WorkspaceItem")
	bool GetIsSearchTextFoundInChildRecursive() const;

	/** Lock item if it's a TurboTwin model */
	UFUNCTION(BlueprintCallable, Category = "WorkspaceItem")
	void LockIfTwinTurboModel();

	/** Set editor mode */
	UFUNCTION(BlueprintCallable, Category = "WorkspaceItem")
	void SetEditorMode(bool bInEditorMode);

	/** Process editor mode caption text */
	UFUNCTION(BlueprintCallable, Category = "WorkspaceItem")
	void ProcessEditorModeCaption();

	/** Process editor mode button icon */
	UFUNCTION(BlueprintCallable, Category = "WorkspaceItem")
	void ProcessEditorModeButtonIcon();

	/** Get the caption text for this item */
	UFUNCTION(BlueprintCallable, Category = "WorkspaceItem")
	FString GetCaption() const;

	/** Expand this item - fetch and display child models from Spacetime */
	UFUNCTION(BlueprintCallable, Category = "WorkspaceItem")
	void Expand();

protected:
virtual TSharedRef<SWidget> RebuildWidget() override;
virtual void NativePreConstruct() override;
virtual void NativeConstruct() override;
virtual void NativeDestruct() override;
virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// Drag and drop overrides
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnDragDetected(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent, UDragDropOperation*& OutOperation) override;

	// Hover overrides for showing/hiding edit buttons
	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

	// ============================================
	// Event Handlers for Custom Events (from JSON delegates)
	// ============================================

	/** Handle delete ok clicked */
	UFUNCTION()
	void HandleDeleteOkClicked(UWidget* CallingWidget, UObject* CallingObject);

	/** Handle delete cancel clicked */
	UFUNCTION()
	void HandleDeleteCancelClicked();

	/** Handle file checkbox state changed */
	UFUNCTION()
	void HandleFileCheckBoxChanged(bool bIsChecked);

	/** Handle model selected */
	UFUNCTION()
	void HandleOnModelSelected(const FString& InDtmi, UWorkspaceItemWidget* WidgetRef, const FTTcDtdlInterfaceType& InSTDBModelRef);

	/** Handle drag cancelled */
	UFUNCTION()
	void HandleDragCancelled(UWorkspaceItemWidget* WidgetRef, const FTTcDtdlInterfaceType& InSTDBModelData);

	/** Handle drag drop released - starts TwinSpawnerTool when model is dropped in the world */
	UFUNCTION()
	void HandleDragDropReleased(const FTTcDtdlInterfaceType& InSTDBModelData);

	/** Handle edit clicked from child items - propagates event up */
	UFUNCTION()
	void HandleChildEditClicked(const FString& InConnectionName, UWorkspaceItemWidget* WorkspaceItemRef, const FTTcDtdlInterfaceType& InSTDBModelRef);

	/** Handle remove clicked from child items - propagates event up */
	UFUNCTION()
	void HandleChildRemoveClicked(UWorkspaceItemWidget* WorkspaceItem, const FTTcDtdlInterfaceType& InSTDBModelRef);

private:
	void BuildWidgetTree();
	void BuildDirectoryModeWidgets();
	void BuildFileModeWidgets();
	void CreateFileActionButtons();
	void ConfigureButtonStyle(UButton* Button);
	void ConfigureActionButtonStyle(UButton* Button);

	// Button click handlers
	UFUNCTION()
	void HandleDirectoryCheckBoxChanged(bool bIsChecked);

	UFUNCTION()
	void HandleExpandCollapseClicked();

	UFUNCTION()
	void HandleEditButtonClicked();

	UFUNCTION()
	void HandleEditParentButtonClicked();

	UFUNCTION()
	void HandleDeleteButtonClicked();

	// ============================================
	// Widget references (names match blueprint widget tree exactly)
	// ============================================

	// Root and main structure
	UPROPERTY()
	TObjectPtr<UOverlay> Overlay_0;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> HorizontalBox_3;

	UPROPERTY()
	TObjectPtr<UWidgetSwitcher> WidgetSwitcher;

	// Directory mode widgets
	UPROPERTY()
	TObjectPtr<UBorder> Directory;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> HorizontalBox_1;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_0;

	UPROPERTY()
	TObjectPtr<UBorder> DirColorBorder;

	UPROPERTY()
	TObjectPtr<UCheckBox> DirectoryCheckBox;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> DirectoryCheckBoxInternalHorizontalBox;

	UPROPERTY()
	TObjectPtr<UBorder> FolderIconWrapperBorder;

	UPROPERTY()
	TObjectPtr<UImage> FolderIcon;

	UPROPERTY()
	TObjectPtr<URichTextBlock> DirectoryRichText;

	UPROPERTY()
	TObjectPtr<UTextBlock> DirectoryText;

	UPROPERTY()
	TObjectPtr<UButton> EditParentButton;

	UPROPERTY()
	TObjectPtr<UImage> EditIcon;

	UPROPERTY()
	TObjectPtr<UButton> ExpandCollapseButton;

	UPROPERTY()
	TObjectPtr<UImage> ExpandCollapseIcon;

	UPROPERTY()
	TObjectPtr<UButton> WarningButton_1;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox;

	UPROPERTY()
	TObjectPtr<UImage> WarningIcon_1;

	// Directory child content area
	UPROPERTY()
	TObjectPtr<UHorizontalBox> HorizontalBox_4;

	UPROPERTY()
	TObjectPtr<USpacer> ChildPaddingSpacer;

	UPROPERTY()
	TObjectPtr<UImage> ChildPanelShadow;

	UPROPERTY()
	TObjectPtr<UVerticalBox> ContentBox;

	// File mode widgets
	UPROPERTY()
	TObjectPtr<UBorder> File;

	UPROPERTY()
	TObjectPtr<UBorder> Border_0;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_1;

	UPROPERTY()
	TObjectPtr<UCheckBox> FileSelectCheckBox;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> HorizontalBox_2;

	UPROPERTY()
	TObjectPtr<UImage> FileIcon;

	UPROPERTY()
	TObjectPtr<URichTextBlock> FileRichText;

	UPROPERTY()
	TObjectPtr<UButton> WarningButton;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_6;

	UPROPERTY()
	TObjectPtr<UImage> WarningIcon;

	UPROPERTY()
	TObjectPtr<USpacer> Spacer_131;

	UPROPERTY()
	TObjectPtr<UButton> LockedButton;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_7;

	UPROPERTY()
	TObjectPtr<UImage> LockedIcon;

	UPROPERTY()
	TObjectPtr<UButton> SaveButton;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_5;

	UPROPERTY()
	TObjectPtr<UImage> SaveIcon;

	UPROPERTY()
	TObjectPtr<UButton> RevertButton;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_4;

	UPROPERTY()
	TObjectPtr<UImage> RevertIcon;

	UPROPERTY()
	TObjectPtr<UButton> EditButton;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_3;

	UPROPERTY()
	TObjectPtr<UImage> EditParentIcon;

	UPROPERTY()
	TObjectPtr<UButton> DeleteButton;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_2;

	UPROPERTY()
	TObjectPtr<UImage> DeleteIcon;

	UPROPERTY()
	TObjectPtr<UImage> RightBottomAnchor;

	// Status indicators
	UPROPERTY()
	TObjectPtr<UHorizontalBox> HorizontalBox_5;

	UPROPERTY()
	TObjectPtr<UImage> StateIndicator;

	UPROPERTY()
	TObjectPtr<USpacer> Spacer_84;

	// Change tracking widgets
	UPROPERTY()
	TObjectPtr<UTextBlock> ChangeCountText;

	UPROPERTY()
	TObjectPtr<UTextBlock> ChangeIndicatorText;

	bool bWidgetTreeBuilt = false;
	bool bButtonsBound = false;
	bool bMouseInWidget = false;
	bool bCheckboxHovered = false;
	FString _Caption;

	// Asset references - MUST be UPROPERTY to prevent garbage collection and ensure cooking
	UPROPERTY()
	TObjectPtr<UDataTable> TextStyleSet;

	void UpdateHoverButtonVisibility(bool bShowButtons);
};
