// Copyright 2026 Arvikasoft.
#include "UI/Widgets/TurboTwinHudOptionsWidget.h"
#include "UI/Styles/TurboTwinThemeLibrary.h"
#include "UI/Surfaces/TurboTwinSurfaceLayersPanelWidget.h"
#include "UI/SavedViews/TurboTwinSavedViewsPanelWidget.h"
#include "UI/Widgets/ClusterExpandedGridWidget.h"
#include "Camera/TurboTwinCameraController.h"
#include "TurboTwinSubsystem.h"
#include "TwinActor.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "UI/TurboTwinUIVisibilitySubsystem.h"
#include "UI/TurboTwinSystemMenuSubsystem.h"
#include "Engine/LocalPlayer.h"
#include "GenericUtilityFunctions.h"
#include "Engine/World.h"
#include "UI/Widgets/TurboTwinHudTriggerButtonWidget.h"
#include "UI/TurboTwinBugReportHook.h"
#include "Styles/TurboTwinIcons.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"

namespace
{
	/** The first local player's system menu. Prefixed: unity builds merge this module's .cpps. */
	UTurboTwinSystemMenuSubsystem* HudOptionsSystemMenu(const UWorld* World)
	{
		return ULocalPlayer::GetSubsystemFromController<UTurboTwinSystemMenuSubsystem>(World ? World->GetFirstPlayerController() : nullptr);
	}
}

UTurboTwinHudOptionsWidget::UTurboTwinHudOptionsWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UTurboTwinHudOptionsWidget::SetTheme(const FTurboTwinTheme& InTheme)
{
	Theme = InTheme;
	bHasOwnTheme = true;
	SynchronizeProperties();
}

void UTurboTwinHudOptionsWidget::DebugSetGreenTheme()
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
	bHasOwnTheme = true;
	
	SynchronizeProperties();
}

void UTurboTwinHudOptionsWidget::UpdateStyles()
{
	UTurboTwinThemeLibrary::Resolve(Theme, bHasOwnTheme);
	HamburgerBrush = TurboTwinIcons::Sized(TurboTwinIcons::Action::Menu(), FVector2D(24.0f, 24.0f));

	auto ConfigureBrush = [](FSlateBrush& Brush, const FLinearColor& Color, const FLinearColor& OutlineColor, float OutlineWidth)
	{
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Color);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Brush.OutlineSettings.CornerRadii = FVector4(8.0f, 8.0f, 8.0f, 8.0f);
		Brush.OutlineSettings.Color = FSlateColor(OutlineColor);
		Brush.OutlineSettings.Width = OutlineWidth;
	};

	const FLinearColor NormalBg = FLinearColor::Transparent;
	const FLinearColor HoveredBg = Theme.BgElevated; // Use BgElevated for hover background
	const FLinearColor PressedBg = Theme.BgElevated; // Use BgElevated for active background
	const FLinearColor OutlineColor = Theme.BorderDefault;

	// Collapsed state: transparent outline
	CollapsedButtonStyle = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton");
	ConfigureBrush(CollapsedButtonStyle.Normal, NormalBg, FLinearColor::Transparent, 0.0f);
	ConfigureBrush(CollapsedButtonStyle.Hovered, HoveredBg, FLinearColor::Transparent, 0.0f);
	ConfigureBrush(CollapsedButtonStyle.Pressed, PressedBg, FLinearColor::Transparent, 0.0f);

	// Expanded state: themed outline
	ExpandedButtonStyle = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton");
	ConfigureBrush(ExpandedButtonStyle.Normal, PressedBg, OutlineColor, 1.0f);
	ConfigureBrush(ExpandedButtonStyle.Hovered, HoveredBg, OutlineColor, 1.0f);
	ConfigureBrush(ExpandedButtonStyle.Pressed, PressedBg, OutlineColor, 1.0f);

	// Quick camera button: low-opacity round chip, firmer on hover (webclient camera shortcut).
	CameraQuickButtonStyle = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton");
	auto ConfigureChip = [](FSlateBrush& Brush, FLinearColor Color, float Alpha)
	{
		Color.A = Alpha;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Color);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
		Brush.OutlineSettings.Width = 0.0f;
	};
	ConfigureChip(CameraQuickButtonStyle.Normal, Theme.BgElevated, 0.45f);
	ConfigureChip(CameraQuickButtonStyle.Hovered, Theme.BgElevated, 0.85f);
	ConfigureChip(CameraQuickButtonStyle.Pressed, Theme.BgElevated, 0.95f);

	MenuBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	MenuBrush.TintColor = FSlateColor(Theme.BgElevated); // Use BgElevated for menu background
	MenuBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	MenuBrush.OutlineSettings.CornerRadii = FVector4(8.0f, 8.0f, 8.0f, 8.0f);
	MenuBrush.OutlineSettings.Color = FSlateColor(OutlineColor);
	MenuBrush.OutlineSettings.Width = 1.0f;

	// The system menu opens from Escape too, so it takes the rail's theme up front, not on click.
	if (UTurboTwinSystemMenuSubsystem* SystemMenu = HudOptionsSystemMenu(GetWorld()))
	{
		SystemMenu->Theme = Theme;
	}
}


