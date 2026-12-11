// Copyright 2026 Arvikasoft.

#include "OrganizationConnectionCreator.h"
#include "ModuleBindings/TToSpacetimeDBClient.g.h"
#include "TurboTwinConfigOverrides.h"

UTToDbConnection* CreateOrganizationConnection(
    const FString& Uri,
    const FString& ModuleName,
    const FString& Token,
    UObject* CallbackTarget,
    const FName& OnConnectFunctionName,
    const FName& OnDisconnectFunctionName)
{
    if (!TurboTwinConfig::AllowTokenConnection(Uri))
    {
        return nullptr;
    }

    FTToOnConnectDelegate ConnectDelegate;
    ConnectDelegate.BindUFunction(CallbackTarget, OnConnectFunctionName);

    FTToOnDisconnectDelegate DisconnectDelegate;
    DisconnectDelegate.BindUFunction(CallbackTarget, OnDisconnectFunctionName);

    UTToDbConnectionBuilder* Builder = UTToDbConnection::Builder();
    Builder->WithUri(Uri)
        ->WithDatabaseName(ModuleName)
        ->WithToken(Token)
        ->OnConnect(ConnectDelegate)
        ->OnDisconnect(DisconnectDelegate);

    UTToDbConnection* Connection = Builder->Build();
    Connection->SetAutoTicking(true);

    return Connection;
}

bool IsOrganizationConnectionActive(UTToDbConnection* Connection)
{
    return Connection && Connection->IsActive();
}

void DisconnectOrganizationConnection(UTToDbConnection* Connection)
{
    if (Connection)
    {
        Connection->Disconnect();
    }
}
