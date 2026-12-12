// Copyright 2026 Arvikasoft.


#include "Widgets/TwinManagerWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Handlers/TwinFunctionLibrary.h"
#include "Handlers/LogHandler.h"
#include "DigitalTwinManager.h"
// Spacetime includes
#include "STDBConnectionManager.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/Types/TTcDigitalTwinType.g.h"
#include "ModuleBindings/Tables/TTcDigitalTwinTable.g.h"
#include "ProjectSettings/TurboTwinProjectSettings.h"

void UTwinManagerWidget::NativeConstruct()
{
	Super::NativeConstruct();

	TwinGroupListRef = (UScrollBox*)GetWidgetFromName(TEXT("TwinGroupList"));
}

void UTwinManagerWidget::UpdateManager()
{
    Handlers::LogHandler::AddMessageToLog(TEXT("[UMG] UTwinManagerWidget::UpdateManager() called"), ELogMessageType::Default);

    // Get twins directly from Spacetime - no conversion needed
    TArray<FTTcDigitalTwinType> AllTwins;

    USTDBConnectionManager* ConnectionManager = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;

    // Determine effective connection name:
    // 1. Use the first active connection
    // 2. Fall back to settings default if no active connections
    FString EffectiveConnectionName;
    if (ConnectionManager)
    {
        TArray<FString> ActiveConnections = ConnectionManager->GetActiveConnectionIds();
        if (ActiveConnections.Num() > 0)
        {
            EffectiveConnectionName = ActiveConnections[0];
            Handlers::LogHandler::AddMessageToLog(FString::Printf(TEXT("[UMG] Using first active connection: '%s'"), *EffectiveConnectionName), ELogMessageType::Default);
        }
        else if (UTurboTwinProjectSettings* Settings = UTurboTwinProjectSettings::Get())
        {
            EffectiveConnectionName = Settings->DefaultProjectName;
            Handlers::LogHandler::AddMessageToLog(FString::Printf(TEXT("[UMG] No active connections, using settings default: '%s'"), *EffectiveConnectionName), ELogMessageType::Default);
        }
    }

    Handlers::LogHandler::AddMessageToLog(FString::Printf(TEXT("[UMG] Using connection name: '%s'"), *EffectiveConnectionName), ELogMessageType::Default);

    if (ConnectionManager && !EffectiveConnectionName.IsEmpty())
    {
        UTTcDbConnection* Conn = ConnectionManager->GetCoreConnection(EffectiveConnectionName);
        if (Conn && Conn->Db && Conn->Db->DigitalTwin)
        {
            // Iterate through all digital twins from Spacetime - use directly, no conversion
            AllTwins = Conn->Db->DigitalTwin->Iter();
            Handlers::LogHandler::AddMessageToLog(FString::Printf(TEXT("[UMG] Loaded %d twins from Spacetime"), AllTwins.Num()), ELogMessageType::Success);
        }
        else
        {
            Handlers::LogHandler::AddMessageToLog(TEXT("[UMG] Spacetime connection or DigitalTwin table not available"), ELogMessageType::Warning);
        }
    }
    else
    {
        Handlers::LogHandler::AddMessageToLog(TEXT("[UMG] ConnectionManager not available or no connection name"), ELogMessageType::Warning);
    }

    // Add pending new twins to the list
    for (const FTTcDigitalTwinType& Twin : PendingNewTwins)
    {
        AllTwins.Add(Twin);
    }

    STDBTwinGroups.Empty();
    if (TwinGroupListRef)
    {
        TwinGroupListRef->ClearChildren();
    }

    // Group twins by Dtmi (model ID) using native Spacetime types
    for (const FTTcDigitalTwinType& Twin : AllTwins)
    {
        bool bFound = false;
        for (FTwinGroup& TwinGroup : STDBTwinGroups)
        {
            if (TwinGroup.Dtmi == Twin.Dtmi)
            {
                TwinGroup.Twins.Add(Twin);
                bFound = true;
                break;
            }
        }

        if (!bFound)
        {
            FTwinGroup NewGroup(Twin.Dtmi);
            NewGroup.Twins.Add(Twin);
            STDBTwinGroups.Add(NewGroup);
        }
    }

    // Generate twin groups
    FillTwinGroups(STDBTwinGroups);

    PendingNewTwins.Empty();
}


void UTwinManagerWidget::GetTwinData(ATwinActor* ActorRef, FString& TwinId, FString& ModelId, FString& TwinData)
{
	if (ActorRef)
	{
		// Get TwinId and ModelId (Dtmi) from actor
		TwinId = ActorRef->GetTwinId();
		ModelId = ActorRef->GetModelId();
		// TwinData is no longer populated as properties come from Spacetime directly
		TwinData = TEXT("");
	}
}

void UTwinManagerWidget::FillTwinGroups(const TArray<FTwinGroup>& InTwinGroups)
{
	// Base implementation is empty - override in child classes
}

void UTwinManagerWidget::TwinSelectedEvent_Implementation(const FString& TwinId)
{
	// Base implementation is empty - override in child classes or Blueprint
}