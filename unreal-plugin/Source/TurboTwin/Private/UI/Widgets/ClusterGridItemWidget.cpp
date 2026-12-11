// Copyright 2026 Arvikasoft.

#include "UI/Widgets/ClusterGridItemWidget.h"
#include "Styles/CustomSlateStyles.h"
#include "TwinActor.h"
#include "Actors/MarkerActor.h"
#include "Widgets/TwinIconWidget.h"
#include "Components/WidgetComponent.h"
#include "STDBFunctionLibrary.h"
#include "ToolsFrameworkSubsystem.h"
#include "InteractiveTool.h"
#include "Tools/TwinInteractionInterface.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Blueprint/WidgetTree.h"
#include "Styling/SlateBrush.h"

UClusterGridItemWidget::UClusterGridItemWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

FText UClusterGridItemWidget::ResolveLabel(const FString& InTwinId, ATwinActor* Twin)
{
	if (Twin && Twin->ActorUI)
	{
		if (UTwinIconWidget* IconWidget = Cast<UTwinIconWidget>(Twin->ActorUI->GetUserWidgetObject()))
		{
			if (!IconWidget->TwinName.IsEmpty())
			{
				return IconWidget->TwinName;
			}
		}
	}
	// No icon (not built yet, or no actor at all): the shared rule, id fallback.
	// Actor-less twins resolve too: display-name rows are subscribed for every twin.
	const FString DisplayName = USTDBFunctionLibrary::GetTwinDisplayName(InTwinId);
	return FText::FromString(DisplayName.IsEmpty() ? InTwinId : DisplayName);
}

void UClusterGridItemWidget::SetTwin(const FString& InTwinId, ATwinActor* InTwinActor, const FText& InLabel)
{
	TwinId = InTwinId;
	TwinActorRef = InTwinActor;
	LabelOverride = InLabel;
	MarkerRef = nullptr;
	if (NameText)
	{
		NameText->SetText(GetLabel());
		// Hover reveals the twin id under the display-name label.
		NameText->SetToolTipText(FText::FromString(InTwinId));
	}
}

void UClusterGridItemWidget::SetMarker(AMarkerActor* InMarker)
{
	SetTwin(InMarker ? InMarker->GetMarkerId() : FString(), nullptr, InMarker ? InMarker->GetMarkerLabel() : FText::GetEmpty());
	MarkerRef = InMarker;
}

void UClusterGridItemWidget::SetItemColor(const FLinearColor& InColor)
{
	ItemColorNormal = InColor;

	// Compute a brighter hover color
	FLinearColor HSV = InColor.LinearRGBToHSV();
	ItemColorHovered = FLinearColor::MakeFromHSV8(
		static_cast<uint8>(HSV.R * 255.0f / 360.0f),
		static_cast<uint8>(FMath::Max(HSV.G * 0.5f, 0.0f) * 255.0f),
		255
	);
	ItemColorHovered.A = 1.0f;

	if (ColorBar && !bIsDisabledVisual)
	{
		ColorBar->SetColorAndOpacity(ItemColorNormal);
	}
}

void UClusterGridItemWidget::SetDisabledVisual(bool bDisabled)
{
	bIsDisabledVisual = bDisabled;

	if (ColorBar)
	{
		ColorBar->SetColorAndOpacity(bDisabled ? ItemColorDisabled : ItemColorNormal);
	}
	if (ItemButton)
	{
		ItemButton->SetIsEnabled(!bDisabled);
	}
	if (NameText)
	{
		NameText->SetColorAndOpacity(FSlateColor(bDisabled
			? FLinearColor(0.5f, 0.5f, 0.5f, 0.6f)
			: FLinearColor::White));
	}
}

TSharedRef<SWidget> UClusterGridItemWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}
	return Super::RebuildWidget();
}

void UClusterGridItemWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (ItemButton)
	{
		ItemButton->OnClicked.AddDynamic(this, &UClusterGridItemWidget::HandleButtonClicked);
		ItemButton->OnHovered.AddDynamic(this, &UClusterGridItemWidget::HandleButtonHovered);
		ItemButton->OnUnhovered.AddDynamic(this, &UClusterGridItemWidget::HandleButtonUnhovered);
	}
}

void UClusterGridItemWidget::NativeDestruct()
{
	if (ItemButton)
	{
		ItemButton->OnClicked.RemoveDynamic(this, &UClusterGridItemWidget::HandleButtonClicked);
		ItemButton->OnHovered.RemoveDynamic(this, &UClusterGridItemWidget::HandleButtonHovered);
		ItemButton->OnUnhovered.RemoveDynamic(this, &UClusterGridItemWidget::HandleButtonUnhovered);
	}

	Super::NativeDestruct();
}

