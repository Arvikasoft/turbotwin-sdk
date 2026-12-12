// Copyright 2026 Arvikasoft.


#include "Handlers/TwinFunctionLibrary.h"
#include "UtilityLibraries/FileHelperFunctions.h"
#include <Handlers/WorkspaceSubsystem.h>
#include "Handlers/LogHandler.h"
#include <GenericUtilityFunctions.h>
#include <Kismet/GameplayStatics.h>
#include <DigitalTwinManager.h>
#include "JsonHelperCommon.h"


bool UTwinFunctionLibrary::LoadTwinFromFile(const FString FileName, FDTDLTwin& TwinRef)
{
    if (UFileHelperFunctions::CheckFileExists(FileName)) {
        FString JSON;
        FFileHelper::LoadFileToString(JSON, *FileName);
        //FString Key = "$dtId";
        return LoadTwinFromString(JSON, TwinRef, FileName);
    }

    return false;
}

bool UTwinFunctionLibrary::LoadTwinFromString(const FString& TwinJsonContent, FDTDLTwin& TwinRef, const FString& FilePath)
{
    bool bSuccess;
    TSharedPtr<FJsonObject> Object = JsonHelperCommon::GetJsonSetup(TwinJsonContent, bSuccess);
    if (bSuccess) {
        TwinRef.FilePath = FilePath;
        TwinRef.OriginalJson = TwinJsonContent;
        FString Id = "$dtId";
        if (Object->HasField(Id)) {
            EDataSource DataSource = ExtractDataSourceFromFilePath(FilePath);
            ExtractTwinFromJSON(Object, TwinRef, DataSource);
            return true;
        }
    }
    return false;
}

void UTwinFunctionLibrary::ExtractTwinFromJSON(TSharedPtr<FJsonObject>& Object, FDTDLTwin& TwinRef, EDataSource DataSource)
{
    TwinRef.Properties.Empty();
    TwinRef.ExProperties.Empty();
    FString StringVal = "$metadata";
    const TSharedPtr<FJsonObject>* MetaData;
    if (Object->TryGetObjectField(*StringVal, MetaData)) {
        StringVal = "$model";
        FString TempValue;
        MetaData->Get()->TryGetStringField(*StringVal, TempValue);
        FString ModelId = TempValue;
        TwinRef.ModelId = ModelId;
        StringVal = "$dtId";
        TwinRef.TwinId = Object->GetStringField(*StringVal);

        // TODO: FileTree system removed - need to get model from Spacetime cache instead
        // UFileTreeSubsystem* FileTreeSubsystem = GEngine->GetEngineSubsystem<UFileTreeSubsystem>();
        // if (FileTreeSubsystem != nullptr) {
        //     FDTDLModel Model;
        //     if (FileTreeSubsystem->GetModelById(ModelId, Model, DataSource)) {
        //         TwinRef.Contents = Model.Contents;
        //         TwinRef.InheritedContents = Model.InheritedContents;
        //         LoadTwinPropertiesByModel(Object, TwinRef, "");
        //         LoadTwinComponentsByModel(Object, TwinRef);
        //     }
        // }
    }
}

void UTwinFunctionLibrary::LoadTwinPropertiesByModel(TSharedPtr<FJsonObject>& Object, FDTDLTwin& TwinRef, const FString& ComponentId)
{
    for (int32 i = 0; i < TwinRef.Contents.Properties.Num(); i++) {
        FDTDLProperty PropRef = TwinRef.Contents.Properties[i];
        LoadProperty(Object, PropRef, TwinRef, ComponentId);
    }

    for (int32 i = 0; i < TwinRef.InheritedContents.Properties.Num(); i++) {
        FDTDLProperty PropRef = TwinRef.InheritedContents.Properties[i];
        LoadProperty(Object, PropRef, TwinRef, ComponentId);
    }
}

