// Copyright 2026 Arvikasoft.

#include "UI/Camera/TurboTwinCameraPanelWidget.h"
#include "UI/Styles/TurboTwinThemeLibrary.h"

#include "UI/Camera/TurboTwinCameraModeWidget.h"
#include "UI/Camera/TurboTwinCameraInputMapping.h"
#include "Slate/STurboTwinDraggablePanel.h"
#include "Camera/TurboTwinCameraController.h"
#include "Camera/TurboTwinCameraPawn.h"
#include "Camera/TurboTwinCameraEarthOrbitComponent.h"
#include "Camera/TurboTwinCameraActorOrbitComponent.h"
#include "Camera/TurboTwinCameraFreeOrbitComponent.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "TurboTwinSubsystem.h"
#include "Styles/TurboTwinIcons.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "CameraPanel"

void UTurboTwinCameraPanelWidget::SetTheme(const FTurboTwinTheme& InTheme)
{
    Theme = InTheme;
    bHasOwnTheme = true;
    SynchronizeProperties();
}

void UTurboTwinCameraPanelWidget::SynchronizeProperties()
{
    Super::SynchronizeProperties();
    UpdateStyles();
    if (MyWidget.IsValid())
    {
        RebuildSettingsColumn();
    }
}

TSharedRef<SWidget> UTurboTwinCameraPanelWidget::RebuildWidget()
{
    UTurboTwinThemeLibrary::Resolve(Theme, bHasOwnTheme);
    ModeWidget = NewObject<UTurboTwinCameraModeWidget>(this);
    ControlsWidget = NewObject<UTurboTwinCameraInputMappingWidget>(this);

    UpdateStyles();

    // Push theme into the mode widget before it builds its slate.
    ModeWidget->SetTheme(Theme);

    // Push theme colors into the cheat-sheet widget before it builds its slate
    ControlsWidget->SetColors(Theme.TextPrimary, Theme.PrimaryLight);

    TSharedRef<SWidget> Built =
        SNew(STurboTwinDraggablePanel)
        [
            SNew(SOverlay)
            + SOverlay::Slot()
            [
                SNew(SBorder)
                .BorderImage(&PanelBrush)
                .Padding(FMargin(12, 10))
                [
                    SAssignNew(MainContentBox, SVerticalBox)
                    // Title
                    + SVerticalBox::Slot()
                    .AutoHeight()
                    .Padding(0, 0, 24, 10) // right padding clears the close button
                    [
                        SNew(STextBlock)
                        .Text(LOCTEXT("CameraPanelTitle", "Camera Controls"))
                        .Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
                        .ColorAndOpacity_Lambda([this]() { return Theme.TextPrimary; })
                    ]
                    // Mode dropdown
                    + SVerticalBox::Slot()
                    .AutoHeight()
                    .Padding(0, 0, 0, 10)
                    [
                        ModeWidget->TakeWidget()
                    ]
                    // Settings sliders (left) + Controls cheat-sheet (right)
                    + SVerticalBox::Slot()
                    .AutoHeight()
                    .Padding(0, 0, 0, 0)
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot()
                        .AutoWidth()
                        .Padding(0, 0, 16, 0)
                        [
                            SNew(SBox)
                            .MinDesiredWidth(190.0f)
                            [
                                SAssignNew(SettingsColumn, SVerticalBox)
                            ]
                        ]
                        + SHorizontalBox::Slot()
                        .AutoWidth()
                        [
                            SNew(SBox)
                            .MinDesiredWidth(300.0f)
                            [
                                ControlsWidget->TakeWidget()
                            ]
                        ]
                    ]
                    // Reset button — bottom-right of the full panel, matching marker settings panel
                    + SVerticalBox::Slot()
                    .AutoHeight()
                    .HAlign(HAlign_Right)
                    .Padding(0, 12, 0, 0)
                    [
                        SNew(SButton)
                        .ButtonStyle(&SecondaryButtonStyle)
                        .OnClicked(FOnClicked::CreateUObject(this, &UTurboTwinCameraPanelWidget::ResetModeToBaseline))
                        [
                            SNew(STextBlock)
                            .Text(LOCTEXT("ResetMode", "Reset"))
                            .Margin(FMargin(0, 1))
                        ]
                    ]
                ]
            ]
            // Close button - Absolute Top-Right
            + SOverlay::Slot()
            .HAlign(HAlign_Right)
            .VAlign(VAlign_Top)
            .Padding(FMargin(0, 0, 0, 0))
            [
                SNew(SButton)
                .OnClicked_UObject(this, &UTurboTwinCameraPanelWidget::HandleClose)
                .ButtonStyle(&CloseButtonStyle)
                .ContentPadding(FMargin(0))
                [
                    SNew(SBox)
                    .WidthOverride(30.0f)
                    .HeightOverride(30.0f)
                    .HAlign(HAlign_Center)
                    .VAlign(VAlign_Center)
                    [
                        SNew(SImage)
                        .Image(TurboTwinIcons::Action::Remove())
                        .ColorAndOpacity(FSlateColor::UseForeground())
                    ]
                ]
            ]
        ];

    if (ATurboTwinCameraController* CC = ResolveController())
    {
        CC->OnCameraModeChanged.AddUniqueDynamic(this, &UTurboTwinCameraPanelWidget::HandleCameraModeChanged);
    }

    RebuildSettingsColumn();

    return Built;
}

