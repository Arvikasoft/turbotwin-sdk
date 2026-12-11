// Copyright 2026 Arvikasoft.

#include "PropertyEditorWidget.h"
#include "Components/ScrollBox.h"
#include "Components/CheckBox.h"
#include "Components/EditableTextBox.h"
#include "Components/ComboBoxString.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Spacer.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "UObject/UnrealType.h"
#include "Styling/SlateColor.h"
#include "ScriptableInteractiveTool.h"


void UPropertyEditorWidget::SetupWithObject(UObject* InObject)
{
    TargetObject = InObject;
    TargetObjectPtr = InObject;
    PropertyBindings.Empty();
    WidgetToPropertyMap.Empty();

    if (!PropertyContainer)
    {
        UE_LOG(LogTemp, Error, TEXT("PropertyEditorWidget::SetupWithObject - PropertyContainer is null! Make sure it's bound in the widget blueprint."));
        return;
    }

    PropertyContainer->ClearChildren();

    if (!TargetObject)
    {
        UE_LOG(LogTemp, Warning, TEXT("PropertyEditorWidget::SetupWithObject - TargetObject is null"));
        return;
    }

    UE_LOG(LogTemp, Log, TEXT("PropertyEditorWidget: Setting up properties for %s"), *TargetObject->GetClass()->GetName());

    int32 PropertyCount = 0;

    // Iterate through all properties of the object
    for (TFieldIterator<FProperty> PropIt(TargetObject->GetClass()); PropIt; ++PropIt)
    {
        FProperty* Property = *PropIt;

        // Only show editable properties
        if (!Property->HasAllPropertyFlags(CPF_Edit))
            continue;

        PropertyCount++;

        // Create a border for each property row (for better styling)
        UBorder* RowBorder = NewObject<UBorder>(this);
        RowBorder->SetPadding(FMargin(10.0f, 5.0f));
        RowBorder->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f)); // Black background

        // Create a horizontal box to hold label + control
        UHorizontalBox* PropertyRow = NewObject<UHorizontalBox>(this);

        // Label for property name
        UTextBlock* Label = NewObject<UTextBlock>(this);
        FString DisplayName = Property->GetDisplayNameText().ToString();
        if (DisplayName.IsEmpty())
        {
            DisplayName = FName::NameToDisplayString(Property->GetName(), false);
        }
        Label->SetText(FText::FromString(DisplayName));

        // Style the label with bright white text for visibility
        FSlateFontInfo LabelFont = FCoreStyle::GetDefaultFontStyle("Bold", 11);
        Label->SetFont(LabelFont);
        Label->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, 1.0f))); // Pure white
        Label->SetMinDesiredWidth(LabelWidth);

        // Add label to row
        auto LabelSlot = PropertyRow->AddChildToHorizontalBox(Label);
        LabelSlot->SetVerticalAlignment(VAlign_Center);
        LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

        // Add spacer
        USpacer* Spacer = NewObject<USpacer>(this);
        Spacer->SetSize(FVector2D(10.0f, 1.0f));
        PropertyRow->AddChildToHorizontalBox(Spacer);

        // Create appropriate editor widget based on property type
        UWidget* EditorWidget = nullptr;
        FName PropertyName = Property->GetFName();

        if (FBoolProperty* BoolProp = CastField<FBoolProperty>(Property))
        {
            EditorWidget = CreateBoolEditor(BoolProp, TargetObject);
        }
        else if (FIntProperty* IntProp = CastField<FIntProperty>(Property))
        {
            EditorWidget = CreateIntEditor(IntProp, TargetObject);
        }
        else if (FFloatProperty* FloatProp = CastField<FFloatProperty>(Property))
        {
            EditorWidget = CreateFloatEditor(FloatProp, TargetObject);
        }
        else if (FDoubleProperty* DoubleProp = CastField<FDoubleProperty>(Property))
        {
            EditorWidget = CreateDoubleEditor(DoubleProp, TargetObject);
        }
        else if (FStrProperty* StrProp = CastField<FStrProperty>(Property))
        {
            EditorWidget = CreateStringEditor(StrProp, TargetObject);
        }
        else if (FNameProperty* NameProp = CastField<FNameProperty>(Property))
        {
            EditorWidget = CreateNameEditor(NameProp, TargetObject);
        }
        else if (FEnumProperty* EnumProp = CastField<FEnumProperty>(Property))
        {
            EditorWidget = CreateEnumEditor(EnumProp, TargetObject);
        }
        else if (FByteProperty* ByteProp = CastField<FByteProperty>(Property))
        {
            if (ByteProp->Enum)
            {
                EditorWidget = CreateByteEnumEditor(ByteProp, TargetObject);
            }
        }
        else if (FStructProperty* StructProp = CastField<FStructProperty>(Property))
        {
            if (StructProp->Struct == TBaseStructure<FVector>::Get())
            {
                EditorWidget = CreateVectorEditor(StructProp, TargetObject);
            }
            else if (StructProp->Struct == TBaseStructure<FLinearColor>::Get() ||
                StructProp->Struct == TBaseStructure<FColor>::Get())
            {
                EditorWidget = CreateColorEditor(StructProp, TargetObject);
            }
        }

        if (EditorWidget)
        {
            // Track binding
            FPropertyEditorBinding Binding;
            Binding.PropertyName = PropertyName;
            Binding.EditorWidget = EditorWidget;
            Binding.Property = Property;
            PropertyBindings.Add(Binding);

            // Map widget to property name for callbacks
            WidgetToPropertyMap.Add(EditorWidget, PropertyName);

            // Add editor widget to row
            auto EditorSlot = PropertyRow->AddChildToHorizontalBox(EditorWidget);
            EditorSlot->SetVerticalAlignment(VAlign_Center);
            EditorSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

            // Add row to border
            RowBorder->AddChild(PropertyRow);

            // Add border to scroll box
            PropertyContainer->AddChild(RowBorder);

            UE_LOG(LogTemp, Log, TEXT("  Added property: %s (Type: %s)"), *DisplayName, *Property->GetClass()->GetName());
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("  Unsupported property type: %s (%s)"), *DisplayName, *Property->GetClass()->GetName());
        }
    }

    UE_LOG(LogTemp, Log, TEXT("PropertyEditorWidget: Created UI for %d properties"), PropertyCount);
}

