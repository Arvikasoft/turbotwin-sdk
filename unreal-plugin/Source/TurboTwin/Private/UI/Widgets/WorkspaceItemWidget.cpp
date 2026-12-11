// Copyright 2026 Arvikasoft.

#include "UI/Widgets/WorkspaceItemWidget.h"
#include "UI/Widgets/FileTreeBaseWidget.h"
#include "STDBBackendSubsystem.h"
#include "STDBFunctionLibrary.h"
#include "Helpers/DtdlHelperFunctionLibrary.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Components/WidgetSwitcherSlot.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CheckBox.h"
#include "Components/Image.h"
#include "Components/RichTextBlock.h"
#include "Components/TextBlock.h"
#include "Components/Spacer.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/DragDropOperation.h"
#include "Engine/DataTable.h"
#include "UI/Widgets/DeleteConfirmationWidget.h"
#include "GenericUtilityFunctions.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "System/WorkspaceDragDrop.h"
#include "TurboTwinToolsFrameworkSubsystem.h"

UWorkspaceItemWidget::UWorkspaceItemWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Use ConstructorHelpers to ensure assets are cooked and loaded correctly in packaged builds.
	static ConstructorHelpers::FObjectFinder<UDataTable> TextStyleObj(TEXT("/TurboTwin/DataTables/DT_SearchTextStyle.DT_SearchTextStyle"));
	if (TextStyleObj.Succeeded())
	{
		TextStyleSet = TextStyleObj.Object;
	}
}

TSharedRef<SWidget> UWorkspaceItemWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}

	return Super::RebuildWidget();
}

void UWorkspaceItemWidget::BuildWidgetTree()
{
	// Root: Overlay_0
	Overlay_0 = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_0"));
	if (!Overlay_0) return;

	Overlay_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetTree->RootWidget = Overlay_0;

	// HorizontalBox_3 in Overlay
	HorizontalBox_3 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_3"));
	if (HorizontalBox_3)
	{
		HorizontalBox_3->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		Overlay_0->AddChild(HorizontalBox_3);
		if (UOverlaySlot* OverlaySlotRef = Cast<UOverlaySlot>(HorizontalBox_3->Slot))
		{
			OverlaySlotRef->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
			OverlaySlotRef->SetVerticalAlignment(EVerticalAlignment::VAlign_Top);
		}

		// WidgetSwitcher - switches between Directory (0) and File (1) modes
		WidgetSwitcher = WidgetTree->ConstructWidget<UWidgetSwitcher>(UWidgetSwitcher::StaticClass(), TEXT("WidgetSwitcher"));
		if (WidgetSwitcher)
		{
			WidgetSwitcher->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			WidgetSwitcher->SetActiveWidgetIndex(1); // Default to File mode (from JSON)
			HorizontalBox_3->AddChild(WidgetSwitcher);
			if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(WidgetSwitcher->Slot))
			{
				HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
				HBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
				HBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
			}

			// === DIRECTORY MODE (Index 0) ===
			BuildDirectoryModeWidgets();

			// === FILE MODE (Index 1) ===
			BuildFileModeWidgets();
		}
	}
}

