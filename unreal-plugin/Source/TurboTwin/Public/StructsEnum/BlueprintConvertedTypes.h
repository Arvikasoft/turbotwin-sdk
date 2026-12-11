// Copyright 2026 Arvikasoft.
// Converted from Blueprint User Defined Structs and Enums

#pragma once

#include "CoreMinimal.h"
#include "UtilStructsEnums.h"
#include "BlueprintConvertedTypes.generated.h"

/**
 * Common model content data structure for DTDL properties/relationships/components
 * Converted from: /TurboTwin/Structs/SCommonModelContent
 */
USTRUCT(BlueprintType)
struct TURBOTWIN_API FCommonModelContent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Model Content")
	FString Type;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Model Content")
	FString Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Model Content")
	FString Comment;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Model Content")
	FString Description;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Model Content")
	TMap<FString, FString> DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Model Content")
	FString Schema;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Model Content")
	bool bIsWritable = false;

	FCommonModelContent()
		: bIsWritable(false)
	{
	}
};

/**
 * Log data entry structure for UI logging
 * Converted from: /TurboTwin/Structs/SLogData
 */
USTRUCT(BlueprintType)
struct TURBOTWIN_API FLogData
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Log")
	FString MessageText;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Log")
	TEnumAsByte<ELogMessageType> MessageType = ELogMessageType::Default;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Log")
	bool bIsVisibleInList = false;

	FLogData()
		: MessageType(ELogMessageType::Default)
		, bIsVisibleInList(false)
	{
	}
};
