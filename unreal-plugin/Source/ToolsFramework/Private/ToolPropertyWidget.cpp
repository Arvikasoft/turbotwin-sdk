// Copyright 2026 Arvikasoft.

#include "ToolPropertyWidget.h"

#include "InteractiveTool.h"
#include "ScriptableInteractiveTool.h"

#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

#include "UObject/UnrealType.h"
#include "UObject/WeakObjectPtr.h"

void UToolPropertyWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	PropertyContainer.Reset();
}

TSharedRef<SWidget> UToolPropertyWidget::RebuildWidget()
{
	SAssignNew(PropertyContainer, SScrollBox)
		+ SScrollBox::Slot()
		[
			SNew(SSpacer)
				.Size(FVector2D(1.f, 1.f))
		];

	auto CountEditableProps = [](UObject* Obj) -> int32
		{
			if (!Obj) return 0;
			int32 C = 0;
			for (TFieldIterator<FProperty> It(Obj->GetClass()); It; ++It)
			{
				if ((*It)->HasAllPropertyFlags(CPF_Edit)) ++C;
			}
			return C;
		};

	int32 TotalToReserve = 0;
	if (TargetObjectPtr.IsValid())
	{
		TotalToReserve = CountEditableProps(TargetObjectPtr.Get());
	}
	else if (PendingPropertySets.Num() > 0)
	{
		for (const TWeakObjectPtr<UObject>& SetObj : PendingPropertySets)
		{
			if (SetObj.IsValid()) TotalToReserve += CountEditableProps(SetObj.Get());
		}
	}
	if (TotalToReserve > 0)
	{
		PropertyBindings.Reserve(PropertyBindings.Num() + TotalToReserve);
	}

	if (TargetObjectPtr.IsValid())
	{
		ClearUI();
		PropertyBindings.Reserve(PropertyBindings.Num() + TotalToReserve);
		BuildForObject(TargetObjectPtr.Get());
	}
	else if (PendingPropertySets.Num() > 0)
	{
		ClearUI();
		PropertyBindings.Reserve(PropertyBindings.Num() + TotalToReserve);
		for (const TWeakObjectPtr<UObject>& SetObj : PendingPropertySets)
		{
			if (!SetObj.IsValid())
				continue;

			PropertyContainer->AddSlot()
				[
					SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(5.f, 8.f, 5.f, 5.f)
						[
							SNew(STextBlock)
								.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
#if WITH_EDITOR
								.Text(FText::FromString(SetObj->GetClass()->GetDisplayNameText().ToString()))
#else
								.Text(FText::FromString(SetObj->GetClass()->GetName()))
#endif
						]
				];

			BuildForObject(SetObj.Get());
		}
	}

	return PropertyContainer.ToSharedRef();
}

void UToolPropertyWidget::ClearUI()
{
	if (PropertyContainer.IsValid())
	{
		PropertyContainer->ClearChildren();
	}
	PropertyBindings.Reset();
}

void UToolPropertyWidget::SetupWithObject(UObject* InObject)
{
	TargetObject = InObject;
	TargetObjectPtr = InObject;
	PendingPropertySets.Reset();

	if (PropertyContainer.IsValid())
	{
		int32 Total = 0;
		if (TargetObjectPtr.IsValid())
		{
			for (TFieldIterator<FProperty> It(TargetObjectPtr->GetClass()); It; ++It)
			{
				if ((*It)->HasAllPropertyFlags(CPF_Edit)) ++Total;
			}
		}
		PropertyBindings.Reserve(PropertyBindings.Num() + Total);

		ClearUI();
		if (TargetObjectPtr.IsValid())
		{
			BuildForObject(TargetObjectPtr.Get());
		}
	}
}