void UTwinFunctionLibrary::LoadProperty(const TSharedPtr<FJsonObject> Object, FDTDLProperty& PropRef, FDTDLTwin& TwinRef, const FString& ComponentId)
{
    if (PropRef.SchemaType == ESchemaType::Primitive) {
        if (PropRef.Schema == "boolean") {
            bool bResult;
            if (Object->TryGetBoolField(PropRef.Name, bResult)) {
                //TwinRef.PrimitiveProperties.BoolParams.Add(PropRef.Name, bResult);
                FStringParam StringParam;
                StringParam.PropertyName = PropRef.Name;
                StringParam.ComponentId = ComponentId;
                StringParam.ValueType = EDTDLValueType::Boolean;
                StringParam.ValueSchema = PropRef.Schema;
                if (bResult)
                    StringParam.Value = "true";
                else
                    StringParam.Value = "false";
                TwinRef.Properties.Add(StringParam);
            }
            else {
                FStringParam StringParam;
                StringParam.PropertyName = PropRef.Name;
                StringParam.ComponentId = ComponentId;
                StringParam.ValueType = EDTDLValueType::Boolean;
                StringParam.Value = "";
                StringParam.ValueSchema = PropRef.Schema;
                TwinRef.ExProperties.Add(StringParam);
            }
        }
        else if (PropRef.Schema == "string") {
            FString Result;
            if (Object->TryGetStringField(PropRef.Name, Result)) {
                //TwinRef.PrimitiveProperties.StringParams.Add(PropRef.Name, Result);
                FStringParam StringParam;
                StringParam.PropertyName = PropRef.Name;
                StringParam.ComponentId = ComponentId;
                StringParam.ValueType = EDTDLValueType::String;
                StringParam.Value = Result;
                StringParam.ValueSchema = PropRef.Schema;
                TwinRef.Properties.Add(StringParam);
            }
            else {
                FStringParam StringParam;
                StringParam.PropertyName = PropRef.Name;
                StringParam.ComponentId = ComponentId;
                StringParam.ValueType = EDTDLValueType::String;
                StringParam.Value = "";
                StringParam.ValueSchema = PropRef.Schema;
                TwinRef.ExProperties.Add(StringParam);
            }
        }
        else if (PropRef.Schema == "float" || PropRef.Schema == "duration" || PropRef.Schema == "double") {
            float Result;
            if (Object->TryGetNumberField(PropRef.Name, Result)) {
                //TwinRef.PrimitiveProperties.FloatParams.Add(PropRef.Name, Result);
                FStringParam StringParam;
                StringParam.PropertyName = PropRef.Name;
                StringParam.ComponentId = ComponentId;
                StringParam.ValueType = EDTDLValueType::Float;
                StringParam.Value = FString::SanitizeFloat(Result);
                StringParam.ValueSchema = PropRef.Schema;
                TwinRef.Properties.Add(StringParam);
            }
            else {
                FStringParam StringParam;
                StringParam.PropertyName = PropRef.Name;
                StringParam.ComponentId = ComponentId;
                StringParam.ValueType = EDTDLValueType::Float;
                StringParam.Value = "";
                StringParam.ValueSchema = PropRef.Schema;
                TwinRef.ExProperties.Add(StringParam);
            }
        }
        else if (PropRef.Schema == "integer") {
            int32 Result;
            if (Object->TryGetNumberField(PropRef.Name, Result)) {
                //TwinRef.PrimitiveProperties.IntParams.Add(PropRef.Name, Result);
                FStringParam StringParam;
                StringParam.PropertyName = PropRef.Name;
                StringParam.ComponentId = ComponentId;
                StringParam.ValueType = EDTDLValueType::Integer;
                StringParam.Value = FString::FromInt(Result);
                StringParam.ValueSchema = PropRef.Schema;
                TwinRef.Properties.Add(StringParam);
            }
            else {
                FStringParam StringParam;
                StringParam.PropertyName = PropRef.Name;
                StringParam.ComponentId = ComponentId;
                StringParam.ValueType = EDTDLValueType::Integer;
                StringParam.Value = "";
                StringParam.ValueSchema = PropRef.Schema;
                TwinRef.ExProperties.Add(StringParam);
            }
        }
    }
    else if (PropRef.SchemaType == ESchemaType::Array) {
        const TArray<TSharedPtr<FJsonValue>>* FieldArray;
        if (Object->TryGetArrayField(PropRef.Name, FieldArray)) {
            for (auto& JSONValue : *FieldArray) {
                if (JSONValue.IsValid()) {
                    if (PropRef.ArraySchema.elementSchema == "boolean") {
                        //TwinRef.ArrayProperties.BoolValues.Add(JSONValue->AsBool());
                        FStringParam StringParam;
                        StringParam.PropertyName = PropRef.Name;
                        StringParam.ComponentId = ComponentId;
                        StringParam.ValueType = EDTDLValueType::Array;
                        StringParam.ValueSchema = "boolean";
                        if (JSONValue->AsBool())
                            StringParam.Value = "true";
                        else
                            StringParam.Value = "false";
                        TwinRef.Properties.Add(StringParam);
                    }
                    else if (PropRef.ArraySchema.elementSchema == "string") {
                        //TwinRef.ArrayProperties.StringValues.Add(JSONValue->AsString());
                        FStringParam StringParam;
                        StringParam.PropertyName = PropRef.Name;
                        StringParam.ComponentId = ComponentId;
                        StringParam.ValueType = EDTDLValueType::Array;
                        StringParam.ValueSchema = "string";
                        StringParam.Value = JSONValue->AsString();
                        TwinRef.Properties.Add(StringParam);
                    }
                    else if (PropRef.ArraySchema.elementSchema == "float") {
                        //TwinRef.ArrayProperties.FloatValues.Add(JSONValue->AsNumber());
                        FStringParam StringParam;
                        StringParam.PropertyName = PropRef.Name;
                        StringParam.ComponentId = ComponentId;
                        StringParam.ValueType = EDTDLValueType::Array;
                        StringParam.ValueSchema = "float";
                        StringParam.Value = FString::SanitizeFloat(JSONValue->AsNumber());
                        TwinRef.Properties.Add(StringParam);
                    }
                    else if (PropRef.ArraySchema.elementSchema == "double") {
                        //TwinRef.ArrayProperties.DoubleValues.Add(JSONValue->AsNumber());
                        FStringParam StringParam;
                        StringParam.PropertyName = PropRef.Name;
                        StringParam.ComponentId = ComponentId;
                        StringParam.ValueType = EDTDLValueType::Array;
                        StringParam.ValueSchema = "double";
                        StringParam.Value = FString::SanitizeFloat(JSONValue->AsNumber());
                        TwinRef.Properties.Add(StringParam);
                    }
                    else if (PropRef.ArraySchema.elementSchema == "duration") {
                        //TwinRef.ArrayProperties.FloatValues.Add(JSONValue->AsNumber());
                        FStringParam StringParam;
                        StringParam.PropertyName = PropRef.Name;
                        StringParam.ComponentId = ComponentId;
                        StringParam.ValueType = EDTDLValueType::Array;
                        StringParam.ValueSchema = "duration";
                        StringParam.Value = FString::SanitizeFloat(JSONValue->AsNumber());
                        TwinRef.Properties.Add(StringParam);
                    }
                    else if (PropRef.ArraySchema.elementSchema == "integer") {
                        //TwinRef.ArrayProperties.IntValues.Add(JSONValue->AsNumber());
                        FStringParam StringParam;
                        StringParam.PropertyName = PropRef.Name;
                        StringParam.ComponentId = ComponentId;
                        StringParam.ValueType = EDTDLValueType::Array;
                        StringParam.ValueSchema = "integer";
                        StringParam.Value = FString::FromInt(JSONValue->AsNumber());
                        TwinRef.Properties.Add(StringParam);
                    }
                }
            }
        }
    }
    else if (PropRef.SchemaType == ESchemaType::Enum) {
        if (PropRef.EnumSchema.valueSchema == "string") {
            FString FieldValue;
            if (Object->TryGetStringField(PropRef.Name, FieldValue)) {
                FStringParam StringParam;
                StringParam.PropertyName = PropRef.Name;
                StringParam.ComponentId = ComponentId;
                StringParam.ValueType = EDTDLValueType::Enum;
                StringParam.ValueSchema = "string";
                StringParam.Value = FieldValue;
                for (int32 i = 0; i < PropRef.EnumSchema.EnumValues.Num(); i++) {
                    StringParam.AvailableEnumValues.Add(PropRef.EnumSchema.EnumValues[i].EnumValue);
                }
                TwinRef.Properties.Add(StringParam);
            }
        }
    }
    else if (PropRef.SchemaType == ESchemaType::Map) {
        /*
        * if (PropRef.MapSchema.MapKey.MapKeySchema == "string") {
            FString FieldValue;
            TSharedPtr<FJsonObject> MapData = Object->GetObjectField(PropRef.Name);
            for (TPair<FString, TSharedPtr<FJsonValue>>& Pair : MapData->Values)
            {
                FString Key = Pair.Key;
                TSharedPtr<FJsonValue> Value = Pair.Value;

                FStringParam StringParam;
                StringParam.PropertyName = PropRef.Name;
                StringParam.ComponentId = ComponentId;
                StringParam.ValueType = EDTDLValueType::Map;
                StringParam.ValueSchema = "string";
                StringParam.Value = Value->AsString();
                StringParam.ValueName = Key;
                TwinRef.Properties.Add(StringParam);
            }
        }
        */
        if (Object->HasField(PropRef.Name)) {
            FString FieldValue;
            const TSharedPtr<FJsonObject>* MapData;
            if (Object->TryGetObjectField(PropRef.Name, MapData)) {
                for (auto& Pair : MapData->Get()->Values)
                {
                    FString Key(*Pair.Key);
                    TSharedPtr<FJsonValue> Value = Pair.Value;

                    FStringParam StringParam;
                    StringParam.PropertyName = PropRef.Name;
                    StringParam.ComponentId = ComponentId;
                    StringParam.ValueType = EDTDLValueType::Map;
                    StringParam.ValueSchema = PropRef.MapSchema.MapValue.MapValueSchema;
                    StringParam.Value = Value->AsString();
                    StringParam.ValueName = Key;
                    TwinRef.Properties.Add(StringParam);
                }
            }
        }
    }
    else if (PropRef.SchemaType == ESchemaType::Geo) {
        FString PropRefName = PropRef.Name;
        const TSharedPtr<FJsonObject>* Coordinates;
        if (Object->TryGetObjectField(PropRef.Name, Coordinates)) {
            //TwinRef.CoordinatesFieldName = PropRef.Name;
            const TArray<TSharedPtr<FJsonValue>>* FieldArray;
            if (Coordinates) {
                FString StringVal = "coordinates";
                if ((*Coordinates)->TryGetArrayField(*StringVal, FieldArray)) {
                    int32 index = 0;
                    TwinRef.Coordinates.Empty();
                    for (auto& JSONValue : *FieldArray) {
                        if (JSONValue.IsValid()) {
                            float Val = FCString::Atof(*JSONValue->AsString());
                            //TwinRef.Coordinates.Add(Val);
                            FStringParam StringParam;
                            StringParam.PropertyName = PropRef.Name;
                            StringParam.ComponentId = ComponentId;
                            StringParam.ValueType = EDTDLValueType::Geo;
                            switch (index)
                            {
                            case 0: {
                                StringParam.ValueName = "X";
                                break;
                            }
                            case 1: {
                                StringParam.ValueName = "Y";
                                break;
                            }
                            case 2: {
                                StringParam.ValueName = "Z";
                                break;
                            }
                            default:
                                break;
                            }
                            index++;
                            StringParam.Value = FString::SanitizeFloat(JSONValue->AsNumber());
                            TwinRef.Properties.Add(StringParam);
                        }
                    }
                }
            }
        }
    }
}

