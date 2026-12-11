// Copyright 2026 Arvikasoft.

#include "UI/Widgets/DialogEmptyWidget.h"
#include "UI/Widgets/TitleBarWidget.h"
#include "UI/Widgets/DialogBodyWidget.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/NamedSlot.h"
#include "Components/Border.h"
#include "Blueprint/WidgetTree.h"

UDialogEmptyWidget::UDialogEmptyWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TSharedRef<SWidget> UDialogEmptyWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}

	return Super::RebuildWidget();
}

void UDialogEmptyWidget::BuildWidgetTree()
{
	// Create root VerticalBox
	VerticalBox_0 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_0"));
	VerticalBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetTree->RootWidget = VerticalBox_0;

	// Create WB_TitleBar (UTitleBarWidget)
	WB_TitleBar = CreateWidget<UTitleBarWidget>(this, UTitleBarWidget::StaticClass());
	if (WB_TitleBar)
	{
		WB_TitleBar->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		VerticalBox_0->AddChild(WB_TitleBar);

		if (UVerticalBoxSlot* TitleBarSlot = Cast<UVerticalBoxSlot>(WB_TitleBar->Slot))
		{
			TitleBarSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			TitleBarSlot->SetPadding(FMargin(0.0f));
			TitleBarSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
			TitleBarSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		}
	}

	// Create WBP_DialogBody (UDialogBodyWidget)
	WBP_DialogBody = CreateWidget<UDialogBodyWidget>(this, UDialogBodyWidget::StaticClass());
	if (WBP_DialogBody)
	{
		WBP_DialogBody->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		// Force the widget tree to be built so WidgetContainer is available
		WBP_DialogBody->TakeWidget();
		VerticalBox_0->AddChild(WBP_DialogBody);

		if (UVerticalBoxSlot* DialogBodySlot = Cast<UVerticalBoxSlot>(WBP_DialogBody->Slot))
		{
			DialogBodySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			DialogBodySlot->SetPadding(FMargin(0.0f));
			// Alignment will be set in NativePreConstruct based on IsExpandToFit
			DialogBodySlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
			DialogBodySlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Top);
		}
	}

	// Create WidgetContainerInternal NamedSlot and add it to WBP_DialogBody's WidgetContainer
	WidgetContainerInternal = WidgetTree->ConstructWidget<UNamedSlot>(UNamedSlot::StaticClass(), TEXT("WidgetContainerInternal"));
	if (WidgetContainerInternal && WBP_DialogBody && WBP_DialogBody->WidgetContainer)
	{
		// The NamedSlot is placed as content inside DialogBody's WidgetContainer
		// This allows users to put content into DialogEmpty's WidgetContainerInternal,
		// which then flows into the DialogBody
		WidgetContainerInternal->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		WBP_DialogBody->WidgetContainer->AddChild(WidgetContainerInternal);
	}
}

void UDialogEmptyWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	// Configure WB_TitleBar
	if (WB_TitleBar)
	{
		// Set title text
		WB_TitleBar->SetText(Title);

		// Set close button visibility based on IsHasCloseButton
		// Access CloseButtonBorder through the widget (it's a UPROPERTY)
		if (UBorder* CloseButtonBorder = Cast<UBorder>(WB_TitleBar->GetWidgetFromName(TEXT("CloseButtonBorder"))))
		{
			CloseButtonBorder->SetVisibility(IsHasCloseButton ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		}

		// Set font size
		WB_TitleBar->SetFontSize(FontSize);
	}

	// Configure WBP_DialogBody
	if (WBP_DialogBody)
	{
		// Set colors
		WBP_DialogBody->SetDialogBackgroundColor(DialogBackgroundColor);
		WBP_DialogBody->SetDialogBorderColor(DialogBorderColor);

		// Adjust alignment based on IsExpandToFit
		if (UVerticalBoxSlot* DialogBodySlot = Cast<UVerticalBoxSlot>(WBP_DialogBody->Slot))
		{
			if (IsExpandToFit)
			{
				DialogBodySlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
				DialogBodySlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
			}
			else
			{
				DialogBodySlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
				DialogBodySlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Top);
			}
		}

		// Set interior padding
		WBP_DialogBody->SetInteriorPadding(InteriorPadding);

		// Handle context menu mode
		if (IsForContextMenu)
		{
			WBP_DialogBody->SetNoCornersRounded();
		}
	}

	// Set title bar visibility
	SetTitleBarVisible(IsTitleBarVisible);
}

void UDialogEmptyWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Bind to title bar's close button delegate
	if (WB_TitleBar)
	{
		WB_TitleBar->OnCloseButtonClicked.AddDynamic(this, &UDialogEmptyWidget::HandleTitleBarCloseButtonClicked);
	}
}

void UDialogEmptyWidget::NativeDestruct()
{
	// Unbind from title bar's close button delegate
	if (WB_TitleBar)
	{
		WB_TitleBar->OnCloseButtonClicked.RemoveDynamic(this, &UDialogEmptyWidget::HandleTitleBarCloseButtonClicked);
	}

	Super::NativeDestruct();
}

void UDialogEmptyWidget::HandleTitleBarCloseButtonClicked()
{
	// Forward the close button click to our own delegate
	CloseButtonClicked.Broadcast();
}

void UDialogEmptyWidget::SetDialogBorderColor(FLinearColor Color)
{
	if (WBP_DialogBody)
	{
		WBP_DialogBody->SetDialogBorderColor(Color);
	}
}

void UDialogEmptyWidget::SetTitleBarVisible(bool bIsTitleBarVisible)
{
	if (WB_TitleBar)
	{
		// Set title bar visibility
		WB_TitleBar->SetVisibility(bIsTitleBarVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);

		// Also update close button border visibility if title bar is visible
		if (bIsTitleBarVisible)
		{
			if (UBorder* CloseButtonBorder = Cast<UBorder>(WB_TitleBar->GetWidgetFromName(TEXT("CloseButtonBorder"))))
			{
				CloseButtonBorder->SetVisibility(IsHasCloseButton ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
			}
		}
	}

	// Adjust dialog body corners based on title bar visibility
	if (WBP_DialogBody)
	{
		if (bIsTitleBarVisible)
		{
			// Title bar visible - only bottom corners rounded (default)
			WBP_DialogBody->SetAllCornersRounded(false);
		}
		else
		{
			// Title bar hidden - all corners rounded
			WBP_DialogBody->SetAllCornersRounded(true);
		}
	}
}

void UDialogEmptyWidget::SetInteriorPadding(FMargin InPadding)
{
	if (WBP_DialogBody)
	{
		WBP_DialogBody->SetInteriorPadding(InPadding);
	}
}

void UDialogEmptyWidget::SetTitle(const FText& InTitle)
{
	Title = InTitle;
	if (WB_TitleBar)
	{
		WB_TitleBar->SetText(InTitle);
	}
}
