// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Styling/SlateTypes.h"
#include "TurboTwinSubsystem.h"

class SBox;
class SVerticalBox;
class UTurboTwinBootstrapMenuSubsystem;

/**
 * @brief Full-screen bootstrap menu: sign-in, globe project selector, project launch,
 * site level download, missing level.
 *
 * Dims the bootstrap world and shows one screen per bootstrap stage: on the project
 * selector path the sign-in card (SignIn: Login and Quit; WaitingForBrowser: Cancel),
 * the project selector over the globe (ProjectSelect: project name, description,
 * Enter, west/east arrows, All projects, the account corner; keys Left/Right/Enter) and
 * the notice card when sign-in failed (SignInFailed); then the
 * launch steps and "Project data" card while
 * connecting, loading the project and checking the level; the download panel while
 * the level downloads and opens, and again for the ground surfaces once it is up
 * (LoadingSurfaces); a warning card when no level is published
 * (NoLevel), a green card with Try again once one appears (LevelAppeared), and the
 * same card with the failure text on Error. The same pair covers a user without a
 * module role (NoRole, then RoleGranted once one is provisioned). Only the buttons take the mouse;
 * everything else is hit-test invisible so the world keeps its input (the globe pins too).
 * Owned and fed by UTurboTwinBootstrapMenuSubsystem. Holds no flow logic: its buttons call
 * UTurboTwinSubsystem (login, cancel, logout, quit) and the owning subsystem (selection, Confirm).
 */
class STurboTwinBootstrapMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STurboTwinBootstrapMenu) {}
		/** The world the menu is shown in; Try again and Quit act on it. */
		SLATE_ARGUMENT(TWeakObjectPtr<UWorld>, World)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/**
	 * Show a new status. Rebuilds the screen when the stage changed; the texts,
	 * counts and the progress bar read the stored status every frame.
	 *
	 * @param InStatus         UTurboTwinSubsystem::GetBootstrapStatus().
	 * @param InBytesPerSecond Download rate (the level, or the ground surfaces in LoadingSurfaces),
	 *                         or negative while unknown (rate and time left stay hidden).
	 */
	void SetStatus(const FTurboTwinBootstrapStatus& InStatus, double InBytesPerSecond = -1.0);

	/** Left/Right step the project selector, Enter confirms. Fed by the owning subsystem's
	 *  input preprocessor, so it works whatever has keyboard focus (a click on the globe
	 *  hands focus to the game viewport). @return true when the key was used. */
	bool HandleSelectorKey(const FKeyEvent& InKeyEvent);

private:
	/** Rebuild ScreenHost's content for Status.Stage. */
	void Rebuild();

	/** Sign-in card: Login and Quit (SignIn), or the browser wait with Cancel (WaitingForBrowser). */
	TSharedRef<SWidget> BuildSignInScreen();

	/** The globe project selector (ProjectSelect): name, description, Enter, the west/east
	 *  arrows with a position counter (hover names the target), "All projects" with its
	 *  filterable list, the account corner (user, org, Log out, Quit), the "finding sites"
	 *  hint while locations load, and the empty state. */
	TSharedRef<SWidget> BuildProjectSelectScreen();

	/** Fill ProjectListBox from the selector's projects matching ProjectFilter, grouped on/off the map. */
	void RebuildProjectList();

	/** Top-right corner: avatar initial, user and org, Log out and Quit. */
	TSharedRef<SWidget> BuildAccountCorner();

	/** A button in the menu style: @p Style is PrimaryButtonStyle or SecondaryButtonStyle. */
	TSharedRef<SWidget> BuildButton(const FButtonStyle* Style, const FText& Label, const FOnClicked& OnClicked);

	/** The world's bootstrap menu subsystem (the selector), or null. */
	UTurboTwinBootstrapMenuSubsystem* GetSelector() const;

	/** Screen 1: steps and the "Project data" card (Connecting, LoadingProject, LevelCheck). */
	TSharedRef<SWidget> BuildLaunchScreen();

	/** Screen 2: the download panel and the stage rows, for the level (Downloading, Opening)
	 *  or the ground surfaces (LoadingSurfaces; no Level row without a startup map). */
	TSharedRef<SWidget> BuildDownloadScreen();

	/** Screens 3 and 3b and Error: one warning or success card with its buttons. */
	TSharedRef<SWidget> BuildNoticeScreen();

	/** Eyebrow line plus a large title: @p Title when set, else the project name. */
	TSharedRef<SWidget> BuildHeader(const FText& Eyebrow, const TAttribute<FText>& Title = TAttribute<FText>());

	/** A dark panel around @p Content; @p Brush picks the border colour. */
	TSharedRef<SWidget> BuildPanel(const FSlateBrush* Brush, bool bTopLine, const TSharedRef<SWidget>& Content);

	/** Try again: RetryStartupMap, RetryProjectRole or BeginLogin on the next tick (the stage change rebuilds this screen). */
	FReply HandleRetryClicked();

	/** Quit: UTurboTwinSubsystem::QuitApplication. */
	FReply HandleQuitClicked();

	/** Confirm (button or Enter): the selector's ConfirmSelectedProject on the next tick. */
	FReply HandleConfirmClicked();

	/** Run @p Action on the engine subsystem on the next tick: it changes the stage, and a
	 *  stage change rebuilds this screen, the clicked button included. */
	FReply DeferToSubsystem(TFunction<void(UTurboTwinSubsystem&)> Action);

	TWeakObjectPtr<UWorld> World;

	/** Latest status from the subsystem. */
	FTurboTwinBootstrapStatus Status;

	/** Latest download rate in bytes per second (level or ground surfaces); negative while unknown. */
	double BytesPerSecond = -1.0;

	/** Stage ScreenHost was built for; unset before the first SetStatus. */
	TOptional<ETurboTwinBootstrapStage> BuiltStage;

	/** Holds the current screen. */
	TSharedPtr<SBox> ScreenHost;

	/** "Version x" from the project settings, empty when the project sets none. */
	FText AppVersion;

	/** Rounded panel brushes: default, warning (red border), success (green border). */
	FSlateBrush PanelBrush;
	FSlateBrush WarnPanelBrush;
	FSlateBrush OkPanelBrush;

	/** The account corner's round initial badge. */
	FSlateBrush AvatarBrush;

	/** Orange primary and dark secondary buttons, like the project selector dialog's. */
	FButtonStyle PrimaryButtonStyle;
	FButtonStyle SecondaryButtonStyle;

	/** Text-only button (All projects, list rows, Log out, Quit): no fill until hovered. */
	FButtonStyle GhostButtonStyle;

	/** The selector's "All projects" panel: open flag, filter text and the rows' container. */
	bool bProjectListOpen = false;
	FString ProjectFilter;
	TSharedPtr<SVerticalBox> ProjectListBox;
};
