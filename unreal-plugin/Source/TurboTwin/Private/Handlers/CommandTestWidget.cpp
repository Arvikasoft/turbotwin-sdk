// Copyright 2026 Arvikasoft.

#include "Handlers/CommandTestWidget.h"
#include "Camera/TurboTwinCameraController.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/Geospatial/GeoLineStringVisualActor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GeoreferencingFunctionLib.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "DrawDebugHelpers.h"
#include "Framework/Application/SlateApplication.h"
#include "STDBMultiplayerSubsystem.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "ModuleBindings/TmpSpacetimeDBClient.g.h"
#include "ModuleBindings/Optionals/StdbMultiplayerModuleBindingsOptionalUInt64.g.h"
#include "ModuleBindings/Optionals/StdbMultiplayerModuleBindingsOptionalUInt32.g.h"
#include "ModuleBindings/Optionals/StdbMultiplayerModuleBindingsOptionalDouble.g.h"
#include "ModuleBindings/Optionals/StdbMultiplayerModuleBindingsOptionalString.g.h"
#include "ModuleBindings/Optionals/StdbMultiplayerModuleBindingsOptionalFloat.g.h"
#include "ModuleBindings/Types/TmpCommandTargetType.g.h"
#include "Styles/CustomSlateStyles.h"
#include "Styles/TurboTwinIcons.h"

#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Images/SImage.h"
#include "Styling/CoreStyle.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "TurboTwinSubsystem.h"
#include "TwinActor.h"
#include "TwinInfo/TwinInfoPanelSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogCommandTestWidget, Log, All);

#define LOCTEXT_NAMESPACE "CommandTestWidget"

// =============================================================================
// Dark Theme Colors (matching the industrial dark theme)
// =============================================================================

namespace CmdTestColors
{
	static const FLinearColor BgPaper       = FLinearColor(FColor(0x16, 0x16, 0x16));
	static const FLinearColor BorderDefault = FLinearColor(FColor(0x3f, 0x3f, 0x46));
	static const FLinearColor BorderSubtle  = FLinearColor(FColor(0x27, 0x27, 0x2a));
	static const FLinearColor TextPrimary   = FLinearColor(FColor(0xfa, 0xfa, 0xfa));
	static const FLinearColor TextSecondary = FLinearColor(FColor(0xa1, 0xa1, 0xaa));
	static const FLinearColor StatusWarning = FLinearColor(1.0f, 0.8f, 0.2f);
	static const FLinearColor StatusSuccess = FLinearColor(0.35f, 1.f, 0.f, 1.f);
	static const FLinearColor StatusError   = FLinearColor(1.f, 0.09f, 0.09f, 1.f);
	static const FLinearColor BgHover       = FLinearColor(FColor(0x27, 0x27, 0x2a));
	static const FLinearColor PrimaryMain   = FLinearColor(FColor(0xf9, 0x73, 0x16));
}

// =============================================================================
// Helpers
// =============================================================================

static FString ReadBox(const TSharedPtr<SEditableTextBox>& Box)
{
	return Box.IsValid() ? Box->GetText().ToString() : TEXT("");
}

static int64 ReadInt64Box(const TSharedPtr<SEditableTextBox>& Box)
{
	return FCString::Atoi64(*ReadBox(Box));
}

static double ReadDoubleBox(const TSharedPtr<SEditableTextBox>& Box)
{
	return FCString::Atod(*ReadBox(Box));
}

static int32 ReadInt32Box(const TSharedPtr<SEditableTextBox>& Box)
{
	return FCString::Atoi(*ReadBox(Box));
}

// =============================================================================
// Command table: what the dropdown lists and which argument rows each command shows
// =============================================================================
// Adding a command: one row in GCommandTestEntries. A new kind of argument also
// gets a CmdField bit and a MakeFieldRow(...) in BuildContent; rows appear in the
// order BuildContent adds them, Delivery last.

namespace CmdField
{
	enum : uint32
	{
		Twin         = 1 << 0,  // SelectedTwinId
		LookAtTwin   = 1 << 1,  // LookAtTwinId
		LineTwin     = 1 << 2,  // FlyPathSelectedTwin
		Twins        = 1 << 3,  // SelectedTwinIds
		TwinsAllNote = 1 << 4,  // "empty means every twin" under Twins
		Waypoints    = 1 << 5,
		Geo          = 1 << 6,
		HlProps      = 1 << 7,
		Blend        = 1 << 8,
		Orbit        = 1 << 9,
		Follow       = 1 << 10,
		Opacity      = 1 << 11,
		PathDuration = 1 << 12,
		SCurve       = 1 << 13,
		EyeHeight    = 1 << 14,
		InfoNames    = 1 << 15,
		Presence     = 1 << 16,
		Duration     = 1 << 17,
		Message      = 1 << 18,
		EffectName   = 1 << 19,

		Delivery     = Presence | Duration | Message,
		PDM          = Presence | Duration | Message,
		PM           = Presence | Message,
	};
}

struct FCommandTestEntry
{
	const TCHAR* Group;
	const TCHAR* Label;
	bool bLocal;          // runs on this client only, no reducer
	uint32 Fields;        // CmdField bits
	void (UCommandTestWidget::*Send)();
	const TCHAR* UndoLabel = nullptr;
	void (UCommandTestWidget::*Undo)() = nullptr;
	const TCHAR* Hint = nullptr;
};

static const FCommandTestEntry GCommandTestEntries[] =
{
	{ TEXT("Highlight"),      TEXT("Highlight Twin"),      false, CmdField::Twins | CmdField::PDM,                       &UCommandTestWidget::SendHighlightTwin },
	{ TEXT("Highlight"),      TEXT("Highlight Geo"),       false, CmdField::Twins | CmdField::HlProps | CmdField::PDM,   &UCommandTestWidget::SendHighlightGeo },
	{ TEXT("Camera"),         TEXT("Fly To Twin"),         false, CmdField::Twin | CmdField::PDM,                        &UCommandTestWidget::SendFlyToTwin },
	{ TEXT("Camera"),         TEXT("Fly To Location"),     false, CmdField::Geo | CmdField::PDM,                         &UCommandTestWidget::SendFlyToLocation },
	{ TEXT("Camera"),         TEXT("Look At Twin"),        false, CmdField::Twin | CmdField::PDM,                        &UCommandTestWidget::SendLookAtTwin },
	{ TEXT("Camera"),         TEXT("Look At Location"),    false, CmdField::Geo | CmdField::PDM,                         &UCommandTestWidget::SendLookAtLocation },
	{ TEXT("Camera"),         TEXT("Fly And Look At"),     false, CmdField::Twin | CmdField::LookAtTwin | CmdField::Blend | CmdField::PDM, &UCommandTestWidget::SendFlyAndLookAt },
	{ TEXT("Camera"),         TEXT("Orbit Twin"),          false, CmdField::Twin | CmdField::Orbit | CmdField::PM,       &UCommandTestWidget::SendOrbitTwin },
	{ TEXT("Camera"),         TEXT("Follow Twin"),         false, CmdField::Twin | CmdField::Follow | CmdField::PM,      &UCommandTestWidget::SendFollowTwin },
	{ TEXT("Camera"),         TEXT("Stop Camera"),         false, CmdField::Presence,                                    &UCommandTestWidget::SendStopCamera },
	{ TEXT("Fly Along Path"), TEXT("Fly S-Curve"),         true,  CmdField::PathDuration | CmdField::SCurve,             &UCommandTestWidget::SendFlyAlongPath,
		nullptr, nullptr, TEXT("Catmull-Rom S-curve generated from the current camera.") },
	{ TEXT("Fly Along Path"), TEXT("Fly Twin LineString"), true,  CmdField::LineTwin | CmdField::PathDuration | CmdField::EyeHeight, &UCommandTestWidget::SendFlyAlongPathFromTwin },
	{ TEXT("Fly Along Path"), TEXT("Fly Location Array"),  true,  CmdField::Waypoints | CmdField::PathDuration | CmdField::EyeHeight, &UCommandTestWidget::SendFlyAlongPathFromLocations },
	{ TEXT("Selection"),      TEXT("Select Twins"),        false, CmdField::Twins | CmdField::PM,                        &UCommandTestWidget::SendSelectTwins },
	{ TEXT("Selection"),      TEXT("Clear Selection"),     false, CmdField::Presence,                                    &UCommandTestWidget::SendClearSelection },
	{ TEXT("Transparency"),   TEXT("Set Transparency"),    false, CmdField::Twins | CmdField::Opacity | CmdField::PDM,   &UCommandTestWidget::SendSetTransparency,
		TEXT("Restore"), &UCommandTestWidget::SendRestoreTransparency },
	{ TEXT("Twin Info"),      TEXT("Show Twin Info"),      true,  CmdField::Twin | CmdField::InfoNames,                  &UCommandTestWidget::SendShowTwinInfoLocal,
		TEXT("Hide"), &UCommandTestWidget::SendHideTwinInfo },
	{ TEXT("Relationships"),  TEXT("Show Relationships"),  true,  CmdField::Twins | CmdField::TwinsAllNote,              &UCommandTestWidget::SendShowRelationshipsLocal,
		TEXT("Hide"), &UCommandTestWidget::SendHideRelationshipsLocal },
	{ TEXT("Effects"),        TEXT("Play Effect"),         false, CmdField::EffectName | CmdField::Twins | CmdField::Geo | CmdField::PM, &UCommandTestWidget::SendPlayEffect,
		nullptr, nullptr, TEXT("Plays an effect definition by name. One twin at most; latitude and longitude 0 = no place.") },
};

static const FCommandTestEntry& CommandEntry(int32 Index)
{
	return GCommandTestEntries[FMath::Clamp(Index, 0, static_cast<int32>(UE_ARRAY_COUNT(GCommandTestEntries)) - 1)];
}

/** Secondary (outlined) button style shared by every non-primary button in the panel. */
static const FButtonStyle& SecondaryButtonStyle()
{
	static FSlateRoundedBoxBrush NormalBrush(CmdTestColors::BgPaper, 4.f, CmdTestColors::BorderDefault, 1.f);
	static FSlateRoundedBoxBrush HoveredBrush(CmdTestColors::BgHover, 4.f, CmdTestColors::PrimaryMain, 1.f);
	static FSlateRoundedBoxBrush PressedBrush(CmdTestColors::BgPaper, 4.f, CmdTestColors::BorderDefault, 1.f);
	static FButtonStyle Style = []()
	{
		FButtonStyle S;
		S.SetNormal(NormalBrush);
		S.SetHovered(HoveredBrush);
		S.SetPressed(PressedBrush);
		S.SetDisabled(NormalBrush);
		S.SetNormalForeground(FLinearColor::White);
		S.SetHoveredForeground(FLinearColor::White);
		S.SetPressedForeground(FLinearColor::White);
		S.SetNormalPadding(FMargin(4.f, 2.f));
		S.SetPressedPadding(FMargin(4.f, 2.f));
		return S;
	}();
	return Style;
}

/** Filled orange button style for the Send / Run button. */
static const FButtonStyle& PrimaryButtonStyle()
{
	static FSlateRoundedBoxBrush NormalBrush(CmdTestColors::PrimaryMain, 4.f);
	static FSlateRoundedBoxBrush HoveredBrush(FLinearColor(FColor(0xfb, 0x8a, 0x3c)), 4.f);
	static FSlateRoundedBoxBrush DisabledBrush(CmdTestColors::BorderDefault, 4.f);
	static FButtonStyle Style = []()
	{
		FButtonStyle S;
		S.SetNormal(NormalBrush);
		S.SetHovered(HoveredBrush);
		S.SetPressed(NormalBrush);
		S.SetDisabled(DisabledBrush);
		S.SetNormalPadding(FMargin(8.f, 6.f));
		S.SetPressedPadding(FMargin(8.f, 6.f));
		return S;
	}();
	return Style;
}

