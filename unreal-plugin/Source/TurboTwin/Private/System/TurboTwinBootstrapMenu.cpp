// Copyright 2026 Arvikasoft.

#include "TurboTwinBootstrapMenu.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Misc/ConfigCacheIni.h"
#include "System/TurboTwinBootstrapMenuSubsystem.h"
#include "STDBOrganizationSubsystem.h"
#include "Rendering/DrawElements.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "UI/TurboTwinSystemMenuSubsystem.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "TurboTwinBootstrapMenu"

// Named namespace, not file statics: unity builds merge .cpp files.
namespace TurboTwinBootstrapMenu
{
	/** sRGB bytes -> linear, evaluated at call time (FColor's table is not safe in static init). */
	static FLinearColor Srgb(uint8 R, uint8 G, uint8 B, float A = 1.f)
	{
		FLinearColor Color = FLinearColor::FromSRGBColor(FColor(R, G, B));
		Color.A = A;
		return Color;
	}

	// The in-game HUD palette (the load bar and the project selector dialog use the same values).
	static FLinearColor TextColor() { return Srgb(241, 241, 239); }
	static FLinearColor Muted() { return Srgb(156, 158, 166); }
	static FLinearColor Dim() { return Srgb(111, 114, 120); }
	static FLinearColor Accent() { return Srgb(224, 112, 18); }
	static FLinearColor AccentEdge() { return Srgb(255, 178, 122); }
	static FLinearColor Green() { return Srgb(22, 163, 74); }
	static FLinearColor GreenLight() { return Srgb(74, 222, 128); }
	static FLinearColor Teal() { return Srgb(46, 196, 182); }
	static FLinearColor Bad() { return Srgb(255, 90, 95); }
	static FLinearColor BadText() { return Srgb(255, 179, 181); }

	static FSlateFontInfo Font(const FName Typeface, float Size) { return FCoreStyle::GetDefaultFontStyle(Typeface, Size); }

	/** Small, letter-spaced uppercase line above a title. */
	static FSlateFontInfo EyebrowFont()
	{
		FSlateFontInfo Eyebrow = Font("Bold", 9);
		Eyebrow.LetterSpacing = 160;
		return Eyebrow;
	}

	static FString Megabytes(double Bytes)
	{
		const double MB = Bytes / (1024.0 * 1024.0);
		return MB < 10.0 ? FString::Printf(TEXT("%.1f MB"), MB) : FString::Printf(TEXT("%.0f MB"), MB);
	}

	/** Step and stage state icons. */
	enum class EIcon : uint8
	{
		Done,    // green disc with a check
		Running, // orange ring with a spinning arc
		Pending, // grey ring
		Warning, // red disc with an exclamation mark
	};
}

/** A state icon (TurboTwinBootstrapMenu::EIcon), painted: a disc or ring plus a line glyph. */
class STurboTwinBootstrapIcon : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(STurboTwinBootstrapIcon)
		: _Kind(TurboTwinBootstrapMenu::EIcon::Pending)
		, _Size(22.f)
	{}
		SLATE_ARGUMENT(TurboTwinBootstrapMenu::EIcon, Kind)
		SLATE_ARGUMENT(float, Size)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		using namespace TurboTwinBootstrapMenu;
		Kind = InArgs._Kind;
		Size = InArgs._Size;
		const float Radius = Size * 0.5f;
		switch (Kind)
		{
		case EIcon::Done:    Disc = FSlateRoundedBoxBrush(Srgb(22, 163, 74, 0.25f), Radius, Green(), 1.5f); break;
		case EIcon::Running: Disc = FSlateRoundedBoxBrush(FLinearColor::Transparent, Radius, Srgb(224, 112, 18, 0.3f), 1.5f); break;
		case EIcon::Warning: Disc = FSlateRoundedBoxBrush(Srgb(255, 90, 95, 0.25f), Radius, Bad(), 1.5f); break;
		default:             Disc = FSlateRoundedBoxBrush(FLinearColor::Transparent, Radius, Dim(), 1.5f); break;
		}
	}

	virtual FVector2D ComputeDesiredSize(float /*LayoutScaleMultiplier*/) const override { return FVector2D(Size, Size); }
	virtual bool ComputeVolatility() const override { return Kind == TurboTwinBootstrapMenu::EIcon::Running; }

	virtual int32 OnPaint(const FPaintArgs& /*Args*/, const FGeometry& AllottedGeometry, const FSlateRect& /*MyCullingRect*/,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool /*bParentEnabled*/) const override
	{
		using namespace TurboTwinBootstrapMenu;
		const float Alpha = InWidgetStyle.GetColorAndOpacityTint().A;
		const FPaintGeometry Geometry = AllottedGeometry.ToPaintGeometry(FVector2f(Size, Size), FSlateLayoutTransform());
		// MakeBox fills a rounded box with the tint, never the brush TintColor: pass the fill colour.
		const FLinearColor Fill = Disc.TintColor.GetSpecifiedColor();
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, Geometry, &Disc, ESlateDrawEffect::None, Fill.CopyWithNewOpacity(Fill.A * Alpha));

		// Points in units of the icon size.
		auto Line = [&](TArray<FVector2f> Points, FLinearColor Color)
		{
			for (FVector2f& Point : Points)
			{
				Point *= Size;
			}
			Color.A *= Alpha;
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, Geometry, MoveTemp(Points), ESlateDrawEffect::None, Color, true, 2.f);
		};
		switch (Kind)
		{
		case EIcon::Done:
			Line({ { 0.30f, 0.52f }, { 0.45f, 0.66f }, { 0.71f, 0.37f } }, GreenLight());
			break;
		case EIcon::Warning:
			Line({ { 0.5f, 0.27f }, { 0.5f, 0.58f } }, BadText());
			Line({ { 0.5f, 0.69f }, { 0.5f, 0.75f } }, BadText());
			break;
		case EIcon::Running:
		{
			// A 110 degree arc on the ring, one turn every 1.2 s. Double math: Seconds() is large.
			const float Start = static_cast<float>(FMath::Fmod(FPlatformTime::Seconds(), 1.2) / 1.2) * 2.f * UE_PI;
			const float Radius = 0.5f - 0.75f / Size; // centre of the 1.5 px ring stroke
			constexpr int32 Steps = 12;
			TArray<FVector2f> Arc;
			for (int32 i = 0; i <= Steps; ++i)
			{
				const float Angle = Start + UE_PI * 0.61f * static_cast<float>(i) / Steps;
				Arc.Add(FVector2f(0.5f + Radius * FMath::Cos(Angle), 0.5f + Radius * FMath::Sin(Angle)));
			}
			Line(MoveTemp(Arc), Accent());
			break;
		}
		default:
			break;
		}
		return LayerId + 1;
	}

private:
	TurboTwinBootstrapMenu::EIcon Kind = TurboTwinBootstrapMenu::EIcon::Pending;
	float Size = 22.f;
	FSlateBrush Disc;
};

/** The level download bar: track with a 1 px outline, orange fill, lighter leading edge. */
class STurboTwinBootstrapBar : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(STurboTwinBootstrapBar) {}
		/** Filled share in [0,1]. */
		SLATE_ATTRIBUTE(float, Fraction)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		using namespace TurboTwinBootstrapMenu;
		Fraction = InArgs._Fraction;
		Track = FSlateRoundedBoxBrush(Srgb(36, 38, 44), 3.f, Srgb(58, 61, 69), 1.f);
		Fill = FSlateRoundedBoxBrush(Accent(), 3.f);
	}

	virtual FVector2D ComputeDesiredSize(float /*LayoutScaleMultiplier*/) const override { return FVector2D(100.f, 12.f); }
	virtual bool ComputeVolatility() const override { return true; } // progress moves every frame

	virtual int32 OnPaint(const FPaintArgs& /*Args*/, const FGeometry& AllottedGeometry, const FSlateRect& /*MyCullingRect*/,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool /*bParentEnabled*/) const override
	{
		using namespace TurboTwinBootstrapMenu;
		const float Alpha = InWidgetStyle.GetColorAndOpacityTint().A;
		const FVector2f Local = FVector2f(AllottedGeometry.GetLocalSize());
		const float Share = FMath::Clamp(Fraction.Get(0.f), 0.f, 1.f);
		const float FillW = Local.X * Share;
		auto Box = [&](float Left, float Width, const FSlateBrush* Brush, FLinearColor Color, int32 Layer)
		{
			Color.A *= Alpha;
			FSlateDrawElement::MakeBox(OutDrawElements, Layer,
				AllottedGeometry.ToPaintGeometry(FVector2f(Width, Local.Y), FSlateLayoutTransform(FVector2f(Left, 0.f))),
				Brush, ESlateDrawEffect::None, Color);
		};
		// MakeBox fills a rounded box with the tint, never the brush TintColor: pass the colours here.
		Box(0.f, Local.X, &Track, Srgb(36, 38, 44), LayerId);
		if (FillW >= 1.f)
		{
			Box(0.f, FillW, &Fill, Accent(), LayerId + 1);
		}
		if (Share < 1.f && FillW > 2.f)
		{
			Box(FillW - 2.f, 2.f, FCoreStyle::Get().GetBrush("WhiteBrush"), AccentEdge(), LayerId + 2);
		}
		return LayerId + 2;
	}

