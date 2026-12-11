// Copyright 2026 Arvikasoft.

#include "UI/Widgets/TurboTwinControlsWidget.h"

#include "UI/Camera/TurboTwinCameraInputMapping.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "TurboTwinControls"

// Named namespace, not file statics: unity builds merge .cpp files.
namespace TurboTwinControls
{
	/** The modes with a tab, in tab order. FlyTo is an automated flight with no controls of its own. */
	static const ETurboTwinCameraMode TabModes[] =
	{
		ETurboTwinCameraMode::FreeLook,
		ETurboTwinCameraMode::FreeOrbit,
		ETurboTwinCameraMode::EarthOrbit,
		ETurboTwinCameraMode::ActorOrbit,
		ETurboTwinCameraMode::FirstPerson,
	};

	static FSlateFontInfo EyebrowFont()
	{
		FSlateFontInfo Eyebrow = FCoreStyle::GetDefaultFontStyle("Bold", 8);
		Eyebrow.LetterSpacing = 160;
		return Eyebrow;
	}
}

TArray<TPair<FString, FString>> UTurboTwinControlsWidget::GetCameraControlRows(ETurboTwinCameraMode Mode)
{
	// These mirror the actual bindings and handlers in ATurboTwinCameraController
	// (HandleMove / HandleLook / HandleScrollWheel / etc.), not the README, so e.g.
	// WASD-orbit and WASD-pan are reflected accurately. Debug keys (Y, C) are left out.
	TArray<TPair<FString, FString>> Rows;
	switch (Mode)
	{
	case ETurboTwinCameraMode::FreeLook:
		Rows.Emplace(TEXT("Move"),           TEXT("W / A / S / D  (or Arrows)"));
		Rows.Emplace(TEXT("Up / Down"),      TEXT("E / Q  (or Page Up / Page Down)"));
		Rows.Emplace(TEXT("Look Around"),    TEXT("Right Mouse + Drag"));
		Rows.Emplace(TEXT("Move Forward / Back"),TEXT("Mouse Wheel"));
		Rows.Emplace(TEXT("Adjust Speed"),   TEXT("Shift + Wheel,  or  + / -"));
		break;

	case ETurboTwinCameraMode::EarthOrbit:
	case ETurboTwinCameraMode::ActorOrbit:
		Rows.Emplace(TEXT("Orbit"),         TEXT("Right Mouse + drag  (or W / A / S / D)"));
		Rows.Emplace(TEXT("Zoom"),          TEXT("Mouse Wheel  (or Q / E)"));
		Rows.Emplace(TEXT("Adjust Speed"),  TEXT("Shift + Wheel"));
		Rows.Emplace(TEXT("Exit Orbit"),    TEXT("Esc"));
		break;

	case ETurboTwinCameraMode::FreeOrbit:
		Rows.Emplace(TEXT("Orbit"),       TEXT("Right Mouse + Drag"));
		Rows.Emplace(TEXT("Pan Pivot"),   TEXT("Middle Mouse + Drag  (or W / A / S / D)"));
		Rows.Emplace(TEXT("Re-Pivot"),    TEXT("Middle Mouse Click"));
		Rows.Emplace(TEXT("Zoom"),        TEXT("Mouse Wheel  (or Q / E)"));
		Rows.Emplace(TEXT("Exit Orbit"),  TEXT("Esc"));
		break;

	case ETurboTwinCameraMode::FirstPerson:
		Rows.Emplace(TEXT("Walk"),        TEXT("W / A / S / D  (or Arrows)"));
		Rows.Emplace(TEXT("Look"),        TEXT("Mouse"));
		Rows.Emplace(TEXT("Jump"),        TEXT("Space"));
		Rows.Emplace(TEXT("Walk Speed"),  TEXT("Mouse Wheel"));
		break;

	case ETurboTwinCameraMode::FlyTo:
	default:
		Rows.Emplace(TEXT("Automated Flight"), TEXT("Controls disabled"));
		break;
	}
	return Rows;
}

TArray<TPair<FString, FString>> UTurboTwinControlsWidget::GetGeneralControlRows()
{
	// The tools framework's raw key bindings and the selection / interaction tools'
	// key behaviors (UTwinSelectionToolBase, UTwinInteractionTool*), plus the camera
	// controller's Escape and H actions. Host debug keys are never listed.
	TArray<TPair<FString, FString>> Rows;
	Rows.Emplace(TEXT("Select"),              TEXT("Left Mouse Click"));
	Rows.Emplace(TEXT("Focus Selection"),     TEXT("F"));
	Rows.Emplace(TEXT("Context Menu"),        TEXT("Right Mouse Click on a twin"));
	Rows.Emplace(TEXT("Cancel Tool / Clear Selection"), TEXT("Esc"));
	Rows.Emplace(TEXT("Open Menu"),           TEXT("Esc  (when nothing else uses it)"));
	Rows.Emplace(TEXT("Hide UI"),             TEXT("H"));
	return Rows;
}

