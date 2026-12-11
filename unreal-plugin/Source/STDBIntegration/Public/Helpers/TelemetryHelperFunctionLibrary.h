// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ModuleBindings/Types/TTcTwinTelemetryLinkType.g.h"
#include "ModuleBindings/Types/TTtTwinTransformType.g.h"
#include "ModuleBindings/Types/TTtPrimitiveTelemetryDoubleType.g.h"
#include "ModuleBindings/Types/TTtPrimitiveTelemetryIntegerType.g.h"
#include "ModuleBindings/Types/TTtPrimitiveTelemetryBoolType.g.h"
#include "ModuleBindings/Types/TTtPrimitiveTelemetryStringType.g.h"
#include "ModuleBindings/Types/TTtComplexTelemetryType.g.h"
#include "ModuleBindings/Types/TTcPrimitiveSchemaTypeType.g.h"
#include "Helpers/HelperTypes.h"
#include "Helpers/STDBHelperUtilities.h"
#include "Helpers/TelemetryHistoryRequest.h"
#include "Helpers/TransformHistoryRequest.h"
#include "StructsEnums/STDBTypeHolder.h"
#include "TelemetryHelperFunctionLibrary.generated.h"


/**
 * Blueprint function library for telemetry stream queries.
 *
 * Provides read-only helper functions for querying telemetry data:
 * - Stream link queries (TwinTelemetryLink)
 * - Stream type detection across 20 telemetry tables
 * - Value retrieval with type-specific fast paths
 * - Location stream helpers (TwinTransform)
 */
