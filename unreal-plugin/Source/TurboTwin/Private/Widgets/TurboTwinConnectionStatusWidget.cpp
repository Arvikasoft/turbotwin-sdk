// Copyright 2026 Arvikasoft.

#include "Widgets/TurboTwinConnectionStatusWidget.h"
#include "UI/Styles/TurboTwinThemeLibrary.h"
#include "TurboTwinSubsystem.h"
#include "Styles/CustomSlateStyles.h"
#include "GenericUtilityFunctions.h"

#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SToolTip.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "TurboTwinConnectionStatusWidget"

namespace ConnectionStatusStyles
{
	FLinearColor BgElevated() { return UTurboTwinThemeLibrary::Get().BgElevated; }
	FLinearColor BorderDefault() { return UTurboTwinThemeLibrary::Get().BorderDefault; }
	FLinearColor BorderSubtle() { return UTurboTwinThemeLibrary::Get().BorderSubtle; }
	FLinearColor TextPrimary() { return UTurboTwinThemeLibrary::Get().TextPrimary; }
	FLinearColor TextMuted() { return UTurboTwinThemeLibrary::Get().TextMuted; }
	FLinearColor PrimaryMain() { return UTurboTwinThemeLibrary::Get().PrimaryMain; }
	FLinearColor StatusSuccess() { return UTurboTwinThemeLibrary::Get().StatusSuccess; }
	FLinearColor StatusWarning() { return UTurboTwinThemeLibrary::Get().StatusWarning; }
	FLinearColor StatusError() { return UTurboTwinThemeLibrary::Get().StatusError; }

	FSlateFontInfo ValueFont() { return FCoreStyle::GetDefaultFontStyle("Regular", 9); }

	const FButtonStyle& GetDangerButtonStyle()
	{
		static FButtonStyle Style = []()
		{
			const FLinearColor DangerDark(0.06f, 0.f, 0.f, 1.0f);
			const FLinearColor DangerHover(0.2f, 0.f, 0.f, 1.0f);
			const FLinearColor DangerPressed(0.04f, 0.f, 0.f, 1.0f);
			const FLinearColor DangerBorderHover(0.6f, 0.04f, 0.04f, 1.0f);

			static FSlateRoundedBoxBrush NormalBrush(DangerDark, 6.0f, FLinearColor::Black, 1.f);
			static FSlateRoundedBoxBrush HoveredBrush(DangerHover, 6.0f, DangerBorderHover, 1.f);
			static FSlateRoundedBoxBrush PressedBrush(DangerPressed, 6.0f, FLinearColor::Black, 1.f);

			FButtonStyle S;
			S.SetNormal(NormalBrush);
			S.SetHovered(HoveredBrush);
			S.SetPressed(PressedBrush);
			S.SetNormalForeground(FLinearColor::White);
			S.SetHoveredForeground(FLinearColor::White);
			S.SetPressedForeground(FLinearColor::White);
			S.SetNormalPadding(FMargin(4.f, 2.f));
			S.SetPressedPadding(FMargin(4.f, 2.f));
			return S;
		}();
		return Style;
	}
}

// =====================================================
// SUBSYSTEM READS
// =====================================================

UTurboTwinSubsystem* UTurboTwinConnectionStatusWidget::GetSubsystem()
{
	return GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
}

bool UTurboTwinConnectionStatusWidget::HasLiveSession() const
{
	const UTurboTwinSubsystem* TwinSubsystem = GetSubsystem();
	if (!TwinSubsystem || TwinSubsystem->GetCurrentConnectionName().IsEmpty())
	{
		return false;
	}
	// A session that lost every module is still the user's session: keep the strip up so
	// the lost-connection banner is visible instead of the strip silently vanishing.
	return !TwinSubsystem->GetModuleHealth().IsFullyDisconnected() || TwinSubsystem->IsConnectionLost();
}

FText UTurboTwinConnectionStatusWidget::GetConnectionLostLabel() const
{
	const UTurboTwinSubsystem* TwinSubsystem = GetSubsystem();
	if (!TwinSubsystem || !TwinSubsystem->IsConnectionLost())
	{
		return FText::GetEmpty();
	}
	return TwinSubsystem->HasReconnectGivenUp()
		? LOCTEXT("ConnectionGaveUp", "Disconnected")
		: LOCTEXT("ConnectionLost", "Connection lost, reconnecting...");
}

FText UTurboTwinConnectionStatusWidget::GetSessionLabel() const
{
	const UTurboTwinSubsystem* TwinSubsystem = GetSubsystem();
	if (!TwinSubsystem)
	{
		return FText::GetEmpty();
	}

	// The project selector connects by module name, so the org list can give us the
	// friendlier display name. The auto-connect path has no list — fall back to the
	// database name it connected with.
	const FString ConnectionName = TwinSubsystem->GetCurrentConnectionName();
	for (const FTurboTwinProjectInfo& Project : TwinSubsystem->GetAvailableProjects())
	{
		if (Project.ModuleName == ConnectionName)
		{
			return FText::FromString(Project.DisplayName);
		}
	}
	return FText::FromString(ConnectionName);
}