void UPropertyEditorWidget::SetupWithTool(UInteractiveTool* Tool)
{
    PropertyBindings.Empty();
    WidgetToPropertyMap.Empty();

    if (!PropertyContainer)
    {
        UE_LOG(LogTemp, Error, TEXT("PropertyEditorWidget::SetupWithTool - PropertyContainer is null!"));
        return;
    }

    PropertyContainer->ClearChildren();

    if (!Tool)
    {
        UE_LOG(LogTemp, Warning, TEXT("PropertyEditorWidget::SetupWithTool - Tool is null"));
        return;
    }

    // Get all property sets from the tool
    TArray<UObject*> PropertySets = Tool->GetToolProperties(true);

    if (PropertySets.Num() == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("PropertyEditorWidget: Tool has no property sets"));
        return;
    }

    UE_LOG(LogTemp, Log, TEXT("PropertyEditorWidget: Tool has %d property sets"), PropertySets.Num());

    // Display each property set
    for (UObject* PropertySet : PropertySets)
    {
        if (!PropertySet)
            continue;

        // Add a header for this property set
        UTextBlock* Header = NewObject<UTextBlock>(this);
        FString SetName;

        // Try to get the identifier from ScriptableInteractiveTool's NamedPropertySets
        if (UScriptableInteractiveTool* ScriptableTool = Cast<UScriptableInteractiveTool>(Tool))
        {
            UE_LOG(LogTemp, Log, TEXT("Tool is UScriptableInteractiveTool, searching for property set identifier"));

            // Access NamedPropertySets via reflection since it's protected
            FMapProperty* MapProp = FindFProperty<FMapProperty>(UScriptableInteractiveTool::StaticClass(), TEXT("NamedPropertySets"));
            if (MapProp)
            {
                UE_LOG(LogTemp, Log, TEXT("Found NamedPropertySets map property"));
                const void* MapPtr = MapProp->ContainerPtrToValuePtr<void>(ScriptableTool);
                FScriptMapHelper MapHelper(MapProp, MapPtr);

                UE_LOG(LogTemp, Log, TEXT("NamedPropertySets has %d entries"), MapHelper.Num());

                // Search for this PropertySet in the map to find its identifier
                for (int32 i = 0; i < MapHelper.Num(); ++i)
                {
                    uint8* KeyPtr = MapHelper.GetKeyPtr(i);
                    uint8* ValuePtr = MapHelper.GetValuePtr(i);

                    // Get the identifier (key)
                    FString* IdentifierPtr = (FString*)KeyPtr;
                    UE_LOG(LogTemp, Log, TEXT("  Entry %d: Identifier='%s'"), i, **IdentifierPtr);

                    // Get the property set (value)
                    FWeakObjectProperty* ValueProp = CastField<FWeakObjectProperty>(MapProp->ValueProp);
                    if (ValueProp)
                    {
                        TWeakObjectPtr<UScriptableInteractiveToolPropertySet> WeakPropertySet = *(TWeakObjectPtr<UScriptableInteractiveToolPropertySet>*)ValuePtr;
                        UE_LOG(LogTemp, Log, TEXT("    PropertySet=%s, Looking for=%s"),
                            WeakPropertySet.Get() ? *WeakPropertySet.Get()->GetName() : TEXT("null"),
                            *PropertySet->GetName());

                        if (WeakPropertySet.Get() == PropertySet)
                        {
                            // Found it! Get the key (identifier)
                            SetName = *IdentifierPtr;
                            UE_LOG(LogTemp, Warning, TEXT("FOUND MATCH! Using identifier: %s"), *SetName);
                            break;
                        }
                    }
                }
            }
            else
            {
                UE_LOG(LogTemp, Error, TEXT("Could not find NamedPropertySets property via reflection!"));
            }
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("Tool is not a UScriptableInteractiveTool, cannot get property set identifiers"));
        }

        // Fallback to class name if we couldn't find the identifier
        if (SetName.IsEmpty())
        {
            SetName = PropertySet->GetClass()->GetDisplayNameText().ToString();
            if (SetName.IsEmpty())
            {
                SetName = PropertySet->GetClass()->GetName();
            }
        }

        Header->SetText(FText::FromString(SetName));

        // Style header
        FSlateFontInfo HeaderFont = FCoreStyle::GetDefaultFontStyle("Bold", 13);
        Header->SetFont(HeaderFont);
        Header->SetColorAndOpacity(FSlateColor(FLinearColor(0.2f, 0.4f, 0.8f, 1.0f))); // Blue header

        UBorder* HeaderBorder = NewObject<UBorder>(this);
        HeaderBorder->SetPadding(FMargin(5.0f, 8.0f, 5.0f, 5.0f));
        HeaderBorder->AddChild(Header);
        PropertyContainer->AddChild(HeaderBorder);

        // Now add all properties from this property set
        TargetObject = PropertySet;
        TargetObjectPtr = PropertySet;

        int32 PropertyCount = 0;

        for (TFieldIterator<FProperty> PropIt(PropertySet->GetClass()); PropIt; ++PropIt)
        {
            FProperty* Property = *PropIt;

            if (!Property->HasAllPropertyFlags(CPF_Edit))
                continue;

            PropertyCount++;

            // [Copy the entire property row creation code from SetupWithObject here...]
            // Create border, label, editor widget, etc.
            // (Same code as in SetupWithObject from line 49-161)

            UBorder* RowBorder = NewObject<UBorder>(this);
            RowBorder->SetPadding(FMargin(10.0f, 5.0f));
            RowBorder->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f)); // Black background

            UHorizontalBox* PropertyRow = NewObject<UHorizontalBox>(this);

            UTextBlock* Label = NewObject<UTextBlock>(this);
            FString DisplayName = Property->GetDisplayNameText().ToString();
            if (DisplayName.IsEmpty())
            {
                DisplayName = FName::NameToDisplayString(Property->GetName(), false);
            }
            Label->SetText(FText::FromString(DisplayName));

            FSlateFontInfo LabelFont = FCoreStyle::GetDefaultFontStyle("Bold", 11);
            Label->SetFont(LabelFont);
            Label->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, 1.0f))); // White text
            Label->SetMinDesiredWidth(LabelWidth);

            auto LabelSlot = PropertyRow->AddChildToHorizontalBox(Label);
            LabelSlot->SetVerticalAlignment(VAlign_Center);
            LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

            USpacer* Spacer = NewObject<USpacer>(this);
            Spacer->SetSize(FVector2D(10.0f, 1.0f));
            PropertyRow->AddChildToHorizontalBox(Spacer);

            UWidget* EditorWidget = nullptr;
            FName PropertyName = Property->GetFName();

            if (FBoolProperty* BoolProp = CastField<FBoolProperty>(Property))
            {
                EditorWidget = CreateBoolEditor(BoolProp, PropertySet);
            }
            else if (FIntProperty* IntProp = CastField<FIntProperty>(Property))
            {
                EditorWidget = CreateIntEditor(IntProp, PropertySet);
            }
            else if (FFloatProperty* FloatProp = CastField<FFloatProperty>(Property))
            {
                EditorWidget = CreateFloatEditor(FloatProp, PropertySet);
            }
            else if (FDoubleProperty* DoubleProp = CastField<FDoubleProperty>(Property))
            {
                EditorWidget = CreateDoubleEditor(DoubleProp, PropertySet);
            }
            else if (FStrProperty* StrProp = CastField<FStrProperty>(Property))
            {
                EditorWidget = CreateStringEditor(StrProp, PropertySet);
            }
            else if (FNameProperty* NameProp = CastField<FNameProperty>(Property))
            {
                EditorWidget = CreateNameEditor(NameProp, PropertySet);
            }
            else if (FEnumProperty* EnumProp = CastField<FEnumProperty>(Property))
            {
                EditorWidget = CreateEnumEditor(EnumProp, PropertySet);
            }
            else if (FByteProperty* ByteProp = CastField<FByteProperty>(Property))
            {
                if (ByteProp->Enum)
                {
                    EditorWidget = CreateByteEnumEditor(ByteProp, PropertySet);
                }
            }
            else if (FStructProperty* StructProp = CastField<FStructProperty>(Property))
            {
                if (StructProp->Struct == TBaseStructure<FVector>::Get())
                {
                    EditorWidget = CreateVectorEditor(StructProp, PropertySet);
                }
                else if (StructProp->Struct == TBaseStructure<FLinearColor>::Get() ||
                    StructProp->Struct == TBaseStructure<FColor>::Get())
                {
                    EditorWidget = CreateColorEditor(StructProp, PropertySet);
                }
            }

            if (EditorWidget)
            {
                FPropertyEditorBinding Binding;
                Binding.PropertyName = PropertyName;
                Binding.EditorWidget = EditorWidget;
                Binding.Property = Property;
                PropertyBindings.Add(Binding);

                WidgetToPropertyMap.Add(EditorWidget, PropertyName);

                auto EditorSlot = PropertyRow->AddChildToHorizontalBox(EditorWidget);
                EditorSlot->SetVerticalAlignment(VAlign_Center);
                EditorSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

                RowBorder->AddChild(PropertyRow);
                PropertyContainer->AddChild(RowBorder);

                UE_LOG(LogTemp, Log, TEXT("  Added property: %s (Type: %s)"), *DisplayName, *Property->GetClass()->GetName());
            }
        }

        UE_LOG(LogTemp, Log, TEXT("PropertyEditorWidget: Created UI for property set '%s' with %d properties"), *SetName, PropertyCount);
    }
}

