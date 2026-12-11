// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Runtime/Gameplay/WBP_MainMenu

#include "UI/Widgets/MainMenuWidget.h"
#include "UI/StyleLibrary.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Blueprint/WidgetTree.h"
#include "UObject/ConstructorHelpers.h"

UMainMenuWidget::UMainMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UTexture2D> DiagonalTextureFinder(TEXT("/TurboTwin/Textures/T_GradientDiagonalWhite.T_GradientDiagonalWhite"));
	if (DiagonalTextureFinder.Succeeded())
	{
		DiagonalTexture = DiagonalTextureFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> LinearTextureFinder(TEXT("/TurboTwin/Textures/T_GradientLinearTitle.T_GradientLinearTitle"));
	if (LinearTextureFinder.Succeeded())
	{
		LinearTexture = LinearTextureFinder.Object;
	}
}

TSharedRef<SWidget> UMainMenuWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}
	return Super::RebuildWidget();
}

void UMainMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Initialize button styles with correct rounded corners from StyleLibrary
	InitButtonStyle();

	// Bind button click events (AddUniqueDynamic to prevent duplicate bindings if NativeConstruct fires multiple times)
	if (ModelsButton)
	{
		ModelsButton->OnClicked.AddUniqueDynamic(this, &UMainMenuWidget::HandleModelsButtonClicked);
	}
	if (TwinsButton)
	{
		TwinsButton->OnClicked.AddUniqueDynamic(this, &UMainMenuWidget::HandleTwinsButtonClicked);
	}
	if (WorldButton)
	{
		WorldButton->OnClicked.AddUniqueDynamic(this, &UMainMenuWidget::HandleWorldButtonClicked);
	}
}

void UMainMenuWidget::NativeDestruct()
{
	if (ModelsButton)
	{
		ModelsButton->OnClicked.RemoveDynamic(this, &UMainMenuWidget::HandleModelsButtonClicked);
	}
	if (TwinsButton)
	{
		TwinsButton->OnClicked.RemoveDynamic(this, &UMainMenuWidget::HandleTwinsButtonClicked);
	}
	if (WorldButton)
	{
		WorldButton->OnClicked.RemoveDynamic(this, &UMainMenuWidget::HandleWorldButtonClicked);
	}
	Super::NativeDestruct();
}

