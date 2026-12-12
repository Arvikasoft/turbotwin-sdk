// Copyright 2026 Arvikasoft.

#include "UI/Widgets/EditTwinCoreProgrammaticWidget.h"
#include "UI/Widgets/TwinItemProgrammaticWidget.h"
#include "Components/BorderSlot.h"
#include "Components/OverlaySlot.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/ButtonSlot.h"
#include "Components/Spacer.h"
#include "Components/WidgetSwitcher.h"
#include "Components/WidgetSwitcherSlot.h"
#include "Blueprint/WidgetTree.h"
#include "TwinActor.h"
#include "STDBFunctionLibrary.h"
#include "STDBSubscriptionManager.h"
#include "STDBConnectionManager.h"
#include "TurboTwinSubsystem.h"
#include "ModuleBindings/Tables/TTcTurbotwinMetadataTable.g.h"
#include "ModuleBindings/Tables/TTcTwinPositionTable.g.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/TTtSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTtTwinTransformTable.g.h"
#include "Helpers/TelemetryHelperFunctionLibrary.h"
#include "Helpers/DtdlHelperFunctionLibrary.h"
#include "ProjectSettings/TurboTwinProjectSettings.h"
#include "Handlers/LogHandler.h"
#include "GeoReferencingSystem.h"
#include "UI/StyleLibrary.h"
#include "UObject/UnrealType.h"

UEditTwinCoreProgrammaticWidget::UEditTwinCoreProgrammaticWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UTexture2D> GradientTextureFinder(TEXT("/TurboTwin/Textures/T_GradientLinearTitle.T_GradientLinearTitle"));
	if (GradientTextureFinder.Succeeded())
	{
		GradientTexture = GradientTextureFinder.Object;
	}
}

TSharedRef<SWidget> UEditTwinCoreProgrammaticWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}
	return Super::RebuildWidget();
}

void UEditTwinCoreProgrammaticWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Bind TwinPropertiesButtonsWidget events (AddUniqueDynamic to prevent duplicate bindings if NativeConstruct fires multiple times)
	if (TwinPropertiesButtonsWidget)
	{
		TwinPropertiesButtonsWidget->OnBackCloseButtonClicked.AddUniqueDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleBackCloseButtonClicked);
		TwinPropertiesButtonsWidget->OnCopyFromButtonClicked.AddUniqueDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleCopyFromButtonClicked);
		TwinPropertiesButtonsWidget->OnSaveButtonClicked.AddUniqueDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleSaveButtonClicked);
	}

	// Bind parent's UnhighlightRequested delegate to unhighlight twin list items
	UnhighlightRequested.AddUniqueDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleUnhighlightRequested);

	// Bind text commit delegates for field change events
	if (Twin_ID_Edit)
	{
		Twin_ID_Edit->OnTextCommitted.AddUniqueDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleTwinIdCommitted);
	}
	if (Coord_X_Edit)
	{
		Coord_X_Edit->OnTextCommitted.AddUniqueDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleLongitudeCommitted);
	}
	if (Coord_Y_Edit)
	{
		Coord_Y_Edit->OnTextCommitted.AddUniqueDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleLatitudeCommitted);
	}
	if (Coord_Z_Edit)
	{
		Coord_Z_Edit->OnTextCommitted.AddUniqueDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleElevationCommitted);
	}
	if (LocationModeComboBox)
	{
		LocationModeComboBox->OnSelectionChanged.AddUniqueDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleLocationModeSelectionChanged);
	}
	if (StreamNameComboBox)
	{
		StreamNameComboBox->OnSelectionChanged.AddUniqueDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleStreamNameSelectionChanged);
	}

	// Bind tab click events
	if (PropertiesTabButton)
	{
		PropertiesTabButton->OnClicked.AddUniqueDynamic(this, &UEditTwinCoreProgrammaticWidget::HandlePropertiesTabClicked);
	}
	if (TelemetryTabButton)
	{
		TelemetryTabButton->OnClicked.AddUniqueDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleTelemetryTabClicked);
	}
	if (RelationshipsTabButton)
	{
		RelationshipsTabButton->OnClicked.AddUniqueDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleRelationshipsTabClicked);
	}

}

void UEditTwinCoreProgrammaticWidget::NativeDestruct()
{
	// Unbind TwinPropertiesButtonsWidget events
	if (TwinPropertiesButtonsWidget)
	{
		TwinPropertiesButtonsWidget->OnBackCloseButtonClicked.RemoveDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleBackCloseButtonClicked);
		TwinPropertiesButtonsWidget->OnCopyFromButtonClicked.RemoveDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleCopyFromButtonClicked);
		TwinPropertiesButtonsWidget->OnSaveButtonClicked.RemoveDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleSaveButtonClicked);
	}

	// Unbind parent's UnhighlightRequested delegate
	UnhighlightRequested.RemoveDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleUnhighlightRequested);

	// Unbind text commit delegates
	if (Twin_ID_Edit)
	{
		Twin_ID_Edit->OnTextCommitted.RemoveDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleTwinIdCommitted);
	}
	if (Coord_X_Edit)
	{
		Coord_X_Edit->OnTextCommitted.RemoveDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleLongitudeCommitted);
	}
	if (Coord_Y_Edit)
	{
		Coord_Y_Edit->OnTextCommitted.RemoveDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleLatitudeCommitted);
	}
	if (Coord_Z_Edit)
	{
		Coord_Z_Edit->OnTextCommitted.RemoveDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleElevationCommitted);
	}
	if (LocationModeComboBox)
	{
		LocationModeComboBox->OnSelectionChanged.RemoveDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleLocationModeSelectionChanged);
	}
	if (StreamNameComboBox)
	{
		StreamNameComboBox->OnSelectionChanged.RemoveDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleStreamNameSelectionChanged);
	}

	// Unbind tab click events
	if (PropertiesTabButton)
	{
		PropertiesTabButton->OnClicked.RemoveDynamic(this, &UEditTwinCoreProgrammaticWidget::HandlePropertiesTabClicked);
	}
	if (TelemetryTabButton)
	{
		TelemetryTabButton->OnClicked.RemoveDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleTelemetryTabClicked);
	}
	if (RelationshipsTabButton)
	{
		RelationshipsTabButton->OnClicked.RemoveDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleRelationshipsTabClicked);
	}

	if (UTurboTwinSubsystem* TTSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
	{
		TTSubsystem->OnSessionReady.RemoveDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleSessionReady);
	}

	// Unsubscribe from telemetry, property, and metadata updates
	UnsubscribeFromTelemetryUpdates();
	UnsubscribeFromPropertyUpdates();
	UnsubscribeFromMetadataUpdates();

	// Unregister from STDBSubscriptionManager (ITurboTwinListener interface)
	UnregisterFromSTDBSubscriptionManager();

	// Unbind from table subscription callback
	if (bSubscribedToTableSubscription)
	{
		if (USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>())
		{
			SubManager->OnTableSubscriptionApplied.RemoveDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleTableSubscriptionApplied);
		}
		bSubscribedToTableSubscription = false;
	}

	Super::NativeDestruct();
}