void UTurboTwinCameraPanelWidget::ReleaseSlateResources(bool bReleaseChildren)
{
    if (ATurboTwinCameraController* CC = ResolveController())
    {
        CC->OnCameraModeChanged.RemoveDynamic(this, &UTurboTwinCameraPanelWidget::HandleCameraModeChanged);
    }

    // Drop our refs to the embedded sub-widgets. Their ReleaseSlateResources is protected
    // (can't call it here), but it isn't needed: the panel's own slate teardown releases
    // their embedded SWidgets, and their OnCameraModeChanged subscriptions are weak
    // (dynamic delegate) so GC cleans them up.
    ModeWidget = nullptr;
    ControlsWidget = nullptr;

    SettingsColumn.Reset();
    MainContentBox.Reset();

    // Reset styles/brushes to free textures
    CloseButtonStyle = FButtonStyle();
    SecondaryButtonStyle = FButtonStyle();
    PanelBrush = FSlateBrush();

    Super::ReleaseSlateResources(bReleaseChildren);
}

void UTurboTwinCameraPanelWidget::UpdateStyles()
{
    UTurboTwinThemeLibrary::Resolve(Theme, bHasOwnTheme);
    auto ConfigureRoundedBrush = [](FSlateBrush& Brush, const FLinearColor& Color, float Radius)
    {
        Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
        Brush.TintColor = FSlateColor(Color);
        Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        Brush.OutlineSettings.CornerRadii = FVector4(Radius, Radius, Radius, Radius);
    };

    // Secondary button style (e.g. Reset button)
    // Honour any pre-built style supplied via SetTheme(); only fall back to
    // auto-generating from colour tokens when the theme field is still
    // default-constructed (DrawType == Image, no resource name) — the same
    // pattern used by TurboTwinMarkerPanelWidget::UpdateStyles().
    SecondaryButtonStyle = Theme.SecondaryButtonStyle;
    if (SecondaryButtonStyle.Normal.GetDrawType() == ESlateBrushDrawType::Image &&
        SecondaryButtonStyle.Normal.GetResourceName() == NAME_None)
    {
        SecondaryButtonStyle = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
        ConfigureRoundedBrush(SecondaryButtonStyle.Normal, Theme.BgPaper, 4.0f);
        ConfigureRoundedBrush(SecondaryButtonStyle.Hovered, Theme.BgHover, 4.0f);
        ConfigureRoundedBrush(SecondaryButtonStyle.Pressed, Theme.BgActive, 4.0f);
        SecondaryButtonStyle.NormalForeground = Theme.TextPrimary;
        SecondaryButtonStyle.HoveredForeground = Theme.TextPrimary;
        SecondaryButtonStyle.PressedForeground = Theme.TextPrimary;
    }

    // Close button "Ghost" style
    CloseButtonStyle = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder");
    CloseButtonStyle.Normal = FSlateNoResource();
    ConfigureRoundedBrush(CloseButtonStyle.Hovered, Theme.BgHover, 6.0f);
    ConfigureRoundedBrush(CloseButtonStyle.Pressed, Theme.BgActive, 6.0f);
    CloseButtonStyle.NormalForeground = Theme.TextSecondary;
    CloseButtonStyle.HoveredForeground = Theme.PrimaryMain;
    CloseButtonStyle.PressedForeground = Theme.PrimaryLight;

    // Setup the main panel brush with 6px radius
    ConfigureRoundedBrush(PanelBrush, Theme.BgDefault, 6.0f);

    // Setup slider style with double-sized handle and theme colors
    SliderStyle = FAppStyle::Get().GetWidgetStyle<FSliderStyle>("Slider");
    SliderStyle.NormalThumbImage.ImageSize *= 2.0f;
    SliderStyle.HoveredThumbImage.ImageSize *= 2.0f;
    SliderStyle.DisabledThumbImage.ImageSize *= 2.0f;

    // Tint thumb with Primary color (lighten when hovered)
    SliderStyle.NormalThumbImage.TintColor = Theme.PrimaryMain;
    SliderStyle.HoveredThumbImage.TintColor = Theme.PrimaryMain * 1.4f;

    // Tint bar with border color
    SliderStyle.NormalBarImage.TintColor = Theme.BorderDefault;
    SliderStyle.HoveredBarImage.TintColor = Theme.BorderDefault;

    // Invisible checkbox style for the eye-icon toggle
    ToggleButtonStyle = FCheckBoxStyle();
    ToggleButtonStyle.UncheckedImage = FSlateNoResource();
    ToggleButtonStyle.UncheckedHoveredImage = FSlateNoResource();
    ToggleButtonStyle.UncheckedPressedImage = FSlateNoResource();
    ToggleButtonStyle.CheckedImage = FSlateNoResource();
    ToggleButtonStyle.CheckedHoveredImage = FSlateNoResource();
    ToggleButtonStyle.CheckedPressedImage = FSlateNoResource();
    ToggleButtonStyle.UndeterminedImage = FSlateNoResource();
    ToggleButtonStyle.UndeterminedHoveredImage = FSlateNoResource();
    ToggleButtonStyle.UndeterminedPressedImage = FSlateNoResource();

    // Propagate theme colors to the embedded cheat-sheet widget (no-op before first RebuildWidget)
    if (ControlsWidget)
    {
        ControlsWidget->SetColors(Theme.TextPrimary, Theme.PrimaryLight);
    }

    // Propagate theme to the mode segmented-control widget.
    if (ModeWidget)
    {
        ModeWidget->SetTheme(Theme);
    }
}

