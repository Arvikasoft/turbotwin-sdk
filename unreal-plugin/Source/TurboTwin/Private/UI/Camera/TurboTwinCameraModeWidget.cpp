// Copyright 2026 Arvikasoft.

#include "UI/Camera/TurboTwinCameraModeWidget.h"
#include "UI/Styles/TurboTwinThemeLibrary.h"
#include "Camera/TurboTwinCameraController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Styles/TurboTwinIcons.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Styling/CoreStyle.h"
#include "Styling/AppStyle.h"

// Icon rendered inside each button
static constexpr float ModeIconSize = 18.0f;


UTurboTwinCameraModeWidget::UTurboTwinCameraModeWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	ToggleStyle = MakeToggleStyle();
}

// ---------------------------------------------------------------------------
// Theme
// ---------------------------------------------------------------------------

void UTurboTwinCameraModeWidget::SetTheme(const FTurboTwinTheme& InTheme)
{
	Theme = InTheme;
	bHasOwnTheme = true;
	ToggleStyle = MakeToggleStyle();

	if (FreeLookButton.IsValid())
	{
		FreeLookButton->SetStyle(&ToggleStyle);
	}
	if (FreeOrbitButton.IsValid())
	{
		FreeOrbitButton->SetStyle(&ToggleStyle);
	}
	if (WalkButton.IsValid())
	{
		WalkButton->SetStyle(&ToggleStyle);
	}
}

FCheckBoxStyle UTurboTwinCameraModeWidget::MakeToggleStyle() const
{
	auto MakeRoundedBrush = [](const FLinearColor& Color, float Radius) -> FSlateBrush
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Color);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Brush.OutlineSettings.CornerRadii  = FVector4(Radius, Radius, Radius, Radius);
		return Brush;
	};

	const float R = 4.0f;

	// Resolve the inactive-button look the same way the panel resolves SecondaryButtonStyle
	// for the Reset button — honour a pre-built theme style first, fall back to generating
	// from colour tokens when the theme field is still default-constructed.
	FSlateBrush NormalBrush, HoveredBrush, PressedBrush;
	FLinearColor InactiveFg = Theme.TextPrimary;
	FLinearColor InactiveHoveredFg = Theme.TextPrimary;
	FLinearColor InactivePressedFg = Theme.TextPrimary;
	const FButtonStyle& SecBtn = Theme.SecondaryButtonStyle;
	if (SecBtn.Normal.GetDrawType() == ESlateBrushDrawType::Image &&
		SecBtn.Normal.GetResourceName() == NAME_None)
	{
		// Not set on theme — generate from colour tokens (matches panel UpdateStyles).
		NormalBrush  = MakeRoundedBrush(Theme.BgPaper,  R);
		HoveredBrush = MakeRoundedBrush(Theme.BgHover,  R);
		PressedBrush = MakeRoundedBrush(Theme.BgActive, R);
	}
	else
	{
		NormalBrush  = SecBtn.Normal;
		HoveredBrush = SecBtn.Hovered;
		PressedBrush = SecBtn.Pressed;
		InactiveFg   = SecBtn.NormalForeground.IsColorSpecified()
						? SecBtn.NormalForeground.GetSpecifiedColor()
						: Theme.TextPrimary;
		InactiveHoveredFg = SecBtn.HoveredForeground.IsColorSpecified()
							? SecBtn.HoveredForeground.GetSpecifiedColor()
							: Theme.TextPrimary;
		InactivePressedFg = SecBtn.PressedForeground.IsColorSpecified()
							? SecBtn.PressedForeground.GetSpecifiedColor()
							: Theme.TextPrimary;
	}

	FCheckBoxStyle Style = FAppStyle::Get().GetWidgetStyle<FCheckBoxStyle>("ToggleButtonCheckbox");

	// Inactive (unchecked) — identical look to the Reset button
	Style.UncheckedImage        = NormalBrush;
	Style.UncheckedHoveredImage = HoveredBrush;
	Style.UncheckedPressedImage = PressedBrush;

	// Active (checked) — primary accent colour
	Style.CheckedImage          = MakeRoundedBrush(Theme.PrimaryMain,        R);
	Style.CheckedHoveredImage   = MakeRoundedBrush(Theme.PrimaryMain * 1.2f, R);
	Style.CheckedPressedImage   = MakeRoundedBrush(Theme.PrimaryDark,        R);

	// Foreground tints
	Style.ForegroundColor          = FSlateColor(InactiveFg);
	Style.HoveredForeground        = FSlateColor(InactiveHoveredFg);
	Style.PressedForeground        = FSlateColor(InactivePressedFg);
	Style.CheckedForeground        = FSlateColor(Theme.TextPrimary);
	Style.CheckedHoveredForeground = FSlateColor(Theme.TextPrimary);
	Style.CheckedPressedForeground = FSlateColor(Theme.TextPrimary);

	// Padding is managed by the SCheckBox .Padding() arg, not the style.
	Style.Padding = FMargin(0.0f);

	return Style;
}

