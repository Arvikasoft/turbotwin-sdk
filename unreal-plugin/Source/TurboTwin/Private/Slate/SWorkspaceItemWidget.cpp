// Copyright 2026 Arvikasoft.

#include "Slate/SWorkspaceItemWidget.h"
#include "Slate/ModelDragDropOp.h"
#include "Slate/SSlateContextMenuWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/SharedStyleConstants.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Images/SImage.h"
#include "Framework/Application/SlateApplication.h"
#include "SlateOptMacros.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION
void SWorkspaceItemWidget::Construct(const FArguments& InArgs)
{
	_OnDirectoryClicked = InArgs._OnDirectoryClicked;
	_OnEditParentClicked = InArgs._OnEditParentClicked;
	_OnExpandCollapseClicked = InArgs._OnExpandCollapseClicked;
	_OnFileClicked = InArgs._OnFileClicked;
	_OnWarningClicked = InArgs._OnWarningClicked;
	_OnLockedClicked = InArgs._OnLockedClicked;
	_OnSaveClicked = InArgs._OnSaveClicked;
	_OnRevertClicked = InArgs._OnRevertClicked;
	_OnEditClicked = InArgs._OnEditClicked;
	_OnDeleteClicked = InArgs._OnDeleteClicked;
	_OnDragStarted = InArgs._OnDragStarted;
	_OnCreateTwinClicked = InArgs._OnCreateTwinClicked;
	_bIsExpanded = InArgs._IsExpanded;

	// Store model data for drag-drop operations
	_ConnectionName = InArgs._ConnectionName;
	_Dtmi = InArgs._Dtmi;

	EVisibility WarningVisibility = InArgs._ShowWarning ? EVisibility::Visible : EVisibility::Collapsed;
	EVisibility LockedVisibility = InArgs._ShowLocked ? EVisibility::Visible : EVisibility::Collapsed;
	EVisibility SaveVisibility = InArgs._ShowSave ? EVisibility::Visible : EVisibility::Collapsed;
	EVisibility RevertVisibility = InArgs._ShowRevert ? EVisibility::Visible : EVisibility::Collapsed;
	EVisibility EditVisibility = InArgs._ShowEdit ? EVisibility::Visible : EVisibility::Collapsed;
	EVisibility DeleteVisibility = InArgs._ShowDelete ? EVisibility::Visible : EVisibility::Collapsed;

	ChildSlot
	[
		SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)

		+ SOverlay::Slot()
		.VAlign(VAlign_Top)
		[
			SNew(SHorizontalBox)
			.Visibility(EVisibility::SelfHitTestInvisible)

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				SAssignNew(_ModeSwitcher, SWidgetSwitcher)
				.WidgetIndex(InArgs._IsDirectory ? 0 : 1)

				// Directory mode (index 0)
				+ SWidgetSwitcher::Slot()
				[
					SNew(SBorder)
					.BorderImage(&CustomSlateStyles::_WhiteBrush())
					.BorderBackgroundColor(FSharedStyleConstants::WorkspaceItem::DirectoryColorBorder)
					[
						SNew(SHorizontalBox)
						.Visibility(EVisibility::SelfHitTestInvisible)

						+ SHorizontalBox::Slot()
						.FillWidth(1.0f)
						[
							SNew(SVerticalBox)
							.Visibility(EVisibility::SelfHitTestInvisible)

							// Directory header
							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								SNew(SButton)
								.ButtonStyle(&CustomSlateStyles::_TransparentButtonStyle())
								.OnClicked(this, &SWorkspaceItemWidget::HandleDirectoryClicked)
								[
									SNew(SHorizontalBox)
									.Visibility(EVisibility::SelfHitTestInvisible)

									// Folder icon with border (matches UMG: 10.0f padding, 20x20 icon)
									+ SHorizontalBox::Slot()
									.AutoWidth()
									[
										SNew(SBorder)
										.BorderImage(&CustomSlateStyles::_WhiteBrush())
										.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.1f))
										.Padding(FMargin(10.0f))
										[
											SNew(SImage)
											.Image(&CustomSlateStyles::_FolderBrush())
											.DesiredSizeOverride(FVector2D(20.0f, 20.0f))
										]
									]

									// Directory name (matches UMG: 10.0f padding)
									+ SHorizontalBox::Slot()
									.FillWidth(1.0f)
									.VAlign(VAlign_Center)
									.HAlign(HAlign_Fill)
									.Padding(FMargin(10.0f))
									[
										SAssignNew(_DirectoryText, STextBlock)
										.Text(InArgs._ItemName)
										.Font(CustomSlateStyles::_LabelFont9())
										.ColorAndOpacity(FSlateColor(FLinearColor::White))
										.Justification(ETextJustify::Left)
									]

									// Edit parent button (matches UMG: 5.0f left padding, 8x8 icon)
									+ SHorizontalBox::Slot()
									.AutoWidth()
									.HAlign(HAlign_Right)
									.VAlign(VAlign_Fill)
									.Padding(FMargin(5.0f, 0.0f, 0.0f, 0.0f))
									[
										SNew(SButton)
										.ButtonStyle(&CustomSlateStyles::_TransparentButtonStyle())
										.ToolTipText(FText::FromString(TEXT("Edit")))
										.OnClicked(this, &SWorkspaceItemWidget::HandleEditParentClicked)
										[
											SNew(SImage)
											.Image(&CustomSlateStyles::_PencilBrush())
											.DesiredSizeOverride(FVector2D(8.0f, 8.0f))
											.ColorAndOpacity(FSharedStyleConstants::Icon::Default)
										]
									]

									// Change count text (shown when collapsed and has changes)
									+ SHorizontalBox::Slot()
									.AutoWidth()
									.HAlign(HAlign_Right)
									.VAlign(VAlign_Center)
									.Padding(FMargin(2.0f, 0.0f, 0.0f, 0.0f))
									[
										SAssignNew(_ChangeCountText, STextBlock)
										.Text(FText::FromString(TEXT("")))
										.Font(CustomSlateStyles::_LabelFont8())
										.ColorAndOpacity(FSlateColor(FSharedStyleConstants::ChangeStatus::Modified))
										.Visibility(EVisibility::Collapsed)
									]

									// Expand/collapse button (matches UMG: 5.0f left padding, 8x8 icon)
									+ SHorizontalBox::Slot()
									.AutoWidth()
									.HAlign(HAlign_Right)
									.VAlign(VAlign_Fill)
									.Padding(FMargin(5.0f, 0.0f, 0.0f, 0.0f))
									[
										SAssignNew(_ExpandCollapseButton, SButton)
										.ButtonStyle(&CustomSlateStyles::_TransparentButtonStyle())
										.ToolTipText(FText::FromString(InArgs._IsExpanded ? TEXT("Collapse") : TEXT("Expand")))
										.OnClicked(this, &SWorkspaceItemWidget::HandleExpandCollapseClicked)
										[
											SAssignNew(_ExpandCollapseIcon, SImage)
											.Image(InArgs._IsExpanded ? &CustomSlateStyles::_CollapseBrush() : &CustomSlateStyles::_ExpandBrush())
											.DesiredSizeOverride(FVector2D(8.0f, 8.0f))
											.ColorAndOpacity(FSharedStyleConstants::Icon::Default)
										]
									]

									// Warning button (matches UMG: 16x16 icon)
									+ SHorizontalBox::Slot()
									.AutoWidth()
									.HAlign(HAlign_Right)
									.VAlign(VAlign_Fill)
									[
										SAssignNew(_DirWarningButton, SButton)
										.ButtonStyle(&CustomSlateStyles::_TransparentButtonStyle())
										.ToolTipText(FText::FromString(TEXT("Warning: Base model does not have necessary component")))
										.Visibility(WarningVisibility)
										.OnClicked(this, &SWorkspaceItemWidget::HandleWarningClicked)
										[
											SNew(SImage)
											.Image(&CustomSlateStyles::_WarningBrush())
											.DesiredSizeOverride(FVector2D(16.0f, 16.0f))
										]
									]
								]
							]

							// Content area (matches UMG layout)
							+ SVerticalBox::Slot()
							.AutoHeight()
							.HAlign(HAlign_Fill)
							[
								SNew(SHorizontalBox)
								.Visibility(EVisibility::SelfHitTestInvisible)

								// Child padding spacer (matches UMG: 20.0f width)
								+ SHorizontalBox::Slot()
								.AutoWidth()
								[
									SNew(SSpacer)
									.Size(FVector2D(20.0f, 0.0f))
								]

								// Child panel shadow (matches UMG: 2.0f x 32.0f)
								+ SHorizontalBox::Slot()
								.AutoWidth()
								[
									SNew(SImage)
									.Image(&CustomSlateStyles::_WhiteBrush())
									.ColorAndOpacity(FSharedStyleConstants::WorkspaceItem::ChildPanelShadow)
									.DesiredSizeOverride(FVector2D(2.0f, 32.0f))
								]

								// Content box (matches UMG: Fill, HAlign_Fill, VAlign_Fill)
								+ SHorizontalBox::Slot()
								.FillWidth(1.0f)
								.HAlign(HAlign_Fill)
								.VAlign(VAlign_Fill)
								[
									SAssignNew(_ContentBox, SVerticalBox)
									.Visibility(_bIsExpanded ? EVisibility::Visible : EVisibility::Collapsed)
								]
							]
						]
					]
				]

				// File mode (index 1) - matches UMG: Bottom padding=1
				+ SWidgetSwitcher::Slot()
				.Padding(FMargin(0.0f, 0.0f, 0.0f, 1.0f))
				[
					SNew(SBorder)
					.BorderImage(&CustomSlateStyles::_WhiteBrush())
					.BorderBackgroundColor(FSharedStyleConstants::WorkspaceItem::FileBackground)
					.HAlign(HAlign_Fill)
					.VAlign(VAlign_Fill)
					[
						SNew(SBorder)
						.BorderImage(&CustomSlateStyles::_WhiteBrush())
						.BorderBackgroundColor(FSharedStyleConstants::WorkspaceItem::FileBorderBackground)
						.HAlign(HAlign_Fill)
						.VAlign(VAlign_Fill)
						[
							SNew(SVerticalBox)
							.Visibility(EVisibility::SelfHitTestInvisible)

							+ SVerticalBox::Slot()
							.AutoHeight()
							.HAlign(HAlign_Fill)
							.VAlign(VAlign_Fill)
							[
								SNew(SButton)
								.ButtonStyle(&CustomSlateStyles::_TransparentButtonStyle())
								.OnClicked(this, &SWorkspaceItemWidget::HandleFileClicked)
								[
									SNew(SHorizontalBox)
									.Visibility(EVisibility::SelfHitTestInvisible)

									// File icon (matches UMG: 16x16, 10.0f padding)
									+ SHorizontalBox::Slot()
									.AutoWidth()
									.HAlign(HAlign_Left)
									.VAlign(VAlign_Center)
									.Padding(FMargin(10.0f))
									[
										SNew(SImage)
										.Image(&CustomSlateStyles::_FileBrush())
										.DesiredSizeOverride(FVector2D(16.0f, 16.0f))
									]

									// File name (matches UMG: Padding 5, 10, 10, 10)
									+ SHorizontalBox::Slot()
									.FillWidth(1.0f)
									.VAlign(VAlign_Center)
									.HAlign(HAlign_Fill)
									.Padding(FMargin(5.0f, 10.0f, 10.0f, 10.0f))
									[
										SAssignNew(_FileText, STextBlock)
										.Text(InArgs._ItemName)
										.Font(CustomSlateStyles::_LabelFont9())
										.ColorAndOpacity(FSlateColor(FLinearColor::White))
										.Justification(ETextJustify::Left)
									]

									// Change status indicator (+/*)
									+ SHorizontalBox::Slot()
									.AutoWidth()
									.VAlign(VAlign_Center)
									.Padding(FMargin(2.0f, 2.0f))
									[
										SAssignNew(_ChangeStatusText, STextBlock)
										.Text(FText::GetEmpty())
										.Font(CustomSlateStyles::_LabelFont9())
										.ColorAndOpacity(FSlateColor(FSharedStyleConstants::ChangeStatus::Added))
										.Visibility(EVisibility::Collapsed)
									]

									// Warning button (matches UMG: 16x16)
									+ SHorizontalBox::Slot()
									.AutoWidth()
									.HAlign(HAlign_Right)
									.VAlign(VAlign_Fill)
									[
										SAssignNew(_FileWarningButton, SButton)
										.ButtonStyle(&CustomSlateStyles::_TransparentButtonStyle())
										.ToolTipText(FText::FromString(TEXT("Warning")))
										.Visibility(WarningVisibility)
										.OnClicked(this, &SWorkspaceItemWidget::HandleWarningClicked)
										[
											SNew(SImage)
											.Image(&CustomSlateStyles::_WarningBrush())
											.DesiredSizeOverride(FVector2D(16.0f, 16.0f))
										]
									]

									// Spacer (matches UMG: 5.0f width)
									+ SHorizontalBox::Slot()
									.AutoWidth()
									[
										SNew(SSpacer)
										.Size(FVector2D(5.0f, 0.0f))
									]

									// Locked button (matches UMG: 16x16)
									+ SHorizontalBox::Slot()
									.AutoWidth()
									.HAlign(HAlign_Right)
									.VAlign(VAlign_Fill)
									[
										SAssignNew(_LockedButton, SButton)
										.ButtonStyle(&CustomSlateStyles::_TransparentButtonStyle())
										.ToolTipText(FText::FromString(TEXT("Base model used as a component")))
										.Visibility(LockedVisibility)
										.OnClicked(this, &SWorkspaceItemWidget::HandleLockedClicked)
										[
											SNew(SImage)
											.Image(&CustomSlateStyles::_LockBrush())
											.DesiredSizeOverride(FVector2D(16.0f, 16.0f))
										]
									]

									// Save button (matches UMG: 16x16)
									+ SHorizontalBox::Slot()
									.AutoWidth()
									[
										SAssignNew(_SaveButton, SButton)
										.ButtonStyle(&CustomSlateStyles::_TransparentButtonStyle())
										.ToolTipText(FText::FromString(TEXT("Save & Upload")))
										.Visibility(SaveVisibility)
										.OnClicked(this, &SWorkspaceItemWidget::HandleSaveClicked)
										[
											SNew(SImage)
											.Image(&CustomSlateStyles::_UploadBrush())
											.DesiredSizeOverride(FVector2D(16.0f, 16.0f))
										]
									]

									// Revert button (matches UMG: 16x16)
									+ SHorizontalBox::Slot()
									.AutoWidth()
									[
										SAssignNew(_RevertButton, SButton)
										.ButtonStyle(&CustomSlateStyles::_TransparentButtonStyle())
										.ToolTipText(FText::FromString(TEXT("Revert Changes")))
										.Visibility(RevertVisibility)
										.OnClicked(this, &SWorkspaceItemWidget::HandleRevertClicked)
										[
											SNew(SImage)
											.Image(&CustomSlateStyles::_UndoBrush())
											.DesiredSizeOverride(FVector2D(16.0f, 16.0f))
										]
									]

									// Edit button (matches UMG: 16x16 with 10,5,10,5 padding)
									+ SHorizontalBox::Slot()
									.AutoWidth()
									.HAlign(HAlign_Right)
									.VAlign(VAlign_Fill)
									[
										SAssignNew(_EditButton, SButton)
										.ButtonStyle(&CustomSlateStyles::_TransparentButtonStyle())
										.ToolTipText(FText::FromString(TEXT("Edit")))
										.Visibility(EditVisibility)
										.OnClicked(this, &SWorkspaceItemWidget::HandleEditClicked)
										.ContentPadding(FMargin(10.0f, 5.0f, 10.0f, 5.0f))
										[
											SNew(SImage)
											.Image(&CustomSlateStyles::_PencilBrush())
											.DesiredSizeOverride(FVector2D(16.0f, 16.0f))
										]
									]

									// Delete button (matches UMG: 16x16 with 10,5,10,5 padding)
									+ SHorizontalBox::Slot()
									.AutoWidth()
									.HAlign(HAlign_Right)
									.VAlign(VAlign_Fill)
									[
										SAssignNew(_DeleteButton, SButton)
										.ButtonStyle(&CustomSlateStyles::_TransparentButtonStyle())
										.ToolTipText(FText::FromString(TEXT("Delete")))
										.Visibility(DeleteVisibility)
										.OnClicked(this, &SWorkspaceItemWidget::HandleDeleteClicked)
										.ContentPadding(FMargin(10.0f, 5.0f, 10.0f, 5.0f))
										[
											SNew(SImage)
											.Image(&CustomSlateStyles::_BinBrush())
											.DesiredSizeOverride(FVector2D(16.0f, 16.0f))
											.ColorAndOpacity(CustomSlateStyles::_Red)
										]
									]
								]
							]
						]
					]
				]
			]
		]
	];

	// Initialize change status if provided
	if (InArgs._ChangeStatus != EWorkspaceItemChangeStatus::None)
	{
		SetChangeStatus(InArgs._ChangeStatus);
	}
}
END_SLATE_FUNCTION_BUILD_OPTIMIZATION

