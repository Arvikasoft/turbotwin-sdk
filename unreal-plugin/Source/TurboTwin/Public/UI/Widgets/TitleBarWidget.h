// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_TitleBar

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TitleBarWidget.generated.h"

class UBorder;
class UOverlay;
class UTextBlock;
class UButton;
class UImage;

/** Delegate for close button click */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCloseButtonClicked);

/**
 * Title bar widget with optional close button
 * Fully programmatic - no blueprint dependency required
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_TitleBar
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UTitleBarWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UTitleBarWidget(const FObjectInitializer& ObjectInitializer);

	/** Called when the close button is clicked */
	UPROPERTY(BlueprintAssignable, Category = "TitleBar")
	FOnCloseButtonClicked OnCloseButtonClicked;

	/** The title text to display */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TitleBar", meta = (ExposeOnSpawn = "true"))
	FText TitleText = FText::FromString(TEXT("Title Text"));

	/** Whether to show the close button */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TitleBar", meta = (ExposeOnSpawn = "true"))
	bool bHasCloseButton = true;

	/** The font size for the title */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TitleBar", meta = (ExposeOnSpawn = "true"))
	float FontSize = 10.0f;

	/** Padding around the title text */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TitleBar", meta = (ExposeOnSpawn = "true"))
	FMargin TitleTextPadding = FMargin(7.0f, 7.0f, 7.0f, 7.0f);

	/** Set the title text */
	UFUNCTION(BlueprintCallable, Category = "TitleBar")
	void SetText(FText InText);

	/** Set the font size */
	UFUNCTION(BlueprintCallable, Category = "TitleBar")
	void SetFontSize(float InFontSize);

protected:
	//~ Begin UUserWidget Interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	//~ End UUserWidget Interface

private:
	/** Build the widget hierarchy */
	void BuildWidgetTree();

	/** Configure the close button style */
	void ConfigureCloseButtonStyle();

	UFUNCTION()
	void HandleCloseButtonClicked();

	// Widget references
	UPROPERTY()
	TObjectPtr<UBorder> RootBorder;

	UPROPERTY()
	TObjectPtr<UOverlay> MainOverlay;

	UPROPERTY()
	TObjectPtr<UBorder> TitleBorder;

	UPROPERTY()
	TObjectPtr<UTextBlock> Caption;

	UPROPERTY()
	TObjectPtr<UBorder> CloseButtonBorder;

	UPROPERTY()
	TObjectPtr<UButton> CloseButton;

	UPROPERTY()
	TObjectPtr<UImage> CloseButtonIcon;

	UPROPERTY()
	TObjectPtr<UTexture2D> LinearTitleTexture;

	UPROPERTY()
	TObjectPtr<UTexture2D> DiagonalTexture;

	/** Flag to track if widget tree has been built */
	bool bWidgetTreeBuilt = false;
};
