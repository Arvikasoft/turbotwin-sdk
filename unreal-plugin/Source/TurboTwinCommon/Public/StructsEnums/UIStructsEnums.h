// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UtilStructsEnums.h"
#include "UIStructsEnums.generated.h"

class TURBOTWINCOMMON_API UIStructsEnums
{
};

class UScriptableModularBehaviorTool;
class UInteractiveToolBuilder;


USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FFileTreeChangeVisualRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI Structs & Enums|File Tree Change Visual")
	EFileTreeChange FileTreeChange = EFileTreeChange::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI Structs & Enums|File Tree Change Visual")
	UTexture2D* FileIcon = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI Structs & Enums|File Tree Change Visual")
	FSlateColor IconColor;

	static FName GetRowNameFromChangeEnum(EFileTreeChange Change)
	{
		switch (Change)
		{
		case EFileTreeChange::None: return FName(TEXT("None"));
		case EFileTreeChange::Added: return FName(TEXT("Added"));
		case EFileTreeChange::Modified: return FName(TEXT("Modified"));
		case EFileTreeChange::Moved: return FName(TEXT("Moved"));
		case EFileTreeChange::Removed: return FName(TEXT("Removed"));
		default: return FName(TEXT("None"));
		}
	}
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FChangelistItem
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "UI Structs & Enums|Changelist Item")
	FString Name;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "UI Structs & Enums|Changelist Item")
	EFileTreeChange Change;

	FChangelistItem() : Name(TEXT("")), Change(EFileTreeChange::None) {}
	FChangelistItem(FString NameArg, EFileTreeChange ChangeArg) : Name(NameArg), Change(ChangeArg) {}
};

USTRUCT(BlueprintType)
struct TURBOTWINCOMMON_API FToolEntryItem
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI Structs & Enums|Tool Entry Item")
	FString ToolName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI Structs & Enums|Tool Entry Item")
	FString ToolDisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI Structs & Enums|Tool Entry Item")
	bool bScriptableTool = false;

	// Visible only when bScriptableTool is false
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI Structs & Enums|Tool Entry Item", meta = (EditCondition = "!bScriptableTool", EditConditionHides))
	TSubclassOf<UInteractiveToolBuilder> ToolBuilderClass;

	// Visible only when bScriptableTool is true
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI Structs & Enums|Tool Entry Item", meta = (EditCondition = "bScriptableTool", EditConditionHides))
	TSubclassOf<UScriptableModularBehaviorTool> ToolBlueprint;
};

UENUM(BlueprintType)
enum class EContentWidgetMode : uint8
{
	Add,
	Edit,
	ReadOnly
};

UENUM(BlueprintType)
enum class EModelContentType : uint8
{
	Properties,
	Telemetry,
	Relationships,
	Components,
	Geospatial,
	PropertiesInherited,
	TelemetryInherited,
	RelationshipsInherited,
	ComponentsInherited,
	GeospatialInherited
};