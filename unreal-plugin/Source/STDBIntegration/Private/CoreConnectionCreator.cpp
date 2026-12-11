// Copyright 2026 Arvikasoft.

#include "CoreConnectionCreator.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "TurboTwinConfigOverrides.h"

UTTcDbConnection* CreateCoreConnection(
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

    FTTcOnConnectDelegate ConnectDelegate;
    ConnectDelegate.BindUFunction(CallbackTarget, OnConnectFunctionName);

    FTTcOnDisconnectDelegate DisconnectDelegate;
    DisconnectDelegate.BindUFunction(CallbackTarget, OnDisconnectFunctionName);

    UTTcDbConnectionBuilder* Builder = UTTcDbConnection::Builder();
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

    UTTcDbConnection* Connection = Builder->Build();
    Connection->SetAutoTicking(true);

    return Connection;
}
