// Copyright 2026 Arvikasoft.

#include "UI/Markers/TurboTwinMarkerPanelWidget.h"
#include "UI/Styles/TurboTwinThemeLibrary.h"

#include "TurboTwinSubsystem.h"
#include "UI/Markers/MarkerDisplayState.h"
#include "Slate/STurboTwinDraggablePanel.h"
#include "Engine/Engine.h"
#include "Styles/TurboTwinIcons.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSegmentedControl.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "MarkerPanel"

UTurboTwinSubsystem* UTurboTwinMarkerPanelWidget::ResolveSubsystem() const
{
	return GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
}

void UTurboTwinMarkerPanelWidget::SetTheme(const FTurboTwinTheme& InTheme)
{
	Theme = InTheme;
	bHasOwnTheme = true;
	SynchronizeProperties();
}

void UTurboTwinMarkerPanelWidget::DebugSetGreenTheme()
{
	// Primary Green Palette (Accents)
	Theme.PrimaryMain = FLinearColor(FColor(0x22, 0xc5, 0x5e));   // #22c55e
	Theme.PrimaryLight = FLinearColor(FColor(0x4a, 0xde, 0x80));  // #4ade80
	Theme.PrimaryDark = FLinearColor(FColor(0x16, 0x65, 0x34));   // #166534
	
	// NEUTRAL Backgrounds
	Theme.BgDeepest = FLinearColor(FColor(0x06, 0x06, 0x08));
	Theme.BgDefault = FLinearColor(FColor(0x0d, 0x0d, 0x12));
	Theme.BgPaper = FLinearColor(FColor(0x12, 0x12, 0x18));
	Theme.BgElevated = FLinearColor(FColor(0x16, 0x16, 0x1e));
	Theme.BgHover = FLinearColor(FColor(0x1c, 0x1c, 0x26));
	Theme.BgActive = FLinearColor(FColor(0x0d, 0x0d, 0x12));
	
	Theme.TextPrimary = FLinearColor::White;
	Theme.TextSecondary = FLinearColor(FColor(0xa1, 0xa1, 0xaa));
	Theme.BorderDefault = FLinearColor(FColor(0x2d, 0x30, 0x38));
	
	SynchronizeProperties();
}

void UTurboTwinMarkerPanelWidget::SynchronizeProperties()
{
	Super::SynchronizeProperties();

	UpdateStyles();
	if (MyWidget.IsValid())
	{
		RebuildControls();
	}
}

void UTurboTwinMarkerPanelWidget::UpdateStyles()
{
	UTurboTwinThemeLibrary::Resolve(Theme, bHasOwnTheme);
	// Initialize button styles from theme or defaults
	PrimaryButtonStyle = Theme.PrimaryButtonStyle;
	SecondaryButtonStyle = Theme.SecondaryButtonStyle;

	FLinearColor CloseHoverColor = Theme.PrimaryMain;
	FLinearColor ClosePressedColor = Theme.PrimaryLight;

	auto ConfigureRoundedBrush = [](FSlateBrush& Brush, const FLinearColor& Color, float Radius)
	{
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Color);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Brush.OutlineSettings.CornerRadii = FVector4(Radius, Radius, Radius, Radius);
	};

	// If styles are "empty" (default constructed image with no resource), generate them from theme colors
	if (PrimaryButtonStyle.Normal.GetDrawType() == ESlateBrushDrawType::Image && PrimaryButtonStyle.Normal.GetResourceName() == NAME_None)
	{
		PrimaryButtonStyle = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
		ConfigureRoundedBrush(PrimaryButtonStyle.Normal, Theme.PrimaryMain, 4.0f);
		ConfigureRoundedBrush(PrimaryButtonStyle.Hovered, Theme.PrimaryLight, 4.0f);
		ConfigureRoundedBrush(PrimaryButtonStyle.Pressed, Theme.PrimaryDark, 4.0f);
		PrimaryButtonStyle.NormalForeground = FLinearColor::White;
		PrimaryButtonStyle.HoveredForeground = FLinearColor::White;
		PrimaryButtonStyle.PressedForeground = FLinearColor::White;

		// Default look for close button hover is white
		CloseHoverColor = FLinearColor::White;
		ClosePressedColor = FLinearColor::White;
	}

	if (SecondaryButtonStyle.Normal.GetDrawType() == ESlateBrushDrawType::Image && SecondaryButtonStyle.Normal.GetResourceName() == NAME_None)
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
	CloseButtonStyle.HoveredForeground = CloseHoverColor;
	CloseButtonStyle.PressedForeground = ClosePressedColor;

	// Setup the main panel brush with 6px radius
	ConfigureRoundedBrush(PanelBrush, Theme.BgDefault, 6.0f);

	// Setup transparent checkbox style for the eye toggles
	// Initialize with empty style to ensure no inherited images are visible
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
}

