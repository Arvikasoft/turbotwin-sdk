// Copyright 2026 Arvikasoft.

#include "UI/Widgets/TurboTwinGraphicsSettingsWidget.h"

#include "System/TurboTwinGameUserSettings.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GenericPlatform/GenericApplication.h"
#include "HAL/PlatformTime.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "TurboTwinGraphicsSettings"

// Named namespace, not file statics: unity builds merge .cpp files.
namespace TurboTwinGraphicsSettings
{
	/** How long a changed resolution or window mode waits for Keep before it reverts. */
	constexpr double ConfirmSeconds = 15.0;

	/** Frame rate limit choices, 0 is Unlimited. Index-matched to FrameRateOptions. */
	static const float FrameRateValues[] = { 30.f, 40.f, 60.f, 0.f };

	/** Windowed sizes offered when they fit the desktop: common 16:9 and 16:10. */
	static const FIntPoint WindowedResolutions[] =
	{
		{ 1280, 720 }, { 1280, 800 }, { 1440, 900 }, { 1600, 900 }, { 1680, 1050 },
		{ 1920, 1080 }, { 1920, 1200 }, { 2560, 1440 }, { 2560, 1600 }, { 3840, 2160 }, { 3840, 2400 },
	};

	static UGameUserSettings* GetSettings()
	{
		return GEngine ? GEngine->GetGameUserSettings() : nullptr;
	}

	static FSlateFontInfo Font() { return FCoreStyle::GetDefaultFontStyle("Regular", 10); }

	static FSlateFontInfo EyebrowFont()
	{
		FSlateFontInfo Eyebrow = FCoreStyle::GetDefaultFontStyle("Bold", 8);
		Eyebrow.LetterSpacing = 160;
		return Eyebrow;
	}

	static FText ResolutionText(const FIntPoint& Resolution, bool bRecommended = false)
	{
		return bRecommended
			? FText::Format(NSLOCTEXT("TurboTwinGraphicsSettings", "ResolutionRecommended", "{0} x {1}  (recommended)"), Resolution.X, Resolution.Y)
			: FText::FromString(FString::Printf(TEXT("%d x %d"), Resolution.X, Resolution.Y));
	}

	/** Native size of the monitor under the game window's centre; the primary display when
	 *  there is no window yet. */
	static FIntPoint MonitorNativeResolution()
	{
		FDisplayMetrics Metrics;
		FDisplayMetrics::RebuildDisplayMetrics(Metrics);
		FIntPoint Native(Metrics.PrimaryDisplayWidth, Metrics.PrimaryDisplayHeight);

		const TSharedPtr<SWindow> Window = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
		if (Window.IsValid())
		{
			const FVector2D Centre = FVector2D(Window->GetPositionInScreen()) + FVector2D(Window->GetSizeInScreen()) * 0.5f;
			for (const FMonitorInfo& Monitor : Metrics.MonitorInfo)
			{
				const FPlatformRect& R = Monitor.DisplayRect;
				if (Centre.X >= R.Left && Centre.X < R.Right && Centre.Y >= R.Top && Centre.Y < R.Bottom
					&& Monitor.NativeWidth > 0 && Monitor.NativeHeight > 0)
				{
					Native = FIntPoint(Monitor.NativeWidth, Monitor.NativeHeight);
					break;
				}
			}
		}
		return Native;
	}

	/** Hover text of a resolution entry: aspect ratio and pixel count, so a user can tell
	 *  what a step down buys. */
	static FText ResolutionToolTip(const FIntPoint& Resolution)
	{
		const float Ratio = Resolution.Y > 0 ? static_cast<float>(Resolution.X) / Resolution.Y : 0.f;
		FString Aspect;
		if (FMath::IsNearlyEqual(Ratio, 16.f / 9.f, 0.02f)) { Aspect = TEXT("16:9"); }
		else if (FMath::IsNearlyEqual(Ratio, 16.f / 10.f, 0.02f)) { Aspect = TEXT("16:10"); }
		else if (FMath::IsNearlyEqual(Ratio, 4.f / 3.f, 0.02f)) { Aspect = TEXT("4:3"); }
		else if (FMath::IsNearlyEqual(Ratio, 21.f / 9.f, 0.05f)) { Aspect = TEXT("21:9"); }
		else
		{
			const int32 Divisor = FMath::Max(1, FMath::GreatestCommonDivisor(Resolution.X, Resolution.Y));
			Aspect = FString::Printf(TEXT("%d:%d"), Resolution.X / Divisor, Resolution.Y / Divisor);
		}
		const float Megapixels = Resolution.X * Resolution.Y / 1000000.f;
		return FText::FromString(FString::Printf(TEXT("%d x %d, %s, %.1f megapixels per frame"),
			Resolution.X, Resolution.Y, *Aspect, Megapixels));
	}

	/** Hover text per dropdown entry, index-matched to the option lists built in RebuildWidget. */
	static FText WindowModeToolTip(int32 Index)
	{
		switch (Index)
		{
		case 0: return NSLOCTEXT("TurboTwinGraphicsSettings", "FullscreenTip", "Exclusive fullscreen at the selected resolution. The fastest mode; switching to another application changes the display mode.");
		case 1: return NSLOCTEXT("TurboTwinGraphicsSettings", "WindowedFullscreenTip", "A borderless window covering the screen at the desktop resolution. Instant switching to other applications; the Resolution row has no effect.");
		default: return NSLOCTEXT("TurboTwinGraphicsSettings", "WindowedTip", "A movable, resizable window at the selected size.");
		}
	}

