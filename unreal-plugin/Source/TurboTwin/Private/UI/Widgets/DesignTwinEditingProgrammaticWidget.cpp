// Copyright 2026 Arvikasoft.

#include "UI/Widgets/DesignTwinEditingProgrammaticWidget.h"
#include "UI/Widgets/TwinManagerCoreProgrammaticWidget.h"
#include "UI/Widgets/DialogEmptyWidget.h"
#include "UI/Widgets/EditTwinCoreProgrammaticWidget.h"
#include "UI/Widgets/TwinItemProgrammaticWidget.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Components/WidgetSwitcherSlot.h"
#include "Components/Border.h"
#include "Blueprint/WidgetTree.h"
#include "Components/NamedSlot.h"

UDesignTwinEditingProgrammaticWidget::UDesignTwinEditingProgrammaticWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TSharedRef<SWidget> UDesignTwinEditingProgrammaticWidget::RebuildWidget()
{
	UE_LOG(LogTemp, Warning, TEXT("[DesignTwinEditing] RebuildWidget called, bWidgetTreeBuilt=%d"), bWidgetTreeBuilt ? 1 : 0);

	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
		UE_LOG(LogTemp, Warning, TEXT("[DesignTwinEditing] RebuildWidget - BuildWidgetTree completed"));

		// Bind delegates immediately after widget tree is built (before NativeConstruct)
		// This ensures WB_TwinManagerCore exists when we bind
		if (WBP_EditTwinCore)
		{
			WBP_EditTwinCore->OnCancelDispatcher.AddDynamic(this, &UDesignTwinEditingProgrammaticWidget::HandleOnCancelNewTwin);
			WBP_EditTwinCore->OnSaveTwinCompletedDispatcher.AddDynamic(this, &UDesignTwinEditingProgrammaticWidget::HandleOnSaveTwinCompleted);
			UE_LOG(LogTemp, Warning, TEXT("[DesignTwinEditing] RebuildWidget - Bound EditTwinCore delegates"));
		}

		if (WB_TwinManagerCore)
		{
			WB_TwinManagerCore->CreateNewTwinDispatcher.AddDynamic(this, &UDesignTwinEditingProgrammaticWidget::HandleCreateNewTwin);
			UE_LOG(LogTemp, Warning, TEXT("[DesignTwinEditing] RebuildWidget - Bound CreateNewTwinDispatcher (WB_TwinManagerCore=%p)"), WB_TwinManagerCore.Get());
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("[DesignTwinEditing] RebuildWidget - WB_TwinManagerCore is NULL after BuildWidgetTree!"));
		}
	}
	return Super::RebuildWidget();
}