void SWorkspaceItemWidget::SetItemName(const FText& InName)
{
	if (_DirectoryText.IsValid())
	{
		_DirectoryText->SetText(InName);
	}
	if (_FileText.IsValid())
	{
		_FileText->SetText(InName);
	}
}

void SWorkspaceItemWidget::SetIsDirectory(bool bIsDirectory)
{
	if (_ModeSwitcher.IsValid())
	{
		_ModeSwitcher->SetActiveWidgetIndex(bIsDirectory ? 0 : 1);
	}
}

void SWorkspaceItemWidget::SetExpanded(bool bExpanded)
{
	_bIsExpanded = bExpanded;
	if (_ContentBox.IsValid())
	{
		_ContentBox->SetVisibility(bExpanded ? EVisibility::Visible : EVisibility::Collapsed);
	}
	if (_ExpandCollapseIcon.IsValid())
	{
		_ExpandCollapseIcon->SetImage(bExpanded ? &CustomSlateStyles::_CollapseBrush() : &CustomSlateStyles::_ExpandBrush());
	}
	if (_ExpandCollapseButton.IsValid())
	{
		_ExpandCollapseButton->SetToolTipText(FText::FromString(bExpanded ? TEXT("Collapse") : TEXT("Expand")));
	}
	// Update change count visibility: show when collapsed and has changes
	if (_ChangeCountText.IsValid())
	{
		bool bShowChangeCount = !bExpanded && _ChangeCount > 0;
		_ChangeCountText->SetVisibility(bShowChangeCount ? EVisibility::Visible : EVisibility::Collapsed);
	}
}

