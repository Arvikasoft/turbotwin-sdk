// Copyright 2026 Arvikasoft.

#include "UI/Widgets/TwinGroupProgrammaticWidget.h"
#include "UI/Widgets/TwinItemProgrammaticWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"
#include "GenericUtilityFunctions.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/ButtonSlot.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/BorderSlot.h"
#include "Engine/DataTable.h"
#include "JsonHelperDTDL.h"
#include "UObject/ConstructorHelpers.h"

UTwinGroupProgrammaticWidget::UTwinGroupProgrammaticWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    DelayDuration = 0.00001f;

    static ConstructorHelpers::FObjectFinder<UDataTable> SearchTextStyleSetFinder(TEXT("/TurboTwin/DataTables/DT_SearchTextStyle.DT_SearchTextStyle"));
    if (SearchTextStyleSetFinder.Succeeded()) SearchTextStyleSet = SearchTextStyleSetFinder.Object;
}

TSharedRef<SWidget> UTwinGroupProgrammaticWidget::RebuildWidget()
{
    if (!bWidgetTreeBuilt)
    {
        BuildWidgetTree();
        bWidgetTreeBuilt = true;
    }
    return Super::RebuildWidget();
}

void UTwinGroupProgrammaticWidget::NativePreConstruct()
{
    Super::NativePreConstruct();

    OnListToggled.RemoveDynamic(this, &UTwinGroupProgrammaticWidget::HandleListToggled);
    OnListToggled.AddDynamic(this, &UTwinGroupProgrammaticWidget::HandleListToggled);
}

void UTwinGroupProgrammaticWidget::NativeConstruct()
{
    Super::NativeConstruct();

    if (AddTwinUsingModelButton)
    {
        AddTwinUsingModelButton->OnClicked.RemoveDynamic(this, &UTwinGroupProgrammaticWidget::HandleAddTwinButtonClicked);
        AddTwinUsingModelButton->OnClicked.AddDynamic(this, &UTwinGroupProgrammaticWidget::HandleAddTwinButtonClicked);
    }

    if (TwinGroupCheckBox)
    {
        TwinGroupCheckBox->OnCheckStateChanged.RemoveDynamic(this, &UTwinGroupProgrammaticWidget::HandleTwinGroupCheckBoxChanged);
        TwinGroupCheckBox->OnCheckStateChanged.AddDynamic(this, &UTwinGroupProgrammaticWidget::HandleTwinGroupCheckBoxChanged);
    }

    if (ExpandCollapseButton)
    {
        ExpandCollapseButton->OnClicked.RemoveDynamic(this, &UTwinGroupProgrammaticWidget::HandleExpandCollapseClicked);
        ExpandCollapseButton->OnClicked.AddDynamic(this, &UTwinGroupProgrammaticWidget::HandleExpandCollapseClicked);
    }

    bListVisible = false;
    if (ChildBox)
    {
        ChildBox->SetVisibility(ESlateVisibility::Collapsed);
    }
}

void UTwinGroupProgrammaticWidget::NativeDestruct()
{
    OnListToggled.RemoveDynamic(this, &UTwinGroupProgrammaticWidget::HandleListToggled);

    if (AddTwinUsingModelButton)
    {
        AddTwinUsingModelButton->OnClicked.RemoveDynamic(this, &UTwinGroupProgrammaticWidget::HandleAddTwinButtonClicked);
    }

    if (TwinGroupCheckBox)
    {
        TwinGroupCheckBox->OnCheckStateChanged.RemoveDynamic(this, &UTwinGroupProgrammaticWidget::HandleTwinGroupCheckBoxChanged);
    }

    if (ExpandCollapseButton)
    {
        ExpandCollapseButton->OnClicked.RemoveDynamic(this, &UTwinGroupProgrammaticWidget::HandleExpandCollapseClicked);
    }

    if (GetWorld())
    {
        GetWorld()->GetTimerManager().ClearTimer(TimerHandle);
    }

    Super::NativeDestruct();
}

