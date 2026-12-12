// Copyright 2026 Arvikasoft.


#include "Widgets/RelationshipWidget.h"
#include "UI/UiUtilities.h"
#include "Widgets/RelationshipItemWidget.h"
#include "Widgets/Input/SNumericEntryBox.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"
#include "Brushes/SlateImageBrush.h"
#include "StructsEnums/DTDLTwin.h"
#include "DTDLStructsEnums.h"
#include "TwinActor.h"
#include <Kismet/GameplayStatics.h>
#include <DigitalTwinManager.h>
#include <Handlers/WorkspaceSubsystem.h>
#include "JsonHelperDTDL.h"
#include "STDBFunctionLibrary.h"
#include "TurboTwinSubsystem.h"
#include "STDBConnectionManager.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "Helpers/DtdlHelperFunctionLibrary.h"

URelationshipWidget::URelationshipWidget()
{
	ButtonStyle = FAppStyle::Get().GetWidgetStyle< FButtonStyle >("SimpleButton");
	_LabelBackground5PercentWhite = FLinearColor(1.f, 1.f, 1.f, 0.05f);
	_Transparent = FLinearColor(1.f, 1.f, 1.f, 0.f);
}

TSharedRef<SWidget> URelationshipWidget::RebuildWidget()
{
	_Widget = SNew(SBox)
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		[
			SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.FillHeight(1.f)
				[
					SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(_OutgoingArea, SExpandableArea)
								.InitiallyCollapsed(false)
								.HeaderContent()
								[
									SNew(SHorizontalBox)
										+ SHorizontalBox::Slot()
										.FillWidth(1.f)
										[
											SNew(SBox)
												.HAlign(HAlign_Left)
												.VAlign(VAlign_Center)
												.Padding(CustomSlateStyles::_Padding4)
												[
													MAKE_TEXTBLOCK("Outgoing Relationships", CustomSlateStyles::_LabelFont8())
												]
										]
										+ SHorizontalBox::Slot()
										.AutoWidth()
										[
											SNew(SButton)
												.ButtonStyle(&FAppStyle::Get().GetWidgetStyle< FButtonStyle >("SimpleButton"))
												.OnClicked_UObject(this, &URelationshipWidget::OnAddButtonClicked)
												.ToolTipText(FText::FromString(TEXT("Add relationship")))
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
								]
								.BodyContent()
								[
									SNew(SScrollBox)
										+ SScrollBox::Slot()
										.AutoSize()
										[
											SAssignNew(_OutgoingList, SListView<TSharedPtr<URelationshipCapsule>>)
												.ListItemsSource(&_OutgoingRelationships)
												.SelectionMode(ESelectionMode::None)
												.OnGenerateRow_UObject(this, &URelationshipWidget::HandleOnListViewGenerateRow)
										]
								]
						]
						+ SScrollBox::Slot()
						[
							SAssignNew(_IncomingArea, SExpandableArea)
								.InitiallyCollapsed(false)
								.HeaderContent()
								[
									SNew(SBox)
										.HAlign(HAlign_Left)
										.VAlign(VAlign_Center)
										.Padding(CustomSlateStyles::_Padding4)
										[
											MAKE_TEXTBLOCK("Incoming Relationships", CustomSlateStyles::_LabelFont8())
										]
								]
								.BodyContent()
								[
									SNew(SScrollBox)
										+ SScrollBox::Slot()
										.AutoSize()
										[
											SAssignNew(_IncomingList, SListView<TSharedPtr<URelationshipCapsule>>)
												.ListItemsSource(&_IncomingRelationships)
												.SelectionMode(ESelectionMode::None)
												.OnGenerateRow_UObject(this, &URelationshipWidget::HandleOnListViewGenerateRow)
										]
								]
						]	
				]
		];
	PopulateRelationships(_Relationships);
	return _Widget.ToSharedRef();
}

void URelationshipWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	_Widget.Reset();
}