void UWorkspaceItemWidget::BuildDirectoryModeWidgets()
{
	// VerticalBox_0 (Fill) - contains row content and children
	VerticalBox_0 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_0"));
	if (VerticalBox_0)
	{
		VerticalBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		WidgetSwitcher->AddChild(VerticalBox_0);
		if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(VerticalBox_0->Slot))
		{
			HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			HBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
			HBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		}

		// DirectoryCheckBox - styled as toggle button
		DirectoryCheckBox = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), TEXT("DirectoryCheckBox"));
		if (DirectoryCheckBox)
		{
			VerticalBox_0->AddChild(DirectoryCheckBox);
			DirectoryCheckBox->SetWidgetStyle(CustomSlateStyles::_ToggleButtonGreyStyle());
			DirectoryCheckBox->SetVisibility(ESlateVisibility::Visible);
			DirectoryCheckBox->SetIsChecked(false);

			// DirectoryCheckBoxInternalHorizontalBox inside DirectoryCheckBox
			DirectoryCheckBoxInternalHorizontalBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("DirectoryCheckBoxInternalHorizontalBox"));
			if (DirectoryCheckBoxInternalHorizontalBox)
			{
				DirectoryCheckBoxInternalHorizontalBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
				DirectoryCheckBox->AddChild(DirectoryCheckBoxInternalHorizontalBox);

				// ExpandCollapseButton - MOVED TO LEFTMOST position per user request
				ExpandCollapseButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ExpandCollapseButton"));
				if (ExpandCollapseButton)
				{
					ExpandCollapseButton->SetVisibility(ESlateVisibility::Visible);
					ExpandCollapseButton->SetStyle(CustomSlateStyles::_SimpleButtonLightHoverStyle());
					DirectoryCheckBoxInternalHorizontalBox->AddChild(ExpandCollapseButton);
					if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(ExpandCollapseButton->Slot))
					{
						HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
						HBoxSlot->SetPadding(FMargin(0.f));
						HBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
						HBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
					}

				ExpandCollapseIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("ExpandCollapseIcon"));
					if (ExpandCollapseIcon)
					{
						ExpandCollapseIcon->SetVisibility(ESlateVisibility::Visible);
						ExpandCollapseIcon->SetBrush(TurboTwinIcons::Sized(TurboTwinIcons::Action::Collapse(), FVector2D(8.0f, 8.0f)));
						ExpandCollapseIcon->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.8f));
						ExpandCollapseIcon->SetDesiredSizeOverride(FVector2D(8.0f, 8.0f));
						ExpandCollapseButton->AddChild(ExpandCollapseIcon);
						if (UButtonSlot* ButtonSlot = Cast<UButtonSlot>(ExpandCollapseIcon->Slot))
						{
							ButtonSlot->SetPadding(FMargin(5.f, 0.f));
							ButtonSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
							ButtonSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
						}
					}
				}

				// FolderIconWrapperBorder with FolderIcon
				FolderIconWrapperBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("FolderIconWrapperBorder"));
				if (FolderIconWrapperBorder)
				{
					FolderIconWrapperBorder->SetVisibility(ESlateVisibility::Visible);
					FolderIconWrapperBorder->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.f));
					FolderIconWrapperBorder->SetPadding(FMargin(0.f));
					DirectoryCheckBoxInternalHorizontalBox->AddChild(FolderIconWrapperBorder);
					if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(FolderIconWrapperBorder->Slot))
					{
						HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
					}

					FolderIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("FolderIcon"));
					if (FolderIcon)
					{
						FolderIcon->SetVisibility(ESlateVisibility::Visible);
						FolderIcon->SetBrush(TurboTwinIcons::Sized(TurboTwinIcons::Content::TwinGroup(), FVector2D(12.f, 12.f)));
						FolderIconWrapperBorder->AddChild(FolderIcon);
						if (UBorderSlot* BorderSlot = Cast<UBorderSlot>(FolderIcon->Slot))
						{
							BorderSlot->SetPadding(FMargin(5.f, 7.f, 5.f, 7.f));
							BorderSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
							BorderSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
						}
					}
				}

				// DirectoryRichText - Left justified
				DirectoryRichText = WidgetTree->ConstructWidget<URichTextBlock>(URichTextBlock::StaticClass(), TEXT("DirectoryRichText"));
				if (DirectoryRichText)
				{
					DirectoryRichText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
					DirectoryRichText->SetJustification(ETextJustify::Left);
					// Use pre-loaded TextStyleSet
					if (TextStyleSet)
					{
						DirectoryRichText->SetTextStyleSet(TextStyleSet);
					}
					DirectoryCheckBoxInternalHorizontalBox->AddChild(DirectoryRichText);
					if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(DirectoryRichText->Slot))
					{
						HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
						HBoxSlot->SetPadding(FMargin(5.f));
						HBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
						HBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
					}
				}

				// ChangeCountText - displays "(N)" for change count when collapsed
				ChangeCountText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ChangeCountText"));
				if (ChangeCountText)
				{
					ChangeCountText->SetVisibility(ESlateVisibility::Visible);
					ChangeCountText->SetText(FText::FromString(TEXT("(0)")));
					FSlateFontInfo FontInfo = FCoreStyle::GetDefaultFontStyle("Regular", 8);
					ChangeCountText->SetFont(FontInfo);
					ChangeCountText->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.6f, 0.0f, 1.0f))); // Orange
					DirectoryCheckBoxInternalHorizontalBox->AddChild(ChangeCountText);
					if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(ChangeCountText->Slot))
					{
						HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
						HBoxSlot->SetPadding(FMargin(4.f, 0.f, 4.f, 0.f));
						HBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
					}
				}

				// EditParentButton - styled to match TwinItem action buttons
				// Using Hidden instead of Collapsed so it reserves space and prevents layout flickering on hover
				EditParentButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("EditParentButton"));
				if (EditParentButton)
				{
					EditParentButton->SetVisibility(ESlateVisibility::Hidden);
					EditParentButton->SetStyle(CustomSlateStyles::_SimpleButtonLightHoverStyle());
					EditParentButton->SetToolTipText(FText::FromString(TEXT("Edit")));
					DirectoryCheckBoxInternalHorizontalBox->AddChild(EditParentButton);
					if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(EditParentButton->Slot))
					{
						HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
						HBoxSlot->SetPadding(FMargin(2.f, 0.0f, 0.0f, 0.0f));
						HBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Right);
						HBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
					}

					EditParentIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("EditParentIcon"));
					if (EditParentIcon)
					{
						EditParentIcon->SetVisibility(ESlateVisibility::Visible);
						EditParentIcon->SetBrush(TurboTwinIcons::Sized(TurboTwinIcons::Action::Edit(), FVector2D(12.f, 12.f)));
						EditParentIcon->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.8f));
						EditParentButton->AddChild(EditParentIcon);

						if (UButtonSlot* ButtonSlot = Cast<UButtonSlot>(EditParentIcon->Slot))
						{
							ButtonSlot->SetPadding(FMargin(3.f, 0.f));
							ButtonSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
							ButtonSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
						}
					}
				}

				// WarningButton_1 (Collapsed)
				WarningButton_1 = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("WarningButton_1"));
				if (WarningButton_1)
				{
					WarningButton_1->SetVisibility(ESlateVisibility::Collapsed);
					WarningButton_1->SetStyle(CustomSlateStyles::_SimpleButtonLightHoverStyle());
					DirectoryCheckBoxInternalHorizontalBox->AddChild(WarningButton_1);
					if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(WarningButton_1->Slot))
					{
						HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
						HBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Right);
						HBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
					}

					VerticalBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox"));
					if (VerticalBox)
					{
						VerticalBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
						WarningButton_1->AddChild(VerticalBox);

						WarningIcon_1 = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("WarningIcon_1"));
						if (WarningIcon_1)
						{
							WarningIcon_1->SetVisibility(ESlateVisibility::Visible);
							WarningIcon_1->SetBrush(TurboTwinIcons::Sized(TurboTwinIcons::Status::Warning(), FVector2D(12.f, 12.f)));
							WarningIcon_1->SetDesiredSizeOverride(FVector2D(12.0f, 12.0f));
							VerticalBox->AddChild(WarningIcon_1);
							if (UButtonSlot* ButtonSlot = Cast<UButtonSlot>(WarningIcon_1->Slot))
							{
								ButtonSlot->SetPadding(FMargin(3.f, 0.f));
								ButtonSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
								ButtonSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
							}
						}
					}
				}
			}
		}

		// HorizontalBox_4 - child content area
		HorizontalBox_4 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_4"));
		if (HorizontalBox_4)
		{
			HorizontalBox_4->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			VerticalBox_0->AddChild(HorizontalBox_4);
			if (UVerticalBoxSlot* VBoxSlot = Cast<UVerticalBoxSlot>(HorizontalBox_4->Slot))
			{
				VBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
				VBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
			}

			// ChildPaddingSpacer
			ChildPaddingSpacer = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass(), TEXT("ChildPaddingSpacer"));
			if (ChildPaddingSpacer)
			{
				ChildPaddingSpacer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
				ChildPaddingSpacer->SetSize(FVector2D(5.0f, 0.0f));
				HorizontalBox_4->AddChild(ChildPaddingSpacer);
			}

			// ChildPanelShadow
			ChildPanelShadow = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("ChildPanelShadow"));
			if (ChildPanelShadow)
			{
				ChildPanelShadow->SetVisibility(ESlateVisibility::Visible);
				FSlateBrush ShadowBrush;
				ShadowBrush.ImageSize = FVector2D(1.0f, 32.0f);
				ShadowBrush.TintColor = FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.1f));
				ChildPanelShadow->SetBrush(ShadowBrush);
				HorizontalBox_4->AddChild(ChildPanelShadow);
				if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(ChildPanelShadow->Slot))
				{
					HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
				}
			}

			// ContentBox - where child workspace items go
			ContentBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ContentBox"));
			if (ContentBox)
			{
				ContentBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
				HorizontalBox_4->AddChild(ContentBox);
				if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(ContentBox->Slot))
				{
					HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
					HBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
					HBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
				}
			}
		}
	}
}

