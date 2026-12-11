// Copyright 2026 Arvikasoft.

#include "UI/Surfaces/TurboTwinSurfaceLayersPanelWidget.h"
#include "UI/Styles/TurboTwinThemeLibrary.h"

#include "System/TurboTwinSurfaceSubsystem.h"
#include "System/AssetMountSubsystem.h"
#include "Slate/STurboTwinDraggablePanel.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#if GEOREF_AVAILABLE
#include "GeoreferencingFunctionLib.h"
#endif
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Styles/TurboTwinIcons.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SurfaceLayersPanel"

namespace
{
	/** Every PCG volume in @p World. Class looked up by path so the SDK needs no PCG plugin
	 *  dependency; empty when PCG isn't loaded. Panel-prefixed: unity builds merge this
	 *  module's .cpps, and anon-namespace symbols collide across them. */
	TArray<TWeakObjectPtr<AActor>> LayersPanelFindPcgVolumes(UWorld* World)
	{
		TArray<TWeakObjectPtr<AActor>> Out;
		UClass* VolumeClass = FindObject<UClass>(nullptr, TEXT("/Script/PCG.PCGVolume"));
		if (!World || !VolumeClass)
		{
			return Out;
		}
		for (TActorIterator<AActor> It(World, VolumeClass); It; ++It)
		{
			Out.Add(*It);
		}
		return Out;
	}
}

UTurboTwinSurfaceLayersPanelWidget::UTurboTwinSurfaceLayersPanelWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UTurboTwinSurfaceLayersPanelWidget::SetTheme(const FTurboTwinTheme& InTheme)
{
	Theme = InTheme;
	bHasOwnTheme = true;
	SynchronizeProperties();
}

void UTurboTwinSurfaceLayersPanelWidget::SynchronizeProperties()
{
	Super::SynchronizeProperties();
	UpdateStyles();
	RebuildRows();
}

UTurboTwinSurfaceSubsystem* UTurboTwinSurfaceLayersPanelWidget::ResolveSubsystem() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UTurboTwinSurfaceSubsystem>() : nullptr;
}

AActor* UTurboTwinSurfaceLayersPanelWidget::ResolveGroundTileset() const
{
#if GEOREF_AVAILABLE
	if (!UCoordinateConversionLibrary::IsCesiumGeoReferencingAvailable())
	{
		return nullptr;
	}
	// NAME_None takes the first world tileset; FindGroundTileset skips the
	// local-frame tilesets of tiled twins and surfaces. Right while the level
	// places one world tileset (the terrain). A level that places a second one
	// needs a tag on its ground tileset, passed here instead of NAME_None.
	return UCoordinateConversionLibrary::FindGroundTileset(
		const_cast<UTurboTwinSurfaceLayersPanelWidget*>(this), NAME_None);
#else
	return nullptr;
#endif
}

void UTurboTwinSurfaceLayersPanelWidget::UpdateStyles()
{
	UTurboTwinThemeLibrary::Resolve(Theme, bHasOwnTheme);
	auto ConfigureRoundedBrush = [](FSlateBrush& Brush, const FLinearColor& Color, float Radius)
	{
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Color);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Brush.OutlineSettings.CornerRadii = FVector4(Radius, Radius, Radius, Radius);
	};

	CloseButtonStyle = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder");
	CloseButtonStyle.Normal = FSlateNoResource();
	ConfigureRoundedBrush(CloseButtonStyle.Hovered, Theme.BgHover, 6.0f);
	ConfigureRoundedBrush(CloseButtonStyle.Pressed, Theme.BgActive, 6.0f);
	CloseButtonStyle.NormalForeground = Theme.TextSecondary;
	CloseButtonStyle.HoveredForeground = FLinearColor::White;
	CloseButtonStyle.PressedForeground = FLinearColor::White;

	// 6px radius, same as the marker and camera panels.
	ConfigureRoundedBrush(PanelBrush, Theme.BgDefault, 6.0f);

	LayersBrush = TurboTwinIcons::Sized(TurboTwinIcons::Action::Layers(), FVector2D(15, 15));

	// Flat rule, not a style lookup — a 0-radius rounded box is a solid rect
	// and cannot go missing the way a named brush can.
	ConfigureRoundedBrush(DividerBrush, Theme.BorderDefault, 0.0f);

	TerrainBrush = TurboTwinIcons::Sized(TurboTwinIcons::Content::Terrain(), FVector2D(14, 14));

	// Fully transparent check box — the eye image IS the control.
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
}