void UMainMenuWidget::BuildWidgetTree()
{
	// Colors from JSON
	const FLinearColor ShadowBorderColor(0.007812f, 0.007812f, 0.007812f, 0.997f);
	const FLinearColor MainBorderColor(0.075521f, 0.075521f, 0.075521f, 1.0f);
	const FLinearColor SeparatorColor(1.0f, 1.0f, 1.0f, 0.7f);

	// ========== SizeBox_0 (root) ==========
	SizeBox_0 = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_0"));
	SizeBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	SizeBox_0->SetMinDesiredWidth(680.0f);
	WidgetTree->RootWidget = SizeBox_0;

	// ========== Overlay_0 ==========
	Overlay_0 = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_0"));
	Overlay_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	SizeBox_0->AddChild(Overlay_0);

	if (USizeBoxSlot* OverlaySlot = Cast<USizeBoxSlot>(Overlay_0->Slot))
	{
		OverlaySlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		OverlaySlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		OverlaySlot->SetPadding(FMargin(0.0f));
	}

	// ========== Border (shadow) ==========
	Border = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border"));
	Border->SetVisibility(ESlateVisibility::Visible);
	Border->SetPadding(FMargin(1.0f));
	Border->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
	Border->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	// RenderTransform Translation=(1,2) for shadow offset
	Border->SetRenderTranslation(FVector2D(1.0f, 2.0f));

	// Configure shadow border brush with RoundedBox for rounded corners
	FSlateBrush ShadowBrush;
	ShadowBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	ShadowBrush.ImageSize = FVector2D(32.0f, 32.0f);
	ShadowBrush.TintColor = FSlateColor(ShadowBorderColor);
	ShadowBrush.OutlineSettings.CornerRadii = FVector4(16.0f, 16.0f, 16.0f, 16.0f);
	ShadowBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	if (DiagonalTexture)
	{
		ShadowBrush.SetResourceObject(DiagonalTexture);
	}
	Border->SetBrush(ShadowBrush);

	Overlay_0->AddChild(Border);

	if (UOverlaySlot* BorderOverlaySlot = Cast<UOverlaySlot>(Border->Slot))
	{
		BorderOverlaySlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		BorderOverlaySlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		BorderOverlaySlot->SetPadding(FMargin(0.0f));
	}

	// ========== Border_0 (main) ==========
	Border_0 = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border_0"));
	Border_0->SetVisibility(ESlateVisibility::Visible);
	Border_0->SetPadding(FMargin(1.0f));
	Border_0->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
	Border_0->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);

	// Configure main border brush with RoundedBox for rounded corners
	FSlateBrush MainBrush;
	MainBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	MainBrush.ImageSize = FVector2D(32.0f, 32.0f);
	MainBrush.TintColor = FSlateColor(MainBorderColor);
	MainBrush.OutlineSettings.CornerRadii = FVector4(16.0f, 16.0f, 16.0f, 16.0f);
	MainBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	if (LinearTexture)
	{
		MainBrush.SetResourceObject(LinearTexture);
	}
	Border_0->SetBrush(MainBrush);

	Overlay_0->AddChild(Border_0);

	if (UOverlaySlot* Border0OverlaySlot = Cast<UOverlaySlot>(Border_0->Slot))
	{
		Border0OverlaySlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		Border0OverlaySlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Top);
		Border0OverlaySlot->SetPadding(FMargin(0.0f));
	}

	// ========== HorizontalBox_98 ==========
	HorizontalBox_98 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_98"));
	HorizontalBox_98->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Border_0->AddChild(HorizontalBox_98);

	if (UBorderSlot* HBoxBorderSlot = Cast<UBorderSlot>(HorizontalBox_98->Slot))
	{
		HBoxBorderSlot->SetPadding(FMargin(1.0f));
		HBoxBorderSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		HBoxBorderSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Font for button text (Roboto Regular 10.5)
	FSlateFontInfo ButtonFont = FCoreStyle::GetDefaultFontStyle("Regular", 10);
	ButtonFont.Size = 10.5f;

	// ========== ModelsButton ==========
	// ModelsButton is now the first button (Begin style with left corners)
	ModelsButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ModelsButton"));
	ModelsButton->SetVisibility(ESlateVisibility::Visible);
	ModelsButton->SetStyle(UStyleLibrary::GetMainMenuBeginButtonStyle(false));
	HorizontalBox_98->AddChild(ModelsButton);

	if (UHorizontalBoxSlot* ModelsSlot = Cast<UHorizontalBoxSlot>(ModelsButton->Slot))
	{
		ModelsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ModelsSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ModelsSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		ModelsSlot->SetPadding(FMargin(0.0f));
	}

	// TextBlock_3 "Models"
	TextBlock_3 = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TextBlock_3"));
	TextBlock_3->SetVisibility(ESlateVisibility::Visible);
	TextBlock_3->SetText(FText::FromString(TEXT("Models")));
	TextBlock_3->SetFont(ButtonFont);
	ModelsButton->AddChild(TextBlock_3);

	if (UButtonSlot* TextSlot = Cast<UButtonSlot>(TextBlock_3->Slot))
	{
		TextSlot->SetPadding(FMargin(7.0f));
		TextSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		TextSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// ========== Image_81 (separator) ==========
	Image_81 = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Image_81"));
	Image_81->SetVisibility(ESlateVisibility::Visible);
	ConfigureSeparatorImage(Image_81);
	HorizontalBox_98->AddChild(Image_81);

	if (UHorizontalBoxSlot* Sep2Slot = Cast<UHorizontalBoxSlot>(Image_81->Slot))
	{
		Sep2Slot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		Sep2Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		Sep2Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
		Sep2Slot->SetPadding(FMargin(0.0f));
	}

	// ========== TwinsButton ==========
	// Last button uses End style with right corners
	TwinsButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("TwinsButton"));
	TwinsButton->SetVisibility(ESlateVisibility::Visible);
	TwinsButton->SetStyle(UStyleLibrary::GetMainMenuEndButtonStyle(false));
	HorizontalBox_98->AddChild(TwinsButton);

	if (UHorizontalBoxSlot* TwinsSlot = Cast<UHorizontalBoxSlot>(TwinsButton->Slot))
	{
		TwinsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TwinsSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		TwinsSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		TwinsSlot->SetPadding(FMargin(0.0f));
	}

	// TextBlock "Twins"
	TextBlock = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TextBlock"));
	TextBlock->SetVisibility(ESlateVisibility::Visible);
	TextBlock->SetText(FText::FromString(TEXT("Twins")));
	TextBlock->SetFont(ButtonFont);
	TwinsButton->AddChild(TextBlock);

	if (UButtonSlot* TextSlot = Cast<UButtonSlot>(TextBlock->Slot))
	{
		TextSlot->SetPadding(FMargin(7.0f));
		TextSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		TextSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}
	// World button removed: WorldButton stays null, every use below is null-guarded.
}

