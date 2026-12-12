// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonWriter.h"
#include "UtilityLibraries/FileHelperFunctions.h"

#include "StructsEnum/AuthenticationStructs.h"

#include "STDBIntegration/Public/STDBBackendSubsystem.h"

#include "TurboTwinConfigManager.generated.h"

    //General @Todo
    //@Todo - Rename class to have suffix Subsystem to follow Epic standard.
    //@Todo - Add loggers

/**
 * TurboTwin Config Manager Subsystem
 * This class manages the configuration files and digital twin backend module usage for the TurboTwin project.
 * Note: Source control functionality has been removed in the Spacetime migration.
 */
UCLASS(Category = "Config")
class TURBOTWIN_API UTurboTwinConfigManager : public UEngineSubsystem
{
    GENERATED_BODY()

public:

    /**
   * Retrieve display name, config parameter name and descriptions from a Digital twin backend type
   * @param DigitalTwinBackendType - The active Digital twin backend type to get info about.
   * @param OutDisplayName - Display name used
   * @param OutNameToDescriptionParams - Config parameter names and descriptions
   * @return True if successfully retrieved, otherwise false.
   */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool GetDigitalTwinBackendInfo(EDigitalTwinBackendType DigitalTwinBackendType, FString& OutDisplayName, TMap<FString, FString>& OutNameToDescriptionParams);


    /**
     * Get available config file paths
     * @return An array of available config file paths
     */
    UFUNCTION(BlueprintCallable, Category = "Config")
    TArray<FString> GetAvailableConfigPaths();

    /**
     * Get available config names
     * @return An array of available config names
     */
    UFUNCTION(BlueprintCallable, Category = "Config")
    TArray<FString> GetAvailableConfigNames();

    /**
     * Get all config files
     * @param Configs - Array to store all configuration files
     * @return True if successful, otherwise false
     */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool GetAllConfigFiles(TArray<FFullConfig>& Configs);


    /**
     * Get the active config file
     * @param Config - The active configuration file
     * @return True if successful, otherwise false
     */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool GetActiveConfigFile(FFullConfig& Config);

    /**
     * Get Active Name
     * @param Name - The active configuration name
     * @return True if successful, otherwise false
     */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool GetActiveConfigName(FString& Name);

    /**
    * Get the currently active Digital Twin Backend configuration as a map.
    * @param Config - A map that will be populated with the Digital Twin Backend configuration parameters.
    * @return True if successfully retrieved, otherwise false.
    */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool GetActiveDigitalTwinBackendConfig(TMap<FString, FString>& Config);

    /**
    * Check if digital twin backend is initiated and active
    * @return True if successfully retrieved, otherwise false.
    */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool IsDigitalTwinBackendActive();

    /**
    * Set the Digital twin Backend type type in use.
    * @param DigitalTwinType - The new active Digital Twin Backend type.
    * * @return True if successfully set, otherwise false.
    */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool  SetActiveDigitalTwinBackendType(EDigitalTwinBackendType DigitalTwinType);

    /**
    * Retrieve the Digital twin Backend type type in use.
    * @param DigitalTwinType - The active Digital Twin Backend type.
    * @return True if successfully retrieved, otherwise false.
    */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool GetActiveDigitalTwinBackendType(EDigitalTwinBackendType& DigitalTwinType);


    /**
     * Retrieve a reference to the currently active Digital Twin Backend subsystem.
     * @param DTCoreRef - A reference pointer that will point to the active Digital Twin Backend subsystem.
     * @return True if successfully retrieved, otherwise false.
     */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool GetActiveDigitalTwinBackendRef(UDigitalTwinBackendSubsystem*& DTCoreRef);

    /**
     * Create a new config file
     * @param Config - The configuration to save
     * @param ErrorMessage - Error message if operation fails
     * @param OverwriteIfExist - Whether to overwrite the file if it exists
     * @param SetNewConfigToActive - Whether to set the new config as active
     * @return True if successful, otherwise false
     */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool CreateNewConfigFile(FFullConfig Config, FString& ErrorMessage, bool OverwriteIfExist = true, bool SetNewConfigToActive = true);

    /**
     * Set a config file as active
     * @param Name - The name of the config file
     * @return True if successful, otherwise false
     */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool SetActiveConfigFile(FString Name);

    /**
     * Get a config by name
     * @param Name - The name of the config file
     * @param Config - The configuration data
     * @return True if successful, otherwise false
     */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool GetConfigByName(FString Name, FFullConfig& Config);

