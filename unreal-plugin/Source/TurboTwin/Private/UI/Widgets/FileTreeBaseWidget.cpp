// Copyright 2026 Arvikasoft.

#include "UI/Widgets/FileTreeBaseWidget.h"
#include "UI/Widgets/WorkspaceItemWidget.h"
#include "Widgets/ListToolsPanelWidget.h"
#include "Widgets/ModelListButtonsWidget.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Border.h"
#include "Components/SizeBox.h"
#include "Components/ScrollBox.h"
#include "Blueprint/WidgetTree.h"
#include "STDBFunctionLibrary.h"
#include "Helpers/DtdlHelperFunctionLibrary.h"
#include "STDBSubscriptionManager.h"
#include "Helpers/DtdlHelperFunctionLibrary.h"
#include "TurboTwinSubsystem.h"

UFileTreeBaseWidget::UFileTreeBaseWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
}

TSharedRef<SWidget> UFileTreeBaseWidget::RebuildWidget()
{
    if (!bWidgetTreeBuilt)
    {
        BuildWidgetTree();
        bWidgetTreeBuilt = true;
    }

    return Super::RebuildWidget();
}

void UFileTreeBaseWidget::BuildWidgetTree()
{
    // OuterBorder - rounded black border (matches TwinManagerCoreProgrammaticWidget)
    OuterBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("OuterBorder"));
    OuterBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

    FSlateBrush OuterBrush;
    OuterBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
    OuterBrush.TintColor = FSlateColor(FLinearColor::Black);
    OuterBrush.OutlineSettings.CornerRadii = FVector4(6.0f, 6.0f, 6.0f, 6.0f);
    OuterBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;

    OuterBorder->SetBrush(OuterBrush);
    OuterBorder->SetPadding(FMargin(1.f));
    WidgetTree->RootWidget = OuterBorder;

    // InnerBorder - rounded panel-colored border with clipping
    InnerBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("InnerBorder"));
    InnerBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    InnerBorder->SetClipping(EWidgetClipping::ClipToBounds);

    FSlateBrush InnerBrush;
    InnerBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
    InnerBrush.TintColor = FSlateColor(FAppStyle::Get().GetSlateColor("Colors.Panel"));
    InnerBrush.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
    InnerBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
    InnerBorder->SetBrush(InnerBrush);
    InnerBorder->SetPadding(FMargin(0.0f));
    OuterBorder->AddChild(InnerBorder);

    // Root: VerticalBox_0
    VerticalBox_0 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_0"));
    if (!VerticalBox_0) return;

    VerticalBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    InnerBorder->AddChild(VerticalBox_0);

    // Create HorizontalBox_0 for toolbar area
    HorizontalBox_0 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_0"));
    if (HorizontalBox_0)
    {
        HorizontalBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        VerticalBox_0->AddChild(HorizontalBox_0);

        if (UVerticalBoxSlot* HBoxSlot = Cast<UVerticalBoxSlot>(HorizontalBox_0->Slot))
        {
            HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
            HBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
            HBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
            HBoxSlot->SetPadding(FMargin(0.f, 2.f));
        }

        // Create ListToolsPanelFileTree (pure Slate widget, UWidget subclass)
        ListToolsPanelFileTree = WidgetTree->ConstructWidget<UListToolsPanelWidget>(UListToolsPanelWidget::StaticClass(), TEXT("ListToolsPanelFileTree"));
        if (ListToolsPanelFileTree)
        {
            // Hide Refresh and Save buttons - models update via Spacetime callbacks, no state to save
            ListToolsPanelFileTree->bRefreshButtonVisible = false;
            ListToolsPanelFileTree->bSaveButtonVisible = false;

            ListToolsPanelFileTree->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
            HorizontalBox_0->AddChild(ListToolsPanelFileTree);

            if (UHorizontalBoxSlot* LTPSlot = Cast<UHorizontalBoxSlot>(ListToolsPanelFileTree->Slot))
            {
                LTPSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
                LTPSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
                LTPSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
            }
        }

        // Create ModelListButtonsWidget (pure Slate widget, UWidget subclass)
        ModelListButtonsWidget = WidgetTree->ConstructWidget<UModelListButtonsWidget>(UModelListButtonsWidget::StaticClass(), TEXT("ModelListButtonsWidget"));
        if (ModelListButtonsWidget)
        {
            ModelListButtonsWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
            HorizontalBox_0->AddChild(ModelListButtonsWidget);

            if (UHorizontalBoxSlot* MLBSlot = Cast<UHorizontalBoxSlot>(ModelListButtonsWidget->Slot))
            {
                MLBSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
                MLBSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
                MLBSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
            }
        }
    }

    // Create SizeBox_0 for scroll content area
    SizeBox_0 = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_0"));
    if (SizeBox_0)
    {
        SizeBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        VerticalBox_0->AddChild(SizeBox_0);

        if (UVerticalBoxSlot* SizeBoxSlot = Cast<UVerticalBoxSlot>(SizeBox_0->Slot))
        {
            SizeBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            SizeBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
            SizeBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
        }

        // Create ScrollBox_0 inside SizeBox
        ScrollBox_0 = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("ScrollBox_0"));
        if (ScrollBox_0)
        {
            ScrollBox_0->SetVisibility(ESlateVisibility::Visible);
            ScrollBox_0->SetWidgetBarStyle(FCoreStyle::Get().GetWidgetStyle<FScrollBarStyle>("ScrollBar"));
            SizeBox_0->AddChild(ScrollBox_0);

            // Create ContentBox (VerticalBox) inside ScrollBox for workspace items
            ContentBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ContentBox"));
            if (ContentBox)
            {
                ContentBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
                ScrollBox_0->AddChild(ContentBox);
            }
        }
    }
}

void UFileTreeBaseWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
}

void UFileTreeBaseWidget::NativeConstruct()
{
    Super::NativeConstruct();

    // Bind to ListToolsPanel delegates
    // NOTE: Refresh/Save buttons not bound - models are updated via Spacetime callbacks
    if (ListToolsPanelFileTree)
    {
        ListToolsPanelFileTree->OnAddButtonClicked.AddDynamic(this, &UFileTreeBaseWidget::HandleAddButtonClicked);
        ListToolsPanelFileTree->OnSearchTextChanged.AddDynamic(this, &UFileTreeBaseWidget::HandleSearchTextChanged);
    }

    // Bind to ModelListButtons delegates if needed
    // if (ModelListButtonsWidget) { ... }

    // Set fixed list width when NOT in editor mode (matches BP Event Construct logic)
    // This prevents the list from expanding/contracting when edit/delete buttons appear on hover
    if (!IsEditorMode)
    {
        SetListWidth(400.0f);
    }

    // Enable auto-refresh to subscribe to model change events from Spacetime
    EnableAutoRefresh();
}

void UFileTreeBaseWidget::NativeDestruct()
{
    // Disable auto-refresh to unbind Spacetime callbacks
    DisableAutoRefresh();

    // Unbind from ListToolsPanel delegates
    if (ListToolsPanelFileTree)
    {
        ListToolsPanelFileTree->OnAddButtonClicked.RemoveDynamic(this, &UFileTreeBaseWidget::HandleAddButtonClicked);
        ListToolsPanelFileTree->OnSearchTextChanged.RemoveDynamic(this, &UFileTreeBaseWidget::HandleSearchTextChanged);
    }

    Super::NativeDestruct();
}

// ============================================
// Button click handlers - forward to delegates
// ============================================

void UFileTreeBaseWidget::HandleAddButtonClicked()
{
    AddButtonClicked.Broadcast();
}

void UFileTreeBaseWidget::HandleSearchTextChanged(const FText& InText)
{
    FilterBySearchText(InText.ToString());
}

// ============================================
// Functions (from JSON functions section)
// ============================================

void UFileTreeBaseWidget::InitiateFileTreeBase()
{
    // Ensure widget tree is built before accessing child widgets like ContentBox
    // This is needed when CreateWidget<> is used and InitiateFileTreeBase is called
    // before the widget is added to a parent (which would normally trigger RebuildWidget)
    if (!bWidgetTreeBuilt)
    {
        BuildWidgetTree();
        bWidgetTreeBuilt = true;
    }

    // Now that we only support Spacetime, InitiateFileTreeBase just refreshes from the database
    if (!Initiated)
    {
        Clear();
        RefreshFromDatabase();
    }
}

void UFileTreeBaseWidget::NewWorkspaceItemSelected(UWorkspaceItemWidget* InWorkspaceItem)
{
    // Deselect previous selection
    if (SelectedWorkspaceItem && SelectedWorkspaceItem != InWorkspaceItem)
    {
        SelectedWorkspaceItem->SetWorkspaceItemSelected(false);
    }

    // Select new item
    SelectedWorkspaceItem = InWorkspaceItem;
    if (SelectedWorkspaceItem)
    {
        SelectedWorkspaceItem->SetWorkspaceItemSelected(true);
    }

    // Broadcast selection change with parameters
    bool bAnyObjectSelected = InWorkspaceItem != nullptr;
    UWidget* RightCenterAnchor = InWorkspaceItem;  // Use workspace item as anchor
    FString Dtmi = InWorkspaceItem ? InWorkspaceItem->Dtmi : FString();
    OnSelectionChange.Broadcast(bAnyObjectSelected, RightCenterAnchor, InWorkspaceItem, Dtmi);
}