	static FText VSyncToolTip(int32 Index)
	{
		return Index == 1
			? NSLOCTEXT("TurboTwinGraphicsSettings", "VSyncOnTip", "Each frame waits for the monitor's refresh. No tearing; the frame rate is capped at the refresh rate and input lags slightly.")
			: NSLOCTEXT("TurboTwinGraphicsSettings", "VSyncOffTip", "Frames are shown as soon as they are ready. Lowest input lag; fast camera moves may show tearing.");
	}

	static FText FrameRateToolTip(int32 Index)
	{
		switch (Index)
		{
		case 0: return NSLOCTEXT("TurboTwinGraphicsSettings", "Fps30Tip", "Lowest GPU load, heat and fan noise. Fast camera moves look choppy.");
		case 1: return NSLOCTEXT("TurboTwinGraphicsSettings", "Fps40Tip", "The default. Smooth enough for navigation and within what terrain tile streaming can sustain.");
		case 2: return NSLOCTEXT("TurboTwinGraphicsSettings", "Fps60Tip", "Smooth camera moves on a capable GPU. Terrain tile loads may stutter at this rate.");
		default: return NSLOCTEXT("TurboTwinGraphicsSettings", "UnlimitedTip", "No cap. Full GPU load at all times, with no benefit above the monitor's refresh rate.");
		}
	}

	/** One engine quality group of the Advanced section. */
	struct FQualityGroupRow
	{
		FText Label;
		FText ToolTip;
		int32 Scalability::FQualityLevels::* Member;
	};

	static TArray<FQualityGroupRow> QualityGroupRows()
	{
		using FQ = Scalability::FQualityLevels;
		return {
			{ NSLOCTEXT("TurboTwinGraphicsSettings", "ViewDistance", "View distance"),
			  NSLOCTEXT("TurboTwinGraphicsSettings", "ViewDistanceTip", "How far objects and detail levels are drawn, and the mesh detail bias with distance. Lower culls distant twins and markers sooner."),
			  &FQ::ViewDistanceQuality },
			{ NSLOCTEXT("TurboTwinGraphicsSettings", "AntiAliasing", "Anti-aliasing"),
			  NSLOCTEXT("TurboTwinGraphicsSettings", "AntiAliasingTip", "Quality of the TSR upscaler and edge smoothing: history samples and the sharpness of the upscaled image. Matters most below 100 percent resolution scale."),
			  &FQ::AntiAliasingQuality },
			{ NSLOCTEXT("TurboTwinGraphicsSettings", "Shadows", "Shadows"),
			  NSLOCTEXT("TurboTwinGraphicsSettings", "ShadowsTip", "Virtual shadow map resolution, page budget and distance, and the sun's shadow bias. The sun shadows over the vegetation are the largest GPU cost after the resolution, so this is the first group to lower."),
			  &FQ::ShadowQuality },
			{ NSLOCTEXT("TurboTwinGraphicsSettings", "GlobalIllumination", "Global illumination"),
			  NSLOCTEXT("TurboTwinGraphicsSettings", "GlobalIlluminationTip", "Indirect lighting quality. The projects run without Lumen and with ambient occlusion pinned off, so this group changes little here."),
			  &FQ::GlobalIlluminationQuality },
			{ NSLOCTEXT("TurboTwinGraphicsSettings", "Reflections", "Reflections"),
			  NSLOCTEXT("TurboTwinGraphicsSettings", "ReflectionsTip", "Reflection method and resolution. Little effect without Lumen reflections; water and glossy surfaces are the only consumers."),
			  &FQ::ReflectionQuality },
			{ NSLOCTEXT("TurboTwinGraphicsSettings", "PostProcessing", "Post processing"),
			  NSLOCTEXT("TurboTwinGraphicsSettings", "PostProcessingTip", "Bloom, motion blur, depth of field, lens effects and the interface's background blur (a flat panel replaces the blur at Low and Medium)."),
			  &FQ::PostProcessQuality },
			{ NSLOCTEXT("TurboTwinGraphicsSettings", "Textures", "Textures"),
			  NSLOCTEXT("TurboTwinGraphicsSettings", "TexturesTip", "Texture streaming pool size, anisotropic filtering and the virtual texture pools. A pool that is too small streams distant foliage down to a flat average colour."),
			  &FQ::TextureQuality },
			{ NSLOCTEXT("TurboTwinGraphicsSettings", "Effects", "Effects"),
			  NSLOCTEXT("TurboTwinGraphicsSettings", "EffectsTip", "Particle and translucency quality: beam markers, trail ghosts, refraction and the simulation budget of visual effects."),
			  &FQ::EffectsQuality },
			{ NSLOCTEXT("TurboTwinGraphicsSettings", "Foliage", "Foliage"),
			  NSLOCTEXT("TurboTwinGraphicsSettings", "FoliageTip", "Density of foliage tool and landscape grass instances. The baked procedural vegetation is not affected by this group; the resolution scale and Shadows are the levers for it."),
			  &FQ::FoliageQuality },
			{ NSLOCTEXT("TurboTwinGraphicsSettings", "Shading", "Shading"),
			  NSLOCTEXT("TurboTwinGraphicsSettings", "ShadingTip", "Material quality level: cheaper material variants and simpler hair and cloth shading at lower levels."),
			  &FQ::ShadingQuality },
			// sg.LandscapeQuality is left out: neither the engine's BaseScalability.ini nor
			// the hosts define a [LandscapeQuality@N] section, and the ground is streamed
			// tiles whose detail follows the preset through the plugin tier, not a group.
		};
	}