void UEditTwinCoreProgrammaticWidget::BuildWidgetTree()
{
	// Colors from JSON
	const FLinearColor BorderBackgroundColor(0.017642f, 0.017642f, 0.017642f, 1.0f);
	const FLinearColor LabelColor(0.577580f, 0.577580f, 0.577580f, 1.0f);
	const FLinearColor TransparentLabelColor(1.0f, 1.0f, 1.0f, 0.0f); // For invisible alignment labels

	// ====== Root: SizeBox for minimum dimensions ======
	USizeBox* RootSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RootSizeBox"));
	RootSizeBox->SetMinDesiredWidth(620.0f);  // Increased minimum width for date/time widgets
	RootSizeBox->SetMinDesiredHeight(300.0f); // Minimum height for in-place display
	WidgetTree->RootWidget = RootSizeBox;

	// ====== Border_0 ======
	Border_0 = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border_0"));
	Border_0->SetBrushColor(BorderBackgroundColor);
	RootSizeBox->AddChild(Border_0);

	// ====== Overlay_3 ======
	Overlay_3 = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_3"));
	Overlay_3->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Border_0->AddChild(Overlay_3);

	// ====== VerticalBox ======
	VerticalBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox"));
	VerticalBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Overlay_3->AddChild(VerticalBox);
	if (UOverlaySlot* VerticalBoxSlot = Cast<UOverlaySlot>(VerticalBox->Slot))
	{
		VerticalBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		VerticalBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// ====== TwinPropertiesButtonsWidget ======
	TwinPropertiesButtonsWidget = WidgetTree->ConstructWidget<UTwinPropertiesButtonsWidget>(UTwinPropertiesButtonsWidget::StaticClass(), TEXT("TwinPropertiesButtonsWidget"));
	VerticalBox->AddChild(TwinPropertiesButtonsWidget);
	if (UVerticalBoxSlot* TPBSlot = Cast<UVerticalBoxSlot>(TwinPropertiesButtonsWidget->Slot))
	{
		TPBSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		TPBSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// ====== TwinIDLabel ======
	TwinIDLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TwinIDLabel"));
	TwinIDLabel->SetText(FText::FromString(TEXT("Twin ID")));
	ConfigureLabelStyle(TwinIDLabel);
	VerticalBox->AddChild(TwinIDLabel);
	if (UVerticalBoxSlot* TwinIDLabelSlot = Cast<UVerticalBoxSlot>(TwinIDLabel->Slot))
	{
		TwinIDLabelSlot->SetPadding(FMargin(5.0f, 5.0f, 5.0f, 0.0f));
		TwinIDLabelSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		TwinIDLabelSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// ====== Twin_ID_Edit ======
	Twin_ID_Edit = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("Twin_ID_Edit"));
	ConfigureEditableTextBoxStyle(Twin_ID_Edit, true); // ReadOnly
	VerticalBox->AddChild(Twin_ID_Edit);
	if (UVerticalBoxSlot* TwinIdEditSlot = Cast<UVerticalBoxSlot>(Twin_ID_Edit->Slot))
	{
		TwinIdEditSlot->SetPadding(FMargin(5.0f, 5.0f, 5.0f, 0.0f));
		TwinIdEditSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		TwinIdEditSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// ====== BaseModelLabel ======
	BaseModelLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("BaseModelLabel"));
	BaseModelLabel->SetText(FText::FromString(TEXT("Base Model")));
	ConfigureLabelStyle(BaseModelLabel);
	VerticalBox->AddChild(BaseModelLabel);
	if (UVerticalBoxSlot* BaseModelLabelSlot = Cast<UVerticalBoxSlot>(BaseModelLabel->Slot))
	{
		BaseModelLabelSlot->SetPadding(FMargin(5.0f, 5.0f, 5.0f, 0.0f));
		BaseModelLabelSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		BaseModelLabelSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// ====== Extends_Edit ======
	Extends_Edit = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("Extends_Edit"));
	ConfigureEditableTextBoxStyle(Extends_Edit, true); // ReadOnly
	VerticalBox->AddChild(Extends_Edit);
	if (UVerticalBoxSlot* ExtendsEditSlot = Cast<UVerticalBoxSlot>(Extends_Edit->Slot))
	{
		ExtendsEditSlot->SetPadding(FMargin(5.0f, 5.0f, 5.0f, 0.0f));
		ExtendsEditSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ExtendsEditSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// ====== Location Mode Row (Horizontal: Label + ComboBox) ======
	LocationModeRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("LocationModeRow"));
	LocationModeRow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	VerticalBox->AddChild(LocationModeRow);
	if (UVerticalBoxSlot* LocationModeRowSlot = Cast<UVerticalBoxSlot>(LocationModeRow->Slot))
	{
		LocationModeRowSlot->SetPadding(FMargin(5.0f, 5.0f, 5.0f, 0.0f));
		LocationModeRowSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		LocationModeRowSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Location Mode Label (fixed width)
	USizeBox* LocationModeLabelSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("LocationModeLabelSizeBox"));
	LocationModeLabelSizeBox->SetWidthOverride(100.0f);
	LocationModeRow->AddChild(LocationModeLabelSizeBox);
	if (UHorizontalBoxSlot* LabelSizeBoxSlot = Cast<UHorizontalBoxSlot>(LocationModeLabelSizeBox->Slot))
	{
		LabelSizeBoxSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
		LabelSizeBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	LocationModeLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LocationModeLabel"));
	LocationModeLabel->SetText(FText::FromString(TEXT("Location Mode")));
	// White color, small font (matching Slate style)
	LocationModeLabel->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	LocationModeLabel->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", 9.0f));
	LocationModeLabelSizeBox->AddChild(LocationModeLabel);

	// Location Mode ComboBox (fills remaining space)
	LocationModeComboBox = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("LocationModeComboBox"));
	LocationModeComboBox->AddOption(TEXT("Static"));
	LocationModeComboBox->AddOption(TEXT("Dynamic"));
	LocationModeComboBox->AddOption(TEXT("None"));
	LocationModeComboBox->SetSelectedOption(TEXT("Static")); // Default to Static

	// Apply dark theme styling from StyleLibrary
	{
		FComboBoxStyle ComboBoxStyle;
		FTableRowStyle ItemStyle;
		FScrollBarStyle ScrollBarStyle;
		FSlateFontInfo OutFont;
		FSlateColor OutForegroundColor;
		UStyleLibrary::GetComboboxStyle(ComboBoxStyle, ItemStyle, ScrollBarStyle, OutFont, OutForegroundColor);

		LocationModeComboBox->SetWidgetStyle(ComboBoxStyle);
		LocationModeComboBox->SetItemStyle(ItemStyle);
		LocationModeComboBox->SetContentPadding(FMargin(5.0f));

		// Set Font via reflection
		if (FStructProperty* FontProp = CastField<FStructProperty>(UComboBoxString::StaticClass()->FindPropertyByName(TEXT("Font"))))
		{
			void* FontPtr = FontProp->ContainerPtrToValuePtr<void>(LocationModeComboBox);
			FontProp->CopySingleValue(FontPtr, &OutFont);
		}

		// Set ForegroundColor via reflection
		if (FStructProperty* ColorProp = CastField<FStructProperty>(UComboBoxString::StaticClass()->FindPropertyByName(TEXT("ForegroundColor"))))
		{
			void* ColorPtr = ColorProp->ContainerPtrToValuePtr<void>(LocationModeComboBox);
			ColorProp->CopySingleValue(ColorPtr, &OutForegroundColor);
		}
	}

	LocationModeRow->AddChild(LocationModeComboBox);
	if (UHorizontalBoxSlot* ComboBoxSlot = Cast<UHorizontalBoxSlot>(LocationModeComboBox->Slot))
	{
		ComboBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ComboBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// ====== Stream Name Row (Horizontal: Label + TextBox) - for Dynamic mode ======
	StreamNameRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("StreamNameRow"));
	StreamNameRow->SetVisibility(ESlateVisibility::Collapsed); // Hidden by default (shown for Dynamic)
	VerticalBox->AddChild(StreamNameRow);
	if (UVerticalBoxSlot* StreamNameRowSlot = Cast<UVerticalBoxSlot>(StreamNameRow->Slot))
	{
		StreamNameRowSlot->SetPadding(FMargin(5.0f, 5.0f, 5.0f, 0.0f));
		StreamNameRowSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		StreamNameRowSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Stream Name Label (fixed width)
	USizeBox* StreamNameLabelSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("StreamNameLabelSizeBox"));
	StreamNameLabelSizeBox->SetWidthOverride(100.0f);
	StreamNameRow->AddChild(StreamNameLabelSizeBox);
	if (UHorizontalBoxSlot* StreamLabelSizeBoxSlot = Cast<UHorizontalBoxSlot>(StreamNameLabelSizeBox->Slot))
	{
		StreamLabelSizeBoxSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
		StreamLabelSizeBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	StreamNameLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("StreamNameLabel"));
	StreamNameLabel->SetText(FText::FromString(TEXT("Stream Name")));
	// White color, small font (matching Slate style)
	StreamNameLabel->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	StreamNameLabel->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", 9.0f));
	StreamNameLabelSizeBox->AddChild(StreamNameLabel);

	// Stream Name ComboBox (populated from telemetry module's twin_transform table)
	StreamNameComboBox = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("StreamNameComboBox"));
	// Apply dark theme styling from StyleLibrary (same as LocationModeComboBox)
	{
		FComboBoxStyle ComboBoxStyle;
		FTableRowStyle ItemStyle;
		FScrollBarStyle ScrollBarStyle;
		FSlateFontInfo OutFont;
		FSlateColor OutForegroundColor;
		UStyleLibrary::GetComboboxStyle(ComboBoxStyle, ItemStyle, ScrollBarStyle, OutFont, OutForegroundColor);

		StreamNameComboBox->SetWidgetStyle(ComboBoxStyle);
		StreamNameComboBox->SetItemStyle(ItemStyle);
		StreamNameComboBox->SetContentPadding(FMargin(5.0f));

		// Set Font via reflection
		if (FStructProperty* FontProp = CastField<FStructProperty>(UComboBoxString::StaticClass()->FindPropertyByName(TEXT("Font"))))
		{
			void* FontPtr = FontProp->ContainerPtrToValuePtr<void>(StreamNameComboBox);
			FontProp->CopySingleValue(FontPtr, &OutFont);
		}

		// Set ForegroundColor via reflection
		if (FStructProperty* ColorProp = CastField<FStructProperty>(UComboBoxString::StaticClass()->FindPropertyByName(TEXT("ForegroundColor"))))
		{
			void* ColorPtr = ColorProp->ContainerPtrToValuePtr<void>(StreamNameComboBox);
			ColorProp->CopySingleValue(ColorPtr, &OutForegroundColor);
		}
	}
	StreamNameRow->AddChild(StreamNameComboBox);
	if (UHorizontalBoxSlot* StreamEditSlot = Cast<UHorizontalBoxSlot>(StreamNameComboBox->Slot))
	{
		StreamEditSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		StreamEditSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// ====== Coordinates Header with Lock Button (for Static mode) ======
	UHorizontalBox* CoordinatesHeaderBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("CoordinatesHeaderBox"));
	CoordinatesHeaderBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	VerticalBox->AddChild(CoordinatesHeaderBox);
	if (UVerticalBoxSlot* CoordinatesHeaderSlot = Cast<UVerticalBoxSlot>(CoordinatesHeaderBox->Slot))
	{
		CoordinatesHeaderSlot->SetPadding(FMargin(5.0f, 5.0f, 5.0f, 5.0f));
		CoordinatesHeaderSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		CoordinatesHeaderSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Coordinates Label
	CoordinatesLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("CoordinatesLabel"));
	CoordinatesLabel->SetText(FText::FromString(TEXT("Coordinates")));
	ConfigureLabelStyle(CoordinatesLabel);
	CoordinatesHeaderBox->AddChild(CoordinatesLabel);
	if (UHorizontalBoxSlot* CoordLabelSlot = Cast<UHorizontalBoxSlot>(CoordinatesLabel->Slot))
	{
		CoordLabelSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
		CoordLabelSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// ====== HorizontalBox_Longitude ======
	HorizontalBox_Longitude = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_Longitude"));
	HorizontalBox_Longitude->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	VerticalBox->AddChild(HorizontalBox_Longitude);
	if (UVerticalBoxSlot* LongitudeBoxSlot = Cast<UVerticalBoxSlot>(HorizontalBox_Longitude->Slot))
	{
		LongitudeBoxSlot->SetPadding(FMargin(5.0f, 0.0f, 5.0f, 2.0f));
		LongitudeBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		LongitudeBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Top);
	}

	// Overlay_2 (contains LongitudeLabel)
	Overlay_2 = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_2"));
	Overlay_2->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	HorizontalBox_Longitude->AddChild(Overlay_2);
	if (UHorizontalBoxSlot* Overlay2Slot = Cast<UHorizontalBoxSlot>(Overlay_2->Slot))
	{
		Overlay2Slot->SetPadding(FMargin(5.0f, 0.0f, 0.0f, 0.0f));
		Overlay2Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
		Overlay2Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	LongitudeLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LongitudeLabel"));
	LongitudeLabel->SetText(FText::FromString(TEXT("Longitude")));
	ConfigureLabelStyle(LongitudeLabel);
	Overlay_2->AddChild(LongitudeLabel);
	if (UOverlaySlot* LongitudeLabelSlot = Cast<UOverlaySlot>(LongitudeLabel->Slot))
	{
		LongitudeLabelSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		LongitudeLabelSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Coord_X_Edit
	Coord_X_Edit = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("Coord_X_Edit"));
	ConfigureEditableTextBoxStyle(Coord_X_Edit, false); // Editable
	HorizontalBox_Longitude->AddChild(Coord_X_Edit);
	if (UHorizontalBoxSlot* CoordXSlot = Cast<UHorizontalBoxSlot>(Coord_X_Edit->Slot))
	{
		FSlateChildSize FillSize(ESlateSizeRule::Fill);
		FillSize.Value = 1.0f;
		CoordXSlot->SetSize(FillSize);
		CoordXSlot->SetPadding(FMargin(5.0f, 0.0f, 0.0f, 0.0f));
		CoordXSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		CoordXSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// ====== HorizontalBox_Latitude ======
	HorizontalBox_Latitude = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_Latitude"));
	HorizontalBox_Latitude->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	VerticalBox->AddChild(HorizontalBox_Latitude);
	if (UVerticalBoxSlot* LatitudeBoxSlot = Cast<UVerticalBoxSlot>(HorizontalBox_Latitude->Slot))
	{
		LatitudeBoxSlot->SetPadding(FMargin(5.0f, 0.0f, 5.0f, 2.0f));
		LatitudeBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		LatitudeBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Top);
	}

	// Overlay_0 (contains LongitudeLabel_1 for alignment + LatitudeLabel)
	Overlay_0 = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_0"));
	Overlay_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	HorizontalBox_Latitude->AddChild(Overlay_0);
	if (UHorizontalBoxSlot* Overlay0Slot = Cast<UHorizontalBoxSlot>(Overlay_0->Slot))
	{
		Overlay0Slot->SetPadding(FMargin(5.0f, 0.0f, 0.0f, 0.0f));
		Overlay0Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
		Overlay0Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// LongitudeLabel_1 (invisible, for alignment)
	LongitudeLabel_1 = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LongitudeLabel_1"));
	LongitudeLabel_1->SetText(FText::FromString(TEXT("Longitude")));
	LongitudeLabel_1->SetColorAndOpacity(FSlateColor(TransparentLabelColor));
	FSlateFontInfo FontInfo1 = FCoreStyle::GetDefaultFontStyle("Regular", 7.5f);
	LongitudeLabel_1->SetFont(FontInfo1);
	Overlay_0->AddChild(LongitudeLabel_1);
	if (UOverlaySlot* LongitudeLabel1Slot = Cast<UOverlaySlot>(LongitudeLabel_1->Slot))
	{
		LongitudeLabel1Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		LongitudeLabel1Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// LatitudeLabel (visible)
	LatitudeLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LatitudeLabel"));
	LatitudeLabel->SetText(FText::FromString(TEXT("Latitude")));
	ConfigureLabelStyle(LatitudeLabel);
	Overlay_0->AddChild(LatitudeLabel);
	if (UOverlaySlot* LatitudeLabelSlot = Cast<UOverlaySlot>(LatitudeLabel->Slot))
	{
		LatitudeLabelSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		LatitudeLabelSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Coord_Y_Edit
	Coord_Y_Edit = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("Coord_Y_Edit"));
	ConfigureEditableTextBoxStyle(Coord_Y_Edit, false);
	HorizontalBox_Latitude->AddChild(Coord_Y_Edit);
	if (UHorizontalBoxSlot* CoordYSlot = Cast<UHorizontalBoxSlot>(Coord_Y_Edit->Slot))
	{
		FSlateChildSize FillSize(ESlateSizeRule::Fill);
		FillSize.Value = 1.0f;
		CoordYSlot->SetSize(FillSize);
		CoordYSlot->SetPadding(FMargin(5.0f, 0.0f, 0.0f, 0.0f));
		CoordYSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		CoordYSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// ====== HorizontalBox_Elevation ======
	HorizontalBox_Elevation = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_Elevation"));
	HorizontalBox_Elevation->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	VerticalBox->AddChild(HorizontalBox_Elevation);
	if (UVerticalBoxSlot* ElevationBoxSlot = Cast<UVerticalBoxSlot>(HorizontalBox_Elevation->Slot))
	{
		ElevationBoxSlot->SetPadding(FMargin(5.0f, 0.0f, 5.0f, 2.0f));
		ElevationBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ElevationBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Top);
	}

	// Overlay_1 (contains LongitudeLabel_2 for alignment + ElevationLabel)
	Overlay_1 = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_1"));
	Overlay_1->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	HorizontalBox_Elevation->AddChild(Overlay_1);
	if (UHorizontalBoxSlot* Overlay1Slot = Cast<UHorizontalBoxSlot>(Overlay_1->Slot))
	{
		Overlay1Slot->SetPadding(FMargin(5.0f, 0.0f, 0.0f, 0.0f));
		Overlay1Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
		Overlay1Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// LongitudeLabel_2 (invisible, for alignment)
	LongitudeLabel_2 = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LongitudeLabel_2"));
	LongitudeLabel_2->SetText(FText::FromString(TEXT("Longitude")));
	LongitudeLabel_2->SetColorAndOpacity(FSlateColor(TransparentLabelColor));
	FSlateFontInfo FontInfo2 = FCoreStyle::GetDefaultFontStyle("Regular", 7.5f);
	LongitudeLabel_2->SetFont(FontInfo2);
	Overlay_1->AddChild(LongitudeLabel_2);
	if (UOverlaySlot* LongitudeLabel2Slot = Cast<UOverlaySlot>(LongitudeLabel_2->Slot))
	{
		LongitudeLabel2Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		LongitudeLabel2Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// ElevationLabel (visible)
	ElevationLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ElevationLabel"));
	ElevationLabel->SetText(FText::FromString(TEXT("Elevation")));
	ConfigureLabelStyle(ElevationLabel);
	Overlay_1->AddChild(ElevationLabel);
	if (UOverlaySlot* ElevationLabelSlot = Cast<UOverlaySlot>(ElevationLabel->Slot))
	{
		ElevationLabelSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ElevationLabelSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// Coord_Z_Edit
	Coord_Z_Edit = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("Coord_Z_Edit"));
	ConfigureEditableTextBoxStyle(Coord_Z_Edit, false);
	HorizontalBox_Elevation->AddChild(Coord_Z_Edit);
	if (UHorizontalBoxSlot* CoordZSlot = Cast<UHorizontalBoxSlot>(Coord_Z_Edit->Slot))
	{
		FSlateChildSize FillSize(ESlateSizeRule::Fill);
		FillSize.Value = 1.0f;
		CoordZSlot->SetSize(FillSize);
		CoordZSlot->SetPadding(FMargin(5.0f, 0.0f, 0.0f, 0.0f));
		CoordZSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		CoordZSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	// ====== Tab Bar ======
	TabBar = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TabBar"));
	TabBar->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	VerticalBox->AddChild(TabBar);
	if (UVerticalBoxSlot* TabBarSlot = Cast<UVerticalBoxSlot>(TabBar->Slot))
	{
		TabBarSlot->SetPadding(FMargin(5.0f, 5.0f, 5.0f, 0.0f));
		TabBarSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
	}

	const FLinearColor TabInactiveBg(0.035f, 0.035f, 0.035f, 1.0f);
	const FLinearColor TabActiveBg(0.07f, 0.07f, 0.07f, 1.0f);
	const FLinearColor TabTextActive(1.0f, 1.0f, 1.0f, 1.0f);
	const FLinearColor TabTextInactive(0.5f, 0.5f, 0.5f, 1.0f);
	FSlateFontInfo TabFont = FCoreStyle::GetDefaultFontStyle("Bold", 9.0f);

	// Helper lambda to create tab button
	auto CreateTabButton = [&](const FString& TabName, const FString& LabelText) -> TTuple<UButton*, UTextBlock*>
	{
		UButton* OutButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), *FString::Printf(TEXT("%sTabButton"), *TabName));
		OutButton->SetBackgroundColor(TabInactiveBg);

		// Remove white border by setting custom button style with no outline
		FButtonStyle BtnStyle = OutButton->GetStyle();
		FSlateBrush NoBorderBrush;
		NoBorderBrush.DrawAs = ESlateBrushDrawType::Box;
		NoBorderBrush.TintColor = FSlateColor(TabInactiveBg);
		NoBorderBrush.OutlineSettings.Width = 0.0f;
		NoBorderBrush.OutlineSettings.Color = FSlateColor(FLinearColor::Transparent);
		BtnStyle.SetNormal(NoBorderBrush);
		BtnStyle.SetHovered(NoBorderBrush);
		BtnStyle.SetPressed(NoBorderBrush);
		OutButton->SetStyle(BtnStyle);

		UTextBlock* OutText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *FString::Printf(TEXT("%sTabText"), *TabName));
		OutText->SetText(FText::FromString(LabelText));
		OutText->SetFont(TabFont);
		OutText->SetColorAndOpacity(FSlateColor(TabTextInactive));
		OutButton->AddChild(OutText);
		if (UButtonSlot* TextSlot = Cast<UButtonSlot>(OutText->Slot))
		{
			TextSlot->SetPadding(FMargin(10.0f, 5.0f, 10.0f, 5.0f));
			TextSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
			TextSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
		}

		return MakeTuple(OutButton, OutText);
	};

	// Properties Tab
	{
		auto [Button, Text] = CreateTabButton(TEXT("Properties"), TEXT("Properties"));
		PropertiesTabButton = Button;
		PropertiesTabText = Text;
	}
	TabBar->AddChild(PropertiesTabButton);
	if (UHorizontalBoxSlot* PropTabSlot = Cast<UHorizontalBoxSlot>(PropertiesTabButton->Slot))
	{
		PropTabSlot->SetPadding(FMargin(0.0f, 0.0f, 2.0f, 0.0f));
	}

	// Telemetry Tab
	{
		auto [Button, Text] = CreateTabButton(TEXT("Telemetry"), TEXT("Telemetry"));
		TelemetryTabButton = Button;
		TelemetryTabText = Text;
	}
	TabBar->AddChild(TelemetryTabButton);
	if (UHorizontalBoxSlot* TelTabSlot = Cast<UHorizontalBoxSlot>(TelemetryTabButton->Slot))
	{
		TelTabSlot->SetPadding(FMargin(0.0f, 0.0f, 2.0f, 0.0f));
	}

	// Relationships Tab
	{
		auto [Button, Text] = CreateTabButton(TEXT("Relationships"), TEXT("Relationships"));
		RelationshipsTabButton = Button;
		RelationshipsTabText = Text;
	}
	TabBar->AddChild(RelationshipsTabButton);

	// ====== Tab Content Widget Switcher ======
	TabSwitcher = WidgetTree->ConstructWidget<UWidgetSwitcher>(UWidgetSwitcher::StaticClass(), TEXT("TabSwitcher"));
	TabSwitcher->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	VerticalBox->AddChild(TabSwitcher);
	if (UVerticalBoxSlot* SwitcherSlot = Cast<UVerticalBoxSlot>(TabSwitcher->Slot))
	{
		SwitcherSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		FSlateChildSize FillSize(ESlateSizeRule::Fill);
		FillSize.Value = 1.0f;
		SwitcherSlot->SetSize(FillSize);
	}

	// ====== Tab 0: Properties Content ======
	ScrollBox_0 = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("ScrollBox_0"));
	ScrollBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	TabSwitcher->AddChild(ScrollBox_0);

	Property_List = WidgetTree->ConstructWidget<UTwinPropertyListWidget>(UTwinPropertyListWidget::StaticClass(), TEXT("Property_List"));
	ScrollBox_0->AddChild(Property_List);

	// ====== Tab 1: Telemetry Content ======
	UScrollBox* TelemetryScrollBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("TelemetryScrollBox"));
	TelemetryScrollBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	TabSwitcher->AddChild(TelemetryScrollBox);
	Telemetry_List = WidgetTree->ConstructWidget<UTwinPropertyListWidget>(UTwinPropertyListWidget::StaticClass(), TEXT("Telemetry_List"));
	// Note: Telemetry is read-only - this is set via PopulatePropertiesInUi(data, true)
	TelemetryScrollBox->AddChild(Telemetry_List);

	// ====== Tab 2: Relationships Content ======
	RelationshipBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("RelationshipBox"));
	RelationshipBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	TabSwitcher->AddChild(RelationshipBox);

	RelationshipBoxWidget = WidgetTree->ConstructWidget<URelationshipWidget>(URelationshipWidget::StaticClass(), TEXT("RelationshipBoxWidget"));
	RelationshipBox->AddChild(RelationshipBoxWidget);
	if (UScrollBoxSlot* RelSlot = Cast<UScrollBoxSlot>(RelationshipBoxWidget->Slot))
	{
		RelSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
	}

	// Set initial tab state (Properties tab active)
	CurrentTabIndex = 0;
	TabSwitcher->SetActiveWidgetIndex(0);
	UpdateTabStyles();

	// Keep these for backwards compatibility (but hidden - part of old layout)
	CoordinatesLabel_1 = nullptr;
	SizeBox_0 = nullptr;
}

void UEditTwinCoreProgrammaticWidget::ConfigureEditableTextBoxStyle(UEditableTextBox* TextBox, bool bIsReadOnly)
{
	if (!TextBox) return;

	TextBox->SetIsReadOnly(bIsReadOnly);

	// Style colors from JSON
	const FLinearColor NormalBg(0.044271f, 0.044271f, 0.044271f, 1.0f);
	const FLinearColor HoveredBg(0.085938f, 0.085938f, 0.085938f, 1.0f);
	const FLinearColor FocusedBg(0.100000f, 0.100000f, 0.100000f, 1.0f);
	const FLinearColor ReadOnlyBg(0.035000f, 0.035000f, 0.035000f, 0.100000f);

	const FLinearColor NormalOutline(0.005182f, 0.005182f, 0.005182f, 1.0f);
	const FLinearColor HoveredOutline(0.138021f, 0.138021f, 0.138021f, 1.0f);
	const FLinearColor FocusedOutline(0.309896f, 0.309896f, 0.309896f, 1.0f);

	const FLinearColor TextBoxFgColor(0.656250f, 0.656250f, 0.656250f, 1.0f);
	const FLinearColor TextColor(1.0f, 1.0f, 1.0f, 1.0f);

	FEditableTextBoxStyle& Style = TextBox->WidgetStyle;

	auto ConfigureBrush = [&](FSlateBrush& Brush, const FLinearColor& BgColor, const FLinearColor& OutlineColor)
	{
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(BgColor);
		Brush.ImageSize = FVector2D(64.0f, 64.0f);
		Brush.ImageType = ESlateBrushImageType::FullColor;
		if (GradientTexture)
		{
			Brush.SetResourceObject(GradientTexture);
		}
		Brush.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
		Brush.OutlineSettings.Color = FSlateColor(OutlineColor);
		Brush.OutlineSettings.Width = 1.0f;
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	};

	ConfigureBrush(Style.BackgroundImageNormal, NormalBg, NormalOutline);
	ConfigureBrush(Style.BackgroundImageHovered, HoveredBg, HoveredOutline);
	ConfigureBrush(Style.BackgroundImageFocused, FocusedBg, FocusedOutline);
	ConfigureBrush(Style.BackgroundImageReadOnly, ReadOnlyBg, NormalOutline);

	Style.Padding = FMargin(2.0f, 4.0f, 2.0f, 4.0f);
	Style.ForegroundColor = FSlateColor(TextBoxFgColor);
	Style.FocusedForegroundColor = FSlateColor(TextColor);

	// Font
	Style.TextStyle.Font = FCoreStyle::GetDefaultFontStyle("Regular", 7.5f);
	Style.TextStyle.ColorAndOpacity = FSlateColor(TextColor);
}

void UEditTwinCoreProgrammaticWidget::ConfigureLabelStyle(UTextBlock* Label)
{
	if (!Label) return;

	const FLinearColor LabelColor(0.577580f, 0.577580f, 0.577580f, 1.0f);
	Label->SetColorAndOpacity(FSlateColor(LabelColor));

	FSlateFontInfo FontInfo = FCoreStyle::GetDefaultFontStyle("Regular", 7.5f);
	Label->SetFont(FontInfo);
}

FSlateFontInfo UEditTwinCoreProgrammaticWidget::GetEditorModeFont() const
{
	// Editor mode uses a different font - this would be retrieved from a style library in production
	return FCoreStyle::GetDefaultFontStyle("Regular", 7.5f);
}

void UEditTwinCoreProgrammaticWidget::SetEditorMode()
{
	// Set editor mode font on labels
	FSlateFontInfo EditorFont = GetEditorModeFont();

	TArray<UTextBlock*> Labels = {
		TwinIDLabel, BaseModelLabel, CoordinatesLabel, LongitudeLabel,
		LatitudeLabel, ElevationLabel, LongitudeLabel_1, LongitudeLabel_2, CoordinatesLabel_1
	};

	for (UTextBlock* Label : Labels)
	{
		if (Label)
		{
			Label->SetFont(EditorFont);
		}
	}

	// Apply padding adjustments for editor mode as per JSON Set Editor Mode function
	// The BP applies padding of 3.0 to various labels in editor mode
	const float EditorPadding = 3.0f;

	if (TwinIDLabel)
	{
		if (UVerticalBoxSlot* TwinIDSlot = Cast<UVerticalBoxSlot>(TwinIDLabel->Slot))
		{
			TwinIDSlot->SetPadding(FMargin(EditorPadding));
		}
	}

	if (BaseModelLabel)
	{
		if (UVerticalBoxSlot* BaseModelSlot = Cast<UVerticalBoxSlot>(BaseModelLabel->Slot))
		{
			BaseModelSlot->SetPadding(FMargin(EditorPadding));
		}
	}
}

void UEditTwinCoreProgrammaticWidget::FillParams(const FDTDLTwin& InTwinRef, int32 InIndex)
{
	// This is a new twin being created
	bIsNew = true;

	TwinRef = InTwinRef;
	Index = InIndex;
	CurrentTwinId = TwinRef.TwinId;
	CurrentModelId = TwinRef.ModelId;

	// Set the twin ID
	if (Twin_ID_Edit)
	{
		Twin_ID_Edit->SetText(FText::FromString(TwinRef.TwinId));
	}

	// Set the extends/base model
	if (Extends_Edit)
	{
		Extends_Edit->SetText(FText::FromString(TwinRef.ModelId));
	}

	// Fetch coordinates from Spacetime (like the original EditTwinWidget does)
	// The TwinRef.Coordinates array is often empty, so we need to query Spacetime directly
	FString EffectiveConnectionName = ConnectionName;
	if (EffectiveConnectionName.IsEmpty())
	{
		// Try to get from settings or use default
		const UTurboTwinProjectSettings* Settings = GetDefault<UTurboTwinProjectSettings>();
		if (Settings)
		{
			EffectiveConnectionName = Settings->DefaultProjectName;
		}
		if (EffectiveConnectionName.IsEmpty())
		{
			EffectiveConnectionName = TEXT("mainconnection");
		}
	}

	// GetTwinMetadataLocation returns: X=Latitude, Y=Longitude, Z=Elevation
	// Our UI fields are: Coord_X=Longitude, Coord_Y=Latitude, Coord_Z=Elevation
	FVector Location = USTDBFunctionLibrary::GetTwinMetadataLocation(TwinRef.TwinId, EffectiveConnectionName);
	if (Coord_X_Edit)
	{
		// Coord_X is Longitude, Location.Y is Longitude
		Coord_X_Edit->SetText(FText::FromString(FString::Printf(TEXT("%.14f"), Location.Y)));
	}
	if (Coord_Y_Edit)
	{
		// Coord_Y is Latitude, Location.X is Latitude
		Coord_Y_Edit->SetText(FText::FromString(FString::Printf(TEXT("%.14f"), Location.X)));
	}
	if (Coord_Z_Edit)
	{
		// Coord_Z is Elevation, Location.Z is Elevation
		Coord_Z_Edit->SetText(FText::FromString(FString::Printf(TEXT("%.14f"), Location.Z)));
	}

	// Load properties from Spacetime
	PopulatePropertiesFromSTDB(TwinRef.TwinId, TwinRef.ModelId);

	// Load telemetries from Spacetime
	LoadTwinTelemetries(TwinRef.TwinId);

	// Load relationships from Spacetime (pass ModelId for new twins that don't exist in Spacetime yet)
	LoadTwinRelationships(TwinRef.TwinId, TwinRef.ModelId);

	// Subscribe to metadata updates for real-time coordinate changes
	SubscribeToMetadataUpdates();

	// Update read-only state based on bIsNew (shows Save button for new twins)
	UpdateReadOnlyState();
}

void UEditTwinCoreProgrammaticWidget::InitForNewTwin(const FString& InTwinId, const FString& InModelId)
{
	// This is a new twin being created
	bIsNew = true;

	Index = 0;
	CurrentTwinId = InTwinId;
	CurrentModelId = InModelId;

	// Set the twin ID
	if (Twin_ID_Edit)
	{
		Twin_ID_Edit->SetText(FText::FromString(InTwinId));
	}

	// Set the extends/base model
	if (Extends_Edit)
	{
		Extends_Edit->SetText(FText::FromString(InModelId));
	}

	// Get effective connection name
	FString EffectiveConnectionName = ConnectionName;
	if (EffectiveConnectionName.IsEmpty())
	{
		const UTurboTwinProjectSettings* Settings = GetDefault<UTurboTwinProjectSettings>();
		if (Settings)
		{
			EffectiveConnectionName = Settings->DefaultProjectName;
		}
		if (EffectiveConnectionName.IsEmpty())
		{
			EffectiveConnectionName = TEXT("mainconnection");
		}
	}

	// For new twins, set default coordinates based on camera position
	// This ensures coordinates are populated when Save is clicked
	SetDefaultCoordinatesFromCamera();

	// Load properties from Spacetime based on model definition
	PopulatePropertiesFromSTDB(InTwinId, InModelId);

	// Load telemetries from Spacetime
	LoadTwinTelemetries(InTwinId);

	// Load relationships from Spacetime (pass ModelId for new twins that don't exist in Spacetime yet)
	LoadTwinRelationships(InTwinId, InModelId);

	// Subscribe to metadata updates for real-time coordinate changes
	SubscribeToMetadataUpdates();

	// Update read-only state based on bIsNew (shows Save button for new twins)
	UpdateReadOnlyState();
}

void UEditTwinCoreProgrammaticWidget::FillParamsById(const FString& InTwinId, int32 InIndex)
{
	// This is an existing twin, not a new one
	bIsNew = false;

	Index = InIndex;
	CurrentTwinId = InTwinId;

	// Get connection name
	FString EffectiveConnectionName = ConnectionName;
	if (EffectiveConnectionName.IsEmpty())
	{
		const UTurboTwinProjectSettings* Settings = GetDefault<UTurboTwinProjectSettings>();
		if (Settings)
		{
			EffectiveConnectionName = Settings->DefaultProjectName;
		}
		if (EffectiveConnectionName.IsEmpty())
		{
			EffectiveConnectionName = TEXT("mainconnection");
		}
	}

	// Get twin data from Spacetime cache
	FTTcDigitalTwinType STDBTwinData;
	if (!USTDBFunctionLibrary::GetTwinById(InTwinId, STDBTwinData, EffectiveConnectionName))
	{
		Handlers::LogHandler::AddMessageToLog(
			FString::Printf(TEXT("[UMG] FillParamsById: Twin not found in Spacetime cache: %s"), *InTwinId),
			ELogMessageType::Error
		);
		return;
	}

	// Store the model ID for later use (e.g., relationship definition lookup)
	CurrentModelId = STDBTwinData.Dtmi;

	// Set the twin ID
	if (Twin_ID_Edit)
	{
		Twin_ID_Edit->SetText(FText::FromString(STDBTwinData.TwinId));
	}

	// Set the extends/base model (Dtmi)
	if (Extends_Edit)
	{
		Extends_Edit->SetText(FText::FromString(STDBTwinData.Dtmi));
	}

	// Get coordinates from Spacetime metadata
	// GetTwinMetadataLocation returns: X=Latitude, Y=Longitude, Z=Elevation
	// Our UI fields are: Coord_X=Longitude, Coord_Y=Latitude, Coord_Z=Elevation
	FVector Location = USTDBFunctionLibrary::GetTwinMetadataLocation(InTwinId, EffectiveConnectionName);
	if (Coord_X_Edit)
	{
		// Coord_X is Longitude, Location.Y is Longitude
		Coord_X_Edit->SetText(FText::FromString(FString::Printf(TEXT("%.14f"), Location.Y)));
	}
	if (Coord_Y_Edit)
	{
		// Coord_Y is Latitude, Location.X is Latitude
		Coord_Y_Edit->SetText(FText::FromString(FString::Printf(TEXT("%.14f"), Location.X)));
	}
	if (Coord_Z_Edit)
	{
		// Coord_Z is Elevation, Location.Z is Elevation
		Coord_Z_Edit->SetText(FText::FromString(FString::Printf(TEXT("%.14f"), Location.Z)));
	}

	// Get LocationMode from Spacetime metadata (for existing twins)
	USTDBConnectionManager* StdbManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
	if (StdbManager)
	{
		UTTcDbConnection* Conn = StdbManager->GetCoreConnection(EffectiveConnectionName);
		if (Conn && Conn->Db && Conn->Db->TurbotwinMetadata)
		{
			FTTcTurboTwinMetadataType Metadata = Conn->Db->TurbotwinMetadata->TwinId->Find(InTwinId);
			FTTcTurboTwinMetadataType Default;
			if (!(Metadata == Default))
			{
				SetLocationMode(Metadata.LocationMode);

				// Load StreamName if present (for Dynamic mode)
				if (Metadata.StreamName.bHasValue)
				{
					SetStreamName(Metadata.StreamName.Value);
				}
			}
		}
	}

	// Load properties from Spacetime
	PopulatePropertiesFromSTDB(InTwinId, STDBTwinData.Dtmi);

	// Load telemetries from Spacetime
	LoadTwinTelemetries(InTwinId);

	// Load relationships from Spacetime (pass model DTMI for relationship definition lookup)
	LoadTwinRelationships(InTwinId, STDBTwinData.Dtmi);

	// Subscribe to metadata updates for real-time coordinate changes
	SubscribeToMetadataUpdates();

	// Register with STDBSubscriptionManager for ITurboTwinListener interface callbacks
	RegisterWithSTDBSubscriptionManager();

	// Update read-only state based on bIsNew (hides Save button for existing twins)
	UpdateReadOnlyState();
}

void UEditTwinCoreProgrammaticWidget::HandleTwinFriendSelected(const FDTDLTwin& InTwinRef)
{
	// Handle friend twin selection
	FillParams(InTwinRef, Index);
}

void UEditTwinCoreProgrammaticWidget::UnhighlightTwinListItems()
{
	// Broadcast unhighlight if the base class has such functionality
	// This would typically iterate through twin items and deselect them
}

void UEditTwinCoreProgrammaticWidget::HandleOnRevert()
{
	// Revert twin by loading the original values
	LoadTwinContents(TwinRef, false, false);
}

void UEditTwinCoreProgrammaticWidget::HandleBackCloseButtonClicked()
{
	OnCloseClicked.Broadcast();
	// Also broadcast OnCancelDispatcher for WidgetSwitcher-based UI to switch back to twin list
	OnCancelDispatcher.Broadcast();
}

void UEditTwinCoreProgrammaticWidget::HandleCopyFromButtonClicked()
{
	// Handle copy from another twin
	// This would typically open a dialog to select a twin to copy from
}

void UEditTwinCoreProgrammaticWidget::HandleSaveButtonClicked()
{
	OnSaveButtonClicked.Broadcast();

	// Check if this is a new twin
	if (bIsNew)
	{
		// Handle new twin creation logic
	}

	// Call base class OnSaveTwinCompleted
	OnSaveTwinCompleted(bIsNew);
	OnSaveTwinCompletedDispatcher.Broadcast();
}

void UEditTwinCoreProgrammaticWidget::HandleUnhighlightRequested()
{
	// Called when parent's UnhighlightRequested delegate fires
	// This calls the UnhighlightTwinListItems function
	UnhighlightTwinListItems();
}

// ====== Field Getters/Setters (migrated from Slate SEditTwinCoreWidget) ======

void UEditTwinCoreProgrammaticWidget::SetTwinId(const FString& InTwinId)
{
	if (Twin_ID_Edit)
	{
		Twin_ID_Edit->SetText(FText::FromString(InTwinId));
	}
}

FString UEditTwinCoreProgrammaticWidget::GetTwinId() const
{
	if (Twin_ID_Edit)
	{
		return Twin_ID_Edit->GetText().ToString();
	}
	return FString();
}

void UEditTwinCoreProgrammaticWidget::SetBaseModel(const FString& InModel)
{
	if (Extends_Edit)
	{
		Extends_Edit->SetText(FText::FromString(InModel));
	}
}

FString UEditTwinCoreProgrammaticWidget::GetBaseModel() const
{
	if (Extends_Edit)
	{
		return Extends_Edit->GetText().ToString();
	}
	return FString();
}

void UEditTwinCoreProgrammaticWidget::SetLongitude(double InLongitude)
{
	if (Coord_X_Edit)
	{
		Coord_X_Edit->SetText(FText::FromString(FString::Printf(TEXT("%.14f"), InLongitude)));
	}
}

double UEditTwinCoreProgrammaticWidget::GetLongitude() const
{
	if (Coord_X_Edit)
	{
		return FCString::Atod(*Coord_X_Edit->GetText().ToString());
	}
	return 0.0;
}

void UEditTwinCoreProgrammaticWidget::SetLatitude(double InLatitude)
{
	if (Coord_Y_Edit)
	{
		Coord_Y_Edit->SetText(FText::FromString(FString::Printf(TEXT("%.14f"), InLatitude)));
	}
}

double UEditTwinCoreProgrammaticWidget::GetLatitude() const
{
	if (Coord_Y_Edit)
	{
		return FCString::Atod(*Coord_Y_Edit->GetText().ToString());
	}
	return 0.0;
}

void UEditTwinCoreProgrammaticWidget::SetElevation(double InElevation)
{
	if (Coord_Z_Edit)
	{
		Coord_Z_Edit->SetText(FText::FromString(FString::Printf(TEXT("%.14f"), InElevation)));
	}
}

double UEditTwinCoreProgrammaticWidget::GetElevation() const
{
	if (Coord_Z_Edit)
	{
		return FCString::Atod(*Coord_Z_Edit->GetText().ToString());
	}
	return 0.0;
}

void UEditTwinCoreProgrammaticWidget::SetLocationMode(ETTcLocationModeType InLocationMode)
{
	CurrentLocationMode = InLocationMode;
	if (LocationModeComboBox)
	{
		switch (InLocationMode)
		{
		case ETTcLocationModeType::Static:
			LocationModeComboBox->SetSelectedOption(TEXT("Static"));
			break;
		case ETTcLocationModeType::Dynamic:
			LocationModeComboBox->SetSelectedOption(TEXT("Dynamic"));
			break;
		case ETTcLocationModeType::None:
			LocationModeComboBox->SetSelectedOption(TEXT("None"));
			break;
		}
	}

	// Update visibility of coordinate/stream fields
	UpdateLocationModeVisibility();
}

ETTcLocationModeType UEditTwinCoreProgrammaticWidget::GetLocationMode() const
{
	return CurrentLocationMode;
}

void UEditTwinCoreProgrammaticWidget::HandleLocationModeSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinWidget: HandleLocationModeSelectionChanged called - SelectedItem='%s'"), *SelectedItem);

	ETTcLocationModeType PreviousMode = CurrentLocationMode;

	if (SelectedItem == TEXT("Static"))
	{
		CurrentLocationMode = ETTcLocationModeType::Static;
	}
	else if (SelectedItem == TEXT("Dynamic"))
	{
		CurrentLocationMode = ETTcLocationModeType::Dynamic;
	}
	else if (SelectedItem == TEXT("None"))
	{
		CurrentLocationMode = ETTcLocationModeType::None;
	}

	// Update visibility of coordinate/stream fields based on new mode
	UpdateLocationModeVisibility();

	// Refresh stream name options when switching to Dynamic mode
	if (CurrentLocationMode == ETTcLocationModeType::Dynamic)
	{
		UE_LOG(LogTemp, Log, TEXT("EditTwinWidget: Switching to Dynamic mode - calling RefreshStreamNameOptions"));
		RefreshStreamNameOptions();
	}

	// For existing twins (editing mode), handle submission
	if (!bIsNew && PreviousMode != CurrentLocationMode)
	{
		if (CurrentLocationMode == ETTcLocationModeType::Dynamic)
		{
			// Dynamic mode: stream name selection will trigger update via combo box
			// No immediate action needed - user selects from dropdown
		}
		else
		{
			// Static/None mode: submit location mode immediately
			FString EffectiveConnectionName = GetConnectionName();
			if (EffectiveConnectionName.IsEmpty())
			{
				EffectiveConnectionName = TEXT("mainconnection");
			}

			USTDBFunctionLibrary::UpdateTwinLocationMode(GetTwinId(), CurrentLocationMode, EffectiveConnectionName);
		}
	}
}