void UTwinFunctionLibrary::LoadTwinComponentsByModel(TSharedPtr<FJsonObject>& Object, FDTDLTwin& TwinRef)
{
    // TODO: FileTree system removed - need to get models from Spacetime cache instead
    // EDataSource DataSource = ExtractDataSourceFromFilePath(TwinRef.FilePath);
    // UFileTreeSubsystem* FileTreeSubsystem = GEngine->GetEngineSubsystem<UFileTreeSubsystem>();
    // if (FileTreeSubsystem == nullptr) {
    //     return;
    // }
    //
    // for (int32 i = 0; i < TwinRef.Contents.Components.Num(); i++) {
    //     FString ModelId = TwinRef.Contents.Components[i].Schema;
    //     FString CompName = TwinRef.Contents.Components[i].Name;
    //     FDTDLModel Model;
    //     if (FileTreeSubsystem->GetModelById(ModelId, Model, DataSource)) {
    //         const TSharedPtr<FJsonObject>* Component;
    //         if (Object->TryGetObjectField(CompName, Component)) {
    //             for (FDTDLProperty Prop : Model.Contents.Properties) {
    //                 TwinRef.Contents.Properties.Add(Prop);
    //                 LoadProperty((*Component), Prop, TwinRef, CompName);
    //             }
    //
    //             for (FDTDLComponent Comp : Model.Contents.Components) {
    //                 TwinRef.Contents.Components.Add(Comp);
    //             }
    //         }
    //     }
    // }
    //
    // for (int32 i = 0; i < TwinRef.InheritedContents.Components.Num(); i++) {
    //     FString InheritedModelId = TwinRef.InheritedContents.Components[i].Schema;
    //     FString InheritedCompName = TwinRef.InheritedContents.Components[i].Name;
    //     FDTDLModel InheritedModel;
    //     if (FileTreeSubsystem->GetModelById(InheritedModelId, InheritedModel, DataSource)) {
    //         if (Object->HasField(InheritedCompName)) {
    //             const TSharedPtr<FJsonObject>* InheritedComponent;
    //             if (Object->TryGetObjectField(InheritedCompName, InheritedComponent)) {
    //                 for (FDTDLProperty InheritedProp : InheritedModel.Contents.Properties) {
    //                     TwinRef.Contents.Properties.Add(InheritedProp);
    //                     LoadProperty((*InheritedComponent), InheritedProp, TwinRef, InheritedCompName);
    //                 }
    //
    //                 for (FDTDLComponent InheritedComp : InheritedModel.Contents.Components) {
    //                     TwinRef.Contents.Components.Add(InheritedComp);
    //                 }
    //             }
    //         }
    //     }
    // }
}