void UWorkspaceItemWidget::BuildFileModeWidgets()
{
	// VerticalBox_1
	VerticalBox_1 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_1"));
	if (VerticalBox_1)
	{
		VerticalBox_1->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		WidgetSwitcher->AddChild(VerticalBox_1);

		// FileSelectCheckBox - styled as toggle checkbox
		FileSelectCheckBox = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), TEXT("FileSelectCheckBox"));
		if (FileSelectCheckBox)
		{
			FileSelectCheckBox->SetVisibility(ESlateVisibility::Visible);
			FileSelectCheckBox->SetWidgetStyle(CustomSlateStyles::_ToggleButtonGreyStyle());
			FileSelectCheckBox->SetIsChecked(false);
			VerticalBox_1->AddChild(FileSelectCheckBox);
			if (UVerticalBoxSlot* VBoxSlot = Cast<UVerticalBoxSlot>(FileSelectCheckBox->Slot))
			{
				VBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
				VBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
				VBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
			}

			// HorizontalBox_2 inside FileSelectButton
			HorizontalBox_2 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_2"));
			if (HorizontalBox_2)
			{
				HorizontalBox_2->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
				FileSelectCheckBox->AddChild(HorizontalBox_2);

				// FileIcon - a workspace file is a DTDL model: the vocabulary model icon
				// Set to SelfHitTestInvisible so clicks pass through to the button
				FileIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("FileIcon"));
				if (FileIcon)
				{
					FileIcon->SetVisibility(ESlateVisibility::Visible);
					FileIcon->SetBrush(TurboTwinIcons::Sized(TurboTwinIcons::Content::Model(), FVector2D(12.f, 12.f)));
					HorizontalBox_2->AddChild(FileIcon);
					if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(FileIcon->Slot))
					{
						HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
						HBoxSlot->SetPadding(FMargin(7.f, 2.f, 2.f, 2.f));
						HBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
						HBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
					}
				}

				// FileRichText - Left justified text
				// Set to SelfHitTestInvisible so clicks pass through to the button
				FileRichText = WidgetTree->ConstructWidget<URichTextBlock>(URichTextBlock::StaticClass(), TEXT("FileRichText"));
				if (FileRichText)
				{
					FileRichText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
					FileRichText->SetJustification(ETextJustify::Left);
					// Use pre-loaded TextStyleSet
					if (TextStyleSet)
					{
						FileRichText->SetTextStyleSet(TextStyleSet);
					}
					HorizontalBox_2->AddChild(FileRichText);
					if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(FileRichText->Slot))
					{
						HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
						HBoxSlot->SetPadding(FMargin(5.f, 7.f));
						HBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
						HBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
					}
				}

				// ChangeIndicatorText - displays (+) or (*) for change status
				ChangeIndicatorText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ChangeIndicatorText"));
				if (ChangeIndicatorText)
				{
					ChangeIndicatorText->SetVisibility(ESlateVisibility::Collapsed);
					ChangeIndicatorText->SetText(FText::FromString(TEXT("(+)")));
					FSlateFontInfo FontInfo = FCoreStyle::GetDefaultFontStyle("Bold", 9);
					ChangeIndicatorText->SetFont(FontInfo);
					ChangeIndicatorText->SetColorAndOpacity(FSlateColor(CustomSlateStyles::_Green)); // Green
					HorizontalBox_2->AddChild(ChangeIndicatorText);
					if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(ChangeIndicatorText->Slot))
					{
						HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
						HBoxSlot->SetPadding(FMargin(4.f, 0.f, 4.f, 0.f));
						HBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
					}
				}

				// Action buttons (all Collapsed by default)
				CreateFileActionButtons();
			}
		}
	}
}