    /**
     * Delete a config by name
     * @param Name - The name of the config file
     * @return True if successful, otherwise false
     */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool DeleteConfigByName(FString Name);

    /**
     * Check if a config file exists
     * @param Name - The name of the config file
     * @return True if the config file exists, otherwise false
     */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool DoesConfigFileExist(FString Name);

    /**
     * Update the active configuration
     * @param Config - The new configuration
     * @param ErrorMessage - Error message if operation fails
     * @return True if successful, otherwise false
     */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool UpdateActiveConfig(FFullConfig Config, FString& ErrorMessage);

    /**
    * Updates the config on the active Digital Twin Backend subsystem.
    * @param Config - A map of configuration parameters for the selected backend.
    * @return True if the backend config was successfully set, false otherwise.
    */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool UpdateActiveDigitalTwinBackendConfig(TMap<FString, FString> Config);

    /**
     * Validate a full configuration
     * @param Config - The configuration to validate
     * @param ErrorMessage - Error message if validation fails
     * @return True if the configuration is valid, otherwise false
     */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool ValidateFullConfig(FFullConfig Config, FString& ErrorMessage);

    /**
    * Validate a Digital twin configuration
    * @param Config - The Digital twin configuration to validate
    * @param Type - Type of Digital twin backend configuration to validate
    * @return True if the configuration is valid, otherwise false
    */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool ValidateDigitalTwinConfig(TMap<FString, FString> Config, EDigitalTwinBackendType Type);

private:

    /**
     * Retrieves the directory where config files are stored.
     * @return A string representing the absolute path of the config directory.
     */
    FString GetConfigDirectory();

    /**
     * Constructs the full file path for a given config name.
     * @param Name - The name of the config file (without extension).
     * @return The full file path, including directories and extension.
     */
    FString GetConfigFilePath(FString Name);

    /**
     * Loads a configuration file from disk and parses it into a FFullConfig struct.
     * @param FilePath - The full path to the config file.
     * @param Config - Reference to a FFullConfig that will be populated if loading succeeds.
     * @return True if the file was loaded and parsed successfully, false otherwise.
     */
    bool LoadConfigFile(FString FilePath, FFullConfig& Config);

    /**
     * Saves a given configuration (FFullConfig) to disk as a JSON file.
     * @param FilePath - The full path to the config file.
     * @param Config - The configuration data to save.
     * @return True if saving succeeded, false otherwise.
     */
    bool SaveConfigFile(FString FilePath, const FFullConfig& Config);

    /**
     * Deserializes a JSON object into a FFullConfig struct.
     * @param JsonObject - The JSON object to parse.
     * @param OutConfig - Reference to a FFullConfig that will be filled if parsing is successful.
     * @return True if deserialization succeeded, false otherwise.
     */
    bool DeserializeConfigFromJson(const TSharedPtr<FJsonObject>& JsonObject, FFullConfig& OutConfig);

    /**
     * Serializes a FFullConfig struct into JSON format and writes it using the provided TJsonWriter.
     * @param Writer - The JSON writer that outputs the serialized JSON.
     * @param Config - The configuration data to serialize.
     */
    void SerializeConfig(TSharedRef<TJsonWriter<>> Writer, const FFullConfig& Config);

    /**
     * Sets the currently active Digital Twin Backend. Shuts down any previously active backend and initializes the new one.
     * @param DigitalTwinType - The enum value representing the chosen Digital Twin backend type.
     * @param Config - A map of configuration parameters for the selected backend.
     * @return True if the backend was successfully set and initialized, false otherwise.
     */
    bool SetActiveDigitalTwinBackend(EDigitalTwinBackendType DigitalTwinType, TMap<FString, FString> Config);

    /**
   * Retrieve the Digital Twin Backend subsystem by type
   * @param DigitalTwinType - The Digital Twin Backend type.
   * * @return True if successfully retrived, otherwise false.
   */
    UFUNCTION(BlueprintCallable, Category = "Config")
    bool GetDigitalTwinBackendSubsystemFromType(EDigitalTwinBackendType DigitalTwinType, UDigitalTwinBackendSubsystem*& OutDigitalTwinSubsystem);


    /**
     * The currently active configuration data loaded from a config file.
     */
    UPROPERTY()
    FFullConfig ActiveConfig;


    UPROPERTY()
    TWeakObjectPtr <UDigitalTwinBackendSubsystem> DigitalTwinBackendCoreRef;

    /**
     * Whether an active configuration has been set.
     * True if an active config is currently loaded, false if not.
     */
    bool ActiveConfigSet = false;

};
