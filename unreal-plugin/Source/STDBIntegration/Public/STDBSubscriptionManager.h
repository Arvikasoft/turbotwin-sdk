// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"
#include "TurboTwinListener.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/TTtSpacetimeDBClient.g.h"
#include "ModuleBindings/Types/TTtTwinTransformType.g.h"
#include "EventHandlers/STDBModelEventHandler.h"
#include "Blueprint/UserWidget.h"
#include "STDBSubscriptionManager.generated.h"

// Forward declares
struct FTTcDigitalTwinType;
struct FTTcDtdlInterfaceType;
struct FTTcDtdlPropertyType;
struct FTTcDtdlTelemetryType;
struct FTTcDtdlRelationshipType;
struct FTTcDtdlComponentType;
class USTDBConnectionManager;
class USTDBPropertyEventHandler;
class USTDBTelemetryEventHandler;
class USTDBCoreTwinEventHandler;

// Delegate for tests
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnInitialStateSynced);

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnUserSubscriptionComplete);

// Delegate for telemetry tests
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTelemetryTestSynced);

// Delegate for global relationship subscription
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRelationshipsLoaded);

//~ Begin Model Change Delegates (for Slate widgets)
/** Native delegate broadcast when a model is added. Slate widgets can bind to this. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnModelAddedNative, const FTTcDtdlInterfaceType& /*NewModel*/);

/** Native delegate broadcast when a model is updated. Slate widgets can bind to this. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnModelUpdatedNative, const FTTcDtdlInterfaceType& /*OldModel*/, const FTTcDtdlInterfaceType& /*NewModel*/);

/** Native delegate broadcast when a model is deleted. Slate widgets can bind to this. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnModelDeletedNative, const FTTcDtdlInterfaceType& /*DeletedModel*/);
//~ End Model Change Delegates

//~ Begin Table Subscription Delegates
/** Dynamic delegate broadcast when a table subscription completes for a specific twin */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTableSubscriptionApplied, const FString&, TwinId);
//~ End Table Subscription Delegates

//~ Begin Model Change Delegates (for UMG widgets - dynamic versions)
/** Dynamic delegate broadcast when a model is added. UMG widgets can bind to this. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnModelAddedDynamic, const FTTcDtdlInterfaceType&, NewModel);

/** Dynamic delegate broadcast when a model is updated. UMG widgets can bind to this. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnModelUpdatedDynamic, const FTTcDtdlInterfaceType&, OldModel, const FTTcDtdlInterfaceType&, NewModel);

/** Dynamic delegate broadcast when a model is deleted. UMG widgets can bind to this. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnModelDeletedDynamic, const FTTcDtdlInterfaceType&, DeletedModel);
//~ End Model Change Delegates (dynamic)

//~ Begin Twin Change Delegates (for Slate widgets)
/** Native delegate broadcast when a twin is added. Slate widgets can bind to this. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnTwinAddedNative, const FTTcDigitalTwinType& /*NewTwin*/);

/** Native delegate broadcast when a twin is updated. Slate widgets can bind to this. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnTwinUpdatedNative, const FTTcDigitalTwinType& /*OldTwin*/, const FTTcDigitalTwinType& /*NewTwin*/);

/** Native delegate broadcast when a twin is deleted. Slate widgets can bind to this. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnTwinDeletedNative, const FTTcDigitalTwinType& /*DeletedTwin*/);

/** Native delegate broadcast when a twin's metadata row is inserted. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnTwinMetadataInsertedNative, const FTTcTurboTwinMetadataType& /*NewRow*/);

/** Native delegate broadcast when a twin's metadata row is updated. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnTwinMetadataUpdatedNative, const FTTcTurboTwinMetadataType& /*OldRow*/, const FTTcTurboTwinMetadataType& /*NewRow*/);

/** Native delegate broadcast when a twin_asset_binding row for this twin is
 *  inserted, updated or deleted — the webclient's per-twin "Visual Asset"
 *  picker. Carries only the twin id; listeners re-resolve. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnTwinAssetBindingChangedNative, const FString& /*TwinId*/);

/** Same, for the per-model (DTMI) binding that twins fall back to. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnModelAssetBindingChangedNative, const FString& /*Dtmi*/);
//~ End Twin Change Delegates