void UToolPropertyWidget::SetupWithTool(UInteractiveTool* Tool)
{
	PropertyBindings.Reset();
	PendingPropertySets.Reset();

	if (!Tool)
	{
		TargetObject = nullptr;
		TargetObjectPtr = nullptr;
		ClearUI();
		return;
	}

	TArray<UObject*> PropertySets = Tool->GetToolProperties(true);
	int32 Total = 0;
	for (UObject* SetObj : PropertySets)
	{
		if (SetObj)
		{
			PendingPropertySets.Add(SetObj);
			for (TFieldIterator<FProperty> It(SetObj->GetClass()); It; ++It)
			{
				if ((*It)->HasAllPropertyFlags(CPF_Edit)) { ++Total; }
			}
		}
	}

	if (!PropertyContainer.IsValid())
	{
		return;
	}

	if (Total > 0)
	{
		PropertyBindings.Reserve(PropertyBindings.Num() + Total);
	}

	ClearUI();

	for (const TWeakObjectPtr<UObject>& W : PendingPropertySets)
	{
		if (!W.IsValid()) { continue; }

		PropertyContainer->AddSlot()
			[
				SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(5.f, 8.f, 5.f, 5.f)
					[
						SNew(STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
#if WITH_EDITOR
							.Text(FText::FromString(W->GetClass()->GetDisplayNameText().ToString()))
#else
							.Text(FText::FromString(W->GetClass()->GetName()))
#endif
					]
			];

		BuildForObject(W.Get());
	}

	TargetObject = nullptr;
	TargetObjectPtr.Reset();
}

void UToolPropertyWidget::BuildForObject(UObject* InObject)
{
	if (!PropertyContainer.IsValid() || !InObject) return;

	for (TFieldIterator<FProperty> It(InObject->GetClass()); It; ++It)
	{
		FProperty* Prop = *It;
		if (!Prop->HasAllPropertyFlags(CPF_Edit))
			continue;

		BuildRowForProperty(InObject, Prop);
	}
}

FString UToolPropertyWidget::DisplayNameForProperty(FProperty* Property)
{
	if (!Property) return TEXT("");
#if WITH_EDITOR
	const FText DN = Property->GetDisplayNameText();
	if (!DN.IsEmpty()) return DN.ToString();
#endif
	return FName::NameToDisplayString(Property->GetName(), false);
}

void UToolPropertyWidget::AddLabeledRow(const FString& Label, TSharedRef<SWidget> Editor)
{
	PropertyContainer->AddSlot()
		.Padding(10.f, 5.f)
		[
			SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						.Text(FText::FromString(Label))
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SSpacer).Size(FVector2D(10.f, 1.f))
				]

				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				.VAlign(VAlign_Center)
				[
					SNew(SBox)
						.MinDesiredWidth(EditorWidth)
						[
							Editor
						]
				]
		];
}

void UToolPropertyWidget::BuildRowForProperty(UObject* Owner, FProperty* Property)
{
	const FString Label = DisplayNameForProperty(Property);
	PropertyBindings.AddDefaulted();
	FToolPropertyBinding_Slate& Binding = PropertyBindings.Last();
	Binding.Owner = Owner;                 
	Binding.Property = Property;
	Binding.PropertyName = Property->GetFName();

	TSharedRef<SWidget> Editor = SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8)).Text(FText::FromString(TEXT("Unsupported")));

	if (FBoolProperty* BoolProp = CastField<FBoolProperty>(Property))
	{
		Editor = CreateBoolEditor(BoolProp, Owner, Property, Binding.PropertyName, Binding);
	}
	else if (FIntProperty* IntProp = CastField<FIntProperty>(Property))
	{
		Editor = CreateNumericEditor(IntProp, Owner, Binding.PropertyName, Binding);
	}
	else if (FFloatProperty* FloatProp = CastField<FFloatProperty>(Property))
	{
		Editor = CreateNumericEditor(FloatProp, Owner, Binding.PropertyName, Binding);
	}
	else if (FDoubleProperty* DoubleProp = CastField<FDoubleProperty>(Property))
	{
		Editor = CreateNumericEditor(DoubleProp, Owner, Binding.PropertyName, Binding);
	}
	else if (FStrProperty* StrProp = CastField<FStrProperty>(Property))
	{
		Editor = CreateStringEditor(StrProp, Owner, Binding.PropertyName, Binding);
	}
	else if (FNameProperty* NameProp = CastField<FNameProperty>(Property))
	{
		Editor = CreateNameEditor(NameProp, Owner, Binding.PropertyName, Binding);
	}
	else if (FEnumProperty* EnumProp = CastField<FEnumProperty>(Property))
	{
		Editor = CreateEnumEditor(EnumProp, Owner, Binding.PropertyName, Binding);
	}
	else if (FByteProperty* ByteProp = CastField<FByteProperty>(Property))
	{
		if (ByteProp->Enum)
		{
			Editor = CreateByteEnumEditor(ByteProp, Owner, Binding.PropertyName, Binding);
		}
	}
	else if (FStructProperty* StructProp = CastField<FStructProperty>(Property))
	{
		if (StructProp->Struct == TBaseStructure<FVector>::Get())
		{
			Editor = CreateVectorEditor(StructProp, Owner, Binding.PropertyName, Binding);
		}
		else if (StructProp->Struct == TBaseStructure<FLinearColor>::Get() ||
			StructProp->Struct == TBaseStructure<FColor>::Get())
		{
			Editor = CreateColorEditor(StructProp, Owner, Binding.PropertyName, Binding);
		}
	}

	Binding.EditorWidget = Editor;
	AddLabeledRow(Label, Editor);
}

