// Copyright 2026 Arvikasoft.

#include "UI/Widgets/ExtendsModelListWidget.h"
#include "UI/Widgets/FileTreeBaseWidget.h"
#include "UI/Widgets/WorkspaceItemWidget.h"
#include "Widgets/ListToolsPanelWidget.h"
#include "Widgets/ModelListButtonsWidget.h"
#include "STDBFunctionLibrary.h"
#include "Helpers/DtdlHelperFunctionLibrary.h"
#include "Helpers/HelperTypes.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Blueprint/WidgetTree.h"

UExtendsModelListWidget::UExtendsModelListWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TSharedRef<SWidget> UExtendsModelListWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}

	return Super::RebuildWidget();
}

void UExtendsModelListWidget::BuildWidgetTree()
{
	// Create root SizeBox (SizeBox_0)
	// JSON: MaxDesiredHeight=800.0, bOverride_MaxDesiredHeight=True
	SizeBox_0 = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_0"));
	SizeBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	SizeBox_0->SetMaxDesiredHeight(800.0f);
	WidgetTree->RootWidget = SizeBox_0;

	// Create WB_FileTreeBase (UFileTreeBaseWidget)
	WB_FileTreeBase = CreateWidget<UFileTreeBaseWidget>(this, UFileTreeBaseWidget::StaticClass());
	if (WB_FileTreeBase)
	{
		WB_FileTreeBase->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		// JSON: AlwaysHideItemButtons = true, bShowEditButtons = true (default)
		WB_FileTreeBase->AlwaysHideItemButtons = true;
		WB_FileTreeBase->bShowEditButtons = true;

		SizeBox_0->AddChild(WB_FileTreeBase);

		// Configure slot - JSON: HAlign_Fill, VAlign_Fill, no padding
		if (USizeBoxSlot* SizeBoxSlot = Cast<USizeBoxSlot>(WB_FileTreeBase->Slot))
		{
			SizeBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
			SizeBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
			SizeBoxSlot->SetPadding(FMargin(0.0f));
		}
	}
}

void UExtendsModelListWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	// JSON: Event Pre Construct logic
	// Set SearchOnlyMode on ListToolsPanelFileTree
	// Set visibility of Add buttons to false on ModelListButtonsWidget
	// Note: These widgets are children of WB_FileTreeBase which may not be created yet in PreConstruct
	// The actual initialization will happen in NativeConstruct when the tree is built
}

void UExtendsModelListWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// JSON: Event Pre Construct -> SetSearchOnlyMode(true), SetVisibilityOfAddBaseModelButton(false), SetVisibilityOfAddComponentButton(false)
	// Moved here because widget tree needs to be built first
	if (WB_FileTreeBase)
	{
		if (UListToolsPanelWidget* ListToolsPanel = WB_FileTreeBase->GetListToolsPanelWidget())
		{
			ListToolsPanel->SetSearchOnlyMode(true);
		}

		if (UModelListButtonsWidget* ModelListButtons = WB_FileTreeBase->GetModelListButtonsWidget())
		{
			ModelListButtons->SetVisibilityOfAddBaseModelButton(false);
			ModelListButtons->SetVisibilityOfAddComponentButton(false);
		}
	}

	// Bind to OnVisibilityChanged
	// JSON: Event Construct -> Bind Event to On Visibility Changed -> OnVisibilityChanged_Event
	OnVisibilityChanged.AddDynamic(this, &UExtendsModelListWidget::HandleVisibilityChanged);

	// Bind to WB_FileTreeBase OnSelected delegate
	if (WB_FileTreeBase)
	{
		WB_FileTreeBase->OnSelected.AddDynamic(this, &UExtendsModelListWidget::HandleOnSelected);
	}
}

void UExtendsModelListWidget::NativeDestruct()
{
	// Unbind from OnVisibilityChanged
	OnVisibilityChanged.RemoveDynamic(this, &UExtendsModelListWidget::HandleVisibilityChanged);

	// Unbind from WB_FileTreeBase OnSelected delegate
	if (WB_FileTreeBase)
	{
		WB_FileTreeBase->OnSelected.RemoveDynamic(this, &UExtendsModelListWidget::HandleOnSelected);
	}

	Super::NativeDestruct();
}

