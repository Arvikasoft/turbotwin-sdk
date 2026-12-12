// Copyright 2026 Arvikasoft.


#include "Widgets/RelationshipItemWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Images/SImage.h"
#include "Slate/SlateBrushAsset.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "TwinActor.h"
#include "Kismet/GameplayStatics.h"
#include "DigitalTwinManager.h"
#include "STDBFunctionLibrary.h"

URelationshipItemWidget::URelationshipItemWidget(const FObjectInitializer& ObjectInitializer):
    _KeyString(TEXT("Name")),
    _ValueString(TEXT("Value")),
    _TwinIdString(TEXT("Twin ID")),
    bEditing(true),
    bUsesDropDown(false),
    bTwins(true),
    bIsWaitingForSelection(false)
{
    _PickButtonStyle = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
    _PickButtonStyle.SetNormalPadding(CustomSlateStyles::_PaddingButton);
    _PickButtonStyle.SetPressedPadding(CustomSlateStyles::_PaddingPressed);

    USlateBrushAsset* LoadedBrushAsset = LoadObject<USlateBrushAsset>(nullptr, *_PickupBrushPath);
    if (LoadedBrushAsset)
    {
        _PickupBrush = MakeShareable(new FSlateBrush(LoadedBrushAsset->Brush));
    }
}

void URelationshipItemWidget::Init(const FString& Key, const FString& Value, const FString& TwinId, bool bEditingP, bool bUsesDropDownP, bool bTwinsP)
{
    _KeyString = Key;
    _ValueString = Value;
    _TwinIdString = TwinId;
    bEditing = bEditingP;
    bUsesDropDown = bUsesDropDownP;
    bTwins = bTwinsP;

    RebuildWidget();

    if (_Widget)
    {
        ToggleEditing(bEditing, bUsesDropDown, _TwinIdString, bTwins);
    }
}

