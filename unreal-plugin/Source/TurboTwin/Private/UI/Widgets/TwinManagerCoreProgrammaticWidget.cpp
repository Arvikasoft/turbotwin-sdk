// Copyright 2026 Arvikasoft.

#include "UI/Widgets/TwinManagerCoreProgrammaticWidget.h"
#include "UI/Widgets/DesignTwinEditingProgrammaticWidget.h"
#include "UI/Widgets/EditTwinCoreProgrammaticWidget.h"
#include "UI/Widgets/TwinGroupProgrammaticWidget.h"
#include "UI/Widgets/TwinItemProgrammaticWidget.h"
#include "UI/Widgets/ExtendsModelListWidget.h"
#include "GenericUtilityFunctions.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Widgets/ListToolsPanelWidget.h"
#include "Widgets/TwinListButtonsWidget.h"
#include "Widgets/OrphanedTwinListWidget.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Border.h"
#include "Components/WidgetSwitcher.h"
#include "Components/WidgetSwitcherSlot.h"
#include "Components/WidgetSwitcherSlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/TextBlock.h"
#include "Blueprint/WidgetTree.h"
#include "DigitalTwinManager.h"
#include "Kismet/GameplayStatics.h"
#include "TurboTwinSubsystem.h"
#include "TwinActor.h"
#include "Handlers/LogHandler.h"
#include "STDBConnectionManager.h"
#include "STDBSubscriptionManager.h"
#include "STDBFunctionLibrary.h"
#include "ProjectSettings/TurboTwinProjectSettings.h"
#include "TurboTwinToolsFrameworkSubsystem.h"
#include "ToolsFrameworkSubsystem.h"
#include "TwinSearchInterface.h"
#include "GeoReferencingSystem.h"
#include "BaseGizmos/CombinedTransformGizmo.h"
#include "BaseGizmos/TransformProxy.h"
#include "BaseGizmos/TransformGizmoUtil.h"
#include "InteractiveGizmoManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Camera/TurboTwinCameraController.h"
#include "Highlight/TwinHighlightSubsystem.h"
#include "Engine/Engine.h"
#include "TimerManager.h"

UTwinManagerCoreProgrammaticWidget::UTwinManagerCoreProgrammaticWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TSharedRef<SWidget> UTwinManagerCoreProgrammaticWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}
	return Super::RebuildWidget();
}

void UTwinManagerCoreProgrammaticWidget::BuildWidgetTree()
{
	// JSON Widget Tree Structure:
	// ListContainer (VerticalBox) - root
	//   └── WBP_DialogBody (DialogBodyWidget)
	//         └── VerticalBox_0
	//               └── HorizontalBox_2
	//                     ├── ListToolsPanelTwinList
	//                     └── TwinListButtonsWidget
	//               └── WidgetSwitcher
	//                     ├── TwinGroupList (ScrollBox) [index 0]
	//                     │     └── WBP_TwinGroup (multiple)
	//                     └── OrphanedTwinListWidget [index 1]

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

	if (UVerticalBoxSlot* OuterBorderSlot = Cast<UVerticalBoxSlot>(OuterBorder->Slot))
	{
		OuterBorderSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		OuterBorderSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		OuterBorderSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		OuterBorderSlot->SetPadding(FMargin(0.0f));
	}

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

	VerticalBox_0 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_0"));
	VerticalBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	InnerBorder->AddChild(VerticalBox_0);

	// Create HorizontalBox_2 for tools panel and buttons
	HorizontalBox_2 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_2"));
	HorizontalBox_2->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	VerticalBox_0->AddChild(HorizontalBox_2);
	if (UVerticalBoxSlot* HBoxSlot = Cast<UVerticalBoxSlot>(HorizontalBox_2->Slot))
	{
		HBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		HBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		HBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		HBoxSlot->SetPadding(FMargin(0.f, 2.f));
	}

	// Create ListToolsPanelTwinList
	// Note: UWidget-based, uses WidgetTree->ConstructWidget (CreateWidget is only for UUserWidget)
	ListToolsPanelTwinList = WidgetTree->ConstructWidget<UListToolsPanelWidget>(UListToolsPanelWidget::StaticClass(), TEXT("ListToolsPanelTwinList"));
	ListToolsPanelTwinList->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	HorizontalBox_2->AddChild(ListToolsPanelTwinList);
	if (UHorizontalBoxSlot* ToolsPanelSlot = Cast<UHorizontalBoxSlot>(ListToolsPanelTwinList->Slot))
	{
		ToolsPanelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ToolsPanelSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ToolsPanelSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		ToolsPanelSlot->SetPadding(FMargin(0.0f));
	}

	// Create TwinListButtonsWidget
	// Note: UWidget-based, uses WidgetTree->ConstructWidget (CreateWidget is only for UUserWidget)
	TwinListButtonsWidget = WidgetTree->ConstructWidget<UTwinListButtonsWidget>(UTwinListButtonsWidget::StaticClass(), TEXT("TwinListButtonsWidget"));
	TwinListButtonsWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	HorizontalBox_2->AddChild(TwinListButtonsWidget);
	if (UHorizontalBoxSlot* ButtonsSlot = Cast<UHorizontalBoxSlot>(TwinListButtonsWidget->Slot))
	{
		ButtonsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		ButtonsSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Right);
		ButtonsSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		ButtonsSlot->SetPadding(FMargin(0.f));
	}

	// Create WidgetSwitcher
	WidgetSwitcher = WidgetTree->ConstructWidget<UWidgetSwitcher>(UWidgetSwitcher::StaticClass(), TEXT("WidgetSwitcher"));
	WidgetSwitcher->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	VerticalBox_0->AddChild(WidgetSwitcher);
	if (UVerticalBoxSlot* SwitcherSlot = Cast<UVerticalBoxSlot>(WidgetSwitcher->Slot))
	{
		SwitcherSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		SwitcherSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		SwitcherSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		SwitcherSlot->SetPadding(FMargin(0.0f));
	}

	// Create TwinGroupList (ScrollBox) - index 0 in switcher
	TwinGroupList = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("TwinGroupList"));
	TwinGroupList->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	TwinGroupList->SetWidgetBarStyle(FCoreStyle::Get().GetWidgetStyle<FScrollBarStyle>("Scrollbar"));
	WidgetSwitcher->AddChild(TwinGroupList);

	// Create empty state placeholder (shown when no twin groups exist)
	EmptyStatePlaceholder = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("EmptyStatePlaceholder"));
	EmptyStatePlaceholder->SetText(FText::FromString(TEXT("No twins available")));
	EmptyStatePlaceholder->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", 10));
	EmptyStatePlaceholder->SetColorAndOpacity(FSlateColor(FLinearColor(0.5f, 0.5f, 0.5f, 1.0f)));
	EmptyStatePlaceholder->SetJustification(ETextJustify::Center);
	TwinGroupList->AddChild(EmptyStatePlaceholder);
	if (UScrollBoxSlot* PlaceholderSlot = Cast<UScrollBoxSlot>(EmptyStatePlaceholder->Slot))
	{
		PlaceholderSlot->SetPadding(FMargin(20.0f, 40.0f, 20.0f, 20.0f));
		PlaceholderSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
	}

	// Create OrphanedTwinListWidget - index 1 in switcher
	// Note: UWidget-based, uses WidgetTree->ConstructWidget (CreateWidget is only for UUserWidget)
	OrphanedTwinListWidget = WidgetTree->ConstructWidget<UOrphanedTwinListWidget>(UOrphanedTwinListWidget::StaticClass(), TEXT("OrphanedTwinListWidget"));
	OrphanedTwinListWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetSwitcher->AddChild(OrphanedTwinListWidget);

	// Set active widget to TwinGroupList (index 0)
	WidgetSwitcher->SetActiveWidgetIndex(0);

	// Store reference for base class
	TwinGroupListRef = TwinGroupList;
}

void UTwinManagerCoreProgrammaticWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// JSON: Event Construct sets Is Visible = true at start
	bIsVisible = true;

	// Bind toolbar button delegates - unbind first to avoid duplicate binding on widget rebuild
	if (ListToolsPanelTwinList)
	{
		ListToolsPanelTwinList->OnAddButtonClicked.RemoveDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleToolbarAddButtonClicked);
		ListToolsPanelTwinList->OnAddButtonClicked.AddDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleToolbarAddButtonClicked);
		
		ListToolsPanelTwinList->OnSearchTextChanged.RemoveDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleSearchTextChanged);
		ListToolsPanelTwinList->OnSearchTextChanged.AddDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleSearchTextChanged);
		
		UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] NativeConstruct - Bound OnAddButtonClicked and OnSearchTextChanged from toolbar"));
	}

	// Subscribe to scene selection changes from TwinInteractionTool
	// Try to get a valid world context
	UWorld* World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.World() && (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE))
			{
				World = Context.World();
				break;
			}
		}
	}

	if (World)
	{
		UTurboTwinToolsFrameworkSubsystem* TwinToolsSubsystem = Cast<UTurboTwinToolsFrameworkSubsystem>(
			UToolsFrameworkSubsystem::GetForWorld(World));
		if (TwinToolsSubsystem)
		{
			// Remove any existing binding to avoid duplicate subscriptions on widget rebuild
			if (SceneSelectionChangedHandle.IsValid())
			{
				TwinToolsSubsystem->OnSelectionModified.Remove(SceneSelectionChangedHandle);
				SceneSelectionChangedHandle.Reset();
			}
			SceneSelectionChangedHandle = TwinToolsSubsystem->OnSelectionModified.AddUObject(
				this, &UTwinManagerCoreProgrammaticWidget::HandleSceneSelectionChanged);
			UE_LOG(LogTemp, Log, TEXT("[TwinManagerCore] Subscribed to OnSelectionModified delegate"));
		}
	}

	// Note: The BP also binds various delegates from TwinGroup child widgets
	// These bindings happen dynamically in FillTwinGroups when widgets are created

	// Auto-load twins on construction (like Slate version does in Construct)
	// NOTE: FillTwinGroups captures InitialTwinIds which is used by HandleTwinAdded
	// to filter out false "new" events from Spacetime subscription (Spacetime fires OnInsert for all existing rows)
	UpdateManager();

	// Enable twin change tracking - HandleTwinAdded will filter out initial twins
	EnableTwinChangeTracking();
}

void UTwinManagerCoreProgrammaticWidget::NativeDestruct()
{
	// Disable twin change tracking
	DisableTwinChangeTracking();

	// Clean up toolbar button bindings
	if (ListToolsPanelTwinList)
	{
		ListToolsPanelTwinList->OnAddButtonClicked.RemoveDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleToolbarAddButtonClicked);
	}

	// Unsubscribe from scene selection changes
	if (SceneSelectionChangedHandle.IsValid())
	{
		UWorld* World = nullptr;
		if (GEngine)
		{
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				if (Context.World() && (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE))
				{
					World = Context.World();
					break;
				}
			}
		}

		if (World)
		{
			UTurboTwinToolsFrameworkSubsystem* TwinToolsSubsystem = Cast<UTurboTwinToolsFrameworkSubsystem>(
				UToolsFrameworkSubsystem::GetForWorld(World));
			if (TwinToolsSubsystem)
			{
				TwinToolsSubsystem->OnSelectionModified.Remove(SceneSelectionChangedHandle);
			}
		}
		SceneSelectionChangedHandle.Reset();
	}

	Super::NativeDestruct();
}

void UTwinManagerCoreProgrammaticWidget::FillTwinGroupsForTesting(const TArray<FTwinGroup>& InTwinGroups)
{
	FillTwinGroups(InTwinGroups);
}

void UTwinManagerCoreProgrammaticWidget::FillTwinGroups(const TArray<FTwinGroup>& InTwinGroups)
{
	UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] FillTwinGroups called with %d groups"), InTwinGroups.Num());

	// Capture initial twin IDs to filter out false "new" events from Spacetime subscription
	// Spacetime fires OnInsert for ALL existing rows when first subscribing to a table
	InitialTwinIds.Empty();
	for (const FTwinGroup& Group : InTwinGroups)
	{
		for (const FTTcDigitalTwinType& Twin : Group.Twins)
		{
			InitialTwinIds.Add(Twin.TwinId);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[TwinManagerCore] Captured %d initial twin IDs for change tracking filter"), InitialTwinIds.Num());

	// Create TwinGroup widgets for each group
	if (!TwinGroupList)
	{
		UE_LOG(LogTemp, Error, TEXT("[TwinManagerCore] TwinGroupList is NULL!"));
		return;
	}

	// Clear existing group widgets
	TwinGroupList->ClearChildren();
	TwinGroupWidgets.Empty();

	// Show placeholder if no groups, otherwise add groups
	if (InTwinGroups.Num() == 0)
	{
		// Re-add the placeholder
		if (EmptyStatePlaceholder)
		{
			TwinGroupList->AddChild(EmptyStatePlaceholder);
			if (UScrollBoxSlot* PlaceholderSlot = Cast<UScrollBoxSlot>(EmptyStatePlaceholder->Slot))
			{
				PlaceholderSlot->SetPadding(FMargin(20.0f, 40.0f, 20.0f, 20.0f));
				PlaceholderSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
			}
		}
	}
	else
	{
		// Create a TwinGroup widget for each group
		for (const FTwinGroup& Group : InTwinGroups)
		{
			UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] Creating TwinGroup for Dtmi: %s"), *Group.Dtmi);

			UTwinGroupProgrammaticWidget* GroupWidget = CreateWidget<UTwinGroupProgrammaticWidget>(this, UTwinGroupProgrammaticWidget::StaticClass());
			if (GroupWidget)
			{
				// Set up the group widget with data using Spacetime types
				GroupWidget->SetParams(Group);

				// Bind delegates from child TwinGroup widget
				GroupWidget->OnCreateNewTwin.AddDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleGroupOnCreateNewTwin);
				GroupWidget->OnRequestEditTwinInPlace.AddDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleRequestEditTwinInPlace);
				GroupWidget->OnTwinItemClicked.AddDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleTwinItemClicked);
				GroupWidget->OnGroupExpanded.AddDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleGroupExpanded);
				UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] Bound OnCreateNewTwin, OnRequestEditTwinInPlace, OnTwinItemClicked, and OnGroupExpanded delegates for Dtmi: %s"), *Group.Dtmi);

				TwinGroupList->AddChild(GroupWidget);

				// Configure scroll box slot for proper horizontal fill (left-align content, fill width)
				if (UScrollBoxSlot* GroupSlot = Cast<UScrollBoxSlot>(GroupWidget->Slot))
				{
					GroupSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
				}

				TwinGroupWidgets.Add(GroupWidget);

				// Set change count on the group (for collapsed display)
				int32 GroupChangeCount = CalculateTwinChangeCount(Group.Dtmi);
				GroupWidget->SetChangeCount(GroupChangeCount);

				// Set change status on each twin item in the group
				for (const FTTcDigitalTwinType& Twin : Group.Twins)
				{
					// Find the TwinItem widget for this twin and set its change status
					// The items are created in SetParams, so we need to iterate through the group's children
					// TwinList is private in TwinGroup, but we can access items through GetAllChildren
					UVerticalBox* TwinList = nullptr;
					TArray<UWidget*> AllChildren;
					GroupWidget->WidgetTree->GetAllWidgets(AllChildren);
					for (UWidget* Child : AllChildren)
					{
						if (Child->GetName() == TEXT("TwinList"))
						{
							TwinList = Cast<UVerticalBox>(Child);
							break;
						}
					}

					if (TwinList)
					{
						for (int32 i = 0; i < TwinList->GetChildrenCount(); i++)
						{
							UTwinItemProgrammaticWidget* TwinItem = Cast<UTwinItemProgrammaticWidget>(TwinList->GetChildAt(i));
							if (TwinItem && TwinItem->TwinId == Twin.TwinId)
							{
								// Determine change status
								if (AddedTwinIds.Contains(Twin.TwinId))
								{
									TwinItem->SetChangeStatus(EFileTreeChange::Added);
								}
								else if (ModifiedTwinIds.Contains(Twin.TwinId))
								{
									TwinItem->SetChangeStatus(EFileTreeChange::Modified);
								}
								break;
							}
						}
					}
				}
			}
		}
	}
}

void UTwinManagerCoreProgrammaticWidget::ToggleListVisibility(bool InIsVisible)
{
	// JSON: Toggle List Visibility function
	bIsVisible = InIsVisible;
	TwinManagerVisibilityToggledSignal.Broadcast();
}

void UTwinManagerCoreProgrammaticWidget::SetEditorMode()
{
	// JSON: Set Editor Mode - sets bIsEditorMode = true
	// Note: Rounded corners are now handled by the border brush in Slate
	bIsEditorMode = true;
}


void UTwinManagerCoreProgrammaticWidget::MarkLocalTwinChanges()
{
	/* TODO: FileTree removed - this function needs to be reimplemented using Spacetime
	// JSON: Mark Local Twin Changes - calls FileTreeBPLib::MarkTwinChanges
	AActor* DTManagerActor = UGameplayStatics::GetActorOfClass(GetWorld(), ADigitalTwinManager::StaticClass());
	ADigitalTwinManager* DTManager = Cast<ADigitalTwinManager>(DTManagerActor);

	if (DTManager)
	{
		UFileTreeSubsystem* FileTreeSubsystem = GEngine->GetEngineSubsystem<UFileTreeSubsystem>();
		if (FileTreeSubsystem)
		{
			UFileTreeHelperTwin* LocalHelper = FileTreeSubsystem->GetFileTreeTwin(EDataSource::STDB);
			UFileTreeHelperTwin* BackendHelper = FileTreeSubsystem->GetFileTreeTwin(EDataSource::STDB);

			if (LocalHelper && BackendHelper)
			{
				TArray<FDTDLTwin> LocalTwins = LocalHelper->GetDTDLTwins();
				TArray<FDTDLTwin> BackendTwins = BackendHelper->GetDTDLTwins();
				TArray<ATwinActor*> TwinActors = DTManager->TwinActors;

				// Mark changes based on data source
				if (DataSource == EDataSource::STDB)
				{
					UFileTreeBPLib::MarkTwinChanges(BackendTwins, TwinActors);
				}
				else
				{
					UFileTreeBPLib::MarkTwinChanges(LocalTwins, TwinActors);
				}
			}
		}
	}
	*/
}

