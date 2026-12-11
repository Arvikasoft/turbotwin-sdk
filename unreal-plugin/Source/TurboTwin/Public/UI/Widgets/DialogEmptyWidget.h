// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_DialogEmpty

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "DialogEmptyWidget.generated.h"

class UVerticalBox;
class UNamedSlot;
class UTitleBarWidget;
class UDialogBodyWidget;

/** Delegate for close button click */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDialogCloseButtonClicked);

/**
 * Empty dialog container with title bar and content area.
 * Composite widget using UTitleBarWidget and UDialogBodyWidget.
 * Fully programmatic - no blueprint dependency required.
 *
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_DialogEmpty
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UDialogEmptyWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UDialogEmptyWidget(const FObjectInitializer& ObjectInitializer);

	/** Called when the close button is clicked */
	UPROPERTY(BlueprintAssignable, Category = "DialogEmpty")
	FOnDialogCloseButtonClicked CloseButtonClicked;

	/** The title text to display */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DialogEmpty", meta = (ExposeOnSpawn = "true"))
	FText Title;

	/** Whether to show the close button */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DialogEmpty", meta = (ExposeOnSpawn = "true"))
	bool IsHasCloseButton = false;

	/** The font size for the title */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DialogEmpty", meta = (ExposeOnSpawn = "true"))
	float FontSize = 12.0f;

	/** The background color of the dialog */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DialogEmpty", meta = (ExposeOnSpawn = "true"))
	FLinearColor DialogBackgroundColor = FLinearColor(0.020833f, 0.020833f, 0.020833f, 1.0f);

	/** The border color of the dialog */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DialogEmpty", meta = (ExposeOnSpawn = "true"))
	FLinearColor DialogBorderColor = FLinearColor(0.007812f, 0.007812f, 0.007812f, 1.0f);

	/** Whether the dialog should expand to fit content */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DialogEmpty", meta = (ExposeOnSpawn = "true"))
	bool IsExpandToFit = true;

	/** Whether the title bar is visible */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DialogEmpty", meta = (ExposeOnSpawn = "true"))
	bool IsTitleBarVisible = true;

	/** Interior padding of the content area */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DialogEmpty", meta = (ExposeOnSpawn = "true"))
	FMargin InteriorPadding = FMargin(5.0f, 5.0f, 5.0f, 5.0f);

	/** Whether this dialog is for a context menu (affects corner rounding) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DialogEmpty", meta = (ExposeOnSpawn = "true"))
	bool IsForContextMenu = false;

	/** Set the title text (updates the title bar) */
	UFUNCTION(BlueprintCallable, Category = "DialogEmpty")
	void SetTitle(const FText& InTitle);

	/** Set the dialog border color */
	UFUNCTION(BlueprintCallable, Category = "DialogEmpty")
	void SetDialogBorderColor(FLinearColor Color);

	/** Set the title bar visibility */
	UFUNCTION(BlueprintCallable, Category = "DialogEmpty")
	void SetTitleBarVisible(bool bIsTitleBarVisible);

	/** Set the interior padding */
	UFUNCTION(BlueprintCallable, Category = "DialogEmpty")
	void SetInteriorPadding(FMargin InPadding);

	/** Get the content slot for adding child widgets programmatically */
	UFUNCTION(BlueprintCallable, Category = "DialogEmpty")
	UNamedSlot* GetContentSlot() const { return WidgetContainerInternal; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildWidgetTree();

	/** Handle close button click from title bar */
	UFUNCTION()
	void HandleTitleBarCloseButtonClicked();

	// Widget references (names match blueprint widget tree exactly)
	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_0;

	UPROPERTY()
	TObjectPtr<UTitleBarWidget> WB_TitleBar;

	UPROPERTY()
	TObjectPtr<UDialogBodyWidget> WBP_DialogBody;

	UPROPERTY()
	TObjectPtr<UNamedSlot> WidgetContainerInternal;

	bool bWidgetTreeBuilt = false;
};