/** Small caps-style section label ("COMMAND", "DELIVERY"). */
static TSharedRef<SWidget> MakeSectionLabel(const FText& Text)
{
	return SNew(STextBlock)
		.Text(Text)
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
		.ColorAndOpacity(CmdTestColors::TextSecondary);
}

/** Field label in the argument list. */
static TSharedRef<STextBlock> MakeFieldLabel(const FText& Text)
{
	return SNew(STextBlock)
		.Text(Text)
		.Font(CustomSlateStyles::_LabelFont9())
		.ColorAndOpacity(CmdTestColors::TextSecondary);
}

// =============================================================================
// Construction
// =============================================================================

UCommandTestWidget::UCommandTestWidget()
{
}

TSharedRef<SWidget> UCommandTestWidget::RebuildWidget()
{
	RootWidget.Reset();
	ContentBox.Reset();

	RootWidget = SNew(SBox)
		.WidthOverride(360.0f)
		.MaxDesiredHeight(700.0f)
		[
			// Outer border (1px)
			SNew(SBorder)
				.BorderImage(&CustomSlateStyles::Rounded8Brush())
				.BorderBackgroundColor(CmdTestColors::BorderDefault)
				.Padding(FMargin(1.f))
				[
					// Inner background
					SNew(SBorder)
						.BorderImage(&CustomSlateStyles::Rounded8Brush())
						.BorderBackgroundColor(CmdTestColors::BgPaper)
						.Padding(FMargin(14.0f, 10.0f))
						[
							// Header, session and command picker stay put; the argument list in the
							// middle scrolls (BuildContent) and the Send row stays at the bottom.
							SAssignNew(ContentBox, SVerticalBox)
						]
				]
		];

	BuildContent();
	StartAutoRefresh();

	return RootWidget.ToSharedRef();
}

void UCommandTestWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	StopAutoRefresh();

	RootWidget.Reset();
	ContentBox.Reset();
	StatusTextBlock.Reset();
	ProjectIdTextBlock.Reset();
	SessionIdTextBlock.Reset();
	PresenceIdTextBlock.Reset();
	CommandCombo.Reset();
	CommandOptions.Reset();
	TwinChipsBox.Reset();
	TwinCombos.Reset();
	TargetPresenceIdBox.Reset();
	MessageBox.Reset();
	DurationMsBox.Reset();
	HighlightPropertyNamesBox.Reset();
	LatitudeBox.Reset();
	LongitudeBox.Reset();
	AltitudeBox.Reset();
	LookAtBlendStartBox.Reset();
	OrbitDistanceBox.Reset();
	OrbitPitchBox.Reset();
	OrbitRotateSpeedBox.Reset();
	OrbitDurationMsBox.Reset();
	FollowDistanceBox.Reset();
	FollowPitchBox.Reset();
	OpacityBox.Reset();
	EffectNameBox.Reset();
	FlyPathDurationBox.Reset();
	FlyPathEyeHeightBox.Reset();
	FlyPathNumPointsBox.Reset();
	FlyPathSpacingBox.Reset();
	FlyPathLateralBox.Reset();
	FlyPathTwinCombo.Reset();
	FlyPathTwinOptions.Reset();
	FlyPathSelectedTwin.Reset();
	if (UWorld* World = ResolveWorld())
	{
		World->GetTimerManager().ClearTimer(FlyPathPickTimer);
	}
	FlyPathPickIndex = INDEX_NONE;
	FlyPathLocationsList.Reset();

	ShowInfoPropertyNamesBox.Reset();
	ShowInfoTelemetryNamesBox.Reset();
	TwinIdOptions.Reset();

	UWidget::ReleaseSlateResources(bReleaseChildren);
}

// =============================================================================
// Content Builders
// =============================================================================

