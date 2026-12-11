// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Serialization/JsonSerializer.h"
#include "JsonObjectConverter.h"
#include "JsonHelperCommon.h"
#include "StructsEnums/DTDLModel.h"
#include "DTDLStructsEnums.h"

/**
 * Namespace for JSON helper functions related to DTDL (Digital Twin Definition Language).
 */
namespace JsonHelperDTDL {

	/**
	 * Retrieves the DTDL model field from the DTDL JSON.
	 *
	 * @param Json The DTDL JSON string.
	 * @param Model The output DTDL model.
	 * @return True if the DTDL model field was successfully retrieved, false otherwise.
	 */
	bool TURBOTWINCOMMON_API GetDTDLModelFieldFromDTDLJson(const FString& Json, FDTDLModel& Model);

	/**
	 * Retrieves the DTDL model field from the JSON.
	 *
	 * @param Json The JSON string.
	 * @param Model The output DTDL model.
	 * @return True if the DTDL model field was successfully retrieved, false otherwise.
	 */
	bool TURBOTWINCOMMON_API GetDTDLModelFieldFromJson(const FString& Json, FDTDLModel& Model);

	/**
	 * Retrieves the object array field from the JSON.
	 *
	 * @param Json The JSON string.
	 * @param Key The key of the object array field.
	 * @param Models The output array of DTDL models.
	 * @param Success The output flag indicating if the retrieval was successful.
	 * @param bIsBaseDTDLModel Flag indicating if the models are base DTDL models.
	 */
	void TURBOTWINCOMMON_API GetObjectArrayFieldFromJson(const FString& Json, const FString& Key, TArray<FDTDLModel>& Models, bool& Success, bool bIsBaseDTDLModel);

	/**
	 * Retrieves the relationship list from the JSON.
	 *
	 * @param Json The JSON string.
	 * @param Key The key of the relationship list.
	 * @param Relationships The output array of DTDL relationships.
	 * @param bIsOutgoing Flag indicating if the relationships are outgoing.
	 * @return True if the relationship list was successfully retrieved, false otherwise.
	 */
	bool TURBOTWINCOMMON_API GetRelationshipListFromJson(const FString& Json, const FString& Key, TArray<FDTDLRelationship>& Relationships, bool bIsOutgoing);

	/**
	 * Extracts the model name from the line.
	 *
	 * @param Line The line containing the model name.
	 * @param Success The output flag indicating if the extraction was successful.
	 * @return The extracted model name.
	 */
	FString TURBOTWINCOMMON_API ExtractModelName(const FString& Line, bool& Success);