	static FText GroupLevelToolTip(int32 Index)
	{
		switch (Index)
		{
		case 0: return NSLOCTEXT("TurboTwinGraphicsSettings", "GroupLowTip", "The engine's level 0 for this group: the cheapest settings.");
		case 1: return NSLOCTEXT("TurboTwinGraphicsSettings", "GroupMediumTip", "Level 1: reduced budgets, most of the look kept.");
		case 2: return NSLOCTEXT("TurboTwinGraphicsSettings", "GroupHighTip", "Level 2: the project's intended look on a desktop GPU.");
		case 3: return NSLOCTEXT("TurboTwinGraphicsSettings", "GroupEpicTip", "Level 3: the largest budgets a preset offers.");
		default: return NSLOCTEXT("TurboTwinGraphicsSettings", "GroupCinematicTip", "Level 4: beyond Ultra, meant for captures and renders rather than navigation. Costs more than it shows at normal viewing distances.");
		}
	}

	static FText PresetToolTip(int32 Index)
	{
		switch (Index)
		{
		case 0: return NSLOCTEXT("TurboTwinGraphicsSettings", "LowTip", "For integrated and older GPUs. The lowest resolution scale, the smallest shadow and texture budgets, the shortest view and terrain detail distance, and the cheapest overlays.");
		case 1: return NSLOCTEXT("TurboTwinGraphicsSettings", "MediumTip", "For entry level dedicated GPUs. A reduced resolution scale with mid sized shadow, texture and terrain budgets.");
		case 2: return NSLOCTEXT("TurboTwinGraphicsSettings", "HighTip", "The default for a desktop GPU. Native resolution, full view distance and full detail on everything the project tunes.");
		default: return NSLOCTEXT("TurboTwinGraphicsSettings", "EpicTip", "The finest geometry, the largest shadow and texture budgets and the most terrain detail. Needs a high end GPU; never chosen automatically.");
		}
	}
}

