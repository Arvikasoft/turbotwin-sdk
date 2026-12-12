// Copyright 2026 Arvikasoft.

#include "Widgets/TurboTwinDirectLoginWidget.h"
#include "TurboTwinSubsystem.h"
#include "ProjectSettings/TurboTwinProjectSettings.h"
#include "TurboTwinConfigOverrides.h"
#include "Styles/CustomSlateStyles.h"
#include "GenericUtilityFunctions.h"

#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Images/SThrobber.h"
#include "Widgets/SToolTip.h"
#include "Styling/CoreStyle.h"
#include "Kismet/KismetSystemLibrary.h"
#include "GenericPlatform/GenericPlatformMisc.h"
#include "TimerManager.h"

#if WITH_EDITOR
#include "Editor/UnrealEdEngine.h"
#include "UnrealEdGlobals.h"
#endif

#define LOCTEXT_NAMESPACE "TurboTwinDirectLoginWidget"

// =====================================================
// INLINE STYLES - Industrial dark theme
// =====================================================

namespace DirectLoginStyles
{
	// Background colors
	const FLinearColor BgDefault = FLinearColor(FColor(0x0d, 0x0d, 0x0d));
	const FLinearColor BgPaper = FLinearColor(FColor(0x16, 0x16, 0x16));
	const FLinearColor BgElevated = FLinearColor(FColor(0x1a, 0x1a, 0x1a));
	const FLinearColor BgHover = FLinearColor(FColor(0x1f, 0x1f, 0x1f));

	// Border colors
	const FLinearColor BorderDefault = FLinearColor(FColor(0x3f, 0x3f, 0x46));
	const FLinearColor BorderSubtle = FLinearColor(FColor(0x27, 0x27, 0x2a));

	// Text colors
	const FLinearColor TextPrimary = FLinearColor(FColor(0xfa, 0xfa, 0xfa));
	const FLinearColor TextMuted = FLinearColor(FColor(0x71, 0x71, 0x7a));

	// Primary colors
	const FLinearColor PrimaryMain = FLinearColor(FColor(0xe0, 0x70, 0x12));
	const FLinearColor PrimaryLight = FLinearColor(FColor(0xf0, 0x85, 0x26));
	const FLinearColor PrimaryDark = FLinearColor(FColor(0xc4, 0x5f, 0x0a));

	// Status colors
	const FLinearColor StatusSuccess = FLinearColor(FColor(0x22, 0xc5, 0x5e));
	const FLinearColor StatusError = FLinearColor(FColor(0xef, 0x44, 0x44));
	const FLinearColor StatusInfo = FLinearColor(FColor(0x3b, 0x82, 0xf6));

	// Button border radius
	constexpr float ButtonRadius = 6.0f;

	// Fonts
	FSlateFontInfo TitleFont() { return FCoreStyle::GetDefaultFontStyle("Bold", 14); }
	FSlateFontInfo LabelFont() { return FCoreStyle::GetDefaultFontStyle("Regular", 10); }
	FSlateFontInfo ValueFont() { return FCoreStyle::GetDefaultFontStyle("Regular", 9); }
	FSlateFontInfo ButtonFont() { return FCoreStyle::GetDefaultFontStyle("Bold", 10); }
	FSlateFontInfo StatusFont() { return FCoreStyle::GetDefaultFontStyle("Italic", 9); }