TSharedRef<SWidget> UTurboTwinSurfaceLayersPanelWidget::RebuildWidget()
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
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0, 0, 24, 4) // right pad clears the absolute close button
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						.Padding(FMargin(0, 0, 7, 0))
						[
							SNew(SImage)
							.Image(&LayersBrush)
							.ColorAndOpacity(Theme.TextPrimary)
						]
						+ SHorizontalBox::Slot()
						.FillWidth(1.0f)
						.VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(LOCTEXT("Title", "Layers"))
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
							.ColorAndOpacity(Theme.TextPrimary)
						]
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0, 0, 0, 10)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("Subtitle", "This session only"))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						.ColorAndOpacity(Theme.TextSecondary)
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SBox)
						.MinDesiredWidth(240.0f)
						.MaxDesiredHeight(360.0f)
						[
							SNew(SScrollBox)
							+ SScrollBox::Slot()
							[
								SAssignNew(RowsColumn, SVerticalBox)
							]
						]
					]
				]
			]
			+ SOverlay::Slot()
			.HAlign(HAlign_Right)
			.VAlign(VAlign_Top)
			[
				SNew(SButton)
				.OnClicked_UObject(this, &UTurboTwinSurfaceLayersPanelWidget::HandleClose)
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

	RebuildRows();
	return Built;
}

