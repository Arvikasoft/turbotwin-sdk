// Copyright 2026 Arvikasoft.

/**
 * @file SEnumSubWidget.cpp
 * @brief Implementation of SEnumSubWidget for displaying/editing enum types.
 */

#include "Slate/DtdlComplexSchemaWidgets/SEnumSubWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"

// Slate core widgets
#include "Widgets/Views/STableViewBase.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SExpandableArea.h"

/**
 * Constructs the widget tree including header with label, entry count,
 * add/delete buttons, and an expandable list view for enum entries.
 */
void SEnumSubWidget::Construct(const FArguments& InArgs)
{
	// Cache construction arguments
	_bReadOnly = InArgs._bReadOnly;
	_Label = InArgs._Label;
	_EnumType = InArgs._EnumType;

	// Build the widget hierarchy
	ChildSlot
	[
		SAssignNew(_ExpandableArea, SExpandableArea)
			.InitiallyCollapsed(true)
			.HeaderContent()
			[
				SNew(SHorizontalBox)
					// Label slot
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					[
						SNew(SBox)
							.HAlign(HAlign_Left)
							.VAlign(VAlign_Center)
							.Padding(CustomSlateStyles::_Padding4)
							[
								SNew(STextBlock)
									.Text(_Label)
									.Font(CustomSlateStyles::_LabelFont8())
							]
					]
					// Controls slot (count + add + delete)
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					[
						SNew(SHorizontalBox)
							// Entry count
							+ SHorizontalBox::Slot()
							.AutoWidth()
							.HAlign(HAlign_Left)
							.VAlign(VAlign_Center)
							[
								SNew(SBox)
									.HAlign(HAlign_Center)
									.VAlign(VAlign_Center)
									.Padding(-15.f, 0.f, 0.f, 0.f)
									[
										SAssignNew(_EntriesCountTextBlock, STextBlock)
											.Text(FText::FromString(FString::Printf(TEXT("%d Enum Value%s"), _EnumEntryWidgets.Num(), _EnumEntryWidgets.Num() == 1 ? TEXT("") : TEXT("s"))))
											.Font(CustomSlateStyles::_LabelFont8())
									]
							]
							// Spacer
							+ SHorizontalBox::Slot()
							.FillWidth(1.f)
							.HAlign(HAlign_Fill)
							[
								SNew(SBox)
							]
							// Add button
							+ SHorizontalBox::Slot()
							.AutoWidth()
							.HAlign(HAlign_Right)
							.VAlign(VAlign_Fill)
							[
								SNew(SButton)
									.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
									.ToolTipText(FText::FromString(TEXT("Add Enum Value")))
									.IsEnabled(!_bReadOnly)
									.OnClicked_Lambda([this]() -> FReply
										{
											// Expand area when adding first entry
											if (_ExpandableArea.IsValid())
											{
												_ExpandableArea->SetExpanded(true);
											}
											AddEnumEntry();
											return FReply::Handled();
										})
									[
										SNew(SBox)
											.HAlign(HAlign_Center)
											.VAlign(VAlign_Center)
											[
												SNew(SImage)
													.Image(TurboTwinIcons::Action::Create())
													.DesiredSizeOverride(FVector2D(12.f, 12.f))
											]
									]
							]
							// Delete all button
							+ SHorizontalBox::Slot()
							.AutoWidth()
							.HAlign(HAlign_Fill)
							.VAlign(VAlign_Fill)
							[
								SNew(SButton)
									.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
									.ToolTipText(FText::FromString(TEXT("Delete All Enum Values")))
									.IsEnabled(!_bReadOnly)
									.OnClicked_Lambda([this]() -> FReply
										{
											// Collapse area after clearing
											if (_ExpandableArea.IsValid())
											{
												_ExpandableArea->SetExpanded(false);
											}
											ClearEnumEntries();
											return FReply::Handled();
										})
									[
										SNew(SBox)
											.HAlign(HAlign_Center)
											.VAlign(VAlign_Center)
											[
												SNew(SImage)
													.Image(TurboTwinIcons::Action::Delete())
													.ColorAndOpacity(CustomSlateStyles::_Red)
													.DesiredSizeOverride(FVector2D(12.f, 12.f))
											]
									]
							]
					]
			]
			.BodyContent()
			[
				// Scrollable list of enum entries
				SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						SAssignNew(_ListView, SListView<TSharedPtr<SWidget>>)
							.ListItemsSource(&_EnumEntryWidgets)
							.SelectionMode(ESelectionMode::None)
							.OnGenerateRow(this, &SEnumSubWidget::GenerateEnumEntryRow)
					]
			]
	];
}