void UEditTwinCoreProgrammaticWidget::HandleStreamNameSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	// Only update for existing twins and user-initiated selections
	if (!bIsNew && SelectionType != ESelectInfo::Direct)
	{
		FString EffectiveConnectionName = GetConnectionName();
		if (EffectiveConnectionName.IsEmpty())
		{
			EffectiveConnectionName = TEXT("mainconnection");
		}

		const FString TwinIdToUpdate = GetTwinId();

		// First update location mode to Dynamic, then update stream name
		USTDBFunctionLibrary::UpdateTwinLocationMode(TwinIdToUpdate, ETTcLocationModeType::Dynamic, EffectiveConnectionName);
		USTDBFunctionLibrary::UpdateTwinDynamicLocationStreamName(TwinIdToUpdate, SelectedItem, EffectiveConnectionName);

		UE_LOG(LogTemp, Log, TEXT("EditTwinWidget: Stream name changed to '%s' for twin '%s'"), *SelectedItem, *TwinIdToUpdate);
	}
}

void UEditTwinCoreProgrammaticWidget::RefreshStreamNameOptions()
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinWidget: RefreshStreamNameOptions ENTER"));

	if (!StreamNameComboBox)
	{
		UE_LOG(LogTemp, Warning, TEXT("EditTwinWidget: RefreshStreamNameOptions - StreamNameComboBox is null!"));
		return;
	}

	// Clear existing options (don't restore selection - user must explicitly select)
	StreamNameComboBox->ClearOptions();

	// Get telemetry connection to access twin_transform table
	FString EffectiveConnectionName = GetConnectionName();
	if (EffectiveConnectionName.IsEmpty())
	{
		EffectiveConnectionName = TEXT("mainconnection");
	}

	USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
	if (!ConnectionManager)
	{
		UE_LOG(LogTemp, Warning, TEXT("EditTwinWidget: Cannot refresh stream names - ConnectionManager not available"));
		return;
	}

	UTTtDbConnection* TelemetryConn = ConnectionManager->GetTelemetryConnection(EffectiveConnectionName);
	if (!TelemetryConn || !TelemetryConn->Db || !TelemetryConn->Db->TwinTransform)
	{
		UE_LOG(LogTemp, Warning, TEXT("EditTwinWidget: Cannot refresh stream names - Telemetry connection or TwinTransform table not available"));
		return;
	}

	// Get all streams from twin_transform table
	TArray<FTTtTwinTransformType> AllTransforms = TelemetryConn->Db->TwinTransform->Iter();

	// Use TSet to avoid duplicates (same stream may have multiple entries)
	TSet<FString> UniqueStreamNames;
	for (const FTTtTwinTransformType& Transform : AllTransforms)
	{
		if (!Transform.StreamName.IsEmpty())
		{
			UniqueStreamNames.Add(Transform.StreamName);
		}
	}

	// Add unique stream names to combo box
	for (const FString& StreamName : UniqueStreamNames)
	{
		StreamNameComboBox->AddOption(StreamName);
	}

	UE_LOG(LogTemp, Log, TEXT("EditTwinWidget: Refreshed stream name options - found %d transform rows, %d unique streams"), AllTransforms.Num(), UniqueStreamNames.Num());

	// If no streams found and this might be a timing issue, schedule a retry
	if (UniqueStreamNames.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("EditTwinWidget: No streams found - telemetry subscription may not have completed yet"));
	}

	// Note: Selection is NOT auto-restored here. Use SetStreamName() to explicitly set selection.
}