void UTwinFunctionLibrary::DeleteTwinFileByTwinId(UObject* WorldContextObject, const FString& TwinId, EDataSource DataSource)
{
    if (WorldContextObject == nullptr)
    {
		Handlers::LogHandler::AddMessageToLog(FString(TEXT("World context missing")), ELogMessageType::Error);
        return;
    }

    FString LocalDir;

    bool DirFound;
    LocalDir = UWorkspaceUtility::GetWorkspaceDir(DataSource, EDTDLType::Twin, DirFound);
    TArray<FString> LocalFiles;
    FString File = TwinId + ".json";
    IFileManager& FileManager = IFileManager::Get();
    FileManager.FindFilesRecursive(LocalFiles, *LocalDir, *File, true, false);

    for (FString& TempFile : LocalFiles) {
        FileManager.Delete(*TempFile);
    }

    UWorld* World = WorldContextObject->GetWorld();
   
    AActor* DTManagerActor = UGameplayStatics::GetActorOfClass(World, ADigitalTwinManager::StaticClass());
    ADigitalTwinManager* DTManager = Cast<ADigitalTwinManager>(DTManagerActor);

  /*  if (DTManager) {
        DTManager->DeleteTwinByTwinId(TwinId);
    }*/
}

FVector UTwinFunctionLibrary::GetCoordinatesFromDTDLTwin(const FDTDLTwin& TwinRef)
{
    FVector Coords = FVector::ZeroVector;
    bool bFound = false;
    for (const FStringParam& Param : TwinRef.Properties) {
        if (Param.ValueType == EDTDLValueType::Geo) {
            if (Param.ValueName == "X")
                Coords.X = FCString::Atof(*Param.Value);
            else if (Param.ValueName == "Y")
                Coords.Y = FCString::Atof(*Param.Value);
            else if (Param.ValueName == "Z")
                Coords.Z = FCString::Atof(*Param.Value);
            bFound = true;
        }
    }
    if (!bFound) {
        for (const FStringParam& Param : TwinRef.ExProperties) {
            if (Param.ValueType == EDTDLValueType::Geo) {
                if (Param.ValueName == "X")
                    Coords.X = FCString::Atof(*Param.Value);
                else if (Param.ValueName == "Y")
                    Coords.Y = FCString::Atof(*Param.Value);
                else if (Param.ValueName == "Z")
                    Coords.Z = FCString::Atof(*Param.Value);
                bFound = true;
            }
        }
    }
    return Coords;
}