void UWorkspaceItemWidget::CreateFileActionButtons()
{
	// WarningButton (Collapsed)
	WarningButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("WarningButton"));
	if (WarningButton)
	{
		WarningButton->SetVisibility(ESlateVisibility::Collapsed);
		HorizontalBox_2->AddChild(WarningButton);

		WarningIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("WarningIcon"));
		if (WarningIcon)
		{
			WarningIcon->SetVisibility(ESlateVisibility::Visible);
			WarningIcon->SetBrush(TurboTwinIcons::Sized(TurboTwinIcons::Status::Warning(), FVector2D(12.f, 12.f)));
			WarningButton->AddChild(WarningIcon);
			if (UButtonSlot* ButtonSlot = Cast<UButtonSlot>(WarningIcon->Slot))
			{
				ButtonSlot->SetPadding(FMargin(3.f, 0.f));
				ButtonSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
				ButtonSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
			}
		}
	}

	// LockedButton (Collapsed)
	LockedButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("LockedButton"));
	if (LockedButton)
	{
		LockedButton->SetVisibility(ESlateVisibility::Collapsed);
		LockedButton->SetStyle(CustomSlateStyles::_SimpleButtonLightHoverStyle());
		HorizontalBox_2->AddChild(LockedButton);

		LockedIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("LockedIcon"));
		if (LockedIcon)
		{
			LockedIcon->SetVisibility(ESlateVisibility::Visible);
			LockedIcon->SetBrush(TurboTwinIcons::Sized(TurboTwinIcons::Status::ReadOnly(), FVector2D(12.f, 12.f)));
			LockedButton->AddChild(LockedIcon);
			if (UButtonSlot* ButtonSlot = Cast<UButtonSlot>(LockedIcon->Slot))
			{
				ButtonSlot->SetPadding(FMargin(3.f, 0.f));
				ButtonSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
				ButtonSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
			}
		}
	}

	// SaveButton (Collapsed)
	SaveButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("SaveButton"));
	if (SaveButton)
	{
		SaveButton->SetVisibility(ESlateVisibility::Collapsed);
		SaveButton->SetStyle(CustomSlateStyles::_SimpleButtonLightHoverStyle());
		HorizontalBox_2->AddChild(SaveButton);

		SaveIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("SaveIcon"));
		if (SaveIcon)
		{
			SaveIcon->SetVisibility(ESlateVisibility::Visible);
			FSlateBrush IconBrush;
			IconBrush.ImageSize = FVector2D(12.f, 12.f);
			SaveIcon->SetBrush(IconBrush);
			SaveButton->AddChild(SaveIcon);
			if (UButtonSlot* ButtonSlot = Cast<UButtonSlot>(SaveIcon->Slot))
			{
				ButtonSlot->SetPadding(FMargin(3.f, 0.f));
				ButtonSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
				ButtonSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
			}
		}
	}

	// RevertButton (Collapsed)
	RevertButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("RevertButton"));
	if (RevertButton)
	{
		RevertButton->SetVisibility(ESlateVisibility::Collapsed);
		RevertButton->SetStyle(CustomSlateStyles::_SimpleButtonLightHoverStyle());
		HorizontalBox_2->AddChild(RevertButton);

		RevertIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("RevertIcon"));
		if (RevertIcon)
		{
			RevertIcon->SetVisibility(ESlateVisibility::Visible);
			FSlateBrush IconBrush;
			IconBrush.ImageSize = FVector2D(12.f, 12.f);
			RevertIcon->SetBrush(IconBrush);
			RevertButton->AddChild(RevertIcon);
			if (UButtonSlot* ButtonSlot = Cast<UButtonSlot>(RevertIcon->Slot))
			{
				ButtonSlot->SetPadding(FMargin(3.f, 0.f));
				ButtonSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
				ButtonSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
			}
		}
	}

	// EditButton (Hidden) - styled to match TwinItem action buttons
	// Using Hidden instead of Collapsed so it reserves space and prevents layout flickering on hover
	EditButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("EditButton"));
	if (EditButton)
	{
		EditButton->SetVisibility(ESlateVisibility::Hidden);
		EditButton->SetStyle(CustomSlateStyles::_SimpleButtonLightHoverStyle());
		EditButton->SetToolTipText(FText::FromString(TEXT("Edit")));
		HorizontalBox_2->AddChild(EditButton);

		EditIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("EditIcon"));
		if (EditIcon)
		{
			EditIcon->SetVisibility(ESlateVisibility::Visible);
			EditIcon->SetBrush(TurboTwinIcons::Sized(TurboTwinIcons::Action::Edit(), FVector2D(12.f, 12.f)));
			EditButton->AddChild(EditIcon);
			if (UButtonSlot* ButtonSlot = Cast<UButtonSlot>(EditIcon->Slot))
			{
				ButtonSlot->SetPadding(FMargin(3.f, 0.f));
				ButtonSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
				ButtonSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
			}
		}
	}

	// DeleteButton (Hidden) - styled to match TwinItem action buttons
	// Using Hidden instead of Collapsed so it reserves space and prevents layout flickering on hover
	DeleteButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("DeleteButton"));
	if (DeleteButton)
	{
		DeleteButton->SetVisibility(ESlateVisibility::Hidden);
		DeleteButton->SetStyle(CustomSlateStyles::_SimpleButtonLightHoverStyle());
		DeleteButton->SetToolTipText(FText::FromString(TEXT("Delete")));
		HorizontalBox_2->AddChild(DeleteButton);

		DeleteIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("DeleteIcon"));
		if (DeleteIcon)
		{
			DeleteIcon->SetVisibility(ESlateVisibility::Visible);
			DeleteIcon->SetBrush(TurboTwinIcons::Sized(TurboTwinIcons::Action::Delete(), FVector2D(12.f, 12.f)));
			DeleteIcon->SetColorAndOpacity(CustomSlateStyles::_Red);
			DeleteButton->AddChild(DeleteIcon);
			if (UButtonSlot* ButtonSlot = Cast<UButtonSlot>(DeleteIcon->Slot))
			{
				ButtonSlot->SetPadding(FMargin(3.f, 0.f));
				ButtonSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
				ButtonSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
			}
		}
	}

	// RightBottomAnchor - Visible but transparent (alpha=0) as per BP
	// This serves as a layout anchor at the right edge
	RightBottomAnchor = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("RightBottomAnchor"));
	if (RightBottomAnchor)
	{
		RightBottomAnchor->SetVisibility(ESlateVisibility::Visible);
		FSlateBrush Brush;
		Brush.ImageSize = FVector2D(1.0f, 1.0f);
		RightBottomAnchor->SetBrush(Brush);
		RightBottomAnchor->SetColorAndOpacity(FLinearColor::Transparent);
		HorizontalBox_2->AddChild(RightBottomAnchor);
		if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(RightBottomAnchor->Slot))
		{
			HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			HBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
			HBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Bottom);
		}
	}
}

void UWorkspaceItemWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
}

void UWorkspaceItemWidget::NativeConstruct()
{
	Super::NativeConstruct();

	UE_LOG(LogTemp, Warning, TEXT("UWorkspaceItemWidget::NativeConstruct - Dtmi: %s, bIsParentItem: %d, bButtonsBound: %d"),
		*Dtmi, bIsParentItem ? 1 : 0, bButtonsBound ? 1 : 0);

	// Skip binding if already bound in InitWorkspaceItem
	if (bButtonsBound)
	{
		UE_LOG(LogTemp, Warning, TEXT("  -> Buttons already bound, skipping"));
		return;
	}

	// Bind button click events (fallback for widgets not going through InitWorkspaceItem)
	UE_LOG(LogTemp, Warning, TEXT("  -> Binding buttons in NativeConstruct (fallback)"));
	if (DirectoryCheckBox)
	{
		DirectoryCheckBox->OnCheckStateChanged.AddDynamic(this, &UWorkspaceItemWidget::HandleDirectoryCheckBoxChanged);
	}
	if (FileSelectCheckBox)
	{
		FileSelectCheckBox->OnCheckStateChanged.AddDynamic(this, &UWorkspaceItemWidget::HandleFileCheckBoxChanged);
	}
	if (ExpandCollapseButton)
	{
		ExpandCollapseButton->OnClicked.AddDynamic(this, &UWorkspaceItemWidget::HandleExpandCollapseClicked);
	}
	if (EditButton)
	{
		EditButton->OnClicked.AddDynamic(this, &UWorkspaceItemWidget::HandleEditButtonClicked);
	}
	if (EditParentButton)
	{
		EditParentButton->OnClicked.AddDynamic(this, &UWorkspaceItemWidget::HandleEditParentButtonClicked);
	}
	if (DeleteButton)
	{
		DeleteButton->OnClicked.AddDynamic(this, &UWorkspaceItemWidget::HandleDeleteButtonClicked);
	}

	bButtonsBound = true;
}

void UWorkspaceItemWidget::NativeDestruct()
{
	// Unbind button click events
	if (DirectoryCheckBox)
	{
		DirectoryCheckBox->OnCheckStateChanged.RemoveDynamic(this, &UWorkspaceItemWidget::HandleDirectoryCheckBoxChanged);
	}
	if (FileSelectCheckBox)
	{
		FileSelectCheckBox->OnCheckStateChanged.RemoveDynamic(this, &UWorkspaceItemWidget::HandleFileCheckBoxChanged);
	}
	if (ExpandCollapseButton)
	{
		ExpandCollapseButton->OnClicked.RemoveDynamic(this, &UWorkspaceItemWidget::HandleExpandCollapseClicked);
	}
	if (EditButton)
	{
		EditButton->OnClicked.RemoveDynamic(this, &UWorkspaceItemWidget::HandleEditButtonClicked);
	}
	if (EditParentButton)
	{
		EditParentButton->OnClicked.RemoveDynamic(this, &UWorkspaceItemWidget::HandleEditParentButtonClicked);
	}
	if (DeleteButton)
	{
		DeleteButton->OnClicked.RemoveDynamic(this, &UWorkspaceItemWidget::HandleDeleteButtonClicked);
	}

	Super::NativeDestruct();
}