FText UTurboTwinConnectionStatusWidget::GetRoleLabel() const
{
	const UTurboTwinSubsystem* TwinSubsystem = GetSubsystem();
	if (!TwinSubsystem)
	{
		return FText::GetEmpty();
	}

	switch (TwinSubsystem->UserRoleType)
	{
	case ETTcModuleRoleType::Reader: return LOCTEXT("RoleReader", "Reader");
	case ETTcModuleRoleType::Writer: return LOCTEXT("RoleWriter", "Writer");
	default:
		return FText::FromString(FString::Printf(TEXT("Role %d"), static_cast<int32>(TwinSubsystem->UserRoleType)));
	}
}

// =====================================================
// WIDGET BUILDING
// =====================================================

TSharedRef<SWidget> UTurboTwinConnectionStatusWidget::BuildModuleStatusLine(const FString& ModuleName, TFunction<bool()> IsConnected) const
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(0.f, 0.f, 6.f, 0.f)
		[
			SNew(SBox)
				.WidthOverride(6.f)
				.HeightOverride(6.f)
				[
					SNew(SBorder)
						.BorderImage(&CustomSlateStyles::Circle8Brush())
						.BorderBackgroundColor_Lambda([IsConnected]() -> FSlateColor
							{
								return IsConnected() ? ConnectionStatusStyles::StatusSuccess() : ConnectionStatusStyles::StatusError();
							})
				]
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(STextBlock)
				.Text(FText::FromString(ModuleName))
				.Font(ConnectionStatusStyles::ValueFont())
				.ColorAndOpacity_Lambda([IsConnected]() -> FSlateColor
					{
						return IsConnected() ? ConnectionStatusStyles::TextPrimary() : ConnectionStatusStyles::TextMuted();
					})
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(8.f, 0.f, 0.f, 0.f)
		[
			SNew(STextBlock)
				.Text_Lambda([IsConnected]() -> FText
					{
						return IsConnected()
							? LOCTEXT("ModuleConnected", "Connected")
							: LOCTEXT("ModuleDisconnected", "Disconnected");
					})
				.Font(ConnectionStatusStyles::ValueFont())
				.ColorAndOpacity_Lambda([IsConnected]() -> FSlateColor
					{
						return IsConnected() ? ConnectionStatusStyles::StatusSuccess() : ConnectionStatusStyles::StatusError();
					})
		];
}