bool SWorkspaceItemWidget::IsExpanded() const
{
	return _bIsExpanded;
}

void SWorkspaceItemWidget::SetWarningVisible(bool bVisible)
{
	EVisibility NewVisibility = bVisible ? EVisibility::Visible : EVisibility::Collapsed;
	if (_DirWarningButton.IsValid())
	{
		_DirWarningButton->SetVisibility(NewVisibility);
	}
	if (_FileWarningButton.IsValid())
	{
		_FileWarningButton->SetVisibility(NewVisibility);
	}
}

void SWorkspaceItemWidget::SetLockedVisible(bool bVisible)
{
	if (_LockedButton.IsValid())
	{
		_LockedButton->SetVisibility(bVisible ? EVisibility::Visible : EVisibility::Collapsed);
	}
}

void SWorkspaceItemWidget::SetSaveVisible(bool bVisible)
{
	if (_SaveButton.IsValid())
	{
		_SaveButton->SetVisibility(bVisible ? EVisibility::Visible : EVisibility::Collapsed);
	}
}

void SWorkspaceItemWidget::SetRevertVisible(bool bVisible)
{
	if (_RevertButton.IsValid())
	{
		_RevertButton->SetVisibility(bVisible ? EVisibility::Visible : EVisibility::Collapsed);
	}
}

