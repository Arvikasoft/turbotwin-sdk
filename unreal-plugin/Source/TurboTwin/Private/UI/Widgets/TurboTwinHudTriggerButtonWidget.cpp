// Copyright 2026 Arvikasoft.

#include "UI/Widgets/TurboTwinHudTriggerButtonWidget.h"
#include "UI/Styles/TurboTwinThemeLibrary.h"
#include "UI/Widgets/TurboTwinHudOptionsWidget.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Styling/CoreStyle.h"

UTurboTwinHudTriggerButtonWidget::UTurboTwinHudTriggerButtonWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UTurboTwinHudTriggerButtonWidget::SetTheme(const FTurboTwinTheme& InTheme)
{
	Theme = InTheme;
	bHasOwnTheme = true;
	SynchronizeProperties();
}

void UTurboTwinHudTriggerButtonWidget::UpdateStyles()
{
	UTurboTwinThemeLibrary::Resolve(Theme, bHasOwnTheme);
	ButtonStyle = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton");
	
	auto ConfigureBrush = [](FSlateBrush& Brush, const FLinearColor& Color)
	{
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Color);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Brush.OutlineSettings.CornerRadii = FVector4(6.0f, 6.0f, 6.0f, 6.0f);
	};

	ConfigureBrush(ButtonStyle.Normal, FLinearColor::Transparent);
	ConfigureBrush(ButtonStyle.Hovered, Theme.BgHover);
	ConfigureBrush(ButtonStyle.Pressed, Theme.BgActive);

	if (bIsActive)
	{
		ButtonStyle.Normal = ButtonStyle.Pressed;
	}
}

TSharedRef<SWidget> UTurboTwinHudTriggerButtonWidget::RebuildWidget()
{
	UpdateStyles();

	_Button = SNew(SButton)
		.OnClicked_UObject(this, &UTurboTwinHudTriggerButtonWidget::HandleClicked)
		.ButtonStyle(&ButtonStyle)
		.ContentPadding(FMargin(4))
		.ToolTipText(TooltipText)
		[
			SNew(SBox)
			.WidthOverride(20.0f)
			.HeightOverride(20.0f)
			[
				SNew(SImage)
				.Image(&IconBrush)
				.ColorAndOpacity_Lambda([this]()
				{
					if (_Button.IsValid() && _Button->IsHovered())
					{
						return Theme.PrimaryLight;
					}
					return bIsActive ? Theme.PrimaryLight : FLinearColor::White;
				})
			]
		];

	return _Button.ToSharedRef();
}

void UTurboTwinHudTriggerButtonWidget::SynchronizeProperties()
{
	Super::SynchronizeProperties();
	UpdateStyles();
}

void UTurboTwinHudTriggerButtonWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	_Button.Reset();
}

void UTurboTwinHudTriggerButtonWidget::Configure(const FSlateBrush& InIconBrush, const FText& InTooltip)
{
	IconBrush = InIconBrush;
	TooltipText = InTooltip;
}

void UTurboTwinHudTriggerButtonWidget::SetIsActive(bool bInActive)
{
	if (bIsActive != bInActive)
	{
		bIsActive = bInActive;
		SynchronizeProperties();
	}
}

FReply UTurboTwinHudTriggerButtonWidget::HandleClicked()
{
	// One rail panel at a time. Done here rather than in each host's click
	// handler: each host (ATurboTwinHUD, or a host game mode) owns its own
	// panels, and this is the one place every panel open goes through.
	if (UTurboTwinHudOptionsWidget* Rail = Cast<UTurboTwinHudOptionsWidget>(GetOuter()))
	{
		Rail->CloseOtherPanels(this);
	}

	OnClicked.Broadcast();
	return FReply::Handled();
}
