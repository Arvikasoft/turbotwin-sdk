// Copyright 2026 Arvikasoft.

#include "UI/Widgets/WorldDialogWidget.h"
#include "UI/Widgets/DialogEmptyWidget.h"
#include "UI/StyleLibrary.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/EditableTextBox.h"
#include "Components/Button.h"
#include "Components/NamedSlot.h"
#include "Blueprint/WidgetTree.h"
#include "Fonts/SlateFontInfo.h"

UWorldDialogWidget::UWorldDialogWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TSharedRef<SWidget> UWorldDialogWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}
	return Super::RebuildWidget();
}

void UWorldDialogWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	// Build content widgets after DialogEmpty widgets have been constructed
	BuildContentWidgets();

	// JSON Event Pre Construct: calls InitStyle
	InitStyle();
}

void UWorldDialogWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Bind button click events
	if (PropertyApplyButton)
	{
		PropertyApplyButton->OnClicked.AddDynamic(this, &UWorldDialogWidget::HandlePropertyApplyButtonClicked);
	}

	// Bind to main dialog's close button
	if (WBP_DialogEmpty_290)
	{
		WBP_DialogEmpty_290->CloseButtonClicked.AddDynamic(this, &UWorldDialogWidget::HandleDialogEmptyCloseButtonClicked);
	}
}

void UWorldDialogWidget::NativeDestruct()
{
	// Unbind button click events
	if (PropertyApplyButton)
	{
		PropertyApplyButton->OnClicked.RemoveDynamic(this, &UWorldDialogWidget::HandlePropertyApplyButtonClicked);
	}

	if (WBP_DialogEmpty_290)
	{
		WBP_DialogEmpty_290->CloseButtonClicked.RemoveDynamic(this, &UWorldDialogWidget::HandleDialogEmptyCloseButtonClicked);
	}

	Super::NativeDestruct();
}

void UWorldDialogWidget::BuildWidgetTree()
{
	// Root: CanvasPanel_0
	CanvasPanel_0 = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CanvasPanel_0"));
	CanvasPanel_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetTree->RootWidget = CanvasPanel_0;

	// SizeBox_1 (WidthOverride: 500, HeightOverride: 600)
	SizeBox_1 = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_1"));
	SizeBox_1->SetWidthOverride(500.0f);
	SizeBox_1->SetHeightOverride(600.0f);
	SizeBox_1->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	CanvasPanel_0->AddChild(SizeBox_1);
	if (UCanvasPanelSlot* SizeBox1Slot = Cast<UCanvasPanelSlot>(SizeBox_1->Slot))
	{
		// Centered with auto-size
		SizeBox1Slot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		SizeBox1Slot->SetAlignment(FVector2D(0.5f, 0.5f));
		SizeBox1Slot->SetAutoSize(true);
	}

	// ScaleBox_0 (Stretch: ScaleToFit, StretchDirection: UpOnly)
	ScaleBox_0 = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("ScaleBox_0"));
	ScaleBox_0->SetStretch(EStretch::ScaleToFit);
	ScaleBox_0->SetStretchDirection(EStretchDirection::UpOnly);
	ScaleBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	SizeBox_1->AddChild(ScaleBox_0);

	// SizeBox_0 (MinDesiredWidth: 350)
	SizeBox_0 = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_0"));
	SizeBox_0->SetMinDesiredWidth(350.0f);
	SizeBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	ScaleBox_0->AddChild(SizeBox_0);

	// VerticalBox_0
	VerticalBox_0 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_0"));
	VerticalBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	SizeBox_0->AddChild(VerticalBox_0);

	// WBP_DialogEmpty_290 - Main dialog container
	WBP_DialogEmpty_290 = CreateWidget<UDialogEmptyWidget>(this, UDialogEmptyWidget::StaticClass());
	if (WBP_DialogEmpty_290)
	{
		WBP_DialogEmpty_290->Title = FText::FromString(TEXT("World"));
		WBP_DialogEmpty_290->IsHasCloseButton = true;
		WBP_DialogEmpty_290->FontSize = 10.0f;
		WBP_DialogEmpty_290->DialogBackgroundColor = FLinearColor(0.020833f, 0.020833f, 0.020833f, 1.0f);
		WBP_DialogEmpty_290->DialogBorderColor = FLinearColor(0.007812f, 0.007812f, 0.007812f, 1.0f);
		WBP_DialogEmpty_290->IsExpandToFit = true;
		WBP_DialogEmpty_290->IsTitleBarVisible = true;
		WBP_DialogEmpty_290->InteriorPadding = FMargin(5.0f, 5.0f, 5.0f, 5.0f);
		WBP_DialogEmpty_290->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		VerticalBox_0->AddChild(WBP_DialogEmpty_290);
		if (UVerticalBoxSlot* DialogSlot = Cast<UVerticalBoxSlot>(WBP_DialogEmpty_290->Slot))
		{
			DialogSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			DialogSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
			DialogSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		}
	}
}