TSharedRef<ITableRow> URelationshipWidget::HandleOnListViewGenerateRow(TSharedPtr<URelationshipCapsule> Item, const TSharedRef<STableViewBase>& OwnerTable)
{
	TSharedPtr<SWidget> RelationshipNameWidget;
	TSharedPtr<SWidget> RelationshipSourceTargetIdWidget;
	if (Item->bEditMode)
	{
		// Relationship Name dropdown (populated from model's relationship definitions)
		RelationshipNameWidget = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			[
				SAssignNew(Item->ComboBoxRelationshipNameWidget, SComboBox<TSharedPtr<FString>>)
					.OptionsSource(&_RelationshipComboBoxList)
					.OnGenerateWidget_Lambda([this](TSharedPtr<FString> InItem)
						{
							return SNew(STextBlock)
								.Text(FText::FromString(*InItem))
								.Font(CustomSlateStyles::_LabelFont8());
						})
					.OnSelectionChanged_Lambda([this, Item](TSharedPtr<FString> NewSelection, ESelectInfo::Type SelectInfo)
						{
							if (NewSelection.IsValid() && Item->ComboBoxTitleRelationshipName.IsValid())
							{
								Item->ComboBoxTitleRelationshipName->SetText(FText::FromString(*NewSelection));
								Item->ComboBoxTitleRelationshipName->SetToolTipText(FText::FromString(*NewSelection));
								Item->RelationshipInstanceType.Name = *NewSelection;

								// Update target twin dropdown based on selected relationship's TargetDtmi
								FString TargetDtmi = GetTargetDtmiForRelationshipName(*NewSelection);
								FillTargetTwinComboBox(TargetDtmi);

								// Clear current target twin selection since options changed
								if (Item->ComboBoxTitleTargetTwin.IsValid())
								{
									Item->ComboBoxTitleTargetTwin->SetText(FText::FromString(TEXT("Select target twin...")));
									Item->RelationshipInstanceType.TargetTwinId = FString();
								}

								// Refresh target twin combo box
								if (Item->ComboBoxTargetTwinWidget.IsValid())
								{
									Item->ComboBoxTargetTwinWidget->RefreshOptions();
								}
							}
							Item->SaveButton->SetEnabled(true);
						})
					[
						SAssignNew(Item->ComboBoxTitleRelationshipName, STextBlock)
							.Text(FText::FromString(TEXT("Select relationship...")))
							.Font(CustomSlateStyles::_LabelFont8())
					]
			];

		// Initialize target twin dropdown with empty filter (will be updated when relationship is selected)
		FillTargetTwinComboBox(FString());
		RelationshipSourceTargetIdWidget = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			[
				SAssignNew(Item->ComboBoxTargetTwinWidget, SComboBox<TSharedPtr<FString>>)
					.OptionsSource(&_TargetTwinComboBoxList)
					.OnGenerateWidget_Lambda([this](TSharedPtr<FString> InItem)
						{
							// Option VALUE stays the twin id; render "name (id)"
							// when a display name resolves, id in the tooltip.
							const FString OptLabel = USTDBFunctionLibrary::GetTwinDisplayName(*InItem, _ConnectionName);
							const FString Shown = OptLabel.IsEmpty()
								? *InItem
								: FString::Printf(TEXT("%s (%s)"), *OptLabel, **InItem);
							return SNew(STextBlock)
								.Text(FText::FromString(Shown))
								.ToolTipText(FText::FromString(*InItem))
								.Font(CustomSlateStyles::_LabelFont8());
						})
					.OnSelectionChanged_Lambda([this, Item](TSharedPtr<FString> NewSelection, ESelectInfo::Type SelectInfo)
						{
							if (NewSelection.IsValid() && Item->ComboBoxTitleTargetTwin.IsValid())
							{
								const FString SelLabel = USTDBFunctionLibrary::GetTwinDisplayName(*NewSelection, _ConnectionName);
								const FString SelShown = SelLabel.IsEmpty()
									? *NewSelection
									: FString::Printf(TEXT("%s (%s)"), *SelLabel, **NewSelection);
								Item->ComboBoxTitleTargetTwin->SetText(FText::FromString(SelShown));
								Item->ComboBoxTitleTargetTwin->SetToolTipText(FText::FromString(*NewSelection));
								Item->RelationshipInstanceType.TargetTwinId = *NewSelection;
								Item->RelationshipInstanceType.SourceTwinId = _DigitalTwinID;
							}
							Item->SaveButton->SetEnabled(true);
						})
					[
						SAssignNew(Item->ComboBoxTitleTargetTwin, STextBlock)
							.Text(FText::FromString(TEXT("Select target twin...")))
							.Font(CustomSlateStyles::_LabelFont8())
					]
			];

	}
	else
	{
		RelationshipNameWidget = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.HAlign(HAlign_Left)
			[
				SNew(SBorder)
					.ToolTipText(FText::FromString(Item->RelationshipInstanceType.Name))
					.Padding(4.f, 2.f)
					.BorderImage(&CustomSlateStyles::_RoundedBrush4())
					.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.3f))
					[
						MAKE_TEXTBLOCK_FROM_FSTRING(FString::Printf(TEXT("%llu"), Item->RelationshipInstanceType.RelationshipId), CustomSlateStyles::_LabelFont7())
					]
			];
		// Label = the other twin's resolved display name (id fallback); the
		// border tooltip keeps the raw id.
		const FString OtherTwinId = Item->bIncoming ?
			Item->RelationshipInstanceType.SourceTwinId :
			Item->RelationshipInstanceType.TargetTwinId;
		FString OtherTwinLabel = USTDBFunctionLibrary::GetTwinDisplayName(OtherTwinId, _ConnectionName);
		if (OtherTwinLabel.IsEmpty())
		{
			OtherTwinLabel = OtherTwinId;
		}
		RelationshipSourceTargetIdWidget = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.HAlign(HAlign_Left)
			[
				SNew(SBorder)
					.Padding(4.f, 2.f)
					.ToolTipText(FText::FromString(OtherTwinId))
					.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.3f))
					.BorderImage(&CustomSlateStyles::_RoundedBrush4())
					[
						MAKE_TEXTBLOCK_FROM_FSTRING(OtherTwinLabel, CustomSlateStyles::_LabelFont7())
					]
			];
	}

	FString RelationshipLabelText = Item->bEditMode ? TEXT("Relationship Name") : TEXT("Relationship ID");
	Item->ExpandedSection = SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.Padding(2.f)
		.AutoHeight()
		[
			SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.Padding(Item->bEditMode ? FMargin(5.0f, 0.f, 0.f, 0.f) : FMargin(0.f, 0.f, 0.f, 0.f))
				.VAlign(VAlign_Center)
				.AutoWidth()
				[
					SNew(STextBlock)
						.Text(FText::FromString(RelationshipLabelText))
						.Font(CustomSlateStyles::_LabelFont7())
				]
				+ SHorizontalBox::Slot()
				.Padding(5.f, 0.f)
				.VAlign(VAlign_Center)
				.FillWidth(1.0)
				[
					RelationshipNameWidget.ToSharedRef()
				]
		]
		+ SVerticalBox::Slot()
		.Padding(2.f)
		.AutoHeight()
		[
			SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.Padding(Item->bEditMode ? FMargin(5.0f, 0.f, 0.f, 0.f) : FMargin(0.f, 0.f, 0.f, 0.f))
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					MAKE_TEXTBLOCK_FROM_FSTRING(Item->bIncoming ? TEXT("Source ID") : TEXT("Target ID"), CustomSlateStyles::_LabelFont7())
				]
				+ SHorizontalBox::Slot()
				.Padding(5.f, 0.f)
				.VAlign(VAlign_Center)
				.FillWidth(1.0)
				[
					RelationshipSourceTargetIdWidget.ToSharedRef()
				]
		]
		+ SVerticalBox::Slot()
		.Padding(2.f)
		.AutoHeight()
		[
			SNew(SHorizontalBox)
				.Visibility(Item->bEditMode ? EVisibility::Collapsed : EVisibility::Visible)
				+ SHorizontalBox::Slot()
				.Padding(FMargin(0.f, 2.f, 0.f, 2.f))
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					MAKE_TEXTBLOCK("Created on:", CustomSlateStyles::_LabelFont7())
				]
				+ SHorizontalBox::Slot()
				.Padding(5.f, 2.f)
				.VAlign(VAlign_Center)
				.FillWidth(1.0)
				[
					MAKE_TEXTBLOCK_FROM_FSTRING(TimestampToFormattedString(Item->RelationshipInstanceType.CreatedDateTime), CustomSlateStyles::_LabelFont7())
				]
		];
	Item->ExpandedSection->SetVisibility(UiUtilities::GetVisibilityFromBoolean(Item->bExpanded));

	Item->ParentBorder = SNew(SBorder)
		.Padding(Item->bEditMode ? FMargin(0.f, 0.f, 0, 0.f) : FMargin(5.f, 0.f, 0, 0.f)) // For caption padding
		.BorderImage(Item->bExpanded ? &CustomSlateStyles::_RoundedBrush4() : FStyleDefaults::GetNoBrush())
		.BorderBackgroundColor(Item->bExpanded ? _LabelBackground5PercentWhite : _Transparent)
		[
			SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				[
					GetHeaderSection(Item, OwnerTable)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					Item->ExpandedSection.ToSharedRef()
				]
		];

	auto ExpandableButton =
		SNew(SButton)
		.ButtonStyle(Item->bEditMode
			? &FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")
			: &FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
		.ContentPadding(0)
		.OnHovered_Lambda([Item]()
			{
				if (Item->DeleteButton && Item->HighlightButton)
				{
					Item->DeleteButton->SetVisibility(UiUtilities::GetVisibilityFromBoolean(true && !Item->bIncoming));
					Item->HighlightButton->SetVisibility(UiUtilities::GetVisibilityFromBoolean(true && !Item->bEditMode));
				}
			})
		.OnUnhovered_Lambda([Item]()
			{
				if (Item->DeleteButton && Item->HighlightButton && !Item->bEditMode)
				{
					Item->DeleteButton->SetVisibility(UiUtilities::GetVisibilityFromBoolean(false));
					Item->HighlightButton->SetVisibility(UiUtilities::GetVisibilityFromBoolean(false));
				}
			})
		.OnClicked_Lambda([this, Item]()->FReply
			{
				Item->SetExpanded(!Item->bExpanded);
				return FReply::Handled();
			}
		)
		.ButtonStyle(&ButtonStyle)
		[
			Item->ParentBorder.ToSharedRef()
		];

	if (Item->bEditMode)
	{
		auto EntryWidget = SNew(STableRow<TSharedPtr<FString>>, OwnerTable)
			[
				SAssignNew(Item->ParentBox, SBox)
					.Padding(3.f, 2.f, 3.f, 2.f)
					[
						SNew(SBox)
							.Padding(1.f)
							[
								Item->ParentBorder.ToSharedRef()
							]
					]
			];
		return EntryWidget;
	}
	else
	{
		auto EntryWidget = SNew(STableRow<TSharedPtr<FString>>, OwnerTable)
			[
				SAssignNew(Item->ParentBox, SBox)
					.Padding(3.f, 1.f, 3.f, 0.f)
					[
						ExpandableButton
					]
			];
		return EntryWidget;
	}
}

