// Copyright 2026 Arvikasoft.


#include "UtilityLibraries/FileHelperFunctions.h"


FString UFileHelperFunctions::OpenDirectoryDialog() {
    FString Directory;
    IDesktopPlatform* fpl = FDesktopPlatformModule::Get();
    const bool bFileLoaded = fpl->OpenDirectoryDialog(0, "Select Directory", "", Directory);
    return Directory;
}

FString UFileHelperFunctions::OpenFileDialog() {
    FString FilePath;
    TArray<FString> OutFiles;
    IDesktopPlatform* fpl = FDesktopPlatformModule::Get();
    const bool bFileLoaded = fpl->OpenFileDialog(0, "Select File", "", "", "", EFileDialogFlags::None, OutFiles);
    if (OutFiles.Num() > 0) {
        FilePath = OutFiles[0];
    }
    return FilePath;
}

bool UFileHelperFunctions::CreateDirectory(const FString& Directory) {
    const TCHAR* dir = *Directory;
    IPlatformFile& platformFile = FPlatformFileManager::Get().GetPlatformFile();
    return platformFile.CreateDirectoryTree(*Directory);
}

bool UFileHelperFunctions::SaveFileToDisk(const FString& FileName, const FString& FileContent) {
    FString FilePath = FileName.Replace(TEXT("/"), TEXT("\\"));
    return FFileHelper::SaveStringToFile(FileContent, *FilePath);
}

bool UFileHelperFunctions::CopyDirectory(const FString& FromDir, const FString& ToDir) 
{

    FString NormalizedFromDir = FromDir;
    FString NormalizedToDir = ToDir;
    FPaths::NormalizeDirectoryName(NormalizedFromDir);
    FPaths::NormalizeDirectoryName(NormalizedToDir);

    if (!FPaths::DirectoryExists(NormalizedFromDir))
    {
        return false;
    }

    if (!FPaths::DirectoryExists(NormalizedToDir))
    {
        return false;
    }

    IPlatformFile& platformFile = FPlatformFileManager::Get().GetPlatformFile();
    return platformFile.CopyDirectoryTree(*NormalizedToDir, *NormalizedFromDir, true);
}

bool UFileHelperFunctions::CopyFile(const FString& From, const FString& To) {
    IPlatformFile& platformFile = FPlatformFileManager::Get().GetPlatformFile();

    // Check if the source file exists
    if (!platformFile.FileExists(*From)) {
        UE_LOG(LogClass, Error, TEXT("CopyFile - Failed to find file %s"), *From);
        return false;
    }

    // Copy the file to the new location, overwrite if it already exists
    if (platformFile.CopyFile(*To, *From, EPlatformFileRead::AllowWrite, EPlatformFileWrite::AllowRead)) {
        return true;
    }
    else {
        UE_LOG(LogClass, Error, TEXT("CopyFile - Failed to copy file from %s to %s"), *From, *To);
        return false;
    }
}

bool UFileHelperFunctions::DeleteDirectoryContents(const FString& Directory) {
    IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
    if (PlatformFile.DirectoryExists(*Directory)) {
        FFileManagerGeneric::Get().DeleteDirectory(*Directory, true, true);
        return CreateDirectory(Directory);
    }
    UE_LOG(LogClass, Error, TEXT("DeleteDirectoryContents - Directory not found %s"), *Directory);
    return false;
}

bool UFileHelperFunctions::CheckFileExists(const FString& FileName) {
    IPlatformFile& platformFile = FPlatformFileManager::Get().GetPlatformFile();
    return platformFile.FileExists(*FileName);
}

bool UFileHelperFunctions::CheckDirectoryExists(const FString& Directory) {
    IPlatformFile& platformFile = FPlatformFileManager::Get().GetPlatformFile();
    return platformFile.DirectoryExists(*Directory);
}