void UEditTwinCoreProgrammaticWidget::UpdateLocationModeVisibility()
{
	// Static mode: Show coordinates (editable), hide stream name
	// Dynamic mode: Show coordinates (read-only), show stream name
	// None mode: Hide both

	ESlateVisibility CoordVisibility = ESlateVisibility::Collapsed;
	ESlateVisibility StreamVisibility = ESlateVisibility::Collapsed;
	bool bCoordsReadOnly = false;

	switch (CurrentLocationMode)
	{
	case ETTcLocationModeType::Static:
		CoordVisibility = ESlateVisibility::Visible;
		StreamVisibility = ESlateVisibility::Collapsed;
		bCoordsReadOnly = false;
		// Clear stream name options and selection when switching away from Dynamic
		if (StreamNameComboBox)
		{
			StreamNameComboBox->ClearOptions();
		}
		break;
	case ETTcLocationModeType::Dynamic:
		CoordVisibility = ESlateVisibility::Visible;  // Show coords in Dynamic mode too
		StreamVisibility = ESlateVisibility::Visible;
		bCoordsReadOnly = true;  // But read-only (values come from telemetry)
		break;
	case ETTcLocationModeType::None:
		CoordVisibility = ESlateVisibility::Collapsed;
		StreamVisibility = ESlateVisibility::Collapsed;
		bCoordsReadOnly = false;
		// Clear stream name options and selection when switching away from Dynamic
		if (StreamNameComboBox)
		{
			StreamNameComboBox->ClearOptions();
		}
		break;
	}

	// Update coordinates visibility
	if (CoordinatesLabel) CoordinatesLabel->SetVisibility(CoordVisibility);
	if (HorizontalBox_Longitude) HorizontalBox_Longitude->SetVisibility(CoordVisibility);
	if (HorizontalBox_Latitude) HorizontalBox_Latitude->SetVisibility(CoordVisibility);
	if (HorizontalBox_Elevation) HorizontalBox_Elevation->SetVisibility(CoordVisibility);

	// Update coordinate edit boxes read-only state
	if (Coord_X_Edit) Coord_X_Edit->SetIsReadOnly(bCoordsReadOnly);
	if (Coord_Y_Edit) Coord_Y_Edit->SetIsReadOnly(bCoordsReadOnly);
	if (Coord_Z_Edit) Coord_Z_Edit->SetIsReadOnly(bCoordsReadOnly);

	// Update stream name row visibility
	if (StreamNameRow) StreamNameRow->SetVisibility(StreamVisibility);
}

