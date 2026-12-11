// Copyright 2026 Arvikasoft.

#include "UI/Widgets/TooltipWidget.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Blueprint/WidgetTree.h"
#include "Fonts/SlateFontInfo.h"
#include "Engine/Texture2D.h"

UTooltipWidget::UTooltipWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
}

TSharedRef<SWidget> UTooltipWidget::RebuildWidget()
{
    if (!bWidgetTreeBuilt)
    {
        BuildWidgetTree();
        bWidgetTreeBuilt = true;
    }

    return Super::RebuildWidget();
}

void UTooltipWidget::BuildWidgetTree()
{
    // Colors — semi-transparent dark pill to match twin/pawn label style
    const FLinearColor ShadowColor(0.0f, 0.0f, 0.0f, 0.5f);  // Semi-transparent shadow
    const FLinearColor MainBorderColor(0.02f, 0.02f, 0.02f, 0.9f);  // Dark semi-transparent
    const FLinearColor TextColor(1.0f, 1.0f, 1.0f, 1.0f);  // White
    const FVector4 ShadowRadii(8.0f, 8.0f, 8.0f, 8.0f);

    // Create root overlay (named Overlay_0 in BP)
    RootOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_0"));
    RootOverlay->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    WidgetTree->RootWidget = RootOverlay;

    // Create shadow border (Border_71 in BP) - offset down by 1 pixel for shadow effect
    ShadowBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border_71"));
    ShadowBorder->SetPadding(FMargin(4.0f, 2.0f, 4.0f, 2.0f));
    ShadowBorder->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
    ShadowBorder->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);

    // Configure shadow brush with RoundedBox and FixedRadius
    FSlateBrush ShadowBrush;
    ShadowBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
    ShadowBrush.TintColor = FSlateColor(FLinearColor::White);
    ShadowBrush.ImageSize = FVector2D(32.0f, 32.0f);
    ShadowBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
    ShadowBrush.OutlineSettings.CornerRadii = ShadowRadii;
    ShadowBorder->SetBrush(ShadowBrush);
    ShadowBorder->SetBrushColor(ShadowColor);

    // Apply render transform for shadow offset (Y = 1)
    ShadowBorder->SetRenderTranslation(FVector2D(0.0f, 1.0f));
    RootOverlay->AddChild(ShadowBorder);
    if (UOverlaySlot* ShadowSlot = Cast<UOverlaySlot>(ShadowBorder->Slot))
    {
        ShadowSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        ShadowSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
    }

    // Create main border (named Border in BP) with gradient background
    MainBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border"));
    MainBorder->SetPadding(FMargin(4.0f));
    MainBorder->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
    MainBorder->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);

    // Configure main border brush with texture and RoundedBox (from JSON)
    FSlateBrush MainBrush;
    MainBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
    MainBrush.ImageSize = FVector2D(32.0f, 32.0f);
    MainBrush.TintColor = FSlateColor(FLinearColor::White);
    MainBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
    MainBrush.OutlineSettings.CornerRadii = ShadowRadii;
    MainBrush.OutlineSettings.Color = FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.1f));
    MainBrush.OutlineSettings.Width = 1.0f;
    MainBorder->SetBrush(MainBrush);
    MainBorder->SetBrushColor(MainBorderColor);

    RootOverlay->AddChild(MainBorder);
    if (UOverlaySlot* MainSlot = Cast<UOverlaySlot>(MainBorder->Slot))
    {
        MainSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        MainSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
    }

    // Create tooltip text (named Text in BP)
    TooltipTextBlock = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Text"));
    TooltipTextBlock->SetText(DisplayText);
    TooltipTextBlock->SetColorAndOpacity(FSlateColor(TextColor));
    TooltipTextBlock->SetJustification(ETextJustify::Center);

    // Font: Roboto Light, Size 9
    FSlateFontInfo FontInfo = TooltipTextBlock->GetFont();
    FontInfo.Size = 9;
    FontInfo.TypefaceFontName = FName(TEXT("Regular"));
    TooltipTextBlock->SetFont(FontInfo);

    MainBorder->AddChild(TooltipTextBlock);
    if (UBorderSlot* TextSlot = Cast<UBorderSlot>(TooltipTextBlock->Slot))
    {
        TextSlot->SetPadding(FMargin(4.0f));
        TextSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
        TextSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
    }
}

void UTooltipWidget::NativePreConstruct()
{
    Super::NativePreConstruct();

    if (TooltipTextBlock)
    {
        TooltipTextBlock->SetText(DisplayText);
    }
}

void UTooltipWidget::SetDisplayText(FText InText)
{
    DisplayText = InText;
    if (TooltipTextBlock)
    {
        TooltipTextBlock->SetText(DisplayText);
    }

    // When switching back to plain text mode, restore the text block as MainBorder's child
    if (MainBorder && TooltipTextBlock && TooltipTextBlock->GetParent() != MainBorder)
    {
        MainBorder->ClearChildren();
        MainBorder->AddChild(TooltipTextBlock);
    }
}

