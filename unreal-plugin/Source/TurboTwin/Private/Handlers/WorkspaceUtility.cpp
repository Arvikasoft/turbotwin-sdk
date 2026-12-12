// Copyright 2026 Arvikasoft.


#include "Handlers/WorkspaceUtility.h"
#include "Handlers/TwinFunctionLibrary.h"
#include "Handlers/LogHandler.h"

bool UWorkspaceUtility::CreateDirectory(const FString& Directory)
{
    const TCHAR* dir = *Directory;
    IPlatformFile& platformFile = FPlatformFileManager::Get().GetPlatformFile();
    return platformFile.CreateDirectoryTree(*Directory);
}

bool UWorkspaceUtility::GetTurboTwinDirectory(FString& TurboTwinDirectory) {

    FString RootDirectory = FPaths::ProjectSavedDir() + "TurboTwin";
    RootDirectory = FPaths::ConvertRelativePathToFull(RootDirectory);
    if (!FPaths::DirectoryExists(RootDirectory)) {
        if (!CreateDirectory(RootDirectory)) {
            return false;
        }
    }
    TurboTwinDirectory = RootDirectory;
    return true;

}

bool UWorkspaceUtility::GetActiveWorkspaceDirectory(FString& ActiveWorkspaceDirectory) {

    FString TurboTwinDirectory;
    if (!GetTurboTwinDirectory(TurboTwinDirectory)) {
        return false;
    }

    if (UTurboTwinConfigManager* ConfigManager = GEngine->GetEngineSubsystem<UTurboTwinConfigManager>()) {
        FString ActiveConfigName;
        if (!ConfigManager->GetActiveConfigName(ActiveConfigName)) {
            return false;
        }

        ActiveWorkspaceDirectory = TurboTwinDirectory + "\\" + ActiveConfigName;
        if (!FPaths::DirectoryExists(ActiveWorkspaceDirectory)) {
            if (!CreateWorkspaceDirectoryStructure(ActiveConfigName)) {
                return false;
            }
        }
    }
    else {
        return false;
    }
        
    return true;
}

bool UWorkspaceUtility::CreateWorkspaceDirectoryStructure(FString ConfigName)
{
    FString RootWorkspaceDirectory;
    if (!GetTurboTwinDirectory(RootWorkspaceDirectory)) {
        return false;
    }

    FString CurrentWorkspaceDirectory = RootWorkspaceDirectory + "\\" + ConfigName;
    if (!FPaths::DirectoryExists(CurrentWorkspaceDirectory)) {
        if (!CreateDirectory(CurrentWorkspaceDirectory)) {
            return false;
        }
    }

    // Simplified to STDB-only directory structure
    TArray<FString> SubDirectories =
    {
        TEXT("\\STDB\\Models"),
        TEXT("\\STDB\\Twins"),
    };
    bool AllDirectoryCreated = true;
    bool AnyDirectoryCreated = false;
    for (const FString& SubDir : SubDirectories) {
        FString CurrentSubDir = CurrentWorkspaceDirectory + SubDir;
        if (!FPaths::DirectoryExists(CurrentSubDir)) {
            if (!CreateDirectory(CurrentSubDir)) {
                AllDirectoryCreated = false;
            }
            else {
                AnyDirectoryCreated = true;
            }
        }
    }
    
    if (AllDirectoryCreated) {
        if (AnyDirectoryCreated) {
            Handlers::LogHandler::AddMessageToLog("Workspace::Workspace Directory was created", ELogMessageType::Default);
        }
    }
    else {
        Handlers::LogHandler::AddMessageToLog("Workspace::Workspace Directory" + CurrentWorkspaceDirectory + " created!", ELogMessageType::Error);
    }
    return AllDirectoryCreated;
}

void UWorkspaceUtility::SaveRelationshipsToLocalFile(FString FileName, TArray<FDTDLRelationship> Relationships)
{
    FString JSONOutput;
    TSharedPtr<FJsonObject> RequestObj = MakeShareable(new FJsonObject);
    TArray<TSharedPtr<FJsonValue>> Rels;

    for (FDTDLRelationship& Rel : Relationships)
    {
        TSharedPtr<FJsonObject> RelBody = MakeShareable(new FJsonObject);
        RelBody->SetStringField(TEXT("$relationshipId"), Rel.RelationshipId);
        RelBody->SetStringField(TEXT("$sourceId"), Rel.SourceId);
        RelBody->SetStringField(TEXT("$relationshipName"), Rel.RelationshipName);
        RelBody->SetStringField(TEXT("$targetId"), Rel.TargetId);
        TSharedRef<FJsonValueObject> RelBodyObject = MakeShareable(new FJsonValueObject(RelBody));
        Rels.Add(RelBodyObject);
    }

    RequestObj->SetArrayField(TEXT("value"), Rels);

    TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&JSONOutput);
    FJsonSerializer::Serialize(RequestObj.ToSharedRef(), Writer);

    FFileHelper::SaveStringToFile(JSONOutput, *FileName);
}

void UWorkspaceUtility::GetAllTwinsFromWorkspace(TArray<FDTDLTwin>& Twins, EDataSource DataSource)
{
    FString dir;

    bool DirFound;
    dir = UWorkspaceUtility::GetWorkspaceDir(DataSource, EDTDLType::Twin, DirFound);

    TArray<FString> Files;
    FString ext = "*.json";
    IFileManager& FileManager = IFileManager::Get();
    FileManager.FindFilesRecursive(Files, *dir, *ext, true, false);

    for (FString& File : Files) {
        FDTDLTwin Twin;
        if (UTwinFunctionLibrary::LoadTwinFromFile(File, Twin)) {
            Twins.Add(Twin);
        }
    }
}

FString UWorkspaceUtility::GetWorkspaceDir(EDataSource DataSource, EDTDLType DTDLType, bool& DirFound)
{
    FString BasePath;
    FString ActiveWorkspacePath;
    if (GetActiveWorkspaceDirectory(ActiveWorkspacePath))
    {
        // Spacetime is the only data source now
        BasePath = ActiveWorkspacePath + "\\STDB";

        if (DTDLType == EDTDLType::Model)
        {
            BasePath += "\\Models";
        }
        else
        {
            BasePath += "\\Twins";
        }

        DirFound = FPaths::DirectoryExists(BasePath);

        /** We need directory to be created if it doesn't exists */
        if (!DirFound) {
            CreateDirectory(BasePath);
            DirFound = true;
        }
        FPaths::ConvertRelativePathToFull(BasePath);
        return BasePath;
    }

    DirFound = false;
    return FString();
}

FString UWorkspaceUtility::SelectDirectory(const FString DialogCaption, const FString DefaultPath)
{
    FString Directory;
    IDesktopPlatform* fpl = FDesktopPlatformModule::Get();
    const bool bFileLoaded = fpl->OpenDirectoryDialog(0, DialogCaption, DefaultPath, Directory);
    Directory = Directory.Replace(TEXT("/"), TEXT("\\"));
    return Directory;
}