void UWorldDialogWidget::BuildContentWidgets()
{
	// Build content widgets that go inside WBP_DialogEmpty_290
	if (!WBP_DialogEmpty_290)
	{
		return;
	}

	UNamedSlot* MainContentSlot = WBP_DialogEmpty_290->GetContentSlot();
	if (!MainContentSlot)
	{
		return;
	}

	// VerticalBox_106 - Main content container inside the dialog
	VerticalBox_106 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_106"));
	VerticalBox_106->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	MainContentSlot->AddChild(VerticalBox_106);

	// HorizontalBox_0 - Contains the two side-by-side dialogs
	HorizontalBox_0 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_0"));
	HorizontalBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	VerticalBox_106->AddChild(HorizontalBox_0);
	if (UVerticalBoxSlot* HBoxSlot = Cast<UVerticalBoxSlot>(HorizontalBox_0->Slot))
	{
		HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		HBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		HBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// CoordinatesDialog - Left side dialog for coordinates
	CoordinatesDialog = CreateWidget<UDialogEmptyWidget>(this, UDialogEmptyWidget::StaticClass());
	if (CoordinatesDialog)
	{
		CoordinatesDialog->Title = FText::FromString(TEXT("Coordinates"));
		CoordinatesDialog->IsHasCloseButton = false;
		CoordinatesDialog->IsTitleBarVisible = true;
		CoordinatesDialog->IsExpandToFit = true;
		CoordinatesDialog->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		HorizontalBox_0->AddChild(CoordinatesDialog);
		if (UHorizontalBoxSlot* CoordSlot = Cast<UHorizontalBoxSlot>(CoordinatesDialog->Slot))
		{
			CoordSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			CoordSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
			CoordSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		}

		// Build coordinates content
		if (UNamedSlot* CoordContentSlot = CoordinatesDialog->GetContentSlot())
		{
			VerticalBox_158 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_158"));
			VerticalBox_158->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			CoordContentSlot->AddChild(VerticalBox_158);

			// Latitude label and edit box
			Model_1 = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Model_1"));
			Model_1->SetText(FText::FromString(TEXT("Latitude")));
			{
				FSlateFontInfo Font = Model_1->GetFont();
				Font.Size = 8;
				Model_1->SetFont(Font);
			}
			VerticalBox_158->AddChild(Model_1);

			LatitudeEditable = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("LatitudeEditable"));
			VerticalBox_158->AddChild(LatitudeEditable);

			// Longitude label and edit box
			Model_2 = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Model_2"));
			Model_2->SetText(FText::FromString(TEXT("Longitude")));
			{
				FSlateFontInfo Font = Model_2->GetFont();
				Font.Size = 8;
				Model_2->SetFont(Font);
			}
			VerticalBox_158->AddChild(Model_2);

			LongitudeEditable = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("LongitudeEditable"));
			VerticalBox_158->AddChild(LongitudeEditable);

			// Elevation label and edit box
			Model = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Model"));
			Model->SetText(FText::FromString(TEXT("Elevation")));
			{
				FSlateFontInfo Font = Model->GetFont();
				Font.Size = 8;
				Model->SetFont(Font);
			}
			VerticalBox_158->AddChild(Model);

			ElevationEditable = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("ElevationEditable"));
			VerticalBox_158->AddChild(ElevationEditable);
		}
	}

	// GeographicalInfoDialog - Right side dialog
	GeographicalInfoDialog = CreateWidget<UDialogEmptyWidget>(this, UDialogEmptyWidget::StaticClass());
	if (GeographicalInfoDialog)
	{
		GeographicalInfoDialog->Title = FText::FromString(TEXT("Geographical Info"));
		GeographicalInfoDialog->IsHasCloseButton = false;
		GeographicalInfoDialog->IsTitleBarVisible = true;
		GeographicalInfoDialog->IsExpandToFit = true;
		GeographicalInfoDialog->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		HorizontalBox_0->AddChild(GeographicalInfoDialog);
		if (UHorizontalBoxSlot* GeoSlot = Cast<UHorizontalBoxSlot>(GeographicalInfoDialog->Slot))
		{
			GeoSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			GeoSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
			GeoSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		}

		// Build geographical info content
		if (UNamedSlot* GeoContentSlot = GeographicalInfoDialog->GetContentSlot())
		{
			VerticalBox_104 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_104"));
			VerticalBox_104->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			GeoContentSlot->AddChild(VerticalBox_104);

			// Country label and edit box
			Model_4 = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Model_4"));
			Model_4->SetText(FText::FromString(TEXT("Country")));
			{
				FSlateFontInfo Font = Model_4->GetFont();
				Font.Size = 8;
				Model_4->SetFont(Font);
			}
			VerticalBox_104->AddChild(Model_4);

			CountryEditable = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("CountryEditable"));
			VerticalBox_104->AddChild(CountryEditable);

			// Area label and edit box
			Model_5 = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Model_5"));
			Model_5->SetText(FText::FromString(TEXT("Area")));
			{
				FSlateFontInfo Font = Model_5->GetFont();
				Font.Size = 8;
				Model_5->SetFont(Font);
			}
			VerticalBox_104->AddChild(Model_5);

			AreaEditable = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("AreaEditable"));
			VerticalBox_104->AddChild(AreaEditable);

			// TimeZone label and edit box
			Model_6 = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Model_6"));
			Model_6->SetText(FText::FromString(TEXT("Time Zone")));
			{
				FSlateFontInfo Font = Model_6->GetFont();
				Font.Size = 8;
				Model_6->SetFont(Font);
			}
			VerticalBox_104->AddChild(Model_6);

			TimeZoneEditable = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("TimeZoneEditable"));
			VerticalBox_104->AddChild(TimeZoneEditable);
		}
	}

	// HorizontalBox_5 - Apply button container
	HorizontalBox_5 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_5"));
	HorizontalBox_5->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	VerticalBox_106->AddChild(HorizontalBox_5);
	if (UVerticalBoxSlot* BtnContainerSlot = Cast<UVerticalBoxSlot>(HorizontalBox_5->Slot))
	{
		BtnContainerSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		BtnContainerSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
	}

	// PropertyApplyButton
	PropertyApplyButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("PropertyApplyButton"));
	HorizontalBox_5->AddChild(PropertyApplyButton);
	if (UHorizontalBoxSlot* BtnSlot = Cast<UHorizontalBoxSlot>(PropertyApplyButton->Slot))
	{
		BtnSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		BtnSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
	}

	// Button label
	TextBlock_98 = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TextBlock_98"));
	TextBlock_98->SetText(FText::FromString(TEXT("Apply")));
	{
		FSlateFontInfo Font = TextBlock_98->GetFont();
		Font.Size = 8;
		TextBlock_98->SetFont(Font);
	}
	PropertyApplyButton->AddChild(TextBlock_98);
}