TSharedRef<SWidget> UToolPropertyWidget::CreateBoolEditor(
	FBoolProperty* BoolProp, UObject* Owner, FProperty*, FName, FToolPropertyBinding_Slate& OutBinding)
{
	const bool bValue = BoolProp->GetPropertyValue_InContainer(Owner);

	TSharedPtr<SCheckBox> Check;
	TSharedRef<SWidget> W =
		SAssignNew(Check, SCheckBox)
		.IsChecked(bValue ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
		.OnCheckStateChanged_Lambda([this, BindingPtr = &OutBinding](ECheckBoxState NewState)
			{
				OnCheckBoxChanged(NewState, BindingPtr);
			});

	OutBinding.CheckBox = Check;
	return W;
}

TSharedRef<SWidget> UToolPropertyWidget::CreateNumericEditor(
	FProperty* NumProp, UObject* Owner, FName, FToolPropertyBinding_Slate& OutBinding)
{
	auto GetAsText = [&]() -> FText
		{
			if (auto* IntP = CastField<FIntProperty>(NumProp))
				return FText::AsNumber(IntP->GetPropertyValue_InContainer(Owner));
			if (auto* FloatP = CastField<FFloatProperty>(NumProp))
				return FText::AsNumber(FloatP->GetPropertyValue_InContainer(Owner));
			if (auto* DoubleP = CastField<FDoubleProperty>(NumProp))
				return FText::AsNumber(DoubleP->GetPropertyValue_InContainer(Owner));
			return FText::FromString(TEXT("0"));
		};

	TSharedPtr<SEditableTextBox> TB;
	TSharedRef<SWidget> W =
		SAssignNew(TB, SEditableTextBox)
		.Text(GetAsText())
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
		.OnTextCommitted_Lambda([this, NumProp, Owner, BindingPtr = &OutBinding](const FText& NewText, ETextCommit::Type CommitType)
			{
				BindingPtr->Property = NumProp;
				OnTextCommitted(NewText, CommitType, BindingPtr);
			});

	OutBinding.TextBox = TB;
	return W;
}

TSharedRef<SWidget> UToolPropertyWidget::CreateStringEditor(
	FStrProperty* StrProp, UObject* Owner, FName, FToolPropertyBinding_Slate& OutBinding)
{
	const FString Value = StrProp->GetPropertyValue_InContainer(Owner);

	TSharedPtr<SEditableTextBox> TB;
	TSharedRef<SWidget> W =
		SAssignNew(TB, SEditableTextBox)
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
		.Text(FText::FromString(Value))
		.OnTextCommitted_Lambda([this, BindingPtr = &OutBinding](const FText& NewText, ETextCommit::Type CommitType)
			{
				OnTextCommitted(NewText, CommitType, BindingPtr);
			});

	OutBinding.TextBox = TB;
	return W;
}

TSharedRef<SWidget> UToolPropertyWidget::CreateNameEditor(
	FNameProperty* NameProp, UObject* Owner, FName, FToolPropertyBinding_Slate& OutBinding)
{
	const FName Value = NameProp->GetPropertyValue_InContainer(Owner);

	TSharedPtr<SEditableTextBox> TB;
	TSharedRef<SWidget> W =
		SAssignNew(TB, SEditableTextBox)
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
		.Text(FText::FromName(Value))
		.OnTextCommitted_Lambda([this, BindingPtr = &OutBinding](const FText& NewText, ETextCommit::Type CommitType)
			{
				OnTextCommitted(NewText, CommitType, BindingPtr);
			});

	OutBinding.TextBox = TB;
	return W;
}

TSharedRef<SWidget> UToolPropertyWidget::CreateEnumEditor(
	FEnumProperty* EnumProp, UObject* Owner, FName, FToolPropertyBinding_Slate& OutBinding)
{
	UEnum* Enum = EnumProp->GetEnum();
	OutBinding.Options.Reset();

	const int64 CurrentValue = EnumProp->GetUnderlyingProperty()->GetSignedIntPropertyValue(
		EnumProp->ContainerPtrToValuePtr<void>(Owner));

	for (int32 i = 0; i < Enum->NumEnums() - 1; ++i)
	{
#if WITH_EDITOR
		if (!Enum->HasMetaData(TEXT("Hidden"), i))
#endif
		{
			OutBinding.Options.Add(MakeShared<FString>(Enum->GetNameStringByIndex(i)));
		}
	}

	FString CurrentName = Enum->GetNameStringByValue(CurrentValue);

	TSharedPtr<FString> InitiallySelected;
	for (const TSharedPtr<FString>& Opt : OutBinding.Options)
	{
		if (*Opt == CurrentName) { InitiallySelected = Opt; break; }
	}
	if (!InitiallySelected && OutBinding.Options.Num() > 0) InitiallySelected = OutBinding.Options[0];

	auto ResolveDisplay = [Enum](const FString& Name) -> FText
		{
			if (!Enum) return FText::GetEmpty();
			const int64 Val = Enum->GetValueByName(FName(*Name));
			return Enum->GetDisplayNameTextByValue(Val);
		};

	TSharedPtr<SComboBox<TSharedPtr<FString>>> Combo;
	TSharedPtr<STextBlock> Display;

	TSharedRef<SWidget> W =
		SAssignNew(Combo, SComboBox<TSharedPtr<FString>>)
		.OptionsSource(&OutBinding.Options)
		.OnGenerateWidget_Lambda([ResolveDisplay](TSharedPtr<FString> In)
			{
				return SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8)).Text(In.IsValid() ? ResolveDisplay(*In) : FText::GetEmpty());
			})
		.OnSelectionChanged_Lambda([this, ResolveDisplay, BindingPtr = &OutBinding, Display](TSharedPtr<FString> NewSel, ESelectInfo::Type Type)
			{
				if (Display.IsValid())
				{
					Display->SetText(NewSel.IsValid() ? ResolveDisplay(*NewSel) : FText::GetEmpty());
				}
				OnEnumChanged(NewSel, Type, BindingPtr);
			})
		.InitiallySelectedItem(InitiallySelected)
		[
			SAssignNew(Display, STextBlock)
				.Text(ResolveDisplay(CurrentName))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
		];

	OutBinding.Combo = Combo;
	return W;
}