// ---------------------------------------------------------------------------
// Slate build / teardown
// ---------------------------------------------------------------------------

TSharedRef<SWidget> UTurboTwinCameraModeWidget::RebuildWidget()
{
	UTurboTwinThemeLibrary::Resolve(Theme, bHasOwnTheme);
	if (!bHasOwnTheme)
	{
		ToggleStyle = MakeToggleStyle();
	}
	// Build one icon + label toggle button.
	//
	// Memory-safety design:
	//   - WeakBtnRef is a TSharedRef<TWeakPtr<SCheckBox>> created before construction.
	//     Both lambdas below capture it by value (TSharedRef copy, no dangling risk).
	//   - After SAssignNew completes, *WeakBtnRef is set so both lambdas can reach
	//     the checkbox without holding a strong (circular) reference.
	//   - The text Visibility_Lambda avoids keeping the checkbox alive after teardown
	//     because it holds only a TWeakPtr.
	//   - Radio behavior: if the user clicks an already-active button (Unchecked fires),
	//     the lambda immediately re-checks it via the weak ptr, so the button can never
	//     be deselected without another button becoming active first.

	auto MakeButton = [this](
		TSharedPtr<SCheckBox>& OutButton,
		const FSlateBrush*     IconBrush,
		ETurboTwinCameraMode   Mode,
		const FText&           Label)
	{
		// Shared indirection: lets both lambdas weakly reference the checkbox before
		// it is assigned to OutButton.
		TSharedRef<TWeakPtr<SCheckBox>> WeakBtnRef = MakeShared<TWeakPtr<SCheckBox>>();

		FSlateFontInfo LabelFont = FCoreStyle::GetDefaultFontStyle("Regular", 10);

		SAssignNew(OutButton, SCheckBox)
			.Style(&ToggleStyle)
			.Type(ESlateCheckBoxType::ToggleButton)
			.IsChecked(ECheckBoxState::Unchecked)
			.ToolTipText(Label)
			.HAlign(HAlign_Center)
			.Padding(FMargin(13.0f, 6.0f))
			.OnCheckStateChanged_Lambda([this, Mode, WeakBtnRef](ECheckBoxState NewState)
			{
				if (bSyncingSelection)
				{
					return;
				}
				if (NewState == ECheckBoxState::Unchecked)
				{
					// Radio-button behavior: prevent deselecting the active button
					// by clicking it again — re-check it immediately.
					TGuardValue<bool> Guard(bSyncingSelection, true);
					if (TSharedPtr<SCheckBox> Btn = WeakBtnRef->Pin())
					{
						Btn->SetIsChecked(ECheckBoxState::Checked);
					}
					return;
				}
				if (ATurboTwinCameraController* CC = ResolveCameraController())
				{
					CC->SetTurboTwinCameraMode(Mode);
				}
			})
			[
				SNew(SHorizontalBox)
				// Icon — always visible
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SImage)
					.Image(IconBrush)
					.ColorAndOpacity_Lambda([this, WeakBtnRef]() -> FSlateColor
					{
						if (TSharedPtr<SCheckBox> Btn = WeakBtnRef->Pin())
						{
							if (!Btn->IsChecked() && Btn->IsHovered())
							{
								return FSlateColor(Theme.PrimaryMain);
							}
						}
						return FSlateColor::UseForeground();
					})
					.DesiredSizeOverride(FVector2D(ModeIconSize, ModeIconSize))
				]
				// Label — visible only when the button is active
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))
				[
					SNew(STextBlock)
					.Text(Label)
					.Font(LabelFont)
					.ColorAndOpacity(FSlateColor::UseForeground())
					.Visibility_Lambda([WeakBtnRef]() -> EVisibility
					{
						if (TSharedPtr<SCheckBox> Btn = WeakBtnRef->Pin())
						{
							return Btn->IsChecked()
								? EVisibility::Visible
								: EVisibility::Collapsed;
						}
						return EVisibility::Collapsed;
					})
				]
			];

		// Now that SAssignNew has completed, fill in the weak pointer so both
		// lambdas above can reach the checkbox.
		*WeakBtnRef = OutButton;
	};

	MakeButton(FreeLookButton,  TurboTwinIcons::View::CameraFreeLook(), ETurboTwinCameraMode::FreeLook,    FText::FromString(TEXT("Free Look")));
	MakeButton(FreeOrbitButton, TurboTwinIcons::View::CameraOrbit(),    ETurboTwinCameraMode::FreeOrbit,   FText::FromString(TEXT("Free Orbit")));
	MakeButton(WalkButton,      TurboTwinIcons::View::CameraWalk(),    ETurboTwinCameraMode::FirstPerson, FText::FromString(TEXT("Walk")));

	TSharedRef<SWidget> Built =
		SAssignNew(ButtonRow, SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(0, 0, 2, 0)
		[
			FreeLookButton.ToSharedRef()
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(5.0f, 0.0f, 7.0f, 0.0f)
		[
			FreeOrbitButton.ToSharedRef()
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			WalkButton.ToSharedRef()
		];

	// Subscribe to external mode changes so buttons stay in sync.
	if (ATurboTwinCameraController* CC = ResolveCameraController())
	{
		CC->OnCameraModeChanged.AddUniqueDynamic(this, &UTurboTwinCameraModeWidget::HandleCameraModeChanged);
		SyncSelectionToMode(CC->GetTurboTwinCameraMode());
	}

	return Built;
}

void UTurboTwinCameraModeWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	if (ATurboTwinCameraController* CC = ResolveCameraController())
	{
		CC->OnCameraModeChanged.RemoveDynamic(this, &UTurboTwinCameraModeWidget::HandleCameraModeChanged);
	}

	FreeLookButton.Reset();
	FreeOrbitButton.Reset();
	WalkButton.Reset();
	ButtonRow.Reset();

	Super::ReleaseSlateResources(bReleaseChildren);
}

