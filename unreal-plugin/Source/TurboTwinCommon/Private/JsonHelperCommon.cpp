// Copyright 2026 Arvikasoft.


#include "JsonHelperCommon.h"

DEFINE_LOG_CATEGORY(LogJsonHelper);

namespace JsonHelperCommon {

    FString GetStringByFieldName(const FString& Json, const FString& ResultFieldName)
    {
        bool Success;
        return GetStringValueFromJson(Json, ResultFieldName, Success);
    }

    bool GetBoolByFieldName(const FString& Json, const FString& ResultFieldName)
    {
        bool OutValue;
        bool Success = GetPrimitiveByFieldName<bool>(Json, ResultFieldName, OutValue);
       
        return OutValue;
    }

    FString GetStringFromObjectByFieldName(const FString& Json, const FString& ObjectFieldName, const FString& ResultFieldName)
    {
        // GetJsonFieldFromJson returns an object or array value as condensed JSON,
        // so the inner field can be a string, a number, an object or an array.
        FString Object;
        FString Result;
        if (GetJsonFieldFromJson(Json, ObjectFieldName, Object) && GetJsonFieldFromJson(Object, ResultFieldName, Result)) {
            return Result;
        }
        return TEXT("Field not found!");
    }

    FString GetStringFromArrayByFieldName(const FString& Json, const FString& ArrayFieldName, int ElementIndex, const FString& ResultFieldName)
    {
        FString Result = "Field not found!";
        bool bSuccess;
        TArray<FString> Values;
        bSuccess = GetArrayFieldFromJson(Json, ArrayFieldName, Values);
        if (Values.Num() > 0) {
            TSharedPtr<FJsonObject> JsonObject;
            TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Values[ElementIndex]);
            if (FJsonSerializer::Deserialize(Reader, JsonObject)) {
               bSuccess = JsonObject->TryGetStringField(ResultFieldName, Result);
            }
        }
        return Result;
    }

    FString GetStringValueFromJson(const FString& Json, const FString& Key, bool& Success) {

        FString Value;

        Success = GetPrimitiveByFieldName<FString>(Json, Key, Value);

        return Value;
    }

    int GetIntValueFromJson(const FString& Json, const FString& Key, bool& Success)
    {
        int32 Value = 0;

        Success = GetPrimitiveByFieldName<int32>(Json, Key, Value);

        return Value;
    }

    float GetFloatValueFromJson(const FString& Json, const FString& Key, bool& Success)
    {
        float Value = 0.0f;

        Success = GetPrimitiveByFieldName<float>(Json, Key, Value);

        return Value;
    }

    double GetDoubleValueFromJson(const FString& Json, const FString& Key, bool& Success)
    {
        double Value = 0.0;

        Success = GetPrimitiveByFieldName<double>(Json, Key, Value);

        return Value;
    }

    bool GetBoolValueFromJson(const FString& Json, const FString& Key, bool& Success)
    {
        bool OutValue;
        Success = GetPrimitiveByFieldName<bool>(Json, Key, OutValue);

        return OutValue;
    }

    bool GetJsonFieldFromJson(const FString& Json, const FString& Key, FString& Value) {

        bool Success = false;

        TSharedPtr<FJsonObject> Object = GetJsonSetup(Json, Success);
        if (Success) {
            TSharedPtr<FJsonValue> Field = Object->TryGetField(Key);
            if (Field && !Field->IsNull())
            {
                // Handle different JSON value types
                switch (Field->Type)
                {
                case EJson::String:
                    Value = Field->AsString();
                    break;
                case EJson::Number:
                    Value = FString::SanitizeFloat(Field->AsNumber());
                    break;
                case EJson::Boolean:
                    Value = Field->AsBool() ? TEXT("true") : TEXT("false");
                    break;
                case EJson::Object:
                {
                    FString JsonOutput;
                    // Use condensed JSON writer (no newlines/indentation) for consistent output
                    TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
                        TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&JsonOutput);
                    const TSharedPtr<FJsonObject>* FieldObject = nullptr;
                    if (Field->TryGetObject(FieldObject) && FieldObject && FieldObject->IsValid()) {
                        FJsonSerializer::Serialize(FieldObject->ToSharedRef(), Writer);
                    }
                    Value = JsonOutput;
                    break;
                }
                case EJson::Array:
                {
                    FString JsonOutput;
                    // Use condensed JSON writer (no newlines/indentation) for consistent output
                    TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
                        TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&JsonOutput);
                    FJsonSerializer::Serialize(Field->AsArray(), Writer);
                    Value = JsonOutput;
                    break;
                }
                default:
                    Success = false;
                    break;
                }
            }
            else
            {
                Success = false;
            }
        }

        return Success;
    }

    bool GetArrayFieldFromJson(const FString& Json, const FString& Key, TArray<FString>& Values)
    {
        bool Success = false;

        TSharedPtr<FJsonObject> Object = GetJsonSetup(Json, Success);
        if (Success) {
            const TArray<TSharedPtr<FJsonValue>>* FieldArray;
            Success = Object->TryGetArrayField(Key, FieldArray);
            if (Success) {
                for (auto& JsonValue : *FieldArray) {
                    Success = JsonValue.IsValid();
                    if (Success) {
                        FString JsonOutput;
                        TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&JsonOutput);
                        TSharedPtr<FJsonObject>* JsonObject;
                        JsonValue->TryGetObject(JsonObject);
                        if (JsonObject->IsValid()) {
                            FJsonSerializer::Serialize(JsonObject->ToSharedRef(), Writer);
                        }
                        //FJsonSerializer::Serialize(JsonValue->AsObject().ToSharedRef(), Writer);

                        Values.Add(JsonOutput);
                    }
                }
            }
        }

        return Success;
    }

    TSharedPtr<FJsonObject> GetJsonSetup(const FString& Json, bool& Success)
    {
        //Deserialize string to Json object
        TSharedRef< TJsonReader<> > Reader = TJsonReaderFactory<>::Create(Json);
        TSharedPtr<FJsonObject> Object;
        Success = true;

        //Return if not successful
        if (!FJsonSerializer::Deserialize(Reader, Object)) {
            Success = false;
            UE_LOG(LogJsonHelper, Warning, TEXT("Could not deserialize Json data : %s"), *Json);
        }

        return Object;
    }

    FDateTime GetDateTimeValueFromUnixJson(const FString& Json, const FString& Key, bool& Success)
    {
        FDateTime Result;
        TSharedPtr<FJsonObject> Object = GetJsonSetup(Json, Success);
        if (Success) {
            int UnixTime;
            Success = Object->TryGetNumberField(Key, UnixTime);
            if (Success) {
                Result = FDateTime::FromUnixTimestamp(UnixTime);
            }
        }

        return Result;
    }

    bool GetStringArrayFieldFromJson(const FString& Json, const FString& Key, TArray<FString>& Values)
    {
        bool Success = false;
        TSharedPtr<FJsonObject> Object = GetJsonSetup(Json, Success);
        if (Success) {
            UE_LOG(LogJsonHelper, Warning, TEXT("PropertyParser: Field found trying to parse values!"));
            const TArray<TSharedPtr<FJsonValue>>* FieldArray;
            Success = Object->TryGetArrayField(Key, FieldArray);
            if (Success) {
                UE_LOG(LogJsonHelper, Warning, TEXT("PropertyParser: Array fieldfound and parsing values!"));
                for (auto& JsonValue : *FieldArray) {
                    if (JsonValue.IsValid()) {
                        FString JsonOutput = JsonValue->AsString();
                        Values.Add(JsonOutput);
                    }
                }
            }
        }

        return Success;
    }

    bool ReadJsonFromFile(const FString& FilePath, FString& FileContent)
    {
        if (!FFileHelper::LoadFileToString(FileContent, *FilePath))
        {
            // Failed to load the file
            return false;
        }

        TSharedPtr<FJsonObject> JsonObject;
        TSharedRef<TJsonReader<>> JsonReader = TJsonReaderFactory<>::Create(FileContent);

        if (!FJsonSerializer::Deserialize(JsonReader, JsonObject) || !JsonObject.IsValid())
        {
            // Failed to deserialize Json
            return false;
        }

        return true;
    }

    TSharedPtr<FJsonObject>TURBOTWINCOMMON_API ReadJsonObjectFromFile(const FString& FilePath)
    {
        FString FileContent;
        if (!FFileHelper::LoadFileToString(FileContent, *FilePath))
        {
            // Failed to load the file
            return nullptr;
        }

        TSharedPtr<FJsonObject> JsonObject;
        TSharedRef<TJsonReader<>> JsonReader = TJsonReaderFactory<>::Create(FileContent);

        if (!FJsonSerializer::Deserialize(JsonReader, JsonObject) || !JsonObject.IsValid())
        {
            // Failed to deserialize Json
            return nullptr;
        }

        return JsonObject;
    }

    TArray<FString> GetAllFieldNamesFromJson(const FString& Json, bool SearchNestedJson)
    {
        TArray<FString> FieldNames;

        TSharedPtr<FJsonObject> JsonObject;
        TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);

        if (FJsonSerializer::Deserialize(Reader, JsonObject) && JsonObject.IsValid())
        {

            if (SearchNestedJson)
            {
                // Recursively gather all field names
                GetFieldNamesRecursive(JsonObject, FieldNames);
            }
            else
            {
                // Iterate through all the top keys in the Json object and add them to FieldNames array
                for (const auto& Elem : JsonObject->Values)
                {
                    FieldNames.Add(FString(*Elem.Key));
                }
            }
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("Failed to parse Json"));
        }

        return FieldNames;
    }

    void GetFieldNamesRecursive(const TSharedPtr<FJsonObject>& JsonObject, TArray<FString>& FieldNames)
    {
        for (const auto& Elem : JsonObject->Values)
        {
            FieldNames.AddUnique(FString(*Elem.Key));

            // Check if the value is another JSON object
            if (Elem.Value->Type == EJson::Object)
            {
                TSharedPtr<FJsonObject>* ChildObject; 
                if (Elem.Value->TryGetObject(ChildObject))
                {
                    GetFieldNamesRecursive((*ChildObject), FieldNames);
                }
            }

            // Check if the value is an array
            if (Elem.Value->Type == EJson::Array)
            {
                TArray<TSharedPtr<FJsonValue>> Array = Elem.Value->AsArray();
                for (const TSharedPtr<FJsonValue>& ArrayElem : Array)
                {
                    if (ArrayElem->Type == EJson::Object)
                    {
                        TSharedPtr<FJsonObject>* ArrayObject;
                        if (ArrayElem->TryGetObject(ArrayObject))
                        {
                            GetFieldNamesRecursive((*ArrayObject), FieldNames);
                        }
                    }
                }
            }
        }
    }
}
