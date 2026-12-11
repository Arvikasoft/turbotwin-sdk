// Copyright 2026 Arvikasoft.

#include "UI/Widgets/EditModelProgrammaticWidget.h"
#include "UI/Widgets/UnifiedContentEditWidget.h"
#include "UI/Widgets/JsonViewerWidget.h"
#include "UI/Widgets/ExtendsModelListWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"
#include "GenericUtilityFunctions.h"
#include "Handlers/LogHandler.h"
#include "STDBFunctionLibrary.h"
#include "STDBConnectionManager.h"
#include "TurboTwinSubsystem.h"
#include "Helpers/DtdlHelperFunctionLibrary.h"
#include "Helpers/HelperTypes.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/Types/TTcDtdlPropertyDataType.g.h"
#include "ModuleBindings/Types/TTcDtdlTelemetryDataType.g.h"
#include "ModuleBindings/Types/TTcDtdlRelationshipDataType.g.h"
#include "ModuleBindings/Types/TTcDtdlComponentDataType.g.h"
#include "ModuleBindings/Types/TTcSchemaValueType.g.h"
#include "ModuleBindings/Types/TTcStringMapType.g.h"
#include "ModuleBindings/Optionals/StdbCoreModuleBindingsOptionalString.g.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ButtonSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/NativeWidgetHost.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/ListView.h"
#include "Components/WidgetSwitcher.h"
#include "Components/WidgetSwitcherSlot.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/EditableTextBox.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Blueprint/WidgetTree.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STableViewBase.h"
#include "Widgets/Views/STableRow.h"

UEditModelProgrammaticWidget::UEditModelProgrammaticWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
}

TSharedRef<SWidget> UEditModelProgrammaticWidget::RebuildWidget()
{
    if (!bWidgetTreeBuilt)
    {
        BuildWidgetTree();
        bWidgetTreeBuilt = true;
    }
    return Super::RebuildWidget();
}

void UEditModelProgrammaticWidget::HandleUnifiedContentCancelClicked()
{
    if (WBP_EditContent)
    {
        WBP_EditContent->SetVisibility(ESlateVisibility::Collapsed);
    }

    // Safely reset all indices so the next "Add" operation doesn't overwrite an existing item
    EditingPropertyIndex = -1;
    EditingTelemetryIndex = -1;
    EditingRelationshipIndex = -1;
    EditingComponentIndex = -1;
}