void UTurboTwinSurfaceLayersPanelWidget::RebuildRows()
{
	if (!RowsColumn.IsValid())
	{
		return;
	}
	RowsColumn->ClearChildren();

	// --- Base layer -------------------------------------------------------
	// Mirrors the webclient's Layers section. Cesium is a client-side actor, so
	// this is local by nature — there is no shared state to write and no reducer
	// to call, unlike the surface rows below.
	bool bHasBaseLayer = false;
	if (AActor* Tileset = ResolveGroundTileset())
	{
		TWeakObjectPtr<AActor> WeakTileset(Tileset);
		TWeakObjectPtr<UTurboTwinSurfaceLayersPanelWidget> WeakSelf(this);

		RowsColumn->AddSlot().AutoHeight().Padding(0, 3)
		[
			MakeEyeToggleRow(LOCTEXT("CesiumTerrain", "Cesium World Terrain"),
				!Tileset->IsHidden(), true,
				[WeakSelf, WeakTileset](bool bShow)
				{
					if (AActor* Target = WeakTileset.Get())
					{
						Target->SetActorHiddenInGame(!bShow);
					}
					if (UTurboTwinSurfaceLayersPanelWidget* Self = WeakSelf.Get())
					{
						Self->RebuildRows();
					}
				})
		];
		bHasBaseLayer = true;
	}

	// PCG is Unreal-only (the webclient has no such layer), so the row exists only
	// when the level has a PCG volume. Hiding the volume hides the output on it.
	// Labelled "Scenery", not "PCG": the users are not Unreal people.
	// Partitioned graphs put output on PCG partition actors, which this does
	// not hide: in a level that uses partitioning that output stays visible.
	const TArray<TWeakObjectPtr<AActor>> PcgVolumes = LayersPanelFindPcgVolumes(GetWorld());
	if (PcgVolumes.Num() > 0)
	{
		const bool bPcgVisible = PcgVolumes.ContainsByPredicate(
			[](const TWeakObjectPtr<AActor>& Volume)
			{
				return Volume.IsValid() && !Volume->IsHidden();
			});
		TWeakObjectPtr<UTurboTwinSurfaceLayersPanelWidget> WeakSelf(this);

		RowsColumn->AddSlot().AutoHeight().Padding(0, 3)
		[
			MakeEyeToggleRow(LOCTEXT("PcgLayer", "Scenery"), bPcgVisible, true,
				[WeakSelf, PcgVolumes](bool bShow)
				{
					for (const TWeakObjectPtr<AActor>& Volume : PcgVolumes)
					{
						if (AActor* Target = Volume.Get())
						{
							Target->SetActorHiddenInGame(!bShow);
						}
					}
					if (UTurboTwinSurfaceLayersPanelWidget* Self = WeakSelf.Get())
					{
						Self->RebuildRows();
					}
				},
				LOCTEXT("PcgLayerTip", "Environmental details placed over the terrain, such as rocks, vegetation and other natural features. Hiding them affects this session only."))
		];
		bHasBaseLayer = true;
	}

	if (bHasBaseLayer)
	{
		RowsColumn->AddSlot().AutoHeight().Padding(0, 8)
		[
			SNew(SBox)
			.HeightOverride(1.0f)
			[
				SNew(SImage).Image(&DividerBrush)
			]
		];
	}

	// --- Terrain & surfaces ----------------------------------------------
	RowsColumn->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(FMargin(0, 0, 7, 0))
		[
			SNew(SImage)
			.Image(&TerrainBrush)
			.ColorAndOpacity(Theme.TextPrimary)
		]
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("TerrainSection", "Terrain & surfaces"))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
			.ColorAndOpacity(Theme.TextPrimary)
		]
	];

	UTurboTwinSurfaceSubsystem* Subsystem = ResolveSubsystem();
	if (!Subsystem)
	{
		LastRowCount = -1;
		RowsColumn->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("NoSession", "No active session"))
			.ColorAndOpacity(Theme.TextSecondary)
			.AutoWrapText(true)
		];
		return;
	}

	// AllRows(), not Ordered(): a hidden surface must still be listed, or there
	// is no way to turn it back on.
	const TArray<FTTcProjectSurfaceType> Rows = Subsystem->AllRows();
	LastRowCount = Rows.Num();

	if (Rows.Num() == 0)
	{
		RowsColumn->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("NoSurfaces", "No terrain surfaces in this project."))
			.ColorAndOpacity(Theme.TextSecondary)
			.AutoWrapText(true)
		];
		return;
	}

	// Drives the per-row download readout below. A terrain pak is multi-GB and
	// its only progress affordance was the bounds-fill box, which is unreadable
	// from INSIDE the volume you are standing in — so the percentage needs a
	// flat home too.
	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	TWeakObjectPtr<UTurboTwinAssetMountSubsystem> WeakMount(
		GameInstance ? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>() : nullptr);
	TWeakObjectPtr<UTurboTwinSurfaceSubsystem> WeakSurfaces(Subsystem);

	for (const FTTcProjectSurfaceType& Row : Rows)
	{
		const uint64 SurfaceId = Row.SurfaceId;
		const bool bVisible = Subsystem->IsVisible(Row);
		// A row with no rendition this build can load (glb-only, a 3dtiles
		// rendition without Cesium for Unreal, or renditions not synced) is
		// listed but disabled — a toggle that silently does nothing
		// is worse than one that is visibly unavailable.
		const bool bLoadable = Subsystem->CanRender(Row);
		const FString Label = Row.Name.IsEmpty() ? Row.AssetRef : Row.Name;
		const int64 AssetId = static_cast<int64>(Row.AssetId);

		// Weak, not `this`: the row widget can outlive the panel UObject (see the
		// note in MakeEyeToggleRow), and a click delivered in that window would
		// call through a freed object.
		TWeakObjectPtr<UTurboTwinSurfaceLayersPanelWidget> WeakSelf(this);

		RowsColumn->AddSlot().AutoHeight().Padding(0, 3)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				MakeEyeToggleRow(FText::FromString(Label), bVisible, bLoadable,
					[WeakSelf, SurfaceId](bool bShow)
					{
						UTurboTwinSurfaceLayersPanelWidget* Self = WeakSelf.Get();
						if (!Self)
						{
							return;
						}
						if (UTurboTwinSurfaceSubsystem* Sub = Self->ResolveSubsystem())
						{
							// Local only — never set_project_surface_state.
							Sub->SetLocalVisible(SurfaceId, bShow);
						}
						Self->RebuildRows();
					})
			]
			// A Slate attribute, not a tick: it re-evaluates on paint, so nothing
			// polls and no rebuild is needed for the number to move. Reads the same
			// GetDownloadProgress the bounds box does, so the two never disagree.
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(FMargin(8, 0, 0, 0))
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
				.ColorAndOpacity(Theme.TextSecondary)
				.Text_Lambda([WeakMount, WeakSurfaces, AssetId, bVisible, bLoadable]() -> FText
				{
					// A failed load says so: without this the row kept its last progress
					// text, and a failure read as a stuck "installing…".
					const UTurboTwinSurfaceSubsystem* Surfaces = WeakSurfaces.Get();
					if (bVisible && Surfaces && Surfaces->HasLoadFailed(AssetId))
					{
						return LOCTEXT("SurfaceLoadFailed", "failed");
					}
					UTurboTwinAssetMountSubsystem* Mount = WeakMount.Get();
					// Nothing downloads for a hidden row (no actor is spawned) or an
					// unloadable one, and a mounted one is finished. None want a number.
					if (!Mount || AssetId <= 0 || !bVisible || !bLoadable || Mount->IsMounted(AssetId))
					{
						return FText::GetEmpty();
					}
					const float Raw = Mount->GetDownloadProgress(AssetId);
					if (Raw < 0.f)
					{
						return LOCTEXT("SurfaceSizeUnknown", "…"); // indeterminate size
					}
					// 1.0 means the bytes are in and the pak is being written/mounted
					// — still not usable, so it is not "done".
					if (Raw >= 1.f)
					{
						return LOCTEXT("SurfaceInstalling", "installing…");
					}
					return FText::FromString(FString::Printf(TEXT("%d%%"),
						FMath::Clamp(FMath::RoundToInt(Raw * 100.f), 0, 100)));
				})
			]
		];
	}
}