void SWorkspaceItemWidget::SetEditVisible(bool bVisible)
{
	if (_EditButton.IsValid())
	{
		_EditButton->SetVisibility(bVisible ? EVisibility::Visible : EVisibility::Collapsed);
	}
}

void SWorkspaceItemWidget::SetDeleteVisible(bool bVisible)
{
	if (_DeleteButton.IsValid())
	{
		_DeleteButton->SetVisibility(bVisible ? EVisibility::Visible : EVisibility::Collapsed);
	}
}

void SWorkspaceItemWidget::SetModelRef(const FTTcDtdlInterfaceType& InModelRef)
{
	_ModelRef = InModelRef;
}

void SWorkspaceItemWidget::SetDirectoryColor(FLinearColor InColor)
{
	// Could be used to set the directory color border
}

void SWorkspaceItemWidget::ClearContent()
{
	if (_ContentBox.IsValid())
	{
		_ContentBox->ClearChildren();
	}
}

void SWorkspaceItemWidget::AddContentItem(TSharedRef<SWidget> InWidget)
{
	if (_ContentBox.IsValid())
	{
		_ContentBox->AddSlot()
		.AutoHeight()
		[
			InWidget
		];
	}
}

FReply SWorkspaceItemWidget::HandleDirectoryClicked()
{
	_OnDirectoryClicked.ExecuteIfBound();
	return FReply::Handled();
}