//~ Begin Twin Change Delegates (for UMG widgets - dynamic versions)
/** Dynamic delegate broadcast when a twin is added. UMG widgets can bind to this. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTwinAddedDynamic, const FTTcDigitalTwinType&, NewTwin);

/** Dynamic delegate broadcast when a twin is updated. UMG widgets can bind to this. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTwinUpdatedDynamic, const FTTcDigitalTwinType&, OldTwin, const FTTcDigitalTwinType&, NewTwin);

/** Dynamic delegate broadcast when a twin is deleted. UMG widgets can bind to this. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTwinDeletedDynamic, const FTTcDigitalTwinType&, DeletedTwin);
//~ End Twin Change Delegates (dynamic)

// Struct for GetModelCapabilities result
USTRUCT(BlueprintType)
struct FModelCapabilities
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Twins")
    bool bHasProperties = false;

    UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Twins")
    bool bHasTelemetry = false;

    UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Twins") 
    bool bHasRelationships = false;

    UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Twins") 
    bool bHasComponents = false;

    UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Twins") 
    TSet<FString> RequiredPropertyTables;

    UPROPERTY(BlueprintReadOnly, Category = "TurboTwin|Twins") 
    TSet<FString> RequiredTelemetryTables;
};

UCLASS()
class STDBINTEGRATION_API USTDBSubscriptionManager : public UEngineSubsystem
{
    GENERATED_BODY()

public:

    virtual void Initialize(FSubsystemCollectionBase& Collection) override;

    virtual void Deinitialize() override;

    /**
    * Forges the living bond between this Actor and its digital counterpart in the database.
    * * By registering, this actor raises its hand and declares itself the physical "avatar"
    * for a specific TwinId. From this moment on, all real-time data events (property
    * changes, telemetry, relationships) destined for that TwinId will be dispatched
    * directly to this object.
    *
    * Call this in BeginPlay.
    *
    * @param TwinActor The actor instance to register. Must implement ITurboTwinListener.
    */
    UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Registration", meta = (Keywords = "turbotwin twin listener register actor"))
    void RegisterTwinActor(AActor* TwinActor);

    UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Registration", meta = (Keywords = "turbotwin twin listener register widget ui"))
	void RegisterWidget(UWidget* Widget);

    /**
    * Severs the bond between this Actor and its digital counterpart.
    *
    * This function tells the Subscription Manager to remove the actor from its registry.
    * From this moment on, the actor will be "deaf" to all incoming data events for its
    * TwinId. This is a critical cleanup step to prevent memory leaks and stop the
    * system from trying to send updates to a destroyed object.
    *
    * Call this in EndPlay.
    *
    * @param TwinActor The actor instance to unregister.
    */
    UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Registration", meta = (Keywords = "turbotwin twin listener unregister actor"))
    void UnregisterTwinActor(AActor* TwinActor);

    UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Registration", meta = (Keywords = "turbotwin twin listener unregister widget ui"))
	void UnregisterWidget(UWidget* Widget);

    /**
    * Ignites the real-time data stream for a specific twin.
    *
    * This function initiates the critical two-stage subscription process. It first
    * performs a minimal query to discover the twin's DTDL model (dtmi). Once the model
    * is known, it dynamically subscribes to the full set of property, telemetry,
    * metadata, and relationship tables defined by that model.
    *
    * This is the primary function to bring an actor's data online.
    * Call this in BeginPlay (after registering the actor).
    *
    * @param TwinId The ID of the twin to subscribe to.
    * @param TwinActor The actor instance that will be receiving updates (used for registration).
    */
    UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Subscription", meta = (Keywords = "turbotwin twin subscribe data stream property telemetry"))
    void SubscribeToTwinData(const FString& TwinId, AActor* TwinActor);

    /**
    * Shuts down the real-time data stream for a specific twin.
    *
    * This function cleans up all subscription handles associated with the TwinId, including
    * both the minimal (Stage 1) and full data (Stage 2) subscriptions. This tells the server
    * to stop sending data updates for this twin, saving network bandwidth.
    *
    * This should be called in EndPlay to ensure a clean disconnect.
    *
    * @param TwinId The ID of the twin to unsubscribe from.
    * @param TwinActor The actor instance that is being unregistered.
    */
    UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Subscription", meta = (Keywords = "turbotwin twin unsubscribe data stream"))
    void UnsubscribeFromTwinData(const FString& TwinId, AActor* TwinActor);

    /**
    * Brings one twin's property/telemetry data into the cache without an actor, for UI
    * that shows a twin with no location (twin details opened from the global search).
    * Actor twins already subscribe themselves; this is a no-op for them.
    * Pair with ReleaseTwinDataById.
    */
    UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Subscription")
    void AcquireTwinDataById(const FString& TwinId);

    /**
    * Drops the data brought in by AcquireTwinDataById. Skipped while an actor owns the
    * twin (one may have spawned since), since the subscription is shared per TwinId.
    */
    UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Subscription")
    void ReleaseTwinDataById(const FString& TwinId);

    /**
    * Subscribes to a specific property table for a given twin.
    *
    * This method allows on-demand subscription to property tables that weren't
    * included in the initial twin subscription. Useful for inherited properties
    * that are discovered later (e.g., when editing a twin).
    *
    * @param TableName The name of the property table (e.g., "primitive_property_string")
    * @param TwinId The ID of the twin to subscribe for
    */
    UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Subscription", meta = (Keywords = "turbotwin twin subscribe table property"))
    void SubscribeToTableForTwin(const FString& TableName, const FString& TwinId);

    /**
    * Subscribes to multiple property tables for a given twin.
    *
    * Batch version of SubscribeToTableForTwin for efficiency.
    *
    * @param TableNames Array of table names to subscribe to
    * @param TwinId The ID of the twin to subscribe for
    */
    UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Subscription", meta = (Keywords = "turbotwin twin subscribe tables property batch"))
    void SubscribeToTablesForTwin(const TArray<FString>& TableNames, const FString& TwinId);

    /**
    * Replays all on-demand "extra tables" subscriptions previously requested via
    * SubscribeToTablesForTwin / SubscribeToTableForTwin. Intended to be called from
    * the reconnect path after the WebSocket comes back up, so subscriptions whose
    * subscribe message was dropped while the socket was down (or whose server-side
    * state was lost on disconnect) get re-issued on the new connection.
    *
    * Safe to call when there is nothing to replay (no-op).
    */
    UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Subscription", meta = (Keywords = "turbotwin twin resubscribe extra tables reconnect"))
    void ResubscribeAllExtraTables();

    /**
    * Replays all telemetry-module subscriptions on the current telemetry connection.
    * Covers per-twin telemetry (SubscribeToPerTwinTelemetry), named telemetry streams
    * (SubscribeToTelemetryStreamByName) and per-stream transforms (SubscribeToTransformStream).
    *
    * Intended for the reconnect path: when only the telemetry module drops and comes back,
    * its websocket is fresh and the server holds no telemetry subscription state, but the
    * core connection (and therefore the per-twin data path) stayed alive. This drops the
    * stale telemetry handles (which point at the dead socket) and re-issues them from the
    * remembered RequiredTablesByTwin / stream sets on the new connection.
    *
    * The caller must repoint PrimaryTelemetryConnection at the live socket first (via
    * UpdateConnectionHandler). Safe to call when there is nothing to replay (no-op).
    */
    UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Subscription", meta = (Keywords = "turbotwin telemetry resubscribe reconnect"))
    void ResubscribeAllTelemetry();

    /**
    * Grants direct, read-only access to the local mirror of the digital world.
    *
    * This function returns a pointer to the entire replicated database cache. This is your
    * primary tool for all synchronous data queries�use it to find the initial state
    * of an actor, check the properties of another object, or iterate through all
    * known data.
    *
    * @return A constant pointer to the UTTcRemoteTables object, or nullptr if not connected.
    */
    UFUNCTION(BlueprintCallable, Category = "TurboTwin|Data", meta = (Keywords = "turbotwin database cache tables lookup"))
    UTTcRemoteTables* GetDatabaseCache() const { return DatabaseCache; }

    /**
    * Puts the manager into "test mode," subscribing to a broad snapshot of the database.
    *
    * This function bypasses the normal per-twin subscription logic and requests
    * a full subscription to all tables relevant for automation testing (DTDL models,
    * properties, telemetry, etc.). It is designed to be called by a test handler
    * at the beginning of a test.
    *
    * Upon successful data sync, it will broadcast the `OnInitialStateSynced` delegate,
    * signaling to any waiting tests that the database cache is ready for queries.
    */
    void SubscribeToAllTablesForTesting();

    /**
    * Tears down the "test mode" subscription, releasing the global data snapshot.
    *
    * This function finds the active test subscription handle and sends an unsubscribe
    * request to the server. It's the critical cleanup step, called by the test
    * handler's TearDown logic to ensure a clean state for the next test.
    */
    void UnsubscribeForTesting();

    UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Subscription", meta = (Keywords = "turbotwin user subscribe account"))
    void SubscribeToUser();

    UFUNCTION()
    void UnsubscribeForUser();

    UFUNCTION()
    void UnsubscribeGlobals();

    UFUNCTION()
    void ResetBindings();

    /**
     * @brief Drop every "already subscribed" marker that belongs to the OUTGOING socket.
     *
     * Called from UpdateConnectionHandler when the primary core connection is being
     * REPLACED (auto-reconnect / token refresh), never on the first connect. A reconnect
     * gives us a brand-new websocket that the server holds no subscription state for, so
     * any handle or guard-set entry we still carry describes a dead socket. Left in place,
     * the re-subscribe silently no-ops:
     *
     *  - `_global_links_` in ActiveTelemetryLinkSubscriptions -> twin_telemetry_link is
     *    never re-subscribed -> primitive telemetry dead for the rest of the session.
     *  - ActiveFullDataSubscriptions -> SubscribeToTwinData early-returns
     *    ("already subscribed or pending") -> per-twin data + transform rows never arrive
     *    -> Dynamic twins never get their first transform, so they stay hidden forever.
     *
     * Deliberately does NOT clear DynamicTwinRegistry / TwinListeners / RequiredTablesByTwin
     * (the actors survive the reconnect and these must survive with them) nor the delegate
     * -binding guards (they self-manage; clearing them double-binds). See the .cpp for the
     * full keep-list and why each entry is load-bearing.
     */
    void ClearConnectionScopedState();

    /**
     * @brief DEBUG — dump the bookkeeping that is scoped to the *current* websocket.
     *
     * Everything logged here must be reset when the connection is replaced, or the code
     * skips re-subscribing on the new socket. Two entries are known-bad today:
     *  - `_global_links_` in ActiveTelemetryLinkSubscriptions gates
     *    SubscribeToTelemetryLinksForCachedTwins, so primitive telemetry never re-subscribes.
     *  - ActiveFullDataSubscriptions still holds every TwinId from the dead socket, so
     *    SubscribeToTwinData early-returns ("already subscribed or pending") and per-twin
     *    data (properties + transform) never re-subscribes.
     *
     * Call before and after TurboTwin.SimulateSocketDrop to see the leak.
     */
    void LogConnectionScopedState(const TCHAR* Context) const;

    UFUNCTION()
    void StartSubscriptions(FString CoreConnectionName, FString TelemetryConnectionName);

    UFUNCTION()
	void BindDelegates(FString CoreConnectionName, FString TelemetryConnectionName);

    /**
    * Fired once the connection is live and the initial "world state" is fully synchronized.
    *
    * This is the starting pistol for your game. Bind to this event in your GameMode
    * to know exactly when it's safe to start spawning actors, querying the database,
    * and kicking off your game logic, all without race conditions.
    */
    UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
    FOnInitialStateSynced OnInitialStateSynced;

    UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
    FOnUserSubscriptionComplete OnUserLoaded;

    /**
    * Fired when telemetry subscription is ready for testing.
    * Used by automation tests to know when telemetry data is available.
    */
    UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
    FOnTelemetryTestSynced OnTelemetryTestSynced;

    /**
    * Fired when global relationship subscription is complete.
    * All relationships for cached twins are now available.
    * Useful for "Show All Relationships" features.
    */
    UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
    FOnRelationshipsLoaded OnRelationshipsLoaded;

    /**
    * The core dispatch registry for routing incoming data events to actor instances.
    *
    * This TMap provides a fast-lookup mechanism, associating a unique FString (the TwinId)
    * with the AActor that has registered itself as the handler for that ID.
    *
    * The value is a TWeakObjectPtr, which is essential for robust lifetime management.
    * It prevents this manager from holding a strong reference to the actor, allowing actors
    * to be garbage collected or destroyed normally without needing to unregister.
    * Any stale pointers in this map will simply resolve to nullptr.
    */
    TMap<FString, TWeakObjectPtr<AActor>> TwinActorRegistry;

    /**
    * A pointer to the helper object responsible for handling all property-related table events.
    *
    * This object is instantiated during Initialize and holds all the UFUNCTION() handlers
    * (e.g., HandlePrimitivePropertyF32Insert) for the various property tables.
    * We delegate all property bindings to this object to keep the SubscriptionManager's
    * codebase clean and maintain separation of concerns.
    *
    * Marked as UPROPERTY() to ensure it is correctly managed by the garbage collector.
    */
    UPROPERTY()
    TObjectPtr<USTDBPropertyEventHandler> PropertyEventHandler;

    /**
    * A pointer to the helper object responsible for handling all telemetry-related table events.
    *
    * This object is instantiated during Initialize and holds all the UFUNCTION() handlers
    * (e.g., HandlePrimitiveTelemetryF32Insert) for the various telemetry tables.
    * We delegate all telemetry bindings to this object to keep the SubscriptionManager's
    * codebase clean and maintain separation of concerns.
    *
    * Marked as UPROPERTY() to ensure it is correctly managed by the garbage collector.
    */
    UPROPERTY()
    USTDBTelemetryEventHandler* TelemetryEventHandler;

    /**
    * A pointer to the helper object responsible for handling core twin data table events.
    *
    * This object is instantiated during Initialize and holds the UFUNCTION() handlers
    * for foundational tables like `DigitalTwin`, `TwinProperty`, `TwinRelationshipInstance`,
    * and `TurboTwinMetadata`. This delegation keeps the SubscriptionManager's
    * codebase clean and maintains separation of concerns.
    *
    * Marked as UPROPERTY() to ensure it is correctly managed by the garbage collector.
    */
    UPROPERTY()
    USTDBCoreTwinEventHandler* CoreTwinEventHandler;

    UPROPERTY()
    USTDBModelEventHandler* ModelEventHandler;

    UPROPERTY()
	TArray<UWidget*> RegisteredWidgets;

	//~ Begin Unified Listener Registry - Simple API

	/**
	 * Register to receive updates for a specific twin.
	 * This is the most common use case - an actor representing one twin.
	 *
	 * @param TwinId The TwinId to listen for.
	 * @param Listener The object to register. Must implement ITurboTwinListener.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Listeners", meta = (Keywords = "turbotwin twin listener register specific twin property telemetry"))
	void RegisterToTwin(const FString& TwinId, UObject* Listener);

	/**
	 * Register to receive updates for ALL twins (broadcast).
	 * Use for twin lists, spawners, dashboards that need to know about all twins.
	 *
	 * @param Listener The object to register. Must implement ITurboTwinListener.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Listeners", meta = (Keywords = "turbotwin twin listener register all twins broadcast"))
	void RegisterToAllTwins(UObject* Listener);

	/**
	 * Register to receive updates for a specific model (DTMI).
	 *
	 * @param Dtmi The DTMI to listen for.
	 * @param Listener The object to register. Must implement ITurboTwinListener.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Listeners", meta = (Keywords = "turbotwin model listener register dtmi"))
	void RegisterToModel(const FString& Dtmi, UObject* Listener);

	/**
	 * Register to receive updates for ALL models (broadcast).
	 * Use for model browsers, ontology viewers.
	 *
	 * @param Listener The object to register. Must implement ITurboTwinListener.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Listeners", meta = (Keywords = "turbotwin model listener register all models broadcast"))
	void RegisterToAllModels(UObject* Listener);

	/**
	 * Register to receive updates for all twins of a specific model type.
	 *
	 * @param Dtmi The DTMI to filter twins by.
	 * @param Listener The object to register. Must implement ITurboTwinListener.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Listeners", meta = (Keywords = "turbotwin twin listener register twins by model type dtmi"))
	void RegisterToTwinsByModel(const FString& Dtmi, UObject* Listener);

	/**
	 * Unregisters a listener from all its subscriptions.
	 * Note: Unregistration is optional - stale listeners are automatically
	 * cleaned up via WeakPtr when dispatching updates.
	 *
	 * @param Listener The object to unregister.
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Listeners", meta = (Keywords = "turbotwin twin listener unregister remove"))
	void UnregisterListener(UObject* Listener);

	//~ Begin Per-Stream Telemetry Escape Hatch
	//
	// The default telemetry subscription path is per-twin: a TwinActor calls
	// SubscribeToTwinData, which (if the twin's DTDL model declares Telemetry)
	// resolves the twin's stream_names from twin_telemetry_link and subscribes
	// to them. This is sufficient for ordinary twins.
	//
	// These three helpers are an explicit-opt-in escape hatch for callers that
	// need a stream covered when the owning twin's model does not declare
	// Telemetry, or when the caller wants a stream regardless of the per-twin
	// pipeline. The plugin does NOT call these automatically; consumer projects
	// (e.g. ISS Demo) call them explicitly when wiring up a UI panel that
	// references a specific stream by name.

	/** Idempotently subscribe to primitive_telemetry_double for a single stream_name. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Telemetry", meta = (Keywords = "turbotwin telemetry subscribe stream name"))
	void SubscribeToTelemetryStreamByName(const FString& StreamName);

	/** Unsubscribe a previously-subscribed per-stream handle and remove it from
	 *  ActiveStreamSubscriptions. No-op if not subscribed. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Telemetry", meta = (Keywords = "turbotwin telemetry unsubscribe stream name"))
	void UnsubscribeTelemetryStreamByName(const FString& StreamName);

	/** Drop the per-stream subscription only if no twin_telemetry_link row still
	 *  references the stream. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Telemetry", meta = (Keywords = "turbotwin telemetry unsubscribe stream orphaned"))
	void UnsubscribeStreamIfOrphaned(const FString& StreamName);

	//~ End Per-Stream Telemetry Escape Hatch

	//~ End Simple API

	//~ Begin Advanced API (for internal use or edge cases)

	/**
	 * Registers any UObject implementing ITurboTwinListener to receive updates.
	 * The object's GetSubscriptionScope() and GetSubscriptionFilter() determine routing.
	 * Prefer the simple API (RegisterToTwin, RegisterToAllTwins, etc.) for most cases.
	 *
	 * @param Listener The object to register. Must implement ITurboTwinListener.
	 */
	void RegisterListener(UObject* Listener);

	/**
	 * Registers a listener with explicit scope and filter.
	 * Internal method used by the simple API.
	 *
	 * @param Listener The object to register. Must implement ITurboTwinListener.
	 * @param Scope The subscription scope (SpecificTwin, AllTwins, etc.)
	 * @param Filter The filter value (TwinId, DTMI, or empty based on scope)
	 */
	void RegisterListenerWithScope(UObject* Listener, ETwinSubscriptionScope Scope, const FString& Filter = TEXT(""));

	/**
	 * Gets all listeners that should receive updates for a specific TwinId.
	 * Includes: specific twin listeners + global twin listeners + model type listeners.
	 *
	 * @param TwinId The TwinId to find listeners for.
	 * @param Dtmi The DTMI of the twin (for TwinsByModelType filtering).
	 * @return Array of valid listener objects.
	 */
	TArray<UObject*> GetTwinUpdateListeners(const FString& TwinId, const FString& Dtmi = TEXT("")) const;

	/**
	 * @brief Gets ONLY the listeners registered against this exact TwinId (SpecificTwin scope).
	 *
	 * Deliberately excludes the broadcast registries (AllTwins, TwinsByModelType) that
	 * GetTwinUpdateListeners folds in. THE ROUTING RULE: every callback whose signature carries
	 * NO TwinId (OnTwinDataUpdated, OnTwinDataDeleted, OnTwinPropertyInserted,
	 * OnTwinMovingChanged) dispatches through this getter; a broadcast listener receiving those
	 * could not tell which twin they came from, and one that mirrors ATwinActor's pattern of
	 * destroying itself on OnTwinDataDeleted would self-destruct on an unrelated twin's
	 * deletion. Callbacks that DO carry TwinId use GetTwinUpdateListeners. There are no
	 * exceptions; a new TwinId-less callback follows this rule.
	 *
	 * @param TwinId The TwinId to find listeners for.
	 * @return Array of valid listener objects registered for exactly that twin.
	 */
	TArray<UObject*> GetSpecificTwinListeners(const FString& TwinId) const;

	/**
	 * Gets all listeners that should receive updates for a specific Model.
	 * Includes: specific model listeners + global model listeners.
	 *
	 * @param Dtmi The DTMI to find listeners for.
	 * @return Array of valid listener objects.
	 */
	TArray<UObject*> GetModelUpdateListeners(const FString& Dtmi) const;

	/**
	 * Checks if any listeners are registered for a TwinId.
	 *
	 * @param TwinId The TwinId to check.
	 * @return True if at least one valid listener exists.
	 */
	bool HasListenersForTwin(const FString& TwinId) const;

	//~ Begin External-Filter Registration (Blueprint listeners)

	/**
	 * @brief Registers a listener for one twin with the filter supplied by the CALLER.
	 *
	 * The regular registration path asks the listener for its filter
	 * (ITurboTwinListener::GetSubscriptionFilter, defaulting to GetListenerTwinId), which are
	 * plain C++ virtuals a Blueprint cannot override. This entry point takes the TwinId as an
	 * argument instead and remembers it in an external map, so a Blueprint-only listener can
	 * bind to a specific twin.
	 *
	 * Routing is deliberately NOT a parallel path: the listener is added to the same
	 * SpecificTwin registry every other listener uses, so property, telemetry, transform,
	 * metadata, and relationship events reach it through the existing dispatch.
	 *
	 * Re-registering the same listener with a different TwinId MOVES it: only the SpecificTwin
	 * routing for the twin it was previously following is dropped. Any other registration the
	 * same object holds (an AllTwins dashboard registration, a model-scoped one) is left alone,
	 * so a Blueprint that watches the whole twin list AND follows the current selection does not
	 * lose the list on the first selection change. Prefer
	 * UTurboTwinListenerLibrary::RegisterTwinListener from Blueprint; this is the C++ entry
	 * point that node wraps.
	 *
	 * @param Listener            The object to register. Must implement ITurboTwinListener.
	 * @param TwinId              The twin to route to this listener. Must not be empty.
	 * @param bReplayCurrentState Whether the twin's current property values should be delivered
	 *                            to the listener immediately after registration (see
	 *                            ReplayCurrentStateToListener). Consumed at registration time
	 *                            only; nothing replays later.
	 */
	void RegisterExternalTwinListener(UObject* Listener, const FString& TwinId, bool bReplayCurrentState = true);

	/**
	 * @brief Drops an externally filtered registration and every other registration the listener holds.
	 *
	 * Safe to call for a listener that was never registered (no-op). Also prunes entries whose
	 * listener has already been garbage collected, mirroring the unregister-on-destroy behavior
	 * of the actor and widget paths.
	 *
	 * @param Listener The object to unregister.
	 */
	void UnregisterExternalTwinListener(UObject* Listener);

	/**
	 * @brief The filter that actually applies to a listener: external map first, interface second.
	 *
	 * Every place that used to call ITurboTwinListener::GetSubscriptionFilter() directly should
	 * call this instead, so an externally registered Blueprint listener (which has no C++ filter
	 * override and would otherwise report an empty filter) is matched correctly.
	 *
	 * @param Listener The listener to resolve a filter for.
	 * @return The TwinId or DTMI this listener is filtered on, or an empty string if it has none.
	 */
	FString GetEffectiveListenerFilter(UObject* Listener) const;

	/**
	 * @brief Allocation-free equivalent of GetEffectiveListenerFilter(Listener) == Filter.
	 *
	 * For per-event scan paths (the legacy widget loops run once per registered widget per
	 * property event): compares in place instead of constructing a temporary FString.
	 *
	 * @param Listener The listener whose effective filter to compare.
	 * @param Filter   The filter value to compare against.
	 * @return True when the listener's effective filter equals @p Filter.
	 */
	bool DoesEffectiveFilterMatch(UObject* Listener, const FString& Filter) const;

	//~ End External-Filter Registration

