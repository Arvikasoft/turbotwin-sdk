// Copyright 2026 Arvikasoft.

#include "TelemetryConnectionCreator.h"
#include "ModuleBindings/TTtSpacetimeDBClient.g.h"
#include "TurboTwinConfigOverrides.h"

UTTtDbConnection* CreateTelemetryConnection(
    const FString& Uri,
    const FString& ModuleName,
    const FString& Token,
    UObject* CallbackTarget,
    const FName& OnConnectFunctionName,
    const FName& OnDisconnectFunctionName,
    const FName& OnConnectErrorFunctionName)
{
    if (!TurboTwinConfig::AllowTokenConnection(Uri))
    {
        return nullptr;
    }

    FTTtOnConnectDelegate ConnectDelegate;
    ConnectDelegate.BindUFunction(CallbackTarget, OnConnectFunctionName);

    FTTtOnDisconnectDelegate DisconnectDelegate;
    DisconnectDelegate.BindUFunction(CallbackTarget, OnDisconnectFunctionName);

    UTTtDbConnectionBuilder* Builder = UTTtDbConnection::Builder();
    Builder->WithUri(Uri)
        ->WithDatabaseName(ModuleName)
        ->WithToken(Token)
        ->OnConnect(ConnectDelegate)
        ->OnDisconnect(DisconnectDelegate);

    // A failed handshake (e.g. a 502 from the gateway) never reaches OnDisconnect: the SDK
    // reports it only here, and without a handler nothing learns the socket is dead.
    if (!OnConnectErrorFunctionName.IsNone())
    {
        FOnConnectErrorDelegate ConnectErrorDelegate;
        ConnectErrorDelegate.BindUFunction(CallbackTarget, OnConnectErrorFunctionName);
        Builder->OnConnectError(ConnectErrorDelegate);
    }

    UTTtDbConnection* Connection = Builder->Build();
    Connection->SetAutoTicking(true);

    return Connection;
}

bool IsTelemetryConnectionActive(UTTtDbConnection* Connection)
{
    return Connection && Connection->IsActive();
}

void DisconnectTelemetryConnection(UTTtDbConnection* Connection)
{
    if (Connection)
    {
        Connection->Disconnect();
    }
}