TSharedRef<SWidget> UTurboTwinMarkerPanelWidget::RebuildWidget()
{
	UpdateStyles();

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
					SNew(SVerticalBox)
					// Title
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0, 0, 24, 12) // Add right padding to title to clear absolute close button
					[
						SNew(STextBlock)
						.Text(LOCTEXT("MarkerPanelTitle", "Marker Settings"))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
						.ColorAndOpacity(Theme.TextPrimary)
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SBox)
						.MinDesiredWidth(220.0f)
						[
							SAssignNew(ControlsColumn, SVerticalBox)
						]
					]
				]
			]
			// Close button (Unicode cross) - Absolute Top-Right
			+ SOverlay::Slot()
			.HAlign(HAlign_Right)
			.VAlign(VAlign_Top)
			.Padding(FMargin(0, 0, 0, 0))
			[
				SNew(SButton)
				.OnClicked_UObject(this, &UTurboTwinMarkerPanelWidget::HandleClose)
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

	RebuildControls();

	return Built;
}

void UTurboTwinMarkerPanelWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	ControlsColumn.Reset();

	// Reset styles/brushes to free textures
	PrimaryButtonStyle = FButtonStyle();
	SecondaryButtonStyle = FButtonStyle();
	CloseButtonStyle = FButtonStyle();
}

FReply UTurboTwinMarkerPanelWidget::HandleClose()
{
	OnClosed.Broadcast();
	return FReply::Handled();
}

void UTurboTwinMarkerPanelWidget::RebuildControls()
{
	if (!ControlsColumn.IsValid()) return;
	ControlsColumn->ClearChildren();

	UTurboTwinSubsystem* Sub = ResolveSubsystem();
	if (!Sub)
	{
		ControlsColumn->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("NoSession", "No active session"))
			.ColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.7f, 0.7f)))
		];
		return;
	}

	const FMarkerDisplayState State = Sub->GetMarkerDisplayState();

	auto AddRow = [this](TSharedRef<SWidget> Row)
	{
		ControlsColumn->AddSlot().AutoHeight().Padding(0, 3)[Row];
	};

	auto AddSectionHeader = [this](const FText& Title, float TopPadding)
	{
		ControlsColumn->AddSlot().AutoHeight().Padding(0, TopPadding, 0, 2)
		[
			SNew(STextBlock)
			.Text(Title)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
			.ColorAndOpacity(Theme.TextSecondary)
		];
	};

	const bool bMarkersVisible = !State.bHideAllMarkers;

	AddSectionHeader(LOCTEXT("MarkersSection", "MARKERS"), 0);

	// Sub is an engine subsystem (stable lifetime), so capturing the resolved
	// pointer in the control callbacks is safe and avoids re-resolving it.
	AddRow(MakeEyeToggleRow(LOCTEXT("Markers", "Icons"), bMarkersVisible, true,
		[this, Sub](bool bVisible)
		{
			Sub->SetHideAllMarkers(!bVisible);
			// When markers turn OFF, labels must turn OFF.
			// When markers turn ON, labels must turn ON.
			Sub->SetHideMarkerLabels(!bVisible);
			RebuildControls();
		}));

	AddRow(MakeEyeToggleRow(LOCTEXT("Labels", "Labels"), !State.bHideLabels, bMarkersVisible,
		[this, Sub](bool bVisible) { Sub->SetHideMarkerLabels(!bVisible); RebuildControls(); }));

	// Distance Scale with extra top padding
	ControlsColumn->AddSlot().AutoHeight().Padding(0, 10, 0, 3)
	[
		MakeSliderRow(LOCTEXT("DistanceScale", "Distance Scale"), 0.1f, 5.0f, State.DistanceScale,
			[Sub](float V) { Sub->SetMarkerDistanceScale(V); })
	];

	// "Hide markers behind": same three choices, labels and tooltips as the web
	// viewer's visibility panel (ViewerVisibilityPanel.tsx). Greys out with the markers.
	ControlsColumn->AddSlot().AutoHeight().Padding(0, 10, 0, 3)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(FMargin(0, 0, 0, 2))
		[
			SNew(STextBlock)
			.Text(LOCTEXT("HideMarkersBehind", "Hide markers behind"))
			.ColorAndOpacity(Theme.TextSecondary)
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SSegmentedControl<EMarkerOcclusionMode>)
			.IsEnabled(bMarkersVisible)
			.Value(State.OcclusionMode)
			.OnValueChanged_Lambda([Sub](EMarkerOcclusionMode Mode) { Sub->SetMarkerOcclusionMode(Mode); })
			+ SSegmentedControl<EMarkerOcclusionMode>::Slot(EMarkerOcclusionMode::None)
			.Text(LOCTEXT("OcclusionNothing", "Nothing"))
			.ToolTip(LOCTEXT("OcclusionNothingTip", "Markers always draw on top"))
			+ SSegmentedControl<EMarkerOcclusionMode>::Slot(EMarkerOcclusionMode::Terrain)
			.Text(LOCTEXT("OcclusionTerrain", "Terrain"))
			.ToolTip(LOCTEXT("OcclusionTerrainTip", "The terrain hides markers behind it; buildings and twins do not"))
			+ SSegmentedControl<EMarkerOcclusionMode>::Slot(EMarkerOcclusionMode::All)
			.Text(LOCTEXT("OcclusionEverything", "Everything"))
			.ToolTip(LOCTEXT("OcclusionEverythingTip", "Anything in front of a marker hides it"))
		]
	];

	// Twins' GeoJSON geometry (points, lines, areas). Independent of the marker
	// toggle: roads/areas are useful without icons.
	AddSectionHeader(LOCTEXT("GeometrySection", "TWIN GEOMETRY"), 14);
	AddRow(MakeEyeToggleRow(LOCTEXT("Geospatial", "Shapes"), !State.bHideGeospatial, true,
		[this, Sub](bool bVisible) { Sub->SetHideGeospatial(!bVisible); RebuildControls(); }));

	// Reset to defaults — always present.
	ControlsColumn->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0, 12, 0, 0)
	[
		SNew(SButton)
		.ButtonStyle(&SecondaryButtonStyle)
		.OnClicked(FOnClicked::CreateUObject(this, &UTurboTwinMarkerPanelWidget::HandleReset))
		[
			SNew(STextBlock)
			.Text(LOCTEXT("Reset", "Reset"))
			.Margin(FMargin(0, 1))
		]
	];
}

