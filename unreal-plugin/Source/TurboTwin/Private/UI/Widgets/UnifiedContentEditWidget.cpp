// Copyright 2026 Arvikasoft.

#include "UI/Widgets/UnifiedContentEditWidget.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/NativeWidgetHost.h"
#include "Blueprint/WidgetTree.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/SBoxPanel.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"
#include "Components/MultiLineEditableTextBox.h"
#include "Components/SizeBox.h"

// Types
#include "ModuleBindings/Types/TTcSchemaValueType.g.h"
#include "ModuleBindings/Optionals/StdbCoreModuleBindingsOptionalString.g.h"
#include "ModuleBindings/Types/TTcDtdlInterfaceType.g.h"
#include "ModuleBindings/Types/TTcSchemaMapType.g.h"
#include "ModuleBindings/Types/TTcSchemaEnumType.g.h"
#include "ModuleBindings/Types/TTcEnumValuesType.g.h"
#include "ModuleBindings/Types/TTcStringEnumValueType.g.h"
#include "ModuleBindings/Types/TTcIntegerEnumValueType.g.h"

// Subsystems and Function Libraries
#include "TurboTwinSubsystem.h"
#include "STDBFunctionLibrary.h"

UUnifiedContentEditWidget::UUnifiedContentEditWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
    , CurrentContentType(EModelContentType::Properties)
    , CurrentWidgetMode(EContentWidgetMode::Add)
    , EditingItemIndex(-1)
    , bIsNewItem(true)
    , bUIInitialized(false)
{
}

TSharedRef<SWidget> UUnifiedContentEditWidget::RebuildWidget()
{
    UWidgetTree* Tree = WidgetTree.Get();

    if (Tree->RootWidget) return Super::RebuildWidget();

    UBorder* RootContainer = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RootContainer"));
    RootContainer->SetVisibility(ESlateVisibility::Visible);
    {
        FSlateBrush RootBrush;
        RootBrush.DrawAs = ESlateBrushDrawType::Image;
        RootBrush.TintColor = FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.5f));
        RootBrush.OutlineSettings.CornerRadii = FVector4(6.0f, 6.0f, 6.0f, 6.0f);
        RootBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        RootContainer->SetBrush(RootBrush);
    }
    Tree->RootWidget = RootContainer;

    // OuterBorder - rounded black border
    UBorder* OuterBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("OuterBorder"));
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
    RootContainer->AddChild(OuterBorder);
    if (UBorderSlot* BorderSlot = Cast<UBorderSlot>(OuterBorder->Slot))
    {
        BorderSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        BorderSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
        BorderSlot->SetPadding(FMargin(20.f));
    }
    // InnerBorder - rounded panel-colored border with clipping
    UBorder* InnerBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("InnerBorder"));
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

    UVerticalBox* MainVBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MainVBox"));
    InnerBorder->AddChild(MainVBox);

    // Title
    TitleLabel = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TitleLabel"));
    TitleLabel->SetFont(CustomSlateStyles::_LabelFont10());
    MainVBox->AddChild(TitleLabel);
    
    if (UVerticalBoxSlot* TitleSlot = Cast<UVerticalBoxSlot>(TitleLabel->Slot))
    {
        TitleSlot->SetPadding(FMargin(4.f, 5.f, 4.f, 0.f));
        TitleSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
        TitleSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
    }

    // Helper for Text Inputs
    auto AddInputRow = [this, Tree, MainVBox](UEditableTextBox*& OutEdit, FString LabelStr) {
        UVerticalBox* RowBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
        UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        Label->SetText(FText::FromString(LabelStr));
        Label->SetFont(CustomSlateStyles::_LabelFont9());

        OutEdit = Tree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass());
        OutEdit->WidgetStyle = CustomSlateStyles::_TextBoxStyle();
        OutEdit->WidgetStyle.TextStyle.Font = CustomSlateStyles::_LabelFont9();

        RowBox->AddChild(Label);
        if (UVerticalBoxSlot* LabelSlot = Cast<UVerticalBoxSlot>(Label->Slot)) LabelSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 2.f));
        RowBox->AddChild(OutEdit);
        MainVBox->AddChild(RowBox);
        if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(RowBox->Slot)) RowSlot->SetPadding(FMargin(4.f, 5.f, 4.f, 0.f));
        return RowBox;
        };

    AddInputRow(NameEdit, TEXT("Name"));
    UMultiLineEditableTextBox* CommentMulti = Tree->ConstructWidget<UMultiLineEditableTextBox>(UMultiLineEditableTextBox::StaticClass());
    CommentMulti->WidgetStyle = CustomSlateStyles::_TextBoxStyle();
    CommentMulti->SetAutoWrapText(true);
    {
        UVerticalBox* RowBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
        UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        Label->SetText(FText::FromString(TEXT("Comment")));
        Label->SetFont(CustomSlateStyles::_LabelFont9());
        RowBox->AddChild(Label);
        USizeBox* CommentBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
        CommentBox->SetMinDesiredHeight(50.0f);
        CommentBox->AddChild(CommentMulti);
        RowBox->AddChild(CommentBox);
        MainVBox->AddChild(RowBox);
        if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(RowBox->Slot)) RowSlot->SetPadding(FMargin(4.f, 5.f, 4.f, 0.f));
    }

    UMultiLineEditableTextBox* DescriptionMulti = Tree->ConstructWidget<UMultiLineEditableTextBox>(UMultiLineEditableTextBox::StaticClass());
    DescriptionMulti->WidgetStyle = CustomSlateStyles::_TextBoxStyle();
    DescriptionMulti->SetAutoWrapText(true);
    {
        UVerticalBox* RowBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
        UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        Label->SetText(FText::FromString(TEXT("Description")));
        Label->SetFont(CustomSlateStyles::_LabelFont9());
        RowBox->AddChild(Label);
        USizeBox* DescBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
        DescBox->SetMinDesiredHeight(50.0f);
        DescBox->AddChild(DescriptionMulti);
        RowBox->AddChild(DescBox);
        MainVBox->AddChild(RowBox);
        if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(RowBox->Slot)) RowSlot->SetPadding(FMargin(4.f, 5.f, 4.f, 0.f));
    }

    AddInputRow(DisplayNameEdit, TEXT("Display Name"));
    // Assign to member variables
    CommentEdit = CommentMulti;
    DescriptionEdit = DescriptionMulti;

    // Unified Schema ComboBox Row (Used for Schema AND Targets/DTMIs)
    SchemaRowBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
    SchemaLabel = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    SchemaLabel->SetText(FText::FromString(TEXT("Schema")));
    SchemaLabel->SetFont(CustomSlateStyles::_LabelFont9());
    SchemaComboBox = Tree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("SchemaComboBox"));
    if (SchemaComboBox)
    {
PRAGMA_DISABLE_DEPRECATION_WARNINGS
        SchemaComboBox->ScrollBarStyle = FAppStyle::Get().GetWidgetStyle<FScrollBarStyle>("ScrollBar");
PRAGMA_ENABLE_DEPRECATION_WARNINGS
        SchemaComboBox->SetWidgetStyle(CustomSlateStyles::_ComboBoxStyle());
        SchemaComboBox->SetItemStyle(CustomSlateStyles::_ComboBoxItemStyle());
PRAGMA_DISABLE_DEPRECATION_WARNINGS
        SchemaComboBox->Font = CustomSlateStyles::_LabelFont9();
        SchemaComboBox->ForegroundColor = FSlateColor(FLinearColor::White);
PRAGMA_ENABLE_DEPRECATION_WARNINGS
        SchemaComboBox->SynchronizeProperties();
    }
    SchemaRowBox->AddChild(SchemaLabel);
    if (UVerticalBoxSlot* SchemaLabelSlot = Cast<UVerticalBoxSlot>(SchemaLabel->Slot)) SchemaLabelSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 2.f));
    SchemaRowBox->AddChild(SchemaComboBox);
    MainVBox->AddChild(SchemaRowBox);
    if (UVerticalBoxSlot* SchemaSlot = Cast<UVerticalBoxSlot>(SchemaRowBox->Slot)) SchemaSlot->SetPadding(FMargin(4.f, 5.f, 4.f, 0.f));

    // ==========================================
    // COMPLEX SCHEMA CONTAINERS
    // ==========================================
    ComplexSchemaContainerBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
    MainVBox->AddChild(ComplexSchemaContainerBox);

    // --- Array Container ---
    ArrayContainer = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
    UTextBlock* ArrLabel = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    ArrLabel->SetText(FText::FromString(TEXT("Array Element Type")));
    ArrLabel->SetFont(CustomSlateStyles::_LabelFont9());
    ArrayContainer->AddChild(ArrLabel);
    if (UVerticalBoxSlot* VSlot = Cast<UVerticalBoxSlot>(ArrLabel->Slot)) VSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 2.f));

    ArrayElementTypeComboBox = Tree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass());