void UEditModelProgrammaticWidget::BuildWidgetTree()
{
    // OuterBorder - rounded black border
    OuterBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("OuterBorder"));
    OuterBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    {
        FSlateBrush OuterBrush;
        OuterBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
        OuterBrush.TintColor = FSlateColor(FLinearColor::Black);
        OuterBrush.OutlineSettings.CornerRadii = FVector4(6.0f, 6.0f, 6.0f, 6.0f);
        OuterBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        OuterBorder->SetBrush(OuterBrush);
    }
    OuterBorder->SetPadding(FMargin(1.f));
    WidgetTree->RootWidget = OuterBorder;

    // InnerBorder - rounded panel-colored border with clipping
    InnerBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("InnerBorder"));
    InnerBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    InnerBorder->SetClipping(EWidgetClipping::ClipToBounds);
    {
        FSlateBrush InnerBrush;
        InnerBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
        InnerBrush.TintColor = FSlateColor(FAppStyle::Get().GetSlateColor("Colors.Panel"));
        InnerBrush.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
        InnerBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        InnerBorder->SetBrush(InnerBrush);
    }
    InnerBorder->SetPadding(FMargin(0.0f));
    OuterBorder->AddChild(InnerBorder);

    // Overlay_0 - inside InnerBorder for edit dialog overlays
    Overlay_0 = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_0"));
    Overlay_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    InnerBorder->AddChild(Overlay_0);

    // Create main content vertical box inside Overlay
    VerticalBox_68 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_68"));
    VerticalBox_68->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Overlay_0->AddChild(VerticalBox_68);
    if (UOverlaySlot* VBox68Slot = Cast<UOverlaySlot>(VerticalBox_68->Slot))
    {
        VBox68Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        VBox68Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
    }

    // Create SizeBox wrapper for minimum width constraint
    SizeBox_0 = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_0"));
    SizeBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    SizeBox_0->SetMinDesiredWidth(400.0f); // Ensure minimum width for the dialog
    VerticalBox_68->AddChild(SizeBox_0);
    if (UHorizontalBoxSlot* SizeBox0Slot = Cast<UHorizontalBoxSlot>(SizeBox_0->Slot))
    {
        SizeBox0Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        SizeBox0Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        SizeBox0Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
    }

    // Create left vertical box for parameters and contents
    VerticalBox_158 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_158"));
    VerticalBox_158->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    VerticalBox_158->SetClipping(EWidgetClipping::ClipToBounds);
    SizeBox_0->AddChild(VerticalBox_158);

    // ========================================
    // Parameters Section
    // ========================================
    ParametersLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ParametersLabel"));
    ParametersLabel->SetText(FText::FromString(bIsNew ? TEXT("Add Model") : TEXT("Edit Model")));
    ParametersLabel->SetFont(CustomSlateStyles::_LabelFont10());
    VerticalBox_158->AddChild(ParametersLabel);
    if (UVerticalBoxSlot* ParamsLabelSlot = Cast<UVerticalBoxSlot>(ParametersLabel->Slot))
    {
        ParamsLabelSlot->SetPadding(FMargin(4.f, 6.f, 4.f, 0.f));
        ParamsLabelSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
        ParamsLabelSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
    }

    ParametersBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ParametersBorder"));
    ParametersBorder->SetVisibility(ESlateVisibility::Visible);
    ParametersBorder->SetBrush(CustomSlateStyles::Rounded6Brush());
    ParametersBorder->SetBrushColor(FLinearColor(0.01f, 0.01f, 0.01f, 0.0f));
    ParametersBorder->SetPadding(FMargin(4.f));
    VerticalBox_158->AddChild(ParametersBorder);
    if (UVerticalBoxSlot* ParamsBorderSlot = Cast<UVerticalBoxSlot>(ParametersBorder->Slot))
    {
        ParamsBorderSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        ParamsBorderSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        ParamsBorderSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
        ParamsBorderSlot->SetPadding(FMargin(2.f));
    }

    // Parameters content
    ParametersBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ParametersBox"));
    ParametersBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    ParametersBorder->AddChild(ParametersBox);

    // Model ID row
    ModelIDLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ModelIDLabel"));
    ModelIDLabel->SetText(FText::FromString(TEXT("Model ID")));
    ModelIDLabel->SetFont(CustomSlateStyles::_LabelFont9());
    ParametersBox->AddChild(ModelIDLabel);
    if (UVerticalBoxSlot* ModelIDLabelSlot = Cast<UVerticalBoxSlot>(ModelIDLabel->Slot))
    {
        ModelIDLabelSlot->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 2.0f));
    }

    ID_Edit = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("ID_Edit"));
    ID_Edit->WidgetStyle = CustomSlateStyles::_TextBoxStyle();
    ID_Edit->WidgetStyle.TextStyle.Font = CustomSlateStyles::_LabelFont9();
    ParametersBox->AddChild(ID_Edit);
    if (UVerticalBoxSlot* IDEditSlot = Cast<UVerticalBoxSlot>(ID_Edit->Slot))
    {
        IDEditSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 5.0f));
    }

    // Extends row
    ExtendsLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ExtendsLabel"));
    ExtendsLabel->SetText(FText::FromString(TEXT("Extends")));
    ExtendsLabel->SetFont(CustomSlateStyles::_LabelFont9());
    ParametersBox->AddChild(ExtendsLabel);
    if (UVerticalBoxSlot* ExtendsLabelSlot = Cast<UVerticalBoxSlot>(ExtendsLabel->Slot))
    {
        ExtendsLabelSlot->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 2.0f));
    }

    HorizontalBox_2 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_2"));
    ParametersBox->AddChild(HorizontalBox_2);
    if (UVerticalBoxSlot* HBox2Slot = Cast<UVerticalBoxSlot>(HorizontalBox_2->Slot))
    {
        HBox2Slot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 5.0f));
    }

    Extends_Edit = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("Extends_Edit"));
    Extends_Edit->WidgetStyle = CustomSlateStyles::_TextBoxStyle();
    Extends_Edit->WidgetStyle.TextStyle.Font = CustomSlateStyles::_LabelFont9();
    Extends_Edit->SetIsReadOnly(true);
    HorizontalBox_2->AddChild(Extends_Edit);
    if (UHorizontalBoxSlot* ExtendsEditSlot = Cast<UHorizontalBoxSlot>(Extends_Edit->Slot))
    {
        ExtendsEditSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    }

    ExtendsSelect = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ExtendsSelect"));
    HorizontalBox_2->AddChild(ExtendsSelect);
    ExtendsSelect->SetStyle(FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"));
    ExtendsSelect->SetToolTipText(FText::FromString(TEXT("Select a model to extend")));
    if (UHorizontalBoxSlot* ExtSelSlot = Cast<UHorizontalBoxSlot>(ExtendsSelect->Slot))
    {
        ExtSelSlot->SetPadding(FMargin(2.0f, 0.0f, 0.0f, 0.0f));
    }

    Image_124 = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Image_124"));
    ExtendsSelect->AddChild(Image_124);
    {
        Image_124->SetBrush(TurboTwinIcons::Sized(TurboTwinIcons::Action::More(), FVector2D(12.f, 12.f)));
        if (UButtonSlot* ImageSlot = Cast<UButtonSlot>(Image_124->Slot))
        {
            ImageSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
            ImageSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
            ImageSlot->SetPadding(FMargin(5.f, 0.f));
        }
    }

// Edit Dialog Cancel Handlers



    ExtendsClear = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ExtendsClear"));
    HorizontalBox_2->AddChild(ExtendsClear);
    ExtendsClear->SetStyle(FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"));
    ExtendsClear->SetToolTipText(FText::FromString(TEXT("Clear extends selection")));
    if (UHorizontalBoxSlot* ExtClearSlot = Cast<UHorizontalBoxSlot>(ExtendsClear->Slot))
    {
        ExtClearSlot->SetPadding(FMargin(2.0f, 0.0f, 0.0f, 0.0f));
    }

    Image_ExtendsClear = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Image_ExtendsClear"));
    ExtendsClear->AddChild(Image_ExtendsClear);
    {
        Image_ExtendsClear->SetBrush(TurboTwinIcons::Sized(TurboTwinIcons::Action::Remove(), FVector2D(12.f, 12.f)));
        if (UButtonSlot* ImageSlot = Cast<UButtonSlot>(Image_ExtendsClear->Slot))
        {
            ImageSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
            ImageSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
            ImageSlot->SetPadding(FMargin(5.f, 0.f));
        }
    }

    DisplayNameLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DisplayNameLabel"));
    DisplayNameLabel->SetText(FText::FromString(TEXT("Display Name")));
    DisplayNameLabel->SetFont(CustomSlateStyles::_LabelFont9());
    ParametersBox->AddChild(DisplayNameLabel);
    if (UVerticalBoxSlot* DisplayNameLabelSlot = Cast<UVerticalBoxSlot>(DisplayNameLabel->Slot))
    {
        DisplayNameLabelSlot->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 2.0f));
    }

    DisplayName_Edit = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("DisplayName_Edit"));
    DisplayName_Edit->WidgetStyle = CustomSlateStyles::_TextBoxStyle();
    DisplayName_Edit->WidgetStyle.TextStyle.Font = CustomSlateStyles::_LabelFont9();
    ParametersBox->AddChild(DisplayName_Edit);

    // ========================================
    // Contents Local Section
    // ========================================

    HorizontalBox_1 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_1"));
    VerticalBox_158->AddChild(HorizontalBox_1);
    if (UVerticalBoxSlot* HBox1Slot = Cast<UVerticalBoxSlot>(HorizontalBox_1->Slot))
    {
        HBox1Slot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        HBox1Slot->SetPadding(FMargin(2.f, 0.f, 2.f, 0.f));
        HBox1Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        HBox1Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
    }

    ContentsLocalSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ContentsLocalSizeBox"));
    ContentsLocalSizeBox->SetMinDesiredHeight(120.0f);
    VerticalBox_158->AddChild(ContentsLocalSizeBox);
    if (UVerticalBoxSlot* SizeBoxSlot = Cast<UVerticalBoxSlot>(ContentsLocalSizeBox->Slot))
    {
        SizeBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        SizeBoxSlot->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 2.0f));
        SizeBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        SizeBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
    }

    ContentsLocalBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ContentsLocalBorder"));
    ContentsLocalBorder->SetVisibility(ESlateVisibility::Visible);
    ContentsLocalBorder->SetBrush(CustomSlateStyles::Rounded6Brush());
    ContentsLocalBorder->SetBrushColor(FLinearColor(0.01f, 0.01f, 0.01f, 0.0f));
    ContentsLocalBorder->SetPadding(FMargin(2.f));
    ContentsLocalSizeBox->AddChild(ContentsLocalBorder);
    if (USizeBoxSlot* ContentsSlot = Cast<USizeBoxSlot>(ContentsLocalBorder->Slot))
    {
        ContentsSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        ContentsSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
        ContentsSlot->SetPadding(FMargin(2.f, 0.f));
    }

    VerticalBox_72 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_72"));
    ContentsLocalBorder->AddChild(VerticalBox_72);

    ContentsLocalLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ContentsLocalLabel"));
    ContentsLocalLabel->SetText(FText::FromString(TEXT("Contents (Local)")));
    ContentsLocalLabel->SetFont(CustomSlateStyles::_LabelFont9());
    HorizontalBox_1->AddChild(ContentsLocalLabel);
    if (UHorizontalBoxSlot* LabelSlot = Cast<UHorizontalBoxSlot>(ContentsLocalLabel->Slot))
    {
        LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        LabelSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
        LabelSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
        LabelSlot->SetPadding(FMargin(4.f));
    }

    AddModelComboHost = WidgetTree->ConstructWidget<UNativeWidgetHost>(UNativeWidgetHost::StaticClass(), TEXT("AddModelComboHost"));
    HorizontalBox_1->AddChild(AddModelComboHost);
    if (UHorizontalBoxSlot* AddContentSlot = Cast<UHorizontalBoxSlot>(AddModelComboHost->Slot))
    {
        AddContentSlot->SetPadding(FMargin(5.f, 0.f));
    }

    TSharedPtr<SComboButton> ComboButton;
    AddModelComboHost->SetContent(
        SAssignNew(ComboButton, SComboButton)
        .ToolTipText(FText::FromString(TEXT("Add content")))
        .ComboButtonStyle(&FAppStyle::Get().GetWidgetStyle<FComboButtonStyle>("ComboButton"))
        .ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
        .OnGetMenuContent(FOnGetContent::CreateUObject(this, &UEditModelProgrammaticWidget::CreateAddMenuContent))
        .ButtonContent()
        [
            SNew(SHorizontalBox)
                + SHorizontalBox::Slot()
                .AutoWidth()
                .Padding(FMargin(4.f, 0.f, 4.f, 0.f))
                .VAlign(VAlign_Center)
                [
                    SNew(SImage)
                        .Image(TurboTwinIcons::Action::Create())
                        .DesiredSizeOverride(FVector2D(12.f, 12.f))
                ]
        ]
    );
    AddModelComboButton = ComboButton;

    HorizontalBox_55 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_55"));
    HorizontalBox_55->SetVisibility(ESlateVisibility::Collapsed);
    VerticalBox_72->AddChild(HorizontalBox_55);

    PropertiesTabButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("PropertiesTabButton"));
    PropertiesTabButton->SetVisibility(ESlateVisibility::Collapsed);
    HorizontalBox_55->AddChild(PropertiesTabButton);
    ConfigureTabButtonStyle(PropertiesTabButton, true);

    PropertiesTabLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("PropertiesTabLabel"));
    PropertiesTabLabel->SetText(FText::FromString(TEXT("Properties")));
    ConfigureTabLabelStyle(PropertiesTabLabel);
    PropertiesTabButton->AddChild(PropertiesTabLabel);

    RelationshipsTabButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("RelationshipsTabButton"));
    RelationshipsTabButton->SetVisibility(ESlateVisibility::Collapsed);
    HorizontalBox_55->AddChild(RelationshipsTabButton);
    ConfigureTabButtonStyle(RelationshipsTabButton, false);

    RelationshipsTabLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("RelationshipsTabLabel"));
    RelationshipsTabLabel->SetText(FText::FromString(TEXT("Relationships")));
    ConfigureTabLabelStyle(RelationshipsTabLabel);
    RelationshipsTabButton->AddChild(RelationshipsTabLabel);

    ComponentsTabButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ComponentsTabButton"));
    ComponentsTabButton->SetVisibility(ESlateVisibility::Collapsed);
    HorizontalBox_55->AddChild(ComponentsTabButton);
    ConfigureTabButtonStyle(ComponentsTabButton, false);

    ComponentsTabLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ComponentsTabLabel"));
    ComponentsTabLabel->SetText(FText::FromString(TEXT("Components")));
    ConfigureTabLabelStyle(ComponentsTabLabel);
    ComponentsTabButton->AddChild(ComponentsTabLabel);

    TelemetryTabButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("TelemetryTabButton"));
    TelemetryTabButton->SetVisibility(ESlateVisibility::Collapsed);
    HorizontalBox_55->AddChild(TelemetryTabButton);
    ConfigureTabButtonStyle(TelemetryTabButton, false);

    TelemetryTabLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TelemetryTabLabel"));
    TelemetryTabLabel->SetText(FText::FromString(TEXT("Telemetry")));
    ConfigureTabLabelStyle(TelemetryTabLabel);
    TelemetryTabButton->AddChild(TelemetryTabLabel);

    GeospatialTabButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("GeospatialTabButton"));
    GeospatialTabButton->SetVisibility(ESlateVisibility::Collapsed);
    HorizontalBox_55->AddChild(GeospatialTabButton);
    ConfigureTabButtonStyle(GeospatialTabButton, false);

    GeospatialTabLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("GeospatialTabLabel"));
    GeospatialTabLabel->SetText(FText::FromString(TEXT("Geospatial")));
    ConfigureTabLabelStyle(GeospatialTabLabel);
    GeospatialTabButton->AddChild(GeospatialTabLabel);

    Border_1 = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border_1"));
    Border_1->SetVisibility(ESlateVisibility::Visible);
    {
        FSlateBrush BorderBrush;
        BorderBrush.DrawAs = ESlateBrushDrawType::Border;
        BorderBrush.TintColor = FSlateColor(FLinearColor::White);
        BorderBrush.ImageSize = FVector2D(32.0f, 32.0f);
        BorderBrush.Margin = FMargin(1.0f, 1.0f, 1.0f, 1.0f);
        Border_1->SetBrush(BorderBrush);
    }
    Border_1->SetBrushColor(FLinearColor(0.059511f, 0.059511f, 0.059511f, 1.0f));
    Border_1->SetPadding(FMargin(1.0f, 1.0f, 1.0f, 1.0f));
    Border_1->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
    Border_1->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
    VerticalBox_72->AddChild(Border_1);
    if (UVerticalBoxSlot* Border1Slot = Cast<UVerticalBoxSlot>(Border_1->Slot))
    {
        Border1Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        Border1Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        Border1Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
    }

    WidgetSwitcher = WidgetTree->ConstructWidget<UWidgetSwitcher>(UWidgetSwitcher::StaticClass(), TEXT("WidgetSwitcher"));
    Border_1->AddChild(WidgetSwitcher);

    // ========================================
    // Dynamic Slate Lists Creation Helper
    // ========================================

    // CRITICAL FIX: The dummy scrollboxes MUST be added to the widget tree hierarchy 
    // so GetWidgetFromName() can find them when the test script searches for them.
    UVerticalBox* DummyContainer = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("DummyContainer"));
    DummyContainer->SetVisibility(ESlateVisibility::Collapsed); // Keep them hidden
    VerticalBox_68->AddChild(DummyContainer);

    auto ConfigureWidgetSwitcherSlot = [](UWidget* Widget) {
        if (UWidgetSwitcherSlot* SwitcherSlot = Cast<UWidgetSwitcherSlot>(Widget->Slot))
        {
            SwitcherSlot->SetPadding(FMargin(1.f));
            SwitcherSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
            SwitcherSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
        }
        };

    auto CreateSlateListView = [this](TArray<TSharedPtr<FModelContentItem>>* ItemsSource, TSharedPtr<SListView<TSharedPtr<FModelContentItem>>>& OutListView) -> UNativeWidgetHost*
        {
            OutListView = SNew(SListView<TSharedPtr<FModelContentItem>>)
                .ListItemsSource(ItemsSource)
                .OnGenerateRow_Lambda([this](TSharedPtr<FModelContentItem> Item, const TSharedRef<STableViewBase>& OwnerTable) {
                return this->GenerateContentListRow(Item, OwnerTable);
                    })
                .SelectionMode(ESelectionMode::None);

            UNativeWidgetHost* Host = WidgetTree->ConstructWidget<UNativeWidgetHost>(UNativeWidgetHost::StaticClass());
            Host->SetContent(OutListView.ToSharedRef());
            return Host;
        };

    // Properties
    PropertyList = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("PropertyList"));
    DummyContainer->AddChild(PropertyList); // Add to hierarchy so GetWidgetFromName finds it
    PropertyListRef = PropertyList;
    UNativeWidgetHost* PropertyHost = CreateSlateListView(&PropertyContentItems, PropertyListViewSlate);
    WidgetSwitcher->AddChild(PropertyHost);
    ConfigureWidgetSwitcherSlot(PropertyHost);

    // Relationships
    RelationshipList = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("RelationshipList"));
    DummyContainer->AddChild(RelationshipList);
    RelationshipListRef = RelationshipList;
    UNativeWidgetHost* RelationshipHost = CreateSlateListView(&RelationshipContentItems, RelationshipListViewSlate);
    WidgetSwitcher->AddChild(RelationshipHost);
    ConfigureWidgetSwitcherSlot(RelationshipHost);

    // Components
    ComponentList = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("ComponentList"));
    DummyContainer->AddChild(ComponentList);
    ComponentListRef = ComponentList;
    UNativeWidgetHost* ComponentHost = CreateSlateListView(&ComponentContentItems, ComponentListViewSlate);
    WidgetSwitcher->AddChild(ComponentHost);
    ConfigureWidgetSwitcherSlot(ComponentHost);

    // Telemetry
    TelemetryList = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("TelemetryList"));
    DummyContainer->AddChild(TelemetryList);
    TelemetryListRef = TelemetryList;
    UNativeWidgetHost* TelemetryHost = CreateSlateListView(&TelemetryContentItems, TelemetryListViewSlate);
    WidgetSwitcher->AddChild(TelemetryHost);
    ConfigureWidgetSwitcherSlot(TelemetryHost);

    // Geospatial
    GeospatialList = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("GeospatialList"));
    DummyContainer->AddChild(GeospatialList);
    GeospatialListRef = GeospatialList;
    UNativeWidgetHost* GeospatialHost = CreateSlateListView(&GeospatialContentItems, GeospatialListViewSlate);
    WidgetSwitcher->AddChild(GeospatialHost);
    ConfigureWidgetSwitcherSlot(GeospatialHost);

    WidgetSwitcher->SetActiveWidgetIndex(0);

    // ========================================
    // Contents Inherited Section
    // ========================================
    HorizontalBox_InheritedHeader = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_InheritedHeader"));
    VerticalBox_158->AddChild(HorizontalBox_InheritedHeader);
    if (UVerticalBoxSlot* HBoxInheritedHeaderSlot = Cast<UVerticalBoxSlot>(HorizontalBox_InheritedHeader->Slot))
    {
        HBoxInheritedHeaderSlot->SetPadding(FMargin(2.f, 0.f, 2.f, 0.f));
        HBoxInheritedHeaderSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        HBoxInheritedHeaderSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
    }

    ContentsInheritedLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ContentsInheritedLabel"));
    ContentsInheritedLabel->SetText(FText::FromString(TEXT("Contents (Inherited)")));
    ContentsInheritedLabel->SetFont(CustomSlateStyles::_LabelFont9());
    HorizontalBox_InheritedHeader->AddChild(ContentsInheritedLabel);
    if (UHorizontalBoxSlot* InheritedLabelSlot = Cast<UHorizontalBoxSlot>(ContentsInheritedLabel->Slot))
    {
        InheritedLabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        InheritedLabelSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
        InheritedLabelSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
        InheritedLabelSlot->SetPadding(FMargin(4.f));
    }

    ContentsInheritedSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ContentsInheritedSizeBox"));
    ContentsInheritedSizeBox->SetMinDesiredHeight(120.0f);
    VerticalBox_158->AddChild(ContentsInheritedSizeBox);
    if (UVerticalBoxSlot* SizeBoxSlot = Cast<UVerticalBoxSlot>(ContentsInheritedSizeBox->Slot))
    {
        SizeBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        SizeBoxSlot->SetPadding(FMargin(2.f, 0.f));
        SizeBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        SizeBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
    }

    ContentsInheritedBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ContentsInheritedBorder"));
    ContentsInheritedBorder->SetVisibility(ESlateVisibility::Visible);
    ContentsInheritedBorder->SetBrush(CustomSlateStyles::Rounded6Brush());
    ContentsInheritedBorder->SetBrushColor(FLinearColor(0.01f, 0.01f, 0.01f, 0.0f));
    ContentsInheritedBorder->SetPadding(FMargin(2.f));
    ContentsInheritedSizeBox->AddChild(ContentsInheritedBorder);
    if (USizeBoxSlot* ContentsSlot = Cast<USizeBoxSlot>(ContentsInheritedBorder->Slot))
    {
        ContentsSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        ContentsSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
        ContentsSlot->SetPadding(FMargin(2.f, 0.f));
    }

    VerticalBox_150 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_150"));
    ContentsInheritedBorder->AddChild(VerticalBox_150);
    if (UBorderSlot* VerticalBox150Slot = Cast<UBorderSlot>(ContentsInheritedBorder->Slot))
    {
        VerticalBox150Slot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        VerticalBox150Slot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
        VerticalBox150Slot->SetPadding(FMargin(2.f, 0.f));
    }

    HorizontalBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox"));
    HorizontalBox->SetVisibility(ESlateVisibility::Collapsed);
    VerticalBox_150->AddChild(HorizontalBox);

    PropertiesInheritedTabButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("PropertiesInheritedTabButton"));
    PropertiesInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    HorizontalBox->AddChild(PropertiesInheritedTabButton);
    ConfigureTabButtonStyle(PropertiesInheritedTabButton, true);

    PropertiesInTabLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("PropertiesInTabLabel"));
    PropertiesInTabLabel->SetText(FText::FromString(TEXT("Properties")));
    ConfigureTabLabelStyle(PropertiesInTabLabel);
    PropertiesInheritedTabButton->AddChild(PropertiesInTabLabel);

    RelationshipsInheritedTabButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("RelationshipsInheritedTabButton"));
    RelationshipsInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    HorizontalBox->AddChild(RelationshipsInheritedTabButton);
    ConfigureTabButtonStyle(RelationshipsInheritedTabButton, false);

    RelationshipsInTabLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("RelationshipsInTabLabel"));
    RelationshipsInTabLabel->SetText(FText::FromString(TEXT("Relationships")));
    ConfigureTabLabelStyle(RelationshipsInTabLabel);
    RelationshipsInheritedTabButton->AddChild(RelationshipsInTabLabel);

    ComponentsInheritedTabButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ComponentsInheritedTabButton"));
    ComponentsInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    HorizontalBox->AddChild(ComponentsInheritedTabButton);
    ConfigureTabButtonStyle(ComponentsInheritedTabButton, false);

    ComponentsInTabLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ComponentsInTabLabel"));
    ComponentsInTabLabel->SetText(FText::FromString(TEXT("Components")));
    ConfigureTabLabelStyle(ComponentsInTabLabel);
    ComponentsInheritedTabButton->AddChild(ComponentsInTabLabel);

    TelemetryInheritedTabButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("TelemetryInheritedTabButton"));
    TelemetryInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    HorizontalBox->AddChild(TelemetryInheritedTabButton);
    ConfigureTabButtonStyle(TelemetryInheritedTabButton, false);

    TelemetryInTabLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TelemetryInTabLabel"));
    TelemetryInTabLabel->SetText(FText::FromString(TEXT("Telemetry")));
    ConfigureTabLabelStyle(TelemetryInTabLabel);
    TelemetryInheritedTabButton->AddChild(TelemetryInTabLabel);

    GeospatialInheritedTabButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("GeospatialInheritedTabButton"));
    GeospatialInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    HorizontalBox->AddChild(GeospatialInheritedTabButton);
    ConfigureTabButtonStyle(GeospatialInheritedTabButton, false);

    GeospatialInTabLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("GeospatialInTabLabel"));
    GeospatialInTabLabel->SetText(FText::FromString(TEXT("Geospatial")));
    ConfigureTabLabelStyle(GeospatialInTabLabel);
    GeospatialInheritedTabButton->AddChild(GeospatialInTabLabel);

    Border = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border"));
    Border->SetVisibility(ESlateVisibility::Visible);
    {
        FSlateBrush BorderBrush;
        BorderBrush.DrawAs = ESlateBrushDrawType::Border;
        BorderBrush.TintColor = FSlateColor(FLinearColor::White);
        BorderBrush.ImageSize = FVector2D(32.0f, 32.0f);
        BorderBrush.Margin = FMargin(1.0f, 1.0f, 1.0f, 1.0f);
        Border->SetBrush(BorderBrush);
    }
    Border->SetBrushColor(FLinearColor(0.059511f, 0.059511f, 0.059511f, 1.0f));
    Border->SetPadding(FMargin(1.0f, 1.0f, 1.0f, 1.0f));
    Border->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
    Border->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
    VerticalBox_150->AddChild(Border);
    if (UVerticalBoxSlot* BorderSlot = Cast<UVerticalBoxSlot>(Border->Slot))
    {
        BorderSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        BorderSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        BorderSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
    }

    WidgetSwitcherInherited = WidgetTree->ConstructWidget<UWidgetSwitcher>(UWidgetSwitcher::StaticClass(), TEXT("WidgetSwitcherInherited"));
    Border->AddChild(WidgetSwitcherInherited);

    // Inherited Properties
    PropertyListInherited = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("PropertyListInherited"));
    DummyContainer->AddChild(PropertyListInherited);
    PropertyListInheritedRef = PropertyListInherited;
    UNativeWidgetHost* InheritedPropHost = CreateSlateListView(&InheritedPropertyContentItems, InheritedPropertyListViewSlate);
    WidgetSwitcherInherited->AddChild(InheritedPropHost);
    ConfigureWidgetSwitcherSlot(InheritedPropHost);

    // Inherited Relationships
    RelationshipListInherited = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("RelationshipListInherited"));
    DummyContainer->AddChild(RelationshipListInherited);
    RelationshipListInheritedRef = RelationshipListInherited;
    UNativeWidgetHost* InheritedRelHost = CreateSlateListView(&InheritedRelationshipContentItems, InheritedRelationshipListViewSlate);
    WidgetSwitcherInherited->AddChild(InheritedRelHost);
    ConfigureWidgetSwitcherSlot(InheritedRelHost);

    // Inherited Components
    ComponentListInherited = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("ComponentListInherited"));
    DummyContainer->AddChild(ComponentListInherited);
    ComponentListInheritedRef = ComponentListInherited;
    UNativeWidgetHost* InheritedCompHost = CreateSlateListView(&InheritedComponentContentItems, InheritedComponentListViewSlate);
    WidgetSwitcherInherited->AddChild(InheritedCompHost);
    ConfigureWidgetSwitcherSlot(InheritedCompHost);

    // Inherited Telemetry
    TelemetryListInherited = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("TelemetryListInherited"));
    DummyContainer->AddChild(TelemetryListInherited);
    TelemetryListInheritedRef = TelemetryListInherited;
    UNativeWidgetHost* InheritedTelHost = CreateSlateListView(&InheritedTelemetryContentItems, InheritedTelemetryListViewSlate);
    WidgetSwitcherInherited->AddChild(InheritedTelHost);
    ConfigureWidgetSwitcherSlot(InheritedTelHost);

    // Inherited Geospatial
    GeospatialListInherited = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("GeospatialListInherited"));
    DummyContainer->AddChild(GeospatialListInherited);
    GeospatialListInheritedRef = GeospatialListInherited;
    UNativeWidgetHost* InheritedGeoHost = CreateSlateListView(&InheritedGeospatialContentItems, InheritedGeospatialListViewSlate);
    WidgetSwitcherInherited->AddChild(InheritedGeoHost);
    ConfigureWidgetSwitcherSlot(InheritedGeoHost);

    WidgetSwitcherInherited->SetActiveWidgetIndex(0);

    // ========================================
    // Bottom Buttons (inside VerticalBox_158 per JSON)
    // ========================================
    HorizontalBox_59 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_59"));
    VerticalBox_158->AddChild(HorizontalBox_59);
    if (UVerticalBoxSlot* ButtonsSlot = Cast<UVerticalBoxSlot>(HorizontalBox_59->Slot))
    {
        ButtonsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        ButtonsSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Right);
        ButtonsSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
        ButtonsSlot->SetPadding(FMargin(2.f, 2.f, 5.f, 5.f));
    }

    SaveModelButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("SaveModelButton"));
    HorizontalBox_59->AddChild(SaveModelButton);
    SaveModelButton->SetStyle(FAppStyle::Get().GetWidgetStyle<FButtonStyle>("PrimaryButton"));
    if (UHorizontalBoxSlot* SaveBtnSlot = Cast<UHorizontalBoxSlot>(SaveModelButton->Slot))
    {
        SaveBtnSlot->SetPadding(FMargin(0.0f, 0.0f, 2.0f, 0.0f));
    }

    SaveLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("SaveLabel"));
    SaveLabel->SetText(FText::FromString(TEXT("Save")));
    SaveLabel->SetFont(CustomSlateStyles::_LabelFont9());
    SaveModelButton->AddChild(SaveLabel);

    if (UButtonSlot* SaveBtnSlot = Cast<UButtonSlot>(SaveModelButton->Slot))
    {
        SaveBtnSlot->SetPadding(FMargin(8.f, 6.f));
    }

    CancelButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("CancelButton"));
    HorizontalBox_59->AddChild(CancelButton);
    CancelButton->SetStyle(FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SecondaryButton"));

    CancelLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("CancelLabel"));
    CancelLabel->SetText(FText::FromString(TEXT("Cancel")));
    CancelLabel->SetFont(CustomSlateStyles::_LabelFont9());
    CancelButton->AddChild(CancelLabel);
    if (UButtonSlot* CancelBtnSlot = Cast<UButtonSlot>(CancelButton->Slot))
    {
        CancelBtnSlot->SetPadding(FMargin(8.f, 6.f));
    }

    // ========================================
    // Unified Content Edit Dialog (overlay child)
    // ========================================
    WBP_EditContent = CreateWidget<UUnifiedContentEditWidget>(this, UUnifiedContentEditWidget::StaticClass());
    WBP_EditContent->SetVisibility(ESlateVisibility::Collapsed);
    Overlay_0->AddChild(WBP_EditContent);
    if (UOverlaySlot* EditContentSlot = Cast<UOverlaySlot>(WBP_EditContent->Slot))
    {
        EditContentSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        EditContentSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
    }
}