void UDesignTwinEditingProgrammaticWidget::BuildWidgetTree()
{
	// JSON Widget Tree Structure:
	// VerticalBox_0 (root, ClipToBounds)
	//   └── TwinEditor (HorizontalBox)
	//         └── WidgetSwitcher
	//               ├── WB_TwinManagerCore [index 0]
	//               └── EditTwinCoreDialog (DialogEmpty) [index 1]
	//                     └── WBP_EditTwinCore

	// OuterBorder - rounded black border (matches FileTreeBaseWidget)
	OuterBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("OuterBorder"));
	OuterBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	{
		FSlateBrush OuterBrush;
		OuterBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		OuterBrush.TintColor = FSlateColor(FLinearColor::Black);
		OuterBrush.OutlineSettings.CornerRadii = FVector4(6.0f, 6.0f, 6.0f, 6.0f);
		OuterBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		OuterBorder->SetBrush(OuterBrush);
	}
	OuterBorder->SetPadding(FMargin(1.f));
	WidgetTree->RootWidget = OuterBorder;

	// InnerBorder - rounded panel-colored border with clipping
	InnerBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("InnerBorder"));
	InnerBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	InnerBorder->SetClipping(EWidgetClipping::ClipToBounds);
	{
		FSlateBrush InnerBrush;
		InnerBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		InnerBrush.TintColor = FSlateColor(FAppStyle::Get().GetSlateColor("Colors.Panel"));
		InnerBrush.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
		InnerBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		InnerBorder->SetBrush(InnerBrush);
	}
	InnerBorder->SetPadding(FMargin(0.0f));
	OuterBorder->AddChild(InnerBorder);

	// VerticalBox_0 inside InnerBorder
	VerticalBox_0 = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_0"));
	VerticalBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	VerticalBox_0->SetClipping(EWidgetClipping::ClipToBounds);
	InnerBorder->AddChild(VerticalBox_0);

	// Create TwinEditor (HorizontalBox)
	TwinEditor = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TwinEditor"));
	TwinEditor->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	VerticalBox_0->AddChild(TwinEditor);
	if (UVerticalBoxSlot* TwinEditorSlot = Cast<UVerticalBoxSlot>(TwinEditor->Slot))
	{
		TwinEditorSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TwinEditorSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		TwinEditorSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		TwinEditorSlot->SetPadding(FMargin(0.0f));
	}

	// Create WidgetSwitcher
	WidgetSwitcher = WidgetTree->ConstructWidget<UWidgetSwitcher>(UWidgetSwitcher::StaticClass(), TEXT("WidgetSwitcher"));
	WidgetSwitcher->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	TwinEditor->AddChild(WidgetSwitcher);
	if (UHorizontalBoxSlot* SwitcherSlot = Cast<UHorizontalBoxSlot>(WidgetSwitcher->Slot))
	{
		SwitcherSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		SwitcherSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		SwitcherSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		SwitcherSlot->SetPadding(FMargin(0.0f));
	}

	// Create WB_TwinManagerCore - index 0
	// NOTE: Must use CreateWidget<> for complex widgets that have their own RebuildWidget/BuildWidgetTree
	WB_TwinManagerCore = CreateWidget<UTwinManagerCoreProgrammaticWidget>(this, UTwinManagerCoreProgrammaticWidget::StaticClass());
	WB_TwinManagerCore->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetSwitcher->AddChild(WB_TwinManagerCore);

	// Create EditTwinCoreDialog (DialogEmpty) - index 1
	// NOTE: Must use CreateWidget<> for complex widgets that have their own RebuildWidget/BuildWidgetTree
	EditTwinCoreDialog = CreateWidget<UDialogEmptyWidget>(this, UDialogEmptyWidget::StaticClass());
	EditTwinCoreDialog->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	// JSON: Dialog Background Color = (R=0.020833,G=0.020833,B=0.020833,A=1.000000)
	// JSON: Dialog Border Color = (R=0.007812,G=0.007812,B=0.007812,A=1.000000)
	// JSON: IsHasCloseButton = false, IsTitleBarVisible = false, Is Expand To Fit = true
	EditTwinCoreDialog->DialogBackgroundColor = FLinearColor(0.020833f, 0.020833f, 0.020833f, 1.0f);
	EditTwinCoreDialog->DialogBorderColor = FLinearColor(0.007812f, 0.007812f, 0.007812f, 1.0f);
	EditTwinCoreDialog->IsHasCloseButton = false;
	EditTwinCoreDialog->IsTitleBarVisible = false;
	EditTwinCoreDialog->IsExpandToFit = true;
	WidgetSwitcher->AddChild(EditTwinCoreDialog);

	// Create WBP_EditTwinCore inside EditTwinCoreDialog
	// NOTE: Must use CreateWidget<> for complex widgets that have their own RebuildWidget/BuildWidgetTree
	WBP_EditTwinCore = CreateWidget<UEditTwinCoreProgrammaticWidget>(this, UEditTwinCoreProgrammaticWidget::StaticClass());
	WBP_EditTwinCore->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	// DialogEmptyWidget uses GetContentSlot() NamedSlot for content
	if (UNamedSlot* ContentSlot = EditTwinCoreDialog->GetContentSlot())
	{
		ContentSlot->AddChild(WBP_EditTwinCore);
	}

	// Set active widget to TwinManagerCore (index 0) by default
	WidgetSwitcher->SetActiveWidgetIndex(0);
}

void UDesignTwinEditingProgrammaticWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Delegates are now bound in RebuildWidget after BuildWidgetTree to ensure widgets exist
	UE_LOG(LogTemp, Warning, TEXT("[DesignTwinEditing] NativeConstruct called"));
}

void UDesignTwinEditingProgrammaticWidget::NativeDestruct()
{
	// Unbind delegates
	if (WBP_EditTwinCore)
	{
		WBP_EditTwinCore->OnCancelDispatcher.RemoveDynamic(this, &UDesignTwinEditingProgrammaticWidget::HandleOnCancelNewTwin);
		WBP_EditTwinCore->OnSaveTwinCompletedDispatcher.RemoveDynamic(this, &UDesignTwinEditingProgrammaticWidget::HandleOnSaveTwinCompleted);
	}
	if (WB_TwinManagerCore)
	{
		WB_TwinManagerCore->CreateNewTwinDispatcher.RemoveDynamic(this, &UDesignTwinEditingProgrammaticWidget::HandleCreateNewTwin);
	}
	Super::NativeDestruct();
}

