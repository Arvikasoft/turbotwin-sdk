// Copyright 2026 Arvikasoft.
//
// The listener contract is additive-only: new events and entry points are added, existing
// ones never change shape.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Types/Builtins.h"  // For FSpacetimeDBTimestamp and FSpacetimeDBTimeDuration
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTcDigitalTwinTable.g.h"
#include "ModuleBindings/Types/TTcDtdlInterfaceType.g.h"
#include "ModuleBindings/Types/TTcComplexValueType.g.h"
#include "ModuleBindings/Types/TTcTwinRelationshipInstanceType.g.h"
#include "ModuleBindings/Types/TTcTurboTwinMetadataType.g.h"
#include "TurboTwinListener.generated.h"

/**
 * Defines what kind of updates a listener wants to receive.
 * Used by the unified listener system to route events efficiently.
 */
UENUM(BlueprintType)
enum class ETwinSubscriptionScope : uint8
{
	/** Receive updates only for a specific TwinId (default). Requires GetSubscriptionFilter() to return the TwinId. */
	SpecificTwin,

	/** Receive updates for ALL twins (broadcast). Used for twin lists, dashboards, spawners. */
	AllTwins,

	/** Receive updates only for a specific Model (DTMI). Requires GetSubscriptionFilter() to return the DTMI. */
	SpecificModel,

	/** Receive updates for ALL models (broadcast). Used for model browsers, ontology viewers. */
	AllModels,

	/** Receive updates for all twins OF a specific model type. Requires GetSubscriptionFilter() to return the DTMI. */
	TwinsByModelType
};

UINTERFACE(MinimalAPI, Blueprintable, meta=(DisplayName="TurboTwin Listener"))
class UTurboTwinListener : public UInterface
{
	GENERATED_BODY()
};

/**
 * @brief The contract an actor, widget, or plain UObject implements to receive live TurboTwin data.
 *
 * Implement this interface (in C++ or Blueprint), register the object with
 * USTDBSubscriptionManager (RegisterTwinActor / RegisterWidget / RegisterToTwin), and the
 * manager routes property, telemetry, transform, relationship, metadata, and model events
 * to the typed callbacks below according to GetSubscriptionScope() / GetSubscriptionFilter().
 *
 * Evolution rule: this interface is ADDITIVE-ONLY. New callbacks may be added (they default
 * to a no-op, so existing implementers are unaffected), existing signatures are never changed
 * or removed, and anything that must go away is deprecated first with UE_DEPRECATED plus
 * meta=(DeprecatedFunction) (precedent: the legacy model callbacks at the bottom of this file).
 * The reason is cooked content: payload Blueprints shipped inside customer asset paks bind
 * these signatures and cannot be recompiled by us.
 *
 * Two asymmetries worth knowing:
 * - Property and complex-property callbacks carry TwinId as their FIRST parameter so broadcast
 *   listeners (AllTwins, TwinsByModelType) can tell twins apart. Telemetry callbacks do NOT;
 *   they are only unambiguous under SpecificTwin scope. Their Name parameter is the SHORT
 *   telemetry name from the twin's link row ("speed_kmh"), never the twin-prefixed stream
 *   name ("TRK_..._speed_kmh") — match on the short name (legacy links
 *   without a short name fall back to the stream name).
 * - Types Blueprint cannot express (int8/int16/uint8/uint16/uint32/uint64/TArray<uint8>) are
 *   plain C++ virtuals rather than BlueprintNativeEvents, and are invoked through a direct
 *   Cast<ITurboTwinListener>() call instead of the generated Execute_ wrapper.
 *
 * Naming history: this interface was once named ISTDBTwin/USTDBTwin. The
 * Handle{Type}PropertyUpdate callback family became On{Type}PropertyChanged in the same pass,
 * and GetTwinIdEx became GetListenerTwinId. CoreRedirects in
 * Plugins/TurboTwin/Config/DefaultTurboTwin.ini keep existing Blueprint assets bound.
 * GetListenerTwinId carries the "Listener" qualifier because the plain name GetTwinId was
 * already taken by ATwinActor's BlueprintCallable accessor and UHT forbids UFUNCTION overloads.
 */