void UEditModelProgrammaticWidget::NativeConstruct()
{
    if (!bWidgetTreeBuilt)
    {
        BuildWidgetTree();
        bWidgetTreeBuilt = true;
    }

    Super::NativeConstruct();

    IdTextBox = ID_Edit;
    ExtendsEditableTextBox = Extends_Edit;
    DisplayNameTextBox = DisplayName_Edit;
    PropertyListRef = PropertyList;
    RelationshipListRef = RelationshipList;
    ComponentListRef = ComponentList;
    TelemetryListRef = TelemetryList;
    GeospatialListRef = GeospatialList;
    PropertyListInheritedRef = PropertyListInherited;
    RelationshipListInheritedRef = RelationshipListInherited;
    ComponentListInheritedRef = ComponentListInherited;
    TelemetryListInheritedRef = TelemetryListInherited;
    GeospatialListInheritedRef = GeospatialListInherited;

    if (SaveModelButton) SaveModelButton->OnClicked.AddDynamic(this, &UEditModelProgrammaticWidget::HandleSaveButtonClicked);
    if (CancelButton) CancelButton->OnClicked.AddDynamic(this, &UEditModelProgrammaticWidget::HandleCancelButtonClicked);
    if (ExtendsSelect) ExtendsSelect->OnClicked.AddDynamic(this, &UEditModelProgrammaticWidget::HandleExtendsSelectClicked);
    if (ExtendsClear) ExtendsClear->OnClicked.AddDynamic(this, &UEditModelProgrammaticWidget::HandleExtendsClearClicked);

    if (PropertiesTabButton) PropertiesTabButton->OnClicked.AddDynamic(this, &UEditModelProgrammaticWidget::HandlePropertiesTabClicked);
    if (RelationshipsTabButton) RelationshipsTabButton->OnClicked.AddDynamic(this, &UEditModelProgrammaticWidget::HandleRelationshipsTabClicked);
    if (ComponentsTabButton) ComponentsTabButton->OnClicked.AddDynamic(this, &UEditModelProgrammaticWidget::HandleComponentsTabClicked);
    if (TelemetryTabButton) TelemetryTabButton->OnClicked.AddDynamic(this, &UEditModelProgrammaticWidget::HandleTelemetryTabClicked);
    if (GeospatialTabButton) GeospatialTabButton->OnClicked.AddDynamic(this, &UEditModelProgrammaticWidget::HandleGeospatialTabClicked);

    if (PropertiesInheritedTabButton) PropertiesInheritedTabButton->OnClicked.AddDynamic(this, &UEditModelProgrammaticWidget::HandlePropertiesInheritedTabClicked);
    if (RelationshipsInheritedTabButton) RelationshipsInheritedTabButton->OnClicked.AddDynamic(this, &UEditModelProgrammaticWidget::HandleRelationshipsInheritedTabClicked);
    if (ComponentsInheritedTabButton) ComponentsInheritedTabButton->OnClicked.AddDynamic(this, &UEditModelProgrammaticWidget::HandleComponentsInheritedTabClicked);
    if (TelemetryInheritedTabButton) TelemetryInheritedTabButton->OnClicked.AddDynamic(this, &UEditModelProgrammaticWidget::HandleTelemetryInheritedTabClicked);
    if (GeospatialInheritedTabButton) GeospatialInheritedTabButton->OnClicked.AddDynamic(this, &UEditModelProgrammaticWidget::HandleGeospatialInheritedTabClicked);

    JsonContentUpdateRequested.AddDynamic(this, &UEditModelProgrammaticWidget::HandleJsonContentUpdateRequest);

    if (WBP_EditContent)
    {
        // Wire up all unified widget delegates to their respective handlers
        WBP_EditContent->PropertyApplyButtonClickedSignal.AddDynamic(this, &UEditModelProgrammaticWidget::HandleEditPropertyApplyClicked);
        WBP_EditContent->TelemetryApplyButtonClickedSignal.AddDynamic(this, &UEditModelProgrammaticWidget::HandleEditTelemetryApplyClicked);
        WBP_EditContent->RelationshipApplyButtonClickedSignal.AddDynamic(this, &UEditModelProgrammaticWidget::HandleEditRelationshipApplyClicked);
        WBP_EditContent->ComponentApplyButtonClickedSignal.AddDynamic(this, &UEditModelProgrammaticWidget::HandleEditComponentApplyClicked);
        WBP_EditContent->CancelButtonClickedSignal.AddDynamic(this, &UEditModelProgrammaticWidget::HandleUnifiedContentCancelClicked);
    }
}

void UEditModelProgrammaticWidget::NativeDestruct()
{
    if (SaveModelButton) SaveModelButton->OnClicked.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandleSaveButtonClicked);
    if (CancelButton) CancelButton->OnClicked.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandleCancelButtonClicked);
    if (ExtendsSelect) ExtendsSelect->OnClicked.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandleExtendsSelectClicked);
    if (ExtendsClear) ExtendsClear->OnClicked.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandleExtendsClearClicked);

    if (PropertiesTabButton) PropertiesTabButton->OnClicked.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandlePropertiesTabClicked);
    if (RelationshipsTabButton) RelationshipsTabButton->OnClicked.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandleRelationshipsTabClicked);
    if (ComponentsTabButton) ComponentsTabButton->OnClicked.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandleComponentsTabClicked);
    if (TelemetryTabButton) TelemetryTabButton->OnClicked.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandleTelemetryTabClicked);
    if (GeospatialTabButton) GeospatialTabButton->OnClicked.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandleGeospatialTabClicked);

    if (PropertiesInheritedTabButton) PropertiesInheritedTabButton->OnClicked.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandlePropertiesInheritedTabClicked);
    if (RelationshipsInheritedTabButton) RelationshipsInheritedTabButton->OnClicked.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandleRelationshipsInheritedTabClicked);
    if (ComponentsInheritedTabButton) ComponentsInheritedTabButton->OnClicked.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandleComponentsInheritedTabClicked);
    if (TelemetryInheritedTabButton) TelemetryInheritedTabButton->OnClicked.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandleTelemetryInheritedTabClicked);
    if (GeospatialInheritedTabButton) GeospatialInheritedTabButton->OnClicked.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandleGeospatialInheritedTabClicked);

    JsonContentUpdateRequested.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandleJsonContentUpdateRequest);

    if (WBP_EditContent)
    {
        WBP_EditContent->PropertyApplyButtonClickedSignal.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandleEditPropertyApplyClicked);
        WBP_EditContent->TelemetryApplyButtonClickedSignal.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandleEditTelemetryApplyClicked);
        WBP_EditContent->RelationshipApplyButtonClickedSignal.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandleEditRelationshipApplyClicked);
        WBP_EditContent->ComponentApplyButtonClickedSignal.RemoveDynamic(this, &UEditModelProgrammaticWidget::HandleEditComponentApplyClicked);
    }

    Super::NativeDestruct();
}

void UEditModelProgrammaticWidget::ConfigureTabButtonStyle(UButton* Button, bool bIsActive)
{
    if (!Button) return;

    const FLinearColor ActiveColor(0.052083f, 0.052083f, 0.052083f, 1.0f);
    const FLinearColor InactiveColor(0.026042f, 0.026042f, 0.026042f, 1.0f);
    const FLinearColor HoveredColor(0.078125f, 0.078125f, 0.078125f, 1.0f);

    FButtonStyle Style;
    auto ConfigureBrush = [](FSlateBrush& Brush, const FLinearColor& Color) {
        Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
        Brush.TintColor = FSlateColor(Color);
        Brush.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 0.0f, 0.0f);
        Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        };
    ConfigureBrush(Style.Normal, bIsActive ? ActiveColor : InactiveColor);
    ConfigureBrush(Style.Hovered, HoveredColor);
    ConfigureBrush(Style.Pressed, ActiveColor);
    ConfigureBrush(Style.Disabled, InactiveColor);
    Button->SetStyle(Style);
}

void UEditModelProgrammaticWidget::ConfigureTabLabelStyle(UTextBlock* TextBlock)
{
    if (!TextBlock) return;
    FSlateFontInfo FontInfo = FCoreStyle::GetDefaultFontStyle("Regular", 9);
    TextBlock->SetFont(FontInfo);
    TextBlock->SetColorAndOpacity(FSlateColor(FLinearColor(0.8f, 0.8f, 0.8f, 1.0f)));
}

void UEditModelProgrammaticWidget::HandleSaveButtonClicked()
{
    if (!SaveModel())
    {
        OnSaveFailed.Broadcast(TEXT("Failed to initiate save - check connection"));
    }
}

void UEditModelProgrammaticWidget::HandleCancelButtonClicked()
{
    OnClose.Broadcast();
}

void UEditModelProgrammaticWidget::HandleExtendsSelectClicked()
{
    FVector2D MousePosition = UWidgetLayoutLibrary::GetMousePositionOnPlatform();

    UExtendsModelListWidget* ExtendsListWidget = CreateWidget<UExtendsModelListWidget>(this, UExtendsModelListWidget::StaticClass());
    if (!ExtendsListWidget) return;

    ExtendsModelListRef = ExtendsListWidget;
    ExtendsListWidget->TakeWidget();

    ExtendsListWidget->OnModelSelected.AddDynamic(this, &UEditModelProgrammaticWidget::HandleExtendsModelSelected);
    ExtendsListWidget->CloseButtonClicked.AddDynamic(this, &UEditModelProgrammaticWidget::HandleExtendsCloseClicked);

    ExtendsListWidget->PopulateList();
    UGenericUtilityFunctions::SpawnWidgetContextMenu(ExtendsListWidget, this, MousePosition);
}

void UEditModelProgrammaticWidget::HandleJsonContentUpdateRequest(FString Value)
{
    if (WBP_JsonViewer)
    {
        WBP_JsonViewer->SetText(Value);
    }
}

void UEditModelProgrammaticWidget::HandlePropertiesTabClicked() { HandleTabSwitch(0); }
void UEditModelProgrammaticWidget::HandleRelationshipsTabClicked() { HandleTabSwitch(1); }
void UEditModelProgrammaticWidget::HandleComponentsTabClicked() { HandleTabSwitch(2); }
void UEditModelProgrammaticWidget::HandleTelemetryTabClicked() { HandleTabSwitch(3); }
void UEditModelProgrammaticWidget::HandleGeospatialTabClicked() { HandleTabSwitch(4); }

void UEditModelProgrammaticWidget::HandlePropertiesInheritedTabClicked()
{
    if (WidgetSwitcherInherited) { WidgetSwitcherInherited->SetActiveWidgetIndex(0); ActiveInheritedTabIndex = 0; HandleInheritedTabSwitchStyle(0); }
}
void UEditModelProgrammaticWidget::HandleRelationshipsInheritedTabClicked()
{
    if (WidgetSwitcherInherited) { WidgetSwitcherInherited->SetActiveWidgetIndex(1); ActiveInheritedTabIndex = 1; HandleInheritedTabSwitchStyle(1); }
}
void UEditModelProgrammaticWidget::HandleComponentsInheritedTabClicked()
{
    if (WidgetSwitcherInherited) { WidgetSwitcherInherited->SetActiveWidgetIndex(2); ActiveInheritedTabIndex = 2; HandleInheritedTabSwitchStyle(2); }
}
void UEditModelProgrammaticWidget::HandleTelemetryInheritedTabClicked()
{
    if (WidgetSwitcherInherited) { WidgetSwitcherInherited->SetActiveWidgetIndex(3); ActiveInheritedTabIndex = 3; HandleInheritedTabSwitchStyle(3); }
}
void UEditModelProgrammaticWidget::HandleGeospatialInheritedTabClicked()
{
    if (WidgetSwitcherInherited) { WidgetSwitcherInherited->SetActiveWidgetIndex(4); ActiveInheritedTabIndex = 4; HandleInheritedTabSwitchStyle(4); }
}

void UEditModelProgrammaticWidget::SetEditorMode()
{
    bIsEditorMode = true;
    SetEditorModePadding();
    SetEditorModeFont();
    SetEditorModeStyle();
}

void UEditModelProgrammaticWidget::InitStyle() {}

void UEditModelProgrammaticWidget::HandleTabSwitch(int32 TabIndex)
{
    if (WidgetSwitcher)
    {
        WidgetSwitcher->SetActiveWidgetIndex(TabIndex);
        ActiveLocalTabIndex = TabIndex;
        HandleTabSwitchStyle(TabIndex);
    }
}

void UEditModelProgrammaticWidget::HandleTabSwitchStyle(int32 TabIndex)
{
    ConfigureTabButtonStyle(PropertiesTabButton, TabIndex == 0);
    ConfigureTabButtonStyle(RelationshipsTabButton, TabIndex == 1);
    ConfigureTabButtonStyle(ComponentsTabButton, TabIndex == 2);
    ConfigureTabButtonStyle(TelemetryTabButton, TabIndex == 3);
    ConfigureTabButtonStyle(GeospatialTabButton, TabIndex == 4);
}