TSharedRef<SHorizontalBox> URelationshipWidget::GetHeaderSection(TSharedPtr<URelationshipCapsule> Item, const TSharedRef<STableViewBase>& OwnerTable)
{
	TSharedPtr<SWidget> Caption;
	if (Item->bEditMode)
	{
		Caption = SNew(SEditableTextBox)
			.Text(FText::FromString(TEXT("New Relationship")))
			.HintText(FText::FromString(TEXT("New Relationship Label")))
			.Font(CustomSlateStyles::_LabelFont8())
			.OnTextCommitted_Lambda([Item](const FText& NewText, ETextCommit::Type CommitType)
				{
					Item->RelationshipInstanceType.Name = NewText.ToString();
				});
	}
	else
	{
		// Unnamed relationships caption as "<relId>_<target label>" — target
		// resolves through the display-name rule, id fallback.
		FString FallbackTarget = USTDBFunctionLibrary::GetTwinDisplayName(Item->RelationshipInstanceType.TargetTwinId, _ConnectionName);
		if (FallbackTarget.IsEmpty())
		{
			FallbackTarget = Item->RelationshipInstanceType.TargetTwinId;
		}
		FText CaptionText = Item->RelationshipInstanceType.Name.IsEmpty()
			? FText::FromString(FString::Printf(TEXT("%llu"), Item->RelationshipInstanceType.RelationshipId) + "_" + FallbackTarget)
			: FText::FromString(Item->RelationshipInstanceType.Name);

		Caption = SAssignNew(Item->RelationshipLabel, STextBlock)
			.Text(CaptionText)
			// Tooltip carries the raw target id (the caption may show its display name)
			.ToolTipText(FText::FromString(FString::Printf(TEXT("%s\n%s"), *CaptionText.ToString(), *Item->RelationshipInstanceType.TargetTwinId)))
			.Font(CustomSlateStyles::_LabelFont8())
			.OverflowPolicy(ETextOverflowPolicy::Ellipsis);
	}

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.FillWidth(1.0)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
				.HeightOverride(22.f)
				.VAlign(VAlign_Center)
				[
					Caption.ToSharedRef()
				]
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			SAssignNew(Item->HighlightButton, SButton)
				.ToolTipText(FText::FromString(TEXT("Highlight relationship")))
				.Visibility(UiUtilities::GetVisibilityFromBoolean(false))
				.OnClicked_Lambda([this, Item, OwnerTable]() -> FReply
					{
						OnTwinHighlightButtonClicked(Item, OwnerTable);
						return FReply::Handled();
					}
				)
				.ButtonStyle(&FAppStyle::Get().GetWidgetStyle< FButtonStyle >("SimpleButton"))
				[
					SNew(SBox)
						.Padding(FMargin(2.f))
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						[
							SNew(SImage)
								.Image(TurboTwinIcons::Content::Relationship())
								.DesiredSizeOverride(FVector2D(12.f, 12.f))
						]
				]
		]
		+ SHorizontalBox::Slot()
		.Padding(2.f, 0.f, 0.f, 0.f)
		.AutoWidth()
		[
			SAssignNew(Item->SaveButton, SButton)
				.IsEnabled(false)
				.ToolTipText(FText::FromString(TEXT("Save relationship")))
				.Visibility(UiUtilities::GetVisibilityFromBoolean(Item->bEditMode))
				.OnClicked_Lambda([this, Item, OwnerTable]() -> FReply
					{
						OnRelationshipSaveButtonClicked(Item, OwnerTable);
						return FReply::Handled();
					}
				)
				.ButtonStyle(&FAppStyle::Get().GetWidgetStyle< FButtonStyle >("SimpleButton"))
				[
					SNew(SBox)
						.Padding(FMargin(2.f))
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						[
							SNew(SImage)
								.DesiredSizeOverride(FVector2D(12.f, 12.f))
								.Image(TurboTwinIcons::Action::Save())
						]
				]
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			SAssignNew(Item->DeleteButton, SButton)
				.Visibility(Item->bEditMode ? UiUtilities::GetVisibilityFromBoolean(true) : UiUtilities::GetVisibilityFromBoolean(false))
				.ToolTipText(FText::FromString(TEXT("Delete relationship")))
				.OnClicked_Lambda([this, Item, OwnerTable]() -> FReply
					{
						OnRelationshipDeleteButtonClicked(Item, OwnerTable);
						return FReply::Handled();
					}
				)
				.ButtonStyle(&FAppStyle::Get().GetWidgetStyle< FButtonStyle >("SimpleButton"))
				[
					SNew(SBox)
						.Padding(2.f)
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						[
							SNew(SImage)
								.Image(TurboTwinIcons::Action::Delete())
								.DesiredSizeOverride(FVector2D(12.f, 12.f))
								.ColorAndOpacity(CustomSlateStyles::_Red)
						]
				]
		];
}

