// Copyright 2026 Arvikasoft.


#include "Handlers/ModelFunctionLibrary.h"
#include "Handlers/LogHandler.h"
#include "JsonHelperDTDL.h"


bool UModelFunctionLibrary::HasModelCorrectContextVersion(FDTDLModel& InModel) {

	TArray<FString> CurrentContexts = InModel.ContextV3;
	for (int i = 0; i < CurrentContexts.Num(); i++) {
		
		if (CurrentContexts[i].StartsWith("dtmi:dtdl:context;")) {
			// Extract the number after "dtmi:dtdl:context;"
			// 19 is the length of "dtmi:dtdl:context;"
			FString StringVersion = CurrentContexts[i].Mid(18);
			StringVersion = StringVersion.TrimStartAndEnd();
			int ContextVersion = FCString::Atoi(*StringVersion);
			if (ContextVersion >= 3) {
				return true;
			}
			return false;
		}
	}

    Handlers::LogHandler::AddMessageToLog("HasModelCorrectContextVersion: Context not found on model: " + InModel.Id, ELogMessageType::Error);
	return false;
}

bool UModelFunctionLibrary::SetModelContext3(FDTDLModel& InModel) {

	bool bHasCorrectContext = HasModelCorrectContextVersion(InModel);

	if (!bHasCorrectContext) {
		// Remove all old context versions
		for (int i = InModel.ContextV3.Num() - 1; i >= 0; i--) {
			if (InModel.ContextV3[i].StartsWith("dtmi:dtdl:context;")) {
				InModel.ContextV3.RemoveAt(i);
			}
		}

		// Add the correct context version
		InModel.ContextV3.Add("dtmi:dtdl:context;3");
		return true;
	}

	return false;
}

bool UModelFunctionLibrary::SetModelContext3IfNeeded(FDTDLModel& Model) {
	// Simply delegate to SetModelContext3 which handles the check
	return SetModelContext3(Model);
}

bool UModelFunctionLibrary::ParseDTDLModelFromJsonString(const FString& Json, FDTDLModel& Model)
{
	return JsonHelperDTDL::GetDTDLModelFieldFromJson(Json, Model);
}

FString UModelFunctionLibrary::ParseDTDLModelToJsonString(const FDTDLModel& Model)
{
	return JsonHelperDTDL::ConvertModelToJSON(Model);
}

FString UModelFunctionLibrary::LoadModelStringFromJsonFile(FString FilePath)
{
	FString FileContent;
	FilePath = FilePath.Replace(TEXT("/"), TEXT("\\"));
	FFileHelper::LoadFileToString(FileContent, *FilePath);
	return FileContent;
}
