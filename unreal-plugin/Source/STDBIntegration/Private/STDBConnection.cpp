// Copyright 2026 Arvikasoft.

#include "STDBConnection.h"

#include "Connection/DbConnectionBase.h"
#include "Connection/DbConnectionBuilder.h"
#include "STDBIntegration/Public/STDBBackendSubsystem.h"
#include "Handlers/LogHandler.h"
#include "Types/Builtins.h"
#include "Connection/Credentials.h"
#include "Async/Async.h"
#include "TurboTwinConfigOverrides.h"

void USTDBConnection::ConnectToSpacetimeDBLocal()
{
    if (STDBConnection)
    {
        Handlers::LogHandler::AddMessageToLog("Already connected to SpacetimeDB.", ELogMessageType::Default);
        return;
    }

    USTDBBackendSubsystem* STDBSubsystem = GEngine->GetEngineSubsystem<USTDBBackendSubsystem>();
    if (!STDBSubsystem)
    {
        Handlers::LogHandler::AddMessageToLog("STDBSubsystem error", ELogMessageType::Error);
        return;
    }

    TMap<FString, FString> ConfigMap;
    if (!STDBSubsystem->GetConnectionConfig(ConfigMap))
    {
        Handlers::LogHandler::AddMessageToLog("Authentication information is not set in SpacetimeDB configuration.", ELogMessageType::Error);
        return;
    }

    const FString* Host = ConfigMap.Find(TEXT("Host"));
    const FString* ModuleName = ConfigMap.Find(TEXT("ModuleName"));
    if (!Host || !ModuleName || Host->IsEmpty() || ModuleName->IsEmpty())
    {
        Handlers::LogHandler::AddMessageToLog("Authentication failed: Missing parameters.", ELogMessageType::Error);
        return;
    }

    ConnectToSpacetimeDB(*Host, *ModuleName);
}


void USTDBConnection::ConnectToSpacetimeDBServer()
{
    if (STDBConnection)
    {
        Handlers::LogHandler::AddMessageToLog("Already connected to SpacetimeDB.", ELogMessageType::Default);
        return;
    }

    USTDBBackendSubsystem* STDBSubsystem = GEngine->GetEngineSubsystem<USTDBBackendSubsystem>();
    if (!STDBSubsystem)
    {
        Handlers::LogHandler::AddMessageToLog("STDBSubsystem error", ELogMessageType::Error);
        return;
    }

    TMap<FString, FString> ConfigMap;
    if (!STDBSubsystem->GetConnectionConfig(ConfigMap))
    {
        Handlers::LogHandler::AddMessageToLog("Authentication information is not set in STDB configuration.", ELogMessageType::Error);
        return;
    }

    const FString* Host = ConfigMap.Find(TEXT("Host"));
    const FString* ModuleName = ConfigMap.Find(TEXT("ModuleName"));
    if (!Host || !ModuleName || Host->IsEmpty() || ModuleName->IsEmpty())
    {
        Handlers::LogHandler::AddMessageToLog("Authentication failed: Missing parameters.", ELogMessageType::Error);
        return;
    }

    ConnectToSpacetimeDB(*Host, *ModuleName, AuthToken);
}

void USTDBConnection::ConnectToSpacetimeDB(FString Host, FString ModuleName, const FString Token)
{
    if (Host == "" || ModuleName == "")
    {
        Handlers::LogHandler::AddMessageToLog("Authentication failed: Missing parameters.", ELogMessageType::Error);
        return;
    }
    if (!TurboTwinConfig::AllowTokenConnection(Host))
    {
        return;
    }

    UCredentials::Init(".spacetime_turbotwin");
    const FString SaveToken = UCredentials::LoadToken();

    STDBConBuilder = NewObject<UDbConnectionBuilderBase>(this);
    if (Token != "") {
        STDBConBuilder->WithUriBase(*Host)->WithDatabaseNameBase(*ModuleName)->WithTokenBase(Token);
    }
    else {
        STDBConBuilder->WithUriBase(*Host)->WithDatabaseNameBase(*ModuleName);
    }

    // Bind handlers on the builder
    FOnConnectBaseDelegate OnConnectDelegate;
    OnConnectDelegate.BindUFunction(this, TEXT("HandleOnConnect"));
    STDBConBuilder->OnConnectBase(OnConnectDelegate);

    FOnConnectErrorDelegate OnConnectErrorDelegate;
    OnConnectErrorDelegate.BindUFunction(this, TEXT("HandleOnConnectError"));
    STDBConBuilder->OnConnectErrorBase(OnConnectErrorDelegate);

    // Build and hold onto the connection
    STDBConnection = NewObject<UDbConnectionBase>(this);
    STDBConnection = STDBConBuilder->BuildConnection(NewObject<UDbConnectionBase>(this));
    if (STDBConnection) {
        STDBConnection->AddToRoot();
    }
}

void USTDBConnection::DisconnectFromSpacetimeDB(UDbConnectionBase* Connection, UDbConnectionBuilderBase* BuilderBase)
{
    if (Connection)
    {
        Connection->ConditionalBeginDestroy();
        Connection = nullptr;
        BuilderBase = nullptr;

        Handlers::LogHandler::AddMessageToLog("Disconnected from SpacetimeDB.", ELogMessageType::Default);
    }
    else
    {
        Handlers::LogHandler::AddMessageToLog("No active SpacetimeDB connection to disconnect.", ELogMessageType::Warning);
    }
}

void USTDBConnection::ReconnectToSpacetimeDB(UDbConnectionBase* Connection, UDbConnectionBuilderBase* BuilderBase, bool bIsServer)
{
    DisconnectFromSpacetimeDB(Connection, BuilderBase);
    if (bIsServer) {
        ConnectToSpacetimeDBServer();
    }
    else
    {
        ConnectToSpacetimeDBLocal();
    }
}

void USTDBConnection::SetAuthToken(FString Token)
{
    AuthToken = Token;
}

void USTDBConnection::HandleOnConnect(UDbConnectionBase* Connection, const FSpacetimeDBIdentity& Identity, const FString& Token)
{
    FString IdentityString = *Identity.ToHex();
    Handlers::LogHandler::AddMessageToLog("Connected to SpacetimeDB! Identity: " + IdentityString, ELogMessageType::Success);

    OnConnected.Broadcast(Connection, Identity, Token);
}

void USTDBConnection::HandleOnConnectError(const FString& ErrorMessage)
{
    Handlers::LogHandler::AddMessageToLog("Connection failed: " + ErrorMessage, ELogMessageType::Error);

    OnConnectionError.Broadcast(ErrorMessage);
}