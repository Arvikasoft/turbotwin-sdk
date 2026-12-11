// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"
#include "DigitalTwinBackendSubsystem.generated.h"

/**
 * Base class for Digital Twin Backend integrations.
 * Extend this class in specific modules to implement functionality for backends like SpacetimeDB.
 */
UCLASS(Blueprintable)
class TURBOTWINCOMMON_API UDigitalTwinBackendSubsystem : public UEngineSubsystem
{
	GENERATED_BODY()


public:
    /** Virtual destructor */
    virtual ~UDigitalTwinBackendSubsystem() {}

    /** Initialize the backend connection */
    UFUNCTION(BlueprintCallable, Category = "DigitalTwinBackend")
    virtual bool InitializeBackend(const TMap<FString, FString>& Config)
        PURE_VIRTUAL(UDigitalTwinBackendSubsystem::InitializeBackend, return false;);

    /** Shutdown the Digital twin backend class, cleaning up resources and closing connections. */
    UFUNCTION(BlueprintCallable, Category = "DigitalTwinBackend")
    virtual bool ShutdownBackend()
        PURE_VIRTUAL(UDigitalTwinBackendSubsystem::ShutdownBackend, return false;);

    /** Get parameter name and descriptions */
    UFUNCTION(BlueprintCallable, Category = "DigitalTwinBackend")
    virtual bool GetConfigParamsNameAndDescription(TMap<FString, FString>& OutNameToDescription)
        PURE_VIRTUAL(UDigitalTwinBackendSubsystem::GetConfigParamsNameAndDescription, return false;);

    /** Get Source Control name */
    UFUNCTION(BlueprintCallable, Category = "DigitalTwinBackend")
    virtual FString GetDigitalTwinBackendName() {return DigitalTwinBackendName; }

    /** Validate the current backend configuration */
    UFUNCTION(BlueprintCallable, Category = "DigitalTwinBackend")
    virtual bool ValidateConnectionConfig(const TMap<FString, FString>& Config)
        PURE_VIRTUAL(UDigitalTwinBackendSubsystem::ValidateConnectionConfig, return false;);

    /** Set the current backend configuration if valid*/
    UFUNCTION(BlueprintCallable, Category = "DigitalTwinBackend")
    virtual bool UpdateConnectionConfig(const TMap<FString, FString>& Config)
        PURE_VIRTUAL(UDigitalTwinBackendSubsystem::UpdateConnectionConfig, return false;);

    /** Get current configuration  */
    UFUNCTION(BlueprintCallable, Category = "DigitalTwinBackend")
    virtual bool GetConnectionConfig(TMap<FString, FString>& OutConfig)
        PURE_VIRTUAL(UDigitalTwinBackendSubsystem::GetConnectionConfig, return false;);

    /** Check if the config is set and is valid */
    UFUNCTION(BlueprintCallable, Category = "DigitalTwinBackend")
    virtual bool HasValidConfiguration()
        PURE_VIRTUAL(UDigitalTwinBackendSubsystem::HasValidConfiguration, return false;);



protected:

    /** Check if the config is set */
    bool bIsConfigSet;

    /** Digital twin backend name */
    FString DigitalTwinBackendName;

    /** Generic funcion to get name and tooltip from a struct, used by child class GetConfigParamsNameAndDescription */
    template<typename TypeStruct>
    void GetStructFields(TMap<FString, FString>& OutNameToDescription)
    {
        // Ensure that TypeStruct is a USTRUCT
        UScriptStruct* Struct = TypeStruct::StaticStruct();
        if (!Struct)
        {
            return;
        }

        for (TFieldIterator<FProperty> It(Struct); It; ++It)
        {
            FProperty* Property = *It;
            if (Property)
            {
                FString PropertyName = Property->GetName();

                FString ToolTip;
#if WITH_METADATA
                // Attempt to get a tooltip (ToolTip metadata)
                ToolTip = Property->GetMetaData(TEXT("ToolTip"));
#endif
                if (ToolTip.IsEmpty())
                {
                    // If no ToolTip is found, fall back to property name
                    ToolTip = PropertyName;
                }

                OutNameToDescription.Add(PropertyName, ToolTip);
            }
        }
    }
};
