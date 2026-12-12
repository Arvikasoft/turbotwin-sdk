// Copyright 2026 Arvikasoft.

#include "STDBSubscriptionManager.h"
#include "STDBConnectionManager.h"
#include "TurboTwinListener.h"
#include "HAL/IConsoleManager.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTcDigitalTwinTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlInterfaceTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlPropertyTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlTelemetryTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlRelationshipTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlComponentTable.g.h"
#include "ModuleBindings/Tables/TTcDtdlInheritanceChainTable.g.h"
#include "ModuleBindings/Tables/TTcTurbotwinMetadataTable.g.h"
#include "ModuleBindings/Tables/TTcTwinAssetBindingTable.g.h"
#include "ModuleBindings/Tables/TTcModelAssetBindingTable.g.h"
#include "STDBPropertyEventHandler.h"
#include "STDBTelemetryEventHandler.h"
#include "STDBCoreTwinEventHandler.h"
#include "Helpers/TelemetryHelperFunctionLibrary.h"
#include "STDBFunctionLibrary.h"

// Property Tables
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
// Complex Property Table
#include "ModuleBindings/Tables/TTcComplexPropertyTable.g.h"
// Telemetry Tables (from STDBTelemetryModuleBindings - uses TTt prefix)
#include "ModuleBindings/Tables/TTtPrimitiveTelemetryDoubleTable.g.h"
#include "ModuleBindings/Tables/TTtTwinTransformTable.g.h"
// Core Twin Tables
#include "ModuleBindings/Tables/TTcTwinPropertyTable.g.h"
#include "ModuleBindings/Tables/TTcTwinRelationshipInstanceTable.g.h"
#include "ModuleBindings/Tables/TTcTurbotwinMetadataTable.g.h"
#include "ModuleBindings/Tables/TTcTwinPositionTable.g.h"
#include "ModuleBindings/Tables/TTcTwinTelemetryLinkTable.g.h"