TSharedRef<SWidget> URelationshipItemWidget::RebuildWidget()
{
    _Widget = SNew(SBox)
        [
            SNew(SHorizontalBox)
                + SHorizontalBox::Slot()
                .AutoWidth()
                .Padding(CustomSlateStyles::_Padding2)
                [
                    SNew(SBox)
                        .HAlign(HAlign_Left)
                        .VAlign(VAlign_Center)
                        .Padding(CustomSlateStyles::_Padding2)
                        [
                            SAssignNew(_Name, STextBlock)
                                .Text(FText::FromString(_KeyString))
                                .ToolTipText(FText::FromString(_KeyString))
                                .Clipping(EWidgetClipping::ClipToBounds)
                                .OverflowPolicy(ETextOverflowPolicy::Ellipsis)
                                .Font(CustomSlateStyles::_LabelFont8())
                        ]
                ] + SHorizontalBox::Slot()
                        .FillWidth(1.f)
                        .Padding(CustomSlateStyles::_Padding2)
                        [
                            SNew(SBorder)
                                .BorderImage(&CustomSlateStyles::_Black10PercentAlphaBrush())
                                .Visibility(GetVisibilityFromBool(!(bEditing && bUsesDropDown)))
                                [
                                    SAssignNew(_ValueBox, SBox)
                                        .HAlign(HAlign_Center)
                                        .VAlign(VAlign_Center)
                                        [
                                            SAssignNew(_Value, SEditableText)
                                                .Text(FText::FromString(_ValueString))
                                                .HintText(FText::FromString(_ValueString))
                                                .Clipping(EWidgetClipping::ClipToBounds)
                                                .OverflowPolicy(ETextOverflowPolicy::Ellipsis)
                                                .Font(CustomSlateStyles::_LabelFont8())
                                                .IsReadOnly(!bEditing)
                                                .OnTextChanged_Lambda([this](const FText& ChangedText)
                                                    {
                                                        _OnValueTextChanged.Broadcast(ChangedText);
                                                        if (_Value) { _Value->SetToolTipText(ChangedText); }
                                                    })
                                                .OnTextCommitted_Lambda([this](const FText& CommittedText, ETextCommit::Type CommitMethod)
                                                    {
                                                        _OnValueTextCommitted.Broadcast(CommittedText, CommitMethod);
                                                        if (_Value) { _Value->SetToolTipText(CommittedText); }
                                                    })
                                        ]
                                ]                          
                        ] + SHorizontalBox::Slot()
                                .Padding(CustomSlateStyles::_Padding2)
                                .FillWidth(1.f)
                                [
                                    SAssignNew(_TwinBox, SComboBox<TSharedPtr<FString>>)
                                        .OptionsSource(&_ComboBoxOptions)
                                        .Visibility(GetVisibilityFromBool(bEditing && bUsesDropDown))
                                        .OnGenerateWidget_Lambda([this](TSharedPtr<FString> Item)
                                            {
                                                return SNew(STextBlock)
                                                    .Text(FText::FromString(OptionLabel(*Item)))
                                                    .ToolTipText(FText::FromString(*Item))
                                                    .Font(CustomSlateStyles::_LabelFont8());
                                            })
                                        .OnSelectionChanged_Lambda([this](TSharedPtr<FString> NewSelection, ESelectInfo::Type SelectInfo)
                                            {
                                                if (NewSelection.IsValid() && _ComboBoxTitleBlock.IsValid())
                                                {
                                                    // Store the raw value; the title shows a display label,
                                                    // so displayed text is no longer the value.
                                                    _SelectedRawValue = *NewSelection;
                                                    _ComboBoxTitleBlock->SetText(FText::FromString(OptionLabel(_SelectedRawValue)));
                                                    _ComboBoxTitleBlock->SetToolTipText(FText::FromString(_SelectedRawValue));
                                                    if (_TwinBox) {_TwinBox->SetToolTipText(FText::FromString(_SelectedRawValue));}
                                                    HandleComboboxSelectionChanged(NewSelection, SelectInfo);
                                                    _OnTwinBoxSelectionChanged.Broadcast(*NewSelection, SelectInfo);
                                                }
                                            })
                                        [
                                            SAssignNew(_ComboBoxTitleBlock, STextBlock)
                                                .Text(FText::FromString(TEXT("")))
                                                .Font(CustomSlateStyles::_LabelFont8())
                                        ]
                                ] + SHorizontalBox::Slot()
                                        .Padding(CustomSlateStyles::_Padding2)
                                        .AutoWidth()
                                        [
                                            SAssignNew(_PickupButton, SButton)
                                                .ButtonStyle(&_PickButtonStyle)
                                                .Visibility(GetVisibilityFromBool(bTwins && bEditing))
                                                .ToolTipText(FText::FromString(TEXT("Select Target Twin")))
                                                .OnClicked_Lambda([this]() -> FReply
                                                    {
                                                        HandlePickupButtonClicked();
                                                        _OnPickupButtonClicked.Broadcast();
                                                        return FReply::Handled();
                                                    })
                                                [
                                                    SNew(SBox)

                                                        [
                                                            SNew(SBox)
                                                                .HAlign(HAlign_Center)
                                                                .VAlign(VAlign_Center)
                                                                [
                                                                    SNew(SImage)
                                                                        .Image(_PickupBrush.Get())
                                                                ]
                                                        ]
                                                ]
                                        ]
        ];

    return _Widget.ToSharedRef();
}

void URelationshipItemWidget::ReleaseSlateResources(bool bReleaseChildren)
{
    Super::ReleaseSlateResources(bReleaseChildren);
    _Widget.Reset();
}

FString URelationshipItemWidget::OptionLabel(const FString& RawValue) const
{
    if (!bTwins || RawValue.IsEmpty())
    {
        return RawValue;
    }
    const FString DisplayName = USTDBFunctionLibrary::GetTwinDisplayName(RawValue);
    if (DisplayName.IsEmpty() || DisplayName == RawValue)
    {
        return RawValue;
    }
    return DisplayName + TEXT(" (") + RawValue + TEXT(")");
}

void URelationshipItemWidget::HandlePickupButtonClicked()
{
    AActor* DTManagerActor = UGameplayStatics::GetActorOfClass(GetWorld(), ADigitalTwinManager::StaticClass());
    ADigitalTwinManager* DTManager = Cast<ADigitalTwinManager>(DTManagerActor);
    if (DTManager) {
        for (ATwinActor* TwinActor : DTManager->TwinActors) {
            TwinActor->RelationshipWidgetRef = this;
        }
    }
    bIsWaitingForSelection = true;
}

void URelationshipItemWidget::HandleComboboxSelectionChanged(TSharedPtr<FString> SelectedItem, ESelectInfo::Type SelectInfo)
{
    if (SelectedItem)
    {
        FString SelectedString = *SelectedItem;
        if (SelectedString.Len() > 0 && bTwins)
        {
            _Value->SetText(FText::FromString(SelectedString));
            if (UTurboTwinSubsystem* TurboTwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>()) {
                ATwinActor* TwinActor;
                if (TurboTwinSubsystem->GetTwinActorInSceneById(_TwinIdString, TwinActor))
                {
                    TwinActor->VisualizeRelationship(SelectedString);
                }
            }
        }
    }
}