void UEditModelProgrammaticWidget::HandleInheritedTabSwitchStyle(int32 TabIndex)
{
    ConfigureTabButtonStyle(PropertiesInheritedTabButton, TabIndex == 0);
    ConfigureTabButtonStyle(RelationshipsInheritedTabButton, TabIndex == 1);
    ConfigureTabButtonStyle(ComponentsInheritedTabButton, TabIndex == 2);
    ConfigureTabButtonStyle(TelemetryInheritedTabButton, TabIndex == 3);
    ConfigureTabButtonStyle(GeospatialInheritedTabButton, TabIndex == 4);
}

void UEditModelProgrammaticWidget::SetEditorModePadding() {}
void UEditModelProgrammaticWidget::SetEditorModeFont() {}
void UEditModelProgrammaticWidget::SetEditorModeStyle() {}

void UEditModelProgrammaticWidget::ResetModel()
{
    STDBModel = FTTcDtdlModelType();
    STDBProperties.Empty();
    STDBTelemetries.Empty();
    STDBRelationships.Empty();
    STDBComponents.Empty();
    STDBGeospatials.Empty();
    Geospatials.Empty();
    Handlers::LogHandler::AddMessageToLog(TEXT("ModelEditing::Model reset success!"), ELogMessageType::Default);
}

void UEditModelProgrammaticWidget::ClearUI()
{
    if (ID_Edit) ID_Edit->SetText(FText::GetEmpty());
    if (Extends_Edit) Extends_Edit->SetText(FText::GetEmpty());
    if (DisplayName_Edit) DisplayName_Edit->SetText(FText::GetEmpty());

    PropertyContentItems.Empty();
    RelationshipContentItems.Empty();
    ComponentContentItems.Empty();
    TelemetryContentItems.Empty();
    GeospatialContentItems.Empty();

    InheritedPropertyContentItems.Empty();
    InheritedRelationshipContentItems.Empty();
    InheritedComponentContentItems.Empty();
    InheritedTelemetryContentItems.Empty();
    InheritedGeospatialContentItems.Empty();

    if (PropertyListViewSlate.IsValid()) PropertyListViewSlate->RequestListRefresh();
    if (RelationshipListViewSlate.IsValid()) RelationshipListViewSlate->RequestListRefresh();
    if (ComponentListViewSlate.IsValid()) ComponentListViewSlate->RequestListRefresh();
    if (TelemetryListViewSlate.IsValid()) TelemetryListViewSlate->RequestListRefresh();
    if (GeospatialListViewSlate.IsValid()) GeospatialListViewSlate->RequestListRefresh();

    if (InheritedPropertyListViewSlate.IsValid()) InheritedPropertyListViewSlate->RequestListRefresh();
    if (InheritedRelationshipListViewSlate.IsValid()) InheritedRelationshipListViewSlate->RequestListRefresh();
    if (InheritedComponentListViewSlate.IsValid()) InheritedComponentListViewSlate->RequestListRefresh();
    if (InheritedTelemetryListViewSlate.IsValid()) InheritedTelemetryListViewSlate->RequestListRefresh();
    if (InheritedGeospatialListViewSlate.IsValid()) InheritedGeospatialListViewSlate->RequestListRefresh();

    STDBProperties.Empty();
    STDBTelemetries.Empty();
    STDBRelationships.Empty();
    STDBComponents.Empty();
    STDBGeospatials.Empty();
    InheritedSTDBProperties.Empty();
    InheritedSTDBTelemetries.Empty();
    InheritedSTDBRelationships.Empty();
    InheritedSTDBComponents.Empty();
    InheritedSTDBGeospatials.Empty();

    EditingPropertyIndex = -1;
    EditingRelationshipIndex = -1;
    EditingComponentIndex = -1;
    EditingTelemetryIndex = -1;

    if (HorizontalBox_55) HorizontalBox_55->SetVisibility(ESlateVisibility::Collapsed);
    if (PropertiesTabButton) PropertiesTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (RelationshipsTabButton) RelationshipsTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (ComponentsTabButton) ComponentsTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (TelemetryTabButton) TelemetryTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (GeospatialTabButton) GeospatialTabButton->SetVisibility(ESlateVisibility::Collapsed);

    if (HorizontalBox) HorizontalBox->SetVisibility(ESlateVisibility::Collapsed);
    if (PropertiesInheritedTabButton) PropertiesInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (RelationshipsInheritedTabButton) RelationshipsInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (ComponentsInheritedTabButton) ComponentsInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (TelemetryInheritedTabButton) TelemetryInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (GeospatialInheritedTabButton) GeospatialInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
}

void UEditModelProgrammaticWidget::EnableTab_Implementation(const EModelContentType& ModelContentType)
{
    switch (ModelContentType)
    {
    case EModelContentType::Properties:
        if (PropertiesTabButton) { PropertiesTabButton->SetVisibility(ESlateVisibility::Visible); PropertiesTabButton->SetIsEnabled(true); }
        if (HorizontalBox_55) HorizontalBox_55->SetVisibility(ESlateVisibility::Visible); break;
    case EModelContentType::Relationships:
        if (RelationshipsTabButton) { RelationshipsTabButton->SetVisibility(ESlateVisibility::Visible); RelationshipsTabButton->SetIsEnabled(true); }
        if (HorizontalBox_55) HorizontalBox_55->SetVisibility(ESlateVisibility::Visible); break;
    case EModelContentType::Components:
        if (ComponentsTabButton) { ComponentsTabButton->SetVisibility(ESlateVisibility::Visible); ComponentsTabButton->SetIsEnabled(true); }
        if (HorizontalBox_55) HorizontalBox_55->SetVisibility(ESlateVisibility::Visible); break;
    case EModelContentType::Telemetry:
        if (TelemetryTabButton) { TelemetryTabButton->SetVisibility(ESlateVisibility::Visible); TelemetryTabButton->SetIsEnabled(true); }
        if (HorizontalBox_55) HorizontalBox_55->SetVisibility(ESlateVisibility::Visible); break;
    case EModelContentType::Geospatial:
        if (GeospatialTabButton) { GeospatialTabButton->SetVisibility(ESlateVisibility::Visible); GeospatialTabButton->SetIsEnabled(true); }
        if (HorizontalBox_55) HorizontalBox_55->SetVisibility(ESlateVisibility::Visible); break;
    case EModelContentType::PropertiesInherited:
        if (PropertiesInheritedTabButton) { PropertiesInheritedTabButton->SetVisibility(ESlateVisibility::Visible); PropertiesInheritedTabButton->SetIsEnabled(true); }
        if (HorizontalBox) HorizontalBox->SetVisibility(ESlateVisibility::Visible);
        if (ContentsInheritedSizeBox) ContentsInheritedSizeBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible); break;
    case EModelContentType::RelationshipsInherited:
        if (RelationshipsInheritedTabButton) { RelationshipsInheritedTabButton->SetVisibility(ESlateVisibility::Visible); RelationshipsInheritedTabButton->SetIsEnabled(true); }
        if (HorizontalBox) HorizontalBox->SetVisibility(ESlateVisibility::Visible);
        if (ContentsInheritedSizeBox) ContentsInheritedSizeBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible); break;
    case EModelContentType::ComponentsInherited:
        if (ComponentsInheritedTabButton) { ComponentsInheritedTabButton->SetVisibility(ESlateVisibility::Visible); ComponentsInheritedTabButton->SetIsEnabled(true); }
        if (HorizontalBox) HorizontalBox->SetVisibility(ESlateVisibility::Visible);
        if (ContentsInheritedSizeBox) ContentsInheritedSizeBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible); break;
    case EModelContentType::TelemetryInherited:
        if (TelemetryInheritedTabButton) { TelemetryInheritedTabButton->SetVisibility(ESlateVisibility::Visible); TelemetryInheritedTabButton->SetIsEnabled(true); }
        if (HorizontalBox) HorizontalBox->SetVisibility(ESlateVisibility::Visible);
        if (ContentsInheritedSizeBox) ContentsInheritedSizeBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible); break;
    case EModelContentType::GeospatialInherited:
        if (GeospatialInheritedTabButton) { GeospatialInheritedTabButton->SetVisibility(ESlateVisibility::Visible); GeospatialInheritedTabButton->SetIsEnabled(true); }
        if (HorizontalBox) HorizontalBox->SetVisibility(ESlateVisibility::Visible);
        if (ContentsInheritedSizeBox) ContentsInheritedSizeBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible); break;
    }
}

FString UEditModelProgrammaticWidget::GetCurrentModelDtmi() const
{
    if (!STDBModel.Interface.Dtmi.IsEmpty()) return STDBModel.Interface.Dtmi;
    if (ID_Edit) return ID_Edit->GetText().ToString();
    return TEXT("");
}

void UEditModelProgrammaticWidget::OnAddModelSuccess_Implementation()
{
    OnSaveSuccess.Broadcast();
    OnClose.Broadcast();
}

void UEditModelProgrammaticWidget::OnAddModelFailed_Implementation(const FString& Error) {}
void UEditModelProgrammaticWidget::OnUpdateModelSuccess_Implementation()
{
    OnSaveSuccess.Broadcast();
    OnClose.Broadcast();
}
void UEditModelProgrammaticWidget::OnUpdateModelFailed_Implementation(const FString& Error) {}

void UEditModelProgrammaticWidget::OnAddModelHandler(const FTTcReducerEventContext& Context, const FTTcDtdlModelType& ModelData)
{
    if (Context.Event.Status.IsCommitted())
    {
        Handlers::LogHandler::AddMessageToLog("ModelEditing::Model '" + ModelData.Interface.Dtmi + "' added to the database successfully.", ELogMessageType::Success);
        OnAddModelSuccess();
    }
    else if (Context.Event.Status.IsFailed() || Context.Event.Status.IsOutOfEnergy())
    {
        FString Error = Context.Event.Status.GetAsFailed();
        Handlers::LogHandler::AddMessageToLog("ModelEditing::Failed to add model '" + ModelData.Interface.Dtmi + "' to the database. Error: " + Error, ELogMessageType::Error);
        OnAddModelFailed(Error);
    }
}

void UEditModelProgrammaticWidget::OnUpdateModelHandler(
    const FTTcReducerEventContext& Context,
    const FString& Dtmi,
    const FTTcLocalizableStringType& DisplayName,
    const FTTcLocalizableStringType& Description,
    const FStdbCoreModuleBindingsOptionalString& Comment)
{
    if (Context.Event.Status.IsCommitted())
    {
        Handlers::LogHandler::AddMessageToLog("ModelEditing::Model '" + Dtmi + "' updated in the database successfully.", ELogMessageType::Success);
        OnUpdateModelSuccess();
    }
    else if (Context.Event.Status.IsFailed() || Context.Event.Status.IsOutOfEnergy())
    {
        FString Error = Context.Event.Status.GetAsFailed();
        Handlers::LogHandler::AddMessageToLog("ModelEditing::Failed to update model '" + Dtmi + "' in the database. Error: " + Error, ELogMessageType::Error);
        OnUpdateModelFailed(Error);
    }
}

void UEditModelProgrammaticWidget::HandleExtendsModelSelected(const FString& ExtendsDtmi, const FTTcDtdlInterfaceType& STDBModelRef, const TArray<FTTcDtdlPropertyType>& InLocalProperties, const TArray<FTTcDtdlPropertyType>& InInheritedProperties)
{
    if (Extends_Edit) Extends_Edit->SetText(FText::FromString(ExtendsDtmi));

    if (ContentsInheritedSizeBox) ContentsInheritedSizeBox->SetVisibility(ESlateVisibility::Collapsed);
    if (HorizontalBox) HorizontalBox->SetVisibility(ESlateVisibility::Collapsed);
    if (PropertiesInheritedTabButton) PropertiesInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (RelationshipsInheritedTabButton) RelationshipsInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (ComponentsInheritedTabButton) ComponentsInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (TelemetryInheritedTabButton) TelemetryInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (GeospatialInheritedTabButton) GeospatialInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);

    FString ConnectionName = CurrentConnectionName;
    if (ConnectionName.IsEmpty())
    {
        if (UTurboTwinSubsystem* TT = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
            ConnectionName = TT->GetCurrentConnectionName();
    }

    // ===============================================
    // Load Inherited Properties (and filter Geospatials)
    // ===============================================
    InheritedSTDBProperties.Empty();
    InheritedSTDBGeospatials.Empty();
    InheritedPropertyContentItems.Empty();
    InheritedGeospatialContentItems.Empty();

    for (const FTTcDtdlPropertyType& Property : InInheritedProperties)
    {
        TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
        Item->Index = Property.Schema.IsGeospatial() ? InheritedSTDBGeospatials.Num() : InheritedSTDBProperties.Num();
        Item->bIsInherited = true;
        Item->PropertyData = Property;

        if (Property.Schema.IsGeospatial())
        {
            Item->ContentType = EModelContentType::GeospatialInherited;
            InheritedSTDBGeospatials.Add(Property);
            InheritedGeospatialContentItems.Add(Item);
        }
        else
        {
            Item->ContentType = EModelContentType::PropertiesInherited;
            InheritedSTDBProperties.Add(Property);
            InheritedPropertyContentItems.Add(Item);
        }
    }

    if (InheritedPropertyListViewSlate.IsValid()) InheritedPropertyListViewSlate->RequestListRefresh();
    if (InheritedSTDBProperties.Num() > 0) EnableTab_Implementation(EModelContentType::PropertiesInherited);

    if (InheritedGeospatialListViewSlate.IsValid()) InheritedGeospatialListViewSlate->RequestListRefresh();
    if (InheritedSTDBGeospatials.Num() > 0) EnableTab_Implementation(EModelContentType::GeospatialInherited);

    // ===============================================
    // Load Inherited Relationships
    // ===============================================
    InheritedSTDBRelationships.Empty();
    InheritedRelationshipContentItems.Empty();

    TArray<FTTcDtdlRelationshipType> ParentLocalRelationships;
    TArray<FTTcDtdlRelationshipType> ParentInheritedRelationships;
    USTDBFunctionLibrary::GetSTDBModelRelationships(ExtendsDtmi, ParentLocalRelationships, ParentInheritedRelationships, true, ConnectionName);

    InheritedSTDBRelationships.Append(ParentLocalRelationships);
    InheritedSTDBRelationships.Append(ParentInheritedRelationships);

    for (int32 i = 0; i < InheritedSTDBRelationships.Num(); ++i)
    {
        TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
        Item->ContentType = EModelContentType::RelationshipsInherited;
        Item->Index = i;
        Item->bIsInherited = true;
        Item->RelationshipData = InheritedSTDBRelationships[i];
        InheritedRelationshipContentItems.Add(Item);
    }

    if (InheritedRelationshipListViewSlate.IsValid()) InheritedRelationshipListViewSlate->RequestListRefresh();
    if (InheritedSTDBRelationships.Num() > 0) EnableTab_Implementation(EModelContentType::RelationshipsInherited);

    // ===============================================
    // Load Inherited Components
    // ===============================================
    InheritedSTDBComponents.Empty();
    InheritedComponentContentItems.Empty();

    TArray<FTTcDtdlComponentType> ParentLocalComponents;
    TArray<FTTcDtdlComponentType> ParentInheritedComponents;
    USTDBFunctionLibrary::GetSTDBModelComponents(ExtendsDtmi, ParentLocalComponents, ParentInheritedComponents, true, ConnectionName);

    InheritedSTDBComponents.Append(ParentLocalComponents);
    InheritedSTDBComponents.Append(ParentInheritedComponents);

    for (int32 i = 0; i < InheritedSTDBComponents.Num(); ++i)
    {
        TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
        Item->ContentType = EModelContentType::ComponentsInherited;
        Item->Index = i;
        Item->bIsInherited = true;
        Item->ComponentData = InheritedSTDBComponents[i];
        InheritedComponentContentItems.Add(Item);
    }

    if (InheritedComponentListViewSlate.IsValid()) InheritedComponentListViewSlate->RequestListRefresh();
    if (InheritedSTDBComponents.Num() > 0) EnableTab_Implementation(EModelContentType::ComponentsInherited);

    // ===============================================
    // Load Inherited Telemetry
    // ===============================================
    InheritedSTDBTelemetries.Empty();
    InheritedTelemetryContentItems.Empty();

    TArray<FTTcDtdlTelemetryType> ParentLocalTelemetry;
    TArray<FTTcDtdlTelemetryType> ParentInheritedTelemetry;
    USTDBFunctionLibrary::GetSTDBModelTelemetry(ExtendsDtmi, ParentLocalTelemetry, ParentInheritedTelemetry, true, ConnectionName);

    InheritedSTDBTelemetries.Append(ParentLocalTelemetry);
    InheritedSTDBTelemetries.Append(ParentInheritedTelemetry);

    for (int32 i = 0; i < InheritedSTDBTelemetries.Num(); ++i)
    {
        TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
        Item->ContentType = EModelContentType::TelemetryInherited;
        Item->Index = i;
        Item->bIsInherited = true;
        Item->TelemetryData = InheritedSTDBTelemetries[i];
        InheritedTelemetryContentItems.Add(Item);
    }

    if (InheritedTelemetryListViewSlate.IsValid()) InheritedTelemetryListViewSlate->RequestListRefresh();
    if (InheritedSTDBTelemetries.Num() > 0) EnableTab_Implementation(EModelContentType::TelemetryInherited);

    if (WidgetSwitcherInherited)
    {
        if (InheritedSTDBProperties.Num() > 0) { WidgetSwitcherInherited->SetActiveWidgetIndex(0); ActiveInheritedTabIndex = 0; }
        else if (InheritedSTDBRelationships.Num() > 0) { WidgetSwitcherInherited->SetActiveWidgetIndex(1); ActiveInheritedTabIndex = 1; }
        else if (InheritedSTDBComponents.Num() > 0) { WidgetSwitcherInherited->SetActiveWidgetIndex(2); ActiveInheritedTabIndex = 2; }
        else if (InheritedSTDBTelemetries.Num() > 0) { WidgetSwitcherInherited->SetActiveWidgetIndex(3); ActiveInheritedTabIndex = 3; }
        else if (InheritedSTDBGeospatials.Num() > 0) { WidgetSwitcherInherited->SetActiveWidgetIndex(4); ActiveInheritedTabIndex = 4; }
        HandleInheritedTabSwitchStyle(ActiveInheritedTabIndex);
    }

    UGenericUtilityFunctions::CloseWidgetContextMenu();
    ExtendsModelListRef = nullptr;
}