PRAGMA_DISABLE_DEPRECATION_WARNINGS
    ArrayElementTypeComboBox->ScrollBarStyle = FAppStyle::Get().GetWidgetStyle<FScrollBarStyle>("ScrollBar");
PRAGMA_ENABLE_DEPRECATION_WARNINGS
    ArrayElementTypeComboBox->SetWidgetStyle(CustomSlateStyles::_ComboBoxStyle());
    ArrayElementTypeComboBox->SetItemStyle(CustomSlateStyles::_ComboBoxItemStyle());
PRAGMA_DISABLE_DEPRECATION_WARNINGS
    ArrayElementTypeComboBox->Font = CustomSlateStyles::_LabelFont9();
    ArrayElementTypeComboBox->ForegroundColor = FSlateColor(FLinearColor::White);
PRAGMA_ENABLE_DEPRECATION_WARNINGS
    ArrayElementTypeComboBox->SynchronizeProperties();
    ArrayContainer->AddChild(ArrayElementTypeComboBox);
    ComplexSchemaContainerBox->AddChild(ArrayContainer);
    if (UVerticalBoxSlot* VSlot = Cast<UVerticalBoxSlot>(ArrayContainer->Slot)) VSlot->SetPadding(FMargin(4.f, 5.f, 4.f, 0.f));

    // --- Map Container ---
    MapContainer = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
    UTextBlock* MapLabel = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    MapLabel->SetText(FText::FromString(TEXT("Map Type")));
    MapLabel->SetFont(CustomSlateStyles::_LabelFont9());
    MapContainer->AddChild(MapLabel);
    if (UVerticalBoxSlot* VSlot = Cast<UVerticalBoxSlot>(MapLabel->Slot)) VSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 2.f));

    UHorizontalBox* MapKeyRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
    MapKeyNameEdit = Tree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass());
    MapKeyNameEdit->SetHintText(FText::FromString(TEXT("Key")));
    MapKeyNameEdit->WidgetStyle = CustomSlateStyles::_TextBoxStyle();
    UEditableTextBox* MapKeyTypeEdit = Tree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass());
    MapKeyTypeEdit->SetText(FText::FromString(TEXT("String")));
    MapKeyTypeEdit->SetIsReadOnly(true);
    MapKeyTypeEdit->WidgetStyle = CustomSlateStyles::_TextBoxStyle();
    MapKeyRow->AddChild(MapKeyNameEdit);
    if (UHorizontalBoxSlot* HSlot = Cast<UHorizontalBoxSlot>(MapKeyNameEdit->Slot))
    {
        HSlot->SetPadding(FMargin(0.f, 0.f, 4.f, 0.f));
        HSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        HSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    }
    MapKeyRow->AddChild(MapKeyTypeEdit);
    if (UHorizontalBoxSlot* HSlot = Cast<UHorizontalBoxSlot>(MapKeyTypeEdit->Slot))
       {
        HSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 0.f));
        HSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        HSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    }
    MapContainer->AddChild(MapKeyRow);
    if (UVerticalBoxSlot* VSlot = Cast<UVerticalBoxSlot>(MapKeyRow->Slot)) VSlot->SetPadding(FMargin(0, 2.f, 0.f, 0.f));

    UHorizontalBox* MapValRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
    MapValueNameEdit = Tree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass());
    MapValueNameEdit->SetHintText(FText::FromString(TEXT("Value")));
    MapValueNameEdit->WidgetStyle = CustomSlateStyles::_TextBoxStyle();
    MapValueTypeComboBox = Tree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass());