void UWorldDialogWidget::InitStyle()
{
	// Get editable textbox style (bIsEditorMode = false for runtime)
	const FEditableTextBoxStyle TextBoxStyle = UStyleLibrary::GetEditableTextboxStyle(false);

	// Apply style to all 6 editable text boxes
	if (AreaEditable)
	{
		AreaEditable->WidgetStyle = TextBoxStyle;
	}
	if (CountryEditable)
	{
		CountryEditable->WidgetStyle = TextBoxStyle;
	}
	if (ElevationEditable)
	{
		ElevationEditable->WidgetStyle = TextBoxStyle;
	}
	if (LatitudeEditable)
	{
		LatitudeEditable->WidgetStyle = TextBoxStyle;
	}
	if (LongitudeEditable)
	{
		LongitudeEditable->WidgetStyle = TextBoxStyle;
	}
	if (TimeZoneEditable)
	{
		TimeZoneEditable->WidgetStyle = TextBoxStyle;
	}

	// Apply button style to PropertyApplyButton
	if (PropertyApplyButton)
	{
		PropertyApplyButton->SetStyle(UStyleLibrary::GetButtonStyle());
	}

	// Set dialog background and border colors for child dialogs
	const FLinearColor InnerBgColor = UStyleLibrary::GetInnerDialogBackgroundColor();
	const FLinearColor InnerBorderColor = UStyleLibrary::GetInnerDialogBorderColor();

	if (CoordinatesDialog)
	{
		CoordinatesDialog->DialogBackgroundColor = InnerBgColor;
		CoordinatesDialog->SetDialogBorderColor(InnerBorderColor);
	}
	if (GeographicalInfoDialog)
	{
		GeographicalInfoDialog->DialogBackgroundColor = InnerBgColor;
		GeographicalInfoDialog->SetDialogBorderColor(InnerBorderColor);
	}
}

void UWorldDialogWidget::CloseDialog()
{
	// JSON "Close Dialog" custom event: just removes from parent
	RemoveFromParent();
}

void UWorldDialogWidget::HandlePropertyApplyButtonClicked()
{
	// JSON: On Clicked (PropertyApplyButton) → Call Dialog Closed → Remove from Parent
	DialogClosed.Broadcast();
	RemoveFromParent();
}

void UWorldDialogWidget::HandleDialogEmptyCloseButtonClicked()
{
	// JSON: Close Button Clicked (WBP_DialogEmpty_290) → Call Dialog Closed → Remove from Parent
	DialogClosed.Broadcast();
	RemoveFromParent();
}

void UWorldDialogWidget::MainMenuDialogCalled_Implementation(TSubclassOf<UWidget> ActiveDialog)
{
	// JSON: Event Main Menu Dialog Called
	// If ActiveDialog class != this widget's class → close this dialog
	if (ActiveDialog != GetClass())
	{
		// Call close button clicked on WBP_DialogEmpty_290 to trigger close
		if (WBP_DialogEmpty_290)
		{
			WBP_DialogEmpty_290->CloseButtonClicked.Broadcast();
		}
		RemoveFromParent();
	}
}
