// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "ModuleBindings/Types/TTcDtdlInterfaceType.g.h"

/** Change status for workspace items */
enum class EWorkspaceItemChangeStatus : uint8
{
	None,		// No changes
	Added,		// New item (+)
	Modified	// Modified item (*)
};

class SWidgetSwitcher;
class SButton;
class SImage;
class STextBlock;
class SVerticalBox;
class SBorder;

// Delegates with parameters matching Blueprint event dispatchers
DECLARE_DELEGATE_ThreeParams(FOnWorkspaceItemClicked, const FString& /*ConnectionName*/, const FString& /*Dtmi*/, const FTTcDtdlInterfaceType& /*ModelRef*/);
DECLARE_DELEGATE_TwoParams(FOnWorkspaceItemEditClicked, const FString& /*ConnectionName*/, const FTTcDtdlInterfaceType& /*ModelRef*/);
DECLARE_DELEGATE_OneParam(FOnWorkspaceItemRemoveClicked, const FTTcDtdlInterfaceType& /*ModelRef*/);
DECLARE_DELEGATE_TwoParams(FOnWorkspaceItemSelected, const FString& /*Dtmi*/, const FTTcDtdlInterfaceType& /*ModelRef*/);
DECLARE_DELEGATE_ThreeParams(FOnWorkspaceItemDragStarted, const FString& /*ConnectionName*/, const FString& /*Dtmi*/, const FTTcDtdlInterfaceType& /*ModelRef*/);
DECLARE_DELEGATE_TwoParams(FOnWorkspaceItemCreateTwinClicked, const FString& /*ConnectionName*/, const FTTcDtdlInterfaceType& /*ModelRef*/);

// Legacy delegates (kept for compatibility)
DECLARE_DELEGATE(FOnWorkspaceItemDirectoryClicked);
DECLARE_DELEGATE(FOnWorkspaceItemEditParentClicked);
DECLARE_DELEGATE(FOnWorkspaceItemExpandCollapseClicked);
DECLARE_DELEGATE(FOnWorkspaceItemFileClicked);
DECLARE_DELEGATE(FOnWorkspaceItemWarningClicked);
DECLARE_DELEGATE(FOnWorkspaceItemLockedClicked);
DECLARE_DELEGATE(FOnWorkspaceItemSaveClicked);
DECLARE_DELEGATE(FOnWorkspaceItemRevertClicked);
DECLARE_DELEGATE(FOnWorkspaceItemDeleteClicked);
DECLARE_DELEGATE(FOnWorkspaceItemEditClickedLegacy);

/**
 * Workspace item widget - directory or file item with action buttons
 * Converted from WBP_WorkspaceItem
 *
 * Features:
 * - Directory/file mode switching
 * - Selection state with background color change
 * - Search interface (IsSearchTermFound)
 * - Model data storage (Dtmi, ConnectionName, ModelRef)
 */