PRAGMA_DISABLE_DEPRECATION_WARNINGS
    MapValueTypeComboBox->ScrollBarStyle = FAppStyle::Get().GetWidgetStyle<FScrollBarStyle>("ScrollBar");
PRAGMA_ENABLE_DEPRECATION_WARNINGS
    MapValueTypeComboBox->SetWidgetStyle(CustomSlateStyles::_ComboBoxStyle());
    MapValueTypeComboBox->SetItemStyle(CustomSlateStyles::_ComboBoxItemStyle());
PRAGMA_DISABLE_DEPRECATION_WARNINGS
    MapValueTypeComboBox->Font = CustomSlateStyles::_LabelFont9();
    MapValueTypeComboBox->ForegroundColor = FSlateColor(FLinearColor::White);
PRAGMA_ENABLE_DEPRECATION_WARNINGS
    MapValueTypeComboBox->SynchronizeProperties();
    MapValRow->AddChild(MapValueNameEdit);
    if (UHorizontalBoxSlot* HSlot = Cast<UHorizontalBoxSlot>(MapValueNameEdit->Slot))
    {
        HSlot->SetPadding(FMargin(0.f, 0.f, 4.f, 0.f));
        HSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        HSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    }
    MapValRow->AddChild(MapValueTypeComboBox);
    if (UHorizontalBoxSlot* HSlot = Cast<UHorizontalBoxSlot>(MapValueTypeComboBox->Slot))
    {
        HSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 0.f));
        HSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        HSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    }
    MapContainer->AddChild(MapValRow);
    if (UVerticalBoxSlot* VSlot = Cast<UVerticalBoxSlot>(MapValRow->Slot)) VSlot->SetPadding(FMargin(0, 2.f, 0.f, 0.f));
    ComplexSchemaContainerBox->AddChild(MapContainer);
    if (UVerticalBoxSlot* VSlot = Cast<UVerticalBoxSlot>(MapContainer->Slot))
    {
        VSlot->SetPadding(FMargin(4.f, 5.f, 4.f, 0.f));
        VSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        VSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        VSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Top);
    }

    // --- Enum Container ---
    EnumContainer = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
    UTextBlock* EnumLabel = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    EnumLabel->SetText(FText::FromString(TEXT("Enum Type")));
    EnumLabel->SetFont(CustomSlateStyles::_LabelFont9());
    EnumValueTypeComboBox = Tree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass());
PRAGMA_DISABLE_DEPRECATION_WARNINGS
    EnumValueTypeComboBox->ScrollBarStyle = FAppStyle::Get().GetWidgetStyle<FScrollBarStyle>("ScrollBar");
PRAGMA_ENABLE_DEPRECATION_WARNINGS
    EnumValueTypeComboBox->SetWidgetStyle(CustomSlateStyles::_ComboBoxStyle());
    EnumValueTypeComboBox->SetItemStyle(CustomSlateStyles::_ComboBoxItemStyle());
PRAGMA_DISABLE_DEPRECATION_WARNINGS
    EnumValueTypeComboBox->Font = CustomSlateStyles::_LabelFont9();
    EnumValueTypeComboBox->ForegroundColor = FSlateColor(FLinearColor::White);