TSharedRef<SWidget> UTurboTwinSurfaceLayersPanelWidget::MakeEyeToggleRow(const FText& Label, bool bVisible, bool bRowEnabled, TFunction<void(bool)> OnChanged, const FText& ToolTip)
{
	// Colours are snapshotted rather than read back through `this`. A Slate
	// attribute that captures a UObject outlives it: these rows can still be
	// painted once after world teardown, and the lambda would then read a freed
	// panel. Rows are rebuilt on every change anyway, so a captured colour is
	// never staler than a looked-up one.
	const FLinearColor EyeOn = Theme.PrimaryMain;
	const FLinearColor EyeOff = Theme.TextSecondary;
	const FLinearColor EyeDisabled = Theme.TextSecondary * 0.5f;
	const FLinearColor LabelColour = bRowEnabled ? Theme.TextPrimary : Theme.TextSecondary * 0.6f;

	TSharedPtr<SCheckBox> CheckBox;

	CheckBox = SNew(SCheckBox)
		.Style(&ToggleButtonStyle)
		.Padding(0)
		.IsEnabled(bRowEnabled)
		.IsChecked(bVisible ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
		.ToolTipText(!ToolTip.IsEmpty() ? ToolTip
			: bRowEnabled
			? LOCTEXT("RowTip", "Show or hide this surface in this Unreal session. The project is not changed.")
			: LOCTEXT("RowUnloadableTip", "Unreal cannot load any of this asset's renditions in this build."))
		.OnCheckStateChanged_Lambda([OnChanged](ECheckBoxState NewState)
		{
			OnChanged(NewState == ECheckBoxState::Checked);
		});

	// WEAK. This content lives *inside* the checkbox, so capturing it strongly
	// closes a cycle (CheckBox -> content -> SImage -> lambda -> CheckBox): the
	// row keeps itself alive, ReleaseSlateResources cannot free it, and the
	// orphan is what the destructor later trips over.
	TWeakPtr<SCheckBox> WeakBox = CheckBox;

	CheckBox->SetContent(
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SImage)
			.Image(bVisible ? TurboTwinIcons::Action::Show() : TurboTwinIcons::Action::Hide())
			.ColorAndOpacity_Lambda([EyeOn, EyeOff, EyeDisabled, bVisible, bRowEnabled, WeakBox]()
			{
				if (!bRowEnabled)
				{
					return EyeDisabled;
				}
				const FLinearColor BaseColor = bVisible ? EyeOn : EyeOff;
				const TSharedPtr<SCheckBox> Box = WeakBox.Pin();
				return (Box.IsValid() && Box->IsHovered()) ? BaseColor * 1.4f : BaseColor;
			})
		]
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.VAlign(VAlign_Center)
		.Padding(FMargin(8, 0, 0, 0))
		[
			SNew(STextBlock)
			.Text(Label)
			.ToolTipText(ToolTip.IsEmpty() ? Label : ToolTip) // names are long and truncate
			.ColorAndOpacity(LabelColour)
		]
	);

	return CheckBox.ToSharedRef();
}

FReply UTurboTwinSurfaceLayersPanelWidget::HandleClose()
{
	OnClosed.Broadcast();
	return FReply::Handled();
}

void UTurboTwinSurfaceLayersPanelWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	if (RowsColumn.IsValid())
	{
		RowsColumn->ClearChildren();
	}
	RowsColumn.Reset();

	PanelBrush = FSlateBrush();
	LayersBrush = FSlateBrush();
	TerrainBrush = FSlateBrush();
	DividerBrush = FSlateBrush();
	CloseButtonStyle = FButtonStyle();
	ToggleButtonStyle = FCheckBoxStyle();
}

#undef LOCTEXT_NAMESPACE
