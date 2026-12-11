// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "UI/Styles/TurboTwinTheme.h"
#include "TurboTwinHudTriggerButtonWidget.generated.h"

class SButton;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnHudTriggerClicked);

/**
 * Generic square icon-only trigger button for the HUD menu.
 * Used for Bug Report, Camera Controls, and Markers.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinHudTriggerButtonWidget : public UWidget
{
	GENERATED_BODY()

public:
	UTurboTwinHudTriggerButtonWidget(const FObjectInitializer& ObjectInitializer);

	//~ Begin UWidget interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void SynchronizeProperties() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	//~ End UWidget interface

	/** Configure the button icon (copied, normally a TurboTwinIcons brush) and tooltip. */
	void Configure(const FSlateBrush& InIconBrush, const FText& InTooltip);

	/** Set whether the associated panel is open (toggles active background color). */
	void SetIsActive(bool bInActive);

	/** True while the associated panel is open. */
	bool IsActive() const { return bIsActive; }

	/** Apply a new theme to the widget */
	UFUNCTION(BlueprintCallable, Category = "UI")
	void SetTheme(const FTurboTwinTheme& InTheme);

	/** The current theme settings for this widget. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance")
	FTurboTwinTheme Theme;
	/** True once SetTheme gave this widget its own theme; until then it takes UTurboTwinThemeLibrary's. */
	bool bHasOwnTheme = false;

	/** Delegate fired when the button is clicked. */
	UPROPERTY(BlueprintAssignable, Category = "UI")
	FOnHudTriggerClicked OnClicked;

private:
	/** Update internal styles from the current theme */
	void UpdateStyles();

	FReply HandleClicked();

	TSharedPtr<SButton> _Button;

	/** Style for the button. Stored as member to prevent stack-pointer crash. */
	FButtonStyle ButtonStyle;

	/** Brush for the icon. */
	FSlateBrush IconBrush;

	FText TooltipText;
	bool bIsActive = false;
};