void UEditTwinCoreProgrammaticWidget::SetStreamName(const FString& InStreamName)
{
	if (StreamNameComboBox)
	{
		// Refresh options first to ensure the stream is in the list
		RefreshStreamNameOptions();

		// Select the stream if it exists in the options
		if (StreamNameComboBox->FindOptionIndex(InStreamName) != -1)
		{
			StreamNameComboBox->SetSelectedOption(InStreamName);
		}
		else if (!InStreamName.IsEmpty())
		{
			// If the stream doesn't exist in the list, add it and select it
			StreamNameComboBox->AddOption(InStreamName);
			StreamNameComboBox->SetSelectedOption(InStreamName);
		}
	}
}

FString UEditTwinCoreProgrammaticWidget::GetStreamName() const
{
	if (StreamNameComboBox)
	{
		return StreamNameComboBox->GetSelectedOption();
	}
	return FString();
}

void UEditTwinCoreProgrammaticWidget::SetRelationshipSectionVisible(bool bVisible)
{
	ESlateVisibility Vis = bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;

	if (CoordinatesLabel_1)
	{
		CoordinatesLabel_1->SetVisibility(Vis);
	}
	if (SizeBox_0)
	{
		SizeBox_0->SetVisibility(Vis);
	}
}

void UEditTwinCoreProgrammaticWidget::NotifySaveTwinCompleted(const FString& InTwinId)
{
	OnSaveTwinCompleted(bIsNew);
	OnSaveTwinCompletedDispatcher.Broadcast();
}

void UEditTwinCoreProgrammaticWidget::UpdateReadOnlyState()
{
	// Twin ID is editable only for new twins
	if (Twin_ID_Edit)
	{
		Twin_ID_Edit->SetIsReadOnly(!bIsNew);
	}
	// Base model is always read-only
	if (Extends_Edit)
	{
		Extends_Edit->SetIsReadOnly(true);
	}
	// Location mode is always editable (for both new and existing twins)
	if (LocationModeComboBox)
	{
		LocationModeComboBox->SetIsEnabled(true);
	}
	// Save button is only needed for new twins (existing twin properties save on Enter)
	if (TwinPropertiesButtonsWidget)
	{
		TwinPropertiesButtonsWidget->SetSaveButtonVisible(bIsNew);
	}
}

// ====== Field Change Handlers (migrated from Slate SEditTwinCoreWidget) ======

void UEditTwinCoreProgrammaticWidget::HandleTwinIdCommitted(const FText& Text, ETextCommit::Type CommitType)
{
	OnTwinIdChanged.Broadcast(Text.ToString());
}

void UEditTwinCoreProgrammaticWidget::HandleLongitudeCommitted(const FText& Text, ETextCommit::Type CommitType)
{
	double Value = FCString::Atod(*Text.ToString());
	OnLongitudeChanged.Broadcast(Value);

	// Save to Spacetime when Enter is pressed (only for existing twins in Static mode)
	// Dynamic mode: coordinates are read-only (come from telemetry stream)
	if (CommitType == ETextCommit::OnEnter && !bIsNew && CurrentLocationMode == ETTcLocationModeType::Static)
	{
		SaveCoordinatesToSTDB();
	}
}

void UEditTwinCoreProgrammaticWidget::HandleLatitudeCommitted(const FText& Text, ETextCommit::Type CommitType)
{
	double Value = FCString::Atod(*Text.ToString());
	OnLatitudeChanged.Broadcast(Value);

	// Save to Spacetime when Enter is pressed (only for existing twins in Static mode)
	// Dynamic mode: coordinates are read-only (come from telemetry stream)
	if (CommitType == ETextCommit::OnEnter && !bIsNew && CurrentLocationMode == ETTcLocationModeType::Static)
	{
		SaveCoordinatesToSTDB();
	}
}

void UEditTwinCoreProgrammaticWidget::HandleElevationCommitted(const FText& Text, ETextCommit::Type CommitType)
{
	double Value = FCString::Atod(*Text.ToString());
	OnElevationChanged.Broadcast(Value);

	// Save to Spacetime when Enter is pressed (only for existing twins in Static mode)
	// Dynamic mode: coordinates are read-only (come from telemetry stream)
	if (CommitType == ETextCommit::OnEnter && !bIsNew && CurrentLocationMode == ETTcLocationModeType::Static)
	{
		SaveCoordinatesToSTDB();
	}
}

// ====== Tab Click Handlers ======

void UEditTwinCoreProgrammaticWidget::HandlePropertiesTabClicked()
{
	SetActiveTab(0);
}

void UEditTwinCoreProgrammaticWidget::HandleTelemetryTabClicked()
{
	SetActiveTab(1);
}

void UEditTwinCoreProgrammaticWidget::HandleRelationshipsTabClicked()
{
	SetActiveTab(2);
}

void UEditTwinCoreProgrammaticWidget::UpdateTabStyles()
{
	const FLinearColor TabActiveBg(0.07f, 0.07f, 0.07f, 1.0f);
	const FLinearColor TabInactiveBg(0.035f, 0.035f, 0.035f, 1.0f);
	const FLinearColor TabTextActive(1.0f, 1.0f, 1.0f, 1.0f);
	const FLinearColor TabTextInactive(0.5f, 0.5f, 0.5f, 1.0f);

	// Properties tab
	if (PropertiesTabButton)
	{
		PropertiesTabButton->SetBackgroundColor(CurrentTabIndex == 0 ? TabActiveBg : TabInactiveBg);
	}
	if (PropertiesTabText)
	{
		PropertiesTabText->SetColorAndOpacity(FSlateColor(CurrentTabIndex == 0 ? TabTextActive : TabTextInactive));
	}

	// Telemetry tab
	if (TelemetryTabButton)
	{
		TelemetryTabButton->SetBackgroundColor(CurrentTabIndex == 1 ? TabActiveBg : TabInactiveBg);
	}
	if (TelemetryTabText)
	{
		TelemetryTabText->SetColorAndOpacity(FSlateColor(CurrentTabIndex == 1 ? TabTextActive : TabTextInactive));
	}

	// Relationships tab
	if (RelationshipsTabButton)
	{
		RelationshipsTabButton->SetBackgroundColor(CurrentTabIndex == 2 ? TabActiveBg : TabInactiveBg);
	}
	if (RelationshipsTabText)
	{
		RelationshipsTabText->SetColorAndOpacity(FSlateColor(CurrentTabIndex == 2 ? TabTextActive : TabTextInactive));
	}
}

