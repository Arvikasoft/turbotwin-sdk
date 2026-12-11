// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "Widgets/Views/SListView.h"
#include "TurboTwinCommon/Public/UtilStructsEnums.h"
#include "LogListWidget.generated.h"

//General @Todo
//@Todo - Implement error handling, logging and return success/false where function can fail


USTRUCT(BlueprintType)
struct FLogEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Log")
	FString MessageText;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Log")
	TEnumAsByte<ELogMessageType> MessageType;

	/** Whether this entry is visible in the filtered list (used for filtering) */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Log")
	bool IsVisibleInList = true;

	FLogEntry() : MessageText(TEXT("")), MessageType(ELogMessageType::Default), IsVisibleInList(true) {}
	FLogEntry(FString Message, ELogMessageType Type) : MessageText(Message), MessageType(Type), IsVisibleInList(true) {}
	FLogEntry(const FLogEntry& Entry) : MessageText(Entry.MessageText), MessageType(Entry.MessageType), IsVisibleInList(Entry.IsVisibleInList) {}
};

/**
 * 
 */
UCLASS()
class TURBOTWIN_API ULogListWidget : public UWidget
{
	GENERATED_BODY()

private:
	TSharedPtr<SWidget> _Widget;
	TSharedPtr<SListView<TSharedPtr<FLogEntry>>> _ListView;
	TArray<TSharedPtr<FLogEntry>> _Entries;
	UFont* _ConsolasFont;
	FSlateFontInfo _FontInfo;
	FSlateBrush _WhiteBrush;
	
	float _FontSize{ 9.f };
	FColor _DefaultColor{ 255, 255, 255, 255 };
	FColor _SuccessColor{ 128, 255, 128, 255 };
	FColor _WarningColor{ 255, 255, 128, 255 };
	FColor _ErrorColor{ 255, 77, 77, 255 };

private:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	FColor GetMessageColorFromType(TEnumAsByte<ELogMessageType> MessageType);
	
public:

	ULogListWidget(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category="Log")
	void AddEntryToLogList(FLogEntry LogEntry);

	UFUNCTION(BlueprintCallable, Category = "Log")
	void ClearListItems();
};