/**
 * Generates a table row for a single enum entry.
 * Each row contains the entry widget (name + value) and a delete button.
 */
TSharedRef<ITableRow> SEnumSubWidget::GenerateEnumEntryRow(TSharedPtr<SWidget> ItemWidget, const TSharedRef<STableViewBase>& OwnerTable)
{
	// Determine index for the delete callback
	int32 ItemIndex = _EnumEntryWidgets.Find(ItemWidget);

	return SNew(STableRow<TSharedPtr<SWidget>>, OwnerTable)
	[
		SNew(SBorder)
			.Padding(FMargin(3.f, 2.f, 3.f, 2.f))
			.BorderImage(FAppStyle::Get().GetBrush("NoBorder"))
			[
				SNew(SHorizontalBox)
					// Entry widget (name + value)
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.VAlign(VAlign_Center)
					[
						ItemWidget.ToSharedRef()
					]
					// Delete button for this entry
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(5.f, 0.f, 0.f, 0.f)
					[
						SNew(SButton)
							.IsEnabled(!_bReadOnly)
							.ToolTipText(FText::FromString(TEXT("Delete Enum Value")))
							.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
							.OnClicked_Lambda([this, ItemIndex]() -> FReply
								{
									RemoveEnumEntry(ItemIndex);
									return FReply::Handled();
								})
							[
								SNew(SBox)
									.HAlign(HAlign_Center)
									.VAlign(VAlign_Center)
									[
										SNew(SImage)
											.Image(TurboTwinIcons::Action::Delete())
											.ColorAndOpacity(CustomSlateStyles::_Red)
											.DesiredSizeOverride(FVector2D(12.f, 12.f))
									]
							]
					]
			]
	];
}

/**
 * Creates a name text box widget.
 */
TSharedPtr<SEditableTextBox> SEnumSubWidget::CreateNameWidget(const FString& Name)
{
	return SNew(SEditableTextBox)
		.Text(FText::FromString(Name))
		.IsReadOnly(_bReadOnly)
		.Font(CustomSlateStyles::_LabelFont8())
		.OnTextCommitted_Lambda([this](const FText& /*Text*/, ETextCommit::Type CommitType)
		{
			if (CommitType == ETextCommit::OnEnter)
			{
				BroadcastEnumEntryCommitted();
			}
		});
}

/**
 * Creates a string value text box widget.
 */
TSharedPtr<SEditableTextBox> SEnumSubWidget::CreateStringValueWidget(const FString& Value)
{
	return SNew(SEditableTextBox)
		.Text(FText::FromString(Value))
		.IsReadOnly(_bReadOnly)
		.Font(CustomSlateStyles::_LabelFont8())
		.OnTextCommitted_Lambda([this](const FText& /*Text*/, ETextCommit::Type CommitType)
		{
			if (CommitType == ETextCommit::OnEnter)
			{
				BroadcastEnumEntryCommitted();
			}
		});
}

/**
 * Creates an integer value text box widget.
 */
TSharedPtr<SEditableTextBox> SEnumSubWidget::CreateIntegerValueWidget(int32 Value)
{
	return SNew(SEditableTextBox)
		.Text(FText::FromString(FString::FromInt(Value)))
		.IsReadOnly(_bReadOnly)
		.Font(CustomSlateStyles::_LabelFont8())
		.OnTextCommitted_Lambda([this](const FText& /*Text*/, ETextCommit::Type CommitType)
		{
			if (CommitType == ETextCommit::OnEnter)
			{
				BroadcastEnumEntryCommitted();
			}
		});
}

/**
 * Adds a new default entry to the enum.
 * Creates a widget for the entry type, appends it, and refreshes the UI.
 */
void SEnumSubWidget::AddEnumEntry()
{
	// Add default data entry
	if (_EnumType == ETTcEnumValueTag::String)
	{
		FTTcEnumStringValueType StringValue;
		StringValue.Name = TEXT("");
		StringValue.Value = TEXT("");
		_Data.Add(FTTcEnumValueType::String(StringValue));
	}
	else
	{
		FTTcEnumIntegerValueType IntValue;
		IntValue.Name = TEXT("");
		IntValue.Value = 0;
		_Data.Add(FTTcEnumValueType::Integer(IntValue));
	}

	// Create widget for new entry
	TSharedPtr<SWidget> Widget = CreateWidgetForEnumEntry(_Data.Num() - 1);
	if (Widget.IsValid())
	{
		_EnumEntryWidgets.Add(Widget);

		// Refresh list view
		if (_ListView.IsValid())
		{
			_ListView->RequestListRefresh();
		}

		// Update header count
		UpdateEntriesCountText();

		// Broadcast the enum modification
		BroadcastEnumEntryCommitted();
	}
}