	// Button styles (lazy-initialized with static locals)
	const FButtonStyle& GetPrimaryButtonStyle()
	{
		static FButtonStyle Style = []()
		{
			static FSlateRoundedBoxBrush NormalBrush(PrimaryMain, ButtonRadius);
			static FSlateRoundedBoxBrush HoveredBrush(PrimaryLight, ButtonRadius);
			static FSlateRoundedBoxBrush PressedBrush(PrimaryDark, ButtonRadius);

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

	const FButtonStyle& GetSecondaryButtonStyle()
	{
		static FButtonStyle Style = []()
		{
			static FSlateRoundedBoxBrush NormalBrush(BgPaper, ButtonRadius, BorderDefault, 1.f);
			static FSlateRoundedBoxBrush HoveredBrush(BgHover, ButtonRadius, PrimaryMain, 1.f);
			static FSlateRoundedBoxBrush PressedBrush(BgDefault, ButtonRadius, BorderDefault, 1.f);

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

	const FButtonStyle& GetDangerButtonStyle()
	{
		static FButtonStyle Style = []()
		{
			FLinearColor DangerDark(0.06f, 0.f, 0.f, 1.0f);
			FLinearColor DangerHover(0.2f, 0.f, 0.f, 1.0f);
			FLinearColor DangerPressed(0.04f, 0.f, 0.f, 1.0f);
			FLinearColor DangerBorderHover(0.6f, 0.04f, 0.04f, 1.0f);

			static FSlateRoundedBoxBrush NormalBrush(DangerDark, ButtonRadius, FLinearColor::Black, 1.f);
			static FSlateRoundedBoxBrush HoveredBrush(DangerHover, ButtonRadius, DangerBorderHover, 1.f);
			static FSlateRoundedBoxBrush PressedBrush(DangerPressed, ButtonRadius, FLinearColor::Black, 1.f);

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
// CONSTRUCTION
// =====================================================

UTurboTwinDirectLoginWidget::UTurboTwinDirectLoginWidget()
{
	TitleText = LOCTEXT("DefaultTitle", "TurboTwin");
}

// =====================================================
// WIDGET BUILDING
// =====================================================

TSharedRef<SWidget> UTurboTwinDirectLoginWidget::RebuildWidget()
{
	// Reset all widget references
	RootWidget.Reset();
	CenterPanel.Reset();
	LoadingThrobber.Reset();
	StatusText.Reset();

	// Get subsystem reference
	TwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();

	RootWidget = SNew(SOverlay)
		// Center panel - visible when NOT connected
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SAssignNew(CenterPanel, SBox)
				.WidthOverride(400.0f)
				.Visibility_Lambda([this]() -> EVisibility
					{
						return (ConnectionState != ETurboTwinConnectionState::Connected && ConnectionState != ETurboTwinConnectionState::Degraded)
							? EVisibility::Visible : EVisibility::Collapsed;
					})
				[
					SNew(SBorder)
						.BorderImage(&CustomSlateStyles::Rounded8Brush())
						.BorderBackgroundColor(DirectLoginStyles::BorderDefault)
						.Padding(FMargin(1.f))
						[
							SNew(SBorder)
								.BorderImage(&CustomSlateStyles::Rounded8Brush())
								.BorderBackgroundColor(DirectLoginStyles::BgElevated)
								.Padding(FMargin(20.0f))
								[
									BuildCenterPanel()
								]
						]
				]
		];

	// Auto-connect on widget creation — deferred so subsystems are fully initialized.
	// Auto-connect shortly after Play starts. If no cached token is available,
	// the connection manager will trigger WorkOS login on demand.
	if (UWorld* World = GEngine->GetCurrentPlayWorld())
	{
		FTimerHandle AutoConnectTimer;
		World->GetTimerManager().SetTimer(AutoConnectTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (ConnectionState == ETurboTwinConnectionState::Disconnected)
			{
				UE_LOG(LogTemp, Log, TEXT("TurboTwinDirectLoginWidget: Auto-connecting on startup..."));
				AutoConnect();
			}
		}), 1.0f, false);
	}

	return RootWidget.ToSharedRef();
}

TSharedRef<SWidget> UTurboTwinDirectLoginWidget::BuildCenterPanel()
{
	return SNew(SVerticalBox)
		// Header: Title + status dot
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 15.0f)
		[
			SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SNew(STextBlock)
						.Text(TitleText)
						.Font(DirectLoginStyles::TitleFont())
						.ColorAndOpacity(DirectLoginStyles::TextPrimary)
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox)
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						[
							SNew(SBox)
								.WidthOverride(10.0f)
								.HeightOverride(10.0f)
								.VAlign(VAlign_Fill)
								.HAlign(HAlign_Fill)
								[
									SNew(SBorder)
										.BorderImage(&CustomSlateStyles::Circle10Brush())
										.BorderBackgroundColor_Lambda([this]() -> FSlateColor
											{
												switch (ConnectionState)
												{
												case ETurboTwinConnectionState::Connected:
													return DirectLoginStyles::StatusSuccess;
												case ETurboTwinConnectionState::Connecting:
													return DirectLoginStyles::StatusInfo;
												case ETurboTwinConnectionState::Error:
													return DirectLoginStyles::StatusError;
												default:
													return DirectLoginStyles::TextMuted;
												}
											})
									]
						]
				]
		]

		// Separator
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 10.0f)
		[
			SNew(SBox)
				.HeightOverride(1.0f)
				[
					SNew(SImage)
						.Image(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
						.ColorAndOpacity(DirectLoginStyles::BorderSubtle)
				]
		]

		// Throbber (visible when connecting)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.HAlign(HAlign_Center)
		.Padding(0.0f, 20.0f)
		[
			SNew(SBox)
				.Visibility_Lambda([this]() -> EVisibility
					{
						return ConnectionState == ETurboTwinConnectionState::Connecting ? EVisibility::Visible : EVisibility::Collapsed;
					})
				[
					SAssignNew(LoadingThrobber, SThrobber)
				]
		]

		// Connecting text (visible when connecting)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.HAlign(HAlign_Center)
		.Padding(0.0f, 10.0f, 0.0f, 5.0f)
		[
			SNew(SBox)
				.Visibility_Lambda([this]() -> EVisibility
					{
						return ConnectionState == ETurboTwinConnectionState::Connecting ? EVisibility::Visible : EVisibility::Collapsed;
					})
				[
					SNew(STextBlock)
						.Text_Lambda([this]() -> FText
							{
								return FText::Format(LOCTEXT("ConnectingText", "Connecting to {0}..."), FText::FromString(ConnectedModuleName));
							})
						.Font(DirectLoginStyles::LabelFont())
						.ColorAndOpacity(DirectLoginStyles::TextPrimary)
				]
		]

		// Auth timeout info (visible when connecting)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.HAlign(HAlign_Center)
		.Padding(0.0f, 10.0f, 0.0f, 20.0f)
		[
			SNew(SBox)
				.Visibility_Lambda([this]() -> EVisibility
					{
						return ConnectionState == ETurboTwinConnectionState::Connecting ? EVisibility::Visible : EVisibility::Collapsed;
					})
				[
					SNew(STextBlock)
						.Text(LOCTEXT("AuthTimeoutInfo", "Connection will time out if no external authentication is provided."))
						.Font(DirectLoginStyles::ValueFont())
						.ColorAndOpacity(DirectLoginStyles::TextMuted)
						.AutoWrapText(true)
						.Justification(ETextJustify::Center)
				]
		]

		// Error message (visible when error)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.HAlign(HAlign_Center)
		.Padding(0.0f, 10.0f, 0.0f, 10.0f)
		[
			SNew(SBox)
				.Visibility_Lambda([this]() -> EVisibility
					{
						return (ConnectionState == ETurboTwinConnectionState::Error && !StatusMessage.IsEmpty())
							? EVisibility::Visible : EVisibility::Collapsed;
					})
				[
					SNew(STextBlock)
						.Text_Lambda([this]() -> FText { return FText::FromString(StatusMessage); })
						.Font(DirectLoginStyles::StatusFont())
						.ColorAndOpacity(DirectLoginStyles::StatusError)
						.AutoWrapText(true)
						.Justification(ETextJustify::Center)
				]
		]

		// Status text (visible when disconnected with a message)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 10.0f, 0.0f, 0.0f)
		[
			SAssignNew(StatusText, STextBlock)
				.Text_Lambda([this]() -> FText { return FText::FromString(StatusMessage); })
				.Font(DirectLoginStyles::StatusFont())
				.ColorAndOpacity_Lambda([this]() -> FSlateColor
					{
						return bStatusIsError ? DirectLoginStyles::StatusError : DirectLoginStyles::TextMuted;
					})
				.Visibility_Lambda([this]() -> EVisibility
					{
						return (ConnectionState != ETurboTwinConnectionState::Error && !StatusMessage.IsEmpty())
							? EVisibility::Visible : EVisibility::Collapsed;
					})
		]

		// Separator before buttons
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 15.0f, 0.0f, 15.0f)
		[
			SNew(SBox)
				.HeightOverride(1.0f)
				[
					SNew(SImage)
						.Image(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
						.ColorAndOpacity(DirectLoginStyles::BorderSubtle)
				]
		]

		// Bottom buttons
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SNew(SSpacer)
				]

