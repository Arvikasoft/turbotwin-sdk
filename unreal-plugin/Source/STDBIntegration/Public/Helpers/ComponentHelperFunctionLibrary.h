// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ModuleBindings/Types/TTcTwinComponentType.g.h"
#include "ModuleBindings/Types/TTcTwinPropertyType.g.h"
#include "ModuleBindings/Types/TTcTwinTelemetryLinkType.g.h"
#include "ModuleBindings/Types/TTcDtdlComponentType.g.h"
#include "ModuleBindings/Types/TTcDtdlInterfaceType.g.h"
#include "ModuleBindings/Types/TTcDtdlPropertyType.g.h"
#include "ModuleBindings/Types/TTcDtdlTelemetryType.g.h"
#include "Helpers/HelperTypes.h"
#include "Helpers/STDBHelperUtilities.h"
#include "ComponentHelperFunctionLibrary.generated.h"




/**
 * Blueprint function library for component instance queries.
 *
 * Provides helpers for querying runtime component instances on twins,
 * resolving component schemas, and accessing component properties and telemetry.
 * All functions are read-only queries against the local SpacetimeDB cache.
 */
UCLASS()
class STDBINTEGRATION_API UComponentHelperFunctionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// ============================================================================
	// Category 1: Component Instance Queries
	// ============================================================================

	/**
	 * Get all component instances for a twin.
	 *
	 * @param TwinId The twin ID to query
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return Array of component instances on the twin
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Instances")
	static TArray<FTTcTwinComponentType> GetComponentsForTwin(
		const FString& TwinId,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get a specific component by name from a twin.
	 *
	 * @param TwinId The twin ID to query
	 * @param ComponentName The component name to find
	 * @param OutComponent Output component if found
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return True if the component was found
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Instances")
	static bool GetComponentByName(
		const FString& TwinId,
		const FString& ComponentName,
		FTTcTwinComponentType& OutComponent,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Check if a twin has a component with the given name.
	 *
	 * @param TwinId The twin ID to check
	 * @param ComponentName The component name to look for
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return True if the twin has the component
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Instances")
	static bool HasComponent(
		const FString& TwinId,
		const FString& ComponentName,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get the number of components on a twin.
	 *
	 * @param TwinId The twin ID to query
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return Number of components on the twin
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Instances")
	static int32 GetComponentCount(
		const FString& TwinId,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get all component names for a twin.
	 *
	 * @param TwinId The twin ID to query
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return Array of component names
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Instances")
	static TArray<FString> GetComponentNames(
		const FString& TwinId,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Category 2: Component Schema Resolution
	// ============================================================================

	/**
	 * Get the DTDL component definition (schema) for a component instance.
	 *
	 * @param TwinId The twin ID
	 * @param ComponentName The component name
	 * @param OutDtdlComponent Output DTDL component definition
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return True if the schema was found
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Schema")
	static bool GetComponentSchema(
		const FString& TwinId,
		const FString& ComponentName,
		FTTcDtdlComponentType& OutDtdlComponent,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get the interface that defines the component's schema.
	 *
	 * @param TwinId The twin ID
	 * @param ComponentName The component name
	 * @param OutDtdlInterface Output DTDL interface that defines the component schema
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return True if the interface was found
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Schema")
	static bool GetComponentSchemaInterface(
		const FString& TwinId,
		const FString& ComponentName,
		FTTcDtdlInterfaceType& OutDtdlInterface,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get the schema DTMI for a component.
	 *
	 * @param TwinId The twin ID
	 * @param ComponentName The component name
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return The schema DTMI, or empty string if not found
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Schema")
	static FString GetComponentSchemaDtmi(
		const FString& TwinId,
		const FString& ComponentName,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get property definitions from the component's schema interface.
	 *
	 * @param TwinId The twin ID
	 * @param ComponentName The component name
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return Array of property definitions from the schema
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Schema")
	static TArray<FTTcDtdlPropertyType> GetComponentPropertyDefinitions(
		const FString& TwinId,
		const FString& ComponentName,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Category 3: Component Property Queries
	// ============================================================================

	/**
	 * Get all property instances for a component.
	 *
	 * @param TwinId The twin ID
	 * @param ComponentName The component name
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return Array of property instances belonging to the component
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Properties")
	static TArray<FTTcTwinPropertyType> GetComponentProperties(
		const FString& TwinId,
		const FString& ComponentName,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get a specific property from a component by name.
	 *
	 * @param TwinId The twin ID
	 * @param ComponentName The component name
	 * @param PropertyName The property name
	 * @param OutProperty Output property if found
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return True if the property was found
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Properties")
	static bool GetComponentPropertyByName(
		const FString& TwinId,
		const FString& ComponentName,
		const FString& PropertyName,
		FTTcTwinPropertyType& OutProperty,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Check if a component has a property value set.
	 *
	 * @param TwinId The twin ID
	 * @param ComponentName The component name
	 * @param PropertyName The property name
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return True if the property exists and has a value
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Properties")
	static bool HasComponentProperty(
		const FString& TwinId,
		const FString& ComponentName,
		const FString& PropertyName,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get the number of properties with values on a component.
	 *
	 * @param TwinId The twin ID
	 * @param ComponentName The component name
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return Number of properties with values
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Properties")
	static int32 GetComponentPropertyCount(
		const FString& TwinId,
		const FString& ComponentName,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Category 4: Component Property Values
	// ============================================================================

	/**
	 * Get a component property value as string. Accepts "component.property" path format.
	 *
	 * @param TwinId The twin ID
	 * @param PropertyPath The property path in "component.property" format (e.g., "thermostat.targetTemperature")
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return The property value as string, or empty if not found
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Values")
	static FString GetComponentPropertyValueAsString(
		const FString& TwinId,
		const FString& PropertyPath,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get a component property value as double. Accepts "component.property" path format.
	 *
	 * @param TwinId The twin ID
	 * @param PropertyPath The property path in "component.property" format
	 * @param bSuccess Output: true if value was found and is a double
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return The property value as double
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Values")
	static double GetComponentPropertyValueDouble(
		const FString& TwinId,
		const FString& PropertyPath,
		bool& bSuccess,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get a component property value as integer. Accepts "component.property" path format.
	 *
	 * @param TwinId The twin ID
	 * @param PropertyPath The property path in "component.property" format
	 * @param bSuccess Output: true if value was found and is an integer
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return The property value as integer
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Values")
	static int64 GetComponentPropertyValueInteger(
		const FString& TwinId,
		const FString& PropertyPath,
		bool& bSuccess,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get a component property value as boolean. Accepts "component.property" path format.
	 *
	 * @param TwinId The twin ID
	 * @param PropertyPath The property path in "component.property" format
	 * @param bSuccess Output: true if value was found and is a boolean
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return The property value as boolean
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Values")
	static bool GetComponentPropertyValueBool(
		const FString& TwinId,
		const FString& PropertyPath,
		bool& bSuccess,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Category 5: Bulk Operations
	// ============================================================================

	/**
	 * Get all component properties for a twin, organized by component name.
	 *
	 * @param TwinId The twin ID
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return Map of component name to array of properties
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Bulk")
	static TMap<FString, FTTcTwinPropertyArray> GetAllComponentPropertiesForTwin(
		const FString& TwinId,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Category 6: Component Telemetry
	// ============================================================================

	/**
	 * Get all telemetry links for a component.
	 *
	 * @param TwinId The twin ID
	 * @param ComponentName The component name
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return Array of telemetry links belonging to the component
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Telemetry")
	static TArray<FTTcTwinTelemetryLinkType> GetComponentTelemetryLinks(
		const FString& TwinId,
		const FString& ComponentName,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get a specific telemetry link from a component by name.
	 *
	 * @param TwinId The twin ID
	 * @param ComponentName The component name
	 * @param TelemetryName The telemetry name
	 * @param OutLink Output telemetry link if found
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return True if the telemetry link was found
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Telemetry")
	static bool GetComponentTelemetryLinkByName(
		const FString& TwinId,
		const FString& ComponentName,
		const FString& TelemetryName,
		FTTcTwinTelemetryLinkType& OutLink,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Check if a component has a telemetry link.
	 *
	 * @param TwinId The twin ID
	 * @param ComponentName The component name
	 * @param TelemetryName The telemetry name
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return True if the telemetry link exists
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Telemetry")
	static bool HasComponentTelemetry(
		const FString& TwinId,
		const FString& ComponentName,
		const FString& TelemetryName,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get the stream name for a component telemetry. Accepts "component.telemetry" path format.
	 *
	 * @param TwinId The twin ID
	 * @param TelemetryPath The telemetry path in "component.telemetry" format (e.g., "frontLeftWheel.tirePressure")
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return The stream name, or empty string if not found
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Telemetry")
	static FString GetComponentTelemetryStreamName(
		const FString& TwinId,
		const FString& TelemetryPath,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get telemetry definitions from the component's schema interface.
	 *
	 * @param TwinId The twin ID
	 * @param ComponentName The component name
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return Array of telemetry definitions from the schema
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Telemetry")
	static TArray<FTTcDtdlTelemetryType> GetComponentTelemetryDefinitions(
		const FString& TwinId,
		const FString& ComponentName,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get all component telemetry links for a twin, organized by component name.
	 *
	 * @param TwinId The twin ID
	 * @param OptionalConnectionName Connection name override. If empty, uses the current active connection.
	 * @return Map of component name to array of telemetry links
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Components|Telemetry")
	static TMap<FString, FTTcTwinTelemetryLinkArray> GetAllComponentTelemetryForTwin(
		const FString& TwinId,
		const FString& OptionalConnectionName = TEXT(""));

private:
	/**
	 * Parse a "component.property" or "component.telemetry" path into component name and item name.
	 * @return True if the path was successfully parsed (contains a dot)
	 */
	static bool ParseComponentPath(const FString& Path, FString& OutComponentName, FString& OutItemName);
};
