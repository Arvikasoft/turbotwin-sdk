// Copyright 2026 Arvikasoft.

#include "UI/Widgets/JsonViewerWidget.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/RichTextBlock.h"
#include "Components/MultiLineEditableTextBox.h"
#include "Blueprint/WidgetTree.h"
#include "Styling/SlateTypes.h"
#include "Fonts/SlateFontInfo.h"
#include "Kismet/KismetTextLibrary.h"
#include "GenericUtilityFunctions.h"
#include "Engine/DataTable.h"

UJsonViewerWidget::UJsonViewerWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UDataTable> SyntaxTableFinder(TEXT("/TurboTwin/DataTables/DT_JsonSyntax.DT_JsonSyntax"));
	JsonSyntaxTable = SyntaxTableFinder.Object;

	static ConstructorHelpers::FObjectFinder<UObject> ConsolasFontFinder(TEXT("/Engine/EngineFonts/DroidSansMono.DroidSansMono"));
	ConsolasFontObject = ConsolasFontFinder.Object;
}

TSharedRef<SWidget> UJsonViewerWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}

	return Super::RebuildWidget();
}

void UJsonViewerWidget::BuildWidgetTree()
{
	// Colors from blueprint
	const FLinearColor BorderColor(0.011458f, 0.011458f, 0.011458f, 1.0f);
	const FLinearColor PlaceholderTextColor(1.0f, 1.0f, 1.0f, 0.2f);
	const FLinearColor TransparentOutline(0.0f, 0.0f, 0.0f, 0.0f);

	// Create root border (Border_5)
	Border_5 = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border_5"));
	Border_5->SetPadding(FMargin(2.0f));
	Border_5->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
	Border_5->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);

	// Configure border brush with RoundedBox and 4px corner radii
	FSlateBrush BorderBrush;
	BorderBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	BorderBrush.TintColor = FSlateColor(BorderColor);
	BorderBrush.ImageSize = FVector2D(32.0f, 32.0f);
	BorderBrush.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
	BorderBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	BorderBrush.OutlineSettings.Color = FSlateColor(TransparentOutline);
	Border_5->SetBrush(BorderBrush);

	WidgetTree->RootWidget = Border_5;

	// Create main overlay (Overlay_0)
	Overlay_0 = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_0"));
	Overlay_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Border_5->AddChild(Overlay_0);
	if (UBorderSlot* Overlay_0_Slot = Cast<UBorderSlot>(Overlay_0->Slot))
	{
		Overlay_0_Slot->SetPadding(FMargin(2.0f));
		Overlay_0_Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		Overlay_0_Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create placeholder scale box (ScaleBox_0 - centered, scales to fit)
	ScaleBox_0 = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("ScaleBox_0"));
	ScaleBox_0->SetStretch(EStretch::ScaleToFit);
	ScaleBox_0->SetStretchDirection(EStretchDirection::Both);
	ScaleBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Overlay_0->AddChild(ScaleBox_0);
	if (UOverlaySlot* ScaleBox_0_Slot = Cast<UOverlaySlot>(ScaleBox_0->Slot))
	{
		ScaleBox_0_Slot->SetPadding(FMargin(0.0f));
		ScaleBox_0_Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		ScaleBox_0_Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Create placeholder text "JSON" (Placeholder_Json_Area)
	Placeholder_Json_Area = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Placeholder_Json_Area"));
	Placeholder_Json_Area->SetText(FText::FromString(TEXT("JSON")));
	Placeholder_Json_Area->SetColorAndOpacity(FSlateColor(PlaceholderTextColor));

	// Font: Roboto Light, Size 48
	FSlateFontInfo PlaceholderFont = Placeholder_Json_Area->GetFont();
	PlaceholderFont.Size = 48;
	PlaceholderFont.TypefaceFontName = FName(TEXT("Light"));
	Placeholder_Json_Area->SetFont(PlaceholderFont);

	ScaleBox_0->AddChild(Placeholder_Json_Area);
	if (UScaleBoxSlot* Placeholder_Json_Area_Slot = Cast<UScaleBoxSlot>(Placeholder_Json_Area->Slot))
	{
		// Note: ScaleBoxSlot doesn't support padding (deprecated in UE 5.1)
		Placeholder_Json_Area_Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		Placeholder_Json_Area_Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Create horizontal scroll box (ScrollBox_0)
	ScrollBox_0 = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("ScrollBox_0"));
	ConfigureScrollBoxStyle(ScrollBox_0, true);
	ScrollBox_0->SetOrientation(EOrientation::Orient_Horizontal);
	ScrollBox_0->SetScrollBarVisibility(ESlateVisibility::Visible);
	ScrollBox_0->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
	ScrollBox_0->SetScrollbarThickness(FVector2D(9.0f, 9.0f));
	ScrollBox_0->SetScrollbarPadding(FMargin(2.0f));
	ScrollBox_0->SetAllowOverscroll(true);
	ScrollBox_0->SetClipping(EWidgetClipping::ClipToBounds);
	Overlay_0->AddChild(ScrollBox_0);
	if (UOverlaySlot* ScrollBox_0_Slot = Cast<UOverlaySlot>(ScrollBox_0->Slot))
	{
		ScrollBox_0_Slot->SetPadding(FMargin(0.0f));
		ScrollBox_0_Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ScrollBox_0_Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create vertical scroll box (ScrollBox_99 - nested for 2D scrolling)
	ScrollBox_99 = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("ScrollBox_99"));
	ConfigureScrollBoxStyle(ScrollBox_99, false);
	ScrollBox_99->SetOrientation(EOrientation::Orient_Vertical);
	ScrollBox_99->SetScrollBarVisibility(ESlateVisibility::Visible);
	ScrollBox_99->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
	ScrollBox_99->SetScrollbarThickness(FVector2D(9.0f, 9.0f));
	ScrollBox_99->SetScrollbarPadding(FMargin(2.0f));
	ScrollBox_99->SetAllowOverscroll(true);
	ScrollBox_99->SetClipping(EWidgetClipping::ClipToBounds);
	ScrollBox_0->AddChild(ScrollBox_99);
	if (UScrollBoxSlot* ScrollBox_99_Slot = Cast<UScrollBoxSlot>(ScrollBox_99->Slot))
	{
		ScrollBox_99_Slot->SetPadding(FMargin(0.0f));
		ScrollBox_99_Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ScrollBox_99_Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create content overlay (Overlay_2)
	Overlay_2 = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_2"));
	Overlay_2->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	ScrollBox_99->AddChild(Overlay_2);
	if (UScrollBoxSlot* Overlay_2_Slot = Cast<UScrollBoxSlot>(Overlay_2->Slot))
	{
		Overlay_2_Slot->SetPadding(FMargin(0.0f));
		Overlay_2_Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		Overlay_2_Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create rich text block for syntax-highlighted JSON (JsonRichText)
	JsonRichText = WidgetTree->ConstructWidget<URichTextBlock>(URichTextBlock::StaticClass(), TEXT("JsonRichText"));
	JsonRichText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	// Use the pre-loaded JSON syntax data table
	if (JsonSyntaxTable)
	{
		JsonRichText->SetTextStyleSet(JsonSyntaxTable);
	}

	// Configure default text style
	FTextBlockStyle DefaultStyle;
	FSlateFontInfo RichTextFont;
	RichTextFont.Size = 24;
	DefaultStyle.SetFont(RichTextFont);
	DefaultStyle.SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.0f, 1.0f, 1.0f))); // Magenta fallback
	JsonRichText->SetDefaultTextStyle(DefaultStyle);

	Overlay_2->AddChild(JsonRichText);
	if (UOverlaySlot* JsonRichText_Slot = Cast<UOverlaySlot>(JsonRichText->Slot))
	{
		JsonRichText_Slot->SetPadding(FMargin(0.0f));
		JsonRichText_Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		JsonRichText_Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create multi-line editable text box (JSONText - for copy/select functionality, text is transparent)
	JSONText = WidgetTree->ConstructWidget<UMultiLineEditableTextBox>(UMultiLineEditableTextBox::StaticClass(), TEXT("JSONText"));
	JSONText->SetIsReadOnly(true);

	// Configure text box style with transparent text (actual display is handled by RichTextBlock)
	FEditableTextBoxStyle TextBoxStyle;

	// Background images - dark, near transparent
	const FLinearColor TextBoxBgColor(0.003f, 0.003f, 0.003f, 1.0f);
	auto ConfigureTextBoxBrush = [&TextBoxBgColor](FSlateBrush& Brush)
	{
		Brush.DrawAs = ESlateBrushDrawType::Box;
		Brush.TintColor = FSlateColor(TextBoxBgColor);
		Brush.ImageSize = FVector2D(0.0f, 0.0f);
		Brush.Margin = FMargin(0.25f);
	};
	ConfigureTextBoxBrush(TextBoxStyle.BackgroundImageNormal);
	ConfigureTextBoxBrush(TextBoxStyle.BackgroundImageHovered);
	ConfigureTextBoxBrush(TextBoxStyle.BackgroundImageFocused);
	ConfigureTextBoxBrush(TextBoxStyle.BackgroundImageReadOnly);

	// Text style - transparent text color (Consolas font, size 10.5)
	FTextBlockStyle TextStyle;
	FSlateFontInfo ConsolasFont;
	ConsolasFont.FontObject = ConsolasFontObject;
	ConsolasFont.Size = 10.5f;
	ConsolasFont.TypefaceFontName = FName(TEXT("Default"));
	TextStyle.SetFont(ConsolasFont);
	TextStyle.SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.0f))); // Transparent text
	TextStyle.SetSelectedBackgroundColor(FSlateColor(FLinearColor(0.145833f, 0.470036f, 1.0f, 0.3f)));
	TextStyle.SetHighlightColor(FLinearColor(0.02f, 0.3f, 0.0f, 1.0f));
	TextBoxStyle.SetTextStyle(TextStyle);

	// Foreground/background colors
	TextBoxStyle.ForegroundColor = FSlateColor(FLinearColor(1.0f, 0.0f, 1.0f, 0.0f)); // Transparent
	TextBoxStyle.BackgroundColor = FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.0f)); // Transparent
	TextBoxStyle.ReadOnlyForegroundColor = FSlateColor(FLinearColor(1.0f, 0.0f, 1.0f, 1.0f));
	TextBoxStyle.FocusedForegroundColor = FSlateColor(FLinearColor(1.0f, 0.0f, 1.0f, 1.0f));

	// Scrollbar style
	FScrollBarStyle ScrollBarStyle;
	const FLinearColor ScrollThumbNormal(0.075521f, 0.075521f, 0.075521f, 1.0f);
	const FLinearColor ScrollThumbHovered(0.140625f, 0.140625f, 0.140625f, 1.0f);
	const FLinearColor ScrollThumbDragged(0.039062f, 0.039062f, 0.039062f, 1.0f);
	ScrollBarStyle.NormalThumbImage.TintColor = FSlateColor(ScrollThumbNormal);
	ScrollBarStyle.HoveredThumbImage.TintColor = FSlateColor(ScrollThumbHovered);
	ScrollBarStyle.DraggedThumbImage.TintColor = FSlateColor(ScrollThumbDragged);
	ScrollBarStyle.Thickness = 15.0f;
	TextBoxStyle.ScrollBarStyle = ScrollBarStyle;

	JSONText->WidgetStyle = TextBoxStyle;

	Overlay_2->AddChild(JSONText);
	if (UOverlaySlot* JSONText_Slot = Cast<UOverlaySlot>(JSONText->Slot))
	{
		JSONText_Slot->SetPadding(FMargin(-1.0f, 0.0f, 0.0f, 0.0f)); // Left=-1 from JSON
		JSONText_Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		JSONText_Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}
}