void UEditModelProgrammaticWidget::HandleExtendsCloseClicked()
{
    UGenericUtilityFunctions::CloseWidgetContextMenu();
    ExtendsModelListRef = nullptr;
}

void UEditModelProgrammaticWidget::HandleExtendsClearClicked()
{
    if (Extends_Edit) Extends_Edit->SetText(FText::GetEmpty());

    InheritedSTDBProperties.Empty();
    InheritedSTDBTelemetries.Empty();
    InheritedSTDBRelationships.Empty();
    InheritedSTDBComponents.Empty();
    InheritedSTDBGeospatials.Empty();

    InheritedPropertyContentItems.Empty();
    InheritedRelationshipContentItems.Empty();
    InheritedComponentContentItems.Empty();
    InheritedTelemetryContentItems.Empty();
    InheritedGeospatialContentItems.Empty();

    if (InheritedPropertyListViewSlate.IsValid()) InheritedPropertyListViewSlate->RequestListRefresh();
    if (InheritedRelationshipListViewSlate.IsValid()) InheritedRelationshipListViewSlate->RequestListRefresh();
    if (InheritedComponentListViewSlate.IsValid()) InheritedComponentListViewSlate->RequestListRefresh();
    if (InheritedTelemetryListViewSlate.IsValid()) InheritedTelemetryListViewSlate->RequestListRefresh();
    if (InheritedGeospatialListViewSlate.IsValid()) InheritedGeospatialListViewSlate->RequestListRefresh();

    if (HorizontalBox) HorizontalBox->SetVisibility(ESlateVisibility::Collapsed);
    if (PropertiesInheritedTabButton) PropertiesInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (RelationshipsInheritedTabButton) RelationshipsInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (ComponentsInheritedTabButton) ComponentsInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (TelemetryInheritedTabButton) TelemetryInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (GeospatialInheritedTabButton) GeospatialInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (ContentsInheritedSizeBox) ContentsInheritedSizeBox->SetVisibility(ESlateVisibility::Collapsed);
}

TSharedRef<SWidget> UEditModelProgrammaticWidget::CreateAddMenuContent()
{
    FMenuBuilder MenuBuilder(true, nullptr);

    MenuBuilder.AddMenuEntry(
        FText::FromString(TEXT("Add Property")), FText::GetEmpty(), FSlateIcon(),
        FUIAction(FExecuteAction::CreateUObject(this, &UEditModelProgrammaticWidget::HandleAddPropertyFromDropdown))
    );
    MenuBuilder.AddMenuEntry(
        FText::FromString(TEXT("Add Telemetry")), FText::GetEmpty(), FSlateIcon(),
        FUIAction(FExecuteAction::CreateUObject(this, &UEditModelProgrammaticWidget::HandleAddTelemetryFromDropdown))
    );
    MenuBuilder.AddMenuEntry(
        FText::FromString(TEXT("Add Relationship")), FText::GetEmpty(), FSlateIcon(),
        FUIAction(FExecuteAction::CreateUObject(this, &UEditModelProgrammaticWidget::HandleAddRelationshipFromDropdown))
    );
    MenuBuilder.AddMenuEntry(
        FText::FromString(TEXT("Add Component")), FText::GetEmpty(), FSlateIcon(),
        FUIAction(FExecuteAction::CreateUObject(this, &UEditModelProgrammaticWidget::HandleAddComponentFromDropdown))
    );
    MenuBuilder.AddMenuEntry(
        FText::FromString(TEXT("Add Geospatial")), FText::GetEmpty(), FSlateIcon(),
        FUIAction(FExecuteAction::CreateUObject(this, &UEditModelProgrammaticWidget::HandleAddGeospatialFromDropdown))
    );

    return MenuBuilder.MakeWidget();
}

void UEditModelProgrammaticWidget::CloseAddButtonDropdownMenu() { FSlateApplication::Get().DismissAllMenus(); }

void UEditModelProgrammaticWidget::HandleAddPropertyFromDropdown()
{
    CloseAddButtonDropdownMenu();
    HandleTabSwitch(0);

    if (WBP_EditContent)
    {
        EditingPropertyIndex = -1;
        FTTcDtdlPropertyType EmptyProperty;
        EmptyProperty.Schema = FTTcSchemaValueType::Primitive(ETTcPrimitiveSchemaTypeType::String);
        WBP_EditContent->FillPropertyParameters(EmptyProperty, STDBProperties.Num());
        WBP_EditContent->SetIsNew(true);
        WBP_EditContent->SetWidgetMode(EContentWidgetMode::Add);
        WBP_EditContent->SetVisibility(ESlateVisibility::Visible);
    }
    OnAddPropertyClick.Broadcast();
}

void UEditModelProgrammaticWidget::HandleAddTelemetryFromDropdown()
{
    CloseAddButtonDropdownMenu();
    HandleTabSwitch(3);

    if (WBP_EditContent)
    {
        EditingTelemetryIndex = -1;
        FTTcDtdlTelemetryType EmptyTelemetry;
        EmptyTelemetry.Schema = FTTcSchemaValueType::Primitive(ETTcPrimitiveSchemaTypeType::String);
        // Unified widget expects a property-like structure for telemetry editing UI.
        FTTcDtdlPropertyType TelemetryAsProperty;
        TelemetryAsProperty.Id = EmptyTelemetry.Id;
        TelemetryAsProperty.ParentDtmi = EmptyTelemetry.ParentDtmi;
        TelemetryAsProperty.Name = EmptyTelemetry.Name;
        TelemetryAsProperty.Schema = EmptyTelemetry.Schema;
        TelemetryAsProperty.DisplayName = EmptyTelemetry.DisplayName;
        TelemetryAsProperty.Comment = EmptyTelemetry.Comment;
        TelemetryAsProperty.Description = EmptyTelemetry.Description;
        WBP_EditContent->FillTelemetryParameters(TelemetryAsProperty, STDBTelemetries.Num());
        WBP_EditContent->SetIsNew(true);
        WBP_EditContent->SetWidgetMode(EContentWidgetMode::Add);
        WBP_EditContent->SetVisibility(ESlateVisibility::Visible);
    }
}

void UEditModelProgrammaticWidget::HandleAddRelationshipFromDropdown()
{
    CloseAddButtonDropdownMenu();
    HandleTabSwitch(1);

    if (WBP_EditContent)
    {
        EditingRelationshipIndex = -1;
        FTTcDtdlRelationshipType EmptyRelationship;
        WBP_EditContent->FillRelationshipParameters(EmptyRelationship, STDBRelationships.Num());
        WBP_EditContent->SetIsNew(true);
        WBP_EditContent->SetWidgetMode(EContentWidgetMode::Add);
        WBP_EditContent->SetVisibility(ESlateVisibility::Visible);
    }
}

void UEditModelProgrammaticWidget::HandleAddComponentFromDropdown()
{
    CloseAddButtonDropdownMenu();
    HandleTabSwitch(2);

    if (WBP_EditContent)
    {
        EditingComponentIndex = -1;
        FTTcDtdlComponentType EmptyComponent;
        WBP_EditContent->FillComponentParameters(EmptyComponent, STDBComponents.Num());
        WBP_EditContent->SetIsNew(true);
        WBP_EditContent->SetWidgetMode(EContentWidgetMode::Add);
        WBP_EditContent->SetVisibility(ESlateVisibility::Visible);
    }
}

void UEditModelProgrammaticWidget::HandleAddGeospatialFromDropdown()
{
    CloseAddButtonDropdownMenu();
    HandleTabSwitch(4);

    if (WBP_EditContent)
    {
        FTTcDtdlPropertyType EmptyGeospatial;
        EmptyGeospatial.Schema = FTTcSchemaValueType::Geospatial(ETTcGeospatialSchemaTypeType::Point);
        WBP_EditContent->FillGeospatialParameters(EmptyGeospatial, STDBGeospatials.Num());
        WBP_EditContent->SetIsNew(true);
        WBP_EditContent->SetWidgetMode(EContentWidgetMode::Add);
        WBP_EditContent->SetVisibility(ESlateVisibility::Visible);
    }
}

void UEditModelProgrammaticWidget::HandleEditPropertyApplyClicked(const FTTcDtdlPropertyType& PropertyRef, bool bIsNewItem, int32 Index)
{
    if (WBP_EditContent) WBP_EditContent->SetVisibility(ESlateVisibility::Collapsed);
    EditingPropertyIndex = -1;

    if (bIsNewItem) AddPropertyToModel(PropertyRef);
    else if (Index >= 0 && Index < STDBProperties.Num()) STDBProperties[Index] = PropertyRef;

    RefreshPropertyListUI();
    UpdateModelInternal();
}

void UEditModelProgrammaticWidget::HandleEditTelemetryApplyClicked(const FTTcDtdlPropertyType& PropertyRef, bool bIsNewItem, int32 Index)
{
    if (WBP_EditContent) WBP_EditContent->SetVisibility(ESlateVisibility::Collapsed);
    EditingTelemetryIndex = -1;

    FTTcDtdlTelemetryType STDBTelemetry;
    STDBTelemetry.Id = PropertyRef.Id;
    STDBTelemetry.ParentDtmi = PropertyRef.ParentDtmi;
    STDBTelemetry.Name = PropertyRef.Name;
    STDBTelemetry.Schema = PropertyRef.Schema;
    STDBTelemetry.DisplayName = PropertyRef.DisplayName;
    STDBTelemetry.Comment = PropertyRef.Comment;
    STDBTelemetry.Description = PropertyRef.Description;

    if (bIsNewItem) AddTelemetryToModel(STDBTelemetry);
    else if (Index >= 0 && Index < STDBTelemetries.Num()) STDBTelemetries[Index] = STDBTelemetry;

    RefreshTelemetryListUI();
    UpdateModelInternal();
}

void UEditModelProgrammaticWidget::HandleEditRelationshipApplyClicked(const FTTcDtdlRelationshipType& RelationshipRef, bool bIsNewItem, int32 Index)
{
    if (WBP_EditContent) WBP_EditContent->SetVisibility(ESlateVisibility::Collapsed);
    EditingRelationshipIndex = -1;

    FTTcDtdlRelationshipType STDBRelationship = RelationshipRef;
    STDBRelationship.ParentDtmi = GetCurrentModelDtmi();

    if (bIsNewItem) AddRelationshipToModel(STDBRelationship);
    else if (Index >= 0 && Index < STDBRelationships.Num()) STDBRelationships[Index] = STDBRelationship;

    RefreshRelationshipListUI();
    UpdateModelInternal();
}

void UEditModelProgrammaticWidget::HandleEditComponentApplyClicked(const FTTcDtdlComponentType& ComponentRef, bool bIsNewItem, int32 Index)
{
    if (WBP_EditContent) WBP_EditContent->SetVisibility(ESlateVisibility::Collapsed);
    EditingComponentIndex = -1;

    FTTcDtdlComponentType STDBComponent = ComponentRef;
    STDBComponent.ParentDtmi = GetCurrentModelDtmi();

    if (bIsNewItem) AddComponentToModel(STDBComponent);
    else if (Index >= 0 && Index < STDBComponents.Num()) STDBComponents[Index] = STDBComponent;

    RefreshComponentListUI();
    UpdateModelInternal();
}

void UEditModelProgrammaticWidget::HandleEditGeospatialApplyClicked(const FTTcDtdlPropertyType& GeospatialRef, bool bIsNewItem, int32 Index)
{
    if (WBP_EditContent) WBP_EditContent->SetVisibility(ESlateVisibility::Collapsed);

    if (bIsNewItem) STDBGeospatials.Add(GeospatialRef);
    else if (Index >= 0 && Index < STDBGeospatials.Num()) STDBGeospatials[Index] = GeospatialRef;

    FDTDLProperty LegacyGeospatial;
    LegacyGeospatial.Name = GeospatialRef.Name;
    if (GeospatialRef.Schema.IsGeospatial()) LegacyGeospatial.Schema = TEXT("Geospatial");
    LegacyGeospatial.Writable = GeospatialRef.Writable;
    if (GeospatialRef.Comment.bHasValue) LegacyGeospatial.Comment = GeospatialRef.Comment.Value;
    for (const FTTcStringMapType& Entry : GeospatialRef.DisplayName.Entries) LegacyGeospatial.DisplayName.Add(Entry.Key, Entry.Value);
    if (GeospatialRef.Description.Entries.Num() > 0) LegacyGeospatial.Description = GeospatialRef.Description.Entries[0].Value;
    if (bIsNewItem) Geospatials.Add(LegacyGeospatial);
    else if (Index >= 0 && Index < Geospatials.Num()) Geospatials[Index] = LegacyGeospatial;

    RefreshGeospatialListUI();
    UpdateModelInternal();
}