void UTurboTwinCameraPanelWidget::RefreshSettings()
{
    RebuildSettingsColumn();
}

FReply UTurboTwinCameraPanelWidget::HandleClose()
{
    OnClosed.Broadcast();
    return FReply::Handled();
}

void UTurboTwinCameraPanelWidget::HandleCameraModeChanged(ETurboTwinCameraMode /*OldMode*/, ETurboTwinCameraMode /*NewMode*/)
{
    // The cheat-sheet self-refreshes; we only need to swap the per-mode sliders.
    RebuildSettingsColumn();
}

void UTurboTwinCameraPanelWidget::RebuildSettingsColumn()
{
    if (!SettingsColumn.IsValid())
    {
        return;
    }
    SettingsColumn->ClearChildren();

    UTurboTwinSettings* S = UTurboTwinSettings::Get();
    if (!S)
    {
        return;
    }

    const ATurboTwinCameraController* CC = ResolveController();
    const ETurboTwinCameraMode Mode = CC ? CC->GetTurboTwinCameraMode() : ETurboTwinCameraMode::FreeLook;

    auto AddRow = [this](TSharedRef<SWidget> Row)
    {
        SettingsColumn->AddSlot().AutoHeight().Padding(0, 3)[ Row ];
    };

    switch (Mode)
    {
    case ETurboTwinCameraMode::FreeLook:
        AddRow(MakeSliderRow(TEXT("Move Speed"), 100.0f, 10000.0f, S->FreeLookBaseMoveSpeed, [this, S](float V)
        {
            S->FreeLookBaseMoveSpeed = V;
            if (ATurboTwinCameraController* C = ResolveController()) { C->BaseMoveSpeed = V; }
        }, 0.01f, TEXT(" m/s")));
        AddRow(MakeSliderRow(TEXT("Look Sensitivity"), 0.1f, 5.0f, S->FreeLookMouseSensitivity, [this, S](float V)
        {
            S->FreeLookMouseSensitivity = V;
            if (ATurboTwinCameraController* C = ResolveController()) { C->MouseSensitivity = V; }
        }));
        AddRow(MakeSliderRow(TEXT("Zoom Scale"), 0.05f, 2.0f, S->FreeLookScrollMoveScale, [this, S](float V)
        {
            S->FreeLookScrollMoveScale = V;
            if (ATurboTwinCameraController* C = ResolveController()) { C->ScrollMoveScale = V; }
        }));
        break;

    case ETurboTwinCameraMode::EarthOrbit:
        AddRow(MakeSliderRow(TEXT("Rotation Sensitivity"), 0.1f, 5.0f, S->EarthOrbitInputSensitivity, [this, S](float V)
        {
            S->EarthOrbitInputSensitivity = V;
            if (ATurboTwinCameraPawn* P = ResolvePawn()) { if (P->EarthOrbitComponent) { P->EarthOrbitComponent->InputSensitivity = V; } }
        }));
        AddRow(MakeSliderRow(TEXT("Zoom Sensitivity"), 0.02f, 0.5f, S->EarthOrbitZoomSensitivity, [this, S](float V)
        {
            S->EarthOrbitZoomSensitivity = V;
            if (ATurboTwinCameraPawn* P = ResolvePawn()) { if (P->EarthOrbitComponent) { P->EarthOrbitComponent->ZoomSensitivity = V; } }
        }));
        AddRow(MakeSliderRow(TEXT("Smoothing"), 1.0f, 10.0f, S->EarthOrbitPositionInterpSpeed, [this, S](float V)
        {
            S->EarthOrbitPositionInterpSpeed = V;
            if (ATurboTwinCameraPawn* P = ResolvePawn()) { if (P->EarthOrbitComponent) { P->EarthOrbitComponent->PositionInterpSpeed = V; } }
        }));
        break;

    case ETurboTwinCameraMode::ActorOrbit:
        AddRow(MakeSliderRow(TEXT("Rotation Sensitivity"), 0.1f, 5.0f, S->ActorOrbitInputSensitivity, [this, S](float V)
        {
            S->ActorOrbitInputSensitivity = V;
            if (ATurboTwinCameraPawn* P = ResolvePawn()) { if (P->ActorOrbitComponent) { P->ActorOrbitComponent->InputSensitivity = V; } }
        }));
        AddRow(MakeSliderRow(TEXT("Zoom Sensitivity"), 0.02f, 0.5f, S->ActorOrbitZoomSensitivity, [this, S](float V)
        {
            S->ActorOrbitZoomSensitivity = V;
            if (ATurboTwinCameraPawn* P = ResolvePawn()) { if (P->ActorOrbitComponent) { P->ActorOrbitComponent->ZoomSensitivity = V; } }
        }));
        AddRow(MakeSliderRow(TEXT("Smoothing"), 1.0f, 10.0f, S->ActorOrbitPositionInterpSpeed, [this, S](float V)
        {
            S->ActorOrbitPositionInterpSpeed = V;
            if (ATurboTwinCameraPawn* P = ResolvePawn()) { if (P->ActorOrbitComponent) { P->ActorOrbitComponent->PositionInterpSpeed = V; } }
        }));
        break;

    case ETurboTwinCameraMode::FreeOrbit:
        // Show-pivot-dot toggle (FreeOrbit only) — eye-icon style matching marker settings panel.
        SettingsColumn->AddSlot().AutoHeight().Padding(0, 3, 0, 10)
        [
            MakeEyeToggleRow(
                LOCTEXT("ShowPivotDot", "Pivot Dot"),
                S->bShowFreeOrbitPivotMarker,
                [this, S](bool bShow)
                {
                    S->bShowFreeOrbitPivotMarker = bShow;
                    if (ATurboTwinCameraPawn* P = ResolvePawn())
                    {
                        if (P->FreeOrbitComponent)
                        {
                            P->FreeOrbitComponent->SetPivotMarkerVisible(bShow);
                        }
                    }
                    SaveSettings();
                    RebuildSettingsColumn();
                })
        ];
        AddRow(MakeSliderRow(TEXT("Pan Sensitivity"), 0.1f, 5.0f, S->FreeOrbitPanSensitivity, [this, S](float V)
        {
            S->FreeOrbitPanSensitivity = V;
            if (ATurboTwinCameraPawn* P = ResolvePawn()) { if (P->FreeOrbitComponent) { P->FreeOrbitComponent->PanSensitivity = V; } }
        }));
        AddRow(MakeSliderRow(TEXT("Rotation Sensitivity"), 0.1f, 5.0f, S->FreeOrbitInputSensitivity, [this, S](float V)
        {
            S->FreeOrbitInputSensitivity = V;
            if (ATurboTwinCameraPawn* P = ResolvePawn()) { if (P->FreeOrbitComponent) { P->FreeOrbitComponent->InputSensitivity = V; } }
        }));
        AddRow(MakeSliderRow(TEXT("Zoom Sensitivity"), 0.02f, 0.5f, S->FreeOrbitZoomSensitivity, [this, S](float V)
        {
            S->FreeOrbitZoomSensitivity = V;
            if (ATurboTwinCameraPawn* P = ResolvePawn()) { if (P->FreeOrbitComponent) { P->FreeOrbitComponent->ZoomSensitivity = V; } }
        }));
        AddRow(MakeSliderRow(TEXT("Smoothing"), 1.0f, 10.0f, S->FreeOrbitPositionInterpSpeed, [this, S](float V)
        {
            S->FreeOrbitPositionInterpSpeed = V;
            if (ATurboTwinCameraPawn* P = ResolvePawn()) { if (P->FreeOrbitComponent) { P->FreeOrbitComponent->PositionInterpSpeed = V; } }
        }));
        break;

    case ETurboTwinCameraMode::FirstPerson:
        // Walk speed / gravity are read by the FP pawn at spawn — they persist + apply on next FP entry.
        AddRow(MakeSliderRow(TEXT("Walk Speed"), 100.0f, 2000.0f, S->FirstPersonWalkSpeed, [S](float V)
        {
            S->FirstPersonWalkSpeed = V;
        }, 0.01f, TEXT(" m/s")));
        AddRow(MakeSliderRow(TEXT("Look Sensitivity"), 0.1f, 5.0f, S->FreeLookMouseSensitivity, [this, S](float V)
        {
            S->FreeLookMouseSensitivity = V;
            if (ATurboTwinCameraController* C = ResolveController()) { C->MouseSensitivity = V; }
        }));
        AddRow(MakeSliderRow(TEXT("Gravity Scale"), 0.5f, 5.0f, S->FirstPersonGravityScale, [S](float V)
        {
            S->FirstPersonGravityScale = V;
        }));
        break;

    case ETurboTwinCameraMode::FlyTo:
    default:
        SettingsColumn->AddSlot().AutoHeight().Padding(0, 3)
        [
            SNew(STextBlock)
            .Text(LOCTEXT("FlyToNote", "Automated flight - controls disabled"))
            .ColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.7f, 0.7f)))
        ];
        break;
    }
}