PRAGMA_ENABLE_DEPRECATION_WARNINGS
    EnumValueTypeComboBox->SynchronizeProperties();
    EnumValueTypeComboBox->AddOption(TEXT("String"));
    EnumValueTypeComboBox->AddOption(TEXT("Integer"));
    EnumValueTypeComboBox->SetSelectedOption(TEXT("String"));
    EnumContainer->AddChild(EnumLabel);
    if (UVerticalBoxSlot* VSlot = Cast<UVerticalBoxSlot>(EnumLabel->Slot)) VSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 2.f));
    EnumContainer->AddChild(EnumValueTypeComboBox);

    UHorizontalBox* EnumValHeader = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
    UTextBlock* EnumValText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    EnumValText->SetText(FText::FromString(TEXT("Enum Values")));
    EnumValText->SetFont(CustomSlateStyles::_LabelFont9());
    AddEnumRowButton = Tree->ConstructWidget<UButton>(UButton::StaticClass());
    AddEnumRowButton->SetStyle(FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"));
    UImage* PlusIcon = Tree->ConstructWidget<UImage>(UImage::StaticClass());
    PlusIcon->SetBrush(*TurboTwinIcons::Action::Create());
    PlusIcon->SetDesiredSizeOverride(FVector2D(12.f, 12.f));
    AddEnumRowButton->AddChild(PlusIcon);
    EnumValHeader->AddChild(EnumValText);
    if (UHorizontalBoxSlot* HSlot = Cast<UHorizontalBoxSlot>(EnumValText->Slot))
    {
        HSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
    }
    EnumValHeader->AddChild(AddEnumRowButton);
    if (UHorizontalBoxSlot* HSlot = Cast<UHorizontalBoxSlot>(AddEnumRowButton->Slot)) HSlot->SetPadding(FMargin(4.f, 0, 5.f, 0));
    EnumContainer->AddChild(EnumValHeader);
    if (UVerticalBoxSlot* VSlot = Cast<UVerticalBoxSlot>(EnumValHeader->Slot))
    {
        VSlot->SetPadding(FMargin(0.f, 5.f, 0.f, 2.f));
        VSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        VSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Top);
    }

    EnumRowsHost = Tree->ConstructWidget<UNativeWidgetHost>(UNativeWidgetHost::StaticClass());
    EnumRowsSlateContainer = SNew(SVerticalBox);
    EnumRowsHost->SetContent(EnumRowsSlateContainer.ToSharedRef());
    EnumContainer->AddChild(EnumRowsHost);
    ComplexSchemaContainerBox->AddChild(EnumContainer);
    if (UVerticalBoxSlot* VSlot = Cast<UVerticalBoxSlot>(EnumContainer->Slot))
    {
        VSlot->SetPadding(FMargin(4.f, 5.f, 4.f, 0.f));
        VSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        VSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
        VSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
    }

    // Hide Complex containers initially
    ArrayContainer->SetVisibility(ESlateVisibility::Collapsed);
    MapContainer->SetVisibility(ESlateVisibility::Collapsed);
    EnumContainer->SetVisibility(ESlateVisibility::Collapsed);

    // Writable Checkbox
    WritableRowBox = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
    UTextBlock* CheckLabel = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    CheckLabel->SetText(FText::FromString(TEXT(" Writable")));
    CheckLabel->SetFont(CustomSlateStyles::_LabelFont9());
    WritableCheckbox = Tree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass());
    WritableCheckbox->SetWidgetStyle(FAppStyle::Get().GetWidgetStyle<FCheckBoxStyle>("CheckBox"));
    WritableRowBox->AddChild(WritableCheckbox);
    WritableCheckbox->AddChild(CheckLabel);
    MainVBox->AddChild(WritableRowBox);
    if (UVerticalBoxSlot* CheckSlot = Cast<UVerticalBoxSlot>(WritableRowBox->Slot))
    {
        CheckSlot->SetPadding(FMargin(4.f, 7.f, 4.f, 0.f));
        CheckSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        CheckSlot->SetHorizontalAlignment(HAlign_Left);
    }

    // Action Buttons
    UHorizontalBox* ButtonBox = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
    MainVBox->AddChild(ButtonBox);
    if (UVerticalBoxSlot* BtnSlot = Cast<UVerticalBoxSlot>(ButtonBox->Slot))
    {
        BtnSlot->SetPadding(FMargin(4.f, 5.f, 4.f, 4.f));
        BtnSlot->SetHorizontalAlignment(HAlign_Right);
    }

    ApplyButton = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ApplyButton"));
    UTextBlock* ApplyText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    ApplyText->SetText(FText::FromString(TEXT("Apply")));
    ApplyText->SetFont(CustomSlateStyles::_LabelFont9());
    ApplyButton->AddChild(ApplyText);
    ApplyButton->SetStyle(FAppStyle::Get().GetWidgetStyle<FButtonStyle>("PrimaryButton"));
    ButtonBox->AddChild(ApplyButton);
    if (UHorizontalBoxSlot* HBtnSlot = Cast<UHorizontalBoxSlot>(ApplyButton->Slot)) HBtnSlot->SetPadding(FMargin(0.f, 0.f, 2.f, 0.f));

    CancelButton = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("CancelButton"));
    UTextBlock* CancelText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    CancelText->SetText(FText::FromString(TEXT("Cancel")));
    CancelText->SetFont(CustomSlateStyles::_LabelFont9());
    CancelButton->AddChild(CancelText);
    CancelButton->SetStyle(FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SecondaryButton"));
    ButtonBox->AddChild(CancelButton);

    return Super::RebuildWidget();
}

void UUnifiedContentEditWidget::NativeConstruct()
{
    if (!GetRootWidget()) RebuildWidget();
    Super::NativeConstruct();

    if (SchemaComboBox) SchemaComboBox->OnSelectionChanged.AddDynamic(this, &UUnifiedContentEditWidget::HandleSchemaSelectionChanged);
    if (AddEnumRowButton) AddEnumRowButton->OnClicked.AddDynamic(this, &UUnifiedContentEditWidget::HandleAddEnumRowClicked);
    if (ApplyButton) ApplyButton->OnClicked.AddDynamic(this, &UUnifiedContentEditWidget::HandleApplyButtonClicked);
    if (CancelButton) CancelButton->OnClicked.AddDynamic(this, &UUnifiedContentEditWidget::HandleCancelButtonClicked);
    bUIInitialized = true;
}

void UUnifiedContentEditWidget::NativeDestruct()
{
    if (SchemaComboBox) SchemaComboBox->OnSelectionChanged.RemoveDynamic(this, &UUnifiedContentEditWidget::HandleSchemaSelectionChanged);
    if (AddEnumRowButton) AddEnumRowButton->OnClicked.RemoveDynamic(this, &UUnifiedContentEditWidget::HandleAddEnumRowClicked);
    if (ApplyButton) ApplyButton->OnClicked.RemoveDynamic(this, &UUnifiedContentEditWidget::HandleApplyButtonClicked);
    if (CancelButton) CancelButton->OnClicked.RemoveDynamic(this, &UUnifiedContentEditWidget::HandleCancelButtonClicked);
    Super::NativeDestruct();
}

// ==========================================
// DYNAMIC UI LOGIC
// ==========================================

void UUnifiedContentEditWidget::PopulatePrimitiveComboBox(UComboBoxString* ComboBox)
{
    if (!ComboBox) return;
    ComboBox->ClearOptions();
    const UEnum* PrimEnum = StaticEnum<ETTcPrimitiveSchemaTypeType>();
    if (PrimEnum)
    {
        for (int32 i = 0; i < PrimEnum->NumEnums() - 1; ++i)
        {
            ComboBox->AddOption(PrimEnum->GetNameStringByIndex(i));
        }
    }
}

ETTcPrimitiveSchemaTypeType UUnifiedContentEditWidget::GetPrimitiveTypeFromString(const FString& TypeString)
{
    const UEnum* PrimEnum = StaticEnum<ETTcPrimitiveSchemaTypeType>();
    if (PrimEnum && PrimEnum->GetIndexByNameString(TypeString) != INDEX_NONE)
    {
        return static_cast<ETTcPrimitiveSchemaTypeType>(PrimEnum->GetValueByNameString(TypeString));
    }
    return ETTcPrimitiveSchemaTypeType::String;
}