void UTwinManagerCoreProgrammaticWidget::Refresh()
{
	// JSON: Refresh - calls MarkLocalTwinChanges and UpdateManager
	MarkLocalTwinChanges();
	UpdateManager();
}

void UTwinManagerCoreProgrammaticWidget::SelectTwinByTwinId(const FString& TwinId)
{
	// JSON: SelectTwinByTwinId - finds and selects the twin in the group list
	SelectedTwinId = TwinId;

	for (UTwinGroupProgrammaticWidget* GroupWidget : TwinGroupWidgets)
	{
		if (GroupWidget && GroupWidget->SelectTwinByTwinId(TwinId))
		{
			break;
		}
	}

	// Also focus camera on the selected twin actor
	SelectAndFocusTwinActor(TwinId);
}

void UTwinManagerCoreProgrammaticWidget::AddNewGroup(const FString& GroupName)
{
	// AddNewGroup - adds a new group to the list
	UTwinGroupProgrammaticWidget* NewGroup = CreateWidget<UTwinGroupProgrammaticWidget>(this, UTwinGroupProgrammaticWidget::StaticClass());
	if (NewGroup && TwinGroupList)
	{
		// Create a TwinGroup with just the Dtmi set
		FTwinGroup NewGroupData(GroupName);
		NewGroup->SetParams(NewGroupData);
		TwinGroupList->AddChild(NewGroup);
		TwinGroupWidgets.Add(NewGroup);
	}
}

void UTwinManagerCoreProgrammaticWidget::CollapseGroups()
{
	// JSON: CollapseGroups - collapses all groups
	for (UTwinGroupProgrammaticWidget* GroupWidget : TwinGroupWidgets)
	{
		if (GroupWidget)
		{
			GroupWidget->CollapseGroup();
		}
	}
}

void UTwinManagerCoreProgrammaticWidget::CreateNewTempTwin(const FString& ModelId)
{
	// JSON: CreateNewTempTwin
	TempTwinId = FGuid::NewGuid().ToString();
	CreateNewTwinDispatcher.Broadcast();
}

void UTwinManagerCoreProgrammaticWidget::CreateNewTwin(const FString& ModelId)
{
	UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] CreateNewTwin - ModelId: %s, Dispatcher bound: %s"), *ModelId, CreateNewTwinDispatcher.IsBound() ? TEXT("YES") : TEXT("NO"));
	// JSON: CreateNewTwin
	CreateNewTwinDispatcher.Broadcast();
}

void UTwinManagerCoreProgrammaticWidget::RemoveTwinByTwinId(const FString& TwinId)
{
	// JSON: RemoveTwinByTwinId - removes a twin from the list
	// Note: This would need to iterate through groups and remove the twin
	// For now, triggering a refresh will rebuild the list without the removed twin
	Refresh();
}

void UTwinManagerCoreProgrammaticWidget::HandleGroupOnCreateNewTwin(const FString& ModelId)
{
	UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] HandleGroupOnCreateNewTwin - ModelId: %s"), *ModelId);
	// Create edit dialog directly with the group's model (no popup needed)
	CreateNewTwinWithModel(ModelId);
}

void UTwinManagerCoreProgrammaticWidget::HandleToolbarAddButtonClicked()
{
	UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] HandleToolbarAddButtonClicked - Showing model list popup for new twin"));

	// Get mouse position for spawning the popup
	FVector2D MousePosition = UWidgetLayoutLibrary::GetMousePositionOnPlatform();

	// Create the model list widget
	ModelListWidgetRef = CreateWidget<UExtendsModelListWidget>(this, UExtendsModelListWidget::StaticClass());
	if (!ModelListWidgetRef)
	{
		UE_LOG(LogTemp, Error, TEXT("[TwinManagerCore] Failed to create model list widget"));
		return;
	}

	// Force widget tree construction
	ModelListWidgetRef->TakeWidget();

	// Bind OnModelSelected delegate - called when user selects a model
	ModelListWidgetRef->OnModelSelected.AddDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleModelSelectedForNewTwin);

	// Bind CloseButtonClicked - called when close/cancel
	ModelListWidgetRef->CloseButtonClicked.AddDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleModelListCloseClicked);

	// Populate the list with models from Spacetime
	ModelListWidgetRef->PopulateList();

	// Spawn as context menu popup
	UGenericUtilityFunctions::SpawnWidgetContextMenu(ModelListWidgetRef, this, MousePosition);

	UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] Model list popup spawned at %s"), *MousePosition.ToString());
}

void UTwinManagerCoreProgrammaticWidget::HandleModelSelectedForNewTwin(const FString& ExtendsDtmi, const FTTcDtdlInterfaceType& STDBModelRef,
	const TArray<FTTcDtdlPropertyType>& LocalProperties, const TArray<FTTcDtdlPropertyType>& InheritedProperties)
{
	UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] HandleModelSelectedForNewTwin - Model selected: %s"), *ExtendsDtmi);

	// Close the context menu
	UGenericUtilityFunctions::CloseWidgetContextMenu();

	// Cleanup reference
	ModelListWidgetRef = nullptr;

	// Create edit dialog with the selected model
	CreateNewTwinWithModel(ExtendsDtmi);
}

void UTwinManagerCoreProgrammaticWidget::CreateNewTwinWithModel(const FString& ModelId, ATwinActor* ExistingTempActor)
{
	UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] CreateNewTwinWithModel - Creating edit dialog for ModelId: %s"), *ModelId);

	if (!VerticalBox_0)
	{
		UE_LOG(LogTemp, Error, TEXT("[TwinManagerCore] CreateNewTwinWithModel - VerticalBox_0 is NULL"));
		return;
	}

	// A drop while a twin dialog is open (new or existing twin) closes it as Cancel would
	if (NewTwinEditDialog)
	{
		HandleNewTwinDialogClosed();
	}

	// Generate a new twin ID
	FString NewTwinId = FGuid::NewGuid().ToString();

	// Adopt the dropped actor, or spawn a temporary twin actor in front of camera (not in Spacetime yet)
	ATwinActor* TempActor = ExistingTempActor ? ExistingTempActor : SpawnTemporaryTwinActor(ModelId);
	if (TempActor)
	{
		// Set the TwinId on the actor (same setup as SpawnTwinsFromSTDB)
		TempActor->SetTwinId(NewTwinId);
		TempActor->Tags.Add(*NewTwinId);
#if WITH_EDITOR
		TempActor->SetActorLabel(*NewTwinId);
#endif
		SpawnedTempTwinActor = TempActor;

		// Create transform gizmo for positioning the actor
		CreateGizmoForTempActor();
	}

	// Create the edit twin dialog
	NewTwinEditDialog = CreateWidget<UEditTwinCoreProgrammaticWidget>(this, UEditTwinCoreProgrammaticWidget::StaticClass());
	if (!NewTwinEditDialog)
	{
		UE_LOG(LogTemp, Error, TEXT("[TwinManagerCore] CreateNewTwinWithModel - Failed to create edit dialog"));
		DestroyTemporaryTwinActor();
		return;
	}

	// No TwinItemWidgetRef since this is a new twin
	NewTwinEditDialog->TwinItemWidgetRef = nullptr;

	// Bind cancel/close/save handlers so back button and save button work
	NewTwinEditDialog->OnCancelDispatcher.AddDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleNewTwinDialogClosed);
	NewTwinEditDialog->OnCloseClicked.AddDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleNewTwinDialogClosed);
	NewTwinEditDialog->OnSaveTwinCompletedDispatcher.AddDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleNewTwinSaveCompleted);

	// Hide the twin list content (HorizontalBox_2 contains toolbar, WidgetSwitcher contains list)
	if (HorizontalBox_2)
	{
		HorizontalBox_2->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (WidgetSwitcher)
	{
		WidgetSwitcher->SetVisibility(ESlateVisibility::Collapsed);
	}

	// Add the edit dialog to the main container
	VerticalBox_0->AddChild(NewTwinEditDialog);
	if (UVerticalBoxSlot* DialogSlot = Cast<UVerticalBoxSlot>(NewTwinEditDialog->Slot))
	{
		DialogSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		DialogSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		DialogSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Initialize the widget with model data
	// InitForNewTwin populates properties from model definition + sets default coordinates from camera
	NewTwinEditDialog->InitForNewTwin(NewTwinId, ModelId);

	// Start tracking the spawned actor for real-time coordinate updates
	if (TempActor)
	{
		SetTrackedTwinActor(TempActor);
	}

	UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] New twin edit dialog added with temp actor. TwinId: %s, ModelId: %s"),
		*NewTwinId, *ModelId);
}

