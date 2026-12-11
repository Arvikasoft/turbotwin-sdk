// Copyright 2026 Arvikasoft.

#include "UI/Widgets/TitleBarWidget.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/Image.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Styling/SlateTypes.h"
#include "Fonts/SlateFontInfo.h"
#include "Styles/TurboTwinIcons.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"

UTitleBarWidget::UTitleBarWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Defaults are set in the header with ExposeOnSpawn

	static ConstructorHelpers::FObjectFinder<UTexture2D> LinearTitleTextureFinder(TEXT("/TurboTwin/Textures/T_GradientLinearTitle.T_GradientLinearTitle"));
	if (LinearTitleTextureFinder.Succeeded())
	{
		LinearTitleTexture = LinearTitleTextureFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> DiagonalTextureFinder(TEXT("/TurboTwin/Textures/T_GradientDiagonalWhite.T_GradientDiagonalWhite"));
	if (DiagonalTextureFinder.Succeeded())
	{
		DiagonalTexture = DiagonalTextureFinder.Object;
	}
}

TSharedRef<SWidget> UTitleBarWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}

	return Super::RebuildWidget();
}

void UTitleBarWidget::BuildWidgetTree()
{
	// Colors from blueprint (blue theme)
	const FLinearColor BorderColor(0.013704f, 0.033471f, 0.0625f, 1.0f);  // Dark blue border
	const FLinearColor TitleBgColor(0.039216f, 0.098039f, 0.180392f, 1.0f);  // Lighter blue background
	const FLinearColor TextColor(1.0f, 1.0f, 1.0f, 1.0f);  // White text

	// Create root border with rounded top corners
	RootBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RootBorder"));
	RootBorder->SetPadding(FMargin(1.0f, 1.0f, 1.0f, 1.0f));
	RootBorder->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
	RootBorder->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);

	// Configure root border brush with corner radii (top-left=4, top-right=4, bottom-right=0, bottom-left=0)
	FSlateBrush RootBrush;
	RootBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	RootBrush.TintColor = FSlateColor(BorderColor);
	RootBrush.ImageSize = FVector2D(32.0f, 32.0f);
	RootBrush.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 0.0f, 0.0f);
	RootBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	RootBorder->SetBrush(RootBrush);

	WidgetTree->RootWidget = RootBorder;

	// Create main overlay
	MainOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("MainOverlay"));
	MainOverlay->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	RootBorder->AddChild(MainOverlay);
	if (UBorderSlot* OverlaySlot = Cast<UBorderSlot>(MainOverlay->Slot))
	{
		OverlaySlot->SetPadding(FMargin(1.0f, 1.0f, 1.0f, 1.0f));
		OverlaySlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		OverlaySlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create title border (background with gradient texture)
	TitleBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("TitleBorder"));
	TitleBorder->SetPadding(FMargin(7.0f, 7.0f, 7.0f, 7.0f));
	TitleBorder->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
	TitleBorder->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);

	// Configure title border brush with T_GradientLinearTitle texture
	FSlateBrush TitleBrush;
	TitleBrush.TintColor = FSlateColor(TitleBgColor);
	TitleBrush.ImageSize = FVector2D(32.0f, 32.0f);
	if (LinearTitleTexture)
	{
		TitleBrush.SetResourceObject(LinearTitleTexture);
	}
	TitleBorder->SetBrush(TitleBrush);

	MainOverlay->AddChild(TitleBorder);
	if (UOverlaySlot* TitleSlot = Cast<UOverlaySlot>(TitleBorder->Slot))
	{
		TitleSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		TitleSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Top);
	}

	// Create caption text
	Caption = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Caption"));
	Caption->SetText(TitleText);
	Caption->SetColorAndOpacity(FSlateColor(TextColor));
	Caption->SetJustification(ETextJustify::Center);

	// Font: Roboto Regular, Size 12.75
	FSlateFontInfo FontInfo = Caption->GetFont();
	FontInfo.Size = FontSize;
	FontInfo.TypefaceFontName = FName(TEXT("Regular"));
	Caption->SetFont(FontInfo);

	TitleBorder->AddChild(Caption);
	if (UBorderSlot* CaptionSlot = Cast<UBorderSlot>(Caption->Slot))
	{
		CaptionSlot->SetPadding(TitleTextPadding);
		CaptionSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		CaptionSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create close button border (positioned right)
	CloseButtonBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("CloseButtonBorder"));
	CloseButtonBorder->SetBrushColor(BorderColor);
	CloseButtonBorder->SetPadding(FMargin(1.0f, 0.0f, 0.0f, 0.0f));
	CloseButtonBorder->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
	CloseButtonBorder->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	MainOverlay->AddChild(CloseButtonBorder);
	if (UOverlaySlot* CloseBorderSlot = Cast<UOverlaySlot>(CloseButtonBorder->Slot))
	{
		CloseBorderSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Right);
		CloseBorderSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create close button
	CloseButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("CloseButton"));
	ConfigureCloseButtonStyle();
	CloseButtonBorder->AddChild(CloseButton);
	if (UBorderSlot* CloseButtonSlot = Cast<UBorderSlot>(CloseButton->Slot))
	{
		CloseButtonSlot->SetPadding(FMargin(1.0f, 0.0f, 0.0f, 0.0f));
		CloseButtonSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		CloseButtonSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create close button icon (X image)
	CloseButtonIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("CloseButtonIcon"));
	CloseButtonIcon->SetColorAndOpacity(TextColor);

	FSlateBrush IconBrush = TurboTwinIcons::Sized(TurboTwinIcons::Action::Remove(), FVector2D(10.0f, 10.0f));
	IconBrush.TintColor = FSlateColor(TextColor);
	CloseButtonIcon->SetBrush(IconBrush);

	CloseButton->AddChild(CloseButtonIcon);
	if (UButtonSlot* IconSlot = Cast<UButtonSlot>(CloseButtonIcon->Slot))
	{
		IconSlot->SetPadding(FMargin(4.0f, 2.0f, 4.0f, 2.0f));
		IconSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		IconSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}
}