private:
	/**
	 * Listener -> caller-supplied TwinId filter, for listeners registered through
	 * RegisterExternalTwinListener. Consulted BEFORE the interface's GetSubscriptionFilter /
	 * GetListenerTwinId wherever a filter is needed. The replay opt-out is consumed
	 * synchronously at registration time and deliberately not stored: nothing replays after
	 * registration today, and a stored flag would imply reconnect-replay behavior that does
	 * not exist.
	 *
	 * Weak-keyed and mutable: entries whose listener has been destroyed are pruned
	 * opportunistically from the const dispatch-time getters as well as on unregister, so a
	 * Blueprint that never unregisters neither leaks nor dangles.
	 */
	mutable TMap<TWeakObjectPtr<UObject>, FString> ExternalListenerFilters;

	/**
	 * @brief Delivers the twin's current property values to a freshly registered listener.
	 *
	 * Reads the twin's property rows out of the client cache and pushes each one through the
	 * SAME typed dispatch the live table events use (the On{Type}PropertyChanged family and the
	 * complex-property callbacks), so a listener cannot tell a replayed value from a real
	 * change. Only the listener passed in receives anything.
	 *
	 * Ordering: synchronous and on the game thread, so replay always completes before the first
	 * live event reaches this listener. Repeating a registration replays again, which is
	 * harmless because a replayed value carries the same state as the one already delivered.
	 *
	 * Properties only. Telemetry is a stream, not state, so there is nothing to replay.
	 *
	 * Scope: reached only from RegisterExternalTwinListener (the new registration path), never
	 * from the legacy RegisterTwinActor / RegisterWidget / SubscribeToTwinData paths. See the
	 * implementation comment for why.
	 *
	 * @param Listener The newly registered listener.
	 * @param TwinId   The twin whose current state should be replayed.
	 */
	void ReplayCurrentStateToListener(UObject* Listener, const FString& TwinId);


	// The registries below are mutable so PruneStaleListeners can run from the const
	// dispatch-time getters (GetTwinUpdateListeners). Dropping a dead weak pointer changes
	// no observable state, and doing it during dispatch is what keeps a listener that never
	// unregisters from accumulating in ObjectSubscriptions / ExternalListenerFilters.

	/** Listeners for specific TwinIds - O(1) lookup by TwinId */
	mutable TMap<FString, TArray<TWeakObjectPtr<UObject>>> TwinListeners;

	/** Listeners for specific Models (DTMIs) - O(1) lookup by DTMI */
	mutable TMap<FString, TArray<TWeakObjectPtr<UObject>>> ModelListeners;

	/** Listeners for ALL twin changes (broadcast) */
	mutable TArray<TWeakObjectPtr<UObject>> GlobalTwinListeners;

	/** Listeners for ALL model changes (broadcast) */
	mutable TArray<TWeakObjectPtr<UObject>> GlobalModelListeners;

	/** Listeners filtered by model type (twins of a specific DTMI) */
	mutable TMap<FString, TArray<TWeakObjectPtr<UObject>>> TwinsByModelTypeListeners;

	/** Reverse lookup: Object → Subscriptions (for fast unregister) */
	struct FListenerSubscription
	{
		ETwinSubscriptionScope Scope;
		FString Filter;
	};
	mutable TMap<TWeakObjectPtr<UObject>, TArray<FListenerSubscription>> ObjectSubscriptions;

	/**
	 * @brief Appends every still-alive listener in @p Listeners to @p Out.
	 *
	 * The one shared harvest loop behind GetTwinUpdateListeners / GetSpecificTwinListeners /
	 * GetModelUpdateListeners; a null @p Listeners is a no-op so Find() results pass straight in.
	 *
	 * @return True when a dead weak pointer was seen (caller triggers PruneStaleListeners once).
	 */
	static bool AppendLiveListeners(const TArray<TWeakObjectPtr<UObject>>* Listeners, TArray<UObject*>& Out);

	/**
	 * @brief Drops one listener's SpecificTwin registration for one TwinId, and nothing else.
	 *
	 * The surgical counterpart to UnregisterListener, used when RegisterExternalTwinListener
	 * moves a listener from one twin to another. Every other scope the listener is registered
	 * under survives.
	 *
	 * @param Listener      The listener to partially unregister.
	 * @param TwinIdToDrop  The twin whose SpecificTwin routing should be removed.
	 */
	void RemoveSpecificTwinSubscription(UObject* Listener, const FString& TwinIdToDrop);

	/**
	 * @brief Drops every registry entry whose listener has been garbage collected.
	 *
	 * Covers the five scope registries, the reverse-lookup map, and the external-filter map.
	 * Called opportunistically from every dispatch-time getter (GetTwinUpdateListeners,
	 * GetSpecificTwinListeners, GetModelUpdateListeners) and from the unregister paths. The
	 * getters only trigger it when they actually saw a dead entry, so the scan does not run per
	 * event on a healthy registry. Model-scoped listeners are covered through
	 * GetModelUpdateListeners specifically because this subsystem is a UEngineSubsystem: an
	 * entry nothing prunes lives for the whole process.
	 * Const because it only removes entries that can no longer be observed.
	 */
	void PruneStaleListeners() const;

	//~ End Unified Listener Registry