				// Sign-in-as-different-user button (visible only on auth-class errors)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(5.0f, 0.0f, 5.0f, 0.0f)
				.VAlign(VAlign_Center)
				[
					SNew(SButton)
						.Visibility_Lambda([this]() -> EVisibility
							{
								return (ConnectionState == ETurboTwinConnectionState::Error
									&& LastErrorKind == ESTDBSessionErrorKind::AuthFailed)
									? EVisibility::Visible : EVisibility::Collapsed;
							})
						.OnClicked_UObject(this, &UTurboTwinDirectLoginWidget::OnReauthButtonClicked)
						.ButtonStyle(&DirectLoginStyles::GetSecondaryButtonStyle())
						[
							SNew(SBox)
								.Padding(FMargin(15.0f, 3.0f))
								[
									SNew(STextBlock)
										.Text(LOCTEXT("ReauthButton", "Re-authenticate"))
										.Font(DirectLoginStyles::ButtonFont())
										.ColorAndOpacity(DirectLoginStyles::TextPrimary)
								]
						]
				]

				// Retry button (visible when error)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(5.0f, 0.0f, 5.0f, 0.0f)
				.VAlign(VAlign_Center)
				[
					SNew(SButton)
						.Visibility_Lambda([this]() -> EVisibility
							{
								return ConnectionState == ETurboTwinConnectionState::Error ? EVisibility::Visible : EVisibility::Collapsed;
							})
						.OnClicked_UObject(this, &UTurboTwinDirectLoginWidget::OnRetryButtonClicked)
						.ButtonStyle(&DirectLoginStyles::GetPrimaryButtonStyle())
						[
							SNew(SBox)
								.Padding(FMargin(20.0f, 3.0f))
								[
									SNew(STextBlock)
										.Text(LOCTEXT("RetryButton", "Retry"))
										.Font(DirectLoginStyles::ButtonFont())
										.ColorAndOpacity(DirectLoginStyles::TextPrimary)
								]
						]
				]

