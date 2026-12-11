// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "UI/Styles/TurboTwinTheme.h"
#include "TurboTwinSystemMenuWidget.generated.h"

class SBox;

/** The content entries of the system menu. */
enum class ETurboTwinSystemMenuPage : uint8
{
	Settings,
	Controls
};

/**
 * @brief The system menu: a full viewport dimmed overlay with a panel holding an entry
 * column (Settings, Controls, Disconnect, Quit) and a content area for the selected page.
 *
 * Escape (Slate OnKeyDown, the menu runs in UI only input mode) and the close button
 * request a close; Escape first dismisses the Quit confirm when it is up. The subsystem
 * plugs both pages in (UTurboTwinGraphicsSettingsWidget, UTurboTwinControlsWidget). The widget
 * holds no flow logic: close, Disconnect and Quit go out through the delegates, which
 * UTurboTwinSystemMenuSubsystem binds.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinSystemMenuWidget : public UWidget
{
	GENERATED_BODY()

public:
	UTurboTwinSystemMenuWidget(const FObjectInitializer& ObjectInitializer);

	//~ Begin UWidget interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	//~ End UWidget interface

	/** Plug a content page in under an entry, replacing the previous one.
	 *  Shown at once when that entry is selected and the menu is open. */
	void SetPage(ETurboTwinSystemMenuPage Page, TSharedRef<SWidget> Content);

	/** Colors of the panel, the entries and the selection (PrimaryMain is the accent). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
	FTurboTwinTheme Theme;

	/** Escape or the close button. */
	FSimpleDelegate OnCloseRequested;

	/** The Disconnect entry (no confirm). */
	FSimpleDelegate OnDisconnectRequested;

	/** Quit, after its confirm. */
	FSimpleDelegate OnQuitRequested;

private:
	void UpdateStyles();
	void SelectPage(ETurboTwinSystemMenuPage Page);
	void HandleEscape();

	/** The page widget of an entry, empty until SetPage. */
	TSharedRef<SWidget> GetPage(ETurboTwinSystemMenuPage Page);

	TSharedPtr<SWidget> Pages[2]; // by ETurboTwinSystemMenuPage
	TSharedPtr<SBox> ContentBox;
	ETurboTwinSystemMenuPage SelectedPage = ETurboTwinSystemMenuPage::Settings;
	bool bQuitConfirmOpen = false;

	FSlateBrush ScrimBrush;
	FSlateBrush PanelBrush;
	FSlateBrush BandBrush;
	FSlateBrush DividerBrush;
	FSlateBrush SelectedEntryBrush;
	FSlateBrush DialogBrush;
	FButtonStyle EntryButtonStyle;
	FButtonStyle CloseButtonStyle;
	FButtonStyle SecondaryButtonStyle;
	FButtonStyle QuitButtonStyle;
};
