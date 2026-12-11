// Copyright 2026 Arvikasoft.

#include "UI/Widgets/RelationshipSubMenuWidget.h"
#include "GenericUtilityFunctions.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/SizeBox.h"
#include "Components/ScaleBox.h"
#include "Blueprint/WidgetTree.h"
#include "Styling/SlateTypes.h"
#include "Fonts/SlateFontInfo.h"

URelationshipSubMenuWidget::URelationshipSubMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void URelationshipSubMenuWidget::SetRelationshipTypes(const TArray<FTTcDtdlRelationshipType>& InRelationshipTypes)
{
	RelationshipTypes = InRelationshipTypes;
}

TSharedRef<SWidget> URelationshipSubMenuWidget::RebuildWidget()
{
	if (!bWidgetTreeBuilt)
	{
		BuildWidgetTree();
		bWidgetTreeBuilt = true;
	}

	return Super::RebuildWidget();
}

void URelationshipSubMenuWidget::BuildWidgetTree()
{
	const FLinearColor BorderColor(0.014f, 0.014f, 0.014f, 1.0f);
	const FLinearColor TextColor(1.0f, 1.0f, 1.0f, 1.0f);

	// Root border
	RootBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SubMenuRootBorder"));
	RootBorder->SetBrushColor(BorderColor);
	RootBorder->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
	RootBorder->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	WidgetTree->RootWidget = RootBorder;

	// Main vertical box
	MainVerticalBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SubMenuVerticalBox"));
	MainVerticalBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	RootBorder->AddChild(MainVerticalBox);
	if (UBorderSlot* VBoxSlot = Cast<UBorderSlot>(MainVerticalBox->Slot))
	{
		VBoxSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		VBoxSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
		VBoxSlot->SetPadding(FMargin(2.0f));
	}

	// Create a button for each relationship type
	for (int32 i = 0; i < RelationshipTypes.Num(); i++)
	{
		const FTTcDtdlRelationshipType& Rel = RelationshipTypes[i];

		// Build display text: "Name → TargetShortName" or just "Name"
		FString DisplayText = Rel.Name;
		if (!Rel.TargetDtmi.IsEmpty())
		{
			// Extract short name from DTMI (last segment after last ':' or ';')
			FString ShortTarget = Rel.TargetDtmi;
			int32 LastColon;
			if (ShortTarget.FindLastChar(TEXT(':'), LastColon))
			{
				ShortTarget = ShortTarget.Mid(LastColon + 1);
				// Remove version suffix (;1 etc)
				int32 Semicolon;
				if (ShortTarget.FindChar(TEXT(';'), Semicolon))
				{
					ShortTarget = ShortTarget.Left(Semicolon);
				}
			}
			DisplayText = FString::Printf(TEXT("%s  \x2192  %s"), *Rel.Name, *ShortTarget);
		}

		FString ButtonName = FString::Printf(TEXT("RelButton_%d"), i);
		UButton* Button = CreateRelationshipButton(ButtonName, DisplayText);
		MainVerticalBox->AddChild(Button);
		if (UVerticalBoxSlot* ButtonSlot = Cast<UVerticalBoxSlot>(Button->Slot))
		{
			ButtonSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
			ButtonSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		}

		// Store mapping from button to index
		ButtonToRelationshipIndex.Add(Button, i);
	}
}

UButton* URelationshipSubMenuWidget::CreateRelationshipButton(const FString& ButtonName, const FString& DisplayText)
{
	const FLinearColor TextColor(1.0f, 1.0f, 1.0f, 1.0f);

	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), *ButtonName);
	ConfigureMenuButtonStyle(Button);

	// Horizontal box for content with left padding
	UHorizontalBox* ContentBox = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), *(ButtonName + TEXT("_Content")));
	ContentBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Button->AddChild(ContentBox);
	if (UButtonSlot* ContentSlot = Cast<UButtonSlot>(ContentBox->Slot))
	{
		ContentSlot->SetPadding(FMargin(10.0f, 0.0f, 10.0f, 0.0f));
		ContentSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Fill);
		ContentSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Fill);
	}

	// Text
	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), *(ButtonName + TEXT("_Text")));
	Text->SetText(FText::FromString(DisplayText));
	Text->SetColorAndOpacity(FSlateColor(TextColor));

	FSlateFontInfo FontInfo = Text->GetFont();
	FontInfo.Size = 8;
	FontInfo.TypefaceFontName = FName(TEXT("Regular"));
	Text->SetFont(FontInfo);

	ContentBox->AddChild(Text);
	if (UHorizontalBoxSlot* TextSlot = Cast<UHorizontalBoxSlot>(Text->Slot))
	{
		TextSlot->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 2.0f));
		TextSlot->SetHorizontalAlignment(EHorizontalAlignment::HAlign_Left);
		TextSlot->SetVerticalAlignment(EVerticalAlignment::VAlign_Center);
	}

	return Button;
}

