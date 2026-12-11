// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "TwinPropertiesButtonsWidget.generated.h"


DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTwinPropertyPanelButtonClicked);

/**
 *
 */
UCLASS()
class TURBOTWIN_API UTwinPropertiesButtonsWidget : public UWidget
{
	GENERATED_BODY()

public:
	UTwinPropertiesButtonsWidget();

	UPROPERTY(BlueprintAssignable, Category = "Twin Properties Buttons")
	FOnTwinPropertyPanelButtonClicked OnBackCloseButtonClicked;

	UPROPERTY(BlueprintAssignable, Category = "Twin Properties Buttons")
	FOnTwinPropertyPanelButtonClicked OnCopyFromButtonClicked;

	UPROPERTY(BlueprintAssignable, Category = "Twin Properties Buttons")
	FOnTwinPropertyPanelButtonClicked OnSaveButtonClicked;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Twin Properties Buttons", meta = (ExposeOnSpawn = "true"))
	bool bForToolUse = false;

	UFUNCTION(BlueprintCallable, Category = "Twin Properties Buttons")
	void SetToolUseMode(bool ToolUseMode);

	/** Set save button visibility. Use to hide when editing existing twin (no global save needed). */
	UFUNCTION(BlueprintCallable, Category = "Twin Properties Buttons")
	void SetSaveButtonVisible(bool bVisible);

private:
	TSharedPtr<SWidget> _Widget;
	TSharedPtr<SButton> _BackButton;
	TSharedPtr<SButton> _CloseButton;
	TSharedPtr<SButton> _CopyFromButton;
	TSharedPtr<SButton> _SaveButton;

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
};
