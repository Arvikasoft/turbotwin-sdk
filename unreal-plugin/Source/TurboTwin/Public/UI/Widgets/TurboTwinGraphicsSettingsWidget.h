// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "Containers/Ticker.h"
#include "GameFramework/GameUserSettings.h"  // EWindowMode, Scalability::FQualityLevels
#include "UI/Styles/TurboTwinTheme.h"
#include "TurboTwinGraphicsSettingsWidget.generated.h"

class SVerticalBox;
template <typename OptionType> class SComboBox;

/**
 * @brief The Settings page of the system menu: display and quality rows over the engine's
 * UGameUserSettings (UTurboTwinGameUserSettings when the host configured it).
 *
 * Display: window mode, resolution, vsync, frame rate limit. Quality: the overall preset
 * (Custom when the groups differ), the resolution scale, a collapsed Advanced section with
 * one level per engine quality group, then any rows a host project added with AddRow.
 * Interface (UTurboTwinGameUserSettings hosts only): HUD size and HUD opacity. Every edit lands on a draft copy; nothing reaches the engine until
 * Apply. A changed resolution or window mode asks to be kept within 15 seconds and
 * reverts otherwise; only the Keep button confirms. Every row and every dropdown entry
 * carries a hover description.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinGraphicsSettingsWidget : public UWidget
{
	GENERATED_BODY()

public:
	//~ Begin UWidget interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	//~ End UWidget interface

	/** Append a host row under Quality. The control applies itself; the footer does not
	 *  touch it. ToolTip shows on hover over the label and the control. Call after
	 *  construction, before the page first shows. */
	void AddRow(FText Label, TSharedRef<SWidget> Control, FText ToolTip = FText::GetEmpty());

	/** Copy the saved settings into the draft, dropping unapplied edits. Called on every menu open. */
	void RefreshDraft();

	/** Colors of the rows, the footer and the confirm (PrimaryMain is Apply's accent). Read when the page is built. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
	FTurboTwinTheme Theme;

private:
	void Apply();
	void Revert();
	void ResetToDetected();

	/** Keep (true) or roll back (false) the video mode Apply changed, and close the confirm. */
	void EndConfirm(bool bKeep);
	bool TickConfirm(float DeltaTime);

	/** Resolution choices for the draft window mode; moves the draft resolution onto the list when it is not on it. */
	void RebuildResolutionOptions();

	/** A label and control pair over a divider; ToolTip covers both on hover. */
	TSharedRef<SWidget> MakeRow(const FText& Label, const TSharedRef<SWidget>& Control, const FText& ToolTip = FText::GetEmpty());
	/** GetItemToolTip(index) is the hover text of each dropdown entry; null for none. */
	TSharedRef<SWidget> MakeCombo(const TArray<TSharedPtr<FText>>& Options, TFunction<FText()> GetLabel,
		TFunction<void(int32)> OnPicked, TFunction<FText(int32)> GetItemToolTip = nullptr,
		TSharedPtr<SComboBox<TSharedPtr<FText>>>* OutCombo = nullptr);

	struct FHostRow
	{
		FText Label;
		TSharedRef<SWidget> Control;
		FText ToolTip;
	};

	// The draft: what the rows show, written to the settings object on Apply.
	EWindowMode::Type DraftWindowMode = EWindowMode::Windowed;
	FIntPoint DraftResolution = FIntPoint::ZeroValue;
	bool bDraftVSync = false;
	float DraftFrameRateLimit = 0.f;
	Scalability::FQualityLevels DraftQuality;
	/** Percent, the Interface rows; only shown when the host runs UTurboTwinGameUserSettings. */
	float DraftHudScale = 100.f;
	float DraftHudOpacity = 100.f;

	TArray<TSharedPtr<FText>> WindowModeOptions;
	TArray<TSharedPtr<FText>> ResolutionOptions;
	TArray<FIntPoint> ResolutionValues;
	/** Native size of the monitor the game window is on, shown as recommended in Fullscreen; zero otherwise. */
	FIntPoint NativeResolution = FIntPoint::ZeroValue;
	TArray<TSharedPtr<FText>> VSyncOptions;
	TArray<TSharedPtr<FText>> FrameRateOptions;
	TArray<TSharedPtr<FText>> PresetOptions;
	/** Low to Cinematic, the per group levels of the Advanced section. */
	TArray<TSharedPtr<FText>> GroupLevelOptions;

	TArray<FHostRow> HostRows;
	TSharedPtr<SVerticalBox> QualityRows;
	TSharedPtr<SComboBox<TSharedPtr<FText>>> ResolutionCombo;

	/** FPlatformTime::Seconds() at which an unconfirmed video mode reverts; 0 with no confirm up. */
	double ConfirmDeadline = 0.0;
	FTSTicker::FDelegateHandle ConfirmTicker;

	FSlateBrush DividerBrush;
	FSlateBrush ScrimBrush;
	FSlateBrush DialogBrush;
	FComboBoxStyle ComboStyle;
	FSliderStyle SliderStyle;
	FExpandableAreaStyle ExpanderStyle;
	FButtonStyle SecondaryButtonStyle;
	FButtonStyle AccentButtonStyle;
};