bool UTwinManagerCoreProgrammaticWidget::GetSpawnCoordinatesFromCamera(double& OutLongitude, double& OutLatitude, double& OutElevation)
{
	// Get the world to access player controller and geo-referencing
	UWorld* World = GEngine ? GEngine->GetCurrentPlayWorld() : nullptr;
	if (!World)
	{
		// Try editor world if no play world
		if (GEngine && GEngine->GetWorldContexts().Num() > 0)
		{
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				if (Context.World())
				{
					World = Context.World();
					break;
				}
			}
		}
	}

	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] GetSpawnCoordinatesFromCamera - No world available"));
		return false;
	}

	// Get player controller to access camera position
	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] GetSpawnCoordinatesFromCamera - No player controller"));
		return false;
	}

	// Get camera position
	FVector CameraLocation;
	FRotator CameraRotation;
	PC->GetPlayerViewPoint(CameraLocation, CameraRotation);

	// Spawn position: 600 units in front of camera
	const float SpawnDistance = 600.0f;
	FVector CameraForward = CameraRotation.Vector();
	FVector WorldLocation = CameraLocation + (CameraForward * SpawnDistance);

	// Convert to geographic coordinates if geo-referencing is available
	AGeoReferencingSystem* GeoRefSystem = AGeoReferencingSystem::GetGeoReferencingSystem(World);
	if (GeoRefSystem)
	{
		FGeographicCoordinates GeoCoords;
		GeoRefSystem->EngineToGeographic(WorldLocation, GeoCoords);
		OutLongitude = GeoCoords.Longitude;
		OutLatitude = GeoCoords.Latitude;
		OutElevation = GeoCoords.Altitude;

		UE_LOG(LogTemp, Log, TEXT("[TwinManagerCore] Spawn coordinates from camera: Lon=%f, Lat=%f, Elev=%f"),
			OutLongitude, OutLatitude, OutElevation);
		return true;
	}
	else
	{
		// Fallback to world coordinates if geo-referencing not available
		OutLongitude = WorldLocation.X;
		OutLatitude = WorldLocation.Y;
		OutElevation = WorldLocation.Z;

		UE_LOG(LogTemp, Log, TEXT("[TwinManagerCore] Spawn coordinates (world): X=%f, Y=%f, Z=%f"),
			OutLongitude, OutLatitude, OutElevation);
		return true;
	}
}

ATwinActor* UTwinManagerCoreProgrammaticWidget::SpawnTemporaryTwinActor(const FString& ModelId)
{
	// Get the world
	UWorld* World = GEngine ? GEngine->GetCurrentPlayWorld() : nullptr;
	if (!World)
	{
		if (GEngine && GEngine->GetWorldContexts().Num() > 0)
		{
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				if (Context.World())
				{
					World = Context.World();
					break;
				}
			}
		}
	}

	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] SpawnTemporaryTwinActor - No world available"));
		return nullptr;
	}

	// Get player controller for camera position
	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] SpawnTemporaryTwinActor - No player controller"));
		return nullptr;
	}

	// Get camera position and calculate spawn location (600 units in front)
	FVector CameraLocation;
	FRotator CameraRotation;
	PC->GetPlayerViewPoint(CameraLocation, CameraRotation);

	const float SpawnDistance = 600.0f;
	FVector CameraForward = CameraRotation.Vector();
	FVector SpawnLocation = CameraLocation + (CameraForward * SpawnDistance);

	// Resolve TwinActor class via priority chain, fall back to base class for temp actors
	TSubclassOf<ATwinActor> TwinActorClass = UTurboTwinSubsystem::ResolveTwinActorClass(
		TEXT(""), ModelId, ETTcLocationModeType::Static);
	if (!TwinActorClass)
	{
		TwinActorClass = ATwinActor::StaticClass();
	}

	// Get effective connection name for the actor
	FString EffectiveConnectionName;
	USTDBConnectionManager* ConnManager = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
	if (ConnManager)
	{
		TArray<FString> ActiveConnections = ConnManager->GetActiveConnectionIds();
		if (ActiveConnections.Num() > 0)
		{
			EffectiveConnectionName = ActiveConnections[0];
		}
	}
	if (EffectiveConnectionName.IsEmpty())
	{
		const UTurboTwinProjectSettings* Settings = UTurboTwinProjectSettings::Get();
		if (Settings)
		{
			EffectiveConnectionName = Settings->DefaultProjectName;
		}
		if (EffectiveConnectionName.IsEmpty())
		{
			EffectiveConnectionName = TEXT("mainconnection");
		}
	}

	// Spawn the temporary twin actor
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	ATwinActor* TempTwin = World->SpawnActor<ATwinActor>(TwinActorClass, SpawnLocation, FRotator::ZeroRotator, SpawnParams);
	if (TempTwin)
	{
		// Mark as temporary (not saved to Spacetime yet)
		TempTwin->bIsTemporary = true;

		// Set connection name (needed for Spacetime operations)
		TempTwin->SetConnectionName(EffectiveConnectionName);

		UE_LOG(LogTemp, Log, TEXT("[TwinManagerCore] SpawnTemporaryTwinActor - Spawned temp actor at %s for model %s"),
			*SpawnLocation.ToString(), *ModelId);
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("[TwinManagerCore] SpawnTemporaryTwinActor - Failed to spawn actor"));
	}

	return TempTwin;
}

void UTwinManagerCoreProgrammaticWidget::DestroyTemporaryTwinActor()
{
	// Destroy the gizmo first
	DestroyGizmo();

	if (SpawnedTempTwinActor.IsValid())
	{
		UE_LOG(LogTemp, Log, TEXT("[TwinManagerCore] DestroyTemporaryTwinActor - Destroying temp actor"));
		SpawnedTempTwinActor->Destroy();
	}
	SpawnedTempTwinActor.Reset();
}

void UTwinManagerCoreProgrammaticWidget::CreateGizmoForTempActor()
{
	if (!SpawnedTempTwinActor.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] CreateGizmoForTempActor - No temp actor to attach gizmo to"));
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] CreateGizmoForTempActor - No world available"));
		return;
	}

	UToolsFrameworkSubsystem* ToolsFramework = UToolsFrameworkSubsystem::GetForWorld(World);
	if (!ToolsFramework || !ToolsFramework->ToolsContext || !ToolsFramework->ToolsContext->GizmoManager)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] CreateGizmoForTempActor - ToolsFramework or GizmoManager not available"));
		return;
	}

	UInteractiveGizmoManager* GizmoManager = ToolsFramework->ToolsContext->GizmoManager;

	// Create transform proxy and add the actor's root component
	TransformProxy = NewObject<UTransformProxy>(this);
	if (USceneComponent* RootComp = SpawnedTempTwinActor->GetRootComponent())
	{
		TransformProxy->AddComponent(RootComp);
	}

	// Bind to transform changed event to track movement
	TransformProxy->OnTransformChanged.AddUObject(this, &UTwinManagerCoreProgrammaticWidget::OnGizmoTransformChanged);

	// Create gizmo with translation only
	ETransformGizmoSubElements GizmoElements = ETransformGizmoSubElements::TranslateAllAxes | ETransformGizmoSubElements::TranslateAllPlanes;
	TransformGizmo = UE::TransformGizmoUtil::CreateCustomTransformGizmo(GizmoManager, GizmoElements, this);

	if (TransformGizmo)
	{
		TransformGizmo->SetActiveTarget(TransformProxy);
		TransformGizmo->SetVisibility(true);
		UE_LOG(LogTemp, Log, TEXT("[TwinManagerCore] CreateGizmoForTempActor - Gizmo created successfully"));
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] CreateGizmoForTempActor - Failed to create gizmo"));
	}
}

void UTwinManagerCoreProgrammaticWidget::DestroyGizmo()
{
	if (TransformGizmo)
	{
		TransformGizmo->ClearActiveTarget();

		if (TransformProxy)
		{
			TransformProxy->OnTransformChanged.RemoveAll(this);
		}

		UWorld* World = GetWorld();
		if (World)
		{
			UToolsFrameworkSubsystem* ToolsFramework = UToolsFrameworkSubsystem::GetForWorld(World);
			if (ToolsFramework && ToolsFramework->ToolsContext && ToolsFramework->ToolsContext->GizmoManager)
			{
				ToolsFramework->ToolsContext->GizmoManager->DestroyGizmo(TransformGizmo);
			}
		}
		TransformGizmo = nullptr;
		UE_LOG(LogTemp, Log, TEXT("[TwinManagerCore] DestroyGizmo - Gizmo destroyed"));
	}
	TransformProxy = nullptr;
}