void UPropertyEditorWidget::RefreshAllProperties()
{
    if (!TargetObjectPtr.IsValid())
        return;

    // Refresh all editor widgets with current values
    for (FPropertyEditorBinding& Binding : PropertyBindings)
    {
        if (!Binding.Property || !Binding.EditorWidget)
            continue;

        UObject* Target = TargetObjectPtr.Get();

        if (FBoolProperty* BoolProp = CastField<FBoolProperty>(Binding.Property))
        {
            if (UCheckBox* CheckBox = Cast<UCheckBox>(Binding.EditorWidget))
            {
                bool bValue = BoolProp->GetPropertyValue_InContainer(Target);
                CheckBox->SetIsChecked(bValue);
            }
        }
        else if (FIntProperty* IntProp = CastField<FIntProperty>(Binding.Property))
        {
            if (UEditableTextBox* TextBox = Cast<UEditableTextBox>(Binding.EditorWidget))
            {
                int32 Value = IntProp->GetPropertyValue_InContainer(Target);
                TextBox->SetText(FText::AsNumber(Value));
            }
        }
        else if (FFloatProperty* FloatProp = CastField<FFloatProperty>(Binding.Property))
        {
            if (UEditableTextBox* TextBox = Cast<UEditableTextBox>(Binding.EditorWidget))
            {
                float Value = FloatProp->GetPropertyValue_InContainer(Target);
                TextBox->SetText(FText::AsNumber(Value));
            }
        }
        // Add more refresh logic for other types as needed
    }
}

