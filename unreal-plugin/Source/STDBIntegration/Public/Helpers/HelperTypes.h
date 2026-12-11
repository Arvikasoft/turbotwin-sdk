// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "ModuleBindings/Types/TTcDtdlPropertyType.g.h"
#include "ModuleBindings/Types/TTcDtdlTelemetryType.g.h"
#include "ModuleBindings/Types/TTcDtdlRelationshipType.g.h"
#include "ModuleBindings/Types/TTcDtdlComponentType.g.h"
#include "ModuleBindings/Types/TTcTwinPropertyType.g.h"
#include "ModuleBindings/Types/TTcTwinTelemetryLinkType.g.h"
#include "HelperTypes.generated.h"

// ============================================================================
// TMap Wrapper Types (Blueprint requires USTRUCT wrappers for arrays in TMap)
// ============================================================================


/**
 * Enum representing the type of telemetry stream.
 */
UENUM(BlueprintType)
enum class ETelemetryStreamType : uint8
{
	None        UMETA(DisplayName = "None"),
	Location    UMETA(DisplayName = "Location (TwinTransform)"),
	Complex     UMETA(DisplayName = "Complex Telemetry"),
	Primitive   UMETA(DisplayName = "Primitive Telemetry")
};

/**
 * Wrapper for TArray<FTTcTwinPropertyType> to use in TMap (Blueprint compatibility)
 */
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTTcTwinPropertyArray
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB")
	TArray<FTTcTwinPropertyType> Properties;
};

/**
 * Wrapper for TArray<FTTcTwinTelemetryLinkType> to use in TMap (Blueprint compatibility)
 */
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTTcTwinTelemetryLinkArray
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB")
	TArray<FTTcTwinTelemetryLinkType> Links;
};

// ============================================================================
// Property Types
// ============================================================================

/**
 * Property with source information - includes the defining ancestor DTMI.
 */
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FPropertyWithSource
{
	GENERATED_BODY()

	/** The property definition */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DTDL")
	FTTcDtdlPropertyType Property;

	/** The DTMI that defines this property (same as Property.ParentDtmi) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DTDL")
	FString SourceDtmi;

	/** Depth from the queried model (0 = defined on model itself) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DTDL")
	int32 Depth = 0;
};

// ============================================================================
// Telemetry Types
// ============================================================================

/**
 * Telemetry with source information - includes the defining ancestor DTMI.
 */
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTelemetryWithSource
{
	GENERATED_BODY()

	/** The telemetry definition */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DTDL")
	FTTcDtdlTelemetryType Telemetry;

	/** The DTMI that defines this telemetry */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DTDL")
	FString SourceDtmi;

	/** Depth from the queried model (0 = defined on model itself) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DTDL")
	int32 Depth = 0;
};

// ============================================================================
// Relationship Types
// ============================================================================

/**
 * Relationship with source information - includes the defining ancestor DTMI.
 */
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FRelationshipWithSource
{
	GENERATED_BODY()

	/** The relationship definition */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DTDL")
	FTTcDtdlRelationshipType Relationship;

	/** The DTMI that defines this relationship */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DTDL")
	FString SourceDtmi;

	/** Depth from the queried model (0 = defined on model itself) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DTDL")
	int32 Depth = 0;
};

// ============================================================================
// Component Types
// ============================================================================

/**
 * Component with source information - includes the defining ancestor DTMI.
 */
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FComponentWithSource
{
	GENERATED_BODY()

	/** The component definition */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DTDL")
	FTTcDtdlComponentType Component;

	/** The DTMI that defines this component */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DTDL")
	FString SourceDtmi;

	/** Depth from the queried model (0 = defined on model itself) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DTDL")
	int32 Depth = 0;
};

// ============================================================================
// Inheritance Tree Types
// ============================================================================

/**
 * Node in an inheritance tree for visualization.
 */
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FInheritanceTreeNode
{
	GENERATED_BODY()

	/** The DTMI of this node */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DTDL")
	FString Dtmi;

	/** Display name of this model (if available) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DTDL")
	FString DisplayName;

	/** Depth from the root of the tree */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DTDL")
	int32 Depth = 0;

	/** DTMIs of child nodes (models that extend this one) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DTDL")
	TArray<FString> Children;
};
