// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Helpers/HelperTypes.h"
#include "Helpers/STDBHelperUtilities.h"
#include "ModuleBindings/Types/TTcDtdlInheritanceChainType.g.h"
#include "DtdlHelperFunctionLibrary.generated.h"

/**
 * Blueprint function library for DTDL inheritance chain queries.
 *
 * Provides O(1) lookups for model compatibility and efficient queries for
 * inherited properties, telemetry, relationships, and components using the
 * materialized inheritance chain tables (dtdl_extends and dtdl_inheritance_chain).
 */
UCLASS()
class STDBINTEGRATION_API UDtdlHelperFunctionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// ============================================================================
	// Core Inheritance Functions
	// ============================================================================

	/**
	 * Check if a model is compatible with a required interface.
	 * Uses O(1) lookup via the child_ancestor_key unique index.
	 * A model is compatible if it equals or extends the required interface.
	 *
	 * @param ChildDtmi The model DTMI to check
	 * @param RequiredDtmi The required interface DTMI
	 * @param OptionalConnectionName Connection name override. If empty, uses the current
	 *                       active connection from STDBBackendSubsystem.
	 * @return True if ChildDtmi equals or extends RequiredDtmi
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static bool IsModelCompatibleWith(
		const FString& ChildDtmi,
		const FString& RequiredDtmi,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get all ancestors for a model (including itself at depth 0).
	 * Returns DTMIs sorted by depth (closest ancestors first).
	 *
	 * @param Dtmi The model DTMI to query
	 * @param OptionalConnectionName Connection name override. If empty, uses the current
	 *                       active connection from STDBBackendSubsystem.
	 * @return Array of ancestor DTMIs sorted by depth
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static TArray<FString> GetModelAncestors(
		const FString& Dtmi,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get only the direct parents of a model (depth = 1).
	 * For single inheritance models, returns 0-1 results.
	 * For multiple inheritance models, returns all direct parents.
	 *
	 * @param Dtmi The model DTMI to query
	 * @param OptionalConnectionName Connection name override. If empty, uses the current
	 *                       active connection from STDBBackendSubsystem.
	 * @return Array of direct parent DTMIs
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static TArray<FString> GetDirectParents(
		const FString& Dtmi,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get all models that extend a given interface (reverse lookup).
	 * Useful for finding all twins compatible with a base interface.
	 *
	 * @param AncestorDtmi The ancestor DTMI to find descendants of
	 * @param OptionalConnectionName Connection name override. If empty, uses the current
	 *                       active connection from STDBBackendSubsystem.
	 * @return Array of descendant DTMIs (excluding the ancestor itself)
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static TArray<FString> GetModelDescendants(
		const FString& AncestorDtmi,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Property Functions
	// ============================================================================

	/**
	 * Get all properties available for a model.
	 *
	 * @param Dtmi The model DTMI to query
	 * @param bIncludeAncestors If true, includes inherited properties from ancestors (default: true)
	 * @param OptionalConnectionName Connection name override. If empty, uses the current
	 *                       active connection from STDBBackendSubsystem.
	 * @return Array of property definitions
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static TArray<FTTcDtdlPropertyType> GetAllPropertiesForModel(
		const FString& Dtmi,
		bool bIncludeAncestors = true,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Check if a property exists on a model.
	 *
	 * @param Dtmi The model DTMI to check
	 * @param PropertyName The property name to look for
	 * @param bIncludeAncestors If true, also checks ancestor models (default: true)
	 * @param OptionalConnectionName Connection name override. If empty, uses the current
	 *                       active connection from STDBBackendSubsystem.
	 * @return True if the property exists
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static bool ModelHasProperty(
		const FString& Dtmi,
		const FString& PropertyName,
		bool bIncludeAncestors = true,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Telemetry Functions
	// ============================================================================

	/**
	 * Get all telemetry definitions available for a model.
	 *
	 * @param Dtmi The model DTMI to query
	 * @param bIncludeAncestors If true, includes inherited telemetry from ancestors (default: true)
	 * @param OptionalConnectionName Connection name override. If empty, uses the current
	 *                       active connection from STDBBackendSubsystem.
	 * @return Array of telemetry definitions
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static TArray<FTTcDtdlTelemetryType> GetAllTelemetryForModel(
		const FString& Dtmi,
		bool bIncludeAncestors = true,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Check if a telemetry definition exists on a model.
	 *
	 * @param Dtmi The model DTMI to check
	 * @param TelemetryName The telemetry name to look for
	 * @param bIncludeAncestors If true, also checks ancestor models (default: true)
	 * @param OptionalConnectionName Connection name override. If empty, uses the current
	 *                       active connection from STDBBackendSubsystem.
	 * @return True if the telemetry exists
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static bool ModelHasTelemetry(
		const FString& Dtmi,
		const FString& TelemetryName,
		bool bIncludeAncestors = true,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Relationship Functions
	// ============================================================================

	/**
	 * Get all relationship definitions available for a model.
	 *
	 * @param Dtmi The model DTMI to query
	 * @param bIncludeAncestors If true, includes inherited relationships from ancestors (default: true)
	 * @param OptionalConnectionName Connection name override. If empty, uses the current
	 *                       active connection from STDBBackendSubsystem.
	 * @return Array of relationship definitions
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static TArray<FTTcDtdlRelationshipType> GetAllRelationshipsForModel(
		const FString& Dtmi,
		bool bIncludeAncestors = true,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Check if a relationship definition exists on a model.
	 *
	 * @param Dtmi The model DTMI to check
	 * @param RelationshipName The relationship name to look for
	 * @param bIncludeAncestors If true, also checks ancestor models (default: true)
	 * @param OptionalConnectionName Connection name override. If empty, uses the current
	 *                       active connection from STDBBackendSubsystem.
	 * @return True if the relationship exists
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static bool ModelHasRelationship(
		const FString& Dtmi,
		const FString& RelationshipName,
		bool bIncludeAncestors = true,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Component Functions
	// ============================================================================

	/**
	 * Get all component definitions available for a model.
	 *
	 * @param Dtmi The model DTMI to query
	 * @param bIncludeAncestors If true, includes inherited components from ancestors (default: true)
	 * @param OptionalConnectionName Connection name override. If empty, uses the current
	 *                       active connection from STDBBackendSubsystem.
	 * @return Array of component definitions
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static TArray<FTTcDtdlComponentType> GetAllComponentsForModel(
		const FString& Dtmi,
		bool bIncludeAncestors = true,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Check if a component definition exists on a model.
	 *
	 * @param Dtmi The model DTMI to check
	 * @param ComponentName The component name to look for
	 * @param bIncludeAncestors If true, also checks ancestor models (default: true)
	 * @param OptionalConnectionName Connection name override. If empty, uses the current
	 *                       active connection from STDBBackendSubsystem.
	 * @return True if the component exists
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static bool ModelHasComponent(
		const FString& Dtmi,
		const FString& ComponentName,
		bool bIncludeAncestors = true,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Property With Source Functions
	// ============================================================================

	/**
	 * Get a specific property with its source information.
	 * Returns the property along with which ancestor defines it.
	 *
	 * @param Dtmi The model DTMI to query
	 * @param PropertyName The property name to look for
	 * @param bIncludeAncestors If true, also searches ancestor models (default: true)
	 * @param OutPropertyWithSource Output property with source info
	 * @param OptionalConnectionName Connection name override
	 * @return True if the property was found
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static bool GetPropertyWithSource(
		const FString& Dtmi,
		const FString& PropertyName,
		bool bIncludeAncestors,
		FPropertyWithSource& OutPropertyWithSource,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get all properties with their source information.
	 * Each property includes which ancestor defines it and the depth.
	 *
	 * @param Dtmi The model DTMI to query
	 * @param bIncludeAncestors If true, includes inherited properties (default: true)
	 * @param OptionalConnectionName Connection name override
	 * @return Array of properties with source information
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static TArray<FPropertyWithSource> GetAllPropertiesWithSources(
		const FString& Dtmi,
		bool bIncludeAncestors = true,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Telemetry With Source Functions
	// ============================================================================

	/**
	 * Get a specific telemetry with its source information.
	 * Returns the telemetry along with which ancestor defines it.
	 *
	 * @param Dtmi The model DTMI to query
	 * @param TelemetryName The telemetry name to look for
	 * @param bIncludeAncestors If true, also searches ancestor models (default: true)
	 * @param OutTelemetryWithSource Output telemetry with source info
	 * @param OptionalConnectionName Connection name override
	 * @return True if the telemetry was found
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static bool GetTelemetryWithSource(
		const FString& Dtmi,
		const FString& TelemetryName,
		bool bIncludeAncestors,
		FTelemetryWithSource& OutTelemetryWithSource,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get all telemetry with their source information.
	 * Each telemetry includes which ancestor defines it and the depth.
	 *
	 * @param Dtmi The model DTMI to query
	 * @param bIncludeAncestors If true, includes inherited telemetry (default: true)
	 * @param OptionalConnectionName Connection name override
	 * @return Array of telemetry with source information
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static TArray<FTelemetryWithSource> GetAllTelemetryWithSources(
		const FString& Dtmi,
		bool bIncludeAncestors = true,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Relationship With Source Functions
	// ============================================================================

	/**
	 * Get a specific relationship with its source information.
	 * Returns the relationship along with which ancestor defines it.
	 *
	 * @param Dtmi The model DTMI to query
	 * @param RelationshipName The relationship name to look for
	 * @param bIncludeAncestors If true, also searches ancestor models (default: true)
	 * @param OutRelationshipWithSource Output relationship with source info
	 * @param OptionalConnectionName Connection name override
	 * @return True if the relationship was found
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static bool GetRelationshipWithSource(
		const FString& Dtmi,
		const FString& RelationshipName,
		bool bIncludeAncestors,
		FRelationshipWithSource& OutRelationshipWithSource,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get all relationships with their source information.
	 * Each relationship includes which ancestor defines it and the depth.
	 *
	 * @param Dtmi The model DTMI to query
	 * @param bIncludeAncestors If true, includes inherited relationships (default: true)
	 * @param OptionalConnectionName Connection name override
	 * @return Array of relationships with source information
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static TArray<FRelationshipWithSource> GetAllRelationshipsWithSources(
		const FString& Dtmi,
		bool bIncludeAncestors = true,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Component With Source Functions
	// ============================================================================

	/**
	 * Get a specific component with its source information.
	 * Returns the component along with which ancestor defines it.
	 *
	 * @param Dtmi The model DTMI to query
	 * @param ComponentName The component name to look for
	 * @param bIncludeAncestors If true, also searches ancestor models (default: true)
	 * @param OutComponentWithSource Output component with source info
	 * @param OptionalConnectionName Connection name override
	 * @return True if the component was found
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static bool GetComponentWithSource(
		const FString& Dtmi,
		const FString& ComponentName,
		bool bIncludeAncestors,
		FComponentWithSource& OutComponentWithSource,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get all components with their source information.
	 * Each component includes which ancestor defines it and the depth.
	 *
	 * @param Dtmi The model DTMI to query
	 * @param bIncludeAncestors If true, includes inherited components (default: true)
	 * @param OptionalConnectionName Connection name override
	 * @return Array of components with source information
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static TArray<FComponentWithSource> GetAllComponentsWithSources(
		const FString& Dtmi,
		bool bIncludeAncestors = true,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Filtering and Validation Functions
	// ============================================================================

	/**
	 * Filter an array of DTMIs to only those compatible with a required interface.
	 * Useful for filtering twin results by model compatibility.
	 *
	 * @param Dtmis Array of DTMIs to filter
	 * @param RequiredDtmi The required interface DTMI
	 * @param OptionalConnectionName Connection name override
	 * @return Array of DTMIs that are compatible with RequiredDtmi
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static TArray<FString> FilterModelsCompatibleWith(
		const TArray<FString>& Dtmis,
		const FString& RequiredDtmi,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Find the closest common ancestor of two models.
	 * Returns empty string if no common ancestor exists.
	 *
	 * @param Dtmi1 First model DTMI
	 * @param Dtmi2 Second model DTMI
	 * @param OptionalConnectionName Connection name override
	 * @return The closest common ancestor DTMI, or empty if none
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static FString GetClosestCommonAncestor(
		const FString& Dtmi1,
		const FString& Dtmi2,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Validate that a set of property names are valid for a model.
	 * Returns property names that don't exist on the model or its ancestors.
	 *
	 * @param Dtmi The model DTMI to validate against
	 * @param PropertyNames Array of property names to validate
	 * @param OptionalConnectionName Connection name override
	 * @return Array of invalid property names (empty if all valid)
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static TArray<FString> ValidateTwinProperties(
		const FString& Dtmi,
		const TArray<FString>& PropertyNames,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Hierarchy Visualization Functions
	// ============================================================================

	/**
	 * Get the maximum inheritance depth for a model.
	 * Returns 0 for root models with no ancestors.
	 *
	 * @param Dtmi The model DTMI to query
	 * @param OptionalConnectionName Connection name override
	 * @return Maximum depth to any root ancestor
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static int32 GetAncestorDepth(
		const FString& Dtmi,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get the maximum descendant depth for a model.
	 * Returns 0 for leaf models with no descendants.
	 *
	 * @param AncestorDtmi The model DTMI to query
	 * @param OptionalConnectionName Connection name override
	 * @return Maximum depth to any leaf descendant
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static int32 GetDescendantsDepth(
		const FString& AncestorDtmi,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get all root ancestors (models with no parents) for a model.
	 *
	 * @param Dtmi The model DTMI to query
	 * @param OptionalConnectionName Connection name override
	 * @return Array of root ancestor DTMIs
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static TArray<FString> GetRootAncestors(
		const FString& Dtmi,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get all root models in the system (models that don't extend any other model).
	 * These are the top-level base interfaces in the DTDL hierarchy.
	 *
	 * @param OptionalConnectionName Connection name override
	 * @return Array of root model DTMIs
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static TArray<FString> GetAllRootModels(
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Build an inheritance tree structure for visualization.
	 * Returns a flat array of nodes with parent-child relationships.
	 * The tree is built from a root ancestor down to all descendants.
	 *
	 * @param RootDtmi The root DTMI to start the tree from
	 * @param OptionalConnectionName Connection name override
	 * @return Array of tree nodes with hierarchy information
	 */
	UFUNCTION(BlueprintCallable, Category = "DTDL|Inheritance")
	static TArray<FInheritanceTreeNode> BuildInheritanceTree(
		const FString& RootDtmi,
		const FString& OptionalConnectionName = TEXT(""));

private:
	/**
	 * Internal helper to get DTMIs to query based on include ancestors flag.
	 *
	 * @param Dtmi The model DTMI
	 * @param bIncludeAncestors Whether to include ancestors
	 * @param OptionalConnectionName Connection name override. If empty, uses the current
	 *                       active connection from STDBBackendSubsystem.
	 * @return Array of DTMIs to query (just the model, or model + ancestors)
	 */
	static TArray<FString> GetDtmisToQuery(
		const FString& Dtmi,
		bool bIncludeAncestors,
		const FString& OptionalConnectionName = TEXT(""));
};