UCLASS()
class STDBINTEGRATION_API UTelemetryHelperFunctionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// ============================================================================
	// Category 1: Stream Link Queries
	// ============================================================================

	/**
	 * Get all telemetry links for a twin.
	 *
	 * @param TwinId The twin ID to query
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return Array of telemetry links for the twin
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Links")
	static TArray<FTTcTwinTelemetryLinkType> GetTelemetryLinksForTwin(
		const FString& TwinId,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get the twin ID that owns a stream.
	 *
	 * @param StreamName The stream name to look up
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return The TwinId that owns the stream, or empty string if not found
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Links")
	static FString GetStreamOwnerTwin(
		const FString& StreamName,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get the telemetry name for a stream.
	 *
	 * @param StreamName The stream name to look up
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return The TelemetryName from the link, or empty string if not found
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Links")
	static FString GetTelemetryNameForStream(
		const FString& StreamName,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Check if a telemetry is linked to a twin.
	 *
	 * @param TwinId The twin ID to check
	 * @param TelemetryName The telemetry name to look for
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return True if the telemetry is linked to the twin
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Links")
	static bool IsTelemetryLinkedToTwin(
		const FString& TwinId,
		const FString& TelemetryName,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get all stream names linked to a twin.
	 *
	 * @param TwinId The twin ID to query
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return Array of stream names for the twin
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Links")
	static TArray<FString> GetAllLinkedStreamNames(
		const FString& TwinId,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Category 2: Stream Type Detection
	// ============================================================================

	/**
	 * Detect the type of a telemetry stream.
	 *
	 * @param StreamName The stream name to check
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return The stream type (Location, Complex, Primitive, or None)
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Types")
	static ETelemetryStreamType GetTelemetryStreamType(
		const FString& StreamName,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Check if a stream is a location stream (TwinTransform).
	 *
	 * @param StreamName The stream name to check
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return True if the stream is in the TwinTransform table
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Types")
	static bool IsLocationStream(
		const FString& StreamName,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Check if a stream is complex telemetry.
	 *
	 * @param StreamName The stream name to check
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return True if the stream is in the ComplexTelemetry table
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Types")
	static bool IsComplexTelemetry(
		const FString& StreamName,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Check if a stream is any primitive telemetry type.
	 *
	 * @param StreamName The stream name to check
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return True if the stream is in any primitive telemetry table
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Types")
	static bool IsPrimitiveTelemetry(
		const FString& StreamName,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get the specific primitive telemetry type for a stream.
	 *
	 * @param StreamName The stream name to check
	 * @param bSuccess Output: true if the stream is a primitive telemetry type
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return The primitive schema type (only valid if bSuccess is true)
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Types")
	static ETTcPrimitiveSchemaTypeType GetPrimitiveTelemetryType(
		const FString& StreamName,
		bool& bSuccess,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Category 3: Value Retrieval
	// ============================================================================

	/**
	 * Get the telemetry value as a string (universal conversion).
	 *
	 * @param StreamName The stream name to query
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return The value as a string, or empty string if not found
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Values")
	static FString GetTelemetryValueAsString(
		const FString& StreamName,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get a double telemetry value (type-specific fast path).
	 *
	 * @param StreamName The stream name to query
	 * @param bSuccess Output: true if the value was found
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return The double value, or 0.0 if not found
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Values")
	static double GetTelemetryValueDouble(
		const FString& StreamName,
		bool& bSuccess,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get an integer telemetry value (type-specific fast path).
	 *
	 * @param StreamName The stream name to query
	 * @param bSuccess Output: true if the value was found
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return The integer value, or 0 if not found
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Values")
	static int32 GetTelemetryValueInteger(
		const FString& StreamName,
		bool& bSuccess,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get a boolean telemetry value (type-specific fast path).
	 *
	 * @param StreamName The stream name to query
	 * @param bSuccess Output: true if the value was found
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return The boolean value, or false if not found
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Values")
	static bool GetTelemetryValueBool(
		const FString& StreamName,
		bool& bSuccess,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get the latest event time for a stream.
	 *
	 * @param StreamName The stream name to query
	 * @param bSuccess Output: true if the stream was found
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return The event time as FDateTime
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Values")
	static FDateTime GetLatestTelemetryEventTime(
		const FString& StreamName,
		bool& bSuccess,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Category 4: Stream Metadata
	// ============================================================================

	/**
	 * Check if a stream exists in any telemetry table.
	 *
	 * @param StreamName The stream name to check
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return True if the stream exists
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Metadata")
	static bool StreamExists(
		const FString& StreamName,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get the description field for a stream.
	 *
	 * @param StreamName The stream name to query
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return The description, or empty string if not found
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Metadata")
	static FString GetStreamDescription(
		const FString& StreamName,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get statistics about stream counts per telemetry type.
	 *
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return Map of type name to count
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Metadata")
	static TMap<FString, int32> GetStreamStatistics(
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Category 5: Bulk Operations
	// ============================================================================

	/**
	 * Get all telemetry values for a twin as a map of stream name to string value.
	 *
	 * @param TwinId The twin ID to query
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return Map of StreamName to value as string
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Bulk")
	static TMap<FString, FString> GetAllTelemetriesForTwin(
		const FString& TwinId,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get a snapshot of multiple stream values.
	 *
	 * @param StreamNames Array of stream names to query
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return Map of StreamName to value as string
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Bulk")
	static TMap<FString, FString> GetTelemetrySnapshot(
		const TArray<FString>& StreamNames,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get all primitive telemetry values for a twin, preserving type information.
	 *
	 * Returns telemetry values in an FSTDBTypeHolder, which separates values by type
	 * (Double, Float, Integer, Long, String, Bool, Decimal). This is useful for UI
	 * code that needs to display values with type-specific formatting.
	 *
	 * @param TwinId The twin ID to query
	 * @param OutTelemetries The typed collection of telemetry values
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Bulk")
	static void GetAllTelemetriesForTwinTyped(
		const FString& TwinId,
		FSTDBTypeHolder& OutTelemetries,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Category 6: Location Streams
	// ============================================================================

	/**
	 * Get a TwinTransform by stream name.
	 *
	 * @param StreamName The stream name to query
	 * @param bSuccess Output: true if found
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return The full TwinTransform data
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Location")
	static FTTtTwinTransformType GetTwinTransformByStreamName(
		const FString& StreamName,
		bool& bSuccess,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get a twin's location as a vector (Lat/Lon/Elev).
	 *
	 * @param StreamName The stream name to query
	 * @param bSuccess Output: true if found
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return FVector with X=Latitude, Y=Longitude, Z=Elevation
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Location")
	static FVector GetTwinLocationAsVector(
		const FString& StreamName,
		bool& bSuccess,
		const FString& OptionalConnectionName = TEXT(""));

	/**
	 * Get a twin's rotation as a rotator (Yaw/Pitch/Roll).
	 *
	 * @param StreamName The stream name to query
	 * @param bSuccess Output: true if found
	 * @param OptionalConnectionName Connection name override. If empty, uses current connection.
	 * @return FRotator with the rotation values
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|Location")
	static FRotator GetTwinRotationAsRotator(
		const FString& StreamName,
		bool& bSuccess,
		const FString& OptionalConnectionName = TEXT(""));

	// ============================================================================
	// Category 6: History (telemetry_window procedure)
	// ============================================================================
	//
	// One entry point per DTDL primitive schema, named after it. Each fetches the last Minutes
	// of history for every stream of that schema linked to the twin (one telemetry_window
	// call, 60 evenly spaced samples by default, commit-time timebase, webclient sparkline
	// parity) and delivers one series per stream, already in the Unreal type the live
	// OnTelemetry<Schema>Received callback uses. bComplete is false when the call failed or
	// timed out; whatever arrived is still delivered. Location streams are not primitive and
	// have their own request (RequestTransformHistoryForTwin, when it lands). The seven
	// schemas Blueprint cannot carry (short, byte, bytes, unsigned family) are reached from
	// C++ via UTelemetryHistoryRequest::Start.
	//

	/**
	 * History of the twin's `double` streams.
	 * @param TwinId The twin whose linked streams to query
	 * @param Minutes Window length ending now
	 * @param Samples Points per stream (0 = every change)
	 * @param OptionalTelemetryNames Leave empty for every stream of this type. To narrow, list DTDL telemetry names or stream names.
	 * @param OnComplete Receives one series per stream and a completeness flag
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|History", meta = (AutoCreateRefTerm = "OptionalTelemetryNames", AdvancedDisplay = "OptionalTelemetryNames"))
	static void RequestDoubleTelemetryHistoryForTwin(const FString& TwinId, int32 Minutes, int32 Samples, const TArray<FString>& OptionalTelemetryNames,
		FOnTelemetryDoubleHistoryComplete OnComplete);

	/**
	 * History of the twin's `float` streams.
	 * @param TwinId The twin whose linked streams to query
	 * @param Minutes Window length ending now
	 * @param Samples Points per stream (0 = every change)
	 * @param OptionalTelemetryNames Leave empty for every stream of this type. To narrow, list DTDL telemetry names or stream names.
	 * @param OnComplete Receives one series per stream and a completeness flag
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|History", meta = (AutoCreateRefTerm = "OptionalTelemetryNames", AdvancedDisplay = "OptionalTelemetryNames"))
	static void RequestFloatTelemetryHistoryForTwin(const FString& TwinId, int32 Minutes, int32 Samples, const TArray<FString>& OptionalTelemetryNames,
		FOnTelemetryFloatHistoryComplete OnComplete);

	/**
	 * History of the twin's `integer` streams (int32).
	 * @param TwinId The twin whose linked streams to query
	 * @param Minutes Window length ending now
	 * @param Samples Points per stream (0 = every change)
	 * @param OptionalTelemetryNames Leave empty for every stream of this type. To narrow, list DTDL telemetry names or stream names.
	 * @param OnComplete Receives one series per stream and a completeness flag
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|History", meta = (AutoCreateRefTerm = "OptionalTelemetryNames", AdvancedDisplay = "OptionalTelemetryNames"))
	static void RequestIntegerTelemetryHistoryForTwin(const FString& TwinId, int32 Minutes, int32 Samples, const TArray<FString>& OptionalTelemetryNames,
		FOnTelemetryIntegerHistoryComplete OnComplete);

	/**
	 * History of the twin's `long` streams (int64).
	 * @param TwinId The twin whose linked streams to query
	 * @param Minutes Window length ending now
	 * @param Samples Points per stream (0 = every change)
	 * @param OptionalTelemetryNames Leave empty for every stream of this type. To narrow, list DTDL telemetry names or stream names.
	 * @param OnComplete Receives one series per stream and a completeness flag
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|History", meta = (AutoCreateRefTerm = "OptionalTelemetryNames", AdvancedDisplay = "OptionalTelemetryNames"))
	static void RequestLongTelemetryHistoryForTwin(const FString& TwinId, int32 Minutes, int32 Samples, const TArray<FString>& OptionalTelemetryNames,
		FOnTelemetryLongHistoryComplete OnComplete);

	/**
	 * History of the twin's `string` streams.
	 * @param TwinId The twin whose linked streams to query
	 * @param Minutes Window length ending now
	 * @param Samples Points per stream (0 = every change)
	 * @param OptionalTelemetryNames Leave empty for every stream of this type. To narrow, list DTDL telemetry names or stream names.
	 * @param OnComplete Receives one series per stream and a completeness flag
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|History", meta = (AutoCreateRefTerm = "OptionalTelemetryNames", AdvancedDisplay = "OptionalTelemetryNames"))
	static void RequestStringTelemetryHistoryForTwin(const FString& TwinId, int32 Minutes, int32 Samples, const TArray<FString>& OptionalTelemetryNames,
		FOnTelemetryStringHistoryComplete OnComplete);

	/**
	 * History of the twin's `boolean` streams.
	 * @param TwinId The twin whose linked streams to query
	 * @param Minutes Window length ending now
	 * @param Samples Points per stream (0 = every change)
	 * @param OptionalTelemetryNames Leave empty for every stream of this type. To narrow, list DTDL telemetry names or stream names.
	 * @param OnComplete Receives one series per stream and a completeness flag
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|History", meta = (AutoCreateRefTerm = "OptionalTelemetryNames", AdvancedDisplay = "OptionalTelemetryNames"))
	static void RequestBooleanTelemetryHistoryForTwin(const FString& TwinId, int32 Minutes, int32 Samples, const TArray<FString>& OptionalTelemetryNames,
		FOnTelemetryBoolHistoryComplete OnComplete);

	/**
	 * History of the twin's `date` streams.
	 * @param TwinId The twin whose linked streams to query
	 * @param Minutes Window length ending now
	 * @param Samples Points per stream (0 = every change)
	 * @param OptionalTelemetryNames Leave empty for every stream of this type. To narrow, list DTDL telemetry names or stream names.
	 * @param OnComplete Receives one series per stream and a completeness flag
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|History", meta = (AutoCreateRefTerm = "OptionalTelemetryNames", AdvancedDisplay = "OptionalTelemetryNames"))
	static void RequestDateTelemetryHistoryForTwin(const FString& TwinId, int32 Minutes, int32 Samples, const TArray<FString>& OptionalTelemetryNames,
		FOnTelemetryTimestampHistoryComplete OnComplete);

	/**
	 * History of the twin's `dateTime` streams.
	 * @param TwinId The twin whose linked streams to query
	 * @param Minutes Window length ending now
	 * @param Samples Points per stream (0 = every change)
	 * @param OptionalTelemetryNames Leave empty for every stream of this type. To narrow, list DTDL telemetry names or stream names.
	 * @param OnComplete Receives one series per stream and a completeness flag
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|History", meta = (AutoCreateRefTerm = "OptionalTelemetryNames", AdvancedDisplay = "OptionalTelemetryNames"))
	static void RequestDateTimeTelemetryHistoryForTwin(const FString& TwinId, int32 Minutes, int32 Samples, const TArray<FString>& OptionalTelemetryNames,
		FOnTelemetryTimestampHistoryComplete OnComplete);

	/**
	 * History of the twin's `time` streams.
	 * @param TwinId The twin whose linked streams to query
	 * @param Minutes Window length ending now
	 * @param Samples Points per stream (0 = every change)
	 * @param OptionalTelemetryNames Leave empty for every stream of this type. To narrow, list DTDL telemetry names or stream names.
	 * @param OnComplete Receives one series per stream and a completeness flag
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|History", meta = (AutoCreateRefTerm = "OptionalTelemetryNames", AdvancedDisplay = "OptionalTelemetryNames"))
	static void RequestTimeTelemetryHistoryForTwin(const FString& TwinId, int32 Minutes, int32 Samples, const TArray<FString>& OptionalTelemetryNames,
		FOnTelemetryTimestampHistoryComplete OnComplete);

	/**
	 * History of the twin's `duration` streams.
	 * @param TwinId The twin whose linked streams to query
	 * @param Minutes Window length ending now
	 * @param Samples Points per stream (0 = every change)
	 * @param OptionalTelemetryNames Leave empty for every stream of this type. To narrow, list DTDL telemetry names or stream names.
	 * @param OnComplete Receives one series per stream and a completeness flag
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|History", meta = (AutoCreateRefTerm = "OptionalTelemetryNames", AdvancedDisplay = "OptionalTelemetryNames"))
	static void RequestDurationTelemetryHistoryForTwin(const FString& TwinId, int32 Minutes, int32 Samples, const TArray<FString>& OptionalTelemetryNames,
		FOnTelemetryDurationHistoryComplete OnComplete);

	/**
	 * History of the twin's `decimal` streams, verbatim text (same as the live callback).
	 * @param TwinId The twin whose linked streams to query
	 * @param Minutes Window length ending now
	 * @param Samples Points per stream (0 = every change)
	 * @param OptionalTelemetryNames Leave empty for every stream of this type. To narrow, list DTDL telemetry names or stream names.
	 * @param OnComplete Receives one series per stream and a completeness flag
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|History", meta = (AutoCreateRefTerm = "OptionalTelemetryNames", AdvancedDisplay = "OptionalTelemetryNames"))
	static void RequestDecimalTelemetryHistoryForTwin(const FString& TwinId, int32 Minutes, int32 Samples, const TArray<FString>& OptionalTelemetryNames,
		FOnTelemetryStringHistoryComplete OnComplete);

	/**
	 * History of the twin's `uuid` streams, canonical text (same as the live callback).
	 * @param TwinId The twin whose linked streams to query
	 * @param Minutes Window length ending now
	 * @param Samples Points per stream (0 = every change)
	 * @param OptionalTelemetryNames Leave empty for every stream of this type. To narrow, list DTDL telemetry names or stream names.
	 * @param OnComplete Receives one series per stream and a completeness flag
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|History", meta = (AutoCreateRefTerm = "OptionalTelemetryNames", AdvancedDisplay = "OptionalTelemetryNames"))
	static void RequestUuidTelemetryHistoryForTwin(const FString& TwinId, int32 Minutes, int32 Samples, const TArray<FString>& OptionalTelemetryNames,
		FOnTelemetryStringHistoryComplete OnComplete);

	/**
	 * History of the twin's location streams (the DTDL `Location` telemetry), via the
	 * transform_window procedure. Same value types as the live OnTransformUpdated callback.
	 * @param TwinId The twin whose linked streams to query
	 * @param Minutes Window length ending now
	 * @param Samples Points per stream (0 = every change)
	 * @param OptionalTelemetryNames Leave empty for every location stream. To narrow, list DTDL telemetry names or stream names.
	 * @param OnComplete Receives one series per stream and a completeness flag
	 */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB|Telemetry|History", meta = (AutoCreateRefTerm = "OptionalTelemetryNames", AdvancedDisplay = "OptionalTelemetryNames"))
	static void RequestTransformHistoryForTwin(const FString& TwinId, int32 Minutes, int32 Samples, const TArray<FString>& OptionalTelemetryNames,
		FOnTransformHistoryComplete OnComplete);

};
