// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_Tooltip

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TooltipWidget.generated.h"

class UOverlay;
class UBorder;
class UTextBlock;
class UVerticalBox;

/**
 * Simple tooltip widget that displays text with shadow effect
 * Fully programmatic - no blueprint dependency required
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Temp/WBP_Tooltip
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API UTooltipWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UTooltipWidget(const FObjectInitializer& ObjectInitializer);

	/** The text to display in the tooltip */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tooltip", meta = (ExposeOnSpawn = "true"))
	FText DisplayText = FText::FromString(TEXT("Tooltip Text"));

	/** Set the display text */
	UFUNCTION(BlueprintCallable, Category = "Tooltip")
	void SetDisplayText(FText InText);

	/** Set table content with key-value rows, each row displayed as a bordered table row */
	void SetTableContent(const TArray<TPair<FString, FString>>& Rows);

protected:
	//~ Begin UUserWidget Interface
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativePreConstruct() override;
	//~ End UUserWidget Interface

private:
	/** Build the widget hierarchy */
	void BuildWidgetTree();

	// Widget references
	UPROPERTY()
	TObjectPtr<UOverlay> RootOverlay;

	UPROPERTY()
	TObjectPtr<UBorder> ShadowBorder;

	UPROPERTY()
	TObjectPtr<UBorder> MainBorder;

	UPROPERTY()
	TObjectPtr<UTextBlock> TooltipTextBlock;

	/** Flag to track if widget tree has been built */
	bool bWidgetTreeBuilt = false;
};