TSharedRef<SWidget> UTurboTwinHudOptionsWidget::RebuildWidget()
{
	InitializeMenu();
	UpdateStyles();

	HamburgerButton = SNew(SButton)
		.OnClicked_UObject(this, &UTurboTwinHudOptionsWidget::HandleToggle)
		.ButtonStyle(bExpanded ? &ExpandedButtonStyle : &CollapsedButtonStyle)
		.ContentPadding(FMargin(6))
		[
			SNew(SBox)
			.WidthOverride(24.0f)
			.HeightOverride(24.0f)
			[
				SNew(SImage)
				.Image(&HamburgerBrush)
				.ColorAndOpacity_Lambda([this]()
				{
					if (HamburgerButton.IsValid() && HamburgerButton->IsHovered())
					{
						return Theme.PrimaryLight; // Icon turns PrimaryLight on hover
					}
					return bExpanded ? Theme.PrimaryLight : FLinearColor::White;
				})
			]
		];

	CameraQuickButton = SNew(SButton)
		.OnClicked_UObject(this, &UTurboTwinHudOptionsWidget::HandleCameraQuickClicked)
		.ButtonStyle(&CameraQuickButtonStyle)
		.ContentPadding(FMargin(6))
		.ToolTipText(NSLOCTEXT("CameraPanel", "CameraQuickTooltip", "Camera mode"))
		// Collapsed while the rail is open (its camera trigger is right there) and when the
		// host runs no TurboTwin camera controller (nothing to show).
		.Visibility_Lambda([this]()
		{
			return !bExpanded && GetCameraModeIcon() ? EVisibility::Visible : EVisibility::Collapsed;
		})
		[
			SNew(SBox)
			.WidthOverride(24.0f)
			.HeightOverride(24.0f)
			[
				SNew(SImage)
				.Image_Lambda([this]() { return GetCameraModeIcon(); })
				.ColorAndOpacity_Lambda([this]()
				{
					const FLinearColor Rest = CameraQuickButton.IsValid() && CameraQuickButton->IsHovered()
						? Theme.PrimaryLight
						: FLinearColor(1.0f, 1.0f, 1.0f, 0.8f);
					// A remote command (an orientation step, a guide) switched the mode: pulse
					// orange for three seconds, twice a second, starting at full orange.
					const UWorld* World = GetWorld();
					const ATurboTwinCameraController* CC = World ? Cast<ATurboTwinCameraController>(World->GetFirstPlayerController()) : nullptr;
					const double Since = CC ? CC->GetSecondsSinceCommandedModeChange() : 3.0;
					if (Since < 3.0)
					{
						const float Pulse = 0.5f + 0.5f * FMath::Cos(static_cast<float>(Since) * 4.0f * UE_PI);
						return FMath::Lerp(Rest, FLinearColor(FColor(0xff, 0x98, 0x00)), Pulse);
					}
					return Rest;
				})
			]
		];

	ContentColumn = SNew(SVerticalBox);

	auto AddTrigger = [this](UTurboTwinHudTriggerButtonWidget* Trigger)
	{
		if (Trigger)
		{
			Trigger->SetTheme(Theme);
			ContentColumn->AddSlot()
				.AutoHeight()
				.HAlign(HAlign_Right)
				.Padding(FMargin(4.0f, 4.0f, 4.0f, 0.0f))
				[
					Trigger->TakeWidget()
				];
		}
	};

	AddTrigger(MenuTrigger);
	AddTrigger(SearchTrigger);
	AddTrigger(BugReportTrigger);
	AddTrigger(CameraTrigger);
	AddTrigger(SavedViewsTrigger);
	AddTrigger(MarkerTrigger);
	AddTrigger(LayersTrigger);

	return SAssignNew(RootBorder, SBorder)
		.BorderImage(FAppStyle::Get().GetBrush("NoBrush"))
		.Padding(0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Right)
			[
				HamburgerButton.ToSharedRef()
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Right)
			.Padding(0, 6, 0, 0)
			[
				CameraQuickButton.ToSharedRef()
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Right)
			.Padding(0, 2, 0, 0) // Separation from button
			[
				SAssignNew(CollapsibleContent, SBox)
				.Visibility(bExpanded ? EVisibility::Visible : EVisibility::Collapsed)
				[
					SNew(SBorder)
					.BorderImage(&MenuBrush)
					.Padding(FMargin(0.0f, 0.0f, 0.0f, 4.0f))
					[
						ContentColumn.ToSharedRef()
					]
				]
			]
		];
}