	/**
	 * Extracts the model data from the JSON object.
	 *
	 * @param model The JSON object containing the model data.
	 * @param tData The output DTDL model.
	 * @return True if the model data was successfully extracted, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ExtractModel(const TSharedPtr<FJsonObject>& model, FDTDLModel& tData);

	/**
	 * Extracts the ID from the JSON object.
	 *
	 * @param model The JSON object containing the ID.
	 * @param tData The output DTDL model.
	 * @return True if the ID was successfully extracted, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ExtractId(const TSharedPtr<FJsonObject>& model, FDTDLModel& tData);

	/**
	 * Extracts the types from the JSON object.
	 *
	 * @param model The JSON object containing the types.
	 * @param tData The output DTDL model.
	 * @return True if the types were successfully extracted, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ExtractTypes(const TSharedPtr<FJsonObject>& model, FDTDLModel& tData);

	/**
	 * Extracts the extends from the JSON object.
	 *
	 * @param model The JSON object containing the extends.
	 * @param tData The output DTDL model.
	 * @return True if the extends were successfully extracted, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ExtractExtends(const TSharedPtr<FJsonObject>& model, FDTDLModel& tData);

	/**
	 * Extracts the contents from the field array.
	 *
	 * @param FieldArray The field array containing the contents.
	 * @param Model The output DTDL model.
	 * @return True if the contents were successfully extracted, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ExtractContents(const TArray<TSharedPtr<FJsonValue>> FieldArray, FDTDLModel& Model);

	/**
	 * Extracts the relationship from the JSON object.
	 *
	 * @param JsonObj The JSON object containing the relationship.
	 * @param Relationship The output DTDL relationship.
	 * @return True if the relationship was successfully extracted, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ExtractRelationship(const TSharedPtr<FJsonObject> JsonObj, FDTDLRelationship& Relationship);

	/**
	 * Extracts the component from the JSON object.
	 *
	 * @param JsonObj The JSON object containing the component.
	 * @param Component The output DTDL component.
	 * @return True if the component was successfully extracted, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ExtractComponent(const TSharedPtr<FJsonObject> JsonObj, FDTDLComponent& Component);

	/**
	 * Extracts the property from the JSON object.
	 *
	 * @param JsonObj The JSON object containing the property.
	 * @param Property The output DTDL property.
	 * @return True if the property was successfully extracted, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ExtractProperty(const TSharedPtr<FJsonObject> JsonObj, FDTDLProperty& Property);

	/**
	 * Extracts the telemetry from the JSON object.
	 *
	 * @param JsonObj The JSON object containing the telemetry.
	 * @param Property The output DTDL property.
	 * @return True if the telemetry was successfully extracted, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ExtractTelemetry(const TSharedPtr<FJsonObject> JsonObj, FDTDLProperty& Property);

	/**
	 * Parses the schema object.
	 *
	 * @param schemaObj The schema object to parse.
	 * @param Property The output DTDL property.
	 * @return True if the schema was successfully parsed, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ParseSchema(const TSharedPtr<FJsonObject>& schemaObj, FDTDLProperty& Property);

	/**
	 * Parses the property type object.
	 *
	 * @param obj The property type object to parse.
	 * @param Property The output DTDL property.
	 * @return True if the property type was successfully parsed, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ParsePropertyType(const TSharedPtr<FJsonObject>& obj, FDTDLProperty& Property);

	/**
	 * Parses the property name object.
	 *
	 * @param obj The property name object to parse.
	 * @param PropertyName The output property name.
	 * @return True if the property name was successfully parsed, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ParsePropertyName(const TSharedPtr<FJsonObject>& obj, FString& PropertyName);

	/**
	 * Parses the property writable object.
	 *
	 * @param obj The property writable object to parse.
	 * @param PropertyWritable The output flag indicating if the property is writable.
	 * @return True if the property writable was successfully parsed, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ParsePropertyWritable(const TSharedPtr<FJsonObject>& obj, bool& PropertyWritable);

	/**
	 * Parses the property schema object.
	 *
	 * @param obj The property schema object to parse.
	 * @param Property The output DTDL property.
	 * @return True if the property schema was successfully parsed, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ParsePropertySchema(const TSharedPtr<FJsonObject>& obj, FDTDLProperty& Property);

	/**
	 * Parses the enum schema object.
	 *
	 * @param schemaObj The enum schema object to parse.
	 * @param Property The output DTDL property.
	 * @return True if the enum schema was successfully parsed, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ParseEnumSchema(const TSharedPtr<FJsonObject>& schemaObj, FDTDLProperty& Property);

	/**
	 * Parses the map schema object.
	 *
	 * @param schemaObj The map schema object to parse.
	 * @param Property The output DTDL property.
	 * @return True if the map schema was successfully parsed, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ParseMapSchema(const TSharedPtr<FJsonObject>& schemaObj, FDTDLProperty& Property);

	/**
	 * Parses the array schema object.
	 *
	 * @param schemaObj The array schema object to parse.
	 * @param Property The output DTDL property.
	 * @return True if the array schema was successfully parsed, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ParseArraySchema(const TSharedPtr<FJsonObject>& schemaObj, FDTDLProperty& Property);

	/**
	 * Parses the display name object.
	 *
	 * @param model The model object to parse.
	 * @param DiplayNameExists The output flag indicating if the display name exists.
	 * @return The parsed display name.
	 */
	TPair<FString, FString> TURBOTWINCOMMON_API ParseDisplayName(const TSharedPtr<FJsonObject>& model, bool& DiplayNameExists);