UWidget* UPropertyEditorWidget::CreateBoolEditor(FBoolProperty* BoolProp, UObject* Object)
{
    UCheckBox* CheckBox = NewObject<UCheckBox>(this);
    bool bValue = BoolProp->GetPropertyValue_InContainer(Object);
    CheckBox->SetIsChecked(bValue);

    CheckBox->OnCheckStateChanged.AddDynamic(this, &UPropertyEditorWidget::OnAnyCheckBoxChanged);

    return CheckBox;
}

UWidget* UPropertyEditorWidget::CreateIntEditor(FIntProperty* IntProp, UObject* Object)
{
    UEditableTextBox* TextBox = NewObject<UEditableTextBox>(this);
    int32 Value = IntProp->GetPropertyValue_InContainer(Object);
    TextBox->SetText(FText::AsNumber(Value));
    TextBox->SetMinDesiredWidth(EditorWidth);

    // Style: Dark background so white text is visible
    TextBox->WidgetStyle.BackgroundColor = FLinearColor(0.05f, 0.05f, 0.05f, 1.0f); // Very dark gray/black
    TextBox->WidgetStyle.ForegroundColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f); // White text

    TextBox->OnTextCommitted.AddDynamic(this, &UPropertyEditorWidget::OnAnyTextCommitted);

    return TextBox;
}