void UEditModelProgrammaticWidget::LoadModel(const FString& ConnectionName, const FString& Dtmi)
{
    CurrentConnectionName = ConnectionName;

    if (HorizontalBox_55) HorizontalBox_55->SetVisibility(ESlateVisibility::Collapsed);
    if (HorizontalBox) HorizontalBox->SetVisibility(ESlateVisibility::Collapsed);
    if (PropertiesTabButton) PropertiesTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (RelationshipsTabButton) RelationshipsTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (ComponentsTabButton) ComponentsTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (TelemetryTabButton) TelemetryTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (GeospatialTabButton) GeospatialTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (PropertiesInheritedTabButton) PropertiesInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (RelationshipsInheritedTabButton) RelationshipsInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (ComponentsInheritedTabButton) ComponentsInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (TelemetryInheritedTabButton) TelemetryInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);
    if (GeospatialInheritedTabButton) GeospatialInheritedTabButton->SetVisibility(ESlateVisibility::Collapsed);

    FTTcDtdlInterfaceType STDBInterface;
    USTDBFunctionLibrary::GetSTDBModelByDtmi(Dtmi, STDBInterface, ConnectionName);
    // STDBModel is not reassigned; it will be populated from UI fields and content arrays.

    if (ID_Edit)
    {
        ID_Edit->SetText(FText::FromString(STDBInterface.Dtmi));
        ID_Edit->SetIsReadOnly(true);
    }

    if (Extends_Edit)
    {
        TArray<FString> Parents = UDtdlHelperFunctionLibrary::GetDirectParents(Dtmi);
        STDBModel.Interface.ExtendsDtmis = Parents;
        if (Parents.Num() > 0)
        {
            Extends_Edit->SetText(FText::FromString(Parents[0]));
        }
        else
        {
            Extends_Edit->SetText(FText::GetEmpty());
        }
    }

    if (DisplayName_Edit)
    {
        if (STDBInterface.DisplayName.Entries.Num() > 0)
        {
            DisplayName_Edit->SetText(FText::FromString(STDBInterface.DisplayName.Entries[0].Value));
        }
        else
        {
            DisplayName_Edit->SetText(FText::GetEmpty());
        }
    }

    if (ExtendsSelect)
    {
        ExtendsSelect->SetIsEnabled(false);
    }

    if (AddModelComboButton.IsValid())
    {
        AddModelComboButton->SetEnabled(false);
    }

    STDBProperties.Empty();
    STDBGeospatials.Empty();
    InheritedSTDBProperties.Empty();
    InheritedSTDBGeospatials.Empty();

    TArray<FPropertyWithSource> AllProperties = UDtdlHelperFunctionLibrary::GetAllPropertiesWithSources(Dtmi, true, ConnectionName);
    for (const FPropertyWithSource& PropWithSource : AllProperties)
    {
        TArray<FTTcDtdlPropertyType>& TargetArray = PropWithSource.Depth == 0
            ? (PropWithSource.Property.Schema.IsGeospatial() ? STDBGeospatials : STDBProperties)
            : (PropWithSource.Property.Schema.IsGeospatial() ? InheritedSTDBGeospatials : InheritedSTDBProperties);
        TargetArray.Add(PropWithSource.Property);
    }

    RefreshPropertyListUI();

    InheritedPropertyContentItems.Empty();
    for (int32 i = 0; i < InheritedSTDBProperties.Num(); ++i)
    {
        TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
        Item->ContentType = EModelContentType::PropertiesInherited;
        Item->Index = i;
        Item->bIsInherited = true;
        Item->PropertyData = InheritedSTDBProperties[i];
        InheritedPropertyContentItems.Add(Item);
    }
    if (InheritedPropertyListViewSlate.IsValid()) InheritedPropertyListViewSlate->RequestListRefresh();
    if (InheritedSTDBProperties.Num() > 0) EnableTab_Implementation(EModelContentType::PropertiesInherited);

    RefreshGeospatialListUI();

    InheritedGeospatialContentItems.Empty();
    for (int32 i = 0; i < InheritedSTDBGeospatials.Num(); ++i)
    {
        TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
        Item->ContentType = EModelContentType::GeospatialInherited;
        Item->Index = i;
        Item->bIsInherited = true;
        Item->PropertyData = InheritedSTDBGeospatials[i];
        InheritedGeospatialContentItems.Add(Item);
    }
    if (InheritedGeospatialListViewSlate.IsValid()) InheritedGeospatialListViewSlate->RequestListRefresh();
    if (InheritedSTDBGeospatials.Num() > 0) EnableTab_Implementation(EModelContentType::GeospatialInherited);

    STDBRelationships.Empty();
    InheritedSTDBRelationships.Empty();
    USTDBFunctionLibrary::GetSTDBModelRelationships(Dtmi, STDBRelationships, InheritedSTDBRelationships, true, ConnectionName);

    RefreshRelationshipListUI();

    InheritedRelationshipContentItems.Empty();
    for (int32 i = 0; i < InheritedSTDBRelationships.Num(); ++i)
    {
        TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
        Item->ContentType = EModelContentType::RelationshipsInherited;
        Item->Index = i;
        Item->bIsInherited = true;
        Item->RelationshipData = InheritedSTDBRelationships[i];
        InheritedRelationshipContentItems.Add(Item);
    }
    if (InheritedRelationshipListViewSlate.IsValid()) InheritedRelationshipListViewSlate->RequestListRefresh();
    if (InheritedSTDBRelationships.Num() > 0) EnableTab_Implementation(EModelContentType::RelationshipsInherited);

    STDBComponents.Empty();
    InheritedSTDBComponents.Empty();
    USTDBFunctionLibrary::GetSTDBModelComponents(Dtmi, STDBComponents, InheritedSTDBComponents, true, ConnectionName);

    RefreshComponentListUI();

    InheritedComponentContentItems.Empty();
    for (int32 i = 0; i < InheritedSTDBComponents.Num(); ++i)
    {
        TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
        Item->ContentType = EModelContentType::ComponentsInherited;
        Item->Index = i;
        Item->bIsInherited = true;
        Item->ComponentData = InheritedSTDBComponents[i];
        InheritedComponentContentItems.Add(Item);
    }
    if (InheritedComponentListViewSlate.IsValid()) InheritedComponentListViewSlate->RequestListRefresh();
    if (InheritedSTDBComponents.Num() > 0) EnableTab_Implementation(EModelContentType::ComponentsInherited);

    STDBTelemetries.Empty();
    InheritedSTDBTelemetries.Empty();
    USTDBFunctionLibrary::GetSTDBModelTelemetry(Dtmi, STDBTelemetries, InheritedSTDBTelemetries, true, ConnectionName);

    RefreshTelemetryListUI();

    InheritedTelemetryContentItems.Empty();
    for (int32 i = 0; i < InheritedSTDBTelemetries.Num(); ++i)
    {
        TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
        Item->ContentType = EModelContentType::TelemetryInherited;
        Item->Index = i;
        Item->bIsInherited = true;
        Item->TelemetryData = InheritedSTDBTelemetries[i];
        InheritedTelemetryContentItems.Add(Item);
    }
    if (InheritedTelemetryListViewSlate.IsValid()) InheritedTelemetryListViewSlate->RequestListRefresh();
    if (InheritedSTDBTelemetries.Num() > 0) EnableTab_Implementation(EModelContentType::TelemetryInherited);

    if (!Dtmi.IsEmpty())
    {
        STDBModel.Interface.Dtmi = Dtmi;
        bIsNewSTDBModel = false;
    }

    bool bHasLocalContent = (STDBProperties.Num() > 0 || STDBRelationships.Num() > 0 || STDBComponents.Num() > 0 || STDBTelemetries.Num() > 0 || STDBGeospatials.Num() > 0);
    if (HorizontalBox_55 && bHasLocalContent) HorizontalBox_55->SetVisibility(ESlateVisibility::Visible);

    if (WidgetSwitcher)
    {
        if (STDBProperties.Num() > 0) { WidgetSwitcher->SetActiveWidgetIndex(0); ActiveLocalTabIndex = 0; }
        else if (STDBRelationships.Num() > 0) { WidgetSwitcher->SetActiveWidgetIndex(1); ActiveLocalTabIndex = 1; }
        else if (STDBComponents.Num() > 0) { WidgetSwitcher->SetActiveWidgetIndex(2); ActiveLocalTabIndex = 2; }
        else if (STDBTelemetries.Num() > 0) { WidgetSwitcher->SetActiveWidgetIndex(3); ActiveLocalTabIndex = 3; }
        else if (STDBGeospatials.Num() > 0) { WidgetSwitcher->SetActiveWidgetIndex(4); ActiveLocalTabIndex = 4; }
        HandleTabSwitchStyle(ActiveLocalTabIndex);
    }

    bool bHasInheritedContent = (InheritedSTDBProperties.Num() > 0 || InheritedSTDBRelationships.Num() > 0 || InheritedSTDBComponents.Num() > 0 || InheritedSTDBTelemetries.Num() > 0 || InheritedSTDBGeospatials.Num() > 0);
    if (HorizontalBox && bHasInheritedContent) HorizontalBox->SetVisibility(ESlateVisibility::Visible);

    if (WidgetSwitcherInherited)
    {
        if (InheritedSTDBProperties.Num() > 0) { WidgetSwitcherInherited->SetActiveWidgetIndex(0); ActiveInheritedTabIndex = 0; }
        else if (InheritedSTDBRelationships.Num() > 0) { WidgetSwitcherInherited->SetActiveWidgetIndex(1); ActiveInheritedTabIndex = 1; }
        else if (InheritedSTDBComponents.Num() > 0) { WidgetSwitcherInherited->SetActiveWidgetIndex(2); ActiveInheritedTabIndex = 2; }
        else if (InheritedSTDBTelemetries.Num() > 0) { WidgetSwitcherInherited->SetActiveWidgetIndex(3); ActiveInheritedTabIndex = 3; }
        else if (InheritedSTDBGeospatials.Num() > 0) { WidgetSwitcherInherited->SetActiveWidgetIndex(4); ActiveInheritedTabIndex = 4; }
        HandleInheritedTabSwitchStyle(ActiveInheritedTabIndex);
    }
}