UEditTwinCoreProgrammaticWidget* UDesignTwinEditingProgrammaticWidget::ShowEditTwinCoreDialog(UTwinItemProgrammaticWidget* InTwinItemWidgetRef)
{
	// JSON: Show Edit Twin Core Dialog function
	// 1. Set widget switcher to index 1 (EditTwinCoreDialog)
	// 2. Set TwinItemWidgetRef on WBP_EditTwinCore
	// 3. Call FillParams on WBP_EditTwinCore with twin data
	// 4. Return WBP_EditTwinCore

	if (WidgetSwitcher)
	{
		WidgetSwitcher->SetActiveWidgetIndex(1);
	}

	if (WBP_EditTwinCore && InTwinItemWidgetRef)
	{
		// Set the twin item reference directly (it's a property)
		WBP_EditTwinCore->TwinItemWidgetRef = InTwinItemWidgetRef;

		// Get twin data from the TwinItem and fill params
		if (InTwinItemWidgetRef)
		{
			// TwinId and Dtmi are now stored directly on UTwinItemWidget (no more TwinReference)
			WBP_EditTwinCore->FillParamsById(InTwinItemWidgetRef->TwinId, 0);
		}
	}

	return WBP_EditTwinCore;
}

void UDesignTwinEditingProgrammaticWidget::HideEditTwinCore()
{
	// JSON: Hide Edit Twin Core function - switch back to TwinManagerCore (index 0)
	if (WidgetSwitcher)
	{
		WidgetSwitcher->SetActiveWidgetIndex(0);
	}
}

void UDesignTwinEditingProgrammaticWidget::HandleOnCancelNewTwin()
{
	// JSON: OnCancelNewTwin custom event - hide the edit twin core dialog
	HideEditTwinCore();
}

void UDesignTwinEditingProgrammaticWidget::HandleOnSaveTwinCompleted()
{
	// JSON: OnSaveTwinCompleted custom event - hide the edit twin core dialog and refresh
	HideEditTwinCore();
	if (WB_TwinManagerCore)
	{
		WB_TwinManagerCore->Refresh();
	}
}

UEditTwinCoreProgrammaticWidget* UDesignTwinEditingProgrammaticWidget::ShowEditTwinCoreDialogForNewTwin(const FString& ModelId)
{
	// Generate a new unique TwinId
	FString NewTwinId = FGuid::NewGuid().ToString();

	UE_LOG(LogTemp, Warning, TEXT("[DesignTwinEditing] ShowEditTwinCoreDialogForNewTwin - TwinId=%s, ModelId=%s, WBP_EditTwinCore=%p"),
		*NewTwinId, *ModelId, WBP_EditTwinCore.Get());

	// Switch to edit dialog view (index 1)
	if (WidgetSwitcher)
	{
		WidgetSwitcher->SetActiveWidgetIndex(1);
		UE_LOG(LogTemp, Warning, TEXT("[DesignTwinEditing] Switched to edit dialog (index 1)"));
	}

	// Set up the edit twin core widget for a new twin
	if (WBP_EditTwinCore)
	{
		// Clear the TwinItemWidgetRef since this is a new twin (not editing existing)
		WBP_EditTwinCore->TwinItemWidgetRef = nullptr;

		// Create an empty twin reference for the new twin
		FDTDLTwin NewTwinRef;
		NewTwinRef.TwinId = NewTwinId;
		NewTwinRef.ModelId = ModelId;
		// Coordinates array: [Longitude, Latitude, Elevation]
		NewTwinRef.Coordinates.SetNum(3);
		NewTwinRef.Coordinates[0] = 0.0f; // Longitude
		NewTwinRef.Coordinates[1] = 0.0f; // Latitude
		NewTwinRef.Coordinates[2] = 0.0f; // Elevation

		// Use FillParams to properly populate the UI (this is what TwinItem uses)
		WBP_EditTwinCore->FillParams(NewTwinRef, 0);

		UE_LOG(LogTemp, Warning, TEXT("[DesignTwinEditing] Called FillParams for new twin"));
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("[DesignTwinEditing] WBP_EditTwinCore is NULL!"));
	}

	return WBP_EditTwinCore;
}

void UDesignTwinEditingProgrammaticWidget::HandleCreateNewTwin()
{
	UE_LOG(LogTemp, Warning, TEXT("[DesignTwinEditing] HandleCreateNewTwin - Toolbar add button triggered, opening new twin dialog"));

	// Open the new twin dialog with empty model (user can fill it in)
	ShowEditTwinCoreDialogForNewTwin(TEXT(""));
}
