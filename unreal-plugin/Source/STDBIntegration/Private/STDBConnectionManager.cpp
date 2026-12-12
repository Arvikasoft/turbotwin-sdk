// Copyright 2026 Arvikasoft.

#include "STDBConnectionManager.h"
#include "Connection/Credentials.h"
#include "Connection/DbConnectionBase.h"  // For common connection operations
#include "CoreConnectionCreator.h"
#include "TelemetryConnectionCreator.h"
#include "MultiplayerConnectionCreator.h"
#include "AssetConnectionCreator.h"
#include "STDBOrganizationSubsystem.h"
#include "STDBReconnectController.h"
#include "TurboTwinConfigOverrides.h"
#include "HAL/IConsoleManager.h"

// Include only Core bindings here (needed for table access and other operations)
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"

// SimulateSocketDrop needs the complete telemetry/multiplayer connection types to reach
// their UDbConnectionBase::Disconnect(); the header only forward-declares them.
#include "ModuleBindings/TTtSpacetimeDBClient.g.h"
#include "ModuleBindings/TmpSpacetimeDBClient.g.h"

#include "ModuleBindings/Tables/TTcDigitalTwinTable.g.h"
#include "ModuleBindings/Tables/TTcTurbotwinMetadataTable.g.h"

#include "ModuleBindings/Tables/TTcPrimitivePropertyBoolTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyByteTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyBytesTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDateTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDateTimeTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDecimalTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDoubleTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyDurationTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyFloatTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyIntegerTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyLongTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyShortTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyStringTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyTimeTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUnsignedByteTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUnsignedIntegerTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUnsignedLongTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUnsignedShortTable.g.h"
#include "ModuleBindings/Tables/TTcPrimitivePropertyUuidTable.g.h"

#include "ModuleBindings/Tables/TTcTwinPropertyTable.g.h"

FString FSpacetimeConnectionParams::GetMultiplayerModuleName()
{
    // Org name resolution lives in TurboTwinConfig so cmdline overrides (-TurboTwinOrg=)
    // work consistently across modules.
    return FString::Printf(TEXT("%s-mp"), *TurboTwinConfig::GetOrganizationName().ToLower());
}

FString FSpacetimeConnectionParams::GetAssetModuleName()
{
    return FString::Printf(TEXT("%s-assets"), *TurboTwinConfig::GetOrganizationName().ToLower());
}


void USTDBConnectionManager::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);

    // Shared reconnect scheduler (backoff/ticker/retry state). Defaults reproduce the
    // historical behavior: base 2s, cap 30s, give up after 10 attempts.
    ReconnectController = NewObject<USTDBReconnectController>(this);

    // Try to bind auth delegates now; if not available yet, they'll be bound lazily
    if (UWorkOSAuthSubsystem* AuthSubsystem = GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>())
    {
        EnsureAuthDelegatesBound(AuthSubsystem);
    }

    // Default: Must use auth
    bUseAuthentication = true;
    bRequireAuthForConnection = true;
}

void USTDBConnectionManager::EnsureAuthDelegatesBound(UWorkOSAuthSubsystem* AuthSubsystem)
{
    if (bAuthDelegatesBound || !AuthSubsystem)
    {
        return;
    }

    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Binding auth subsystem delegates"));

    AuthSubsystem->OnTokenExpiringSoon.AddDynamic(this, &USTDBConnectionManager::OnAuthTokenExpiringSoon);
    AuthSubsystem->OnTokenExpired.AddDynamic(this, &USTDBConnectionManager::OnAuthTokenExpired);
    AuthSubsystem->OnTokenUpdated.AddDynamic(this, &USTDBConnectionManager::OnAuthTokenUpdated);
    AuthSubsystem->OnLoginSuccess.AddDynamic(this, &USTDBConnectionManager::OnAuthLoginSuccess);
    AuthSubsystem->OnLoginFailure.AddDynamic(this, &USTDBConnectionManager::OnAuthLoginFailure);

    bAuthDelegatesBound = true;
}

void USTDBConnectionManager::Deinitialize()
{
    DisconnectAll();

    // Unbind auth subsystem delegates
    if (bAuthDelegatesBound)
    {
        if (UWorkOSAuthSubsystem* AuthSubsystem = GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>())
        {
            AuthSubsystem->OnTokenExpiringSoon.RemoveDynamic(this, &USTDBConnectionManager::OnAuthTokenExpiringSoon);
            AuthSubsystem->OnTokenExpired.RemoveDynamic(this, &USTDBConnectionManager::OnAuthTokenExpired);
            AuthSubsystem->OnTokenUpdated.RemoveDynamic(this, &USTDBConnectionManager::OnAuthTokenUpdated);
            AuthSubsystem->OnLoginSuccess.RemoveDynamic(this, &USTDBConnectionManager::OnAuthLoginSuccess);
            AuthSubsystem->OnLoginFailure.RemoveDynamic(this, &USTDBConnectionManager::OnAuthLoginFailure);
        }
        bAuthDelegatesBound = false;
    }

    Super::Deinitialize();
}

void USTDBConnectionManager::ConnectToSpacetimeDB(const FString& ConnectionId, const FString& Uri, const FString& Token, const bool& bIsManagement)
{
	// Initialize credential storage
    UCredentials::Init(TEXT(".TurboTwinToken"));

    // Prepare connection parameters
    FSpacetimeConnectionParams ConnectionParams;
    ConnectionParams.ConnectionName = ConnectionId;
    ConnectionParams.Uri = Uri;

    ManagementConnectionName = ConnectionId;
    bIsManagementConnection = bIsManagement;


    // Determine which token to use
    bool bTryLoadCredentialToken = false;
    FString EffectiveToken;
    if (Token.IsEmpty())
    {
        if (bUseAuthentication)
        {
            UWorkOSAuthSubsystem* AuthSubsystem = GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>();
            if (AuthSubsystem)
            {
                // Ensure delegates are bound (handles case where auth subsystem wasn't ready during Initialize)
                EnsureAuthDelegatesBound(AuthSubsystem);

                if (AuthSubsystem->HasValidToken())
                {
                    EffectiveToken = AuthSubsystem->GetIdToken();
                    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Using token from auth subsystem (length: %d)"), EffectiveToken.Len());
                }
                else if (bRequireAuthForConnection)
                {
					PendingConnectionAfterLogin.Add(ConnectionParams);
                    if(AuthSubsystem->IsLoginInProgress())
                    {
                        // LOCAL WIP (do not commit): a login is already running.
                        // Just queue this connection and return — OnAuthLoginSuccess
                        // drains PendingConnectionAfterLogin for every queued module.
                        // The previous code cancelled + restarted here, which made
                        // concurrent module connects (Core/Telemetry/Org/MP/Asset/Bug)
                        // cancel each other's browser flow -> "Login cancelled by user"
                        // storm, and the cancel cleared the whole pending list.
                        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Login already in progress; queued connection and waiting for it to complete."));
                        return;
                    }
                    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Authentication is required. Starting login."));
                    AuthSubsystem->StartLogin();
                    return;
                }
            }
            else
            {
                if (bRequireAuthForConnection)
                {
                    UE_LOG(LogTemp, Error, TEXT("STDBConnectionManager: Authentication is required but Auth subsystem is not accessible!"));
                    return;
                }
                else
                {
                    bTryLoadCredentialToken = true;
                    UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: No auth subsystem available, proceeding without authentication"));
				}
            }
        }
        else
        {
            // Authentication disabled - connect without any token (anonymous connection)
            // Don't load stored credentials as they may be stale cloud tokens
            UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Connecting without authentication (anonymous)"));
        }
    }
    else
    {
        EffectiveToken = Token;
        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Using explicitly provided token (length: %d)"), EffectiveToken.Len());
    }

	// If needed, try to load token from stored credentials
    if (bTryLoadCredentialToken)
    {
         EffectiveToken = UCredentials::LoadToken();
    }

    // Validate JWT token format (must have 3 dot-separated parts: header.payload.signature)
    if (!EffectiveToken.IsEmpty())
    {
        TArray<FString> TokenParts;
        EffectiveToken.ParseIntoArray(TokenParts, TEXT("."), false);
        if (TokenParts.Num() != 3)
        {
            UE_LOG(LogTemp, Error, TEXT("STDBConnectionManager: Invalid JWT token format (expected 3 parts, got %d). Cannot connect."), TokenParts.Num());
            OnAuthenticationFailed.Broadcast(TEXT("Invalid token format"));
            return;
        }
        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: JWT token validated (3-part format)"));
    }

	// Set the token in connection params
	ConnectionParams.Token = EffectiveToken;

	// Create the Spacetime connection
    if (!bIsManagement) {
        MakeSpacetimeDBConnection(ConnectionParams);
    }
    else
    {
        MakeSpacetimeManagementConnection(ConnectionParams);
    }
}