public:
    //~ Begin Model Change Delegates (for Slate widgets)
    /** Broadcast when a model is added. Slate widgets can bind via AddRaw/AddSP. */
    FOnModelAddedNative OnModelAddedNative;

    /** Broadcast when a model is updated. Slate widgets can bind via AddRaw/AddSP. */
    FOnModelUpdatedNative OnModelUpdatedNative;

    /** Broadcast when a model is deleted. Slate widgets can bind via AddRaw/AddSP. */
    FOnModelDeletedNative OnModelDeletedNative;
    //~ End Model Change Delegates

    //~ Begin Model Change Delegates (for UMG widgets - dynamic versions)
    /** Broadcast when a model is added. UMG widgets can bind via AddDynamic. */
    UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
    FOnModelAddedDynamic OnModelAdded;

    /** Broadcast when a model is updated. UMG widgets can bind via AddDynamic. */
    UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
    FOnModelUpdatedDynamic OnModelUpdated;

    /** Broadcast when a model is deleted. UMG widgets can bind via AddDynamic. */
    UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
    FOnModelDeletedDynamic OnModelDeleted;
    //~ End Model Change Delegates (dynamic)

    //~ Begin Table Subscription Delegates
    /** Broadcast when a table subscription completes for a specific twin. UMG widgets can bind via AddDynamic. */
    UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
    FOnTableSubscriptionApplied OnTableSubscriptionApplied;
    //~ End Table Subscription Delegates

    //~ Begin Twin Change Delegates (for Slate widgets)
    /** Broadcast when a twin is added. Slate widgets can bind via AddRaw/AddSP. */
    FOnTwinAddedNative OnTwinAddedNative;

    /** Broadcast when a twin is updated. Slate widgets can bind via AddRaw/AddSP. */
    FOnTwinUpdatedNative OnTwinUpdatedNative;

    /** Broadcast when a twin is deleted. Slate widgets can bind via AddRaw/AddSP. */
    FOnTwinDeletedNative OnTwinDeletedNative;

    /** Broadcast when a twin's metadata row is inserted. Native listeners bind via AddUObject. */
    FOnTwinMetadataInsertedNative OnTwinMetadataInsertedNative;

    /** Broadcast when a twin's metadata row is updated. Native listeners bind via AddUObject. */
    FOnTwinMetadataUpdatedNative OnTwinMetadataUpdatedNative;

    /** Broadcast when a twin_asset_binding row changed. Native listeners bind via AddUObject. */
    FOnTwinAssetBindingChangedNative OnTwinAssetBindingChangedNative;

    /** Broadcast when a model_asset_binding row changed. Native listeners bind via AddUObject. */
    FOnModelAssetBindingChangedNative OnModelAssetBindingChangedNative;
    //~ End Twin Change Delegates

    //~ Begin Twin Change Delegates (for UMG widgets - dynamic versions)
    /** Broadcast when a twin is added. UMG widgets can bind via AddDynamic. */
    UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
    FOnTwinAddedDynamic OnTwinAdded;

    /** Broadcast when a twin is updated. UMG widgets can bind via AddDynamic. */
    UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
    FOnTwinUpdatedDynamic OnTwinUpdated;

    /** Broadcast when a twin is deleted. UMG widgets can bind via AddDynamic. */
    UPROPERTY(BlueprintAssignable, Category = "TurboTwin|Events")
    FOnTwinDeletedDynamic OnTwinDeleted;
    //~ End Twin Change Delegates (dynamic)

    UWorld* GetGameWorld(const UObject* ContextObject);

    void UpdateConnectionHandler(const FString& ConnectionId, UTTcDbConnection* CoreConnection, UTTtDbConnection* TelemetryConnection,
        FSpacetimeDBIdentity Identity, const FString& TokenRef);

    void UpdateManagementConnectionHandler(const FString& ConnectionId, UTTcDbConnection* ManagementConnection, 
        FSpacetimeDBIdentity Identity, const FString& TokenRef);