void UTurboTwinHudOptionsWidget::SynchronizeProperties()
{
	Super::SynchronizeProperties();
	
	UpdateStyles();
	
	if (HamburgerButton.IsValid())
	{
		HamburgerButton->SetButtonStyle(bExpanded ? &ExpandedButtonStyle : &CollapsedButtonStyle);
	}

	if (BugReportTrigger) BugReportTrigger->SetTheme(Theme);
	if (CameraTrigger) CameraTrigger->SetTheme(Theme);
	if (MarkerTrigger) MarkerTrigger->SetTheme(Theme);
}

void UTurboTwinHudOptionsWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	RootBorder.Reset();
	HamburgerButton.Reset();
	CameraQuickButton.Reset();
	CollapsibleContent.Reset();
	ContentColumn.Reset();

	// The layers panel is its OWN viewport widget, so it does not come down with
	// this widget's Slate tree. Left behind it outlives the HUD, and whatever
	// still points at it is torn down later against a freed owner.
	if (LayersPanelContainer.IsValid())
	{
		UGenericUtilityFunctions::RemoveFromViewport(LayersPanelContainer);
		LayersPanelContainer.Reset();
	}
	if (LayersPanelWidget)
	{
		LayersPanelWidget->OnClosed.RemoveDynamic(this, &UTurboTwinHudOptionsWidget::HandleLayersPanelClosed);
		LayersPanelWidget->ReleaseSlateResources(true);
		LayersPanelWidget = nullptr;
	}

	// Same for the search panel and the saved views panel: their own viewport widgets.
	CloseSearchPanel();
	UTurboTwinSavedViewsPanelWidget* SavedViewsPanel = SavedViewsPanelWidget;
	CloseSavedViewsPanel();
	if (SavedViewsPanel)
	{
		SavedViewsPanel->ReleaseSlateResources(true);
	}

	SearchTrigger = nullptr;
	BugReportTrigger = nullptr;
	CameraTrigger = nullptr;
	MarkerTrigger = nullptr;
	LayersTrigger = nullptr;
	SavedViewsTrigger = nullptr;
	MenuTrigger = nullptr;
}