private:
	TAttribute<float> Fraction;
	FSlateBrush Track;
	FSlateBrush Fill;
};

/** The house panel accent: a 2 px line along a panel's top edge, orange to yellow to teal. */
/** Darkens the left of the screen, where the menu's text sits, so white type stays legible over a bright globe. */
class STurboTwinBootstrapScrim : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(STurboTwinBootstrapScrim) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& /*InArgs*/) {}

	virtual FVector2D ComputeDesiredSize(float /*LayoutScaleMultiplier*/) const override { return FVector2D(1.f, 1.f); }

	virtual int32 OnPaint(const FPaintArgs& /*Args*/, const FGeometry& AllottedGeometry, const FSlateRect& /*MyCullingRect*/,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool /*bParentEnabled*/) const override
	{
		const float Alpha = InWidgetStyle.GetColorAndOpacityTint().A;
		const float Width = AllottedGeometry.GetLocalSize().X;
		// Solid enough behind the column (about the first third), gone by mid-screen.
		TArray<FSlateGradientStop> Stops;
		Stops.Add(FSlateGradientStop(FVector2D(0.f, 0.f), FLinearColor(0.f, 0.f, 0.f, 0.75f * Alpha)));
		Stops.Add(FSlateGradientStop(FVector2D(Width * 0.3f, 0.f), FLinearColor(0.f, 0.f, 0.f, 0.6f * Alpha)));
		Stops.Add(FSlateGradientStop(FVector2D(Width * 0.55f, 0.f), FLinearColor(0.f, 0.f, 0.f, 0.f)));
		// Orient_Vertical: vertical gradient lines, so the colour changes left to right.
		FSlateDrawElement::MakeGradient(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), MoveTemp(Stops), Orient_Vertical);
		return LayerId;
	}
};

class STurboTwinBootstrapTopLine : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(STurboTwinBootstrapTopLine) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& /*InArgs*/) {}

	virtual FVector2D ComputeDesiredSize(float /*LayoutScaleMultiplier*/) const override { return FVector2D(16.f, 2.f); }

	virtual int32 OnPaint(const FPaintArgs& /*Args*/, const FGeometry& AllottedGeometry, const FSlateRect& /*MyCullingRect*/,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool /*bParentEnabled*/) const override
	{
		using namespace TurboTwinBootstrapMenu;
		const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
		const FLinearColor Stops[3] = { Accent(), Srgb(250, 204, 21), Teal() };
		const float Alpha = InWidgetStyle.GetColorAndOpacityTint().A;
		const FVector2f Local = FVector2f(AllottedGeometry.GetLocalSize());
		// A stepped gradient in 48 slices; FSlateDrawElement::MakeGradient would draw it without steps.
		constexpr int32 Slices = 48;
		const float SliceW = Local.X / Slices;
		for (int32 i = 0; i < Slices; ++i)
		{
			const float T = (static_cast<float>(i) + 0.5f) / Slices;
			const FLinearColor& From = T < 0.5f ? Stops[0] : Stops[1];
			const FLinearColor& To = T < 0.5f ? Stops[1] : Stops[2];
			const float U = T < 0.5f ? T * 2.f : T * 2.f - 1.f;
			FLinearColor Color = From + (To - From) * U;
			Color.A = Alpha;
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
				AllottedGeometry.ToPaintGeometry(FVector2f(SliceW + 0.5f, Local.Y), FSlateLayoutTransform(FVector2f(SliceW * i, 0.f))),
				White, ESlateDrawEffect::None, Color);
		}
		return LayerId;
	}
};

void STurboTwinBootstrapMenu::Construct(const FArguments& InArgs)
{
	using namespace TurboTwinBootstrapMenu;
	World = InArgs._World;

	const FLinearColor PanelFill = Srgb(20, 20, 20, 0.94f);
	PanelBrush = FSlateRoundedBoxBrush(PanelFill, 8.f, Srgb(42, 42, 42), 1.f);
	WarnPanelBrush = FSlateRoundedBoxBrush(PanelFill, 8.f, Srgb(90, 20, 20), 1.f);
	OkPanelBrush = FSlateRoundedBoxBrush(PanelFill, 8.f, Green(), 1.f);
	AvatarBrush = FSlateRoundedBoxBrush(Srgb(52, 55, 62), 15.f);

	// Same construction as the project selector dialog's generated button styles.
	auto Rounded = [](FSlateBrush& Brush, const FLinearColor& Color)
	{
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Color);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Brush.OutlineSettings.CornerRadii = FVector4(4.f, 4.f, 4.f, 4.f);
	};
	PrimaryButtonStyle = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
	Rounded(PrimaryButtonStyle.Normal, Accent());
	Rounded(PrimaryButtonStyle.Hovered, Srgb(240, 134, 44));
	Rounded(PrimaryButtonStyle.Pressed, Srgb(186, 92, 14));
	PrimaryButtonStyle.NormalForeground = FLinearColor::White;
	PrimaryButtonStyle.HoveredForeground = FLinearColor::White;
	PrimaryButtonStyle.PressedForeground = FLinearColor::White;

	SecondaryButtonStyle = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
	Rounded(SecondaryButtonStyle.Normal, Srgb(36, 38, 44));
	Rounded(SecondaryButtonStyle.Hovered, Srgb(58, 61, 69));
	Rounded(SecondaryButtonStyle.Pressed, Srgb(28, 29, 33));
	SecondaryButtonStyle.NormalForeground = TextColor();
	SecondaryButtonStyle.HoveredForeground = TextColor();
	SecondaryButtonStyle.PressedForeground = TextColor();

	GhostButtonStyle = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
	Rounded(GhostButtonStyle.Normal, FLinearColor::Transparent);
	Rounded(GhostButtonStyle.Hovered, Srgb(255, 255, 255, 0.06f));
	Rounded(GhostButtonStyle.Pressed, Srgb(255, 255, 255, 0.10f));
	GhostButtonStyle.NormalForeground = Muted();
	GhostButtonStyle.HoveredForeground = TextColor();
	GhostButtonStyle.PressedForeground = TextColor();

	// Read through GConfig, like GameMapsSettings in the subsystem: no EngineSettings dependency.
	FString Version;
	if (GConfig)
	{
		GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"), TEXT("ProjectVersion"), Version, GGameIni);
	}
	AppVersion = Version.IsEmpty() ? FText::GetEmpty() : FText::Format(LOCTEXT("AppVersion", "Version {0}"), FText::FromString(Version));

	// Only the buttons take the mouse; the world under the menu keeps its input.
	SetVisibility(EVisibility::SelfHitTestInvisible);
	ChildSlot
	[
		SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		[
			SNew(SImage)
			.Image(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.ColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.35f))
			// The project selector leaves the globe and its pins undimmed, and so does the dive.
			.Visibility_Lambda([this]()
			{
				const UTurboTwinBootstrapMenuSubsystem* Selector = GetSelector();
				return Status.Stage == ETurboTwinBootstrapStage::ProjectSelect || (Selector && Selector->IsDiving())
					? EVisibility::Collapsed : EVisibility::HitTestInvisible;
			})
		]
		// Exactly where the dim is off (selector, dive): the left column sits over a bright,
		// undimmed globe, so darken just that side.
		+ SOverlay::Slot()
		[
			SNew(STurboTwinBootstrapScrim)
			.Visibility_Lambda([this]()
			{
				const UTurboTwinBootstrapMenuSubsystem* Selector = GetSelector();
				return Status.Stage == ETurboTwinBootstrapStage::ProjectSelect || (Selector && Selector->IsDiving())
					? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
		]
		+ SOverlay::Slot()
		[
			SAssignNew(ScreenHost, SBox)
			.Visibility(EVisibility::SelfHitTestInvisible)
		]
		// Bottom-right: the bottom-left corner belongs to the map attribution.
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.f, 0.f, 24.f, 16.f))
		[
			SNew(STextBlock)
			.Text(AppVersion)
			.Font(Font("Regular", 9))
			.ColorAndOpacity(Dim())
			.Visibility(AppVersion.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
		]
	];
}

