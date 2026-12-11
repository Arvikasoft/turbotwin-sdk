// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "UI/Styles/TurboTwinTheme.h"
#include "Widgets/SWidget.h"
#include "TurboTwinSavedViewsPanelWidget.generated.h"

class SEditableTextBox;
class STextBlock;
class SVerticalBox;
class UTurboTwinSavedViewsSubsystem;
struct FTTcSavedViewType;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSavedViewsDialogClosed);

/**
 * @brief The project's saved views: open (teleport), retake the screenshot, update to the
 * current view, edit the text, set as start view, delete, and save the current view as a
 * new one. Same chrome as the Layers panel.
 *
 * Rows are rebuilt from the core cache whenever their signature changes (a one-second
 * active timer, like the Layers panel's row-count check). Write actions show only for a
 * project Writer; the reducers check again. All work goes through
 * UTurboTwinSavedViewsSubsystem.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinSavedViewsPanelWidget : public UWidget
{
	GENERATED_BODY()

public:
	UTurboTwinSavedViewsPanelWidget(const FObjectInitializer& ObjectInitializer);

	//~ Begin UWidget interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void SynchronizeProperties() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	//~ End UWidget interface

	UFUNCTION(BlueprintCallable, Category = "UI")
	void SetTheme(const FTurboTwinTheme& InTheme);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
	FTurboTwinTheme Theme;
	/** True once SetTheme gave this widget its own theme; until then it takes UTurboTwinThemeLibrary's. */
	bool bHasOwnTheme = false;

	UPROPERTY(BlueprintAssignable, Category = "UI")
	FOnSavedViewsDialogClosed OnClosed;

private:
	void UpdateStyles();
	FReply HandleClose();
	void RebuildRows();
	TSharedRef<SWidget> MakeRow(const FTTcSavedViewType& View, bool bIsStart, bool bCanEdit, bool bBusy);
	TSharedRef<SWidget> MakeIconButton(const FSlateBrush* Icon, const FText& ToolTip, bool bEnabled, TFunction<void()> OnClick);
	TSharedRef<SWidget> MakeTextButton(const FText& Label, const FText& ToolTip, bool bEnabled, TFunction<void()> OnClick);

	/** The thumbnail brush for @p Path, requested through UTurboTwinThumbnailSubsystem on first use. Null until it loads. */
	const FSlateBrush* ResolveThumbnail(const FString& Path);

	/** Rebuilds the rows when the views, the start view or the status changed. */
	EActiveTimerReturnType PollChanges(double InCurrentTime, float InDeltaTime);
	uint32 ComputeSignature() const;

	UTurboTwinSavedViewsSubsystem* ResolveSubsystem() const;

	TSharedPtr<SVerticalBox> RowsColumn;
	TSharedPtr<SEditableTextBox> NameBox;
	TSharedPtr<SEditableTextBox> NotesBox;

	/** The view whose text the name and notes boxes edit, 0 when they make a new view. */
	uint64 EditingViewId = 0;

	/** The view whose delete button asks for a second click, 0 when none. */
	uint64 ConfirmDeleteViewId = 0;

	/** Thumbnail brushes by blob path; shared so the brush address stays put while the map grows. */
	TMap<FString, TSharedPtr<FSlateBrush>> ThumbnailBrushes;

	uint32 LastSignature = 0;

	FSlateBrush PanelBrush;
	FSlateBrush TitleBrush;
	FSlateBrush PlaceholderBrush;
	FButtonStyle CloseButtonStyle;
	FButtonStyle RowButtonStyle;
};