/**
 * Removes the entry at the given index.
 * Refreshes the list view and syncs backing data.
 */
void SEnumSubWidget::RemoveEnumEntry(int32 Index)
{
	if (_EnumEntryWidgets.IsValidIndex(Index) && _Data.IsValidIndex(Index))
	{
		_EnumEntryWidgets.RemoveAt(Index);
		_Data.RemoveAt(Index);

		if (_ListView.IsValid())
		{
			_ListView->RequestListRefresh();
		}

		UpdateEntriesCountText();

		// Broadcast the enum modification
		BroadcastEnumEntryCommitted();
	}
}

/**
 * Clears all entries from the enum.
 * Collapses the list view and syncs backing data.
 */
void SEnumSubWidget::ClearEnumEntries()
{
	_EnumEntryWidgets.Empty();
	_Data.Empty();

	if (_ListView.IsValid())
	{
		_ListView->RequestListRefresh();
	}

	UpdateEntriesCountText();

	// Broadcast the enum modification
	BroadcastEnumEntryCommitted();
}

/**
 * Factory method: creates the entry widget (name + value) for a given enum entry.
 * Initializes the widget with the name-value pair at ItemIndex if available.
 */
TSharedPtr<SWidget> SEnumSubWidget::CreateWidgetForEnumEntry(int32 ItemIndex)
{
	FString NameValue = TEXT("");
	TSharedPtr<SEditableTextBox> ValueWidget;

	if (_Data.IsValidIndex(ItemIndex))
	{
		const FTTcEnumValueType& Entry = _Data[ItemIndex];
		
		if (Entry.IsString())
		{
			FTTcEnumStringValueType StringEntry = Entry.GetAsString();
			NameValue = StringEntry.Name;
			ValueWidget = CreateStringValueWidget(StringEntry.Value);
		}
		else if (Entry.IsInteger())
		{
			FTTcEnumIntegerValueType IntEntry = Entry.GetAsInteger();
			NameValue = IntEntry.Name;
			ValueWidget = CreateIntegerValueWidget(IntEntry.Value);
		}
	}
	else
	{
		// Create default widget based on enum type
		if (_EnumType == ETTcEnumValueTag::String)
		{
			ValueWidget = CreateStringValueWidget(TEXT(""));
		}
		else
		{
			ValueWidget = CreateIntegerValueWidget(0);
		}
	}

	if (!ValueWidget.IsValid())
	{
		return nullptr;
	}

	// Create combined name-value widget
	return SNew(SHorizontalBox)
		// Name label
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(0.f, 0.f, 5.f, 0.f)
		[
			SNew(STextBlock)
				.Text(FText::FromString(TEXT("Name:")))
				.Font(CustomSlateStyles::_LabelFont8())
		]
		// Name text box
		+ SHorizontalBox::Slot()
		.FillWidth(1.f)
		.VAlign(VAlign_Center)
		.HAlign(HAlign_Fill)
		.Padding(0.f, 0.f, 10.f, 0.f)
		[
			CreateNameWidget(NameValue).ToSharedRef()
		]
		// Value label
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(0.f, 0.f, 5.f, 0.f)
		[
			SNew(STextBlock)
				.Text(FText::FromString(TEXT("Value:")))
				.Font(CustomSlateStyles::_LabelFont8())
		]
		// Value text box
		+ SHorizontalBox::Slot()
		.FillWidth(1.f)
		.VAlign(VAlign_Center)
		.HAlign(HAlign_Fill)
		.Padding(0.f, 0.f, 0.f, 0.f)
		[
			ValueWidget.ToSharedRef()
		];
}

/**
 * Updates the entries count text block to show the current entry count.
 * Uses singular/plural grammar.
 */
void SEnumSubWidget::UpdateEntriesCountText()
{
	if (_EntriesCountTextBlock.IsValid())
	{
		_EntriesCountTextBlock->SetText(FText::FromString(FString::Printf(
			TEXT("%d Enum Value%s"),
			_EnumEntryWidgets.Num(),
			_EnumEntryWidgets.Num() == 1 ? TEXT("") : TEXT("s")
		)));
	}
}

/**
 * Builds child widgets from the current _Data contents.
 * Clears existing widgets first.
 */
void SEnumSubWidget::PopulateUIFromEnumData()
{
	_EnumEntryWidgets.Reset();

	// Early out if data not yet initialized
	if (!_bDataInitialized)
	{
		return;
	}

	// Create a widget for each entry
	for (int32 i = 0; i < _Data.Num(); ++i)
	{
		TSharedPtr<SWidget> EntryWidget = CreateWidgetForEnumEntry(i);
		if (EntryWidget.IsValid())
		{
			_EnumEntryWidgets.Add(EntryWidget);
		}
	}
}