void STurboTwinBootstrapMenu::SetStatus(const FTurboTwinBootstrapStatus& InStatus, double InBytesPerSecond)
{
	Status = InStatus;
	BytesPerSecond = InBytesPerSecond;
	if (!BuiltStage.IsSet() || BuiltStage.GetValue() != Status.Stage)
	{
		Rebuild();
	}
}

void STurboTwinBootstrapMenu::Rebuild()
{
	BuiltStage = Status.Stage;
	switch (Status.Stage)
	{
	case ETurboTwinBootstrapStage::SignIn:
	case ETurboTwinBootstrapStage::WaitingForBrowser:
		ScreenHost->SetContent(BuildSignInScreen());
		break;
	case ETurboTwinBootstrapStage::ProjectSelect:
		ScreenHost->SetContent(BuildProjectSelectScreen());
		break;
	case ETurboTwinBootstrapStage::Downloading:
	case ETurboTwinBootstrapStage::Opening:
	case ETurboTwinBootstrapStage::LoadingSurfaces:
		ScreenHost->SetContent(BuildDownloadScreen());
		break;
	case ETurboTwinBootstrapStage::NoLevel:
	case ETurboTwinBootstrapStage::LevelAppeared:
	case ETurboTwinBootstrapStage::Error:
	case ETurboTwinBootstrapStage::NoRole:
	case ETurboTwinBootstrapStage::RoleGranted:
	case ETurboTwinBootstrapStage::SignInFailed:
		ScreenHost->SetContent(BuildNoticeScreen());
		break;
	default:
		ScreenHost->SetContent(BuildLaunchScreen());
		break;
	}
}

TSharedRef<SWidget> STurboTwinBootstrapMenu::BuildHeader(const FText& Eyebrow, const TAttribute<FText>& Title)
{
	using namespace TurboTwinBootstrapMenu;
	// Before a project connects (the organization connect) there is no project name yet:
	// the organization's stands in.
	const TAttribute<FText> TitleText = Title.IsSet() ? Title : TAttribute<FText>::CreateLambda([this]()
	{
		return FText::FromString(Status.ProjectName.IsEmpty() ? Status.OrganizationName : Status.ProjectName);
	});
	return SNew(SVerticalBox)
		.Visibility(EVisibility::HitTestInvisible)
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(STextBlock)
			.Text(Eyebrow)
			.Font(EyebrowFont())
			.ColorAndOpacity(Muted())
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.f, 4.f, 0.f, 0.f)
		[
			SNew(STextBlock)
			.Text(TitleText)
			.Font(Font("Bold", 46))
			.ColorAndOpacity(TextColor())
			// Wrap, never ellipsize: a cut heading ("Continue in your b...") hides the instruction.
			.AutoWrapText(true)
		];
}

TSharedRef<SWidget> STurboTwinBootstrapMenu::BuildPanel(const FSlateBrush* Brush, bool bTopLine, const TSharedRef<SWidget>& Content)
{
	TSharedRef<SOverlay> Panel = SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(Brush)
			.Padding(FMargin(20.f, 16.f))
			.Visibility(EVisibility::SelfHitTestInvisible)
			[
				Content
			]
		];
	if (bTopLine)
	{
		Panel->AddSlot()
			.VAlign(VAlign_Top)
			.Padding(FMargin(6.f, 0.f))
			[
				SNew(SBox)
				.HeightOverride(2.f)
				.Visibility(EVisibility::HitTestInvisible)
				[
					SNew(STurboTwinBootstrapTopLine)
				]
			];
	}
	return Panel;
}