TSharedRef<SWidget> UToolPropertyWidget::CreateByteEnumEditor(
	FByteProperty* ByteProp, UObject* Owner, FName, FToolPropertyBinding_Slate& OutBinding)
{
	if (!ByteProp->Enum)
	{
		return SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8)).Text(FText::FromString(TEXT("Byte")));
	}

	UEnum* Enum = ByteProp->Enum;
	OutBinding.Options.Reset();

	const uint8 CurrentValue = ByteProp->GetPropertyValue_InContainer(Owner);

	for (int32 i = 0; i < Enum->NumEnums() - 1; ++i)
	{
#if WITH_EDITOR
		if (!Enum->HasMetaData(TEXT("Hidden"), i))
#endif
		{
			OutBinding.Options.Add(MakeShared<FString>(Enum->GetNameStringByIndex(i)));
		}
	}

	FString CurrentName = Enum->GetNameStringByValue(CurrentValue);

	TSharedPtr<FString> InitiallySelected;
	for (const TSharedPtr<FString>& Opt : OutBinding.Options)
	{
		if (*Opt == CurrentName) { InitiallySelected = Opt; break; }
	}
	if (!InitiallySelected && OutBinding.Options.Num() > 0) InitiallySelected = OutBinding.Options[0];

	auto ResolveDisplay = [Enum](const FString& Name) -> FText
		{
			if (!Enum) return FText::GetEmpty();
			const int64 Val = Enum->GetValueByName(FName(*Name));
			return Enum->GetDisplayNameTextByValue(Val);
		};

	TSharedPtr<SComboBox<TSharedPtr<FString>>> Combo;
	TSharedPtr<STextBlock> Display;

	TSharedRef<SWidget> W =
		SAssignNew(Combo, SComboBox<TSharedPtr<FString>>)
		.OptionsSource(&OutBinding.Options)
		.OnGenerateWidget_Lambda([ResolveDisplay](TSharedPtr<FString> In)
			{
				return SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8)).Text(In.IsValid() ? ResolveDisplay(*In) : FText::GetEmpty());
			})
		.OnSelectionChanged_Lambda([this, ResolveDisplay, BindingPtr = &OutBinding, Display](TSharedPtr<FString> NewSel, ESelectInfo::Type Type)
			{
				if (Display.IsValid())
				{
					Display->SetText(NewSel.IsValid() ? ResolveDisplay(*NewSel) : FText::GetEmpty());
				}
				OnEnumChanged(NewSel, Type, BindingPtr);
			})
		.InitiallySelectedItem(InitiallySelected)
		[
			SAssignNew(Display, STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
				.Text(ResolveDisplay(CurrentName))
		];

	OutBinding.Combo = Combo;
	return W;
}