void UFileTreeBaseWidget::Clear()
{
    // Clear the content box and reset state
    if (ContentBox)
    {
        ContentBox->ClearChildren();
    }

    // Clear tracking data
    DtmiToWorkspaceItem.Empty();
    RootLevelWidgets.Empty();
    SelectedWorkspaceItem = nullptr;
    L_CurrentWorkspaceItem = nullptr;
}

void UFileTreeBaseWidget::OnItemRemove(const FString& FilePath)
{
    // Handle item removal - broadcast delegate with file path
    OnRemoveClicked.Broadcast(FilePath);
}

void UFileTreeBaseWidget::OnItemClick()
{
    // Handle item click - broadcast selected delegate
    OnSelected.Broadcast();
}

void UFileTreeBaseWidget::FullRefresh()
{
    // Full refresh: clear and reinitialize
    Initiated = false;
    InitiateFileTreeBase();
}

void UFileTreeBaseWidget::AddChildToRoot(UWidget* InChild)
{
    if (ContentBox && InChild)
    {
        ContentBox->AddChild(InChild);
    }
}

void UFileTreeBaseWidget::SetListWidth(float InWidth)
{
    if (SizeBox_0)
    {
        SizeBox_0->SetWidthOverride(InWidth);
    }
}

void UFileTreeBaseWidget::RevertClickedOnRow()
{
    // Revert clicked state on rows
    // This would iterate through workspace items and reset their state
    for (auto& Pair : DtmiToWorkspaceItem)
    {
        if (UWorkspaceItemWidget* Item = Pair.Value)
        {
            Item->SetWorkspaceItemSelected(false);
        }
    }
    SelectedWorkspaceItem = nullptr;
}

void UFileTreeBaseWidget::SetEditorMode(bool bInEditorMode)
{
    IsEditorMode = bInEditorMode;

    // Update all workspace items
    for (auto& Pair : DtmiToWorkspaceItem)
    {
        if (UWorkspaceItemWidget* Item = Pair.Value)
        {
            Item->SetEditorMode(bInEditorMode);
        }
    }
}

void UFileTreeBaseWidget::UpdateNewModel()
{
    // Called when a new model is added
    // Use RefreshFromDatabase() instead of FullRefresh() to preserve expand states
    IsModelAdded = true;
    RefreshFromDatabase();
}

void UFileTreeBaseWidget::UpdateExistingModel()
{
    // Called when an existing model is updated
    // Use RefreshFromDatabase() instead of FullRefresh() to preserve expand states
    RefreshFromDatabase();
}

void UFileTreeBaseWidget::UpdateDeletedModel()
{
    // Called when a model is deleted
    // Use RefreshFromDatabase() instead of FullRefresh() to preserve expand states
    RefreshFromDatabase();
}

void UFileTreeBaseWidget::ExpandAll()
{
    // Expand all workspace items
    IsExpanded = true;
    bAllExpanded = true;
    for (auto& Pair : DtmiToWorkspaceItem)
    {
        if (UWorkspaceItemWidget* Item = Pair.Value)
        {
            Item->IsCollapsed = false;
            Item->UpdateRowVisual();
        }
    }
    OnCallExpandCollapse.Broadcast();
}

// ============================================
// Event handlers for custom events (from JSON delegates)
// ============================================

void UFileTreeBaseWidget::HandleWorkspaceItemClicked(UWorkspaceItemWidget* ClickedItem)
{
    UE_LOG(LogTemp, Warning, TEXT("UFileTreeBaseWidget::HandleWorkspaceItemClicked called, ClickedItem=%s"), ClickedItem ? *ClickedItem->Dtmi : TEXT("null"));

    // Handle workspace item clicked - select the clicked item
    if (ClickedItem)
    {
        NewWorkspaceItemSelected(ClickedItem);
    }
    // Also broadcast the OnSelected delegate
    UE_LOG(LogTemp, Warning, TEXT("UFileTreeBaseWidget::HandleWorkspaceItemClicked - Broadcasting OnSelected"));
    OnSelected.Broadcast();
}

void UFileTreeBaseWidget::HandleWorkspaceItemDragCancelled(UWorkspaceItemWidget* WidgetRef, const FTTcDtdlInterfaceType& STDBModelData)
{
    // Handle workspace item drag cancelled - pass through the widget and model data
    WorkspaceItemDragCancelled.Broadcast(WidgetRef, STDBModelData);
}