				// Cancel button (visible while connecting / authenticating)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(5.0f, 0.0f, 5.0f, 0.0f)
				.VAlign(VAlign_Center)
				[
					SNew(SButton)
						.Visibility_Lambda([this]() -> EVisibility
							{
								return ConnectionState == ETurboTwinConnectionState::Connecting ? EVisibility::Visible : EVisibility::Collapsed;
							})
						.OnClicked_UObject(this, &UTurboTwinDirectLoginWidget::OnCancelButtonClicked)
						.ButtonStyle(&DirectLoginStyles::GetSecondaryButtonStyle())
						[
							SNew(SBox)
								.Padding(FMargin(15.0f, 3.0f))
								[
									SNew(STextBlock)
										.Text(LOCTEXT("CancelButton", "Cancel"))
										.Font(DirectLoginStyles::ButtonFont())
										.ColorAndOpacity(DirectLoginStyles::TextPrimary)
								]
						]
				]

				// Connect button (visible when disconnected)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(5.0f, 0.0f, 5.0f, 0.0f)
				.VAlign(VAlign_Center)
				[
					SNew(SButton)
						.Visibility_Lambda([this]() -> EVisibility
							{
								return ConnectionState == ETurboTwinConnectionState::Disconnected ? EVisibility::Visible : EVisibility::Collapsed;
							})
						.OnClicked_UObject(this, &UTurboTwinDirectLoginWidget::OnConnectButtonClicked)
						.ButtonStyle(&DirectLoginStyles::GetPrimaryButtonStyle())
						[
							SNew(SBox)
								.Padding(FMargin(20.0f, 3.0f))
								[
									SNew(STextBlock)
										.Text(LOCTEXT("ConnectButton", "Connect"))
										.Font(DirectLoginStyles::ButtonFont())
										.ColorAndOpacity(DirectLoginStyles::TextPrimary)
								]
						]
				]