// --- Helper Macro for Binding Table Delegates ---
#define BIND_HELPER_DELEGATES(ConnectionPtr, TablePropertyMemberName, HandlerObject, HandlerClass, BaseFuncName) \
    if ((ConnectionPtr) && (ConnectionPtr->Db) && (ConnectionPtr->Db->TablePropertyMemberName) && (HandlerObject)) \
    { \
        ConnectionPtr->Db->TablePropertyMemberName->OnInsert.AddDynamic(HandlerObject, &HandlerClass::Handle##BaseFuncName##Insert); \
        ConnectionPtr->Db->TablePropertyMemberName->OnUpdate.AddDynamic(HandlerObject, &HandlerClass::Handle##BaseFuncName##Update); \
        ConnectionPtr->Db->TablePropertyMemberName->OnDelete.AddDynamic(HandlerObject, &HandlerClass::Handle##BaseFuncName##Delete); \
    } \
    else \
    { \
        UE_LOG(LogTemp, Warning, TEXT("Could not bind delegates for %s: Table member or Handler invalid."), TEXT(#TablePropertyMemberName)); \
    }

// --- Initialization and Cleanup ---

void USTDBSubscriptionManager::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    UE_LOG(LogTemp, Log, TEXT("Initializing STDBSubscriptionManager..."));

    // NOTE: Helper handlers (PropertyEventHandler, TelemetryEventHandler, etc.)
    // are created in BindDelegates() which is called after connection is established.

    // --- Bind persistent delegates for subscription lifecycle ---
    // This is the correct, reliable pattern
    BIND_DELEGATE_SAFE(MinimalSubscriptionAppliedDelegate, this, USTDBSubscriptionManager, HandleMinimalTwinSubscriptionApplied);
    BIND_DELEGATE_SAFE(FullDataSubscriptionAppliedDelegate, this, USTDBSubscriptionManager, HandleFullDataSubscriptionApplied);
    BIND_DELEGATE_SAFE(TestSubscriptionAppliedDelegate, this, USTDBSubscriptionManager, HandleTestSubscriptionApplied);
    BIND_DELEGATE_SAFE(SubscriptionErrorDelegate, this, USTDBSubscriptionManager, HandleSubscriptionError);
    BIND_DELEGATE_SAFE(UserSubscriptionAppliedDelegate, this, USTDBSubscriptionManager, HandleUserSubscriptionApplied);

    // --- Connection Manager ---
    // NOT bound to OnConnected/OnDisconnected, on purpose. USTDBBackendSubsystem owns the
    // connection lifecycle and drives this manager explicitly (HandleConnectionSuccess ->
    // UpdateConnectionHandler, EndSTDBSession -> ResetBindings). Binding OnDisconnected to
    // HandleManagerDisconnected would ALSO wipe DynamicTwinRegistry / TwinListeners on an
    // auto-reconnect, where the twin actors survive and still need routing — a worse bug
    // than the one it fixes. Socket-replacement cleanup lives in ClearConnectionScopedState(),
    // called from UpdateConnectionHandler.
    //
    // (This used to log "Bound to ConnectionManager delegates." above two commented-out
    // AddDynamic calls. The log was false and cost real debugging time; don't reintroduce it.)
    ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>(); // Cache the manager pointer
    if (!ConnectionManager)
    {
        UE_LOG(LogTemp, Error, TEXT("STDBSubscriptionManager failed to get STDBManagerSubsystem!"));
    }

    // --- Initialize the flag ---
    bHelperDelegatesBound = false;
}

void USTDBSubscriptionManager::Deinitialize()
{
    UE_LOG(LogTemp, Log, TEXT("Deinitializing STDBSubscriptionManager..."));

    // --- 1. Unbind from external systems ---
    // This is always safe and necessary to prevent leaks.
    if (ConnectionManager) // Use your cached 'Manager' property
    {
        ConnectionManager = nullptr;
        UE_LOG(LogTemp, Log, TEXT("Unbound from ConnectionManager delegates."));
    }

    // --- 2. Tell the primary connection to shut down ---
    // This closes the WebSocket and tells the worker thread to stop.
    if (PrimarySTDBConnection)
    {
        PrimarySTDBConnection->Disconnect();
        PrimarySTDBConnection = nullptr;
        // The socket's server-side subscriptions die with it — drop the
        // "already subscribed" latches NOW. Nulling the primary without this
        // erased the evidence UpdateConnectionHandler's reconnect-clear keys
        // on, so the telemetry-link latch survived into the next PIE and the
        // link table was never re-subscribed (telemetry dead all
        // session).
        ClearConnectionScopedState();
    }
    PrimaryTelemetryConnection = nullptr;

    // --- 3. DO NOT manually Unbind() or Unsubscribe() here ---
    // The TObjectPtr maps (PendingMinimalSubscriptions, ActiveFullDataSubscriptions, etc.)
    // and UPROPERTY() helper objects (PropertyEventHandler, etc.)
    // will be safely cleared by the Garbage Collector *after* this function returns.
    // Their destructors will handle unsubscribing without causing a race condition.
    // Manually calling Unbind() on our own delegates is what CAUSES the race.

    // --- 4. Clear non-UObject maps ---
    ConnectionIdLookup.Empty();
    TwinActorRegistry.Empty();
    TwinListeners.Empty();
    GlobalTwinListeners.Empty();
    DynamicTwinRegistry.Empty();

    // --- 5. Nullify helper pointers (optional, GC will do this) ---
    PropertyEventHandler = nullptr;
    TelemetryEventHandler = nullptr;
    CoreTwinEventHandler = nullptr;
	ModelEventHandler = nullptr;

    DatabaseCache = nullptr;

    // --- 6. Reset subscription state flags ---
    bHelperDelegatesBound = false;
    bTelemetryHandlersBound = false;
    bTelemetryLinksProcessed = false;
    BoundTelemetryRemoteTables = nullptr;
    BoundTwinTransformTable = nullptr;

    Super::Deinitialize(); // Call parent implementation last
    UE_LOG(LogTemp, Log, TEXT("STDBSubscriptionManager Deinitialized."));
}

void USTDBSubscriptionManager::ResetBindings()
{
    // --- 2. Tell the primary connection to shut down ---
    // This closes the WebSocket and tells the worker thread to stop.
    if (PrimarySTDBConnection)
    {
        PrimarySTDBConnection->Disconnect();
        PrimarySTDBConnection = nullptr;
        // See the identical call in the shutdown path above: latches must die
        // with the socket they describe, or the next session's re-subscribe
        // silently no-ops.
        ClearConnectionScopedState();
    }
    // The session's telemetry socket ends with it too. Kept, a next project with no Telemetry
    // deployment (OnConnected passes a null telemetry connection, which never replaces it)
    // would subscribe on this dead socket of the previous project.
    PrimaryTelemetryConnection = nullptr;

    // --- 3. DO NOT manually Unbind() or Unsubscribe() here ---
    // The TObjectPtr maps (PendingMinimalSubscriptions, ActiveFullDataSubscriptions, etc.)
    // and UPROPERTY() helper objects (PropertyEventHandler, etc.)
    // will be safely cleared by the Garbage Collector *after* this function returns.
    // Their destructors will handle unsubscribing without causing a race condition.
    // Manually calling Unbind() on our own delegates is what CAUSES the race.

    // --- 4. Clear non-UObject maps ---
    ConnectionIdLookup.Empty();
    TwinActorRegistry.Empty();

    DatabaseCache = nullptr;

    OnInitialStateSynced.RemoveAll(this);

    UnsubscribeForTesting();
    UnsubscribeForUser();
    UnsubscribeGlobals();

    ConnectionManager->OnConnected.RemoveAll(this);

    BIND_DELEGATE_SAFE(MinimalSubscriptionAppliedDelegate, this, USTDBSubscriptionManager, HandleMinimalTwinSubscriptionApplied);
    BIND_DELEGATE_SAFE(FullDataSubscriptionAppliedDelegate, this, USTDBSubscriptionManager, HandleFullDataSubscriptionApplied);
    BIND_DELEGATE_SAFE(TestSubscriptionAppliedDelegate, this, USTDBSubscriptionManager, HandleTestSubscriptionApplied);
    BIND_DELEGATE_SAFE(SubscriptionErrorDelegate, this, USTDBSubscriptionManager, HandleSubscriptionError);
    BIND_DELEGATE_SAFE(UserSubscriptionAppliedDelegate, this, USTDBSubscriptionManager, HandleUserSubscriptionApplied);

    // Reset all subscription state flags so next session starts fresh
    bHelperDelegatesBound = false;
    bTelemetryHandlersBound = false;
    bTelemetryLinksProcessed = false;
    BoundTelemetryRemoteTables = nullptr;
    BoundTwinTransformTable = nullptr;
}

UWorld* USTDBSubscriptionManager::GetGameWorld(const UObject* ContextObject)
{
    // First try to get the world from the context object
    if (ContextObject)
    {
        if (UWorld* World = ContextObject->GetWorld())
        {
            return World;
        }
    }

    // If no valid world is found, check global engine world contexts
    if (GEngine)
    {
        // Iterate through all world contexts
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            // Check for a suitable world type
            // EWorldType::Editor - Editor world
            // EWorldType::PIE - Play In Editor session
            // EWorldType::Game - Actual game world
            if (Context.World() &&
                (Context.WorldType == EWorldType::Editor ||
                    Context.WorldType == EWorldType::PIE ||
                    Context.WorldType == EWorldType::Game))
            {
                return Context.World();
            }
        }
    }

    return nullptr; // No valid world found
}

void USTDBSubscriptionManager::UpdateConnectionHandler(const FString& ConnectionId, UTTcDbConnection* CoreConnection, UTTtDbConnection* TelemetryConnection, FSpacetimeDBIdentity Identity, const FString& TokenRef)
{
    UE_LOG(LogTemp, Log, TEXT("SubscriptionManager: Received OnConnected for '%s'. Storing lookup."), *ConnectionId);
    ConnectionIdLookup.Emplace(CoreConnection, ConnectionId);

    // Update PrimarySTDBConnection if null OR if current one is stale (not active)
    if (CoreConnection && (!PrimarySTDBConnection || !PrimarySTDBConnection->IsActive())) {
        // The core SOCKET is being replaced (auto-reconnect after a drop, a token
        // refresh, or a new PIE session). Every "already subscribed" marker we hold
        // describes the dead socket, so drop them before the new one re-subscribes —
        // otherwise the re-subscribe silently no-ops. Skipped only on the very first
        // connect (nothing to invalidate).
        //
        // Keyed on "we HAD a primary", NOT on object identity: the connection manager
        // reuses the SAME UDbConnection instance across a disconnect/reconnect cycle
        // (a second PIE of an editor session reconnects the same
        // object, the old `Primary != CoreConnection` check skipped the clear, the
        // "_global_links_" latch survived describing the dead socket, and telemetry
        // stayed dead for the whole session). We only reach this branch when the held
        // primary was null or inactive, so a non-null primary here always means a
        // dead socket's state.
        // ResubscribeAllTelemetry already does exactly this for the telemetry maps
        // (see the comment at its Empty() calls); these are the core-side maps it misses.
        if (PrimarySTDBConnection != nullptr)
        {
            ClearConnectionScopedState();
        }

        PrimarySTDBConnection = CoreConnection;
        DatabaseCache = CoreConnection->Db;
        UE_LOG(LogTemp, Log, TEXT("SubscriptionManager: Connection '%s' designated as Primary."), *ConnectionId);
    }

    // Update PrimaryTelemetryConnection if null OR if current one is stale (not active)
    if (TelemetryConnection && (!PrimaryTelemetryConnection || !PrimaryTelemetryConnection->IsActive())) {
        // The telemetry SOCKET is being replaced — its server-side subscriptions are gone,
        // so the next ResubscribeAllTelemetry must actually replay. Distinguishes a real
        // telemetry reconnect from a core-only drop, where the telemetry socket (and every
        // subscription on it) survives untouched.
        //
        // Replacement ONLY — not the session's first connect (PrimaryTelemetryConnection
        // still null). Arming the flag there left it latched until the first reconnect, so
        // the first core-only drop of every session replayed onto the LIVE telemetry socket
        // — the exact flood the flag exists to prevent (and why the "fix" looked like it
        // did nothing: the flag self-cleared after that replay, so only drop #2 onward was
        // skipped). Same pattern as bReplacingConnection for the core socket above.
        if (PrimaryTelemetryConnection != nullptr && PrimaryTelemetryConnection != TelemetryConnection)
        {
            bTelemetryConnectionReplaced = true;
        }
        PrimaryTelemetryConnection = TelemetryConnection;
        UE_LOG(LogTemp, Log, TEXT("SubscriptionManager: TelemetryConnection stored/updated for '%s'."), *ConnectionId);
    }
}

void USTDBSubscriptionManager::ClearConnectionScopedState()
{
    // Handles are NOT unsubscribed: the socket they belong to is already gone, so an
    // Unsubscribe() would only spam "WebSocket is not connected". Drop them locally and
    // let the idempotent subscribe helpers issue fresh ones against the new socket.
    // Same rationale as ResubscribeAllTelemetry's Empty() block.

    // Gates SubscribeToTelemetryLinksForCachedTwins. Left latched, `twin_telemetry_link`
    // is never re-subscribed on the new socket, so no twin ever learns its stream names
    // and primitive telemetry (speed/heading/sensors) stays dead for the whole session.
    // HandleGlobalModelSubscriptionApplied re-calls that function on every connect, so
    // clearing the latch is enough — nothing needs to be re-issued here.
    ActiveTelemetryLinkSubscriptions.Empty();
    bTelemetryLinksProcessed = false;

    // Twins awaiting link rows from the dead socket. HandleTwinTelemetryLinkInserted
    // re-populates this as the fresh link rows land.
    PendingTelemetryLinkTwinIds.Empty();

    // Gates SubscribeToTwinData ("Twin '%s' is already subscribed or pending."). Left
    // populated, the reconnect path's ResubscribeToTwinData() no-ops for every twin, so
    // per-twin data — including the transform rows that reveal a Dynamic twin — never
    // arrives and the twin stays hidden/frozen forever.
    ActiveFullDataSubscriptions.Empty();
    PendingMinimalSubscriptions.Empty();

    // DELIBERATELY NOT CLEARED — clearing these regresses the reconnect:
    //
    //  - ActiveTransformStreamSubscriptions / ActiveStreamSubscriptions: these are TELEMETRY
    //    -socket maps, and they are ALSO the replay list. ResubscribeAllTelemetry reads them
    //    with GetKeys() to know which streams to re-issue, and only THEN empties them. Clearing
    //    them here erases that list, so the replay re-issues nothing:
    //        "ResubscribeAllTelemetry: Replayed 108 twin(s), 0 stream(s), 0 transform stream(s)"
    //    and every Dynamic twin stays hidden — the exact bug this function exists to fix.
    //    (Learned the hard way: the first version of this cleared them. Don't.)
    //    They are also NOT ours to clear: a core-only drop (Health: Core=0 Tel=1) leaves the
    //    telemetry socket alive, so its subscriptions are still valid server-side.
    //
    //  - ActivePerTwinTelemetrySubscriptions: same owner (telemetry socket).
    //    ResubscribeAllTelemetry empties it at the right moment, after snapshotting.
    //
    //  - DynamicTwinRegistry / TwinListeners / GlobalTwinListeners: the twin ACTORS survive
    //    an auto-reconnect, so wiping their routing/listener registries would leave live
    //    actors receiving nothing. (This is why the dead HandleManagerDisconnected, which
    //    does wipe them, must NOT simply be rebound to the disconnect delegate.)
    //
    //  - RequiredTablesByTwin: the other replay source ResubscribeAllTelemetry snapshots.
    //
    //  - bHelperDelegatesBound: BindDelegates force-resets it itself (see its top).
    //
    //  - bTelemetryHandlersBound / BoundTwinTransformTable / BoundTelemetryRemoteTables:
    //    HandleTelemetrySubscriptionApplied detects the table-pointer change and explicitly
    //    RemoveDynamic()s the old delegates before rebinding. Clearing the pointers here
    //    would defeat that comparison and DOUBLE-BIND every telemetry delegate.
    //
    // Rule of thumb: this function owns CORE-socket bookkeeping only. Telemetry-socket state
    // belongs to ResubscribeAllTelemetry, which knows how to snapshot before it clears.

    UE_LOG(LogTemp, Warning,
        TEXT("SubscriptionManager: core socket replaced — cleared connection-scoped subscription state (links latch, per-twin data, telemetry handles)."));
}

void USTDBSubscriptionManager::UpdateManagementConnectionHandler(const FString& ConnectionId, UTTcDbConnection* ManagementConnection, FSpacetimeDBIdentity Identity, const FString& TokenRef)
{
    // Update management connection if null OR if current one is stale (not active)
    if (ManagementConnection && (!STDBManagementConnection || !STDBManagementConnection->IsActive())) {
        STDBManagementConnection = ManagementConnection;
        ManagementCache = ManagementConnection->Db;
        UE_LOG(LogTemp, Log, TEXT("SubscriptionManager: ManagementConnection '%s' stored/updated."), *ConnectionId);
    }
}

void USTDBSubscriptionManager::HandleManagerConnected(const FString& ConnectionId, UTTcDbConnection* CoreConnection, UTTtDbConnection* TelemetryConnection, FSpacetimeDBIdentity Identity, const FString& Token)
{
    UpdateConnectionHandler(ConnectionId, CoreConnection, TelemetryConnection, Identity, Token);

    // When telemetry connection becomes available, subscribe for any streams already registered in DynamicTwinRegistry
    // This handles the case where actors registered while the connection was not active
    if (TelemetryConnection && TelemetryConnection->IsActive() && DynamicTwinRegistry.Num() > 0)
    {
        UE_LOG(LogTemp, Log, TEXT("HandleManagerConnected: Telemetry connection active, subscribing for %d pending dynamic twin streams"), DynamicTwinRegistry.Num());
        for (const auto& Pair : DynamicTwinRegistry)
        {
            const FString& StreamName = Pair.Key;
            if (!ActiveTransformStreamSubscriptions.Contains(StreamName))
            {
                UE_LOG(LogTemp, Log, TEXT("HandleManagerConnected: Creating subscription for pending stream '%s'"), *StreamName);
                SubscribeToTransformStream(StreamName);
            }
        }
    }
}

// Add this function to STDBSubscriptionManager.cpp
void USTDBSubscriptionManager::HandleManagerDisconnected(const FString& ConnectionId, const FString& Error)
{
    UE_LOG(LogTemp, Warning, TEXT("SubscriptionManager: Connection '%s' disconnected. Reason: %s"), *ConnectionId, *Error);

    UTTcDbConnection* DisconnectedConnection = nullptr;
    for (auto const& [ConnPtr, Id] : ConnectionIdLookup) 
    { 
        if (Id == ConnectionId) 
        { 
            DisconnectedConnection = ConnPtr; 
            break; 
        } 
    }

    if (DisconnectedConnection) 
    { 
        ConnectionIdLookup.Remove(DisconnectedConnection); 
    }

    if (DisconnectedConnection == PrimarySTDBConnection)
    {
        UE_LOG(LogTemp, Warning, TEXT("Primary connection '%s' disconnected. Clearing all subscriptions."), *ConnectionId);

        // NOTE: We don't manually unbind helper delegates here. The UPROPERTY() helper objects
        // (PropertyEventHandler, TelemetryEventHandler, etc.) will be cleaned up by the GC.
        // Manual unbinding can cause race conditions with the async subscription system.
        // See Deinitialize() comments for more details.

        bHelperDelegatesBound = false; // Reset the flag so delegates can be re-bound on reconnect
        bTelemetryHandlersBound = false; // Reset telemetry handler guard for reconnect
        BoundTelemetryRemoteTables = nullptr; // Clear bound DbView so handlers rebind to new Context.Db on reconnect
        BoundTwinTransformTable = nullptr; // Clear bound table proxy
        bTelemetryLinksProcessed = false; // Reset telemetry links guard for reconnect
        BoundConnectionName.Empty(); // Clear bound connection so reconnect to same database creates fresh bindings

        // Clean up subscriptions
        for (auto& Elem : PendingMinimalSubscriptions) 
        { 
            if (Elem.Value) 
                Elem.Value->Unsubscribe(); 
        }

        PendingMinimalSubscriptions.Empty();

        for (auto& Elem : ActiveFullDataSubscriptions) 
        { 
            if (Elem.Value) 
                Elem.Value->Unsubscribe(); 
        }

        ActiveFullDataSubscriptions.Empty();
        UnsubscribeForTesting();

        // Clear telemetry subscriptions (transform streams, per-twin telemetry, telemetry links)
        for (auto& Elem : ActiveTransformStreamSubscriptions)
        {
            if (Elem.Value)
                Elem.Value->Unsubscribe();
        }
        ActiveTransformStreamSubscriptions.Empty();

        for (auto& Elem : ActivePerTwinTelemetrySubscriptions)
        {
            if (Elem.Value)
                Elem.Value->Unsubscribe();
        }
        ActivePerTwinTelemetrySubscriptions.Empty();

        for (auto& Elem : ActiveStreamSubscriptions)
        {
            if (Elem.Value)
                Elem.Value->Unsubscribe();
        }
        ActiveStreamSubscriptions.Empty();

        for (auto& Elem : ActiveTelemetryLinkSubscriptions)
        {
            if (Elem.Value)
                Elem.Value->Unsubscribe();
        }
        ActiveTelemetryLinkSubscriptions.Empty();

        // Clear listener registries
        DynamicTwinRegistry.Empty();
        TwinListeners.Empty();
        GlobalTwinListeners.Empty();

        PrimarySTDBConnection = nullptr;
        PrimaryTelemetryConnection = nullptr;
        DatabaseCache = nullptr;
    }
}

// Global Model Subscription Handlers (Logging only)
void USTDBSubscriptionManager::HandleGlobalModelSubscriptionApplied(const FTTcSubscriptionEventContext& Context)
{
    DatabaseCache = Context.Db;

    UE_LOG(LogTemp, Log, TEXT("Global DTDL model subscription applied successfully."));

    for (auto const& [SubscriptionName, Handle] : PendingMinimalSubscriptions) {
        if (Handle)
        {
            if (SubscriptionName == "CoreSubscription")
            {
                ActiveFullDataSubscriptions.Add(SubscriptionName, Handle);
                UE_LOG(LogTemp, Log, TEXT("SubscriptionManager: Core subscription applied success!"));
                break;
            }
        }
    }

    // After global sync, subscribe to relationships for all twins in cache
    SubscribeToRelationshipsForCachedTwins();

    // Subscribe to telemetry links for all twins - this discovers stream_names
    // and then subscribes to the actual telemetry tables for each stream
    SubscribeToTelemetryLinksForCachedTwins();

    // After system_config is cached: it names the project's display-name property.
    SubscribeToDisplayNames();

    OnInitialStateSynced.Broadcast();
}

void USTDBSubscriptionManager::SubscribeToDisplayNames()
{
    if (!PrimarySTDBConnection || ActiveFullDataSubscriptions.Contains(TEXT("_display_names_")))
    {
        return;
    }

    // One pair per candidate: twin_property (name -> property_id, read by
    // GetTwinDisplayName's twin_id filter) and the string value joined on the
    // property_id primary keys. Subscription joins need indexed join columns;
    // both sides are PKs, so this compiles (live-checked on a 10k-twin project).
    // Rows overlapping a per-actor twin_property subscription are ref-counted by
    // the client cache, so actor twins are unaffected.
    TArray<FString> Queries;
    for (const FString& Candidate : USTDBFunctionLibrary::GetDisplayNamePropertyCandidates())
    {
        const FString Name = Candidate.Replace(TEXT("'"), TEXT("''"));
        Queries.Add(FString::Printf(TEXT("SELECT * FROM twin_property WHERE name = '%s'"), *Name));
        Queries.Add(FString::Printf(
            TEXT("SELECT primitive_property_string.* FROM primitive_property_string JOIN twin_property ON primitive_property_string.property_id = twin_property.property_id WHERE twin_property.name = '%s'"),
            *Name));
    }

    UE_LOG(LogTemp, Log, TEXT("SubscribeToDisplayNames: %d queries."), Queries.Num());

    UTTcSubscriptionHandle* Handle = PrimarySTDBConnection->SubscriptionBuilder()
        ->OnError(SubscriptionErrorDelegate)
        ->Subscribe(Queries);
    if (Handle)
    {
        ActiveFullDataSubscriptions.Add(TEXT("_display_names_"), Handle);
    }
}

void USTDBSubscriptionManager::AcquireTwinDataById(const FString& TwinId)
{
    // A null actor is tolerated by both register paths; the TwinId-keyed
    // subscription is the same one an actor would create.
    SubscribeToTwinData(TwinId, nullptr);
}

void USTDBSubscriptionManager::ReleaseTwinDataById(const FString& TwinId)
{
    const TWeakObjectPtr<AActor>* Owner = TwinActorRegistry.Find(TwinId);
    if (Owner && Owner->IsValid())
    {
        return; // an actor spawned for this twin and now shares the subscription
    }
    UnsubscribeFromTwinData(TwinId, nullptr);
}

void USTDBSubscriptionManager::SubscribeToRelationshipsForCachedTwins()
{
    if (!PrimarySTDBConnection)
    {
        UE_LOG(LogTemp, Warning, TEXT("SubscribeToRelationshipsForCachedTwins: No primary connection."));
        return;
    }

    if (!DatabaseCache || !DatabaseCache->DigitalTwin)
    {
        UE_LOG(LogTemp, Warning, TEXT("SubscribeToRelationshipsForCachedTwins: No twins in cache."));
        return;
    }

    // Count twins for logging
    int32 TwinCount = DatabaseCache->DigitalTwin->Count();
    if (TwinCount == 0)
    {
        UE_LOG(LogTemp, Log, TEXT("SubscribeToRelationshipsForCachedTwins: No twins found in cache, skipping relationship subscription."));
        return;
    }

    // Subscribe to ALL relationships - Spacetime doesn't support IN clause
    // Client-side filtering can be done when needed
    FString RelationshipQuery = TEXT("SELECT * FROM twin_relationship_instance");

    UE_LOG(LogTemp, Log, TEXT("SubscribeToRelationshipsForCachedTwins: Subscribing to all relationships (twins in cache: %d)."), TwinCount);

    FTTcOnSubscriptionApplied AppliedCb;
    AppliedCb.BindUFunction(this, FName("HandleRelationshipBatchSubscriptionApplied"));

    FTTcOnSubscriptionError ErrorCb;
    ErrorCb.BindUFunction(this, FName("HandleRelationshipBatchSubscriptionError"));

    UTTcSubscriptionHandle* Handle = PrimarySTDBConnection->SubscriptionBuilder()
        ->OnApplied(AppliedCb)
        ->OnError(ErrorCb)
        ->Subscribe({ RelationshipQuery });

    if (Handle)
    {
        ActiveFullDataSubscriptions.Add(TEXT("GlobalRelationships"), Handle);
        UE_LOG(LogTemp, Log, TEXT("SubscribeToRelationshipsForCachedTwins: Subscription created successfully."));
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("SubscribeToRelationshipsForCachedTwins: Failed to create subscription handle."));
    }
}

void USTDBSubscriptionManager::HandleRelationshipBatchSubscriptionApplied(const FTTcSubscriptionEventContext& Context)
{
    DatabaseCache = Context.Db;
    bGlobalRelationshipsSubscribed = true;

    int32 RelationshipCount = 0;
    if (DatabaseCache && DatabaseCache->TwinRelationshipInstance)
    {
        RelationshipCount = DatabaseCache->TwinRelationshipInstance->Count();
    }

    UE_LOG(LogTemp, Log, TEXT("Global relationship subscription applied. %d relationships now in cache."), RelationshipCount);

    // Broadcast event so UI can update (e.g., "Show All Relationships" feature)
    OnRelationshipsLoaded.Broadcast();
}

void USTDBSubscriptionManager::HandleRelationshipBatchSubscriptionError(const FTTcErrorContext& Context)
{
    UE_LOG(LogTemp, Error, TEXT("Global relationship subscription FAILED: %s"), *Context.Error);
}

void USTDBSubscriptionManager::HandleGlobalModelSubscriptionError(const FTTcErrorContext& Context)
{
    UE_LOG(LogTemp, Error, TEXT("Global DTDL model subscription FAILED: %s"), *Context.Error);
}

void USTDBSubscriptionManager::HandleUserSubscriptionApplied(const FTTcSubscriptionEventContext& Context)
{
    DatabaseCache = Context.Db;
    UE_LOG(LogTemp, Log, TEXT("SubscribeToUser success!"));

    if (DatabaseCache && DatabaseCache->ModuleUser) {
        ActiveUserSubscription = PendingUserSubscription;
        PendingUserSubscription = nullptr;
        OnUserLoaded.Broadcast();
    }

    /*PrimarySTDBConnection->Reducers->SetSystemConfig("Latitude", "40.022385");
    PrimarySTDBConnection->Reducers->SetSystemConfig("Longitude", "-79.88665");
    PrimarySTDBConnection->Reducers->SetSystemConfig("Altitude", "204.0");*/
}

void USTDBSubscriptionManager::HandleTelemetrySubscriptionApplied(const FTTtSubscriptionEventContext& Context)
{
    UE_LOG(LogTemp, Verbose, TEXT("HandleTelemetrySubscriptionApplied: Context.Db=%p, Context.Db->TwinTransform=%p, BoundRemoteTables=%p, BoundTwinTransform=%p, bTelemetryHandlersBound=%d"),
        Context.Db, Context.Db ? Context.Db->TwinTransform : nullptr, BoundTelemetryRemoteTables.Get(), BoundTwinTransformTable.Get(), bTelemetryHandlersBound ? 1 : 0);

    // Check if the TwinTransform table proxy has changed (can happen independently of RemoteTables)
    // This is the key check - the parent RemoteTables might stay the same, but the table proxy can be recreated
    const bool bTwinTransformChanged = (BoundTwinTransformTable != nullptr && BoundTwinTransformTable != Context.Db->TwinTransform);
    const bool bDbViewChanged = (BoundTelemetryRemoteTables != nullptr && BoundTelemetryRemoteTables != Context.Db);
    const bool bNeedRebind = bTwinTransformChanged || bDbViewChanged;

    UE_LOG(LogTemp, Verbose, TEXT("HandleTelemetrySubscriptionApplied: bTwinTransformChanged=%d, bDbViewChanged=%d, bNeedRebind=%d"),
        bTwinTransformChanged ? 1 : 0, bDbViewChanged ? 1 : 0, bNeedRebind ? 1 : 0);

    if (bNeedRebind)
    {
        UE_LOG(LogTemp, Verbose, TEXT("HandleTelemetrySubscriptionApplied: Unbinding handlers before rebinding."));

        // Unbind from old table proxies
        if (BoundTelemetryRemoteTables && TelemetryEventHandler)
        {
#define TT_UNBIND_TELEMETRY(T) \
            if (BoundTelemetryRemoteTables->PrimitiveTelemetry##T) \
            { \
                BoundTelemetryRemoteTables->PrimitiveTelemetry##T->OnInsert.RemoveDynamic(TelemetryEventHandler, &USTDBTelemetryEventHandler::HandlePrimitiveTelemetry##T##Insert); \
                BoundTelemetryRemoteTables->PrimitiveTelemetry##T->OnUpdate.RemoveDynamic(TelemetryEventHandler, &USTDBTelemetryEventHandler::HandlePrimitiveTelemetry##T##Update); \
            }
            TT_FOREACH_PRIMITIVE_TELEMETRY(TT_UNBIND_TELEMETRY)
#undef TT_UNBIND_TELEMETRY
        }
        if (BoundTwinTransformTable)
        {
            BoundTwinTransformTable->OnInsert.RemoveDynamic(this, &USTDBSubscriptionManager::HandleTwinTransformInsert);
            BoundTwinTransformTable->OnUpdate.RemoveDynamic(this, &USTDBSubscriptionManager::HandleTwinTransformUpdate);
        }

        BoundTelemetryRemoteTables = nullptr;
        BoundTwinTransformTable = nullptr;
        bTelemetryHandlersBound = false;
    }

    // Guard: Only bind handlers once per table proxy instance
    if (bTelemetryHandlersBound && BoundTwinTransformTable == Context.Db->TwinTransform)
    {
        UE_LOG(LogTemp, Verbose, TEXT("SubscriptionManager: Telemetry handlers already bound to this table proxy, skipping."));
        OnTelemetryTestSynced.Broadcast();
        return;
    }

    // Now that telemetry subscription is applied, bind the telemetry event handlers
    // This is the right time because Context.Db is now valid
    if (TelemetryEventHandler && Context.Db)
    {
        // Every primitive telemetry table, so each ITurboTwinListener::OnTelemetry<T>Received
        // fires (with only the double table bound, the other typed
        // callbacks never dispatched). Guarded against duplicate binding when multiple
        // subscriptions share this callback.
#define TT_BIND_TELEMETRY(T) \
        if (Context.Db->PrimitiveTelemetry##T && !Context.Db->PrimitiveTelemetry##T->OnInsert.IsAlreadyBound(TelemetryEventHandler, &USTDBTelemetryEventHandler::HandlePrimitiveTelemetry##T##Insert)) \
        { \
            Context.Db->PrimitiveTelemetry##T->OnInsert.AddDynamic(TelemetryEventHandler, &USTDBTelemetryEventHandler::HandlePrimitiveTelemetry##T##Insert); \
            Context.Db->PrimitiveTelemetry##T->OnUpdate.AddDynamic(TelemetryEventHandler, &USTDBTelemetryEventHandler::HandlePrimitiveTelemetry##T##Update); \
        }
        TT_FOREACH_PRIMITIVE_TELEMETRY(TT_BIND_TELEMETRY)
#undef TT_BIND_TELEMETRY
        UE_LOG(LogTemp, Verbose, TEXT("SubscriptionManager: Bound primitive telemetry handlers to TelemetryConnection."));

        // Bind TwinTransform handlers for dynamic location updates
        if (Context.Db->TwinTransform)
        {
            // Guard against duplicate binding when multiple subscriptions share this callback
            if (!Context.Db->TwinTransform->OnInsert.IsAlreadyBound(this, &USTDBSubscriptionManager::HandleTwinTransformInsert))
            {
                Context.Db->TwinTransform->OnInsert.AddDynamic(this, &USTDBSubscriptionManager::HandleTwinTransformInsert);
                Context.Db->TwinTransform->OnUpdate.AddDynamic(this, &USTDBSubscriptionManager::HandleTwinTransformUpdate);
            }
            BoundTwinTransformTable = Context.Db->TwinTransform;
            UE_LOG(LogTemp, Verbose, TEXT("SubscriptionManager: Bound TwinTransform handlers for dynamic location updates."));
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("SubscriptionManager: TwinTransform table not available after subscription."));
        }

        BoundTelemetryRemoteTables = Context.Db;
        bTelemetryHandlersBound = true;
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("SubscriptionManager: Cannot bind telemetry handlers - TelemetryEventHandler or Context.Db is null."));
    }

    // Broadcast telemetry test synced delegate for automation tests
    OnTelemetryTestSynced.Broadcast();
}

void USTDBSubscriptionManager::HandleTelemetrySubscriptionError(const FTTtErrorContext& Context)
{
    UE_LOG(LogTemp, Error, TEXT("SubscriptionManager: Telemetry subscription FAILED: %s"), *Context.Error);
}

void USTDBSubscriptionManager::HandleTwinTransformInsert(const FTTtEventContext& Context, const FTTtTwinTransformType& NewRow)
{
    ++TransformEventsReceived;
    UE_LOG(LogTemp, Verbose, TEXT("SubscriptionManager: TwinTransform INSERT - StreamName='%s', Lat=%f, Lon=%f, Elev=%f, DynamicTwinRegistry has %d streams"),
        *NewRow.StreamName, NewRow.Latitude, NewRow.Longitude, NewRow.Elevation, DynamicTwinRegistry.Num());

    // Route transform update to all registered TwinActors that use this stream
    RouteTransformUpdateToActors(NewRow);
}

void USTDBSubscriptionManager::HandleTwinTransformUpdate(const FTTtEventContext& Context, const FTTtTwinTransformType& OldRow, const FTTtTwinTransformType& NewRow)
{
    ++TransformEventsReceived;
    UE_LOG(LogTemp, Verbose, TEXT("SubscriptionManager: TwinTransform UPDATE - StreamName='%s', Lat=%f, Lon=%f, Elev=%f, DynamicTwinRegistry has %d streams"),
        *NewRow.StreamName, NewRow.Latitude, NewRow.Longitude, NewRow.Elevation, DynamicTwinRegistry.Num());

    // Route transform update to all registered TwinActors that use this stream
    RouteTransformUpdateToActors(NewRow);
}

void USTDBSubscriptionManager::RouteTransformUpdateToActors(const FTTtTwinTransformType& TransformData)
{
    LatestTransformEventMicros.Add(TransformData.StreamName, TransformData.EventTime.MicrosecondsSinceEpoch);

    // Look up TwinId from stream name via cached metadata (needed for interface calls)
    FString TwinId = GetTwinIdForStream(TransformData.StreamName);

    // 1. Notify actors registered for this specific stream via ITurboTwinListener interface
    TArray<TWeakObjectPtr<AActor>>* ActorsPtr = DynamicTwinRegistry.Find(TransformData.StreamName);

    UE_LOG(LogTemp, Verbose, TEXT("RouteTransformUpdateToActors: StreamName='%s', Found %d actors in DynamicTwinRegistry for this stream"),
        *TransformData.StreamName, ActorsPtr ? ActorsPtr->Num() : 0);

    if (ActorsPtr)
    {
        // Remove stale (destroyed) actors to prevent repeated warnings after EndPlay
        ActorsPtr->RemoveAll([](const TWeakObjectPtr<AActor>& Ptr) { return !Ptr.IsValid(); });

        if (ActorsPtr->Num() == 0)
        {
            DynamicTwinRegistry.Remove(TransformData.StreamName);
        }
        else
        {
            TransformEventsRouted += ActorsPtr->Num();
            for (TWeakObjectPtr<AActor>& ActorPtr : *ActorsPtr)
            {
                AActor* Actor = ActorPtr.Get();

                // Dispatch via ITurboTwinListener interface
                if (Actor->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
                {
                    UE_LOG(LogTemp, Verbose, TEXT("RouteTransformUpdateToActors: Calling OnTransformUpdated on actor '%s'"), *Actor->GetName());
                    ITurboTwinListener::Execute_OnTransformUpdated(Actor, TwinId,
                        TransformData.Latitude, TransformData.Longitude, TransformData.Elevation,
                        TransformData.Roll, TransformData.Pitch, TransformData.Yaw);
                }
                else
                {
                    UE_LOG(LogTemp, Warning, TEXT("RouteTransformUpdateToActors: Actor '%s' does not implement ITurboTwinListener interface"), *Actor->GetName());
                }
            }
        }
    }

    // 2. Notify listeners via unified listener system

    UE_LOG(LogTemp, Verbose, TEXT("RouteTransformUpdateToActors: StreamName='%s' -> TwinId='%s', TwinListeners has %d entries for this TwinId"),
        *TransformData.StreamName, *TwinId, TwinListeners.Contains(TwinId) ? TwinListeners[TwinId].Num() : 0);

    // Helper lambda to dispatch to a listener
    auto DispatchToListener = [&](UObject* Listener)
    {
        if (!IsValid(Listener))
        {
            return;
        }

        if (Listener->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
        {
            ITurboTwinListener::Execute_OnTransformUpdated(Listener, TwinId,
                TransformData.Latitude, TransformData.Longitude, TransformData.Elevation,
                TransformData.Roll, TransformData.Pitch, TransformData.Yaw);
        }
    };

    // 2a. Notify listeners for this specific TwinId
    if (TArray<TWeakObjectPtr<UObject>>* Listeners = TwinListeners.Find(TwinId))
    {
        for (TWeakObjectPtr<UObject>& ListenerPtr : *Listeners)
        {
            DispatchToListener(ListenerPtr.Get());
        }
    }

    // 2b. Also check by stream name (in case listener registered with stream name)
    if (!TwinId.Equals(TransformData.StreamName, ESearchCase::IgnoreCase))
    {
        if (TArray<TWeakObjectPtr<UObject>>* Listeners = TwinListeners.Find(TransformData.StreamName))
        {
            for (TWeakObjectPtr<UObject>& ListenerPtr : *Listeners)
            {
                DispatchToListener(ListenerPtr.Get());
            }
        }
    }

    // 2c. Notify global twin listeners (AllTwins scope)
    for (TWeakObjectPtr<UObject>& ListenerPtr : GlobalTwinListeners)
    {
        DispatchToListener(ListenerPtr.Get());
    }
}

void USTDBSubscriptionManager::NotifyTwinMovingChanged(const FString& TwinId, bool bMoving)
{
    if (TwinId.IsEmpty())
    {
        return;
    }

    // OnTwinMovingChanged carries no TwinId, so it follows THE ROUTING RULE on
    // GetSpecificTwinListeners: SpecificTwin scope only, never broadcast, because a broadcast
    // listener could not tell which twin started or stopped moving.
    const TArray<UObject*> Listeners = GetSpecificTwinListeners(TwinId);

    UE_LOG(LogTemp, Verbose, TEXT("NotifyTwinMovingChanged: TwinId='%s' bMoving=%s, %d listener(s)"),
        *TwinId, bMoving ? TEXT("true") : TEXT("false"), Listeners.Num());

    for (UObject* Listener : Listeners)
    {
        if (IsValid(Listener) && Listener->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
        {
            ITurboTwinListener::Execute_OnTwinMovingChanged(Listener, bMoving);
        }
    }
}

void USTDBSubscriptionManager::RegisterDynamicTwin(AActor* TwinActor, const FString& StreamName)
{
    if (!IsValid(TwinActor) || StreamName.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("RegisterDynamicTwin: Invalid actor or empty StreamName"));
        return;
    }

    // First unregister from any existing stream
    UnregisterDynamicTwin(TwinActor);

    // Add to the new stream's registry
    TArray<TWeakObjectPtr<AActor>>& Actors = DynamicTwinRegistry.FindOrAdd(StreamName);
    Actors.AddUnique(TwinActor);

    UE_LOG(LogTemp, Verbose, TEXT("RegisterDynamicTwin: Actor '%s' registered for stream '%s'. DynamicTwinRegistry now has %d streams, this stream has %d actors"),
        *TwinActor->GetName(), *StreamName, DynamicTwinRegistry.Num(), Actors.Num());

    // Subscribe to the twin_transform table for this stream (ensures data arrives)
    SubscribeToTransformStream(StreamName);
}

void USTDBSubscriptionManager::UnregisterDynamicTwin(AActor* TwinActor)
{
    if (!TwinActor)
    {
        return;
    }

    // Remove from all streams
    for (auto& Pair : DynamicTwinRegistry)
    {
        Pair.Value.Remove(TwinActor);
    }

    // Clean up empty entries and their subscriptions
    for (auto It = DynamicTwinRegistry.CreateIterator(); It; ++It)
    {
        if (It->Value.Num() == 0)
        {
            // No more actors listening to this stream - unsubscribe and remove
            const FString& StreamName = It->Key;
            if (TObjectPtr<UTTtSubscriptionHandle>* HandlePtr = ActiveTransformStreamSubscriptions.Find(StreamName))
            {
                if (*HandlePtr)
                {
                    (*HandlePtr)->Unsubscribe();
                }
                ActiveTransformStreamSubscriptions.Remove(StreamName);
                UE_LOG(LogTemp, Verbose, TEXT("UnregisterDynamicTwin: Unsubscribed from transform stream '%s' (no more listeners)"), *StreamName);
            }

            // Reset telemetry handlers flag and clear bound table pointers so they get re-bound on next subscription
            if (ActiveTransformStreamSubscriptions.Num() == 0)
            {
                bTelemetryHandlersBound = false;
                BoundTwinTransformTable = nullptr;
                BoundTelemetryRemoteTables = nullptr;
                UE_LOG(LogTemp, Log, TEXT("UnregisterDynamicTwin: Reset telemetry handler state (no active transform subscriptions)"));
            }
            It.RemoveCurrent();
        }
    }
}

FString USTDBSubscriptionManager::GetTwinIdForStream(const FString& StreamName)
{
    // Look up TwinId from cached metadata using the stream_name BTree index
    if (!DatabaseCache)
    {
        UE_LOG(LogTemp, Warning, TEXT("GetTwinIdForStream: DatabaseCache is null, returning StreamName='%s'"), *StreamName);
        return StreamName;
    }

    if (DatabaseCache->TurbotwinMetadata && DatabaseCache->TurbotwinMetadata->StreamName)
    {
        const FStdbCoreModuleBindingsOptionalString Key(StreamName);
        TArray<FTTcTurboTwinMetadataType> Results = DatabaseCache->TurbotwinMetadata->StreamName->Filter(Key);
        if (Results.Num() > 0)
        {
            UE_LOG(LogTemp, Verbose, TEXT("GetTwinIdForStream: Found TwinId='%s' for StreamName='%s'"), *Results[0].TwinId, *StreamName);
            return Results[0].TwinId;
        }
        UE_LOG(LogTemp, Verbose, TEXT("GetTwinIdForStream: No match found for StreamName='%s'"), *StreamName);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("GetTwinIdForStream: TurbotwinMetadata table or StreamName index is null"));
    }

    // Fallback: return stream name as TwinId (for cases where they're the same)
    return StreamName;
}

// --- Actor Registration (Legacy - delegates to unified system) ---
void USTDBSubscriptionManager::RegisterTwinActor(AActor* TwinActor)
{
    ITurboTwinListener* TwinInterface = Cast<ITurboTwinListener>(TwinActor);
    if (!TwinInterface) return;

    // External filter first: an actor registered through RegisterExternalTwinListener has no
    // C++ filter override, so asking the interface would key the legacy registry on "".
    const FString TwinId = GetEffectiveListenerFilter(TwinActor);
    if (TwinId.IsEmpty()) return;

    // Legacy registry (kept for backward compatibility during migration)
    TwinActorRegistry.Emplace(TwinId, TwinActor);

    // Also register in unified system
    RegisterListener(TwinActor);

    UE_LOG(LogTemp, Log, TEXT("Actor '%s' registered globally for TwinId '%s'"), *TwinActor->GetName(), *TwinId);
}

void USTDBSubscriptionManager::RegisterWidget(UWidget* Widget)
{
	if (!Widget)
	{
		UE_LOG(LogTemp, Warning, TEXT("[PropFlow] RegisterWidget called with NULL widget"));
		return;
	}

	// Check if widget implements ITurboTwinListener
	bool bImplementsInterface = Widget->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass());
	FString TwinIdStr = TEXT("N/A");

	if (bImplementsInterface)
	{
		TwinIdStr = GetEffectiveListenerFilter(Widget);

		// Also register in unified system
		RegisterListener(Widget);
	}

	// Legacy registry (kept for backward compatibility during migration)
	RegisteredWidgets.Add(Widget);
	UE_LOG(LogTemp, Log, TEXT("[PropFlow] RegisterWidget: '%s' (class: %s) - TwinId='%s', ImplementsITurboTwinListener=%s, TotalWidgets=%d"),
		*Widget->GetName(),
		*Widget->GetClass()->GetName(),
		*TwinIdStr,
		bImplementsInterface ? TEXT("YES") : TEXT("NO"),
		RegisteredWidgets.Num());
}

void USTDBSubscriptionManager::UnregisterTwinActor(AActor* TwinActor)
{
    if (ITurboTwinListener* TwinInterface = Cast<ITurboTwinListener>(TwinActor))
    {
        // Resolve the filter BEFORE unregistering: UnregisterListener drops the external entry.
        const FString TwinId = GetEffectiveListenerFilter(TwinActor);
        if (!TwinId.IsEmpty())
        {
            // Legacy registry
            TwinActorRegistry.Remove(TwinId);
        }

        // Also unregister from unified system
        UnregisterListener(TwinActor);
    }
}

void USTDBSubscriptionManager::UnregisterWidget(UWidget* Widget)
{
	if (!Widget)
	{
		UE_LOG(LogTemp, Warning, TEXT("[PropFlow] UnregisterWidget called with NULL widget"));
		return;
	}

	FString TwinIdStr = TEXT("N/A");
	if (Widget->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
	{
		// Resolve the filter BEFORE unregistering: UnregisterListener drops the external entry.
		TwinIdStr = GetEffectiveListenerFilter(Widget);

		// Also unregister from unified system
		UnregisterListener(Widget);
	}

	// Legacy registry
	int32 RemovedCount = RegisteredWidgets.Remove(Widget);
	UE_LOG(LogTemp, Log, TEXT("[PropFlow] UnregisterWidget: '%s' (TwinId='%s') - Removed=%d, RemainingWidgets=%d"),
		*Widget->GetName(),
		*TwinIdStr,
		RemovedCount,
		RegisteredWidgets.Num());
}

// --- Unified Listener Registration - Simple API ---

void USTDBSubscriptionManager::RegisterToTwin(const FString& TwinId, UObject* Listener)
{
	if (!IsValid(Listener))
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterToTwin: Invalid listener object"));
		return;
	}

	if (!Listener->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterToTwin: %s does not implement ITurboTwinListener"), *Listener->GetName());
		return;
	}

	if (TwinId.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterToTwin: TwinId cannot be empty"));
		return;
	}

	RegisterListenerWithScope(Listener, ETwinSubscriptionScope::SpecificTwin, TwinId);

	// Also subscribe to twin_transform for this stream (for dynamic location updates)
	// The TwinId may be a stream_name for dynamic location twins
	SubscribeToTransformStream(TwinId);
}

void USTDBSubscriptionManager::RegisterToAllTwins(UObject* Listener)
{
	if (!IsValid(Listener))
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterToAllTwins: Invalid listener object"));
		return;
	}

	if (!Listener->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterToAllTwins: %s does not implement ITurboTwinListener"), *Listener->GetName());
		return;
	}

	RegisterListenerWithScope(Listener, ETwinSubscriptionScope::AllTwins, TEXT(""));
}

void USTDBSubscriptionManager::RegisterToModel(const FString& Dtmi, UObject* Listener)
{
	if (!IsValid(Listener))
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterToModel: Invalid listener object"));
		return;
	}

	if (!Listener->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterToModel: %s does not implement ITurboTwinListener"), *Listener->GetName());
		return;
	}

	if (Dtmi.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterToModel: Dtmi cannot be empty"));
		return;
	}

	RegisterListenerWithScope(Listener, ETwinSubscriptionScope::SpecificModel, Dtmi);
}