TSharedRef<SWidget> UTurboTwinGraphicsSettingsWidget::RebuildWidget()
{
	using namespace TurboTwinGraphicsSettings;

	DividerBrush = FSlateColorBrush(Theme.BorderDefault);
	ScrimBrush = FSlateColorBrush(Theme.BgDeepest.CopyWithNewOpacity(0.72f));
	DialogBrush = FSlateRoundedBoxBrush(Theme.BgElevated, 8.f, Theme.BorderDefault, 1.f);

	ComboStyle = FAppStyle::Get().GetWidgetStyle<FComboBoxStyle>("ComboBox");
	FButtonStyle& ComboButton = ComboStyle.ComboButtonStyle.ButtonStyle;
	ComboButton.Normal = FSlateRoundedBoxBrush(Theme.BgElevated, 6.f, Theme.BorderDefault, 1.f);
	ComboButton.Hovered = FSlateRoundedBoxBrush(Theme.BgHover, 6.f, Theme.BorderDefault, 1.f);
	ComboButton.Pressed = FSlateRoundedBoxBrush(Theme.BgActive, 6.f, Theme.PrimaryMain, 1.f);
	ComboStyle.ComboButtonStyle.MenuBorderBrush = FSlateRoundedBoxBrush(Theme.BgElevated, 6.f, Theme.BorderDefault, 1.f);

	// Same as the camera panel's sliders.
	SliderStyle = FAppStyle::Get().GetWidgetStyle<FSliderStyle>("Slider");
	SliderStyle.NormalThumbImage.ImageSize *= 2.0f;
	SliderStyle.HoveredThumbImage.ImageSize *= 2.0f;
	SliderStyle.DisabledThumbImage.ImageSize *= 2.0f;
	SliderStyle.NormalThumbImage.TintColor = Theme.PrimaryMain;
	SliderStyle.HoveredThumbImage.TintColor = Theme.PrimaryMain * 1.4f;
	SliderStyle.NormalBarImage.TintColor = Theme.BorderDefault;
	SliderStyle.HoveredBarImage.TintColor = Theme.BorderDefault;

	// Same construction as the system menu's button styles.
	auto MakeStyle = [](const FLinearColor& Normal, const FLinearColor& Hovered, const FLinearColor& Pressed,
		const FLinearColor& Outline, const FLinearColor& Foreground)
	{
		FButtonStyle Style = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
		const float OutlineWidth = Outline.A > 0.f ? 1.f : 0.f;
		Style.Normal = FSlateRoundedBoxBrush(Normal, 6.f, Outline, OutlineWidth);
		Style.Hovered = FSlateRoundedBoxBrush(Hovered, 6.f, Outline, OutlineWidth);
		Style.Pressed = FSlateRoundedBoxBrush(Pressed, 6.f, Outline, OutlineWidth);
		Style.NormalForeground = Foreground;
		Style.HoveredForeground = Foreground;
		Style.PressedForeground = Foreground;
		return Style;
	};
	const FLinearColor None = FLinearColor::Transparent;
	SecondaryButtonStyle = MakeStyle(None, Theme.BgHover, Theme.BgActive, Theme.BorderDefault, Theme.TextPrimary);
	AccentButtonStyle = MakeStyle(Theme.PrimaryMain, Theme.PrimaryLight, Theme.PrimaryDark, None, Theme.TextPrimary);

	// Index-matched to EWindowMode::Type, FrameRateValues and the 0..3 quality levels.
	WindowModeOptions = {
		MakeShared<FText>(LOCTEXT("Fullscreen", "Fullscreen")),
		MakeShared<FText>(LOCTEXT("WindowedFullscreen", "Windowed fullscreen")),
		MakeShared<FText>(LOCTEXT("Windowed", "Windowed")) };
	VSyncOptions = {
		MakeShared<FText>(LOCTEXT("Off", "Off")),
		MakeShared<FText>(LOCTEXT("On", "On")) };
	FrameRateOptions = {
		MakeShared<FText>(LOCTEXT("Fps30", "30 fps")),
		MakeShared<FText>(LOCTEXT("Fps40", "40 fps")),
		MakeShared<FText>(LOCTEXT("Fps60", "60 fps")),
		MakeShared<FText>(LOCTEXT("Unlimited", "Unlimited")) };
	PresetOptions = {
		MakeShared<FText>(LOCTEXT("Low", "Low")),
		MakeShared<FText>(LOCTEXT("Medium", "Medium")),
		MakeShared<FText>(LOCTEXT("High", "High")),
		MakeShared<FText>(LOCTEXT("Epic", "Ultra")) }; // engine level 3 (Epic), shown as Ultra
	GroupLevelOptions = PresetOptions;
	GroupLevelOptions.Add(MakeShared<FText>(LOCTEXT("Cinematic", "Cinematic")));
	ExpanderStyle = FAppStyle::Get().GetWidgetStyle<FExpandableAreaStyle>("ExpandableArea");

	RefreshDraft();

	auto Eyebrow = [this](const FText& Text) -> TSharedRef<SWidget>
	{
		return SNew(STextBlock)
			.Text(Text)
			.TransformPolicy(ETextTransformPolicy::ToUpper)
			.Font(EyebrowFont())
			.ColorAndOpacity(Theme.TextSecondary);
	};

	auto FooterButton = [](const FButtonStyle* Style, const FText& Label, TFunction<void()> OnClicked) -> TSharedRef<SWidget>
	{
		return SNew(SBox)
			.HeightOverride(40.f)
			[
				SNew(SButton)
				.ButtonStyle(Style)
				.VAlign(VAlign_Center)
				.ContentPadding(FMargin(16.f, 0.f))
				.OnClicked_Lambda([OnClicked]() { OnClicked(); return FReply::Handled(); })
				[
					SNew(STextBlock)
					.Text(Label)
					.Font(Font())
				]
			];
	};

	TSharedRef<SWidget> WindowModeCombo = MakeCombo(WindowModeOptions,
		[this]() { return *WindowModeOptions[FMath::Clamp<int32>(DraftWindowMode, 0, WindowModeOptions.Num() - 1)]; },
		[this](int32 Index)
		{
			DraftWindowMode = static_cast<EWindowMode::Type>(Index);
			RebuildResolutionOptions();
		},
		&WindowModeToolTip);

	TSharedRef<SWidget> ResolutionComboWidget = MakeCombo(ResolutionOptions,
		[this]() { return ResolutionText(DraftResolution, DraftResolution == NativeResolution); },
		[this](int32 Index) { DraftResolution = ResolutionValues[Index]; },
		[this](int32 Index)
		{
			if (!ResolutionValues.IsValidIndex(Index))
			{
				return FText::GetEmpty();
			}
			const FText Tip = ResolutionToolTip(ResolutionValues[Index]);
			return ResolutionValues[Index] == NativeResolution
				? FText::Format(LOCTEXT("ResolutionNativeTip", "{0}. The native resolution of the monitor this window is on: the sharpest image, no scaling by the display."), Tip)
				: Tip;
		},
		&ResolutionCombo);

	TSharedRef<SWidget> VSyncCombo = MakeCombo(VSyncOptions,
		[this]() { return *VSyncOptions[bDraftVSync ? 1 : 0]; },
		[this](int32 Index) { bDraftVSync = Index == 1; },
		&VSyncToolTip);

	TSharedRef<SWidget> FrameRateCombo = MakeCombo(FrameRateOptions,
		[this]()
		{
			for (int32 i = 0; i < FrameRateOptions.Num(); ++i)
			{
				if (FMath::IsNearlyEqual(DraftFrameRateLimit, FrameRateValues[i]))
				{
					return *FrameRateOptions[i];
				}
			}
			// A value set outside this page (an ini edit).
			return FText::Format(LOCTEXT("FpsOther", "{0} fps"), FText::AsNumber(FMath::RoundToInt(DraftFrameRateLimit)));
		},
		[this](int32 Index) { DraftFrameRateLimit = FrameRateValues[Index]; },
		&FrameRateToolTip);

	// The draft quality is a copy of UGameUserSettings::ScalabilityQuality, so the preset row
	// works on the same FQualityLevels calls SetOverallScalabilityLevel and
	// GetOverallScalabilityLevel wrap: a preset also sets its resolution scale, and any
	// scale off the preset's value reads as Custom (-1).
	TSharedRef<SWidget> PresetCombo = MakeCombo(PresetOptions,
		[this]()
		{
			const int32 Level = DraftQuality.GetSingleQualityLevel();
			return PresetOptions.IsValidIndex(Level) ? *PresetOptions[Level] : LOCTEXT("Custom", "Custom");
		},
		[this](int32 Index) { DraftQuality.SetFromSingleQualityLevel(Index); },
		&PresetToolTip);

	// A percent slider in 5 % steps over a draft float, with a readout to its right.
	auto PercentSlider = [this](float Min, float Max, float* Draft, TFunction<FText(int32)> Readout) -> TSharedRef<SWidget>
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			.VAlign(VAlign_Center)
			[
				SNew(SSlider)
				.Style(&SliderStyle)
				.MinValue(Min)
				.MaxValue(Max)
				.StepSize(5.f)
				.MouseUsesStep(true)
				.Value_Lambda([Draft]() { return *Draft; })
				.OnValueChanged_Lambda([Draft](float NewValue) { *Draft = FMath::GridSnap(NewValue, 5.f); })
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(12.f, 0.f, 0.f, 0.f)
			[
				SNew(SBox)
				.WidthOverride(150.f)
				[
					SNew(STextBlock)
					.Font(Font())
					.ColorAndOpacity(Theme.TextSecondary)
					.Text_Lambda([Draft, Readout]() { return Readout(FMath::RoundToInt(*Draft)); })
				]
			];
	};

	TSharedRef<SWidget> ScaleControl = PercentSlider(50.f, 100.f, &DraftQuality.ResolutionQuality, [](int32 Percent)
	{
		return Percent >= 100
			? LOCTEXT("ScaleNative", "100 %  native")
			: FText::Format(LOCTEXT("ScaleUpscaled", "{0} %  upscaled by TSR"), FText::AsNumber(Percent));
	});

	// Interface: HUD size and opacity live on the plugin settings class, so the section is
	// only built when the host runs it.
	TSharedRef<SWidget> InterfaceSection = SNullWidget::NullWidget;
	if (Cast<UTurboTwinGameUserSettings>(GetSettings()))
	{
		auto Percent = [](int32 Value) { return FText::Format(LOCTEXT("Percent", "{0} %"), FText::AsNumber(Value)); };
		InterfaceSection = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 22.f, 0.f, 6.f)[ Eyebrow(LOCTEXT("Interface", "Interface")) ]
			+ SVerticalBox::Slot().AutoHeight()[ MakeRow(LOCTEXT("HudSize", "HUD size"), PercentSlider(75.f, 150.f, &DraftHudScale, Percent),
				LOCTEXT("HudSizeTip", "The size of every panel, button and label over the view, as a percentage of the project's default. The menu follows it too. Text stays sharp at any value.")) ]
			+ SVerticalBox::Slot().AutoHeight()[ MakeRow(LOCTEXT("HudOpacity", "HUD opacity"), PercentSlider(10.f, 100.f, &DraftHudOpacity, Percent),
				LOCTEXT("HudOpacityTip", "How solid the HUD panels are at rest. A panel under the mouse is always fully opaque. While a guide presents, the panels fade to the guide's level when that is lower than this.")) ];
	}

	// Advanced: one level per engine quality group. A pick here makes the preset read Custom.
	// A group with fewer levels than the list (the counts come from sg.*.NumLevels) clamps.
	TSharedRef<SVerticalBox> GroupRows = SNew(SVerticalBox);
	const Scalability::FQualityLevels LevelCounts = Scalability::GetQualityLevelCounts();
	for (const FQualityGroupRow& Group : QualityGroupRows())
	{
		int32 Scalability::FQualityLevels::* Member = Group.Member;
		const int32 MaxLevel = FMath::Clamp(LevelCounts.*Member - 1, 0, GroupLevelOptions.Num() - 1);
		GroupRows->AddSlot().AutoHeight()
		[
			MakeRow(Group.Label, MakeCombo(GroupLevelOptions,
				[this, Member]() { return *GroupLevelOptions[FMath::Clamp(DraftQuality.*Member, 0, GroupLevelOptions.Num() - 1)]; },
				[this, Member, MaxLevel](int32 Index) { DraftQuality.*Member = FMath::Min(Index, MaxLevel); },
				&GroupLevelToolTip), Group.ToolTip)
		];
	}

	TSharedRef<SWidget> Advanced =
		SNew(SExpandableArea)
		.Style(&ExpanderStyle)
		.InitiallyCollapsed(true)
		.BorderImage(FAppStyle::Get().GetBrush("NoBrush"))
		.BodyBorderImage(FAppStyle::Get().GetBrush("NoBrush"))
		.HeaderPadding(FMargin(0.f, 8.f))
		.Padding(FMargin(0.f))
		.HeaderContent()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("Advanced", "Advanced"))
			.ToolTipText(LOCTEXT("AdvancedTip", "The level of each engine quality group on its own. The preset sets all of them together; changing one here turns the preset to Custom."))
			.Font(Font())
			.ColorAndOpacity(Theme.TextPrimary)
		]
		.BodyContent()
		[
			GroupRows
		];

	QualityRows = SNew(SVerticalBox)
	+ SVerticalBox::Slot()
	.AutoHeight()
	[
		MakeRow(LOCTEXT("Preset", "Preset"), PresetCombo,
			LOCTEXT("PresetTip", "Sets every quality group at once: shadows, textures, view distance, effects, foliage, post processing, terrain detail and the resolution scale. Reads Custom when the groups no longer match one level, for example after moving the resolution scale or a group under Advanced."))
	]
	+ SVerticalBox::Slot()
	.AutoHeight()
	[
		MakeRow(LOCTEXT("ResolutionScale", "Resolution scale"), ScaleControl,
			LOCTEXT("ResolutionScaleTip", "The internal render size as a percentage of the output resolution. Below 100 the frame is upscaled by TSR; 50 renders a quarter of the pixels. The single biggest lever on a slow GPU. Interface text stays sharp at any value."))
	]
	+ SVerticalBox::Slot()
	.AutoHeight()
	[
		Advanced
	];
	for (const FHostRow& Row : HostRows)
	{
		QualityRows->AddSlot().AutoHeight()[ MakeRow(Row.Label, Row.Control, Row.ToolTip) ];
	}

	TSharedRef<SWidget> Confirm =
		SNew(SBorder)
		.BorderImage(&ScrimBrush)
		.Visibility_Lambda([this]() { return ConfirmDeadline > 0.0 ? EVisibility::Visible : EVisibility::Collapsed; })
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(400.f)
			[
				SNew(SBorder)
				.BorderImage(&DialogBrush)
				.Padding(24.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Text(LOCTEXT("ConfirmTitle", "Keep these display settings?"))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
						.ColorAndOpacity(Theme.TextPrimary)
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 12.f, 0.f, 0.f)
					[
						SNew(STextBlock)
						.AutoWrapText(true)
						.Font(Font())
						.ColorAndOpacity(Theme.TextSecondary)
						.Text_Lambda([this]()
						{
							const int32 Seconds = FMath::Max(0, FMath::CeilToInt32(ConfirmDeadline - FPlatformTime::Seconds()));
							return FText::Format(LOCTEXT("ConfirmBody", "The previous resolution and window mode come back in {0} s."), FText::AsNumber(Seconds));
						})
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Right)
					.Padding(0.f, 18.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.AutoWidth()
						[
							FooterButton(&SecondaryButtonStyle, LOCTEXT("ConfirmRevert", "Revert"), [this]() { EndConfirm(false); })
						]
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(10.f, 0.f, 0.f, 0.f)
						[
							FooterButton(&AccentButtonStyle, LOCTEXT("ConfirmKeep", "Keep"), [this]() { EndConfirm(true); })
						]
					]
				]
			]
		];

	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBox)
			.Padding(FMargin(28.f, 20.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.FillHeight(1.f)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					.Padding(0.f, 0.f, 0.f, 6.f)
					[
						Eyebrow(LOCTEXT("Display", "Display"))
					]
					+ SScrollBox::Slot()
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[ MakeRow(LOCTEXT("WindowMode", "Window mode"), WindowModeCombo,
							LOCTEXT("WindowModeTip", "How the application uses the screen: exclusive fullscreen, a borderless window over the whole screen, or a movable window.")) ]
						+ SVerticalBox::Slot().AutoHeight()[ MakeRow(LOCTEXT("Resolution", "Resolution"), ResolutionComboWidget,
							LOCTEXT("ResolutionTip", "The output size in pixels. Fewer pixels means less GPU work per frame. Ignored in Windowed fullscreen, which always uses the desktop size. Terrain tile detail follows this size, not the resolution scale.")) ]
						+ SVerticalBox::Slot().AutoHeight()[ MakeRow(LOCTEXT("VSync", "Vsync"), VSyncCombo,
							LOCTEXT("VSyncTip", "Synchronise frame presentation with the monitor's refresh to remove tearing, at the cost of a little input lag and a frame rate capped at the refresh rate.")) ]
						+ SVerticalBox::Slot().AutoHeight()[ MakeRow(LOCTEXT("FrameRateLimit", "Frame rate limit"), FrameRateCombo,
							LOCTEXT("FrameRateLimitTip", "The maximum frames per second. A cap keeps a laptop cooler and quieter and leaves time for terrain tile loads; 40 is the default because tile streaming cannot keep up above it.")) ]
					]
					+ SScrollBox::Slot()
					.Padding(0.f, 22.f, 0.f, 6.f)
					[
						Eyebrow(LOCTEXT("Quality", "Quality"))
					]
					+ SScrollBox::Slot()
					[
						QualityRows.ToSharedRef()
					]
					+ SScrollBox::Slot()
					[
						InterfaceSection
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 14.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						FooterButton(&SecondaryButtonStyle, LOCTEXT("ResetToDetected", "Reset to detected"), [this]() { ResetToDetected(); })
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					[
						SNullWidget::NullWidget
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						FooterButton(&SecondaryButtonStyle, LOCTEXT("Revert", "Revert"), [this]() { Revert(); })
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(10.f, 0.f, 0.f, 0.f)
					[
						FooterButton(&AccentButtonStyle, LOCTEXT("Apply", "Apply"), [this]() { Apply(); })
					]
				]
			]
		]
		+ SOverlay::Slot()
		[
			Confirm
		];
}

void UTurboTwinGraphicsSettingsWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	QualityRows.Reset();
	ResolutionCombo.Reset();
	Super::ReleaseSlateResources(bReleaseChildren);
}

void UTurboTwinGraphicsSettingsWidget::AddRow(FText Label, TSharedRef<SWidget> Control, FText ToolTip)
{
	HostRows.Add({ Label, Control, ToolTip });
	if (QualityRows.IsValid())
	{
		QualityRows->AddSlot().AutoHeight()[ MakeRow(Label, Control, ToolTip) ];
	}
}

void UTurboTwinGraphicsSettingsWidget::RefreshDraft()
{
	if (const UGameUserSettings* Settings = TurboTwinGraphicsSettings::GetSettings())
	{
		DraftWindowMode = Settings->GetFullscreenMode();
		DraftResolution = Settings->GetScreenResolution();
		bDraftVSync = Settings->IsVSyncEnabled();
		DraftFrameRateLimit = Settings->GetFrameRateLimit();
		DraftQuality = Settings->ScalabilityQuality;
		// sg.ResolutionQuality defaults to 0, which the engine reads as "the default", 100.
		// Shown literally it pins the slider and reads as Custom on a fresh ini.
		if (DraftQuality.ResolutionQuality <= 0.f)
		{
			DraftQuality.ResolutionQuality = 100.f;
		}
		if (const UTurboTwinGameUserSettings* TurboTwinSettings = Cast<UTurboTwinGameUserSettings>(Settings))
		{
			DraftHudScale = FMath::Clamp(TurboTwinSettings->HudScale, 0.75f, 1.5f) * 100.f;
			DraftHudOpacity = FMath::Clamp(TurboTwinSettings->HudOpacity, 0.1f, 1.f) * 100.f;
		}
	}
	RebuildResolutionOptions();
}