bool UFileHelperFunctions::DeleteFile(const FString& FileName) {
    IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
    if (PlatformFile.FileExists(*FileName)) {
        return FFileManagerGeneric::Get().Delete(*FileName);
    }
    UE_LOG(LogClass, Error, TEXT("DeleteFile - File not found %s"), *FileName);
    return false;
}

bool UFileHelperFunctions::DeleteDirectory(const FString& Directory) {
    IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
    if (PlatformFile.DirectoryExists(*Directory)) {
        return FFileManagerGeneric::Get().DeleteDirectory(*Directory, false, true);
    }
    UE_LOG(LogClass, Error, TEXT("DeleteDirectory - Directory not found %s"), *Directory);
    return false;
}

bool UFileHelperFunctions::ReadFileContent(const FString& FilePath, FString& FileContent) {
    if (FFileHelper::LoadFileToString(FileContent, *FilePath)) {
        return true;
    }
    UE_LOG(LogClass, Error, TEXT("ReadFile - Reand file failed, %s"), *FilePath);
    return false;
}

bool UFileHelperFunctions::SaveStringToFile(const FString& FilePath, const FString& FileContent, bool bCreateIfNotExists, bool bOverrideIfExists) {
    IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();

    // Check if the file exists
    if (PlatformFile.FileExists(*FilePath)) {
        // If the file exists and we are not supposed to override it, return false
        if (!bOverrideIfExists) {
            UE_LOG(LogClass, Warning, TEXT("SaveStringToFile - File already exist and ovveride input is false, %s"), *FilePath);
            return false;
        }
    }
    else {
        // If the file does not exist and we are not supposed to create it, return false
        if (!bCreateIfNotExists) {
            UE_LOG(LogClass, Warning, TEXT("SaveStringToFile - File does not and create input is false, %s"), *FilePath);
            return false;
        }

        // Ensure the directory exists
        FString Directory = FPaths::GetPath(FilePath);
        if (!PlatformFile.DirectoryExists(*Directory)) {
            PlatformFile.CreateDirectoryTree(*Directory);
        }
    }

    // Save the string to the file
    if (FFileHelper::SaveStringToFile(FileContent, *FilePath)) {
        return true;
    }
    else {
        UE_LOG(LogClass, Warning, TEXT("SaveStringToFile - Failed to save string to file, %s"), *FilePath);
        return false;
    }
}


bool UFileHelperFunctions::MoveFile(const FString& From, const FString& To) {
    IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
    if (PlatformFile.MoveFile(*To, *From)) {
        return true;
    }
    UE_LOG(LogClass, Error, TEXT("MoveFile - Move file failed, %s to %s"), *From, *To);
    return false;
}

bool UFileHelperFunctions::MoveDirectory(const FString& FromDir, const FString& ToDir) {
    IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
    if (PlatformFile.CopyDirectoryTree(*ToDir, *FromDir, true)) {
        if (PlatformFile.DeleteDirectoryRecursively(*FromDir)) {
            return true;
        }
        else {
            UE_LOG(LogClass, Error, TEXT("MoveDirectory - Move directory failed, new dir was created but failed to remove source dir, %s to %s"), *FromDir, *ToDir);
        }
    }
    UE_LOG(LogClass, Error, TEXT("MoveDirectory - Move directory failed, %s to %s"), *FromDir, *ToDir);
    return false;
}

bool UFileHelperFunctions::GetDirectoryContents(const FString& Directory, TArray<FString>& OutItems) {
    IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
    if (PlatformFile.DirectoryExists(*Directory)) {
        PlatformFile.FindFiles(OutItems, *Directory, nullptr);
        return true;
    }
    UE_LOG(LogClass, Error, TEXT("GetDirectoryContents - Failed to find directory, %s"), *Directory);
    return false;
}

int64 UFileHelperFunctions::GetFileSize(const FString& FilePath) {
    IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
    if (PlatformFile.FileExists(*FilePath)) {
        return PlatformFile.FileSize(*FilePath);
    }
    UE_LOG(LogClass, Error, TEXT("GetFileSize - Failed to find file, %s"), *FilePath);
    return -1;
}