class STDBINTEGRATION_API ITurboTwinListener
{
	GENERATED_BODY()

public:
	//~ Begin Identity Methods

	/**
	 * Returns the unique ID for this twin.
	 * Override in classes that represent a specific twin (e.g., ATwinActor).
	 * C++ only: not reflected, so Blueprint implementers cannot supply it. Blueprint listeners
	 * that need a per-twin filter register through the external-filter registration API instead.
	 * @return The TwinId, or empty string if not applicable.
	 */
	virtual FString GetListenerTwinId() const { return TEXT(""); }

	/**
	 * Returns the subscription scope for this listener.
	 * Override to change from default SpecificTwin behavior.
	 *
	 * @return The scope determining what updates this listener receives.
	 */
	virtual ETwinSubscriptionScope GetSubscriptionScope() const { return ETwinSubscriptionScope::SpecificTwin; }

	/**
	 * Returns the filter value based on subscription scope.
	 * - SpecificTwin: Return the TwinId
	 * - AllTwins: Return empty string (no filter)
	 * - SpecificModel: Return the DTMI
	 * - AllModels: Return empty string (no filter)
	 * - TwinsByModelType: Return the DTMI to filter by
	 *
	 * Default implementation returns GetListenerTwinId() for backward compatibility.
	 *
	 * @return The filter string (TwinId, DTMI, or empty based on scope).
	 */
	virtual FString GetSubscriptionFilter() const { return GetListenerTwinId(); }

	//~ End Identity Methods

	//~ Begin Model Lifecycle Callbacks (for broadcast listeners)

	/** Called when a new model is inserted. Broadcast listeners receive this for all models. */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Models", meta = (Keywords = "turbotwin twin listener model dtmi inserted added"))
	void OnModelInserted(const FString& Dtmi, const FTTcDtdlInterfaceType& ModelData);

	/** Called when a model is updated. Broadcast listeners receive this for all models. */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Models", meta = (Keywords = "turbotwin twin listener model dtmi updated changed"))
	void OnModelUpdated(const FString& Dtmi, const FTTcDtdlInterfaceType& OldData, const FTTcDtdlInterfaceType& NewData);

	/** Called when a model is deleted. Broadcast listeners receive this for all models. */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Models", meta = (Keywords = "turbotwin twin listener model dtmi deleted removed"))
	void OnModelDeleted(const FString& Dtmi, const FTTcDtdlInterfaceType& ModelData);

	//~ End Model Lifecycle Callbacks

	/** Called when a drag-and-drop twin placement is cancelled before it was saved. */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Twins", meta = (Keywords = "turbotwin twin listener drag drop cancelled"))
	void OnTwinDragCancelled(const FTTcDtdlInterfaceType& ModelData);

	//~ Begin Twin Lifecycle Callbacks (for broadcast listeners)

	/** Called when a new twin is inserted. Broadcast listeners receive this for all twins. */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Twins", meta = (Keywords = "turbotwin twin listener inserted added spawned"))
	void OnTwinInserted(const FString& TwinId, const FTTcDigitalTwinType& TwinData);

	/** Called when a twin is updated. */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Twins", meta = (Keywords = "turbotwin twin listener updated changed"))
	void OnTwinDataUpdated(const FTTcDigitalTwinType& TwinData);

	/** Called when a twin is deleted. */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Twins", meta = (Keywords = "turbotwin twin listener deleted removed destroyed"))
	void OnTwinDataDeleted(const FTTcDigitalTwinType& OldData);

	//~ End Twin Lifecycle Callbacks

	//~ Begin Property Lifecycle Callbacks

	/** Called when a new property is inserted for this twin. */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property inserted added"))
	void OnTwinPropertyInserted(const FString& PropertyName, const FTTcSchemaValueType& SchemaType);

	/** Called when a property is deleted from this twin. */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property deleted removed"))
	void OnTwinPropertyDeleted(const FString& TwinId, const FString& PropertyName);

	//~ End Property Lifecycle Callbacks

	//~ Begin Primitive Property Interface
	// All property callbacks include TwinId as first parameter to support broadcast listeners
	// (e.g., RegisterToTwinsByModel where a single listener receives updates for multiple twins)