void UFileTreeBaseWidget::HandleOnModelEdit(const FString& InConnectionName, UWorkspaceItemWidget* WorkspaceItemRef, const FTTcDtdlInterfaceType& STDBModelRef)
{
    // Handle model edit event - broadcast with all required parameters
    OnModelEdited.Broadcast(InConnectionName, WorkspaceItemRef, STDBModelRef);
}

void UFileTreeBaseWidget::HandleItemClicked(const FString& InConnectionName, const FString& InDtmi, UWorkspaceItemWidget* ParentRef, const FTTcDtdlInterfaceType& STDBModelRef)
{
    // Handle item clicked
    NewWorkspaceItemSelected(ParentRef);
}

void UFileTreeBaseWidget::HandleAddNewModel(const FTTcDtdlInterfaceType& STDBModelRef, const FString& InConnectionName)
{
    // Handle add new model
    UpdateNewModel();
}

void UFileTreeBaseWidget::HandleOnDeleteModel(UWorkspaceItemWidget* WorkspaceItem, const FTTcDtdlInterfaceType& STDBModelRef)
{
    // Delete the model from Spacetime
    if (!STDBModelRef.Dtmi.IsEmpty())
    {
        // Use cascade delete to also remove dependent data
        bool bDeleted = USTDBFunctionLibrary::DeleteSTDBModel(STDBModelRef, true, ConnectionName);
        if (bDeleted)
        {
            UE_LOG(LogTemp, Log, TEXT("UFileTreeBaseWidget: Model '%s' deletion requested"), *STDBModelRef.Dtmi);
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("UFileTreeBaseWidget: Failed to delete model '%s'"), *STDBModelRef.Dtmi);
        }
    }

    // Refresh the UI (the actual removal will happen via OnModelDeleted callback)
    UpdateDeletedModel();
}

// ============================================
// Spacetime Model Population
// ============================================

void UFileTreeBaseWidget::PopulateModels(const FString& InConnectionName, const TArray<FTTcDtdlInterfaceType>& Models)
{
    // Ensure widget tree is built
    if (!bWidgetTreeBuilt)
    {
        BuildWidgetTree();
        bWidgetTreeBuilt = true;
    }

    ConnectionName = InConnectionName;
    AllModels = Models;
    // NOTE: Don't clear DtmiToWorkspaceItem here - BuildHierarchyView needs it for SaveExpandStates()

    BuildHierarchyView();

    Initiated = true;
}

void UFileTreeBaseWidget::RefreshFromDatabase()
{
    UE_LOG(LogTemp, Warning, TEXT("UFileTreeBaseWidget::RefreshFromDatabase called, ConnectionName='%s'"), *ConnectionName);

    if (ConnectionName.IsEmpty())
    {
        // Try to get connection from TurboTwinSubsystem
        if (GEngine)
        {
            if (UTurboTwinSubsystem* TurboTwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
            {
                ConnectionName = TurboTwinSubsystem->GetCurrentConnectionName();
                UE_LOG(LogTemp, Warning, TEXT("UFileTreeBaseWidget::RefreshFromDatabase - Got connection from subsystem: '%s'"), *ConnectionName);
            }
        }
    }

    if (ConnectionName.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("UFileTreeBaseWidget::RefreshFromDatabase: No connection name set"));
        return;
    }

    TArray<FTTcDtdlInterfaceType> Models;
    USTDBFunctionLibrary::GetSTDBModels(Models, ConnectionName);
    PopulateModels(ConnectionName, Models);

    UE_LOG(LogTemp, Warning, TEXT("UFileTreeBaseWidget: Refreshed %d models from database for connection '%s'"), Models.Num(), *ConnectionName);
}