void UTurboTwinHudOptionsWidget::InitializeMenu()
{
	// Only builds with the TurboTwinBugReport module can report bugs.
	if (!BugReportTrigger && FTurboTwinBugReportHook::Open.IsBound())
	{
		BugReportTrigger = NewObject<UTurboTwinHudTriggerButtonWidget>(this);
		BugReportTrigger->Configure(*TurboTwinIcons::Action::ReportBug(), NSLOCTEXT("BugReport", "TriggerButtonTooltip", "Report Bug"));
	}

	if (!CameraTrigger)
	{
		CameraTrigger = NewObject<UTurboTwinHudTriggerButtonWidget>(this);
		CameraTrigger->Configure(*TurboTwinIcons::View::Camera(), NSLOCTEXT("CameraPanel", "CameraPanelTooltip", "Camera Controls"));
	}

	if (!MarkerTrigger)
	{
		MarkerTrigger = NewObject<UTurboTwinHudTriggerButtonWidget>(this);
		MarkerTrigger->Configure(*TurboTwinIcons::Content::Location(), NSLOCTEXT("MarkerPanel", "MarkerPanelTooltip", "Marker Settings"));
	}

	if (!LayersTrigger)
	{
		LayersTrigger = NewObject<UTurboTwinHudTriggerButtonWidget>(this);
		LayersTrigger->Configure(*TurboTwinIcons::Action::Layers(),
			NSLOCTEXT("SurfaceLayers", "LayersPanelTooltip", "Terrain Layers"));
		// Bind HERE, not in a host HUD — see ToggleLayersPanel.
		LayersTrigger->OnClicked.AddUniqueDynamic(this, &UTurboTwinHudOptionsWidget::HandleLayersTriggerClicked);
	}

	if (!SavedViewsTrigger)
	{
		SavedViewsTrigger = NewObject<UTurboTwinHudTriggerButtonWidget>(this);
		SavedViewsTrigger->Configure(*TurboTwinIcons::Content::SavedView(), NSLOCTEXT("SavedViewsPanel", "SavedViewsTooltip", "Saved Views"));
		SavedViewsTrigger->OnClicked.AddUniqueDynamic(this, &UTurboTwinHudOptionsWidget::HandleSavedViewsTriggerClicked);
	}

	if (!SearchTrigger)
	{
		SearchTrigger = NewObject<UTurboTwinHudTriggerButtonWidget>(this);
		SearchTrigger->Configure(*TurboTwinIcons::Action::Search(), NSLOCTEXT("TwinSearch", "SearchPanelTooltip", "Search Twins"));
		SearchTrigger->OnClicked.AddUniqueDynamic(this, &UTurboTwinHudOptionsWidget::HandleSearchTriggerClicked);
	}

	if (!MenuTrigger)
	{
		MenuTrigger = NewObject<UTurboTwinHudTriggerButtonWidget>(this);
		MenuTrigger->Configure(*TurboTwinIcons::Action::Settings(), NSLOCTEXT("SystemMenu", "MenuTriggerTooltip", "Menu (Esc)"));
		MenuTrigger->OnClicked.AddUniqueDynamic(this, &UTurboTwinHudOptionsWidget::HandleMenuTriggerClicked);
	}
}

void UTurboTwinHudOptionsWidget::HandleSearchTriggerClicked()
{
	ToggleSearchPanel();
}

void UTurboTwinHudOptionsWidget::HandleMenuTriggerClicked()
{
	// The trigger already closed the other panels. No active state on it: the open menu
	// covers the whole viewport, rail included.
	if (UTurboTwinSystemMenuSubsystem* SystemMenu = HudOptionsSystemMenu(GetWorld()))
	{
		SystemMenu->Toggle();
	}
}

void UTurboTwinHudOptionsWidget::CloseSearchPanel()
{
	if (SearchPanelContainer.IsValid())
	{
		if (UWorld* World = GetWorld())
		{
			if (UTurboTwinUIVisibilitySubsystem* UIVis = World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>())
			{
				UIVis->UnregisterViewportWidget(SearchPanelContainer);
			}
		}
		UGenericUtilityFunctions::RemoveFromViewport(SearchPanelContainer);
		SearchPanelContainer.Reset();
	}
	SearchPanelWidget = nullptr;

	if (SearchTrigger)
	{
		SearchTrigger->SetIsActive(false);
	}
}

void UTurboTwinHudOptionsWidget::ToggleSearchPanel()
{
	if (SearchPanelContainer.IsValid())
	{
		CloseSearchPanel();
		return;
	}

	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}

	CloseOtherPanels(SearchTrigger);

	SearchPanelWidget = CreateWidget<UClusterExpandedGridWidget>(PC, UClusterExpandedGridWidget::StaticClass());
	SearchPanelWidget->PopulateFromAllTwins();
	// One click picks the twin (details open via the active tool) and closes the search.
	SearchPanelWidget->OnTwinPicked.BindUObject(this, &UTurboTwinHudOptionsWidget::CloseSearchPanel);
	SearchPanelContainer = UGenericUtilityFunctions::AddToViewport(
		SearchPanelWidget->TakeWidget(),
		EHorizontalAlignment::HAlign_Right,
		EVerticalAlignment::VAlign_Top,
		FMargin(0, 50, 70, 0));

	if (SearchPanelContainer.IsValid())
	{
		if (UTurboTwinUIVisibilitySubsystem* UIVis = World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>())
		{
			UIVis->RegisterViewportWidget(SearchPanelContainer);
		}
	}

	SearchTrigger->SetIsActive(SearchPanelContainer.IsValid());
}

