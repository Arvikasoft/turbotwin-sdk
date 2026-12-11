// Copyright 2026 Arvikasoft.

#include "UI/Camera/TurboTwinCameraInputMapping.h"

#include "Camera/TurboTwinCameraController.h"
#include "UI/Widgets/TurboTwinControlsWidget.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Styling/CoreStyle.h"

TSharedRef<SWidget> UTurboTwinCameraInputMappingWidget::RebuildWidget()
{
    // Content only — heading + the Action/Keys rows. The host (e.g. the camera panel)
    // provides any toggle / border. Self-refreshes on camera mode change.
    TSharedRef<SWidget> Built =
        SNew(SVerticalBox)
        + SVerticalBox::Slot()
        .AutoHeight()
        .Padding(0, 0, 0, 6)
        [
            SAssignNew(ModeHeading, STextBlock)
                .Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
                .ColorAndOpacity(FSlateColor(FLinearColor::White))
        ]
        + SVerticalBox::Slot()
        .AutoHeight()
        [
            SAssignNew(ControlsList, SVerticalBox)
        ];

    if (ATurboTwinCameraController* CC = ResolveCameraController())
    {
        CC->OnCameraModeChanged.AddUniqueDynamic(this, &UTurboTwinCameraInputMappingWidget::HandleCameraModeChanged);
    }

    RefreshControls();

    return Built;
}

void UTurboTwinCameraInputMappingWidget::ReleaseSlateResources(bool bReleaseChildren)
{
    if (ATurboTwinCameraController* CC = ResolveCameraController())
    {
        CC->OnCameraModeChanged.RemoveDynamic(this, &UTurboTwinCameraInputMappingWidget::HandleCameraModeChanged);
    }

    ControlsList.Reset();
    ModeHeading.Reset();

    Super::ReleaseSlateResources(bReleaseChildren);
}

void UTurboTwinCameraInputMappingWidget::HandleCameraModeChanged(ETurboTwinCameraMode /*OldMode*/, ETurboTwinCameraMode /*NewMode*/)
{
    RefreshControls();
}

void UTurboTwinCameraInputMappingWidget::SetColors(const FLinearColor& InLabelColor, const FLinearColor& InKeyColor)
{
    LabelColor = InLabelColor;
    KeyColor = InKeyColor;
    RefreshControls();
}

void UTurboTwinCameraInputMappingWidget::RefreshControls()
{
    if (!ControlsList.IsValid())
    {
        return;
    }

    const ATurboTwinCameraController* CC = ResolveCameraController();
    const ETurboTwinCameraMode Mode = CC ? CC->GetTurboTwinCameraMode() : ETurboTwinCameraMode::FreeLook;

    if (ModeHeading.IsValid())
    {
        ModeHeading->SetText(FText::FromString(ModeToString(Mode)));
    }

    const TArray<TPair<FString, FString>> Rows = UTurboTwinControlsWidget::GetCameraControlRows(Mode);

    // Label column width differs by mode — FreeOrbit and FirstPerson labels are short, so use a smaller reservation.
    const float LabelMinWidth = (Mode == ETurboTwinCameraMode::FreeOrbit || Mode == ETurboTwinCameraMode::FirstPerson) ? 100.0f : 140.0f;

    ControlsList->ClearChildren();
    for (const TPair<FString, FString>& Row : Rows)
    {
        ControlsList->AddSlot()
            .AutoHeight()
            .Padding(0, 3)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot()
                .AutoWidth()
                [
                    SNew(SBox)
                        .MinDesiredWidth(LabelMinWidth)
                        [
                            SNew(STextBlock)
                                .Text(FText::FromString(Row.Key))
                                .ColorAndOpacity(FSlateColor(LabelColor))
                        ]
                ]
                + SHorizontalBox::Slot()
                .FillWidth(1.0f)
                [
                    SNew(STextBlock)
                        .Text(FText::FromString(Row.Value))
                        .ColorAndOpacity(FSlateColor(KeyColor))
                ]
            ];
    }
}

ATurboTwinCameraController* UTurboTwinCameraInputMappingWidget::ResolveCameraController() const
{
    // UWidget::GetWorld() walks the outer chain; for NewObject(GetTransientPackage())
    // it can return null, so fall back to the engine's current play world.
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

FString UTurboTwinCameraInputMappingWidget::ModeToString(ETurboTwinCameraMode Mode)
{
    switch (Mode)
    {
    case ETurboTwinCameraMode::FreeLook:    return TEXT("Free Look");
    case ETurboTwinCameraMode::FlyTo:       return TEXT("Fly To");
    case ETurboTwinCameraMode::EarthOrbit:  return TEXT("Earth Orbit");
    case ETurboTwinCameraMode::ActorOrbit:  return TEXT("Actor Orbit");
    case ETurboTwinCameraMode::FreeOrbit:   return TEXT("Free Orbit");
    case ETurboTwinCameraMode::FirstPerson: return TEXT("First Person");
    default:                                return TEXT("Unknown");
    }
}