void UExtendsModelListWidget::HandleVisibilityChanged(ESlateVisibility InVisibility)
{
	// JSON: Switch on ESlateVisibility
	// When Visible: Set bShowEditButtons = false on WB_FileTreeBase, then refresh from database
	// NOTE: Using RefreshFromDatabase() for Spacetime models
	if (InVisibility == ESlateVisibility::Visible)
	{
		if (WB_FileTreeBase)
		{
			WB_FileTreeBase->bShowEditButtons = false;
			WB_FileTreeBase->RefreshFromDatabase();
		}
	}
}

void UExtendsModelListWidget::HandleOnSelected()
{
	UE_LOG(LogTemp, Warning, TEXT("UExtendsModelListWidget::HandleOnSelected called"));

	// Get the selected workspace item from FileTreeBase
	if (!WB_FileTreeBase)
	{
		UE_LOG(LogTemp, Warning, TEXT("UExtendsModelListWidget::HandleOnSelected - WB_FileTreeBase is null"));
		CloseButtonClicked.Broadcast();
		return;
	}

	if (!WB_FileTreeBase->SelectedWorkspaceItem)
	{
		UE_LOG(LogTemp, Warning, TEXT("UExtendsModelListWidget::HandleOnSelected - SelectedWorkspaceItem is null"));
		CloseButtonClicked.Broadcast();
		return;
	}

	UWorkspaceItemWidget* SelectedItem = WB_FileTreeBase->SelectedWorkspaceItem;
	UE_LOG(LogTemp, Warning, TEXT("UExtendsModelListWidget::HandleOnSelected - SelectedItem Dtmi: %s"), *SelectedItem->Dtmi);

	// Get model data from the selected item
	FString ExtendsDtmi = SelectedItem->Dtmi;
	FString ConnectionName = SelectedItem->ConnectionName;
	FTTcDtdlInterfaceType STDBModelRef = SelectedItem->STDBModelRef;

	// Fetch properties from the selected parent model using DtdlHelperFunctionLibrary
	// All parent's properties (local and inherited) become our inherited properties
	TArray<FTTcDtdlPropertyType> LocalProperties;
	TArray<FTTcDtdlPropertyType> InheritedProperties;

	if (!ExtendsDtmi.IsEmpty() && !ConnectionName.IsEmpty())
	{
		TArray<FPropertyWithSource> ParentAllProperties = UDtdlHelperFunctionLibrary::GetAllPropertiesWithSources(ExtendsDtmi, true, ConnectionName);
		for (const FPropertyWithSource& PropWithSource : ParentAllProperties)
		{
			InheritedProperties.Add(PropWithSource.Property);
		}
	}

	// Broadcast OnModelSelected with all the data
	OnModelSelected.Broadcast(ExtendsDtmi, STDBModelRef, LocalProperties, InheritedProperties);

	// Also broadcast CloseButtonClicked to close the menu
	CloseButtonClicked.Broadcast();
}

void UExtendsModelListWidget::SetEditorMode()
{
	// JSON: Calls WB_FileTreeBase->SetEditorMode()
	// Note: The BP passes no parameter, but SetEditorMode in FileTreeBase takes bool
	// Looking at the JSON, the function entry has no input parameters for a bool,
	// so it likely just calls SetEditorMode() with default behavior
	if (WB_FileTreeBase)
	{
		WB_FileTreeBase->SetEditorMode(true);
	}
}

void UExtendsModelListWidget::SetMaxDimensions(FVector2D Dimensions)
{
	// JSON: Break Vector2D -> SetMaxDesiredHeight(Y), SetMaxDesiredWidth(X)
	if (SizeBox_0)
	{
		SizeBox_0->SetMaxDesiredHeight(Dimensions.Y);
		SizeBox_0->SetMaxDesiredWidth(Dimensions.X);
	}
}

void UExtendsModelListWidget::PopulateList()
{
	// JSON: Populate List custom event
	// Sets bShowEditButtons = false on WB_FileTreeBase, then refreshes from database
	// NOTE: Using RefreshFromDatabase() instead of FullRefresh() because this is for Spacetime models,
	// not FileTree mode. FullRefresh() uses FileTreeSubsystem which doesn't have the database models.
	if (WB_FileTreeBase)
	{
		WB_FileTreeBase->bShowEditButtons = false;
		WB_FileTreeBase->RefreshFromDatabase();
	}
}