TSharedRef<SWidget> UTurboTwinCameraPanelWidget::MakeSliderRow(const FString& Label, float Min, float Max, float Current, TFunction<void(float)> OnChanged, float DisplayScale, const FString& DisplaySuffix)
{
    const float Range = FMath::Max(Max - Min, KINDA_SMALL_NUMBER);
    const float InitNorm = FMath::Clamp((Current - Min) / Range, 0.0f, 1.0f);

    auto FormatValue = [DisplayScale, DisplaySuffix](float Real)
    {
        return FText::FromString(FString::Printf(TEXT("%.2f%s"), Real * DisplayScale, *DisplaySuffix));
    };

    TSharedRef<STextBlock> ValueText = SNew(STextBlock)
        .MinDesiredWidth(40.0f)
        .Justification(ETextJustify::Right)
        .ColorAndOpacity(Theme.TextPrimary)
        .Text(FormatValue(Current));

    return SNew(SVerticalBox)
        + SVerticalBox::Slot()
        .AutoHeight()
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot()
            .FillWidth(1.0f)
            .VAlign(VAlign_Center)
            .Padding(FMargin(0, 0, 0, 2))
            [
                SNew(STextBlock)
                .Text(FText::FromString(Label))
                .ColorAndOpacity(Theme.TextSecondary)
            ]
            + SHorizontalBox::Slot()
            .AutoWidth()
            .VAlign(VAlign_Center)
            [
                ValueText
            ]
        ]
        + SVerticalBox::Slot()
        .AutoHeight()
        [
            SNew(SSlider)
            .Style(&SliderStyle)
            .Value(InitNorm)
            .OnValueChanged_Lambda([Min, Range, OnChanged, ValueText, FormatValue](float NewNorm)
            {
                const float Real = Min + NewNorm * Range;
                ValueText->SetText(FormatValue(Real));
                OnChanged(Real);
            })
            .OnMouseCaptureEnd(FSimpleDelegate::CreateUObject(this, &UTurboTwinCameraPanelWidget::SaveSettings))
        ];
}

