// Copyright 2026 Arvikasoft.


#include "Authentication/TurboTwinConfigManager.h"
#include "GenericUtilityFunctions.h"



bool UTurboTwinConfigManager::GetDigitalTwinBackendInfo(EDigitalTwinBackendType DigitalTwinBackendType, FString& OutDisplayName, TMap<FString, FString>& OutNameToDescriptionParams)
{
    UDigitalTwinBackendSubsystem* DigitalTwinBackendRef;
    if (DigitalTwinBackendType == EDigitalTwinBackendType::None)
    {
        OutDisplayName = "None";
        OutDisplayName.Empty();
        return true;
    }
    if (GetDigitalTwinBackendSubsystemFromType(DigitalTwinBackendType, DigitalTwinBackendRef))
    {
        OutDisplayName = DigitalTwinBackendRef->GetDigitalTwinBackendName();
        DigitalTwinBackendRef->GetConfigParamsNameAndDescription(OutNameToDescriptionParams);
    }
    else
    {
        return false;
    }
    return true;
}

TArray<FString> UTurboTwinConfigManager::GetAvailableConfigPaths() {
    TArray<FString> FileNames;
    FString ConfigDir = GetConfigDirectory();
    if (FPaths::DirectoryExists(*ConfigDir)) {
        IFileManager::Get().FindFiles(FileNames, *ConfigDir, TEXT("*.json"));
    }
    return FileNames;
}

TArray<FString> UTurboTwinConfigManager::GetAvailableConfigNames() {

    TArray<FString> ConfigNames;
    TArray<FString> ConfigPaths = GetAvailableConfigPaths();
    for (FString Path : ConfigPaths) {
        ConfigNames.Add(FPaths::GetBaseFilename(Path));
    }

    return ConfigNames;

}

bool UTurboTwinConfigManager::GetAllConfigFiles(TArray<FFullConfig>& Configs) {
    TArray<FString> Names = GetAvailableConfigNames();
    for (const FString& Name : Names) {
        FFullConfig Config;
        if (DoesConfigFileExist(Name)) {
            if (LoadConfigFile(GetConfigFilePath(Name), Config)) {
                Configs.Add(Config);
            }
        }
    }
    return true;
}

bool UTurboTwinConfigManager::GetActiveConfigFile(FFullConfig& Config) {

    if (ActiveConfigSet) {
        Config = ActiveConfig;
        return true;
    }

    TArray<FString> Names = GetAvailableConfigNames();
    for (const FString& Name : Names)
    {
        FFullConfig TempConfig;
        if (DoesConfigFileExist(Name)) {
            if (LoadConfigFile(GetConfigFilePath(Name), TempConfig)) {
                if (TempConfig.Active) {
                    Config = TempConfig;
                    ActiveConfigSet = true;
                    ActiveConfig = TempConfig;

                    bool bActiveBackendSet = SetActiveDigitalTwinBackend(ActiveConfig.DigitalTwinBackendType, ActiveConfig.DigitalTwinBackendParams);
                    return bActiveBackendSet;
                }
            }
        }
    }
    return false;
}

bool UTurboTwinConfigManager::GetActiveConfigName(FString& Name) {

    FFullConfig Config;
    if (!GetActiveConfigFile(Config)) {
        return false;
    }

    if (Config.Name.IsEmpty()) {
        return false;
    }
    Name = Config.Name;
    return true;
}

bool UTurboTwinConfigManager::GetActiveDigitalTwinBackendConfig(TMap<FString, FString>& Config)
{
    if (!ActiveConfigSet) return false;

    if (DigitalTwinBackendCoreRef != nullptr)
    {
        return DigitalTwinBackendCoreRef->GetConnectionConfig(Config);
    }
    return false;
}

bool UTurboTwinConfigManager::IsDigitalTwinBackendActive()
{
    if (!ActiveConfigSet) return false;
    return DigitalTwinBackendCoreRef != nullptr;
}


bool UTurboTwinConfigManager::CreateNewConfigFile(FFullConfig Config, FString& ErrorMessage, bool OverwriteIfExist, bool SetNewConfigToActive)
{

    if (!ValidateFullConfig(Config, ErrorMessage)) {
        return false;
    }

    FString FilePath = GetConfigFilePath(Config.Name);
    if (DoesConfigFileExist(Config.Name) && !OverwriteIfExist) {
        ErrorMessage = "Config File already exist and overwrite is prohibited";
        return false;
    }
    if (!SaveConfigFile(FilePath, Config)) {
        ErrorMessage = "Failed to save config file to disk";
        return false;
    }
    if (SetNewConfigToActive) {
        if (!SetActiveConfigFile(Config.Name)) {
            ErrorMessage = "Config File was not created, failed to set config";
            return false;
        }
    }


    return true;

}