TSharedRef<SWidget> UToolPropertyWidget::CreateVectorEditor(
	FStructProperty* StructProp, UObject* Owner, FName, FToolPropertyBinding_Slate&)
{
	const FVector* Vec = StructProp->ContainerPtrToValuePtr<FVector>(Owner);
	const FVector V = Vec ? *Vec : FVector::ZeroVector;

	return
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8)).Text(FText::FromString(FString::Printf(TEXT("X: %.3f"), V.X)))
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(5, 0)
		[
			SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8)).Text(FText::FromString(FString::Printf(TEXT("Y: %.3f"), V.Y)))
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(5, 0)
		[
			SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8)).Text(FText::FromString(FString::Printf(TEXT("Z: %.3f"), V.Z)))
		];
}

TSharedRef<SWidget> UToolPropertyWidget::CreateColorEditor(
	FStructProperty*, UObject*, FName, FToolPropertyBinding_Slate&)
{
	return SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8)).Text(FText::FromString(TEXT("[Color Editor - Not Implemented]")));
}

void UToolPropertyWidget::OnCheckBoxChanged(ECheckBoxState NewState, FToolPropertyBinding_Slate* Binding)
{
	if (!Binding || !Binding->Owner.IsValid() || !Binding->Property) return;

	if (FBoolProperty* BoolProp = CastField<FBoolProperty>(Binding->Property))
	{
		BoolProp->SetPropertyValue_InContainer(Binding->Owner.Get(), NewState == ECheckBoxState::Checked);
		UE_LOG(LogTemp, Verbose, TEXT("ToolPropertyWidget: %s set to %s"),
			*Binding->PropertyName.ToString(),
			NewState == ECheckBoxState::Checked ? TEXT("true") : TEXT("false"));
	}
}

void UToolPropertyWidget::OnTextCommitted(const FText& NewText, ETextCommit::Type /*CommitType*/, FToolPropertyBinding_Slate* Binding)
{
	if (!Binding || !Binding->Owner.IsValid() || !Binding->Property) return;

	UObject* Target = Binding->Owner.Get();
	const FString Str = NewText.ToString();

	if (auto* IntP = CastField<FIntProperty>(Binding->Property))
	{
		IntP->SetPropertyValue_InContainer(Target, FCString::Atoi(*Str));
	}
	else if (auto* FloatP = CastField<FFloatProperty>(Binding->Property))
	{
		FloatP->SetPropertyValue_InContainer(Target, FCString::Atof(*Str));
	}
	else if (auto* DoubleP = CastField<FDoubleProperty>(Binding->Property))
	{
		DoubleP->SetPropertyValue_InContainer(Target, FCString::Atod(*Str));
	}
	else if (auto* StrP = CastField<FStrProperty>(Binding->Property))
	{
		StrP->SetPropertyValue_InContainer(Target, Str);
	}
	else if (auto* NameP = CastField<FNameProperty>(Binding->Property))
	{
		NameP->SetPropertyValue_InContainer(Target, FName(*Str));
	}

	UE_LOG(LogTemp, Verbose, TEXT("ToolPropertyWidget: %s <- %s"),
		*Binding->PropertyName.ToString(), *Str);
}