void UTwinManagerCoreProgrammaticWidget::OnGizmoTransformChanged(UTransformProxy* Proxy, FTransform NewTransform)
{
	if (!NewTwinEditDialog)
	{
		return;
	}

	FVector NewLocation = NewTransform.GetLocation();

	// Update edit widget coordinates
	UWorld* World = GetWorld();
	AGeoReferencingSystem* GeoRefSystem = World ? AGeoReferencingSystem::GetGeoReferencingSystem(World) : nullptr;

	if (GeoRefSystem)
	{
		FGeographicCoordinates GeoCoords;
		GeoRefSystem->EngineToGeographic(NewLocation, GeoCoords);
		NewTwinEditDialog->SetLongitude(GeoCoords.Longitude);
		NewTwinEditDialog->SetLatitude(GeoCoords.Latitude);
		NewTwinEditDialog->SetElevation(GeoCoords.Altitude);
	}
	else
	{
		NewTwinEditDialog->SetLongitude(NewLocation.X);
		NewTwinEditDialog->SetLatitude(NewLocation.Y);
		NewTwinEditDialog->SetElevation(NewLocation.Z);
	}
}

void UTwinManagerCoreProgrammaticWidget::HandleModelListCloseClicked()
{
	UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] HandleModelListCloseClicked - Model list closed without selection"));

	// Close the context menu
	UGenericUtilityFunctions::CloseWidgetContextMenu();

	// Cleanup reference
	ModelListWidgetRef = nullptr;
}

void UTwinManagerCoreProgrammaticWidget::HandleNewTwinDialogClosed()
{
	UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] HandleNewTwinDialogClosed - Closing edit dialog (cancel/back)"));

	// Stop tracking the twin actor
	ClearTrackedTwinActor();

	// Destroy the temporary twin actor since user cancelled (not saving)
	DestroyTemporaryTwinActor();

	// Remove the edit dialog
	if (NewTwinEditDialog)
	{
		NewTwinEditDialog->RemoveFromParent();
		NewTwinEditDialog = nullptr;
	}

	// Show the twin list content again
	if (HorizontalBox_2)
	{
		HorizontalBox_2->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	if (WidgetSwitcher)
	{
		WidgetSwitcher->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
}

void UTwinManagerCoreProgrammaticWidget::HandleNewTwinSaveCompleted()
{
	UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] HandleNewTwinSaveCompleted - Save completed, closing and refreshing"));

	// Stop tracking the twin actor
	ClearTrackedTwinActor();

	// Destroy the temporary actor - the Spacetime OnTwinInsert callback will spawn the real one
	DestroyTemporaryTwinActor();

	// Remove the edit dialog
	if (NewTwinEditDialog)
	{
		NewTwinEditDialog->RemoveFromParent();
		NewTwinEditDialog = nullptr;
	}

	// Show the twin list content again
	if (HorizontalBox_2)
	{
		HorizontalBox_2->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	if (WidgetSwitcher)
	{
		WidgetSwitcher->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}

	// Refresh the twin list to show the new twin
	Refresh();
}

void UTwinManagerCoreProgrammaticWidget::HandleSearchTextChanged(const FText& SearchText)
{
	const bool bIsSearchActive = !SearchText.IsEmpty();

	UE_LOG(LogTemp, Log, TEXT("[TwinManagerCore] HandleSearchTextChanged - SearchText: '%s', IsActive: %d, GroupCount: %d"),
		*SearchText.ToString(), bIsSearchActive, TwinGroupWidgets.Num());

	// Propagate search to all TwinGroup widgets
	// UTwinGroupProgrammaticWidget implements ITwinSearchInterface, so call the method directly
	for (UTwinGroupProgrammaticWidget* GroupWidget : TwinGroupWidgets)
	{
		if (GroupWidget && IsValid(GroupWidget))
		{
			// Call the implementation directly since we know the type
			GroupWidget->SearchRequested_Implementation(bIsSearchActive, SearchText);
		}
	}
}

void UTwinManagerCoreProgrammaticWidget::HandleRequestEditTwinInPlace(const FString& TwinId, const FString& Dtmi)
{
	UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] HandleRequestEditTwinInPlace - TwinId: %s, Dtmi: %s"), *TwinId, *Dtmi);
	ShowEditDialogForTwinById(TwinId);
}

void UTwinManagerCoreProgrammaticWidget::HandleTwinItemClicked(const FString& TwinId)
{
	UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] HandleTwinItemClicked - TwinId: %s"), *TwinId);

	// Deselect all items then select clicked one
	for (UTwinGroupProgrammaticWidget* GroupWidget : TwinGroupWidgets)
	{
		if (GroupWidget)
		{
			GroupWidget->DeselectAllTwinItems();
		}
	}

	for (UTwinGroupProgrammaticWidget* GroupWidget : TwinGroupWidgets)
	{
		if (GroupWidget && GroupWidget->SelectTwinItem(TwinId))
		{
			break;
		}
	}

	// Select twin in scene and focus camera
	SelectAndFocusTwinActor(TwinId);
}

void UTwinManagerCoreProgrammaticWidget::HandleGroupExpanded(const FString& ModelDtmi)
{
	UE_LOG(LogTemp, Log, TEXT("[TwinManagerCore] HandleGroupExpanded - Clearing changes for model: %s"), *ModelDtmi);

	// Get the database cache to find twins belonging to this model
	USTDBSubscriptionManager* SubMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBSubscriptionManager>() : nullptr;
	if (!SubMgr)
	{
		return;
	}

	UTTcRemoteTables* DbCache = SubMgr->GetDatabaseCache();
	if (!DbCache || !DbCache->DigitalTwin)
	{
		return;
	}

	// Find and remove twins belonging to this model from tracking sets
	TArray<FString> TwinsToRemove;

	for (const FString& TwinId : AddedTwinIds)
	{
		const FTTcDigitalTwinType Twin = DbCache->DigitalTwin->TwinId->Find(TwinId);
		if (!Twin.TwinId.IsEmpty() && Twin.Dtmi == ModelDtmi)
		{
			TwinsToRemove.Add(TwinId);
		}
	}

	for (const FString& TwinId : ModifiedTwinIds)
	{
		const FTTcDigitalTwinType Twin = DbCache->DigitalTwin->TwinId->Find(TwinId);
		if (!Twin.TwinId.IsEmpty() && Twin.Dtmi == ModelDtmi)
		{
			TwinsToRemove.Add(TwinId);
		}
	}

	// Remove from tracking sets
	for (const FString& TwinId : TwinsToRemove)
	{
		AddedTwinIds.Remove(TwinId);
		ModifiedTwinIds.Remove(TwinId);
	}

	// Refresh UI to update change indicators
	Refresh();
}

void UTwinManagerCoreProgrammaticWidget::SelectTwinItemInList(const FString& TwinId)
{
	// First, deselect all items in all groups
	DeselectAllTwinItems();

	// Then select the matching item
	for (UTwinGroupProgrammaticWidget* GroupWidget : TwinGroupWidgets)
	{
		if (GroupWidget && GroupWidget->SelectTwinItem(TwinId))
		{
			UE_LOG(LogTemp, Log, TEXT("[TwinManagerCore] SelectTwinItemInList - Selected TwinId: %s"), *TwinId);
			return; // Found and selected
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] SelectTwinItemInList - TwinId not found in list: %s"), *TwinId);
}

void UTwinManagerCoreProgrammaticWidget::DeselectAllTwinItems()
{
	for (UTwinGroupProgrammaticWidget* GroupWidget : TwinGroupWidgets)
	{
		if (GroupWidget)
		{
			GroupWidget->DeselectAllTwinItems();
		}
	}
}

void UTwinManagerCoreProgrammaticWidget::ShowEditDialogForTwinById(const FString& InTwinId)
{
	UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] ShowEditDialogForTwinById - Showing edit dialog for TwinId: %s"), *InTwinId);

	// Create the edit twin dialog
	NewTwinEditDialog = CreateWidget<UEditTwinCoreProgrammaticWidget>(this, UEditTwinCoreProgrammaticWidget::StaticClass());

	if (NewTwinEditDialog && VerticalBox_0)
	{
		// No TwinItemWidgetRef for now
		NewTwinEditDialog->TwinItemWidgetRef = nullptr;

		// Bind cancel/close/save handlers so back button and save button work
		NewTwinEditDialog->OnCancelDispatcher.AddDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleNewTwinDialogClosed);
		NewTwinEditDialog->OnCloseClicked.AddDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleNewTwinDialogClosed);
		NewTwinEditDialog->OnSaveTwinCompletedDispatcher.AddDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleNewTwinSaveCompleted);

		// Hide the twin list content
		if (HorizontalBox_2)
		{
			HorizontalBox_2->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (WidgetSwitcher)
		{
			WidgetSwitcher->SetVisibility(ESlateVisibility::Collapsed);
		}

		// Add the edit dialog to the main container
		VerticalBox_0->AddChild(NewTwinEditDialog);
		if (UVerticalBoxSlot* DialogSlot = Cast<UVerticalBoxSlot>(NewTwinEditDialog->Slot))
		{
			DialogSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			DialogSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
			DialogSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		}

		// Set connection name before filling params (required for Spacetime coordinate lookup)
		FString EffectiveConnectionName;
		USTDBConnectionManager* ConnectionManager = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
		if (ConnectionManager)
		{
			TArray<FString> ActiveConnections = ConnectionManager->GetActiveConnectionIds();
			if (ActiveConnections.Num() > 0)
			{
				EffectiveConnectionName = ActiveConnections[0];
			}
		}
		if (EffectiveConnectionName.IsEmpty())
		{
			EffectiveConnectionName = TEXT("mainconnection");
		}
		NewTwinEditDialog->SetConnectionName(EffectiveConnectionName);

		// Fill params using TwinId - the dialog will fetch data from Spacetime cache
		NewTwinEditDialog->FillParamsById(InTwinId, 0);

		// Find and track the TwinActor for coordinate updates during movement
		UTurboTwinSubsystem* TurboTwinSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
		if (TurboTwinSubsystem)
		{
			ATwinActor* FoundTwinActor = nullptr;
			if (TurboTwinSubsystem->GetTwinActorInSceneById(InTwinId, FoundTwinActor) && FoundTwinActor)
			{
				SetTrackedTwinActor(FoundTwinActor);
			}
		}

		UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] Edit dialog shown for TwinId: %s"), *InTwinId);
	}
}