TSharedRef<SWidget> STurboTwinBootstrapMenu::BuildLaunchScreen()
{
	using namespace TurboTwinBootstrapMenu;

	// Steps: 0 signed in, 1 organization connected, 2 loading project, 3 site level.
	// Connecting covers the org connect (signed in) and a direct-login sign-in (not yet).
	const int32 Current = Status.Stage == ETurboTwinBootstrapStage::Connecting ? (Status.bSignedIn ? 1 : 0)
		: Status.Stage == ETurboTwinBootstrapStage::LoadingProject ? 2
		: 3;
	TSharedRef<SVerticalBox> Steps = SNew(SVerticalBox);
	// The site level step and card rows exist only for a project with a startup map;
	// the config row syncs during the project load, so this is live, not latched.
	const TAttribute<EVisibility> LevelVis = TAttribute<EVisibility>::CreateLambda([this]()
	{
		return Status.StartupMapPackage.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible;
	});
	auto AddStep = [&](int32 Index, const FText& Label, const TAttribute<FText>& Detail, const TAttribute<EVisibility>& StepVis)
	{
		const EIcon Kind = Index < Current ? EIcon::Done : Index == Current ? EIcon::Running : EIcon::Pending;
		Steps->AddSlot()
			.AutoHeight()
			.Padding(0.f, 0.f, 0.f, 14.f)
			[
				SNew(SHorizontalBox)
				.Visibility(StepVis)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.f, 0.f, 14.f, 0.f)
				[
					SNew(STurboTwinBootstrapIcon).Kind(Kind)
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(Label)
					.Font(Font("Regular", 14))
					.ColorAndOpacity(Kind == EIcon::Pending ? Dim() : TextColor())
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				.VAlign(VAlign_Center)
				.Padding(12.f, 0.f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.Text(Detail)
					.Font(Font("Regular", 11))
					.ColorAndOpacity(Muted())
				]
			];
	};
	AddStep(0, LOCTEXT("StepSignedIn", "Signed in"), FText::GetEmpty(), EVisibility::Visible);
	AddStep(1, LOCTEXT("StepOrganization", "Organization connected"),
		Current > 1 ? TAttribute<FText>::CreateLambda([this]() { return FText::FromString(Status.OrganizationName); }) : TAttribute<FText>(FText::GetEmpty()), EVisibility::Visible);
	AddStep(2, LOCTEXT("StepProject", "Loading project"), FText::GetEmpty(), EVisibility::Visible);
	AddStep(3, LOCTEXT("StepLevel", "Site level"), FText::GetEmpty(), LevelVis);

	auto DataRow = [](const FText& Label, const TAttribute<FText>& Value) -> TSharedRef<SWidget>
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			[
				SNew(STextBlock)
				.Text(Label)
				.Font(Font("Regular", 11))
				.ColorAndOpacity(Muted())
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(STextBlock)
				.Text(Value)
				.Font(Font("Bold", 11))
				.ColorAndOpacity(TextColor())
			];
	};

	const TSharedRef<SWidget> Card = BuildPanel(&PanelBrush, /*bTopLine=*/true,
		SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.f, 0.f, 0.f, 14.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("ProjectData", "Project data"))
			.Font(Font("Bold", 13))
			.ColorAndOpacity(TextColor())
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.f, 0.f, 0.f, 8.f)
		[
			DataRow(LOCTEXT("Twins", "Twins"), TAttribute<FText>::CreateLambda([this]()
			{
				return FText::Format(LOCTEXT("TwinsSynced", "{0} synced"), FText::AsNumber(Status.TwinsSynced));
			}))
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			DataRow(LOCTEXT("Surfaces", "Surfaces"), TAttribute<FText>::CreateLambda([this]()
			{
				return FText::AsNumber(Status.SurfaceCount);
			}))
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.f, 18.f, 0.f, 8.f)
		[
			SNew(STextBlock)
			.Visibility(LevelVis)
			.Text(LOCTEXT("SiteLevelHeading", "SITE LEVEL"))
			.Font(EyebrowFont())
			.ColorAndOpacity(Muted())
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SBox)
			.Visibility(LevelVis)
			[
			DataRow(LOCTEXT("OnThisMachine", "On this machine"), TAttribute<FText>::CreateLambda([this]()
			{
				if (Status.bLevelOnThisMachine)
				{
					return LOCTEXT("LevelHere", "yes");
				}
				if (Status.LevelSizeBytes > 0)
				{
					return FText::Format(LOCTEXT("LevelNotHere", "{0}, not yet"), FText::FromString(Megabytes(static_cast<double>(Status.LevelSizeBytes))));
				}
				return LOCTEXT("LevelChecking", "checking");
			}))
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.f, 18.f, 0.f, 0.f)
		[
			SNew(STextBlock)
			.Visibility(LevelVis)
			.Text(LOCTEXT("LaunchFooter", "The site opens by itself once its level is on this machine. Nothing else loads until then."))
			.Font(Font("Regular", 10))
			.ColorAndOpacity(Muted())
			.AutoWrapText(true)
		]);

	return SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		[
			SNew(SBox)
			.VAlign(VAlign_Center)
			.Padding(FMargin(96.f, 48.f))
			.Visibility(EVisibility::HitTestInvisible)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				.VAlign(VAlign_Center)
				.Padding(0.f, 0.f, 48.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 0.f, 0.f, 32.f)
					[
						BuildHeader(Status.ProjectName.IsEmpty() ? LOCTEXT("EyebrowOrganization", "ORGANIZATION") : LOCTEXT("EyebrowProject", "PROJECT"))
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						Steps
					]
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SBox)
					.WidthOverride(380.f)
					[
						Card
					]
				]
			]
		]
		// While still at the organization (no project chosen yet), a stuck or unwanted
		// sign-in is never a dead end: Log out (to switch account) and Quit stay reachable.
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.f, 20.f, 24.f, 0.f))
		[
			SNew(SBox)
			.Visibility_Lambda([this]() { return Status.ProjectName.IsEmpty() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
			[
				BuildAccountCorner()
			]
		];
}

TSharedRef<SWidget> STurboTwinBootstrapMenu::BuildDownloadScreen()
{
	using namespace TurboTwinBootstrapMenu;
	// Downloading and Opening show the level; LoadingSurfaces (the level is up) the ground.
	const bool bSurfaces = Status.Stage == ETurboTwinBootstrapStage::LoadingSurfaces;
	const bool bLevelRow = !bSurfaces || !Status.StartupMapPackage.IsEmpty();

	// Bytes in and in total for the panel: the ground surface paks in LoadingSurfaces,
	// else the level pak (all of it once Opening).
	auto Bytes = [this](double& OutDone, double& OutTotal)
	{
		if (Status.Stage == ETurboTwinBootstrapStage::LoadingSurfaces)
		{
			OutDone = static_cast<double>(Status.SurfaceBytesDone);
			OutTotal = static_cast<double>(Status.SurfaceBytesTotal);
			return;
		}
		OutTotal = static_cast<double>(Status.LevelSizeBytes);
		OutDone = Status.Stage == ETurboTwinBootstrapStage::Opening
			? OutTotal : OutTotal * FMath::Clamp(static_cast<double>(Status.DownloadProgress), 0.0, 1.0);
	};
	auto Fraction = [this, Bytes]() -> float
	{
		if (Status.Stage == ETurboTwinBootstrapStage::Opening)
		{
			return 1.f;
		}
		if (Status.Stage == ETurboTwinBootstrapStage::LoadingSurfaces)
		{
			double Done = 0.0, Total = 0.0;
			Bytes(Done, Total);
			return Total > 0.0 ? static_cast<float>(FMath::Clamp(Done / Total, 0.0, 1.0)) : 0.f;
		}
		return FMath::Clamp(Status.DownloadProgress, 0.f, 1.f);
	};

	auto StageRow = [this](EIcon Kind, const FText& Title, const TAttribute<FText>& Detail) -> TSharedRef<SWidget>
	{
		return BuildPanel(&PanelBrush, /*bTopLine=*/false,
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.f, 0.f, 14.f, 0.f)
			[
				SNew(STurboTwinBootstrapIcon).Kind(Kind)
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.f, 0.f, 16.f, 0.f)
			[
				SNew(SBox)
				.MinDesiredWidth(130.f)
				[
					SNew(STextBlock)
					.Text(Title)
					.Font(Font("Bold", 12))
					.ColorAndOpacity(Kind == EIcon::Pending ? Dim() : TextColor())
				]
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(Detail)
				.Font(Font("Regular", 11))
				.ColorAndOpacity(Muted())
				.AutoWrapText(true)
			]);
	};

	// The ^ next to the percentage on the ground screen: hands over to the HUD's small load bar.
	// A caption to its left says so while it is hovered (the tooltip repeats it, after its delay).
	TSharedRef<SWidget> Minimize = SNullWidget::NullWidget;
	if (bSurfaces)
	{
		const FText Caption = LOCTEXT("MinimizeGroundTip", "Switch to the small load bar");
		const TSharedRef<SButton> MinimizeButton = SNew(SButton)
			.ButtonStyle(&GhostButtonStyle)
			.ToolTipText(Caption)
			.OnClicked_Lambda([this]()
			{
				if (UTurboTwinBootstrapMenuSubsystem* Selector = GetSelector())
				{
					Selector->MinimizeGroundScreen();
				}
				return FReply::Handled();
			})
			[
				SNew(SBox)
				.Padding(FMargin(8.f, 2.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("^")))
					.Font(Font("Bold", 16))
					.ColorAndOpacity(FSlateColor::UseForeground())
				]
			];
		Minimize = SNew(SHorizontalBox)
			.Visibility(EVisibility::SelfHitTestInvisible)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(STextBlock)
				.Text(Caption)
				.Font(Font("Regular", 11))
				.ColorAndOpacity(Muted())
				.Visibility_Lambda([Button = TWeakPtr<SButton>(MinimizeButton)]()
				{
					const TSharedPtr<SButton> Pinned = Button.Pin();
					return Pinned.IsValid() && Pinned->IsHovered() ? EVisibility::HitTestInvisible : EVisibility::Hidden;
				})
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				MinimizeButton
			];
	}

	const TSharedRef<SWidget> Progress = BuildPanel(&PanelBrush, /*bTopLine=*/true,
		SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			.VAlign(VAlign_Bottom)
			[
				SNew(STextBlock)
				.Text_Lambda([this]() -> FText
				{
					switch (Status.Stage)
					{
					case ETurboTwinBootstrapStage::Opening:
						return LOCTEXT("OpeningTitle", "Opening the site");
					case ETurboTwinBootstrapStage::LoadingSurfaces:
						return Status.SurfaceBytesTotal > 0
							? LOCTEXT("SurfacesTitle", "Downloading the ground surfaces") : LOCTEXT("SurfacesPreparingTitle", "Preparing the ground");
					default:
						return LOCTEXT("DownloadingTitle", "Downloading the site level");
					}
				})
				.Font(Font("Bold", 15))
				.ColorAndOpacity(TextColor())
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Bottom)
			[
				SNew(STextBlock)
				.Text_Lambda([this, Fraction]() -> FText
				{
					if (Status.Stage == ETurboTwinBootstrapStage::Downloading && Status.DownloadProgress < 0.f)
					{
						return FText::GetEmpty();
					}
					return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::FloorToInt(Fraction() * 100.f)));
				})
				.Font(Font("Bold", 28))
				.ColorAndOpacity(TextColor())
			]
			// Ground screen only: ^ swaps this panel for the HUD's small load bar.
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(10.f, 0.f, 0.f, 0.f)
			[
				Minimize
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.f, 12.f, 0.f, 10.f)
		[
			SNew(SBox)
			.HeightOverride(12.f)
			[
				SNew(STurboTwinBootstrapBar)
				.Fraction_Lambda([Fraction]() { return Fraction(); })
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(STextBlock)
				.Text_Lambda([Bytes]() -> FText
				{
					double Done = 0.0, Size = 0.0;
					Bytes(Done, Size);
					if (Size <= 0.0)
					{
						return FText::GetEmpty();
					}
					return FText::Format(LOCTEXT("BytesOf", "{0} of {1}"), FText::FromString(Megabytes(Done)), FText::FromString(Megabytes(Size)));
				})
				.Font(Font("Regular", 11))
				.ColorAndOpacity(TextColor())
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(STextBlock)
				.Text_Lambda([this, Bytes]() -> FText
				{
					// Rate and time left only once the subsystem has two samples.
					const bool bSampled = Status.Stage == ETurboTwinBootstrapStage::Downloading || Status.Stage == ETurboTwinBootstrapStage::LoadingSurfaces;
					double Done = 0.0, Size = 0.0;
					Bytes(Done, Size);
					if (!bSampled || BytesPerSecond <= 0.0 || Size <= 0.0)
					{
						return FText::GetEmpty();
					}
					const double Remaining = FMath::Max(Size - Done, 0.0);
					const int32 Seconds = static_cast<int32>(FMath::CeilToDouble(Remaining / BytesPerSecond));
					FString Line = FString::Printf(TEXT("  ·  %.1f MB/s"), BytesPerSecond / (1024.0 * 1024.0));
					if (Seconds >= 90)
					{
						Line += FString::Printf(TEXT("  ·  about %d minutes left"), static_cast<int32>(FMath::CeilToDouble(Seconds / 60.0)));
					}
					else if (Seconds > 1)
					{
						Line += FString::Printf(TEXT("  ·  about %d seconds left"), Seconds);
					}
					else if (Seconds == 1)
					{
						Line += TEXT("  ·  about 1 second left");
					}
					return FText::FromString(Line);
				})
				.Font(Font("Regular", 11))
				.ColorAndOpacity(Muted())
			]
		]);

	return SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.Padding(FMargin(48.f))
		// The ground screen's ^ takes the mouse; nothing else on this screen does.
		.Visibility(bSurfaces ? EVisibility::SelfHitTestInvisible : EVisibility::HitTestInvisible)
		[
			SNew(SBox)
			.WidthOverride(760.f)
			.Visibility(EVisibility::SelfHitTestInvisible)
			[
				SNew(SVerticalBox)
				.Visibility(EVisibility::SelfHitTestInvisible)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 0.f, 0.f, 28.f)
				[
					BuildHeader(LOCTEXT("EyebrowOpening", "OPENING SITE"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 0.f, 0.f, 12.f)
				[
					Progress
				]
				// No Level row on the ground screen of a project without a startup map.
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 0.f, 0.f, bLevelRow ? 8.f : 0.f)
				[
					!bLevelRow ? SNullWidget::NullWidget
					: StageRow(bSurfaces ? EIcon::Done : EIcon::Running, LOCTEXT("StageLevel", "Level"), TAttribute<FText>::CreateLambda([this]()
					{
						if (Status.Stage == ETurboTwinBootstrapStage::LoadingSurfaces)
						{
							return LOCTEXT("LevelOpen", "The site map is open.");
						}
						const FText Now = Status.Stage == ETurboTwinBootstrapStage::Opening
							? LOCTEXT("LevelOpeningNow", "Opening now.") : LOCTEXT("LevelDownloadingNow", "Downloading now.");
						if (Status.LevelSizeBytes <= 0)
						{
							return FText::Format(LOCTEXT("LevelDetailNoSize", "The site map. {0}"), Now);
						}
						return FText::Format(LOCTEXT("LevelDetail", "The site map, {0}. {1}"),
							FText::FromString(Megabytes(static_cast<double>(Status.LevelSizeBytes))), Now);
					}))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 0.f, 0.f, 8.f)
				[
					StageRow(bSurfaces ? EIcon::Running : EIcon::Pending, LOCTEXT("StageSurfaces", "Ground surfaces"), TAttribute<FText>::CreateLambda([this]()
					{
						if (Status.Stage == ETurboTwinBootstrapStage::LoadingSurfaces)
						{
							return FText::Format(LOCTEXT("SurfacesReady", "{0} of {1} ready"), Status.SurfacesSettled, Status.SurfaceCount);
						}
						return FText::Format(LOCTEXT("SurfacesDetail", "{0} {0}|plural(one=surface,other=surfaces). Loads once the level is up."),
							Status.SurfaceCount);
					}))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 0.f, 0.f, 20.f)
				[
					StageRow(EIcon::Pending, LOCTEXT("StageTwins", "Twins"), TAttribute<FText>::CreateLambda([this]()
					{
						return FText::Format(LOCTEXT("TwinsDetail", "{0} {0}|plural(one=twin,other=twins), {1} {1}|plural(one=asset,other=assets). After the ground, largest first."),
							Status.TwinsSynced, Status.ModelCount);
					}))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(bSurfaces ? LOCTEXT("SurfacesFooter", "The site is ready once the ground is in.")
						: LOCTEXT("DownloadFooter", "The site opens by itself when the level is ready."))
					.Font(Font("Regular", 11))
					.ColorAndOpacity(Muted())
				]
			]
		];
}