FReply SWorkspaceItemWidget::HandleEditParentClicked()
{
	_OnEditParentClicked.ExecuteIfBound();
	return FReply::Handled();
}

FReply SWorkspaceItemWidget::HandleExpandCollapseClicked()
{
	SetExpanded(!_bIsExpanded);
	_OnExpandCollapseClicked.ExecuteIfBound();
	return FReply::Handled();
}

FReply SWorkspaceItemWidget::HandleFileClicked()
{
	_OnFileClicked.ExecuteIfBound();
	return FReply::Handled();
}

FReply SWorkspaceItemWidget::HandleWarningClicked()
{
	_OnWarningClicked.ExecuteIfBound();
	return FReply::Handled();
}

FReply SWorkspaceItemWidget::HandleLockedClicked()
{
	_OnLockedClicked.ExecuteIfBound();
	return FReply::Handled();
}

FReply SWorkspaceItemWidget::HandleSaveClicked()
{
	_OnSaveClicked.ExecuteIfBound();
	return FReply::Handled();
}

FReply SWorkspaceItemWidget::HandleRevertClicked()
{
	_OnRevertClicked.ExecuteIfBound();
	return FReply::Handled();
}

FReply SWorkspaceItemWidget::HandleEditClicked()
{
	_OnEditClicked.ExecuteIfBound();
	return FReply::Handled();
}

