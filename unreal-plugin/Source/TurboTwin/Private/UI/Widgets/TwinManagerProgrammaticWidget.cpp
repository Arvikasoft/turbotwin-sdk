// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Shared/Twins/WBP_TwinManager

#include "UI/Widgets/TwinManagerProgrammaticWidget.h"
#include "UI/Widgets/DesignTwinEditingProgrammaticWidget.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Blueprint/WidgetTree.h"
#include "Kismet/GameplayStatics.h"

UTwinManagerProgrammaticWidget::UTwinManagerProgrammaticWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TSharedRef<SWidget> UTwinManagerProgrammaticWidget::RebuildWidget()
{
	UE_LOG(LogTemp, Warning, TEXT("[TwinManager] RebuildWidget called, bWidgetTreeBuilt=%d"), bWidgetTreeBuilt ? 1 : 0);

	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
		UE_LOG(LogTemp, Warning, TEXT("[TwinManager] RebuildWidget - BuildWidgetTree completed, WBP_DesignTwinEditing=%p"), WBP_DesignTwinEditing.Get());
	}
	return Super::RebuildWidget();
}

void UTwinManagerProgrammaticWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Event Construct: Set Is Visible = true (from JSON)
	bIsVisible = true;
}

void UTwinManagerProgrammaticWidget::BuildWidgetTree()
{
	// Create root CanvasPanel_0
	CanvasPanel_0 = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CanvasPanel_0"));
	CanvasPanel_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetTree->RootWidget = CanvasPanel_0;

	// Create SizeBox_0 with width of 200
	SizeBox_0 = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_0"));
	SizeBox_0->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	SizeBox_0->SetWidthOverride(300.0f);
	CanvasPanel_0->AddChild(SizeBox_0);

	// Configure SizeBox_0 slot (CanvasPanelSlot)
	// Match WorkspaceWidget setup: AutoSize=true allows proper sizing
	if (UCanvasPanelSlot* SizeBoxSlot = Cast<UCanvasPanelSlot>(SizeBox_0->Slot))
	{
		// Anchors: Left edge, full height
		FAnchorData AnchorData;
		AnchorData.Anchors = FAnchors(0.0f, 0.0f, 0.0f, 1.0f);  // Min=(0,0), Max=(0,1)
		AnchorData.Offsets = FMargin(0.0f, 0.0f, 300.0f, 0.0f);  // Width hint
		AnchorData.Alignment = FVector2D(0.0f, 0.5f);  // Left, center vertically
		SizeBoxSlot->SetLayout(AnchorData);
		SizeBoxSlot->SetAutoSize(true);  // Changed to true to match WorkspaceWidget
	}

	// Create WBP_DesignTwinEditing
	// NOTE: Must use CreateWidget<> for complex widgets that have their own RebuildWidget/BuildWidgetTree
	WBP_DesignTwinEditing = CreateWidget<UDesignTwinEditingProgrammaticWidget>(this, UDesignTwinEditingProgrammaticWidget::StaticClass());
	WBP_DesignTwinEditing->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	SizeBox_0->AddChild(WBP_DesignTwinEditing);

	// Configure WBP_DesignTwinEditing slot (SizeBoxSlot)
	// Changed from HAlign_Left to HAlign_Fill to fill the full width
	if (USizeBoxSlot* DesignTwinSlot = Cast<USizeBoxSlot>(WBP_DesignTwinEditing->Slot))
	{
		DesignTwinSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		DesignTwinSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		DesignTwinSlot->SetPadding(FMargin(0.0f));
	}
}

void UTwinManagerProgrammaticWidget::ToggleListVisibility(bool InIsVisible)
{
	// Set Is Visible variable
	bIsVisible = InIsVisible;

	// Set visibility of WBP_DesignTwinEditing based on bIsVisible
	// From JSON: Select node - false=Collapsed, true=Visible
	if (WBP_DesignTwinEditing)
	{
		WBP_DesignTwinEditing->SetVisibility(bIsVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

void UTwinManagerProgrammaticWidget::MainMenuDialogCalled_Implementation(TSubclassOf<UWidget> ActiveDialog)
{
	// From JSON: If ActiveDialog != GetClass(), broadcast signal and hide
	// Get self class and compare
	UClass* SelfClass = GetClass();

	if (ActiveDialog != SelfClass)
	{
		// Broadcast Twin Manager Visibility Toggled Signal with false
		TwinManagerVisibilityToggledSignal.Broadcast(false);

		// Call Toggle List Visibility with false
		ToggleListVisibility(false);
	}
}