FReply UTurboTwinMarkerPanelWidget::HandleReset()
{
	if (UTurboTwinSubsystem* Sub = ResolveSubsystem())
	{
		// Default-constructed state = everything shown, scale 1.0, markers hidden
		// behind everything. One apply + one save.
		Sub->SetMarkerDisplayState(FMarkerDisplayState());
	}
	// Refresh the controls so the checkboxes/slider reflect the reset values.
	RebuildControls();
	return FReply::Handled();
}

TSharedRef<SWidget> UTurboTwinMarkerPanelWidget::MakeEyeToggleRow(const FText& Label, bool bVisible, bool bRowEnabled, TFunction<void(bool)> OnChanged)
{
	TSharedPtr<SCheckBox> CheckBox;

	CheckBox = SNew(SCheckBox)
		.Style(&ToggleButtonStyle)
		.Padding(0)
		.IsEnabled(bRowEnabled)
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
			.ColorAndOpacity_Lambda([this, bVisible, bRowEnabled, CheckBox]()
			{
				if (!bRowEnabled)
				{
					return Theme.TextSecondary * 0.5f; // Dim when disabled
				}

				FLinearColor BaseColor = bVisible ? Theme.PrimaryMain : Theme.TextSecondary;
				if (CheckBox.IsValid() && CheckBox->IsHovered())
				{
					// Lighten noticeably when hovered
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
			.ColorAndOpacity_Lambda([this, bRowEnabled]()
			{
				return bRowEnabled ? Theme.TextPrimary : Theme.TextSecondary * 0.6f;
			})
		]
	);

	return CheckBox.ToSharedRef();
}

TSharedRef<SWidget> UTurboTwinMarkerPanelWidget::MakeSliderRow(const FText& Label, float Min, float Max, float Current, TFunction<void(float)> OnChanged)
{
	const float Range = FMath::Max(Max - Min, KINDA_SMALL_NUMBER);
	const float InitNorm = FMath::Clamp((Current - Min) / Range, 0.0f, 1.0f);

	TSharedRef<STextBlock> ValueText = SNew(STextBlock)
		.MinDesiredWidth(40.0f)
		.Justification(ETextJustify::Right)
		.ColorAndOpacity(Theme.TextPrimary)
		.Text(FText::FromString(FString::Printf(TEXT("%.2f"), Current)));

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
				.Text(Label)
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
			.OnValueChanged_Lambda([Min, Range, OnChanged, ValueText](float NewNorm)
			{
				const float Real = Min + NewNorm * Range;
				ValueText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), Real)));
				OnChanged(Real);
			})
		];
}

#undef LOCTEXT_NAMESPACE