void UCommandTestWidget::BuildContent()
{
	if (!ContentBox.IsValid())
	{
		return;
	}

	ContentBox->ClearChildren();
	TwinCombos.Reset();

	// ── Header: title + connection state ──
	ContentBox->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 8.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
					.Text(LOCTEXT("Title", "Command Test"))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
					.ColorAndOpacity(CmdTestColors::TextPrimary)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SImage)
					.Image_Lambda([this]() { return GetMpConnection() ? TurboTwinIcons::Status::Success() : TurboTwinIcons::Status::Warning(); })
					.ColorAndOpacity_Lambda([this]() { return FSlateColor(GetMpConnection() ? CmdTestColors::StatusSuccess : CmdTestColors::StatusWarning); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock)
					.Font(CustomSlateStyles::_LabelFont9())
					.Text_Lambda([this]()
					{
						if (!GetMpSubsystem()) { return LOCTEXT("ConnNoSub", "No MP subsystem"); }
						return GetMpConnection() ? LOCTEXT("ConnOk", "Connected") : LOCTEXT("ConnNo", "Not connected");
					})
					.ColorAndOpacity_Lambda([this]() { return FSlateColor(GetMpConnection() ? CmdTestColors::StatusSuccess : CmdTestColors::StatusWarning); })
			]
		];

	ContentBox->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f) [ BuildSeparator() ];

	// ── Session IDs + refresh ──
	ContentBox->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 6.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight() [ MakeReadOnlyRow(TEXT("Project"), ProjectIdTextBlock) ]
				+ SVerticalBox::Slot().AutoHeight() [ MakeReadOnlyRow(TEXT("Session"), SessionIdTextBlock) ]
				+ SVerticalBox::Slot().AutoHeight() [ MakeReadOnlyRow(TEXT("Presence"), PresenceIdTextBlock) ]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)
			[ MakeIconButton(TurboTwinIcons::Action::Refresh(), LOCTEXT("RefreshTip", "Refresh session"), [this]() { RefreshSessionState(); }) ]
		];

	ContentBox->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f) [ BuildSeparator() ];

	// ── Command dropdown (group headers are rows that cannot be picked) ──
	CommandOptions.Reset();
	const TCHAR* LastGroup = nullptr;
	for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(GCommandTestEntries)); ++i)
	{
		const FCommandTestEntry& E = GCommandTestEntries[i];
		if (!LastGroup || FCString::Strcmp(LastGroup, E.Group) != 0)
		{
			TSharedPtr<FCommandTestOption> Header = MakeShared<FCommandTestOption>();
			Header->Label = FText::FromString(E.Group);
			CommandOptions.Add(Header);
			LastGroup = E.Group;
		}
		TSharedPtr<FCommandTestOption> Option = MakeShared<FCommandTestOption>();
		Option->CommandIndex = i;
		Option->Label = FText::FromString(E.bLocal ? FString::Printf(TEXT("%s  (local)"), E.Label) : FString(E.Label));
		CommandOptions.Add(Option);
	}
	TSharedPtr<FCommandTestOption> InitialOption;
	for (const TSharedPtr<FCommandTestOption>& O : CommandOptions)
	{
		if (O->CommandIndex == CurrentCommand) { InitialOption = O; break; }
	}

	ContentBox->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 2.0f) [ MakeSectionLabel(LOCTEXT("CommandHeader", "COMMAND")) ];
	ContentBox->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 4.0f)
		[
			SAssignNew(CommandCombo, SComboBox<TSharedPtr<FCommandTestOption>>)
				.OptionsSource(&CommandOptions)
				.InitiallySelectedItem(InitialOption)
				.MaxListHeight(480.0f)
				.OnGenerateWidget_Lambda([](TSharedPtr<FCommandTestOption> Opt)
				{
					const bool bHeader = !Opt.IsValid() || Opt->CommandIndex == INDEX_NONE;
					return SNew(SBox)
						.Padding(bHeader ? FMargin(0.0f, 4.0f, 0.0f, 0.0f) : FMargin(10.0f, 0.0f, 0.0f, 0.0f))
						[
							SNew(STextBlock)
								.Text(Opt.IsValid() ? Opt->Label : FText::GetEmpty())
								.Font(bHeader ? FCoreStyle::GetDefaultFontStyle("Bold", 8) : CustomSlateStyles::_LabelFont9())
								.ColorAndOpacity(bHeader ? CmdTestColors::TextSecondary : CmdTestColors::TextPrimary)
						];
				})
				.OnSelectionChanged_Lambda([this](TSharedPtr<FCommandTestOption> Opt, ESelectInfo::Type)
				{
					if (!Opt.IsValid() || Opt->CommandIndex == CurrentCommand) { return; }
					if (Opt->CommandIndex == INDEX_NONE)
					{
						// A group header was clicked: put the current command back.
						for (const TSharedPtr<FCommandTestOption>& O : CommandOptions)
						{
							if (O->CommandIndex == CurrentCommand && CommandCombo.IsValid()) { CommandCombo->SetSelectedItem(O); break; }
						}
						return;
					}
					CurrentCommand = Opt->CommandIndex;
					RefreshTwinIdOptions();
					SetStatus(TEXT(""));
				})
				[
					SNew(STextBlock)
						.Text_Lambda([this]() { return FText::FromString(CommandEntry(CurrentCommand).Label); })
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
						.ColorAndOpacity(CmdTestColors::TextPrimary)
				]
		];

	// Local / Multiplayer badge + one-line hint
	ContentBox->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 6.0f)
		[
			SNew(STextBlock)
				.Font(CustomSlateStyles::_LabelFont9())
				.AutoWrapText(true)
				.ColorAndOpacity(CmdTestColors::TextSecondary)
				.Text_Lambda([this]()
				{
					const FCommandTestEntry& E = CommandEntry(CurrentCommand);
					const FString Kind = E.bLocal ? TEXT("Local") : TEXT("Multiplayer");
					const FString Hint = E.Hint ? FString(E.Hint)
						: E.bLocal ? FString(TEXT("Runs on this client only, no reducer."))
						: GetMpConnection() ? FString(TEXT("Sent through the session to the target presence."))
						: FString(TEXT("Needs a multiplayer connection."));
					return FText::FromString(FString::Printf(TEXT("%s: %s"), *Kind, *Hint));
				})
		];

	// ── Arguments of the current command (rows hide when the command does not use them) ──
	TSharedRef<SVerticalBox> Args = SNew(SVerticalBox);

	Args->AddSlot().AutoHeight()
	[
		SNew(SBox)
			.Visibility_Lambda([this]() { return (CurrentFields() & ~CmdField::Delivery) == 0 ? EVisibility::Visible : EVisibility::Collapsed; })
			.Padding(FMargin(0.0f, 4.0f))
			[ MakeFieldLabel(LOCTEXT("NoArgs", "This command takes no arguments.")) ]
	];

	Args->AddSlot().AutoHeight() [ MakeFieldRow(CmdField::EffectName, MakeField(TEXT("Effect name"), EffectNameBox)) ];

	// Single twin (fly target for Fly And Look At)
	Args->AddSlot().AutoHeight()
	[
		MakeFieldRow(CmdField::Twin, SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 1.0f)
			[
				SNew(STextBlock)
					.Font(CustomSlateStyles::_LabelFont9())
					.ColorAndOpacity(CmdTestColors::TextSecondary)
					.Text_Lambda([this]() { return (CurrentFields() & CmdField::LookAtTwin) ? LOCTEXT("FlyToTwinLabel", "Fly to twin") : LOCTEXT("TwinLabel", "Twin"); })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 2.0f) [ MakeTwinPicker(&SelectedTwinId, false) ])
	];

	Args->AddSlot().AutoHeight()
	[
		MakeFieldRow(CmdField::LookAtTwin, SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 1.0f) [ MakeFieldLabel(LOCTEXT("LookAtTwinLabel", "Look at twin")) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 2.0f) [ MakeTwinPicker(&LookAtTwinId, false) ])
	];

	// Twin with a LineString property (only twins whose path is drawn in the scene)
	Args->AddSlot().AutoHeight()
	[
		MakeFieldRow(CmdField::LineTwin, SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 1.0f) [ MakeFieldLabel(LOCTEXT("FlyTwinLabel", "Twin (LineString property)")) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 2.0f)
			[
				SAssignNew(FlyPathTwinCombo, SComboBox<TSharedPtr<FFlyPathTwinOption>>)
					.OptionsSource(&FlyPathTwinOptions)
					.OnComboBoxOpening(FOnComboBoxOpening::CreateUObject(this, &UCommandTestWidget::RefreshTwinOptions))
					.OnGenerateWidget_Lambda([](TSharedPtr<FFlyPathTwinOption> InOption)
					{
						return SNew(STextBlock)
							.Text(FText::FromString(InOption.IsValid() ? InOption->Label : TEXT("")))
							.Font(CustomSlateStyles::_LabelFont9());
					})
					.OnSelectionChanged_Lambda([this](TSharedPtr<FFlyPathTwinOption> InOption, ESelectInfo::Type)
					{
						FlyPathSelectedTwin = InOption;
					})
					[
						SNew(STextBlock)
							.Text_Lambda([this]()
							{
								if (FlyPathSelectedTwin.IsValid()) { return FText::FromString(FlyPathSelectedTwin->Label); }
								return FlyPathTwinOptions.Num() > 0
									? LOCTEXT("SelectLineTwin", "Select a twin")
									: LOCTEXT("NoLineTwins", "No twins with a drawn LineString yet");
							})
							.Font(CustomSlateStyles::_LabelFont9())
							.ColorAndOpacity(CmdTestColors::TextPrimary)
					]
			])
	];

	// Several twins: removable chips plus an "add" dropdown
	Args->AddSlot().AutoHeight()
	[
		MakeFieldRow(CmdField::Twins, SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 2.0f) [ MakeFieldLabel(LOCTEXT("TwinsLabel", "Twins")) ]
			+ SVerticalBox::Slot().AutoHeight() [ SAssignNew(TwinChipsBox, SWrapBox).UseAllottedSize(true) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 2.0f) [ MakeTwinPicker(nullptr, true) ])
	];
	Args->AddSlot().AutoHeight()
	[ MakeFieldRow(CmdField::TwinsAllNote, MakeFieldLabel(LOCTEXT("TwinsAllNote", "Empty means every twin."))) ];

	// Waypoints (Fly Location Array)
	Args->AddSlot().AutoHeight()
	[
		MakeFieldRow(CmdField::Waypoints, SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[ MakeFieldLabel(LOCTEXT("LocationsLabel", "Waypoints (lat, lon, alt)")) ]
				+ SHorizontalBox::Slot().AutoWidth()
				[ MakeActionButton(LOCTEXT("AddWaypointBtn", "Add"), [this]() { AddWaypoint(); }) ]
			]
			+ SVerticalBox::Slot().AutoHeight() [ SAssignNew(FlyPathLocationsList, SVerticalBox) ])
	];

	// Location
	Args->AddSlot().AutoHeight()
	[
		MakeFieldRow(CmdField::Geo, SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 4.0f, 0.0f) [ MakeField(TEXT("Latitude"), LatitudeBox, TEXT("0.0")) ]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 4.0f, 0.0f) [ MakeField(TEXT("Longitude"), LongitudeBox, TEXT("0.0")) ]
			+ SHorizontalBox::Slot().FillWidth(1.0f) [ MakeField(TEXT("Altitude"), AltitudeBox, TEXT("0.0")) ])
	];

	Args->AddSlot().AutoHeight() [ MakeFieldRow(CmdField::HlProps, MakeField(TEXT("Property names (comma-sep)"), HighlightPropertyNamesBox)) ];
	Args->AddSlot().AutoHeight() [ MakeFieldRow(CmdField::Blend, MakeField(TEXT("Blend start (0.0 to 1.0)"), LookAtBlendStartBox, TEXT("0.0"))) ];

	Args->AddSlot().AutoHeight()
	[
		MakeFieldRow(CmdField::Orbit, SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight() [ MakeField(TEXT("Distance (cm, 0 = auto)"), OrbitDistanceBox, TEXT("0")) ]
			+ SVerticalBox::Slot().AutoHeight() [ MakeField(TEXT("Pitch (degrees)"), OrbitPitchBox, TEXT("30")) ]
			+ SVerticalBox::Slot().AutoHeight() [ MakeField(TEXT("Rotate speed (deg/s)"), OrbitRotateSpeedBox, TEXT("20")) ]
			+ SVerticalBox::Slot().AutoHeight() [ MakeField(TEXT("Duration (ms, 0 = forever)"), OrbitDurationMsBox, TEXT("0")) ])
	];

	Args->AddSlot().AutoHeight()
	[
		MakeFieldRow(CmdField::Follow, SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight() [ MakeField(TEXT("Distance (cm, 0 = auto)"), FollowDistanceBox, TEXT("0")) ]
			+ SVerticalBox::Slot().AutoHeight() [ MakeField(TEXT("Pitch (degrees)"), FollowPitchBox, TEXT("30")) ])
	];

	Args->AddSlot().AutoHeight() [ MakeFieldRow(CmdField::Opacity, MakeField(TEXT("Opacity (0.0 to 1.0)"), OpacityBox, TEXT("0.25"))) ];
	Args->AddSlot().AutoHeight() [ MakeFieldRow(CmdField::PathDuration, MakeField(TEXT("Duration (s, 0 = auto)"), FlyPathDurationBox, TEXT("0"))) ];

	Args->AddSlot().AutoHeight()
	[
		MakeFieldRow(CmdField::SCurve, SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight() [ MakeField(TEXT("Num points"), FlyPathNumPointsBox, TEXT("6")) ]
			+ SVerticalBox::Slot().AutoHeight() [ MakeField(TEXT("Spacing (m)"), FlyPathSpacingBox, TEXT("25")) ]
			+ SVerticalBox::Slot().AutoHeight() [ MakeField(TEXT("Lateral (m)"), FlyPathLateralBox, TEXT("20")) ])
	];

	Args->AddSlot().AutoHeight() [ MakeFieldRow(CmdField::EyeHeight, MakeField(TEXT("Eye height (m)"), FlyPathEyeHeightBox, TEXT("1.5"))) ];

	Args->AddSlot().AutoHeight()
	[
		MakeFieldRow(CmdField::InfoNames, SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight() [ MakeField(TEXT("Property names (comma-sep)"), ShowInfoPropertyNamesBox) ]
			+ SVerticalBox::Slot().AutoHeight() [ MakeField(TEXT("Telemetry names (comma-sep)"), ShowInfoTelemetryNamesBox) ])
	];

	// Delivery: who receives a multiplayer command, for how long, with what note
	Args->AddSlot().AutoHeight()
	[
		MakeFieldRow(CmdField::Delivery, SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 6.0f) [ BuildSeparator() ]
			+ SVerticalBox::Slot().AutoHeight() [ MakeSectionLabel(LOCTEXT("DeliveryHeader", "DELIVERY")) ])
	];
	Args->AddSlot().AutoHeight() [ MakeFieldRow(CmdField::Presence, MakeField(TEXT("Target presence ID (0 = everyone)"), TargetPresenceIdBox, TEXT("0"))) ];
	Args->AddSlot().AutoHeight() [ MakeFieldRow(CmdField::Duration, MakeField(TEXT("Duration (ms)"), DurationMsBox, TEXT("5000"))) ];
	Args->AddSlot().AutoHeight() [ MakeFieldRow(CmdField::Message, MakeField(TEXT("Message (optional)"), MessageBox)) ];

	ContentBox->AddSlot()
		.FillHeight(1.0f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot() [ Args ]
		];

	// ── Send row + result line ──
	ContentBox->AddSlot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 8.0f) [ BuildSeparator() ];
	ContentBox->AddSlot()
		.AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				SNew(SButton)
					.ButtonStyle(&PrimaryButtonStyle())
					.HAlign(HAlign_Center)
					.IsEnabled_Lambda([this]() { return IsCurrentCommandLocal() || GetMpConnection() != nullptr; })
					.OnClicked_Lambda([this]() { RunCurrentCommand(false); return FReply::Handled(); })
					[
						SNew(STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
							.ColorAndOpacity(CmdTestColors::BgPaper)
							.Text_Lambda([this]()
							{
								const FCommandTestEntry& E = CommandEntry(CurrentCommand);
								return FText::FromString(FString::Printf(TEXT("%s %s"), E.bLocal ? TEXT("Run") : TEXT("Send"), E.Label));
							})
					]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SBox)
					.Visibility_Lambda([this]() { return CommandEntry(CurrentCommand).Undo ? EVisibility::Visible : EVisibility::Collapsed; })
					[
						SNew(SButton)
							.ButtonStyle(&SecondaryButtonStyle())
							.VAlign(VAlign_Center)
							.IsEnabled_Lambda([this]() { return IsCurrentCommandLocal() || GetMpConnection() != nullptr; })
							.OnClicked_Lambda([this]() { RunCurrentCommand(true); return FReply::Handled(); })
							[
								SNew(STextBlock)
									.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
									.ColorAndOpacity(CmdTestColors::TextPrimary)
									.Text_Lambda([this]()
									{
										const TCHAR* Undo = CommandEntry(CurrentCommand).UndoLabel;
										return FText::FromString(Undo ? Undo : TEXT(""));
									})
							]
					]
			]
		];
	ContentBox->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 6.0f, 0.0f, 0.0f)
		[
			SAssignNew(StatusTextBlock, STextBlock)
				.Font(CustomSlateStyles::_LabelFont9())
				.ColorAndOpacity(CmdTestColors::TextPrimary)
				.AutoWrapText(true)
		];

	RefreshTwinOptions();
	RefreshTwinIdOptions();
	RebuildTwinChips();
	RebuildLocationsList();
}

uint32 UCommandTestWidget::CurrentFields() const
{
	return CommandEntry(CurrentCommand).Fields;
}

bool UCommandTestWidget::IsCurrentCommandLocal() const
{
	return CommandEntry(CurrentCommand).bLocal;
}

void UCommandTestWidget::RunCurrentCommand(bool bUndo)
{
	const FCommandTestEntry& E = CommandEntry(CurrentCommand);
	if (void (UCommandTestWidget::*Method)() = bUndo ? E.Undo : E.Send)
	{
		(this->*Method)();
	}
}

TSharedRef<SWidget> UCommandTestWidget::MakeFieldRow(uint32 FieldMask, TSharedRef<SWidget> Content)
{
	return SNew(SBox)
		.Visibility_Lambda([this, FieldMask]() { return (CurrentFields() & FieldMask) ? EVisibility::Visible : EVisibility::Collapsed; })
		[ Content ];
}