void UTwinGroupProgrammaticWidget::BuildWidgetTree()
{
    // ====== Root: RootVerticalBox ======
    RootVerticalBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("RootVerticalBox"));
    RootVerticalBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    WidgetTree->RootWidget = RootVerticalBox;

    // ====== TwinGroupCheckBox ======
    TwinGroupCheckBox = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), TEXT("TwinGroupCheckBox"));
    TwinGroupCheckBox->SetWidgetStyle(CustomSlateStyles::_ToggleButtonGreyStyle());
    TwinGroupCheckBox->SetIsChecked(false);
    RootVerticalBox->AddChild(TwinGroupCheckBox);

    if (UVerticalBoxSlot* CheckBoxSlot = Cast<UVerticalBoxSlot>(TwinGroupCheckBox->Slot))
    {
        CheckBoxSlot->SetHorizontalAlignment(HAlign_Fill);
        CheckBoxSlot->SetVerticalAlignment(VAlign_Fill);
    }

    // ====== CheckBoxInternalHorizontalBox ======
    CheckBoxInternalHorizontalBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("CheckBoxInternalHorizontalBox"));
    CheckBoxInternalHorizontalBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    CheckBoxInternalHorizontalBox->SetClipping(EWidgetClipping::ClipToBounds);
    TwinGroupCheckBox->AddChild(CheckBoxInternalHorizontalBox);

    ExpandCollapseButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ExpandCollapseButton"));
    if (ExpandCollapseButton)
    {
        ExpandCollapseButton->SetVisibility(ESlateVisibility::Visible);
        ExpandCollapseButton->SetStyle(CustomSlateStyles::_SimpleButtonLightHoverStyle());
        CheckBoxInternalHorizontalBox->AddChild(ExpandCollapseButton);
        if (UHorizontalBoxSlot* HBoxSlot = Cast<UHorizontalBoxSlot>(ExpandCollapseButton->Slot))
        {
            HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
            HBoxSlot->SetPadding(FMargin(0.f));
            HBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
            HBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
        }

        ExpandCollapseIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("ExpandCollapseIcon"));
        if (ExpandCollapseIcon)
        {
            ExpandCollapseIcon->SetVisibility(ESlateVisibility::Visible);
            ExpandCollapseIcon->SetBrush(TurboTwinIcons::Sized(bListVisible ? TurboTwinIcons::Action::Collapse() : TurboTwinIcons::Action::Expand(), FVector2D(8.0f, 8.0f)));
            ExpandCollapseIcon->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.8f));
            ExpandCollapseIcon->SetDesiredSizeOverride(FVector2D(8.0f, 8.0f));
            ExpandCollapseButton->AddChild(ExpandCollapseIcon);
            if (UButtonSlot* ButtonSlot = Cast<UButtonSlot>(ExpandCollapseIcon->Slot))
            {
                ButtonSlot->SetPadding(FMargin(5.f, 0.f));
                ButtonSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
                ButtonSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
            }
        }
    }

    // ====== IconContainerBorder ======
    IconContainerBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("IconContainerBorder"));
    if (IconContainerBorder)
    {
        IconContainerBorder->SetPadding(FMargin(0.f));
        IconContainerBorder->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.f));
        IconContainerBorder->SetHorizontalAlignment(HAlign_Left);
        IconContainerBorder->SetVerticalAlignment(VAlign_Center);
        CheckBoxInternalHorizontalBox->AddChild(IconContainerBorder);

        if (UHorizontalBoxSlot* IconContainerSlot = Cast<UHorizontalBoxSlot>(IconContainerBorder->Slot))
        {
            IconContainerSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
            IconContainerSlot->SetHorizontalAlignment(HAlign_Fill);
            IconContainerSlot->SetVerticalAlignment(VAlign_Fill);
        }

        // ====== GroupIcon ======
        GroupIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("GroupIcon"));
        if (GroupIcon)
        {
            GroupIcon->SetBrush(TurboTwinIcons::Sized(TurboTwinIcons::Content::TwinGroup(), FVector2D(12.f, 12.f)));
            GroupIcon->SetDesiredSizeOverride(FVector2D(12.f, 12.f));
            IconContainerBorder->AddChild(GroupIcon);

            if (UBorderSlot* IconSlot = Cast<UBorderSlot>(GroupIcon->Slot))
            {
                IconSlot->SetPadding(FMargin(5.f, 7.f, 5.f, 7.f));
                IconSlot->SetHorizontalAlignment(HAlign_Left);
                IconSlot->SetVerticalAlignment(VAlign_Center);
            }
        }
    }

    // ====== ModelIdRichText ======
    ModelIdRichText = WidgetTree->ConstructWidget<URichTextBlock>(URichTextBlock::StaticClass(), TEXT("ModelIdRichText"));
    ModelIdRichText->SetText(FText::FromString(TEXT("Rich Text Block")));
    ModelIdRichText->SetClipping(EWidgetClipping::ClipToBounds);
    if (SearchTextStyleSet)
    {
        ModelIdRichText->SetTextStyleSet(SearchTextStyleSet);
    }
    CheckBoxInternalHorizontalBox->AddChild(ModelIdRichText);

    if (UHorizontalBoxSlot* RichTextSlot = Cast<UHorizontalBoxSlot>(ModelIdRichText->Slot))
    {
        RichTextSlot->SetPadding(FMargin(2.f));
        RichTextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        RichTextSlot->SetHorizontalAlignment(HAlign_Fill);
        RichTextSlot->SetVerticalAlignment(VAlign_Center);
    }

    // ====== ModelIdLabel (hidden, used for text source) ======
    ModelIdLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ModelIdLabel"));
    ModelIdLabel->SetText(FText::FromString(TEXT("Text Block")));
    ModelIdLabel->SetVisibility(ESlateVisibility::Collapsed);
    CheckBoxInternalHorizontalBox->AddChild(ModelIdLabel);

    if (UHorizontalBoxSlot* LabelSlot = Cast<UHorizontalBoxSlot>(ModelIdLabel->Slot))
    {
        LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        LabelSlot->SetHorizontalAlignment(HAlign_Fill);
        LabelSlot->SetVerticalAlignment(VAlign_Center);
    }

    // ====== ChangeCountText (shows "(N)" when group is collapsed and has changes) ======
    ChangeCountText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ChangeCountText"));
    ChangeCountText->SetText(FText::GetEmpty());
    ChangeCountText->SetColorAndOpacity(FSlateColor(CustomSlateStyles::_Orange));
    ChangeCountText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 9));
    ChangeCountText->SetVisibility(ESlateVisibility::Collapsed);
    CheckBoxInternalHorizontalBox->AddChild(ChangeCountText);

    if (UHorizontalBoxSlot* ChangeCountSlot = Cast<UHorizontalBoxSlot>(ChangeCountText->Slot))
    {
        ChangeCountSlot->SetPadding(FMargin(4.f, 0.f, 0.f, 0.f));
        ChangeCountSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        ChangeCountSlot->SetHorizontalAlignment(HAlign_Left);
        ChangeCountSlot->SetVerticalAlignment(VAlign_Center);
    }

    // ====== AddTwinUsingModelButton ======
    AddTwinUsingModelButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("AddTwinUsingModelButton"));
    FButtonStyle AddButtonStyle = CustomSlateStyles::_SimpleButtonLightHoverStyle();
    AddTwinUsingModelButton->SetStyle(AddButtonStyle);
    CheckBoxInternalHorizontalBox->AddChild(AddTwinUsingModelButton);

    if (UHorizontalBoxSlot* AddButtonSlot = Cast<UHorizontalBoxSlot>(AddTwinUsingModelButton->Slot))
    {
        AddButtonSlot->SetPadding(FMargin(0.f));
        AddButtonSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        AddButtonSlot->SetHorizontalAlignment(HAlign_Right);
        AddButtonSlot->SetVerticalAlignment(VAlign_Fill);
    }

    // ====== AddButtonContentBorder ======
    AddButtonContentBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("AddButtonContentBorder"));
    AddButtonContentBorder->SetBrushColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.0f));
    AddButtonContentBorder->SetHorizontalAlignment(HAlign_Fill);
    AddButtonContentBorder->SetVerticalAlignment(VAlign_Fill);
    AddTwinUsingModelButton->AddChild(AddButtonContentBorder);

    if (UButtonSlot* AddButtonContentSlot = Cast<UButtonSlot>(AddButtonContentBorder->Slot))
    {
        AddButtonContentSlot->SetHorizontalAlignment(HAlign_Fill);
        AddButtonContentSlot->SetVerticalAlignment(VAlign_Fill);
    }

    // ====== AddButtonIcon ======
    AddButtonIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("AddButtonIcon"));
    {
        AddButtonIcon->SetBrush(TurboTwinIcons::Sized(TurboTwinIcons::Action::Create(), FVector2D(12.0f, 12.0f)));
        AddButtonIcon->SetDesiredSizeOverride(FVector2D(12.0f, 12.0f));
    }
    AddButtonContentBorder->AddChild(AddButtonIcon);

    if (UBorderSlot* AddIconSlot = Cast<UBorderSlot>(AddButtonIcon->Slot))
    {
        AddIconSlot->SetPadding(FMargin(2.f));
        AddIconSlot->SetHorizontalAlignment(HAlign_Center);
        AddIconSlot->SetVerticalAlignment(VAlign_Center);
    }

    // ====== ChildBox ======
    ChildBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ChildBox"));
    ChildBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    RootVerticalBox->AddChild(ChildBox);

    if (UVerticalBoxSlot* ChildBoxSlot = Cast<UVerticalBoxSlot>(ChildBox->Slot))
    {
        ChildBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        ChildBoxSlot->SetHorizontalAlignment(HAlign_Fill);
        ChildBoxSlot->SetVerticalAlignment(VAlign_Fill);
    }

    // ====== ChildPaddingSpacer - indentation spacer (like WorkspaceItemWidget) ======
    ChildPaddingSpacer = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass(), TEXT("ChildPaddingSpacer"));
    if (ChildPaddingSpacer)
    {
        ChildPaddingSpacer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        ChildPaddingSpacer->SetSize(FVector2D(5.0f, 0.0f));
        ChildBox->AddChild(ChildPaddingSpacer);
    }

    // ====== ChildPanelShadow - vertical tree line indicator (like WorkspaceItemWidget) ======
    ChildPanelShadow = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("ChildPanelShadow"));
    {
        FSlateBrush Brush;
        // Narrow vertical line (1px wide) with semi-transparent black - matches WorkspaceItemWidget
        Brush.ImageSize = FVector2D(1.0f, 32.0f);
        Brush.TintColor = FSlateColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.3f));
        Brush.ImageType = ESlateBrushImageType::NoImage;
        Brush.DrawAs = ESlateBrushDrawType::Image;
        ChildPanelShadow->SetBrush(Brush);
    }
    ChildBox->AddChild(ChildPanelShadow);

    if (UHorizontalBoxSlot* ShadowSlot = Cast<UHorizontalBoxSlot>(ChildPanelShadow->Slot))
    {
        ShadowSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        ShadowSlot->SetHorizontalAlignment(HAlign_Fill);
        ShadowSlot->SetVerticalAlignment(VAlign_Fill);
    }

    // ====== TwinList - list of twin items ======
    TwinList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TwinList"));
    TwinList->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    ChildBox->AddChild(TwinList);

    if (UHorizontalBoxSlot* TwinListSlot = Cast<UHorizontalBoxSlot>(TwinList->Slot))
    {
        TwinListSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        TwinListSlot->SetHorizontalAlignment(HAlign_Fill);
        TwinListSlot->SetVerticalAlignment(VAlign_Fill);
    }
}

