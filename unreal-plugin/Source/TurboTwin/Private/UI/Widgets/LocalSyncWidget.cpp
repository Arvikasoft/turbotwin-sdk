// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_LocalSync

#include "UI/Widgets/LocalSyncWidget.h"
#include "UI/Widgets/FileTreeBaseWidget.h"
#include "UI/Widgets/EditModelProgrammaticWidget.h"
#include "UI/Widgets/WorkspaceItemWidget.h"
#include "Components/Border.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/BorderSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Throbber.h"
#include "Blueprint/WidgetTree.h"
#include "UtilStructsEnums.h"
#include "Handlers/MenuListener.h"
#include "Handlers/WorkspaceUtility.h"
#include "Handlers/TurboTwinComponentHandler.h"
#include "Widgets/ModelListButtonsWidget.h"
#include "Handlers/ModelFunctionLibrary.h"

ULocalSyncWidget::ULocalSyncWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TSharedRef<SWidget> ULocalSyncWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}
	return Super::RebuildWidget();
}

void ULocalSyncWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	// From JSON Event Pre Construct:
	// Construct Menu Listener → Set Context Menu Checker
	ContextMenuChecker = NewObject<UMenuListener>(this, UMenuListener::StaticClass());
}

void ULocalSyncWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Bind delegates from WBP_EditModel (from JSON K2Node_ComponentBoundEvent)
	if (WBP_EditModel)
	{
		WBP_EditModel->OnClose.AddDynamic(this, &ULocalSyncWidget::HandleEditModelOnClose);
		WBP_EditModel->OnSaveAndClose.AddDynamic(this, &ULocalSyncWidget::HandleEditModelOnSaveAndClose);
	}

	// Bind delegates from WBP_FileTreeBase (from JSON K2Node_ComponentBoundEvent)
	// NOTE: Refresh/Save buttons removed - models are updated via Spacetime callbacks
	if (WBP_FileTreeBase)
	{
		WBP_FileTreeBase->OnRemoveClicked.AddDynamic(this, &ULocalSyncWidget::HandleFileTreeOnRemoveClicked);
		WBP_FileTreeBase->AddButtonClicked.AddDynamic(this, &ULocalSyncWidget::HandleFileTreeAddButtonClicked);
		WBP_FileTreeBase->OnSelectionChange.AddDynamic(this, &ULocalSyncWidget::HandleFileTreeOnSelectionChange);
		WBP_FileTreeBase->AddBaseModelButtonClicked.AddDynamic(this, &ULocalSyncWidget::HandleFileTreeAddBaseModelButtonClicked);
		WBP_FileTreeBase->AddComponentButtonClicked.AddDynamic(this, &ULocalSyncWidget::HandleFileTreeAddComponentButtonClicked);
		WBP_FileTreeBase->OnModelEdited.AddDynamic(this, &ULocalSyncWidget::HandleFileTreeOnModelEdited);
	}

	// From JSON Event Construct: calls Refresh()
	Refresh();
}

void ULocalSyncWidget::NativeDestruct()
{
	// Unbind delegates from WBP_EditModel
	if (WBP_EditModel)
	{
		WBP_EditModel->OnClose.RemoveDynamic(this, &ULocalSyncWidget::HandleEditModelOnClose);
		WBP_EditModel->OnSaveAndClose.RemoveDynamic(this, &ULocalSyncWidget::HandleEditModelOnSaveAndClose);
	}

	// Unbind delegates from WBP_FileTreeBase
	if (WBP_FileTreeBase)
	{
		WBP_FileTreeBase->OnRemoveClicked.RemoveDynamic(this, &ULocalSyncWidget::HandleFileTreeOnRemoveClicked);
		WBP_FileTreeBase->AddButtonClicked.RemoveDynamic(this, &ULocalSyncWidget::HandleFileTreeAddButtonClicked);
		WBP_FileTreeBase->OnSelectionChange.RemoveDynamic(this, &ULocalSyncWidget::HandleFileTreeOnSelectionChange);
		WBP_FileTreeBase->AddBaseModelButtonClicked.RemoveDynamic(this, &ULocalSyncWidget::HandleFileTreeAddBaseModelButtonClicked);
		WBP_FileTreeBase->AddComponentButtonClicked.RemoveDynamic(this, &ULocalSyncWidget::HandleFileTreeAddComponentButtonClicked);
		WBP_FileTreeBase->OnModelEdited.RemoveDynamic(this, &ULocalSyncWidget::HandleFileTreeOnModelEdited);
	}

	Super::NativeDestruct();
}