FReply URelationshipWidget::OnAddButtonClicked()
{
	if (_OutgoingArea)
	{
		_OutgoingArea->SetExpanded_Animated(true);
	}
	auto NewRelationship = MakeShared<URelationshipCapsule>(true, true, false);  // 1st Expanded, 2nd Editable, 3rd Incoming
	_OutgoingRelationships.Insert(NewRelationship,0);
	_OutgoingList->RequestListRefresh();

	return FReply::Handled();
}

void URelationshipWidget::OnTwinHighlightButtonClicked(TSharedPtr<URelationshipCapsule> Item, const TSharedRef<STableViewBase>& OwnerTable)
{
	UE_LOG(LogTemp, Log, TEXT("[RelationshipWidget] OnTwinHighlightButtonClicked - Source: %s, Target: %s"),
		*Item->RelationshipInstanceType.SourceTwinId, *Item->RelationshipInstanceType.TargetTwinId);

	// Use TurboTwinSubsystem instead of legacy DigitalTwinManager
	UTurboTwinSubsystem* TurboTwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();
	if (!TurboTwinSubsystem)
	{
		UE_LOG(LogTemp, Error, TEXT("[RelationshipWidget] Failed to get TurboTwinSubsystem"));
		return;
	}

	ATwinActor* SourceTwinActor = nullptr;
	if (!TurboTwinSubsystem->GetTwinActorInSceneById(Item->RelationshipInstanceType.SourceTwinId, SourceTwinActor))
	{
		UE_LOG(LogTemp, Error, TEXT("[RelationshipWidget] Failed to find source TwinActor: %s"), *Item->RelationshipInstanceType.SourceTwinId);
		return;
	}

	if (Item->RelationshipInstanceType.TargetTwinId.Len() > 0)
	{
		UE_LOG(LogTemp, Log, TEXT("[RelationshipWidget] Calling VisualizeRelationship on source twin"));
		SourceTwinActor->VisualizeRelationship(Item->RelationshipInstanceType.TargetTwinId);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[RelationshipWidget] Target TwinId is empty"));
	}
}