void UFileTreeBaseWidget::BuildHierarchyView()
{
    if (!ContentBox)
    {
        UE_LOG(LogTemp, Warning, TEXT("UFileTreeBaseWidget::BuildHierarchyView: ContentBox is null"));
        return;
    }

    // Save current expand state before rebuilding
    SaveExpandStates();

    // Clear existing content
    ContentBox->ClearChildren();
    DtmiToWorkspaceItem.Empty();
    RootLevelWidgets.Empty();

    // Build a map of parent DTMI to child models using dtdl_extends table
    TMap<FString, TArray<FTTcDtdlInterfaceType>> ParentToChildren;
    TSet<FString> ModelsWithParent;

    // First pass: build parent-to-children map by querying extends table for each model
    for (const FTTcDtdlInterfaceType& Model : AllModels)
    {
        TArray<FString> Parents = UDtdlHelperFunctionLibrary::GetDirectParents(Model.Dtmi);
        for (const FString& ParentDtmi : Parents)
        {
            ParentToChildren.FindOrAdd(ParentDtmi).Add(Model);
            ModelsWithParent.Add(Model.Dtmi);
        }
    }

    TSet<FString> ProcessedDtmis;

    // Process root models (those without a parent in our model set)
    for (const FTTcDtdlInterfaceType& Model : AllModels)
    {
        // Skip if already processed or if this model has a parent
        if (ProcessedDtmis.Contains(Model.Dtmi) || ModelsWithParent.Contains(Model.Dtmi))
        {
            continue;
        }

        // Check if this model has children (is a parent)
        bool bHasChildren = ParentToChildren.Contains(Model.Dtmi);

        // Also use DtdlHelperFunctionLibrary to check for children if connection available
        if (!bHasChildren && !ConnectionName.IsEmpty())
        {
            bHasChildren = UDtdlHelperFunctionLibrary::GetModelDescendants(Model.Dtmi, ConnectionName).Num() > 0;
        }

        UE_LOG(LogTemp, Warning, TEXT("FileTreeBase: Model %s - bHasChildren=%d, HasParent=%d"),
            *Model.Dtmi,
            bHasChildren,
            ModelsWithParent.Contains(Model.Dtmi) ? 1 : 0);

        // Create workspace item - directory if has children, file otherwise
        UWorkspaceItemWidget* RootItem = CreateModelWorkspaceItem(Model, bHasChildren);
        if (RootItem)
        {
            DtmiToWorkspaceItem.Add(Model.Dtmi, RootItem);
            ProcessedDtmis.Add(Model.Dtmi);

            // Recursively add children
            if (bHasChildren)
            {
                AddChildrenRecursive(RootItem, Model.Dtmi, ParentToChildren, ProcessedDtmis);

                // Set change count for this parent item
                int32 ItemChangeCount = CalculateChangeCount(Model.Dtmi);
                RootItem->SetChangeCount(ItemChangeCount);
            }

            // Set change status indicator (+/*)
            if (AddedDtmis.Contains(Model.Dtmi))
            {
                RootItem->SetChangeStatus(EFileTreeChange::Added);
            }
            else if (ModifiedDtmis.Contains(Model.Dtmi))
            {
                RootItem->SetChangeStatus(EFileTreeChange::Modified);
            }

            // Add to root content
            ContentBox->AddChild(RootItem);
            RootLevelWidgets.Add(RootItem);
        }
    }

    // Process any remaining models that weren't added (orphans with missing parent)
    for (const FTTcDtdlInterfaceType& Model : AllModels)
    {
        if (!ProcessedDtmis.Contains(Model.Dtmi))
        {
            bool bHasChildren = ParentToChildren.Contains(Model.Dtmi);
            UWorkspaceItemWidget* Item = CreateModelWorkspaceItem(Model, bHasChildren);
            if (Item)
            {
                DtmiToWorkspaceItem.Add(Model.Dtmi, Item);
                ProcessedDtmis.Add(Model.Dtmi);

                if (bHasChildren)
                {
                    AddChildrenRecursive(Item, Model.Dtmi, ParentToChildren, ProcessedDtmis);

                    // Set change count for this parent item
                    int32 ItemChangeCount = CalculateChangeCount(Model.Dtmi);
                    Item->SetChangeCount(ItemChangeCount);
                }

                // Set change status indicator (+/*)
                if (AddedDtmis.Contains(Model.Dtmi))
                {
                    Item->SetChangeStatus(EFileTreeChange::Added);
                }
                else if (ModifiedDtmis.Contains(Model.Dtmi))
                {
                    Item->SetChangeStatus(EFileTreeChange::Modified);
                }

                ContentBox->AddChild(Item);
                RootLevelWidgets.Add(Item);
            }
        }
    }

    // Restore expand state after rebuilding
    RestoreExpandStates();

    UE_LOG(LogTemp, Log, TEXT("UFileTreeBaseWidget::BuildHierarchyView: Created %d root items, %d total items"),
        RootLevelWidgets.Num(), DtmiToWorkspaceItem.Num());
}