				// Quit button (visible when not connected)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SButton)
						.Visibility_Lambda([this]() -> EVisibility
							{
								return ConnectionState != ETurboTwinConnectionState::Connected ? EVisibility::Visible : EVisibility::Collapsed;
							})
						.OnClicked_UObject(this, &UTurboTwinDirectLoginWidget::OnQuitButtonClicked)
						.ButtonStyle(&DirectLoginStyles::GetSecondaryButtonStyle())
						[
							SNew(SBox)
								.Padding(FMargin(15.0f, 3.0f))
								[
									SNew(STextBlock)
										.Text(LOCTEXT("QuitButton", "Quit"))
										.Font(DirectLoginStyles::ButtonFont())
										.ColorAndOpacity(DirectLoginStyles::TextPrimary)
								]
						]
				]
		];
}

// =====================================================
// LIFECYCLE
// =====================================================

void UTurboTwinDirectLoginWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	ClearConnectionTimeout();
	UnbindSubsystemDelegates();

	RootWidget.Reset();
	CenterPanel.Reset();
	LoadingThrobber.Reset();
	StatusText.Reset();

	UWidget::ReleaseSlateResources(bReleaseChildren);
}

// =====================================================
// CONNECTION
// =====================================================

void UTurboTwinDirectLoginWidget::AutoConnect()
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinDirectLoginWidget::AutoConnect - Starting auto-connection"));

	// Re-acquire subsystem reference
	TwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();

	if (!TwinSubsystem)
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinDirectLoginWidget::AutoConnect - TwinSubsystem not available!"));
		SetStatusMessage(TEXT("Error: TurboTwin subsystem not available"), true);
		SetConnectionState(ETurboTwinConnectionState::Error);
		return;
	}

	BindSubsystemDelegates();

	// Read connection settings from project settings
	const UTurboTwinProjectSettings* Settings = UTurboTwinProjectSettings::Get();
	ConnectedServerURL = Settings->DefaultServerURL;

	const FString MissingSettings = TurboTwinConfig::GetMissingConnectionSettingsMessage();
	if (!MissingSettings.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinDirectLoginWidget::AutoConnect - %s"), *MissingSettings);
		SetStatusMessage(MissingSettings, true);
		SetConnectionState(ETurboTwinConnectionState::Error);
		return;
	}

	if (Settings->DefaultProjectName.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinDirectLoginWidget::AutoConnect - DefaultProjectName is empty in Project Settings!"));
		SetStatusMessage(TEXT("Error: No default connection name configured"), true);
		SetConnectionState(ETurboTwinConnectionState::Error);
		return;
	}

	if (Settings->DefaultOrganizationName.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("TurboTwinDirectLoginWidget::AutoConnect - DefaultOrganizationName is empty in Project Settings!"));
		SetStatusMessage(TEXT("Error: No default organization name configured"), true);
		SetConnectionState(ETurboTwinConnectionState::Error);
		return;
	}

	// Construct connection name as {org}-{project} to match the database naming convention
	ConnectedModuleName = FString::Printf(TEXT("%s-%s"),
		*Settings->DefaultOrganizationName.ToLower(),
		*Settings->DefaultProjectName.ToLower());

	// End any existing session first
	TwinSubsystem->EndSession();

	SetConnectionState(ETurboTwinConnectionState::Connecting);
	SetStatusMessage(TEXT(""));

	UE_LOG(LogTemp, Log, TEXT("TurboTwinDirectLoginWidget::AutoConnect - Connecting to %s at %s"),
		*ConnectedModuleName, *ConnectedServerURL);

	if (!TwinSubsystem->StartSession(ConnectedModuleName, ConnectedServerURL))
	{
		SetConnectionState(ETurboTwinConnectionState::Error);
		SetStatusMessage(TEXT("Failed to start connection"), true);
	}
}

void UTurboTwinDirectLoginWidget::Disconnect()
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinDirectLoginWidget::Disconnect - Starting disconnect"));

	if (!TwinSubsystem)
	{
		TwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();
	}

	if (TwinSubsystem)
	{
		UWorld* CurrentWorld = UGenericUtilityFunctions::GetEditorOrGameWorld(this);
		if (CurrentWorld)
		{
			TwinSubsystem->ClearTwins(CurrentWorld);
		}

		TwinSubsystem->EndSession();
	}

	SetConnectionState(ETurboTwinConnectionState::Disconnected);
	SetStatusMessage(TEXT(""));
	UserRole.Empty();
	ConnectedModuleName.Empty();
	ConnectedServerURL.Empty();
}

