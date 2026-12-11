// Copyright 2026 Arvikasoft.

#include "Handlers/TurboTwinComponentHandler.h"

#include "JsonHelperDTDL.h"
#include "JsonHelperCommon.h"
#include "GenericUtilityFunctions.h"

UTurboTwinComponentHandler::UTurboTwinComponentHandler() {
    bool CreateModelSuccess = JsonHelperDTDL::GetDTDLModelFieldFromJson(TurboTwinDTDLString, TurboTwinDTDLStruct);
    if (!CreateModelSuccess) {
        UE_LOG(LogClass, Error, TEXT("TurboTwin Component struct failed to be created"));
    }
    bool CreateComponentSuccess;
    TSharedPtr<FJsonObject> JSONObject = JsonHelperCommon::GetJsonSetup(TurboTwinComponentString, CreateComponentSuccess);
    if (!JsonHelperDTDL::ExtractComponent(JSONObject, TurboTwinComponentStruct)) {
        UE_LOG(LogClass, Error, TEXT("TurboTwin Component struct failed to be created"));
    }

    // Simplified to STDB-only data source
    ComponentExistInDataSource.Add(EDataSource::STDB, false);

}

void UTurboTwinComponentHandler::SetComponentExistInDataSource(EDataSource DataSource, bool ModelExist) {
    ComponentExistInDataSource.Add(DataSource, ModelExist);
}

bool UTurboTwinComponentHandler::GetComponentExistInDataSource(EDataSource DataSource) {

    bool* Value = ComponentExistInDataSource.Find(DataSource);
    return *Value;
}

bool UTurboTwinComponentHandler::DoesModelHaveTurboTwinComponent(FDTDLModel Model) {

    if (!Model.Contents.Components.IsEmpty()) {
        for (FDTDLComponent Component : Model.Contents.Components) {
            if (Component.Schema == TurboTwinComponentStruct.Schema) {
                return true;
            }
        }
        for (FDTDLComponent Component : Model.InheritedContents.Components) {
            if (Component.Schema == TurboTwinComponentStruct.Schema) {
                return true;
            }
        }
    }
    return false;
}

bool UTurboTwinComponentHandler::AddTurboTwinComponentToModel(FDTDLModel& Model) {

    if (DoesModelHaveTurboTwinComponent(Model)) {
        return false;
    }
    Model.Contents.Components.Add(TurboTwinComponentStruct);
    return true;
}


bool UTurboTwinComponentHandler::DoesModelNeedTheTurboTwinComponent(FDTDLModel Model) {
    if (!Model.Extends.IsEmpty()) {
        return false;
    }

    bool bModelAlreadyHasComponent = DoesModelHaveTurboTwinComponent(Model);
    return !bModelAlreadyHasComponent;
}

FString UTurboTwinComponentHandler::GetTurboTwinDTDLString() {
    return TurboTwinDTDLString;
}

FDTDLModel UTurboTwinComponentHandler::GetTurboTwinDTDLStruct() {
    return TurboTwinDTDLStruct;
}

FString UTurboTwinComponentHandler::GetTurboTwinComponentString() {
    return TurboTwinComponentString;
}

FDTDLComponent UTurboTwinComponentHandler::GetTurboTwinComponentStruct() {
    return TurboTwinComponentStruct;
}