FReply SWorkspaceItemWidget::HandleDeleteClicked()
{
	_OnDeleteClicked.ExecuteIfBound();
	return FReply::Handled();
}

void SWorkspaceItemWidget::SetChangeCount(int32 InCount)
{
	_ChangeCount = InCount;
	if (_ChangeCountText.IsValid())
	{
		if (InCount > 0)
		{
			_ChangeCountText->SetText(FText::FromString(FString::Printf(TEXT("(%d)"), InCount)));
			// Show only when collapsed
			_ChangeCountText->SetVisibility(!_bIsExpanded ? EVisibility::Visible : EVisibility::Collapsed);
		}
		else
		{
			_ChangeCountText->SetText(FText::FromString(TEXT("")));
			_ChangeCountText->SetVisibility(EVisibility::Collapsed);
		}
	}
}

void SWorkspaceItemWidget::MarkAsChanged(bool bChanged)
{
	_bIsChanged = bChanged;
}

void SWorkspaceItemWidget::SetChangeStatus(EWorkspaceItemChangeStatus InStatus)
{
	_ChangeStatus = InStatus;

	if (_ChangeStatusText.IsValid())
	{
		switch (InStatus)
		{
		case EWorkspaceItemChangeStatus::Added:
			_ChangeStatusText->SetText(FText::FromString(TEXT("+")));
			_ChangeStatusText->SetColorAndOpacity(FSlateColor(FSharedStyleConstants::ChangeStatus::Added));
			_ChangeStatusText->SetVisibility(EVisibility::Visible);
			break;
		case EWorkspaceItemChangeStatus::Modified:
			_ChangeStatusText->SetText(FText::FromString(TEXT("*")));
			_ChangeStatusText->SetColorAndOpacity(FSlateColor(FSharedStyleConstants::ChangeStatus::Modified));
			_ChangeStatusText->SetVisibility(EVisibility::Visible);
			break;
		case EWorkspaceItemChangeStatus::None:
		default:
			_ChangeStatusText->SetText(FText::GetEmpty());
			_ChangeStatusText->SetVisibility(EVisibility::Collapsed);
			break;
		}
	}
}

