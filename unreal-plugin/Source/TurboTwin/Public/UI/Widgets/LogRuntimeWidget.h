// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Runtime/Log/WBP_LogRuntime

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LogRuntimeWidget.generated.h"

class UCanvasPanel;
class UHorizontalBox;
class USizeBox;
class UVerticalBox;
class UButton;
class UTextBlock;
class UImage;
class UBorder;
class UDialogBodyWidget;
class ULogProgrammaticWidget;

/**
 * Runtime log widget that displays a collapsible log panel with warning/error counters.
 * Converted from: /TurboTwin/Blueprints/UI/Widgets/Runtime/Log/WBP_LogRuntime
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API ULogRuntimeWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	ULogRuntimeWidget(const FObjectInitializer& ObjectInitializer);

	//~ Functions (from JSON)
	UFUNCTION(BlueprintCallable, Category = "Log")
	void ToggleWarningIndicator(bool bIsVisible);

	UFUNCTION(BlueprintCallable, Category = "Log")
	void ToggleErrorIndicator(bool bIsVisible);

	UFUNCTION(BlueprintCallable, Category = "Log")
	void UpdateWarningCount(int32 WarningCount);

	UFUNCTION(BlueprintCallable, Category = "Log")
	void UpdateErrorCount(int32 ErrorCount);

	UFUNCTION(BlueprintCallable, Category = "Log")
	void ToggleLogPaneVisibility(bool bIsForced, bool bIsForcedVisible);

	/**
	 * Get the WBP_Log widget for delegate binding.
	 * Used by GameplayUI to bind to ReloadRequested delegate.
	 */
	UFUNCTION(BlueprintCallable, Category = "Log")
	ULogProgrammaticWidget* GetLogWidget() const { return WBP_Log; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildWidgetTree();

	//~ Button Click Handler
	UFUNCTION()
	void HandleLogToggleButtonClicked();

	//~ WBP_Log Delegate Handlers
	UFUNCTION()
	void HandleLogPaneVisibilityToggleRequest();

	UFUNCTION()
	void HandleUpdateWarningCountRequest(int32 WarningCount);

	UFUNCTION()
	void HandleUpdateErrorCountRequest(int32 ErrorCount);

	UFUNCTION()
	void HandleClearRequested();

	UFUNCTION()
	void HandleNewMessageAddedSignal();

	//~ Widget References (from JSON namedWidgets)
	UPROPERTY()
	TObjectPtr<UCanvasPanel> CanvasPanel_20;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> HorizontalBox_0;

	UPROPERTY()
	TObjectPtr<USizeBox> SizeBox_2;

	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_23;

	UPROPERTY()
	TObjectPtr<UButton> LogToggleButton;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> HorizontalBox_1;

	UPROPERTY()
	TObjectPtr<UTextBlock> TextBlock_98;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> ErrorBox;

	UPROPERTY()
	TObjectPtr<UImage> Image;

	UPROPERTY()
	TObjectPtr<UTextBlock> ErrorCountTextBlock;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> WarningBox;

	UPROPERTY()
	TObjectPtr<UImage> Image_115;

	UPROPERTY()
	TObjectPtr<UTextBlock> WarningCountTextBlock;

	UPROPERTY()
	TObjectPtr<USizeBox> SizeBox_0;

	UPROPERTY()
	TObjectPtr<UVerticalBox> LogContainer;

	UPROPERTY()
	TObjectPtr<UBorder> Border_12;

	UPROPERTY()
	TObjectPtr<UBorder> Border;

	UPROPERTY()
	TObjectPtr<UDialogBodyWidget> WBP_DialogBody;

	UPROPERTY()
	TObjectPtr<ULogProgrammaticWidget> WBP_Log;

	UPROPERTY()
	TObjectPtr<UTexture2D> GradientLinearTexture;

	bool bWidgetTreeBuilt = false;
};