void URelationshipSubMenuWidget::ConfigureMenuButtonStyle(UButton* Button)
{
	if (!Button)
	{
		return;
	}

	// Same style as TwinActorContextMenuWidget buttons
	const FLinearColor HoveredColor(0.724268f, 0.724268f, 0.724268f, 0.1f);
	const FLinearColor PressedColor(0.384266f, 0.384266f, 0.384266f, 0.2f);
	const FLinearColor HoverOutlineColor(0.724268f, 0.724268f, 0.724268f, 1.0f);

	FButtonStyle ButtonStyle;

	ButtonStyle.Normal.DrawAs = ESlateBrushDrawType::NoDrawType;

	ButtonStyle.Hovered.DrawAs = ESlateBrushDrawType::RoundedBox;
	ButtonStyle.Hovered.TintColor = FSlateColor(HoveredColor);
	ButtonStyle.Hovered.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
	ButtonStyle.Hovered.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	ButtonStyle.Hovered.OutlineSettings.Color = FSlateColor(HoverOutlineColor);
	ButtonStyle.Hovered.OutlineSettings.Width = 1.0f;

	ButtonStyle.Pressed.DrawAs = ESlateBrushDrawType::RoundedBox;
	ButtonStyle.Pressed.TintColor = FSlateColor(PressedColor);
	ButtonStyle.Pressed.OutlineSettings.CornerRadii = FVector4(4.0f, 4.0f, 4.0f, 4.0f);
	ButtonStyle.Pressed.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	ButtonStyle.Pressed.OutlineSettings.Color = FSlateColor(HoverOutlineColor);
	ButtonStyle.Pressed.OutlineSettings.Width = 1.0f;

	Button->SetStyle(ButtonStyle);
}

void URelationshipSubMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Bind click handlers for all relationship buttons
	for (auto& Pair : ButtonToRelationshipIndex)
	{
		if (Pair.Key)
		{
			Pair.Key->OnClicked.AddDynamic(this, &URelationshipSubMenuWidget::HandleRelationshipButtonClicked);
		}
	}
}

void URelationshipSubMenuWidget::NativeDestruct()
{
	// Unbind click handlers
	for (auto& Pair : ButtonToRelationshipIndex)
	{
		if (Pair.Key)
		{
			Pair.Key->OnClicked.RemoveDynamic(this, &URelationshipSubMenuWidget::HandleRelationshipButtonClicked);
		}
	}

	Super::NativeDestruct();
}

void URelationshipSubMenuWidget::HandleRelationshipButtonClicked()
{
	// Find which button was clicked by checking which one is hovered/pressed
	for (auto& Pair : ButtonToRelationshipIndex)
	{
		UButton* Button = Pair.Key;
		if (Button && Button->IsHovered())
		{
			int32 Index = Pair.Value;
			if (RelationshipTypes.IsValidIndex(Index))
			{
				const FTTcDtdlRelationshipType& Rel = RelationshipTypes[Index];
				UE_LOG(LogTemp, Log, TEXT("RelationshipSubMenu: Selected '%s' (Target: %s)"),
					*Rel.Name, *Rel.TargetDtmi);

				OnRelationshipTypeSelected.Broadcast(Rel.Name, Rel.TargetDtmi);

				// Close all menus
				UGenericUtilityFunctions::CloseWidgetContextMenu();
				return;
			}
		}
	}
}