bool UTurboTwinConfigManager::SetActiveConfigFile(FString Name)
{
    //Remember current active to false
    FFullConfig OldConfig;
    bool DisableOldConfig = false;
    if (GetActiveConfigFile(OldConfig)) {
        if (OldConfig.Name == Name) {
            //Config already active, no need to set to active
            return true;
        }
        else {
            DisableOldConfig = true;
        }
    }

    FFullConfig TempConfig;
    if (DoesConfigFileExist(Name)) {
        FString ConfigPath = GetConfigFilePath(Name);
        if (LoadConfigFile(ConfigPath, TempConfig)) {
            TempConfig.Active = true;
            bool SaveSuccess = SaveConfigFile(ConfigPath, TempConfig);
            if (SaveSuccess) {
                ActiveConfig = TempConfig;
                ActiveConfigSet = true;

                if (!SetActiveDigitalTwinBackend(ActiveConfig.DigitalTwinBackendType, ActiveConfig.DigitalTwinBackendParams))
                {
                    UE_LOG(LogClass, Error, TEXT("Failed to set config, Config file with name %s, Digital twin backend error"), *Name);
                    return false;
                }
            }
            else {
                UE_LOG(LogClass, Error, TEXT("Failed to set config, Config file with name %s could not be saved"), *Name);
                return false;
            }
        }
        else {
            UE_LOG(LogClass, Error, TEXT("Failed to set config, Config file with name %s could not be loaded"), *Name);
            return false;
        }
    }
    else {
        UE_LOG(LogClass, Error, TEXT("Failed to set config, Config file with name %s was not found"), *Name);
        return false;
    }

    if (DisableOldConfig) {
        OldConfig.Active = false;
        SaveConfigFile(GetConfigFilePath(OldConfig.Name), OldConfig);
    }

    return true;
}


bool UTurboTwinConfigManager::GetConfigByName(FString Name, FFullConfig& Config) {

    if (!DoesConfigFileExist(Name)) {
        return false;
    }
    FString ConfigPath = GetConfigFilePath(Name);
    return LoadConfigFile(ConfigPath, Config);
}

bool UTurboTwinConfigManager::DeleteConfigByName(FString Name) {

    FString ActiveConfigName;
    GetActiveConfigName(ActiveConfigName);

    //If active config is the one being deleted, set active config to false
    if (ActiveConfigName.Equals(Name)) {
        ActiveConfigSet = false;
        FFullConfig EmptyConfig;
        ActiveConfig = EmptyConfig;
    }

    if (!DoesConfigFileExist(Name)) {
        return false;
    }
    FString ConfigPath = GetConfigFilePath(Name);
    return UFileHelperFunctions::DeleteFile(ConfigPath);

}

bool UTurboTwinConfigManager::DoesConfigFileExist(FString Name) {

    FString FilePath = GetConfigFilePath(Name);
    return FPaths::FileExists(FilePath);
}


bool UTurboTwinConfigManager::SetActiveDigitalTwinBackendType(EDigitalTwinBackendType DigitalTwinType)
{
    //Shut down existing backed if active
    if (DigitalTwinBackendCoreRef != nullptr &&
        DigitalTwinType != ActiveConfig.DigitalTwinBackendType &&
        ActiveConfig.DigitalTwinBackendType != EDigitalTwinBackendType::None)
    {
        DigitalTwinBackendCoreRef->ShutdownBackend();
    }

    if (DigitalTwinType != EDigitalTwinBackendType::None)
    {
        UDigitalTwinBackendSubsystem* DigitalTwinBackendRef;
        if (GetDigitalTwinBackendSubsystemFromType(DigitalTwinType, DigitalTwinBackendRef))
        {
            DigitalTwinBackendCoreRef = DigitalTwinBackendRef;
        }
        else
        {
            return false;
        }
    }

    //Set Type
    ActiveConfig.DigitalTwinBackendType = DigitalTwinType;

    return true;
}


bool UTurboTwinConfigManager::GetDigitalTwinBackendSubsystemFromType(EDigitalTwinBackendType DigitalTwinType, UDigitalTwinBackendSubsystem*& OutDigitalTwinSubsystem)
{
    // Spacetime is the only supported backend (ADT was removed)
    if (DigitalTwinType == EDigitalTwinBackendType::STDB)
    {
        if (USTDBBackendSubsystem* STDBBackendSubsystem = GEngine->GetEngineSubsystem<USTDBBackendSubsystem>()) {
            OutDigitalTwinSubsystem = STDBBackendSubsystem;
            return true;
        }
        else
        {
            UE_LOG(LogClass, Error, TEXT("Failed get Digital Twin Backend Subsystem From Type"));
            return false;
        }
    }
    return false;
}