void USTDBConnectionManager::ConnectToProjectByName(const FString& ProjectName, const FString& ServerUri)
{
    // Get the OrganizationSubsystem to verify project access and get connection info
    USTDBOrganizationSubsystem* OrgSubsystem = GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>();
    if (!OrgSubsystem)
    {
        UE_LOG(LogTemp, Error, TEXT("STDBConnectionManager: OrganizationSubsystem not available. Cannot connect to project by name."));
        return;
    }

    if (!OrgSubsystem->IsConnectedToOrgDB())
    {
        UE_LOG(LogTemp, Error, TEXT("STDBConnectionManager: Not connected to organization database. Connect to org first."));
        return;
    }

    // Verify project exists and user has access
    FOrgProject Project;
    if (!OrgSubsystem->GetProjectByName(ProjectName, Project))
    {
        UE_LOG(LogTemp, Error, TEXT("STDBConnectionManager: Project '%s' not found or user does not have access."), *ProjectName);
        return;
    }

    // Use the project name as the connection ID (this becomes the ConnectionName in FSpacetimeConnectionParams)
    // The connection params will derive the module names from this
    FString ConnectionId = Project.ProjectName;

    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Connecting to project '%s' (%s)..."),
        *Project.DisplayName, *Project.ProjectName);

    // Get token from auth subsystem
    FString Token;
    if (bUseAuthentication)
    {
        UWorkOSAuthSubsystem* AuthSubsystem = GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>();
        if (AuthSubsystem && AuthSubsystem->HasValidToken())
        {
            Token = AuthSubsystem->GetIdToken();
        }
        else if (bRequireAuthForConnection)
        {
            UE_LOG(LogTemp, Error, TEXT("STDBConnectionManager: Authentication required but no valid token available."));
            return;
        }
    }

    // Connect using the existing flow (module names are derived from ConnectionId/ConnectionName)
    ConnectToSpacetimeDB(ConnectionId, ServerUri, Token, false);
}

void USTDBConnectionManager::MakeSpacetimeManagementConnection(FSpacetimeConnectionParams ConnectionParams)
{
    // Check if connection already exists or is pending
    
    if (IsValid(ManagementConnection))
    {
        UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: A connection with ID '%s' already exists."), *ManagementConnectionName);
        return;
    }

    if (IsValid(PendingManagementConnection))
    {
        UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: A connection with ID '%s' is already pending."), *ManagementConnectionName);
        return;
    }

    // If we got here, it's not pending and not connected, so we can proceed.
    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Attempting to connect with ID '%s'..."), *ManagementConnectionName);

    // Initialize pending connection tracker
    /*FPendingModuleConnection PendingConnection;
    PendingConnection.Token = ConnectionParams.Token;
    PendingConnections.Add(ConnectionParams.ConnectionName, PendingConnection);*/

    // ===== CREATE MANAGEMENT MODULE CONNECTION =====
    UTTcDbConnection* CoreConnectionObj = CreateCoreConnection(
        ConnectionParams.Uri,
        ConnectionParams.GetManagementModuleName(),
        ConnectionParams.Token,
        this,
        GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnManagementModuleConnect),
        GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnManagementModuleDisconnect)
    );

    PendingManagementConnection = CoreConnectionObj;
    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Connecting to Management module '%s'..."), *ConnectionParams.GetManagementModuleName());
}

void USTDBConnectionManager::MakeSpacetimeDBConnection(FSpacetimeConnectionParams ConnectionParams)
{
    // Check if connection already exists or is pending
    if (const FTurboTwinModuleConnections* ExistingConnection = Connections.Find(ConnectionParams.ConnectionName))
    {
        if (IsValid(ExistingConnection->CoreConnection)
            && (ExistingConnection->TelemetryConnection != nullptr || !HasTelemetryModule(ConnectionParams.ConnectionName)))
        {
            UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: A connection with ID '%s' already exists."), *ConnectionParams.ConnectionName);
            return;
        }
    }

    if (PendingConnections.Contains(ConnectionParams.ConnectionName))
    {
        UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: A connection with ID '%s' is already pending. Cleaning up stale pending connection and retrying..."), *ConnectionParams.ConnectionName);

        // Clean up stale pending connection state
        // Remove from PendingConnections map
        PendingConnections.Remove(ConnectionParams.ConnectionName);

        // Also clean up any pending Core connection objects that reference this ConnectionName
        for (auto It = PendingCoreConnectionIds.CreateIterator(); It; ++It)
        {
            if (It->Value == ConnectionParams.ConnectionName)
            {
                It.RemoveCurrent();
            }
        }

        // Also clean up any pending Telemetry connection objects
        for (auto It = PendingTelemetryConnectionIds.CreateIterator(); It; ++It)
        {
            if (It->Value == ConnectionParams.ConnectionName)
            {
                It.RemoveCurrent();
            }
        }

        // Also clean up any pending Multiplayer connection objects
        for (auto It = PendingMultiplayerConnectionIds.CreateIterator(); It; ++It)
        {
            if (It->Value == ConnectionParams.ConnectionName)
            {
                It.RemoveCurrent();
            }
        }

        // Also try to disconnect any existing connection with this ID
        Disconnect(ConnectionParams.ConnectionName);

        // Now proceed to create a new connection (don't return)
    }

    // If we got here, it's not pending and not connected, so we can proceed.
    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Attempting to connect with ID '%s'..."), *ConnectionParams.ConnectionName);

    // A new project deploys Core only, so open Telemetry only when the project has it. Decided
    // here, once per connect: reconnects reuse the answer (ScheduleModuleReconnect), and a
    // Telemetry deployed while the client runs is picked up on the next connect.
    const USTDBOrganizationSubsystem* OrgSubsystem = GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>();
    const bool bTelemetryDeployed = !OrgSubsystem || OrgSubsystem->HasTelemetryDeployment(ConnectionParams.ConnectionName);
    if (bTelemetryDeployed)
    {
        ConnectionsWithoutTelemetry.Remove(ConnectionParams.ConnectionName);
    }
    else
    {
        ConnectionsWithoutTelemetry.Add(ConnectionParams.ConnectionName);
        // A retry left over from an earlier connect with Telemetry must not open one now.
        if (ReconnectController)
        {
            ReconnectController->Cancel(MakeReconnectKey(ConnectionParams.ConnectionName, ESTDBModuleKind::Telemetry));
        }
    }

    // Initialize pending connection tracker
    FPendingModuleConnection PendingConnection;
    PendingConnection.Token = ConnectionParams.Token;
    PendingConnection.bTelemetryRequired = bTelemetryDeployed;
    PendingConnections.Add(ConnectionParams.ConnectionName, PendingConnection);

    // Store URI for potential reconnection after token refresh
    ConnectionUris.Add(ConnectionParams.ConnectionName, ConnectionParams.Uri);

    // ===== CREATE CORE MODULE CONNECTION =====
    UTTcDbConnection* CoreConnectionObj = CreateCoreConnection(
        ConnectionParams.Uri,
        ConnectionParams.GetCoreModuleName(),
        ConnectionParams.Token,
        this,
        GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnCoreModuleConnect),
        GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnCoreModuleDisconnect),
        GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnCoreModuleConnectError)
    );

    PendingCoreConnectionIds.Emplace(CoreConnectionObj, ConnectionParams.ConnectionName);
    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Connecting to Core module '%s'..."), *ConnectionParams.GetCoreModuleName());

    // ===== CREATE TELEMETRY MODULE CONNECTION =====
    if (bTelemetryDeployed)
    {
        UTTtDbConnection* TelemetryConnectionObj = CreateTelemetryConnection(
            ConnectionParams.Uri,
            ConnectionParams.GetTelemetryModuleName(),
            ConnectionParams.Token,
            this,
            GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnTelemetryModuleConnect),
            GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnTelemetryModuleDisconnect),
            GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnTelemetryModuleConnectError)
        );

        PendingTelemetryConnectionIds.Emplace(TelemetryConnectionObj, ConnectionParams.ConnectionName);
        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Connecting to Telemetry module '%s'..."), *ConnectionParams.GetTelemetryModuleName());
    }
    else
    {
        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Telemetry is not deployed for this project ('%s'); connecting Core and Multiplayer only."), *ConnectionParams.ConnectionName);
    }

    // ===== CREATE MULTIPLAYER MODULE CONNECTION =====
    FString MultiplayerModuleName = FSpacetimeConnectionParams::GetMultiplayerModuleName();
    UTmpDbConnection* MultiplayerConnectionObj = CreateMultiplayerConnection(
        ConnectionParams.Uri,
        MultiplayerModuleName,
        ConnectionParams.Token,
        this,
        GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnMultiplayerModuleConnect),
        GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnMultiplayerModuleDisconnect),
        GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnMultiplayerModuleConnectError)
    );

    PendingMultiplayerConnectionIds.Emplace(MultiplayerConnectionObj, ConnectionParams.ConnectionName);
    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Connecting to Multiplayer module '%s'..."), *MultiplayerModuleName);
}