void URelationshipWidget::OnRelationshipDeleteButtonClicked(TSharedPtr<URelationshipCapsule> Item, const TSharedRef<STableViewBase>& OwnerTable)
{
	UE_LOG(LogTemp, Log, TEXT("[RelationshipWidget] OnRelationshipDeleteButtonClicked - RelationshipId: %llu"), Item->RelationshipInstanceType.RelationshipId);

	// Only delete from Spacetime if this is an existing relationship (not in edit mode for new item)
	if (!Item->bEditMode && Item->RelationshipInstanceType.RelationshipId > 0)
	{
		// Call Spacetime to delete the relationship
		if (USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>())
		{
			if (UTTcDbConnection* CoreConnection = ConnectionManager->GetCoreConnection(_ConnectionName))
			{
				UE_LOG(LogTemp, Log, TEXT("[RelationshipWidget] Calling DeleteRelationship reducer for ID: %llu"), Item->RelationshipInstanceType.RelationshipId);
				CoreConnection->Reducers->DeleteRelationship(Item->RelationshipInstanceType.RelationshipId);
			}
			else
			{
				UE_LOG(LogTemp, Error, TEXT("[RelationshipWidget] Failed to get CoreConnection for: %s"), *_ConnectionName);
			}
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("[RelationshipWidget] Failed to get STDBConnectionManager"));
		}
	}

	// Remove from UI
	_OutgoingRelationships.Remove(Item);
	_OutgoingList->RequestListRefresh();
}