void USTDBSubscriptionManager::RegisterToAllModels(UObject* Listener)
{
	if (!IsValid(Listener))
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterToAllModels: Invalid listener object"));
		return;
	}

	if (!Listener->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterToAllModels: %s does not implement ITurboTwinListener"), *Listener->GetName());
		return;
	}

	RegisterListenerWithScope(Listener, ETwinSubscriptionScope::AllModels, TEXT(""));
}

void USTDBSubscriptionManager::RegisterToTwinsByModel(const FString& Dtmi, UObject* Listener)
{
	if (!IsValid(Listener))
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterToTwinsByModel: Invalid listener object"));
		return;
	}

	if (!Listener->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterToTwinsByModel: %s does not implement ITurboTwinListener"), *Listener->GetName());
		return;
	}

	if (Dtmi.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterToTwinsByModel: Dtmi cannot be empty"));
		return;
	}

	RegisterListenerWithScope(Listener, ETwinSubscriptionScope::TwinsByModelType, Dtmi);
}

// --- Advanced API (internal) ---

void USTDBSubscriptionManager::RegisterListener(UObject* Listener)
{
	if (!IsValid(Listener))
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterListener: Invalid listener object"));
		return;
	}

	// Must implement ITurboTwinListener
	if (!Listener->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterListener: %s does not implement ITurboTwinListener"), *Listener->GetName());
		return;
	}

	ITurboTwinListener* TwinInterface = Cast<ITurboTwinListener>(Listener);
	if (!TwinInterface)
	{
		UE_LOG(LogTemp, Error, TEXT("RegisterListener: Failed to cast %s to ITurboTwinListener"), *Listener->GetName());
		return;
	}

	// Get scope from the object; the filter comes from the external map when the listener was
	// registered through RegisterExternalTwinListener, and from the interface otherwise.
	ETwinSubscriptionScope Scope = TwinInterface->GetSubscriptionScope();
	FString Filter = GetEffectiveListenerFilter(Listener);

	RegisterListenerWithScope(Listener, Scope, Filter);
}

void USTDBSubscriptionManager::RegisterListenerWithScope(UObject* Listener, ETwinSubscriptionScope Scope, const FString& Filter)
{
	if (!IsValid(Listener))
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterListenerWithScope: Invalid listener object"));
		return;
	}

	// Check if already registered with same scope/filter
	if (TArray<FListenerSubscription>* ExistingSubs = ObjectSubscriptions.Find(Listener))
	{
		for (const FListenerSubscription& Sub : *ExistingSubs)
		{
			if (Sub.Scope == Scope && Sub.Filter == Filter)
			{
				UE_LOG(LogTemp, Verbose, TEXT("RegisterListenerWithScope: %s already registered for scope=%d, filter='%s'"),
					*Listener->GetName(), static_cast<int32>(Scope), *Filter);
				return;
			}
		}
	}

	// Add to appropriate registry based on scope
	switch (Scope)
	{
		case ETwinSubscriptionScope::SpecificTwin:
			if (!Filter.IsEmpty())
			{
				TwinListeners.FindOrAdd(Filter).AddUnique(Listener);
				UE_LOG(LogTemp, Log, TEXT("RegisterListener: %s (%s) registered for TwinId='%s'"),
					*Listener->GetName(), *Listener->GetClass()->GetName(), *Filter);
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("RegisterListener: %s has SpecificTwin scope but empty filter"), *Listener->GetName());
				return;
			}
			break;

		case ETwinSubscriptionScope::AllTwins:
			GlobalTwinListeners.AddUnique(Listener);
			UE_LOG(LogTemp, Log, TEXT("RegisterListener: %s (%s) registered for ALL twins (broadcast)"),
				*Listener->GetName(), *Listener->GetClass()->GetName());
			break;

		case ETwinSubscriptionScope::SpecificModel:
			if (!Filter.IsEmpty())
			{
				ModelListeners.FindOrAdd(Filter).AddUnique(Listener);
				UE_LOG(LogTemp, Log, TEXT("RegisterListener: %s (%s) registered for Model='%s'"),
					*Listener->GetName(), *Listener->GetClass()->GetName(), *Filter);
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("RegisterListener: %s has SpecificModel scope but empty filter"), *Listener->GetName());
				return;
			}
			break;

		case ETwinSubscriptionScope::AllModels:
			GlobalModelListeners.AddUnique(Listener);
			UE_LOG(LogTemp, Log, TEXT("RegisterListener: %s (%s) registered for ALL models (broadcast)"),
				*Listener->GetName(), *Listener->GetClass()->GetName());
			break;

		case ETwinSubscriptionScope::TwinsByModelType:
			if (!Filter.IsEmpty())
			{
				TwinsByModelTypeListeners.FindOrAdd(Filter).AddUnique(Listener);
				UE_LOG(LogTemp, Log, TEXT("RegisterListener: %s (%s) registered for twins of model type='%s'"),
					*Listener->GetName(), *Listener->GetClass()->GetName(), *Filter);
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("RegisterListener: %s has TwinsByModelType scope but empty filter"), *Listener->GetName());
				return;
			}
			break;
	}

	// Track subscription for reverse lookup (fast unregister)
	FListenerSubscription NewSub;
	NewSub.Scope = Scope;
	NewSub.Filter = Filter;
	ObjectSubscriptions.FindOrAdd(Listener).Add(NewSub);
}

