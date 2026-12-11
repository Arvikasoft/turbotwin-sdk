// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"
#include "StructsEnum/UtilityEnums.h"
#include "StructsEnums/DTDLModel.h"

#include "TurboTwinComponentHandler.generated.h"



UCLASS()
class TURBOTWIN_API UTurboTwinComponentHandler : public UEngineSubsystem
{
	GENERATED_BODY()

    //General @Todo
    //@Todo - Class name is confusing, change to Subsystem suffix instead of handler like the rest of the subsystems.
    //@Todo - Is hardcoding the component as a string really the best way to implement this?
    //@Todo - Long and unclear funcion names

public:

    UTurboTwinComponentHandler();

    //Set the boolean for ComponentExistInDataSource
    UFUNCTION(BlueprintCallable, Category = "DTBridgeComponent")
    void SetComponentExistInDataSource(EDataSource DataSource, bool ModelExist);

    //Get the boolean ComponentExistInDataSource
    UFUNCTION(BlueprintCallable, Category = "TurboTwinComponent")
    bool GetComponentExistInDataSource(EDataSource DataSource);
    
    //Returns true if model contains the TurboTwinComponent
    UFUNCTION(BlueprintCallable, Category = "TurboTwinComponent")
    bool DoesModelHaveTurboTwinComponent(FDTDLModel Model);
    
    //Add the TurboTwinComponent to a model. Returns false if component already exist
    UFUNCTION(BlueprintCallable, Category = "TurboTwinComponent")
    bool AddTurboTwinComponentToModel(FDTDLModel& Model);
    
    //TurboTwinComponent is only needed when it does not extend form another model
    UFUNCTION(BlueprintCallable, Category = "TurboTwinComponent")
    bool DoesModelNeedTheTurboTwinComponent(FDTDLModel Model);
    
    //Get the TurboTwinDTDL as String
    UFUNCTION(BlueprintCallable, Category = "TurboTwinComponent")
    FString GetTurboTwinDTDLString();
    
    //Get the TurboTwinDTDL as struct
    UFUNCTION(BlueprintCallable, Category = "TurboTwinComponent")
    FDTDLModel GetTurboTwinDTDLStruct();
    
    //Get the TurboTwinComponent as String
    UFUNCTION(BlueprintCallable, Category = "TurboTwinComponent")
    FString GetTurboTwinComponentString();
    
    //Get the TurboTwinComponent as Struct
    UFUNCTION(BlueprintCallable, Category = "TurboTwinComponent")
    FDTDLComponent GetTurboTwinComponentStruct();


private:

    UPROPERTY();
    TMap<EDataSource, bool> ComponentExistInDataSource;

    UPROPERTY();
    FString TurboTwinDTDLString = TEXT(
        "{\n"
        "    \"@context\": \"dtmi:dtdl:context;3\",\n"
        "    \"@id\": \"dtmi:ArvikaSoft:TurboTwinComponent;1\",\n"
        "    \"@type\": \"Interface\",\n"
        "    \"contents\": [\n"
        "        {\n"
        "            \"@type\": \"Property\",\n"
        "            \"name\": \"geoLocation\",\n"
        "            \"schema\": \"point\",\n"
        "            \"description\": \"2D geographical location in GeoJSON format.\"\n"
        "        },\n"
        "        {\n"
        "            \"@type\": \"Property\",\n"
        "            \"name\": \"geoLocationPolygon\",\n"
        "            \"schema\": \"polygon\",\n"
        "            \"description\": \"Geographical bounds in GeoJSON polygon format.\"\n"
        "        },\n"
        "        {\n"
        "            \"@type\": \"Property\",\n"
        "            \"name\": \"geoLocationPolygonHeight\",\n"
        "            \"schema\": \"float\",\n"
        "            \"description\": \"Height used by the geoLocationPolygon\"\n"
        "        },\n"
        "        {\n"
        "            \"@type\": \"Property\",\n"
        "            \"name\": \"ActorQueryString\",\n"
        "            \"schema\": \"string\",\n"
        "            \"description\": \"Query string to find actors based on metadata and mesh name.\"\n"
        "        },\n"
        "        {\n"
        "            \"@type\": \"Property\",\n"
        "            \"name\": \"PollTimer\",\n"
        "            \"schema\": {\n"
        "                \"@type\": \"Map\",\n"
        "                \"mapKey\": {\n"
        "                    \"name\": \"Source\",\n"
        "                    \"schema\": \"string\"\n"
        "                },\n"
        "                \"mapValue\": {\n"
        "                    \"name\": \"Timer\",\n"
        "                    \"schema\": \"float\"\n"
        "                }\n"
        "            },\n"
        "            \"writable\": true\n"
        "        }\n"
        "    ]\n"
        "}\n"
    );


    UPROPERTY();
    FDTDLModel TurboTwinDTDLStruct;

    UPROPERTY();
    FString TurboTwinComponentString = TEXT(
        "{\n"
        "    \"@type\": \"Component\",\n"
        "    \"name\": \"TurboTwinComponent\",\n"
        "    \"schema\": \"dtmi:ArvikaSoft:TurboTwinComponent;1\"\n"
        "}\n"
    );

    UPROPERTY();
    FDTDLComponent TurboTwinComponentStruct;

};
