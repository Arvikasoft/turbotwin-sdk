// Copyright 2026 Arvikasoft.

#include "UI/Widgets/TurboTwinSystemMenuWidget.h"

#include "TurboTwinSubsystem.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Engine.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Styles/TurboTwinIcons.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "TurboTwinSystemMenu"

// Named namespace, not file statics: unity builds merge .cpp files.
namespace TurboTwinSystemMenu
{
	/** sRGB bytes -> linear, evaluated at call time (FColor's table is not safe in static init). */
	static FLinearColor Srgb(uint8 R, uint8 G, uint8 B)
	{
		return FLinearColor::FromSRGBColor(FColor(R, G, B));
	}

	// Fixed HUD colors shared with the loading card and the load bar, not part of the theme:
	// the hairline sweep and the warning red of the Quit confirm.
	static FLinearColor HairlineOrange() { return Srgb(224, 112, 18); }
	static FLinearColor HairlineTeal() { return Srgb(20, 184, 166); }
	static FLinearColor WarningRed() { return Srgb(255, 90, 95); }

	static FSlateFontInfo Font(const FName Typeface, float Size) { return FCoreStyle::GetDefaultFontStyle(Typeface, Size); }

	/** Small, letter-spaced uppercase line above a title. */
	static FSlateFontInfo EyebrowFont()
	{
		FSlateFontInfo Eyebrow = Font("Bold", 8);
		Eyebrow.LetterSpacing = 160;
		return Eyebrow;
	}
}

/** The menu root. Takes keyboard focus in UI only input mode, where Enhanced Input is off, so Escape lands here. */
class STurboTwinSystemMenuRoot : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STurboTwinSystemMenuRoot) {}
		SLATE_EVENT(FSimpleDelegate, OnEscape)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		OnEscape = InArgs._OnEscape;
		ChildSlot
		[
			InArgs._Content.Widget
		];
	}

	virtual bool SupportsKeyboardFocus() const override { return true; }

	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override
	{
		if (InKeyEvent.GetKey() == EKeys::Escape)
		{
			OnEscape.ExecuteIfBound();
			return FReply::Handled();
		}
		return FReply::Unhandled();
	}

	/** A click outside the buttons stops here. Unhandled, it would reach the game viewport
	 *  underneath, which takes keyboard focus, and Escape would stop closing the menu. */
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
	{
		return FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::Mouse);
	}

private:
	FSimpleDelegate OnEscape;
};

/** The house panel accent along the panel's top edge: orange, then a sweep to teal. */
class STurboTwinSystemMenuHairline : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(STurboTwinSystemMenuHairline) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& /*InArgs*/) {}

	virtual FVector2D ComputeDesiredSize(float /*LayoutScaleMultiplier*/) const override { return FVector2D(16.f, 3.f); }

	virtual int32 OnPaint(const FPaintArgs& /*Args*/, const FGeometry& AllottedGeometry, const FSlateRect& /*MyCullingRect*/,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool /*bParentEnabled*/) const override
	{
		using namespace TurboTwinSystemMenu;
		const float Alpha = InWidgetStyle.GetColorAndOpacityTint().A;
		const float Width = AllottedGeometry.GetLocalSize().X;
		TArray<FSlateGradientStop> Stops;
		Stops.Add(FSlateGradientStop(FVector2D(0.f, 0.f), HairlineOrange().CopyWithNewOpacity(Alpha)));
		Stops.Add(FSlateGradientStop(FVector2D(Width * 0.55f, 0.f), HairlineOrange().CopyWithNewOpacity(Alpha)));
		Stops.Add(FSlateGradientStop(FVector2D(Width, 0.f), HairlineTeal().CopyWithNewOpacity(Alpha)));
		// Orient_Vertical: vertical gradient lines, so the colour changes left to right.
		// Rounded top corners follow the panel's.
		FSlateDrawElement::MakeGradient(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), MoveTemp(Stops),
			Orient_Vertical, ESlateDrawEffect::None, FVector4f(6.f, 6.f, 0.f, 0.f));
		return LayerId;
	}
};

UTurboTwinSystemMenuWidget::UTurboTwinSystemMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UTurboTwinSystemMenuWidget::UpdateStyles()
{
	using namespace TurboTwinSystemMenu;

	ScrimBrush = FSlateColorBrush(Theme.BgDeepest.CopyWithNewOpacity(0.72f));
	PanelBrush = FSlateRoundedBoxBrush(Theme.BgPaper.CopyWithNewOpacity(0.92f), 6.f, Theme.BorderDefault, 1.f);
	BandBrush = FSlateColorBrush(Theme.BgDefault);
	DividerBrush = FSlateColorBrush(Theme.BorderDefault);
	SelectedEntryBrush = FSlateRoundedBoxBrush(Theme.BgElevated, 6.f, Theme.PrimaryMain, 1.f);
	DialogBrush = FSlateRoundedBoxBrush(Theme.BgElevated, 8.f, Theme.BorderDefault, 1.f);

	// Same construction as the bootstrap menu's button styles.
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
	EntryButtonStyle = MakeStyle(None, Theme.BgHover, Theme.BgActive, None, Theme.TextPrimary);
	CloseButtonStyle = MakeStyle(None, Theme.BgHover, Theme.BgActive, None, Theme.TextSecondary);
	CloseButtonStyle.HoveredForeground = Theme.TextPrimary;
	SecondaryButtonStyle = MakeStyle(None, Theme.BgHover, Theme.BgActive, Theme.BorderDefault, Theme.TextPrimary);
	QuitButtonStyle = MakeStyle(WarningRed(), Srgb(255, 122, 126), Srgb(214, 72, 77), None, Theme.BgDefault);
}