TSharedRef<SWidget> UCommandTestWidget::MakeTwinPicker(FString* Target, bool bMulti)
{
	auto Pick = [this, Target, bMulti](const FString& TwinId)
	{
		if (bMulti)
		{
			SelectedTwinIds.AddUnique(TwinId);
			RebuildTwinChips();
		}
		else if (Target)
		{
			*Target = TwinId;
		}
	};

	TSharedPtr<SComboBox<TSharedPtr<FString>>> Combo;
	TSharedRef<SWidget> Picker = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f)
		[
			SAssignNew(Combo, SComboBox<TSharedPtr<FString>>)
				.OptionsSource(&TwinIdOptions)
				.ReselectionTriggersOnSelectionChanged(true)
				.OnComboBoxOpening_Lambda([this]() { RefreshTwinIdOptions(); })
				.OnGenerateWidget_Lambda([](TSharedPtr<FString> Item)
				{
					return SNew(STextBlock)
						.Text(FText::FromString(Item.IsValid() ? *Item : FString()))
						.Font(CustomSlateStyles::_LabelFont9());
				})
				.OnSelectionChanged_Lambda([Pick](TSharedPtr<FString> Item, ESelectInfo::Type)
				{
					if (Item.IsValid()) { Pick(*Item); }
				})
				[
					SNew(STextBlock)
						.Font(CustomSlateStyles::_LabelFont9())
						.Text_Lambda([this, Target, bMulti]()
						{
							if (!bMulti && Target && !Target->IsEmpty()) { return FText::FromString(*Target); }
							if (TwinIdOptions.Num() == 0) { return LOCTEXT("NoTwins", "No twins loaded in the scene yet"); }
							if (bMulti) { return SelectedTwinIds.Num() > 0 ? LOCTEXT("AddAnotherTwin", "Add another twin") : LOCTEXT("AddTwin", "Add a twin"); }
							return LOCTEXT("SelectTwin", "Select a twin");
						})
						.ColorAndOpacity_Lambda([Target, bMulti]()
						{
							return FSlateColor(!bMulti && Target && !Target->IsEmpty() ? CmdTestColors::TextPrimary : CmdTestColors::TextSecondary);
						})
				]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.0f, 0.0f, 0.0f, 0.0f)
		[
			MakeIconButton(TurboTwinIcons::Action::PickInScene(), LOCTEXT("UseSceneTwinTip", "Use the twin selected in the scene"),
				[this, Pick]()
				{
					const FString TwinId = FindSelectedSceneTwin();
					if (TwinId.IsEmpty()) { SetStatus(TEXT("No twin is selected in the scene")); return; }
					Pick(TwinId);
				})
		];

	TwinCombos.Add(Combo);
	return Picker;
}

void UCommandTestWidget::RebuildTwinChips()
{
	if (!TwinChipsBox.IsValid()) { return; }
	TwinChipsBox->ClearChildren();

	for (const FString& TwinId : SelectedTwinIds)
	{
		TwinChipsBox->AddSlot()
			.Padding(0.0f, 0.0f, 4.0f, 4.0f)
			[
				SNew(SBorder)
					.BorderImage(&CustomSlateStyles::Rounded8Brush())
					.BorderBackgroundColor(CmdTestColors::BgHover)
					.Padding(FMargin(8.0f, 1.0f, 1.0f, 1.0f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock)
								.Text(FText::FromString(TwinId))
								.Font(CustomSlateStyles::_LabelFont9())
								.ColorAndOpacity(CmdTestColors::TextPrimary)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.0f, 0.0f, 0.0f, 0.0f)
						[
							MakeIconButton(TurboTwinIcons::Action::Remove(),
								FText::Format(LOCTEXT("RemoveTwinTip", "Remove {0}"), FText::FromString(TwinId)),
								[this, TwinId]()
								{
									SelectedTwinIds.Remove(TwinId);
									RebuildTwinChips();
								})
						]
					]
			];
	}
}

FString UCommandTestWidget::FindSelectedSceneTwin() const
{
	UTurboTwinSubsystem* TTSub = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!TTSub) { return FString(); }

	TArray<ATwinActor*> Actors;
	TTSub->GetAllTwinActorsInScene(Actors);
	for (ATwinActor* Actor : Actors)
	{
		if (Actor && Actor->bSelected) { return Actor->GetTwinId(); }
	}
	return FString();
}

TSharedRef<SWidget> UCommandTestWidget::BuildSeparator()
{
	return SNew(SBox)
		.HeightOverride(1.0f)
		[
			SNew(SImage)
				.Image(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
				.ColorAndOpacity(CmdTestColors::BorderSubtle)
		];
}

TSharedRef<SWidget> UCommandTestWidget::MakeField(const FString& Label, TSharedPtr<SEditableTextBox>& OutBox, const FString& DefaultValue)
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 4.0f, 0.0f, 0.0f)
		[ MakeFieldLabel(FText::FromString(Label)) ]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 1.0f, 0.0f, 2.0f)
		[
			SAssignNew(OutBox, SEditableTextBox)
				.Style(&CustomSlateStyles::_TextBoxStyle())
				.Text(FText::FromString(DefaultValue))
		];
}

TSharedRef<SWidget> UCommandTestWidget::MakeActionButton(const FText& Label, TFunction<void()> OnClick)
{
	return SNew(SButton)
		.ButtonStyle(&SecondaryButtonStyle())
		.HAlign(HAlign_Center)
		.OnClicked_Lambda([OnClick = MoveTemp(OnClick)]()
		{
			if (OnClick) { OnClick(); }
			return FReply::Handled();
		})
		[
			SNew(STextBlock)
				.Text(Label)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
				.ColorAndOpacity(CmdTestColors::TextPrimary)
		];
}

TSharedRef<SWidget> UCommandTestWidget::MakeIconButton(const FSlateBrush* Icon, const FText& ToolTip, TFunction<void()> OnClick, TAttribute<FSlateColor> Tint)
{
	if (!Tint.IsSet())
	{
		Tint = FSlateColor(CmdTestColors::TextSecondary);
	}
	return SNew(SButton)
		.ButtonStyle(&SecondaryButtonStyle())
		.ToolTipText(ToolTip)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.OnClicked_Lambda([OnClick = MoveTemp(OnClick)]()
		{
			if (OnClick) { OnClick(); }
			return FReply::Handled();
		})
		[
			SNew(SImage)
				.Image(Icon)
				.ColorAndOpacity(Tint)
		];
}

TSharedRef<SWidget> UCommandTestWidget::MakeReadOnlyRow(const FString& Label, TSharedPtr<STextBlock>& OutValue)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			SNew(SBox)
				.MinDesiredWidth(64.0f)
				[ MakeFieldLabel(FText::FromString(Label)) ]
		]
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		[
			SAssignNew(OutValue, STextBlock)
				.Text(FText::FromString(TEXT("-")))
				.Font(CustomSlateStyles::_LabelFont9())
				.ColorAndOpacity(CmdTestColors::TextPrimary)
		];
}

// =============================================================================
// Session State
// =============================================================================

UWorld* UCommandTestWidget::ResolveWorld() const
{
	UWorld* World = GetWorld();
	if (!World && GEngine)
	{
		World = GEngine->GetCurrentPlayWorld();
	}
	return World;
}

USTDBMultiplayerSubsystem* UCommandTestWidget::GetMpSubsystem() const
{
	UWorld* World = ResolveWorld();
	if (!World) return nullptr;
	UGameInstance* GI = World->GetGameInstance();
	if (!GI) return nullptr;
	return GI->GetSubsystem<USTDBMultiplayerSubsystem>();
}

UTmpDbConnection* UCommandTestWidget::GetMpConnection() const
{
	USTDBMultiplayerSubsystem* MpSub = GetMpSubsystem();
	if (!MpSub || !MpSub->IsPresenceReady()) return nullptr;
	return MpSub->GetMpConnection();
}

void UCommandTestWidget::RefreshSessionState()
{
	FString ProjId;
	int64 SessId = 0;
	int64 PresId = 0;

	USTDBMultiplayerSubsystem* MpSub = GetMpSubsystem();
	if (MpSub && MpSub->IsPresenceReady())
	{
		PresId = MpSub->GetPresenceId();
		SessId = MpSub->GetSessionId();
		ProjId = ResolveProjectId();
	}

	// The timer keeps running, so the IDs follow session switches (an orientation
	// moving the user from the default session into its own). The connection state
	// itself is shown live in the header.
	if (ProjectIdTextBlock.IsValid()) ProjectIdTextBlock->SetText(FText::FromString(ProjId.IsEmpty() ? TEXT("-") : ProjId));
	if (SessionIdTextBlock.IsValid()) SessionIdTextBlock->SetText(FText::FromString(FString::Printf(TEXT("%lld"), SessId)));
	if (PresenceIdTextBlock.IsValid()) PresenceIdTextBlock->SetText(FText::FromString(FString::Printf(TEXT("%lld"), PresId)));
}

FString UCommandTestWidget::ResolveProjectId() const
{
	// project_id was removed from PresenceState.
	// Presence is now org-wide with no project scope.
	return TEXT("");
}

int64 UCommandTestWidget::ResolveSessionId() const
{
	USTDBMultiplayerSubsystem* MpSub = GetMpSubsystem();
	return MpSub ? MpSub->GetSessionId() : 0;
}

// =============================================================================
// Timers
// =============================================================================

void UCommandTestWidget::StartAutoRefresh()
{
	UWorld* World = ResolveWorld();
	if (!World) return;

	World->GetTimerManager().SetTimer(
		AutoRefreshTimer,
		FTimerDelegate::CreateWeakLambda(this, [this]() { RefreshSessionState(); }),
		1.0f, true);
}

void UCommandTestWidget::StopAutoRefresh()
{
	UWorld* World = ResolveWorld();
	if (!World) return;

	World->GetTimerManager().ClearTimer(AutoRefreshTimer);
}

// =============================================================================
// Command Senders
// =============================================================================

void UCommandTestWidget::SendHighlightTwin()
{
	UTmpDbConnection* Conn = GetMpConnection();
	if (!Conn || !Conn->Reducers) { SetStatus(TEXT("Not connected")); return; }

	TArray<FString> TwinIds = SelectedTwinIds;
	if (TwinIds.Num() == 0) { SetStatus(TEXT("No twins picked")); return; }

	FStdbMultiplayerModuleBindingsOptionalUInt64 Target;
	int64 TV = ReadInt64Box(TargetPresenceIdBox);
	if (TV != 0) Target = FStdbMultiplayerModuleBindingsOptionalUInt64(static_cast<uint64>(TV));

	FStdbMultiplayerModuleBindingsOptionalUInt32 Dur;
	int32 DV = ReadInt32Box(DurationMsBox);
	if (DV > 0) { Dur.bHasValue = true; Dur.Value = static_cast<uint32>(DV); }

	FStdbMultiplayerModuleBindingsOptionalString Msg;
	FString MS = ReadBox(MessageBox);
	if (!MS.IsEmpty()) { Msg.bHasValue = true; Msg.Value = MS; }

	// Bind reducer callback before calling
	Conn->Reducers->OnCmdHighlightTwin.AddDynamic(this, &UCommandTestWidget::OnHighlightTwinCallback);

	uint64 SessionId = static_cast<uint64>(ResolveSessionId());

	Conn->Reducers->CmdHighlightTwin(SessionId, Target, TwinIds, Dur, Msg);

	SetStatus(FString::Printf(TEXT("Sent HighlightTwin: Session=%llu, Target=%s, Twins=[%s], Duration=%s, Msg=%s"),
		SessionId,
		Target.bHasValue ? *FString::Printf(TEXT("%llu"), Target.Value) : TEXT("none"),
		*FString::Join(TwinIds, TEXT(",")),
		Dur.bHasValue ? *FString::Printf(TEXT("%u"), Dur.Value) : TEXT("none"),
		Msg.bHasValue ? *Msg.Value : TEXT("none")));
}