TSharedRef<SWidget> UTurboTwinConnectionStatusWidget::RebuildWidget()
{
	RootWidget.Reset();

	RootWidget = SNew(SBorder)
		.Visibility_Lambda([this]() -> EVisibility
			{
				return HasLiveSession() ? EVisibility::Visible : EVisibility::Collapsed;
			})
		.BorderImage(&CustomSlateStyles::Rounded8Brush())
		.BorderBackgroundColor(ConnectionStatusStyles::BorderDefault())
		.Padding(FMargin(1.f))
		[
			SNew(SBorder)
				.BorderImage(&CustomSlateStyles::Rounded8Brush())
				.BorderBackgroundColor(ConnectionStatusStyles::BgElevated())
				.Padding(FMargin(5.f, 4.f))
				[
					SNew(SHorizontalBox)
						// Status dot (green / amber / red by module health), per-module breakdown on hover
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						.Padding(5.f, 0.0f, 8.0f, 0.0f)
						[
							SNew(SBox)
								.HAlign(HAlign_Center)
								.VAlign(VAlign_Center)
								.ToolTip(
									SNew(SToolTip)
									[
										SNew(SBorder)
											.BorderImage(&CustomSlateStyles::Rounded8Brush())
											.BorderBackgroundColor(ConnectionStatusStyles::BgElevated())
											.Padding(FMargin(10.f, 8.f))
											[
												SNew(SVerticalBox)
													+ SVerticalBox::Slot().AutoHeight()
													[
														BuildModuleStatusLine(TEXT("Core"), []()
															{
																const UTurboTwinSubsystem* S = GetSubsystem();
																return S && S->GetModuleHealth().bCoreConnected;
															})
													]
													+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)
													[
														BuildModuleStatusLine(TEXT("Telemetry"), []()
															{
																const UTurboTwinSubsystem* S = GetSubsystem();
																return S && S->GetModuleHealth().bTelemetryConnected;
															})
													]
													+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)
													[
														BuildModuleStatusLine(TEXT("Multiplayer"), []()
															{
																const UTurboTwinSubsystem* S = GetSubsystem();
																return S && S->GetModuleHealth().bMultiplayerConnected;
															})
													]
											]
									]
								)
								[
									SNew(SBox)
										.WidthOverride(8.f)
										.HeightOverride(8.f)
										.VAlign(VAlign_Fill)
										.HAlign(HAlign_Fill)
										[
											SNew(SBorder)
												.BorderImage(&CustomSlateStyles::Circle8Brush())
												.BorderBackgroundColor_Lambda([]() -> FSlateColor
													{
														const UTurboTwinSubsystem* S = GetSubsystem();
														if (!S)
														{
															return ConnectionStatusStyles::StatusError();
														}
														const FSTDBModuleHealthState Health = S->GetModuleHealth();
														if (Health.IsFullyConnected())
														{
															return ConnectionStatusStyles::StatusSuccess();
														}
														if (Health.IsFullyDisconnected())
														{
															return ConnectionStatusStyles::StatusError();
														}
														return ConnectionStatusStyles::StatusWarning();
													})
										]
								]
						]
						// Session name, or the lost-connection banner while a module is down
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						[
							SNew(STextBlock)
								.Text_Lambda([this]() -> FText
									{
										const FText Lost = GetConnectionLostLabel();
										return Lost.IsEmpty() ? GetSessionLabel() : Lost;
									})
								.Font_Lambda([this]() -> FSlateFontInfo
									{
										return GetConnectionLostLabel().IsEmpty()
											? ConnectionStatusStyles::ValueFont()
											: FCoreStyle::GetDefaultFontStyle("Bold", 10);
									})
								.ColorAndOpacity_Lambda([]() -> FSlateColor
									{
										const UTurboTwinSubsystem* S = GetSubsystem();
										if (!S || !S->IsConnectionLost())
										{
											return ConnectionStatusStyles::TextPrimary();
										}
										return S->HasReconnectGivenUp() ? ConnectionStatusStyles::StatusError() : ConnectionStatusStyles::StatusWarning();
									})
						]
						// Separator
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						.Padding(8.0f, 0.0f)
						[
							SNew(STextBlock)
								.Text(LOCTEXT("Separator", "|"))
								.Font(ConnectionStatusStyles::ValueFont())
								.ColorAndOpacity(ConnectionStatusStyles::BorderSubtle())
						]
						// Role
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						[
							SNew(STextBlock)
								.Text_Lambda([this]() -> FText { return GetRoleLabel(); })
								.Font(ConnectionStatusStyles::ValueFont())
								.ColorAndOpacity(ConnectionStatusStyles::PrimaryMain())
						]
						// Spacer
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(10.0f, 0.0f, 0.0f, 0.0f)
						[
							SNew(SSpacer)
						]
						// Reconnect button, only once auto-reconnect gave up
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						.Padding(0.0f, 0.0f, 6.0f, 0.0f)
						[
							SNew(SButton)
								.Visibility_Lambda([]() -> EVisibility
									{
										const UTurboTwinSubsystem* S = GetSubsystem();
										return S && S->IsConnectionLost() && S->HasReconnectGivenUp() ? EVisibility::Visible : EVisibility::Collapsed;
									})
								.OnClicked_UObject(this, &UTurboTwinConnectionStatusWidget::OnReconnectClicked)
								.ButtonStyle(&CustomSlateStyles::_ButtonStyle())
								[
									SNew(SBox)
										.Padding(FMargin(10.0f, 2.0f))
										[
											SNew(STextBlock)
												.Text(LOCTEXT("ReconnectButton", "Reconnect"))
												.Font(ConnectionStatusStyles::ValueFont())
										]
								]
						]
						// Disconnect button
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						[
							SNew(SButton)
								.OnClicked_UObject(this, &UTurboTwinConnectionStatusWidget::OnDisconnectClicked)
								.ButtonStyle(&ConnectionStatusStyles::GetDangerButtonStyle())
								[
									SNew(SBox)
										.Padding(FMargin(10.0f, 2.0f))
										[
											SNew(STextBlock)
												.Text(LOCTEXT("DisconnectButton", "Disconnect"))
												.Font(ConnectionStatusStyles::ValueFont())
												.ColorAndOpacity(ConnectionStatusStyles::TextPrimary())
										]
								]
						]
				]
		];

	return RootWidget.ToSharedRef();
}

void UTurboTwinConnectionStatusWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	RootWidget.Reset();
}

FReply UTurboTwinConnectionStatusWidget::OnDisconnectClicked()
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinConnectionStatusWidget: Disconnect clicked"));

	if (UTurboTwinSubsystem* TwinSubsystem = GetSubsystem())
	{
		if (UWorld* CurrentWorld = UGenericUtilityFunctions::GetEditorOrGameWorld(this))
		{
			TwinSubsystem->ClearTwins(CurrentWorld);
		}
		// Ends the session for both login flows; the selector also drops back to its
		// project list off the resulting flow-state change.
		TwinSubsystem->DisconnectFromProject();
	}

	return FReply::Handled();
}

FReply UTurboTwinConnectionStatusWidget::OnReconnectClicked()
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinConnectionStatusWidget: Reconnect clicked"));

	if (UTurboTwinSubsystem* TwinSubsystem = GetSubsystem())
	{
		TwinSubsystem->ReconnectNow();
	}

	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