void USTDBSubscriptionManager::UnregisterListener(UObject* Listener)
{
	if (!Listener)
	{
		return;
	}

	// An externally supplied filter belongs to the registration, so it goes with it. Done
	// before the early return below so a half-registered listener cannot leave one behind.
	ExternalListenerFilters.Remove(Listener);

	// Find all subscriptions via reverse lookup
	TArray<FListenerSubscription>* Subscriptions = ObjectSubscriptions.Find(Listener);
	if (!Subscriptions)
	{
		return; // Not registered
	}

	// Remove from each registry based on stored subscriptions
	for (const FListenerSubscription& Sub : *Subscriptions)
	{
		switch (Sub.Scope)
		{
			case ETwinSubscriptionScope::SpecificTwin:
				if (TArray<TWeakObjectPtr<UObject>>* Listeners = TwinListeners.Find(Sub.Filter))
				{
					Listeners->Remove(Listener);
					if (Listeners->Num() == 0)
					{
						TwinListeners.Remove(Sub.Filter);
					}
				}
				break;

			case ETwinSubscriptionScope::AllTwins:
				GlobalTwinListeners.Remove(Listener);
				break;

			case ETwinSubscriptionScope::SpecificModel:
				if (TArray<TWeakObjectPtr<UObject>>* Listeners = ModelListeners.Find(Sub.Filter))
				{
					Listeners->Remove(Listener);
					if (Listeners->Num() == 0)
					{
						ModelListeners.Remove(Sub.Filter);
					}
				}
				break;

			case ETwinSubscriptionScope::AllModels:
				GlobalModelListeners.Remove(Listener);
				break;

			case ETwinSubscriptionScope::TwinsByModelType:
				if (TArray<TWeakObjectPtr<UObject>>* Listeners = TwinsByModelTypeListeners.Find(Sub.Filter))
				{
					Listeners->Remove(Listener);
					if (Listeners->Num() == 0)
					{
						TwinsByModelTypeListeners.Remove(Sub.Filter);
					}
				}
				break;
		}
	}

	// Read the count BEFORE the removal: Subscriptions points into the map's own storage.
	const int32 RemovedSubscriptionCount = Subscriptions->Num();

	// Remove from reverse lookup
	ObjectSubscriptions.Remove(Listener);

	UE_LOG(LogTemp, Log, TEXT("UnregisterListener: %s unregistered from %d subscription(s)"),
		*Listener->GetName(), RemovedSubscriptionCount);
}

// --- External-Filter Registration (Blueprint listeners) ---

void USTDBSubscriptionManager::RegisterExternalTwinListener(UObject* Listener, const FString& TwinId, bool bReplayCurrentState)
{
	if (!IsValid(Listener))
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterExternalTwinListener: Invalid listener object"));
		return;
	}

	if (!Listener->GetClass()->ImplementsInterface(UTurboTwinListener::StaticClass()))
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterExternalTwinListener: %s does not implement ITurboTwinListener (add the TurboTwin Listener interface in Class Settings), TwinId='%s'"),
			*Listener->GetName(), *TwinId);
		return;
	}

	if (TwinId.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("RegisterExternalTwinListener: %s passed an empty TwinId, nothing registered"), *Listener->GetName());
		return;
	}

	// Moving a listener to a different twin: drop the old routing first, otherwise it keeps
	// hearing the twin it was registered against before.
	//
	// SURGICALLY. UnregisterListener would walk ObjectSubscriptions and remove this object from
	// EVERY registry it appears in, so a Blueprint HUD that called RegisterToAllTwins once at
	// BeginPlay and then follows the selected twin with this node would silently lose its
	// all-twins registration on the first selection change. Only the SpecificTwin entry for the
	// previous TwinId goes. The external-filter entry itself stays and is overwritten below.
	if (const FString* Existing = ExternalListenerFilters.Find(Listener))
	{
		const FString PreviousTwinId = *Existing;
		if (!PreviousTwinId.Equals(TwinId, ESearchCase::CaseSensitive))
		{
			UE_LOG(LogTemp, Log, TEXT("RegisterExternalTwinListener: %s moving from TwinId='%s' to TwinId='%s'"),
				*Listener->GetName(), *PreviousTwinId, *TwinId);
			RemoveSpecificTwinSubscription(Listener, PreviousTwinId);
		}
	}

	ExternalListenerFilters.Add(Listener, TwinId);

	// Same registry, same dispatch path as every other SpecificTwin listener. The external map
	// exists so the filter can be resolved without asking the interface, not to route events.
	RegisterListenerWithScope(Listener, ETwinSubscriptionScope::SpecificTwin, TwinId);

	UE_LOG(LogTemp, Log, TEXT("RegisterExternalTwinListener: %s (%s) registered for TwinId='%s' (replay=%s)"),
		*Listener->GetName(), *Listener->GetClass()->GetName(), *TwinId,
		bReplayCurrentState ? TEXT("true") : TEXT("false"));

	if (bReplayCurrentState)
	{
		ReplayCurrentStateToListener(Listener, TwinId);
	}
}

void USTDBSubscriptionManager::UnregisterExternalTwinListener(UObject* Listener)
{
	if (!Listener)
	{
		return;
	}

	// UnregisterListener drops the external-filter entry along with every registry entry. Dead
	// listeners that never unregistered are swept by the dispatch-time getters when they are
	// actually observed; a full-registry prune on every clean unregister would be pure waste.
	UnregisterListener(Listener);
}

FString USTDBSubscriptionManager::GetEffectiveListenerFilter(UObject* Listener) const
{
	if (!IsValid(Listener))
	{
		return FString();
	}

	// 1. Caller-supplied filter (RegisterExternalTwinListener / the Blueprint library node).
	if (const FString* Entry = ExternalListenerFilters.Find(Listener))
	{
		return *Entry;
	}

	// 2. Fall back to the interface, whose default returns GetListenerTwinId().
	if (ITurboTwinListener* TwinInterface = Cast<ITurboTwinListener>(Listener))
	{
		return TwinInterface->GetSubscriptionFilter();
	}

	return FString();
}

bool USTDBSubscriptionManager::DoesEffectiveFilterMatch(UObject* Listener, const FString& Filter) const
{
	// Delegates so the two-step resolution lives in ONE place. (An invalid or
	// unregistered listener resolves to the empty filter and can only match an
	// empty query, which no caller passes.)
	return GetEffectiveListenerFilter(Listener).Equals(Filter, ESearchCase::CaseSensitive);
}

void USTDBSubscriptionManager::ReplayCurrentStateToListener(UObject* Listener, const FString& TwinId)
{
	// SCOPING: replay is reached ONLY from
	// RegisterExternalTwinListener, the new registration path, and only when its caller asked
	// for it (bReplayCurrentState, default true, exposed as the opt-out on
	// UTurboTwinListenerLibrary::RegisterTwinListener). The legacy entry points
	// (RegisterTwinActor, RegisterWidget, SubscribeToTwinData, RegisterListener) deliberately
	// do NOT replay: their existing consumers were written against events-only delivery, and
	// some of them treat "first event" as "something just changed" (playing a sound, starting
	// an animation, appending to a log). Turning replay on underneath them would fire those
	// side effects on every registration, which is a behavior change nobody asked for and
	// nobody can opt out of, because those entry points carry no replay flag. New consumers
	// that want current state on late registration use the new API.
	if (!IsValid(Listener) || TwinId.IsEmpty())
	{
		return;
	}

	if (!PropertyEventHandler)
	{
		UE_LOG(LogTemp, Warning, TEXT("ReplayCurrentStateToListener: no property event handler, nothing replayed to %s for TwinId='%s'"),
			*Listener->GetName(), *TwinId);
		return;
	}

	// Properties only. Telemetry is a stream of samples, not state, so there is no current
	// value to replay; a telemetry listener starts hearing at the next sample either way.
	const int32 ReplayedCount = PropertyEventHandler->ReplayTwinPropertiesToListener(Listener, TwinId);

	// ORDERING GUARANTEE: this call is synchronous and runs on the game thread inside
	// RegisterExternalTwinListener, before that function returns. Table events are delivered on
	// the game thread too, so nothing can be dispatched to this listener between the moment it
	// entered the routing registry and the moment replay finishes. Replay therefore always
	// completes before the first live event reaches this listener.
	//
	// The one case that can deliver a value twice is registering from INSIDE a table callback:
	// the SDK writes the whole transaction into the cache and only then broadcasts the per-row
	// delegates (UDbConnectionBase::ApplyRegisteredTableUpdates), so a listener created during
	// that broadcast replays rows whose delegates have not fired yet, and then hears them
	// again. Harmless by construction, since both carry the same value, and it is the reason
	// replay is defined as "current state", not "each value exactly once".
	UE_LOG(LogTemp, Verbose, TEXT("ReplayCurrentStateToListener: replayed %d property value(s) to %s for TwinId='%s'"),
		ReplayedCount, *Listener->GetName(), *TwinId);
}

bool USTDBSubscriptionManager::AppendLiveListeners(const TArray<TWeakObjectPtr<UObject>>* Listeners, TArray<UObject*>& Out)
{
	bool bFoundStaleEntry = false;
	if (Listeners)
	{
		for (const TWeakObjectPtr<UObject>& WeakPtr : *Listeners)
		{
			if (UObject* Obj = WeakPtr.Get())
			{
				Out.AddUnique(Obj);
			}
			else
			{
				// Destroyed without unregistering; the caller triggers one full prune at the end
				// instead of per entry.
				bFoundStaleEntry = true;
			}
		}
	}
	return bFoundStaleEntry;
}

TArray<UObject*> USTDBSubscriptionManager::GetTwinUpdateListeners(const FString& TwinId, const FString& Dtmi) const
{
	TArray<UObject*> Result;

	bool bFoundStaleEntry = AppendLiveListeners(TwinListeners.Find(TwinId), Result);
	bFoundStaleEntry |= AppendLiveListeners(&GlobalTwinListeners, Result);
	if (!Dtmi.IsEmpty())
	{
		bFoundStaleEntry |= AppendLiveListeners(TwinsByModelTypeListeners.Find(Dtmi), Result);
	}

	if (bFoundStaleEntry)
	{
		PruneStaleListeners();
	}

	return Result;
}

TArray<UObject*> USTDBSubscriptionManager::GetSpecificTwinListeners(const FString& TwinId) const
{
	TArray<UObject*> Result;

	// Only the SpecificTwin registry. GlobalTwinListeners (AllTwins) and TwinsByModelTypeListeners
	// are deliberately NOT folded in here: see the header for why the TwinId-less callbacks must
	// not reach broadcast listeners.
	if (AppendLiveListeners(TwinListeners.Find(TwinId), Result))
	{
		PruneStaleListeners();
	}

	return Result;
}

TArray<UObject*> USTDBSubscriptionManager::GetModelUpdateListeners(const FString& Dtmi) const
{
	TArray<UObject*> Result;

	// Model scope needs the same opportunistic hygiene as the twin getters: this subsystem is an
	// engine subsystem, so an entry nothing prunes lives for the whole process.
	bool bFoundStaleEntry = AppendLiveListeners(ModelListeners.Find(Dtmi), Result);
	bFoundStaleEntry |= AppendLiveListeners(&GlobalModelListeners, Result);

	if (bFoundStaleEntry)
	{
		PruneStaleListeners();
	}

	return Result;
}

bool USTDBSubscriptionManager::HasListenersForTwin(const FString& TwinId) const
{
	// Check specific listeners
	if (const TArray<TWeakObjectPtr<UObject>>* Listeners = TwinListeners.Find(TwinId))
	{
		for (const TWeakObjectPtr<UObject>& WeakPtr : *Listeners)
		{
			if (WeakPtr.IsValid())
			{
				return true;
			}
		}
	}

	// Check global listeners
	for (const TWeakObjectPtr<UObject>& WeakPtr : GlobalTwinListeners)
	{
		if (WeakPtr.IsValid())
		{
			return true;
		}
	}

	return false;
}

void USTDBSubscriptionManager::RemoveSpecificTwinSubscription(UObject* Listener, const FString& TwinIdToDrop)
{
	if (!Listener || TwinIdToDrop.IsEmpty())
	{
		return;
	}

	if (TArray<TWeakObjectPtr<UObject>>* Listeners = TwinListeners.Find(TwinIdToDrop))
	{
		Listeners->Remove(Listener);
		if (Listeners->Num() == 0)
		{
			TwinListeners.Remove(TwinIdToDrop);
		}
	}

	// Keep the reverse lookup in step, otherwise a later UnregisterListener would try to remove
	// the listener from a twin it no longer follows.
	if (TArray<FListenerSubscription>* Subscriptions = ObjectSubscriptions.Find(Listener))
	{
		Subscriptions->RemoveAll([&TwinIdToDrop](const FListenerSubscription& Sub)
		{
			return Sub.Scope == ETwinSubscriptionScope::SpecificTwin && Sub.Filter == TwinIdToDrop;
		});

		if (Subscriptions->Num() == 0)
		{
			ObjectSubscriptions.Remove(Listener);
		}
	}
}