	/**
	 * Parses the contexts object.
	 *
	 * @param model The model object to parse.
	 * @param tData The output DTDL model.
	 * @return True if the contexts were successfully parsed, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ParseContexts(const TSharedPtr<FJsonObject>& model, FDTDLModel& tData);

	/**
	 * Gets the content type from the object.
	 *
	 * @param obj The object to get the content type from.
	 * @return The content type.
	 */
	EContentType TURBOTWINCOMMON_API GetContentType(const TSharedPtr<FJsonObject> obj);

	/**
	 * Parses the JSON strings into DTDL models.
	 *
	 * @param JsonStrings The array of JSON strings.
	 * @param OutModels The output array of DTDL models.
	 * @return True if the JSON strings were successfully parsed, false otherwise.
	 */
	bool TURBOTWINCOMMON_API ParseJsonStringsToModel(TArray<FString> JsonStrings, TArray<FDTDLModel>& OutModels);

	/**
	 * Gets the inherited properties of the model.
	 *
	 * @param ModelId The ID of the model.
	 * @param ModelRef The output DTDL model.
	 */
	void TURBOTWINCOMMON_API GetModelInheritedProps(const FString& ModelId, FDTDLModel& ModelRef);

	/**
	 * Populates the inherited properties of the models.
	 *
	 * @param ModelRefs The array of DTDL models.
	 * @return True if the inherited properties were successfully populated, false otherwise.
	 */
	bool TURBOTWINCOMMON_API PopulateModelInheritedProps(TArray<FDTDLModel>& ModelRefs);

	/**
	 * Gets the inherited properties of the model recursively.
	 *
	 * @param CurrentModel The current DTDL model.
	 * @param ModelMap The map of model IDs to DTDL models.
	 * @param ExtendsMap The multimap of model IDs to extended model IDs.
	 * @param UnhandeldModels The output array of unhandled model IDs.
	 * @return True if the inherited properties were successfully retrieved, false otherwise.
	 */
	bool TURBOTWINCOMMON_API GetModelInheritedPropsRecursive(const FDTDLModel& CurrentModel, const TMap<FString, FDTDLModel*> ModelMap, const TMultiMap<FString, FString> ExtendsMap, TArray<FString>& UnhandeldModels);

	/**
	 * Converts Model to JSON text format.
	 * @param Model - Model reference to convert,
	 * @return JSON as string
	 */
	FString TURBOTWINCOMMON_API ConvertModelToJSON(const FDTDLModel Model);

	// Helper function: build a language object from a TMap<FString, FString>
	TSharedPtr<FJsonValue> TURBOTWINCOMMON_API CreateDisplayNameVal(const TMap<FString, FString>& DisplayNames);

	// Helper function: create an object describing an Enum schema
	TSharedPtr<FJsonObject> TURBOTWINCOMMON_API CreateEnumObject(const FDTDLSchema& EnumSchema);

	// Helper function: create an object describing a Map schema
	TSharedPtr<FJsonObject> TURBOTWINCOMMON_API CreateMapObject(const FDTDLSchema& MapSchema);

	// Helper function: create an object describing an Array schema
	TSharedPtr<FJsonObject> TURBOTWINCOMMON_API CreateArrayObject(const FDTDLSchema& ArraySchema);

	// Decide how to handle the 'schema' property based on ESchemaType
	void TURBOTWINCOMMON_API SetSchemaField(const FDTDLProperty& Prop, TSharedPtr<FJsonObject> JsonObj);

	// Build a JSON object for a Property/Telemetry/Geospatial (they share the same struct)
	TSharedPtr<FJsonObject> TURBOTWINCOMMON_API BuildPropertyObject(const FDTDLProperty& Prop);

	// Build a JSON object for a Relationship
	TSharedPtr<FJsonObject> TURBOTWINCOMMON_API BuildRelationshipObject(const FDTDLRelationship& Rel);

	// Build a JSON object for a Component
	TSharedPtr<FJsonObject> TURBOTWINCOMMON_API BuildComponentObject(const FDTDLComponent& Comp);

	/**
	 * Getting relationship property by it's name.
	 * @param Json - Json string to get property from.
	 * @param PropertyName - Property name to read.
	 * @return FString value.
	 */
	FString TURBOTWINCOMMON_API GetRelationshipPropertyStringByName(const FString& Json, const FString& PropertyName);
}