TSharedRef<SWidget> STurboTwinBootstrapMenu::BuildNoticeScreen()
{
	using namespace TurboTwinBootstrapMenu;
	const ETurboTwinBootstrapStage Stage = Status.Stage;
	const bool bAppeared = Stage == ETurboTwinBootstrapStage::LevelAppeared || Stage == ETurboTwinBootstrapStage::RoleGranted;
	const bool bWaiting = Stage == ETurboTwinBootstrapStage::NoLevel || Stage == ETurboTwinBootstrapStage::NoRole;

	FText Title;
	TAttribute<FText> Body;
	switch (Stage)
	{
	case ETurboTwinBootstrapStage::NoRole:
		Title = LOCTEXT("NoRoleTitle", "You have no role in this project");
		Body = LOCTEXT("NoRoleBody", "Your account is signed in but has no access to this project yet. Contact a project admin to resolve the issue. "
			"This screen updates by itself once a role has been provisioned.");
		break;
	case ETurboTwinBootstrapStage::RoleGranted:
		Title = LOCTEXT("RoleGrantedTitle", "A role was just provisioned for you");
		Body = LOCTEXT("RoleGrantedBody", "You now have access to this project. Try again loads it.");
		break;
	case ETurboTwinBootstrapStage::LevelAppeared:
		Title = LOCTEXT("AppearedTitle", "A site level was just published for this project");
		Body = TAttribute<FText>::CreateLambda([this]()
		{
			if (Status.LevelSizeBytes <= 0)
			{
				return LOCTEXT("AppearedBodyNoSize", "Published a moment ago. Try again downloads it and opens the site.");
			}
			return FText::Format(LOCTEXT("AppearedBody", "Published a moment ago, {0}. Try again downloads it and opens the site."),
				FText::FromString(Megabytes(static_cast<double>(Status.LevelSizeBytes))));
		});
		break;
	case ETurboTwinBootstrapStage::SignInFailed:
		Title = LOCTEXT("SignInFailedTitle", "Sign-in did not complete");
		Body = TAttribute<FText>::CreateLambda([this]()
		{
			return Status.FailReason.IsEmpty() ? LOCTEXT("SignInFailedNoReason", "No reason was reported. Try again starts the sign-in once more.")
				: FText::FromString(Status.FailReason);
		});
		break;
	case ETurboTwinBootstrapStage::Error:
		Title = LOCTEXT("ErrorTitle", "The site level could not be opened");
		Body = TAttribute<FText>::CreateLambda([this]()
		{
			return Status.FailReason.IsEmpty() ? LOCTEXT("ErrorNoReason", "No reason was reported.") : FText::FromString(Status.FailReason);
		});
		break;
	default: // NoLevel
		Title = LOCTEXT("NoLevelTitle", "No site level is published for this project");
		Body = LOCTEXT("NoLevelBody", "The site cannot open without its level. Contact a project admin to resolve the issue. "
			"This screen updates by itself once a level is published.");
		break;
	}

	auto Button = [this](const FButtonStyle* Style, const FText& Label, const FOnClicked& OnClicked)
	{
		return BuildButton(Style, Label, OnClicked);
	};
	TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox).Visibility(EVisibility::SelfHitTestInvisible);
	// Try again leads, Quit follows (mockup screen 3b).
	if (!bWaiting)
	{
		Buttons->AddSlot()
			.AutoWidth()
			.Padding(0.f, 0.f, 10.f, 0.f)
			[
				Button(&PrimaryButtonStyle, LOCTEXT("TryAgain", "Try again"), FOnClicked::CreateSP(this, &STurboTwinBootstrapMenu::HandleRetryClicked))
			];
	}
	Buttons->AddSlot()
		.AutoWidth()
		[
			Button(&SecondaryButtonStyle, LOCTEXT("Quit", "Quit"), FOnClicked::CreateSP(this, &STurboTwinBootstrapMenu::HandleQuitClicked))
		];

	// The card holds only the message; the buttons sit below it.
	const TSharedRef<SWidget> Card = BuildPanel(bAppeared ? &OkPanelBrush : &WarnPanelBrush, /*bTopLine=*/false,
		SNew(SHorizontalBox)
		.Visibility(EVisibility::HitTestInvisible)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Top)
		.Padding(0.f, 2.f, 16.f, 0.f)
		[
			SNew(STurboTwinBootstrapIcon)
			.Kind(bAppeared ? EIcon::Done : EIcon::Warning)
			.Size(28.f)
		]
		+ SHorizontalBox::Slot()
		.FillWidth(1.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Text(Title)
				.Font(Font("Bold", 14))
				.ColorAndOpacity(bAppeared ? GreenLight() : BadText())
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 8.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text(Body)
				.Font(Font("Regular", 12))
				.ColorAndOpacity(Srgb(208, 208, 204))
				.AutoWrapText(true)
			]
		]);

	// Left-aligned like the launch screen (screen 1), not centred.
	return SNew(SBox)
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Center)
		.Padding(FMargin(96.f, 48.f))
		.Visibility(EVisibility::SelfHitTestInvisible)
		[
			SNew(SBox)
			.WidthOverride(640.f)
			.Visibility(EVisibility::SelfHitTestInvisible)
			[
				SNew(SVerticalBox)
				.Visibility(EVisibility::SelfHitTestInvisible)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 0.f, 0.f, 30.f)
				[
					Stage == ETurboTwinBootstrapStage::SignInFailed
						? BuildHeader(LOCTEXT("EyebrowSignIn", "SIGN IN"), LOCTEXT("SignInHeading", "Sign in"))
						: BuildHeader(LOCTEXT("EyebrowNotice", "PROJECT"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 0.f, 0.f, 30.f)
				[
					Card
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Left)
				[
					Buttons
				]
			]
		];
}