bool SWorkspaceItemWidget::IsSearchTermFound(const FString& SearchTerm) const
{
	if (SearchTerm.IsEmpty())
	{
		return true;
	}

	// Check if this item's name contains the search term
	FString ItemName;
	if (_DirectoryText.IsValid())
	{
		ItemName = _DirectoryText->GetText().ToString();
	}
	else if (_FileText.IsValid())
	{
		ItemName = _FileText->GetText().ToString();
	}

	if (ItemName.Contains(SearchTerm, ESearchCase::IgnoreCase))
	{
		return true;
	}

	// Check if DTMI contains the search term
	if (_Dtmi.Contains(SearchTerm, ESearchCase::IgnoreCase))
	{
		return true;
	}

	// Check children
	for (const TSharedPtr<SWorkspaceItemWidget>& Child : GetChildItems())
	{
		if (Child.IsValid() && Child->IsSearchTermFound(SearchTerm))
		{
			return true;
		}
	}

	return false;
}

void SWorkspaceItemWidget::ApplySearchFilter(const FString& SearchTerm)
{
	if (SearchTerm.IsEmpty())
	{
		// Show this item when search is cleared
		SetVisibility(EVisibility::Visible);

		// Also show all children
		for (const TSharedPtr<SWorkspaceItemWidget>& Child : GetChildItems())
		{
			if (Child.IsValid())
			{
				Child->ApplySearchFilter(SearchTerm);
			}
		}
		return;
	}

	// Check if this item or any of its children match
	bool bMatches = IsSearchTermFound(SearchTerm);

	if (bMatches)
	{
		SetVisibility(EVisibility::Visible);

		// If this is a directory and matches, expand it to show matching children
		if (_ContentBox.IsValid())
		{
			SetExpanded(true);
		}

		// Apply filter to children
		for (const TSharedPtr<SWorkspaceItemWidget>& Child : GetChildItems())
		{
			if (Child.IsValid())
			{
				Child->ApplySearchFilter(SearchTerm);
			}
		}
	}
	else
	{
		SetVisibility(EVisibility::Collapsed);
	}
}

TArray<TSharedPtr<SWorkspaceItemWidget>> SWorkspaceItemWidget::GetChildItems() const
{
	TArray<TSharedPtr<SWorkspaceItemWidget>> Children;

	if (_ContentBox.IsValid())
	{
		FChildren* SlotChildren = _ContentBox->GetChildren();
		for (int32 i = 0; i < SlotChildren->Num(); ++i)
		{
			TSharedRef<SWidget> ChildWidget = SlotChildren->GetChildAt(i);
			TSharedPtr<SWorkspaceItemWidget> WorkspaceChild = StaticCastSharedRef<SWorkspaceItemWidget>(ChildWidget);
			if (WorkspaceChild.IsValid())
			{
				Children.Add(WorkspaceChild);
			}
		}
	}

	return Children;
}