void UJsonViewerWidget::ConfigureScrollBoxStyle(UScrollBox* ScrollBox, bool bHorizontal)
{
	if (!ScrollBox)
	{
		return;
	}

	// Scrollbar thumb colors from blueprint
	const FLinearColor ThumbNormal(0.075521f, 0.075521f, 0.075521f, 1.0f);
	const FLinearColor ThumbHovered(0.140625f, 0.140625f, 0.140625f, 1.0f);
	const FLinearColor ThumbDragged(0.039062f, 0.039062f, 0.039062f, 1.0f);

	FScrollBoxStyle BoxStyle;
	BoxStyle.BarThickness = 9.0f;

	FScrollBarStyle BarStyle;
	BarStyle.NormalThumbImage.TintColor = FSlateColor(ThumbNormal);
	BarStyle.NormalThumbImage.DrawAs = ESlateBrushDrawType::Box;
	BarStyle.NormalThumbImage.Margin = FMargin(0.25f);
	BarStyle.HoveredThumbImage.TintColor = FSlateColor(ThumbHovered);
	BarStyle.HoveredThumbImage.DrawAs = ESlateBrushDrawType::Box;
	BarStyle.HoveredThumbImage.Margin = FMargin(0.25f);
	BarStyle.DraggedThumbImage.TintColor = FSlateColor(ThumbDragged);
	BarStyle.DraggedThumbImage.DrawAs = ESlateBrushDrawType::Box;
	BarStyle.DraggedThumbImage.Margin = FMargin(0.25f);
	BarStyle.Thickness = 16.0f;

	ScrollBox->SetWidgetStyle(BoxStyle);
	ScrollBox->SetWidgetBarStyle(BarStyle);
}

void UJsonViewerWidget::SetText(const FString& Text)
{
	// Set raw text to editable text box (for copy/select)
	if (JSONText)
	{
		JSONText->SetText(FText::FromString(Text));
	}

	// Format JSON with syntax highlighting
	FText FormattedText = UGenericUtilityFunctions::FormatJson(Text);

	// Set formatted text to rich text block
	if (JsonRichText)
	{
		JsonRichText->SetText(FormattedText);
	}

	// Show/hide placeholder based on whether text is empty
	if (Placeholder_Json_Area)
	{
		bool bIsEmpty = UKismetTextLibrary::TextIsEmpty(FormattedText);
		Placeholder_Json_Area->SetVisibility(bIsEmpty ? ESlateVisibility::Visible : ESlateVisibility::SelfHitTestInvisible);
	}
}