// Button handlers
void UWorkspaceItemWidget::HandleDirectoryCheckBoxChanged(bool bIsChecked)
{
	UE_LOG(LogTemp, Warning, TEXT("UWorkspaceItemWidget::HandleDirectoryCheckBoxChanged - Dtmi: %s, bIsChecked: %s"), *Dtmi, bIsChecked ? TEXT("true") : TEXT("false"));

	// Prevent unchecking by re-click - only another item's selection should uncheck this
	if (!bIsChecked && DirectoryCheckBox)
	{
		DirectoryCheckBox->SetIsChecked(true);
	}

	SetWorkspaceItemSelected(true);
	OnItemClicked.Broadcast(this);
}

void UWorkspaceItemWidget::HandleExpandCollapseClicked()
{
	IsCollapsed = !IsCollapsed;
	UpdateRowVisual();

	// Update tooltip text on ExpandCollapseButton
	if (ExpandCollapseButton)
	{
		ExpandCollapseButton->SetToolTipText(FText::FromString(IsCollapsed ? TEXT("Expand") : TEXT("Collapse")));
	}

	// If expanding (IsCollapsed is now false), fetch and display child models
	if (!IsCollapsed)
	{
		Expand();
	}
}

void UWorkspaceItemWidget::HandleEditButtonClicked()
{
	OnEditClicked.Broadcast(ConnectionName, this, STDBModelRef);
}

void UWorkspaceItemWidget::HandleEditParentButtonClicked()
{
	// Same behavior as HandleEditButtonClicked - allows editing parent/directory items (models with children)
	OnEditClicked.Broadcast(ConnectionName, this, STDBModelRef);
}

void UWorkspaceItemWidget::HandleDeleteButtonClicked()
{
	// Show delete confirmation dialog instead of directly deleting
	UDeleteConfirmationWidget* ConfirmDialog = CreateWidget<UDeleteConfirmationWidget>(this, UDeleteConfirmationWidget::StaticClass());
	if (ConfirmDialog)
	{
		// Set references so we can identify what to delete
		ConfirmDialog->SetCallingWidget(this);
		ConfirmDialog->SetCallingObject(this);

		// Bind to confirmation delegates
		ConfirmDialog->OnOkClick.AddDynamic(this, &UWorkspaceItemWidget::HandleDeleteOkClicked);
		ConfirmDialog->OnCancelClick.AddDynamic(this, &UWorkspaceItemWidget::HandleDeleteCancelClicked);

		// Add to viewport as a context menu
		FVector2D MousePosition = UWidgetLayoutLibrary::GetMousePositionOnPlatform();

		UGenericUtilityFunctions::SpawnWidgetContextMenu(ConfirmDialog, this, MousePosition);
	}
}

// Drag and drop
FReply UWorkspaceItemWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// Blueprint uses RightMouseButton for drag detection
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		return FReply::Handled().DetectDrag(TakeWidget(), EKeys::RightMouseButton);
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void UWorkspaceItemWidget::NativeOnDragDetected(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent, UDragDropOperation*& OutOperation)
{
	// Create WorkspaceDragDrop operation (matches BP_WorkspaceDragDrop)
	UWorkspaceDragDrop* DragOp = NewObject<UWorkspaceDragDrop>();
	DragOp->Payload = this;
	DragOp->DefaultDragVisual = this;

	// Set the model data on the drag operation
	DragOp->STDBModel = STDBModelRef;

	// Bind to OnMouseButtonReleased to start TwinSpawnerTool when drag is cancelled
	DragOp->OnMouseButtonReleased.AddDynamic(this, &UWorkspaceItemWidget::HandleDragDropReleased);

	OutOperation = DragOp;
}

void UWorkspaceItemWidget::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
	bMouseInWidget = true;
}

void UWorkspaceItemWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	bMouseInWidget = false;
	bCheckboxHovered = false;

	// Hide action buttons when mouse leaves widget entirely (unless selected)
	if (!IsSelected)
	{
		UpdateHoverButtonVisibility(false);
	}
}

void UWorkspaceItemWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// Only check checkbox hover state while mouse is within this widget
	if (!bMouseInWidget || IsSelected || AlwaysHideButtons || !bEditButtonVisible)
	{
		return;
	}

	// Check if the active checkbox (based on current mode) is hovered
	bool bNowHovered = false;
	if (FileSelectCheckBox && FileSelectCheckBox->IsHovered())
	{
		bNowHovered = true;
	}
	if (DirectoryCheckBox && DirectoryCheckBox->IsHovered())
	{
		bNowHovered = true;
	}

	// Only update visibility when hover state changes
	if (bNowHovered != bCheckboxHovered)
	{
		bCheckboxHovered = bNowHovered;
		UpdateHoverButtonVisibility(bNowHovered);
	}
}

void UWorkspaceItemWidget::UpdateHoverButtonVisibility(bool bShowButtons)
{
	ESlateVisibility Vis = bShowButtons ? ESlateVisibility::Visible : ESlateVisibility::Hidden;

	if (EditButton)
	{
		EditButton->SetVisibility(Vis);
	}
	if (DeleteButton)
	{
		DeleteButton->SetVisibility(Vis);
	}
	if (EditParentButton)
	{
		EditParentButton->SetVisibility(Vis);
	}
}

void UWorkspaceItemWidget::HandleDragDropReleased(const FTTcDtdlInterfaceType& InSTDBModelData)
{
	// Get the TurboTwinToolsFrameworkSubsystem and start TwinSpawner tool
	// This matches the Blueprint's DragCancelled event flow
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	UTurboTwinToolsFrameworkSubsystem* ToolsSubsystem = World->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>();
	if (ToolsSubsystem)
	{
		// Start the TwinSpawner contextual tool
		// The tool's Setup() will bind to all FileTreeBaseWidget::WorkspaceItemDragCancelled events
		ToolsSubsystem->BeginContextualTool(TEXT("TwinSpawner"));
	}

	// Broadcast the drag cancelled event for any listeners
	// FileTreeBaseWidget will receive this and re-broadcast through WorkspaceItemDragCancelled
	// TwinSpawnerTool receives that event and handles the spawn + edit widget display
	OnWorkspaceDragCancelled.Broadcast(this, InSTDBModelData);
}

// ============================================
// Functions (from JSON functions section)
// ============================================