void USTDBConnectionManager::OnCoreModuleConnect(UTTcDbConnection* Connection, FSpacetimeDBIdentity Identity, const FString& Token)
{
    const FString* FoundId = PendingCoreConnectionIds.Find(Connection);

    if (!FoundId)
    {
        UE_LOG(LogTemp, Error, TEXT("STDBConnectionManager: Received Core module connect event for an untracked connection."));
        return;
    }

    const FString ConnectionId = *FoundId;
    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Core module connection SUCCESS for ID '%s'."), *ConnectionId);

    // Update pending connection status
    if (FPendingModuleConnection* PendingConn = PendingConnections.Find(ConnectionId))
    {
        PendingConn->bCoreConnected = true;
        PendingConn->Token = Token;
    }

    // Store the core connection
    FTurboTwinModuleConnections& ModuleConnections = Connections.FindOrAdd(ConnectionId);
    ModuleConnections.CoreConnection = Connection;

    // Clean up temporary map
    PendingCoreConnectionIds.Remove(Connection);

    // Detect reconnection (had an active reconnect state for this module)
    // A retry that lands before the session first connected is still the first connect:
    // CheckAndBroadcastFullConnection announces it, so it is not a reconnect.
    const bool bFirstConnect = PendingConnections.Contains(ConnectionId);
    if (ReconnectController && ReconnectController->NotifyConnected(MakeReconnectKey(ConnectionId, ESTDBModuleKind::Core)) && !bFirstConnect)
    {
        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Core module RECONNECTED for '%s'"), *ConnectionId);
        OnModuleReconnected.Broadcast(ConnectionId, ESTDBModuleKind::Core);

        RetryGivenUpModules();
    }

    // Check if both modules are now connected and broadcast if so
    CheckAndBroadcastFullConnection(ConnectionId, Identity);
}

void USTDBConnectionManager::OnTelemetryModuleConnect(UTTtDbConnection* Connection, FSpacetimeDBIdentity Identity, const FString& Token)
{
    const FString* FoundId = PendingTelemetryConnectionIds.Find(Connection);

    if (!FoundId)
    {
        UE_LOG(LogTemp, Error, TEXT("STDBConnectionManager: Received Telemetry module connect event for an untracked connection."));
        return;
    }

    const FString ConnectionId = *FoundId;
    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Telemetry module connection SUCCESS for ID '%s'."), *ConnectionId);

    // Update pending connection status
    if (FPendingModuleConnection* PendingConn = PendingConnections.Find(ConnectionId))
    {
        PendingConn->bTelemetryConnected = true;
    }

    // Store the telemetry connection
    FTurboTwinModuleConnections& ModuleConnections = Connections.FindOrAdd(ConnectionId);
    ModuleConnections.TelemetryConnection = Connection;

    // Clean up temporary map
    PendingTelemetryConnectionIds.Remove(Connection);

    // Detect reconnection
    // A retry that lands before the session first connected is still the first connect:
    // CheckAndBroadcastFullConnection announces it, so it is not a reconnect.
    const bool bFirstConnect = PendingConnections.Contains(ConnectionId);
    if (ReconnectController && ReconnectController->NotifyConnected(MakeReconnectKey(ConnectionId, ESTDBModuleKind::Telemetry)) && !bFirstConnect)
    {
        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Telemetry module RECONNECTED for '%s'"), *ConnectionId);
        OnModuleReconnected.Broadcast(ConnectionId, ESTDBModuleKind::Telemetry);

        RetryGivenUpModules();
    }

    // Check if both modules are now connected
    CheckAndBroadcastFullConnection(ConnectionId, Identity);
}

void USTDBConnectionManager::CheckAndBroadcastFullConnection(const FString& ConnectionId, FSpacetimeDBIdentity Identity)
{
    FPendingModuleConnection* PendingConn = PendingConnections.Find(ConnectionId);
    if (!PendingConn)
    {
        return;
    }

    // Check if both modules are connected
    if (PendingConn->IsFullyConnected())
    {
        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: All modules connected for ID '%s'. Broadcasting OnConnected event."), *ConnectionId);

        // Get the module connections
        if (FTurboTwinModuleConnections* ModuleConnections = Connections.Find(ConnectionId))
        {
            // Broadcast the public event
            // Note: CurrentReconnectReason is intentionally NOT cleared here —
            // downstream consumers (BackendSubsystem, TurboTwinSubsystem) need to
            // read it throughout the full reconnection cycle (subscribe → ready).
            OnConnected.Broadcast(
                ConnectionId,
                ModuleConnections->CoreConnection,
                ModuleConnections->TelemetryConnection,
                Identity,  // Use identity from last connected module
                PendingConn->Token
            );

            // Clean up pending connection tracker
            PendingConnections.Remove(ConnectionId);
        }
    }
}

void USTDBConnectionManager::OnCoreModuleDisconnect(UTTcDbConnection* Connection, const FString& Error)
{
    FString ConnectionId;

    // Find ConnectionId from active connections
    for (auto It = Connections.CreateIterator(); It; ++It)
    {
        if (It->Value.CoreConnection == Connection)
        {
            ConnectionId = It->Key;
            It->Value.CoreConnection = nullptr;

            // Only remove the entry when ALL disconnect handlers have cleared their pointers.
            // Don't use IsActive() — during simultaneous disconnects, other connections may be
            // inactive but their handlers haven't fired yet to null their pointers and schedule reconnects.
            if (!It->Value.TelemetryConnection && !It->Value.MultiplayerConnection)
            {
                It.RemoveCurrent();
            }
            break;
        }
    }

    // Also check pending map
    if (ConnectionId.IsEmpty())
    {
        if (FString* FoundId = PendingCoreConnectionIds.Find(Connection))
        {
            ConnectionId = *FoundId;
            PendingCoreConnectionIds.Remove(Connection);
            PendingConnections.Remove(ConnectionId);
        }
    }

    if (!ConnectionId.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: Core module DISCONNECTED for ID '%s'. Reason: %s"), *ConnectionId, *Error);
        OnDisconnected.Broadcast(ConnectionId, Error);
        OnModuleDisconnected.Broadcast(ConnectionId, ESTDBModuleKind::Core, Error);

        if (!bDisconnectingIntentionally && ConnectionUris.Contains(ConnectionId))
        {
            ScheduleModuleReconnect(ConnectionId, ESTDBModuleKind::Core);
        }
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: An untracked Core connection was disconnected. Reason: %s"), *Error);
    }
}

