// Copyright 2026 Arvikasoft.

#include "MultiplayerConnectionCreator.h"
#include "ModuleBindings/TmpSpacetimeDBClient.g.h"
#include "TurboTwinConfigOverrides.h"

UTmpDbConnection* CreateMultiplayerConnection(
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

    FTmpOnConnectDelegate ConnectDelegate;
    ConnectDelegate.BindUFunction(CallbackTarget, OnConnectFunctionName);

    FTmpOnDisconnectDelegate DisconnectDelegate;
    DisconnectDelegate.BindUFunction(CallbackTarget, OnDisconnectFunctionName);

    UTmpDbConnectionBuilder* Builder = UTmpDbConnection::Builder();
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

    UTmpDbConnection* Connection = Builder->Build();
    Connection->SetAutoTicking(true);

    return Connection;
}

bool IsMultiplayerConnectionActive(UTmpDbConnection* Connection)
{
    return Connection && Connection->IsActive();
}

void DisconnectMultiplayerConnection(UTmpDbConnection* Connection)
{
    if (Connection)
    {
        Connection->Disconnect();
    }
}