TSharedRef<SWidget> STurboTwinBootstrapMenu::BuildButton(const FButtonStyle* Style, const FText& Label, const FOnClicked& OnClicked)
{
	using namespace TurboTwinBootstrapMenu;
	return SNew(SButton)
		.ButtonStyle(Style)
		.OnClicked(OnClicked)
		[
			SNew(SBox)
			.Padding(FMargin(22.f, 8.f))
			[
				SNew(STextBlock)
				.Text(Label)
				.Font(Font("Bold", 12))
				.ColorAndOpacity(FSlateColor::UseForeground())
			]
		];
}

TSharedRef<SWidget> STurboTwinBootstrapMenu::BuildSignInScreen()
{
	using namespace TurboTwinBootstrapMenu;
	const bool bWaiting = Status.Stage == ETurboTwinBootstrapStage::WaitingForBrowser;

	TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox).Visibility(EVisibility::SelfHitTestInvisible);
	if (bWaiting)
	{
		Buttons->AddSlot()
			.AutoWidth()
			[
				BuildButton(&SecondaryButtonStyle, LOCTEXT("Cancel", "Cancel"),
					FOnClicked::CreateSPLambda(this, [this]() { return DeferToSubsystem([](UTurboTwinSubsystem& Twins) { Twins.CancelSessionFlow(); }); }))
			];
	}
	else
	{
		Buttons->AddSlot()
			.AutoWidth()
			.Padding(0.f, 0.f, 10.f, 0.f)
			[
				BuildButton(&PrimaryButtonStyle, LOCTEXT("Login", "Login"),
					FOnClicked::CreateSPLambda(this, [this]() { return DeferToSubsystem([](UTurboTwinSubsystem& Twins) { Twins.BeginLogin(); }); }))
			];
		Buttons->AddSlot()
			.AutoWidth()
			[
				BuildButton(&SecondaryButtonStyle, LOCTEXT("Quit", "Quit"), FOnClicked::CreateSP(this, &STurboTwinBootstrapMenu::HandleQuitClicked))
			];
	}

	const TSharedRef<SWidget> Card = BuildPanel(&PanelBrush, /*bTopLine=*/true,
		SNew(SHorizontalBox)
		.Visibility(EVisibility::HitTestInvisible)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Top)
		.Padding(0.f, 0.f, 16.f, 0.f)
		[
			SNew(STurboTwinBootstrapIcon)
			.Kind(bWaiting ? EIcon::Running : EIcon::Pending)
		]
		+ SHorizontalBox::Slot()
		.FillWidth(1.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Text(bWaiting
					? LOCTEXT("WaitingBody", "A sign-in page opened in your browser. Come back here once you are signed in.")
					: LOCTEXT("SignInBody", "Sign in with your account to see your projects."))
				.Font(Font("Regular", 12))
				.ColorAndOpacity(Srgb(208, 208, 204))
				.AutoWrapText(true)
			]
			// Why the last attempt ended (a cancel, a logout), when the flow said so.
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 8.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return FText::FromString(Status.FailReason); })
				.Visibility_Lambda([this, bWaiting]() { return bWaiting || Status.FailReason.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
				.Font(Font("Regular", 11))
				.ColorAndOpacity(Muted())
				.AutoWrapText(true)
			]
		]);

	return SNew(SBox)
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Center)
		.Padding(FMargin(96.f, 48.f))
		.Visibility(EVisibility::SelfHitTestInvisible)
		[
			SNew(SBox)
			.WidthOverride(560.f)
			.Visibility(EVisibility::SelfHitTestInvisible)
			[
				SNew(SVerticalBox)
				.Visibility(EVisibility::SelfHitTestInvisible)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 0.f, 0.f, 30.f)
				[
					BuildHeader(LOCTEXT("EyebrowSignIn", "SIGN IN"),
						bWaiting ? LOCTEXT("WaitingHeading", "Continue in your browser") : LOCTEXT("SignInHeading", "Sign in"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 0.f, 0.f, 30.f)
				[
					Card
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Left)
				[
					Buttons
				]
			]
		];
}