void UCommandTestWidget::SendHighlightGeo()
{
	UTmpDbConnection* Conn = GetMpConnection();
	if (!Conn || !Conn->Reducers) { SetStatus(TEXT("Not connected")); return; }

	TArray<FString> TwinIds = SelectedTwinIds;
	if (TwinIds.Num() == 0) { SetStatus(TEXT("No twins picked")); return; }
	TArray<FString> PropNames = ParseCommaSeparated(ReadBox(HighlightPropertyNamesBox));

	FStdbMultiplayerModuleBindingsOptionalUInt64 Target;
	int64 TV = ReadInt64Box(TargetPresenceIdBox);
	if (TV != 0) Target = FStdbMultiplayerModuleBindingsOptionalUInt64(static_cast<uint64>(TV));

	FStdbMultiplayerModuleBindingsOptionalUInt32 Dur;
	int32 DV = ReadInt32Box(DurationMsBox);
	if (DV > 0) { Dur.bHasValue = true; Dur.Value = static_cast<uint32>(DV); }

	FStdbMultiplayerModuleBindingsOptionalString Msg;
	FString MS = ReadBox(MessageBox);
	if (!MS.IsEmpty()) { Msg.bHasValue = true; Msg.Value = MS; }

	Conn->Reducers->CmdHighlightGeo(
		static_cast<uint64>(ResolveSessionId()),
		Target, TwinIds, PropNames, Dur, Msg);

	SetStatus(FString::Printf(TEXT("Sent HighlightGeo: %d twin(s), %d props"), TwinIds.Num(), PropNames.Num()));
}

void UCommandTestWidget::SendFlyToTwin()
{
	UTmpDbConnection* Conn = GetMpConnection();
	if (!Conn || !Conn->Reducers) { SetStatus(TEXT("Not connected")); return; }

	FString TwinId = SelectedTwinId;
	if (TwinId.IsEmpty()) { SetStatus(TEXT("No twin picked")); return; }

	FStdbMultiplayerModuleBindingsOptionalUInt64 Target;
	int64 TV = ReadInt64Box(TargetPresenceIdBox);
	if (TV != 0) Target = FStdbMultiplayerModuleBindingsOptionalUInt64(static_cast<uint64>(TV));

	FStdbMultiplayerModuleBindingsOptionalString Msg;
	FString MS = ReadBox(MessageBox);
	if (!MS.IsEmpty()) { Msg.bHasValue = true; Msg.Value = MS; }

	FStdbMultiplayerModuleBindingsOptionalUInt32 Dur;
	int32 DV = ReadInt32Box(DurationMsBox);
	if (DV > 0) { Dur.bHasValue = true; Dur.Value = static_cast<uint32>(DV); }

	Conn->Reducers->CmdFlyToTwin(
		static_cast<uint64>(ResolveSessionId()),
		Target, TwinId, Msg, Dur);

	SetStatus(FString::Printf(TEXT("Sent FlyToTwin: '%s'"), *TwinId));
}

void UCommandTestWidget::SendFlyToLocation()
{
	UTmpDbConnection* Conn = GetMpConnection();
	if (!Conn || !Conn->Reducers) { SetStatus(TEXT("Not connected")); return; }

	FStdbMultiplayerModuleBindingsOptionalUInt64 Target;
	int64 TV = ReadInt64Box(TargetPresenceIdBox);
	if (TV != 0) Target = FStdbMultiplayerModuleBindingsOptionalUInt64(static_cast<uint64>(TV));

	double Lat = ReadDoubleBox(LatitudeBox);
	double Lon = ReadDoubleBox(LongitudeBox);
	double Alt = ReadDoubleBox(AltitudeBox);

	FStdbMultiplayerModuleBindingsOptionalDouble AltOpt;
	if (Alt != 0.0) { AltOpt.bHasValue = true; AltOpt.Value = Alt; }

	FStdbMultiplayerModuleBindingsOptionalString Msg;
	FString MS = ReadBox(MessageBox);
	if (!MS.IsEmpty()) { Msg.bHasValue = true; Msg.Value = MS; }

	FStdbMultiplayerModuleBindingsOptionalUInt32 Dur;
	int32 DV = ReadInt32Box(DurationMsBox);
	if (DV > 0) { Dur.bHasValue = true; Dur.Value = static_cast<uint32>(DV); }

	Conn->Reducers->CmdFlyToLocation(
		static_cast<uint64>(ResolveSessionId()),
		Target, Lat, Lon, AltOpt, Msg, Dur);

	SetStatus(FString::Printf(TEXT("Sent FlyToLocation: (%.6f, %.6f, %.1f)"), Lat, Lon, Alt));
}

void UCommandTestWidget::SendPlayEffect()
{
	UTmpDbConnection* Conn = GetMpConnection();
	if (!Conn || !Conn->Reducers) { SetStatus(TEXT("Not connected")); return; }

	const FString EffectName = ReadBox(EffectNameBox).TrimStartAndEnd();
	if (EffectName.IsEmpty()) { SetStatus(TEXT("No effect name")); return; }
	if (SelectedTwinIds.Num() > 1) { SetStatus(TEXT("Play Effect takes one twin at most")); return; }

	FStdbMultiplayerModuleBindingsOptionalUInt64 Target;
	int64 TV = ReadInt64Box(TargetPresenceIdBox);
	if (TV != 0) Target = FStdbMultiplayerModuleBindingsOptionalUInt64(static_cast<uint64>(TV));

	FStdbMultiplayerModuleBindingsOptionalString TwinId;
	if (SelectedTwinIds.Num() == 1) { TwinId.bHasValue = true; TwinId.Value = SelectedTwinIds[0]; }

	// Latitude and longitude 0 mean no place; with a place the altitude always goes along.
	FStdbMultiplayerModuleBindingsOptionalDouble Lat, Lon, Alt;
	const double LatV = ReadDoubleBox(LatitudeBox);
	const double LonV = ReadDoubleBox(LongitudeBox);
	if (LatV != 0.0 || LonV != 0.0)
	{
		Lat.bHasValue = true; Lat.Value = LatV;
		Lon.bHasValue = true; Lon.Value = LonV;
		Alt.bHasValue = true; Alt.Value = ReadDoubleBox(AltitudeBox);
	}

	FStdbMultiplayerModuleBindingsOptionalString Msg;
	FString MS = ReadBox(MessageBox);
	if (!MS.IsEmpty()) { Msg.bHasValue = true; Msg.Value = MS; }

	// No parameters yet: the column ships empty in the first version.
	Conn->Reducers->CmdPlayEffect(static_cast<uint64>(ResolveSessionId()), Target, EffectName, TwinId, Lat, Lon, Alt, TArray<FTmpEffectParamType>(), Msg);

	SetStatus(FString::Printf(TEXT("Sent PlayEffect '%s' %s"), *EffectName,
		TwinId.bHasValue ? *FString::Printf(TEXT("on %s"), *TwinId.Value)
		: Lat.bHasValue ? *FString::Printf(TEXT("at (%.6f, %.6f, %.1f)"), LatV, LonV, Alt.Value)
		: TEXT("with no place")));
}

void UCommandTestWidget::SendLookAtTwin()
{
	UTmpDbConnection* Conn = GetMpConnection();
	if (!Conn || !Conn->Reducers) { SetStatus(TEXT("Not connected")); return; }

	FString TwinId = SelectedTwinId;
	if (TwinId.IsEmpty()) { SetStatus(TEXT("No twin picked")); return; }

	FStdbMultiplayerModuleBindingsOptionalUInt64 Target;
	int64 TV = ReadInt64Box(TargetPresenceIdBox);
	if (TV != 0) Target = FStdbMultiplayerModuleBindingsOptionalUInt64(static_cast<uint64>(TV));

	FStdbMultiplayerModuleBindingsOptionalString Msg;
	FString MS = ReadBox(MessageBox);
	if (!MS.IsEmpty()) { Msg.bHasValue = true; Msg.Value = MS; }

	FStdbMultiplayerModuleBindingsOptionalUInt32 Dur;
	int32 DV = ReadInt32Box(DurationMsBox);
	if (DV > 0) { Dur.bHasValue = true; Dur.Value = static_cast<uint32>(DV); }

	Conn->Reducers->CmdLookAtTwin(
		static_cast<uint64>(ResolveSessionId()),
		Target, TwinId, Msg, Dur);

	SetStatus(FString::Printf(TEXT("Sent LookAtTwin: '%s'"), *TwinId));
}

void UCommandTestWidget::SendLookAtLocation()
{
	UTmpDbConnection* Conn = GetMpConnection();
	if (!Conn || !Conn->Reducers) { SetStatus(TEXT("Not connected")); return; }

	FStdbMultiplayerModuleBindingsOptionalUInt64 Target;
	int64 TV = ReadInt64Box(TargetPresenceIdBox);
	if (TV != 0) Target = FStdbMultiplayerModuleBindingsOptionalUInt64(static_cast<uint64>(TV));

	double Lat = ReadDoubleBox(LatitudeBox);
	double Lon = ReadDoubleBox(LongitudeBox);
	double Alt = ReadDoubleBox(AltitudeBox);

	FStdbMultiplayerModuleBindingsOptionalDouble AltOpt;
	if (Alt != 0.0) { AltOpt.bHasValue = true; AltOpt.Value = Alt; }

	FStdbMultiplayerModuleBindingsOptionalString Msg;
	FString MS = ReadBox(MessageBox);
	if (!MS.IsEmpty()) { Msg.bHasValue = true; Msg.Value = MS; }

	FStdbMultiplayerModuleBindingsOptionalUInt32 Dur;
	int32 DV = ReadInt32Box(DurationMsBox);
	if (DV > 0) { Dur.bHasValue = true; Dur.Value = static_cast<uint32>(DV); }

	Conn->Reducers->CmdLookAtLocation(
		static_cast<uint64>(ResolveSessionId()),
		Target, Lat, Lon, AltOpt, Msg, Dur);

	SetStatus(FString::Printf(TEXT("Sent LookAtLocation: (%.6f, %.6f, %.1f)"), Lat, Lon, Alt));
}

void UCommandTestWidget::SendFlyAndLookAt()
{
	UTmpDbConnection* Conn = GetMpConnection();
	if (!Conn || !Conn->Reducers) { SetStatus(TEXT("Not connected")); return; }

	FString FlyTwinId = SelectedTwinId;
	FString LookAtTwinIdVal = LookAtTwinId;

	if (FlyTwinId.IsEmpty() || LookAtTwinIdVal.IsEmpty())
	{
		SetStatus(TEXT("Pick both the fly-to twin and the look-at twin"));
		return;
	}

	FStdbMultiplayerModuleBindingsOptionalUInt64 Target;
	int64 TV = ReadInt64Box(TargetPresenceIdBox);
	if (TV != 0) Target = FStdbMultiplayerModuleBindingsOptionalUInt64(static_cast<uint64>(TV));

	FStdbMultiplayerModuleBindingsOptionalUInt32 Dur;
	int32 DV = ReadInt32Box(DurationMsBox);
	if (DV > 0) { Dur.bHasValue = true; Dur.Value = static_cast<uint32>(DV); }

	FStdbMultiplayerModuleBindingsOptionalFloat Blend;
	float BV = FCString::Atof(*ReadBox(LookAtBlendStartBox));
	if (BV > 0.0f) { Blend.bHasValue = true; Blend.Value = BV; }

	FStdbMultiplayerModuleBindingsOptionalString Msg;
	FString MS = ReadBox(MessageBox);
	if (!MS.IsEmpty()) { Msg.bHasValue = true; Msg.Value = MS; }

	Conn->Reducers->CmdFlyAndLookAt(
		static_cast<uint64>(ResolveSessionId()),
		Target,
		FTmpCommandTargetType::Twin(FlyTwinId),
		FTmpCommandTargetType::Twin(LookAtTwinIdVal),
		Dur, Blend, Msg);

	SetStatus(FString::Printf(TEXT("Sent FlyAndLookAt: Fly='%s', Look='%s'"), *FlyTwinId, *LookAtTwinIdVal));
}