void UUnifiedContentEditWidget::UpdateDynamicSchemaPanels(const FString& SelectedItem)
{
    if (ArrayContainer) ArrayContainer->SetVisibility(ESlateVisibility::Collapsed);
    if (MapContainer) MapContainer->SetVisibility(ESlateVisibility::Collapsed);
    if (EnumContainer) EnumContainer->SetVisibility(ESlateVisibility::Collapsed);

    if (SelectedItem == TEXT("Array") && ArrayContainer)
    {
        ArrayContainer->SetVisibility(ESlateVisibility::Visible);
        if (ArrayElementTypeComboBox && ArrayElementTypeComboBox->GetOptionCount() == 0) PopulatePrimitiveComboBox(ArrayElementTypeComboBox);
    }
    else if (SelectedItem == TEXT("Map") && MapContainer)
    {
        MapContainer->SetVisibility(ESlateVisibility::Visible);
        if (MapValueTypeComboBox && MapValueTypeComboBox->GetOptionCount() == 0) PopulatePrimitiveComboBox(MapValueTypeComboBox);
    }
    else if (SelectedItem == TEXT("Enum") && EnumContainer)
    {
        EnumContainer->SetVisibility(ESlateVisibility::Visible);
    }
}

void UUnifiedContentEditWidget::HandleSchemaSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
    if (SelectionType != ESelectInfo::Direct)
    {
        ClearEnumRows();
    }
    UpdateDynamicSchemaPanels(SelectedItem);
}

void UUnifiedContentEditWidget::ClearEnumRows()
{
    if (EnumRowsSlateContainer) EnumRowsSlateContainer->ClearChildren();
    ActiveEnumRows.Empty();
}

void UUnifiedContentEditWidget::AddEnumRow(const FString& Name, const FString& Value)
{
    if (!EnumRowsSlateContainer) return;

    TSharedPtr<FEnumSlateRow> NewRow = MakeShared<FEnumSlateRow>();

    NewRow->RowWidget = SNew(SHorizontalBox)
        + SHorizontalBox::Slot().Padding(FMargin(0.f, 2.f, 4.f, 0.f)).FillWidth(1.f)
        [
            SAssignNew(NewRow->NameBox, SEditableTextBox)
                .Text(FText::FromString(Name))
                .HintText(FText::FromString("Name"))
        ]
        + SHorizontalBox::Slot().Padding(FMargin(0.f, 2.f, 2.f, 0.f)).FillWidth(1.f)
        [
            SAssignNew(NewRow->ValueBox, SEditableTextBox)
                .Text(FText::FromString(Value))
                .HintText(FText::FromString("Value"))
        ]
        + SHorizontalBox::Slot().Padding(FMargin(0.f, 0.f, 0.f, 0.f)).AutoWidth()
        [
            SNew(SButton)
                .ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
                .OnClicked_Lambda([this, NewRow]() {
                EnumRowsSlateContainer->RemoveSlot(NewRow->RowWidget.ToSharedRef());
                ActiveEnumRows.Remove(NewRow);
                return FReply::Handled();
                    })
                [
                    SNew(SBox)
                        .VAlign(VAlign_Center)
                        .HAlign(HAlign_Center)
                        [
                            SNew(SImage)
                                .Image(TurboTwinIcons::Action::Remove())
                                .DesiredSizeOverride(FVector2D(12.f, 12.f))
                        ]
                ]
        ];

    EnumRowsSlateContainer->AddSlot().Padding(0.f, 2.f)[NewRow->RowWidget.ToSharedRef()];
    ActiveEnumRows.Add(NewRow);
}

void UUnifiedContentEditWidget::HandleAddEnumRowClicked()
{
    AddEnumRow(TEXT(""), TEXT(""));
}

void UUnifiedContentEditWidget::SetWidgetMode(EContentWidgetMode InMode)
{
    CurrentWidgetMode = InMode;
    bool bEditable = (InMode != EContentWidgetMode::ReadOnly);

    if (ApplyButton) ApplyButton->SetIsEnabled(bEditable);
    if (NameEdit) NameEdit->SetIsReadOnly(!bEditable);
    if (DisplayNameEdit) DisplayNameEdit->SetIsReadOnly(!bEditable);
    if (DescriptionEdit) DescriptionEdit->SetIsReadOnly(!bEditable);
    if (CommentEdit) CommentEdit->SetIsReadOnly(!bEditable);
    if (WritableCheckbox) WritableCheckbox->SetIsEnabled(bEditable);
    if (SchemaComboBox) SchemaComboBox->SetIsEnabled(InMode == EContentWidgetMode::Add);
}

void UUnifiedContentEditWidget::SetIsNew(bool bIsNew)
{
    bIsNewItem = bIsNew;
    EditingItemIndex = bIsNew ? -1 : EditingItemIndex;

    if (TitleLabel)
    {
        FString TitleText;
        switch (CurrentContentType)
        {
        case EModelContentType::Properties: TitleText = bIsNewItem ? TEXT("Add Property") : TEXT("Edit Property"); break;
        case EModelContentType::Telemetry: TitleText = bIsNewItem ? TEXT("Add Telemetry") : TEXT("Edit Telemetry"); break;
        case EModelContentType::Relationships: TitleText = bIsNewItem ? TEXT("Add Relationship") : TEXT("Edit Relationship"); break;
        case EModelContentType::Components: TitleText = bIsNewItem ? TEXT("Add Component") : TEXT("Edit Component"); break;
        case EModelContentType::Geospatial: TitleText = bIsNewItem ? TEXT("Add Geospatial") : TEXT("Edit Geospatial"); break;
        default: TitleText = TEXT("Edit Content"); break;
        }
        TitleLabel->SetText(FText::FromString(TitleText));
    }
}