void UTurboTwinHudOptionsWidget::SetBugReportActive(bool bActive) { if (BugReportTrigger) BugReportTrigger->SetIsActive(bActive); }
void UTurboTwinHudOptionsWidget::SetCameraControlsActive(bool bActive) { if (CameraTrigger) CameraTrigger->SetIsActive(bActive); }
void UTurboTwinHudOptionsWidget::SetMarkersActive(bool bActive) { if (MarkerTrigger) MarkerTrigger->SetIsActive(bActive); }
void UTurboTwinHudOptionsWidget::SetLayersActive(bool bActive) { if (LayersTrigger) LayersTrigger->SetIsActive(bActive); }

void UTurboTwinHudOptionsWidget::HandleLayersTriggerClicked()
{
	ToggleLayersPanel();
}

void UTurboTwinHudOptionsWidget::HandleLayersPanelClosed()
{
	// The panel's own ✕ — same teardown as clicking the rail icon again.
	if (LayersPanelContainer.IsValid())
	{
		ToggleLayersPanel();
	}
}

void UTurboTwinHudOptionsWidget::CloseOtherPanels(UTurboTwinHudTriggerButtonWidget* Keep)
{
	if (Keep != LayersTrigger)
	{
		CloseLayersPanel();
	}
	if (Keep != SearchTrigger)
	{
		CloseSearchPanel();
	}
	if (Keep != SavedViewsTrigger)
	{
		CloseSavedViewsPanel();
	}
	if (Keep != MenuTrigger)
	{
		if (UTurboTwinSystemMenuSubsystem* SystemMenu = HudOptionsSystemMenu(GetWorld()))
		{
			SystemMenu->Close();
		}
	}

	UTurboTwinHudTriggerButtonWidget* HostOwned[] = { CameraTrigger, MarkerTrigger };
	for (UTurboTwinHudTriggerButtonWidget* Trigger : HostOwned)
	{
		if (Trigger && Trigger != Keep && Trigger->IsActive())
		{
			Trigger->OnClicked.Broadcast();
		}
	}
}

void UTurboTwinHudOptionsWidget::CloseLayersPanel()
{
	if (!LayersPanelContainer.IsValid())
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		if (UTurboTwinUIVisibilitySubsystem* UIVis = World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>())
		{
			UIVis->UnregisterViewportWidget(LayersPanelContainer);
		}
	}
	UGenericUtilityFunctions::RemoveFromViewport(LayersPanelContainer);
	LayersPanelContainer.Reset();
	if (LayersPanelWidget)
	{
		LayersPanelWidget->OnClosed.RemoveDynamic(this, &UTurboTwinHudOptionsWidget::HandleLayersPanelClosed);
		LayersPanelWidget = nullptr;
	}

	SetLayersActive(false);
}