// =====================================================
// SUBSYSTEM DELEGATES
// =====================================================

void UTurboTwinDirectLoginWidget::BindSubsystemDelegates()
{
	TwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();

	if (!TwinSubsystem)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinDirectLoginWidget::BindSubsystemDelegates - TwinSubsystem not available!"));
		return;
	}

	// Unbind first to avoid duplicate bindings
	TwinSubsystem->OnUserAuthenticated.RemoveAll(this);
	TwinSubsystem->OnSessionReady.RemoveAll(this);
	TwinSubsystem->OnSessionDisconnected.RemoveAll(this);
	TwinSubsystem->OnSessionError.RemoveAll(this);
	TwinSubsystem->OnSessionErrorDetailed.RemoveAll(this);

	TwinSubsystem->OnUserAuthenticated.AddDynamic(this, &UTurboTwinDirectLoginWidget::HandleUserAuthenticated);
	TwinSubsystem->OnSessionReady.AddDynamic(this, &UTurboTwinDirectLoginWidget::HandleSessionReady);
	TwinSubsystem->OnSessionDisconnected.AddDynamic(this, &UTurboTwinDirectLoginWidget::HandleSessionDisconnected);
	TwinSubsystem->OnSessionError.AddDynamic(this, &UTurboTwinDirectLoginWidget::HandleSessionError);
	TwinSubsystem->OnSessionErrorDetailed.AddDynamic(this, &UTurboTwinDirectLoginWidget::HandleSessionErrorDetailed);
	TwinSubsystem->OnModuleHealthChangedNative.AddUObject(this, &UTurboTwinDirectLoginWidget::HandleModuleHealthChanged);
	bDelegatesBound = true;

	UE_LOG(LogTemp, Log, TEXT("TurboTwinDirectLoginWidget::BindSubsystemDelegates - Delegates bound successfully"));
}

void UTurboTwinDirectLoginWidget::UnbindSubsystemDelegates()
{
	if (!bDelegatesBound || !TwinSubsystem)
	{
		return;
	}

	TwinSubsystem->OnUserAuthenticated.RemoveAll(this);
	TwinSubsystem->OnSessionReady.RemoveAll(this);
	TwinSubsystem->OnSessionDisconnected.RemoveAll(this);
	TwinSubsystem->OnSessionError.RemoveAll(this);
	TwinSubsystem->OnSessionErrorDetailed.RemoveAll(this);
	TwinSubsystem->OnModuleHealthChangedNative.RemoveAll(this);
	bDelegatesBound = false;
}

// =====================================================
// TIMEOUT
// =====================================================

void UTurboTwinDirectLoginWidget::StartConnectionTimeout()
{
	ClearConnectionTimeout();

	UWorld* World = GetWorld();
	if (!World && GEngine)
	{
		World = GEngine->GetCurrentPlayWorld();
	}

	if (World)
	{
		World->GetTimerManager().SetTimer(
			ConnectionTimeoutHandle,
			this,
			&UTurboTwinDirectLoginWidget::OnConnectionTimeout,
			ConnectionTimeoutSeconds,
			false
		);
		UE_LOG(LogTemp, Log, TEXT("TurboTwinDirectLoginWidget::StartConnectionTimeout - Started %.0f second timeout"), ConnectionTimeoutSeconds);
	}
}

void UTurboTwinDirectLoginWidget::ClearConnectionTimeout()
{
	if (!ConnectionTimeoutHandle.IsValid())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World && GEngine)
	{
		World = GEngine->GetCurrentPlayWorld();
	}

	if (World)
	{
		World->GetTimerManager().ClearTimer(ConnectionTimeoutHandle);
	}
	ConnectionTimeoutHandle.Invalidate();
}