void UUnifiedContentEditWidget::UpdateUIForContentType()
{
    if (!TitleLabel || !SchemaLabel || !SchemaComboBox) return;

    switch (CurrentContentType)
    {
    case EModelContentType::Relationships: SchemaLabel->SetText(FText::FromString(TEXT("Target"))); break;
    default: SchemaLabel->SetText(FText::FromString(TEXT("Schema"))); break;
    }

    SchemaComboBox->ClearOptions();

    if (CurrentContentType == EModelContentType::Properties || CurrentContentType == EModelContentType::Telemetry)
    {
        PopulatePrimitiveComboBox(SchemaComboBox);
        SchemaComboBox->AddOption(TEXT("Array"));
        SchemaComboBox->AddOption(TEXT("Map"));
        SchemaComboBox->AddOption(TEXT("Enum"));
        SchemaComboBox->AddOption(TEXT("Object"));
    }
    else if (CurrentContentType == EModelContentType::Relationships || CurrentContentType == EModelContentType::Components)
    {
        if (UTurboTwinSubsystem* TTSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
        {
            FString ConnectionName = TTSubsystem->GetCurrentConnectionName();
            if (!ConnectionName.IsEmpty())
            {
                TArray<FTTcDtdlInterfaceType> OutModels;
                USTDBFunctionLibrary::GetSTDBModels(OutModels, ConnectionName);
                for (const FTTcDtdlInterfaceType& Model : OutModels)
                {
                    if (!Model.Dtmi.IsEmpty()) SchemaComboBox->AddOption(Model.Dtmi);
                }
            }
        }
    }
    else if (CurrentContentType == EModelContentType::Geospatial)
    {
        SchemaComboBox->AddOption(TEXT("Geospatial"));
        SchemaComboBox->SetSelectedOption(TEXT("Geospatial"));
    }

    bool bShowWritable = (CurrentContentType == EModelContentType::Properties || CurrentContentType == EModelContentType::Geospatial || CurrentContentType == EModelContentType::Relationships);
    if (WritableRowBox) WritableRowBox->SetVisibility(bShowWritable ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (SchemaRowBox) SchemaRowBox->SetVisibility(ESlateVisibility::Visible);
}

// ==========================================
// FILL & COLLECT DATA
// ==========================================

void UUnifiedContentEditWidget::FillPropertyParameters(const FTTcDtdlPropertyType& PropertyData, int32 ItemIndex)
{
    CurrentContentType = EModelContentType::Properties;
    EditingItemIndex = ItemIndex;
    CachedPropertyData = PropertyData;

    UpdateUIForContentType();
    ClearEnumRows();

    if (NameEdit) NameEdit->SetText(FText::FromString(PropertyData.Name));
    if (CommentEdit) CommentEdit->SetText(PropertyData.Comment.bHasValue ? FText::FromString(PropertyData.Comment.Value) : FText::GetEmpty());

    if (DisplayNameEdit)
    {
        FString DispText;
        for (const auto& Entry : PropertyData.DisplayName.Entries) { if (Entry.Key == TEXT("en")) { DispText = Entry.Value; break; } }
        DisplayNameEdit->SetText(FText::FromString(DispText));
    }

    if (DescriptionEdit)
    {
        FString DescText;
        for (const auto& Entry : PropertyData.Description.Entries) { if (Entry.Key == TEXT("en")) { DescText = Entry.Value; break; } }
        DescriptionEdit->SetText(FText::FromString(DescText));
    }

    if (WritableCheckbox) WritableCheckbox->SetIsChecked(PropertyData.Writable);

    if (SchemaComboBox)
    {
        if (PropertyData.Schema.IsPrimitive())
        {
            const UEnum* PrimEnum = StaticEnum<ETTcPrimitiveSchemaTypeType>();
            FString PrimName = PrimEnum->GetNameStringByValue(static_cast<int64>(PropertyData.Schema.GetAsPrimitive()));
            SchemaComboBox->SetSelectedOption(PrimName);
            UpdateDynamicSchemaPanels(PrimName);
        }
        else if (PropertyData.Schema.IsArray())
        {
            SchemaComboBox->SetSelectedOption(TEXT("Array"));
            UpdateDynamicSchemaPanels(TEXT("Array"));
            if (ArrayElementTypeComboBox)
            {
                const UEnum* PrimEnum = StaticEnum<ETTcPrimitiveSchemaTypeType>();
                FString PrimName = PrimEnum->GetNameStringByValue(static_cast<int64>(PropertyData.Schema.GetAsArray()));
                ArrayElementTypeComboBox->SetSelectedOption(PrimName);
            }
        }
        else if (PropertyData.Schema.IsMap())
        {
            SchemaComboBox->SetSelectedOption(TEXT("Map"));
            UpdateDynamicSchemaPanels(TEXT("Map"));

            // Assuming your schema map fields match this structure
            // if (MapKeyNameEdit) MapKeyNameEdit->SetText(FText::FromString(PropertyData.Schema.GetAsMap().MapKey.Name));
            // if (MapValueNameEdit) MapValueNameEdit->SetText(FText::FromString(PropertyData.Schema.GetAsMap().MapValue.Name));
        }
        else if (PropertyData.Schema.IsEnum())
        {
            SchemaComboBox->SetSelectedOption(TEXT("Enum"));
            UpdateDynamicSchemaPanels(TEXT("Enum"));

            FTTcSchemaEnumType EnumSchema = PropertyData.Schema.GetAsEnum();
            if (EnumSchema.EnumValues.IsString())
            {
                EnumValueTypeComboBox->SetSelectedOption(TEXT("string"));
                for (const auto& Val : EnumSchema.EnumValues.GetAsString()) AddEnumRow(Val.Name, Val.Value);
            }
            else if (EnumSchema.EnumValues.IsInteger())
            {
                EnumValueTypeComboBox->SetSelectedOption(TEXT("integer"));
                for (const auto& Val : EnumSchema.EnumValues.GetAsInteger()) AddEnumRow(Val.Name, FString::FromInt(Val.Value));
            }
        }
        else if (PropertyData.Schema.IsGeospatial())
        {
            SchemaComboBox->SetSelectedOption(TEXT("Geospatial"));
            UpdateDynamicSchemaPanels(TEXT("Geospatial"));
        }
        else if (PropertyData.Schema.IsObject())
        {
            SchemaComboBox->SetSelectedOption(TEXT("Object"));
            UpdateDynamicSchemaPanels(TEXT("Object"));
        }
    }
}

void UUnifiedContentEditWidget::FillTelemetryParameters(const FTTcDtdlPropertyType& TelemetryData, int32 ItemIndex)
{
    FillPropertyParameters(TelemetryData, ItemIndex);
    CurrentContentType = EModelContentType::Telemetry;
    UpdateUIForContentType();
}

void UUnifiedContentEditWidget::FillRelationshipParameters(const FTTcDtdlRelationshipType& RelationshipData, int32 ItemIndex)
{
    CurrentContentType = EModelContentType::Relationships;
    EditingItemIndex = ItemIndex;
    CachedRelationshipData = RelationshipData;

    UpdateUIForContentType();

    if (NameEdit) NameEdit->SetText(FText::FromString(RelationshipData.Name));
    if (CommentEdit) CommentEdit->SetText(RelationshipData.Comment.bHasValue ? FText::FromString(RelationshipData.Comment.Value) : FText::GetEmpty());

    if (DisplayNameEdit)
    {
        FString DispText;
        for (const auto& Entry : RelationshipData.DisplayName.Entries) { if (Entry.Key == TEXT("en")) { DispText = Entry.Value; break; } }
        DisplayNameEdit->SetText(FText::FromString(DispText));
    }

    if (DescriptionEdit)
    {
        FString DescText;
        for (const auto& Entry : RelationshipData.Description.Entries) { if (Entry.Key == TEXT("en")) { DescText = Entry.Value; break; } }
        DescriptionEdit->SetText(FText::FromString(DescText));
    }

    if (WritableCheckbox) WritableCheckbox->SetIsChecked(RelationshipData.Writable);
    if (SchemaComboBox) SchemaComboBox->SetSelectedOption(RelationshipData.TargetDtmi);
}

void UUnifiedContentEditWidget::FillComponentParameters(const FTTcDtdlComponentType& ComponentData, int32 ItemIndex)
{
    CurrentContentType = EModelContentType::Components;
    EditingItemIndex = ItemIndex;
    CachedComponentData = ComponentData;

    UpdateUIForContentType();

    if (NameEdit) NameEdit->SetText(FText::FromString(ComponentData.Name));
    if (CommentEdit) CommentEdit->SetText(ComponentData.Comment.bHasValue ? FText::FromString(ComponentData.Comment.Value) : FText::GetEmpty());

    if (DisplayNameEdit)
    {
        FString DispText;
        for (const auto& Entry : ComponentData.DisplayName.Entries) { if (Entry.Key == TEXT("en")) { DispText = Entry.Value; break; } }
        DisplayNameEdit->SetText(FText::FromString(DispText));
    }

    if (DescriptionEdit)
    {
        FString DescText;
        for (const auto& Entry : ComponentData.Description.Entries) { if (Entry.Key == TEXT("en")) { DescText = Entry.Value; break; } }
        DescriptionEdit->SetText(FText::FromString(DescText));
    }

    if (SchemaComboBox) SchemaComboBox->SetSelectedOption(ComponentData.SchemaDtmi);
}

void UUnifiedContentEditWidget::FillGeospatialParameters(const FTTcDtdlPropertyType& GeospatialData, int32 ItemIndex)
{
    CurrentContentType = EModelContentType::Geospatial;
    EditingItemIndex = ItemIndex;
    CachedPropertyData = GeospatialData;

    UpdateUIForContentType();

    if (NameEdit) NameEdit->SetText(FText::FromString(GeospatialData.Name));
    if (CommentEdit) CommentEdit->SetText(GeospatialData.Comment.bHasValue ? FText::FromString(GeospatialData.Comment.Value) : FText::GetEmpty());

    if (DisplayNameEdit)
    {
        FString DispText;
        for (const auto& Entry : GeospatialData.DisplayName.Entries) { if (Entry.Key == TEXT("en")) { DispText = Entry.Value; break; } }
        DisplayNameEdit->SetText(FText::FromString(DispText));
    }

    if (DescriptionEdit)
    {
        FString DescText;
        for (const auto& Entry : GeospatialData.Description.Entries) { if (Entry.Key == TEXT("en")) { DescText = Entry.Value; break; } }
        DescriptionEdit->SetText(FText::FromString(DescText));
    }

    if (WritableCheckbox) WritableCheckbox->SetIsChecked(GeospatialData.Writable);
}

bool UUnifiedContentEditWidget::ValidateInputData()
{
    if (NameEdit && NameEdit->GetText().IsEmpty()) return false;
    if (SchemaComboBox && SchemaComboBox->GetSelectedOption().IsEmpty()) return false;
    return true;
}

void UUnifiedContentEditWidget::CollectDataFromUI()
{
    auto SafeSetStringMap = [](TArray<FTTcStringMapType>& Entries, UWidget* Widget) {
        if (!Widget) return;
        FString TextValue;
        if (UEditableTextBox* ETB = Cast<UEditableTextBox>(Widget)) TextValue = ETB->GetText().ToString();
        else if (UMultiLineEditableTextBox* MLEB = Cast<UMultiLineEditableTextBox>(Widget)) TextValue = MLEB->GetText().ToString();
        else return;
        Entries.Empty();
        if (!TextValue.IsEmpty())
        {
            FTTcStringMapType Entry;
            Entry.Key = TEXT("en");
            Entry.Value = TextValue;
            Entries.Add(Entry);
        }
    };

    auto SafeSetOptionalString = [](UWidget* Widget) -> FStdbCoreModuleBindingsOptionalString {
        if (!Widget) return FStdbCoreModuleBindingsOptionalString();
        FString TextValue;
        if (UEditableTextBox* ETB = Cast<UEditableTextBox>(Widget)) TextValue = ETB->GetText().ToString();
        else if (UMultiLineEditableTextBox* MLEB = Cast<UMultiLineEditableTextBox>(Widget)) TextValue = MLEB->GetText().ToString();
        else return FStdbCoreModuleBindingsOptionalString();
        if (!TextValue.IsEmpty()) return FStdbCoreModuleBindingsOptionalString(TextValue);
        return FStdbCoreModuleBindingsOptionalString();
    };

    FString SelectedSchema = SchemaComboBox ? SchemaComboBox->GetSelectedOption() : TEXT("");

    switch (CurrentContentType)
    {
    case EModelContentType::Properties:
    case EModelContentType::Telemetry:
    case EModelContentType::Geospatial:
    {
        if (NameEdit) CachedPropertyData.Name = NameEdit->GetText().ToString();
        CachedPropertyData.Comment = SafeSetOptionalString(Cast<UWidget>(CommentEdit));
        SafeSetStringMap(CachedPropertyData.DisplayName.Entries, Cast<UWidget>(DisplayNameEdit));
        SafeSetStringMap(CachedPropertyData.Description.Entries, Cast<UWidget>(DescriptionEdit));
        if (WritableCheckbox && CurrentContentType != EModelContentType::Telemetry) CachedPropertyData.Writable = WritableCheckbox->IsChecked();

        if (!SelectedSchema.IsEmpty())
        {
            if (SelectedSchema == TEXT("Array"))
            {
                ETTcPrimitiveSchemaTypeType ElementType = GetPrimitiveTypeFromString(ArrayElementTypeComboBox->GetSelectedOption());
                CachedPropertyData.Schema = FTTcSchemaValueType::Array(ElementType);
            }
            else if (SelectedSchema == TEXT("Map"))
            {
                FTTcSchemaMapType MapType;
                // MapType.KeyName = MapKeyNameEdit->GetText().ToString();
                // MapType.ValueName = MapValueNameEdit->GetText().ToString();
                CachedPropertyData.Schema = FTTcSchemaValueType::Map(MapType);
            }
            else if (SelectedSchema == TEXT("Enum"))
            {
                FTTcSchemaEnumType EnumSchema;
                if (EnumValueTypeComboBox->GetSelectedOption() == TEXT("string"))
                {
                    TArray<FTTcStringEnumValueType> StringVals;
                    for (auto& Row : ActiveEnumRows)
                    {
                        FTTcStringEnumValueType v;
                        v.Name = Row->NameBox->GetText().ToString();
                        v.Value = Row->ValueBox->GetText().ToString();
                        StringVals.Add(v);
                    }
                    EnumSchema.EnumValues = FTTcEnumValuesType::String(StringVals);
                }
                else
                {
                    TArray<FTTcIntegerEnumValueType> IntVals;
                    for (auto& Row : ActiveEnumRows)
                    {
                        FTTcIntegerEnumValueType v;
                        v.Name = Row->NameBox->GetText().ToString();
                        v.Value = FCString::Atoi(*Row->ValueBox->GetText().ToString());
                        IntVals.Add(v);
                    }
                    EnumSchema.EnumValues = FTTcEnumValuesType::Integer(IntVals);
                }
                CachedPropertyData.Schema = FTTcSchemaValueType::Enum(EnumSchema);
            }
            else if (SelectedSchema == TEXT("Object")) CachedPropertyData.Schema.Tag = ETTcSchemaValueTag::Object;
            else CachedPropertyData.Schema = FTTcSchemaValueType::Primitive(GetPrimitiveTypeFromString(SelectedSchema));
        }
        break;
    }
    case EModelContentType::Relationships:
    {
        if (NameEdit) CachedRelationshipData.Name = NameEdit->GetText().ToString();
        CachedRelationshipData.Comment = SafeSetOptionalString(CommentEdit);
        SafeSetStringMap(CachedRelationshipData.DisplayName.Entries, DisplayNameEdit);
        SafeSetStringMap(CachedRelationshipData.Description.Entries, DescriptionEdit);
        CachedRelationshipData.TargetDtmi = SelectedSchema;
        if (WritableCheckbox) CachedRelationshipData.Writable = WritableCheckbox->IsChecked();
        break;
    }
    case EModelContentType::Components:
    {
        if (NameEdit) CachedComponentData.Name = NameEdit->GetText().ToString();
        CachedComponentData.Comment = SafeSetOptionalString(CommentEdit);
        SafeSetStringMap(CachedComponentData.DisplayName.Entries, DisplayNameEdit);
        SafeSetStringMap(CachedComponentData.Description.Entries, DescriptionEdit);
        CachedComponentData.SchemaDtmi = SelectedSchema;
        break;
    }
    }
}

void UUnifiedContentEditWidget::HandleApplyButtonClicked()
{
    if (!ValidateInputData()) return;
    CollectDataFromUI();

    switch (CurrentContentType)
    {
    case EModelContentType::Properties:
    case EModelContentType::Geospatial:
        PropertyApplyButtonClickedSignal.Broadcast(CachedPropertyData, bIsNewItem, EditingItemIndex);
        break;
    case EModelContentType::Telemetry:
        TelemetryApplyButtonClickedSignal.Broadcast(CachedPropertyData, bIsNewItem, EditingItemIndex);
        break;
    case EModelContentType::Relationships:
        RelationshipApplyButtonClickedSignal.Broadcast(CachedRelationshipData, bIsNewItem, EditingItemIndex);
        break;
    case EModelContentType::Components:
        ComponentApplyButtonClickedSignal.Broadcast(CachedComponentData, bIsNewItem, EditingItemIndex);
        break;
    }
}

void UUnifiedContentEditWidget::HandleCancelButtonClicked()
{
    CancelButtonClickedSignal.Broadcast();
}