bool UTurboTwinConfigManager::GetActiveDigitalTwinBackendType(EDigitalTwinBackendType& DigitalTwinType)
{
    if (!ActiveConfigSet) return false;

    DigitalTwinType = ActiveConfig.DigitalTwinBackendType;

    return true;
}


bool UTurboTwinConfigManager::GetActiveDigitalTwinBackendRef(UDigitalTwinBackendSubsystem*& DTCoreRef) {

    if (!ActiveConfigSet) return false;
    if (!DigitalTwinBackendCoreRef.IsValid()) return false;
    if (ActiveConfig.DigitalTwinBackendType == EDigitalTwinBackendType::None) return false;

    DTCoreRef = DigitalTwinBackendCoreRef.Get();
    return true;
}

bool UTurboTwinConfigManager::UpdateActiveConfig(FFullConfig Config, FString& ErrorMessage) {


    if (!ValidateFullConfig(Config, ErrorMessage)) {
        return false;
    }

    ActiveConfig = Config;

    if (!SetActiveDigitalTwinBackend(ActiveConfig.DigitalTwinBackendType, ActiveConfig.DigitalTwinBackendParams))
    {
        return false;
    }

    return SaveConfigFile(GetConfigFilePath(Config.Name), Config);

}


bool UTurboTwinConfigManager::UpdateActiveDigitalTwinBackendConfig(TMap<FString, FString> Config)
{
    if (!IsDigitalTwinBackendActive()) return false;

    bool UpdateSuccess = false;
    if (DigitalTwinBackendCoreRef != nullptr)
    {
        UpdateSuccess = DigitalTwinBackendCoreRef->UpdateConnectionConfig(Config);
    }

    if (!UpdateSuccess)
    {
        return false;
    }

    ActiveConfig.DigitalTwinBackendParams = Config;

    return SaveConfigFile(GetConfigFilePath(ActiveConfig.Name), ActiveConfig);
}


bool UTurboTwinConfigManager::SetActiveDigitalTwinBackend(EDigitalTwinBackendType DigitalTwinType, TMap<FString, FString> Config) {

    if (!SetActiveDigitalTwinBackendType(DigitalTwinType))
    {
        return false;
    }

    if (DigitalTwinType != EDigitalTwinBackendType::None)
    {
        if (DigitalTwinBackendCoreRef != nullptr)
        {
            return DigitalTwinBackendCoreRef->InitializeBackend(Config);
        }
        return false;
    }

    return true;
}

bool UTurboTwinConfigManager::ValidateFullConfig(FFullConfig Config, FString& ErrorMessage) {

    bool bDTValid;
    if (Config.DigitalTwinBackendType != EDigitalTwinBackendType::None)
    {
        bDTValid = ValidateDigitalTwinConfig(Config.DigitalTwinBackendParams, Config.DigitalTwinBackendType);
    }
    else {
        bDTValid = true;
    }


    bool NameValid = !Config.Name.IsEmpty();

    if (!NameValid) {
        ErrorMessage += TEXT("Config name can not be empty.\n");
    }
    if (!bDTValid) {
        ErrorMessage += FString::Printf(TEXT("Digital twin Config is not valid"));
    }
    if (!NameValid || !bDTValid) {
        return false;
    }
    return true;
}


bool UTurboTwinConfigManager::ValidateDigitalTwinConfig(TMap<FString, FString> Config, EDigitalTwinBackendType Type)
{

    UDigitalTwinBackendSubsystem* DigitalTwinBackend;
    if (ActiveConfig.DigitalTwinBackendType == Type && DigitalTwinBackendCoreRef.IsValid())
    {
        DigitalTwinBackend = DigitalTwinBackendCoreRef.Get();
    }
    else
    {
        if (!GetDigitalTwinBackendSubsystemFromType(Type, DigitalTwinBackend))
        {
            return false;
        }
    }

    return DigitalTwinBackend->ValidateConnectionConfig(Config);
}


