// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Runtime/Gameplay/WBP_WorldDialog

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Interfaces/BlueprintConvertedInterfaces.h"
#include "WorldDialogWidget.generated.h"

class UCanvasPanel;
class USizeBox;
class UScaleBox;
class UVerticalBox;
class UHorizontalBox;
class UDialogEmptyWidget;
class UTextBlock;
class UEditableTextBox;
class UButton;

/** Delegate for dialog closed */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnWorldDialogClosed);

/**
 * World dialog widget for configuring world/geospatial settings.
 * Contains coordinate inputs, geographical info, and level selection.
 * Implements IMainMenuRadiobuttonLogicInterface for main menu integration.
 *
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Runtime/Gameplay/WBP_WorldDialog
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UWorldDialogWidget : public UUserWidget, public IBIMainMenuRadiobuttonLogicInterface
{
	GENERATED_BODY()

public:
	UWorldDialogWidget(const FObjectInitializer& ObjectInitializer);

	/** Called when the dialog is closed */
	UPROPERTY(BlueprintAssignable, Category = "WorldDialog")
	FOnWorldDialogClosed DialogClosed;

	/** Initialize the visual styles for editable text boxes */
	UFUNCTION(BlueprintCallable, Category = "WorldDialog")
	void InitStyle();

	/** Close the dialog programmatically */
	UFUNCTION(BlueprintCallable, Category = "WorldDialog")
	void CloseDialog();

	// IMainMenuRadiobuttonLogicInterface implementation
	virtual void MainMenuDialogCalled_Implementation(TSubclassOf<UWidget> ActiveDialog) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildWidgetTree();
	void BuildContentWidgets();

	/** Handle PropertyApplyButton click */
	UFUNCTION()
	void HandlePropertyApplyButtonClicked();

	/** Handle WBP_DialogEmpty_290 close button click */
	UFUNCTION()
	void HandleDialogEmptyCloseButtonClicked();

	// Widget references (names match blueprint widget tree exactly)
	UPROPERTY()
	TObjectPtr<UCanvasPanel> CanvasPanel_0;

	UPROPERTY()
	TObjectPtr<USizeBox> SizeBox_1;

	UPROPERTY()
	TObjectPtr<UScaleBox> ScaleBox_0;

	UPROPERTY()
	TObjectPtr<USizeBox> SizeBox_0;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_0;

	UPROPERTY()
	TObjectPtr<UDialogEmptyWidget> WBP_DialogEmpty_290;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_106;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> HorizontalBox_0;

	UPROPERTY()
	TObjectPtr<UDialogEmptyWidget> CoordinatesDialog;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_158;

	UPROPERTY()
	TObjectPtr<UTextBlock> Model_1;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> LatitudeEditable;

	UPROPERTY()
	TObjectPtr<UTextBlock> Model_2;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> LongitudeEditable;

	UPROPERTY()
	TObjectPtr<UTextBlock> Model;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> ElevationEditable;

	UPROPERTY()
	TObjectPtr<UDialogEmptyWidget> GeographicalInfoDialog;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_104;

	UPROPERTY()
	TObjectPtr<UTextBlock> Model_4;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> CountryEditable;

	UPROPERTY()
	TObjectPtr<UTextBlock> Model_5;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> AreaEditable;

	UPROPERTY()
	TObjectPtr<UTextBlock> Model_6;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> TimeZoneEditable;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> HorizontalBox_5;

	UPROPERTY()
	TObjectPtr<UButton> PropertyApplyButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> TextBlock_98;

	bool bWidgetTreeBuilt = false;
};