bool UEditModelProgrammaticWidget::SaveModel()
{
    UpdateModelInternal();

    FString ConnName = CurrentConnectionName;
    if (ConnName.IsEmpty())
    {
        if (UTurboTwinSubsystem* TurboTwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
            ConnName = TurboTwinSubsystem->GetCurrentConnectionName();
    }
    if (ConnName.IsEmpty()) return false;

    USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>();
    if (!ConnectionManager) return false;

    UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(ConnName);
    if (!Conn) return false;

    if (bIsNewSTDBModel)
    {
        if (!Conn->Reducers->OnAddModel.IsAlreadyBound(this, &UEditModelProgrammaticWidget::OnAddModelHandler))
            Conn->Reducers->OnAddModel.AddDynamic(this, &UEditModelProgrammaticWidget::OnAddModelHandler);

        return USTDBFunctionLibrary::AddSTDBModel(STDBModel, ConnName);
    }
    else
    {
        if (!Conn->Reducers->OnUpdateModel.IsAlreadyBound(this, &UEditModelProgrammaticWidget::OnUpdateModelHandler))
            Conn->Reducers->OnUpdateModel.AddDynamic(this, &UEditModelProgrammaticWidget::OnUpdateModelHandler);

        return USTDBFunctionLibrary::UpdateSTDBModel(STDBModel, ConnName);
    }
}

void UEditModelProgrammaticWidget::UpdateModelInternal()
{
    if (ID_Edit) STDBModel.Interface.Dtmi = ID_Edit->GetText().ToString();
    if (Extends_Edit)
    {
        FString ExtendsStr = Extends_Edit->GetText().ToString();
        STDBModel.Interface.ExtendsDtmis.Empty();
        if (!ExtendsStr.IsEmpty()) STDBModel.Interface.ExtendsDtmis.Add(ExtendsStr);
    }
    if (DisplayName_Edit)
    {
        FString DisplayNameStr = DisplayName_Edit->GetText().ToString();
        bool bFoundEn = false;
        for (FTTcStringMapType& Entry : STDBModel.Interface.DisplayName.Entries)
        {
            if (Entry.Key == TEXT("en")) { Entry.Value = DisplayNameStr; bFoundEn = true; break; }
        }
        if (!bFoundEn && !DisplayNameStr.IsEmpty())
        {
            FTTcStringMapType NewEntry; NewEntry.Key = TEXT("en"); NewEntry.Value = DisplayNameStr;
            STDBModel.Interface.DisplayName.Entries.Add(NewEntry);
        }
    }
    if (STDBModel.Interface.Context.IsEmpty()) STDBModel.Interface.Context = TEXT("dtmi:dtdl:context;4");

    STDBModel.Properties.Empty();
    for (const FTTcDtdlPropertyType& PropRef : STDBProperties)
    {
        FTTcDtdlPropertyDataType PropData;
        PropData.Name = PropRef.Name; PropData.Schema = PropRef.Schema; PropData.Writable = PropRef.Writable;
        PropData.DisplayName = PropRef.DisplayName; PropData.Comment = PropRef.Comment; PropData.Description = PropRef.Description;
        STDBModel.Properties.Add(PropData);
    }
    for (const FTTcDtdlPropertyType& GeoRef : STDBGeospatials)
    {
        FTTcDtdlPropertyDataType PropData;
        PropData.Name = GeoRef.Name; PropData.Schema = GeoRef.Schema; PropData.Writable = GeoRef.Writable;
        PropData.DisplayName = GeoRef.DisplayName; PropData.Comment = GeoRef.Comment; PropData.Description = GeoRef.Description;
        STDBModel.Properties.Add(PropData);
    }

    STDBModel.Telemetries.Empty();
    for (const FTTcDtdlTelemetryType& TelRef : STDBTelemetries)
    {
        FTTcDtdlTelemetryDataType TelData;
        TelData.Name = TelRef.Name; TelData.Schema = TelRef.Schema; TelData.DisplayName = TelRef.DisplayName;
        TelData.Comment = TelRef.Comment; TelData.Description = TelRef.Description;
        STDBModel.Telemetries.Add(TelData);
    }

    STDBModel.Relationships.Empty();
    for (const FTTcDtdlRelationshipType& RelRef : STDBRelationships)
    {
        FTTcDtdlRelationshipDataType RelData;
        RelData.Name = RelRef.Name; RelData.TargetDtmi = RelRef.TargetDtmi; RelData.Writable = RelRef.Writable;
        RelData.MaxMultiplicity = RelRef.MaxMultiplicity; RelData.DisplayName = RelRef.DisplayName;
        RelData.Comment = RelRef.Comment; RelData.Description = RelRef.Description;
        STDBModel.Relationships.Add(RelData);
    }

    STDBModel.Components.Empty();
    for (const FTTcDtdlComponentType& CompRef : STDBComponents)
    {
        FTTcDtdlComponentDataType CompData;
        CompData.Name = CompRef.Name; CompData.SchemaDtmi = CompRef.SchemaDtmi; CompData.DisplayName = CompRef.DisplayName;
        CompData.Comment = CompRef.Comment; CompData.Description = CompRef.Description;
        STDBModel.Components.Add(CompData);
    }
}

void UEditModelProgrammaticWidget::AddPropertyToModel(const FTTcDtdlPropertyType& Property)
{
    STDBProperties.Add(Property);
    RefreshPropertyListUI();
}

void UEditModelProgrammaticWidget::AddTelemetryToModel(const FTTcDtdlTelemetryType& Telemetry)
{
    STDBTelemetries.Add(Telemetry);
    RefreshTelemetryListUI();
}

void UEditModelProgrammaticWidget::AddRelationshipToModel(const FTTcDtdlRelationshipType& Relationship)
{
    STDBRelationships.Add(Relationship);
    RefreshRelationshipListUI();
}

void UEditModelProgrammaticWidget::AddComponentToModel(const FTTcDtdlComponentType& Component)
{
    STDBComponents.Add(Component);
    RefreshComponentListUI();
}

void UEditModelProgrammaticWidget::SetModelEditable()
{
    if (ModelMode == EContentWidgetMode::Add)
    {
        if (ID_Edit) ID_Edit->SetIsReadOnly(false);
        if (ExtendsSelect) ExtendsSelect->SetIsEnabled(true);
        if (ExtendsClear) ExtendsClear->SetIsEnabled(true);
        if (AddModelComboButton.IsValid()) AddModelComboButton->SetEnabled(true);
    }
    else if (ModelMode == EContentWidgetMode::Edit)
    {
        if (ID_Edit) ID_Edit->SetIsReadOnly(true);
        if (ExtendsSelect) ExtendsSelect->SetIsEnabled(false);
        if (ExtendsClear) ExtendsClear->SetIsEnabled(false);
        if (AddModelComboButton.IsValid()) AddModelComboButton->SetEnabled(false);
    }
}

void UEditModelProgrammaticWidget::SetModelMode(EContentWidgetMode InMode)
{
    ModelMode = InMode;

    // Update the ParametersLabel based on the mode
    if (ParametersLabel)
    {
        if (InMode == EContentWidgetMode::Add)
        {
            ParametersLabel->SetText(FText::FromString(TEXT("Add Model")));
        }
        else
        {
            ParametersLabel->SetText(FText::FromString(TEXT("Edit Model")));
        }
    }

    switch (InMode)
    {
    case EContentWidgetMode::Add:
        if (ID_Edit) ID_Edit->SetIsReadOnly(false);
        if (ExtendsSelect) ExtendsSelect->SetIsEnabled(true);
        if (ExtendsClear) ExtendsClear->SetIsEnabled(true);
        if (DisplayName_Edit) DisplayName_Edit->SetIsReadOnly(false);
        if (AddModelComboButton.IsValid()) AddModelComboButton->SetEnabled(true);
        break;
    case EContentWidgetMode::Edit:
        if (ID_Edit) ID_Edit->SetIsReadOnly(true);
        if (ExtendsSelect) ExtendsSelect->SetIsEnabled(false);
        if (ExtendsClear) ExtendsClear->SetIsEnabled(false);
        if (DisplayName_Edit) DisplayName_Edit->SetIsReadOnly(false);
        if (AddModelComboButton.IsValid()) AddModelComboButton->SetEnabled(false);
        break;
    case EContentWidgetMode::ReadOnly:
        if (ID_Edit) ID_Edit->SetIsReadOnly(true);
        if (ExtendsSelect) ExtendsSelect->SetIsEnabled(false);
        if (ExtendsClear) ExtendsClear->SetIsEnabled(false);
        if (DisplayName_Edit) DisplayName_Edit->SetIsReadOnly(true);
        if (SaveModelButton) SaveModelButton->SetVisibility(ESlateVisibility::Collapsed);
        if (AddModelComboButton.IsValid()) AddModelComboButton->SetEnabled(false);
        break;
    }

    // Force lists to redraw in order to enforce the conditional Edit/Delete UI button constraints
    if (PropertyListViewSlate.IsValid()) PropertyListViewSlate->RequestListRefresh();
    if (RelationshipListViewSlate.IsValid()) RelationshipListViewSlate->RequestListRefresh();
    if (ComponentListViewSlate.IsValid()) ComponentListViewSlate->RequestListRefresh();
    if (TelemetryListViewSlate.IsValid()) TelemetryListViewSlate->RequestListRefresh();
    if (GeospatialListViewSlate.IsValid()) GeospatialListViewSlate->RequestListRefresh();
}

void UEditModelProgrammaticWidget::HandlePropertyEditButtonClicked(const FTTcDtdlPropertyType& PropertyRef, int32 Index, EModelContentType ContentTypeSubtype)
{
    EContentWidgetMode ContentMode = (ModelMode == EContentWidgetMode::Add) ? EContentWidgetMode::Add : EContentWidgetMode::Edit;

    if (ContentTypeSubtype == EModelContentType::Properties || ContentTypeSubtype == EModelContentType::PropertiesInherited)
    {
        if (WBP_EditContent)
        {
            EditingPropertyIndex = Index;
            WBP_EditContent->FillPropertyParameters(PropertyRef, Index);
            WBP_EditContent->SetIsNew(false);
            WBP_EditContent->SetWidgetMode(ContentMode);
            WBP_EditContent->SetVisibility(ESlateVisibility::Visible);
        }
    }
    else if (ContentTypeSubtype == EModelContentType::Telemetry || ContentTypeSubtype == EModelContentType::TelemetryInherited)
    {
        if (WBP_EditContent)
        {
            EditingTelemetryIndex = Index;
            // Unified widget expects property-typed data for telemetry UI; convert telemetry -> property
            FTTcDtdlPropertyType TelemetryAsProperty;
            TelemetryAsProperty.Id = PropertyRef.Id;
            TelemetryAsProperty.ParentDtmi = PropertyRef.ParentDtmi;
            TelemetryAsProperty.Name = PropertyRef.Name;
            TelemetryAsProperty.Schema = PropertyRef.Schema;
            TelemetryAsProperty.DisplayName = PropertyRef.DisplayName;
            TelemetryAsProperty.Comment = PropertyRef.Comment;
            TelemetryAsProperty.Description = PropertyRef.Description;
            WBP_EditContent->FillTelemetryParameters(TelemetryAsProperty, Index);
            WBP_EditContent->SetIsNew(false);
            WBP_EditContent->SetWidgetMode(ContentMode);
            WBP_EditContent->SetVisibility(ESlateVisibility::Visible);
        }
    }
    else if (ContentTypeSubtype == EModelContentType::Geospatial || ContentTypeSubtype == EModelContentType::GeospatialInherited)
    {
        if (WBP_EditContent)
        {
            WBP_EditContent->FillGeospatialParameters(PropertyRef, Index);
            WBP_EditContent->SetIsNew(false);
            WBP_EditContent->SetWidgetMode(ContentMode);
            WBP_EditContent->SetVisibility(ESlateVisibility::Visible);
        }
    }
}

void UEditModelProgrammaticWidget::HandleComponentEditButtonClicked(const FTTcDtdlComponentType& ComponentRef, int32 Index)
{
    EContentWidgetMode ContentMode = (ModelMode == EContentWidgetMode::Add) ? EContentWidgetMode::Add : EContentWidgetMode::Edit;
    if (WBP_EditContent)
    {
        EditingComponentIndex = Index;
        WBP_EditContent->FillComponentParameters(ComponentRef, Index);
        WBP_EditContent->SetIsNew(false);
        WBP_EditContent->SetWidgetMode(ContentMode);
        WBP_EditContent->SetVisibility(ESlateVisibility::Visible);
    }
}

void UEditModelProgrammaticWidget::HandleRelationshipEditButtonClicked(const FTTcDtdlRelationshipType& RelationshipRef, int32 Index)
{
    EContentWidgetMode ContentMode = (ModelMode == EContentWidgetMode::Add) ? EContentWidgetMode::Add : EContentWidgetMode::Edit;
    if (WBP_EditContent)
    {
        EditingRelationshipIndex = Index;
        WBP_EditContent->FillRelationshipParameters(RelationshipRef, Index);
        WBP_EditContent->SetIsNew(false);
        WBP_EditContent->SetWidgetMode(ContentMode);
        WBP_EditContent->SetVisibility(ESlateVisibility::Visible);
    }
}

void UEditModelProgrammaticWidget::HandlePropertyDeleteButtonClicked(int32 Index)
{
    if (Index >= 0 && Index < STDBProperties.Num()) { STDBProperties.RemoveAt(Index); RefreshPropertyListUI(); }
}

void UEditModelProgrammaticWidget::HandleTelemetryDeleteButtonClicked(int32 Index)
{
    if (Index >= 0 && Index < STDBTelemetries.Num()) { STDBTelemetries.RemoveAt(Index); RefreshTelemetryListUI(); }
}

void UEditModelProgrammaticWidget::HandleGeospatialDeleteButtonClicked(int32 Index)
{
    if (Index >= 0 && Index < STDBGeospatials.Num()) { STDBGeospatials.RemoveAt(Index); RefreshGeospatialListUI(); }
}

void UEditModelProgrammaticWidget::HandleRelationshipDeleteButtonClicked(int32 Index)
{
    if (Index >= 0 && Index < STDBRelationships.Num()) { STDBRelationships.RemoveAt(Index); RefreshRelationshipListUI(); }
}

void UEditModelProgrammaticWidget::HandleComponentDeleteButtonClicked(int32 Index)
{
    if (Index >= 0 && Index < STDBComponents.Num()) { STDBComponents.RemoveAt(Index); RefreshComponentListUI(); }
}

void UEditModelProgrammaticWidget::RefreshPropertyListUI()
{
    PropertyContentItems.Empty();
    for (int32 i = 0; i < STDBProperties.Num(); ++i)
    {
        TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
        Item->ContentType = EModelContentType::Properties;
        Item->Index = i;
        Item->bIsInherited = false;
        Item->PropertyData = STDBProperties[i];
        PropertyContentItems.Add(Item);
    }

    if (PropertyListViewSlate.IsValid()) PropertyListViewSlate->RequestListRefresh();

    if (STDBProperties.Num() > 0)
    {
        EnableTab_Implementation(EModelContentType::Properties);
    }
    else if (PropertiesTabButton)
    {
        PropertiesTabButton->SetVisibility(ESlateVisibility::Collapsed);
        SwitchToFirstVisibleLocalTab();
    }
}

void UEditModelProgrammaticWidget::RefreshTelemetryListUI()
{
    TelemetryContentItems.Empty();
    for (int32 i = 0; i < STDBTelemetries.Num(); ++i)
    {
        TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
        Item->ContentType = EModelContentType::Telemetry;
        Item->Index = i;
        Item->bIsInherited = false;
        Item->TelemetryData = STDBTelemetries[i];
        TelemetryContentItems.Add(Item);
    }

    if (TelemetryListViewSlate.IsValid()) TelemetryListViewSlate->RequestListRefresh();

    if (STDBTelemetries.Num() > 0)
    {
        EnableTab_Implementation(EModelContentType::Telemetry);
    }
    else if (TelemetryTabButton)
    {
        TelemetryTabButton->SetVisibility(ESlateVisibility::Collapsed);
        SwitchToFirstVisibleLocalTab();
    }
}

void UEditModelProgrammaticWidget::RefreshGeospatialListUI()
{
    GeospatialContentItems.Empty();
    for (int32 i = 0; i < STDBGeospatials.Num(); ++i)
    {
        TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
        Item->ContentType = EModelContentType::Geospatial;
        Item->Index = i;
        Item->bIsInherited = false;
        Item->PropertyData = STDBGeospatials[i];
        GeospatialContentItems.Add(Item);
    }

    if (GeospatialListViewSlate.IsValid()) GeospatialListViewSlate->RequestListRefresh();

    if (STDBGeospatials.Num() > 0)
    {
        EnableTab_Implementation(EModelContentType::Geospatial);
    }
    else if (GeospatialTabButton)
    {
        GeospatialTabButton->SetVisibility(ESlateVisibility::Collapsed);
        SwitchToFirstVisibleLocalTab();
    }
}

void UEditModelProgrammaticWidget::RefreshRelationshipListUI()
{
    RelationshipContentItems.Empty();
    for (int32 i = 0; i < STDBRelationships.Num(); ++i)
    {
        TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
        Item->ContentType = EModelContentType::Relationships;
        Item->Index = i;
        Item->bIsInherited = false;
        Item->RelationshipData = STDBRelationships[i];
        RelationshipContentItems.Add(Item);
    }

    if (RelationshipListViewSlate.IsValid()) RelationshipListViewSlate->RequestListRefresh();

    if (STDBRelationships.Num() > 0)
    {
        EnableTab_Implementation(EModelContentType::Relationships);
    }
    else if (RelationshipsTabButton)
    {
        RelationshipsTabButton->SetVisibility(ESlateVisibility::Collapsed);
        SwitchToFirstVisibleLocalTab();
    }
}

void UEditModelProgrammaticWidget::RefreshComponentListUI()
{
    ComponentContentItems.Empty();
    for (int32 i = 0; i < STDBComponents.Num(); ++i)
    {
        TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
        Item->ContentType = EModelContentType::Components;
        Item->Index = i;
        Item->bIsInherited = false;
        Item->ComponentData = STDBComponents[i];
        ComponentContentItems.Add(Item);
    }

    if (ComponentListViewSlate.IsValid()) ComponentListViewSlate->RequestListRefresh();

    if (STDBComponents.Num() > 0)
    {
        EnableTab_Implementation(EModelContentType::Components);
    }
    else if (ComponentsTabButton)
    {
        ComponentsTabButton->SetVisibility(ESlateVisibility::Collapsed);
        SwitchToFirstVisibleLocalTab();
    }
}

void UEditModelProgrammaticWidget::SwitchToFirstVisibleLocalTab()
{
    if (!WidgetSwitcher) return;

    if (STDBProperties.Num() > 0) { WidgetSwitcher->SetActiveWidgetIndex(0); ActiveLocalTabIndex = 0; HandleTabSwitchStyle(0); }
    else if (STDBRelationships.Num() > 0) { WidgetSwitcher->SetActiveWidgetIndex(1); ActiveLocalTabIndex = 1; HandleTabSwitchStyle(1); }
    else if (STDBComponents.Num() > 0) { WidgetSwitcher->SetActiveWidgetIndex(2); ActiveLocalTabIndex = 2; HandleTabSwitchStyle(2); }
    else if (STDBTelemetries.Num() > 0) { WidgetSwitcher->SetActiveWidgetIndex(3); ActiveLocalTabIndex = 3; HandleTabSwitchStyle(3); }
    else if (STDBGeospatials.Num() > 0) { WidgetSwitcher->SetActiveWidgetIndex(4); ActiveLocalTabIndex = 4; HandleTabSwitchStyle(4); }
}

// ============================================
// Shared Content Row Generator for SListViews
// ============================================

TSharedRef<ITableRow> UEditModelProgrammaticWidget::GenerateContentListRow(TSharedPtr<FModelContentItem> Item, const TSharedRef<STableViewBase>& OwnerTable)
{
    if (!Item.IsValid())
    {
        return SNew(STableRow<TSharedPtr<FModelContentItem>>, OwnerTable)[SNew(STextBlock).Text(FText::FromString(TEXT("Invalid Item")))];
    }

    auto GetDisplayTextFromSchema = [Item](EModelContentType ContentType) -> FString
        {
            switch (ContentType)
            {
            case EModelContentType::Properties: case EModelContentType::PropertiesInherited:
            case EModelContentType::Geospatial: case EModelContentType::GeospatialInherited:
                if (Item->PropertyData.DisplayName.Entries.Num() > 0 && !Item->PropertyData.DisplayName.Entries[0].Value.IsEmpty())
                    return Item->PropertyData.DisplayName.Entries[0].Value;
                return !Item->PropertyData.Name.IsEmpty() ? Item->PropertyData.Name : TEXT("Unnamed Property/Geospatial");

            case EModelContentType::Components: case EModelContentType::ComponentsInherited:
                if (Item->ComponentData.DisplayName.Entries.Num() > 0 && !Item->ComponentData.DisplayName.Entries[0].Value.IsEmpty())
                    return Item->ComponentData.DisplayName.Entries[0].Value;
                return !Item->ComponentData.Name.IsEmpty() ? Item->ComponentData.Name : TEXT("Unnamed Component");

            case EModelContentType::Telemetry: case EModelContentType::TelemetryInherited:
                if (Item->TelemetryData.DisplayName.Entries.Num() > 0 && !Item->TelemetryData.DisplayName.Entries[0].Value.IsEmpty())
                    return Item->TelemetryData.DisplayName.Entries[0].Value;
                return !Item->TelemetryData.Name.IsEmpty() ? Item->TelemetryData.Name : TEXT("Unnamed Telemetry");

            case EModelContentType::Relationships: case EModelContentType::RelationshipsInherited:
                if (Item->RelationshipData.DisplayName.Entries.Num() > 0 && !Item->RelationshipData.DisplayName.Entries[0].Value.IsEmpty())
                    return Item->RelationshipData.DisplayName.Entries[0].Value;
                return !Item->RelationshipData.Name.IsEmpty() ? Item->RelationshipData.Name : TEXT("Unnamed Relationship");

            default:
                return TEXT("Unknown");
            }
        };

    auto GetStringFromSchema = [](FTTcSchemaValueType Schema) -> FString
        {
            switch (Schema.Tag)
            {
            case ETTcSchemaValueTag::Primitive:
            {
                switch (Schema.GetAsPrimitive())
                {
                case ETTcPrimitiveSchemaTypeType::Boolean: return TEXT("Boolean");
                case ETTcPrimitiveSchemaTypeType::Byte: return TEXT("Byte");
                case ETTcPrimitiveSchemaTypeType::Bytes: return TEXT("Bytes");
                case ETTcPrimitiveSchemaTypeType::Date: return TEXT("Date");
                case ETTcPrimitiveSchemaTypeType::DateTime: return TEXT("DateTime");
                case ETTcPrimitiveSchemaTypeType::Decimal: return TEXT("Decimal");
                case ETTcPrimitiveSchemaTypeType::Double: return TEXT("Double");
                case ETTcPrimitiveSchemaTypeType::Duration: return TEXT("Duration");
                case ETTcPrimitiveSchemaTypeType::Float: return TEXT("Float");
                case ETTcPrimitiveSchemaTypeType::Integer: return TEXT("Integer");
                case ETTcPrimitiveSchemaTypeType::Long: return TEXT("Long");
                case ETTcPrimitiveSchemaTypeType::Short: return TEXT("Short");
                case ETTcPrimitiveSchemaTypeType::String: return TEXT("String");
                case ETTcPrimitiveSchemaTypeType::Time: return TEXT("Time");
                default: return TEXT("Primitive");
                }
            }
            case ETTcSchemaValueTag::Array:
            {
                FString ElemStr;
                switch (Schema.GetAsArray())
                {
                case ETTcPrimitiveSchemaTypeType::Boolean: ElemStr = TEXT("Boolean"); break;
                case ETTcPrimitiveSchemaTypeType::Double: ElemStr = TEXT("Double"); break;
                case ETTcPrimitiveSchemaTypeType::Float: ElemStr = TEXT("Float"); break;
                case ETTcPrimitiveSchemaTypeType::Integer: ElemStr = TEXT("Integer"); break;
                case ETTcPrimitiveSchemaTypeType::Long: ElemStr = TEXT("Long"); break;
                case ETTcPrimitiveSchemaTypeType::String: ElemStr = TEXT("String"); break;
                default: ElemStr = TEXT("?"); break;
                }
                return FString::Printf(TEXT("Array<%s>"), *ElemStr);
            }
            case ETTcSchemaValueTag::Map: return TEXT("Map");
            case ETTcSchemaValueTag::Enum: return TEXT("Enum");
            case ETTcSchemaValueTag::Object: return TEXT("Object");
            case ETTcSchemaValueTag::Geospatial: return TEXT("Geospatial");
            case ETTcSchemaValueTag::ScaledDecimal: return TEXT("ScaledDecimal");
            default: return TEXT("Unknown");
            }
        };

    FString DisplayText = GetDisplayTextFromSchema(Item->ContentType);
    FString SchemaValue;

    switch (Item->ContentType)
    {
    case EModelContentType::Properties: case EModelContentType::PropertiesInherited:
    case EModelContentType::Geospatial: case EModelContentType::GeospatialInherited:
        SchemaValue = GetStringFromSchema(Item->PropertyData.Schema); break;
    case EModelContentType::Components: case EModelContentType::ComponentsInherited:
        SchemaValue = Item->ComponentData.SchemaDtmi; break;
    case EModelContentType::Telemetry: case EModelContentType::TelemetryInherited:
        SchemaValue = GetStringFromSchema(Item->TelemetryData.Schema); break;
    case EModelContentType::Relationships: case EModelContentType::RelationshipsInherited:
        SchemaValue = Item->RelationshipData.TargetDtmi;
        if (SchemaValue.IsEmpty()) SchemaValue = TEXT("None (Any)"); // Fallback if no target is set
        break;
    default: SchemaValue = TEXT("Unknown"); break;
    }

    TWeakObjectPtr<UEditModelProgrammaticWidget> WeakThis(this);

    // Enforce interactive state visibility
    bool bCanEdit = false;
    bool bCanDelete = false;

    if (!Item->bIsInherited)
    {
        if (ModelMode == EContentWidgetMode::Add) { bCanEdit = true; bCanDelete = true; }
        else if (ModelMode == EContentWidgetMode::Edit) { bCanEdit = true; bCanDelete = false; }
    }

    // Initialize the row first so we can capture a WeakPtr to it for the hover checks
    TSharedPtr<STableRow<TSharedPtr<FModelContentItem>>> RowWidget;
    SAssignNew(RowWidget, STableRow<TSharedPtr<FModelContentItem>>, OwnerTable);

    // Capture weak pointer to avoid cyclic references
    TWeakPtr<STableRow<TSharedPtr<FModelContentItem>>> WeakRow = RowWidget;

    // Inject the content into the row
    RowWidget->SetContent(
        SNew(SBorder)
        .BorderBackgroundColor(Item->Index % 2 == 0 ? FLinearColor(1.f, 1.f, 1.f, 0.03f) : FLinearColor(0.f, 0.f, 0.f, 0.03f))
        .BorderImage(&CustomSlateStyles::_WhiteBrush())
        .Padding(0.f)
        [
            SNew(SHorizontalBox)
                + SHorizontalBox::Slot()
                .Padding(0.f)
                .VAlign(VAlign_Center)
                .FillWidth(1.f)
                [
                    SNew(SBorder)
                        .BorderBackgroundColor(FLinearColor(1.f, 1.f, 1.f, 0.03f))
                        .BorderImage(&CustomSlateStyles::_WhiteBrush())
                        .Padding(FMargin(6.f))
                        [
                            SNew(STextBlock)
                                .Text(FText::FromString(DisplayText))
                                .ToolTipText(FText::FromString(DisplayText))
                                .Font(CustomSlateStyles::_LabelFont8())
                                .Clipping(EWidgetClipping::ClipToBounds)
                                .OverflowPolicy(ETextOverflowPolicy::Ellipsis)
                        ]
                ]
            + SHorizontalBox::Slot()
                .Padding(0.f)
                .VAlign(VAlign_Center)
                .FillWidth(1.f)
                [
                    SNew(SBox)
                        .Padding(FMargin(6.f))
                        [
                            SNew(STextBlock)
                                .Text(FText::FromString(SchemaValue))
                                .ToolTipText(FText::FromString(SchemaValue))
                                .Font(CustomSlateStyles::_LabelFont8())
                                .Clipping(EWidgetClipping::ClipToBounds)
                                .OverflowPolicy(ETextOverflowPolicy::Ellipsis)
                        ]
                ]
            + SHorizontalBox::Slot()
                .AutoWidth()
                .VAlign(VAlign_Fill)
                .Padding(FMargin(2.f, 0.f))
                [
                    SNew(SButton)
                        .ToolTipText(FText::FromString(TEXT("Edit")))
                        .ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
                        .Visibility_Lambda([WeakRow, bCanEdit]() -> EVisibility {
                        if (!bCanEdit) return EVisibility::Collapsed;
                        TSharedPtr<STableRow<TSharedPtr<FModelContentItem>>> PinnedRow = WeakRow.Pin();
                        return (PinnedRow.IsValid() && PinnedRow->IsHovered()) ? EVisibility::Visible : EVisibility::Hidden;
                            })
                        .OnClicked_Lambda([WeakThis, Item]()
                            {
                                if (WeakThis.IsValid())
                                {
                                    switch (Item->ContentType)
                                    {
                                    case EModelContentType::Properties: case EModelContentType::PropertiesInherited:
                                    case EModelContentType::Geospatial: case EModelContentType::GeospatialInherited:
                                        WeakThis->HandlePropertyEditButtonClicked(Item->PropertyData, Item->Index, Item->ContentType); break;
                                    case EModelContentType::Components: case EModelContentType::ComponentsInherited:
                                        WeakThis->HandleComponentEditButtonClicked(Item->ComponentData, Item->Index); break;
                                    case EModelContentType::Relationships: case EModelContentType::RelationshipsInherited:
                                        WeakThis->HandleRelationshipEditButtonClicked(Item->RelationshipData, Item->Index); break;
                                    case EModelContentType::Telemetry: case EModelContentType::TelemetryInherited:
                                        FTTcDtdlPropertyType DummyProp;
                                        DummyProp.Id = Item->TelemetryData.Id; DummyProp.Name = Item->TelemetryData.Name;
                                        DummyProp.ParentDtmi = Item->TelemetryData.ParentDtmi; DummyProp.Schema = Item->TelemetryData.Schema;
                                        DummyProp.DisplayName = Item->TelemetryData.DisplayName; DummyProp.Comment = Item->TelemetryData.Comment;
                                        DummyProp.Description = Item->TelemetryData.Description;
                                        WeakThis->HandlePropertyEditButtonClicked(DummyProp, Item->Index, Item->ContentType); break;
                                    }
                                }
                                return FReply::Handled();
                            })
                        [
                            SNew(SBox)
                                .VAlign(VAlign_Center)
                                .HAlign(HAlign_Center)
                                [
                                    SNew(SImage)
                                        .Image(TurboTwinIcons::Action::Edit())
                                        .DesiredSizeOverride(FVector2D(12.f, 12.f))
                                ]
                        ]
                ]
            + SHorizontalBox::Slot()
                .AutoWidth()
                .VAlign(VAlign_Fill)
                .Padding(FMargin(2.f, 0.f))
                [
                    SNew(SButton)
                        .ToolTipText(FText::FromString(TEXT("Delete")))
                        .ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
                        .Visibility_Lambda([WeakRow, bCanDelete]() -> EVisibility {
                        if (!bCanDelete) return EVisibility::Collapsed;
                        TSharedPtr<STableRow<TSharedPtr<FModelContentItem>>> PinnedRow = WeakRow.Pin();
                        return (PinnedRow.IsValid() && PinnedRow->IsHovered()) ? EVisibility::Visible : EVisibility::Hidden;
                            })
                        .OnClicked_Lambda([WeakThis, Item]()
                            {
                                if (WeakThis.IsValid())
                                {
                                    switch (Item->ContentType)
                                    {
                                    case EModelContentType::Properties: WeakThis->HandlePropertyDeleteButtonClicked(Item->Index); break;
                                    case EModelContentType::Components: WeakThis->HandleComponentDeleteButtonClicked(Item->Index); break;
                                    case EModelContentType::Relationships: WeakThis->HandleRelationshipDeleteButtonClicked(Item->Index); break;
                                    case EModelContentType::Telemetry: WeakThis->HandleTelemetryDeleteButtonClicked(Item->Index); break;
                                    case EModelContentType::Geospatial: WeakThis->HandleGeospatialDeleteButtonClicked(Item->Index); break;
                                    default: break;
                                    }
                                }
                                return FReply::Handled();
                            })
                        [
                            SNew(SBox)
                                .VAlign(VAlign_Center)
                                .HAlign(HAlign_Center)
                                [
                                    SNew(SImage)
                                        .Image(TurboTwinIcons::Action::Delete())
                                        .ColorAndOpacity(CustomSlateStyles::_Red)
                                        .DesiredSizeOverride(FVector2D(12.f, 12.f))
                                ]
                        ]
                ]
        ]
    );

    return RowWidget.ToSharedRef();
}

// ============================================
// Data Population Bridge (Base Class -> Slate List)
// ============================================

void UEditModelProgrammaticWidget::AddPropertyToList_Implementation(const FTTcDtdlPropertyType& PropertyRef, int32 Index, const UScrollBox* ListRef, bool bIsInherited)
{
    TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
    Item->Index = Index;
    Item->bIsInherited = bIsInherited;
    Item->PropertyData = PropertyRef;

    // Route to Geospatial or Property list based on schema
    if (PropertyRef.Schema.IsGeospatial())
    {
        Item->ContentType = bIsInherited ? EModelContentType::GeospatialInherited : EModelContentType::Geospatial;
        if (bIsInherited)
        {
            InheritedSTDBGeospatials.Add(PropertyRef);
            InheritedGeospatialContentItems.Add(Item);
            if (InheritedGeospatialListViewSlate.IsValid()) InheritedGeospatialListViewSlate->RequestListRefresh();
        }
        else
        {
            STDBGeospatials.Add(PropertyRef);
            GeospatialContentItems.Add(Item);
            if (GeospatialListViewSlate.IsValid()) GeospatialListViewSlate->RequestListRefresh();
        }
    }
    else
    {
        Item->ContentType = bIsInherited ? EModelContentType::PropertiesInherited : EModelContentType::Properties;
        if (bIsInherited)
        {
            InheritedSTDBProperties.Add(PropertyRef);
            InheritedPropertyContentItems.Add(Item);
            if (InheritedPropertyListViewSlate.IsValid()) InheritedPropertyListViewSlate->RequestListRefresh();
        }
        else
        {
            STDBProperties.Add(PropertyRef);
            PropertyContentItems.Add(Item);
            if (PropertyListViewSlate.IsValid()) PropertyListViewSlate->RequestListRefresh();
        }
    }
}

void UEditModelProgrammaticWidget::AddRelationshipToList_Implementation(const FTTcDtdlRelationshipType& RelationshipRef, int32 Index, const UScrollBox* ListRef, bool bIsInherited)
{
    AddSTDBRelationshipToListInternal(RelationshipRef, Index, const_cast<UScrollBox*>(ListRef), bIsInherited);
}

void UEditModelProgrammaticWidget::AddComponentToList_Implementation(const FTTcDtdlComponentType& ComponentRef, int32 Index, const UScrollBox* ListRef, bool bIsInherited)
{
    AddSTDBComponentToListInternal(ComponentRef, Index, const_cast<UScrollBox*>(ListRef), bIsInherited);
}

void UEditModelProgrammaticWidget::AddTelemetryToList_Implementation(const FTTcDtdlTelemetryType& TelemetryRef, int32 Index, const UScrollBox* ListRef, bool bIsInherited)
{
    AddSTDBTelemetryToListInternal(TelemetryRef, Index, const_cast<UScrollBox*>(ListRef), bIsInherited);
}

void UEditModelProgrammaticWidget::AddSTDBTelemetryToListInternal(const FTTcDtdlTelemetryType& TelemetryRef, int32 Index, UScrollBox* ListRef, bool bIsInherited)
{
    TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
    Item->Index = Index;
    Item->bIsInherited = bIsInherited;
    Item->ContentType = bIsInherited ? EModelContentType::TelemetryInherited : EModelContentType::Telemetry;
    Item->TelemetryData = TelemetryRef;

    if (bIsInherited)
    {
        InheritedSTDBTelemetries.Add(TelemetryRef);
        InheritedTelemetryContentItems.Add(Item);
        if (InheritedTelemetryListViewSlate.IsValid()) InheritedTelemetryListViewSlate->RequestListRefresh();
    }
    else
    {
        STDBTelemetries.Add(TelemetryRef);
        TelemetryContentItems.Add(Item);
        if (TelemetryListViewSlate.IsValid()) TelemetryListViewSlate->RequestListRefresh();
    }
}

void UEditModelProgrammaticWidget::AddSTDBRelationshipToListInternal(const FTTcDtdlRelationshipType& RelationshipRef, int32 Index, UScrollBox* ListRef, bool bIsInherited)
{
    TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
    Item->Index = Index;
    Item->bIsInherited = bIsInherited;
    Item->ContentType = bIsInherited ? EModelContentType::RelationshipsInherited : EModelContentType::Relationships;
    Item->RelationshipData = RelationshipRef;

    if (bIsInherited)
    {
        InheritedSTDBRelationships.Add(RelationshipRef);
        InheritedRelationshipContentItems.Add(Item);
        if (InheritedRelationshipListViewSlate.IsValid()) InheritedRelationshipListViewSlate->RequestListRefresh();
    }
    else
    {
        STDBRelationships.Add(RelationshipRef);
        RelationshipContentItems.Add(Item);
        if (RelationshipListViewSlate.IsValid()) RelationshipListViewSlate->RequestListRefresh();
    }
}

void UEditModelProgrammaticWidget::AddSTDBComponentToListInternal(const FTTcDtdlComponentType& ComponentRef, int32 Index, UScrollBox* ListRef, bool bIsInherited)
{
    TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
    Item->Index = Index;
    Item->bIsInherited = bIsInherited;
    Item->ContentType = bIsInherited ? EModelContentType::ComponentsInherited : EModelContentType::Components;
    Item->ComponentData = ComponentRef;

    if (bIsInherited)
    {
        InheritedSTDBComponents.Add(ComponentRef);
        InheritedComponentContentItems.Add(Item);
        if (InheritedComponentListViewSlate.IsValid()) InheritedComponentListViewSlate->RequestListRefresh();
    }
    else
    {
        STDBComponents.Add(ComponentRef);
        ComponentContentItems.Add(Item);
        if (ComponentListViewSlate.IsValid()) ComponentListViewSlate->RequestListRefresh();
    }
}

void UEditModelProgrammaticWidget::AddSTDBGeospatialToListInternal(const FTTcDtdlPropertyType& GeospatialRef, int32 Index, UScrollBox* ListRef, bool bIsInherited)
{
    TSharedPtr<FModelContentItem> Item = MakeShared<FModelContentItem>();
    Item->Index = Index;
    Item->bIsInherited = bIsInherited;
    Item->ContentType = bIsInherited ? EModelContentType::GeospatialInherited : EModelContentType::Geospatial;
    Item->PropertyData = GeospatialRef;

    if (bIsInherited)
    {
        InheritedSTDBGeospatials.Add(GeospatialRef);
        InheritedGeospatialContentItems.Add(Item);
        if (InheritedGeospatialListViewSlate.IsValid()) InheritedGeospatialListViewSlate->RequestListRefresh();
    }
    else
    {
        STDBGeospatials.Add(GeospatialRef);
        GeospatialContentItems.Add(Item);
        if (GeospatialListViewSlate.IsValid()) GeospatialListViewSlate->RequestListRefresh();
    }
}