UWidget* UPropertyEditorWidget::CreateFloatEditor(FFloatProperty* FloatProp, UObject* Object)
{
    UEditableTextBox* TextBox = NewObject<UEditableTextBox>(this);
    float Value = FloatProp->GetPropertyValue_InContainer(Object);
    TextBox->SetText(FText::AsNumber(Value));
    TextBox->SetMinDesiredWidth(EditorWidth);

    // Style: Dark background so white text is visible
    TextBox->WidgetStyle.BackgroundColor = FLinearColor(0.05f, 0.05f, 0.05f, 1.0f); // Very dark gray/black
    TextBox->WidgetStyle.ForegroundColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f); // White text

    TextBox->OnTextCommitted.AddDynamic(this, &UPropertyEditorWidget::OnAnyTextCommitted);

    return TextBox;
}

UWidget* UPropertyEditorWidget::CreateDoubleEditor(FDoubleProperty* DoubleProp, UObject* Object)
{
    UEditableTextBox* TextBox = NewObject<UEditableTextBox>(this);
    double Value = DoubleProp->GetPropertyValue_InContainer(Object);
    TextBox->SetText(FText::AsNumber(Value));
    TextBox->SetMinDesiredWidth(EditorWidth);

    // Style: Dark background so white text is visible
    TextBox->WidgetStyle.BackgroundColor = FLinearColor(0.05f, 0.05f, 0.05f, 1.0f);
    TextBox->WidgetStyle.ForegroundColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);

    TextBox->OnTextCommitted.AddDynamic(this, &UPropertyEditorWidget::OnAnyTextCommitted);

    return TextBox;
}