void UTwinFunctionLibrary::SetCoordinatesToDTDLTwin(FDTDLTwin& TwinRef, const FVector& Coords)
{
    bool bFound = false;
    for (FStringParam& Param : TwinRef.Properties) {
        if (Param.ValueType == EDTDLValueType::Geo) {
            if (Param.ValueName == "X" && Param.PropertyName == "geoLocation")
                Param.Value = FString::SanitizeFloat(Coords.X);
            else if (Param.ValueName == "Y" && Param.PropertyName == "geoLocation")
                Param.Value = FString::SanitizeFloat(Coords.Y);
            else if (Param.ValueName == "Z" && Param.PropertyName == "geoLocation")
                Param.Value = FString::SanitizeFloat(Coords.Z);
            bFound = true;
        }
    }
    if (!bFound) {
        for (FStringParam& Param : TwinRef.ExProperties) {
            if (Param.ValueType == EDTDLValueType::Geo) {
                if (Param.ValueName == "X" && Param.PropertyName == "geoLocation")
                    Param.Value = FString::SanitizeFloat(Coords.X);
                else if (Param.ValueName == "Y" && Param.PropertyName == "geoLocation")
                    Param.Value = FString::SanitizeFloat(Coords.Y);
                else if (Param.ValueName == "Z" && Param.PropertyName == "geoLocation")
                    Param.Value = FString::SanitizeFloat(Coords.Z);
                bFound = true;
            }
        }
    }
}