void UCommandTestWidget::SendOrbitTwin()
{
	UTmpDbConnection* Conn = GetMpConnection();
	if (!Conn || !Conn->Reducers) { SetStatus(TEXT("Not connected")); return; }

	FString TwinId = SelectedTwinId;
	if (TwinId.IsEmpty()) { SetStatus(TEXT("No twin picked")); return; }

	FStdbMultiplayerModuleBindingsOptionalUInt64 Target;
	int64 TV = ReadInt64Box(TargetPresenceIdBox);
	if (TV != 0) Target = FStdbMultiplayerModuleBindingsOptionalUInt64(static_cast<uint64>(TV));

	FStdbMultiplayerModuleBindingsOptionalFloat Dist;
	float DV = FCString::Atof(*ReadBox(OrbitDistanceBox));
	if (DV != 0.0f) { Dist.bHasValue = true; Dist.Value = DV; }

	FStdbMultiplayerModuleBindingsOptionalFloat Pitch;
	float PV = FCString::Atof(*ReadBox(OrbitPitchBox));
	if (PV != 0.0f) { Pitch.bHasValue = true; Pitch.Value = PV; }

	FStdbMultiplayerModuleBindingsOptionalFloat Speed;
	float SV = FCString::Atof(*ReadBox(OrbitRotateSpeedBox));
	if (SV != 0.0f) { Speed.bHasValue = true; Speed.Value = SV; }

	FStdbMultiplayerModuleBindingsOptionalUInt32 Dur;
	int32 DurV = ReadInt32Box(OrbitDurationMsBox);
	if (DurV > 0) { Dur.bHasValue = true; Dur.Value = static_cast<uint32>(DurV); }

	FStdbMultiplayerModuleBindingsOptionalString Msg;
	FString MS = ReadBox(MessageBox);
	if (!MS.IsEmpty()) { Msg.bHasValue = true; Msg.Value = MS; }

	Conn->Reducers->CmdOrbitTwin(
		static_cast<uint64>(ResolveSessionId()),
		Target, TwinId, Dist, Pitch, Speed, Dur, Msg);

	SetStatus(FString::Printf(TEXT("Sent OrbitTwin: '%s'"), *TwinId));
}

void UCommandTestWidget::SendFollowTwin()
{
	UTmpDbConnection* Conn = GetMpConnection();
	if (!Conn || !Conn->Reducers) { SetStatus(TEXT("Not connected")); return; }

	FString TwinId = SelectedTwinId;
	if (TwinId.IsEmpty()) { SetStatus(TEXT("No twin picked")); return; }

	FStdbMultiplayerModuleBindingsOptionalUInt64 Target;
	int64 TV = ReadInt64Box(TargetPresenceIdBox);
	if (TV != 0) Target = FStdbMultiplayerModuleBindingsOptionalUInt64(static_cast<uint64>(TV));

	FStdbMultiplayerModuleBindingsOptionalFloat Dist;
	float DV = FCString::Atof(*ReadBox(FollowDistanceBox));
	if (DV != 0.0f) { Dist.bHasValue = true; Dist.Value = DV; }

	FStdbMultiplayerModuleBindingsOptionalFloat Pitch;
	float PV = FCString::Atof(*ReadBox(FollowPitchBox));
	if (PV != 0.0f) { Pitch.bHasValue = true; Pitch.Value = PV; }

	FStdbMultiplayerModuleBindingsOptionalString Msg;
	FString MS = ReadBox(MessageBox);
	if (!MS.IsEmpty()) { Msg.bHasValue = true; Msg.Value = MS; }

	Conn->Reducers->CmdFollowTwin(
		static_cast<uint64>(ResolveSessionId()),
		Target, TwinId, Dist, Pitch, Msg);

	SetStatus(FString::Printf(TEXT("Sent FollowTwin: '%s'"), *TwinId));
}

void UCommandTestWidget::SendStopCamera()
{
	UTmpDbConnection* Conn = GetMpConnection();
	if (!Conn || !Conn->Reducers) { SetStatus(TEXT("Not connected")); return; }

	FStdbMultiplayerModuleBindingsOptionalUInt64 Target;
	int64 TV = ReadInt64Box(TargetPresenceIdBox);
	if (TV != 0) Target = FStdbMultiplayerModuleBindingsOptionalUInt64(static_cast<uint64>(TV));

	Conn->Reducers->CmdStopCamera(static_cast<uint64>(ResolveSessionId()), Target);

	SetStatus(TEXT("Sent StopCamera"));
}

void UCommandTestWidget::SendSelectTwins()
{
	UTmpDbConnection* Conn = GetMpConnection();
	if (!Conn || !Conn->Reducers) { SetStatus(TEXT("Not connected")); return; }

	TArray<FString> TwinIds = SelectedTwinIds;
	if (TwinIds.Num() == 0) { SetStatus(TEXT("No twins picked")); return; }

	FStdbMultiplayerModuleBindingsOptionalUInt64 Target;
	int64 TV = ReadInt64Box(TargetPresenceIdBox);
	if (TV != 0) Target = FStdbMultiplayerModuleBindingsOptionalUInt64(static_cast<uint64>(TV));

	FStdbMultiplayerModuleBindingsOptionalString Msg;
	FString MS = ReadBox(MessageBox);
	if (!MS.IsEmpty()) { Msg.bHasValue = true; Msg.Value = MS; }

	Conn->Reducers->CmdSelectTwins(
		static_cast<uint64>(ResolveSessionId()),
		Target, TwinIds, Msg);

	SetStatus(FString::Printf(TEXT("Sent SelectTwins: %d twin(s)"), TwinIds.Num()));
}

void UCommandTestWidget::SendClearSelection()
{
	UTmpDbConnection* Conn = GetMpConnection();
	if (!Conn || !Conn->Reducers) { SetStatus(TEXT("Not connected")); return; }

	FStdbMultiplayerModuleBindingsOptionalUInt64 Target;
	int64 TV = ReadInt64Box(TargetPresenceIdBox);
	if (TV != 0) Target = FStdbMultiplayerModuleBindingsOptionalUInt64(static_cast<uint64>(TV));

	Conn->Reducers->CmdClearSelection(static_cast<uint64>(ResolveSessionId()), Target);

	SetStatus(TEXT("Sent ClearSelection"));
}

void UCommandTestWidget::SendSetTransparency()
{
	UTmpDbConnection* Conn = GetMpConnection();
	if (!Conn || !Conn->Reducers) { SetStatus(TEXT("Not connected")); return; }

	TArray<FString> TwinIds = SelectedTwinIds;
	if (TwinIds.Num() == 0) { SetStatus(TEXT("No twins picked")); return; }

	// Opacity 0.0-1.0; values >= 1.0 mean "restore" (see PlayerCommandDispatcher).
	float Opacity = FCString::Atof(*ReadBox(OpacityBox));

	FStdbMultiplayerModuleBindingsOptionalUInt64 Target;
	int64 TV = ReadInt64Box(TargetPresenceIdBox);
	if (TV != 0) Target = FStdbMultiplayerModuleBindingsOptionalUInt64(static_cast<uint64>(TV));

	FStdbMultiplayerModuleBindingsOptionalUInt32 Dur;
	int32 DV = ReadInt32Box(DurationMsBox);
	if (DV > 0) { Dur.bHasValue = true; Dur.Value = static_cast<uint32>(DV); }

	FStdbMultiplayerModuleBindingsOptionalString Msg;
	FString MS = ReadBox(MessageBox);
	if (!MS.IsEmpty()) { Msg.bHasValue = true; Msg.Value = MS; }

	Conn->Reducers->CmdSetTransparency(
		static_cast<uint64>(ResolveSessionId()),
		Target, TwinIds, Opacity, Dur, Msg);

	SetStatus(FString::Printf(TEXT("Sent SetTransparency - %d twin(s) to opacity %.2f"), TwinIds.Num(), Opacity));
}

void UCommandTestWidget::SendRestoreTransparency()
{
	UTmpDbConnection* Conn = GetMpConnection();
	if (!Conn || !Conn->Reducers) { SetStatus(TEXT("Not connected")); return; }

	TArray<FString> TwinIds = SelectedTwinIds;
	if (TwinIds.Num() == 0) { SetStatus(TEXT("No twins picked")); return; }

	FStdbMultiplayerModuleBindingsOptionalUInt64 Target;
	int64 TV = ReadInt64Box(TargetPresenceIdBox);
	if (TV != 0) Target = FStdbMultiplayerModuleBindingsOptionalUInt64(static_cast<uint64>(TV));

	FStdbMultiplayerModuleBindingsOptionalUInt32 Dur;
	FStdbMultiplayerModuleBindingsOptionalString Msg;
	FString MS = ReadBox(MessageBox);
	if (!MS.IsEmpty()) { Msg.bHasValue = true; Msg.Value = MS; }

	// Opacity >= 1.0 restores original transparency.
	Conn->Reducers->CmdSetTransparency(
		static_cast<uint64>(ResolveSessionId()),
		Target, TwinIds, 1.0f, Dur, Msg);

	SetStatus(FString::Printf(TEXT("Sent RestoreTransparency - %d twin(s)"), TwinIds.Num()));
}

ATurboTwinCameraController* UCommandTestWidget::GetCameraController() const
{
	UWorld* World = ResolveWorld();
	return World ? Cast<ATurboTwinCameraController>(UGameplayStatics::GetPlayerController(World, 0)) : nullptr;
}

void UCommandTestWidget::SendFlyAlongPath()
{
	// FlyAlongPath has no client-callable multiplayer reducer, so (like the
	// `tt.FlyAlongPath` console command) this drives the local camera controller
	// directly to exercise the real Catmull-Rom spline flight in-editor.
	ATurboTwinCameraController* CC = GetCameraController();
	if (!CC)
	{
		SetStatus(TEXT("No TurboTwin camera controller in this world"));
		return;
	}

	const int32 NumPoints = FMath::Max(2, ReadInt32Box(FlyPathNumPointsBox));
	const float SpacingCm = static_cast<float>(ReadDoubleBox(FlyPathSpacingBox)) * 100.0f; // m -> cm
	const float LateralCm = static_cast<float>(ReadDoubleBox(FlyPathLateralBox)) * 100.0f; // m -> cm
	const float Duration = static_cast<float>(ReadDoubleBox(FlyPathDurationBox));          // seconds (0 = auto)

	// Anchor at the live camera position / facing (flattened to the horizon).
	const FVector Origin = CC->PlayerCameraManager
		? CC->PlayerCameraManager->GetCameraLocation()
		: (CC->GetPawn() ? CC->GetPawn()->GetActorLocation() : FVector::ZeroVector);
	const float Yaw = CC->GetControlRotation().Yaw;
	const FRotationMatrix Basis(FRotator(0.0f, Yaw, 0.0f));
	const FVector Forward = Basis.GetScaledAxis(EAxis::X);
	const FVector Right = Basis.GetScaledAxis(EAxis::Y);

	TArray<FVector> Path;
	Path.Reserve(NumPoints);
	for (int32 i = 0; i < NumPoints; ++i)
	{
		// Lateral offset swings as a sine so the path curves left then right --
		// exercises the spline and tangent-follow look. Z unchanged (level route).
		const float Along = SpacingCm * static_cast<float>(i);
		const float Side = FMath::Sin(static_cast<float>(i) * (PI / 2.5f)) * LateralCm;
		Path.Add(Origin + Forward * Along + Right * Side);
	}

	CC->FlyAlongPath(Path, Duration);

	SetStatus(FString::Printf(TEXT("FlyAlongPath (S-curve): %d waypoints, duration=%.1f (0=auto), spacing=%.0fm, lateral=%.0fm"),
		Path.Num(), Duration, SpacingCm / 100.0f, LateralCm / 100.0f));
}