void UTwinGroupProgrammaticWidget::SetParams(const FTwinGroup& TwinGroupRef)
{
    if (!bWidgetTreeBuilt)
    {
        BuildWidgetTree();
        bWidgetTreeBuilt = true;
    }

    GroupId = TwinGroupRef.Dtmi;
    FullModelId = TwinGroupRef.Dtmi;

    bool NameFound;
    _ModelName = JsonHelperDTDL::ExtractModelName(TwinGroupRef.Dtmi, NameFound);

    if (!NameFound)
    {
        _ModelName = TwinGroupRef.Dtmi;
    }

    if (ModelIdLabel)
    {
        ModelIdLabel->SetText(FText::FromString(_ModelName));
    }

    if (ModelIdRichText)
    {
        ModelIdRichText->SetText(FText::FromString(_ModelName));
        ModelIdRichText->SetToolTipText(FText::FromString(_ModelName));
    }

    if (AddTwinUsingModelButton)
    {
        FString TooltipText = "Add Twin Using Model \"" + _ModelName + "\"";
        AddTwinUsingModelButton->SetToolTipText(FText::FromString(TooltipText));
    }

    if (TwinList)
    {
        TwinList->ClearChildren();
    }


    // Create TwinItem widgets for each twin in the group
    for (const FTTcDigitalTwinType& Twin : TwinGroupRef.Twins)
    {
        UTwinItemProgrammaticWidget* TwinItem = CreateTwinItemWidget(Twin);
        if (TwinItem && TwinList)
        {
            TwinList->AddChild(TwinItem);
        }
    }
}

