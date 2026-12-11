// Copyright 2026 Arvikasoft.


#include "Handlers/WorkspaceSubsystem.h"
#include "Handlers/ModelFunctionLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "DigitalTwinManager.h"
#include "TwinActor.h"
#include "GenericPlatform/GenericPlatformFile.h"
#include "Misc/Paths.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/FileManager.h"
#include "Containers/UnrealString.h"
#include "Misc/OutputDeviceDebug.h"
#include "GenericUtilityFunctions.h"
#include "Handlers/TwinFunctionLibrary.h"
#include <JsonHelperCommon.h>
#include "JsonHelperDTDL.h"


void UWorkspaceSubsystem::SaveModelsToDisk(FString WorkspaceDir, TArray<FDTDLModel> ListModels, FString& Status)
{
    ManagedModels.Empty();
    UnmanagedModels.Empty();
    TempMModels.Empty();
    TempUModels.Empty();
    int32 counter = 0;
    IPlatformFile& workDir = FPlatformFileManager::Get().GetPlatformFile();
    //workDir.DeleteDirectoryRecursively(*WorkspaceDir);
    workDir.CreateDirectory(*WorkspaceDir);

    for (FDTDLModel& Model : ListModels) {
        if (Model.ModelType == EModelType::Root) {
            Model.RootDirectory = WorkspaceDir;
            ManagedModels.Add(Model);
        }
        else {
            UnmanagedModels.Add(Model);
        }
    }

    do {
        ManageModels();
    } while (UnmanagedModels.Num() > 0);

    for (FDTDLModel& Model : ManagedModels) {
        IPlatformFile& platformFile = FPlatformFileManager::Get().GetPlatformFile();
        if (Model.ModelType == EModelType::Leaf) {
            FString FileName = Model.RootDirectory + "\\" + *Model.Name + ".json";
            FString jsonModel = JsonHelperDTDL::ConvertModelToJSON(Model);
            FFileHelper::SaveStringToFile(jsonModel, *FileName);
            Status = FileName + " created successfully!";
        }
        else {
            if (Model.ChildDirectory == "") {
                if (platformFile.CreateDirectory(*Model.RootDirectory)) {
                    FString FileName = Model.RootDirectory + "\\" + *Model.Name + ".json";
                    FString jsonModel = JsonHelperDTDL::ConvertModelToJSON(Model);
                    FFileHelper::SaveStringToFile(jsonModel, *FileName);
                    Status = FileName + " created successfully!";
                }
            }
            else {
                if (platformFile.CreateDirectory(*Model.ChildDirectory)) {
                    FString FileName = Model.ChildDirectory + "\\" + *Model.Name + ".json";
                    FString jsonModel = JsonHelperDTDL::ConvertModelToJSON(Model);
                    FFileHelper::SaveStringToFile(jsonModel, *FileName);
                    Status = FileName + " created successfully!";
                }
            }
        }
    }
}

void UWorkspaceSubsystem::ManageModels()
{
    TempUModels.Empty();
    TempMModels.Empty();
    for (FDTDLModel& UnmanagedModel : UnmanagedModels) {
        for (FDTDLModel& ManagedModel : ManagedModels) {
            FString ExtendedModel;
            if (UnmanagedModel.Extends != "") {
                bool NameExtracted;
                ExtendedModel = JsonHelperDTDL::ExtractModelName(UnmanagedModel.Extends, NameExtracted);
            }
            else {
                bool NameExtracted;
                ExtendedModel = JsonHelperDTDL::ExtractModelName(UnmanagedModel.ExtendsList[UnmanagedModel.ExtendsList.Num() - 1], NameExtracted);
            }

            if (ExtendedModel == ManagedModel.Name) {
                ManagedModel.ChildDirectory = ManagedModel.RootDirectory + "\\" + ManagedModel.Name;
                if (ManagedModel.ModelType != EModelType::Root) {
                    ManagedModel.ModelType = EModelType::Branch;
                }
                UnmanagedModel.RootDirectory = ManagedModel.ChildDirectory;
                TempMModels.Add(UnmanagedModel);
            }
        }
    }

    TempUModels = UnmanagedModels;
    UnmanagedModels.Empty();

    for (FDTDLModel& Model : TempMModels) {
        ManagedModels.Add(Model);
    }

    for (FDTDLModel& Model : TempUModels) {
        if (ModelNotExists(Model)) {
            UnmanagedModels.Add(Model);
        }
    }
}

bool UWorkspaceSubsystem::ModelNotExists(FDTDLModel& ModelRef)
{
    for (int32 i = 0; i < TempMModels.Num(); i++) {
        if (ModelRef.Name == TempMModels[i].Name)
            return false;
    }
    return true;
}

void UWorkspaceSubsystem::SaveGitResult(const FString FilePath, const FString FileContent)
{
    FString Left, Right;
    bool bSplitSuccessful = FilePath.Split("/", &Left, &Right);

    FString FinalPath;

    if (bSplitSuccessful)
    {
        if (Left == "Models")
        {
            bool DirFound;
            FinalPath = UWorkspaceUtility::GetWorkspaceDir(EDataSource::STDB, EDTDLType::Model, DirFound) + "\\" + Right;
        }
        else if (Left == "Twins")
        {
            bool DirFound;
            FinalPath = UWorkspaceUtility::GetWorkspaceDir(EDataSource::STDB, EDTDLType::Twin, DirFound) + "\\" + Right;
            FinalPath = FinalPath.Replace(TEXT("/"), TEXT("\\"));
            
            FDTDLTwin GitTwin;
            UTwinFunctionLibrary::LoadTwinFromString(FileContent, GitTwin, FinalPath);
            //Handlers::TwinHandler::LoadTwinFromString(FileContent, GitTwin, FinalPath);
            GitTwins.Add(GitTwin);
        }
    }

    FinalPath = FinalPath.Replace(TEXT("/"), TEXT("\\"));
    FFileHelper::SaveStringToFile(FileContent, *FinalPath);
}