void UEditTwinCoreProgrammaticWidget::UpdateTabVisibility()
{
	// Hide tabs that have no content
	// Properties tab - auto-hide if no properties
	if (PropertiesTabButton)
	{
		PropertiesTabButton->SetVisibility(PropertyCount > 0 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	// Telemetry tab - auto-hide if no telemetry
	if (TelemetryTabButton)
	{
		TelemetryTabButton->SetVisibility(TelemetryCount > 0 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	// Relationships tab - visible if model has relationship definitions OR twin has incoming relationships
	// New twins can't have relationships until they're saved to Spacetime
	bool bHasRelationshipDefs = RelationshipBoxWidget && RelationshipBoxWidget->GetAvailableRelationshipDefsCount() > 0;
	bool bHasIncomingRelationships = RelationshipBoxWidget && RelationshipBoxWidget->GetIncomingRelationshipCount() > 0;
	bool bShowRelationshipsTab = !bIsNew && (bHasRelationshipDefs || bHasIncomingRelationships);
	if (RelationshipsTabButton)
	{
		RelationshipsTabButton->SetVisibility(bShowRelationshipsTab ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	// If current tab is now hidden, switch to first visible tab
	bool bCurrentTabVisible = false;
	switch (CurrentTabIndex)
	{
	case 0: bCurrentTabVisible = PropertyCount > 0; break;
	case 1: bCurrentTabVisible = TelemetryCount > 0; break;
	case 2: bCurrentTabVisible = bShowRelationshipsTab; break;
	}

	if (!bCurrentTabVisible)
	{
		// Find first visible tab
		if (PropertyCount > 0)
		{
			SetActiveTab(0);
		}
		else if (TelemetryCount > 0)
		{
			SetActiveTab(1);
		}
		else if (bShowRelationshipsTab)
		{
			SetActiveTab(2);
		}
		// If no tabs are visible, we stay on whatever tab we were on (edge case)
	}
}

void UEditTwinCoreProgrammaticWidget::SetActiveTab(int32 TabIndex)
{
	if (TabIndex < 0 || TabIndex > 2)
	{
		return;
	}

	CurrentTabIndex = TabIndex;

	// Switch the widget switcher to the selected tab
	if (TabSwitcher)
	{
		TabSwitcher->SetActiveWidgetIndex(TabIndex);
	}

	// Update tab button styles
	UpdateTabStyles();

	// Load data for the selected tab if we have a twin ID
	if (!CurrentTwinId.IsEmpty())
	{
		switch (TabIndex)
		{
		case 1: // Telemetry
			LoadTwinTelemetries(CurrentTwinId);
			break;
		case 2: // Relationships
			LoadTwinRelationships(CurrentTwinId, CurrentModelId);
			break;
		}
	}
}

// ====== Property, Telemetry, and Relationship Loading ======

void UEditTwinCoreProgrammaticWidget::PopulatePropertiesFromSTDB(const FString& InTwinId, const FString& InModelId)
{
	if (!Property_List)
	{
		Handlers::LogHandler::AddMessageToLog(
			TEXT("[UMG] PopulatePropertiesFromSTDB: Property list widget not initialized"),
			ELogMessageType::Error
		);
		return;
	}

	// Get effective connection name if not set
	FString EffectiveConnectionName = ConnectionName;
	if (EffectiveConnectionName.IsEmpty())
	{
		USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
		if (ConnectionManager)
		{
			TArray<FString> ActiveConnections = ConnectionManager->GetActiveConnectionIds();
			if (ActiveConnections.Num() > 0)
			{
				EffectiveConnectionName = ActiveConnections[0];
			}
		}
		if (EffectiveConnectionName.IsEmpty())
		{
			if (UTurboTwinProjectSettings* Settings = UTurboTwinProjectSettings::Get())
			{
				EffectiveConnectionName = Settings->DefaultProjectName;
			}
		}
	}

	Handlers::LogHandler::AddMessageToLog(
		FString::Printf(TEXT("[UMG] PopulatePropertiesFromSTDB: Loading properties for TwinId=%s, ModelId=%s, ConnectionName=%s"),
			*InTwinId, *InModelId, *EffectiveConnectionName),
		ELogMessageType::Default
	);

	// First, get property DEFINITIONS from the model to determine which tables need subscription
	// This is necessary because inherited property values may not be in cache yet
	TArray<FTTcDtdlPropertyType> AllPropertyDefs = UDtdlHelperFunctionLibrary::GetAllPropertiesForModel(InModelId, true, EffectiveConnectionName);

	// Build required tables list from property DEFINITIONS (schema types), not values
	TSet<FString> RequiredTablesSet;
	for (const FTTcDtdlPropertyType& PropDef : AllPropertyDefs)
	{
		if (PropDef.Schema.IsPrimitive())
		{
			switch (PropDef.Schema.GetAsPrimitive())
			{
			case ETTcPrimitiveSchemaTypeType::Boolean:
				RequiredTablesSet.Add(TEXT("primitive_property_bool"));
				break;
			case ETTcPrimitiveSchemaTypeType::Integer:
				RequiredTablesSet.Add(TEXT("primitive_property_integer"));
				break;
			case ETTcPrimitiveSchemaTypeType::Float:
				RequiredTablesSet.Add(TEXT("primitive_property_float"));
				break;
			case ETTcPrimitiveSchemaTypeType::Double:
				RequiredTablesSet.Add(TEXT("primitive_property_double"));
				break;
			case ETTcPrimitiveSchemaTypeType::String:
				RequiredTablesSet.Add(TEXT("primitive_property_string"));
				break;
			case ETTcPrimitiveSchemaTypeType::Bytes:
				RequiredTablesSet.Add(TEXT("primitive_property_bytes"));
				break;
			case ETTcPrimitiveSchemaTypeType::Short:
				RequiredTablesSet.Add(TEXT("primitive_property_short"));
				break;
			case ETTcPrimitiveSchemaTypeType::Long:
				RequiredTablesSet.Add(TEXT("primitive_property_long"));
				break;
			case ETTcPrimitiveSchemaTypeType::Date:
				RequiredTablesSet.Add(TEXT("primitive_property_date"));
				break;
			case ETTcPrimitiveSchemaTypeType::DateTime:
				RequiredTablesSet.Add(TEXT("primitive_property_date_time"));
				break;
			case ETTcPrimitiveSchemaTypeType::Time:
				RequiredTablesSet.Add(TEXT("primitive_property_time"));
				break;
			case ETTcPrimitiveSchemaTypeType::Duration:
				RequiredTablesSet.Add(TEXT("primitive_property_duration"));
				break;
			case ETTcPrimitiveSchemaTypeType::Uuid:
				RequiredTablesSet.Add(TEXT("primitive_property_uuid"));
				break;
			case ETTcPrimitiveSchemaTypeType::Decimal:
				RequiredTablesSet.Add(TEXT("primitive_property_decimal"));
				break;
			case ETTcPrimitiveSchemaTypeType::Byte:
				RequiredTablesSet.Add(TEXT("primitive_property_byte"));
				break;
			case ETTcPrimitiveSchemaTypeType::UnsignedByte:
				RequiredTablesSet.Add(TEXT("primitive_property_unsigned_byte"));
				break;
			case ETTcPrimitiveSchemaTypeType::UnsignedShort:
				RequiredTablesSet.Add(TEXT("primitive_property_unsigned_short"));
				break;
			case ETTcPrimitiveSchemaTypeType::UnsignedInteger:
				RequiredTablesSet.Add(TEXT("primitive_property_unsigned_integer"));
				break;
			case ETTcPrimitiveSchemaTypeType::UnsignedLong:
				RequiredTablesSet.Add(TEXT("primitive_property_unsigned_long"));
				break;
			default:
				break;
			}
		}
	}

	// FIRST: Try to get property values from client cache (might already be subscribed)
	FSTDBTypeHolder Properties;
	USTDBFunctionLibrary::GetTwinPrimitiveProperties(
		InTwinId,
		InModelId,
		Properties,
		EffectiveConnectionName
	);

	// Count what we got from cache
	PropertyCount = Properties.BoolTypes.Num() + Properties.IntegerTypes.Num() +
		Properties.FloatTypes.Num() + Properties.DoubleTypes.Num() +
		Properties.StringTypes.Num() + Properties.ByteTypes.Num() +
		Properties.ShortTypes.Num() + Properties.LongTypes.Num() +
		Properties.DateTypes.Num() + Properties.DateTimeTypes.Num() +
		Properties.TimeTypes.Num() + Properties.DurationTypes.Num() +
		Properties.UuidTypes.Num() + Properties.DecimalTypes.Num();

	Handlers::LogHandler::AddMessageToLog(
		FString::Printf(TEXT("[UMG] PopulatePropertiesFromSTDB: Got %d properties from client cache"), PropertyCount),
		PropertyCount > 0 ? ELogMessageType::Success : ELogMessageType::Default
	);

	// THEN: Subscribe to property tables (for real-time updates and to get any missing data)
	TArray<FString> RequiredTables = RequiredTablesSet.Array();
	// Always include twin_property table - needed to map property Name to PropertyId
	RequiredTables.AddUnique(TEXT("twin_property"));
	if (RequiredTables.Num() > 0)
	{
		USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
		if (SubManager)
		{
			SubManager->SubscribeToTablesForTwin(RequiredTables, InTwinId);
			Handlers::LogHandler::AddMessageToLog(
				FString::Printf(TEXT("[UMG] PopulatePropertiesFromSTDB: Subscribed to %d property table(s) for twin '%s'"),
					RequiredTables.Num(), *InTwinId),
				ELogMessageType::Default
			);

			// Cache values for callback-based refresh when subscription completes
			CachedTwinIdForRefresh = InTwinId;
			CachedModelIdForRefresh = InModelId;
			CachedConnectionNameForRefresh = EffectiveConnectionName;

			// Subscribe to the callback if not already subscribed
			if (!bSubscribedToTableSubscription)
			{
				SubManager->OnTableSubscriptionApplied.AddDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleTableSubscriptionApplied);
				bSubscribedToTableSubscription = true;
			}
		}
	}

	// Set up property list for direct Spacetime updates on Enter
	Property_List->SetTwinId(InTwinId);
	Property_List->SetConnectionName(EffectiveConnectionName);
	Property_List->SetIsNewTwin(bIsNew);  // Skip Spacetime commits for new twins (they don't exist yet)

	// Populate the property list
	Property_List->PopulatePropertiesInUi(Properties, false);

	// Update tab visibility based on content
	UpdateTabVisibility();
}

void UEditTwinCoreProgrammaticWidget::HandleTableSubscriptionApplied(const FString& SubscribedTwinId)
{
	UE_LOG(LogTemp, Warning, TEXT("[UMG] HandleTableSubscriptionApplied CALLED: SubscribedTwinId='%s', CachedTwinId='%s'"),
		*SubscribedTwinId, *CachedTwinIdForRefresh);

	// Only process if this is for our twin
	if (SubscribedTwinId != CachedTwinIdForRefresh)
	{
		UE_LOG(LogTemp, Warning, TEXT("[UMG] HandleTableSubscriptionApplied: TwinId mismatch, skipping"));
		return;
	}

	if (CachedTwinIdForRefresh.IsEmpty() || CachedModelIdForRefresh.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[UMG] HandleTableSubscriptionApplied: Cached values empty, skipping"));
		return;
	}

	Handlers::LogHandler::AddMessageToLog(
		FString::Printf(TEXT("[UMG] HandleTableSubscriptionApplied: Re-fetching properties for twin '%s' after subscription completed"),
			*CachedTwinIdForRefresh),
		ELogMessageType::Default
	);

	// Re-fetch properties from Spacetime (now subscription should be applied)
	FSTDBTypeHolder Properties;
	USTDBFunctionLibrary::GetTwinPrimitiveProperties(
		CachedTwinIdForRefresh,
		CachedModelIdForRefresh,
		Properties,
		CachedConnectionNameForRefresh
	);

	// Log what we got
	int32 NewPropertyCount = Properties.BoolTypes.Num() + Properties.IntegerTypes.Num() +
		Properties.FloatTypes.Num() + Properties.DoubleTypes.Num() +
		Properties.StringTypes.Num() + Properties.ByteTypes.Num() +
		Properties.ShortTypes.Num() + Properties.LongTypes.Num() +
		Properties.DateTypes.Num() + Properties.DateTimeTypes.Num() +
		Properties.TimeTypes.Num() + Properties.DurationTypes.Num() +
		Properties.UuidTypes.Num() + Properties.DecimalTypes.Num();

	Handlers::LogHandler::AddMessageToLog(
		FString::Printf(TEXT("[UMG] HandleTableSubscriptionApplied: Got %d total properties"),
			NewPropertyCount),
		ELogMessageType::Success
	);

	// Always refresh UI on subscription completion - values may have changed even if count is the same
	if (Property_List)
	{
		PropertyCount = NewPropertyCount;
		Property_List->PopulatePropertiesInUi(Properties, false);
		UpdateTabVisibility();
	}
}

void UEditTwinCoreProgrammaticWidget::LoadTwinTelemetries(const FString& InTwinId)
{
	if (!Telemetry_List)
	{
		Handlers::LogHandler::AddMessageToLog(
			TEXT("[UMG] LoadTwinTelemetries: Telemetry list widget not initialized"),
			ELogMessageType::Error
		);
		return;
	}

	CurrentTwinId = InTwinId;

	// Get effective connection name if not set
	FString EffectiveConnectionName = ConnectionName;
	if (EffectiveConnectionName.IsEmpty())
	{
		USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
		if (ConnectionManager)
		{
			TArray<FString> ActiveConnections = ConnectionManager->GetActiveConnectionIds();
			if (ActiveConnections.Num() > 0)
			{
				EffectiveConnectionName = ActiveConnections[0];
			}
		}
		if (EffectiveConnectionName.IsEmpty())
		{
			if (UTurboTwinProjectSettings* Settings = UTurboTwinProjectSettings::Get())
			{
				EffectiveConnectionName = Settings->DefaultProjectName;
			}
		}
	}

	Handlers::LogHandler::AddMessageToLog(
		FString::Printf(TEXT("[UMG] LoadTwinTelemetries: Loading telemetries for TwinId=%s, ConnectionName=%s"),
			*InTwinId, *EffectiveConnectionName),
		ELogMessageType::Default
	);

	// Get telemetries from Spacetime
	FSTDBTypeHolder Telemetries;
	UTelemetryHelperFunctionLibrary::GetAllTelemetriesForTwinTyped(
		InTwinId,
		Telemetries,
		EffectiveConnectionName
	);

	// Log what we got and track count for tab visibility
	TelemetryCount = Telemetries.BoolTypes.Num() + Telemetries.IntegerTypes.Num() +
		Telemetries.FloatTypes.Num() + Telemetries.DoubleTypes.Num() +
		Telemetries.StringTypes.Num() + Telemetries.LongTypes.Num() +
		Telemetries.DecimalTypes.Num();

	Handlers::LogHandler::AddMessageToLog(
		FString::Printf(TEXT("[UMG] LoadTwinTelemetries: Got %d total telemetries from Spacetime"), TelemetryCount),
		TelemetryCount > 0 ? ELogMessageType::Success : ELogMessageType::Default
	);

	// Populate the telemetry list (read-only = true to indicate telemetry display)
	Telemetry_List->PopulatePropertiesInUi(Telemetries, true);

	// Update tab visibility based on content
	UpdateTabVisibility();
}

void UEditTwinCoreProgrammaticWidget::LoadTwinRelationships(const FString& InTwinId, const FString& InModelId)
{
	if (!RelationshipBoxWidget)
	{
		Handlers::LogHandler::AddMessageToLog(
			TEXT("[UMG] LoadTwinRelationships: Relationship widget not initialized"),
			ELogMessageType::Error
		);
		return;
	}

	// Get effective connection name if not set
	FString EffectiveConnectionName = ConnectionName;
	if (EffectiveConnectionName.IsEmpty())
	{
		USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
		if (ConnectionManager)
		{
			TArray<FString> ActiveConnections = ConnectionManager->GetActiveConnectionIds();
			if (ActiveConnections.Num() > 0)
			{
				EffectiveConnectionName = ActiveConnections[0];
			}
		}
		if (EffectiveConnectionName.IsEmpty())
		{
			if (UTurboTwinProjectSettings* Settings = UTurboTwinProjectSettings::Get())
			{
				EffectiveConnectionName = Settings->DefaultProjectName;
			}
		}
	}

	Handlers::LogHandler::AddMessageToLog(
		FString::Printf(TEXT("[UMG] LoadTwinRelationships: Loading relationships for TwinId=%s, ModelId=%s, ConnectionName=%s"),
			*InTwinId, *InModelId, *EffectiveConnectionName),
		ELogMessageType::Default
	);

	// Fetch relationships from Spacetime using the relationship widget's built-in fetch
	// Pass ModelId for new twins that don't exist in Spacetime yet (so dropdown gets populated)
	TArray<FTTcTwinRelationshipInstanceType> FetchedRelationships = RelationshipBoxWidget->FetchRelationships(EffectiveConnectionName, InTwinId, InModelId);

	// Track count for tab visibility
	RelationshipCount = FetchedRelationships.Num();

	// Track available relationship definitions from model (determines if we can create new relationships)
	AvailableRelationshipDefsCount = RelationshipBoxWidget->GetAvailableRelationshipDefsCount();

	Handlers::LogHandler::AddMessageToLog(
		FString::Printf(TEXT("[UMG] LoadTwinRelationships: Got %d relationships, %d available defs"),
			RelationshipCount, AvailableRelationshipDefsCount),
		(RelationshipCount > 0 || AvailableRelationshipDefsCount > 0) ? ELogMessageType::Success : ELogMessageType::Default
	);

	// Populate the relationship list
	RelationshipBoxWidget->PopulateRelationships(FetchedRelationships);

	// Hide outgoing relationships section if model has no relationship definitions
	// (can't create outgoing relationships, but can still receive incoming ones)
	RelationshipBoxWidget->SetOutgoingAreaVisible(AvailableRelationshipDefsCount > 0);

	// Hide incoming relationships section if twin has no incoming relationships
	RelationshipBoxWidget->SetIncomingAreaVisible(RelationshipBoxWidget->GetIncomingRelationshipCount() > 0);

	// Update tab visibility based on content
	UpdateTabVisibility();
}

void UEditTwinCoreProgrammaticWidget::SetTrackedTwinActor(ATwinActor* InTwinActor)
{
	// Unsubscribe from previous actor's updates
	UnsubscribeFromTelemetryUpdates();
	UnsubscribeFromPropertyUpdates();
	UnsubscribeFromTransformUpdates();

	TrackedTwinActor = InTwinActor;
	if (InTwinActor)
	{
		Handlers::LogHandler::AddMessageToLog(
			FString::Printf(TEXT("[UMG] Now tracking TwinActor %s"), *InTwinActor->GetTwinId()),
			ELogMessageType::Default
		);

		// Register the actor with the subscription manager so it receives telemetry/property events
		USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
		if (SubManager)
		{
			SubManager->RegisterTwinActor(InTwinActor);
			Handlers::LogHandler::AddMessageToLog(
				FString::Printf(TEXT("[UMG] Registered TwinActor %s for telemetry/property events"), *InTwinActor->GetTwinId()),
				ELogMessageType::Default
			);
		}

		// Subscribe to telemetry, property, and transform updates
		SubscribeToTelemetryUpdates();
		SubscribeToPropertyUpdates();
		SubscribeToTransformUpdates();
	}
}

void UEditTwinCoreProgrammaticWidget::ClearTrackedTwinActor()
{
	UnsubscribeFromTelemetryUpdates();
	UnsubscribeFromPropertyUpdates();
	UnsubscribeFromTransformUpdates();
	TrackedTwinActor.Reset();
}

void UEditTwinCoreProgrammaticWidget::SubscribeToTelemetryUpdates()
{
	if (!TrackedTwinActor.IsValid())
	{
		return;
	}

	ATwinActor* TwinActor = TrackedTwinActor.Get();
	if (TwinActor)
	{
		TelemetryUpdateHandle = TwinActor->OnTelemetryUpdated.AddUObject(
			this, &UEditTwinCoreProgrammaticWidget::HandleTelemetryUpdate);

		Handlers::LogHandler::AddMessageToLog(
			FString::Printf(TEXT("[UMG] Subscribed to telemetry updates for TwinActor %s"), *TwinActor->GetTwinId()),
			ELogMessageType::Default
		);
	}
}

void UEditTwinCoreProgrammaticWidget::UnsubscribeFromTelemetryUpdates()
{
	if (TelemetryUpdateHandle.IsValid() && TrackedTwinActor.IsValid())
	{
		ATwinActor* TwinActor = TrackedTwinActor.Get();
		if (TwinActor)
		{
			TwinActor->OnTelemetryUpdated.Remove(TelemetryUpdateHandle);
		}
	}
	TelemetryUpdateHandle.Reset();
}

void UEditTwinCoreProgrammaticWidget::HandleTelemetryUpdate(const FString& TelemetryName, double Value, const FSpacetimeDBTimestamp& EventTime)
{
	Handlers::LogHandler::AddMessageToLog(
		FString::Printf(TEXT("[UMG] Telemetry update received: %s = %f"), *TelemetryName, Value),
		ELogMessageType::Default
	);

	// Refresh the telemetry list if the telemetry tab is active
	if (CurrentTabIndex == 1 && !CurrentTwinId.IsEmpty())
	{
		LoadTwinTelemetries(CurrentTwinId);
	}
}

// ====== Property Subscription ======

void UEditTwinCoreProgrammaticWidget::SubscribeToPropertyUpdates()
{
	if (!TrackedTwinActor.IsValid())
	{
		return;
	}

	ATwinActor* TwinActor = TrackedTwinActor.Get();
	if (TwinActor)
	{
		PropertyUpdateHandle = TwinActor->OnPropertyUpdated.AddUObject(
			this, &UEditTwinCoreProgrammaticWidget::HandlePropertyUpdate);

		Handlers::LogHandler::AddMessageToLog(
			FString::Printf(TEXT("[UMG] Subscribed to property updates for TwinActor %s"), *TwinActor->GetTwinId()),
			ELogMessageType::Default
		);
	}
}

void UEditTwinCoreProgrammaticWidget::UnsubscribeFromPropertyUpdates()
{
	if (PropertyUpdateHandle.IsValid() && TrackedTwinActor.IsValid())
	{
		ATwinActor* TwinActor = TrackedTwinActor.Get();
		if (TwinActor)
		{
			TwinActor->OnPropertyUpdated.Remove(PropertyUpdateHandle);
		}
	}
	PropertyUpdateHandle.Reset();
}

void UEditTwinCoreProgrammaticWidget::HandlePropertyUpdate(const FString& PropertyName, const FString& NewValue)
{
	Handlers::LogHandler::AddMessageToLog(
		FString::Printf(TEXT("[UMG] Property update received: %s = %s"), *PropertyName, *NewValue),
		ELogMessageType::Default
	);

	// Refresh the property list if the properties tab is active
	if (CurrentTabIndex == 0 && !CurrentTwinId.IsEmpty())
	{
		// Reload twin contents to refresh the property list
		LoadTwinContents(TwinRef, false, false);
	}
}

// ====== Transform Subscription (Dynamic Location) ======

void UEditTwinCoreProgrammaticWidget::SubscribeToTransformUpdates()
{
	if (!TrackedTwinActor.IsValid())
	{
		return;
	}

	ATwinActor* TwinActor = TrackedTwinActor.Get();
	if (TwinActor && TwinActor->GetLocationMode() == ETTcLocationModeType::Dynamic)
	{
		TransformUpdateHandle = TwinActor->OnTransformUpdated.AddUObject(
			this, &UEditTwinCoreProgrammaticWidget::HandleTransformUpdate);

		Handlers::LogHandler::AddMessageToLog(
			FString::Printf(TEXT("[UMG] Subscribed to transform updates for TwinActor %s (stream: %s)"),
				*TwinActor->GetTwinId(), *TwinActor->GetDynamicLocationStreamName()),
			ELogMessageType::Default
		);
	}
}

void UEditTwinCoreProgrammaticWidget::UnsubscribeFromTransformUpdates()
{
	if (TransformUpdateHandle.IsValid() && TrackedTwinActor.IsValid())
	{
		ATwinActor* TwinActor = TrackedTwinActor.Get();
		if (TwinActor)
		{
			TwinActor->OnTransformUpdated.Remove(TransformUpdateHandle);
		}
	}
	TransformUpdateHandle.Reset();
}

void UEditTwinCoreProgrammaticWidget::HandleTransformUpdate(double Latitude, double Longitude, double Elevation)
{
	Handlers::LogHandler::AddMessageToLog(
		FString::Printf(TEXT("[UMG] Transform update received: Lat=%f, Lon=%f, Elev=%f"), Latitude, Longitude, Elevation),
		ELogMessageType::Default
	);

	// Update the coordinate display fields (read-only in Dynamic mode)
	if (Coord_X_Edit)
	{
		Coord_X_Edit->SetText(FText::AsNumber(Longitude));
	}
	if (Coord_Y_Edit)
	{
		Coord_Y_Edit->SetText(FText::AsNumber(Latitude));
	}
	if (Coord_Z_Edit)
	{
		Coord_Z_Edit->SetText(FText::AsNumber(Elevation));
	}
}

void UEditTwinCoreProgrammaticWidget::SubscribeToMetadataUpdates()
{
	// Get connection name
	FString EffectiveConnectionName = ConnectionName;
	if (EffectiveConnectionName.IsEmpty())
	{
		USTDBConnectionManager* ConnectionManager = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
		if (ConnectionManager)
		{
			TArray<FString> ActiveConnections = ConnectionManager->GetActiveConnectionIds();
			if (ActiveConnections.Num() > 0)
			{
				EffectiveConnectionName = ActiveConnections[0];
			}
		}
	}

	if (EffectiveConnectionName.IsEmpty())
	{
		return;
	}

	// Get the Spacetime connection and subscribe to the pose table
	USTDBConnectionManager* ConnectionManager = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
	if (!ConnectionManager)
	{
		return;
	}

	UTTcDbConnection* CoreConn = ConnectionManager->GetCoreConnection(EffectiveConnectionName);
	// The core connection is replaced on reconnect, so rebind whenever it is not the one we bound to
	if (CoreConn && CoreConn != BoundConnection.Get() && CoreConn->Db && CoreConn->Db->TwinPosition)
	{
		UnsubscribeFromMetadataUpdates();

		// Insert matters as much as update: a twin placed for the first time gets
		// an INSERT, and the edit form is often open when that happens.
		CoreConn->Db->TwinPosition->OnInsert.AddDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleTwinPositionInsert);
		CoreConn->Db->TwinPosition->OnUpdate.AddDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleTwinPositionUpdate);
		BoundConnection = CoreConn;

		// Session ready fires after every reconnect, so a form left open on one twin rebinds there.
		if (UTurboTwinSubsystem* TTSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
		{
			TTSubsystem->OnSessionReady.AddUniqueDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleSessionReady);
		}

		Handlers::LogHandler::AddMessageToLog(
			FString::Printf(TEXT("[UMG] Subscribed to metadata updates for TwinId: %s"), *CurrentTwinId),
			ELogMessageType::Default
		);
	}
}

void UEditTwinCoreProgrammaticWidget::HandleSessionReady(const FString& InConnectionName)
{
	if (BoundConnection.IsValid() || !CurrentTwinId.IsEmpty())
	{
		SubscribeToMetadataUpdates();
	}
}

void UEditTwinCoreProgrammaticWidget::UnsubscribeFromMetadataUpdates()
{
	UTTcDbConnection* CoreConn = BoundConnection.Get();
	if (CoreConn && CoreConn->Db && CoreConn->Db->TwinPosition)
	{
		CoreConn->Db->TwinPosition->OnInsert.RemoveDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleTwinPositionInsert);
		CoreConn->Db->TwinPosition->OnUpdate.RemoveDynamic(this, &UEditTwinCoreProgrammaticWidget::HandleTwinPositionUpdate);
	}

	BoundConnection.Reset();
}

void UEditTwinCoreProgrammaticWidget::HandleTwinPositionInsert(const FTTcEventContext& Context, const FTTcTwinPositionType& NewRow)
{
	HandleTwinPositionUpdate(Context, NewRow, NewRow);
}

void UEditTwinCoreProgrammaticWidget::HandleTwinPositionUpdate(const FTTcEventContext& Context, const FTTcTwinPositionType& OldRow, const FTTcTwinPositionType& NewRow)
{
	// Only process updates for the twin we're currently editing
	if (NewRow.TwinId != CurrentTwinId)
	{
		return;
	}

	Handlers::LogHandler::AddMessageToLog(
		FString::Printf(TEXT("[UMG] twin_position update received for TwinId: %s"), *NewRow.TwinId),
		ELogMessageType::Default
	);

	// Update coordinate fields from the pose row (columns are non-optional)
	SetLongitude(NewRow.Longitude);
	SetLatitude(NewRow.Latitude);
	SetElevation(NewRow.Elevation);
}

void UEditTwinCoreProgrammaticWidget::SaveCoordinatesToSTDB()
{
	if (CurrentTwinId.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("EditTwinCoreProgrammaticWidget::SaveCoordinatesToSTDB - No TwinId set"));
		return;
	}

	// Get effective connection name
	FString EffectiveConnectionName = ConnectionName;
	if (EffectiveConnectionName.IsEmpty())
	{
		USTDBConnectionManager* ConnManager = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
		if (ConnManager)
		{
			TArray<FString> ActiveConnections = ConnManager->GetActiveConnectionIds();
			if (ActiveConnections.Num() > 0)
			{
				EffectiveConnectionName = ActiveConnections[0];
			}
		}
	}

	double Longitude = GetLongitude();
	double Latitude = GetLatitude();
	double Elevation = GetElevation();

	// Call Spacetime function to update location
	// Note: USTDBFunctionLibrary::UpdateTwinLocation expects (TwinId, Lat, Long, Alt, OptionalConnectionName)
	USTDBFunctionLibrary::UpdateTwinLocation(CurrentTwinId, Latitude, Longitude, Elevation, EffectiveConnectionName);

	UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Saved coordinates for TwinId %s: Lon=%f, Lat=%f, Elev=%f"),
		*CurrentTwinId, Longitude, Latitude, Elevation);
}