void USTDBSubscriptionManager::PruneStaleListeners() const
{
	auto PruneArray = [](TArray<TWeakObjectPtr<UObject>>& Listeners)
	{
		Listeners.RemoveAll([](const TWeakObjectPtr<UObject>& WeakPtr)
		{
			return !WeakPtr.IsValid();
		});
	};

	auto PruneMap = [&PruneArray](TMap<FString, TArray<TWeakObjectPtr<UObject>>>& Registry)
	{
		for (auto It = Registry.CreateIterator(); It; ++It)
		{
			PruneArray(It.Value());
			if (It.Value().Num() == 0)
			{
				It.RemoveCurrent();
			}
		}
	};

	PruneMap(TwinListeners);
	PruneMap(ModelListeners);
	PruneMap(TwinsByModelTypeListeners);
	PruneArray(GlobalTwinListeners);
	PruneArray(GlobalModelListeners);

	// Reverse lookup and external filters are weak-keyed, so a destroyed listener leaves an
	// entry that nothing else ever removes unless it unregistered itself.
	for (auto It = ObjectSubscriptions.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}

	for (auto It = ExternalListenerFilters.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
}

// --- Two-Stage Subscription ---
void USTDBSubscriptionManager::SubscribeToTwinData(const FString& TwinId, AActor* TwinActor)
{
    RegisterTwinActor(TwinActor); // Register immediately

    if (!PrimarySTDBConnection)
    {
        UE_LOG(LogTemp, Error, TEXT("SubscribeToTwinData (Stage 1) failed for '%s': No primary connection."), *TwinId);
        return;
    }

    if (ActiveFullDataSubscriptions.Contains(TwinId) || PendingMinimalSubscriptions.Contains(TwinId))
    {
        UE_LOG(LogTemp, Warning, TEXT("Twin '%s' is already subscribed or pending."), *TwinId);
        return;
    }

    // --- OPTIMIZATION: Check if twin data is already in cache from global subscription ---
    // If global digital_twin subscription is active, twin row is already available.
    // Skip Stage 1 (minimal subscription) but still subscribe to per-twin data (relationships, properties).
    if (DatabaseCache && DatabaseCache->DigitalTwin && DatabaseCache->DigitalTwin->TwinId)
    {
        const FTTcDigitalTwinType ExistingTwin = DatabaseCache->DigitalTwin->TwinId->Find(TwinId);
        if (!ExistingTwin.TwinId.IsEmpty())
        {
            UE_LOG(LogTemp, Log, TEXT("SubscribeToTwinData: Twin '%s' already in global cache. Skipping Stage 1, proceeding to per-twin data subscription."), *TwinId);
            // Go directly to Stage 2/3: Subscribe to per-twin data (relationships, properties, etc.)
            SubscribeToPerTwinData(TwinId, ExistingTwin.Dtmi);
            return;
        }
    }

    UE_LOG(LogTemp, Log, TEXT("Stage 1: Subscribing minimally to twin '%s' to get DTMI."), *TwinId);
    FString MinimalQuery = FString::Printf(TEXT("SELECT * FROM digital_twin WHERE twin_id = '%s'"), *TwinId);

    // Use the persistent, pre-bound member delegates
    if (!MinimalSubscriptionAppliedDelegate.IsBound() || !SubscriptionErrorDelegate.IsBound()) 
    { 
        UE_LOG(LogTemp, Error, TEXT("Minimal delegates not bound for twin '%s'."), *TwinId); 
        return; 
    }

    UTTcSubscriptionHandle* MinimalHandle = PrimarySTDBConnection->SubscriptionBuilder()
        ->OnApplied(MinimalSubscriptionAppliedDelegate) // Use Minimal delegate
        ->OnError(SubscriptionErrorDelegate)       // Use General error delegate
        ->Subscribe({ MinimalQuery });

    if (MinimalHandle) 
    { 
        PendingMinimalSubscriptions.Emplace(TwinId, MinimalHandle); 
    }
    else 
    { 
        UE_LOG(LogTemp, Error, TEXT("Failed to create minimal subscription handle for twin '%s'."), *TwinId); 
    }
}

void USTDBSubscriptionManager::HandleMinimalTwinSubscriptionApplied(const FTTcSubscriptionEventContext& Context)
{
    DatabaseCache = Context.Db;
    if (!DatabaseCache || !DatabaseCache->DigitalTwin)
    {
        return;
    }

    UE_LOG(LogTemp, Log, TEXT("Stage 2: Minimal subscription applied. Searching cache for pending twin..."));
    FString FoundTwinId = TEXT("Unknown");
    FString FoundDtmi = TEXT("Unknown");

    // Iterate pending subscriptions and check the received data
    for (auto It = PendingMinimalSubscriptions.CreateIterator(); It; ++It)
    {
        const FString& PendingTwinId = It->Key;
        const FTTcDigitalTwinType FoundTwinData = Context.Db->DigitalTwin->TwinId->Find(PendingTwinId);

        // CORRECTED: Use PascalCase as you specified
        if (!FoundTwinData.TwinId.IsEmpty())
        {
            FoundTwinId = FoundTwinData.TwinId;
            FoundDtmi = FoundTwinData.Dtmi;
            It.RemoveCurrent();
            break;
        }
    }

    if (FoundTwinId == TEXT("Unknown")) { /* ... Error */ return; }

    // Proceed to Stage 3: Subscribe to per-twin data
    SubscribeToPerTwinData(FoundTwinId, FoundDtmi);
}

void USTDBSubscriptionManager::SubscribeToPerTwinData(const FString& TwinId, const FString& Dtmi)
{
    // --- Check Model Capabilities ---
    FModelCapabilities Capabilities;
    if (!GetModelCapabilities(Dtmi, Capabilities))
    {
        UE_LOG(LogTemp, Warning, TEXT("SubscribeToPerTwinData: Failed to get capabilities for DTMI '%s'"), *Dtmi);
        return;
    }

    // --- Build Data Subscription Queries ---
    TArray<FString> DataQueries;

    // ========================================================================
    // === Logic to populate DataQueries based on capabilities ===
    // ========================================================================
    if (Capabilities.bHasProperties) {
        UE_LOG(LogTemp, Verbose, TEXT("Model for %s has properties. Adding ALL property table queries."), *TwinId);
        // One twin_property query per twin, not per property table.
        DataQueries.Add(FString::Printf(TEXT("SELECT * FROM twin_property WHERE twin_id = '%s'"), *TwinId));
        for (FString& PropertyTable : Capabilities.RequiredPropertyTables) {
            DataQueries.Add(FString::Printf(TEXT("SELECT * FROM %s WHERE twin_id = '%s'"), *PropertyTable , *TwinId));
        }
    }
    // Telemetry tables (primitive_telemetry_*) are in the TELEMETRY module, not Core.
    // Subscribe to per-twin telemetry on the TelemetryConnection.
    if (Capabilities.bHasTelemetry) {
        UE_LOG(LogTemp, Log, TEXT("Model for %s has telemetry. Subscribing to per-twin telemetry tables."), *TwinId);
        SubscribeToPerTwinTelemetry(TwinId, Capabilities.RequiredTelemetryTables);
    }
    if (Capabilities.bHasComponents) {
        // The component INSTANCE rows. Their property values already ride along
        // above (the merged capabilities include each component schema's tables),
        // but without this row nothing can group those values under a component.
        DataQueries.Add(FString::Printf(TEXT("SELECT * FROM twin_component WHERE twin_id = '%s'"), *TwinId));
    }
    if (Capabilities.bHasRelationships) {
        // Skip if relationships are already subscribed globally (batch subscription after global sync)
        if (bGlobalRelationshipsSubscribed)
        {
            UE_LOG(LogTemp, Verbose, TEXT("Model for %s has relationships. Skipping - already subscribed globally."), *TwinId);
        }
        else
        {
            UE_LOG(LogTemp, Verbose, TEXT("Model for %s has relationships. Adding relationship table queries."), *TwinId);
            DataQueries.Add(FString::Printf(TEXT("SELECT * FROM twin_relationship_instance WHERE source_twin_id = '%s' OR target_twin_id = '%s'"), *TwinId, *TwinId));
        }
    }
    // turbotwin_metadata is deliberately NOT queried per twin: it is already in the
    // global SubscribeCoreModelTables batch, so a per-twin WHERE twin_id copy adds a
    // server-side query without adding a single cached row. Consequence: a twin whose
    // model has no properties (and whose relationships are covered globally) now takes
    // the empty early-return below and gets NO per-twin core subscription at all. That
    // is correct for the OnTableSubscriptionApplied label-settle signal too: with no
    // twin_property rows there is no property-derived display name to settle.
    // ========================================================================

    if (DataQueries.Num() == 0)
    {
        UE_LOG(LogTemp, Log, TEXT("SubscribeToPerTwinData: No per-twin data tables needed for twin '%s'."), *TwinId);
        return;
    }

    UE_LOG(LogTemp, Log, TEXT("SubscribeToPerTwinData: Subscribing to %d data tables for twin '%s'."), DataQueries.Num(), *TwinId);

    // Broadcast OnTableSubscriptionApplied for this twin once its data lands
    // (same pending mechanism SubscribeToTablesForTwin uses). Consumers use it
    // to re-read the now-complete cache: per-row property events can fire
    // before this twin's twin_property rows are cached (the name resolves to
    // "UnknownProperty"), so anything derived from property NAMES, like the
    // display-name icon label, needs this end-of-apply signal to settle.
    PendingTableSubscriptionTwinIds.Add(TwinId);

    if (!FullDataSubscriptionAppliedDelegate.IsBound() || !SubscriptionErrorDelegate.IsBound())
    {
        UE_LOG(LogTemp, Error, TEXT("SubscribeToPerTwinData: Delegates not bound for twin '%s'."), *TwinId);
        return;
    }

    if (!PrimarySTDBConnection)
    {
        UE_LOG(LogTemp, Error, TEXT("SubscribeToPerTwinData: No primary connection for twin '%s'."), *TwinId);
        return;
    }

    UTTcSubscriptionHandle* DataHandle = PrimarySTDBConnection->SubscriptionBuilder()
        ->OnApplied(FullDataSubscriptionAppliedDelegate)
        ->OnError(SubscriptionErrorDelegate)
        ->Subscribe(DataQueries);

    if (DataHandle)
    {
        ActiveFullDataSubscriptions.Emplace(TwinId, DataHandle);
    }
}

void USTDBSubscriptionManager::SubscribeToPerTwinTelemetry(const FString& TwinId, const TSet<FString>& RequiredTelemetryTables)
{
    if (!PrimaryTelemetryConnection)
    {
        UE_LOG(LogTemp, Warning, TEXT("SubscribeToPerTwinTelemetry: No telemetry connection available for twin '%s'."), *TwinId);
        return;
    }

    if (RequiredTelemetryTables.Num() == 0)
    {
        UE_LOG(LogTemp, Verbose, TEXT("SubscribeToPerTwinTelemetry: No telemetry tables required for twin '%s'."), *TwinId);
        return;
    }

    // Remember the required tables so deferred retries (Insert handler) and link
    // update / delete rebuilds can re-subscribe without recomputing capabilities.
    RequiredTablesByTwin.Emplace(TwinId, RequiredTelemetryTables);

    // Skip if already subscribed for this twin. Resubscription is the responsibility
    // of ResubscribePerTwinTelemetry (it tears down the old handle first).
    if (ActivePerTwinTelemetrySubscriptions.Contains(TwinId))
    {
        UE_LOG(LogTemp, Verbose, TEXT("SubscribeToPerTwinTelemetry: Already subscribed for twin '%s'."), *TwinId);
        return;
    }

    // Resolve the actual stream_names for this twin from twin_telemetry_link.
    // Subscribing on stream_name is the only correct shape: telemetry tables are
    // keyed by stream_name, not twin_id, and the names are not derivable from TwinId.
    const TArray<FString> StreamNames =
        UTelemetryHelperFunctionLibrary::GetAllLinkedStreamNames(TwinId, /*OptionalConnectionName=*/FString());

    if (StreamNames.Num() == 0)
    {
        // Link rows for this twin are not in cache yet (e.g. twin spawned after the
        // initial global link sync). Defer: HandleTwinTelemetryLinkInserted retries
        // once the first link row arrives.
        PendingTelemetryLinkTwinIds.Add(TwinId);
        UE_LOG(LogTemp, Log,
            TEXT("SubscribeToPerTwinTelemetry: No cached telemetry links for twin '%s' - deferring until link rows arrive."),
            *TwinId);
        return;
    }

    TArray<FString> TelemetryQueries;
    TelemetryQueries.Reserve(RequiredTelemetryTables.Num() * StreamNames.Num());
    for (const FString& TableName : RequiredTelemetryTables)
    {
        for (const FString& StreamName : StreamNames)
        {
            TelemetryQueries.Add(FString::Printf(
                TEXT("SELECT * FROM %s WHERE stream_name = '%s'"), *TableName, *StreamName));
        }
    }

    UE_LOG(LogTemp, Log,
        TEXT("SubscribeToPerTwinTelemetry: Twin '%s' -> %d streams x %d tables = %d queries."),
        *TwinId, StreamNames.Num(), RequiredTelemetryTables.Num(), TelemetryQueries.Num());

    // Use existing telemetry callbacks (handlers are already bound in HandleTelemetrySubscriptionApplied)
    FTTtOnSubscriptionApplied TelemetryAppliedCb;
    TelemetryAppliedCb.BindUFunction(this, FName("HandleTelemetrySubscriptionApplied"));

    FTTtOnSubscriptionError TelemetryErrorCb;
    TelemetryErrorCb.BindUFunction(this, FName("HandleTelemetrySubscriptionError"));

    UTTtSubscriptionHandle* TelemetryHandle = PrimaryTelemetryConnection->SubscriptionBuilder()
        ->OnApplied(TelemetryAppliedCb)
        ->OnError(TelemetryErrorCb)
        ->Subscribe(TelemetryQueries);

    if (TelemetryHandle)
    {
        ActivePerTwinTelemetrySubscriptions.Emplace(TwinId, TelemetryHandle);
        SubscribedStreamsByTwin.Emplace(TwinId, TSet<FString>(StreamNames));
        PendingTelemetryLinkTwinIds.Remove(TwinId);
    }
}

void USTDBSubscriptionManager::ResubscribePerTwinTelemetry(const FString& TwinId)
{
    const TSet<FString>* RequiredTables = RequiredTablesByTwin.Find(TwinId);
    if (!RequiredTables)
    {
        // Never tracked: a link row changed for a twin no listener has asked for.
        return;
    }

    DropPerTwinTelemetrySubscription(TwinId);

    // Copy: SubscribeToPerTwinTelemetry's Emplace into RequiredTablesByTwin may
    // invalidate the ref above.
    const TSet<FString> RequiredCopy = *RequiredTables;
    SubscribeToPerTwinTelemetry(TwinId, RequiredCopy);
}

void USTDBSubscriptionManager::DropPerTwinTelemetrySubscription(const FString& TwinId)
{
    if (TObjectPtr<UTTtSubscriptionHandle>* Handle = ActivePerTwinTelemetrySubscriptions.Find(TwinId))
    {
        // Skip the send when the telemetry socket is already down (e.g. PIE/world
        // teardown) — it would only log "WebSocket is not connected". Always clear
        // the local handle.
        if (*Handle && PrimaryTelemetryConnection && PrimaryTelemetryConnection->IsActive())
        {
            (*Handle)->Unsubscribe();
        }
        ActivePerTwinTelemetrySubscriptions.Remove(TwinId);
        SubscribedStreamsByTwin.Remove(TwinId);
    }
}

void USTDBSubscriptionManager::SubscribeToTelemetryStreamByName(const FString& StreamName)
{
    if (StreamName.IsEmpty() || ActiveStreamSubscriptions.Contains(StreamName))
    {
        return;
    }

    if (!PrimaryTelemetryConnection)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("SubscribeToTelemetryStreamByName: No telemetry connection for stream '%s'."),
            *StreamName);
        return;
    }

    FTTtOnSubscriptionApplied AppliedCb;
    AppliedCb.BindUFunction(this, FName("HandleTelemetrySubscriptionApplied"));
    FTTtOnSubscriptionError ErrorCb;
    ErrorCb.BindUFunction(this, FName("HandleTelemetrySubscriptionError"));

    TArray<FString> Queries = {
        FString::Printf(TEXT("SELECT * FROM primitive_telemetry_double WHERE stream_name = '%s'"), *StreamName)
    };

    UTTtSubscriptionHandle* Handle = PrimaryTelemetryConnection->SubscriptionBuilder()
        ->OnApplied(AppliedCb)
        ->OnError(ErrorCb)
        ->Subscribe(Queries);

    if (Handle)
    {
        ActiveStreamSubscriptions.Emplace(StreamName, Handle);
        UE_LOG(LogTemp, Verbose,
            TEXT("SubscribeToTelemetryStreamByName: Subscribed to stream '%s'."),
            *StreamName);
    }
}

void USTDBSubscriptionManager::UnsubscribeTelemetryStreamByName(const FString& StreamName)
{
    if (TObjectPtr<UTTtSubscriptionHandle>* Handle = ActiveStreamSubscriptions.Find(StreamName))
    {
        if (*Handle)
        {
            (*Handle)->Unsubscribe();
        }
        ActiveStreamSubscriptions.Remove(StreamName);
    }
}

void USTDBSubscriptionManager::UnsubscribeStreamIfOrphaned(const FString& StreamName)
{
    if (!DatabaseCache || !DatabaseCache->TwinTelemetryLink || !DatabaseCache->TwinTelemetryLink->StreamName)
    {
        return;
    }
    if (DatabaseCache->TwinTelemetryLink->StreamName->Filter(StreamName).Num() == 0)
    {
        UnsubscribeTelemetryStreamByName(StreamName);
    }
}

void USTDBSubscriptionManager::SubscribeToTransformStream(const FString& StreamName)
{
    if (StreamName.IsEmpty())
    {
        return;
    }

    if (!PrimaryTelemetryConnection)
    {
        UE_LOG(LogTemp, Warning, TEXT("SubscribeToTransformStream: No telemetry connection available for stream '%s'."), *StreamName);
        return;
    }

    // Check if connection is actually active (WebSocket connected)
    if (!PrimaryTelemetryConnection->IsActive())
    {
        UE_LOG(LogTemp, Warning, TEXT("SubscribeToTransformStream: Telemetry connection not active for stream '%s'. Skipping subscription."), *StreamName);
        return;
    }

    // If already subscribed for this stream, unsubscribe first to ensure fresh subscription
    if (TObjectPtr<UTTtSubscriptionHandle>* ExistingHandle = ActiveTransformStreamSubscriptions.Find(StreamName))
    {
        UE_LOG(LogTemp, Verbose, TEXT("SubscribeToTransformStream: Replacing existing subscription for stream '%s'."), *StreamName);
        if (*ExistingHandle)
        {
            (*ExistingHandle)->Unsubscribe();
        }
        ActiveTransformStreamSubscriptions.Remove(StreamName);
        // Reset telemetry handlers flag so they get re-bound with fresh Context.Db
        bTelemetryHandlersBound = false;
    }

    // Subscribe to twin_transform for this specific stream
    TArray<FString> TransformQueries = {
        FString::Printf(TEXT("SELECT * FROM twin_transform WHERE stream_name = '%s'"), *StreamName)
    };

    UE_LOG(LogTemp, Verbose, TEXT("SubscribeToTransformStream: Creating subscription for stream '%s'. bTelemetryHandlersBound=%d, BoundTwinTransformTable=%p"),
        *StreamName, bTelemetryHandlersBound ? 1 : 0, BoundTwinTransformTable.Get());

    FTTtOnSubscriptionApplied TransformAppliedCb;
    TransformAppliedCb.BindUFunction(this, FName("HandleTelemetrySubscriptionApplied"));

    FTTtOnSubscriptionError TransformErrorCb;
    TransformErrorCb.BindUFunction(this, FName("HandleTelemetrySubscriptionError"));

    UTTtSubscriptionHandle* TransformHandle = PrimaryTelemetryConnection->SubscriptionBuilder()
        ->OnApplied(TransformAppliedCb)
        ->OnError(TransformErrorCb)
        ->Subscribe(TransformQueries);

    if (TransformHandle)
    {
        ActiveTransformStreamSubscriptions.Emplace(StreamName, TransformHandle);
        UE_LOG(LogTemp, Verbose, TEXT("SubscribeToTransformStream: Subscription created for stream '%s'. ActiveTransformStreamSubscriptions now has %d entries"),
            *StreamName, ActiveTransformStreamSubscriptions.Num());
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("SubscribeToTransformStream: Failed to create subscription for stream '%s'"), *StreamName);
    }
}

void USTDBSubscriptionManager::SubscribeToTelemetryLinksForTwin(const FString& TwinId)
{
    // This method is kept for future use when per-twin subscription is needed
    // Currently SubscribeToTelemetryLinksForCachedTwins uses a batch approach
    UE_LOG(LogTemp, Verbose, TEXT("SubscribeToTelemetryLinksForTwin: Called for twin '%s' (batch subscription used instead)."), *TwinId);
}

void USTDBSubscriptionManager::SubscribeToTelemetryLinksForCachedTwins()
{
    if (!PrimarySTDBConnection)
    {
        UE_LOG(LogTemp, Warning, TEXT("SubscribeToTelemetryLinksForCachedTwins: No primary connection."));
        return;
    }

    // Skip if already subscribed to telemetry links
    if (ActiveTelemetryLinkSubscriptions.Contains(TEXT("_global_links_")))
    {
        UE_LOG(LogTemp, Verbose, TEXT("SubscribeToTelemetryLinksForCachedTwins: Already subscribed to telemetry links."));
        return;
    }

    UE_LOG(LogTemp, Log, TEXT("SubscribeToTelemetryLinksForCachedTwins: Subscribing to ALL telemetry links."));

    // Subscribe to ALL telemetry links at once (batch approach).
    // twin_dof_link rides along: same small-config-table shape, consumed by
    // UTwinDofDriver to map streams onto DoF
    // clips. Sharing the batch is safe: twin_dof_link shipped
    // before every core module this client targets.
    TArray<FString> LinkQueries = {
        TEXT("SELECT * FROM twin_telemetry_link"),
        TEXT("SELECT * FROM twin_dof_link")
    };

    FTTcOnSubscriptionApplied LinkAppliedCb;
    LinkAppliedCb.BindUFunction(this, FName("HandleTelemetryLinkSubscriptionApplied"));

    FTTcOnSubscriptionError LinkErrorCb;
    LinkErrorCb.BindUFunction(this, FName("HandleSubscriptionError"));

    UTTcSubscriptionHandle* LinkHandle = PrimarySTDBConnection->SubscriptionBuilder()
        ->OnApplied(LinkAppliedCb)
        ->OnError(LinkErrorCb)
        ->Subscribe(LinkQueries);

    if (LinkHandle)
    {
        ActiveTelemetryLinkSubscriptions.Emplace(TEXT("_global_links_"), LinkHandle);
    }

    // model_dof_link (a newer table) gets its OWN
    // subscription, NOT the batch above: a failed batch fails WHOLE, and core
    // modules deployed before the table exists would otherwise blind the
    // client to twin_telemetry_link/twin_dof_link too. Isolated, a lagging
    // module just logs a subscription error and per-model defaults are absent.
    TArray<FString> ModelLinkQueries = { TEXT("SELECT * FROM model_dof_link") };
    UTTcSubscriptionHandle* ModelLinkHandle = PrimarySTDBConnection->SubscriptionBuilder()
        ->OnError(LinkErrorCb)
        ->Subscribe(ModelLinkQueries);
    if (ModelLinkHandle)
    {
        ActiveTelemetryLinkSubscriptions.Emplace(TEXT("_global_model_dof_links_"), ModelLinkHandle);
    }

    // twin_dof_binding shipped one module version AFTER model_dof_link, so it
    // cannot ride that subscription either (a core with only the older table
    // would fail both). Same isolation rationale as above.
    TArray<FString> TwinBindingQueries = { TEXT("SELECT * FROM twin_dof_binding") };
    UTTcSubscriptionHandle* TwinBindingHandle = PrimarySTDBConnection->SubscriptionBuilder()
        ->OnError(LinkErrorCb)
        ->Subscribe(TwinBindingQueries);
    if (TwinBindingHandle)
    {
        ActiveTelemetryLinkSubscriptions.Emplace(TEXT("_global_twin_dof_bindings_"), TwinBindingHandle);
    }
}