bool UTwinFunctionLibrary::CheckTwinIdAvailable(FString TwinId)
{
    // TODO: FileTree system removed - need to implement using Spacetime cache
    // UFileTreeSubsystem* FileTreeSubsystem = nullptr;
    // if (GEngine)
    // {
    //     FileTreeSubsystem = GEngine->GetEngineSubsystem<UFileTreeSubsystem>();
    // }
    // else
    // {
    //     Handlers::LogHandler::AddMessageToLog("CheckTwinIdAvailable::Failed to GEngine", ELogMessageType::Error);
    //     return false;
    // }
    // if (!FileTreeSubsystem)
    // {
    //     Handlers::LogHandler::AddMessageToLog("CheckTwinIdAvailable::Failed to find File tree subsystem", ELogMessageType::Error);
    //     return false;
    // }
    //
    // UFileTreeHelperTwin* FileTreeHelper = FileTreeSubsystem->GetFileTreeTwin(EDataSource::STDB);
    // if (!FileTreeHelper)
    // {
    //     Handlers::LogHandler::AddMessageToLog("CheckTwinIdAvailable::Failed to find File tree helper", ELogMessageType::Error);
    //     return false;
    // }
    //
    // UFileTreeTwin* TwinFound = FileTreeHelper->GetFileTreeTwinFromId(TwinId);
    // if (TwinFound)
    // {
    //     return false;
    // }

    // For now, return true to allow compilation (ID is assumed available)
    return true;
}