void USTDBConnectionManager::OnTelemetryModuleDisconnect(UTTtDbConnection* Connection, const FString& Error)
{
    FString ConnectionId;

    // Find ConnectionId from active connections
    for (auto It = Connections.CreateIterator(); It; ++It)
    {
        if (It->Value.TelemetryConnection == Connection)
        {
            ConnectionId = It->Key;
            It->Value.TelemetryConnection = nullptr;

            // Only remove the entry when ALL disconnect handlers have cleared their pointers.
            if (!It->Value.CoreConnection && !It->Value.MultiplayerConnection)
            {
                It.RemoveCurrent();
            }
            break;
        }
    }

    // Also check pending map
    if (ConnectionId.IsEmpty())
    {
        if (FString* FoundId = PendingTelemetryConnectionIds.Find(Connection))
        {
            ConnectionId = *FoundId;
            PendingTelemetryConnectionIds.Remove(Connection);
            PendingConnections.Remove(ConnectionId);
        }
    }

    if (!ConnectionId.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: Telemetry module DISCONNECTED for ID '%s'. Reason: %s"), *ConnectionId, *Error);
        OnDisconnected.Broadcast(ConnectionId, Error);
        OnModuleDisconnected.Broadcast(ConnectionId, ESTDBModuleKind::Telemetry, Error);

        if (!bDisconnectingIntentionally && ConnectionUris.Contains(ConnectionId))
        {
            ScheduleModuleReconnect(ConnectionId, ESTDBModuleKind::Telemetry);
        }
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: An untracked Telemetry connection was disconnected. Reason: %s"), *Error);
    }
}

void USTDBConnectionManager::OnMultiplayerModuleConnect(UTmpDbConnection* Connection, FSpacetimeDBIdentity Identity, const FString& Token)
{
    const FString* FoundId = PendingMultiplayerConnectionIds.Find(Connection);

    if (!FoundId)
    {
        UE_LOG(LogTemp, Error, TEXT("STDBConnectionManager: Received Multiplayer module connect event for an untracked connection."));
        return;
    }

    const FString ConnectionId = *FoundId;
    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Multiplayer module connection SUCCESS for ID '%s'."), *ConnectionId);

    // Update pending connection status
    if (FPendingModuleConnection* PendingConn = PendingConnections.Find(ConnectionId))
    {
        PendingConn->bMultiplayerConnected = true;
    }

    // Store the multiplayer connection
    FTurboTwinModuleConnections& ModuleConnections = Connections.FindOrAdd(ConnectionId);
    ModuleConnections.MultiplayerConnection = Connection;

    // Clean up temporary map
    PendingMultiplayerConnectionIds.Remove(Connection);

    // Detect reconnection
    // A retry that lands before the session first connected is still the first connect:
    // CheckAndBroadcastFullConnection announces it, so it is not a reconnect.
    const bool bFirstConnect = PendingConnections.Contains(ConnectionId);
    if (ReconnectController && ReconnectController->NotifyConnected(MakeReconnectKey(ConnectionId, ESTDBModuleKind::Multiplayer)) && !bFirstConnect)
    {
        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Multiplayer module RECONNECTED for '%s'"), *ConnectionId);
        OnModuleReconnected.Broadcast(ConnectionId, ESTDBModuleKind::Multiplayer);

        RetryGivenUpModules();
    }

    // Check if all modules are now connected
    CheckAndBroadcastFullConnection(ConnectionId, Identity);
}

void USTDBConnectionManager::OnMultiplayerModuleDisconnect(UTmpDbConnection* Connection, const FString& Error)
{
    FString ConnectionId;

    // Find ConnectionId from active connections
    for (auto It = Connections.CreateIterator(); It; ++It)
    {
        if (It->Value.MultiplayerConnection == Connection)
        {
            ConnectionId = It->Key;
            It->Value.MultiplayerConnection = nullptr;

            // Only remove the entry when ALL disconnect handlers have cleared their pointers.
            if (!It->Value.CoreConnection && !It->Value.TelemetryConnection)
            {
                It.RemoveCurrent();
            }
            break;
        }
    }

    // Also check pending map
    if (ConnectionId.IsEmpty())
    {
        if (FString* FoundId = PendingMultiplayerConnectionIds.Find(Connection))
        {
            ConnectionId = *FoundId;
            PendingMultiplayerConnectionIds.Remove(Connection);
            PendingConnections.Remove(ConnectionId);
        }
    }

    if (!ConnectionId.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: Multiplayer module DISCONNECTED for ID '%s'. Reason: %s"), *ConnectionId, *Error);
        OnDisconnected.Broadcast(ConnectionId, Error);
        OnModuleDisconnected.Broadcast(ConnectionId, ESTDBModuleKind::Multiplayer, Error);

        if (!bDisconnectingIntentionally && ConnectionUris.Contains(ConnectionId))
        {
            ScheduleModuleReconnect(ConnectionId, ESTDBModuleKind::Multiplayer);
        }
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: An untracked Multiplayer connection was disconnected. Reason: %s"), *Error);
    }
}

// The SDK's connect-error callback names no connection, so the failed socket is the
// one of that kind still pending and not open. Exact while one project session connects at a
// time (the only use today); pass the connection through the callback if that ever changes.
template <typename TConnection>
static TArray<FString> TakeFailedPendingConnections(TMap<TObjectPtr<TConnection>, FString>& Pending)
{
    TArray<FString> FailedIds;
    for (auto It = Pending.CreateIterator(); It; ++It)
    {
        if (!It->Key || !It->Key->IsActive())
        {
            FailedIds.AddUnique(It->Value);
            It.RemoveCurrent();
        }
    }
    return FailedIds;
}

void USTDBConnectionManager::OnCoreModuleConnectError(const FString& Error)
{
    HandleModuleConnectError(TakeFailedPendingConnections(PendingCoreConnectionIds), ESTDBModuleKind::Core, Error);
}

void USTDBConnectionManager::OnTelemetryModuleConnectError(const FString& Error)
{
    HandleModuleConnectError(TakeFailedPendingConnections(PendingTelemetryConnectionIds), ESTDBModuleKind::Telemetry, Error);
}

void USTDBConnectionManager::OnMultiplayerModuleConnectError(const FString& Error)
{
    HandleModuleConnectError(TakeFailedPendingConnections(PendingMultiplayerConnectionIds), ESTDBModuleKind::Multiplayer, Error);
}

void USTDBConnectionManager::HandleModuleConnectError(const TArray<FString>& FailedConnectionIds, ESTDBModuleKind Module, const FString& Error)
{
    for (const FString& ConnectionId : FailedConnectionIds)
    {
        UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: Module %d handshake FAILED for '%s'. Reason: %s"),
            static_cast<int32>(Module), *ConnectionId, *Error);

        // Before the first OnConnected there is no live socket to report as dropped, so say the
        // connect is failing. PendingConnections stays, so OnConnected still fires once the
        // retries land. After that (a failed reconnect attempt) the drop was already reported.
        if (PendingConnections.Contains(ConnectionId))
        {
            OnInitialConnectFailed.Broadcast(ConnectionId, Error);
        }

        if (!bDisconnectingIntentionally && ConnectionUris.Contains(ConnectionId))
        {
            ScheduleModuleReconnect(ConnectionId, Module);
        }
    }
}

bool USTDBConnectionManager::IsConnected(const FString& ConnectionId) const
{
    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Checking connection with ID '%s'..."), *ConnectionId);

    const FTurboTwinModuleConnections* FoundConnection = Connections.Find(ConnectionId);
    return FoundConnection != nullptr && FoundConnection->CoreConnection != nullptr && FoundConnection->CoreConnection->IsActive();
}