FReply UClusterGridItemWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		FireNativeRightClick();
		OnItemClicked.ExecuteIfBound();
		return FReply::Handled();
	}

	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void UClusterGridItemWidget::BuildWidgetTree()
{
	// Root button
	ItemButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ItemButton"));
	ItemButton->SetVisibility(ESlateVisibility::Visible);
	ConfigureButtonStyle();
	WidgetTree->RootWidget = ItemButton;

	// Horizontal box: model-color edge to the left, name to the right. Fill the
	// button so the color edge spans the full row height and the text sits
	// left-aligned (a UButton centers its child by default, which is what made
	// the old rows look like tall pills).
	UHorizontalBox* HBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HBox"));
	HBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	ItemButton->AddChild(HBox);

	if (UButtonSlot* ContentSlot = Cast<UButtonSlot>(HBox->Slot))
	{
		ContentSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ContentSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		ContentSlot->SetPadding(FMargin(0.0f));
	}

	// Full-height edge in the twin's model color (the same tint its in-world
	// marker uses). Solid, square, spans the entire row.
	ColorBarSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ColorBarSizeBox"));
	ColorBarSizeBox->SetWidthOverride(4.0f);
	HBox->AddChild(ColorBarSizeBox);

	if (UHorizontalBoxSlot* BarSlot = Cast<UHorizontalBoxSlot>(ColorBarSizeBox->Slot))
	{
		BarSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		BarSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
	}

	ColorBar = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("ColorBar"));
	{
		// No resource + Image draw = solid fill from the tint; no rounding.
		FSlateBrush BarBrush;
		BarBrush.DrawAs = ESlateBrushDrawType::Image;
		BarBrush.TintColor = FSlateColor(FLinearColor::White);
		ColorBar->SetBrush(BarBrush);
	}
	ColorBar->SetColorAndOpacity(ItemColorNormal);
	ColorBarSizeBox->AddChild(ColorBar);

	// Twin name text
	NameText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("NameText"));
	NameText->SetText(FText::GetEmpty());
	NameText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	NameText->SetJustification(ETextJustify::Left);
	NameText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	NameText->SetAutoWrapText(false);
	HBox->AddChild(NameText);

	if (UHorizontalBoxSlot* TextSlot = Cast<UHorizontalBoxSlot>(NameText->Slot))
	{
		TextSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
		TextSlot->SetPadding(FMargin(0.0f, 2.0f, 4.0f, 2.0f));
	}

	// Configure font
	NameText->SetFont(CustomSlateStyles::_LabelFont7());

	// Apply twin name (id on hover)
	if (!TwinId.IsEmpty())
	{
		NameText->SetText(GetLabel());
		NameText->SetToolTipText(FText::FromString(TwinId));
	}
}

void UClusterGridItemWidget::ConfigureButtonStyle()
{
	// Flat, square, zero-padding row style (the shared _ClusterItemButtonStyle
	// is the old pill-chip look). Solid fills via resource-less Image brushes.
	FButtonStyle Style;
	auto Solid = [](FSlateBrush& B, const FLinearColor& Tint) {
		B.DrawAs = ESlateBrushDrawType::Image;
		B.TintColor = FSlateColor(Tint);
	};
	Solid(Style.Normal, FLinearColor(0.0f, 0.0f, 0.0f, 0.15f));
	Solid(Style.Hovered, FLinearColor(1.0f, 1.0f, 1.0f, 0.10f));
	Solid(Style.Pressed, FLinearColor(1.0f, 1.0f, 1.0f, 0.20f));
	Solid(Style.Disabled, FLinearColor(0.0f, 0.0f, 0.0f, 0.05f));
	Style.SetNormalPadding(FMargin(0.0f));
	Style.SetPressedPadding(FMargin(0.0f));
	ItemButton->SetStyle(Style);
}

void UClusterGridItemWidget::FireNativeLeftClick()
{
	if (bIsDisabledVisual || TwinId.IsEmpty()) return;

	// A non-twin marker picks itself: its id is no twin id, and the twin tool
	// would open the properties panel for an actor-less twin of that name.
	if (AMarkerActor* Marker = MarkerRef.Get())
	{
		Marker->NotifyMarkerListPicked();
		return;
	}

	// By id, not actor: the twin may have no actor (no location). The tool
	// resolves the actor itself; single-click semantics, no double-click fly.
	UWorld* World = GetWorld();
	if (!World) return;

	UToolsFrameworkSubsystem* ToolsSubsystem = UToolsFrameworkSubsystem::GetForWorld(World);
	if (!ToolsSubsystem) return;

	UInteractiveTool* ActiveTool = ToolsSubsystem->GetActiveTool();
	if (!ActiveTool) return;

	ITwinInteractionInterface* TwinInteractionTool = Cast<ITwinInteractionInterface>(ActiveTool);
	if (TwinInteractionTool)
	{
		TwinInteractionTool->TwinPickedById(TwinId);
	}
}

void UClusterGridItemWidget::FireNativeRightClick()
{
	ATwinActor* Twin = TwinActorRef.Get();
	if (!Twin) return;

	UWorld* ActorWorld = Twin->GetWorld();
	if (!ActorWorld) return;

	UToolsFrameworkSubsystem* ToolsSubsystem = UToolsFrameworkSubsystem::GetForWorld(ActorWorld);
	if (!ToolsSubsystem) return;

	UInteractiveTool* ActiveTool = ToolsSubsystem->GetActiveTool();
	if (!ActiveTool) return;

	ITwinInteractionInterface* TwinInteractionTool = Cast<ITwinInteractionInterface>(ActiveTool);
	if (TwinInteractionTool)
	{
		TwinInteractionTool->TwinIconRightClicked(Twin);
	}
}

void UClusterGridItemWidget::HandleButtonClicked()
{
	FireNativeLeftClick();
	OnItemClicked.ExecuteIfBound();
}

void UClusterGridItemWidget::HandleButtonHovered()
{
	if (bIsDisabledVisual) return;

	if (ColorBar)
	{
		ColorBar->SetColorAndOpacity(ItemColorHovered);
	}
	if (NameText)
	{
		NameText->SetColorAndOpacity(FSlateColor(ItemColorHovered));
	}
}

void UClusterGridItemWidget::HandleButtonUnhovered()
{
	if (bIsDisabledVisual) return;

	if (ColorBar)
	{
		ColorBar->SetColorAndOpacity(ItemColorNormal);
	}
	if (NameText)
	{
		NameText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	}
}