void UCommandTestWidget::RefreshTwinOptions()
{
	UWorld* World = ResolveWorld();

	// Remember the current selection so we can keep it if it still exists.
	const FString PrevTwin = FlyPathSelectedTwin.IsValid() ? FlyPathSelectedTwin->TwinId : FString();
	const FName PrevProp = FlyPathSelectedTwin.IsValid() ? FlyPathSelectedTwin->PropertyName : NAME_None;

	FlyPathTwinOptions.Reset();
	FlyPathSelectedTwin.Reset();

	if (World)
	{
		TMap<FString, int32> TwinCounts; // twin id -> number of LineString properties (for label disambiguation)
		for (TActorIterator<AGeoLineStringVisualActor> It(World); It; ++It)
		{
			if (It->GetWaypointsWorld().Num() < 2)
			{
				continue; // not a usable path yet
			}
			TSharedPtr<FFlyPathTwinOption> Option = MakeShared<FFlyPathTwinOption>();
			Option->TwinId = It->GetTwinId();
			Option->PropertyName = It->GetPropertyName();
			Option->Label = Option->TwinId;
			FlyPathTwinOptions.Add(Option);
			TwinCounts.FindOrAdd(Option->TwinId)++;
		}

		// Disambiguate labels for twins carrying more than one LineString property.
		for (const TSharedPtr<FFlyPathTwinOption>& Option : FlyPathTwinOptions)
		{
			if (TwinCounts.FindRef(Option->TwinId) > 1)
			{
				Option->Label = FString::Printf(TEXT("%s (%s)"), *Option->TwinId, *Option->PropertyName.ToString());
			}
		}

		FlyPathTwinOptions.Sort([](const TSharedPtr<FFlyPathTwinOption>& A, const TSharedPtr<FFlyPathTwinOption>& B)
		{
			return A->Label < B->Label;
		});

		// Reselect the previous twin/property if it is still present.
		for (const TSharedPtr<FFlyPathTwinOption>& Option : FlyPathTwinOptions)
		{
			if (Option->TwinId == PrevTwin && Option->PropertyName == PrevProp)
			{
				FlyPathSelectedTwin = Option;
				break;
			}
		}
	}

	if (FlyPathTwinCombo.IsValid())
	{
		FlyPathTwinCombo->RefreshOptions();
		FlyPathTwinCombo->SetSelectedItem(FlyPathSelectedTwin);
	}
}

void UCommandTestWidget::SendFlyAlongPathFromTwin()
{
	ATurboTwinCameraController* CC = GetCameraController();
	UWorld* World = ResolveWorld();
	if (!CC || !World)
	{
		SetStatus(TEXT("No TurboTwin camera controller in this world"));
		return;
	}

	if (!FlyPathSelectedTwin.IsValid())
	{
		// Nothing picked yet -- populate the list so the user sees what's available.
		RefreshTwinOptions();
		SetStatus(FlyPathTwinOptions.Num() > 0
			? TEXT("Select a twin from the dropdown first")
			: TEXT("No twins with a LineString property found in the scene"));
		return;
	}

	const FString TwinId = FlyPathSelectedTwin->TwinId;
	const FName WantProp = FlyPathSelectedTwin->PropertyName;

	// Find the spawned LineString visual for this twin+property and read its
	// waypoints. (The geo->world conversion is already done when the line is drawn.)
	TArray<FVector> Path;
	for (TActorIterator<AGeoLineStringVisualActor> It(World); It; ++It)
	{
		if (It->GetTwinId() == TwinId && It->GetPropertyName() == WantProp)
		{
			Path = It->GetWaypointsWorld();
			break;
		}
	}

	if (Path.Num() < 2)
	{
		SetStatus(FString::Printf(TEXT("LineString for twin '%s'.%s is no longer available (reopen the dropdown)"),
			*TwinId, *WantProp.ToString()));
		return;
	}

	// Lift each waypoint to eye level above the line (metres -> cm, world up),
	// mirroring the editor's per-command FlyAlongPath eye-height offset.
	const double EyeHeightM = ReadDoubleBox(FlyPathEyeHeightBox);
	for (FVector& P : Path) { P.Z += EyeHeightM * 100.0; }

	const float Duration = static_cast<float>(ReadDoubleBox(FlyPathDurationBox));
	CC->FlyAlongPath(Path, Duration);

	SetStatus(FString::Printf(TEXT("FlyAlongPath (twin '%s'.%s): %d waypoints, eyeHeight=%.1fm, duration=%.1f (0=auto)"),
		*TwinId, *WantProp.ToString(), Path.Num(), EyeHeightM, Duration));
}

void UCommandTestWidget::SendFlyAlongPathFromLocations()
{
	ATurboTwinCameraController* CC = GetCameraController();
	if (!CC) { SetStatus(TEXT("No TurboTwin camera controller in this world")); return; }

	TArray<FVector> Path;
	Path.Reserve(FlyPathWaypoints.Num());
	for (const FGeographicCoordinates& Geo : FlyPathWaypoints)
	{
		Path.Add(UCoordinateConversionLibrary::GeoToUnreal(CC, Geo));
	}

	if (Path.Num() < 2)
	{
		SetStatus(TEXT("Need at least 2 waypoints. Use Add, then pick each on the terrain."));
		return;
	}

	// Lift each waypoint to eye level above the entered altitudes (metres -> cm, world up).
	const double EyeHeightM = ReadDoubleBox(FlyPathEyeHeightBox);
	for (FVector& P : Path) { P.Z += EyeHeightM * 100.0; }

	const float Duration = static_cast<float>(ReadDoubleBox(FlyPathDurationBox));
	CC->FlyAlongPath(Path, Duration);

	SetStatus(FString::Printf(TEXT("FlyAlongPath (locations): %d waypoints, eyeHeight=%.1fm, duration=%.1f (0=auto)"),
		Path.Num(), EyeHeightM, Duration));
}

// -----------------------------------------------------------------------------
// Fly Location Array: editable waypoint list (pick from terrain / focus)
// -----------------------------------------------------------------------------

void UCommandTestWidget::RebuildLocationsList()
{
	if (!FlyPathLocationsList.IsValid()) { return; }
	FlyPathLocationsList->ClearChildren();

	if (FlyPathWaypoints.Num() == 0)
	{
		FlyPathLocationsList->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
				.Text(LOCTEXT("NoWaypoints", "No waypoints yet. Click Add, then pick each on the terrain."))
				.Font(CustomSlateStyles::_LabelFont9())
				.ColorAndOpacity(CmdTestColors::TextSecondary)
				.AutoWrapText(true)
		];
		return;
	}

	for (int32 i = 0; i < FlyPathWaypoints.Num(); ++i)
	{
		const FGeographicCoordinates& G = FlyPathWaypoints[i];
		const FString Coords = FString::Printf(TEXT("%d. %.6f, %.6f, %.1f"), i + 1, G.Latitude, G.Longitude, G.Altitude);
		const bool bPicking = (FlyPathPickIndex == i);

		FlyPathLocationsList->AddSlot()
			.AutoHeight()
			.Padding(0.0f, 1.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock)
						.Text(FText::FromString(Coords))
						.Font(CustomSlateStyles::_LabelFont9())
						.ColorAndOpacity(bPicking ? CmdTestColors::StatusWarning : CmdTestColors::TextPrimary)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f, 0.0f, 0.0f, 0.0f)
				[ MakeIconButton(TurboTwinIcons::Action::PickInScene(),
					bPicking ? LOCTEXT("PickingTip", "Click the terrain (click again to cancel)") : LOCTEXT("PickTip", "Pick on the terrain"),
					[this, i]() { BeginPickWaypoint(i); },
					FSlateColor(bPicking ? CmdTestColors::StatusWarning : CmdTestColors::TextSecondary)) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f, 0.0f, 0.0f, 0.0f)
				[ MakeIconButton(TurboTwinIcons::Action::Focus(), LOCTEXT("FocusTip", "Focus"), [this, i]() { FocusWaypoint(i); }) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f, 0.0f, 0.0f, 0.0f)
				[ MakeIconButton(TurboTwinIcons::Action::Remove(), LOCTEXT("RemoveWpTip", "Remove waypoint"), [this, i]() { RemoveWaypoint(i); }) ]
			];
	}
}

void UCommandTestWidget::AddWaypoint()
{
	// Default a new waypoint to the current camera position so Focus works
	// immediately and Pick can then refine it.
	FGeographicCoordinates Geo;
	if (ATurboTwinCameraController* CC = GetCameraController())
	{
		const FVector CamLoc = CC->PlayerCameraManager
			? CC->PlayerCameraManager->GetCameraLocation()
			: (CC->GetPawn() ? CC->GetPawn()->GetActorLocation() : FVector::ZeroVector);
		Geo = UCoordinateConversionLibrary::UnrealToGeo(CC, CamLoc);
	}

	FlyPathWaypoints.Add(Geo);
	RebuildLocationsList();
	SetStatus(FString::Printf(TEXT("Added waypoint %d: Pick to set it on the terrain"), FlyPathWaypoints.Num()));
}

void UCommandTestWidget::RemoveWaypoint(int32 Index)
{
	if (!FlyPathWaypoints.IsValidIndex(Index)) { return; }

	// Keep the pending pick index consistent with the shifted array.
	if (FlyPathPickIndex == Index)
	{
		if (UWorld* World = ResolveWorld()) { World->GetTimerManager().ClearTimer(FlyPathPickTimer); }
		FlyPathPickIndex = INDEX_NONE;
	}
	else if (FlyPathPickIndex > Index)
	{
		--FlyPathPickIndex;
	}

	FlyPathWaypoints.RemoveAt(Index);
	RebuildLocationsList();
}

void UCommandTestWidget::FocusWaypoint(int32 Index)
{
	ATurboTwinCameraController* CC = GetCameraController();
	UWorld* World = ResolveWorld();
	if (!CC || !World || !FlyPathWaypoints.IsValidIndex(Index))
	{
		SetStatus(TEXT("Cannot focus waypoint (not in a play world?)"));
		return;
	}

	const FVector PointWS = UCoordinateConversionLibrary::GeoToUnreal(CC, FlyPathWaypoints[Index]);
	const FVector CamLoc = CC->PlayerCameraManager
		? CC->PlayerCameraManager->GetCameraLocation()
		: (CC->GetPawn() ? CC->GetPawn()->GetActorLocation() : FVector::ZeroVector);

	// Stand off ~50 m back (horizontally, toward the camera) and 20 m up, looking at the point.
	FVector ToCam = CamLoc - PointWS;
	ToCam.Z = 0.0;
	ToCam = ToCam.GetSafeNormal();
	if (ToCam.IsNearlyZero())
	{
		const FRotator R = CC->GetControlRotation();
		ToCam = -FRotationMatrix(FRotator(0.0f, R.Yaw, 0.0f)).GetScaledAxis(EAxis::X);
	}
	const FVector FocusPos = PointWS + ToCam * 5000.0 + FVector(0.0, 0.0, 2000.0);

	CC->FlyToLocationWithLookAt(FocusPos, PointWS, 1.5f, 0.0f);
	DrawDebugSphere(World, PointWS, 200.0f, 16, FColor::Yellow, false, 5.0f, 0, 5.0f);
	SetStatus(FString::Printf(TEXT("Focusing waypoint %d"), Index + 1));
}