void USTDBSubscriptionManager::HandleTelemetryLinkSubscriptionApplied(const FTTcSubscriptionEventContext& Context)
{
    DatabaseCache = Context.Db;

    // Guard: Only process telemetry links once per connection
    // The callback is shared and may be called multiple times
    if (bTelemetryLinksProcessed)
    {
        UE_LOG(LogTemp, Verbose, TEXT("HandleTelemetryLinkSubscriptionApplied: Already processed, skipping."));
        return;
    }

    UE_LOG(LogTemp, Log, TEXT("HandleTelemetryLinkSubscriptionApplied: Processing telemetry links..."));

    // Check if TwinTelemetryLink table is available
    if (!DatabaseCache || !DatabaseCache->TwinTelemetryLink)
    {
        UE_LOG(LogTemp, Warning, TEXT("HandleTelemetryLinkSubscriptionApplied: TwinTelemetryLink table not available."));
        return;
    }

    // Get ALL telemetry links from the cache
    TArray<FTTcTwinTelemetryLinkType> AllLinks = DatabaseCache->TwinTelemetryLink->Iter();

    if (AllLinks.Num() == 0)
    {
        UE_LOG(LogTemp, Log, TEXT("HandleTelemetryLinkSubscriptionApplied: No telemetry links in cache yet, waiting..."));
        return;
    }

    // Mark as processed to prevent duplicate global processing.
    bTelemetryLinksProcessed = true;

    UE_LOG(LogTemp, Log, TEXT("HandleTelemetryLinkSubscriptionApplied: Found %d telemetry links in database."), AllLinks.Num());

    // Retry deferred per-twin subscriptions (twins whose first SubscribeToPerTwin
    // Telemetry call ran before the link table arrived). This is the only thing
    // the plugin does on bulk link sync; it does NOT auto-subscribe streams by
    // name. Callers that need a stream covered when its owning twin lacks DTDL
    // telemetry must call SubscribeToTelemetryStreamByName explicitly.
    TArray<FString> PendingSnapshot = PendingTelemetryLinkTwinIds.Array();
    for (const FString& PendingTwinId : PendingSnapshot)
    {
        ResubscribePerTwinTelemetry(PendingTwinId);
    }

    UE_LOG(LogTemp, Log, TEXT("HandleTelemetryLinkSubscriptionApplied: Initial link sync complete."));
}

void USTDBSubscriptionManager::HandleTwinTelemetryLinkInserted(
    const FTTcEventContext& Context,
    const FTTcTwinTelemetryLinkType& NewRow)
{
    const bool bActive = ActivePerTwinTelemetrySubscriptions.Contains(NewRow.TwinId);
    const bool bPending = PendingTelemetryLinkTwinIds.Contains(NewRow.TwinId);
    if (!bActive && !bPending)
    {
        // No listener has expressed interest in this twin yet.
        return;
    }

    // A reconnect's core re-sync re-delivers EVERY link row as an insert. For a twin whose
    // live subscription already covers this stream, that is not news — rebuilding would
    // fire one unsubscribe+resubscribe cycle per re-delivered row (754 in ~300ms observed),
    // hammering the healthy telemetry socket. Rebuild only for genuinely new streams.
    if (bActive)
    {
        if (const TSet<FString>* Covered = SubscribedStreamsByTwin.Find(NewRow.TwinId))
        {
            if (Covered->Contains(NewRow.StreamName))
            {
                return;
            }
        }
    }

    UE_LOG(LogTemp, Log,
        TEXT("HandleTwinTelemetryLinkInserted: Link '%s' for %s twin '%s' - rebuilding subscription."),
        *NewRow.StreamName, bActive ? TEXT("active") : TEXT("deferred"), *NewRow.TwinId);
    ResubscribePerTwinTelemetry(NewRow.TwinId);
}

void USTDBSubscriptionManager::HandleTwinTelemetryLinkUpdated(
    const FTTcEventContext& Context,
    const FTTcTwinTelemetryLinkType& OldRow,
    const FTTcTwinTelemetryLinkType& NewRow)
{
    if (OldRow.TwinId != NewRow.TwinId)
    {
        // Stream moved between twins: rebuild both sides.
        UE_LOG(LogTemp, Log,
            TEXT("HandleTwinTelemetryLinkUpdated: Stream '%s' moved twin '%s' -> '%s' - rebuilding both."),
            *NewRow.StreamName, *OldRow.TwinId, *NewRow.TwinId);
        ResubscribePerTwinTelemetry(OldRow.TwinId);
        ResubscribePerTwinTelemetry(NewRow.TwinId);
        return;
    }

    if (OldRow.StreamName != NewRow.StreamName)
    {
        UE_LOG(LogTemp, Log,
            TEXT("HandleTwinTelemetryLinkUpdated: Stream rename '%s' -> '%s' for twin '%s' - rebuilding."),
            *OldRow.StreamName, *NewRow.StreamName, *NewRow.TwinId);
        ResubscribePerTwinTelemetry(NewRow.TwinId);
        return;
    }
    // Only TelemetryName (or other secondary fields) changed; dispatch keys off
    // stream_name and the active query already covers it. Nothing to do.
}

void USTDBSubscriptionManager::HandleTwinTelemetryLinkDeleted(
    const FTTcEventContext& Context,
    const FTTcTwinTelemetryLinkType& DeletedRow)
{
    // Rebuild reads the link table excluding the deleted row, so the new
    // subscription drops the stream. If it was the last stream for the twin,
    // the rebuild defers harmlessly until the next link arrives.
    UE_LOG(LogTemp, Log,
        TEXT("HandleTwinTelemetryLinkDeleted: Stream '%s' removed from twin '%s' - rebuilding."),
        *DeletedRow.StreamName, *DeletedRow.TwinId);
    ResubscribePerTwinTelemetry(DeletedRow.TwinId);
}

void USTDBSubscriptionManager::HandleFullDataSubscriptionApplied(const FTTcSubscriptionEventContext& Context)
{
    DatabaseCache = Context.Db;

    // Broadcast OnTableSubscriptionApplied for any pending table subscriptions
    if (PendingTableSubscriptionTwinIds.Num() > 0)
    {
        for (const FString& TwinId : PendingTableSubscriptionTwinIds)
        {
            UE_LOG(LogTemp, Log, TEXT("HandleFullDataSubscriptionApplied: Broadcasting OnTableSubscriptionApplied for twin '%s'"), *TwinId);
            OnTableSubscriptionApplied.Broadcast(TwinId);
        }
        PendingTableSubscriptionTwinIds.Empty();
    }
}

void USTDBSubscriptionManager::UnsubscribeFromTwinData(const FString& TwinId, AActor* TwinActor)
{
    UnregisterTwinActor(TwinActor); // Use global registry

    // Only forward Unsubscribe to the SDK while the core socket is live. During
    // PIE/world teardown the connection is already gone, so the server has already
    // dropped these subscriptions and Unsubscribe() would just spam
    // "WebSocket is not connected" once per twin. Drop the local handles either way.
    const bool bCoreLive = PrimarySTDBConnection && PrimarySTDBConnection->IsActive();

    if (TObjectPtr<UTTcSubscriptionHandle>* MinimalHandle = PendingMinimalSubscriptions.Find(TwinId)) {
        if (*MinimalHandle && bCoreLive) (*MinimalHandle)->Unsubscribe();
        PendingMinimalSubscriptions.Remove(TwinId);
    }
    if (TObjectPtr<UTTcSubscriptionHandle>* DataHandle = ActiveFullDataSubscriptions.Find(TwinId)) {
        if (*DataHandle && bCoreLive) (*DataHandle)->Unsubscribe();
        ActiveFullDataSubscriptions.Remove(TwinId);
        UE_LOG(LogTemp, Log, TEXT("Unsubscribed from twin '%s'"), *TwinId);
    }
    // Unsubscribe from per-twin telemetry
    if (ActivePerTwinTelemetrySubscriptions.Contains(TwinId))
    {
        DropPerTwinTelemetrySubscription(TwinId);
        UE_LOG(LogTemp, Log, TEXT("Unsubscribed from telemetry for twin '%s'"), *TwinId);
    }
    // Drop tracking state so a respawn of this twin starts clean.
    RequiredTablesByTwin.Remove(TwinId);
    PendingTelemetryLinkTwinIds.Remove(TwinId);
}

// --- Generic Table Subscription ---
void USTDBSubscriptionManager::SubscribeToTableForTwin(const FString& TableName, const FString& TwinId)
{
    TArray<FString> TableNames;
    TableNames.Add(TableName);
    SubscribeToTablesForTwin(TableNames, TwinId);
}

void USTDBSubscriptionManager::SubscribeToTablesForTwin(const TArray<FString>& TableNames, const FString& TwinId)
{
    if (!PrimarySTDBConnection)
    {
        UE_LOG(LogTemp, Warning, TEXT("SubscribeToTablesForTwin: No primary connection available"));
        return;
    }

    if (TableNames.Num() == 0 || TwinId.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("SubscribeToTablesForTwin: Invalid parameters (TableNames=%d, TwinId='%s')"), TableNames.Num(), *TwinId);
        return;
    }

    // Build subscription queries
    TArray<FString> Queries;
    for (const FString& TableName : TableNames)
    {
        Queries.Add(FString::Printf(TEXT("SELECT * FROM %s WHERE twin_id = '%s'"), *TableName, *TwinId));
    }

    UE_LOG(LogTemp, Log, TEXT("SubscribeToTablesForTwin: Subscribing to %d table(s) for twin '%s'"), TableNames.Num(), *TwinId);
    for (const FString& Query : Queries)
    {
        UE_LOG(LogTemp, Verbose, TEXT("  Query: %s"), *Query);
    }

    // Remember the requested table set so ResubscribeAllExtraTables can replay it
    // after a reconnect. We record the intent regardless of whether the subscribe
    // message actually reaches the server: the SDK does not surface SendMessage
    // failure from inside StartSubscription, so a click during a 1006 disconnect
    // would otherwise leave a dead handle in ActiveFullDataSubscriptions with no
    // way to recover.
    TSet<FString>& Tracked = ExtraTablesByTwin.FindOrAdd(TwinId);
    for (const FString& TableName : TableNames)
    {
        Tracked.Add(TableName);
    }

    // Track this TwinId as pending - will broadcast OnTableSubscriptionApplied when complete
    PendingTableSubscriptionTwinIds.Add(TwinId);

    // Reuse existing delegates - they already update DatabaseCache
    UTTcSubscriptionHandle* Handle = PrimarySTDBConnection->SubscriptionBuilder()
        ->OnApplied(FullDataSubscriptionAppliedDelegate)
        ->OnError(SubscriptionErrorDelegate)
        ->Subscribe(Queries);

    if (Handle)
    {
        // Store handle with a unique key combining twin ID and table names
        FString HandleKey = FString::Printf(TEXT("%s_extra_%d"), *TwinId, FMath::Rand());
        ActiveFullDataSubscriptions.Add(HandleKey, Handle);
        UE_LOG(LogTemp, Log, TEXT("SubscribeToTablesForTwin: Subscription created with key '%s'"), *HandleKey);
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("SubscribeToTablesForTwin: Failed to create subscription handle"));
        PendingTableSubscriptionTwinIds.Remove(TwinId); // Remove from pending on failure
    }
}

void USTDBSubscriptionManager::ResubscribeAllExtraTables()
{
    if (ExtraTablesByTwin.Num() == 0)
    {
        return;
    }

    if (!PrimarySTDBConnection)
    {
        UE_LOG(LogTemp, Warning, TEXT("ResubscribeAllExtraTables: No primary connection, deferring %d twin(s)"), ExtraTablesByTwin.Num());
        return;
    }

    // The handles in ActiveFullDataSubscriptions keyed `<TwinId>_extra_<N>` point at
    // the old (now-dead) connection. Drop them before issuing fresh subscriptions so
    // we don't accumulate dead entries on every reconnect.
    TArray<FString> StaleKeys;
    for (const auto& Pair : ActiveFullDataSubscriptions)
    {
        if (Pair.Key.Contains(TEXT("_extra_")))
        {
            StaleKeys.Add(Pair.Key);
        }
    }
    for (const FString& Key : StaleKeys)
    {
        ActiveFullDataSubscriptions.Remove(Key);
    }

    int32 ReplayedTwins = 0;
    for (const auto& Pair : ExtraTablesByTwin)
    {
        const FString& TwinId = Pair.Key;
        const TSet<FString>& TableSet = Pair.Value;
        if (TableSet.Num() == 0)
        {
            continue;
        }

        TArray<FString> TableNames = TableSet.Array();
        UE_LOG(LogTemp, Log, TEXT("ResubscribeAllExtraTables: Replaying %d table(s) for twin '%s'"), TableNames.Num(), *TwinId);
        SubscribeToTablesForTwin(TableNames, TwinId);
        ++ReplayedTwins;
    }

    UE_LOG(LogTemp, Log, TEXT("ResubscribeAllExtraTables: Replayed extra-tables subscriptions for %d twin(s) (dropped %d stale handle(s))"),
        ReplayedTwins, StaleKeys.Num());
}

void USTDBSubscriptionManager::ResubscribeAllTelemetry()
{
    if (!PrimaryTelemetryConnection)
    {
        UE_LOG(LogTemp, Warning, TEXT("ResubscribeAllTelemetry: No telemetry connection, skipping replay of %d twin(s)"), RequiredTablesByTwin.Num());
        return;
    }

    // A core-only drop reaches here via RecoverCoreSubscriptionsAfterReconnect, but the
    // telemetry SOCKET survived — its server-side subscriptions are all still live (proven:
    // transform events keep flowing while core is down). Replaying onto the live socket
    // only duplicates every query set and orphans the old handles; combined with the
    // link-row churn it flooded the connection with hundreds of subscribe/unsubscribe ops
    // in ~300ms, after which the server went permanently silent on this socket (trucks
    // freeze). Nothing needs replaying unless the telemetry socket itself was replaced.
    if (!bTelemetryConnectionReplaced && PrimaryTelemetryConnection->IsActive())
    {
        UE_LOG(LogTemp, Log, TEXT("ResubscribeAllTelemetry: telemetry socket survived the reconnect — its %d twin / %d transform-stream subscriptions are still live; skipping replay."),
            RequiredTablesByTwin.Num(), ActiveTransformStreamSubscriptions.Num());
        return;
    }
    bTelemetryConnectionReplaced = false;

    // Snapshot the authoritative subscription state before mutating any maps.
    // SubscribeToPerTwinTelemetry repopulates RequiredTablesByTwin and the subscribe
    // helpers repopulate the per-stream maps, so iterating those containers directly
    // while re-subscribing would mutate them mid-iteration.
    TArray<TPair<FString, TSet<FString>>> TwinSnapshot;
    TwinSnapshot.Reserve(RequiredTablesByTwin.Num());
    for (const TPair<FString, TSet<FString>>& Pair : RequiredTablesByTwin)
    {
        if (Pair.Value.Num() > 0)
        {
            TwinSnapshot.Emplace(Pair.Key, Pair.Value);
        }
    }

    TArray<FString> StreamNames;
    ActiveStreamSubscriptions.GetKeys(StreamNames);

    TArray<FString> TransformStreamNames;
    ActiveTransformStreamSubscriptions.GetKeys(TransformStreamNames);

    // The existing handles point at the dead telemetry socket. Drop them locally without
    // sending an unsubscribe (the old socket is gone) so the idempotent subscribe helpers
    // below issue fresh handles instead of short-circuiting on a stale map entry.
    ActivePerTwinTelemetrySubscriptions.Empty();
    SubscribedStreamsByTwin.Empty(); // mirror of the per-twin map; re-populated by the re-subscribes below
    ActiveStreamSubscriptions.Empty();
    ActiveTransformStreamSubscriptions.Empty();

    for (const TPair<FString, TSet<FString>>& Twin : TwinSnapshot)
    {
        SubscribeToPerTwinTelemetry(Twin.Key, Twin.Value);
    }
    for (const FString& StreamName : StreamNames)
    {
        SubscribeToTelemetryStreamByName(StreamName);
    }
    for (const FString& StreamName : TransformStreamNames)
    {
        SubscribeToTransformStream(StreamName);
    }

    UE_LOG(LogTemp, Log, TEXT("ResubscribeAllTelemetry: Replayed %d twin(s), %d stream(s), %d transform stream(s)"),
        TwinSnapshot.Num(), StreamNames.Num(), TransformStreamNames.Num());
}

// --- Test Subscription ---
void USTDBSubscriptionManager::SubscribeToAllTablesForTesting()
{
    if (!PrimarySTDBConnection) { /* Error */ return; }
    if (TestSubscriptionHandle) { UnsubscribeForTesting(); }
    UE_LOG(LogTemp, Log, TEXT("SubscriptionManager: Test requesting full subscription on primary connection..."));
    const TArray<FString> TestTableNames = {
        TEXT("dtdl_interface"), TEXT("dtdl_property"), TEXT("dtdl_relationship"),
        TEXT("dtdl_telemetry"), TEXT("dtdl_component"), TEXT("digital_twin"),
        TEXT("twin_relationship_instance"), TEXT("twin_component")
    };
    TArray<FString> SubscriptionQueries;
    for (const FString& TableName : TestTableNames) { SubscriptionQueries.Add(FString::Printf(TEXT("SELECT * FROM %s"), *TableName)); }

    if (!TestSubscriptionAppliedDelegate.IsBound() || !SubscriptionErrorDelegate.IsBound()) { /* Error */ return; }

    TestSubscriptionHandle = PrimarySTDBConnection->SubscriptionBuilder()
        ->OnApplied(TestSubscriptionAppliedDelegate) // Use Test delegate
        ->OnError(SubscriptionErrorDelegate)   // Use General error delegate
        ->Subscribe(SubscriptionQueries);

    if (!TestSubscriptionHandle) { /* Error */ }
}