void UTurboTwinDirectLoginWidget::OnConnectionTimeout()
{
	if (ConnectionState != ETurboTwinConnectionState::Connecting)
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("TurboTwinDirectLoginWidget::OnConnectionTimeout - Connection timed out after %.0f seconds"), ConnectionTimeoutSeconds);

	if (TwinSubsystem)
	{
		TwinSubsystem->EndSession();
	}

	SetConnectionState(ETurboTwinConnectionState::Error);
	SetStatusMessage(TEXT("Connection timed out. Please try again."), true);
}

// =====================================================
// EVENT HANDLERS
// =====================================================

void UTurboTwinDirectLoginWidget::HandleUserAuthenticated(ETTcModuleRoleType RoleType, bool bSuccess, bool bHasRole)
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinDirectLoginWidget::HandleUserAuthenticated - Success: %s, HasRole: %s, Role: %d"),
		bSuccess ? TEXT("true") : TEXT("false"), bHasRole ? TEXT("true") : TEXT("false"), static_cast<int32>(RoleType));

	if (bSuccess && bHasRole)
	{
		switch (RoleType)
		{
		case ETTcModuleRoleType::Reader:
			UserRole = TEXT("Reader");
			break;
		case ETTcModuleRoleType::Writer:
			UserRole = TEXT("Writer");
			break;
		default:
			UserRole = FString::Printf(TEXT("Role %d"), static_cast<int32>(RoleType));
			break;
		}

		SetStatusMessage(FString::Printf(TEXT("Authenticated as %s"), *UserRole));
	}
	else
	{
		SetConnectionState(ETurboTwinConnectionState::Error);
		SetStatusMessage(TEXT("Authentication failed or no role assigned"), true);
	}
}

void UTurboTwinDirectLoginWidget::HandleSessionReady(const FString& ConnectionName)
{
	// Mirror the session's health: a project with no Telemetry deployment is ready without it.
	ModuleHealth = TwinSubsystem ? TwinSubsystem->GetModuleHealth() : FSTDBModuleHealthState();

	SetConnectionState(ETurboTwinConnectionState::Connected);
	SetStatusMessage(TEXT(""));
}

void UTurboTwinDirectLoginWidget::HandleSessionDisconnected(const FString& ConnectionName)
{
	// Only go to full Disconnected if all modules are down or user explicitly disconnected
	SetConnectionState(ETurboTwinConnectionState::Disconnected);
	SetStatusMessage(TEXT("Session ended"));
	UserRole.Empty();
	ModuleHealth = FSTDBModuleHealthState();
}

void UTurboTwinDirectLoginWidget::HandleSessionError(const FString& ErrorMessage)
{
	UE_LOG(LogTemp, Warning, TEXT("TurboTwinDirectLoginWidget::HandleSessionError - %s"), *ErrorMessage);
	SetConnectionState(ETurboTwinConnectionState::Error);
	SetStatusMessage(ErrorMessage, true);
}

void UTurboTwinDirectLoginWidget::HandleSessionErrorDetailed(ESTDBSessionErrorKind ErrorKind, const FString& ErrorMessage)
{
	UE_LOG(LogTemp, Warning, TEXT("TurboTwinDirectLoginWidget::HandleSessionErrorDetailed - Kind=%d, Message=%s"),
		static_cast<int32>(ErrorKind), *ErrorMessage);

	// Record the classification so the re-auth button becomes visible when the
	// failure is auth-related. HandleSessionError (fired on the same broadcast pair)
	// already updates connection state + status text, so no duplication here.
	LastErrorKind = ErrorKind;
}

// =====================================================
// STATE
// =====================================================

void UTurboTwinDirectLoginWidget::SetConnectionState(ETurboTwinConnectionState NewState)
{
	ETurboTwinConnectionState OldState = ConnectionState;
	ConnectionState = NewState;

	if (NewState == ETurboTwinConnectionState::Connecting && OldState != ETurboTwinConnectionState::Connecting)
	{
		StartConnectionTimeout();
	}
	else if (OldState == ETurboTwinConnectionState::Connecting && NewState != ETurboTwinConnectionState::Connecting)
	{
		ClearConnectionTimeout();
	}

	// Clear the stored error classification whenever we leave the Error state so
	// the re-auth button disappears as soon as the user starts a new attempt.
	if (OldState == ETurboTwinConnectionState::Error && NewState != ETurboTwinConnectionState::Error)
	{
		LastErrorKind = ESTDBSessionErrorKind::None;
	}
}