void UWorkspaceItemWidget::AddContent(UWidget* Content, int32 Index)
{
	if (ContentBox && Content)
	{
		if (Index < 0 || Index >= ContentBox->GetChildrenCount())
		{
			ContentBox->AddChild(Content);
		}
		else
		{
			ContentBox->InsertChildAt(Index, Content);
		}

		// Track in widget list
		if (UWorkspaceItemWidget* WorkspaceItem = Cast<UWorkspaceItemWidget>(Content))
		{
			WidgetList.Add(WorkspaceItem);
		}
	}
}

void UWorkspaceItemWidget::InitWorkspaceItem()
{
	// Ensure widget tree is built before accessing child widgets
	// This is needed when CreateWidget<> is used and InitWorkspaceItem is called
	// before the widget is added to a parent (which would normally trigger RebuildWidget)
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}

	// Bind button click events here (not just in NativeConstruct) because
	// child widgets added to a parent before the parent is in the viewport
	// may not have NativeConstruct called at the right time
	if (!bButtonsBound)
	{
		UE_LOG(LogTemp, Warning, TEXT("UWorkspaceItemWidget::InitWorkspaceItem - Binding buttons for Dtmi: %s"), *Dtmi);

		if (DirectoryCheckBox)
		{
			UE_LOG(LogTemp, Warning, TEXT("  -> Binding DirectoryCheckBox in InitWorkspaceItem"));
			DirectoryCheckBox->OnCheckStateChanged.AddDynamic(this, &UWorkspaceItemWidget::HandleDirectoryCheckBoxChanged);
		}
		if (FileSelectCheckBox)
		{
			UE_LOG(LogTemp, Warning, TEXT("  -> Binding FileSelectCheckBox in InitWorkspaceItem"));
			FileSelectCheckBox->OnCheckStateChanged.AddDynamic(this, &UWorkspaceItemWidget::HandleFileCheckBoxChanged);
		}
		if (ExpandCollapseButton)
		{
			ExpandCollapseButton->OnClicked.AddDynamic(this, &UWorkspaceItemWidget::HandleExpandCollapseClicked);
		}
		if (EditButton)
		{
			EditButton->OnClicked.AddDynamic(this, &UWorkspaceItemWidget::HandleEditButtonClicked);
		}
		if (EditParentButton)
		{
			EditParentButton->OnClicked.AddDynamic(this, &UWorkspaceItemWidget::HandleEditParentButtonClicked);
		}
		if (DeleteButton)
		{
			DeleteButton->OnClicked.AddDynamic(this, &UWorkspaceItemWidget::HandleDeleteButtonClicked);
		}

		bButtonsBound = true;
	}

	// Determine if this is a file or directory
	bool bIsFile = GetIsFile();

	// Set widget switcher to correct mode
	if (WidgetSwitcher)
	{
		WidgetSwitcher->SetActiveWidgetIndex(bIsFile ? 1 : 0);
	}

	// Set caption text
	FString Caption = GetCaption();
	if (bIsFile)
	{
		if (FileRichText)
		{
			FileRichText->SetText(FText::FromString(Caption));
		}
	}
	else
	{
		if (DirectoryRichText)
		{
			DirectoryRichText->SetText(FText::FromString(Caption));
		}
	}

	_Caption = Caption;

	// Update visual state
	UpdateRowVisual();
}