void URelationshipItemWidget::FillTwinList(FString TwinIdToIgnore)
{
    if (_TwinBox)
    {
        _ComboBoxOptions.Empty();
        TArray<FString> AvailableTwins;
        FString RelationshipId;
        if (_ComboBoxTitleBlock)
        {
            // The value member, never the title text — the title shows a
            // display label, not the raw relationship name.
            RelationshipId = _SelectedRawValue;
            if (RelationshipId == "" && _TwinBox->GetSelectedItem().IsValid())
            {
                RelationshipId = *_TwinBox->GetSelectedItem();
            }
            _TwinBox->RefreshOptions();
            if (RelationshipId != "")
            {
                /* TODO: FileTree removed - UFileTreeBPLib::GetAvailableTwinsByRelationship needs replacement
                UFileTreeBPLib::GetAvailableTwinsByRelationship(RelationshipId, AvailableTwins, TwinIdToIgnore);
                for (FString& TwinId : AvailableTwins)
                {
                    _ComboBoxOptions.Add(MakeShareable(new FString(TwinId)));
                }
                */
            }
        }
        else if (UTurboTwinSubsystem* TurboTwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
        {
            TArray<ATwinActor*> TwinActors;
            if (TurboTwinSubsystem->GetAllTwinActorsInScene(TwinActors))
            {
                for (int32 i = 0; i < TwinActors.Num(); i++)
                {
                    if (TwinActors[i] && TwinActors[i]->GetTwinId() != "" && TwinActors[i]->GetTwinId() != TwinIdToIgnore)
                    {
                        _ComboBoxOptions.Add(MakeShareable(new FString(TwinActors[i]->GetTwinId())));
                    }
                }
            }
        }
    }
}

void URelationshipItemWidget::FillRelationshipList(FString TwinId)
{
    if (_TwinBox)
    {
        _ComboBoxOptions.Empty();

        // Get relationships from Spacetime
        TArray<FTTcTwinRelationshipInstanceType> Relationships;
        USTDBFunctionLibrary::GetTwinRelationships(_TwinIdString, Relationships);

        for (const FTTcTwinRelationshipInstanceType& RelationshipRef : Relationships)
        {
            _ComboBoxOptions.Add(MakeShareable(new FString(RelationshipRef.Name)));
        }
    }
}


void URelationshipItemWidget::OnTwinSelected(FString TwinIdEx)
{
    if (bIsWaitingForSelection) {
        FString Info = _TwinIdString + " / " + TwinIdEx;
        UE_LOG(LogTemp, Warning, TEXT("Twin selected %s "), *Info);
        if (_TwinIdString != TwinIdEx && _TwinBox)
        {
            _TwinBox->SetSelectedItem(MakeShared<FString>(TwinIdEx));

#if WITH_EDITORONLY_DATA
            AActor* DTManagerActor = UGameplayStatics::GetActorOfClass(GetWorld(), ADigitalTwinManager::StaticClass());
            ADigitalTwinManager* DTManager = Cast<ADigitalTwinManager>(DTManagerActor);
            if (DTManager)
            {
                DTManager->SelectTwinActorByTwinId(_TwinIdString);
            }
#endif
        }
    }
    bIsWaitingForSelection = false;
}

void URelationshipItemWidget::SaveValues()
{
    const TSharedPtr<FString> Selected = _TwinBox ? _TwinBox->GetSelectedItem() : nullptr;
    const FString Raw = Selected.IsValid() ? *Selected : _SelectedRawValue;
    if (_Value)
    {
        _Value->SetText(FText::FromString(Raw));
    }
    OnSaveValues();
}

void URelationshipItemWidget::ToggleEditing(bool bEditingP, bool bUsesDropDownP, const FString& TwinIdP, bool bTwinsP)
{
    _TwinIdString = TwinIdP;
    bTwins = bTwinsP;
    bEditing = bEditingP;
    bUsesDropDown = bUsesDropDownP;

    if (bEditing && bUsesDropDown)
    {
        if (bTwins)
        {
            FillTwinList(_TwinIdString);
        }
        else
        {
            FillRelationshipList(_TwinIdString);
        }
        
    }

    _PickupButton->SetVisibility(GetVisibilityFromBool(bTwins && bEditing));
    _TwinBox->SetVisibility(GetVisibilityFromBool(bEditing && bUsesDropDown));
    _ValueBox->SetVisibility(GetVisibilityFromBool(!(bEditing && bUsesDropDown)));

}
