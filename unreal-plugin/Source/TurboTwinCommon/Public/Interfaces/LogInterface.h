// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "UtilStructsEnums.h"
#include "LogInterface.generated.h"

USTRUCT(BlueprintType)
struct FLogFilter
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Log")
	bool IsDefaultVisible = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Log")
	bool IsErrorVisible = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Log")
	bool IsWarningVisible = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Log")
	bool IsSuccessVisible = true;
};

// This class does not need to be modified.
UINTERFACE(MinimalAPI)
class ULogInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * 
 */
class TURBOTWINCOMMON_API ILogInterface
{
	GENERATED_BODY()

	// Add interface functions to this class. This is the class that will be inherited to implement this interface.
public:

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Log")
	void LogMessage(const FString& MessageText, ELogMessageType MessageType);

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Log")
	void ClearLog();

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Log")
	void SetLogFilter(FLogFilter LogFilter);

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Log")
	void SearchRequested(const FText& SearchText, const FLogFilter& LogFilter);
};