	/** Called when a String property is updated */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property changed string text"))
	void OnStringPropertyChanged(const FString& TwinId, FName PropertyName, const FString& NewValue);

	/** Called when a Double property is updated */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property changed double number"))
	void OnDoublePropertyChanged(const FString& TwinId, FName PropertyName, double NewValue);

	/** Called when a Bool property is updated */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property changed bool boolean flag"))
	void OnBoolPropertyChanged(const FString& TwinId, FName PropertyName, bool NewValue);

	/** Called when an Integer (int32) property is updated */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property changed integer int number"))
	void OnIntegerPropertyChanged(const FString& TwinId, FName PropertyName, int32 NewValue);

	/** Called when a Float property is updated */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property changed float number"))
	void OnFloatPropertyChanged(const FString& TwinId, FName PropertyName, float NewValue);

	/** Called when a Long (int64) property is updated */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property changed long int64 number"))
	void OnLongPropertyChanged(const FString& TwinId, FName PropertyName, int64 NewValue);

	//~ Begin Non-Blueprint handlers (types not supported by Blueprint)
	/** Called when a Short (int16) property is updated. Override in C++. */
	virtual void OnShortPropertyChanged(const FString& TwinId, FName PropertyName, int16 NewValue) {}

	/** Called when a Byte (int8) property is updated. Override in C++. */
	virtual void OnBytePropertyChanged(const FString& TwinId, FName PropertyName, int8 NewValue) {}

	/** Called when a Bytes (TArray<uint8>) property is updated. Override in C++. */
	virtual void OnBytesPropertyChanged(const FString& TwinId, FName PropertyName, const TArray<uint8>& NewValue) {}

	/** Called when an UnsignedInteger (uint32) property is updated. Override in C++. */
	virtual void OnUnsignedIntegerPropertyChanged(const FString& TwinId, FName PropertyName, uint32 NewValue) {}

	/** Called when an UnsignedLong (uint64) property is updated. Override in C++. */
	virtual void OnUnsignedLongPropertyChanged(const FString& TwinId, FName PropertyName, uint64 NewValue) {}

	/** Called when an UnsignedShort (uint16) property is updated. Override in C++. */
	virtual void OnUnsignedShortPropertyChanged(const FString& TwinId, FName PropertyName, uint16 NewValue) {}

	/** Called when an UnsignedByte (uint8) property is updated. Override in C++. */
	virtual void OnUnsignedBytePropertyChanged(const FString& TwinId, FName PropertyName, uint8 NewValue) {}
	//~ End Non-Blueprint handlers

	/** Called when a Date property is updated */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property changed date"))
	void OnDatePropertyChanged(const FString& TwinId, FName PropertyName, const FString& NewValue);

	/** Called when a DateTime property is updated */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property changed datetime timestamp"))
	void OnDateTimePropertyChanged(const FString& TwinId, FName PropertyName, const FSpacetimeDBTimestamp& NewValue);

	/** Called when a Time property is updated */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property changed time"))
	void OnTimePropertyChanged(const FString& TwinId, FName PropertyName, const FString& NewValue);

	/** Called when a Duration property is updated */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property changed duration"))
	void OnDurationPropertyChanged(const FString& TwinId, FName PropertyName, const FString& NewValue);

	/** Called when a Decimal property is updated */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property changed decimal number"))
	void OnDecimalPropertyChanged(const FString& TwinId, FName PropertyName, const FString& NewValue);

	/** Called when a UUID property is updated */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property changed uuid guid id"))
	void OnUuidPropertyChanged(const FString& TwinId, FName PropertyName, const FString& NewValue);
	//~ End Primitive Property Interface

	//~ Begin Legacy Model Callbacks (DEPRECATED - use OnModelInserted/OnModelUpdated/OnModelDeleted with Dtmi parameter instead)

	UE_DEPRECATED(5.6, "Use OnModelInserted with Dtmi parameter instead")
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Models", meta=(DeprecatedFunction, DeprecationMessage="Use OnModelInserted instead"))
	void OnModelAddedLegacy(const FTTcDtdlInterfaceType& ModelData);

