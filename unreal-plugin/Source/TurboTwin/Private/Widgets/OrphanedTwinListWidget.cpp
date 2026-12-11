// Copyright 2026 Arvikasoft.


#include "Widgets/OrphanedTwinListWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"
#include "DigitalTwinManager.h"
#include "Kismet/GameplayStatics.h"
#include "Handlers/LogHandler.h"
#include "TurboTwinSubsystem.h"
#include "STDBFunctionLibrary.h"

UOrphanedTwinListWidget::UOrphanedTwinListWidget()
	: _DigitalTwinManager(nullptr)
{
}

TSharedRef<SWidget> UOrphanedTwinListWidget::RebuildWidget()
{
	_Widget = SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.Padding(CustomSlateStyles::_Padding2)
		.AutoHeight()
		[
			SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.VAlign(VAlign_Center)
				.HAlign(HAlign_Left)
				.AutoWidth()
				.Padding(1.f, 0.f, 0.f, 0.f)
				[
					SAssignNew(_SelectAllCheckBox, SCheckBox)
						.OnCheckStateChanged_UObject(this, &UOrphanedTwinListWidget::HandleSelectAllCheckBoxCheckStateChanged)
						.ToolTipText(FText::FromString("Select / deselect all orphan twins"))
						[
							SNew(STextBlock)
								.Text(FText::FromString(TEXT("")))
						]
				]
				+ SHorizontalBox::Slot()
				.VAlign(VAlign_Center)
				.HAlign(HAlign_Center)
				.FillWidth(1.f)
				[
					SNew(STextBlock)
						.Text(FText::FromString(TEXT("Orphaned Twins")))
						.Font(CustomSlateStyles::_LabelFont8())
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.HAlign(HAlign_Right)
				.Padding(3.f, 0.f)
				[
					SAssignNew(_RefreshListButton, SButton)
						.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
						.ToolTipText(FText::FromString(TEXT("Refresh list")))
						.OnClicked_UObject(this, &UOrphanedTwinListWidget::HandleRefreshButtonClicked)
						[
							SNew(SBox)
								.Padding(FMargin(0.f, 3.f))
								.HAlign(HAlign_Center)
								.VAlign(VAlign_Center)
								[
									SNew(SImage)
										.Image(TurboTwinIcons::Action::Refresh())
										.DesiredSizeOverride(FVector2D(12.0, 12.0)) // the old Brush_ asset's size
								]
						]
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.HAlign(HAlign_Right)
				[
					SAssignNew(_DeleteSelectedButton, SButton)
						.ButtonStyle(&FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton"))
						.ToolTipText(FText::FromString(TEXT("Deleted selected twins")))
						.OnClicked_UObject(this, &UOrphanedTwinListWidget::HandleDeleteButtonClicked)
						[
							SNew(SBox)
								.Padding(FMargin(0.f, 3.f))
								.HAlign(HAlign_Center)
								.VAlign(VAlign_Center)
								[
									SNew(SImage)
										.Image(TurboTwinIcons::Action::Delete())
										.DesiredSizeOverride(FVector2D(12.0, 12.0)) // the old Brush_ asset's size
										.ColorAndOpacity(CustomSlateStyles::_Red)
								]
						]
				]
		]
		+ SVerticalBox::Slot()
		.FillHeight(1.f)
		[
			SAssignNew(_ListView, SListView<TSharedPtr<FString>>)
				.ListItemsSource(&_Entries)
				.SelectionMode(ESelectionMode::Multi)
				.OnGenerateRow_UObject(this, &UOrphanedTwinListWidget::HandleOnListViewGenerateRow)
				.OnSelectionChanged_Lambda([this](TSharedPtr<FString> SelectedItem, ESelectInfo::Type SelectInfo)
					{
						if (SelectedItem)
						{
							UpdateListItemsSelectedState();
							CheckForUndeterminedCheckStateOfDeleteAllCheckBox();
						}
					})
		];
	return _Widget.ToSharedRef();
}

TSharedRef<ITableRow> UOrphanedTwinListWidget::HandleOnListViewGenerateRow(TSharedPtr<FString> Item, const TSharedRef<STableViewBase>& OwnerTable)
{
	// Item is the raw twin id (the key of both bookkeeping maps); the row
	// shows the resolved display name and keeps the id reachable on hover.
	// Tooltip sits on the row because the inner box is HitTestInvisible.
	const FString RawId = Item.IsValid() ? *Item : FString();
	FString Label = RawId.IsEmpty() ? TEXT("<Unnamed Twin>") : RawId;
	if (!RawId.IsEmpty())
	{
		const FString DisplayName = USTDBFunctionLibrary::GetTwinDisplayName(RawId);
		if (!DisplayName.IsEmpty())
		{
			Label = DisplayName;
		}
	}
	auto EntryWidget = SNew(STableRow<TSharedPtr<FString>>, OwnerTable)
		.Padding(0.f)
		.ToolTipText(FText::FromString(RawId))
		[
			SNew(SVerticalBox)
				.Visibility(EVisibility::HitTestInvisible)
				+ SVerticalBox::Slot()
				.Padding(CustomSlateStyles::_Padding3)
				[
					SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.FillWidth(1.f)
						[
							SNew(SCheckBox)
								.IsChecked(*_TwinActorIsCheckedMap.Find(*Item))
								.OnCheckStateChanged_Lambda([Item, this](ECheckBoxState CheckBoxState)
									{
									})
								[
									SNew(SBox)
										.Padding(5.f, 0.f)
										[
											SNew(STextBlock)
												.Font(CustomSlateStyles::_LabelFont8())
												.Text(FText::FromString(Label))
												.AutoWrapText(true)
										]
								]
						]
				]
				+ SVerticalBox::Slot()
				.HAlign(HAlign_Fill)
				.VAlign(VAlign_Bottom)
				.Padding(FMargin(0.f))
				.AutoHeight()
				[
					SNew(SBox)
						.HeightOverride(1.0f)
				]
		];
	return EntryWidget;
}

void UOrphanedTwinListWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	_Widget.Reset();
}

void UOrphanedTwinListWidget::HandleSelectAllCheckBoxCheckStateChanged(ECheckBoxState CheckBoxState)
{
	if (CheckBoxState == ECheckBoxState::Unchecked)
	{
		_ListView->ClearSelection();
		for (auto Item : _ListView->GetItems())
		{
			_TwinActorIsCheckedMap.Add(*Item, false);
		}
		_ListView->RebuildList();
		return;
	}
	else if (CheckBoxState == ECheckBoxState::Checked)
	{
		for (auto Item : _ListView->GetItems())
		{
			_ListView->SetItemSelection(Item, true);
			_TwinActorIsCheckedMap.Add(*Item, true);
		}
	}
}

FReply UOrphanedTwinListWidget::HandleRefreshButtonClicked()
{
	RefreshList();
	CheckForUndeterminedCheckStateOfDeleteAllCheckBox();
	return FReply::Handled();
}

FReply UOrphanedTwinListWidget::HandleDeleteButtonClicked()
{
	TArray<ATwinActor*> ToBeDeletedTwinActors;
	for (auto Entry : _Entries)
	{
		if (*_TwinActorIsCheckedMap.Find(*Entry))
		{
			auto* TwinActor = _TwinActorNameReferenceMap.Find(*Entry);
			ToBeDeletedTwinActors.Add(*TwinActor);
		}
	}
	if (GEngine)
	{
		UTurboTwinSubsystem* TurboTwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();
		bool bSuccessfullyDeletedOrphans = TurboTwinSubsystem->DeleteOrphanedTwinActors(ToBeDeletedTwinActors);
		if (bSuccessfullyDeletedOrphans && _DigitalTwinManager)
		{
			RefreshList();
			OnUpdateTwinsLocallyRequested.Broadcast();
		}
		CheckForUndeterminedCheckStateOfDeleteAllCheckBox();
	}
	return FReply::Handled();
}

void UOrphanedTwinListWidget::RefreshList()
{
	_Entries.Empty();
	if (GEngine)
	{
		UWorld* World = GEngine->GetWorldContexts()[0].World();
		if (World)
		{
			TArray<AActor*> FoundActors;
			UGameplayStatics::GetAllActorsOfClass(World, ADigitalTwinManager::StaticClass(), FoundActors);
			for (AActor* ActorRaw : FoundActors)
			{
				if (ActorRaw)
				{
					_DigitalTwinManager = Cast<ADigitalTwinManager>(ActorRaw);
					if (_DigitalTwinManager)
					{
						OnUpdateTwinsLocallyRequested.Broadcast();
						auto RawTwinActors = _DigitalTwinManager->OrphanedTwinActors;
						for (auto RawTwinActor : RawTwinActors)
						{
							if (RawTwinActor)
							{
								FString TwinActorName = RawTwinActor->GetTwinId();
								if (TwinActorName.IsEmpty())
								{
									TwinActorName = TEXT("<Anonymous Twin - ") + RawTwinActor->GetHumanReadableName() + ">";
								}
								_Entries.Add(MakeShared<FString>(TwinActorName));
								_TwinActorNameReferenceMap.Add(TwinActorName, RawTwinActor);
								_TwinActorIsCheckedMap.Add(TwinActorName, false);
							}
						}
						_ListView->RebuildList();
						break;
					}
				}
				else
				{
					Handlers::LogHandler::AddMessageToLog("Digital twin manager not found!", ELogMessageType::Error);
				}
			}
		}
	}
}

bool UOrphanedTwinListWidget::AreAllCheckBoxesCheckedOrUnchecked()
{

	bool bIsFirstElementChecked = false;
	if (_Entries.IsValidIndex(0))
	{
		bIsFirstElementChecked = *_TwinActorIsCheckedMap.Find(*_Entries[0]);
	}
	for (FThreadSafeSharedStringPtr Entry : _Entries)
	{
		if (bIsFirstElementChecked != *_TwinActorIsCheckedMap.Find(*Entry))
		{
			return false;
		}
	}
	return true;
}

void UOrphanedTwinListWidget::UpdateListItemsSelectedState()
{
	if (_ListView)
	{
		for (auto Item : _ListView->GetItems())
		{
			_TwinActorIsCheckedMap.Add(*Item, _ListView->IsItemSelected(Item));
		}
		_ListView->RebuildList();
	}
}

FReply UOrphanedTwinListWidget::Test(TSharedPtr<FString, ESPMode::ThreadSafe> Item) const
{
	return FReply::Handled();
}

void UOrphanedTwinListWidget::CheckForUndeterminedCheckStateOfDeleteAllCheckBox()
{
	if (AreAllCheckBoxesCheckedOrUnchecked())
	{
		if (_Entries.IsValidIndex(0))
		{
			if (*_TwinActorIsCheckedMap.Find(*_Entries[0]))
			{
				_SelectAllCheckBox->SetIsChecked(ECheckBoxState::Checked);
			}
			else
			{
				_SelectAllCheckBox->SetIsChecked(ECheckBoxState::Unchecked);
			}
		}
	}
	else
	{
		_SelectAllCheckBox->SetIsChecked(ECheckBoxState::Undetermined);
	}
}