// ---------------------------------------------------------------------------
// Selection sync
// ---------------------------------------------------------------------------

void UTurboTwinCameraModeWidget::HandleCameraModeChanged(ETurboTwinCameraMode /*OldMode*/, ETurboTwinCameraMode NewMode)
{
	SyncSelectionToMode(NewMode);
}

void UTurboTwinCameraModeWidget::SyncSelectionToMode(ETurboTwinCameraMode Mode)
{
	if (!FreeLookButton.IsValid() || !FreeOrbitButton.IsValid() || !WalkButton.IsValid())
	{
		return;
	}

	TGuardValue<bool> Guard(bSyncingSelection, true);

	// Exactly one button is checked; unrepresented modes (FlyTo, EarthOrbit, ActorOrbit)
	// leave all three unchecked.
	FreeLookButton ->SetIsChecked(Mode == ETurboTwinCameraMode::FreeLook    ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
	FreeOrbitButton->SetIsChecked(Mode == ETurboTwinCameraMode::FreeOrbit   ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
	WalkButton     ->SetIsChecked(Mode == ETurboTwinCameraMode::FirstPerson ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

ATurboTwinCameraController* UTurboTwinCameraModeWidget::ResolveCameraController() const
{
	// UWidget::GetWorld() walks the outer chain; for NewObject(GetTransientPackage())
	// it can return null. Fall back to the engine's current play world.
	UWorld* World = GetWorld();
	if (!World && GEngine)
	{
		World = GEngine->GetCurrentPlayWorld();
	}
	if (!World)
	{
		return nullptr;
	}
	return Cast<ATurboTwinCameraController>(World->GetFirstPlayerController());
}

FString UTurboTwinCameraModeWidget::ModeToString(ETurboTwinCameraMode Mode)
{
	switch (Mode)
	{
	case ETurboTwinCameraMode::FreeLook:    return TEXT("Free Look");
	case ETurboTwinCameraMode::FlyTo:       return TEXT("Fly To...");
	case ETurboTwinCameraMode::EarthOrbit:  return TEXT("Earth Orbit");
	case ETurboTwinCameraMode::ActorOrbit:  return TEXT("Actor Orbit");
	case ETurboTwinCameraMode::FreeOrbit:   return TEXT("Free Orbit");
	case ETurboTwinCameraMode::FirstPerson: return TEXT("Walk");
	default:                                return TEXT("Unknown");
	}
}