/**
 * Helper to extract name from a horizontal box entry widget.
 */
static FString ExtractNameFromEnumEntryWidget(const TSharedPtr<SWidget>& EntryWidget)
{
	// The entry widget is an SHorizontalBox with the name (SEditableTextBox) in the second slot (index 1)
	TSharedPtr<SHorizontalBox> HBox = StaticCastSharedPtr<SHorizontalBox>(EntryWidget);
	if (!HBox.IsValid())
	{
		return TEXT("");
	}

	// Get children - slot 1 is the name text box
	FChildren* Children = HBox->GetChildren();
	if (Children && Children->Num() > 1)
	{
		TSharedRef<SWidget> NameSlotContent = Children->GetChildAt(1);
		TSharedPtr<SEditableTextBox> NameTextBox = StaticCastSharedRef<SEditableTextBox>(NameSlotContent);
		if (NameTextBox.IsValid())
		{
			return NameTextBox->GetText().ToString();
		}
	}
	return TEXT("");
}

/**
 * Helper to extract value widget from a horizontal box entry widget.
 */
static TSharedPtr<SEditableTextBox> ExtractValueWidgetFromEnumEntryWidget(const TSharedPtr<SWidget>& EntryWidget)
{
	// The entry widget is an SHorizontalBox with the value widget in the fourth slot (index 3)
	TSharedPtr<SHorizontalBox> HBox = StaticCastSharedPtr<SHorizontalBox>(EntryWidget);
	if (!HBox.IsValid())
	{
		return nullptr;
	}

	FChildren* Children = HBox->GetChildren();
	if (Children && Children->Num() > 3)
	{
		TSharedRef<SWidget> ValueSlotContent = Children->GetChildAt(3);
		return StaticCastSharedRef<SEditableTextBox>(ValueSlotContent);
	}
	return nullptr;
}

/**
 * Collects current values from child widgets back into _Data.
 * Overwrites _Data with freshly built enum data.
 */
void SEnumSubWidget::UpdateEnumDataFromWidgets()
{
	if (!_bDataInitialized)
	{
		return;
	}

	_Data.Reset();

	for (const TSharedPtr<SWidget>& EntryWidget : _EnumEntryWidgets)
	{
		FString Name = ExtractNameFromEnumEntryWidget(EntryWidget);
		TSharedPtr<SEditableTextBox> ValueWidget = ExtractValueWidgetFromEnumEntryWidget(EntryWidget);

		if (ValueWidget.IsValid())
		{
			FString ValueStr = ValueWidget->GetText().ToString();

			if (_EnumType == ETTcEnumValueTag::String)
			{
				FTTcEnumStringValueType StringEntry;
				StringEntry.Name = Name;
				StringEntry.Value = ValueStr;
				_Data.Add(FTTcEnumValueType::String(StringEntry));
			}
			else
			{
				FTTcEnumIntegerValueType IntEntry;
				IntEntry.Name = Name;
				IntEntry.Value = FCString::Atoi(*ValueStr);
				_Data.Add(FTTcEnumValueType::Integer(IntEntry));
			}
		}
	}
}

/**
 * Sets the backing enum data and rebuilds the UI to match.
 * Marks _bDataInitialized true.
 */
void SEnumSubWidget::SetData(const TArray<FTTcEnumValueType>& InData)
{
	_Data = InData;
	_bDataInitialized = true;

	// Determine enum type from data if available
	if (_Data.Num() > 0)
	{
		_EnumType = _Data[0].Tag;
	}

	// Rebuild child widgets from new data
	PopulateUIFromEnumData();
	UpdateEntriesCountText();

	// Refresh list view
	if (_ListView.IsValid())
	{
		_ListView->RequestListRefresh();
	}
}

/**
 * Public helper to pull latest values from child widgets into _Data.
 * Call before GetData to ensure up-to-date values.
 */
void SEnumSubWidget::RefreshDataFromWidgets()
{
	UpdateEnumDataFromWidgets();
}

/**
 * Broadcasts an enum entry commit with current enum data.
 * Updates backing data from widgets first to ensure latest values.
 */
void SEnumSubWidget::BroadcastEnumEntryCommitted()
{
	// Sync backing data from widgets first
	UpdateEnumDataFromWidgets();

	// Broadcast if delegate is bound
	if (OnEnumEntryCommitted.IsBound())
	{
		OnEnumEntryCommitted.Execute(_Label.ToString(), _Data);
	}
}