class TURBOTWIN_API SWorkspaceItemWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SWorkspaceItemWidget)
		: _ItemName(FText::FromString(TEXT("Item")))
		, _IsDirectory(true)
		, _IsExpanded(true)
		, _IsSelected(false)
		, _ShowWarning(false)
		, _ShowLocked(false)
		, _ShowSave(false)
		, _ShowRevert(false)
		, _ShowEdit(false)
		, _ShowDelete(false)
		, _AlwaysHideButtons(false)
	{}
		SLATE_ARGUMENT(FText, ItemName)
		SLATE_ARGUMENT(bool, IsDirectory)
		SLATE_ARGUMENT(bool, IsExpanded)
		SLATE_ARGUMENT(bool, IsSelected)
		SLATE_ARGUMENT(bool, ShowWarning)
		SLATE_ARGUMENT(bool, ShowLocked)
		SLATE_ARGUMENT(bool, ShowSave)
		SLATE_ARGUMENT(bool, ShowRevert)
		SLATE_ARGUMENT(bool, ShowEdit)
		SLATE_ARGUMENT(bool, ShowDelete)
		SLATE_ARGUMENT(bool, AlwaysHideButtons)
		SLATE_ARGUMENT(EWorkspaceItemChangeStatus, ChangeStatus)
		SLATE_ARGUMENT(FString, ConnectionName)
		SLATE_ARGUMENT(FString, Dtmi)
		// New parameterized delegates
		SLATE_EVENT(FOnWorkspaceItemClicked, OnItemClicked)
		SLATE_EVENT(FOnWorkspaceItemEditClicked, OnItemEditClicked)
		SLATE_EVENT(FOnWorkspaceItemRemoveClicked, OnItemRemoveClicked)
		SLATE_EVENT(FOnWorkspaceItemSelected, OnItemSelected)
		SLATE_EVENT(FOnWorkspaceItemDragStarted, OnDragStarted)
		SLATE_EVENT(FOnWorkspaceItemCreateTwinClicked, OnCreateTwinClicked)
		// Legacy delegates
		SLATE_EVENT(FOnWorkspaceItemDirectoryClicked, OnDirectoryClicked)
		SLATE_EVENT(FOnWorkspaceItemEditParentClicked, OnEditParentClicked)
		SLATE_EVENT(FOnWorkspaceItemExpandCollapseClicked, OnExpandCollapseClicked)
		SLATE_EVENT(FOnWorkspaceItemFileClicked, OnFileClicked)
		SLATE_EVENT(FOnWorkspaceItemWarningClicked, OnWarningClicked)
		SLATE_EVENT(FOnWorkspaceItemLockedClicked, OnLockedClicked)
		SLATE_EVENT(FOnWorkspaceItemSaveClicked, OnSaveClicked)
		SLATE_EVENT(FOnWorkspaceItemRevertClicked, OnRevertClicked)
		SLATE_EVENT(FOnWorkspaceItemDeleteClicked, OnDeleteClicked)
		SLATE_EVENT(FOnWorkspaceItemEditClickedLegacy, OnEditClicked)
	SLATE_END_ARGS()

	/** Constructs this widget with InArgs */
	void Construct(const FArguments& InArgs);

	/** Set item name */
	void SetItemName(const FText& InName);

	/** Switch to directory mode */
	void SetIsDirectory(bool bIsDirectory);

	/** Set expanded state (directory mode only) */
	void SetExpanded(bool bExpanded);

	/** Check if expanded */
	bool IsExpanded() const;

	/** Show/hide warning button */
	void SetWarningVisible(bool bVisible);

	/** Show/hide locked button */
	void SetLockedVisible(bool bVisible);

	/** Show/hide save button */
	void SetSaveVisible(bool bVisible);

	/** Show/hide revert button */
	void SetRevertVisible(bool bVisible);

	/** Show/hide edit button */
	void SetEditVisible(bool bVisible);

	/** Show/hide delete button */
	void SetDeleteVisible(bool bVisible);

	/** Set directory color */
	void SetDirectoryColor(FLinearColor InColor);

	/** Clear content items */
	void ClearContent();

	/** Add content item (directory mode) */
	void AddContentItem(TSharedRef<SWidget> InWidget);

	/** Get content box */
	TSharedPtr<SVerticalBox> GetContentBox() const { return _ContentBox; }

	/** Set selection state (updates background color) */
	void SetSelected(bool bSelected);

	/** Get selection state */
	bool IsSelected() const { return _bIsSelected; }

	/** Set model data reference */
	void SetModelRef(const FTTcDtdlInterfaceType& InModelRef);

	/** Get model data reference */
	const FTTcDtdlInterfaceType& GetModelRef() const { return _ModelRef; }

	/** Set connection name */
	void SetConnectionName(const FString& InConnectionName) { _ConnectionName = InConnectionName; }

	/** Get connection name */
	const FString& GetConnectionName() const { return _ConnectionName; }

	/** Set Dtmi */
	void SetDtmi(const FString& InDtmi) { _Dtmi = InDtmi; }

	/** Get Dtmi */
	const FString& GetDtmi() const { return _Dtmi; }

	/** Search interface - check if search term is found in this item or children */
	bool IsSearchTermFound(const FString& SearchTerm) const;

	/** Apply search filter - show/hide based on search term */
	void ApplySearchFilter(const FString& SearchTerm);

	/** Get child items */
	TArray<TSharedPtr<SWorkspaceItemWidget>> GetChildItems() const;

	/** Set change count (displayed as "(N)" when collapsed and N > 0) */
	void SetChangeCount(int32 InCount);

	/** Get change count */
	int32 GetChangeCount() const { return _ChangeCount; }

	/** Mark this item as changed (increments parent's change count when collapsed) */
	void MarkAsChanged(bool bChanged);

	/** Check if this item is marked as changed */
	bool IsMarkedAsChanged() const { return _bIsChanged; }

	/** Set change status (None, Added, Modified) - displays + / * indicator */
	void SetChangeStatus(EWorkspaceItemChangeStatus InStatus);

	/** Get change status */
	EWorkspaceItemChangeStatus GetChangeStatus() const { return _ChangeStatus; }

	/** Get display name for context menu */
	FString GetDisplayName() const;

	//~ Begin SWidget Interface
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	//~ End SWidget Interface

	/** Show context menu for model items */
	void ShowModelContextMenu(const FVector2D& Position);