TSharedRef<SWidget> STurboTwinBootstrapMenu::BuildProjectSelectScreen()
{
	using namespace TurboTwinBootstrapMenu;
	bProjectListOpen = false;
	ProjectFilter.Reset();

	// Everything reads the selection every frame, so the arrows and pin clicks need no rebuild.
	auto Selected = [this]() -> const FTurboTwinProjectInfo*
	{
		const UTurboTwinBootstrapMenuSubsystem* Selector = GetSelector();
		return Selector ? Selector->GetSelectedProject() : nullptr;
	};
	auto ProjectCount = [this]()
	{
		const UTurboTwinBootstrapMenuSubsystem* Selector = GetSelector();
		return Selector ? Selector->GetSelectorProjectCount() : 0;
	};
	auto VisibleIf = [](TFunction<bool()> Test, EVisibility Shown = EVisibility::HitTestInvisible)
	{
		return TAttribute<EVisibility>::CreateLambda([Test = MoveTemp(Test), Shown]() { return Test() ? Shown : EVisibility::Collapsed; });
	};

	// A long name steps the title down so it stays on the column (small screens included).
	const TAttribute<FSlateFontInfo> TitleFont = TAttribute<FSlateFontInfo>::CreateLambda([Selected]()
	{
		const FTurboTwinProjectInfo* Project = Selected();
		const int32 Len = Project ? Project->DisplayName.Len() : 0;
		return Font("Bold", Len > 34 ? 29 : Len > 22 ? 36 : 46);
	});
	// At most 40% of the screen, so a narrow viewport keeps the globe clear.
	const TAttribute<FOptionalSize> ColumnWidth = TAttribute<FOptionalSize>::CreateLambda([this]()
	{
		const float ScreenWidth = GetCachedGeometry().GetLocalSize().X;
		return FOptionalSize(ScreenWidth > 0.f ? FMath::Min(560.f, ScreenWidth * 0.4f) : 560.f);
	});

	// West/east arrows: small, and hovering one names the project it would select.
	auto Arrow = [this](int32 Direction, const FText& Glyph)
	{
		return SNew(SButton)
			.ButtonStyle(&SecondaryButtonStyle)
			.ContentPadding(FMargin(0.f))
			.ToolTipText_Lambda([this, Direction]()
			{
				const UTurboTwinBootstrapMenuSubsystem* Selector = GetSelector();
				const FTurboTwinProjectInfo* Target = Selector ? Selector->GetStepTarget(Direction) : nullptr;
				return Target ? FText::FromString(Target->DisplayName) : FText::GetEmpty();
			})
			.OnClicked_Lambda([this, Direction]()
			{
				if (UTurboTwinBootstrapMenuSubsystem* Selector = GetSelector())
				{
					Selector->StepProjectSelection(Direction);
				}
				return FReply::Handled();
			})
			[
				SNew(SBox)
				.WidthOverride(30.f)
				.HeightOverride(30.f)
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(Glyph)
					.Font(Font("Bold", 10))
					.ColorAndOpacity(FSlateColor::UseForeground())
				]
			];
	};
	const TAttribute<FText> Counter = TAttribute<FText>::CreateLambda([this]()
	{
		const UTurboTwinBootstrapMenuSubsystem* Selector = GetSelector();
		const int32 Placed = Selector ? Selector->GetPlacedProjectCount() : 0;
		const int32 Index = Selector ? Selector->GetSelectedPlacedIndex() : INDEX_NONE;
		return Index == INDEX_NONE
			? FText::Format(LOCTEXT("CounterOff", "- / {0}"), Placed)
			: FText::Format(LOCTEXT("Counter", "{0} / {1}"), Index + 1, Placed);
	});
	auto HasArrows = [this]()
	{
		const UTurboTwinBootstrapMenuSubsystem* Selector = GetSelector();
		return Selector && (Selector->GetPlacedProjectCount() > 1
			|| (Selector->GetPlacedProjectCount() == 1 && Selector->GetSelectedPlacedIndex() == INDEX_NONE));
	};

	const TSharedRef<SWidget> Column = SNew(SVerticalBox)
		.Visibility(EVisibility::SelfHitTestInvisible)
		// Projects to choose from.
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SVerticalBox)
			.Visibility(VisibleIf([ProjectCount]() { return ProjectCount() > 0; }, EVisibility::SelfHitTestInvisible))
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Text_Lambda([Selected]()
				{
					const FTurboTwinProjectInfo* Project = Selected();
					return Project ? FText::FromString(Project->DisplayName) : FText::GetEmpty();
				})
				.Font(TitleFont)
				.ColorAndOpacity(TextColor())
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 14.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text_Lambda([Selected]()
				{
					const FTurboTwinProjectInfo* Project = Selected();
					return Project ? FText::FromString(Project->Description) : FText::GetEmpty();
				})
				.Visibility(VisibleIf([Selected]() { const FTurboTwinProjectInfo* P = Selected(); return P && !P->Description.IsEmpty(); }))
				.Font(Font("Regular", 12))
				.ColorAndOpacity(Srgb(208, 208, 204))
				.AutoWrapText(true)
			]
			// The flow's last word (a disconnect, a timed-out connect).
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 10.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return FText::FromString(Status.FailReason); })
				.Visibility(VisibleIf([this]() { return !Status.FailReason.IsEmpty(); }))
				.Font(Font("Regular", 11))
				.ColorAndOpacity(Muted())
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Left)
			.Padding(0.f, 28.f, 0.f, 0.f)
			[
				SNew(SBox)
				.WidthOverride(168.f)
				[
					SNew(SButton)
					.ButtonStyle(&PrimaryButtonStyle)
					.HAlign(HAlign_Center)
					.ContentPadding(FMargin(0.f, 10.f))
					.OnClicked(this, &STurboTwinBootstrapMenu::HandleConfirmClicked)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("Enter", "Enter"))
						.Font(Font("Bold", 12))
						.ColorAndOpacity(FSlateColor::UseForeground())
					]
				]
			]
			// Acting (Enter) above, browsing (arrows, list) below.
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Left)
			.Padding(0.f, 22.f, 0.f, 0.f)
			[
				SNew(SBox)
				.WidthOverride(260.f)
				.HeightOverride(1.f)
				[
					SNew(SImage)
					.Image(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.ColorAndOpacity(Srgb(52, 55, 62))
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Left)
			.Padding(0.f, 18.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				.Visibility(VisibleIf(HasArrows, EVisibility::SelfHitTestInvisible))
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					Arrow(-1, LOCTEXT("ProjectWest", "<"))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SBox)
					.MinDesiredWidth(48.f)
					.HAlign(HAlign_Center)
					[
						SNew(STextBlock)
						.Text(Counter)
						.Font(Font("Regular", 10))
						.ColorAndOpacity(Srgb(201, 203, 209))
					]
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					Arrow(1, LOCTEXT("ProjectEast", ">"))
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Left)
			.Padding(0.f, 8.f, 0.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&GhostButtonStyle)
				.ContentPadding(FMargin(0.f, 10.f, 6.f, 10.f))
				.OnClicked_Lambda([this]()
				{
					bProjectListOpen = !bProjectListOpen;
					ProjectFilter.Reset();
					RebuildProjectList();
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text_Lambda([ProjectCount]() { return FText::Format(LOCTEXT("AllProjects", "All projects ({0})"), ProjectCount()); })
					.Font(Font("Bold", 10))
					.ColorAndOpacity(FSlateColor::UseForeground())
				]
			]
		]
		// Signed in, but nothing shared with this user.
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SVerticalBox)
			.Visibility(VisibleIf([ProjectCount]() { return ProjectCount() == 0; }))
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Text(LOCTEXT("NoProjectsTitle", "No projects yet"))
				.Font(Font("Bold", 38))
				.ColorAndOpacity(TextColor())
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 14.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text_Lambda([this]()
				{
					// Name the account: a remembered sign-in can be a different account than the user expects.
					const USTDBOrganizationSubsystem* Org = GEngine ? GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>() : nullptr;
					const FString User = Org ? Org->GetUsername() : FString();
					return FText::Format(LOCTEXT("NoProjectsBody", "Signed in as {0}, but no project in {1} is shared with this account. Ask an org admin for access, or log out (top right) to switch account."),
						FText::FromString(User.IsEmpty() ? TEXT("this account") : User),
						FText::FromString(Status.OrganizationName.IsEmpty() ? TEXT("this organization") : Status.OrganizationName));
				})
				.Font(Font("Regular", 12))
				.ColorAndOpacity(Srgb(208, 208, 204))
				.AutoWrapText(true)
			]
		];

	// "All projects": a filterable list beside the column.
	const TSharedRef<SWidget> ListPanel = SNew(SBox)
		.WidthOverride(380.f)
		.MaxDesiredHeight(520.f)
		.Visibility_Lambda([this, ProjectCount]() { return bProjectListOpen && ProjectCount() > 0 ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		[
			BuildPanel(&PanelBrush, /*bTopLine=*/true,
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("AllProjectsTitle", "All projects"))
						.Font(Font("Bold", 12))
						.ColorAndOpacity(TextColor())
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SButton)
						.ButtonStyle(&GhostButtonStyle)
						.ContentPadding(FMargin(10.f, 6.f))
						.OnClicked_Lambda([this]() { bProjectListOpen = false; return FReply::Handled(); })
						[
							SNew(STextBlock)
							.Text(LOCTEXT("CloseList", "Close"))
							.Font(Font("Bold", 10))
							.ColorAndOpacity(FSlateColor::UseForeground())
						]
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 10.f, 0.f, 6.f)
				[
					SNew(SEditableTextBox)
					.HintText(LOCTEXT("FilterHint", "Type to filter"))
					.OnTextChanged_Lambda([this](const FText& Text)
					{
						ProjectFilter = Text.ToString();
						RebuildProjectList();
					})
				]
				+ SVerticalBox::Slot()
				.FillHeight(1.f)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						SAssignNew(ProjectListBox, SVerticalBox)
					]
				])
		];

	// While the org reads where the projects are (a second or two), the globe has no pins yet.
	const TSharedRef<SWidget> FindingSites = SNew(SBorder)
		.BorderImage(&PanelBrush)
		.Padding(FMargin(14.f, 8.f))
		.Visibility(VisibleIf([this]() { const UTurboTwinBootstrapMenuSubsystem* Selector = GetSelector(); return Selector && Selector->AreProjectLocationsPending(); }))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.f, 0.f, 10.f, 0.f)
			[
				SNew(STurboTwinBootstrapIcon)
				.Kind(EIcon::Running)
				.Size(16.f)
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("FindingSites", "Finding project sites..."))
				.Font(Font("Regular", 10))
				.ColorAndOpacity(Srgb(201, 203, 209))
			]
		];

	return SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		[
			SNew(SBox)
			.HAlign(HAlign_Left)
			.VAlign(VAlign_Center)
			.Padding(FMargin(96.f, 48.f))
			.Visibility(EVisibility::SelfHitTestInvisible)
			[
				SNew(SHorizontalBox)
				.Visibility(EVisibility::SelfHitTestInvisible)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SBox)
					.WidthOverride(ColumnWidth)
					.Visibility(EVisibility::SelfHitTestInvisible)
					[
						Column
					]
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(24.f, 0.f, 0.f, 0.f)
				[
					ListPanel
				]
			]
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.f, 0.f, 0.f, 120.f))
		[
			FindingSites
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.f, 20.f, 24.f, 0.f))
		[
			BuildAccountCorner()
		];
}