void UFileTreeBaseWidget::AddChildrenRecursive(UWorkspaceItemWidget* ParentItem, const FString& ParentDtmi,
    const TMap<FString, TArray<FTTcDtdlInterfaceType>>& ParentToChildren, TSet<FString>& ProcessedDtmis)
{
    if (!ParentToChildren.Contains(ParentDtmi))
    {
        return;
    }

    for (const FTTcDtdlInterfaceType& ChildModel : ParentToChildren[ParentDtmi])
    {
        if (ProcessedDtmis.Contains(ChildModel.Dtmi))
        {
            continue;
        }

        // Check if this child also has children (making it a nested parent)
        bool bChildHasChildren = ParentToChildren.Contains(ChildModel.Dtmi);

        UWorkspaceItemWidget* ChildItem = CreateModelWorkspaceItem(ChildModel, bChildHasChildren);
        if (ChildItem)
        {
            DtmiToWorkspaceItem.Add(ChildModel.Dtmi, ChildItem);
            ProcessedDtmis.Add(ChildModel.Dtmi);

            // Add to parent's content
            ParentItem->AddContent(ChildItem, -1);

            // Recursively add grandchildren
            if (bChildHasChildren)
            {
                AddChildrenRecursive(ChildItem, ChildModel.Dtmi, ParentToChildren, ProcessedDtmis);

                // Set change count for this nested parent item
                int32 ItemChangeCount = CalculateChangeCount(ChildModel.Dtmi);
                ChildItem->SetChangeCount(ItemChangeCount);
            }

            // Set change status indicator (+/*)
            if (AddedDtmis.Contains(ChildModel.Dtmi))
            {
                ChildItem->SetChangeStatus(EFileTreeChange::Added);
            }
            else if (ModifiedDtmis.Contains(ChildModel.Dtmi))
            {
                ChildItem->SetChangeStatus(EFileTreeChange::Modified);
            }
        }
    }
}

UWorkspaceItemWidget* UFileTreeBaseWidget::CreateModelWorkspaceItem(const FTTcDtdlInterfaceType& Model, bool bIsParent)
{
    // Extract display name from LocalizableStringType entries
    FString DisplayName = Model.Dtmi;
    for (const FTTcStringMapType& Entry : Model.DisplayName.Entries)
    {
        if (Entry.Key == TEXT("en") && !Entry.Value.IsEmpty())
        {
            DisplayName = Entry.Value;
            break;
        }
        // Fallback to first non-empty value
        if (!Entry.Value.IsEmpty() && DisplayName == Model.Dtmi)
        {
            DisplayName = Entry.Value;
        }
    }

    // Create workspace item widget
    UWorkspaceItemWidget* NewItem = CreateWidget<UWorkspaceItemWidget>(this, UWorkspaceItemWidget::StaticClass());
    if (!NewItem)
    {
        return nullptr;
    }

    // Configure the workspace item for Spacetime mode
    NewItem->ConnectionName = ConnectionName;
    NewItem->Dtmi = Model.Dtmi;
    NewItem->STDBModelRef = Model;
    NewItem->FileTreeBase = this;
    NewItem->AlwaysHideButtons = AlwaysHideItemButtons;
    NewItem->IsEditorMode = IsEditorMode;
    NewItem->bEditButtonVisible = bShowEditButtons;
    NewItem->IsSelected = false;
    NewItem->IsCollapsed = true;  // All items start collapsed by default
    NewItem->bIsParentItem = bIsParent;  // Set parent flag for directory mode display

    // Initialize the workspace item
    NewItem->InitWorkspaceItem();

    // Track in path map (using Dtmi as path for Spacetime mode)
    DtmiToWorkspaceItem.Add(Model.Dtmi, NewItem);

    // Bind to workspace item delegates
    NewItem->OnItemClicked.AddDynamic(this, &UFileTreeBaseWidget::HandleWorkspaceItemClicked);
    NewItem->OnEditClicked.AddDynamic(this, &UFileTreeBaseWidget::HandleOnModelEdit);
    NewItem->OnRemoveClicked.AddDynamic(this, &UFileTreeBaseWidget::HandleOnDeleteModel);
    NewItem->OnWorkspaceDragCancelled.AddDynamic(this, &UFileTreeBaseWidget::HandleWorkspaceItemDragCancelled);

    // Store the current workspace item reference
    L_CurrentWorkspaceItem = NewItem;

    return NewItem;
}

// ============================================
// Change Tracking Functions (from Slate version)
// ============================================

int32 UFileTreeBaseWidget::CalculateChangeCount(const FString& ParentDtmi) const
{
    // Build a map of parent DTMI to child models using dtdl_extends table
    TMap<FString, TArray<FTTcDtdlInterfaceType>> ParentToChildren;
    for (const FTTcDtdlInterfaceType& Model : AllModels)
    {
        TArray<FString> Parents = UDtdlHelperFunctionLibrary::GetDirectParents(Model.Dtmi);
        for (const FString& ParentModelDtmi : Parents)
        {
            ParentToChildren.FindOrAdd(ParentModelDtmi).Add(Model);
        }
    }

    return CalculateChangeCountInternal(ParentDtmi, ParentToChildren);
}