private:
	FReply HandleDirectoryClicked();
	FReply HandleEditParentClicked();
	FReply HandleExpandCollapseClicked();
	FReply HandleFileClicked();
	FReply HandleWarningClicked();
	FReply HandleLockedClicked();
	FReply HandleSaveClicked();
	FReply HandleRevertClicked();
	FReply HandleEditClicked();
	FReply HandleDeleteClicked();

	// Drag handle support - allows dragging file items to viewport
	virtual FReply OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

	/** Check if this item is in file mode (not directory mode) */
	bool IsFileMode() const;

	TSharedPtr<SWidgetSwitcher> _ModeSwitcher;
	TSharedPtr<STextBlock> _DirectoryText;
	TSharedPtr<STextBlock> _FileText;
	TSharedPtr<SImage> _ExpandCollapseIcon;
	TSharedPtr<SButton> _ExpandCollapseButton;
	TSharedPtr<SButton> _DirWarningButton;
	TSharedPtr<SButton> _FileWarningButton;
	TSharedPtr<SButton> _LockedButton;
	TSharedPtr<SButton> _SaveButton;
	TSharedPtr<SButton> _RevertButton;
	TSharedPtr<SButton> _EditButton;
	TSharedPtr<SButton> _DeleteButton;
	TSharedPtr<SVerticalBox> _ContentBox;
	TSharedPtr<SBorder> _BackgroundBorder;

	// State
	bool _bIsExpanded = true;
	bool _bIsDragging = false;
	bool _bIsSelected = false;
	bool _bAlwaysHideButtons = false;
	bool _bIsChanged = false;
	int32 _ChangeCount = 0;
	TSharedPtr<STextBlock> _ChangeCountText;
	EWorkspaceItemChangeStatus _ChangeStatus = EWorkspaceItemChangeStatus::None;
	TSharedPtr<STextBlock> _ChangeStatusText;

	// Data storage (matches Blueprint variables)
	FString _ConnectionName;
	FString _Dtmi;
	FTTcDtdlInterfaceType _ModelRef;

	// Style colors (matches Blueprint style variables)
	FLinearColor _DefaultBackgroundColor;
	FLinearColor _SelectBackgroundColor;

	// New parameterized delegates
	FOnWorkspaceItemClicked _OnItemClicked;
	FOnWorkspaceItemEditClicked _OnItemEditClicked;
	FOnWorkspaceItemRemoveClicked _OnItemRemoveClicked;
	FOnWorkspaceItemSelected _OnItemSelected;
	FOnWorkspaceItemDragStarted _OnDragStarted;
	FOnWorkspaceItemCreateTwinClicked _OnCreateTwinClicked;

	// Legacy delegates
	FOnWorkspaceItemDirectoryClicked _OnDirectoryClicked;
	FOnWorkspaceItemEditParentClicked _OnEditParentClicked;
	FOnWorkspaceItemExpandCollapseClicked _OnExpandCollapseClicked;
	FOnWorkspaceItemFileClicked _OnFileClicked;
	FOnWorkspaceItemWarningClicked _OnWarningClicked;
	FOnWorkspaceItemLockedClicked _OnLockedClicked;
	FOnWorkspaceItemSaveClicked _OnSaveClicked;
	FOnWorkspaceItemRevertClicked _OnRevertClicked;
	FOnWorkspaceItemDeleteClicked _OnDeleteClicked;
	FOnWorkspaceItemEditClickedLegacy _OnEditClicked;

	// Update background color based on selection state
	void UpdateBackgroundColor();
};
