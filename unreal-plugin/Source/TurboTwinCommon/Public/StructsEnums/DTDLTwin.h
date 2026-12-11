// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UtilStructsEnums.h"
#include "DTDLStructsEnums.h"
#include "DTDLTwin.generated.h"


UENUM(BlueprintType)
enum ETwinPropertyItemType {
	ArrayItem,
	MapItem,
	RelationshipItem
};

USTRUCT(BlueprintType)
struct FTwinProperty
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString PropertyTypeId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString PropertyName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Key;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Value;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString ValueSchema;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	EDTDLValueType ValueType = EDTDLValueType::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<bool> BoolValues;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<float> FloatValues;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<int32> IntValues;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<FString> StringValues;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString ComponentId;
};

USTRUCT(BlueprintType)
struct FDTDLTwin
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Common Params")
	FString TwinId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Common Params")
	FString ModelId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Common Params")
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Common Params")
	FString FilePath;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Properties")
	TArray<FStringParam> Properties;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Properties")
	TArray<FStringParam> ExProperties;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Contents")
	FDTDLContents Contents;

	UPROPERTY()
	FDTDLContents InheritedContents;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Geospatial")
	TArray<float> Coordinates;

	//Json content when first loaded
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	FString OriginalJson;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	TWeakObjectPtr<AActor> ActorRef;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Relationships")
	TArray<FDTDLRelationship> IncomingRelationships;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Relationships")
	TArray<FDTDLRelationship> OutgoingRelationships;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Diff)
	FJsonDifferences DiffFromSource;

	UPROPERTY()
	bool bIsDummy = false;
};

USTRUCT(BlueprintType)
struct FDTDLTwinGroup
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString ModelId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<FDTDLTwin> Twins;

};