	UE_DEPRECATED(5.6, "Use OnModelUpdated with Dtmi parameter instead")
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Models", meta=(DeprecatedFunction, DeprecationMessage="Use OnModelUpdated instead"))
	void OnModelUpdatedLegacy(const FTTcDtdlInterfaceType& OldData, const FTTcDtdlInterfaceType& NewData);

	UE_DEPRECATED(5.6, "Use OnModelDeleted with Dtmi parameter instead")
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Models", meta=(DeprecatedFunction, DeprecationMessage="Use OnModelDeleted instead"))
	void OnModelDeletedLegacy(const FTTcDtdlInterfaceType& ModelData);

	//~ End Legacy Model Callbacks

	//~ Begin Telemetry Interface
	// NOTE: telemetry callbacks do NOT carry TwinId (unlike the property callbacks above).
	// They are unambiguous only under SpecificTwin scope. Telemetry is a stream, not state,
	// so there is nothing for the manager to replay on late registration either.

	/** Called when double telemetry data is received for this twin */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Telemetry", meta = (Keywords = "turbotwin twin listener telemetry double number received"))
	void OnTelemetryDoubleReceived(const FString& TelemetryName, double Value, const FSpacetimeDBTimestamp& EventTime);

	/** Called when float telemetry data is received for this twin */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Telemetry", meta = (Keywords = "turbotwin twin listener telemetry float number received"))
	void OnTelemetryFloatReceived(const FString& TelemetryName, float Value, const FSpacetimeDBTimestamp& EventTime);

	/** Called when integer (int32) telemetry data is received for this twin */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Telemetry", meta = (Keywords = "turbotwin twin listener telemetry integer int received"))
	void OnTelemetryIntegerReceived(const FString& TelemetryName, int32 Value, const FSpacetimeDBTimestamp& EventTime);

	/** Called when long (int64) telemetry data is received for this twin */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Telemetry", meta = (Keywords = "turbotwin twin listener telemetry long int64 received"))
	void OnTelemetryLongReceived(const FString& TelemetryName, int64 Value, const FSpacetimeDBTimestamp& EventTime);

	/** Called when string telemetry data is received for this twin */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Telemetry", meta = (Keywords = "turbotwin twin listener telemetry string text received"))
	void OnTelemetryStringReceived(const FString& TelemetryName, const FString& Value, const FSpacetimeDBTimestamp& EventTime);

	/** Called when boolean telemetry data is received for this twin */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Telemetry", meta = (Keywords = "turbotwin twin listener telemetry bool boolean received"))
	void OnTelemetryBoolReceived(const FString& TelemetryName, bool Value, const FSpacetimeDBTimestamp& EventTime);

	//~ Begin Non-Blueprint telemetry handlers (types not supported by Blueprint)
	/** Called when short (int16) telemetry data is received. Override in C++. */
	virtual void OnTelemetryShortReceived(const FString& TelemetryName, int16 Value, const FSpacetimeDBTimestamp& EventTime) {}

	/** Called when byte (int8) telemetry data is received. Override in C++. */
	virtual void OnTelemetryByteReceived(const FString& TelemetryName, int8 Value, const FSpacetimeDBTimestamp& EventTime) {}

	/** Called when bytes (TArray<uint8>) telemetry data is received. Override in C++. */
	virtual void OnTelemetryBytesReceived(const FString& TelemetryName, const TArray<uint8>& Value, const FSpacetimeDBTimestamp& EventTime) {}

	/** Called when unsigned byte (uint8) telemetry data is received. Override in C++. */
	virtual void OnTelemetryUnsignedByteReceived(const FString& TelemetryName, uint8 Value, const FSpacetimeDBTimestamp& EventTime) {}

	/** Called when unsigned short (uint16) telemetry data is received. Override in C++. */
	virtual void OnTelemetryUnsignedShortReceived(const FString& TelemetryName, uint16 Value, const FSpacetimeDBTimestamp& EventTime) {}

	/** Called when unsigned integer (uint32) telemetry data is received. Override in C++. */
	virtual void OnTelemetryUnsignedIntegerReceived(const FString& TelemetryName, uint32 Value, const FSpacetimeDBTimestamp& EventTime) {}