void USTDBSubscriptionManager::UnsubscribeForTesting()
{
    if (TestSubscriptionHandle) { TestSubscriptionHandle->Unsubscribe(); }
    TestSubscriptionHandle = nullptr;
}

void USTDBSubscriptionManager::SubscribeToUser()
{
    if (!PrimarySTDBConnection)
    {
        UE_LOG(LogTemp, Error, TEXT("SubscribeToUser (Stage 1) failed: No primary connection."));
        return;
    }

    UE_LOG(LogTemp, Log, TEXT("Stage 1: Subscribing to module_user to get user permissions."));
    const TArray<FString> TestTableNames = {
        TEXT("module_user")
    };
    TArray<FString> SubscriptionQueries;
    for (const FString& TableName : TestTableNames) 
    { 
        SubscriptionQueries.Add(FString::Printf(TEXT("SELECT * FROM %s"), *TableName)); 
    }

    // Use the persistent, pre-bound member delegates
    if (!UserSubscriptionAppliedDelegate.IsBound() || !SubscriptionErrorDelegate.IsBound())
    {
        UE_LOG(LogTemp, Error, TEXT("User delegates not bound"));
        return;
    }

    UTTcSubscriptionHandle* UserHandle = PrimarySTDBConnection->SubscriptionBuilder()
        ->OnApplied(UserSubscriptionAppliedDelegate) // Use User delegate
        ->OnError(SubscriptionErrorDelegate)       // Use General error delegate
        ->Subscribe({ SubscriptionQueries });

    if (UserHandle)
    {
        PendingUserSubscription = UserHandle;
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("Failed to create user subscription handle"));
    }
}

void USTDBSubscriptionManager::UnsubscribeForUser()
{
    if (ActiveUserSubscription) { ActiveUserSubscription->Unsubscribe(); }
    ActiveUserSubscription = nullptr;
    PendingUserSubscription = nullptr;
}

void USTDBSubscriptionManager::UnsubscribeGlobals()
{
    for (auto const& [SubscriptionName, Handle] : ActiveFullDataSubscriptions)
    {
        Handle->Unsubscribe();
    }

    for (auto const& [SubscriptionName, Handle] : PendingMinimalSubscriptions)
    {
        Handle->Unsubscribe();
    }

    // Unsubscribe from telemetry module subscription
    if (ActiveTelemetrySubscription)
    {
        ActiveTelemetrySubscription->Unsubscribe();
        ActiveTelemetrySubscription = nullptr;
    }

    ActiveFullDataSubscriptions.Empty();
    PendingMinimalSubscriptions.Empty();
}

void USTDBSubscriptionManager::BindDelegates(FString CoreConnectionName, FString TelemetryConnectionName)
{
    // Check if we're switching to a different database - if so, recreate all helpers
    // This ensures we get fresh delegate bindings to the new connection's tables
    bool bConnectionChanged = !BoundConnectionName.IsEmpty() && BoundConnectionName != CoreConnectionName;
    if (bConnectionChanged)
    {
        UE_LOG(LogTemp, Log, TEXT("BindDelegates: Database changed from '%s' to '%s' - recreating helpers"),
            *BoundConnectionName, *CoreConnectionName);
        // Nullify helpers to force recreation with fresh bindings
        PropertyEventHandler = nullptr;
        TelemetryEventHandler = nullptr;
        CoreTwinEventHandler = nullptr;
        ModelEventHandler = nullptr;
        bHelperDelegatesBound = false;
        bTelemetryHandlersBound = false;
        BoundTelemetryRemoteTables = nullptr;
        BoundTwinTransformTable = nullptr;
        bTelemetryLinksProcessed = false;
    }
    BoundConnectionName = CoreConnectionName;

    // --- Create and Initialize Helper Handlers ---
    if (!PropertyEventHandler) {
        PropertyEventHandler = NewObject<USTDBPropertyEventHandler>(this);
        PropertyEventHandler->Initialize(this);
    }
    // PropertyEventHandler->AddToRoot(); // AddToRoot is not needed, UPROPERTY() in this class keeps it alive

    if (!TelemetryEventHandler) {
        TelemetryEventHandler = NewObject<USTDBTelemetryEventHandler>(this);
        TelemetryEventHandler->Initialize(this);
    }
    // TelemetryEventHandler->AddToRoot();

    if (!CoreTwinEventHandler) {
        CoreTwinEventHandler = NewObject<USTDBCoreTwinEventHandler>(this);
        CoreTwinEventHandler->Initialize(this);
    }

    if (!ModelEventHandler) {
        ModelEventHandler = NewObject<USTDBModelEventHandler>(this);
        ModelEventHandler->Initialize(this);
    }

    UTTcDbConnection* CoreConnection = ConnectionManager->GetCoreConnection(CoreConnectionName);
    UTTtDbConnection* TelemetryConnection = ConnectionManager->GetTelemetryConnection(TelemetryConnectionName);

    // Always reset and rebind when BindDelegates is called - handles database switching correctly
    // The connection object changes when switching databases, so we must rebind to the new tables
    bHelperDelegatesBound = false;

    if (!bHelperDelegatesBound && CoreConnection && CoreConnection->Db)
    {
        UE_LOG(LogTemp, Log, TEXT("Binding helper class delegates for the first time..."));
        bHelperDelegatesBound = true; // Set the flag

        // --- Bind Reducer Result Handlers (for debugging) ---
        if (PropertyEventHandler && CoreConnection->Reducers) {
            CoreConnection->Reducers->OnUpdatePropertyDouble.AddDynamic(PropertyEventHandler, &USTDBPropertyEventHandler::HandleUpdatePropertyDoubleReducerResult);
            UE_LOG(LogTemp, Log, TEXT("✓ UpdatePropertyDouble reducer result handler bound"));
        }

        // --- Bind Property Tables ---
        if (PropertyEventHandler) {
            BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyBool, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyBool)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyByte, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyByte)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyBytes, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyBytes)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyDate, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyDate)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyDateTime, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyDateTime)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyDecimal, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyDecimal)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyDouble, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyDouble)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyDuration, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyDuration)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyFloat, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyFloat)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyInteger, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyInteger)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyLong, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyLong)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyShort, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyShort)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyString, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyString)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyTime, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyTime)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyUnsignedByte, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyUnsignedByte)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyUnsignedInteger, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyUnsignedInteger)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyUnsignedLong, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyUnsignedLong)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyUnsignedShort, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyUnsignedShort)
                BIND_HELPER_DELEGATES(CoreConnection, PrimitivePropertyUuid, PropertyEventHandler, USTDBPropertyEventHandler, PrimitivePropertyUuid)

            // --- Bind Complex Property Table ---
            BIND_HELPER_DELEGATES(CoreConnection, ComplexProperty, PropertyEventHandler, USTDBPropertyEventHandler, ComplexProperty)
            UE_LOG(LogTemp, Log, TEXT("✓ Complex Property handlers bound successfully"));
            // Diagnostic: Log pointers for comparison with TwinPropertyListWidget
            if (CoreConnection && CoreConnection->Db && CoreConnection->Db->ComplexProperty)
            {
                UE_LOG(LogTemp, Warning, TEXT("STDBSubscriptionManager: ComplexProperty bound - Conn=%p, Table=%p"),
                    CoreConnection, CoreConnection->Db->ComplexProperty);
            }
        }
        else { UE_LOG(LogTemp, Error, TEXT("PropertyEventHandler is null during binding!")); }

        // NOTE: Telemetry delegate binding is done in HandleTelemetrySubscriptionApplied()
        // after the telemetry subscription is applied. This ensures the connection is ready.

        // --- Bind Core Twin Tables ---
        if (CoreTwinEventHandler) {
            if (CoreConnection->Db->DigitalTwin) {
                CoreConnection->Db->DigitalTwin->OnInsert.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleDigitalTwinInsert);
                CoreConnection->Db->DigitalTwin->OnUpdate.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleDigitalTwinUpdate);
                CoreConnection->Db->DigitalTwin->OnDelete.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleDigitalTwinDelete);
            }
            if (CoreConnection->Db->TwinProperty) {
                CoreConnection->Db->TwinProperty->OnInsert.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleTwinPropertyInsert);
                CoreConnection->Db->TwinProperty->OnUpdate.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleTwinPropertyUpdate);
                CoreConnection->Db->TwinProperty->OnDelete.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleTwinPropertyDelete);
            }
            //if (CoreConnection->Db->TwinTelemetry) {
            //    CoreConnection->Db->TwinTelemetry->OnInsert.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleTwinTelemetryInsert);
            //}
            if (CoreConnection->Db->TwinRelationshipInstance) {
                CoreConnection->Db->TwinRelationshipInstance->OnInsert.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleTwinRelationshipInstanceInsert);
                CoreConnection->Db->TwinRelationshipInstance->OnUpdate.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleTwinRelationshipInstanceUpdate);
                CoreConnection->Db->TwinRelationshipInstance->OnDelete.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleTwinRelationshipInstanceDelete);
            }
            if (CoreConnection->Db->TurbotwinMetadata) {
                CoreConnection->Db->TurbotwinMetadata->OnInsert.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleTurboTwinMetadataInsert);
                CoreConnection->Db->TurbotwinMetadata->OnUpdate.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleTurboTwinMetadataUpdate);
                CoreConnection->Db->TurbotwinMetadata->OnDelete.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleTurboTwinMetadataDelete);
            }
            // Pose lives in twin_position, so a move/re-orient never touches the
            // metadata row — without these two the twin only repositions on app
            // restart.
            if (CoreConnection->Db->TwinPosition) {
                CoreConnection->Db->TwinPosition->OnInsert.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleTwinPositionInsert);
                CoreConnection->Db->TwinPosition->OnUpdate.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleTwinPositionUpdate);
            }
            // Visual-asset bindings: a webclient re-link has to reach spawned twins
            // (UTurboTwinSubsystem re-resolves their visual) instead of waiting for
            // the next app start.
            if (CoreConnection->Db->TwinAssetBinding) {
                CoreConnection->Db->TwinAssetBinding->OnInsert.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleTwinAssetBindingInsert);
                CoreConnection->Db->TwinAssetBinding->OnUpdate.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleTwinAssetBindingUpdate);
                CoreConnection->Db->TwinAssetBinding->OnDelete.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleTwinAssetBindingDelete);
            }
            if (CoreConnection->Db->ModelAssetBinding) {
                CoreConnection->Db->ModelAssetBinding->OnInsert.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleModelAssetBindingInsert);
                CoreConnection->Db->ModelAssetBinding->OnUpdate.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleModelAssetBindingUpdate);
                CoreConnection->Db->ModelAssetBinding->OnDelete.AddDynamic(CoreTwinEventHandler, &USTDBCoreTwinEventHandler::HandleModelAssetBindingDelete);
            }
        }
        else { UE_LOG(LogTemp, Error, TEXT("CoreTwinEventHandler is null during binding!")); }

        // Bind on `this` (not CoreTwinEventHandler) because the handlers need access
        // to RequiredTablesByTwin / PendingTelemetryLinkTwinIds / per-twin telemetry
        // state owned by the subscription manager.
        if (CoreConnection->Db->TwinTelemetryLink) {
            CoreConnection->Db->TwinTelemetryLink->OnInsert.AddDynamic(this, &USTDBSubscriptionManager::HandleTwinTelemetryLinkInserted);
            CoreConnection->Db->TwinTelemetryLink->OnUpdate.AddDynamic(this, &USTDBSubscriptionManager::HandleTwinTelemetryLinkUpdated);
            CoreConnection->Db->TwinTelemetryLink->OnDelete.AddDynamic(this, &USTDBSubscriptionManager::HandleTwinTelemetryLinkDeleted);
        }

        if (ModelEventHandler) {
            if (CoreConnection->Db->DtdlInterface) {
                CoreConnection->Db->DtdlInterface->OnInsert.AddDynamic(ModelEventHandler, &USTDBModelEventHandler::HandleDtdlInterfaceInsert);
                CoreConnection->Db->DtdlInterface->OnUpdate.AddDynamic(ModelEventHandler, &USTDBModelEventHandler::HandleDtdlInterfaceUpdate);
                CoreConnection->Db->DtdlInterface->OnDelete.AddDynamic(ModelEventHandler, &USTDBModelEventHandler::HandleDtdlInterfaceDelete);
                UE_LOG(LogTemp, Log, TEXT("SubscriptionManager: DtdlInterface table delegates bound successfully."));
            }
        }
    }
    else if (bHelperDelegatesBound)
    {
        UE_LOG(LogTemp, Log, TEXT("Helper delegates already bound, skipping."));
    }
    else { UE_LOG(LogTemp, Error, TEXT("CoreConnection->Db is null, cannot bind helper delegates.")); }
}

void USTDBSubscriptionManager::StartSubscriptions(FString CoreConnectionName, FString TelemetryConnectionName)
{
    UTTcDbConnection* CoreConnection = ConnectionManager->GetCoreConnection(CoreConnectionName);
    UTTtDbConnection* TelemetryConnection = ConnectionManager->GetTelemetryConnection(TelemetryConnectionName);

    // Start global model subscription (only on primary connection)
    if (CoreConnection == PrimarySTDBConnection)
    {
        UE_LOG(LogTemp, Log, TEXT("SubscriptionManager: Creating global subscription on primary connection..."));

        // Pre-batch join: ue_project_config and the asset-binding tables each ride
        // their own tiny subscription, issued CONCURRENTLY here, and the model batch
        // (which drives session-ready) starts only once BOTH have applied or errored.
        // Twins spawn at session-ready and resolve visuals ONCE, reading the
        // Effective* settings and the binding rows — un-joined, either sub could
        // apply ~50 ms after session-ready and lock every twin into local ini values
        // (terrain offset) or missing visuals for the whole session. Separate
        // builders keep the deploy-skew failure modes isolated: on a core module
        // that predates either table, that sub errors alone and the batch proceeds
        // without its rows. Fold both into ModelTableNames (dropping this join) once
        // every org's core module has both tables.
        // saved_view is the third, for the same two reasons: the project start view
        // is applied at session-ready, and a core without the table must not fail the
        // batch. Fold it in once every org core has it.
        bCoreModelTablesRequested = false;
        PendingPreBatchSubscriptions = 3;

        FTTcOnSubscriptionApplied UeCfgAppliedCb;
        UeCfgAppliedCb.BindUFunction(this, FName("HandleUeProjectConfigSubApplied"));
        FTTcOnSubscriptionError UeCfgErrorCb;
        UeCfgErrorCb.BindUFunction(this, FName("HandleUeProjectConfigSubError"));
        CoreConnection->SubscriptionBuilder()
            ->OnApplied(UeCfgAppliedCb)
            ->OnError(UeCfgErrorCb)
            ->Subscribe({ TEXT("SELECT * FROM ue_project_config") });

        FTTcOnSubscriptionApplied BindingAppliedCb;
        BindingAppliedCb.BindUFunction(this, FName("HandleBindingTablesSubApplied"));
        FTTcOnSubscriptionError BindingErrorCb;
        BindingErrorCb.BindUFunction(this, FName("HandleBindingTablesSubError"));
        CoreConnection->SubscriptionBuilder()
            ->OnApplied(BindingAppliedCb)
            ->OnError(BindingErrorCb)
            ->Subscribe({
                TEXT("SELECT * FROM model_asset_binding"),
                TEXT("SELECT * FROM twin_asset_binding"),
            });

        FTTcOnSubscriptionApplied SavedViewAppliedCb;
        SavedViewAppliedCb.BindUFunction(this, FName("HandleSavedViewSubApplied"));
        FTTcOnSubscriptionError SavedViewErrorCb;
        SavedViewErrorCb.BindUFunction(this, FName("HandleSavedViewSubError"));
        CoreConnection->SubscriptionBuilder()
            ->OnApplied(SavedViewAppliedCb)
            ->OnError(SavedViewErrorCb)
            ->Subscribe({ TEXT("SELECT * FROM saved_view") });

        // project_background_layer: its own builder too (a core without the table must
        // not fail another batch), but outside the join above: nothing at session-ready
        // reads it. UBackgroundLayerSubsystem follows the table's row events.
        FTTcOnSubscriptionError BackgroundLayerErrorCb;
        BackgroundLayerErrorCb.BindUFunction(this, FName("HandleBackgroundLayerSubError"));
        CoreConnection->SubscriptionBuilder()
            ->OnError(BackgroundLayerErrorCb)
            ->Subscribe({ TEXT("SELECT * FROM project_background_layer") });
        // The provider keys of those layers, a view: apart again, so a refused view
        // costs the keyed layers only.
        CoreConnection->SubscriptionBuilder()
            ->OnError(BackgroundLayerErrorCb)
            ->Subscribe({ TEXT("SELECT * FROM my_project_background_layer_keys") });
    }

    // Note: Telemetry subscriptions are now per-twin/per-stream:
    // - Per-twin telemetry (primitive_telemetry_*) is subscribed in SubscribeToPerTwinTelemetry()
    // - Per-stream transforms (twin_transform) are subscribed in SubscribeToTransformStream()
    // No global telemetry subscription is needed.
    if (!TelemetryConnection)
    {
        UE_LOG(LogTemp, Warning, TEXT("SubscriptionManager: TelemetryConnection is null, per-twin telemetry will not be available."));
    }
}

void USTDBSubscriptionManager::HandleUeProjectConfigSubApplied(const FTTcSubscriptionEventContext& Context)
{
    UE_LOG(LogTemp, Log, TEXT("SubscriptionManager: ue_project_config subscription applied."));
    PreBatchSubscriptionSettled();
}

void USTDBSubscriptionManager::HandleUeProjectConfigSubError(const FTTcErrorContext& Context)
{
    UE_LOG(LogTemp, Warning,
        TEXT("SubscriptionManager: ue_project_config subscription unavailable (core module not republished yet?) — continuing with local ini values: %s"),
        *Context.Error);
    PreBatchSubscriptionSettled();
}

void USTDBSubscriptionManager::HandleBindingTablesSubApplied(const FTTcSubscriptionEventContext& Context)
{
    UE_LOG(LogTemp, Log, TEXT("SubscriptionManager: asset-binding table subscription applied."));
    PreBatchSubscriptionSettled();
}

void USTDBSubscriptionManager::HandleBindingTablesSubError(const FTTcErrorContext& Context)
{
    UE_LOG(LogTemp, Warning,
        TEXT("SubscriptionManager: asset-binding subscription unavailable (core module not republished?) — visuals will not resolve: %s"),
        *Context.Error);
    PreBatchSubscriptionSettled();
}

void USTDBSubscriptionManager::HandleSavedViewSubApplied(const FTTcSubscriptionEventContext& Context)
{
    UE_LOG(LogTemp, Log, TEXT("SubscriptionManager: saved_view subscription applied."));
    PreBatchSubscriptionSettled();
}