void UTwinManagerCoreProgrammaticWidget::SelectAndFocusTwinActor(const FString& TwinId)
{
	// Get the TurboTwin subsystem (it's an Engine subsystem)
	UTurboTwinSubsystem* TurboTwinSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!TurboTwinSubsystem)
	{
		Handlers::LogHandler::AddMessageToLog(TEXT("[UMG] SelectAndFocusTwinActor: TurboTwinSubsystem not found"), ELogMessageType::Warning);
		return;
	}

	// Try to get a valid world context
	UWorld* World = nullptr;
	if (GEngine)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.World() && (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE))
			{
				World = Context.World();
				break;
			}
		}
	}

	if (!World)
	{
		Handlers::LogHandler::AddMessageToLog(TEXT("[UMG] SelectAndFocusTwinActor: No valid game world found"), ELogMessageType::Warning);
		return;
	}

	// Region twins: location-less parts of ANOTHER twin's model (e.g. the ISS
	// modules / solar arrays inside the single ISS_stationary model). They have no
	// model or position of their own, so they may not exist as a findable scene
	// actor — handle them BEFORE the actor lookup below, which would otherwise
	// early-out with "No TwinActor found" and never move the camera. The visual is a
	// sub-region of the parent model: highlight that region and frame the parent
	// model twin (which carries the live orbital position), rather than focusing an
	// empty actor at the project origin (0,0,0).
	const UTurboTwinProjectSettings* TTSettings = GetDefault<UTurboTwinProjectSettings>();
	if (const FTwinVisualRegion* Region = TTSettings ? TTSettings->FindVisualRegion(TwinId) : nullptr)
	{
		FBox RegionBounds(ForceInit);
		if (UTwinHighlightSubsystem* HighlightSys = World->GetSubsystem<UTwinHighlightSubsystem>())
		{
			HighlightSys->ClearAllHighlights(); // single-selection semantics
			FHighlightParams HParams;
			HParams.Color = FLinearColor(1.0f, 0.85f, 0.1f); // amber
			HParams.DurationMs = 0;                          // hold until next selection
			HParams.bPulse = true;
			HighlightSys->HighlightTwinRegion(TwinId, HParams, &RegionBounds);
		}

		if (ATurboTwinCameraController* CameraPC = Cast<ATurboTwinCameraController>(World->GetFirstPlayerController()))
		{
			ATwinActor* ModelActor = nullptr;
			TurboTwinSubsystem->GetTwinActorInSceneById(Region->ModelTwinId, ModelActor);

			// Size the orbit to the model's bounds so the station fills the view and the
			// highlighted region is clearly visible (a fixed/auto distance inherits this
			// host's ActorOrbit range, which can be kilometers away — far too distant).
			float OrbitDistance = 3500.0f; // ~35 m fallback
			if (ModelActor)
			{
				FVector MOrigin, MExtent;
				ModelActor->GetActorBounds(/*bOnlyCollidingComponents=*/false, MOrigin, MExtent, /*bIncludeFromChildActors=*/true);
				OrbitDistance = FMath::Clamp(MExtent.GetMax() * 0.6f, 1500.0f, 12000.0f); // ~15–120 m
			}

			Handlers::LogHandler::AddMessageToLog(
				FString::Printf(TEXT("[UMG] SelectAndFocusTwinActor: region twin '%s' -> orbit model '%s' at %.0f cm"),
					*TwinId, *Region->ModelTwinId, OrbitDistance),
				ELogMessageType::Success);

			if (ModelActor)
			{
				// Enter ActorOrbit DIRECTLY (no fly-to). FlyToTwinThenOrbit *animates* the
				// camera toward the twin first, and that flight can be interrupted or
				// overridden mid-air (e.g. this host's auto-teleport-to-origin on reconnect,
				// or simply losing the race with the ~8 km/s orbital station) — the "moves
				// closer then gets pushed back" symptom. ActorOrbit snaps the pawn onto the
				// orbit and re-asserts it every tick while following the moving station, so
				// nothing can push the camera off it.
				CameraPC->EnterActorOrbitModeWithParams(ModelActor, OrbitDistance,
					/*Pitch=*/15.0f, /*AutoRotateSpeed=*/0.0f, /*Duration=*/0.0f);
			}
		}
		return;
	}

	// Find the TwinActor by ID
	ATwinActor* FoundActor = nullptr;
	if (!TurboTwinSubsystem->GetTwinActorInSceneById(TwinId, FoundActor) || !FoundActor)
	{
		Handlers::LogHandler::AddMessageToLog(
			FString::Printf(TEXT("[UMG] SelectAndFocusTwinActor: TwinActor not found by TwinId: %s, trying by actor name..."), *TwinId),
			ELogMessageType::Default
		);

		// Fallback: Try to find by actor name
		// Extract the short name from TwinId (last part after colon, or the whole string)
		FString SearchName = TwinId;
		int32 LastColonIndex;
		if (TwinId.FindLastChar(TEXT(':'), LastColonIndex))
		{
			SearchName = TwinId.RightChop(LastColonIndex + 1);
		}

		// Search all TwinActors in the scene by name
		TArray<ATwinActor*> AllTwinActors;
		if (TurboTwinSubsystem->GetAllTwinActorsInScene(AllTwinActors))
		{
			for (ATwinActor* TwinActor : AllTwinActors)
			{
				if (TwinActor)
				{
					FString ActorName = TwinActor->GetActorNameOrLabel();
					// Check if actor name contains our search name (case insensitive)
					if (ActorName.Contains(SearchName, ESearchCase::IgnoreCase) ||
						SearchName.Contains(ActorName, ESearchCase::IgnoreCase))
					{
						FoundActor = TwinActor;
						Handlers::LogHandler::AddMessageToLog(
							FString::Printf(TEXT("[UMG] Found TwinActor by name match: '%s' matches '%s'"), *ActorName, *SearchName),
							ELogMessageType::Success
						);

						// Set the TwinId on the actor for faster lookup next time
						FoundActor->SetTwinId(TwinId);
						Handlers::LogHandler::AddMessageToLog(
							FString::Printf(TEXT("[UMG] Set TwinId '%s' on actor '%s' for future lookups"), *TwinId, *ActorName),
							ELogMessageType::Success
						);
						break;
					}
				}
			}
		}

		if (!FoundActor)
		{
			Handlers::LogHandler::AddMessageToLog(
				FString::Printf(TEXT("[UMG] SelectAndFocusTwinActor: No TwinActor found by TwinId or name for: %s"), *TwinId),
				ELogMessageType::Warning
			);
			return;
		}
	}
	else
	{
		Handlers::LogHandler::AddMessageToLog(
			FString::Printf(TEXT("[UMG] SelectAndFocusTwinActor: Found TwinActor by TwinId at %s"), *FoundActor->GetActorLocation().ToString()),
			ELogMessageType::Success
		);
	}

	// Select the twin actor via TurboTwinToolsFrameworkSubsystem (shows gizmo)
	UTurboTwinToolsFrameworkSubsystem* TwinToolsSubsystem = Cast<UTurboTwinToolsFrameworkSubsystem>(
		UToolsFrameworkSubsystem::GetForWorld(World));
	if (TwinToolsSubsystem)
	{
		// Select the actor, replacing any existing selection (bAppend=false, bReplace=true)
		TwinToolsSubsystem->SetSelected(FoundActor, false, true);
		Handlers::LogHandler::AddMessageToLog(
			FString::Printf(TEXT("[UMG] SelectAndFocusTwinActor: Selected TwinActor '%s' via TwinInteractionTool"), *TwinId),
			ELogMessageType::Success
		);
	}
	else
	{
		// Fallback: Just highlight if tools subsystem not available
		FoundActor->ToggleHighlight(true, TwinId);
		Handlers::LogHandler::AddMessageToLog(
			TEXT("[UMG] SelectAndFocusTwinActor: TwinToolsSubsystem not found, using highlight fallback"),
			ELogMessageType::Warning
		);
	}

	// Focus camera on the actor
	APlayerController* PlayerController = World->GetFirstPlayerController();
	if (!PlayerController)
	{
		Handlers::LogHandler::AddMessageToLog(TEXT("[UMG] SelectAndFocusTwinActor: No PlayerController found"), ELogMessageType::Warning);
		return;
	}

	// Prefer the TurboTwin camera controller's ActorOrbit mode. It switches OFF the
	// active orbit mode (so EarthOrbit stops writing the pawn location every tick and
	// fighting us) and then follows the target's LIVE location each frame — required
	// for fast-moving twins like the orbital ISS (~8 km/s). The legacy manual path
	// below snapshotted the twin position once AND drove the pawn from a timer, which
	// fought the active EarthOrbit component and made the view oscillate between the
	// twin and Earth-origin (the "flickering / jumping to 0,0,0" symptom).
	if (ATurboTwinCameraController* CameraPC = Cast<ATurboTwinCameraController>(PlayerController))
	{
		// Frame the twin close. Plain EnterActorOrbitMode inherits the orbit distance from
		// the current (EarthOrbit, far) camera position, leaving the camera thousands of km
		// away so the model is sub-pixel ("camera follows but nothing visible"). Snap to a
		// bounds-based stop distance via FlyToTwinThenOrbit, then orbit-follow the moving twin.
		FVector OrbOrigin, OrbExtent;
		FoundActor->GetActorBounds(/*bOnlyCollidingComponents=*/false, OrbOrigin, OrbExtent, /*bIncludeFromChildActors=*/true);
		const float OrbitDistance = FMath::Clamp(OrbExtent.GetMax() * 0.6f, 1500.0f, 12000.0f); // ~15m–120m
		Handlers::LogHandler::AddMessageToLog(
			FString::Printf(TEXT("[UMG] SelectAndFocusTwinActor: FlyToTwinThenOrbit '%s' at %.0f cm (follows moving twin)"), *TwinId, OrbitDistance),
			ELogMessageType::Success);
		CameraPC->FlyToTwinThenOrbit(TwinId, /*FlyDuration=*/0.0f, OrbitDistance, /*Pitch=*/0.0f, /*AutoRotateSpeed=*/0.0f, /*OrbitDuration=*/0.0f);
		return;
	}

	APawn* PlayerPawn = PlayerController->GetPawn();
	if (!PlayerPawn)
	{
		Handlers::LogHandler::AddMessageToLog(TEXT("[UMG] SelectAndFocusTwinActor: No PlayerPawn found"), ELogMessageType::Warning);
		return;
	}

	// Get the actor's location
	FVector ActorLocation = FoundActor->GetActorLocation();

	Handlers::LogHandler::AddMessageToLog(
		FString::Printf(TEXT("[UMG] TwinActor location: %s, Pawn location: %s"),
			*ActorLocation.ToString(), *PlayerPawn->GetActorLocation().ToString()),
		ELogMessageType::Default
	);

	// Get actor bounds for better framing
	FVector Origin, BoxExtent;
	FoundActor->GetActorBounds(false, Origin, BoxExtent);
	float ActorSize = BoxExtent.GetMax();

	// Calculate camera distance based on actor size (minimum 500 units)
	float CameraDistance = FMath::Max(ActorSize * 3.0f, 500.0f);

	// Calculate a position offset from the actor (behind and above)
	// Use a fixed direction if current rotation would put us inside the actor
	FVector DirectionToActor = (ActorLocation - PlayerPawn->GetActorLocation()).GetSafeNormal();
	if (DirectionToActor.IsNearlyZero())
	{
		DirectionToActor = FVector(1.0f, 0.0f, 0.0f); // Default direction
	}

	// Position camera behind the actor relative to current view, with some height
	FVector CameraLocation = ActorLocation - DirectionToActor * CameraDistance;
	CameraLocation.Z = ActorLocation.Z + CameraDistance * 0.5f; // Add height

	// Calculate target rotation to look at the actor
	FRotator LookAtRotation = (ActorLocation - CameraLocation).Rotation();

	Handlers::LogHandler::AddMessageToLog(
		FString::Printf(TEXT("[UMG] Starting smooth camera move from %s to %s"),
			*PlayerPawn->GetActorLocation().ToString(), *CameraLocation.ToString()),
		ELogMessageType::Default
	);

	// Start smooth camera interpolation
	StartCameraInterpolation(PlayerPawn, PlayerController, CameraLocation, LookAtRotation);
}