void UTwinFunctionLibrary::AddGeoLocationCoordinatesToTwin(FDTDLTwin& TwinRef, const FVector& Coordinates)
{
    AddParamToGeoLocationProperty(TwinRef, "geoLocation", "TurboTwinComponent", 0, Coordinates.X);
    AddParamToGeoLocationProperty(TwinRef, "geoLocation", "TurboTwinComponent", 1, Coordinates.Y);
    AddParamToGeoLocationProperty(TwinRef, "geoLocation", "TurboTwinComponent", 2, Coordinates.Z);
    SetCoordinatesToDTDLTwin(TwinRef, Coordinates);
}

void UTwinFunctionLibrary::AddParamToGeoLocationProperty(FDTDLTwin& TwinRef, const FString& PropRefName, const FString& ComponentId, const int32& index, const float& Value)
{
    FStringParam StringParam;
    StringParam.PropertyName = PropRefName;
    StringParam.ComponentId = ComponentId;
    StringParam.ValueType = EDTDLValueType::Geo;
    switch (index)
    {
    case 0: {
        StringParam.ValueName = "X";
        break;
    }
    case 1: {
        StringParam.ValueName = "Y";
        break;
    }
    case 2: {
        StringParam.ValueName = "Z";
        break;
    }
    default:
        break;
    }
    StringParam.Value = FString::SanitizeFloat(Value);
    TwinRef.Properties.Add(StringParam);
}

void UTwinFunctionLibrary::DuplicateTwin(const FString& SourceTwinId, FDTDLTwin& TargetTwinRef, ADigitalTwinManager* DTManagerRef)
{
    // Get source twin from Spacetime
    FTTcDigitalTwinType SourceTwin = DTManagerRef->UpdateTwinByRef(SourceTwinId);

    // Copy minimal data - Properties/Relationships come from Spacetime directly when needed
    TargetTwinRef.TwinId = SourceTwin.TwinId;
    TargetTwinRef.ModelId = SourceTwin.Dtmi;

    // Clear legacy collections - data is in Spacetime, not in struct
    TargetTwinRef.Properties.Empty();
    TargetTwinRef.ExProperties.Empty();
    TargetTwinRef.IncomingRelationships.Empty();
    TargetTwinRef.OutgoingRelationships.Empty();
}

EDataSource UTwinFunctionLibrary::ExtractDataSourceFromFilePath(const FString& FilePath)
{

    //Remove project dir from start of path to make sure EDataSource doesn not exist in the project path.
    FString RootDirectory = FPaths::ProjectSavedDir();
    RootDirectory = FPaths::ConvertRelativePathToFull(RootDirectory);

    FString RelativeFilePath = FPaths::ConvertRelativePathToFull(FilePath);

    RelativeFilePath.RemoveFromStart(RootDirectory);

    EDataSource Result = EDataSource::STDB;
    const UEnum* EnumPtr = StaticEnum<EDataSource>();
    for (int i = 0; i < EnumPtr->NumEnums() - 1; i++) {
        FString DataSourceString = EnumPtr ? EnumPtr->GetNameStringByValue((i)) : FString::Printf(TEXT("Unknown (%d)"), (i));
        if (RelativeFilePath.Contains(DataSourceString))
            return static_cast<EDataSource>(EnumPtr->GetValueByIndex(i));
    }

    Handlers::LogHandler::AddMessageToLog("ExtractDataSource: No data source found from the given file path - '" + FilePath + "'!" , ELogMessageType::Error);
    return Result;
}
