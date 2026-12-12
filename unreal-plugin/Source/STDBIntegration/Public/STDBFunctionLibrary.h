// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Helpers/DtdlHelperFunctionLibrary.h"
#include "StructsEnums/STDBTypeHolder.h"
#include "StructsEnum/STDBEnums.h"
#include "ModuleBindings/Types/TTcDigitalTwinType.g.h"
#include "ModuleBindings/Types/TTcDtdlInterfaceType.g.h"
#include "ModuleBindings/Types/TTcDtdlPropertyType.g.h"
#include "ModuleBindings/Types/TTcDtdlTelemetryType.g.h"
#include "ModuleBindings/Types/TTcDtdlRelationshipType.g.h"
#include "ModuleBindings/Types/TTcDtdlComponentType.g.h"
#include "ModuleBindings/Types/TTcMapValueType.g.h"
#include "ModuleBindings/Types/TTcArrayValueType.g.h"
#include "ModuleBindings/Types/TTcComplexValueType.g.h"
#include "ModuleBindings/Types/TTcEnumValueType.g.h"
#include "ModuleBindings/Types/TTcLocationModeType.g.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "STDBFunctionLibrary.generated.h"


UCLASS()
class STDBINTEGRATION_API USTDBFunctionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:

    /**
     * Helper function to get dtmi for the twin
     *
     * @param TwinId The twin ID to look up.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return Dtmi property from client cache
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static FString GetTwinDtmi(const FString& TwinId, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Gets the display-name property value for a twin from the Spacetime cache.
     * Tries each candidate from GetDisplayNamePropertyCandidates() in priority order.
     * @param TwinId The twin ID to look up.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return The display name value, or empty string if not found.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static FString GetTwinDisplayName(const FString& TwinId, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief String property names that may hold a twin's display name, in priority order:
     * the project-configured property (system_config key "display_name_property") if set,
     * then "displayName", then "name". Projects name their label property differently, so
     * clients must resolve through this list instead of hardcoding "displayName".
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static TArray<FString> GetDisplayNamePropertyCandidates(const FString& OptionalConnectionName = TEXT(""));

    /**
     * Helper function to get metadata for the twin
     *
     * @param TwinId The twin ID to look up.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return FVector metadata from client cache
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static FVector GetTwinMetadataLocation(const FString& TwinId, const FString& OptionalConnectionName = TEXT(""));

    /**
     * Helper function to get orientation for a static twin from metadata.
     *
     * @param TwinId The twin ID to look up.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return FRotator with Yaw/Pitch/Roll from TurboTwinMetadata (zero if not set or not Static)
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static FRotator GetTwinMetadataOrientation(const FString& TwinId, const FString& OptionalConnectionName = TEXT(""));

    /**
     * Helper function to get twin properties
     *
     * @param TwinId Fstring twin id
     * @param ParentDtmi The DTMI of the twin's model.
     * @param OutPropertiesCollection The property collection to populate.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @param ComponentName Empty = the twin's own (direct) properties. Set = the properties of
     *                       that component instance on the twin; ParentDtmi is then the component's
     *                       schema DTMI. Value rows are matched by scope, so a component property
     *                       never picks up a same-named direct property's value.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static void GetTwinPrimitiveProperties(const FString& TwinId, const FString& ParentDtmi, FSTDBTypeHolder& OutPropertiesCollection, const FString& OptionalConnectionName = TEXT(""), const FString& ComponentName = TEXT(""));

    /**
     * What GetTwinPrimitiveProperties loads for an array property: the saved array, or an empty array of
     * the schema's element type when nothing usable is saved (no value, a non-array value, or the stale
     * empty String array older builds wrote on a non-String schema).
     */
    static FTTcArrayValueType ArrayValueFor(ETTcPrimitiveSchemaTypeType ElementType, const FTTcComplexValueType* Saved);

    /**
     * Helper function to get all relationships (incoming and outgoing) for a twin
     *
     * @param TwinId Fstring twin id
     * @param OutRelationships An array of FTTcTwinRelationshipInstanceType to return
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static void GetTwinRelationships(const FString& TwinId, TArray<FTTcTwinRelationshipInstanceType>& OutRelationships, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Iterates over all loaded UObjects, checks for ITurboTwinListener interface, and executes OnTwinDragCancelled.
     * This is the global broadcast function.
     * @param TwinData The data payload for the twin event.
     */
    UFUNCTION(BlueprintCallable, Category = "STDB|TwinInterface", meta = (CompactNodeTitle = "Broadcast To All Objects"))
    static void BroadcastTwinDragCancelled(UObject* WorldContextObject, const FTTcDtdlInterfaceType& Modeldata);

    /**
     * @brief Retrieves the geographic origin of the project.
     * This function queries the project's stored georeferencing location (LLH).
     * @param Latitude Output: The project's central latitude (WGS84).
     * @param Longitude Output: The project's central longitude (WGS84).
     * @param Altitude Output: The project's central altitude/height (meters).
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool GetProjectGeoLocation(double& Latitude, double& Longitude, double& Altitude, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Mean geo-location of every placed Static twin in the cache: the twin-derived
     * project origin used when no project location is configured. Same rule as the Bevy
     * viewer (spatial_source twin_derived_origin), so both clients anchor at the same point.
     * @param Latitude Output: mean latitude (WGS84 degrees).
     * @param Longitude Output: mean longitude (WGS84 degrees).
     * @param Altitude Output: mean elevation (meters).
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return false when no Static twin has a twin_position row yet.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool GetStaticTwinMeanGeoLocation(double& Latitude, double& Longitude, double& Altitude, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Returns the referenced twin id when the project location is in TwinReference mode.
     * @param OutTwinId Output: the configured reference twin id (only set when this returns true).
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return true if ProjectConfig.ProjectLocation is TwinReference, false otherwise.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool GetProjectLocationReferenceTwinId(FString& OutTwinId, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Retrieves all available DTDL interfaces.
     * This function queries the database. It returns the complete list of all models.
     * @param OutModels Array populated with all model definitions.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static void GetSTDBModels(TArray<FTTcDtdlInterfaceType>& OutModels, const FString& OptionalConnectionName = TEXT(""));

    // ==================================================================================
    // Twin Query Functions
    // ==================================================================================

    /**
     * @brief Retrieves all digital twins from the Spacetime cache.
     * @param OutTwins Array populated with all twin definitions.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static void GetAllTwins(TArray<FTTcDigitalTwinType>& OutTwins, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Retrieves a digital twin by its ID.
     * @param TwinId The ID of the twin to retrieve.
     * @param OutTwin The twin data if found.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the twin was found, false otherwise.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool GetTwinById(const FString& TwinId, FTTcDigitalTwinType& OutTwin, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Retrieves all digital twins of a specific model type.
     * @param ModelDtmi The DTMI of the model to filter by.
     * @param OutTwins Array populated with twins of the specified model type.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static void GetTwinsByModelId(const FString& ModelDtmi, TArray<FTTcDigitalTwinType>& OutTwins, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Retrieves DTDL models by parent ID.
     * This function queries models that inherit from a specific parent DTMI.
     * @param Dtmi The DTMI of the model to retrieve.
     * @param OutModel The model definition if found.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static void GetSTDBModelByDtmi(const FString& Dtmi, FTTcDtdlInterfaceType& OutModel, const FString& OptionalConnectionName = TEXT(""));

    /**
     * DEPRECATED: Use UDtdlHelperFunctionLibrary::GetAllTelemetryWithSources instead.
     * @brief Retrieves all telemetry definitions for a DTDL model.
     * This function will be removed in a future release.
     * @param ParentDtmi The DTMI of the model whose telemetry should be retrieved.
     * @param LocalTelemetry Array populated with telemetry defined on this model.
     * @param InheritedTelemetry Array populated with telemetry inherited from ancestors.
     * @param bFirstStep Internal recursion flag (ignored, kept for backward compatibility).
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB", meta = (DeprecatedFunction,
        DeprecationMessage = "Use UDtdlHelperFunctionLibrary::GetAllTelemetryWithSources instead"))
    static void GetSTDBModelTelemetry(
        const FString& ParentDtmi,
        TArray<FTTcDtdlTelemetryType>& LocalTelemetry,
        TArray<FTTcDtdlTelemetryType>& InheritedTelemetry,
        bool bFirstStep = true,
        const FString& OptionalConnectionName = TEXT("")
    );

    /**
     * DEPRECATED: Use UDtdlHelperFunctionLibrary::GetAllRelationshipsWithSources instead.
     * @brief Retrieves all relationship definitions for a DTDL model.
     * This function will be removed in a future release.
     * @param ParentDtmi The DTMI of the model whose relationships should be retrieved.
     * @param LocalRelationships Array populated with relationships defined on this model.
     * @param InheritedRelationships Array populated with relationships inherited from ancestors.
     * @param bFirstStep Internal recursion flag (ignored, kept for backward compatibility).
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB", meta = (DeprecatedFunction,
        DeprecationMessage = "Use UDtdlHelperFunctionLibrary::GetAllRelationshipsWithSources instead"))
    static void GetSTDBModelRelationships(
        const FString& ParentDtmi,
        TArray<FTTcDtdlRelationshipType>& LocalRelationships,
        TArray<FTTcDtdlRelationshipType>& InheritedRelationships,
        bool bFirstStep = true,
        const FString& OptionalConnectionName = TEXT("")
    );

    /**
     * DEPRECATED: Use UDtdlHelperFunctionLibrary::GetAllComponentsWithSources instead.
     * @brief Retrieves all component definitions for a DTDL model.
     * This function will be removed in a future release.
     * @param ParentDtmi The DTMI of the model whose components should be retrieved.
     * @param LocalComponents Array populated with components defined on this model.
     * @param InheritedComponents Array populated with components inherited from ancestors.
     * @param bFirstStep Internal recursion flag (ignored, kept for backward compatibility).
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB", meta = (DeprecatedFunction,
        DeprecationMessage = "Use UDtdlHelperFunctionLibrary::GetAllComponentsWithSources instead"))
    static void GetSTDBModelComponents(
        const FString& ParentDtmi,
        TArray<FTTcDtdlComponentType>& LocalComponents,
        TArray<FTTcDtdlComponentType>& InheritedComponents,
        bool bFirstStep = true,
        const FString& OptionalConnectionName = TEXT("")
    );

    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool AddSTDBModel(const FTTcDtdlModelType& Model, const FString& OptionalConnectionName = TEXT(""));

    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateSTDBModel(const FTTcDtdlModelType& Model, const FString& OptionalConnectionName = TEXT(""));

    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool DeleteSTDBModel(const FTTcDtdlInterfaceType& Model, const bool bCascade, const FString& OptionalConnectionName = TEXT(""));

	/** Helpers for Primitive Type conversions
     *====================================================================================
     * @brief Converts a string name (e.g., "String", "Int32") into a FTTcSchemaValueType
     * representing the Primitive schema type.
     * @param TypeName The string representation of the primitive type (e.g., "String").
     * @param OutSchemaValue The resulting FTTcSchemaValueType if successful.
     * @return True if the string was successfully converted and the schema value was set.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|TTcSchemaValue", meta = (DisplayName = "Primitive Type From String"))
    static bool PrimitiveTypeFromString(const FString& TypeName, FTTcSchemaValueType& OutSchemaValue);

    /**
     * @brief Converts an FTTcSchemaValueType (primitive type) into its string name (e.g., "String").
     * @param InSchemaValue The FTTcSchemaValueType instance containing the primitive type.
     * @param OutTypeName The resulting short string name of the primitive type.
     * @return True if the conversion was successful (i.e., the schema value holds a primitive type).
     */
    UFUNCTION(BlueprintPure, Category = "SpacetimeDB|TTcSchemaValue", meta = (DisplayName = "Primitive Type To String"))
    static bool PrimitiveTypeToString(const FTTcSchemaValueType& InSchemaValue, FString& OutTypeName);

    /**
     * @brief Gets the user-friendly string name of the primary schema type held by this value.
     * @param InSchemaValue The FTTcSchemaValueType instance to inspect.
     * @return The short string name of the contained type (e.g., "Primitive", "Object", "Map").
     */
    UFUNCTION(BlueprintPure, Category = "SpacetimeDB|TTcSchemaValue", meta = (DisplayName = "Get Schema Type Name"))
    static FString GetSchemaTypeName(const FTTcSchemaValueType& InSchemaValue);

    /**
     * @brief Extracts the primitive schema type enum from a FTTcSchemaValueType.
     * @param InSchemaValue The FTTcSchemaValueType instance to inspect.
     * @return The primitive schema type enum, or String as default if not a primitive type.
     */
    UFUNCTION(BlueprintPure, Category = "SpacetimeDB|TTcSchemaValue", meta = (DisplayName = "Get Primitive Schema Type From Schema"))
    static ETTcPrimitiveSchemaTypeType GetPrimitiveSchemaTypeFromSchema(const FTTcSchemaValueType& InSchemaValue);
    /** =================================================================================== */

    /**
    * @brief Gets the schema types for a specific schema category.
    * @param InSchemaType The schema category to retrieve types for.
    * @return An array of schema type names belonging to the specified category.
    */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "SpacetimeDB", meta = (DisplayName = "Get Schema Types"))
    static TArray<FString> GetSchemaTypes(enum STDBSchemaType InSchemaType);

	/**
    * @brief Gets the primitive schema types.
    * @return An array of primitive schema type names.
    */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "SpacetimeDB", meta = (DisplayName = "Get Primitive Schema Types"))
    static TArray<FString> GetPrimitiveSchemaTypes();

	/**
    * @brief Gets the complex schema types.
    * @return An array of complex schema type names.
    */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "SpacetimeDB", meta = (DisplayName = "Get Complex Schema Types"))
    static TArray<FString> GetComplexSchemaTypes();

	/**
    * @brief Gets all schema types.
    * @return An array of all schema type names.
    */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "SpacetimeDB", meta = (DisplayName = "Get All Schema Types"))
    static TArray<FString> GetAllSchemaTypes();

    // ==================================================================================
    // Twin Update Functions
    // ==================================================================================

    /**
     * @brief Updates the static location (coordinates) of a twin.
     * @param TwinId The ID of the twin to update.
     * @param Latitude The new latitude coordinate.
     * @param Longitude The new longitude coordinate.
     * @param Elevation The new elevation/altitude.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinLocation(const FString& TwinId, double Latitude, double Longitude, double Elevation, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Updates the location mode of a twin (Static, Dynamic, None).
     * @param TwinId The ID of the twin to update.
     * @param NewMode The new location mode.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinLocationMode(const FString& TwinId, ETTcLocationModeType NewMode, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Updates the dynamic location stream name for a twin.
     * Used when the twin's location mode is Dynamic to specify which telemetry stream provides position data.
     * @param TwinId The ID of the twin to update.
     * @param StreamName The name of the telemetry stream.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinDynamicLocationStreamName(const FString& TwinId, const FString& StreamName, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Updates all primitive properties for a twin from an FSTDBTypeHolder.
     * Iterates through all property types in the holder and calls appropriate update reducers.
     * @param TwinId The ID of the twin to update.
     * @param Properties The property values to save.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @param ComponentName Set to save the holder as that component instance's properties: names
     *                       are sent as the server content path "<component>.<property>".
     * @return True if all updates were successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinProperties(const FString& TwinId, const FSTDBTypeHolder& Properties, const FString& OptionalConnectionName = TEXT(""), const FString& ComponentName = TEXT(""));

    /**
     * @brief Updates a single string property on a twin.
     * @param TwinId The ID of the twin to update.
     * @param PropertyName The name of the property to update.
     * @param Value The new value for the property.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinPropertyString(const FString& TwinId, const FString& PropertyName, const FString& Value, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Updates a single integer property on a twin.
     * @param TwinId The ID of the twin to update.
     * @param PropertyName The name of the property to update.
     * @param Value The new value for the property.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinPropertyInteger(const FString& TwinId, const FString& PropertyName, int32 Value, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Updates a single double property on a twin.
     * @param TwinId The ID of the twin to update.
     * @param PropertyName The name of the property to update.
     * @param Value The new value for the property.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinPropertyDouble(const FString& TwinId, const FString& PropertyName, double Value, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Updates a single float property on a twin.
     * @param TwinId The ID of the twin to update.
     * @param PropertyName The name of the property to update.
     * @param Value The new value for the property.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinPropertyFloat(const FString& TwinId, const FString& PropertyName, float Value, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Updates a single boolean property on a twin.
     * @param TwinId The ID of the twin to update.
     * @param PropertyName The name of the property to update.
     * @param Value The new value for the property.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinPropertyBoolean(const FString& TwinId, const FString& PropertyName, bool Value, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Updates a map property on a twin.
     * @param TwinId The ID of the twin to update.
     * @param PropertyName The name of the map property to update.
     * @param MapData The complete map data to set.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinPropertyMap(const FString& TwinId, const FString& PropertyName, const FTTcMapValueType& MapData, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Updates an array property on a twin.
     * @param TwinId The ID of the twin to update.
     * @param PropertyName The name of the array property to update.
     * @param ArrayData The complete array data to set.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinPropertyArray(const FString& TwinId, const FString& PropertyName, const FTTcArrayValueType& ArrayData, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Updates an enum property on a twin.
     * @param TwinId The ID of the twin to update.
     * @param PropertyName The name of the enum property to update.
     * @param EnumValue The selected enum value to set.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinPropertyEnum(const FString& TwinId, const FString& PropertyName, const FTTcEnumValueType& EnumValue, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Updates a DateTime property on a twin from an ISO 8601 string.
     * @param TwinId The ID of the twin to update.
     * @param PropertyName The name of the property to update.
     * @param Iso8601String The ISO 8601 formatted string (e.g., "2024-01-15T10:30:00.000000Z").
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinPropertyDateTime(const FString& TwinId, const FString& PropertyName, const FString& Iso8601String, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Updates a Date property on a twin from an ISO 8601 string.
     * @param TwinId The ID of the twin to update.
     * @param PropertyName The name of the property to update.
     * @param Iso8601String The ISO 8601 formatted date string.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinPropertyDate(const FString& TwinId, const FString& PropertyName, const FString& Iso8601String, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Updates a Time property on a twin from an ISO 8601 string.
     * @param TwinId The ID of the twin to update.
     * @param PropertyName The name of the property to update.
     * @param Iso8601String The ISO 8601 formatted time string.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinPropertyTime(const FString& TwinId, const FString& PropertyName, const FString& Iso8601String, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Updates a Duration property on a twin from a duration string.
     * @param TwinId The ID of the twin to update.
     * @param PropertyName The name of the property to update.
     * @param DurationString The duration string (format: "d.hh:mm:ss.ffffff").
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinPropertyDuration(const FString& TwinId, const FString& PropertyName, const FString& DurationString, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Updates a Byte (int8) property on a twin.
     * @param TwinId The ID of the twin to update.
     * @param PropertyName The name of the property to update.
     * @param Value The byte value (-128 to 127).
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinPropertyByte(const FString& TwinId, const FString& PropertyName, int32 Value, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Updates a Bytes (byte array) property on a twin from a hex string.
     * @param TwinId The ID of the twin to update.
     * @param PropertyName The name of the property to update.
     * @param HexString The hex string representation (e.g., "DEADBEEF").
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinPropertyBytes(const FString& TwinId, const FString& PropertyName, const FString& HexString, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Updates a UUID property on a twin.
     * @param TwinId The ID of the twin to update.
     * @param PropertyName The name of the property to update.
     * @param UuidString The UUID string in GUID format (e.g., "A1B2C3D4-E5F6-7890-ABCD-EF1234567890").
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the update was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool UpdateTwinPropertyUuid(const FString& TwinId, const FString& PropertyName, const FString& UuidString, const FString& OptionalConnectionName = TEXT(""));

    /**
     * @brief Creates a new twin with metadata (location).
     * @param TwinId The ID for the new twin.
     * @param ModelDtmi The DTMI of the model for this twin.
     * @param Latitude Geographic latitude.
     * @param Longitude Geographic longitude.
     * @param Elevation Geographic elevation.
     * @param LocationMode The location mode (Static, Dynamic, None). Defaults to Static.
     * @param StreamName The telemetry stream name (for Dynamic mode). Defaults to empty.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the creation was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool CreateTwinWithMetadata(const FString& TwinId, const FString& ModelDtmi, double Latitude, double Longitude, double Elevation, ETTcLocationModeType LocationMode = ETTcLocationModeType::Static, const FString& StreamName = TEXT(""), const FString& OptionalConnectionName = TEXT(""));

    /**
     * Deletes a digital twin from Spacetime.
     * This calls the DeleteTwin reducer which removes the twin and all associated data.
     *
     * @param TwinId The ID of the twin to delete.
     * @param OptionalConnectionName Connection name override. If empty, uses the current
     *                       active connection from STDBBackendSubsystem.
     * @return True if the deletion was successfully submitted.
     */
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    static bool DeleteTwinFromSTDB(const FString& TwinId, const FString& OptionalConnectionName = TEXT(""));

};
