// Copyright 2026 Arvikasoft.

#include "Widgets/TurboTwinPlayerListWidget.h"
#include "UI/Styles/TurboTwinThemeLibrary.h"
#include "STDBMultiplayerSubsystem.h"
#include "Styles/CustomSlateStyles.h"
#include "UI/Styles/TurboTwinTheme.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "TurboTwinPlayerListWidget"

namespace
{
	TSharedRef<SWidget> MakePlayerRow(const FString& ColorHex, const TAttribute<FText>& Name, const FTurboTwinTheme& Theme)
	{
		// An avatar colour that has not arrived yet parses to black: show the muted text colour instead.
		const FLinearColor Dot = ColorHex.IsEmpty() ? Theme.TextSecondary : FLinearColor(FColor::FromHex(ColorHex));

		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SBox)
					.WidthOverride(8.f)
					.HeightOverride(8.f)
					[
						SNew(SBorder)
							.BorderImage(&CustomSlateStyles::Circle8Brush())
							.BorderBackgroundColor(Dot)
					]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
					.Text(Name)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					.ColorAndOpacity(Theme.TextPrimary)
			];
	}
}

USTDBMultiplayerSubsystem* UTurboTwinPlayerListWidget::GetMultiplayer()
{
	UGameInstance* GameInstance = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<USTDBMultiplayerSubsystem>() : nullptr;
}

TSharedRef<SWidget> UTurboTwinPlayerListWidget::RebuildWidget()
{
	if (USTDBMultiplayerSubsystem* Mp = GetMultiplayer())
	{
		Mp->OnRemotePlayerListChanged.AddUniqueDynamic(this, &UTurboTwinPlayerListWidget::HandlePlayersChanged);
		Mp->OnMultiplayerDisconnected.AddUniqueDynamic(this, &UTurboTwinPlayerListWidget::HandlePlayersChanged);
		Mp->OnPresenceReady.AddUniqueDynamic(this, &UTurboTwinPlayerListWidget::HandlePresenceReady);
	}

	const FTurboTwinTheme& Theme = UTurboTwinThemeLibrary::Get();

	TSharedRef<SWidget> Root = SNew(SBorder)
		.Visibility_Lambda([]() -> EVisibility
			{
				const USTDBMultiplayerSubsystem* Mp = GetMultiplayer();
				return Mp && Mp->IsPresenceReady() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
			})
		.BorderImage(&CustomSlateStyles::Rounded8Brush())
		.BorderBackgroundColor(Theme.BorderDefault)
		.Padding(FMargin(1.f))
		[
			SNew(SBorder)
				.BorderImage(&CustomSlateStyles::Rounded8Brush())
				.BorderBackgroundColor(Theme.BgElevated)
				.Padding(FMargin(10.f, 6.f))
				[
					SAssignNew(Rows, SVerticalBox)
				]
		];

	RebuildRows();
	return Root;
}

void UTurboTwinPlayerListWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Rows.Reset();
}

void UTurboTwinPlayerListWidget::HandlePlayersChanged()
{
	RebuildRows();
}

void UTurboTwinPlayerListWidget::HandlePresenceReady(int64 /*PresenceId*/)
{
	RebuildRows();
}

void UTurboTwinPlayerListWidget::RebuildRows()
{
	if (!Rows.IsValid())
	{
		return;
	}
	Rows->ClearChildren();

	const USTDBMultiplayerSubsystem* Mp = GetMultiplayer();
	if (!Mp || !Mp->IsPresenceReady())
	{
		return;
	}

	TArray<FMultiplayerRemotePlayerInfo> Others = Mp->GetAllRemotePlayers().FilterByPredicate(
		[Mp](const FMultiplayerRemotePlayerInfo& Info)
		{
			return Info.bIsConnected && Mp->IsInCurrentRoom(Info.PresenceId);
		});
	Others.Sort([](const FMultiplayerRemotePlayerInfo& A, const FMultiplayerRemotePlayerInfo& B)
		{
			return A.DisplayName.Compare(B.DisplayName, ESearchCase::IgnoreCase) < 0;
		});

	const FTurboTwinTheme& Theme = UTurboTwinThemeLibrary::Get();

	Rows->AddSlot()
		.AutoHeight()
		.Padding(0.f, 0.f, 0.f, 4.f)
		[
			SNew(STextBlock)
				.Text(FText::Format(LOCTEXT("Header", "In session ({0})"), FText::AsNumber(Others.Num() + 1)))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
				.ColorAndOpacity(Theme.TextSecondary)
		];

	// The local name can arrive after presence is ready, so it is read live.
	Rows->AddSlot()
		.AutoHeight()
		.Padding(0.f, 2.f)
		[
			MakePlayerRow(
				Mp->GetAvatarColorForPresence(static_cast<uint64>(Mp->GetPresenceId())),
				TAttribute<FText>::CreateLambda([]() -> FText
					{
						const USTDBMultiplayerSubsystem* Live = GetMultiplayer();
						return FText::Format(LOCTEXT("You", "{0} (you)"), FText::FromString(Live ? Live->GetLocalDisplayName() : FString()));
					}),
				Theme)
		];

	for (const FMultiplayerRemotePlayerInfo& Info : Others)
	{
		Rows->AddSlot()
			.AutoHeight()
			.Padding(0.f, 2.f)
			[
				MakePlayerRow(Info.AvatarColor, FText::FromString(Info.DisplayName), Theme)
			];
	}
}

#undef LOCTEXT_NAMESPACE