private:
    
    /**
    * Internal handler called by the ConnectionManager when a connection is successfully established.
    *
    * This function is the main entry point for initializing all subscription-related state
    * for a new connection. It performs several key tasks:
    * 1. Caches the UTTcDbConnection pointer.
    * 2. Maps the UTTcDbConnection to the provided ConnectionId in the ConnectionIdLookup.
    * 3. Designates a "Primary" connection if one is not already set.
    * 4. Binds all table event delegates (OnInsert, OnUpdate, etc.) to their respective
    * helper handler objects (PropertyEventHandler, etc.) if not already bound.
    * 5. Initiates the one-time global subscription for DTDL model definitions.
    *
    * @param ConnectionId The unique string identifier for this connection.
    * @param Connection The newly established UTTcDbConnection object.
    * @param Identity The client's identity for this session.
    * @param Token The session token.
    */
    UFUNCTION()
    void HandleManagerConnected(const FString& ConnectionId, UTTcDbConnection* CoreConnection, UTTtDbConnection* TelemetryConnection, FSpacetimeDBIdentity Identity, const FString& Token);

    /**
    * Internal handler called by the ConnectionManager when a connection is terminated.
    *
    * This function is responsible for the complete teardown and cleanup of all resources
    * associated with the specified ConnectionId. It performs several key tasks:
    * 1. Finds the UTTcDbConnection object associated with the ConnectionId.
    * 2. Unbinds all helper class delegates (PropertyEventHandler, etc.) from the
    * database's OnInsert/OnUpdate/OnDelete events.
    * 3. Resets the `bHelperDelegatesBound` flag if this was the primary connection.
    * 4. Clears all pending and active subscription handles for this connection.
    * 5. Nullifies the `PrimarySTDBConnection` and `DatabaseCache` if this was it.
    *
    * @param ConnectionId The unique string identifier for the connection that was terminated.
    * @param Error A string message detailing the reason for the disconnection.
    */
    UFUNCTION()
    void HandleManagerDisconnected(const FString& ConnectionId, const FString& Error);

    /**
    * Callback handler for the successful application of a Stage 1 (minimal) subscription.
    *
    * This function is the pivot point in the two-stage subscription process. It is
    * triggered when the single 'digital_twin' row for a requested TwinId arrives.
    *
    * Its responsibilities are:
    * 1. Find the TwinId associated with this event from the `PendingMinimalSubscriptions` map.
    * 2. Look up the newly arrived twin data in `Context.Db` to extract its `dtmi`.
    * 3. Call `GetModelCapabilities` with the `dtmi` to determine the full list of required data tables.
    * 4. Initiate the Stage 2 (full data) subscription for that complete list of tables.
    *
    * @param Context The event context containing the database state after the minimal subscription.
    */
    UFUNCTION()
    void HandleMinimalTwinSubscriptionApplied(const FTTcSubscriptionEventContext& Context);

    /**
    * Subscribes to per-twin data tables (relationships, properties, metadata) based on model capabilities.
    *
    * This is Stage 2/3 of the subscription process. It can be called either:
    * 1. From HandleMinimalTwinSubscriptionApplied (after Stage 1 minimal subscription)
    * 2. Directly from SubscribeToTwinData when twin is already in global cache (optimization path)
    *
    * @param TwinId The twin identifier to subscribe data for.
    * @param Dtmi The model DTMI used to determine which tables to subscribe.
    */
    void SubscribeToPerTwinData(const FString& TwinId, const FString& Dtmi);

    /**
    * Subscribes to telemetry tables for a specific twin on the TelemetryConnection.
    * Called from SubscribeToPerTwinData when the twin's model has telemetry capabilities.
    *
    * Resolves actual stream_names from the cached twin_telemetry_link table via
    * UTelemetryHelperFunctionLibrary::GetAllLinkedStreamNames. If no links are
    * cached yet, the TwinId is added to PendingTelemetryLinkTwinIds and retried
    * by HandleTwinTelemetryLinkInserted when its first link row arrives.
    *
    * @param TwinId The twin identifier to subscribe telemetry for.
    * @param RequiredTelemetryTables The set of telemetry table names required by the twin's model.
    */
    void SubscribeToPerTwinTelemetry(const FString& TwinId, const TSet<FString>& RequiredTelemetryTables);

    /**
    * Drops any existing per-twin telemetry subscription and re-issues one using
    * the current set of stream_names from twin_telemetry_link. No-op if the twin
    * was never tracked (no entry in RequiredTablesByTwin).
    *
    * Used by HandleTwinTelemetryLink{Inserted,Updated,Deleted} to keep the active
    * subscription in sync with the link table as rows are added, mutated, or removed.
    *
    * @param TwinId The twin whose per-twin telemetry subscription should be rebuilt.
    */
    void ResubscribePerTwinTelemetry(const FString& TwinId);

    /** Tears down the active per-twin telemetry subscription handle (if any) and
     *  removes the entry from ActivePerTwinTelemetrySubscriptions. Does not touch
     *  RequiredTablesByTwin or PendingTelemetryLinkTwinIds. */
    void DropPerTwinTelemetrySubscription(const FString& TwinId);

    /**
    * Subscribes to twin_transform table for a specific stream on the TelemetryConnection.
    * Called when a TwinActor with dynamic location registers for transform updates.
    * Idempotent - will not create duplicate subscriptions for the same stream.
    *
    * @param StreamName The stream name to subscribe transform updates for.
    */
    void SubscribeToTransformStream(const FString& StreamName);

    /**
    * Subscribes to twin_telemetry_link table for a specific twin on the CoreConnection.
    * This retrieves the mapping of stream_names for telemetry associated with this twin.
    * Called automatically for all twins when global model subscription completes.
    *
    * @param TwinId The twin identifier to subscribe telemetry links for.
    */
    void SubscribeToTelemetryLinksForTwin(const FString& TwinId);

    /**
    * Subscribes to telemetry links for all twins currently in the database cache.
    * Called from HandleGlobalModelSubscriptionApplied after twins are fetched.
    */
    void SubscribeToTelemetryLinksForCachedTwins();

    /**
    * Callback handler for the successful application of a telemetry link subscription.
    * After links arrive, subscribes to the actual telemetry streams using SubscribeToPerTwinTelemetry.
    *
    * @param Context The event context containing the database state after the link subscription.
    */
    UFUNCTION()
    void HandleTelemetryLinkSubscriptionApplied(const FTTcSubscriptionEventContext& Context);

    /** Insert handler on twin_telemetry_link: retries deferred per-twin telemetry
     *  subscriptions and extends already-active ones to cover newly-added streams. */
    UFUNCTION()
    void HandleTwinTelemetryLinkInserted(const FTTcEventContext& Context, const FTTcTwinTelemetryLinkType& NewRow);

    /** Update handler on twin_telemetry_link: rebuilds per-twin telemetry subscriptions
     *  when a link's twin_id or stream_name changes. No-op if only telemetry_name changes. */
    UFUNCTION()
    void HandleTwinTelemetryLinkUpdated(const FTTcEventContext& Context, const FTTcTwinTelemetryLinkType& OldRow, const FTTcTwinTelemetryLinkType& NewRow);

    /** Delete handler on twin_telemetry_link: rebuilds the affected twin's per-twin
     *  telemetry subscription so the dropped stream is no longer queried. */
    UFUNCTION()
    void HandleTwinTelemetryLinkDeleted(const FTTcEventContext& Context, const FTTcTwinTelemetryLinkType& DeletedRow);

    /**
    * Callback handler for the successful application of a Stage 2 (full data) subscription.
    *
    * This function is the final step in the two-stage subscription process. It is
    * triggered when the server has sent the initial snapshot for all requested data tables
    * (properties, telemetry, relationships, etc.) for a specific twin.
    *
    * Its primary responsibilities are:
    * 1. Update the global `DatabaseCache` with the latest data from `Context.Db`.
    * 2. Log the successful subscription for the corresponding TwinId.
    *
    * @param Context The event context containing the database state after the full subscription.
    */
    UFUNCTION()
    void HandleFullDataSubscriptionApplied(const FTTcSubscriptionEventContext& Context);

    /**
    * Callback handler for the successful application of the global test subscription.
    *
    * This function is triggered *only* by `SubscribeToAllTablesForTesting()`. It serves
    * as the primary synchronization point for the automation test suite.
    *
    * Its responsibilities are:
    * 1. Update the global `DatabaseCache` with the comprehensive data snapshot from `Context.Db`.
    * 2. Broadcast the `OnInitialStateSynced` delegate, which signals any
    * `FWaitForDtdlTestCounter` or other latent commands that it is now safe to proceed
    * with test logic.
    *
    * @param Context The event context containing the complete database state for testing.
    */
    UFUNCTION()
    void HandleTestSubscriptionApplied(const FTTcSubscriptionEventContext& Context);
    
    /**
    * Centralized error handler for all subscription attempts (Test, Minimal, and Full Data).
    *
    * This function is bound to the `OnError` delegate of every `SubscriptionBuilder` call.
    * It is triggered when the server actively rejects a subscription (e.g., invalid query)
    * or another connection-related error occurs during the subscription process.
    *
    * Its responsibilities are:
    * 1. Use `Context.SubscriptionHandle` to identify which subscription failed (via `FindSubscriptionInfoByHandle`).
    * 2. Log the detailed error message from `Context.Error` along with the subscription info.
    * 3. Remove the failed handle from its corresponding map (`PendingMinimalSubscriptions`,
    * `ActiveFullDataSubscriptions`, or `TestSubscriptionHandle`) to prevent stalls.
    *
    * @param Context The event context containing the `SubscriptionHandle` and the `Error` string.
    */
    UFUNCTION()
    void HandleSubscriptionError(const FTTcErrorContext& Context);

    /**
    * Internal callback handler for the successful application of the global DTDL model subscription.
    *
    * This function is triggered once, immediately after the initial connection, when the
    * subscription for the model definition tables (e.g., `dtdl_property`, `dtdl_telemetry`)
    * has been successfully applied.
    *
    * Its responsibilities are:
    * 1. Update the global `DatabaseCache` with the model definition data from `Context.Db`.
    * 2. Broadcast the `OnInitialStateSynced` delegate to signal to other systems
    * (like GameMode or tests) that the cache is ready for queries and the application can proceed.
    *
    * @param Context The event context containing the database state after the global model subscription.
    */
    UFUNCTION()
    void HandleGlobalModelSubscriptionApplied(const FTTcSubscriptionEventContext& Context);

    /**
    * Internal error handler for a failed global DTDL model subscription.
    *
    * This is a critical failure state. If this handler is called, it means the
    * initial subscription for the model definition tables (e.g., `dtdl_property`)
    * was rejected by the server.
    *
    * As a result, the `DatabaseCache` will not be populated with model data, and all
    * subsequent calls to `GetModelCapabilities` will fail. This will prevent the
    * two-stage `SubscribeToTwinData` process from working.
    *
    * @param Context The event context containing the reason for the subscription failure.
    */
    UFUNCTION()
    void HandleGlobalModelSubscriptionError(const FTTcErrorContext& Context);

    /**
    * Applied/error handlers for the two tiny pre-batch subscriptions
    * (ue_project_config and the asset-binding tables), issued concurrently before
    * the global model batch. Each outcome calls PreBatchSubscriptionSettled(); the
    * batch (which drives session-ready) starts only once both settled. Twins spawn
    * at session-ready and resolve visuals ONCE, reading the Effective* settings and
    * the binding rows — un-joined, either sub could apply ~50 ms after session-ready
    * and lock every twin into local ini values or missing visuals for the session.
    * An error means the core module predates that table (deploy skew) and the batch
    * proceeds without its rows.
    */
    UFUNCTION()
    void HandleUeProjectConfigSubApplied(const FTTcSubscriptionEventContext& Context);

    UFUNCTION()
    void HandleUeProjectConfigSubError(const FTTcErrorContext& Context);

    UFUNCTION()
    void HandleBindingTablesSubApplied(const FTTcSubscriptionEventContext& Context);

    UFUNCTION()
    void HandleBindingTablesSubError(const FTTcErrorContext& Context);

    UFUNCTION()
    void HandleSavedViewSubApplied(const FTTcSubscriptionEventContext& Context);

    UFUNCTION()
    void HandleSavedViewSubError(const FTTcErrorContext& Context);

    UFUNCTION()
    void HandleBackgroundLayerSubError(const FTTcErrorContext& Context);

    /** Starts SubscribeCoreModelTables once every pre-batch subscription settled. */
    void PreBatchSubscriptionSettled();

    /** Subscribes the global model-table batch. Reached only via
     *  PreBatchSubscriptionSettled(); guarded so a stray extra callback cannot
     *  double-subscribe. */
    void SubscribeCoreModelTables();

    /** Outstanding pre-batch subscriptions, reset on every StartSubscriptions. */
    int32 PendingPreBatchSubscriptions = 0;

    /** One-shot guard for SubscribeCoreModelTables, reset on every StartSubscriptions. */
    bool bCoreModelTablesRequested = false;

    /**
    * Subscribes to relationships for all twins currently in the client cache.
    * Called after global model subscription completes to batch-load all relationships.
    * This enables features like "Show All Relationships" that need all relationship data.
    */
    void SubscribeToRelationshipsForCachedTwins();

    /**
    * Subscribes to the display-name property of EVERY twin (twin_property rows named by
    * GetDisplayNamePropertyCandidates + their primitive_property_string values, via an
    * indexed property_id join). Property data is otherwise per-actor, so twins without
    * an actor had no name to search or show. About one row pair per twin.
    */
    void SubscribeToDisplayNames();

    /**
    * Callback for successful batch relationship subscription.
    * Sets bGlobalRelationshipsSubscribed flag and broadcasts OnRelationshipsLoaded.
    */
    UFUNCTION()
    void HandleRelationshipBatchSubscriptionApplied(const FTTcSubscriptionEventContext& Context);

    /**
    * Callback for failed batch relationship subscription.
    */
    UFUNCTION()
    void HandleRelationshipBatchSubscriptionError(const FTTcErrorContext& Context);

    UFUNCTION()
    void HandleUserSubscriptionApplied(const FTTcSubscriptionEventContext& Context);

    /** Callback for successful telemetry module subscription */
    UFUNCTION()
    void HandleTelemetrySubscriptionApplied(const FTTtSubscriptionEventContext& Context);

    /** Callback for failed telemetry module subscription */
    UFUNCTION()
    void HandleTelemetrySubscriptionError(const FTTtErrorContext& Context);

    /** Handle twin_transform table insert (dynamic location update) */
    UFUNCTION()
    void HandleTwinTransformInsert(const FTTtEventContext& Context, const FTTtTwinTransformType& NewRow);

    /** Handle twin_transform table update (dynamic location update) */
    UFUNCTION()
    void HandleTwinTransformUpdate(const FTTtEventContext& Context, const FTTtTwinTransformType& OldRow, const FTTtTwinTransformType& NewRow);

    /** Route transform update to registered TwinActors that use the given stream */
    void RouteTransformUpdateToActors(const FTTtTwinTransformType& TransformData);