void USTDBConnectionManager::Disconnect(const FString& ConnectionId)
{
    CancelReconnects(ConnectionId);
    bDisconnectingIntentionally = true;

    if (FTurboTwinModuleConnections* FoundConnection = Connections.Find(ConnectionId))
    {
        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Disconnecting ID '%s'..."), *ConnectionId);

        // Disconnect Core module
        if (FoundConnection->CoreConnection && FoundConnection->CoreConnection->IsActive())
        {
            UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Disconnecting Core module for ID '%s'..."), *ConnectionId);
            FoundConnection->CoreConnection->Disconnect();
        }

        // Disconnect Telemetry module
        if (IsTelemetryConnectionActive(FoundConnection->TelemetryConnection))
        {
            UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Disconnecting Telemetry module for ID '%s'..."), *ConnectionId);
            DisconnectTelemetryConnection(FoundConnection->TelemetryConnection);
        }

        // Disconnect Multiplayer module
        if (IsMultiplayerConnectionActive(FoundConnection->MultiplayerConnection))
        {
            UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Disconnecting Multiplayer module for ID '%s'..."), *ConnectionId);
            DisconnectMultiplayerConnection(FoundConnection->MultiplayerConnection);
        }

        Connections.Remove(ConnectionId);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("Could not disconnect from %s, connection was not found"), *ConnectionId);
    }

    bDisconnectingIntentionally = false;
}

void USTDBConnectionManager::ConnectAssetModule(const FString& ServerUri, const FString& ModuleName, const FString& Token)
{
    if (IsAssetConnectionActive(AssetConnection))
    {
        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: asset module already connected — no-op"));
        return;
    }

    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: connecting asset module '%s' at %s"), *ModuleName, *ServerUri);

    // Remember where this lives so OnAssetModuleDisconnect can rebuild it. The token is
    // deliberately not stored: WorkOS access tokens last ~5 minutes, so a reconnect that
    // replayed this one would be rejected more often than not. AttemptModuleReconnect
    // mints a fresh one instead.
    AssetServerUri = ServerUri;
    AssetModuleName = ModuleName;

    AssetConnection = CreateAssetConnection(
        ServerUri,
        ModuleName,
        Token,
        this,
        GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnAssetModuleConnect),
        GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnAssetModuleDisconnect),
        GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnAssetModuleConnectError)
    );
}

void USTDBConnectionManager::DisconnectAssetModule()
{
    // Order matters: cancel the pending retry and forget the rebuild params BEFORE closing
    // the socket. The close is async — its OnAssetModuleDisconnect can land a frame later,
    // after DisconnectAll() has already lowered bDisconnectingIntentionally — so an empty
    // AssetModuleName is what marks this drop as intentional, not that flag.
    if (ReconnectController && !AssetModuleName.IsEmpty())
    {
        ReconnectController->Cancel(AssetReconnectKey());
    }
    AssetServerUri.Empty();
    AssetModuleName.Empty();

    if (!IsAssetConnectionActive(AssetConnection))
    {
        AssetConnection = nullptr;
        bAssetConnected = false;
        return;
    }

    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: disconnecting asset module"));
    DisconnectAssetConnection(AssetConnection);
    AssetConnection = nullptr;
    bAssetConnected = false;
}

void USTDBConnectionManager::OnAssetModuleConnect(UTTaDbConnection* Connection, FSpacetimeDBIdentity Identity, const FString& Token)
{
    if (Connection != AssetConnection)
    {
        UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: asset connect event for untracked connection (stale?)"));
        return;
    }
    bAssetConnected = true;

    // Clears the backoff/retry budget and any armed timer for this key. Without it the
    // module gets a lifetime allowance of MaxRetries drops instead of per-outage.
    if (ReconnectController && ReconnectController->NotifyConnected(AssetReconnectKey()))
    {
        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: asset module RECONNECTED ('%s')"), *AssetModuleName);

        RetryGivenUpModules();
    }

    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: asset module CONNECTED"));
    OnAssetModuleConnected.Broadcast(Connection, Identity);
}

void USTDBConnectionManager::OnAssetModuleDisconnect(UTTaDbConnection* Connection, const FString& Error)
{
    bAssetConnected = false;
    if (!Error.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: asset module disconnected: %s"), *Error);
    }
    else
    {
        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: asset module disconnected"));
    }
    if (Connection == AssetConnection)
    {
        AssetConnection = nullptr;
    }
    OnAssetModuleDisconnected.Broadcast(Error);

    // Spontaneous drop: reconnect on the shared backoff, exactly like Core/Telemetry/MP.
    // Every runtime consumer (asset mount, model download, surfaces) already rebinds and
    // re-subscribes on OnAssetModuleConnected, so restoring the socket is the whole fix —
    // without it one dropped websocket unloads every pak-backed surface for the rest of
    // the session and greys out its layer toggle.
    if (!bDisconnectingIntentionally && !AssetModuleName.IsEmpty())
    {
        ScheduleModuleReconnect(AssetModuleName, ESTDBModuleKind::Asset);
    }
}

void USTDBConnectionManager::OnAssetModuleConnectError(const FString& Error)
{
    // There is one asset socket at a time, so a failed handshake is that socket dropping.
    if (AssetConnection && !IsAssetConnectionActive(AssetConnection))
    {
        OnAssetModuleDisconnect(AssetConnection, Error);
    }
}

void USTDBConnectionManager::DisconnectAll()
{
    CancelReconnects();
    bDisconnectingIntentionally = true;

    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Disconnecting all connections..."));
    TArray<FString> ConnectionIds;
    Connections.GetKeys(ConnectionIds);
    for (const FString& Id : ConnectionIds)
    {
        // Disconnect already sets/clears bDisconnectingIntentionally, but we hold it true for the batch
        if (FTurboTwinModuleConnections* FoundConnection = Connections.Find(Id))
        {
            if (FoundConnection->CoreConnection && FoundConnection->CoreConnection->IsActive())
            {
                FoundConnection->CoreConnection->Disconnect();
            }
            if (IsTelemetryConnectionActive(FoundConnection->TelemetryConnection))
            {
                DisconnectTelemetryConnection(FoundConnection->TelemetryConnection);
            }
            if (IsMultiplayerConnectionActive(FoundConnection->MultiplayerConnection))
            {
                DisconnectMultiplayerConnection(FoundConnection->MultiplayerConnection);
            }
            Connections.Remove(Id);
        }
    }

    // Also tear down the asset module if it is open (not in the ConnectionId-keyed
    // map: it is a per-org singleton).
    DisconnectAssetModule();

    bDisconnectingIntentionally = false;
}


void USTDBConnectionManager::OnAuthLoginSuccess(const FWorkOSAuthTokenData& TokenData)
{
	UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Auth login SUCCESS. Processing pending connections..."));
    if (TokenData.IdToken.IsEmpty())
    {
        UE_LOG(LogTemp, Error, TEXT("STDBConnectionManager: Received empty token on login success!"));
        PendingConnectionAfterLogin.Empty();
		return;
    }

    for (FSpacetimeConnectionParams& Params : PendingConnectionAfterLogin)
    {
        Params.Token = TokenData.IdToken;
        if (bIsManagementConnection)
        {
            MakeSpacetimeManagementConnection(Params);
        }
        else
        {
            MakeSpacetimeDBConnection(Params);
        }
    }
	PendingConnectionAfterLogin.Empty();
}

void USTDBConnectionManager::OnAuthLoginFailure(const FString& ErrorMessage)
{
	UE_LOG(LogTemp, Error, TEXT("STDBConnectionManager: Auth login FAILURE: %s"), *ErrorMessage);

    // Broadcast auth failure so UI can update
    OnAuthenticationFailed.Broadcast(ErrorMessage);

    if (bRequireAuthForConnection)
    {
        UE_LOG(LogTemp, Error, TEXT("STDBConnectionManager: Authentication is required. Clearing pending connections."));
		PendingConnectionAfterLogin.Empty();
    }
    else
    {
		UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: Authentication failed, but proceeding with pending connections without token."));
        for (FSpacetimeConnectionParams & Params : PendingConnectionAfterLogin)
        {
            Params.Token.Empty();
            MakeSpacetimeDBConnection(Params);
		}
		PendingConnectionAfterLogin.Empty();
    }
}

void USTDBConnectionManager::OnAuthTokenExpiringSoon(int32 SecondsUntilExpiry)
{
    UE_LOG(LogTemp, Warning, TEXT("Auth token expiring in %d seconds. Auto-refresh will be attempted by auth subsystem."), SecondsUntilExpiry);
}