void UTooltipWidget::SetTableContent(const TArray<TPair<FString, FString>>& Rows)
{
    if (!MainBorder || !WidgetTree)
    {
        return;
    }

    // Check if there are any displayable non-Name rows
    bool bHasPropertyRows = false;
    for (const auto& Row : Rows)
    {
        if (Row.Key != TEXT("Name") && !Row.Value.IsEmpty() && Row.Value != TEXT("\u2014"))
        {
            bHasPropertyRows = true;
            break;
        }
    }

    // Remove current child from MainBorder and build a vertical box with table rows
    MainBorder->ClearChildren();

    // If no property rows, just show the name as plain text
    if (!bHasPropertyRows)
    {
        for (const auto& Row : Rows)
        {
            if (Row.Key == TEXT("Name"))
            {
                SetDisplayText(FText::FromString(Row.Value));
                return;
            }
        }
        return;
    }

    USizeBox* SizeBoxWrapper = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("TooltipSizeBox"));
    SizeBoxWrapper->SetMinDesiredWidth(280.0f);
    MainBorder->AddChild(SizeBoxWrapper);

    UVerticalBox* VBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("HeroVBox"));
    SizeBoxWrapper->AddChild(VBox);

    const FLinearColor RowBorderColor(0.0f, 0.0f, 0.0f, 0.0f);
    const FLinearColor KeyColor(0.7f, 0.7f, 0.7f, 1.0f);
    const FLinearColor ValueColor(1.0f, 1.0f, 1.0f, 1.0f);
    const FLinearColor ValueBorderFill(1.0f, 1.0f, 1.0f, 0.05f);

    for (int32 i = 0; i < Rows.Num(); ++i)
    {
        if (Rows[i].Key != TEXT("Name"))
        {
            continue;
        }

        UTextBlock* HeaderText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HeroHeader"));
        HeaderText->SetText(FText::FromString(Rows[i].Value));
        HeaderText->SetColorAndOpacity(FSlateColor(ValueColor));
        HeaderText->SetJustification(ETextJustify::Center);
        {
            FSlateFontInfo Font = HeaderText->GetFont();
            Font.Size = 9;
            Font.TypefaceFontName = FName(TEXT("Regular"));
            HeaderText->SetFont(Font);
        }

        VBox->AddChild(HeaderText);
        if (UVerticalBoxSlot* HeaderSlot = Cast<UVerticalBoxSlot>(HeaderText->Slot))
        {
            HeaderSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
            HeaderSlot->SetPadding(FMargin(8.0f, 2.0f, 8.0f, 4.0f));
        }

        break;
    }

    for (int32 i = 0; i < Rows.Num(); ++i)
    {
        const FString& Key = Rows[i].Key;
        const FString& Value = Rows[i].Value;
        if (Key == TEXT("Name"))
        {
            continue;
        }

        // Border wrapping each row
        UBorder* RowBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(),
            *FString::Printf(TEXT("RowBorder_%d"), i));

        FSlateBrush RowBrush;
        RowBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
        RowBrush.TintColor = FSlateColor(FLinearColor::White);
        RowBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        RowBrush.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
        RowBrush.OutlineSettings.Color = FSlateColor(RowBorderColor);
        RowBrush.OutlineSettings.Width = 0.0f;
        RowBorder->SetBrush(RowBrush);
        RowBorder->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.15f));
        RowBorder->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 0.0f));

        VBox->AddChild(RowBorder);
        if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(RowBorder->Slot))
        {
            RowSlot->SetPadding(FMargin(0.0f, i > 0 ? 2.0f : 0.0f, 0.0f, 0.0f));
            RowSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        }

       UHorizontalBox* RowContent = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),
            *FString::Printf(TEXT("RowContent_%d"), i));
        RowBorder->AddChild(RowContent);

        // Key text
        UTextBlock* KeyText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),
            *FString::Printf(TEXT("Key_%d"), i));
        KeyText->SetText(FText::FromString(Key));
        KeyText->SetAutoWrapText(true);
        KeyText->SetColorAndOpacity(FSlateColor(KeyColor));
        {
            FSlateFontInfo Font = KeyText->GetFont();
            Font.Size = 9;
            Font.TypefaceFontName = FName(TEXT("Regular"));
            KeyText->SetFont(Font);
        }
        RowContent->AddChild(KeyText);
      if (UHorizontalBoxSlot* KeySlot = Cast<UHorizontalBoxSlot>(KeyText->Slot))
        {
            KeySlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
            KeySlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
            KeySlot->SetPadding(FMargin(4.0f, 0.0f, 4.0f, 0.0f));
            KeySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        }

     UBorder* ValueBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(),
            *FString::Printf(TEXT("ValueBorder_%d"), i));
        FSlateBrush ValueBrush;
        ValueBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
        ValueBrush.TintColor = FSlateColor(FLinearColor::White);
        ValueBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        ValueBrush.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
        ValueBrush.OutlineSettings.Color = FSlateColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f));
        ValueBrush.OutlineSettings.Width = 1.0f;
        ValueBorder->SetBrush(ValueBrush);
        ValueBorder->SetBrushColor(ValueBorderFill);
        ValueBorder->SetPadding(FMargin(4.0f));
        RowContent->AddChild(ValueBorder);
        if (UHorizontalBoxSlot* ValueBorderSlot = Cast<UHorizontalBoxSlot>(ValueBorder->Slot))
        {
            ValueBorderSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
            ValueBorderSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
            ValueBorderSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        }

        // Value text inside its own border
        UTextBlock* ValText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),
            *FString::Printf(TEXT("Val_%d"), i));
        ValText->SetText(FText::FromString(Value));
        ValText->SetColorAndOpacity(FSlateColor(ValueColor));
        ValText->SetAutoWrapText(true);
        ValText->SetJustification(ETextJustify::Left);
        {
            FSlateFontInfo Font = ValText->GetFont();
            Font.Size = 9;
            Font.TypefaceFontName = FName(TEXT("Regular"));
            ValText->SetFont(Font);
        }
      ValueBorder->AddChild(ValText);
        if (UBorderSlot* ValSlot = Cast<UBorderSlot>(ValText->Slot))
        {
         ValSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
            ValSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
        }
    }
}