void UToolPropertyWidget::OnEnumChanged(TSharedPtr<FString> NewSelection, ESelectInfo::Type /*SelectionType*/, FToolPropertyBinding_Slate* Binding)
{
	if (!Binding || !Binding->Owner.IsValid() || !Binding->Property || !NewSelection.IsValid()) return;

	UObject* Target = Binding->Owner.Get();
	const FString& SelectedName = *NewSelection; // raw enum name

	if (FEnumProperty* EnumProp = CastField<FEnumProperty>(Binding->Property))
	{
		if (UEnum* Enum = EnumProp->GetEnum())
		{
			const int64 Value = Enum->GetValueByName(FName(*SelectedName));
			EnumProp->GetUnderlyingProperty()->SetIntPropertyValue(
				EnumProp->ContainerPtrToValuePtr<void>(Target), Value);
		}
	}
	else if (FByteProperty* ByteProp = CastField<FByteProperty>(Binding->Property))
	{
		if (UEnum* Enum = ByteProp->Enum)
		{
			const int64 Value = Enum->GetValueByName(FName(*SelectedName));
			ByteProp->SetPropertyValue_InContainer(Target, static_cast<uint8>(Value));
		}
	}

	UE_LOG(LogTemp, Verbose, TEXT("ToolPropertyWidget: %s <- %s"),
		*Binding->PropertyName.ToString(), *SelectedName);
}

// -------------------- Refresh --------------------

void UToolPropertyWidget::RefreshAllProperties()
{
	for (FToolPropertyBinding_Slate& B : PropertyBindings)
	{
		if (!B.Owner.IsValid() || !B.Property) continue;

		UObject* Target = B.Owner.Get();

		if (B.CheckBox.IsValid())
		{
			if (auto* BoolP = CastField<FBoolProperty>(B.Property))
			{
				const bool bVal = BoolP->GetPropertyValue_InContainer(Target);
				B.CheckBox.Pin()->SetIsChecked(bVal ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
			}
		}
		else if (B.TextBox.IsValid())
		{
			if (auto* IntP = CastField<FIntProperty>(B.Property))
			{
				B.TextBox.Pin()->SetText(FText::AsNumber(IntP->GetPropertyValue_InContainer(Target)));
			}
			else if (auto* FloatP = CastField<FFloatProperty>(B.Property))
			{
				B.TextBox.Pin()->SetText(FText::AsNumber(FloatP->GetPropertyValue_InContainer(Target)));
			}
			else if (auto* DoubleP = CastField<FDoubleProperty>(B.Property))
			{
				B.TextBox.Pin()->SetText(FText::AsNumber(DoubleP->GetPropertyValue_InContainer(Target)));
			}
			else if (auto* StrP = CastField<FStrProperty>(B.Property))
			{
				B.TextBox.Pin()->SetText(FText::FromString(StrP->GetPropertyValue_InContainer(Target)));
			}
			else if (auto* NameP = CastField<FNameProperty>(B.Property))
			{
				B.TextBox.Pin()->SetText(FText::FromName(NameP->GetPropertyValue_InContainer(Target)));
			}
		}
		else if (B.Combo.IsValid())
		{
			TSharedPtr<SComboBox<TSharedPtr<FString>>> Combo = B.Combo.Pin();
			if (!Combo.IsValid()) continue;

			if (auto* EnumProp = CastField<FEnumProperty>(B.Property))
			{
				if (UEnum* Enum = EnumProp->GetEnum())
				{
					const int64 CurrentValue = EnumProp->GetUnderlyingProperty()->GetSignedIntPropertyValue(
						EnumProp->ContainerPtrToValuePtr<void>(Target));
					const FString CurrentName = Enum->GetNameStringByValue(CurrentValue);
					for (const TSharedPtr<FString>& Opt : B.Options)
					{
						if (*Opt == CurrentName) { Combo->SetSelectedItem(Opt); break; }
					}
				}
			}
			else if (auto* ByteProp = CastField<FByteProperty>(B.Property))
			{
				if (UEnum* Enum = ByteProp->Enum)
				{
					const uint8 CurrentValue = ByteProp->GetPropertyValue_InContainer(Target);
					const FString CurrentName = Enum->GetNameStringByValue(CurrentValue);
					for (const TSharedPtr<FString>& Opt : B.Options)
					{
						if (*Opt == CurrentName) { Combo->SetSelectedItem(Opt); break; }
					}
				}
			}
		}
	}
}