TSharedRef<SWidget> UTurboTwinCameraPanelWidget::MakeEyeToggleRow(const FText& Label, bool bVisible, TFunction<void(bool)> OnChanged)
{
    TSharedPtr<SCheckBox> CheckBox;

    CheckBox = SNew(SCheckBox)
        .Style(&ToggleButtonStyle)
        .Padding(0)
        .IsChecked(bVisible ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
        .OnCheckStateChanged_Lambda([OnChanged](ECheckBoxState NewState)
        {
            OnChanged(NewState == ECheckBoxState::Checked);
        });

    CheckBox->SetContent(
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot()
        .AutoWidth()
        .VAlign(VAlign_Center)
        [
            SNew(SImage)
            .Image(bVisible ? TurboTwinIcons::Action::Show() : TurboTwinIcons::Action::Hide())
            .ColorAndOpacity_Lambda([this, bVisible, CheckBox]()
            {
                FLinearColor BaseColor = bVisible ? Theme.PrimaryMain : Theme.TextSecondary;
                if (CheckBox.IsValid() && CheckBox->IsHovered())
                {
                    return BaseColor * 1.4f;
                }
                return BaseColor;
            })
        ]
        + SHorizontalBox::Slot()
        .FillWidth(1.0f)
        .VAlign(VAlign_Center)
        .Padding(FMargin(8, 0, 0, 0))
        [
            SNew(STextBlock)
            .Text(Label)
            .ColorAndOpacity(Theme.TextPrimary)
        ]
    );

    return CheckBox.ToSharedRef();
}

FReply UTurboTwinCameraPanelWidget::ResetModeToBaseline()
{
    UTurboTwinSettings* S = UTurboTwinSettings::Get();
    if (!S)
    {
        return FReply::Handled();
    }

    // Reset ONLY the currently-selected mode's settings to their baseline (UPROPERTY) defaults,
    // and push them into the live runtime objects so the change shows immediately.
    const ATurboTwinCameraController* CC = ResolveController();
    const ETurboTwinCameraMode Mode = CC ? CC->GetTurboTwinCameraMode() : ETurboTwinCameraMode::FreeLook;
    ATurboTwinCameraPawn* P = ResolvePawn();

    switch (Mode)
    {
    case ETurboTwinCameraMode::FreeLook:
        S->FreeLookBaseMoveSpeed = 2400.0f;
        S->FreeLookMouseSensitivity = 1.0f;
        S->FreeLookScrollMoveScale = 0.5f;
        if (ATurboTwinCameraController* C = ResolveController())
        {
            C->BaseMoveSpeed = S->FreeLookBaseMoveSpeed;
            C->MouseSensitivity = S->FreeLookMouseSensitivity;
            C->ScrollMoveScale = S->FreeLookScrollMoveScale;
        }
        break;

    case ETurboTwinCameraMode::EarthOrbit:
        S->EarthOrbitInputSensitivity = 1.0f;
        S->EarthOrbitZoomSensitivity = 0.15f;
        S->EarthOrbitPositionInterpSpeed = 3.0f;
        if (P && P->EarthOrbitComponent)
        {
            P->EarthOrbitComponent->InputSensitivity = 1.0f;
            P->EarthOrbitComponent->ZoomSensitivity = 0.15f;
            P->EarthOrbitComponent->PositionInterpSpeed = 3.0f;
        }
        break;

    case ETurboTwinCameraMode::ActorOrbit:
        S->ActorOrbitInputSensitivity = 1.0f;
        S->ActorOrbitZoomSensitivity = 0.15f;
        S->ActorOrbitPositionInterpSpeed = 3.0f;
        if (P && P->ActorOrbitComponent)
        {
            P->ActorOrbitComponent->InputSensitivity = 1.0f;
            P->ActorOrbitComponent->ZoomSensitivity = 0.15f;
            P->ActorOrbitComponent->PositionInterpSpeed = 3.0f;
        }
        break;

    case ETurboTwinCameraMode::FreeOrbit:
        S->FreeOrbitPanSensitivity = 1.0f;
        S->FreeOrbitInputSensitivity = 1.0f;
        S->FreeOrbitZoomSensitivity = 0.15f;
        S->FreeOrbitPositionInterpSpeed = 3.0f;
        S->bShowFreeOrbitPivotMarker = true;
        if (P && P->FreeOrbitComponent)
        {
            P->FreeOrbitComponent->PanSensitivity = 1.0f;
            P->FreeOrbitComponent->InputSensitivity = 1.0f;
            P->FreeOrbitComponent->ZoomSensitivity = 0.15f;
            P->FreeOrbitComponent->PositionInterpSpeed = 3.0f;
            P->FreeOrbitComponent->SetPivotMarkerVisible(true);
        }
        break;

    case ETurboTwinCameraMode::FirstPerson:
        S->FirstPersonWalkSpeed = 1200.0f;
        S->FreeLookMouseSensitivity = 1.0f;  // FP "Look sense" shares this field
        S->FirstPersonGravityScale = 2.5f;
        if (ATurboTwinCameraController* C = ResolveController())
        {
            C->MouseSensitivity = S->FreeLookMouseSensitivity;
        }
        break;

    case ETurboTwinCameraMode::FlyTo:
    default:
        break;  // no tunable settings for FlyTo
    }

    SaveSettings();
    RebuildSettingsColumn();  // snap sliders to the new values
    return FReply::Handled();
}

void UTurboTwinCameraPanelWidget::SaveSettings()
{
    // Snapshot the camera tunables into the per-user SaveGame slot. Project defaults
    // stay in UTurboTwinSettings / DefaultGame.ini; runtime tweaks never touch the ini
    // (a TryUpdateDefaultConfigFile here used to leak personal values into commits).
    if (UTurboTwinSubsystem* Subsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
    {
        Subsystem->SaveCameraSettingsOverlay();
    }
}

ATurboTwinCameraController* UTurboTwinCameraPanelWidget::ResolveController() const
{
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

ATurboTwinCameraPawn* UTurboTwinCameraPanelWidget::ResolvePawn() const
{
    if (ATurboTwinCameraController* CC = ResolveController())
    {
        return Cast<ATurboTwinCameraPawn>(CC->GetPawn());
    }
    return nullptr;
}

#undef LOCTEXT_NAMESPACE