void UTurboTwinGraphicsSettingsWidget::Apply()
{
	UGameUserSettings* Settings = TurboTwinGraphicsSettings::GetSettings();
	if (!Settings)
	{
		return;
	}
	const bool bVideoModeChanged = DraftResolution != Settings->GetScreenResolution()
		|| DraftWindowMode != Settings->GetFullscreenMode();

	Settings->SetFullscreenMode(DraftWindowMode);
	Settings->SetScreenResolution(DraftResolution);
	Settings->SetVSyncEnabled(bDraftVSync);
	Settings->SetFrameRateLimit(DraftFrameRateLimit);
	// The whole draft quality: a preset, or Custom groups (a benchmark verdict) with a moved
	// scale. Then the value setter (exact, unlike the normalized one) for the screen size it derives.
	Settings->ScalabilityQuality = DraftQuality;
	Settings->SetResolutionScaleValueEx(DraftQuality.ResolutionQuality);
	if (UTurboTwinGameUserSettings* TurboTwinSettings = Cast<UTurboTwinGameUserSettings>(Settings))
	{
		TurboTwinSettings->HudScale = DraftHudScale / 100.f;
		TurboTwinSettings->HudOpacity = DraftHudOpacity / 100.f;
	}
	Settings->ApplySettings(false);

	if (bVideoModeChanged)
	{
		// Only Keep confirms. Moving or resizing the window does not, and the countdown runs
		// on the core ticker, so it also reverts with the menu closed.
		ConfirmDeadline = FPlatformTime::Seconds() + TurboTwinGraphicsSettings::ConfirmSeconds;
		ConfirmTicker = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateUObject(this, &UTurboTwinGraphicsSettingsWidget::TickConfirm), 0.25f);
	}
	UE_LOG(LogTemp, Log, TEXT("TurboTwinGraphicsSettings: applied %dx%d mode %d, quality level %d, scale %.0f%s"),
		DraftResolution.X, DraftResolution.Y, static_cast<int32>(DraftWindowMode), DraftQuality.GetSingleQualityLevel(),
		DraftQuality.ResolutionQuality, bVideoModeChanged ? TEXT(", waiting for Keep") : TEXT(""));
}