void UTurboTwinHudOptionsWidget::ToggleLayersPanel()
{
	UWorld* World = GetWorld();

	if (LayersPanelContainer.IsValid())
	{
		CloseLayersPanel();
	}
	else
	{
		CloseOtherPanels(LayersTrigger);

		// Themed panel, same chrome/placement as the camera and marker panels.
		LayersPanelWidget = NewObject<UTurboTwinSurfaceLayersPanelWidget>(this);
		LayersPanelWidget->SetTheme(Theme);
		LayersPanelWidget->OnClosed.AddUniqueDynamic(this, &UTurboTwinHudOptionsWidget::HandleLayersPanelClosed);
		LayersPanelContainer = UGenericUtilityFunctions::AddToViewport(
			LayersPanelWidget->TakeWidget(),
			EHorizontalAlignment::HAlign_Right,
			EVerticalAlignment::VAlign_Top,
			FMargin(0, 50, 70, 0));

		if (World && LayersPanelContainer.IsValid())
		{
			if (UTurboTwinUIVisibilitySubsystem* UIVis = World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>())
			{
				UIVis->RegisterViewportWidget(LayersPanelContainer);
			}
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[Surfaces] terrain layers panel %s"),
		LayersPanelContainer.IsValid() ? TEXT("opened") : TEXT("closed"));

	SetLayersActive(LayersPanelContainer.IsValid());
}

void UTurboTwinHudOptionsWidget::HandleSavedViewsTriggerClicked()
{
	ToggleSavedViewsPanel();
}

void UTurboTwinHudOptionsWidget::HandleSavedViewsPanelClosed()
{
	CloseSavedViewsPanel();
}

void UTurboTwinHudOptionsWidget::CloseSavedViewsPanel()
{
	// A copy of the Layers panel open/close pair: keep the two in step, as no shared
	// helper holds them yet.
	if (SavedViewsPanelContainer.IsValid())
	{
		if (UWorld* World = GetWorld())
		{
			if (UTurboTwinUIVisibilitySubsystem* UIVis = World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>())
			{
				UIVis->UnregisterViewportWidget(SavedViewsPanelContainer);
			}
		}
		UGenericUtilityFunctions::RemoveFromViewport(SavedViewsPanelContainer);
		SavedViewsPanelContainer.Reset();
	}
	if (SavedViewsPanelWidget)
	{
		SavedViewsPanelWidget->OnClosed.RemoveDynamic(this, &UTurboTwinHudOptionsWidget::HandleSavedViewsPanelClosed);
		SavedViewsPanelWidget = nullptr;
	}
	if (SavedViewsTrigger)
	{
		SavedViewsTrigger->SetIsActive(false);
	}
}

void UTurboTwinHudOptionsWidget::ToggleSavedViewsPanel()
{
	if (SavedViewsPanelContainer.IsValid())
	{
		CloseSavedViewsPanel();
		return;
	}

	CloseOtherPanels(SavedViewsTrigger);

	SavedViewsPanelWidget = NewObject<UTurboTwinSavedViewsPanelWidget>(this);
	SavedViewsPanelWidget->SetTheme(Theme);
	SavedViewsPanelWidget->OnClosed.AddUniqueDynamic(this, &UTurboTwinHudOptionsWidget::HandleSavedViewsPanelClosed);
	SavedViewsPanelContainer = UGenericUtilityFunctions::AddToViewport(
		SavedViewsPanelWidget->TakeWidget(),
		EHorizontalAlignment::HAlign_Right,
		EVerticalAlignment::VAlign_Top,
		FMargin(0, 50, 70, 0));

	UWorld* World = GetWorld();
	if (World && SavedViewsPanelContainer.IsValid())
	{
		if (UTurboTwinUIVisibilitySubsystem* UIVis = World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>())
		{
			UIVis->RegisterViewportWidget(SavedViewsPanelContainer);
		}
	}

	if (SavedViewsTrigger)
	{
		SavedViewsTrigger->SetIsActive(SavedViewsPanelContainer.IsValid());
	}
}

FReply UTurboTwinHudOptionsWidget::HandleToggle()
{
	bExpanded = !bExpanded;
	
	// Force a rebuild of the Slate widget to update the button style (Normal state color)
	SynchronizeProperties();

	if (CollapsibleContent.IsValid())
	{
		CollapsibleContent->SetVisibility(bExpanded ? EVisibility::Visible : EVisibility::Collapsed);
	}
	return FReply::Handled();
}

const FSlateBrush* UTurboTwinHudOptionsWidget::GetCameraModeIcon() const
{
	const UWorld* World = GetWorld();
	const ATurboTwinCameraController* CC = World ? Cast<ATurboTwinCameraController>(World->GetFirstPlayerController()) : nullptr;
	if (!CC)
	{
		return nullptr;
	}
	switch (CC->GetTurboTwinCameraMode())
	{
	case ETurboTwinCameraMode::FirstPerson: return TurboTwinIcons::View::CameraWalk();
	case ETurboTwinCameraMode::FreeOrbit:
	case ETurboTwinCameraMode::EarthOrbit:
	case ETurboTwinCameraMode::ActorOrbit:  return TurboTwinIcons::View::CameraOrbit();
	default:                                return TurboTwinIcons::View::CameraFreeLook();
	}
}

FReply UTurboTwinHudOptionsWidget::HandleCameraQuickClicked()
{
	if (!bExpanded)
	{
		HandleToggle();
	}
	// The camera panel is host-owned: open it the same way its rail trigger does.
	if (CameraTrigger && !CameraTrigger->IsActive())
	{
		CloseOtherPanels(CameraTrigger);
		CameraTrigger->OnClicked.Broadcast();
	}
	return FReply::Handled();
}