void URelationshipWidget::OnRelationshipSaveButtonClicked(TSharedPtr<URelationshipCapsule> Item, const TSharedRef<STableViewBase>& OwnerTable)
{
	UE_LOG(LogTemp, Log, TEXT("[RelationshipWidget] OnRelationshipSaveButtonClicked - Source: %s, Target: %s, Name: %s"),
		*_DigitalTwinID, *Item->RelationshipInstanceType.TargetTwinId, *Item->RelationshipInstanceType.Name);

	// Validate required fields
	if (Item->RelationshipInstanceType.TargetTwinId.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[RelationshipWidget] Cannot save relationship - TargetTwinId is empty"));
		return;
	}

	// Call Spacetime to create the relationship
	if (USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>())
	{
		if (UTTcDbConnection* CoreConnection = ConnectionManager->GetCoreConnection(_ConnectionName))
		{
			FString SourceTwinId = _DigitalTwinID;
			FString TargetTwinId = Item->RelationshipInstanceType.TargetTwinId;
			FString RelationshipName = Item->RelationshipInstanceType.Name;

			UE_LOG(LogTemp, Log, TEXT("[RelationshipWidget] Calling AddRelationship reducer: %s -> %s (%s)"),
				*SourceTwinId, *TargetTwinId, *RelationshipName);

			CoreConnection->Reducers->AddRelationship(SourceTwinId, TargetTwinId, RelationshipName, {});
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("[RelationshipWidget] Failed to get CoreConnection for: %s"), *_ConnectionName);
		}
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("[RelationshipWidget] Failed to get STDBConnectionManager"));
	}

	// Update UI - create new capsule for the saved relationship
	auto NewAddedRelationship = MakeShared<URelationshipCapsule>(Item->RelationshipInstanceType, false, false, true);
	NewAddedRelationship->RelationshipInstanceType.CreatedDateTime = FSpacetimeDBTimestamp::FromFDateTime(FDateTime::UtcNow());
	NewAddedRelationship->RelationshipInstanceType.SourceTwinId = _DigitalTwinID;
	NewAddedRelationship->bIncoming = false;
	_OutgoingRelationships.Insert(NewAddedRelationship, 0);
	NewAddedRelationship->SetExpanded(true);
	_OutgoingRelationships.Remove(Item);
	_OutgoingList->RequestListRefresh();
}
TArray<FTTcTwinRelationshipInstanceType> URelationshipWidget::FetchRelationships(const FString& InConnectionName, const FString& InDigitalTwinID, const FString& InModelDtmi)
{
	_ConnectionName = InConnectionName;
	_DigitalTwinID = InDigitalTwinID;

	// Get the twin's model DTMI - try from Spacetime first, then use provided ModelDtmi
	_ModelDtmi = USTDBFunctionLibrary::GetTwinDtmi(InDigitalTwinID, InConnectionName);

	// If twin doesn't exist in Spacetime yet (new twin), use the provided ModelDtmi
	if (_ModelDtmi.IsEmpty() && !InModelDtmi.IsEmpty())
	{
		_ModelDtmi = InModelDtmi;
	}

	// Get available relationship definitions from the model (including inherited)
	if (!_ModelDtmi.IsEmpty())
	{
		_AvailableRelationships = UDtdlHelperFunctionLibrary::GetAllRelationshipsForModel(_ModelDtmi, true, InConnectionName);
		FillRelationshipNameComboBox();
	}

	TArray<FTTcTwinRelationshipInstanceType> AllRelationships;
	USTDBFunctionLibrary::GetTwinRelationships(InDigitalTwinID, AllRelationships, InConnectionName);
	return AllRelationships;
}