int32 UFileTreeBaseWidget::CalculateChangeCountInternal(const FString& ParentDtmi, const TMap<FString, TArray<FTTcDtdlInterfaceType>>& ParentToChildren) const
{
    int32 Count = 0;

    // Check if this parent's direct children are in the added or modified sets
    if (const TArray<FTTcDtdlInterfaceType>* Children = ParentToChildren.Find(ParentDtmi))
    {
        for (const FTTcDtdlInterfaceType& Child : *Children)
        {
            if (AddedDtmis.Contains(Child.Dtmi) || ModifiedDtmis.Contains(Child.Dtmi))
            {
                Count++;
            }
            // Recursively count changes in grandchildren
            Count += CalculateChangeCountInternal(Child.Dtmi, ParentToChildren);
        }
    }

    return Count;
}

void UFileTreeBaseWidget::ClearChangedModels()
{
    AddedDtmis.Empty();
    ModifiedDtmis.Empty();
}

// ============================================
// Auto-Refresh Functions (from Slate version)
// ============================================

void UFileTreeBaseWidget::EnableAutoRefresh()
{
    if (bAutoRefreshEnabled)
    {
        DisableAutoRefresh();
    }

    // Try to get connection from TurboTwinSubsystem if not set
    if (ConnectionName.IsEmpty())
    {
        if (GEngine)
        {
            if (UTurboTwinSubsystem* TurboTwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
            {
                ConnectionName = TurboTwinSubsystem->GetCurrentConnectionName();
            }
        }
    }

    if (ConnectionName.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("UFileTreeBaseWidget::EnableAutoRefresh: No connection name set"));
        return;
    }

    USTDBSubscriptionManager* SubscriptionManager = GEngine ? GEngine->GetEngineSubsystem<USTDBSubscriptionManager>() : nullptr;
    if (SubscriptionManager)
    {
        SubscriptionManager->OnModelAdded.AddDynamic(this, &UFileTreeBaseWidget::HandleModelAdded);
        SubscriptionManager->OnModelUpdated.AddDynamic(this, &UFileTreeBaseWidget::HandleModelUpdated);
        SubscriptionManager->OnModelDeleted.AddDynamic(this, &UFileTreeBaseWidget::HandleModelDeleted);
        bAutoRefreshEnabled = true;

        UE_LOG(LogTemp, Log, TEXT("UFileTreeBaseWidget: Auto-refresh enabled for connection '%s'"), *ConnectionName);
    }
}

void UFileTreeBaseWidget::DisableAutoRefresh()
{
    if (!bAutoRefreshEnabled)
    {
        return;
    }

    // GEngine may be null during shutdown
    if (!GEngine)
    {
        bAutoRefreshEnabled = false;
        return;
    }

    USTDBSubscriptionManager* SubscriptionManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
    if (SubscriptionManager)
    {
        SubscriptionManager->OnModelAdded.RemoveDynamic(this, &UFileTreeBaseWidget::HandleModelAdded);
        SubscriptionManager->OnModelUpdated.RemoveDynamic(this, &UFileTreeBaseWidget::HandleModelUpdated);
        SubscriptionManager->OnModelDeleted.RemoveDynamic(this, &UFileTreeBaseWidget::HandleModelDeleted);
    }

    bAutoRefreshEnabled = false;
    UE_LOG(LogTemp, Log, TEXT("UFileTreeBaseWidget: Auto-refresh disabled"));
}

void UFileTreeBaseWidget::HandleModelAdded(const FTTcDtdlInterfaceType& NewModel)
{
    UE_LOG(LogTemp, Log, TEXT("UFileTreeBaseWidget: Model added '%s', refreshing list"), *NewModel.Dtmi);
    AddedDtmis.Add(NewModel.Dtmi);
    RefreshFromDatabase();
}

void UFileTreeBaseWidget::HandleModelUpdated(const FTTcDtdlInterfaceType& OldModel, const FTTcDtdlInterfaceType& NewModel)
{
    UE_LOG(LogTemp, Log, TEXT("UFileTreeBaseWidget: Model updated '%s', refreshing list"), *NewModel.Dtmi);
    // Only mark as modified if it wasn't already added in this session
    if (!AddedDtmis.Contains(NewModel.Dtmi))
    {
        ModifiedDtmis.Add(NewModel.Dtmi);
    }
    RefreshFromDatabase();
}