void ULocalSyncWidget::BuildWidgetTree()
{
	// Root: Border_0
	// From JSON: BrushColor=(R=0.010417,G=0.010417,B=0.010417,A=0.000000)
	// Background: DrawAs=RoundedBox, CornerRadii=(4,4,4,4)
	Border_0 = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border_0"));
	Border_0->SetVisibility(ESlateVisibility::Visible);

	FSlateBrush BorderBrush;
	BorderBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	BorderBrush.TintColor = FSlateColor(FLinearColor(0.010417f, 0.010417f, 0.010417f, 0.0f));
	BorderBrush.ImageSize = FVector2D(32.0f, 32.0f);
	BorderBrush.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
	BorderBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	Border_0->SetBrush(BorderBrush);

	WidgetTree->RootWidget = Border_0;

	// Overlay_0 inside Border_0
	Overlay_0 = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_0"));
	Overlay_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Border_0->AddChild(Overlay_0);

	if (UBorderSlot* OverlayBorderSlot = Cast<UBorderSlot>(Overlay_0->Slot))
	{
		OverlayBorderSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		OverlayBorderSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		OverlayBorderSlot->SetPadding(FMargin(0.0f));
	}

	// WBP_FileTreeBase inside Overlay_0
	// NOTE: Must use CreateWidget<> for complex widgets that have their own RebuildWidget/BuildWidgetTree
	WBP_FileTreeBase = CreateWidget<UFileTreeBaseWidget>(this, UFileTreeBaseWidget::StaticClass());
	WBP_FileTreeBase->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WBP_FileTreeBase->DataSource = EDataSource::STDB;
	Overlay_0->AddChild(WBP_FileTreeBase);

	if (UOverlaySlot* FileTreeSlot = Cast<UOverlaySlot>(WBP_FileTreeBase->Slot))
	{
		FileTreeSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		FileTreeSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		FileTreeSlot->SetPadding(FMargin(0.0f));
	}

	// WBP_EditModel inside Overlay_0 (starts Collapsed)
	// NOTE: Must use CreateWidget<> for complex widgets that have their own RebuildWidget/BuildWidgetTree
	WBP_EditModel = CreateWidget<UEditModelProgrammaticWidget>(this, UEditModelProgrammaticWidget::StaticClass());
	WBP_EditModel->SetVisibility(ESlateVisibility::Collapsed);
	Overlay_0->AddChild(WBP_EditModel);

	if (UOverlaySlot* EditModelSlot = Cast<UOverlaySlot>(WBP_EditModel->Slot))
	{
		EditModelSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		EditModelSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		EditModelSlot->SetPadding(FMargin(0.0f));
	}

	// ThrobberBorder inside Overlay_0 (starts Collapsed)
	// From JSON: BrushColor=(R=0.017642,G=0.017642,B=0.017642,A=0.700000)
	// HorizontalAlignment=HAlign_Center, VerticalAlignment=VAlign_Center
	ThrobberBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ThrobberBorder"));
	ThrobberBorder->SetVisibility(ESlateVisibility::Collapsed);
	ThrobberBorder->SetBrushColor(FLinearColor(0.017642f, 0.017642f, 0.017642f, 0.7f));
	ThrobberBorder->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
	ThrobberBorder->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	Overlay_0->AddChild(ThrobberBorder);

	if (UOverlaySlot* ThrobberBorderSlot = Cast<UOverlaySlot>(ThrobberBorder->Slot))
	{
		ThrobberBorderSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ThrobberBorderSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		ThrobberBorderSlot->SetPadding(FMargin(0.0f));
	}

	// VerticalBox_0 inside ThrobberBorder
	VerticalBox_0 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_0"));
	VerticalBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	ThrobberBorder->AddChild(VerticalBox_0);

	if (UBorderSlot* VBoxSlot = Cast<UBorderSlot>(VerticalBox_0->Slot))
	{
		VBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		VBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
		VBoxSlot->SetPadding(FMargin(0.0f));
	}

	// TextBlock_110 inside VerticalBox_0
	// From JSON: Text="Working on it", Font Size=7.5, ColorAndOpacity=(0.8,0.8,0.8,1.0)
	TextBlock_110 = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TextBlock_110"));
	TextBlock_110->SetVisibility(ESlateVisibility::Visible);
	TextBlock_110->SetText(FText::FromString(TEXT("Working on it")));
	TextBlock_110->SetColorAndOpacity(FSlateColor(FLinearColor(0.8f, 0.8f, 0.8f, 1.0f)));

	FSlateFontInfo TextFont = TextBlock_110->GetFont();
	TextFont.Size = 7.5f;
	TextFont.TypefaceFontName = TEXT("Regular");
	TextBlock_110->SetFont(TextFont);

	VerticalBox_0->AddChild(TextBlock_110);

	if (UVerticalBoxSlot* TextSlot = Cast<UVerticalBoxSlot>(TextBlock_110->Slot))
	{
		TextSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Center);
		TextSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
		// From JSON: Padding=(Bottom=5.000000)
		TextSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 5.0f));
		TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
	}

	// Throbber inside VerticalBox_0
	// From JSON: NumberOfPieces=7, bAnimateHorizontally=True, bAnimateVertically=True, bAnimateOpacity=True
	// Image: DrawAs=RoundedBox, ImageSize=(4,4), TintColor=(0.8,0.8,0.8,1.0)
	Throbber = WidgetTree->ConstructWidget<UThrobber>(UThrobber::StaticClass(), TEXT("Throbber"));
	Throbber->SetVisibility(ESlateVisibility::Visible);
	Throbber->SetNumberOfPieces(7);
	Throbber->SetAnimateHorizontally(true);
	Throbber->SetAnimateVertically(true);
	Throbber->SetAnimateOpacity(true);

	FSlateBrush ThrobberImage;
	ThrobberImage.DrawAs = ESlateBrushDrawType::RoundedBox;
	ThrobberImage.TintColor = FSlateColor(FLinearColor(0.8f, 0.8f, 0.8f, 1.0f));
	ThrobberImage.ImageSize = FVector2D(4.0f, 4.0f);
	ThrobberImage.ImageType = ESlateBrushImageType::FullColor;
	ThrobberImage.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
	Throbber->SetImage(ThrobberImage);

	VerticalBox_0->AddChild(Throbber);

	if (UVerticalBoxSlot* ThrobberSlot = Cast<UVerticalBoxSlot>(Throbber->Slot))
	{
		ThrobberSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ThrobberSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		ThrobberSlot->SetPadding(FMargin(0.0f));
		ThrobberSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
	}
}