void URelationshipWidget::PopulateRelationships(const TArray<FTTcTwinRelationshipInstanceType>& InRelationships)
{
	_Relationships = InRelationships;

	if(InRelationships.IsEmpty())
	{
		return;
	}

	_IncomingRelationships.Empty();
	_OutgoingRelationships.Empty();

	for (const FTTcTwinRelationshipInstanceType& RelationshipInstance : _Relationships)
	{
		if (RelationshipInstance.SourceTwinId == _DigitalTwinID)
		{
			TSharedPtr<URelationshipCapsule> NewCapsule = MakeShareable(new URelationshipCapsule(RelationshipInstance, false));
			_OutgoingRelationships.Add(NewCapsule);
		}
		else if (RelationshipInstance.TargetTwinId == _DigitalTwinID)
		{
			TSharedPtr<URelationshipCapsule> NewCapsule = MakeShareable(new URelationshipCapsule(RelationshipInstance, true));
			_IncomingRelationships.Add(NewCapsule);
		}
	}
	_IncomingList->RequestListRefresh();
	_OutgoingList->RequestListRefresh();
	OnRefreshComboBox.ExecuteIfBound();
}

TArray<FTTcTwinRelationshipInstanceType> URelationshipWidget::GetUiModifiedRelationships()
{
	TArray<FTTcTwinRelationshipInstanceType> ModifiedRelationships;
	for (auto& Item : _OutgoingRelationships)
	{
		ModifiedRelationships.Add(Item->RelationshipInstanceType);
	}
	for (auto& Item : _IncomingRelationships)
	{
		ModifiedRelationships.Add(Item->RelationshipInstanceType);
	}
	_Relationships = ModifiedRelationships;
	return _Relationships;
}

