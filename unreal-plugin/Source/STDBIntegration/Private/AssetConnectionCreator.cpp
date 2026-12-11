// Copyright 2026 Arvikasoft.

#include "AssetConnectionCreator.h"
#include "ModuleBindings/TTaSpacetimeDBClient.g.h"
#include "TurboTwinConfigOverrides.h"

UTTaDbConnection* CreateAssetConnection(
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

    FTTaOnConnectDelegate ConnectDelegate;
    ConnectDelegate.BindUFunction(CallbackTarget, OnConnectFunctionName);

    FTTaOnDisconnectDelegate DisconnectDelegate;
    DisconnectDelegate.BindUFunction(CallbackTarget, OnDisconnectFunctionName);

    UTTaDbConnectionBuilder* Builder = UTTaDbConnection::Builder();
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

    UTTaDbConnection* Connection = Builder->Build();
    Connection->SetAutoTicking(true);

    return Connection;
}

bool IsAssetConnectionActive(UTTaDbConnection* Connection)
{
    return Connection && Connection->IsActive();
}

void DisconnectAssetConnection(UTTaDbConnection* Connection)
{
    if (Connection)
    {
        Connection->Disconnect();
    }
}