void USTDBSubscriptionManager::HandleSavedViewSubError(const FTTcErrorContext& Context)
{
    UE_LOG(LogTemp, Warning,
        TEXT("SubscriptionManager: saved_view subscription unavailable (core module not republished?), no saved views or start view: %s"),
        *Context.Error);
    PreBatchSubscriptionSettled();
}

void USTDBSubscriptionManager::HandleBackgroundLayerSubError(const FTTcErrorContext& Context)
{
    UE_LOG(LogTemp, Warning,
        TEXT("SubscriptionManager: a project background layer subscription is unavailable (core module not republished?), layers or their keys are missing: %s"),
        *Context.Error);
}

void USTDBSubscriptionManager::PreBatchSubscriptionSettled()
{
    if (--PendingPreBatchSubscriptions <= 0)
    {
        SubscribeCoreModelTables();
    }
}

void USTDBSubscriptionManager::SubscribeCoreModelTables()
{
    if (bCoreModelTablesRequested)
    {
        return;
    }
    bCoreModelTablesRequested = true;

    UTTcDbConnection* CoreConnection = PrimarySTDBConnection;
    if (!CoreConnection)
    {
        UE_LOG(LogTemp, Error, TEXT("SubscribeCoreModelTables: Primary connection gone, cannot subscribe."));
        return;
    }

    // Read subscription setting directly from config (avoids circular dependency with TurboTwin module)
    // This reads from the same config section as UTurboTwinSettings
    bool bSubscribeToDigitalTwin = true; // Default to true
    GConfig->GetBool(
        TEXT("/Script/TurboTwin.TurboTwinSettings"),
        TEXT("bEnableGlobalDigitalTwinSubscription"),
        bSubscribeToDigitalTwin,
        GGameIni
    );

    // Subscribe to DTDL model tables globally
    // Twin property data (twin_property, primitive_property_*, etc.)
    // will be subscribed per-twin via SubscribeToTwinData()
    TArray<FString> ModelTableNames = {
        TEXT("dtdl_interface"),
        TEXT("dtdl_property"),
        TEXT("dtdl_telemetry"),
        TEXT("dtdl_relationship"),
        TEXT("dtdl_component"),
        TEXT("system_config"),
        TEXT("project_config"),
        TEXT("turbotwin_metadata"),
        // twin_position is the authoritative pose table; turbotwin_metadata's
        // geo_location_*/orientation_* columns still exist but are UNWRITTEN,
        // so both names must ride the same batch or twins render unplaced.
        TEXT("twin_position"),
        TEXT("dtdl_inheritance_chain"),
        TEXT("model_ue_class"),
        TEXT("twin_ue_class"),
        TEXT("relationship_cascade_rule")
    };

    // Conditionally add digital_twin table based on project settings
    if (bSubscribeToDigitalTwin)
    {
        ModelTableNames.Add(TEXT("digital_twin"));
        UE_LOG(LogTemp, Log, TEXT("SubscriptionManager: Global digital_twin subscription ENABLED (for twin list UI)."));
    }
    else
    {
        UE_LOG(LogTemp, Log, TEXT("SubscriptionManager: Global digital_twin subscription DISABLED. Twins will be loaded per-actor."));
    }

    TArray<FString> ModelQueries;
    for (const FString& TableName : ModelTableNames)
    {
        ModelQueries.Add(FString::Printf(TEXT("SELECT * FROM %s"), *TableName));
    }

    FTTcOnSubscriptionApplied GlobalAppliedCb;
    GlobalAppliedCb.BindUFunction(this, FName("HandleGlobalModelSubscriptionApplied"));

    FTTcOnSubscriptionError GlobalErrorCb;
    GlobalErrorCb.BindUFunction(this, FName("HandleGlobalModelSubscriptionError"));

    UTTcSubscriptionHandle* CoreSubscriptionHandle = CoreConnection->SubscriptionBuilder()
        ->OnApplied(GlobalAppliedCb)
        ->OnError(GlobalErrorCb)
        ->Subscribe(ModelQueries);
    PendingMinimalSubscriptions.Add("CoreSubscription", CoreSubscriptionHandle);
}

// --- Specific Callback for Test Subscription ---
void USTDBSubscriptionManager::HandleTestSubscriptionApplied(const FTTcSubscriptionEventContext& Context)
{
    UE_LOG(LogTemp, Log, TEXT("SubscriptionManager: TEST subscription applied successfully."));
    DatabaseCache = Context.Db; // Update global cache from test sub
    OnInitialStateSynced.Broadcast();
}

// --- General Error Callback ---
bool USTDBSubscriptionManager::FindSubscriptionInfoByHandle(UTTcSubscriptionHandle* HandleToFind, FString& OutInfo)
{
    if (!HandleToFind) { OutInfo = TEXT("Null Handle"); return false; }
    if (TestSubscriptionHandle == HandleToFind) { OutInfo = TEXT("Test Subscription"); return true; }
    for (auto const& [TwinId, Handle] : PendingMinimalSubscriptions) { if (Handle == HandleToFind) { OutInfo = TEXT("Minimal:") + TwinId; return true; } }
    for (auto const& [TwinId, Handle] : ActiveFullDataSubscriptions) { if (Handle == HandleToFind) { OutInfo = TEXT("Full:") + TwinId; return true; } }
    OutInfo = TEXT("Unknown Handle");
    return false;
}

void USTDBSubscriptionManager::HandleSubscriptionError(const FTTcErrorContext& Context)
{
    // NOTE: FTTcErrorContext does not provide SubscriptionHandle, so we cannot identify
    // which specific subscription failed. Just log the error message.
    UE_LOG(LogTemp, Error, TEXT("SUBSCRIPTION FAILED! Reason: %s"), *Context.Error);
}


// --- Private Helper ---
bool USTDBSubscriptionManager::GetModelCapabilities(const FString& Dtmi, FModelCapabilities& OutCapabilities) {
    OutCapabilities = FModelCapabilities();
    TSet<FString> VisitedDtmis;
    return GetModelCapabilitiesRecursive(Dtmi, OutCapabilities, VisitedDtmis);
}

bool USTDBSubscriptionManager::GetModelCapabilitiesRecursive(const FString& Dtmi, FModelCapabilities& OutCapabilities, TSet<FString>& VisitedDtmis) {
    // Prevent infinite recursion from circular component references
    if (VisitedDtmis.Contains(Dtmi))
    {
        UE_LOG(LogTemp, Verbose, TEXT("GetModelCapabilities: Skipping already-visited DTMI '%s' (circular reference prevention)"), *Dtmi);
        return true;
    }
    VisitedDtmis.Add(Dtmi);

    if (!DatabaseCache)
    {
        UE_LOG(LogTemp, Warning, TEXT("GetModelCapabilities: Global DatabaseCache is null."));
        return false;
    }

    // --- 1. Find Properties ---
    if (DatabaseCache->DtdlProperty && DatabaseCache->DtdlProperty->ParentDtmi) 
    {
        // Use the index to efficiently find all properties for this DTMI
        TArray<FTTcDtdlPropertyType> Properties = DatabaseCache->DtdlProperty->ParentDtmi->Filter(Dtmi);
        OutCapabilities.bHasProperties = Properties.Num() > 0;

        for (const FTTcDtdlPropertyType& Prop : Properties)
        {
            if (Prop.Schema.IsPrimitive()) {
                if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Boolean) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_bool"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Byte) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_byte"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Bytes) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_bytes"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Date) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_date"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::DateTime) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_date_time"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Decimal) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_decimal"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Double) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_double"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Duration) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_duration"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Float) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_float"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Long) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_long"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Short) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_short"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Integer) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_integer"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::String) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_string"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Time) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_time"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::UnsignedShort) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_unsigned_short"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::UnsignedInteger) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_unsigned_integer"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::UnsignedLong) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_unsigned_long"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::UnsignedByte) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_unsigned_byte"));
                }
                else if (Prop.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Uuid) {
                    OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_uuid"));
                }
                else {
                    UE_LOG(LogTemp, Warning, TEXT("GetModelCapabilities: Unhandled primitive property schema type for DTMI '%s'"), *Dtmi);
                }
            }
            // --- Handle complex types (all go to complex_property table) ---
            else if (Prop.Schema.IsArray() || Prop.Schema.IsObject() || Prop.Schema.IsMap() ||
                     Prop.Schema.IsEnum() || Prop.Schema.IsGeospatial() || Prop.Schema.IsScaledDecimal())
            {
                OutCapabilities.RequiredPropertyTables.Add(TEXT("complex_property"));
            }
            else {
                UE_LOG(LogTemp, Warning, TEXT("GetModelCapabilities: Unknown schema type for property in DTMI '%s'"), *Dtmi);
            }
        }
    }
    else { UE_LOG(LogTemp, Warning, TEXT("GetModelCapabilities: dtdl_property table or ParentDtmi index not available.")); }

    // --- 2. Find Telemetry ---
    if (DatabaseCache->DtdlTelemetry && DatabaseCache->DtdlTelemetry->ParentDtmi) // Assuming ParentDtmi index
    {
        TArray<FTTcDtdlTelemetryType> Telemetry = DatabaseCache->DtdlTelemetry->ParentDtmi->Filter(Dtmi);
        OutCapabilities.bHasTelemetry = Telemetry.Num() > 0;

        for (const FTTcDtdlTelemetryType& Telem : Telemetry)
        {
            if (Telem.Schema.IsPrimitive()) {
                if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Boolean) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_bool"));
                }
                else if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Byte
                    || Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::UnsignedByte) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_byte"));
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_unsigned_byte"));
                }
                else if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Bytes) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_bytes"));
                }
                else if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Date) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_date"));
                }
                else if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::DateTime) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_date_time"));
                }
                else if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Decimal) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_decimal"));
                }
                else if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Double) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_double"));
                }
                else if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Duration) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_duration"));
                }
                else if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Float) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_float")); // Add both if they are aliases
                }
                else if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Short) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_short")); // Add both if they are aliases
                }
                else if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Integer) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_integer")); // Add both if they are aliases
                }
                else if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Long) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_long")); // Add both if they are aliases
                }
                else if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::String) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_string"));
                }
                else if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Time) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_time"));
                }
                else if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::UnsignedShort) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_unsigned_short")); // Add both if they are aliases
                }
                else if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::UnsignedInteger) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_unsigned_integer")); // Add both if they are aliases
                }
                else if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::UnsignedLong) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_unsigned_long")); // Add both if they are aliases
                }
                else if (Telem.Schema.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Uuid) {
                    OutCapabilities.RequiredTelemetryTables.Add(TEXT("primitive_telemetry_uuid"));
                }
                // --- TODO: Add logic for complex types (Object, Map, Enum) ---
                // else if (Telem.Schema.IsObject()) { ... }
                else {
                    // Log the unhandled type
                    // UE_LOG(LogTemp, Warning, TEXT("GetModelCapabilities: Unhandled telemetry schema type for DTMI '%s'"), *Dtmi);
                }
            }
        }
    }
    else { UE_LOG(LogTemp, Warning, TEXT("GetModelCapabilities: dtdl_telemetry table or ParentDtmi index not available.")); }

    // --- 3. Find Relationships (we just need to know if any exist) ---
    if (DatabaseCache->DtdlRelationship && DatabaseCache->DtdlRelationship->ParentDtmi)
    {
        OutCapabilities.bHasRelationships = DatabaseCache->DtdlRelationship->ParentDtmi->Filter(Dtmi).Num() > 0;
    }
    else { UE_LOG(LogTemp, Warning, TEXT("GetModelCapabilities: dtdl_relationship table or ParentDtmi index not available.")); }

    // --- 4. Find Components and recursively get their capabilities ---
    if (DatabaseCache->DtdlComponent && DatabaseCache->DtdlComponent->ParentDtmi)
    {
        TArray<FTTcDtdlComponentType> Components = DatabaseCache->DtdlComponent->ParentDtmi->Filter(Dtmi);
        OutCapabilities.bHasComponents = Components.Num() > 0;

        // Recursively get capabilities for each component's schema
        for (const FTTcDtdlComponentType& Component : Components)
        {
            if (!Component.SchemaDtmi.IsEmpty())
            {
                UE_LOG(LogTemp, Verbose, TEXT("GetModelCapabilities: Processing component '%s' with schema '%s' for DTMI '%s'"),
                    *Component.Name, *Component.SchemaDtmi, *Dtmi);

                FModelCapabilities ComponentCapabilities;
                if (GetModelCapabilitiesRecursive(Component.SchemaDtmi, ComponentCapabilities, VisitedDtmis))
                {
                    // Merge component capabilities into the output
                    OutCapabilities.bHasProperties |= ComponentCapabilities.bHasProperties;
                    OutCapabilities.bHasTelemetry |= ComponentCapabilities.bHasTelemetry;
                    OutCapabilities.bHasRelationships |= ComponentCapabilities.bHasRelationships;
                    OutCapabilities.bHasComponents |= ComponentCapabilities.bHasComponents;

                    // Merge required tables
                    OutCapabilities.RequiredPropertyTables.Append(ComponentCapabilities.RequiredPropertyTables);
                    OutCapabilities.RequiredTelemetryTables.Append(ComponentCapabilities.RequiredTelemetryTables);
                }
                else
                {
                    UE_LOG(LogTemp, Warning, TEXT("GetModelCapabilities: Failed to get capabilities for component schema '%s'"), *Component.SchemaDtmi);
                }
            }
        }
    }
    else { UE_LOG(LogTemp, Warning, TEXT("GetModelCapabilities: dtdl_component table or ParentDtmi index not available.")); }

    // --- 5. Include inherited capabilities via flattened inheritance chain ---
    if (DatabaseCache->DtdlInheritanceChain && DatabaseCache->DtdlInheritanceChain->ChildDtmi)
    {
        TArray<FTTcDtdlInheritanceChainType> ChainEntries = DatabaseCache->DtdlInheritanceChain->ChildDtmi->Filter(Dtmi);
        for (const FTTcDtdlInheritanceChainType& Entry : ChainEntries)
        {
            if (!Entry.AncestorDtmi.IsEmpty() && !VisitedDtmis.Contains(Entry.AncestorDtmi))
            {
                UE_LOG(LogTemp, Verbose, TEXT("GetModelCapabilities: Including ancestor '%s' for '%s' (depth %d)"),
                    *Entry.AncestorDtmi, *Dtmi, Entry.Depth);

                FModelCapabilities AncestorCapabilities;
                if (GetModelCapabilitiesRecursive(Entry.AncestorDtmi, AncestorCapabilities, VisitedDtmis))
                {
                    OutCapabilities.bHasProperties |= AncestorCapabilities.bHasProperties;
                    OutCapabilities.bHasTelemetry |= AncestorCapabilities.bHasTelemetry;
                    OutCapabilities.bHasRelationships |= AncestorCapabilities.bHasRelationships;
                    OutCapabilities.bHasComponents |= AncestorCapabilities.bHasComponents;
                    OutCapabilities.RequiredPropertyTables.Append(AncestorCapabilities.RequiredPropertyTables);
                    OutCapabilities.RequiredTelemetryTables.Append(AncestorCapabilities.RequiredTelemetryTables);
                }
            }
        }
    }

    return true;
}
void USTDBSubscriptionManager::LogConnectionScopedState(const TCHAR* Context) const
{
    const bool bLinksLatched = ActiveTelemetryLinkSubscriptions.Contains(TEXT("_global_links_"));

    UE_LOG(LogTemp, Warning, TEXT("=== TurboTwin subscription state [%s] ==="), Context);
    UE_LOG(LogTemp, Warning, TEXT("  PrimarySTDBConnection      : %s"),
        PrimarySTDBConnection ? (PrimarySTDBConnection->IsActive() ? TEXT("live") : TEXT("STALE (inactive)")) : TEXT("null"));
    UE_LOG(LogTemp, Warning, TEXT("  _global_links_ latch       : %s   <- if LATCHED after a reconnect, primitive telemetry is dead"),
        bLinksLatched ? TEXT("LATCHED") : TEXT("clear"));
    UE_LOG(LogTemp, Warning, TEXT("  bTelemetryLinksProcessed   : %s"), bTelemetryLinksProcessed ? TEXT("true") : TEXT("false"));
    UE_LOG(LogTemp, Warning, TEXT("  ActiveFullDataSubscriptions: %d   <- if non-zero after a reconnect, per-twin data is dead"),
        ActiveFullDataSubscriptions.Num());
    UE_LOG(LogTemp, Warning, TEXT("  PendingMinimalSubscriptions: %d"), PendingMinimalSubscriptions.Num());
    UE_LOG(LogTemp, Warning, TEXT("  PendingTelemetryLinkTwinIds: %d   <- twins waiting for link rows that never arrive"),
        PendingTelemetryLinkTwinIds.Num());
    UE_LOG(LogTemp, Warning, TEXT("  ActivePerTwinTelemetrySubs : %d"), ActivePerTwinTelemetrySubscriptions.Num());
    UE_LOG(LogTemp, Warning, TEXT("  ActiveTransformStreamSubs  : %d"), ActiveTransformStreamSubscriptions.Num());
    UE_LOG(LogTemp, Warning, TEXT("  DynamicTwinRegistry        : %d   (must SURVIVE an auto-reconnect)"), DynamicTwinRegistry.Num());
    UE_LOG(LogTemp, Warning, TEXT("  TransformEventsReceived    : %llu   <- dump twice; zero DELTA across a reconnect = transform delivery is dead"),
        TransformEventsReceived);
    UE_LOG(LogTemp, Warning, TEXT("  TransformEventsRouted      : %llu   <- received grows but routed does not = registry/routing broken"),
        TransformEventsRouted);
}

#if !UE_BUILD_SHIPPING
namespace
{
	/**
	 * Print the connection-scoped bookkeeping. Run it before a drop, then ~5s after, and
	 * compare: a healthy reconnect shows `_global_links_ : clear` and
	 * `ActiveFullDataSubscriptions : 0` at the moment the new socket re-subscribes.
	 *
	 * Usage: TurboTwin.DumpSubscriptionState
	 */
	static FAutoConsoleCommand GDumpSubscriptionStateCmd(
		TEXT("TurboTwin.DumpSubscriptionState"),
		TEXT("Log the subscription bookkeeping that a reconnect must reset."),
		FConsoleCommandDelegate::CreateLambda(
			[]()
			{
				USTDBSubscriptionManager* SubMgr = GEngine ? GEngine->GetEngineSubsystem<USTDBSubscriptionManager>() : nullptr;
				if (!SubMgr)
				{
					UE_LOG(LogTemp, Warning, TEXT("TurboTwin.DumpSubscriptionState: no subscription manager."));
					return;
				}
				SubMgr->LogConnectionScopedState(TEXT("manual dump"));
			}));
}
#endif // !UE_BUILD_SHIPPING
