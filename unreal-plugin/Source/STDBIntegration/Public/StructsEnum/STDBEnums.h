// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "STDBEnums.generated.h"

UENUM(BlueprintType)
enum class STDBSchemaType : uint8
{
	AllTypes UMETA(DisplayName = "All Types", ToolTip = "All schema types."),

	PrimitiveTypes UMETA(DisplayName = "Primitive Types", ToolTip = "Primitive types are basic data types stored in separate indexed tables for efficient queries and range searches."),

	ComplexTypes UMETA(DisplayName = "Complex Types", ToolTip = "Complex types are composite data structures stored as TaggedEnums directly in property and telemetry tables.")
};