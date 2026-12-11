// Copyright 2026 Arvikasoft.

#include "UI/Widgets/DeleteConfirmationWidget.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/BorderSlot.h"
#include "Blueprint/WidgetTree.h"
#include "Styling/SlateTypes.h"
#include "Fonts/SlateFontInfo.h"
#include "Engine/Texture2D.h"
#include "GenericUtilityFunctions.h"

UDeleteConfirmationWidget::UDeleteConfirmationWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UTexture2D> GradientTextureFinder(TEXT("/TurboTwin/Textures/T_GradientDiagonalWhite.T_GradientDiagonalWhite"));
	ButtonGradientTexture = GradientTextureFinder.Object;
}

TSharedRef<SWidget> UDeleteConfirmationWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}

	return Super::RebuildWidget();
}

void UDeleteConfirmationWidget::BuildWidgetTree()
{
	// Colors from blueprint (linear color values)
	const FLinearColor OuterBorderColor(0.005208f, 0.005208f, 0.005208f, 1.0f);  // Very dark gray
	const FLinearColor InnerBorderColor(0.020833f, 0.020833f, 0.020833f, 1.0f);  // Slightly lighter dark gray
	const FLinearColor TextColor(1.0f, 1.0f, 1.0f, 1.0f);  // White

	// Create outer border (root widget)
	OuterBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("OuterBorder"));
	OuterBorder->SetPadding(FMargin(1.0f));
	OuterBorder->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
	OuterBorder->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);

	// Configure outer border brush with RoundedBox (CornerRadii 0,0,0,0 from JSON)
	FSlateBrush OuterBrush;
	OuterBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	OuterBrush.TintColor = FSlateColor(OuterBorderColor);
	OuterBrush.ImageSize = FVector2D(32.0f, 32.0f);
	OuterBrush.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
	OuterBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	OuterBorder->SetBrush(OuterBrush);

	WidgetTree->RootWidget = OuterBorder;

	// Create inner border
	InnerBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("InnerBorder"));
	InnerBorder->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
	InnerBorder->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);

	// Configure inner border brush with RoundedBox (CornerRadii 0,0,0,0 from JSON)
	FSlateBrush InnerBrush;
	InnerBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	InnerBrush.TintColor = FSlateColor(InnerBorderColor);
	InnerBrush.ImageSize = FVector2D(32.0f, 32.0f);
	InnerBrush.OutlineSettings.CornerRadii = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
	InnerBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	InnerBorder->SetBrush(InnerBrush);

	OuterBorder->AddChild(InnerBorder);
	if (UBorderSlot* InnerSlot = Cast<UBorderSlot>(InnerBorder->Slot))
	{
		InnerSlot->SetPadding(FMargin(1.0f, 1.0f, 1.0f, 1.0f));
		InnerSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		InnerSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create main vertical box
	MainVerticalBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MainVerticalBox"));
	InnerBorder->AddChild(MainVerticalBox);

	// Create title text "Confirm deletion?"
	TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TitleText"));
	TitleText->SetText(FText::FromString(TEXT("Confirm deletion?")));
	TitleText->SetColorAndOpacity(FSlateColor(TextColor));

	// Font: Roboto Light, Size 9
	FSlateFontInfo TitleFont = TitleText->GetFont();
	TitleFont.Size = 9;
	TitleFont.TypefaceFontName = FName(TEXT("Light"));
	TitleText->SetFont(TitleFont);

	MainVerticalBox->AddChild(TitleText);
	if (UVerticalBoxSlot* TitleSlot = Cast<UVerticalBoxSlot>(TitleText->Slot))
	{
		TitleSlot->SetPadding(FMargin(5.0f, 7.0f, 5.0f, 5.0f));
		TitleSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		TitleSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
		TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	// Create size box for buttons (width 140)
	ButtonSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ButtonSizeBox"));
	ButtonSizeBox->SetWidthOverride(140.0f);
	MainVerticalBox->AddChild(ButtonSizeBox);
	if (UVerticalBoxSlot* SizeBoxSlot = Cast<UVerticalBoxSlot>(ButtonSizeBox->Slot))
	{
		SizeBoxSlot->SetPadding(FMargin(2.0f));
		SizeBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		SizeBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create horizontal box for buttons
	ButtonHorizontalBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ButtonHorizontalBox"));
	ButtonSizeBox->AddChild(ButtonHorizontalBox);

	// Create OK button
	OkButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("OkButton"));
	ConfigureButtonStyle(OkButton);
	ButtonHorizontalBox->AddChild(OkButton);
	if (UHorizontalBoxSlot* OkSlot = Cast<UHorizontalBoxSlot>(OkButton->Slot))
	{
		OkSlot->SetPadding(FMargin(0.0f));
		OkSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		OkSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		OkSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	// Create OK button text
	OkButtonText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("OkButtonText"));
	OkButtonText->SetText(FText::FromString(TEXT("OK")));
	OkButtonText->SetColorAndOpacity(FSlateColor(TextColor));

	// Font: Roboto Regular, Size 7.5
	FSlateFontInfo ButtonFont = OkButtonText->GetFont();
	ButtonFont.Size = 7.5f;
	ButtonFont.TypefaceFontName = FName(TEXT("Regular"));
	OkButtonText->SetFont(ButtonFont);

	OkButton->AddChild(OkButtonText);
	if (UButtonSlot* OkTextSlot = Cast<UButtonSlot>(OkButtonText->Slot))
	{
		OkTextSlot->SetPadding(FMargin(2.0f));
		OkTextSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		OkTextSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Create Cancel button
	CancelButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("CancelButton"));
	ConfigureButtonStyle(CancelButton);
	ButtonHorizontalBox->AddChild(CancelButton);
	if (UHorizontalBoxSlot* CancelSlot = Cast<UHorizontalBoxSlot>(CancelButton->Slot))
	{
		CancelSlot->SetPadding(FMargin(2.0f, 0.0f, 0.0f, 0.0f));
		CancelSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		CancelSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		CancelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	// Create Cancel button text
	CancelButtonText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("CancelButtonText"));
	CancelButtonText->SetText(FText::FromString(TEXT("Cancel")));
	CancelButtonText->SetColorAndOpacity(FSlateColor(TextColor));
	CancelButtonText->SetFont(ButtonFont);

	CancelButton->AddChild(CancelButtonText);
	if (UButtonSlot* CancelTextSlot = Cast<UButtonSlot>(CancelButtonText->Slot))
	{
		CancelTextSlot->SetPadding(FMargin(2.0f));
		CancelTextSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		CancelTextSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}
}

void UDeleteConfirmationWidget::ConfigureButtonStyle(UButton* Button)
{
	if (!Button)
	{
		return;
	}

	// Button colors from blueprint
	const FLinearColor NormalColor(0.075521f, 0.075521f, 0.075521f, 1.0f);
	const FLinearColor HoveredColor(0.177083f, 0.177083f, 0.177083f, 1.0f);
	const FLinearColor PressedColor(0.018229f, 0.018229f, 0.018229f, 1.0f);
	const FLinearColor DisabledColor(0.039546f, 0.039546f, 0.039546f, 1.0f);
	const FLinearColor TransparentOutline(0.0f, 0.0f, 0.0f, 0.0f);

	// Use pre-loaded gradient texture for button background
	UTexture2D* GradientTexture = ButtonGradientTexture;

	FButtonStyle ButtonStyle;

	// Configure rounded box appearance with 4px corner radius, texture, and outline
	auto ConfigureBrush = [GradientTexture, &TransparentOutline](FSlateBrush& Brush, const FLinearColor& Color, bool bHasTexture = true)
	{
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Color);
		Brush.ImageSize = FVector2D(32.0f, 32.0f);
		Brush.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Brush.OutlineSettings.Color = FSlateColor(TransparentOutline);
		Brush.OutlineSettings.Width = 1.0f;
		if (bHasTexture && GradientTexture)
		{
			Brush.SetResourceObject(GradientTexture);
		}
	};

	ConfigureBrush(ButtonStyle.Normal, NormalColor, true);
	ConfigureBrush(ButtonStyle.Hovered, HoveredColor, false);
	ConfigureBrush(ButtonStyle.Pressed, PressedColor, false);
	ConfigureBrush(ButtonStyle.Disabled, DisabledColor, false);

	// Padding from blueprint
	ButtonStyle.NormalPadding = FMargin(12.0f, 1.5f, 12.0f, 1.5f);
	ButtonStyle.PressedPadding = FMargin(12.0f, 2.5f, 12.0f, 0.5f);

	Button->SetStyle(ButtonStyle);
}

void UDeleteConfirmationWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (OkButton)
	{
		OkButton->OnClicked.AddDynamic(this, &UDeleteConfirmationWidget::HandleOkButtonClicked);
	}

	if (CancelButton)
	{
		CancelButton->OnClicked.AddDynamic(this, &UDeleteConfirmationWidget::HandleCancelButtonClicked);
	}
}

void UDeleteConfirmationWidget::NativeDestruct()
{
	if (OkButton)
	{
		OkButton->OnClicked.RemoveDynamic(this, &UDeleteConfirmationWidget::HandleOkButtonClicked);
	}

	if (CancelButton)
	{
		CancelButton->OnClicked.RemoveDynamic(this, &UDeleteConfirmationWidget::HandleCancelButtonClicked);
	}

	Super::NativeDestruct();
}

void UDeleteConfirmationWidget::SetCallingWidget(UWidget* InCallingWidget)
{
	CallingWidget = InCallingWidget;
}

void UDeleteConfirmationWidget::SetCallingObject(UObject* InCallingObject)
{
	CallingObject = InCallingObject;
}

void UDeleteConfirmationWidget::HandleOkButtonClicked()
{
	OnOkClick.Broadcast(CallingWidget, CallingObject);
	// Close the context menu (which contains this widget)
	UGenericUtilityFunctions::CloseWidgetContextMenu();
}

void UDeleteConfirmationWidget::HandleCancelButtonClicked()
{
	OnCancelClick.Broadcast();
	// Close the context menu (which contains this widget)
	UGenericUtilityFunctions::CloseWidgetContextMenu();
}