void UFileTreeBaseWidget::HandleModelDeleted(const FTTcDtdlInterfaceType& DeletedModel)
{
    UE_LOG(LogTemp, Log, TEXT("UFileTreeBaseWidget: Model deleted '%s', refreshing list"), *DeletedModel.Dtmi);
    AddedDtmis.Remove(DeletedModel.Dtmi);
    ModifiedDtmis.Remove(DeletedModel.Dtmi);
    RefreshFromDatabase();
}

// ============================================
// Search/Filter Functions (from Slate version)
// ============================================

void UFileTreeBaseWidget::FilterBySearchText(const FString& InSearchText)
{
    SearchText = InSearchText;

    // First pass: Set IsSearchTermFound on each item based on direct match
    for (auto& Pair : DtmiToWorkspaceItem)
    {
        if (UWorkspaceItemWidget* Item = Pair.Value)
        {
            if (SearchText.IsEmpty())
            {
                Item->IsSearchTermFound = true;
            }
            else
            {
                // Get display name from STDBModelRef or fall back to Dtmi
                FString DisplayName = Item->Dtmi;
                for (const FTTcStringMapType& Entry : Item->STDBModelRef.DisplayName.Entries)
                {
                    if (Entry.Key == TEXT("en") && !Entry.Value.IsEmpty())
                    {
                        DisplayName = Entry.Value;
                        break;
                    }
                    if (!Entry.Value.IsEmpty() && DisplayName == Item->Dtmi)
                    {
                        DisplayName = Entry.Value;
                    }
                }

                // Check if the display name or Dtmi contains the search text (case-insensitive)
                Item->IsSearchTermFound = DisplayName.Contains(SearchText, ESearchCase::IgnoreCase) ||
                    Item->Dtmi.Contains(SearchText, ESearchCase::IgnoreCase);
            }
        }
    }

    // Second pass: Show/hide items and expand parents with matching children
    for (auto& Pair : DtmiToWorkspaceItem)
    {
        if (UWorkspaceItemWidget* Item = Pair.Value)
        {
            if (SearchText.IsEmpty())
            {
                // Show all items when search is cleared
                Item->SetVisibility(ESlateVisibility::Visible);
            }
            else
            {
                // Check if this item or any of its children match
                bool bShouldShow = Item->GetIsSearchTextFoundInChildRecursive();
                Item->SetVisibility(bShouldShow ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);

                // If this is a parent item and should be shown, expand it to reveal matching children
                if (bShouldShow && Item->bIsParentItem)
                {
                    Item->IsCollapsed = false;
                    Item->UpdateRowVisual();
                }
            }
        }
    }
}

void UFileTreeBaseWidget::ClearSearchFilter()
{
    SearchText.Empty();

    // Show all items
    for (auto& Pair : DtmiToWorkspaceItem)
    {
        if (UWorkspaceItemWidget* Item = Pair.Value)
        {
            Item->SetVisibility(ESlateVisibility::Visible);
        }
    }
}

// ============================================
// Expand/Collapse Functions (from Slate version)
// ============================================

void UFileTreeBaseWidget::CollapseAll()
{
    bAllExpanded = false;
    IsExpanded = false;
    for (auto& Pair : DtmiToWorkspaceItem)
    {
        if (UWorkspaceItemWidget* Item = Pair.Value)
        {
            Item->IsCollapsed = true;
            Item->UpdateRowVisual();
        }
    }
    OnCallExpandCollapse.Broadcast();
}

void UFileTreeBaseWidget::ToggleExpandCollapseAll()
{
    if (bAllExpanded)
    {
        CollapseAll();
    }
    else
    {
        ExpandAll();
        bAllExpanded = true;
    }
}

// ============================================
// Expand State Preservation (from Slate version)
// ============================================

void UFileTreeBaseWidget::SaveExpandStates()
{
    SavedExpandStates.Empty();
    for (const auto& Pair : DtmiToWorkspaceItem)
    {
        if (Pair.Value)
        {
            SavedExpandStates.Add(Pair.Key, !Pair.Value->IsCollapsed);
        }
    }
}

void UFileTreeBaseWidget::RestoreExpandStates()
{
    for (const auto& Pair : SavedExpandStates)
    {
        if (TObjectPtr<UWorkspaceItemWidget>* ItemPtr = DtmiToWorkspaceItem.Find(Pair.Key))
        {
            if (*ItemPtr)
            {
                (*ItemPtr)->IsCollapsed = !Pair.Value;
                (*ItemPtr)->UpdateRowVisual();
            }
        }
    }
}