void UTwinGroupProgrammaticWidget::AddNewTwinToList(const FTTcDigitalTwinType& Twin, const FString& InGroupId)
{
    // Only add if group ID matches
    if (InGroupId != GroupId)
    {
        return;
    }

    UTwinItemProgrammaticWidget* TwinItem = CreateTwinItemWidget(Twin);
    if (TwinItem && TwinList)
    {
        TwinList->AddChild(TwinItem);
        OnNewTwinAdded.Broadcast(Twin.TwinId, Twin.Dtmi);
    }
}

UTwinItemProgrammaticWidget* UTwinGroupProgrammaticWidget::CreateTwinItemWidget(const FTTcDigitalTwinType& Twin)
{
    UTwinItemProgrammaticWidget* TwinItem = CreateWidget<UTwinItemProgrammaticWidget>(this, UTwinItemProgrammaticWidget::StaticClass());
    if (TwinItem)
    {
        // Setup params - pass the twin and the selected twin ID (empty for now).
        // SetupParams sets the caption to the resolved display name (id
        // fallback) — don't re-set it to the raw id here.
        TwinItem->SetupParams(Twin, SelectedTwinId);

        // Bind to OnRequestEditTwinInPlace - forward edit requests to parent
        TwinItem->OnRequestEditTwinInPlace.AddDynamic(this, &UTwinGroupProgrammaticWidget::HandleOnRequestEditTwinInPlace);

        // Bind to OnTwinItemClicked - forward clicks to parent for camera focus
        TwinItem->OnTwinItemClicked.AddDynamic(this, &UTwinGroupProgrammaticWidget::HandleOnTwinItemClicked);
    }
    return TwinItem;
}