void UEditTwinCoreProgrammaticWidget::SetDefaultCoordinatesFromCamera()
{
	// Get the world to access player controller and geo-referencing
	UWorld* World = GEngine ? GEngine->GetCurrentPlayWorld() : nullptr;
	if (!World)
	{
		// Try editor world if no play world
		if (GEngine && GEngine->GetWorldContexts().Num() > 0)
		{
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				if (Context.World())
				{
					World = Context.World();
					break;
				}
			}
		}
	}

	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("EditTwinCoreProgrammaticWidget::SetDefaultCoordinatesFromCamera - No world available"));
		return;
	}

	// Get player controller to access camera position
	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC)
	{
		UE_LOG(LogTemp, Warning, TEXT("EditTwinCoreProgrammaticWidget::SetDefaultCoordinatesFromCamera - No player controller"));
		return;
	}

	// Get camera position
	FVector CameraLocation;
	FRotator CameraRotation;
	PC->GetPlayerViewPoint(CameraLocation, CameraRotation);

	// Spawn position: 600 units in front of camera
	const float SpawnDistance = 600.0f;
	FVector CameraForward = CameraRotation.Vector();
	FVector WorldLocation = CameraLocation + (CameraForward * SpawnDistance);

	// Convert to geographic coordinates if geo-referencing is available
	AGeoReferencingSystem* GeoRefSystem = AGeoReferencingSystem::GetGeoReferencingSystem(World);
	if (GeoRefSystem)
	{
		FGeographicCoordinates GeoCoords;
		GeoRefSystem->EngineToGeographic(WorldLocation, GeoCoords);
		SetLongitude(GeoCoords.Longitude);
		SetLatitude(GeoCoords.Latitude);
		SetElevation(GeoCoords.Altitude);

		UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Set default coordinates from camera: Lon=%f, Lat=%f, Elev=%f"),
			GeoCoords.Longitude, GeoCoords.Latitude, GeoCoords.Altitude);
	}
	else
	{
		// Fallback to world coordinates if geo-referencing not available
		SetLongitude(WorldLocation.X);
		SetLatitude(WorldLocation.Y);
		SetElevation(WorldLocation.Z);

		UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Set default coordinates (world): X=%f, Y=%f, Z=%f"),
			WorldLocation.X, WorldLocation.Y, WorldLocation.Z);
	}
}