void UTwinManagerCoreProgrammaticWidget::StartCameraInterpolation(APawn* InPawn, APlayerController* InController,
	const FVector& TargetLocation, const FRotator& TargetRotation)
{
	if (!InPawn || !InController)
	{
		return;
	}

	// Store interpolation state
	InterpPawn = InPawn;
	InterpController = InController;
	InterpStartLocation = InPawn->GetActorLocation();
	InterpTargetLocation = TargetLocation;
	InterpStartRotation = InController->GetControlRotation();
	InterpTargetRotation = TargetRotation;
	InterpElapsedTime = 0.0f;

	// Get world for timer
	UWorld* World = InPawn->GetWorld();
	if (!World)
	{
		// Fallback to instant teleport if no world
		InPawn->SetActorLocation(TargetLocation);
		InController->SetControlRotation(TargetRotation);
		return;
	}

	// Clear any existing timer
	if (CameraInterpTimerHandle.IsValid())
	{
		World->GetTimerManager().ClearTimer(CameraInterpTimerHandle);
	}

	// Start timer for smooth interpolation (60 FPS update rate)
	World->GetTimerManager().SetTimer(
		CameraInterpTimerHandle,
		FTimerDelegate::CreateUObject(this, &UTwinManagerCoreProgrammaticWidget::UpdateCameraInterpolation),
		1.0f / 60.0f, // ~60 FPS
		true // Looping
	);
}

void UTwinManagerCoreProgrammaticWidget::UpdateCameraInterpolation()
{
	// Check if pawn and controller are still valid
	APawn* Pawn = InterpPawn.Get();
	APlayerController* Controller = InterpController.Get();

	if (!Pawn || !Controller)
	{
		// Clear timer if objects are gone
		if (Pawn && Pawn->GetWorld())
		{
			Pawn->GetWorld()->GetTimerManager().ClearTimer(CameraInterpTimerHandle);
		}
		return;
	}

	// Update elapsed time
	InterpElapsedTime += 1.0f / 60.0f;

	// Calculate alpha with ease-out curve for smooth deceleration
	float Alpha = FMath::Clamp(InterpElapsedTime / InterpDuration, 0.0f, 1.0f);
	// Ease-out cubic: 1 - (1 - t)^3
	float EasedAlpha = 1.0f - FMath::Pow(1.0f - Alpha, 3.0f);

	// Interpolate location
	FVector NewLocation = FMath::Lerp(InterpStartLocation, InterpTargetLocation, EasedAlpha);
	Pawn->SetActorLocation(NewLocation);

	// Interpolate rotation
	FRotator NewRotation = FMath::Lerp(InterpStartRotation, InterpTargetRotation, EasedAlpha);
	Controller->SetControlRotation(NewRotation);

	// Check if interpolation is complete
	if (Alpha >= 1.0f)
	{
		// Ensure we're exactly at target
		Pawn->SetActorLocation(InterpTargetLocation);
		Controller->SetControlRotation(InterpTargetRotation);

		// Clear timer
		UWorld* World = Pawn->GetWorld();
		if (World)
		{
			World->GetTimerManager().ClearTimer(CameraInterpTimerHandle);
		}

		Handlers::LogHandler::AddMessageToLog(
			TEXT("[UMG] Camera interpolation complete"),
			ELogMessageType::Success
		);
	}
}

void UTwinManagerCoreProgrammaticWidget::SetTrackedTwinActor(ATwinActor* InTwinActor)
{
	TrackedTwinActor = InTwinActor;
	if (InTwinActor)
	{
		LastTrackedLocation = InTwinActor->GetActorLocation();

		// Get world for timer
		UWorld* World = InTwinActor->GetWorld();
		if (World)
		{
			// Clear any existing timer
			if (TwinTrackingTimerHandle.IsValid())
			{
				World->GetTimerManager().ClearTimer(TwinTrackingTimerHandle);
			}

			// Start polling timer (10 FPS is enough for coordinate updates)
			World->GetTimerManager().SetTimer(
				TwinTrackingTimerHandle,
				FTimerDelegate::CreateUObject(this, &UTwinManagerCoreProgrammaticWidget::PollTrackedTwinActorPosition),
				0.1f, // 10 FPS
				true // Looping
			);

			Handlers::LogHandler::AddMessageToLog(
				FString::Printf(TEXT("[UMG] Started tracking TwinActor: %s"), *InTwinActor->GetTwinId()),
				ELogMessageType::Default
			);
		}
	}
}