void UTurboTwinGraphicsSettingsWidget::Revert()
{
	if (UGameUserSettings* Settings = TurboTwinGraphicsSettings::GetSettings())
	{
		Settings->LoadSettings(true);
	}
	RefreshDraft();
}

void UTurboTwinGraphicsSettingsWidget::ResetToDetected()
{
	UGameUserSettings* Settings = TurboTwinGraphicsSettings::GetSettings();
	if (UTurboTwinGameUserSettings* TurboTwinSettings = Cast<UTurboTwinGameUserSettings>(Settings))
	{
		TurboTwinSettings->ResetToDetected();
	}
	else if (Settings)
	{
		// A host without the plugin settings class: the engine's own verdict, Epic included.
		Settings->RunHardwareBenchmark();
		Settings->ApplyHardwareBenchmarkResults();
	}
	RefreshDraft();
}

bool UTurboTwinGraphicsSettingsWidget::TickConfirm(float /*DeltaTime*/)
{
	if (FPlatformTime::Seconds() < ConfirmDeadline)
	{
		return true;
	}
	EndConfirm(false); // removing a ticker from inside its own tick is allowed
	return false;
}

void UTurboTwinGraphicsSettingsWidget::EndConfirm(bool bKeep)
{
	if (ConfirmDeadline <= 0.0)
	{
		return;
	}
	ConfirmDeadline = 0.0;
	FTSTicker::RemoveTicker(ConfirmTicker);
	ConfirmTicker.Reset();

	if (UGameUserSettings* Settings = TurboTwinGraphicsSettings::GetSettings())
	{
		if (bKeep)
		{
			Settings->ConfirmVideoMode();
		}
		else
		{
			// Apply already saved the new mode, so a reload would bring it back: put the last
			// confirmed one into effect and save that instead.
			Settings->RevertVideoMode();
			Settings->ApplyResolutionSettings(false);
		}
		Settings->SaveSettings();
	}
	UE_LOG(LogTemp, Log, TEXT("TurboTwinGraphicsSettings: video mode %s"), bKeep ? TEXT("kept") : TEXT("reverted"));
	RefreshDraft();
}