FString URelationshipWidget::TimestampToFormattedString(const FSpacetimeDBTimestamp& Timestamp)
{
	const FTimespan LocalOffset = FDateTime::Now() - FDateTime::UtcNow();
	auto DT = Timestamp.ToFDateTime();
	DT += LocalOffset;	
	static const TCHAR* MonthNames[12] =
	{
		TEXT("January"), TEXT("February"), TEXT("March"),     TEXT("April"),
		TEXT("May"),     TEXT("June"),     TEXT("July"),      TEXT("August"),
		TEXT("September"),TEXT("October"),TEXT("November"),  TEXT("December")
	};

	const int32 Day = DT.GetDay();
	const int32 Month = DT.GetMonth();
	const int32 Year = DT.GetYear();

	const int32 Hour24 = DT.GetHour();
	const int32 Minute = DT.GetMinute();
	const int32 Second = DT.GetSecond();

	const bool bPM = Hour24 >= 12;
	int32 Hour12 = Hour24 % 12;
	if (Hour12 == 0) Hour12 = 12;

	return FString::Printf(
		TEXT("%d %s %d - %d:%02d:%02d %s"),
		Day,
		MonthNames[Month - 1],
		Year,
		Hour12,
		Minute,
		Second,
		bPM ? TEXT("PM") : TEXT("AM")
	);
}

void URelationshipCapsule::SetExpanded(bool Expanded)
{
	if (!bEditMode)
	{
		bExpanded = Expanded;
		if (ExpandedSection)
		{
			ExpandedSection->SetVisibility(UiUtilities::GetVisibilityFromBoolean(Expanded));
		}
		if (ParentBorder)
		{
			ParentBorder->SetBorderImage(Expanded ? &CustomSlateStyles::_RoundedBrush4() : FStyleDefaults::GetNoBrush());
			ParentBorder->SetBorderBackgroundColor(Expanded ? FLinearColor(1.f, 1.f, 1.f, 0.1f) : FLinearColor(1.f, 1.f, 1.f, 0.f));
		}
		if (ParentBox)
		{
			ParentBox->SetPadding(Expanded ? FMargin(2.f, 1.f, 2.f, 0.f) : FMargin(3.f, 1.f, 3.f, 0.f));
		}
		if (RelationshipLabel)
		{
			RelationshipLabel->SetColorAndOpacity(Expanded ? FLinearColor(1.f, 1.f, 1.f, 1.f) : FSlateColor::UseForeground());
		}
	}
}

void URelationshipWidget::FillRelationshipNameComboBox()
{
	_RelationshipComboBoxList.Empty();

	for (const FTTcDtdlRelationshipType& Relationship : _AvailableRelationships)
	{
		_RelationshipComboBoxList.Add(MakeShareable(new FString(Relationship.Name)));
	}
}

FString URelationshipWidget::GetTargetDtmiForRelationshipName(const FString& RelationshipName) const
{
	for (const FTTcDtdlRelationshipType& Relationship : _AvailableRelationships)
	{
		if (Relationship.Name == RelationshipName)
		{
			return Relationship.TargetDtmi;
		}
	}
	return FString();
}

void URelationshipWidget::FillTargetTwinComboBox(const FString& TargetDtmi)
{
	_TargetTwinComboBoxList.Empty();

	TArray<FTTcDigitalTwinType> FetchedTwins;

	// If TargetDtmi is specified, get twins filtered by that model
	// Otherwise get all twins
	if (!TargetDtmi.IsEmpty())
	{
		USTDBFunctionLibrary::GetTwinsByModelId(TargetDtmi, FetchedTwins, _ConnectionName);
	}
	else
	{
		USTDBFunctionLibrary::GetAllTwins(FetchedTwins, _ConnectionName);
	}

	for (auto& Twin : FetchedTwins)
	{
		// Exclude the current twin (can't create relationship to self)
		if (Twin.TwinId != _DigitalTwinID)
		{
			_TargetTwinComboBoxList.Add(MakeShareable(new FString(Twin.TwinId)));
		}
	}
}

void URelationshipWidget::SetOutgoingAreaVisible(bool bVisible)
{
	if (_OutgoingArea.IsValid())
	{
		_OutgoingArea->SetVisibility(bVisible ? EVisibility::Visible : EVisibility::Collapsed);
	}
}

void URelationshipWidget::SetIncomingAreaVisible(bool bVisible)
{
	if (_IncomingArea.IsValid())
	{
		_IncomingArea->SetVisibility(bVisible ? EVisibility::Visible : EVisibility::Collapsed);
	}
}