void UTitleBarWidget::ConfigureCloseButtonStyle()
{
	if (!CloseButton)
	{
		return;
	}

	// Button colors from blueprint (blue gradient theme)
	const FLinearColor NormalColor(0.061096f, 0.149223f, 0.278646f, 1.0f);
	const FLinearColor HoveredColor(0.101064f, 0.246846f, 0.460938f, 1.0f);
	const FLinearColor PressedColor(0.01142f, 0.027892f, 0.052083f, 1.0f);
	const FLinearColor DisabledColor(0.147696f, 0.147996f, 0.148438f, 0.5f);

	FButtonStyle ButtonStyle;

	// Configure rounded box appearance with top-right corner radius and texture
	auto ConfigureBrush = [this](FSlateBrush& Brush, const FLinearColor& Color)
	{
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Color);
		Brush.ImageSize = FVector2D(32.0f, 32.0f);
		// Only top-right corner rounded (0, 4, 0, 0)
		Brush.OutlineSettings.CornerRadii = FVector4(0.0f, 4.0f, 0.0f, 0.0f);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		if (DiagonalTexture)
		{
			Brush.SetResourceObject(DiagonalTexture);
		}
	};

	ConfigureBrush(ButtonStyle.Normal, NormalColor);
	ConfigureBrush(ButtonStyle.Hovered, HoveredColor);
	ConfigureBrush(ButtonStyle.Pressed, PressedColor);
	ConfigureBrush(ButtonStyle.Disabled, DisabledColor);

	// Padding from blueprint
	ButtonStyle.NormalPadding = FMargin(12.0f, 1.5f, 12.0f, 1.5f);
	ButtonStyle.PressedPadding = FMargin(12.0f, 2.5f, 12.0f, 0.5f);

	CloseButton->SetStyle(ButtonStyle);
}

void UTitleBarWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	SetText(TitleText);

	// Update close button visibility
	if (CloseButtonBorder)
	{
		CloseButtonBorder->SetVisibility(bHasCloseButton ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	SetFontSize(FontSize);

	// Set title text padding
	if (Caption)
	{
		if (UBorderSlot* BorderSlot = UWidgetLayoutLibrary::SlotAsBorderSlot(Caption))
		{
			BorderSlot->SetPadding(TitleTextPadding);
		}
	}
}

void UTitleBarWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (CloseButton)
	{
		CloseButton->OnClicked.AddDynamic(this, &UTitleBarWidget::HandleCloseButtonClicked);
	}
}

void UTitleBarWidget::NativeDestruct()
{
	if (CloseButton)
	{
		CloseButton->OnClicked.RemoveDynamic(this, &UTitleBarWidget::HandleCloseButtonClicked);
	}

	Super::NativeDestruct();
}

void UTitleBarWidget::SetText(FText InText)
{
	TitleText = InText;
	if (Caption)
	{
		Caption->SetText(InText);
	}
}

void UTitleBarWidget::SetFontSize(float InFontSize)
{
	FontSize = InFontSize;
	if (Caption)
	{
		FSlateFontInfo FontInfo = Caption->GetFont();
		FontInfo.Size = InFontSize;
		Caption->SetFont(FontInfo);
	}
}

void UTitleBarWidget::HandleCloseButtonClicked()
{
	OnCloseButtonClicked.Broadcast();
}
