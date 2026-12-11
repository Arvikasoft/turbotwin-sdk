// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Runtime/Log/WBP_LogRuntime

#include "UI/Widgets/LogRuntimeWidget.h"
#include "UI/Widgets/DialogBodyWidget.h"
#include "UI/Widgets/LogProgrammaticWidget.h"
#include "UI/StyleLibrary.h"
#include "Styles/TurboTwinIcons.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Blueprint/WidgetTree.h"
#include "Kismet/KismetTextLibrary.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"

ULogRuntimeWidget::ULogRuntimeWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UTexture2D> GradientLinearTextureFinder(TEXT("/TurboTwin/Textures/T_GradientLinearTitle.T_GradientLinearTitle"));
	if (GradientLinearTextureFinder.Succeeded())
	{
		GradientLinearTexture = GradientLinearTextureFinder.Object;
	}
}

TSharedRef<SWidget> ULogRuntimeWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}
	return Super::RebuildWidget();
}

void ULogRuntimeWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Set initial button style (not expanded)
	if (LogToggleButton)
	{
		LogToggleButton->SetStyle(UStyleLibrary::GetLogButtonStyle(false));
		LogToggleButton->OnClicked.AddDynamic(this, &ULogRuntimeWidget::HandleLogToggleButtonClicked);
	}

	// Bind to WBP_Log delegates
	if (WBP_Log)
	{
		WBP_Log->LogPaneVisibilityToggleRequested.AddDynamic(this, &ULogRuntimeWidget::HandleLogPaneVisibilityToggleRequest);
		WBP_Log->WarningCountUpdateRequested.AddDynamic(this, &ULogRuntimeWidget::HandleUpdateWarningCountRequest);
		WBP_Log->ErrorCountUpdateRequested.AddDynamic(this, &ULogRuntimeWidget::HandleUpdateErrorCountRequest);
		WBP_Log->ClearRequested.AddDynamic(this, &ULogRuntimeWidget::HandleClearRequested);
		WBP_Log->NewMessageAddedSignal.AddDynamic(this, &ULogRuntimeWidget::HandleNewMessageAddedSignal);
	}

	// Initialize indicators as hidden (count = 0 hides them)
	UpdateErrorCount(0);
	UpdateWarningCount(0);

	// Hide the log panel initially
	if (SizeBox_0)
	{
		SizeBox_0->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ULogRuntimeWidget::NativeDestruct()
{
	if (LogToggleButton)
	{
		LogToggleButton->OnClicked.RemoveDynamic(this, &ULogRuntimeWidget::HandleLogToggleButtonClicked);
	}

	if (WBP_Log)
	{
		WBP_Log->LogPaneVisibilityToggleRequested.RemoveDynamic(this, &ULogRuntimeWidget::HandleLogPaneVisibilityToggleRequest);
		WBP_Log->WarningCountUpdateRequested.RemoveDynamic(this, &ULogRuntimeWidget::HandleUpdateWarningCountRequest);
		WBP_Log->ErrorCountUpdateRequested.RemoveDynamic(this, &ULogRuntimeWidget::HandleUpdateErrorCountRequest);
		WBP_Log->ClearRequested.RemoveDynamic(this, &ULogRuntimeWidget::HandleClearRequested);
		WBP_Log->NewMessageAddedSignal.RemoveDynamic(this, &ULogRuntimeWidget::HandleNewMessageAddedSignal);
	}

	Super::NativeDestruct();
}

void ULogRuntimeWidget::BuildWidgetTree()
{
	// Colors from JSON
	const FLinearColor ErrorColor(1.0f, 0.191202f, 0.194618f, 1.0f);
	const FLinearColor WarningColor(1.0f, 1.0f, 0.300544f, 1.0f);
	const FLinearColor BorderColor(0.005182f, 0.005182f, 0.005182f, 1.0f);
	const FLinearColor InnerBorderColor(0.021219f, 0.021219f, 0.021219f, 1.0f);

	// Create root CanvasPanel_20
	CanvasPanel_20 = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CanvasPanel_20"));
	CanvasPanel_20->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetTree->RootWidget = CanvasPanel_20;

	// Create HorizontalBox_0
	HorizontalBox_0 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_0"));
	HorizontalBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	CanvasPanel_20->AddChild(HorizontalBox_0);

	// Configure HorizontalBox_0 slot - anchored bottom-right (1,1 to 1,1), size 350x440
	if (UCanvasPanelSlot* HBoxSlot = Cast<UCanvasPanelSlot>(HorizontalBox_0->Slot))
	{
		HBoxSlot->SetAnchors(FAnchors(1.0f, 1.0f, 1.0f, 1.0f));
		HBoxSlot->SetAlignment(FVector2D(1.0f, 1.0f));
		HBoxSlot->SetOffsets(FMargin(0.0f, 0.0f, 350.0f, 440.0f));
		HBoxSlot->SetAutoSize(false);
		HBoxSlot->SetZOrder(0);
	}

	// Create SizeBox_2
	SizeBox_2 = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_2"));
	SizeBox_2->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	SizeBox_2->SetWidthOverride(350.0f);
	SizeBox_2->SetMaxDesiredWidth(350.0f);
	SizeBox_2->SetMaxDesiredHeight(440.0f);
	HorizontalBox_0->AddChild(SizeBox_2);

	// Configure SizeBox_2 slot
	if (UHorizontalBoxSlot* SizeBox2Slot = Cast<UHorizontalBoxSlot>(SizeBox_2->Slot))
	{
		SizeBox2Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		SizeBox2Slot->SetPadding(FMargin(0.0f));
		SizeBox2Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Right);
		SizeBox2Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Bottom);
	}

	// Create VerticalBox_23
	VerticalBox_23 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_23"));
	VerticalBox_23->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	SizeBox_2->AddChild(VerticalBox_23);

	// Configure VerticalBox_23 slot
	if (USizeBoxSlot* VBox23Slot = Cast<USizeBoxSlot>(VerticalBox_23->Slot))
	{
		VBox23Slot->SetPadding(FMargin(0.0f));
		VBox23Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		VBox23Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create LogToggleButton
	LogToggleButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("LogToggleButton"));
	LogToggleButton->SetVisibility(ESlateVisibility::Visible);
	VerticalBox_23->AddChild(LogToggleButton);

	// Configure LogToggleButton slot
	if (UVerticalBoxSlot* ToggleBtnSlot = Cast<UVerticalBoxSlot>(LogToggleButton->Slot))
	{
		ToggleBtnSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		ToggleBtnSlot->SetPadding(FMargin(0.0f));
		ToggleBtnSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Right);
		ToggleBtnSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create HorizontalBox_1 (inside LogToggleButton)
	HorizontalBox_1 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_1"));
	HorizontalBox_1->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	LogToggleButton->AddChild(HorizontalBox_1);

	// Configure HorizontalBox_1 slot (ButtonSlot)
	if (UButtonSlot* HBox1Slot = Cast<UButtonSlot>(HorizontalBox_1->Slot))
	{
		HBox1Slot->SetPadding(FMargin(0.0f));
		HBox1Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		HBox1Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Create TextBlock_98 ("Log")
	TextBlock_98 = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TextBlock_98"));
	TextBlock_98->SetVisibility(ESlateVisibility::Visible);
	TextBlock_98->SetText(FText::FromString(TEXT("Log")));
	FSlateFontInfo LogFont = TextBlock_98->GetFont();
	LogFont.Size = 10.5f;
	LogFont.TypefaceFontName = TEXT("Regular");
	TextBlock_98->SetFont(LogFont);
	TextBlock_98->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	HorizontalBox_1->AddChild(TextBlock_98);

	// Configure TextBlock_98 slot
	if (UHorizontalBoxSlot* TextBlockSlot = Cast<UHorizontalBoxSlot>(TextBlock_98->Slot))
	{
		TextBlockSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		TextBlockSlot->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 2.0f));
		TextBlockSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		TextBlockSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Create ErrorBox
	ErrorBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ErrorBox"));
	ErrorBox->SetVisibility(ESlateVisibility::Visible);
	HorizontalBox_1->AddChild(ErrorBox);

	// Configure ErrorBox slot
	if (UHorizontalBoxSlot* ErrorBoxSlot = Cast<UHorizontalBoxSlot>(ErrorBox->Slot))
	{
		ErrorBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		ErrorBoxSlot->SetPadding(FMargin(10.0f, 0.0f, 0.0f, 0.0f));
		ErrorBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ErrorBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Create Error Image
	Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Image"));
	Image->SetVisibility(ESlateVisibility::Visible);
	Image->SetColorAndOpacity(ErrorColor);
	Image->SetBrush(TurboTwinIcons::Sized(TurboTwinIcons::Status::Error(), FVector2D(12.0f, 12.0f)));
	Image->SetDesiredSizeOverride(FVector2D(12.0f, 12.0f));
	ErrorBox->AddChild(Image);

	// Configure Image slot
	if (UHorizontalBoxSlot* ImageSlot = Cast<UHorizontalBoxSlot>(Image->Slot))
	{
		ImageSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		ImageSlot->SetPadding(FMargin(0.0f));
		ImageSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		ImageSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Create ErrorCountTextBlock
	ErrorCountTextBlock = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ErrorCountTextBlock"));
	ErrorCountTextBlock->SetVisibility(ESlateVisibility::Visible);
	ErrorCountTextBlock->SetText(FText::FromString(TEXT("0")));
	FSlateFontInfo ErrorFont = ErrorCountTextBlock->GetFont();
	ErrorFont.Size = 9.0f;
	ErrorFont.TypefaceFontName = TEXT("Regular");
	ErrorCountTextBlock->SetFont(ErrorFont);
	ErrorCountTextBlock->SetColorAndOpacity(FSlateColor(ErrorColor));
	ErrorCountTextBlock->SetJustification(ETextJustify::Center);
	ErrorBox->AddChild(ErrorCountTextBlock);

	// Configure ErrorCountTextBlock slot
	if (UHorizontalBoxSlot* ErrorTextSlot = Cast<UHorizontalBoxSlot>(ErrorCountTextBlock->Slot))
	{
		ErrorTextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		ErrorTextSlot->SetPadding(FMargin(4.0f, 0.5f, 0.0f, 0.0f));
		ErrorTextSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ErrorTextSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Create WarningBox
	WarningBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("WarningBox"));
	WarningBox->SetVisibility(ESlateVisibility::Visible);
	HorizontalBox_1->AddChild(WarningBox);

	// Configure WarningBox slot
	if (UHorizontalBoxSlot* WarningBoxSlot = Cast<UHorizontalBoxSlot>(WarningBox->Slot))
	{
		WarningBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		WarningBoxSlot->SetPadding(FMargin(10.0f, 0.0f, 0.0f, 0.0f));
		WarningBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		WarningBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Create Warning Image (Image_115)
	Image_115 = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Image_115"));
	Image_115->SetVisibility(ESlateVisibility::Visible);
	Image_115->SetColorAndOpacity(WarningColor);
	Image_115->SetBrush(TurboTwinIcons::Sized(TurboTwinIcons::Status::Warning(), FVector2D(12.0f, 12.0f)));
	Image_115->SetDesiredSizeOverride(FVector2D(12.0f, 12.0f));
	WarningBox->AddChild(Image_115);

	// Configure Image_115 slot
	if (UHorizontalBoxSlot* WarnImageSlot = Cast<UHorizontalBoxSlot>(Image_115->Slot))
	{
		WarnImageSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		WarnImageSlot->SetPadding(FMargin(0.0f));
		WarnImageSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		WarnImageSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Create WarningCountTextBlock
	WarningCountTextBlock = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("WarningCountTextBlock"));
	WarningCountTextBlock->SetVisibility(ESlateVisibility::Visible);
	WarningCountTextBlock->SetText(FText::FromString(TEXT("0")));
	FSlateFontInfo WarningFont = WarningCountTextBlock->GetFont();
	WarningFont.Size = 9.0f;
	WarningFont.TypefaceFontName = TEXT("Regular");
	WarningCountTextBlock->SetFont(WarningFont);
	WarningCountTextBlock->SetColorAndOpacity(FSlateColor(WarningColor));
	WarningBox->AddChild(WarningCountTextBlock);

	// Configure WarningCountTextBlock slot
	if (UHorizontalBoxSlot* WarnTextSlot = Cast<UHorizontalBoxSlot>(WarningCountTextBlock->Slot))
	{
		WarnTextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		WarnTextSlot->SetPadding(FMargin(4.0f, 0.5f, 0.0f, 0.0f));
		WarnTextSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		WarnTextSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Create SizeBox_0
	SizeBox_0 = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_0"));
	SizeBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	SizeBox_0->SetMinDesiredWidth(115.0f);
	SizeBox_0->SetMaxDesiredWidth(800.0f);
	SizeBox_0->SetMaxDesiredHeight(600.0f);
	VerticalBox_23->AddChild(SizeBox_0);

	// Configure SizeBox_0 slot
	if (UVerticalBoxSlot* SizeBox0Slot = Cast<UVerticalBoxSlot>(SizeBox_0->Slot))
	{
		SizeBox0Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		SizeBox0Slot->SetPadding(FMargin(0.0f));
		SizeBox0Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		SizeBox0Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create LogContainer (initially Collapsed)
	LogContainer = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LogContainer"));
	LogContainer->SetVisibility(ESlateVisibility::Collapsed);
	SizeBox_0->AddChild(LogContainer);

	// Configure LogContainer slot
	if (USizeBoxSlot* LogContainerSlot = Cast<USizeBoxSlot>(LogContainer->Slot))
	{
		LogContainerSlot->SetPadding(FMargin(0.0f));
		LogContainerSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		LogContainerSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Bottom);
	}

	// Create WBP_DialogBody FIRST (matches Blueprint slot order - slot 0)
	// Note: Collapsed by default - it's a container for optional content
	WBP_DialogBody = WidgetTree->ConstructWidget<UDialogBodyWidget>(UDialogBodyWidget::StaticClass(), TEXT("WBP_DialogBody"));
	WBP_DialogBody->SetVisibility(ESlateVisibility::Collapsed);
	LogContainer->AddChild(WBP_DialogBody);

	// Configure WBP_DialogBody slot - Fill with VAlign_Bottom
	if (UVerticalBoxSlot* DialogBodySlot = Cast<UVerticalBoxSlot>(WBP_DialogBody->Slot))
	{
		DialogBodySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		DialogBodySlot->SetPadding(FMargin(0.0f));
		DialogBodySlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		DialogBodySlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Bottom);
	}

	// Create Border_12 SECOND (matches Blueprint slot order - slot 1)
	// Outer border with rounded top-left corner: X=4,Y=0,Z=0,W=0
	Border_12 = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border_12"));
	Border_12->SetVisibility(ESlateVisibility::Visible);
	Border_12->SetPadding(FMargin(1.0f));

	FSlateBrush Border12Brush;
	Border12Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Border12Brush.TintColor = FSlateColor(BorderColor);
	Border12Brush.ImageSize = FVector2D(8.0f, 8.0f);
	Border12Brush.OutlineSettings.CornerRadii = FVector4(4.0f, 0.0f, 0.0f, 0.0f); // Top-left only
	Border12Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	Border_12->SetBrush(Border12Brush);
	LogContainer->AddChild(Border_12);

	// Configure Border_12 slot - Fill sizing (needed for scrolling to work)
	if (UVerticalBoxSlot* Border12Slot = Cast<UVerticalBoxSlot>(Border_12->Slot))
	{
		Border12Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		Border12Slot->SetPadding(FMargin(0.0f));
		Border12Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		Border12Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create Border (inner border with gradient texture)
	Border = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border"));
	Border->SetVisibility(ESlateVisibility::Visible);
	Border->SetPadding(FMargin(3.0f));

	FSlateBrush InnerBorderBrush;
	if (GradientLinearTexture)
	{
		InnerBorderBrush.SetResourceObject(GradientLinearTexture);
	}
	InnerBorderBrush.DrawAs = ESlateBrushDrawType::Image;
	InnerBorderBrush.TintColor = FSlateColor(InnerBorderColor);
	InnerBorderBrush.ImageSize = FVector2D(4.0f, 4.0f);
	Border->SetBrush(InnerBorderBrush);
	Border_12->AddChild(Border);

	// Configure Border slot
	if (UBorderSlot* InnerBorderSlot = Cast<UBorderSlot>(Border->Slot))
	{
		InnerBorderSlot->SetPadding(FMargin(1.0f));
		InnerBorderSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		InnerBorderSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Create WBP_Log and add to Border's content
	WBP_Log = WidgetTree->ConstructWidget<ULogProgrammaticWidget>(ULogProgrammaticWidget::StaticClass(), TEXT("WBP_Log"));
	WBP_Log->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Border->AddChild(WBP_Log);

	// Configure WBP_Log slot
	if (UBorderSlot* LogWidgetSlot = Cast<UBorderSlot>(WBP_Log->Slot))
	{
		LogWidgetSlot->SetPadding(FMargin(0.0f));
		LogWidgetSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		LogWidgetSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}
}

void ULogRuntimeWidget::ToggleWarningIndicator(bool bIsVisible)
{
	if (WarningBox)
	{
		WarningBox->SetVisibility(bIsVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

void ULogRuntimeWidget::ToggleErrorIndicator(bool bIsVisible)
{
	if (ErrorBox)
	{
		ErrorBox->SetVisibility(bIsVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

void ULogRuntimeWidget::UpdateWarningCount(int32 WarningCount)
{
	if (WarningCountTextBlock)
	{
		WarningCountTextBlock->SetText(FText::AsNumber(WarningCount));
	}
	// Show indicator if count > 0
	ToggleWarningIndicator(WarningCount != 0);
}

void ULogRuntimeWidget::UpdateErrorCount(int32 ErrorCount)
{
	if (ErrorCountTextBlock)
	{
		ErrorCountTextBlock->SetText(FText::AsNumber(ErrorCount));
	}
	// Show indicator if count > 0
	ToggleErrorIndicator(ErrorCount != 0);
}

void ULogRuntimeWidget::ToggleLogPaneVisibility(bool bIsForced, bool bIsForcedVisible)
{
	if (!LogContainer || !LogToggleButton)
	{
		return;
	}

	// Get current visibility state
	bool bIsCurrentlyVisible = LogContainer->IsVisible();

	// Toggle: if visible -> collapsed, if collapsed -> visible
	ESlateVisibility NewVisibility = bIsCurrentlyVisible ? ESlateVisibility::Collapsed : ESlateVisibility::Visible;
	LogContainer->SetVisibility(NewVisibility);

	// Update button style based on new visibility state
	bool bIsNowVisible = LogContainer->IsVisible();
	LogToggleButton->SetStyle(UStyleLibrary::GetLogButtonStyle(bIsNowVisible));

	// If forced, override with forced visibility
	if (bIsForced)
	{
		ESlateVisibility ForcedVisibility = bIsForcedVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
		LogContainer->SetVisibility(ForcedVisibility);
		LogToggleButton->SetStyle(UStyleLibrary::GetLogButtonStyle(bIsForcedVisible));
	}
}

void ULogRuntimeWidget::HandleLogToggleButtonClicked()
{
	ToggleLogPaneVisibility(false, false);
}

void ULogRuntimeWidget::HandleLogPaneVisibilityToggleRequest()
{
	if (!LogContainer || !LogToggleButton)
	{
		return;
	}

	// Get current visibility and toggle
	bool bIsCurrentlyVisible = LogContainer->IsVisible();
	ESlateVisibility NewVisibility = bIsCurrentlyVisible ? ESlateVisibility::Collapsed : ESlateVisibility::Visible;
	LogContainer->SetVisibility(NewVisibility);

	// Update button style
	bool bIsNowVisible = LogContainer->IsVisible();
	LogToggleButton->SetStyle(UStyleLibrary::GetLogButtonStyle(bIsNowVisible));
}

void ULogRuntimeWidget::HandleUpdateWarningCountRequest(int32 WarningCount)
{
	UpdateWarningCount(WarningCount);
}

void ULogRuntimeWidget::HandleUpdateErrorCountRequest(int32 ErrorCount)
{
	UpdateErrorCount(ErrorCount);
}

void ULogRuntimeWidget::HandleClearRequested()
{
	// Hide the log panel
	if (SizeBox_0)
	{
		SizeBox_0->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ULogRuntimeWidget::HandleNewMessageAddedSignal()
{
	// Show the log panel
	if (SizeBox_0)
	{
		SizeBox_0->SetVisibility(ESlateVisibility::Visible);
	}
	// Open the log pane (forced visible)
	ToggleLogPaneVisibility(true, true);
}