void USTDBConnectionManager::OnAuthTokenExpired()
{
    UE_LOG(LogTemp, Error, TEXT("Auth token expired! If refresh failed, user must re-authenticate."));
}

void USTDBConnectionManager::OnAuthTokenUpdated(UWorkOSAuthToken* Token)
{
    if (Token && Token->IsValid())
    {
        // Nothing to tear down: the server validates the JWT only at the WebSocket
        // handshake, so live connections outlive the old token. The fresh token is
        // picked up wherever a NEW socket is opened (AttemptModuleReconnect and
        // module connects read it from the auth subsystem at call time). Bouncing
        // every connection here caused a full disconnect/reconnect cycle once per
        // token TTL — every ~4 minutes on WorkOS environments with the default
        // 5-minute access tokens.
        UE_LOG(LogTemp, Log, TEXT("Auth token updated. New token expires in %d seconds; active connections keep their sockets."), Token->GetSecondsUntilExpiration());
    }
    else
    {
        UE_LOG(LogTemp, Log, TEXT("Auth token cleared or invalid."));
    }
}

FTurboTwinModuleConnections USTDBConnectionManager::GetModuleConnections(const FString& ConnectionId)
{
    if (const FTurboTwinModuleConnections* FoundConnection = Connections.Find(ConnectionId))
    {
        return *FoundConnection;
    }
    return FTurboTwinModuleConnections();
}

UTTcDbConnection* USTDBConnectionManager::GetCoreConnection(const FString& ConnectionId)
{
    if (const FTurboTwinModuleConnections* FoundConnection = Connections.Find(ConnectionId))
    {
        return FoundConnection->CoreConnection;
    }
    return nullptr;
}

UTTtDbConnection* USTDBConnectionManager::GetTelemetryConnection(const FString& ConnectionId)
{
    if (const FTurboTwinModuleConnections* FoundConnection = Connections.Find(ConnectionId))
    {
        return FoundConnection->TelemetryConnection;
    }
    return nullptr;
}

UTmpDbConnection* USTDBConnectionManager::GetMultiplayerConnection(const FString& ConnectionId)
{
    if (const FTurboTwinModuleConnections* FoundConnection = Connections.Find(ConnectionId))
    {
        return FoundConnection->MultiplayerConnection;
    }
    return nullptr;
}

FString USTDBConnectionManager::GetFirstConnectionId() const
{
    if (Connections.Num() > 0)
    {
        return Connections.CreateConstIterator()->Key;
    }
    return FString();
}

bool USTDBConnectionManager::SimulateSocketDrop(const FString& ConnectionId, ESTDBModuleKind Module)
{
    // The asset module is a per-org singleton — it has no entry in the ConnectionId-keyed
    // map, so it is resolved before the project lookup below.
    if (Module == ESTDBModuleKind::Asset)
    {
        if (!IsAssetConnectionActive(AssetConnection))
        {
            UE_LOG(LogTemp, Warning, TEXT("SimulateSocketDrop: no live Asset socket."));
            return false;
        }
        UE_LOG(LogTemp, Warning,
            TEXT("SimulateSocketDrop: closing Asset socket ('%s') (bDisconnectingIntentionally stays false -> NetworkDrop + auto-reconnect)."),
            *AssetModuleName);
        DisconnectAssetConnection(AssetConnection);
        return true;
    }

    const FString Id = ConnectionId.IsEmpty() ? GetFirstConnectionId() : ConnectionId;
    FTurboTwinModuleConnections* Entry = Id.IsEmpty() ? nullptr : Connections.Find(Id);
    if (!Entry)
    {
        UE_LOG(LogTemp, Warning, TEXT("SimulateSocketDrop: no tracked connection for '%s'."), *Id);
        return false;
    }

    // Close the socket on the SDK connection itself. Routing through
    // USTDBConnectionManager::Disconnect() would raise bDisconnectingIntentionally and
    // suppress ScheduleModuleReconnect, turning this into a clean shutdown instead of the
    // network drop we want to reproduce.
    UDbConnectionBase* Socket = nullptr;
    const TCHAR* ModuleName = TEXT("?");
    switch (Module)
    {
    case ESTDBModuleKind::Core:        Socket = Entry->CoreConnection;        ModuleName = TEXT("Core");        break;
    case ESTDBModuleKind::Telemetry:   Socket = Entry->TelemetryConnection;   ModuleName = TEXT("Telemetry");   break;
    case ESTDBModuleKind::Multiplayer: Socket = Entry->MultiplayerConnection; ModuleName = TEXT("Multiplayer"); break;
    default:
        UE_LOG(LogTemp, Warning, TEXT("SimulateSocketDrop: module kind not supported."));
        return false;
    }

    if (!Socket)
    {
        UE_LOG(LogTemp, Warning, TEXT("SimulateSocketDrop: '%s' has no live %s socket."), *Id, ModuleName);
        return false;
    }

    UE_LOG(LogTemp, Warning,
        TEXT("SimulateSocketDrop: closing %s socket for '%s' (bDisconnectingIntentionally stays false -> NetworkDrop + auto-reconnect)."),
        ModuleName, *Id);
    Socket->Disconnect();
    return true;
}

TArray<FString> USTDBConnectionManager::GetActiveConnectionIds() const
{
    TArray<FString> ConnectionIds;
    Connections.GetKeys(ConnectionIds);
    return ConnectionIds;
}

void USTDBConnectionManager::SetAuthenticationEnabled(bool bEnabled)
{
    bUseAuthentication = bEnabled;
}

void USTDBConnectionManager::SetAuthenticationRequired(bool bRequired)
{
	bRequireAuthForConnection = bRequired;
}

bool USTDBConnectionManager::IsAuthenticationEnabled()
{
	return bUseAuthentication;
}

bool USTDBConnectionManager::IsAuthenticationRequired()
{
    return bRequireAuthForConnection;
}

void USTDBConnectionManager::OnManagementModuleConnect(UTTcDbConnection* Connection, FSpacetimeDBIdentity Identity, const FString& Token)
{
    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Management module connection success with Identity ( '%s' )"), *Identity.ToHex());
    // Clean up temporary map
    PendingManagementConnection = nullptr;
    ManagementConnection = Connection;

    // Broadcast Management connection
    OnManagementConnected.Broadcast(
        ManagementConnectionName,
        ManagementConnection,
        Identity,  // Use identity from last connected module
        Token
    ); (ManagementConnectionName, Identity);
}

void USTDBConnectionManager::OnManagementModuleDisconnect(UTTcDbConnection* Connection, const FString& Error)
{
    PendingManagementConnection = nullptr;
    ManagementConnection->Disconnect();
    OnDisconnected.Broadcast(ManagementConnectionName, Error);
}

// =====================================================
// AUTO-RECONNECT
// =====================================================

void USTDBConnectionManager::ScheduleModuleReconnect(const FString& ConnectionId, ESTDBModuleKind Module, bool bImmediate)
{
    // No Telemetry deployment, no Telemetry socket to bring back (ReconnectNow and
    // RetryGivenUpModules walk every project module and land here).
    if (Module == ESTDBModuleKind::Telemetry && !HasTelemetryModule(ConnectionId))
    {
        return;
    }

    // Mark as network-drop reconnect (unless already marked as token refresh).
    //
    // Asset is excluded on purpose. CurrentReconnectReason is PROJECT-SESSION state:
    // TurboTwinSubsystem::HandleBackendSessionReady reads it to tell a reconnect from a
    // first connect (and skip the per-play teleport / startup-map travel on a reconnect),
    // and only a completed core cycle or EndSTDBSession clears it. The asset module is a per-org singleton
    // outside that state machine, so stamping it here would make the next genuine first
    // connect look like a reconnect — and if no core cycle follows, it stays set until the session ends.
    //
    // A retry before the session first connected (PendingConnections still tracks it) is
    // part of the first connect, not a reconnect, so it leaves the reason alone too.
    if (Module != ESTDBModuleKind::Asset && CurrentReconnectReason == ESTDBReconnectReason::None
        && !PendingConnections.Contains(ConnectionId))
    {
        CurrentReconnectReason = ESTDBReconnectReason::NetworkDrop;
    }

    if (!ReconnectController)
    {
        return;
    }

    // The controller owns backoff/ticker/retry state. AttemptModuleReconnect returns whether
    // it issued a real attempt (true) or deferred for a missing token (false); the controller
    // uses that to decide whether to advance the backoff. The SDK websocket has no connect
    // timeout, so when an attempt's handshake hangs (dead network) the controller's watchdog
    // calls the abandon callback, which closes that socket before the next attempt.
    const FString CapturedId = ConnectionId;
    const ESTDBModuleKind CapturedModule = Module;
    TFunction<bool()> AttemptFn = [this, CapturedId, CapturedModule]() -> bool
    {
        return AttemptModuleReconnect(CapturedId, CapturedModule);
    };
    TFunction<void()> AbandonFn = [this, CapturedId, CapturedModule]()
    {
        AbandonPendingModuleConnection(CapturedId, CapturedModule);
    };

    if (bImmediate)
    {
        ReconnectController->RetryNow(MakeReconnectKey(ConnectionId, Module), MoveTemp(AttemptFn), MoveTemp(AbandonFn));
    }
    else
    {
        ReconnectController->ScheduleReconnect(MakeReconnectKey(ConnectionId, Module), MoveTemp(AttemptFn), MoveTemp(AbandonFn));
    }
}

