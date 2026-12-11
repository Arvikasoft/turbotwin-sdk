// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_DialogBody

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "DialogBodyWidget.generated.h"

class UOverlay;
class UBorder;
class UNamedSlot;

/**
 * Dialog body container widget with customizable appearance
 * Fully programmatic - no blueprint dependency required
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_DialogBody
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UDialogBodyWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UDialogBodyWidget(const FObjectInitializer& ObjectInitializer);

	/** The background color of the dialog */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dialog", meta = (ExposeOnSpawn = "true"))
	FLinearColor DialogBackgroundColor = FLinearColor(0.020833f, 0.020833f, 0.020833f, 1.0f);

	/** The border color of the dialog */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dialog", meta = (ExposeOnSpawn = "true"))
	FLinearColor DialogBorderColor = FLinearColor(0.005208f, 0.005208f, 0.005208f, 1.0f);

	/** Default brush style (top corners rounded) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Dialog")
	FSlateBrush BrushDefault;

	/** Brush style with all corners rounded */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Dialog")
	FSlateBrush BrushAllRounded;

	/** Brush style with no corners rounded */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Dialog")
	FSlateBrush BrushNoRounded;

	/** Interior padding of the content area */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dialog", meta = (ExposeOnSpawn = "true"))
	FMargin InteriorPadding = FMargin(5.0f, 5.0f, 5.0f, 5.0f);

	/** Set the background color */
	UFUNCTION(BlueprintCallable, Category = "Dialog")
	void SetDialogBackgroundColor(FLinearColor InBrushColor);

	/** Set the border color */
	UFUNCTION(BlueprintCallable, Category = "Dialog")
	void SetDialogBorderColor(FLinearColor InBrushColor);

	/** Set whether all corners are rounded or just top corners */
	UFUNCTION(BlueprintCallable, Category = "Dialog")
	void SetAllCornersRounded(bool bIsAllCornersRounded);

	/** Set no corners rounded */
	UFUNCTION(BlueprintCallable, Category = "Dialog")
	void SetNoCornersRounded();

	/** Set the interior padding */
	UFUNCTION(BlueprintCallable, Category = "Dialog")
	void SetInteriorPadding(FMargin InPadding);

	/** Set the content widget for the dialog body */
	UFUNCTION(BlueprintCallable, Category = "Dialog")
	void SetContentWidget(UWidget* Content);

	/** The NamedSlot for content - exposed so parent widgets can add content */
	UPROPERTY(BlueprintReadOnly, Category = "Dialog")
	TObjectPtr<UNamedSlot> WidgetContainer;

	/** Pending content widget to be added when NamedSlot is ready */
	UPROPERTY()
	TObjectPtr<UWidget> PendingContent;

protected:
	//~ Begin UUserWidget Interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativePreConstruct() override;
	//~ End UUserWidget Interface

private:
	/** Build the widget hierarchy */
	void BuildWidgetTree();

	/** Initialize default brush styles */
	void InitializeBrushStyles();

	// Widget references (names match blueprint widget tree)
	UPROPERTY()
	TObjectPtr<UOverlay> Overlay_0;

	UPROPERTY()
	TObjectPtr<UBorder> Border_1;

	UPROPERTY()
	TObjectPtr<UBorder> Border_0;

	/** Flag to track if widget tree has been built */
	bool bWidgetTreeBuilt = false;
};