	/** Called when unsigned long (uint64) telemetry data is received. Override in C++. */
	virtual void OnTelemetryUnsignedLongReceived(const FString& TelemetryName, uint64 Value, const FSpacetimeDBTimestamp& EventTime) {}
	//~ End Non-Blueprint telemetry handlers

	/** Called when date telemetry data is received for this twin */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Telemetry", meta = (Keywords = "turbotwin twin listener telemetry date received"))
	void OnTelemetryDateReceived(const FString& TelemetryName, const FSpacetimeDBTimestamp& Value, const FSpacetimeDBTimestamp& EventTime);

	/** Called when datetime telemetry data is received for this twin */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Telemetry", meta = (Keywords = "turbotwin twin listener telemetry datetime timestamp received"))
	void OnTelemetryDateTimeReceived(const FString& TelemetryName, const FSpacetimeDBTimestamp& Value, const FSpacetimeDBTimestamp& EventTime);

	/** Called when time telemetry data is received for this twin */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Telemetry", meta = (Keywords = "turbotwin twin listener telemetry time received"))
	void OnTelemetryTimeReceived(const FString& TelemetryName, const FSpacetimeDBTimestamp& Value, const FSpacetimeDBTimestamp& EventTime);

	/** Called when duration telemetry data is received for this twin */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Telemetry", meta = (Keywords = "turbotwin twin listener telemetry duration received"))
	void OnTelemetryDurationReceived(const FString& TelemetryName, const FSpacetimeDBTimeDuration& Value, const FSpacetimeDBTimestamp& EventTime);

	/** Called when decimal telemetry data is received for this twin */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Telemetry", meta = (Keywords = "turbotwin twin listener telemetry decimal number received"))
	void OnTelemetryDecimalReceived(const FString& TelemetryName, const FString& Value, const FSpacetimeDBTimestamp& EventTime);

	/** Called when UUID telemetry data is received for this twin */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Telemetry", meta = (Keywords = "turbotwin twin listener telemetry uuid guid received"))
	void OnTelemetryUuidReceived(const FString& TelemetryName, const FString& Value, const FSpacetimeDBTimestamp& EventTime);
	//~ End Telemetry Interface

	//~ Begin Transform Interface
	/** Called when transform (location/rotation) data is received for this twin */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Transform", meta = (Keywords = "turbotwin twin listener transform location position rotation moved"))
	void OnTransformUpdated(const FString& TwinId, double Latitude, double Longitude, double Elevation, float Roll, float Pitch, float Yaw);
	//~ End Transform Interface

	//~ Begin Complex Property Interface
	// All complex property callbacks include TwinId as first parameter to support broadcast listeners
	// (e.g., RegisterToTwinsByModel where a single listener receives updates for multiple twins)

	/** Called when an Array property is received */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property complex array received"))
	void OnComplexPropertyArrayReceived(const FString& TwinId, FName PropertyName, const FTTcArrayValueType& Value);

	/** Called when an Enum property is received */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property complex enum received"))
	void OnComplexPropertyEnumReceived(const FString& TwinId, FName PropertyName, const FTTcEnumValueType& Value);

	/** Called when a Map property is received */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property complex map dictionary received"))
	void OnComplexPropertyMapReceived(const FString& TwinId, FName PropertyName, const FTTcMapValueType& Value);

	/** Called when an Object property is received */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property complex object struct received"))
	void OnComplexPropertyObjectReceived(const FString& TwinId, FName PropertyName, const FTTcObjectValueType& Value);

	/** Called when a Geospatial property is received */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property complex geospatial geo location received"))
	void OnComplexPropertyGeospatialReceived(const FString& TwinId, FName PropertyName, const FTTcGeospatialValueType& Value);

	/** Called when a ScaledDecimal property is received */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Properties", meta = (Keywords = "turbotwin twin listener property complex scaled decimal received"))
	void OnComplexPropertyScaledDecimalReceived(const FString& TwinId, FName PropertyName, const FTTcScaledDecimalValueType& Value);
	//~ End Complex Property Interface