// Remove every pending connection of one kind that belongs to ConnectionId, then close them.
// Collected first: closing can call back into the manager, which may touch the same map.
template <typename TConnection, typename TDisconnectFn>
static void AbandonPendingConnections(TMap<TObjectPtr<TConnection>, FString>& Pending, const FString& ConnectionId, TDisconnectFn DisconnectFn)
{
    TArray<TConnection*> Stale;
    for (auto It = Pending.CreateIterator(); It; ++It)
    {
        if (It->Value == ConnectionId)
        {
            Stale.Add(It->Key);
            It.RemoveCurrent();
        }
    }
    for (TConnection* Connection : Stale)
    {
        if (Connection)
        {
            DisconnectFn(Connection);
        }
    }
}

void USTDBConnectionManager::AbandonPendingModuleConnection(const FString& ConnectionId, ESTDBModuleKind Module)
{
    UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: Abandoning pending module %d handshake for '%s'"),
        static_cast<int32>(Module), *ConnectionId);

    switch (Module)
    {
    case ESTDBModuleKind::Core:
        AbandonPendingConnections(PendingCoreConnectionIds, ConnectionId, [](UTTcDbConnection* Conn) { Conn->Disconnect(); });
        break;
    case ESTDBModuleKind::Telemetry:
        AbandonPendingConnections(PendingTelemetryConnectionIds, ConnectionId, [](UTTtDbConnection* Conn) { DisconnectTelemetryConnection(Conn); });
        break;
    case ESTDBModuleKind::Multiplayer:
        AbandonPendingConnections(PendingMultiplayerConnectionIds, ConnectionId, [](UTmpDbConnection* Conn) { DisconnectMultiplayerConnection(Conn); });
        break;
    case ESTDBModuleKind::Asset:
        // One asset socket at a time: forget the hung one first, so OnAssetModuleConnect
        // treats a late success from it as stale.
        if (AssetConnection && !IsAssetConnectionActive(AssetConnection))
        {
            UTTaDbConnection* StaleAsset = AssetConnection;
            AssetConnection = nullptr;
            DisconnectAssetConnection(StaleAsset);
        }
        break;
    default:
        break;
    }
}

bool USTDBConnectionManager::IsModuleSocketActive(const FString& ConnectionId, ESTDBModuleKind Module) const
{
    if (Module == ESTDBModuleKind::Asset)
    {
        return IsAssetConnectionActive(AssetConnection);
    }

    const FTurboTwinModuleConnections* Found = Connections.Find(ConnectionId);
    if (!Found)
    {
        return false;
    }
    switch (Module)
    {
    case ESTDBModuleKind::Core:        return Found->CoreConnection && Found->CoreConnection->IsActive();
    case ESTDBModuleKind::Telemetry:   return IsTelemetryConnectionActive(Found->TelemetryConnection);
    case ESTDBModuleKind::Multiplayer: return IsMultiplayerConnectionActive(Found->MultiplayerConnection);
    default:                           return false;
    }
}

void USTDBConnectionManager::ReconnectNow(const FString& ConnectionId)
{
    if (bDisconnectingIntentionally || !ReconnectController)
    {
        return;
    }
    if (!ConnectionUris.Contains(ConnectionId))
    {
        UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: ReconnectNow - unknown connection '%s'"), *ConnectionId);
        return;
    }

    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: ReconnectNow for '%s'"), *ConnectionId);

    static const ESTDBModuleKind ProjectModules[] = {
        ESTDBModuleKind::Core,
        ESTDBModuleKind::Telemetry,
        ESTDBModuleKind::Multiplayer
    };
    for (const ESTDBModuleKind Module : ProjectModules)
    {
        if (!IsModuleSocketActive(ConnectionId, Module))
        {
            AbandonPendingModuleConnection(ConnectionId, Module);
            ScheduleModuleReconnect(ConnectionId, Module, /*bImmediate*/ true);
        }
    }

    if (!AssetModuleName.IsEmpty() && !IsModuleSocketActive(AssetModuleName, ESTDBModuleKind::Asset))
    {
        AbandonPendingModuleConnection(AssetModuleName, ESTDBModuleKind::Asset);
        ScheduleModuleReconnect(AssetModuleName, ESTDBModuleKind::Asset, /*bImmediate*/ true);
    }
}

void USTDBConnectionManager::RetryGivenUpModules()
{
    // A module that reconnected proves the network is back. A module that dropped earlier in the
    // same outage may already have used up its retry budget and stopped; without this it stays
    // down until the user presses Reconnect.
    if (bDisconnectingIntentionally || !ReconnectController)
    {
        return;
    }
    static const ESTDBModuleKind ProjectModules[] = {
        ESTDBModuleKind::Core,
        ESTDBModuleKind::Telemetry,
        ESTDBModuleKind::Multiplayer
    };
    TArray<FString> ConnectionIds;
    ConnectionUris.GetKeys(ConnectionIds);
    for (const FString& ConnectionId : ConnectionIds)
    {
        for (const ESTDBModuleKind Module : ProjectModules)
        {
            if (ReconnectController->HasGivenUp(MakeReconnectKey(ConnectionId, Module)))
            {
                UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: network is back, retrying module %d on '%s' that gave up"), static_cast<int32>(Module), *ConnectionId);
                AbandonPendingModuleConnection(ConnectionId, Module);
                ScheduleModuleReconnect(ConnectionId, Module, /*bImmediate*/ true);
            }
        }
    }
    if (!AssetModuleName.IsEmpty() && ReconnectController->HasGivenUp(AssetReconnectKey()))
    {
        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: network is back, retrying the asset module that gave up"));
        AbandonPendingModuleConnection(AssetModuleName, ESTDBModuleKind::Asset);
        ScheduleModuleReconnect(AssetModuleName, ESTDBModuleKind::Asset, /*bImmediate*/ true);
    }
}

bool USTDBConnectionManager::HasReconnectGivenUp(const FString& ConnectionId) const
{
    return ReconnectController
        && (ReconnectController->HasGivenUp(MakeReconnectKey(ConnectionId, ESTDBModuleKind::Core))
            || ReconnectController->HasGivenUp(MakeReconnectKey(ConnectionId, ESTDBModuleKind::Telemetry))
            || ReconnectController->HasGivenUp(MakeReconnectKey(ConnectionId, ESTDBModuleKind::Multiplayer)));
}