void ULocalSyncWidget::MarkLocalChanges()
{
	/* TODO: FileTree removed - this function needs to be reimplemented using Spacetime
	// From JSON: Gets FileTreeSubsystem, calls GetFileTreeModel for Local and DTBackend,
	// then calls MarkTargetFileTreeHelperChangesModelsOnly

	UFileTreeSubsystem* FileTreeSubsystem = GEngine->GetEngineSubsystem<UFileTreeSubsystem>();
	if (!FileTreeSubsystem)
	{
		return;
	}

	// Get Local FileTreeModel
	UFileTreeHelperModel* LocalFileTree = FileTreeSubsystem->GetFileTreeModel(EDataSource::STDB, false);

	// Get DTBackend FileTreeModel
	UFileTreeHelperModel* BackendFileTree = FileTreeSubsystem->GetFileTreeModel(EDataSource::STDB, false);

	// Mark changes (comparing Local as source against DTBackend as target)
	if (LocalFileTree && BackendFileTree)
	{
		UFileTreeBPLib::MarkTargetFileTreeHelperChangesModelsOnly(LocalFileTree, BackendFileTree);
	}
	*/
}

void ULocalSyncWidget::SetThrobberVisibility(bool bVisible)
{
	// From JSON: ThrobberBorder->SetVisibility(bVisible ? Visible : Collapsed)
	if (ThrobberBorder)
	{
		ThrobberBorder->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

void ULocalSyncWidget::CheckTTCompOnAllModels()
{
	/* TODO: FileTree removed - this function needs to be reimplemented using Spacetime
	// From JSON: Check if TurboTwin component model exists in Local data source
	// If it does, list all models that need the component and show warning on their workspace items
	// Also show the "Add Component" button if component model exists

	UTurboTwinComponentHandler* ComponentHandler = GEngine->GetEngineSubsystem<UTurboTwinComponentHandler>();
	if (!ComponentHandler)
	{
		return;
	}

	// Check if component model exists in Local
	UFileTreeModel* TurboTwinComponentModel = nullptr;
	bool bHasComponentModel = ComponentHandler->DoesDataSourceHaveTheTurboTwinComponentModel(EDataSource::STDB, TurboTwinComponentModel);

	if (bHasComponentModel)
	{
		// Get list of models that need the component
		bool bListSuccess = false;
		TArray<UFileTreeModel*> ModelsNeedingComponent = ComponentHandler->ListDataSourceObjectsThatNeedComponent(EDataSource::STDB, bListSuccess);

		if (bListSuccess && WBP_FileTreeBase)
		{
			// For each model needing component, find its workspace item and show warning
			for (UFileTreeModel* Model : ModelsNeedingComponent)
			{
				if (Model)
				{
					FString ModelPath = Model->GetPath();
					if (TObjectPtr<UWorkspaceItemWidget>* FoundItem = WBP_FileTreeBase->PathToWokspaceItem.Find(ModelPath))
					{
						if (*FoundItem)
						{
							(*FoundItem)->SetVisiblilityOnWarning(true);
						}
					}
				}
			}
		}

		// Show the "Add Component" button since component model exists
		if (WBP_FileTreeBase)
		{
			if (UModelListButtonsWidget* ButtonsWidget = WBP_FileTreeBase->GetModelListButtonsWidget())
			{
				ButtonsWidget->SetVisibilityOfAddComponentButton(true);
			}
		}
	}
	*/
}

void ULocalSyncWidget::UpdateContextOnAllModelsIfNeeded()
{
	/* TODO: FileTree removed - this function needs to be reimplemented using Spacetime
	// From JSON: Get all models from Local file tree and call SetModelContext3IfNeeded on each
	// This updates model contexts if they need updating

	UFileTreeSubsystem* FileTreeSubsystem = GEngine->GetEngineSubsystem<UFileTreeSubsystem>();
	if (!FileTreeSubsystem)
	{
		return;
	}

	// Get the Local FileTreeHelperModel
	UFileTreeHelperModel* LocalFileTreeHelper = FileTreeSubsystem->GetFileTreeModel(EDataSource::STDB, false);
	if (!LocalFileTreeHelper)
	{
		return;
	}

	// Get all models from the map
	TMap<FString, UFileTreeModel*> ModelMap = LocalFileTreeHelper->GetModelToFileTreeObjects();
	TArray<FString> ModelKeys;
	ModelMap.GetKeys(ModelKeys);

	// For each model, call SetModelContext3IfNeeded
	for (const FString& ModelKey : ModelKeys)
	{
		if (UFileTreeModel** FoundModel = ModelMap.Find(ModelKey))
		{
			if (*FoundModel)
			{
				UModelFunctionLibrary::SetModelContext3IfNeeded(*FoundModel);
			}
		}
	}
	*/
}

void ULocalSyncWidget::SetEditorMode()
{
	// From JSON: Set bIsEditorMode = true, then call SetEditorMode on FileTreeBase and EditModel
	bIsEditorMode = true;

	if (WBP_FileTreeBase)
	{
		WBP_FileTreeBase->SetEditorMode(true);
	}

	if (WBP_EditModel)
	{
		WBP_EditModel->SetEditorMode();
	}
}

void ULocalSyncWidget::ResetValues()
{
	// From JSON: Set WorkingDir and CurrentModel to empty strings
	WorkingDir = FString();
	CurrentModel = FString();
}

void ULocalSyncWidget::Refresh()
{
	// From JSON: Calls ResetValues(), then calls FullRefresh on FileTreeBase,
	// then calls CheckTTCompOnAllModels
	ResetValues();

	if (WBP_FileTreeBase)
	{
		// First try refreshing from Spacetime if DataSource is not Local
		if (WBP_FileTreeBase->DataSource != EDataSource::STDB)
		{
			WBP_FileTreeBase->RefreshFromDatabase();
		}
		else
		{
			// For Local data source, also try Spacetime refresh first (will fall back to FileTree if no models)
			WBP_FileTreeBase->RefreshFromDatabase();

			// If no models found from Spacetime, fall back to FileTree system
			if (WBP_FileTreeBase->AllModels.Num() == 0)
			{
				WBP_FileTreeBase->FullRefresh();
			}
		}
	}

	CheckTTCompOnAllModels();
}

void ULocalSyncWidget::UpdateDefaults()
{
	// From JSON: Get workspace dir, set WorkingDir, configure EditModel
	bool bDirFound = false;
	WorkingDir = UWorkspaceUtility::GetWorkspaceDir(EDataSource::STDB, EDTDLType::Model, bDirFound);

	// Show EditModel and configure it for new model creation
	if (WBP_EditModel)
	{
		WBP_EditModel->bIsNew = true;
		WBP_EditModel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}

	// Hide FileTreeBase while editing
	if (WBP_FileTreeBase)
	{
		WBP_FileTreeBase->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ULocalSyncWidget::SubmitSingleModel(const FTTcDtdlInterfaceType& InModel)
{
	// TODO: Implement model submission via Spacetime reducer
}

void ULocalSyncWidget::WidgetRefresh()
{
	// From JSON: Calls Refresh
	Refresh();
}

void ULocalSyncWidget::OnActivate()
{
	// From JSON: Calls Refresh
	Refresh();
}

// ============================================
// Delegate Handlers
// ============================================

void ULocalSyncWidget::HandleEditModelOnClose()
{
	// From JSON: On Close (WBP_EditModel) - Hide EditModel, show FileTreeBase
	if (WBP_EditModel)
	{
		WBP_EditModel->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (WBP_FileTreeBase)
	{
		WBP_FileTreeBase->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
}

void ULocalSyncWidget::HandleEditModelOnSaveAndClose()
{
	// SKIPPED (user requested) - delegate is detached
}

void ULocalSyncWidget::HandleFileTreeOnRemoveClicked(const FString& FilePath)
{
	/* TODO: FileTree removed - this function needs to be reimplemented using Spacetime
	// From JSON: On Remove Clicked (WBP_FileTreeBase)
	// NOTE: FilePath parameter is disconnected in BP, using WorkspaceItemRef instead
	// Flow: WorkspaceItemRef → GetFileTreeModel → IsValid → DeleteModel → Branch logic

	if (!WorkspaceItemRef)
	{
		return;
	}

	// Get FileTreeModel from WorkspaceItemRef
	UFileTreeModel* FileTreeModelRef = WorkspaceItemRef->FileTreeModel;
	if (!FileTreeModelRef)
	{
		return;
	}

	// Get model ID and path
	FString ModelId = FileTreeModelRef->GetModel().Id;
	FString ModelPath = FileTreeModelRef->GetPath();

	// Call DeleteModel on WBP_EditModel
	if (WBP_EditModel)
	{
		UFileTreeModel* FileTreeObjectRef = nullptr;
		bool bWasFileTreeObjectDeleted = false;
		bool bDeleteSuccess = WBP_EditModel->DeleteModel(ModelId, FileTreeObjectRef, bWasFileTreeObjectDeleted);

		if (bDeleteSuccess && WBP_FileTreeBase)
		{
			// Get workspace item from PathToWokspaceItem map using model path
			if (TObjectPtr<UWorkspaceItemWidget>* FoundItem = WBP_FileTreeBase->PathToWokspaceItem.Find(ModelPath))
			{
				UWorkspaceItemWidget* WorkspaceItem = *FoundItem;

				if (bWasFileTreeObjectDeleted)
				{
					// File tree object was deleted - remove workspace item from UI and map
					if (WorkspaceItem)
					{
						WorkspaceItem->RemoveFromParent();
					}
					WBP_FileTreeBase->PathToWokspaceItem.Remove(ModelPath);
				}
				else
				{
					// File tree object was updated, not deleted - update row visual
					if (WorkspaceItem)
					{
						WorkspaceItem->UpdateRowVisual();
					}
				}
			}
		}
	}
	*/
}

void ULocalSyncWidget::HandleFileTreeAddButtonClicked()
{
	// From JSON: Add Button Clicked (WBP_FileTreeBase)
	// Shows EditModel for creating a new model
	// Flow: ClearValues -> SetModelEditable -> bIsNew=true -> Show EditModel -> Hide FileTreeBase

	bool bDirFound = false;
	WorkingDir = UWorkspaceUtility::GetWorkspaceDir(EDataSource::STDB, EDTDLType::Model, bDirFound);

	if (WBP_EditModel)
	{
		// Step 1: Clear/Reset the model values (ClearValues from JSON)
		WBP_EditModel->ResetModel();

		// Step 1b: Clear UI elements (text boxes, lists)
		WBP_EditModel->ClearUI();

		// Step 2: Make fields editable
		WBP_EditModel->SetModelEditable();

		// Step 3: Set new model flags
		WBP_EditModel->bIsNew = true;
		WBP_EditModel->bIsNewSTDBModel = true;

		// Step 3b: Set Add mode (all fields editable, title shows "Add Model")
		WBP_EditModel->SetModelMode(EContentWidgetMode::Add);

		// Step 4: Clear any previous workspace item reference
		WBP_EditModel->WorkspaceItemRef = nullptr;

		// Step 5: Show the EditModel widget
		WBP_EditModel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}

	if (WBP_FileTreeBase)
	{
		// Step 6: Hide the FileTreeBase
		WBP_FileTreeBase->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ULocalSyncWidget::HandleFileTreeOnSelectionChange(bool AnyObjectSelected, UWidget* RightCenterAnchor, UWorkspaceItemWidget* Item, const FString& Dtmi)
{
	// From JSON: On Selection Change (WBP_FileTreeBase)
	// Store the selected item reference
	SelectedItemRef = Item;
	WorkspaceItemRef = Item;

	// Additional selection handling can be added here
	// The RightCenterAnchor can be used for positioning context menus
	// The Dtmi identifies the selected model in Spacetime
}

void ULocalSyncWidget::HandleFileTreeAddBaseModelButtonClicked()
{
	/* TODO: FileTree removed - this function needs to be reimplemented using Spacetime
	// From JSON: Add Base Model Button Clicked (WBP_FileTreeBase)
	// 1. Hide the add base model button
	// 2. Call TurboTwinComponentHandler::AddTurboTwinComponentModelToLocal
	// 3. If success, create a workspace item for the new model

	if (WBP_FileTreeBase)
	{
		if (UModelListButtonsWidget* ButtonsWidget = WBP_FileTreeBase->GetModelListButtonsWidget())
		{
			ButtonsWidget->SetVisibilityOfAddBaseModelButton(false);
		}
	}

	UTurboTwinComponentHandler* ComponentHandler = GEngine->GetEngineSubsystem<UTurboTwinComponentHandler>();
	if (ComponentHandler)
	{
		UFileTreeModel* FileTreeModelCreated = nullptr;
		bool bSuccess = ComponentHandler->AddTurboTwinComponentModelToLocal(FileTreeModelCreated);

		if (bSuccess && FileTreeModelCreated && WBP_FileTreeBase)
		{
			// Create workspace item for the newly created model
			// UFileTreeModel inherits from UFileTreeObject, so we can pass it directly
			WBP_FileTreeBase->CreateSingleWorksapceItem(FileTreeModelCreated, nullptr);
		}
	}
	*/
}

void ULocalSyncWidget::HandleFileTreeAddComponentButtonClicked()
{
	/* TODO: FileTree removed - this function needs to be reimplemented using Spacetime
	// From JSON: Add Component Button Clicked (WBP_FileTreeBase)
	// 1. Hide the add component button
	// 2. Call TurboTwinComponentHandler::AddComponentToDataSourceObjects with Local data source
	// 3. If success, create workspace items for each new component

	if (WBP_FileTreeBase)
	{
		if (UModelListButtonsWidget* ButtonsWidget = WBP_FileTreeBase->GetModelListButtonsWidget())
		{
			ButtonsWidget->SetVisibilityOfAddComponentButton(false);
		}
	}

	UTurboTwinComponentHandler* ComponentHandler = GEngine->GetEngineSubsystem<UTurboTwinComponentHandler>();
	if (ComponentHandler)
	{
		bool bListSuccess = false;
		TArray<UFileTreeModel*> CreatedModels = ComponentHandler->AddComponentToDataSourceObjects(EDataSource::STDB, bListSuccess);

		if (bListSuccess && WBP_FileTreeBase)
		{
			// Create workspace items for each newly created component model
			// UFileTreeModel inherits from UFileTreeObject, so we can pass it directly
			for (UFileTreeModel* FileTreeModel : CreatedModels)
			{
				if (FileTreeModel)
				{
					WBP_FileTreeBase->CreateSingleWorksapceItem(FileTreeModel, nullptr);
				}
			}
		}
	}
	*/
}

void ULocalSyncWidget::HandleFileTreeOnModelEdited(const FString& InConnectionName, UWorkspaceItemWidget* InWorkspaceItemRef, const FTTcDtdlInterfaceType& InSTDBModelRef)
{
	// From JSON: On Model Edited (WBP_FileTreeBase)
	// Flow: Store WorkspaceItemRef → Set bIsNewSTDBModel = false → Call SetModelEditable → Show EditModel → Hide FileTreeBase

	// Store the workspace item reference
	WorkspaceItemRef = InWorkspaceItemRef;

	if (WBP_EditModel)
	{
		// This is editing an existing model, not creating a new one
		WBP_EditModel->bIsNew = false;
		WBP_EditModel->bIsNewSTDBModel = false;

		// Set Edit mode (ID/Extends read-only, metadata editable, title shows "Edit Model")
		WBP_EditModel->SetModelMode(EContentWidgetMode::Edit);

		// Store the workspace item reference in EditModel
		WBP_EditModel->WorkspaceItemRef = InWorkspaceItemRef;

		// Load the model data from Spacetime using the Dtmi
		WBP_EditModel->LoadModel(InConnectionName, InSTDBModelRef.Dtmi);

		// Make edit fields editable
		WBP_EditModel->SetModelEditable();

		// Show the EditModel widget
		WBP_EditModel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}

	// Hide the FileTreeBase while editing
	if (WBP_FileTreeBase)
	{
		WBP_FileTreeBase->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ULocalSyncWidget::PopulateModels(const FString& ConnectionName, const TArray<FTTcDtdlInterfaceType>& Models)
{
	if (WBP_FileTreeBase)
	{
		WBP_FileTreeBase->PopulateModels(ConnectionName, Models);
	}
}

void ULocalSyncWidget::RefreshFromDatabase()
{
	if (WBP_FileTreeBase)
	{
		WBP_FileTreeBase->RefreshFromDatabase();
	}
}