bool UTurboTwinConfigManager::DeserializeConfigFromJson(const TSharedPtr<FJsonObject>& JsonObject, FFullConfig& OutConfig)
{
    if (!JsonObject.IsValid())
    {
        return false;
    }

    //Parse Digital Twin Backend type to Enum
    FString DigitalTwinBackendTypeStr;
    bool DigitalTwinBackendTypeFound = false;
    if (JsonObject->TryGetStringField(TEXT("DigitalTwinBackendType"), DigitalTwinBackendTypeStr))
    {
        const FString EnumNameString{ TEXT("EDigitalTwinBackendType") };
        const UEnum* EnumFound = FindFirstObject<UEnum>(*EnumNameString, EFindFirstObjectOptions::None);
        if (EnumFound)
        {
            int32 Index{ EnumFound->GetIndexByNameString(DigitalTwinBackendTypeStr) };
            const EDigitalTwinBackendType DigitalTwinTypeCheck{ EDigitalTwinBackendType((uint8)Index) };

            // Check if the enum is valid
            if (UEnum::GetValueAsString(DigitalTwinTypeCheck) != TEXT("None"))
            {
                OutConfig.DigitalTwinBackendType = DigitalTwinTypeCheck;
                DigitalTwinBackendTypeFound = true;
            }
        }
    }
    if (!DigitalTwinBackendTypeFound)
    {
        OutConfig.DigitalTwinBackendType = EDigitalTwinBackendType::None;
    }

    // Parse DigitalTwinBackendParams
    const TSharedPtr<FJsonObject>* DigitalTwinBackendParamsObj;
    if (JsonObject->TryGetObjectField(TEXT("DigitalTwinBackendParams"), DigitalTwinBackendParamsObj))
    {
        for (const auto& Pair : (*DigitalTwinBackendParamsObj)->Values)
        {
            if (Pair.Value.IsValid() && Pair.Value->Type == EJson::String)
            {
                OutConfig.DigitalTwinBackendParams.Add(*Pair.Key, Pair.Value->AsString());
            }
        }
    }

    // Parse Active
    bool bActiveVal = false;
    if (JsonObject->TryGetBoolField(TEXT("Active"), bActiveVal))
    {
        OutConfig.Active = bActiveVal;
    }
    else
    {
        OutConfig.Active = false;
    }

    return true;
}

void UTurboTwinConfigManager::SerializeConfig(TSharedRef<TJsonWriter<>> Writer, const FFullConfig& Config)
{
    Writer->WriteObjectStart();

    // DigitalTwinBackendType
    FString DigitalTwinBackendTypeStr = StaticEnum<EDigitalTwinBackendType>()->GetNameStringByValue((int64)Config.DigitalTwinBackendType);
    Writer->WriteValue(TEXT("DigitalTwinBackendType"), DigitalTwinBackendTypeStr);


    //Only write if type is active
    if (Config.DigitalTwinBackendType != EDigitalTwinBackendType::None)
    {
        // DigitalTwinBackendParams
        Writer->WriteObjectStart(TEXT("DigitalTwinBackendParams"));
        for (const TPair<FString, FString>& Pair : Config.DigitalTwinBackendParams)
        {
            Writer->WriteValue(Pair.Key, Pair.Value);
        }
        Writer->WriteObjectEnd(); // End DigitalTwinBackendParams
    }


    // Active
    Writer->WriteValue(TEXT("Active"), Config.Active);

    Writer->WriteObjectEnd(); // End root object
}

FString UTurboTwinConfigManager::GetConfigDirectory() {

    FString RelativePath = FPaths::ProjectConfigDir() + "/" + "TurboTwin";
    FString AbsolutePath = FPaths::ConvertRelativePathToFull(RelativePath);
    return AbsolutePath;
}

FString UTurboTwinConfigManager::GetConfigFilePath(FString Name) {

    FString RelativePath = GetConfigDirectory() + "/" + Name + ".json";
    FString AbsolutePath = FPaths::ConvertRelativePathToFull(RelativePath);
    return AbsolutePath;
}

bool UTurboTwinConfigManager::LoadConfigFile(FString FilePath, FFullConfig& Config) {

    FString FileContent;
    if (FFileHelper::LoadFileToString(FileContent, *FilePath))
    {
        TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(FileContent);
        Config.Name = FPaths::GetBaseFilename(FilePath);

        TSharedPtr<FJsonObject> JsonObject;
        if (FJsonSerializer::Deserialize(Reader, JsonObject))
        {
            return DeserializeConfigFromJson(JsonObject, Config);
        }
    }
    return false;
}

bool UTurboTwinConfigManager::SaveConfigFile(FString FilePath, const FFullConfig& Config) {

    FString FileContent;
    TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&FileContent);
    SerializeConfig(Writer, Config);
    Writer->Close();
    return FFileHelper::SaveStringToFile(FileContent, *FilePath);
}
