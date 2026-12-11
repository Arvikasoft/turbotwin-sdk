// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Serialization/JsonSerializer.h"
#include "JsonObjectConverter.h"
#include "UtilStructsEnums.h"

DECLARE_LOG_CATEGORY_EXTERN(LogJsonHelper, Log, All);

/**
 * Namespace for common JSON helper functions.
 */
namespace JsonHelperCommon {

	/**
	  * Function to check if model file exists in directory or not.
	  * @param ModelFilePath - Path for the model file.
	  * @param Model - Model reference to check,
	  * @return true if model file found otherwise false.
	  */
	FString TURBOTWINCOMMON_API GetStringByFieldName(const FString& Json, const FString& ResultFieldName);

	/**
	  * Function to get a boolean value from JSON by field name.
	  * @param Json - The JSON string.
	  * @param ResultFieldName - The field name to retrieve the boolean value from.
	  * @return The boolean value if found, otherwise false.
	  */
	bool TURBOTWINCOMMON_API GetBoolByFieldName(const FString& Json, const FString& ResultFieldName);

	/**
	  * Function to get a string value from an object in JSON by field name.
	  * @param Json - The JSON string.
	  * @param ObjectFieldName - The field name of the object.
	  * @param ResultFieldName - The field name to retrieve the value from.
	  * @return The value as a string (an object or array as condensed JSON) if found, otherwise "Field not found!".
	  */
	FString TURBOTWINCOMMON_API GetStringFromObjectByFieldName(const FString& Json, const FString& ObjectFieldName, const FString& ResultFieldName);

	/**
	  * Function to get a string value from an array in JSON by field name and element index.
	  * @param Json - The JSON string.
	  * @param ArrayFieldName - The field name of the array.
	  * @param ElementIndex - The index of the element in the array.
	  * @param ResultFieldName - The field name to retrieve the string value from.
	  * @return The string value if found, otherwise an empty string.
	  */
	FString TURBOTWINCOMMON_API GetStringFromArrayByFieldName(const FString& Json, const FString& ArrayFieldName, int ElementIndex, const FString& ResultFieldName);

	/**
	  * Function to get a string value from JSON by key.
	  * @param Json - The JSON string.
	  * @param Key - The key to retrieve the string value from.
	  * @param Value - The output string value.
	  * @return true if the key is found and the value is retrieved successfully, otherwise false.
	  */
	bool TURBOTWINCOMMON_API GetJsonFieldFromJson(const FString& Json, const FString& Key, FString& Value);

	/**
	  * Function to get an array of string values from JSON by key.
	  * @param Json - The JSON string.
	  * @param Key - The key to retrieve the array from.
	  * @param Values - The output array of string values.
	  * @return true if the key is found and the array is retrieved successfully, otherwise false.
	  */
	bool TURBOTWINCOMMON_API GetArrayFieldFromJson(const FString& Json, const FString& Key, TArray<FString>& Values);

	/**
	  * Function to read a JSON file from disk to string content.
	  * @param FilePath - The path of the JSON file.
	  * @param Content - The output content of the JSON file.
	  * @return true if the JSON file is read successfully, otherwise false.
	  */
	bool TURBOTWINCOMMON_API ReadJsonFromFile(const FString& FilePath, FString& Content);


	/**
	  * Function to read a JSON file from disk to json object.
	  * @param FilePath - The path of the JSON file.
	  * @return The JSON setup as a shared pointer to a JSON object.
	  */
	TSharedPtr<FJsonObject> TURBOTWINCOMMON_API ReadJsonObjectFromFile(const FString& FilePath);

	/**
	  * Function to get all field names from JSON.
	  * @param Json - The JSON string.
	  * @return An array of all field names in the JSON.
	  */
	TArray<FString> TURBOTWINCOMMON_API GetAllFieldNamesFromJson(const FString& Json, bool SearchNestedJson = false);

	/*
	*  Helper function to recursively gather field names
	* @param JsonObject - Current JsonObject to get names from
	* FieldNames - An array of all field names in the JSON.
	*/
	void TURBOTWINCOMMON_API GetFieldNamesRecursive(const TSharedPtr<FJsonObject>& JsonObject, TArray<FString>& FieldNames);

	/**
	  * Function to get a JSON setup.
	  * @param Json - The JSON string.
	  * @param Success - The output parameter indicating if the JSON setup is successful.
	  * @return The JSON setup as a shared pointer to a JSON object.
	  */
	TSharedPtr<FJsonObject> TURBOTWINCOMMON_API GetJsonSetup(const FString& Json, bool& Success);

	/**
	  * Function to get a DateTime value from a UNIX timestamp in JSON by key.
	  * @param Json - The JSON string.
	  * @param Key - The key to retrieve the DateTime value from.
	  * @param Success - The output parameter indicating if the DateTime value is retrieved successfully.
	  * @return The DateTime value if found, otherwise an invalid DateTime.
	  */
	FDateTime TURBOTWINCOMMON_API GetDateTimeValueFromUnixJson(const FString& Json, const FString& Key, bool& Success);

	/**
	  * Function to get an array of string values from JSON by key.
	  * @param Json - The JSON string.
	  * @param Key - The key to retrieve the array from.
	  * @param Values - The output array of string values.
	  * @return true if the key is found and the array is retrieved successfully, otherwise false.
	  */
	bool TURBOTWINCOMMON_API GetStringArrayFieldFromJson(const FString& Json, const FString& Key, TArray<FString>& Values);

	// TODO: not required anymore ??
	// TODO: better way is to define them in cpp file directly.
	// Another way is to define them in cpp file without static in an anonymous namespace.
	static int GetIntValueFromJson(const FString& Json, const FString& Key, bool& Success);
	static bool GetBoolValueFromJson(const FString& Json, const FString& Key, bool& Success);
	static float GetFloatValueFromJson(const FString& Json, const FString& Key, bool& Success);
	static double GetDoubleValueFromJson(const FString& Json, const FString& Key, bool& Success);
	static FString GetStringValueFromJson(const FString& Json, const FString& Key, bool& Success);

	template<typename T>
	static bool GetPrimitiveByFieldName(const FString& Json, const FString& FieldName, T& OutValue)
	{
		bool Success = false;
		TSharedPtr<FJsonObject> JsonObject = GetJsonSetup(Json, Success);
		if (!Success) {
			return false;
		}

		if constexpr (std::is_same_v<T, bool>)
		{
			Success = JsonObject->TryGetBoolField(FieldName, OutValue);
		}
		else if constexpr (std::is_same_v<T, int32>)
		{
			Success = JsonObject->TryGetNumberField(FieldName, OutValue);
		}
		else if constexpr (std::is_same_v<T, float>)
		{
			Success = JsonObject->TryGetNumberField(FieldName, OutValue);
		}
		else if constexpr (std::is_same_v<T, double>)
		{
			Success = JsonObject->TryGetNumberField(FieldName, OutValue);
		}
		else if constexpr (std::is_same_v<T, FString>)
		{
			Success = JsonObject->TryGetStringField(FieldName, OutValue);
		}
		else
		{
			return false; // Unsupported type
		}
		return Success;
	}
}