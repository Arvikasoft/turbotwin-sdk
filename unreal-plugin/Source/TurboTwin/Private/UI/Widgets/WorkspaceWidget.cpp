// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_Workspace

#include "UI/Widgets/WorkspaceWidget.h"
#include "UI/Widgets/LocalSyncWidget.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Blueprint/WidgetTree.h"

UWorkspaceWidget::UWorkspaceWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TSharedRef<SWidget> UWorkspaceWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}
	return Super::RebuildWidget();
}

void UWorkspaceWidget::BuildWidgetTree()
{
	// ============================================
	// Create widgets (from JSON widgetTree)
	// ============================================

	// Root: CanvasPanel_0
	CanvasPanel_0 = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CanvasPanel_0"));
	WidgetTree->RootWidget = CanvasPanel_0;

	// SizeBox_2 (child of CanvasPanel_0)
	SizeBox_2 = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_2"));
	// From JSON: MinDesiredWidth=200, MaxDesiredWidth=300 - increased to 400 to fit longer model names
	SizeBox_2->SetMinDesiredWidth(200.0f);
	SizeBox_2->SetMaxDesiredWidth(400.0f);
	CanvasPanel_0->AddChild(SizeBox_2);

	// Configure SizeBox_2 canvas slot
	// JSON: LayoutData=(Offsets=(Right=100), Anchors=(Min=(0,0), Max=(0,1)), Alignment=(0, 0.5)), bAutoSize=True
	if (UCanvasPanelSlot* SizeBoxSlot = Cast<UCanvasPanelSlot>(SizeBox_2->Slot))
	{
		// Anchors: Left edge, full height
		FAnchorData AnchorData;
		AnchorData.Anchors = FAnchors(0.0f, 0.0f, 0.0f, 1.0f);  // Min=(0,0), Max=(0,1)
		AnchorData.Offsets = FMargin(0.0f, 0.0f, 100.0f, 0.0f);  // Right=100
		AnchorData.Alignment = FVector2D(0.0f, 0.5f);  // Left, center vertically
		SizeBoxSlot->SetLayout(AnchorData);
		SizeBoxSlot->SetAutoSize(true);
	}

	// WBP_LocalSync (child of SizeBox_2)
	// NOTE: Must use CreateWidget<> for complex widgets that have their own RebuildWidget/BuildWidgetTree
	WBP_LocalSync = CreateWidget<ULocalSyncWidget>(this, ULocalSyncWidget::StaticClass());
	WBP_LocalSync->SetVisibility(ESlateVisibility::SelfHitTestInvisible);  // From JSON
	SizeBox_2->AddChild(WBP_LocalSync);

	// Configure WBP_LocalSync size box slot
	// JSON: Padding=(), HAlign_Fill, VAlign_Center
	if (USizeBoxSlot* LocalSyncSlot = Cast<USizeBoxSlot>(WBP_LocalSync->Slot))
	{
		LocalSyncSlot->SetPadding(FMargin(0.0f));
		LocalSyncSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		LocalSyncSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}
}

void UWorkspaceWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// No delegate bindings in Event Construct based on JSON
}

void UWorkspaceWidget::NativeDestruct()
{
	Super::NativeDestruct();
}

void UWorkspaceWidget::ToggleDialogVisibility(bool bIsVisible)
{
	// From JSON: Set bVisible, then set widget visibility
	// If bIsVisible -> SelfHitTestInvisible, else -> Collapsed
	bVisible = bIsVisible;
	SetVisibility(bIsVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
}

void UWorkspaceWidget::UpdateLocal()
{
	// From JSON: Calls WBP_LocalSync->UpdateDefaults()
	if (WBP_LocalSync)
	{
		WBP_LocalSync->UpdateDefaults();
	}
}

void UWorkspaceWidget::CloseDialog()
{
	// From JSON: Calls ToggleDialogVisibility(false)
	ToggleDialogVisibility(false);
}

void UWorkspaceWidget::MainMenuDialogCalled_Implementation(TSubclassOf<UWidget> ActiveDialog)
{
	// From JSON: If ActiveDialog != this widget's class, broadcast OnCloseWorkspace and hide
	// Compare: ActiveDialog != GetClass()
	if (ActiveDialog != GetClass())
	{
		OnCloseWorkspace.Broadcast();
		ToggleDialogVisibility(false);
	}
}

void UWorkspaceWidget::PopulateModels(const FString& ConnectionName, const TArray<FTTcDtdlInterfaceType>& Models)
{
	if (WBP_LocalSync)
	{
		WBP_LocalSync->PopulateModels(ConnectionName, Models);
	}
}

void UWorkspaceWidget::RefreshFromDatabase()
{
	if (WBP_LocalSync)
	{
		WBP_LocalSync->RefreshFromDatabase();
	}
}