void UTwinGroupProgrammaticWidget::HandleListToggled(bool bIsListVisible)
{
    // Update child box visibility
    if (ChildBox)
    {
        ChildBox->SetVisibility(bIsListVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    }
}

void UTwinGroupProgrammaticWidget::HandleTwinGroupCheckBoxChanged(bool bIsChecked)
{
    UE_LOG(LogTemp, Warning, TEXT("[TwinGroup] HandleTwinGroupCheckBoxChanged - bIsChecked: %s, FullModelId: %s"), bIsChecked ? TEXT("true") : TEXT("false"), *FullModelId);

    // Prevent unchecking by re-click - only programmatic deselection should uncheck
    if (!bIsChecked && TwinGroupCheckBox)
    {
        TwinGroupCheckBox->SetIsChecked(true);
    }

    // Checkbox click is for selection only - expand/collapse is handled by ExpandCollapseButton
    OnSelectModel.Broadcast();
}

void UTwinGroupProgrammaticWidget::HandleExpandCollapseClicked()
{
    UE_LOG(LogTemp, Warning, TEXT("[TwinGroup] HandleExpandCollapseClicked - FullModelId: %s, bListVisible: %s"), *FullModelId, bListVisible ? TEXT("true") : TEXT("false"));

    ToggleTwinList();

    // Update expand/collapse icon
    if (ExpandCollapseIcon)
    {
        ExpandCollapseIcon->SetBrush(TurboTwinIcons::Sized(bListVisible ? TurboTwinIcons::Action::Collapse() : TurboTwinIcons::Action::Expand(), FVector2D(8.0f, 8.0f)));
    }
}

void UTwinGroupProgrammaticWidget::HandleAddTwinButtonClicked()
{
    UE_LOG(LogTemp, Warning, TEXT("[TwinGroup] HandleAddTwinButtonClicked - FullModelId: %s"), *FullModelId);
    // Broadcast OnCreateNewTwin with the model ID
    OnCreateNewTwin.Broadcast(FullModelId);
}

void UTwinGroupProgrammaticWidget::HandleOnRequestEditTwinInPlace(const FString& TwinId, const FString& Dtmi)
{
    UE_LOG(LogTemp, Warning, TEXT("[TwinGroup] HandleOnRequestEditTwinInPlace - Forwarding edit request for TwinId: %s"), *TwinId);
    // Forward to parent TwinManagerCore
    OnRequestEditTwinInPlace.Broadcast(TwinId, Dtmi);
}

void UTwinGroupProgrammaticWidget::HandleOnTwinItemClicked(const FString& TwinId)
{
    UE_LOG(LogTemp, Warning, TEXT("[TwinGroup] HandleOnTwinItemClicked - Forwarding click for TwinId: %s"), *TwinId);
    // Forward to parent TwinManagerCore for camera focus
    OnTwinItemClicked.Broadcast(TwinId);
}

bool UTwinGroupProgrammaticWidget::SelectTwinItem(const FString& InTwinId)
{
    if (!TwinList)
    {
        return false;
    }

    bool bFoundItem = false;

    // Iterate through all children of TwinList
    for (int32 i = 0; i < TwinList->GetChildrenCount(); i++)
    {
        UWidget* ChildWidget = TwinList->GetChildAt(i);
        UTwinItemProgrammaticWidget* TwinItem = Cast<UTwinItemProgrammaticWidget>(ChildWidget);
        if (TwinItem)
        {
            // Check if this item's TwinId matches (TwinId is from base class UTwinItemWidget)
            if (TwinItem->TwinId == InTwinId)
            {
                TwinItem->SetActive(true);
                bFoundItem = true;
            }
            else
            {
                TwinItem->SetActive(false);
            }
        }
    }

    // If we found the item, expand the group visually so it's visible
    // Don't call ExpandGroup() as it broadcasts OnGroupExpanded which triggers a full Refresh()
    if (bFoundItem && !bListVisible)
    {
        bListVisible = true;
        if (ChildBox)
        {
            ChildBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        }
        if (TwinGroupCheckBox)
        {
            TwinGroupCheckBox->SetIsChecked(true);
        }
        if (ChangeCountText)
        {
            ChangeCountText->SetVisibility(ESlateVisibility::Collapsed);
        }
    }

    return bFoundItem;
}

bool UTwinGroupProgrammaticWidget::SelectTwinByTwinId(const FString& TwinId)
{
    return SelectTwinItem(TwinId);
}

void UTwinGroupProgrammaticWidget::DeselectAllTwinItems()
{
    if (!TwinList)
    {
        return;
    }

    // Iterate through all children of TwinList and deselect them
    for (int32 i = 0; i < TwinList->GetChildrenCount(); i++)
    {
        UWidget* ChildWidget = TwinList->GetChildAt(i);
        UTwinItemProgrammaticWidget* TwinItem = Cast<UTwinItemProgrammaticWidget>(ChildWidget);
        if (TwinItem)
        {
            TwinItem->SetActive(false);
        }
    }
}

bool UTwinGroupProgrammaticWidget::RemoveTwinItem(const FString& InTwinId)
{
    if (!TwinList)
    {
        return false;
    }

    // Find and remove the twin item widget with matching TwinId
    for (int32 i = TwinList->GetChildrenCount() - 1; i >= 0; i--)
    {
        UTwinItemProgrammaticWidget* TwinItem = Cast<UTwinItemProgrammaticWidget>(TwinList->GetChildAt(i));
        if (TwinItem && TwinItem->TwinId == InTwinId)
        {
            TwinList->RemoveChildAt(i);
            UE_LOG(LogTemp, Log, TEXT("[TwinGroup] Removed twin item: %s from group: %s"), *InTwinId, *FullModelId);
            return true;
        }
    }

    return false;
}

void UTwinGroupProgrammaticWidget::ToggleTwinList()
{
    if (bListVisible)
    {
        bListVisible = false;
        if (ChildBox)
        {
            ChildBox->SetVisibility(ESlateVisibility::Collapsed);
        }
        // Show change count when collapsed (if there are changes)
        if (ChangeCountText && ChangeCount > 0)
        {
            ChangeCountText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        }
    }
    else
    {
        bListVisible = true;
        if (ChildBox)
        {
            ChildBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        }
        // Hide change count when expanded
        if (ChangeCountText)
        {
            ChangeCountText->SetVisibility(ESlateVisibility::Collapsed);
        }
    }
    OnListToggled.Broadcast(bListVisible);
}

void UTwinGroupProgrammaticWidget::ExpandGroup()
{
    bListVisible = true;
    if (ChildBox)
    {
        ChildBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    }
    if (TwinGroupCheckBox)
    {
        TwinGroupCheckBox->SetIsChecked(true);
    }
    // Hide change count when expanded
    if (ChangeCountText)
    {
        ChangeCountText->SetVisibility(ESlateVisibility::Collapsed);
    }
    // Notify parent to clear changes for this group
    OnGroupExpanded.Broadcast(FullModelId);
}

void UTwinGroupProgrammaticWidget::ExpandGroupForSearch()
{
    // Expand group visually for search display WITHOUT broadcasting OnGroupExpanded
    // This prevents the Refresh() cascade that would reset search state
    bListVisible = true;
    if (ChildBox)
    {
        ChildBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    }
    if (TwinGroupCheckBox)
    {
        TwinGroupCheckBox->SetIsChecked(true);
    }
    // Hide change count when expanded
    if (ChangeCountText)
    {
        ChangeCountText->SetVisibility(ESlateVisibility::Collapsed);
    }
    // NOTE: Do NOT broadcast OnGroupExpanded here - it triggers Refresh() which resets search
}

void UTwinGroupProgrammaticWidget::CollapseGroup()
{
    bListVisible = false;
    if (ChildBox)
    {
        ChildBox->SetVisibility(ESlateVisibility::Collapsed);
    }
    if (TwinGroupCheckBox)
    {
        TwinGroupCheckBox->SetIsChecked(false);
    }
    // Show change count when collapsed (if there are changes)
    if (ChangeCountText && ChangeCount > 0)
    {
        ChangeCountText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    }
}

void UTwinGroupProgrammaticWidget::SearchRequested_Implementation(bool IsSearchActive, const FText& SearchTerm)
{
    if (!TwinList)
    {
        return;
    }

    if (IsSearchActive)
    {
        TwinList->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

        // Propagate search to all child TwinItem widgets
        for (int32 i = 0; i < TwinList->GetChildrenCount(); i++)
        {
            UWidget* ChildWidget = TwinList->GetChildAt(i);
            UTwinItemProgrammaticWidget* TwinItem = Cast<UTwinItemProgrammaticWidget>(ChildWidget);
            if (TwinItem && IsValid(TwinItem))
            {
                // Call the implementation directly since we know the type
                TwinItem->SearchRequested_Implementation(IsSearchActive, SearchTerm);
            }
        }

        if (ModelIdLabel && ModelIdRichText)
        {
            if (ModelIdLabel->GetText().ToString().Contains(SearchTerm.ToString()))
            {
                SetVisibility(ESlateVisibility::SelfHitTestInvisible);
                ModelIdRichText->SetText(UGenericUtilityFunctions::FormatSearchTermRichText(ModelIdLabel->GetText().ToString(), SearchTerm.ToString()));
                // Auto-expand the group when group name matches (without triggering Refresh)
                ExpandGroupForSearch();
            }
            else
            {
                ModelIdRichText->SetText(ModelIdLabel->GetText());

                FTimerDelegate TimerDelegate;
                TimerDelegate.BindUFunction(this, FName("SetVisibilityIfChildHasSearchTerm"));
                if (GetWorld())
                {
                    GetWorld()->GetTimerManager().SetTimer(TimerHandle, TimerDelegate, DelayDuration, false);
                }
            }
        }
    }
    else
    {
        SetVisibility(ESlateVisibility::SelfHitTestInvisible);

        // Propagate search deactivation to all child TwinItem widgets - they will restore their visibility
        for (int32 i = 0; i < TwinList->GetChildrenCount(); i++)
        {
            UWidget* ChildWidget = TwinList->GetChildAt(i);
            UTwinItemProgrammaticWidget* TwinItem = Cast<UTwinItemProgrammaticWidget>(ChildWidget);
            if (TwinItem && IsValid(TwinItem))
            {
                // Call the implementation directly since we know the type
                TwinItem->SearchRequested_Implementation(IsSearchActive, SearchTerm);
            }
        }

        // When search is cleared, always make TwinList visible so all child items are shown
        // The ChildBox visibility (controlled by bListVisible) handles whether the list is expanded/collapsed
        TwinList->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        
        if (ModelIdLabel && ModelIdRichText)
        {
            ModelIdRichText->SetText(ModelIdLabel->GetText());
        }
        if (GetWorld())
        {
            GetWorld()->GetTimerManager().ClearTimer(TimerHandle);
        }
    }
}

bool UTwinGroupProgrammaticWidget::IsSearchTextFoundInChild()
{
    if (TwinList)
    {
        auto Children = TwinList->GetAllChildren();
        for (const auto Child : Children)
        {
            auto ChildTwinItem = Cast<UTwinItemProgrammaticWidget>(Child);
            if (ChildTwinItem && ChildTwinItem->IsSearchTermFound)
            {
                return true;
            }
        }
    }
    return false;
}

void UTwinGroupProgrammaticWidget::SetVisibilityIfChildHasSearchTerm()
{
    if (IsSearchTextFoundInChild())
    {
        SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        if (TwinList)
        {
            TwinList->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        }
        // Auto-expand the group to show matching children (without triggering Refresh)
        ExpandGroupForSearch();
    }
    else
    {
        SetVisibility(ESlateVisibility::Collapsed);
    }
}

void UTwinGroupProgrammaticWidget::SetChangeCount(int32 InCount)
{
    ChangeCount = InCount;
    if (ChangeCountText)
    {
        if (InCount > 0 && !bListVisible)
        {
            // Show change count badge when group is collapsed and has changes
            ChangeCountText->SetText(FText::FromString(FString::Printf(TEXT(" (%d)"), InCount)));
            ChangeCountText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        }
        else
        {
            // Hide when expanded or no changes
            ChangeCountText->SetVisibility(ESlateVisibility::Collapsed);
        }
    }

    // Update the group icon tint color to match change status
    if (GroupIcon)
    {
        if (InCount > 0)
        {
            GroupIcon->SetBrushTintColor(CustomSlateStyles::_Orange);
            GroupIcon->SetToolTipText(FText::FromString(FString::Printf(TEXT("%d change(s)"), InCount)));
        }
        else
        {
            GroupIcon->SetBrushTintColor(FSlateColor(FLinearColor::White));
            GroupIcon->SetToolTipText(FText::GetEmpty());
        }
    }
}