void UTurboTwinDirectLoginWidget::SetStatusMessage(const FString& Message, bool bIsError)
{
	StatusMessage = Message;
	bStatusIsError = bIsError;
}

// =====================================================
// BUTTON HANDLERS
// =====================================================

FReply UTurboTwinDirectLoginWidget::OnRetryButtonClicked()
{
	AutoConnect();
	return FReply::Handled();
}

FReply UTurboTwinDirectLoginWidget::OnReauthButtonClicked()
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinDirectLoginWidget::OnReauthButtonClicked - Clearing cached auth and reconnecting"));

	if (!TwinSubsystem)
	{
		TwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();
	}

	if (TwinSubsystem)
	{
		// Drop the cached WorkOS token (in-memory + SaveGame slot). The following
		// AutoConnect() will then fall through to a fresh browser login because
		// STDBConnectionManager will find no valid token and kick off WorkOS auth.
		TwinSubsystem->ForgetAuthAndReconnect();
	}

	// Clear the error classification immediately so the button vanishes during
	// the reconnect attempt instead of lingering under the status text.
	LastErrorKind = ESTDBSessionErrorKind::None;

	AutoConnect();
	return FReply::Handled();
}

FReply UTurboTwinDirectLoginWidget::OnConnectButtonClicked()
{
	AutoConnect();
	return FReply::Handled();
}

FReply UTurboTwinDirectLoginWidget::OnCancelButtonClicked()
{
	UE_LOG(LogTemp, Log, TEXT("TurboTwinDirectLoginWidget::OnCancelButtonClicked - Cancelling in-progress authentication"));

	if (!TwinSubsystem)
	{
		TwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();
	}

	if (TwinSubsystem)
	{
		TwinSubsystem->EndSession();
		// EndSession only tears down the Spacetime session; cancel the in-flight WorkOS login
		// too so a subsequent Connect starts fresh instead of queuing behind the dead
		// attempt until it times out (STDBConnectionManager skips StartLogin while
		// IsLoginInProgress() is true).
		TwinSubsystem->CancelPendingAuth();
	}

	ClearConnectionTimeout();
	SetConnectionState(ETurboTwinConnectionState::Disconnected);
	SetStatusMessage(TEXT("Authentication cancelled"));

	return FReply::Handled();
}

FReply UTurboTwinDirectLoginWidget::OnQuitButtonClicked()
{
	if (TwinSubsystem && ConnectionState == ETurboTwinConnectionState::Connecting)
	{
		TwinSubsystem->EndSession();
	}

#if WITH_EDITOR
	if (GUnrealEd && GUnrealEd->IsPlayingSessionInEditor())
	{
		GUnrealEd->RequestEndPlayMap();
		return FReply::Handled();
	}
#endif

	UWorld* World = GetWorld();
	if (!World && GEngine)
	{
		World = GEngine->GetCurrentPlayWorld();
	}

	if (World)
	{
		UKismetSystemLibrary::QuitGame(World, nullptr, EQuitPreference::Quit, false);
	}
	else
	{
		FGenericPlatformMisc::RequestExit(true);
	}

	return FReply::Handled();
}

// =====================================================
// MODULE HEALTH
// =====================================================

void UTurboTwinDirectLoginWidget::HandleModuleHealthChanged(ESTDBModuleKind Module, bool bConnected)
{
	// Update local health state
	switch (Module)
	{
	case ESTDBModuleKind::Core:         ModuleHealth.bCoreConnected = bConnected; break;
	case ESTDBModuleKind::Telemetry:    ModuleHealth.bTelemetryConnected = bConnected; break;
	case ESTDBModuleKind::Multiplayer:  ModuleHealth.bMultiplayerConnected = bConnected; break;
	}

	if (ModuleHealth.IsFullyConnected())
	{
		SetConnectionState(ETurboTwinConnectionState::Connected);
	}
	else if (!ModuleHealth.IsFullyDisconnected())
	{
		SetConnectionState(ETurboTwinConnectionState::Degraded);
	}
	// If fully disconnected, HandleSessionDisconnected will handle it
}

#undef LOCTEXT_NAMESPACE
