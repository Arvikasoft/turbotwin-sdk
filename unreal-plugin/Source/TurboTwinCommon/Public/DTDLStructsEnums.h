// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "DTDLStructsEnums.generated.h"


UENUM(BlueprintType)
enum class ESchemaGroup : uint8 {
	All           UMETA(DisplayName = "All schema types"),
	Simple		  UMETA(DisplayName = "Primitive types"),
	EnumType	  UMETA(DisplayName = "Enum types"),
	Complex		  UMETA(DisplayName = "Complex types"),
	Geospatial	  UMETA(DisplayName = "Geospatial types")
};

UENUM(BlueprintType)
enum class ERelationshipTargetingType : uint8
{
	All,
	Outgoing,
	Incoming
};

UENUM(BlueprintType)
enum ESchemaType {
	Primitive,
	Enum,
	Map,
	Array,
	Geo
};

UENUM(BlueprintType)
enum EContentType {
	Property,
	Relationship,
	DTDL_Component,
	Telemetry
};

UENUM(BlueprintType)
enum class EDTDLValueType : uint8
{
	None,
	Integer,
	Float,
	String,
	Boolean,
	Enum,
	Map,
	Geo,
	Array
	// Add other types as needed
};


USTRUCT(BlueprintType)
struct FDTDLArrayValue
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString ParamName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	bool BoolValue = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	float FloatValue = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	int32 IntValue = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString StringValue;
};


USTRUCT(BlueprintType)
struct FDTDLMap
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString MapKeyName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString MapKeySchema;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString MapValueName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString MapValueSchema;
};


USTRUCT(BlueprintType)
struct FDTDLEnum
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString EnumValue;
};


USTRUCT(BlueprintType)
struct FDTDLSchema
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Type;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString valueSchema;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<FDTDLEnum> EnumValues;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FDTDLMap MapKey;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FDTDLMap MapValue;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString elementSchema;
};

USTRUCT(BlueprintType)
struct FDTDLProperty
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Type;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<FString> Types;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Schema;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FDTDLSchema EnumSchema;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FDTDLSchema MapSchema;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FDTDLSchema ArraySchema;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString ParentId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	bool Writable = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TMap<FString, FString> DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Comment;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Description;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TEnumAsByte<ESchemaType> SchemaType = ESchemaType::Primitive;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Value;

	// Overloaded equal operation
	bool operator==(const FDTDLProperty& Other) const
	{
		return (Name == Other.Name) && (Schema == Other.Schema);
	}
};

USTRUCT(BlueprintType)
struct FStringParam
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString PropertyName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	EDTDLValueType ValueType = EDTDLValueType::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString ValueSchema;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString ValueName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Value;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<FString> AvailableEnumValues;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString ComponentId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString PropertyTypeId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	float TimerValue = 0.0f;
};

USTRUCT(BlueprintType)
struct FDTDLComponent
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Type;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Comment;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Description;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TMap<FString, FString> DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Schema;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString ParentId;

	// Overloaded equal operation
	bool operator==(const FDTDLComponent& Other) const
	{
		return Id == Other.Id;
	}
};

USTRUCT(BlueprintType)
struct FDTDLRelationship
{
	GENERATED_BODY()

public:

	//Initiate pointer to null else crash when accessing struct
	//FDTDLRelationship()
	//{
	//	ActorRef = nullptr;
	//}

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString RelationshipId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString SourceId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString TargetId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Type;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString RelationshipName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString RelationshipLink;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Comment;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Description;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TMap<FString, FString> DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Target;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString ParentId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString eTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	bool Writable = false;

	//UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	//TWeakObjectPtr<AActor> ActorRef;

	// Overloaded equal operation
	bool operator==(const FDTDLRelationship& Other) const
	{
		return (Name == Other.Name) && (Target == Other.Target);
	}
};

USTRUCT(BlueprintType)
struct FDTDLContents
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<FDTDLProperty> Properties;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<FDTDLRelationship> Relationships;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<FDTDLComponent> Components;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<FDTDLProperty> Telemetries;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<FDTDLProperty> Geospatials;
};