// ====== ITurboTwinListener Interface Implementation ======

void UEditTwinCoreProgrammaticWidget::RegisterWithSTDBSubscriptionManager()
{
	if (USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>())
	{
		SubManager->RegisterWidget(this);
		UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Registered with STDBSubscriptionManager for TwinId='%s'"), *CurrentTwinId);
	}
}

void UEditTwinCoreProgrammaticWidget::UnregisterFromSTDBSubscriptionManager()
{
	if (USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>())
	{
		SubManager->UnregisterWidget(this);
		UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Unregistered from STDBSubscriptionManager"));
	}
}

void UEditTwinCoreProgrammaticWidget::OnStringPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, const FString& NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Received string property update for '%s' - %s = '%s'"), *InTwinId, *PropertyName.ToString(), *NewValue);
	// Property_List handles its own updates via its ITurboTwinListener implementation
}

void UEditTwinCoreProgrammaticWidget::OnDoublePropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, double NewValue)
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Received double property update for '%s' - %s = %f"), *InTwinId, *PropertyName.ToString(), NewValue);
	// Property_List handles its own updates via its ITurboTwinListener implementation
}

void UEditTwinCoreProgrammaticWidget::OnComplexPropertyArrayReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcArrayValueType& Value)
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Received array property update - %s for twin %s"), *PropertyName.ToString(), *InTwinId);
	// Property_List handles its own updates via its ITurboTwinListener implementation
}

void UEditTwinCoreProgrammaticWidget::OnComplexPropertyEnumReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcEnumValueType& Value)
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Received enum property update - %s for twin %s"), *PropertyName.ToString(), *InTwinId);
	// Property_List handles its own updates via its ITurboTwinListener implementation
}

void UEditTwinCoreProgrammaticWidget::OnComplexPropertyMapReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcMapValueType& Value)
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Received map property update - %s for twin %s"), *PropertyName.ToString(), *InTwinId);
	// Property_List handles its own updates via its ITurboTwinListener implementation
}

void UEditTwinCoreProgrammaticWidget::OnComplexPropertyObjectReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcObjectValueType& Value)
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Received object property update - %s for twin %s"), *PropertyName.ToString(), *InTwinId);
	// Property_List handles its own updates via its ITurboTwinListener implementation
}

void UEditTwinCoreProgrammaticWidget::OnComplexPropertyGeospatialReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcGeospatialValueType& Value)
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Received geospatial property update - %s for twin %s"), *PropertyName.ToString(), *InTwinId);
	// Property_List handles its own updates via its ITurboTwinListener implementation
}

void UEditTwinCoreProgrammaticWidget::OnComplexPropertyScaledDecimalReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcScaledDecimalValueType& Value)
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Received scaled decimal property update - %s for twin %s"), *PropertyName.ToString(), *InTwinId);
	// Property_List handles its own updates via its ITurboTwinListener implementation
}

void UEditTwinCoreProgrammaticWidget::OnTwinDataUpdated_Implementation(const FTTcDigitalTwinType& InTwinData)
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Twin data updated - %s"), *InTwinData.TwinId);
}

void UEditTwinCoreProgrammaticWidget::OnTwinDataDeleted_Implementation(const FTTcDigitalTwinType& OldData)
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Twin data deleted - %s"), *OldData.TwinId);
}

void UEditTwinCoreProgrammaticWidget::OnModelInserted_Implementation(const FString& Dtmi, const FTTcDtdlInterfaceType& ModelData)
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Model inserted - %s"), *Dtmi);
}

void UEditTwinCoreProgrammaticWidget::OnModelUpdated_Implementation(const FString& Dtmi, const FTTcDtdlInterfaceType& OldData, const FTTcDtdlInterfaceType& NewData)
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Model updated - %s"), *Dtmi);
}

void UEditTwinCoreProgrammaticWidget::OnModelDeleted_Implementation(const FString& Dtmi, const FTTcDtdlInterfaceType& ModelData)
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Model deleted - %s"), *Dtmi);
}

void UEditTwinCoreProgrammaticWidget::OnModelAddedLegacy_Implementation(const FTTcDtdlInterfaceType& ModelData)
{
	// Legacy callback - forward to new implementation
}

void UEditTwinCoreProgrammaticWidget::OnModelUpdatedLegacy_Implementation(const FTTcDtdlInterfaceType& OldData, const FTTcDtdlInterfaceType& NewData)
{
	// Legacy callback - forward to new implementation
}

void UEditTwinCoreProgrammaticWidget::OnModelDeletedLegacy_Implementation(const FTTcDtdlInterfaceType& ModelData)
{
	// Legacy callback - forward to new implementation
}

void UEditTwinCoreProgrammaticWidget::OnTwinDragCancelled_Implementation(const FTTcDtdlInterfaceType& ModelData)
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Twin drag cancelled - %s"), *ModelData.Dtmi);
}

void UEditTwinCoreProgrammaticWidget::OnTwinPropertyInserted_Implementation(const FString& PropertyName, const FTTcSchemaValueType& SchemaType)
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Twin property inserted - %s"), *PropertyName);
}

void UEditTwinCoreProgrammaticWidget::OnTelemetryDoubleReceived_Implementation(const FString& TelemetryName, double Value, const FSpacetimeDBTimestamp& EventTime)
{
	UE_LOG(LogTemp, Log, TEXT("EditTwinCoreProgrammaticWidget: Telemetry received - %s = %f"), *TelemetryName, Value);

	// Refresh telemetry list if on telemetry tab
	if (Telemetry_List && CurrentTabIndex == 1)
	{
		LoadTwinTelemetries(CurrentTwinId);
	}
}