public:
    /** Register a TwinActor for dynamic location updates on a specific stream */
    UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Registration", meta = (Keywords = "turbotwin twin register dynamic moving transform stream"))
    void RegisterDynamicTwin(AActor* TwinActor, const FString& StreamName);

    /** Unregister a TwinActor from dynamic location updates */
    UFUNCTION(BlueprintCallable, Category = "TurboTwin|Twins|Registration", meta = (Keywords = "turbotwin twin unregister dynamic moving transform"))
    void UnregisterDynamicTwin(AActor* TwinActor);

    /** Event time (microseconds since the Unix epoch) of the newest twin_transform row routed
        for StreamName, 0 when none. OnTransformUpdated carries no event time, so a twin's
        transform playback reads it here to keep its samples on the event timeline. */
    int64 GetLatestTransformEventMicros(const FString& StreamName) const
    {
        const int64* Micros = LatestTransformEventMicros.Find(StreamName);
        return Micros ? *Micros : 0;
    }

    /**
     * @brief Fans a twin's movement-state TRANSITION out to that twin's listeners.
     *
     * Called by ATwinActor the moment its bIsTwinMoving flag flips, so the interface event rides
     * the same dispatch every other twin event uses (GetTwinUpdateListeners: the SpecificTwin
     * registry plus broadcast listeners) instead of a parallel path. Nothing polls: this is only
     * reached from the transition itself.
     *
     * The manager does not compute or filter movement state, it only routes what the actor
     * reports. No-op when TwinId is empty or no listener is registered for it.
     *
     * @param TwinId  The twin whose movement state changed.
     * @param bMoving True when the twin just started moving, false when it just stopped.
     */
    void NotifyTwinMovingChanged(const FString& TwinId, bool bMoving);