	//~ Begin Relationship Lifecycle Callbacks
	// Relationship callbacks include TwinId (source twin) to support broadcast listeners

	/** Called when a new relationship instance is created from this twin. */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Relationships", meta = (Keywords = "turbotwin twin listener relationship inserted added linked"))
	void OnRelationshipInserted(const FString& TwinId, const FTTcTwinRelationshipInstanceType& RelationshipData);

	/** Called when a relationship instance is updated. */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Relationships", meta = (Keywords = "turbotwin twin listener relationship updated changed"))
	void OnRelationshipUpdated(const FString& TwinId, const FTTcTwinRelationshipInstanceType& OldData, const FTTcTwinRelationshipInstanceType& NewData);

	/** Called when a relationship instance is deleted. */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Relationships", meta = (Keywords = "turbotwin twin listener relationship deleted removed unlinked"))
	void OnRelationshipDeleted(const FString& TwinId, const FTTcTwinRelationshipInstanceType& RelationshipData);

	//~ End Relationship Lifecycle Callbacks

	//~ Begin Metadata Lifecycle Callbacks
	// Metadata callbacks include TwinId to support broadcast listeners

	/** Called when metadata is created for this twin. */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Metadata", meta = (Keywords = "turbotwin twin listener metadata inserted added"))
	void OnMetadataInserted(const FString& TwinId, const FTTcTurboTwinMetadataType& MetadataData);

	/** Called when metadata is updated for this twin. */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Metadata", meta = (Keywords = "turbotwin twin listener metadata updated changed"))
	void OnMetadataUpdated(const FString& TwinId, const FTTcTurboTwinMetadataType& OldData, const FTTcTurboTwinMetadataType& NewData);

	/** Called when metadata is deleted for this twin. */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Metadata", meta = (Keywords = "turbotwin twin listener metadata deleted removed"))
	void OnMetadataDeleted(const FString& TwinId, const FTTcTurboTwinMetadataType& MetadataData);

	//~ End Metadata Lifecycle Callbacks

	//~ Begin Movement State Callbacks

	/**
	 * @brief Called when the twin starts moving or stops moving.
	 *
	 * Appended last, per the additive-only rule above.
	 *
	 * Fires only on TRANSITIONS of the twin's movement state, never per frame. The source is
	 * ATwinActor's existing hysteresis flag (held for roughly 1.5 transform-update intervals so it
	 * does not flicker false between telemetry updates), so this is the event to use for start/stop
	 * state logic: motion badges, idle particles, engine sound, all without a Tick.
	 *
	 * There is deliberately no continuous velocity event. Consumers that animate against speed
	 * (wheel spin, tread scroll) poll ATwinActor::GetTwinVelocity from their own Tick instead.
	 *
	 * Carries no TwinId, so like the other TwinId-less callbacks it is dispatched to SpecificTwin
	 * listeners only, never to broadcast (AllTwins / by-model-type) listeners.
	 *
	 * @param bMoving True when the twin just started moving, false when it just stopped.
	 */
	UFUNCTION(BlueprintNativeEvent, Category = "TurboTwin|Listener|Transform", meta = (DisplayName = "On Twin Moving Changed", Keywords = "turbotwin twin listener moving stopped started motion velocity speed"))
	void OnTwinMovingChanged(bool bMoving);

	//~ End Movement State Callbacks
};

/**
 * @brief Deprecated spelling of ITurboTwinListener, kept for one release.
 *
 * Courtesy alias for downstream C++ that has not been updated yet. It only works in plain
 * C++ contexts: it cannot be used as a base class in a UCLASS that UnrealHeaderTool parses,
 * and there is no alias for the old USTDBTwin UInterface (UHT resolves that by real name),
 * so Cast<>/ImplementsInterface() call sites must be updated for real. Existing Blueprint
 * assets are covered by the CoreRedirects in Plugins/TurboTwin/Config/DefaultTurboTwin.ini.
 */
using ISTDBTwin UE_DEPRECATED(5.8, "ISTDBTwin has been renamed to ITurboTwinListener (and USTDBTwin to UTurboTwinListener).") = ITurboTwinListener;