UWidget* UPropertyEditorWidget::CreateStringEditor(FStrProperty* StrProp, UObject* Object)
{
    UEditableTextBox* TextBox = NewObject<UEditableTextBox>(this);
    FString Value = StrProp->GetPropertyValue_InContainer(Object);
    TextBox->SetText(FText::FromString(Value));
    TextBox->SetMinDesiredWidth(EditorWidth);

    // Style: Dark background so white text is visible
    TextBox->WidgetStyle.BackgroundColor = FLinearColor(0.05f, 0.05f, 0.05f, 1.0f);
    TextBox->WidgetStyle.ForegroundColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);

    TextBox->OnTextCommitted.AddDynamic(this, &UPropertyEditorWidget::OnAnyTextCommitted);

    return TextBox;
}

UWidget* UPropertyEditorWidget::CreateNameEditor(FNameProperty* NameProp, UObject* Object)
{
    UEditableTextBox* TextBox = NewObject<UEditableTextBox>(this);
    FName Value = NameProp->GetPropertyValue_InContainer(Object);
    TextBox->SetText(FText::FromName(Value));
    TextBox->SetMinDesiredWidth(EditorWidth);

    // Style: Dark background so white text is visible
    TextBox->WidgetStyle.BackgroundColor = FLinearColor(0.05f, 0.05f, 0.05f, 1.0f);
    TextBox->WidgetStyle.ForegroundColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);

    TextBox->OnTextCommitted.AddDynamic(this, &UPropertyEditorWidget::OnAnyTextCommitted);

    return TextBox;
}

UWidget* UPropertyEditorWidget::CreateEnumEditor(FEnumProperty* EnumProp, UObject* Object)
{
    UComboBoxString* ComboBox = NewObject<UComboBoxString>(this);
    UEnum* Enum = EnumProp->GetEnum();

    int64 CurrentValue = EnumProp->GetUnderlyingProperty()->GetSignedIntPropertyValue(
        EnumProp->ContainerPtrToValuePtr<void>(Object));

    for (int32 i = 0; i < Enum->NumEnums() - 1; ++i) // -1 to skip _MAX
    {
        if (!Enum->HasMetaData(TEXT("Hidden"), i))
        {
            FString DisplayName = Enum->GetDisplayNameTextByIndex(i).ToString();
            if (DisplayName.IsEmpty())
            {
                DisplayName = Enum->GetNameStringByIndex(i);
            }
            ComboBox->AddOption(DisplayName);
        }
    }

    FString CurrentDisplayName = Enum->GetDisplayNameTextByValue(CurrentValue).ToString();
    if (CurrentDisplayName.IsEmpty())
    {
        CurrentDisplayName = Enum->GetNameStringByValue(CurrentValue);
    }
    ComboBox->SetSelectedOption(CurrentDisplayName);

    ComboBox->OnSelectionChanged.AddDynamic(this, &UPropertyEditorWidget::OnAnyComboBoxChanged);

    return ComboBox;
}

UWidget* UPropertyEditorWidget::CreateByteEnumEditor(FByteProperty* ByteProp, UObject* Object)
{
    UComboBoxString* ComboBox = NewObject<UComboBoxString>(this);
    UEnum* Enum = ByteProp->Enum;

    uint8 CurrentValue = ByteProp->GetPropertyValue_InContainer(Object);

    for (int32 i = 0; i < Enum->NumEnums() - 1; ++i) // -1 to skip _MAX
    {
        if (!Enum->HasMetaData(TEXT("Hidden"), i))
        {
            FString DisplayName = Enum->GetDisplayNameTextByIndex(i).ToString();
            if (DisplayName.IsEmpty())
            {
                DisplayName = Enum->GetNameStringByIndex(i);
            }
            ComboBox->AddOption(DisplayName);
        }
    }

    FString CurrentDisplayName = Enum->GetDisplayNameTextByValue(CurrentValue).ToString();
    if (CurrentDisplayName.IsEmpty())
    {
        CurrentDisplayName = Enum->GetNameStringByValue(CurrentValue);
    }
    ComboBox->SetSelectedOption(CurrentDisplayName);

    ComboBox->OnSelectionChanged.AddDynamic(this, &UPropertyEditorWidget::OnAnyComboBoxChanged);

    return ComboBox;
}

