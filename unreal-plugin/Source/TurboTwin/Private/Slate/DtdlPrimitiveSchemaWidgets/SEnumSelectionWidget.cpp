// Copyright 2026 Arvikasoft.

/**
 * @file SEnumSelectionWidget.cpp
 * @brief Implementation of SEnumSelectionWidget for Enum property selection.
 */

#include "Slate/DtdlPrimitiveSchemaWidgets/SEnumSelectionWidget.h"
#include "SlateOptMacros.h"

BEGIN_SLATE_FUNCTION_BUILD_OPTIMIZATION

void SEnumSelectionWidget::Construct(const FArguments& InArgs)
{
	// Cache initial data and common properties
	_Data = InArgs._Data;
	InitPrimitive(InArgs._Name, InArgs._Type, InArgs._ReadOnly);
	_bNameVisible = InArgs._NameVisible;

	// Build option items from the data
	RefreshOptions();

	// Build widget hierarchy: Name label + Dropdown
	ChildSlot
	[
		SNew(SHorizontalBox)
			// Property name label
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				ADD_NAME()
			]
			// Dropdown combobox for enum selection
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				SAssignNew(_ComboBox, SComboBox<TSharedPtr<FString>>)
					.IsEnabled_Lambda([this]() -> bool
						{
							return !_bReadOnly;
						})
					.OptionsSource(&_OptionItems)
					.OnGenerateWidget(this, &SEnumSelectionWidget::GenerateComboBoxRow)
					.OnSelectionChanged(this, &SEnumSelectionWidget::OnSelectionChanged)
					.InitiallySelectedItem(_SelectedItem)
					[
						SNew(STextBlock)
							.Font(CustomSlateStyles::_LabelFont8())
							.Text(this, &SEnumSelectionWidget::GetSelectedText)
					]
			]
	];
}

void SEnumSelectionWidget::RefreshOptions()
{
	_OptionItems.Empty();
	_SelectedItem.Reset();

	// Build option items from option names
	for (int32 i = 0; i < _Data.OptionNames.Num(); ++i)
	{
		TSharedPtr<FString> Item = MakeShareable(new FString(_Data.OptionNames[i]));
		_OptionItems.Add(Item);

		// Set selected item based on SelectedValue
		if (i < _Data.OptionValues.Num() && _Data.OptionValues[i] == _Data.SelectedValue)
		{
			_SelectedItem = Item;
		}
	}

	// Default to first item if no selection
	if (!_SelectedItem.IsValid() && _OptionItems.Num() > 0)
	{
		_SelectedItem = _OptionItems[0];
		if (_Data.OptionValues.Num() > 0)
		{
			_Data.SelectedValue = _Data.OptionValues[0];
		}
	}
}

TSharedRef<SWidget> SEnumSelectionWidget::GenerateComboBoxRow(TSharedPtr<FString> InItem)
{
	return SNew(STextBlock)
		.Font(CustomSlateStyles::_LabelFont8())
		.Text(FText::FromString(InItem.IsValid() ? *InItem : TEXT("")));
}

void SEnumSelectionWidget::OnSelectionChanged(TSharedPtr<FString> NewValue, ESelectInfo::Type SelectInfo)
{
	if (!NewValue.IsValid())
	{
		return;
	}

	_SelectedItem = NewValue;

	// Find the index of the selected option name and get the corresponding value
	for (int32 i = 0; i < _Data.OptionNames.Num(); ++i)
	{
		if (_Data.OptionNames[i] == *NewValue)
		{
			if (i < _Data.OptionValues.Num())
			{
				_Data.SelectedValue = _Data.OptionValues[i];
				UE_LOG(LogTemp, Log, TEXT("Enum property '%s' selected: %s (value: %s)"),
					*_Name, **NewValue, *_Data.SelectedValue);

				// Broadcast selection change delegate
				if (OnSelectionChangedDelegate.IsBound())
				{
					OnSelectionChangedDelegate.Execute(_Name, _Data.SelectedValue);
				}
			}
			break;
		}
	}
}

FText SEnumSelectionWidget::GetSelectedText() const
{
	if (_SelectedItem.IsValid())
	{
		return FText::FromString(*_SelectedItem);
	}
	return FText::FromString(TEXT("Select..."));
}

void SEnumSelectionWidget::SetData(const FSTDBEnumProperty& InData)
{
	_Data = InData;
	RefreshOptions();

	if (_ComboBox.IsValid())
	{
		_ComboBox->RefreshOptions();
		if (_SelectedItem.IsValid())
		{
			_ComboBox->SetSelectedItem(_SelectedItem);
		}
	}
}

END_SLATE_FUNCTION_BUILD_OPTIMIZATION
