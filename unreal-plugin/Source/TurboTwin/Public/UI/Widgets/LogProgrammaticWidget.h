// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/UI/Widgets/Editor/Log/WBP_Log

#pragma once

#include "CoreMinimal.h"
#include "Widgets/LogWidget.h"
#include "Interfaces/LogInterface.h"
#include "LogProgrammaticWidget.generated.h"

class UVerticalBox;
class UHorizontalBox;
class USizeBox;
class UButton;
class UImage;
class UListToolsPanelWidget;
class ULogListWidget;

// Delegate declarations
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnReloadRequested);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLogPaneVisibilityToggleRequested);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnWarningCountUpdateRequested, int32, WarningCount);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnErrorCountUpdateRequested, int32, ErrorCount);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnClearRequested);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnNewMessageAddedSignal);

/**
 * Programmatic C++ conversion of WBP_Log.
 * Log panel widget with message filtering, counters, and list display.
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API ULogProgrammaticWidget : public ULogWidget, public ILogInterface
{
	GENERATED_BODY()

public:
	ULogProgrammaticWidget(const FObjectInitializer& ObjectInitializer);

	//~ Delegates
	UPROPERTY(BlueprintAssignable, Category = "Log")
	FOnReloadRequested ReloadRequested;

	UPROPERTY(BlueprintAssignable, Category = "Log")
	FOnLogPaneVisibilityToggleRequested LogPaneVisibilityToggleRequested;

	UPROPERTY(BlueprintAssignable, Category = "Log")
	FOnWarningCountUpdateRequested WarningCountUpdateRequested;

	UPROPERTY(BlueprintAssignable, Category = "Log")
	FOnErrorCountUpdateRequested ErrorCountUpdateRequested;

	UPROPERTY(BlueprintAssignable, Category = "Log")
	FOnClearRequested ClearRequested;

	UPROPERTY(BlueprintAssignable, Category = "Log")
	FOnNewMessageAddedSignal NewMessageAddedSignal;

	//~ Variables (from JSON memberVariables)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Indicator")
	int32 WarningCounter = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Indicator")
	int32 ErrorCounter = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	bool bIsLogFilterActivated = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	bool bIsWarningButtonActive = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	bool bIsErrorButtonActive = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	bool bIsSuccessButtonActive = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filter")
	bool bIsRegularButtonActive = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<FLogEntry> LogEntries;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FLogFilter LogFilter;

	//~ Functions (from JSON functions)
	UFUNCTION(BlueprintCallable, Category = "Log")
	void UpdateIndicatorCounter(ELogMessageType MessageType);

	UFUNCTION(BlueprintCallable, Category = "Log")
	void AddTextToLog(const FText& Text, ELogMessageType MessageType, bool bUpdateLogEntries = true);

	UFUNCTION(BlueprintCallable, Category = "Log")
	void ToggleLogPaneVisibility();

	UFUNCTION(BlueprintCallable, Category = "Log")
	void MakeLogFilterInterfaceCall();

	UFUNCTION(BlueprintCallable, Category = "Log")
	TArray<FLogEntry> GetLogEntries() const;

	UFUNCTION(BlueprintCallable, Category = "Log")
	void PopulateLog(const TArray<FLogEntry>& InLogEntries);

	//~ ILogInterface Implementation
	virtual void LogMessage_Implementation(const FString& MessageText, ELogMessageType MessageType) override;
	virtual void ClearLog_Implementation() override;
	virtual void SetLogFilter_Implementation(FLogFilter InLogFilter) override;
	virtual void SearchRequested_Implementation(const FText& SearchText, const FLogFilter& InLogFilter) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildWidgetTree();
	void ConfigureFilterButton(UButton* Button, UImage* Icon, const FSlateBrush& IconBrush, const FLinearColor& IconColor, const FText& TooltipText);
	void UpdateFilterButtonStyles();

	//~ Button Click Handlers
	UFUNCTION()
	void HandleAllFilterButtonClicked();

	UFUNCTION()
	void HandleRegularFilterButtonClicked();

	UFUNCTION()
	void HandleSuccessFilterButtonClicked();

	UFUNCTION()
	void HandleErrorFilterButtonClicked();

	UFUNCTION()
	void HandleWarningFilterButtonClicked();

	UFUNCTION()
	void HandleClearLogButtonClicked();

	UFUNCTION()
	void HandleSearchTextChanged(const FText& InText);

	//~ Widget References (from JSON namedWidgets)
	UPROPERTY()
	TObjectPtr<UVerticalBox> VerticalBox_0;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> LogPane;

	UPROPERTY()
	TObjectPtr<UListToolsPanelWidget> ListToolsPanelLog;

	UPROPERTY()
	TObjectPtr<USizeBox> SizeBox_5;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> HorizontalBox_2;

	UPROPERTY()
	TObjectPtr<UButton> AllFilterButton;

	UPROPERTY()
	TObjectPtr<UImage> Image_1;

	UPROPERTY()
	TObjectPtr<UButton> RegularFilterButton;

	UPROPERTY()
	TObjectPtr<UImage> Image_5;

	UPROPERTY()
	TObjectPtr<UButton> SuccessFilterButton;

	UPROPERTY()
	TObjectPtr<UImage> Image_4;

	UPROPERTY()
	TObjectPtr<UButton> ErrorFilterButton;

	UPROPERTY()
	TObjectPtr<UImage> Image_3;

	UPROPERTY()
	TObjectPtr<UButton> WarningFilterButton;

	UPROPERTY()
	TObjectPtr<UImage> Image_2;

	UPROPERTY()
	TObjectPtr<UButton> ClearLogButton;

	UPROPERTY()
	TObjectPtr<UImage> Image_6;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> HorizontalBox_71;

	UPROPERTY()
	TObjectPtr<ULogListWidget> LogListWidget;

	bool bWidgetTreeBuilt = false;
};