bool SWorkspaceItemWidget::IsFileMode() const
{
	// Check if the mode switcher is on index 1 (file mode)
	if (_ModeSwitcher.IsValid())
	{
		return _ModeSwitcher->GetActiveWidgetIndex() == 1;
	}
	return false;
}

FReply SWorkspaceItemWidget::OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Only enable drag for file items (not directories), and only with left mouse button
	if (IsFileMode() && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		_bIsDragging = true;
		// Use Unhandled() so clicks can still reach child buttons (Edit, Delete, etc.)
		// while still enabling drag detection
		return FReply::Unhandled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
	}

	return FReply::Unhandled();
}

FReply SWorkspaceItemWidget::OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!_bIsDragging)
	{
		return FReply::Unhandled();
	}
	_bIsDragging = false;

	// Create the Slate drag operation
	TSharedRef<FModelDragDropOp> Operation = FModelDragDropOp::New(_ModelRef, _ConnectionName, _Dtmi);

	// Get display name string from localized string type
	FString DisplayNameStr = _ModelRef.DisplayName.Entries.Num() > 0
		? _ModelRef.DisplayName.Entries[0].Value
		: TEXT("Model");

	// Create visual preview - a simple border with the model name
	Operation->DefaultDragVisual = SNew(SBorder)
		.BorderImage(&CustomSlateStyles::_WhiteBrush())
		.BorderBackgroundColor(FLinearColor(0.2f, 0.4f, 0.8f, 0.9f))
		.Padding(FMargin(8.0f, 4.0f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(DisplayNameStr))
			.Font(CustomSlateStyles::_LabelFont9())
			.ColorAndOpacity(FLinearColor::White)
		];

	// Fire the delegate for any listeners
	_OnDragStarted.ExecuteIfBound(_ConnectionName, _Dtmi, _ModelRef);

	return FReply::Handled().BeginDragDrop(Operation);
}

FString SWorkspaceItemWidget::GetDisplayName() const
{
	// Try to get display name from ModelRef
	if (_ModelRef.DisplayName.Entries.Num() > 0)
	{
		return _ModelRef.DisplayName.Entries[0].Value;
	}

	// Try to get from directory/file text
	if (_DirectoryText.IsValid())
	{
		return _DirectoryText->GetText().ToString();
	}
	if (_FileText.IsValid())
	{
		return _FileText->GetText().ToString();
	}

	// Fallback to DTMI
	return _Dtmi;
}

FReply SWorkspaceItemWidget::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Only show context menu for file items (models), not directories
	if (IsFileMode() && MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		ShowModelContextMenu(MouseEvent.GetScreenSpacePosition());
		return FReply::Handled();
	}
	// Let parent handle other mouse events (including left-click for drag)
	return SCompoundWidget::OnMouseButtonDown(MyGeometry, MouseEvent);
}

void SWorkspaceItemWidget::ShowModelContextMenu(const FVector2D& Position)
{
	// Create context menu for model items - shows "Create Twin" option
	TSharedRef<SSlateContextMenuWidget> Menu = SNew(SSlateContextMenuWidget)
		.TitleText(GetDisplayName())
		.ShowTwinSection(false)  // No delete for models
		.ShowRelationshipSection(false)  // No relationships section for models
		.ShowPropertiesSection(true)  // Shows "Create Twin" button
		.OnCreateTwinClicked_Lambda([this]()
		{
			// Fire the create twin delegate
			_OnCreateTwinClicked.ExecuteIfBound(_ConnectionName, _ModelRef);
		});

	// Push the menu to Slate
	FSlateApplication::Get().PushMenu(
		AsShared(),
		FWidgetPath(),
		Menu,
		Position,
		FPopupTransitionEffect(FPopupTransitionEffect::ContextMenu)
	);
}