void UWorkspaceItemWidget::UpdateRowVisual()
{
	// Update collapse/expand state for directory mode
	// BP sets BOTH HorizontalBox_4 AND ContentBox visibility
	ESlateVisibility ChildVisibility = IsCollapsed ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible;

	if (HorizontalBox_4)
	{
		HorizontalBox_4->SetVisibility(ChildVisibility);
	}
	if (ContentBox)
	{
		ContentBox->SetVisibility(ChildVisibility);
	}

	// Update expand/collapse icon
	if (ExpandCollapseIcon)
	{
		ExpandCollapseIcon->SetBrush(TurboTwinIcons::Sized(IsCollapsed ? TurboTwinIcons::Action::Expand() : TurboTwinIcons::Action::Collapse(), FVector2D(8.0f, 8.0f)));
	}

	// Update change count visibility based on collapse state
	// Show "(N)" badge only when collapsed and there are changes
	if (ChangeCountText)
	{
		if (ChangeCount > 0 && IsCollapsed)
		{
			ChangeCountText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
		else
		{
			ChangeCountText->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	// Update selection visual
	SetWorkspaceItemSelected(IsSelected);

	// Update editor mode visuals
	if (IsEditorMode)
	{
		ProcessEditorModeCaption();
		ProcessEditorModeButtonIcon();
	}
}

void UWorkspaceItemWidget::SetWorkspaceItemSelected(bool bInSelected)
{
	IsSelected = bInSelected;

	FLinearColor BgColor = bInSelected ? SelectBackroundColor : DefaultBackroundColor;

	// Sync checkbox checked state with selection
	if (FileSelectCheckBox)
	{
		FileSelectCheckBox->SetIsChecked(bInSelected);
	}
	if (DirectoryCheckBox)
	{
		DirectoryCheckBox->SetIsChecked(bInSelected);
	}

	// Update background colors
	if (DirColorBorder)
	{
		DirColorBorder->SetBrushColor(bInSelected ? FLinearColor(1.0f, 1.0f, 1.0f, 0.1f) : FLinearColor(1.0f, 1.0f, 1.0f, 0.003f));
	}
	if (Border_0)
	{
		Border_0->SetBrushColor(bInSelected ? FLinearColor(1.0f, 1.0f, 1.0f, 0.1f) : FLinearColor(1.0f, 1.0f, 1.0f, 0.003f));
	}

	// Show/hide action buttons based on selection state
	// When selected: buttons stay visible
	// When not selected: buttons are hidden (hover will show them temporarily)
	if (bInSelected && bEditButtonVisible && !AlwaysHideButtons)
	{
		if (EditButton)
		{
			EditButton->SetVisibility(ESlateVisibility::Visible);
		}
		if (DeleteButton)
		{
			DeleteButton->SetVisibility(ESlateVisibility::Visible);
		}
		if (EditParentButton)
		{
			EditParentButton->SetVisibility(ESlateVisibility::Visible);
		}
	}
	else if (!bInSelected)
	{
		if (EditButton)
		{
			EditButton->SetVisibility(ESlateVisibility::Hidden);
		}
		if (DeleteButton)
		{
			DeleteButton->SetVisibility(ESlateVisibility::Hidden);
		}
		if (EditParentButton)
		{
			EditParentButton->SetVisibility(ESlateVisibility::Hidden);
		}
	}

	if (bInSelected)
	{
		OnSelected.Broadcast(Dtmi, this, STDBModelRef);
	}
}

void UWorkspaceItemWidget::SetChange(bool bHasChange)
{
	// Show/hide change indicator
	if (StateIndicator)
	{
		StateIndicator->SetVisibility(bHasChange ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

void UWorkspaceItemWidget::SetChangeStatus(EFileTreeChange InStatus)
{
	CurrentChangeState = InStatus;

	if (ChangeIndicatorText && StateIndicator)
	{
		switch (InStatus)
		{
		case EFileTreeChange::Added:
			ChangeIndicatorText->SetText(FText::FromString(TEXT("(+)")));
			ChangeIndicatorText->SetColorAndOpacity(FSlateColor(CustomSlateStyles::_Green));
			ChangeIndicatorText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			ChangeIndicatorText->SetToolTipText(FText::FromString(TEXT("Newly added model")));
			break;

		case EFileTreeChange::Modified:
			ChangeIndicatorText->SetText(FText::FromString(TEXT("(*)")));
			ChangeIndicatorText->SetColorAndOpacity(FSlateColor(CustomSlateStyles::_Orange));
			ChangeIndicatorText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			ChangeIndicatorText->SetToolTipText(FText::FromString(TEXT("Modified model")));
			break;

		case EFileTreeChange::None:
		default:
			ChangeIndicatorText->SetVisibility(ESlateVisibility::Collapsed);
			break;
		}
	}

	if (FileIcon)
	{
		switch (InStatus)
		{
		case EFileTreeChange::Added:
			FileIcon->SetBrushTintColor(CustomSlateStyles::_Green);
			FileIcon->SetToolTipText(FText::FromString(TEXT("Newly added model")));
			break;

		case EFileTreeChange::Modified:
			FileIcon->SetBrushTintColor(CustomSlateStyles::_Orange);
			FileIcon->SetToolTipText(FText::FromString(TEXT("Modified model")));
			break;

		case EFileTreeChange::None:
		default:
			FileIcon->SetBrushTintColor(CustomSlateStyles::_White5PercentAlpha);
			FileIcon->SetToolTipText(FText::FromString(TEXT("")));
			break;
		}
	}
	// Also update legacy change indicator for backwards compatibility
	SetChange(InStatus != EFileTreeChange::None);
}

void UWorkspaceItemWidget::SetChangeCount(int32 InCount)
{
	ChangeCount = InCount;

	if (ChangeCountText)
	{
		if (InCount > 0 && IsCollapsed)
		{
			ChangeCountText->SetText(FText::FromString(FString::Printf(TEXT("(%d)"), InCount)));
			ChangeCountText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			ChangeCountText->SetToolTipText(FText::FromString(FString::Printf(TEXT("%d changed model(s) in this group"), InCount)));
		}
		else
		{
			ChangeCountText->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void UWorkspaceItemWidget::SetVisiblilityOnWarning(bool bVisible)
{
	ESlateVisibility Vis = bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	if (WarningButton) WarningButton->SetVisibility(Vis);
	if (WarningButton_1) WarningButton_1->SetVisibility(Vis);
}

void UWorkspaceItemWidget::RemoveSelf()
{
	// Remove from parent
	RemoveFromParent();

	// Broadcast removal
	OnRemoveClicked.Broadcast(this, STDBModelRef);
}

bool UWorkspaceItemWidget::GetIsFile() const
{
	// Check if this is marked as a parent/folder item
	// Parent items are directories (folders), non-parent items are files
	return !bIsParentItem;
}

bool UWorkspaceItemWidget::GetIsSearchTextFoundInChildRecursive() const
{
	if (IsSearchTermFound)
	{
		return true;
	}

	// Check children recursively
	for (UWorkspaceItemWidget* Child : WidgetList)
	{
		if (Child && Child->GetIsSearchTextFoundInChildRecursive())
		{
			return true;
		}
	}

	return false;
}

void UWorkspaceItemWidget::LockIfTwinTurboModel()
{
	// Lock item if it's a TurboTwin internal model
	// This would check if the model DTMI starts with a specific prefix
	// Use Hidden instead of Collapsed to prevent layout flickering
	if (Dtmi.StartsWith(TEXT("dtmi:turbotwin:")))
	{
		if (LockedButton)
		{
			LockedButton->SetVisibility(ESlateVisibility::Visible);
		}
		if (EditButton)
		{
			EditButton->SetVisibility(ESlateVisibility::Hidden);
		}
		if (DeleteButton)
		{
			DeleteButton->SetVisibility(ESlateVisibility::Hidden);
		}
	}
}

void UWorkspaceItemWidget::SetEditorMode(bool bInEditorMode)
{
	IsEditorMode = bInEditorMode;

	// Show/hide edit buttons based on editor mode
	// Use Hidden instead of Collapsed to prevent layout flickering
	if (bInEditorMode && bEditButtonVisible && !AlwaysHideButtons)
	{
		if (EditButton) EditButton->SetVisibility(ESlateVisibility::Visible);
		if (DeleteButton) DeleteButton->SetVisibility(ESlateVisibility::Visible);
	}
	else
	{
		if (EditButton) EditButton->SetVisibility(ESlateVisibility::Hidden);
		if (DeleteButton) DeleteButton->SetVisibility(ESlateVisibility::Hidden);
	}

	ProcessEditorModeCaption();
	ProcessEditorModeButtonIcon();

	// Update children
	for (UWorkspaceItemWidget* Child : WidgetList)
	{
		if (Child)
		{
			Child->SetEditorMode(bInEditorMode);
		}
	}
}

void UWorkspaceItemWidget::ProcessEditorModeCaption()
{
	// Update caption based on editor mode
	// In editor mode, might show additional info like unsaved changes indicator
}

void UWorkspaceItemWidget::ProcessEditorModeButtonIcon()
{
	// Update button icons based on editor mode state
}

FString UWorkspaceItemWidget::GetCaption() const
{
	// Use DisplayName from STDBModelRef if available, otherwise fall back to Dtmi
	// Check for English display name first, then any display name, then fall back to Dtmi
	for (const FTTcStringMapType& Entry : STDBModelRef.DisplayName.Entries)
	{
		if (Entry.Key == TEXT("en") && !Entry.Value.IsEmpty())
		{
			return Entry.Value;
		}
	}
	// Fall back to first non-empty display name
	for (const FTTcStringMapType& Entry : STDBModelRef.DisplayName.Entries)
	{
		if (!Entry.Value.IsEmpty())
		{
			return Entry.Value;
		}
	}

	// Fall back to DTMI if no display name is set
	if (!Dtmi.IsEmpty())
	{
		return Dtmi;
	}

	return TEXT("Unknown");
}

// ============================================
// Event handlers for custom events
// ============================================

void UWorkspaceItemWidget::HandleDeleteOkClicked(UWidget* CallingWidget, UObject* CallingObject)
{
	// Remove the confirmation dialog from viewport
	if (UDeleteConfirmationWidget* ConfirmDialog = Cast<UDeleteConfirmationWidget>(CallingWidget))
	{
		// Unbind delegates before removing
		ConfirmDialog->OnOkClick.RemoveDynamic(this, &UWorkspaceItemWidget::HandleDeleteOkClicked);
		ConfirmDialog->OnCancelClick.RemoveDynamic(this, &UWorkspaceItemWidget::HandleDeleteCancelClicked);
		ConfirmDialog->RemoveFromParent();
	}

	// Now broadcast the actual delete event
	OnRemoveClicked.Broadcast(this, STDBModelRef);
}

void UWorkspaceItemWidget::HandleDeleteCancelClicked()
{
	// Find and remove the confirmation dialog
	// Since we don't have a direct reference, we need to find it through CallingWidget
	// The dialog removes itself when cancel is clicked in its implementation
}

void UWorkspaceItemWidget::HandleFileCheckBoxChanged(bool bIsChecked)
{
	UE_LOG(LogTemp, Warning, TEXT("UWorkspaceItemWidget::HandleFileCheckBoxChanged - Dtmi: %s, bIsChecked: %s"), *Dtmi, bIsChecked ? TEXT("true") : TEXT("false"));

	// Prevent unchecking by re-click - only another item's selection should uncheck this
	if (!bIsChecked && FileSelectCheckBox)
	{
		FileSelectCheckBox->SetIsChecked(true);
	}

	// Select this item when clicked
	SetWorkspaceItemSelected(true);
	OnItemClicked.Broadcast(this);
}

void UWorkspaceItemWidget::HandleOnModelSelected(const FString& InDtmi, UWorkspaceItemWidget* WidgetRef, const FTTcDtdlInterfaceType& InSTDBModelRef)
{
	OnSelected.Broadcast(InDtmi, WidgetRef, InSTDBModelRef);
}

void UWorkspaceItemWidget::HandleDragCancelled(UWorkspaceItemWidget* WidgetRef, const FTTcDtdlInterfaceType& InSTDBModelData)
{
	OnWorkspaceDragCancelled.Broadcast(WidgetRef, InSTDBModelData);
}

void UWorkspaceItemWidget::HandleChildEditClicked(const FString& InConnectionName, UWorkspaceItemWidget* WorkspaceItemRef, const FTTcDtdlInterfaceType& InSTDBModelRef)
{
	// Propagate edit event up the chain
	OnEditClicked.Broadcast(InConnectionName, WorkspaceItemRef, InSTDBModelRef);
}

void UWorkspaceItemWidget::HandleChildRemoveClicked(UWorkspaceItemWidget* WorkspaceItem, const FTTcDtdlInterfaceType& InSTDBModelRef)
{
	// Propagate remove event up the chain
	OnRemoveClicked.Broadcast(WorkspaceItem, InSTDBModelRef);
}

void UWorkspaceItemWidget::Expand()
{
	// Clear existing children first
	if (ContentBox)
	{
		ContentBox->ClearChildren();
	}
	WidgetList.Empty();

	// Get connection name - use stored ConnectionName or get from backend subsystem
	FString ConnName = ConnectionName;
	if (ConnName.IsEmpty())
	{
		if (USTDBBackendSubsystem* BackendSubsystem = GEngine->GetEngineSubsystem<USTDBBackendSubsystem>())
		{
			ConnName = BackendSubsystem->GetCurrentConnectionName();
		}
	}

	// Get child models by parent DTMI (direct children only)
	TArray<FTTcDtdlInterfaceType> ChildModels;
	TArray<FString> AllDescendants = UDtdlHelperFunctionLibrary::GetModelDescendants(Dtmi, ConnName);
	for (const FString& DescendantDtmi : AllDescendants)
	{
		TArray<FString> DirectParents = UDtdlHelperFunctionLibrary::GetDirectParents(DescendantDtmi, ConnName);
		if (DirectParents.Contains(Dtmi))
		{
			FTTcDtdlInterfaceType Model;
			USTDBFunctionLibrary::GetSTDBModelByDtmi(DescendantDtmi, Model, ConnName);
			if (!Model.Dtmi.IsEmpty())
			{
				ChildModels.Add(Model);
			}
		}
	}

	// Create workspace items for each child model
	for (const FTTcDtdlInterfaceType& ChildModel : ChildModels)
	{
		// Create child workspace item widget
		UWorkspaceItemWidget* ChildItem = CreateWidget<UWorkspaceItemWidget>(this, UWorkspaceItemWidget::StaticClass());
		if (ChildItem)
		{
			// Check if this child model also has children (making it a nested folder)
			bool bChildHasChildren = UDtdlHelperFunctionLibrary::GetModelDescendants(ChildModel.Dtmi, ConnName).Num() > 0;

			// Initialize properties (matching BP ExposeOnSpawn pins)
			ChildItem->ConnectionName = ConnName;
			ChildItem->Dtmi = ChildModel.Dtmi;
			ChildItem->STDBModelRef = ChildModel;
			ChildItem->FileTreeBase = FileTreeBase;
			ChildItem->IsEditorMode = IsEditorMode;
			ChildItem->bEditButtonVisible = bEditButtonVisible;
			ChildItem->AlwaysHideButtons = AlwaysHideButtons;
			ChildItem->IsSelected = false;
			ChildItem->IsCollapsed = true;  // Start collapsed by default
			ChildItem->bIsParentItem = bChildHasChildren;  // Set parent flag for directory mode display

			// Initialize the workspace item (sets up widget switcher, caption, etc.)
			ChildItem->InitWorkspaceItem();

			// Add to ContentBox
			if (ContentBox)
			{
				ContentBox->AddChild(ChildItem);
			}

			// Add to widget list for tracking
			WidgetList.Add(ChildItem);

			// Bind child's delegates to propagate events up
			ChildItem->OnSelected.AddDynamic(this, &UWorkspaceItemWidget::HandleOnModelSelected);
			ChildItem->OnWorkspaceDragCancelled.AddDynamic(this, &UWorkspaceItemWidget::HandleDragCancelled);
			ChildItem->OnEditClicked.AddDynamic(this, &UWorkspaceItemWidget::HandleChildEditClicked);
			ChildItem->OnRemoveClicked.AddDynamic(this, &UWorkspaceItemWidget::HandleChildRemoveClicked);

			// Bind OnItemClicked to FileTreeBase so child items can be selected
			if (FileTreeBase)
			{
				ChildItem->OnItemClicked.AddDynamic(FileTreeBase, &UFileTreeBaseWidget::HandleWorkspaceItemClicked);
			}
		}
	}
}
