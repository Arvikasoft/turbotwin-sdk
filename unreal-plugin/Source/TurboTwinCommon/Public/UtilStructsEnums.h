// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UtilStructsEnums.generated.h"



/**
* Enum for the Data source where DTDL and other project specific data can be found.
* Note: Simplified to STDB-only in the STDB migration.
**/
UENUM(BlueprintType)
enum class EDataSource : uint8
{
	/** SpacetimeDB is the only data source */
	STDB    UMETA(DisplayName = "SpacetimeDB")
};


/**
* Enum for the main DTDL Types
**/
UENUM(BlueprintType)
enum class EDTDLType : uint8
{
	Model    UMETA(DisplayName = "Model"),
	Twin    UMETA(DisplayName = "Twin"),
	Unknown UMETA(DisplayName = "Unknown")
};


UENUM(BlueprintType, meta=(ToolTip="Enum for specifying color for the log message. Default - White, Success - Green, Warning - Yellow, Error - Red"))
enum ELogMessageType {
	Default,
	Success,
	Warning,
	Error
};

//Enum used to keep track of changes in FileTree
UENUM(BlueprintType)
enum class EFileTreeChange : uint8 {
	None     UMETA(DisplayName = "None"),
	Added    UMETA(DisplayName = "Added"),
	Removed  UMETA(DisplayName = "Removed"),
	Modified UMETA(DisplayName = "Modified"),
	Moved    UMETA(DisplayName = "Moved")
};

USTRUCT(BlueprintType)
struct FJsonDifference
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JSON Diff")
	FString Key;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JSON Diff")
	FString ValueBefore;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JSON Diff")
	FString ValueAfter;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JSON Diff")
	EFileTreeChange ChangeType = EFileTreeChange::None; // Could be "Added", "Removed", "Modified, etc"
};

USTRUCT(BlueprintType)
struct FJsonDifferences
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JSON Diff")
	TArray<FJsonDifference> Differences;
};