void UMainMenuWidget::ConfigureButtonStyle(UButton* Button)
{
	if (!Button)
	{
		return;
	}

	// Standard button style - transparent with hover/press states
	FButtonStyle Style;

	// Normal state - transparent
	Style.Normal.DrawAs = ESlateBrushDrawType::NoDrawType;

	// Hovered state - slight highlight
	Style.Hovered.DrawAs = ESlateBrushDrawType::Box;
	Style.Hovered.TintColor = FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.1f));

	// Pressed state - darker
	Style.Pressed.DrawAs = ESlateBrushDrawType::Box;
	Style.Pressed.TintColor = FSlateColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.2f));

	// Disabled state
	Style.Disabled.DrawAs = ESlateBrushDrawType::NoDrawType;

	Button->SetStyle(Style);
}

void UMainMenuWidget::ConfigureSeparatorImage(UImage* Image)
{
	if (!Image)
	{
		return;
	}

	// Separator: 1x8 white line with alpha 0.7
	FSlateBrush SepBrush;
	SepBrush.DrawAs = ESlateBrushDrawType::Image;
	SepBrush.ImageSize = FVector2D(1.0f, 8.0f);
	SepBrush.TintColor = FSlateColor(FLinearColor::White);
	Image->SetBrush(SepBrush);
	Image->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.7f));
	Image->SetDesiredSizeOverride(FVector2D(1.0f, 8.0f));
}

void UMainMenuWidget::HandleModelsButtonClicked()
{
	ModelsButtonClicked.Broadcast();
}

void UMainMenuWidget::HandleTwinsButtonClicked()
{
	TwinsButtonClicked.Broadcast();
}

void UMainMenuWidget::HandleWorldButtonClicked()
{
	WorldButtonClicked.Broadcast();
}

void UMainMenuWidget::InitButtonStyle()
{
	// Set all buttons to non-selected style
	// ModelsButton uses Begin style (first button with left rounded corners)
	// TwinsButton uses End style (last button with right rounded corners)
	if (ModelsButton)
	{
		ModelsButton->SetStyle(UStyleLibrary::GetMainMenuBeginButtonStyle(false));
	}
	if (TwinsButton)
	{
		TwinsButton->SetStyle(UStyleLibrary::GetMainMenuEndButtonStyle(false));
	}
	if (WorldButton)
	{
		WorldButton->SetStyle(UStyleLibrary::GetMainMenuEndButtonStyle(false));
	}
}

void UMainMenuWidget::SetActiveButton(UButton* Button)
{
	// Step 1: Unhighlight all buttons
	InitButtonStyle();

	// Step 2: Highlight the specified button (if valid)
	if (!Button)
	{
		return;
	}

	// Determine which button and apply the selected style
	// ModelsButton is now the first button with Begin style
	if (Button == ModelsButton)
	{
		ModelsButton->SetStyle(UStyleLibrary::GetMainMenuBeginButtonStyle(true));
	}
	else if (Button == TwinsButton)
	{
		TwinsButton->SetStyle(UStyleLibrary::GetMainMenuEndButtonStyle(true));
	}
	else if (Button == WorldButton)
	{
		WorldButton->SetStyle(UStyleLibrary::GetMainMenuEndButtonStyle(true));
	}
}