TSharedRef<SWidget> UTurboTwinControlsWidget::RebuildWidget()
{
	using namespace TurboTwinControls;

	SelectedTabBrush = FSlateRoundedBoxBrush(Theme.BgElevated, 6.f, Theme.PrimaryMain, 1.f);
	DividerBrush = FSlateColorBrush(Theme.BorderDefault);
	TabButtonStyle = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
	TabButtonStyle.Normal = FSlateRoundedBoxBrush(FLinearColor::Transparent, 6.f);
	TabButtonStyle.Hovered = FSlateRoundedBoxBrush(Theme.BgHover, 6.f);
	TabButtonStyle.Pressed = FSlateRoundedBoxBrush(Theme.BgActive, 6.f);
	TabButtonStyle.NormalForeground = Theme.TextPrimary;
	TabButtonStyle.HoveredForeground = Theme.TextPrimary;
	TabButtonStyle.PressedForeground = Theme.TextPrimary;

	auto Eyebrow = [this](const FText& Text) -> TSharedRef<SWidget>
	{
		return SNew(STextBlock)
			.Text(Text)
			.TransformPolicy(ETextTransformPolicy::ToUpper)
			.Font(EyebrowFont())
			.ColorAndOpacity(Theme.TextSecondary);
	};

	TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
	for (const ETurboTwinCameraMode Mode : TabModes)
	{
		Tabs->AddSlot()
			.AutoWidth()
			.Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SBox)
				.HeightOverride(36.f)
				[
					SNew(SButton)
					.ButtonStyle(&TabButtonStyle)
					.ContentPadding(FMargin(0.f))
					.OnClicked_Lambda([this, Mode]() { SelectMode(Mode); return FReply::Handled(); })
					[
						SNew(SBorder)
						.BorderImage_Lambda([this, Mode]() -> const FSlateBrush*
						{
							return SelectedMode == Mode ? &SelectedTabBrush : FAppStyle::Get().GetBrush("NoBrush");
						})
						.Padding(FMargin(14.f, 0.f))
						.VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(UTurboTwinCameraInputMappingWidget::ModeToString(Mode)))
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
						]
					]
				]
			];
	}

	TSharedRef<SVerticalBox> GeneralRows = SNew(SVerticalBox);

	TSharedRef<SWidget> Built =
		SNew(SBox)
		.Padding(FMargin(28.f, 20.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				Eyebrow(LOCTEXT("Title", "Controls"))
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 14.f, 0.f, 0.f)
			[
				Tabs
			]
			+ SVerticalBox::Slot()
			.FillHeight(1.f)
			.Padding(0.f, 14.f, 0.f, 0.f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SAssignNew(ModeRows, SVerticalBox)
				]
				+ SScrollBox::Slot()
				.Padding(0.f, 22.f, 0.f, 6.f)
				[
					Eyebrow(LOCTEXT("EveryMode", "In every mode"))
				]
				+ SScrollBox::Slot()
				[
					GeneralRows
				]
			]
		];

	AddRows(GeneralRows, GetGeneralControlRows());
	RefreshModeRows();
	return Built;
}

void UTurboTwinControlsWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	BindCamera(nullptr);
	ModeRows.Reset();
	Super::ReleaseSlateResources(bReleaseChildren);
}

void UTurboTwinControlsWidget::BindCamera(ATurboTwinCameraController* Camera)
{
	if (ATurboTwinCameraController* Old = BoundCamera.Get())
	{
		Old->OnCameraModeChanged.RemoveDynamic(this, &UTurboTwinControlsWidget::HandleCameraModeChanged);
	}
	BoundCamera = Camera;
	if (Camera)
	{
		Camera->OnCameraModeChanged.AddUniqueDynamic(this, &UTurboTwinControlsWidget::HandleCameraModeChanged);
		HandleCameraModeChanged(Camera->GetTurboTwinCameraMode(), Camera->GetTurboTwinCameraMode());
	}
}

void UTurboTwinControlsWidget::HandleCameraModeChanged(ETurboTwinCameraMode /*OldMode*/, ETurboTwinCameraMode NewMode)
{
	// A flight has no tab; keep showing the tab it left from.
	if (NewMode != ETurboTwinCameraMode::FlyTo)
	{
		SelectMode(NewMode);
	}
}

void UTurboTwinControlsWidget::SelectMode(ETurboTwinCameraMode Mode)
{
	SelectedMode = Mode;
	RefreshModeRows();
}

void UTurboTwinControlsWidget::RefreshModeRows()
{
	if (ModeRows.IsValid())
	{
		ModeRows->ClearChildren();
		AddRows(ModeRows.ToSharedRef(), GetCameraControlRows(SelectedMode));
	}
}

void UTurboTwinControlsWidget::AddRows(const TSharedRef<SVerticalBox>& Box, const TArray<TPair<FString, FString>>& Rows)
{
	for (const TPair<FString, FString>& Row : Rows)
	{
		Box->AddSlot()
			.AutoHeight()
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 8.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SBox)
						.WidthOverride(240.f)
						[
							SNew(STextBlock)
							.Text(FText::FromString(Row.Key))
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
							.ColorAndOpacity(Theme.TextPrimary)
						]
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Row.Value))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
						.ColorAndOpacity(Theme.PrimaryLight)
						.AutoWrapText(true)
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SBox)
					.HeightOverride(1.f)
					[
						SNew(SImage).Image(&DividerBrush)
					]
				]
			];
	}
}

#undef LOCTEXT_NAMESPACE