private:
    /** Registry of TwinActors subscribed to dynamic location updates, keyed by stream name */
    TMap<FString, TArray<TWeakObjectPtr<AActor>>> DynamicTwinRegistry;

    /**
    * Helper to look up TwinId from stream name using cached metadata.
    * Returns empty string if not found.
    *
    * @param StreamName The stream name to look up.
    * @return The TwinId associated with this stream, or empty if not found.
    */
    FString GetTwinIdForStream(const FString& StreamName);

    /**
    * A private helper function to query the cached DTDL definitions for a specific model.
    *
    * This function is the core of the dynamic subscription logic. It takes a DTMI,
    * queries the locally cached DTDL tables (e.g., `DtdlProperty`, `DtdlTelemetry`),
    * and determines the exact set of data tables (e.g., `primitive_property_f32`,
    * `twin_relationship_instance`) that are required to fully represent a twin
    * of this model type.
    *
    * This function *must* be called after the global model subscription is applied.
    *
    * @param Dtmi The DTDL Model ID to look up in the cache.
    * @param OutCapabilities The output struct that will be populated with the sets of required data table names.
    * @return True if the cache was queried successfully.
    */
    bool GetModelCapabilities(const FString& Dtmi, FModelCapabilities& OutCapabilities);

    /**
    * Internal recursive helper for GetModelCapabilities.
    * Handles component recursion while tracking visited DTMIs to prevent infinite loops.
    *
    * @param Dtmi The DTDL Model ID to look up.
    * @param OutCapabilities The output struct to populate.
    * @param VisitedDtmis Set of already-visited DTMIs to prevent circular references.
    * @return True if successful.
    */
    bool GetModelCapabilitiesRecursive(const FString& Dtmi, FModelCapabilities& OutCapabilities, TSet<FString>& VisitedDtmis);

    /**
    * A private helper function to retrieve human-readable context from a subscription handle.
    *
    * This is used by `HandleSubscriptionError` to map an opaque `UTTcSubscriptionHandle`
    * back to a meaningful string for logging. It iterates all known subscription
    * maps (`TestSubscriptionHandle`, `PendingMinimalSubscriptions`, `ActiveFullDataSubscriptions`)
    * to find a match.
    *
    * @param HandleToFind The subscription handle provided by the FTTcErrorContext.
    * @param OutInfo [out] Populated with a string identifying the subscription (e.g., "Test Subscription").
    * @return True if the handle was found in one of the known maps, false otherwise.
    */
    bool FindSubscriptionInfoByHandle(UTTcSubscriptionHandle* HandleToFind, FString& OutInfo);

    /**
    * A cached pointer to the central UTTcRemoteTables object, which contains the
    * local, replicated state of the database.
    *
    * This property is updated by the subscription event handlers (e.g.,
    * HandleSubscriptionApplied) and serves as the main entry point for all
    * synchronous data lookups (e.g., GetDatabaseCache()->DigitalTwin->Find(...)).
    *
    * Marked as UPROPERTY() to ensure it is correctly tracked by the garbage collector
    * and not inadvertently cleared.
    */
    UPROPERTY() 
    TObjectPtr<UTTcRemoteTables> DatabaseCache;

    UPROPERTY()
    TObjectPtr<UTTcRemoteTables> ManagementCache;

    /**
    * A cached pointer to the primary UTTcDbConnection, typically the first one established.
    *
    * This property holds the reference to the "primary" connection, which is used
    * as the default context for initiating new subscription requests (e.g.,
    * `SubscribeToTwinData`, `SubscribeToAllTablesForTesting`). This simplifies
    * logic in a multi-connection-capable environment by designating one
    * connection as the default.
    *
    * Marked as UPROPERTY() to ensure its lifetime is correctly managed by the
    * garbage collector.
    */
    UPROPERTY()
    TObjectPtr<UTTcDbConnection> PrimarySTDBConnection;

    /**
    * A cached reference to the primary telemetry database connection (Telemetry module).
    * Used for per-twin telemetry subscriptions.
    */
    UPROPERTY()
    TObjectPtr<UTTtDbConnection> PrimaryTelemetryConnection;

    /**
    * A lookup map to resolve a UTTcDbConnection object pointer back to its user-defined FString ID.
    *
    * This is essential for callbacks that provide the connection context (like FTTcEventContext)
    * but not the string ID. It allows table event handlers (e.g., HandleTwinInsert)
    * to identify which connection the event originated from, enabling correct
    * state lookup and logging in a multi-connection environment.
    *
    * Entries are added in `HandleManagerConnected` and removed in `HandleManagerDisconnected`.
    */
    UPROPERTY() 
    TMap<TObjectPtr<UTTcDbConnection>, FString> ConnectionIdLookup;

    /**
    * Tracks active Stage 1 (minimal) subscriptions, keyed by TwinId.
    *
    * When `SubscribeToTwinData` is called, a minimal subscription for the
    * 'digital_twin' row is created, and its handle is stored here. This map
    * allows `HandleMinimalTwinSubscriptionApplied` to identify which TwinId
    * corresponds to the newly arrived data and then promote it to a Stage 2
    * (full data) subscription.
    */
    UPROPERTY() 
    TMap<FString, TObjectPtr<UTTcSubscriptionHandle>> PendingMinimalSubscriptions;

    UPROPERTY()
    TObjectPtr<UTTcSubscriptionHandle> PendingUserSubscription;

    /**
    * Tracks all active Stage 2 (full data) subscription handles, keyed by TwinId.
    *
    * This map holds the handles for the final, comprehensive subscriptions that
    * query all necessary data tables (properties, telemetry, etc.) for a twin.
    * An entry is added in `HandleMinimalTwinSubscriptionApplied` after the model
    * capabilities are determined and the Stage 2 subscription is initiated.
    * This map is used by `UnsubscribeFromTwinData` for efficient handle lookup
    * and cleanup.
    */
    UPROPERTY()
    TMap<FString, TObjectPtr<UTTcSubscriptionHandle>> ActiveFullDataSubscriptions;

    /**
    * Per-twin set of table names that have been requested via
    * SubscribeToTablesForTwin / SubscribeToTableForTwin. Recorded regardless of
    * whether the underlying subscribe wire message actually went out, so the
    * reconnect path can replay them via ResubscribeAllExtraTables. Entries
    * accumulate for the lifetime of the session (no per-call unsubscribe API
    * exists yet); duplicates are de-duplicated by TSet.
    */
    TMap<FString, TSet<FString>> ExtraTablesByTwin;

    /** TwinIds waiting for table subscription to complete */
    TSet<FString> PendingTableSubscriptionTwinIds;

    UPROPERTY()
    TObjectPtr<UTTcSubscriptionHandle> ActiveUserSubscription;

    /** Active telemetry module subscription handle (for global twin_transform). Stored to allow proper unsubscription on project switch. */
    UPROPERTY()
    TObjectPtr<UTTtSubscriptionHandle> ActiveTelemetrySubscription;

    /**
    * Per-twin telemetry subscription handles, keyed by TwinId.
    * Created when SubscribeToPerTwinData is called for twins with telemetry capabilities.
    */
    UPROPERTY()
    TMap<FString, TObjectPtr<UTTtSubscriptionHandle>> ActivePerTwinTelemetrySubscriptions;

    /**
    * Per-stream transform subscription handles, keyed by StreamName.
    * Created when a TwinActor with dynamic location registers for transform updates.
    */
    UPROPERTY()
    TMap<FString, TObjectPtr<UTTtSubscriptionHandle>> ActiveTransformStreamSubscriptions;

    /**
    * Per-stream telemetry subscription handles, keyed by StreamName. Populated
    * by SubscribeToTelemetryStreamByName so any stream that appears in
    * twin_telemetry_link is queried regardless of the owning twin's DTDL
    * telemetry capabilities. Complements ActivePerTwinTelemetrySubscriptions
    * (which is keyed by twin_id and only fires when the model declares
    * Telemetry).
    */
    UPROPERTY()
    TMap<FString, TObjectPtr<UTTtSubscriptionHandle>> ActiveStreamSubscriptions;

    /**
    * Per-twin telemetry link subscription handles, keyed by TwinId.
    * Created when SubscribeToTelemetryLinksForTwin is called.
    */
    UPROPERTY()
    TMap<FString, TObjectPtr<UTTcSubscriptionHandle>> ActiveTelemetryLinkSubscriptions;

    /**
    * Twin IDs pending telemetry subscription after their link data arrives.
    * Used by HandleTelemetryLinkSubscriptionApplied to know which twins to subscribe.
    */
    TSet<FString> PendingTelemetryLinkTwinIds;

    /**
    * Required telemetry tables remembered per twin so deferred retries and
    * link-update / link-delete rebuilds don't have to recompute model
    * capabilities. Populated on every SubscribeToPerTwinTelemetry call,
    * cleared in UnsubscribeFromTwinData.
    */
    TMap<FString, TSet<FString>> RequiredTablesByTwin;

    /**
    * A pointer to the active subscription handle used exclusively by the automation test suite.
    *
    * This property stores the handle returned by `SubscribeToAllTablesForTesting()`,
    * ensuring the global test subscription is kept alive and not garbage collected
    * for the duration of the test. It is used by `UnsubscribeForTesting()` to
    * terminate the subscription during test teardown.
    *
    * Marked as UPROPERTY() to ensure correct garbage collection and lifetime management.
    */
    UPROPERTY() 
    TObjectPtr<UTTcSubscriptionHandle> TestSubscriptionHandle; // Test handle

    /**
    * Persistent delegate instances for handling asynchronous subscription callbacks.
    *
    * These are bound to their respective UFUNCTION handlers (e.g.,
    * `HandleMinimalTwinSubscriptionApplied`, `HandleFullDataSubscriptionApplied`)
    * one time in the `Initialize` function using `BindUFunction`.
    *
    * When initiating an asynchronous subscription, we pass these pre-bound member
    * delegates to the `SubscriptionBuilder`. This pattern is essential to manage
    * object lifetimes, ensuring the delegate object itself is not garbage collected
    * before the asynchronous `OnApplied` or `OnError` callback is invoked.
    */
    FTTcOnSubscriptionApplied MinimalSubscriptionAppliedDelegate;
    FTTcOnSubscriptionApplied FullDataSubscriptionAppliedDelegate;
    FTTcOnSubscriptionApplied TestSubscriptionAppliedDelegate;
    FTTcOnSubscriptionError SubscriptionErrorDelegate;
    FTTcOnSubscriptionApplied UserSubscriptionAppliedDelegate;

    /**
    * A cached pointer to the global USTDBConnectionManager subsystem.
    *
    * This pointer is obtained during `Initialize` and held for the lifetime of this
    * object to avoid repeated GEngine lookups. It is used to bind to connection
    * events (`OnConnected`, `OnDisconnected`) and to initiate new connections
    * for tests.
    *
    * Marked as UPROPERTY() to ensure correct garbage collection handling.
    */
    UPROPERTY()
    USTDBConnectionManager* ConnectionManager;

    /**
    * A flag to ensure that delegates on singleton helper objects (e.g., PropertyEventHandler)
    * are only bound once per application lifecycle.
    *
    * This is used in `HandleManagerConnected` to prevent `AddDynamic` from being
    * called on already-bound delegates when reconnecting (e.g., stopping and
    * starting PIE). It is set to `true` after the first successful binding and
    * reset to `false` in `HandleManagerDisconnected` to allow the next
    * connection to bind cleanly.
    */
    bool bHelperDelegatesBound = false;

    /**
    * Tracks whether the global relationship subscription has been applied.
    * When true, per-twin subscriptions will skip relationship queries since
    * all relationships are already in the cache from the batch subscription.
    */
    bool bGlobalRelationshipsSubscribed = false;

    /** Tracks whether telemetry table event handlers have been bound.
     * Prevents duplicate AddDynamic when multiple telemetry subscriptions
     * share the HandleTelemetrySubscriptionApplied callback. */
    bool bTelemetryHandlersBound = false;

    /** Stores the telemetry RemoteTables that handlers are currently bound to.
     * Used to properly unbind when creating new subscriptions between PIE sessions. */
    UPROPERTY()
    TObjectPtr<UTTtRemoteTables> BoundTelemetryRemoteTables = nullptr;

    /** Stores the TwinTransform table proxy that handlers are bound to.
     * This can change independently of RemoteTables when subscriptions are recreated. */
    UPROPERTY()
    TObjectPtr<UTTtTwinTransformTable> BoundTwinTransformTable = nullptr;

    /** Tracks whether telemetry link streams have been subscribed.
     * Prevents duplicate subscriptions when callback is fired multiple times. */
    bool bTelemetryLinksProcessed = false;

    /** Set when the telemetry SOCKET is replaced (UpdateConnectionHandler repoints
        PrimaryTelemetryConnection). ResubscribeAllTelemetry only replays when this is set:
        on a core-only drop the telemetry socket — and every server-side subscription on
        it — survives, and replaying onto it duplicates all query sets and floods the
        connection (observed to silence server delivery entirely; frozen trucks). */
    bool bTelemetryConnectionReplaced = false;

    /** Stream names each ACTIVE per-twin telemetry subscription currently covers.
        Mirror of ActivePerTwinTelemetrySubscriptions (telemetry-socket state — not touched
        by ClearConnectionScopedState). Lets HandleTwinTelemetryLinkInserted ignore link
        rows RE-DELIVERED by a core re-sync instead of firing an unsubscribe+resubscribe
        cycle per row (754 in ~300ms observed). */
    TMap<FString, TSet<FString>> SubscribedStreamsByTwin;

    /** DEBUG — running count of twin_transform insert/update events received. Printed by
        TurboTwin.DumpSubscriptionState. Dump before/after a reconnect: a zero delta while
        the simulator is streaming means transform DELIVERY died (the per-row logs are
        Verbose, so nothing else at Log level can show this). */
    uint64 TransformEventsReceived = 0;

    /** DEBUG — running count of actor notifications dispatched from transform events
        (DynamicTwinRegistry hits). Received > 0 with Routed == 0 pins the failure between
        the table event and the registry lookup. */
    uint64 TransformEventsRouted = 0;

    /** Event time of the newest routed twin_transform row per stream name (GetLatestTransformEventMicros). */
    TMap<FString, int64> LatestTransformEventMicros;

    /** Tracks which connection the helper delegates are bound to. Used to detect database switches. */
    FString BoundConnectionName;

    UPROPERTY()
    TObjectPtr<UTTcDbConnection> STDBManagementConnection;

};