void UTurboTwinGraphicsSettingsWidget::RebuildResolutionOptions()
{
	ResolutionValues.Reset();
	NativeResolution = FIntPoint::ZeroValue;
	if (DraftWindowMode == EWindowMode::Fullscreen)
	{
		TArray<FIntPoint> Supported;
		UKismetSystemLibrary::GetSupportedFullscreenResolutions(Supported);
		for (const FIntPoint& Resolution : Supported)
		{
			ResolutionValues.AddUnique(Resolution);
		}
		// The monitor's own size is the one to recommend; make sure it is on the list.
		NativeResolution = TurboTwinGraphicsSettings::MonitorNativeResolution();
		if (NativeResolution.X > 0 && NativeResolution.Y > 0)
		{
			ResolutionValues.AddUnique(NativeResolution);
		}
	}
	else if (const UGameUserSettings* Settings = TurboTwinGraphicsSettings::GetSettings())
	{
		const FIntPoint Desktop = Settings->GetDesktopResolution();
		for (const FIntPoint& Resolution : TurboTwinGraphicsSettings::WindowedResolutions)
		{
			if (Resolution.X <= Desktop.X && Resolution.Y <= Desktop.Y)
			{
				ResolutionValues.Add(Resolution);
			}
		}
	}
	ResolutionValues.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });

	if (ResolutionValues.Num() > 0 && !ResolutionValues.Contains(DraftResolution))
	{
		DraftResolution = ResolutionValues.Last();
	}

	ResolutionOptions.Reset();
	for (const FIntPoint& Resolution : ResolutionValues)
	{
		ResolutionOptions.Add(MakeShared<FText>(TurboTwinGraphicsSettings::ResolutionText(Resolution, Resolution == NativeResolution)));
	}
	if (ResolutionCombo.IsValid())
	{
		ResolutionCombo->RefreshOptions();
	}
}

TSharedRef<SWidget> UTurboTwinGraphicsSettingsWidget::MakeRow(const FText& Label, const TSharedRef<SWidget>& Control, const FText& ToolTip)
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.f, 8.f)
		[
			// One tooltip on the row covers the label and the closed control; the entries in
			// an open dropdown are a popup with their own tooltips.
			SNew(SHorizontalBox)
			.ToolTipText(ToolTip)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(240.f)
				[
					SNew(STextBlock)
					.Text(Label)
					.Font(TurboTwinGraphicsSettings::Font())
					.ColorAndOpacity(Theme.TextPrimary)
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(360.f)
				[
					Control
				]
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
		];
}

TSharedRef<SWidget> UTurboTwinGraphicsSettingsWidget::MakeCombo(const TArray<TSharedPtr<FText>>& Options, TFunction<FText()> GetLabel,
	TFunction<void(int32)> OnPicked, TFunction<FText(int32)> GetItemToolTip, TSharedPtr<SComboBox<TSharedPtr<FText>>>* OutCombo)
{
	const TArray<TSharedPtr<FText>>* OptionsPtr = &Options;
	TSharedRef<SComboBox<TSharedPtr<FText>>> Combo = SNew(SComboBox<TSharedPtr<FText>>)
		.OptionsSource(OptionsPtr)
		.ComboBoxStyle(&ComboStyle)
		// The label follows the draft, not the combo's own selection, so picking the item the
		// combo last selected must still reach the draft (after a Revert, say).
		.ReselectionTriggersOnSelectionChanged(true)
		.OnGenerateWidget_Lambda([this, OptionsPtr, GetItemToolTip](TSharedPtr<FText> Item) -> TSharedRef<SWidget>
		{
			const int32 Index = OptionsPtr->Find(Item);
			return SNew(STextBlock)
				.Text(Item.IsValid() ? *Item : FText::GetEmpty())
				.ToolTipText(GetItemToolTip && Index != INDEX_NONE ? GetItemToolTip(Index) : FText::GetEmpty())
				.Font(TurboTwinGraphicsSettings::Font())
				.ColorAndOpacity(Theme.TextPrimary);
		})
		.OnSelectionChanged_Lambda([OptionsPtr, OnPicked](TSharedPtr<FText> Item, ESelectInfo::Type /*SelectInfo*/)
		{
			const int32 Index = OptionsPtr->Find(Item);
			if (Index != INDEX_NONE)
			{
				OnPicked(Index);
			}
		})
		[
			SNew(STextBlock)
			.Text_Lambda([GetLabel]() { return GetLabel(); })
			.Font(TurboTwinGraphicsSettings::Font())
			.ColorAndOpacity(Theme.TextPrimary)
		];
	if (OutCombo)
	{
		*OutCombo = Combo;
	}
	return Combo;
}

#undef LOCTEXT_NAMESPACE