void UTwinManagerCoreProgrammaticWidget::ClearTrackedTwinActor()
{
	// Clear timer
	if (TrackedTwinActor.IsValid())
	{
		ATwinActor* TwinActor = TrackedTwinActor.Get();
		if (TwinActor)
		{
			UWorld* World = TwinActor->GetWorld();
			if (World && TwinTrackingTimerHandle.IsValid())
			{
				World->GetTimerManager().ClearTimer(TwinTrackingTimerHandle);
			}
		}
	}

	TrackedTwinActor.Reset();
	LastTrackedLocation = FVector::ZeroVector;
}

void UTwinManagerCoreProgrammaticWidget::PollTrackedTwinActorPosition()
{
	if (!TrackedTwinActor.IsValid())
	{
		ClearTrackedTwinActor();
		return;
	}

	ATwinActor* TwinActor = TrackedTwinActor.Get();
	if (!TwinActor)
	{
		ClearTrackedTwinActor();
		return;
	}

	// Check if actor has moved
	FVector CurrentLocation = TwinActor->GetActorLocation();
	if (!CurrentLocation.Equals(LastTrackedLocation, 0.1f))
	{
		LastTrackedLocation = CurrentLocation;

		// Update coordinates in the edit widget
		if (NewTwinEditDialog)
		{
			// Convert to geographic coordinates using GeoReferencingSystem (same as Slate version)
			UWorld* World = TwinActor->GetWorld();
			AGeoReferencingSystem* GeoRefSystem = World ? AGeoReferencingSystem::GetGeoReferencingSystem(World) : nullptr;

			if (GeoRefSystem)
			{
				FGeographicCoordinates GeoCoords;
				GeoRefSystem->EngineToGeographic(CurrentLocation, GeoCoords);
				NewTwinEditDialog->SetLongitude(GeoCoords.Longitude);
				NewTwinEditDialog->SetLatitude(GeoCoords.Latitude);
				NewTwinEditDialog->SetElevation(GeoCoords.Altitude);
			}
			else
			{
				// Fallback to world coordinates if geo-referencing not available
				NewTwinEditDialog->SetLongitude(CurrentLocation.X);
				NewTwinEditDialog->SetLatitude(CurrentLocation.Y);
				NewTwinEditDialog->SetElevation(CurrentLocation.Z);
			}
		}
	}
}

void UTwinManagerCoreProgrammaticWidget::HandleSceneSelectionChanged(UTurboTwinToolsFrameworkSubsystem* TwinToolsSubsystem)
{
	if (!TwinToolsSubsystem)
	{
		return;
	}

	// Get the selected actors from the subsystem
	TArray<AActor*> SelectedActors = TwinToolsSubsystem->GetSelection();

	if (SelectedActors.Num() == 0)
	{
		// No selection - deselect all items in the list
		DeselectAllTwinItems();
		return;
	}

	// Find the first TwinActor in the selection
	ATwinActor* SelectedTwinActor = nullptr;
	for (AActor* Actor : SelectedActors)
	{
		ATwinActor* TwinActor = Cast<ATwinActor>(Actor);
		if (TwinActor)
		{
			SelectedTwinActor = TwinActor;
			break;
		}
	}

	if (SelectedTwinActor)
	{
		FString TwinId = SelectedTwinActor->GetTwinId();
		if (!TwinId.IsEmpty())
		{
			UE_LOG(LogTemp, Log, TEXT("[TwinManagerCore] HandleSceneSelectionChanged - TwinActor selected: %s"), *TwinId);

			// Select the twin item in the UI list
			SelectTwinItemInList(TwinId);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[TwinManagerCore] HandleSceneSelectionChanged - TwinActor has no TwinId set: %s"),
				*SelectedTwinActor->GetName());
			// Deselect since we can't match it
			DeselectAllTwinItems();
		}
	}
	else
	{
		// No TwinActor in selection - deselect all
		DeselectAllTwinItems();
	}
}

// ============================================
// Twin Change Tracking Implementation
// ============================================

void UTwinManagerCoreProgrammaticWidget::EnableTwinChangeTracking()
{
	if (bChangeTrackingEnabled)
	{
		return;
	}

	USTDBSubscriptionManager* SubMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBSubscriptionManager>() : nullptr;
	if (SubMgr)
	{
		SubMgr->OnTwinAdded.AddDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleTwinAdded);
		SubMgr->OnTwinUpdated.AddDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleTwinUpdated);
		SubMgr->OnTwinDeleted.AddDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleTwinDeleted);
		bChangeTrackingEnabled = true;
		UE_LOG(LogTemp, Log, TEXT("[TwinManagerCore] Twin change tracking enabled"));
	}
}

void UTwinManagerCoreProgrammaticWidget::DisableTwinChangeTracking()
{
	if (!bChangeTrackingEnabled)
	{
		return;
	}

	USTDBSubscriptionManager* SubMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBSubscriptionManager>() : nullptr;
	if (SubMgr)
	{
		SubMgr->OnTwinAdded.RemoveDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleTwinAdded);
		SubMgr->OnTwinUpdated.RemoveDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleTwinUpdated);
		SubMgr->OnTwinDeleted.RemoveDynamic(this, &UTwinManagerCoreProgrammaticWidget::HandleTwinDeleted);
		bChangeTrackingEnabled = false;
		UE_LOG(LogTemp, Log, TEXT("[TwinManagerCore] Twin change tracking disabled"));
	}
}

void UTwinManagerCoreProgrammaticWidget::ClearTwinChanges()
{
	AddedTwinIds.Empty();
	ModifiedTwinIds.Empty();
	UE_LOG(LogTemp, Log, TEXT("[TwinManagerCore] Twin changes cleared"));
}

void UTwinManagerCoreProgrammaticWidget::HandleTwinAdded(const FTTcDigitalTwinType& NewTwin)
{
	// Skip twins that existed at initial load (Spacetime fires OnInsert for all existing rows on subscribe)
	if (InitialTwinIds.Contains(NewTwin.TwinId))
	{
		UE_LOG(LogTemp, Verbose, TEXT("[TwinManagerCore] Skipping initial twin (not truly new): %s"), *NewTwin.TwinId);
		return;
	}

	AddedTwinIds.Add(NewTwin.TwinId);
	UE_LOG(LogTemp, Log, TEXT("[TwinManagerCore] Twin added to tracking: %s"), *NewTwin.TwinId);

	// Refresh UI to show change indicators
	Refresh();
}

void UTwinManagerCoreProgrammaticWidget::HandleTwinUpdated(const FTTcDigitalTwinType& OldTwin, const FTTcDigitalTwinType& NewTwin)
{
	// Only mark as modified if it wasn't just added (avoid double-marking)
	if (!AddedTwinIds.Contains(NewTwin.TwinId))
	{
		ModifiedTwinIds.Add(NewTwin.TwinId);
		UE_LOG(LogTemp, Verbose, TEXT("[TwinManagerCore] Twin modified: %s"), *NewTwin.TwinId);
	}

	// Refresh UI to show change indicators
	Refresh();
}

void UTwinManagerCoreProgrammaticWidget::HandleTwinDeleted(const FTTcDigitalTwinType& DeletedTwin)
{
	// Remove from tracking sets since it no longer exists
	AddedTwinIds.Remove(DeletedTwin.TwinId);
	ModifiedTwinIds.Remove(DeletedTwin.TwinId);
	UE_LOG(LogTemp, Log, TEXT("[TwinManagerCore] Twin deleted: %s"), *DeletedTwin.TwinId);

	// Remove the specific twin item from its group (without full refresh)
	for (UTwinGroupProgrammaticWidget* GroupWidget : TwinGroupWidgets)
	{
		if (GroupWidget && GroupWidget->RemoveTwinItem(DeletedTwin.TwinId))
		{
			// Found and removed - no need to check other groups
			break;
		}
	}
}

int32 UTwinManagerCoreProgrammaticWidget::CalculateTwinChangeCount(const FString& ModelDtmi) const
{
	int32 Count = 0;

	// Get the Spacetime subscription manager to access the database cache
	USTDBSubscriptionManager* SubMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBSubscriptionManager>() : nullptr;
	if (!SubMgr)
	{
		return Count;
	}

	UTTcRemoteTables* DbCache = SubMgr->GetDatabaseCache();
	if (!DbCache || !DbCache->DigitalTwin)
	{
		return Count;
	}

	// Count twins in AddedTwinIds that belong to this model
	for (const FString& TwinId : AddedTwinIds)
	{
		const FTTcDigitalTwinType Twin = DbCache->DigitalTwin->TwinId->Find(TwinId);
		if (!Twin.TwinId.IsEmpty() && Twin.Dtmi == ModelDtmi)
		{
			Count++;
		}
	}

	// Count twins in ModifiedTwinIds that belong to this model
	for (const FString& TwinId : ModifiedTwinIds)
	{
		const FTTcDigitalTwinType Twin = DbCache->DigitalTwin->TwinId->Find(TwinId);
		if (!Twin.TwinId.IsEmpty() && Twin.Dtmi == ModelDtmi)
		{
			Count++;
		}
	}

	return Count;
}
