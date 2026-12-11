// Copyright 2026 Arvikasoft.

#include "UI/Widgets/DialogBodyWidget.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/NamedSlot.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"

UDialogBodyWidget::UDialogBodyWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Default colors from blueprint
	DialogBorderColor = FLinearColor(0.005208f, 0.005208f, 0.005208f, 1.0f);
	DialogBackgroundColor = FLinearColor(0.020833f, 0.020833f, 0.020833f, 1.0f);
	InteriorPadding = FMargin(5.0f, 5.0f, 5.0f, 5.0f);

	InitializeBrushStyles();
}

void UDialogBodyWidget::InitializeBrushStyles()
{
	// Configure default brush (bottom corners rounded - (1,1,4,4) from JSON)
	BrushDefault.DrawAs = ESlateBrushDrawType::RoundedBox;
	BrushDefault.ImageSize = FVector2D(32.0f, 32.0f);
	BrushDefault.OutlineSettings.CornerRadii = FVector4(1.0f, 1.0f, 4.0f, 4.0f);
	BrushDefault.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;

	// Configure all corners rounded brush
	BrushAllRounded.DrawAs = ESlateBrushDrawType::RoundedBox;
	BrushAllRounded.ImageSize = FVector2D(32.0f, 32.0f);
	BrushAllRounded.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
	BrushAllRounded.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;

	// Configure no corners rounded brush (box)
	BrushNoRounded.DrawAs = ESlateBrushDrawType::Box;
	BrushNoRounded.ImageSize = FVector2D(32.0f, 32.0f);
}

TSharedRef<SWidget> UDialogBodyWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}

	return Super::RebuildWidget();
}

void UDialogBodyWidget::BuildWidgetTree()
{
	// Create root overlay (Overlay_0)
	Overlay_0 = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_0"));
	Overlay_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetTree->RootWidget = Overlay_0;

	// Create outer border (Border_1 - for border color) with RoundedBox and bottom corners rounded (0,0,4,4)
	Border_1 = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border_1"));
	Border_1->SetPadding(FMargin(1.0f, 0.0f, 1.0f, 1.0f));  // Left, Top, Right, Bottom
	Border_1->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
	Border_1->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);

	// Configure outer border brush with RoundedBox and bottom corners
	FSlateBrush OuterBrush;
	OuterBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	OuterBrush.TintColor = FSlateColor(DialogBorderColor);
	OuterBrush.ImageSize = FVector2D(32.0f, 32.0f);
	OuterBrush.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 4.0f, 4.0f);
	OuterBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	Border_1->SetBrush(OuterBrush);

	Overlay_0->AddChild(Border_1);
	if (UOverlaySlot* Border_1_Slot = Cast<UOverlaySlot>(Border_1->Slot))
	{
		Border_1_Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		Border_1_Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create inner border (Border_0 - for background color) with RoundedBox and bottom corners rounded (0,0,4,4)
	Border_0 = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border_0"));
	Border_0->SetPadding(FMargin(5.0f, 5.0f, 5.0f, 5.0f));
	Border_0->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
	Border_0->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);

	// Configure inner border brush with RoundedBox and bottom corners
	FSlateBrush InnerBrush;
	InnerBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	InnerBrush.TintColor = FSlateColor(DialogBackgroundColor);
	InnerBrush.ImageSize = FVector2D(32.0f, 32.0f);
	InnerBrush.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 4.0f, 4.0f);
	InnerBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	Border_0->SetBrush(InnerBrush);

	Border_1->AddChild(Border_0);
	if (UBorderSlot* Border_0_Slot = Cast<UBorderSlot>(Border_0->Slot))
	{
		Border_0_Slot->SetPadding(FMargin(1.0f, 0.0f, 1.0f, 1.0f));
		Border_0_Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		Border_0_Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create named slot for content (WidgetContainer)
	WidgetContainer = WidgetTree->ConstructWidget<UNamedSlot>(UNamedSlot::StaticClass(), TEXT("WidgetContainer"));
	WidgetContainer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Border_0->AddChild(WidgetContainer);
	if (UBorderSlot* WidgetContainer_Slot = Cast<UBorderSlot>(WidgetContainer->Slot))
	{
		WidgetContainer_Slot->SetPadding(InteriorPadding);
		WidgetContainer_Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		WidgetContainer_Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Add pending content if SetContentWidget was called before BuildWidgetTree
	if (PendingContent)
	{
		WidgetContainer->AddChild(PendingContent);
	}
}

void UDialogBodyWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	SetDialogBackgroundColor(DialogBackgroundColor);
	SetDialogBorderColor(DialogBorderColor);
	SetInteriorPadding(InteriorPadding);
}

void UDialogBodyWidget::SetDialogBackgroundColor(FLinearColor InBrushColor)
{
	DialogBackgroundColor = InBrushColor;
	if (Border_0)
	{
		// Update brush while preserving RoundedBox settings
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(InBrushColor);
		Brush.ImageSize = FVector2D(32.0f, 32.0f);
		Brush.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 4.0f, 4.0f);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Border_0->SetBrush(Brush);
	}
}

void UDialogBodyWidget::SetDialogBorderColor(FLinearColor InBrushColor)
{
	DialogBorderColor = InBrushColor;
	if (Border_1)
	{
		// Update brush while preserving RoundedBox settings
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(InBrushColor);
		Brush.ImageSize = FVector2D(32.0f, 32.0f);
		Brush.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 4.0f, 4.0f);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Border_1->SetBrush(Brush);
	}
}

void UDialogBodyWidget::SetAllCornersRounded(bool bIsAllCornersRounded)
{
	if (Border_1)
	{
		// Copy the brush template and apply the current border color
		FSlateBrush Brush = bIsAllCornersRounded ? BrushAllRounded : BrushDefault;
		Brush.TintColor = FSlateColor(DialogBorderColor);
		Border_1->SetBrush(Brush);

		// Adjust padding based on corner style
		float TopPadding = bIsAllCornersRounded ? 1.0f : 0.0f;
		Border_1->SetPadding(FMargin(1.0f, TopPadding, 1.0f, 1.0f));
	}
}

void UDialogBodyWidget::SetNoCornersRounded()
{
	if (Border_0)
	{
		// Copy brush template and apply current background color
		FSlateBrush InnerBrush = BrushNoRounded;
		InnerBrush.TintColor = FSlateColor(DialogBackgroundColor);
		Border_0->SetBrush(InnerBrush);
	}

	if (Border_1)
	{
		// Copy brush template and apply current border color
		FSlateBrush OuterBrush = BrushNoRounded;
		OuterBrush.TintColor = FSlateColor(DialogBorderColor);
		Border_1->SetBrush(OuterBrush);
		Border_1->SetPadding(FMargin(1.0f, 1.0f, 1.0f, 1.0f));
	}
}

void UDialogBodyWidget::SetInteriorPadding(FMargin InPadding)
{
	InteriorPadding = InPadding;
	if (WidgetContainer)
	{
		if (UBorderSlot* BorderSlot = UWidgetLayoutLibrary::SlotAsBorderSlot(WidgetContainer))
		{
			BorderSlot->SetPadding(InPadding);
		}
	}
}

void UDialogBodyWidget::SetContentWidget(UWidget* Content)
{
	PendingContent = Content;

	// If WidgetContainer is already created, add the content now
	if (WidgetContainer && Content)
	{
		WidgetContainer->AddChild(Content);
	}
}