void STurboTwinBootstrapMenu::RebuildProjectList()
{
	using namespace TurboTwinBootstrapMenu;
	if (!ProjectListBox.IsValid())
	{
		return;
	}
	ProjectListBox->ClearChildren();

	const UTurboTwinBootstrapMenuSubsystem* Selector = GetSelector();
	if (!Selector)
	{
		return;
	}
	const FTurboTwinProjectInfo* Current = Selector->GetSelectedProject();
	const FString Filter = ProjectFilter.TrimStartAndEnd();

	bool bAny = false;
	auto AddGroup = [&](const FText& Title, bool bPlaced)
	{
		TArray<const FTurboTwinProjectInfo*> Rows;
		for (const FTurboTwinProjectInfo& Project : Selector->GetSelectorProjects())
		{
			if (Project.bHasLocation == bPlaced && (Filter.IsEmpty() || Project.DisplayName.Contains(Filter)))
			{
				Rows.Add(&Project);
			}
		}
		if (Rows.Num() == 0)
		{
			return;
		}
		bAny = true;
		ProjectListBox->AddSlot()
			.AutoHeight()
			.Padding(0.f, 10.f, 0.f, 4.f)
			[
				SNew(STextBlock)
				.Text(Title)
				.Font(EyebrowFont())
				.ColorAndOpacity(Dim())
			];
		for (const FTurboTwinProjectInfo* Project : Rows)
		{
			const FString Module = Project->ModuleName;
			const bool bCurrent = Current && Current->ModuleName == Module;
			ProjectListBox->AddSlot()
				.AutoHeight()
				[
					SNew(SButton)
					.ButtonStyle(&GhostButtonStyle)
					.ContentPadding(FMargin(10.f, 9.f))
					.OnClicked_Lambda([this, Module]()
					{
						if (UTurboTwinBootstrapMenuSubsystem* Sel = GetSelector())
						{
							Sel->SelectProject(Module);
						}
						bProjectListOpen = false;
						return FReply::Handled();
					})
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.FillWidth(1.f)
						.VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(Project->DisplayName))
							.Font(Font("Regular", 12))
							.ColorAndOpacity(bCurrent ? FSlateColor(AccentEdge()) : FSlateColor(TextColor()))
							.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						]
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						.Padding(12.f, 0.f, 0.f, 0.f)
						[
							SNew(STextBlock)
							.Text(FText::FromString(Project->RoleName.ToUpper()))
							.Font(EyebrowFont())
							.ColorAndOpacity(Dim())
						]
					]
				];
		}
	};
	AddGroup(LOCTEXT("OnTheMap", "ON THE MAP"), /*bPlaced=*/true);
	AddGroup(LOCTEXT("NotOnTheMap", "NOT ON THE MAP"), /*bPlaced=*/false);

	if (!bAny)
	{
		ProjectListBox->AddSlot()
			.AutoHeight()
			.Padding(10.f, 12.f)
			[
				SNew(STextBlock)
				.Text(FText::Format(LOCTEXT("NoMatch", "No project matches \"{0}\"."), FText::FromString(Filter)))
				.Font(Font("Regular", 11))
				.ColorAndOpacity(Muted())
			];
	}
}

TSharedRef<SWidget> STurboTwinBootstrapMenu::BuildAccountCorner()
{
	using namespace TurboTwinBootstrapMenu;
	auto UserName = []()
	{
		const USTDBOrganizationSubsystem* Org = GEngine ? GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>() : nullptr;
		return Org ? Org->GetUsername() : FString();
	};
	auto Ghost = [this](const FText& Label, const FOnClicked& OnClicked)
	{
		return SNew(SButton)
			.ButtonStyle(&GhostButtonStyle)
			.ContentPadding(FMargin(10.f, 12.f))
			.OnClicked(OnClicked)
			[
				SNew(STextBlock)
				.Text(Label)
				.Font(Font("Bold", 10))
				.ColorAndOpacity(FSlateColor::UseForeground())
			];
	};

	return SNew(SBorder)
		.BorderImage(&PanelBrush)
		.Padding(FMargin(12.f, 6.f, 6.f, 6.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.f, 0.f, 10.f, 0.f)
			[
				SNew(SBorder)
				.BorderImage(&AvatarBrush)
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.Padding(0.f)
				[
					SNew(SBox)
					.WidthOverride(30.f)
					.HeightOverride(30.f)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text_Lambda([UserName]() { const FString Name = UserName(); return FText::FromString(Name.IsEmpty() ? FString() : Name.Left(1).ToUpper()); })
						.Font(Font("Bold", 11))
						.ColorAndOpacity(TextColor())
					]
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.f, 0.f, 10.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text_Lambda([UserName]() { return FText::FromString(UserName()); })
					.Font(Font("Regular", 10))
					.ColorAndOpacity(TextColor())
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text_Lambda([this]() { return FText::FromString(Status.OrganizationName); })
					.Font(Font("Regular", 9))
					.ColorAndOpacity(Muted())
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				Ghost(LOCTEXT("Logout", "Log out"),
					FOnClicked::CreateSPLambda(this, [this]() { return DeferToSubsystem([](UTurboTwinSubsystem& Twins) { Twins.Logout(); }); }))
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				// The system menu (graphics settings, controls) before any session exists; its
				// Disconnect entry hides itself while there is no session.
				Ghost(LOCTEXT("Settings", "Settings"), FOnClicked::CreateSPLambda(this, [this]()
				{
					// The local player directly, not through a controller: the startup map may have none.
					const ULocalPlayer* LocalPlayer = GEngine && World.IsValid() ? GEngine->GetFirstGamePlayer(World.Get()) : nullptr;
					if (UTurboTwinSystemMenuSubsystem* Menu = ULocalPlayer::GetSubsystem<UTurboTwinSystemMenuSubsystem>(LocalPlayer))
					{
						Menu->Open();
					}
					else
					{
						UE_LOG(LogTemp, Warning, TEXT("BootstrapMenu: no system menu subsystem on the local player (player=%d)"), LocalPlayer ? 1 : 0);
					}
					return FReply::Handled();
				}))
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				Ghost(LOCTEXT("Quit", "Quit"), FOnClicked::CreateSP(this, &STurboTwinBootstrapMenu::HandleQuitClicked))
			]
		];
}

FReply STurboTwinBootstrapMenu::HandleConfirmClicked()
{
	// Next tick, like the other buttons: Confirm changes the stage, which rebuilds this screen.
	UTurboTwinBootstrapMenuSubsystem* Selector = GetSelector();
	UWorld* TargetWorld = World.Get();
	if (Selector && TargetWorld)
	{
		TargetWorld->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Selector, [Selector]()
		{
			Selector->ConfirmSelectedProject();
		}));
	}
	return FReply::Handled();
}

FReply STurboTwinBootstrapMenu::DeferToSubsystem(TFunction<void(UTurboTwinSubsystem&)> Action)
{
	if (UWorld* TargetWorld = World.Get())
	{
		TargetWorld->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(TargetWorld, [Action = MoveTemp(Action)]()
		{
			if (UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
			{
				Action(*Twins);
			}
		}));
	}
	return FReply::Handled();
}

FReply STurboTwinBootstrapMenu::HandleRetryClicked()
{
	const ETurboTwinBootstrapStage Stage = Status.Stage;
	TWeakObjectPtr<UWorld> TargetWorld = World;
	return DeferToSubsystem([Stage, TargetWorld](UTurboTwinSubsystem& Twins)
	{
		if (Stage == ETurboTwinBootstrapStage::RoleGranted)
		{
			Twins.RetryProjectRole();
		}
		else if (Stage == ETurboTwinBootstrapStage::SignInFailed)
		{
			Twins.BeginLogin();
		}
		else
		{
			Twins.RetryStartupMap(TargetWorld.Get());
		}
	});
}

FReply STurboTwinBootstrapMenu::HandleQuitClicked()
{
	if (UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
	{
		Twins->QuitApplication(World.Get());
	}
	return FReply::Handled();
}

UTurboTwinBootstrapMenuSubsystem* STurboTwinBootstrapMenu::GetSelector() const
{
	const UWorld* TargetWorld = World.Get();
	return TargetWorld ? TargetWorld->GetSubsystem<UTurboTwinBootstrapMenuSubsystem>() : nullptr;
}

bool STurboTwinBootstrapMenu::HandleSelectorKey(const FKeyEvent& InKeyEvent)
{
	UTurboTwinBootstrapMenuSubsystem* Selector = Status.Stage == ETurboTwinBootstrapStage::ProjectSelect ? GetSelector() : nullptr;
	if (!Selector)
	{
		return false;
	}
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Left)
	{
		Selector->StepProjectSelection(-1);
		return true;
	}
	if (Key == EKeys::Right)
	{
		Selector->StepProjectSelection(1);
		return true;
	}
	if (Key == EKeys::Enter && !InKeyEvent.IsRepeat())
	{
		HandleConfirmClicked();
		return true;
	}
	return false;
}

#undef LOCTEXT_NAMESPACE