TSharedRef<SWidget> UTurboTwinSystemMenuWidget::RebuildWidget()
{
	using namespace TurboTwinSystemMenu;

	UpdateStyles();
	bQuitConfirmOpen = false;

	// The pages outlive the Slate tree of one opening: detach the shown one from the
	// previous content box before the new box takes it.
	if (ContentBox.IsValid())
	{
		ContentBox->SetContent(SNullWidget::NullWidget);
	}

	const UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	const FString ProjectName = Twins ? Twins->GetBootstrapStatus().ProjectName : FString();

	auto Entry = [this](const FText& Label, const FText& SubLabel, TFunction<bool()> IsSelected, TFunction<void()> OnClicked) -> TSharedRef<SWidget>
	{
		TSharedRef<SVerticalBox> Labels = SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Text(Label)
				.Font(Font("Regular", 11))
			];
		if (!SubLabel.IsEmpty())
		{
			Labels->AddSlot()
				.AutoHeight()
				.Padding(0.f, 2.f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.Text(SubLabel)
					.Font(Font("Regular", 8))
					.ColorAndOpacity(Theme.TextSecondary)
				];
		}

		return SNew(SBox)
			.HeightOverride(56.f)
			[
				SNew(SButton)
				.ButtonStyle(&EntryButtonStyle)
				.ContentPadding(FMargin(0.f))
				.OnClicked_Lambda([OnClicked]() { OnClicked(); return FReply::Handled(); })
				[
					SNew(SBorder)
					.BorderImage_Lambda([this, IsSelected]() -> const FSlateBrush*
					{
						return IsSelected() ? &SelectedEntryBrush : FAppStyle::Get().GetBrush("NoBrush");
					})
					.Padding(FMargin(12.f, 0.f))
					.VAlign(VAlign_Center)
					[
						Labels
					]
				]
			];
	};

	auto DialogButton = [](const FButtonStyle* Style, const FText& Label, TFunction<void()> OnClicked) -> TSharedRef<SWidget>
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
					.Font(Font("Regular", 10))
				]
			];
	};

	auto Divider = [this](bool bVertical) -> TSharedRef<SWidget>
	{
		return SNew(SBox)
			.WidthOverride(bVertical ? FOptionalSize(1.f) : FOptionalSize())
			.HeightOverride(bVertical ? FOptionalSize() : FOptionalSize(1.f))
			[
				SNew(SImage).Image(&DividerBrush)
			];
	};

	TSharedRef<SWidget> Header =
		SNew(SBorder)
		.BorderImage(&BandBrush)
		.Padding(FMargin(24.f, 0.f, 12.f, 0.f))
		[
			SNew(SBox)
			.HeightOverride(84.f)
			.VAlign(VAlign_Center)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				.VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Text(LOCTEXT("Eyebrow", "Menu"))
						.TransformPolicy(ETextTransformPolicy::ToUpper)
						.Font(EyebrowFont())
						.ColorAndOpacity(Theme.TextSecondary)
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 4.f, 0.f, 0.f)
					[
						SNew(STextBlock)
						.Text(ProjectName.IsEmpty() ? LOCTEXT("NoProject", "TurboTwin") : FText::FromString(ProjectName))
						.Font(Font("Bold", 18))
						.ColorAndOpacity(Theme.TextPrimary)
					]
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SBox)
					.WidthOverride(44.f)
					.HeightOverride(44.f)
					[
						SNew(SButton)
						.ButtonStyle(&CloseButtonStyle)
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.ToolTipText(LOCTEXT("CloseTooltip", "Close menu (Esc)"))
						.OnClicked_Lambda([this]() { OnCloseRequested.ExecuteIfBound(); return FReply::Handled(); })
						[
							SNew(SImage)
							.Image(TurboTwinIcons::Action::Remove())
							.ColorAndOpacity(FSlateColor::UseForeground())
						]
					]
				]
			]
		];

	TSharedRef<SWidget> EntryColumn =
		SNew(SBorder)
		.BorderImage(&BandBrush)
		.Padding(FMargin(12.f, 16.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				Entry(LOCTEXT("Settings", "Settings"), LOCTEXT("SettingsSub", "display and quality"),
					[this]() { return SelectedPage == ETurboTwinSystemMenuPage::Settings; },
					[this]() { SelectPage(ETurboTwinSystemMenuPage::Settings); })
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 4.f, 0.f, 0.f)
			[
				Entry(LOCTEXT("Controls", "Controls"), LOCTEXT("ControlsSub", "read only"),
					[this]() { return SelectedPage == ETurboTwinSystemMenuPage::Controls; },
					[this]() { SelectPage(ETurboTwinSystemMenuPage::Controls); })
			]
			+ SVerticalBox::Slot()
			.FillHeight(1.f)
			[
				SNullWidget::NullWidget
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				// Nothing to disconnect from on the startup screen (opened from its footer).
				SNew(SBox)
				.Visibility_Lambda([]()
				{
					const UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
					return Twins && Twins->GetSessionFlowState() == ESessionFlowState::Connected ? EVisibility::Visible : EVisibility::Collapsed;
				})
				[
					Entry(LOCTEXT("Disconnect", "Disconnect"), LOCTEXT("DisconnectSub", "switch project"),
						[]() { return false; },
						[this]() { OnDisconnectRequested.ExecuteIfBound(); })
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 4.f, 0.f, 0.f)
			[
				Entry(LOCTEXT("Quit", "Quit"), FText::GetEmpty(),
					[]() { return false; },
					[this]() { bQuitConfirmOpen = true; })
			]
		];

	TSharedRef<SWidget> Panel =
		SNew(SBorder)
		.BorderImage(&PanelBrush)
		.Padding(1.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STurboTwinSystemMenuHairline)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				Header
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				Divider(false)
			]
			+ SVerticalBox::Slot()
			.FillHeight(1.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox)
					.WidthOverride(232.f)
					[
						EntryColumn
					]
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					Divider(true)
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				[
					SAssignNew(ContentBox, SBox)
					[
						GetPage(SelectedPage)
					]
				]
			]
		];

	TSharedRef<SWidget> QuitConfirm =
		SNew(SBorder)
		.BorderImage(&ScrimBrush)
		.Visibility_Lambda([this]() { return bQuitConfirmOpen ? EVisibility::Visible : EVisibility::Collapsed; })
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
						.Text(LOCTEXT("QuitTitle", "Quit TurboTwin?"))
						.Font(Font("Bold", 12))
						.ColorAndOpacity(Theme.TextPrimary)
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 12.f, 0.f, 0.f)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("QuitBody", "Unapplied settings changes are discarded. The session ends for you only; others stay connected."))
						.AutoWrapText(true)
						.Font(Font("Regular", 10))
						.ColorAndOpacity(Theme.TextSecondary)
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
							DialogButton(&SecondaryButtonStyle, LOCTEXT("QuitCancel", "Cancel"), [this]() { bQuitConfirmOpen = false; })
						]
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(10.f, 0.f, 0.f, 0.f)
						[
							DialogButton(&QuitButtonStyle, LOCTEXT("QuitConfirm", "Quit"), [this]()
							{
								bQuitConfirmOpen = false;
								OnQuitRequested.ExecuteIfBound();
							})
						]
					]
				]
			]
		];

	return SNew(STurboTwinSystemMenuRoot)
		.OnEscape(FSimpleDelegate::CreateUObject(this, &UTurboTwinSystemMenuWidget::HandleEscape))
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SBorder)
				.BorderImage(&ScrimBrush)
				.Padding(24.f)
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					// Shrinks to the viewport below 1040 x 660 (centered children are clamped to the space).
					SNew(SBox)
					.WidthOverride(1040.f)
					.HeightOverride(660.f)
					[
						Panel
					]
				]
			]
			+ SOverlay::Slot()
			[
				QuitConfirm
			]
		];
}

void UTurboTwinSystemMenuWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	if (ContentBox.IsValid())
	{
		ContentBox->SetContent(SNullWidget::NullWidget);
	}
	ContentBox.Reset();
}

void UTurboTwinSystemMenuWidget::SetPage(ETurboTwinSystemMenuPage Page, TSharedRef<SWidget> Content)
{
	Pages[static_cast<int32>(Page)] = Content;
	if (Page == SelectedPage && ContentBox.IsValid())
	{
		ContentBox->SetContent(Content);
	}
}

void UTurboTwinSystemMenuWidget::SelectPage(ETurboTwinSystemMenuPage Page)
{
	SelectedPage = Page;
	if (ContentBox.IsValid())
	{
		ContentBox->SetContent(GetPage(Page));
	}
}

TSharedRef<SWidget> UTurboTwinSystemMenuWidget::GetPage(ETurboTwinSystemMenuPage Page)
{
	// UTurboTwinSystemMenuSubsystem plugs every page in before the menu is first built.
	const TSharedPtr<SWidget>& Existing = Pages[static_cast<int32>(Page)];
	return Existing.IsValid() ? Existing.ToSharedRef() : SNullWidget::NullWidget;
}

void UTurboTwinSystemMenuWidget::HandleEscape()
{
	if (bQuitConfirmOpen)
	{
		bQuitConfirmOpen = false;
		return;
	}
	OnCloseRequested.ExecuteIfBound();
}

#undef LOCTEXT_NAMESPACE