bool USTDBConnectionManager::AttemptModuleReconnect(const FString& ConnectionId, ESTDBModuleKind Module)
{
    if (bDisconnectingIntentionally)
    {
        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Skipping reconnect - intentional disconnect in progress"));
        return false;
    }

    // The asset module is a per-org singleton with no ConnectionUris entry — it carries its
    // own uri/name, and DisconnectAssetModule clearing those is what ends its reconnects.
    if (Module == ESTDBModuleKind::Asset)
    {
        if (AssetModuleName.IsEmpty() || AssetServerUri.IsEmpty())
        {
            UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Skipping asset reconnect - module was torn down intentionally"));
            return false;
        }
        if (IsAssetConnected())
        {
            // A bring-up path (PIE start, editor Assets tab) beat the timer to it.
            return false;
        }
    }
    else if (!ConnectionUris.Contains(ConnectionId))
    {
        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Skipping reconnect - no URI stored for '%s' (session ended)"), *ConnectionId);
        return false;
    }

    // Get fresh token
    UWorkOSAuthSubsystem* AuthSubsystem = GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>();
    FString Token;
    if (AuthSubsystem && AuthSubsystem->HasValidToken())
    {
        Token = AuthSubsystem->GetIdToken();
    }

    if (Token.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("STDBConnectionManager: Cannot reconnect module %d - no valid auth token"),
            static_cast<int32>(Module));
        // Deferred (not a real attempt): re-arm at the same cadence and tell the controller
        // not to advance the backoff by returning false.
        ScheduleModuleReconnect(ConnectionId, Module);
        return false;
    }

    const FString Uri = (Module == ESTDBModuleKind::Asset) ? AssetServerUri : ConnectionUris[ConnectionId];
    FString ModuleName;

    switch (Module)
    {
    case ESTDBModuleKind::Core:
        ModuleName = ConnectionId + TEXT("-core");
        break;
    case ESTDBModuleKind::Telemetry:
        ModuleName = ConnectionId + TEXT("-telemetry");
        break;
    case ESTDBModuleKind::Multiplayer:
        ModuleName = FSpacetimeConnectionParams::GetMultiplayerModuleName();
        break;
    case ESTDBModuleKind::Asset:
        ModuleName = AssetModuleName;
        break;
    default:
        break;
    }

    UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Attempting reconnect for module %d ('%s') on '%s'..."),
        static_cast<int32>(Module), *ModuleName, *ConnectionId);

    switch (Module)
    {
    case ESTDBModuleKind::Core:
    {
        UTTcDbConnection* Conn = CreateCoreConnection(
            Uri, ModuleName, Token, this,
            GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnCoreModuleConnect),
            GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnCoreModuleDisconnect),
            GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnCoreModuleConnectError));
        PendingCoreConnectionIds.Emplace(Conn, ConnectionId);
        break;
    }
    case ESTDBModuleKind::Telemetry:
    {
        UTTtDbConnection* Conn = CreateTelemetryConnection(
            Uri, ModuleName, Token, this,
            GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnTelemetryModuleConnect),
            GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnTelemetryModuleDisconnect),
            GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnTelemetryModuleConnectError));
        PendingTelemetryConnectionIds.Emplace(Conn, ConnectionId);
        break;
    }
    case ESTDBModuleKind::Multiplayer:
    {
        UTmpDbConnection* Conn = CreateMultiplayerConnection(
            Uri, ModuleName, Token, this,
            GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnMultiplayerModuleConnect),
            GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnMultiplayerModuleDisconnect),
            GET_FUNCTION_NAME_CHECKED(USTDBConnectionManager, OnMultiplayerModuleConnectError));
        PendingMultiplayerConnectionIds.Emplace(Conn, ConnectionId);
        break;
    }
    case ESTDBModuleKind::Asset:
    {
        // Reuses the normal entry point (and its idempotence guard) rather than calling
        // CreateAssetConnection here, so there is one place that builds this connection.
        // Copies, not the members themselves — ConnectAssetModule reassigns both from its
        // own parameters, which would otherwise be references into what it is writing.
        const FString Uri_ = AssetServerUri;
        const FString Name_ = AssetModuleName;
        ConnectAssetModule(Uri_, Name_, Token);
        break;
    }
    default:
        break;
    }

    // A real connection attempt was issued; let the controller advance the backoff.
    return true;
}

FName USTDBConnectionManager::MakeReconnectKey(const FString& ConnectionId, ESTDBModuleKind Module)
{
    return FName(*FString::Printf(TEXT("%s|%d"), *ConnectionId, static_cast<int32>(Module)));
}

void USTDBConnectionManager::CancelReconnects(const FString& ConnectionId)
{
    if (!ReconnectController)
    {
        return;
    }

    if (ConnectionId.IsEmpty())
    {
        ReconnectController->CancelAll();
        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Cancelled all pending reconnects"));
    }
    else
    {
        // Cancel each module slot for this connection. Cancel is a no-op for keys with no
        // pending state, so listing every module kind is safe.
        static const ESTDBModuleKind AllModules[] = {
            ESTDBModuleKind::Core,
            ESTDBModuleKind::Telemetry,
            ESTDBModuleKind::Multiplayer,
            ESTDBModuleKind::BugReport
        };
        for (const ESTDBModuleKind Module : AllModules)
        {
            ReconnectController->Cancel(MakeReconnectKey(ConnectionId, Module));
        }
        UE_LOG(LogTemp, Log, TEXT("STDBConnectionManager: Cancelled reconnects for '%s'"), *ConnectionId);
    }
}

#if !UE_BUILD_SHIPPING
namespace
{
	/**
	 * Reproduce the spontaneous websocket drop (and its auto-reconnect) on demand.
	 *
	 * Usage: TurboTwin.SimulateSocketDrop [core|telemetry|mp|asset|all]   (default: core)
	 *
	 * `core` reproduces the observed failure: STDBBackendSubsystem sees a Degraded session
	 * and runs RecoverCoreSubscriptionsAfterReconnect. `all` drives the session to Error and
	 * takes the "Recovering from Error" branch instead. The UI Disconnect button reproduces
	 * NEITHER — it tears down twins and globals first, which masks the leak.
	 */
	// UE 5.6 has no FAutoConsoleCommandWithArgs — the arg-taking variants all carry a world
	// or an output device. We ignore the world; the connection manager is an engine subsystem.
	static FAutoConsoleCommandWithWorldAndArgs GSimulateSocketDropCmd(
		TEXT("TurboTwin.SimulateSocketDrop"),
		TEXT("Force a websocket drop as if the network died; auto-reconnects. Usage: TurboTwin.SimulateSocketDrop [core|telemetry|mp|asset|all]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda(
			[](const TArray<FString>& Args, UWorld* /*World*/)
			{
				USTDBConnectionManager* ConnMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBConnectionManager>() : nullptr;
				if (!ConnMgr)
				{
					UE_LOG(LogTemp, Warning, TEXT("TurboTwin.SimulateSocketDrop: no connection manager."));
					return;
				}

				const FString Which = Args.Num() > 0 ? Args[0].ToLower() : TEXT("core");
				const FString Id = ConnMgr->GetFirstConnectionId();
				// `asset` is per-org and can be up with no project session (editor Assets tab).
				if (Id.IsEmpty() && Which != TEXT("asset"))
				{
					UE_LOG(LogTemp, Warning, TEXT("TurboTwin.SimulateSocketDrop: not connected to a project."));
					return;
				}

				TArray<ESTDBModuleKind> Targets;
				if (Which == TEXT("core"))            { Targets.Add(ESTDBModuleKind::Core); }
				else if (Which == TEXT("telemetry"))  { Targets.Add(ESTDBModuleKind::Telemetry); }
				else if (Which == TEXT("mp"))         { Targets.Add(ESTDBModuleKind::Multiplayer); }
				else if (Which == TEXT("asset"))      { Targets.Add(ESTDBModuleKind::Asset); }
				else if (Which == TEXT("all"))        { Targets.Append({ ESTDBModuleKind::Core, ESTDBModuleKind::Telemetry, ESTDBModuleKind::Multiplayer, ESTDBModuleKind::Asset }); }
				else
				{
					UE_LOG(LogTemp, Warning, TEXT("TurboTwin.SimulateSocketDrop: unknown target '%s'. Use core|telemetry|mp|asset|all."), *Which);
					return;
				}

				for (const ESTDBModuleKind Module : Targets)
				{
					ConnMgr->SimulateSocketDrop(Id, Module);
				}
			}));
}
#endif // !UE_BUILD_SHIPPING