void UCommandTestWidget::BeginPickWaypoint(int32 Index)
{
	UWorld* World = ResolveWorld();
	if (!World || !FlyPathWaypoints.IsValidIndex(Index)) { return; }

	// Clicking Pick on an already-armed row cancels it.
	if (FlyPathPickIndex == Index)
	{
		World->GetTimerManager().ClearTimer(FlyPathPickTimer);
		FlyPathPickIndex = INDEX_NONE;
		RebuildLocationsList();
		SetStatus(TEXT("Pick cancelled"));
		return;
	}

	FlyPathPickIndex = Index;
	// The click that pressed this button counts as "already down"; wait for the next press.
	bFlyPathPrevMouseDown = true;
	World->GetTimerManager().SetTimer(
		FlyPathPickTimer,
		FTimerDelegate::CreateWeakLambda(this, [this]() { PollWaypointPick(); }),
		0.02f, /*bLoop=*/true);

	RebuildLocationsList();
	SetStatus(FString::Printf(TEXT("Click the terrain to set waypoint %d (Pick again to cancel)"), Index + 1));
}

void UCommandTestWidget::PollWaypointPick()
{
	UWorld* World = ResolveWorld();
	ATurboTwinCameraController* CC = GetCameraController();
	if (!World || !CC || FlyPathPickIndex == INDEX_NONE)
	{
		if (World) { World->GetTimerManager().ClearTimer(FlyPathPickTimer); }
		FlyPathPickIndex = INDEX_NONE;
		return;
	}

	const bool bDown = CC->IsInputKeyDown(EKeys::LeftMouseButton);
	const bool bRising = bDown && !bFlyPathPrevMouseDown;
	bFlyPathPrevMouseDown = bDown;
	if (!bRising) { return; }

	// Ignore clicks that land on the command panel itself (only terrain clicks count).
	if (RootWidget.IsValid() && FSlateApplication::IsInitialized())
	{
		const FVector2D CursorPos = FSlateApplication::Get().GetCursorPos();
		if (RootWidget->GetTickSpaceGeometry().IsUnderLocation(CursorPos))
		{
			return; // stay armed
		}
	}

	const ECollisionChannel TerrainChannel = UTurboTwinSettings::Get()
		? UTurboTwinSettings::Get()->TerrainTraceChannel.GetValue()
		: ECC_Visibility;

	FHitResult Hit;
	bool bHit = CC->GetHitResultUnderCursor(TerrainChannel, /*bTraceComplex=*/true, Hit);
	if (!bHit && TerrainChannel != ECC_Visibility)
	{
		bHit = CC->GetHitResultUnderCursor(ECC_Visibility, /*bTraceComplex=*/true, Hit); // fallback
	}
	if (!bHit)
	{
		SetStatus(TEXT("No terrain under cursor: click on the ground"));
		return; // stay armed
	}

	const int32 Index = FlyPathPickIndex;
	if (FlyPathWaypoints.IsValidIndex(Index))
	{
		FlyPathWaypoints[Index] = UCoordinateConversionLibrary::UnrealToGeo(CC, Hit.ImpactPoint);
	}

	World->GetTimerManager().ClearTimer(FlyPathPickTimer);
	FlyPathPickIndex = INDEX_NONE;
	DrawDebugSphere(World, Hit.ImpactPoint, 150.0f, 16, FColor::Green, false, 3.0f, 0, 4.0f);
	RebuildLocationsList();

	if (FlyPathWaypoints.IsValidIndex(Index))
	{
		const FGeographicCoordinates& G = FlyPathWaypoints[Index];
		SetStatus(FString::Printf(TEXT("Set waypoint %d = %.6f, %.6f, %.1f"),
			Index + 1, G.Latitude, G.Longitude, G.Altitude));
	}
}

// =============================================================================
// Reducer Callbacks
// =============================================================================

void UCommandTestWidget::OnHighlightTwinCallback(
	const FTmpReducerEventContext& Context,
	uint64 SessionId,
	FStdbMultiplayerModuleBindingsOptionalUInt64 TargetPresenceId,
	const TArray<FString>& TwinIds,
	FStdbMultiplayerModuleBindingsOptionalUInt32 DurationMs,
	const FStdbMultiplayerModuleBindingsOptionalString& Message)
{
	// Unbind immediately -- one-shot callback
	if (UTmpDbConnection* Conn = GetMpConnection())
	{
		Conn->Reducers->OnCmdHighlightTwin.RemoveDynamic(this, &UCommandTestWidget::OnHighlightTwinCallback);
	}

	if (Context.Event.Status.IsCommitted())
	{
		SetStatus(FString::Printf(TEXT("HighlightTwin SUCCESS: %d twin(s)"), TwinIds.Num()));
		if (StatusTextBlock.IsValid()) StatusTextBlock->SetColorAndOpacity(CmdTestColors::StatusSuccess);
	}
	else if (Context.Event.Status.IsFailed())
	{
		FString Error = Context.Event.Status.GetAsFailed();
		SetStatus(FString::Printf(TEXT("HighlightTwin FAILED: %s"), *Error));
		if (StatusTextBlock.IsValid()) StatusTextBlock->SetColorAndOpacity(CmdTestColors::StatusError);
		UE_LOG(LogCommandTestWidget, Error, TEXT("CmdHighlightTwin reducer failed: %s"), *Error);
	}
}

// =============================================================================
// Helpers
// =============================================================================

TArray<FString> UCommandTestWidget::ParseCommaSeparated(const FString& Input)
{
	TArray<FString> Result;
	Input.ParseIntoArray(Result, TEXT(","));
	for (FString& Item : Result) { Item.TrimStartAndEndInline(); }
	Result.RemoveAll([](const FString& S) { return S.IsEmpty(); });
	return Result;
}

void UCommandTestWidget::SetStatus(const FString& InMsg)
{
	if (StatusTextBlock.IsValid())
	{
		StatusTextBlock->SetText(FText::FromString(InMsg));
		StatusTextBlock->SetColorAndOpacity(CmdTestColors::TextPrimary);
	}
	if (!InMsg.IsEmpty())
	{
		UE_LOG(LogCommandTestWidget, Log, TEXT("%s"), *InMsg);
	}
}

// =============================================================================
// Show Twin Info (local)
// =============================================================================

void UCommandTestWidget::RefreshTwinIdOptions()
{
	TwinIdOptions.Reset();

	TArray<ATwinActor*> Actors;
	if (UTurboTwinSubsystem* TTSub = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
	{
		TTSub->GetAllTwinActorsInScene(Actors);
	}

	TArray<FString> Ids;
	Ids.Reserve(Actors.Num());
	for (ATwinActor* Actor : Actors)
	{
		if (Actor)
		{
			const FString Id = Actor->GetTwinId();
			if (!Id.IsEmpty())
			{
				Ids.AddUnique(Id);
			}
		}
	}
	Ids.Sort();

	for (const FString& Id : Ids)
	{
		TwinIdOptions.Add(MakeShared<FString>(Id));
	}

	for (const TWeakPtr<SComboBox<TSharedPtr<FString>>>& Weak : TwinCombos)
	{
		if (TSharedPtr<SComboBox<TSharedPtr<FString>>> Combo = Weak.Pin())
		{
			Combo->RefreshOptions();
		}
	}
}

void UCommandTestWidget::SendShowTwinInfoLocal()
{
	UWorld* World = ResolveWorld();
	if (!World) { SetStatus(TEXT("No world")); return; }

	UTwinInfoPanelSubsystem* Sub = World->GetSubsystem<UTwinInfoPanelSubsystem>();
	if (!Sub) { SetStatus(TEXT("TwinInfoPanel subsystem unavailable")); return; }

	const FString TwinId = SelectedTwinId;
	if (TwinId.IsEmpty()) { SetStatus(TEXT("No twin picked")); return; }

	const TArray<FString> PropNames = ParseCommaSeparated(ReadBox(ShowInfoPropertyNamesBox));
	const TArray<FString> TeleNames = ParseCommaSeparated(ReadBox(ShowInfoTelemetryNamesBox));
	if (PropNames.Num() == 0 && TeleNames.Num() == 0)
	{
		SetStatus(TEXT("No property or telemetry names specified"));
		return;
	}

	Sub->ShowTwinInfo(TwinId, PropNames, TeleNames);
	SetStatus(FString::Printf(TEXT("ShowTwinInfo (local): %s (%d prop, %d tele)"),
		*TwinId, PropNames.Num(), TeleNames.Num()));
}

void UCommandTestWidget::SendHideTwinInfo()
{
	UWorld* World = ResolveWorld();
	if (!World) { SetStatus(TEXT("No world")); return; }

	if (UTwinInfoPanelSubsystem* Sub = World->GetSubsystem<UTwinInfoPanelSubsystem>())
	{
		Sub->HideTwinInfo();
		SetStatus(TEXT("Hid Twin Info panel"));
	}
}

// =============================================================================
// Relationships (local): mirrors PlayerCommandDispatcher Show/HideRelationships
// =============================================================================

void UCommandTestWidget::SendShowRelationshipsLocal()
{
	UTurboTwinSubsystem* TTSub = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!TTSub) { SetStatus(TEXT("TurboTwin subsystem unavailable")); return; }

	const TArray<FString> Ids = SelectedTwinIds;
	if (Ids.Num() == 0)
	{
		TTSub->ShowRelationshipHighlight(); // every twin
		SetStatus(TEXT("Show Relationships (local): all twins"));
		return;
	}

	int32 Shown = 0;
	for (const FString& Id : Ids)
	{
		ATwinActor* Actor = nullptr;
		if (TTSub->GetTwinActorInSceneById(Id, Actor) && Actor)
		{
			Actor->VisualizeRelationships(/*bSingleTwin*/ true);
			++Shown;
		}
	}
	SetStatus(FString::Printf(TEXT("Show Relationships (local): %d/%d twins"), Shown, Ids.Num()));
}

void UCommandTestWidget::SendHideRelationshipsLocal()
{
	UTurboTwinSubsystem* TTSub = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!TTSub) { SetStatus(TEXT("TurboTwin subsystem unavailable")); return; }

	const TArray<FString> Ids = SelectedTwinIds;
	if (Ids.Num() == 0)
	{
		TArray<ATwinActor*> AllTwins;
		TTSub->GetAllTwinActorsInScene(AllTwins);
		for (ATwinActor* Actor : AllTwins)
		{
			if (Actor) { Actor->RemoveRelationshipVisuals(); }
		}
		SetStatus(FString::Printf(TEXT("Hide Relationships (local): all twins (%d)"), AllTwins.Num()));
		return;
	}

	for (const FString& Id : Ids)
	{
		ATwinActor* Actor = nullptr;
		if (TTSub->GetTwinActorInSceneById(Id, Actor) && Actor)
		{
			Actor->RemoveRelationshipVisuals();
		}
	}
	SetStatus(FString::Printf(TEXT("Hide Relationships (local): %d twins"), Ids.Num()));
}

#undef LOCTEXT_NAMESPACE