UWidget* UPropertyEditorWidget::CreateVectorEditor(FStructProperty* StructProp, UObject* Object)
{
    // Create a horizontal box for X, Y, Z
    UHorizontalBox* VectorBox = NewObject<UHorizontalBox>(this);

    FVector* VectorPtr = StructProp->ContainerPtrToValuePtr<FVector>(Object);
    if (!VectorPtr)
        return VectorBox;

    FVector Value = *VectorPtr;

    // Create text boxes for each component
    const TArray<FString> ComponentNames = { TEXT("X"), TEXT("Y"), TEXT("Z") };
    const TArray<double> ComponentValues = { Value.X, Value.Y, Value.Z };

    for (int32 i = 0; i < 3; ++i)
    {
        if (i > 0)
        {
            USpacer* Spacer = NewObject<USpacer>(this);
            Spacer->SetSize(FVector2D(5.0f, 1.0f));
            VectorBox->AddChildToHorizontalBox(Spacer);
        }

        UTextBlock* ComponentLabel = NewObject<UTextBlock>(this);
        ComponentLabel->SetText(FText::FromString(ComponentNames[i] + TEXT(":")));
        VectorBox->AddChildToHorizontalBox(ComponentLabel);

        UEditableTextBox* ComponentTextBox = NewObject<UEditableTextBox>(this);
        ComponentTextBox->SetText(FText::AsNumber(ComponentValues[i]));
        ComponentTextBox->SetMinDesiredWidth(60.0f);

        // For now, show as read-only (full vector editing would need component tracking)
        ComponentTextBox->SetIsReadOnly(true);

        VectorBox->AddChildToHorizontalBox(ComponentTextBox);
    }

    return VectorBox;
}

UWidget* UPropertyEditorWidget::CreateColorEditor(FStructProperty* StructProp, UObject* Object)
{
    // Simple text representation for now
    UTextBlock* ColorText = NewObject<UTextBlock>(this);
    ColorText->SetText(FText::FromString(TEXT("[Color Editor - Not Implemented]")));
    return ColorText;
}

void UPropertyEditorWidget::OnAnyCheckBoxChanged(bool bIsChecked)
{
    if (!TargetObjectPtr.IsValid())
        return;

    // Find which checkbox triggered this - iterate through bindings
    for (FPropertyEditorBinding& Binding : PropertyBindings)
    {
        if (UCheckBox* CheckBox = Cast<UCheckBox>(Binding.EditorWidget))
        {
            if (CheckBox->GetCheckedState() == (bIsChecked ? ECheckBoxState::Checked : ECheckBoxState::Unchecked))
            {
                if (FBoolProperty* BoolProp = CastField<FBoolProperty>(Binding.Property))
                {
                    BoolProp->SetPropertyValue_InContainer(TargetObjectPtr.Get(), bIsChecked);
                    UE_LOG(LogTemp, Log, TEXT("PropertyEditorWidget: Changed %s to %s"),
                        *Binding.PropertyName.ToString(), bIsChecked ? TEXT("true") : TEXT("false"));
                }
                break;
            }
        }
    }
}

void UPropertyEditorWidget::OnAnyTextCommitted(const FText& NewText, ETextCommit::Type CommitType)
{
    if (!TargetObjectPtr.IsValid())
        return;

    // Find which textbox triggered this by checking focus
    UObject* Target = TargetObjectPtr.Get();
    FString TextValue = NewText.ToString();

    for (FPropertyEditorBinding& Binding : PropertyBindings)
    {
        UEditableTextBox* TextBox = Cast<UEditableTextBox>(Binding.EditorWidget);
        if (!TextBox)
            continue;

        // Check if this textbox has the same text (just committed)
        if (TextBox->GetText().ToString() == TextValue)
        {
            if (FIntProperty* IntProp = CastField<FIntProperty>(Binding.Property))
            {
                int32 NewValue = FCString::Atoi(*TextValue);
                IntProp->SetPropertyValue_InContainer(Target, NewValue);
                UE_LOG(LogTemp, Log, TEXT("PropertyEditorWidget: Changed %s to %d"), *Binding.PropertyName.ToString(), NewValue);
                break;
            }
            else if (FFloatProperty* FloatProp = CastField<FFloatProperty>(Binding.Property))
            {
                float NewValue = FCString::Atof(*TextValue);
                FloatProp->SetPropertyValue_InContainer(Target, NewValue);
                UE_LOG(LogTemp, Log, TEXT("PropertyEditorWidget: Changed %s to %f"), *Binding.PropertyName.ToString(), NewValue);
                break;
            }
            else if (FDoubleProperty* DoubleProp = CastField<FDoubleProperty>(Binding.Property))
            {
                double NewValue = FCString::Atod(*TextValue);
                DoubleProp->SetPropertyValue_InContainer(Target, NewValue);
                UE_LOG(LogTemp, Log, TEXT("PropertyEditorWidget: Changed %s to %f"), *Binding.PropertyName.ToString(), NewValue);
                break;
            }
            else if (FStrProperty* StrProp = CastField<FStrProperty>(Binding.Property))
            {
                StrProp->SetPropertyValue_InContainer(Target, TextValue);
                UE_LOG(LogTemp, Log, TEXT("PropertyEditorWidget: Changed %s to %s"), *Binding.PropertyName.ToString(), *TextValue);
                break;
            }
            else if (FNameProperty* NameProp = CastField<FNameProperty>(Binding.Property))
            {
                FName NewValue = FName(*TextValue);
                NameProp->SetPropertyValue_InContainer(Target, NewValue);
                UE_LOG(LogTemp, Log, TEXT("PropertyEditorWidget: Changed %s to %s"), *Binding.PropertyName.ToString(), *TextValue);
                break;
            }
        }
    }
}

void UPropertyEditorWidget::OnAnyComboBoxChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
    if (!TargetObjectPtr.IsValid())
        return;

    UObject* Target = TargetObjectPtr.Get();

    // Find which combobox triggered this
    for (FPropertyEditorBinding& Binding : PropertyBindings)
    {
        UComboBoxString* ComboBox = Cast<UComboBoxString>(Binding.EditorWidget);
        if (!ComboBox)
            continue;

        if (ComboBox->GetSelectedOption() == SelectedItem)
        {
            if (FEnumProperty* EnumProp = CastField<FEnumProperty>(Binding.Property))
            {
                UEnum* Enum = EnumProp->GetEnum();
                int64 NewValue = Enum->GetValueByNameString(SelectedItem);
                EnumProp->GetUnderlyingProperty()->SetIntPropertyValue(
                    EnumProp->ContainerPtrToValuePtr<void>(Target), NewValue);
                UE_LOG(LogTemp, Log, TEXT("PropertyEditorWidget: Changed %s to %s"), *Binding.PropertyName.ToString(), *SelectedItem);
                break;
            }
            else if (FByteProperty* ByteProp = CastField<FByteProperty>(Binding.Property))
            {
                if (ByteProp->Enum)
                {
                    UEnum* Enum = ByteProp->Enum;
                    int64 NewValue = Enum->GetValueByNameString(SelectedItem);
                    ByteProp->SetPropertyValue_InContainer(Target, (uint8)NewValue);
                    UE_LOG(LogTemp, Log, TEXT("PropertyEditorWidget: Changed %s to %s"), *Binding.PropertyName.ToString(), *SelectedItem);
                    break;
                }
            }
        }
    }
}

FPropertyEditorBinding* UPropertyEditorWidget::FindBinding(FName PropertyName)
{
    for (FPropertyEditorBinding& Binding : PropertyBindings)
    {
        if (Binding.PropertyName == PropertyName)
        {
            return &Binding;
        }
    }
    return nullptr;
}
