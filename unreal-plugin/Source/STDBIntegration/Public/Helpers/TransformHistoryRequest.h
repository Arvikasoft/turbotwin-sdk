// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "ModuleBindings/TTtSpacetimeDBClient.g.h"
#include "ModuleBindings/Types/TTtTransformWindowPointType.g.h"
#include "TransformHistoryRequest.generated.h"

/**
 * One sampled position of a location stream. Same value types as the live
 * ITurboTwinListener::OnTransformUpdated callback: geographic degrees and metres as doubles,
 * rotation in degrees as floats. Time is the sample's commit time (System timebase).
 * Conversion to engine space is the consumer's job, as for live transforms (GeoreferencingHelper).
 */
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTransformHistoryPoint
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FSpacetimeDBTimestamp Time;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") double Latitude = 0.0;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") double Longitude = 0.0;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") double Elevation = 0.0;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") float Roll = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") float Pitch = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") float Yaw = 0.f;
};

USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTransformHistorySeries
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString StreamName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString TelemetryName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") TArray<FTransformHistoryPoint> Points;
};

DECLARE_DYNAMIC_DELEGATE_TwoParams(FOnTransformHistoryComplete, const TArray<FTransformHistorySeries>&, Series, bool, bComplete);

/**
 * Transient object for one transform_window call: the twin's location streams, one procedure
 * call, one callback. Created by UTelemetryHelperFunctionLibrary::RequestTransformHistoryForTwin;
 * rooted until it finishes or times out.
 */
UCLASS()
class STDBINTEGRATION_API UTransformHistoryRequest : public UObject
{
	GENERATED_BODY()

public:
	static void Start(
		const FString& TwinId,
		int32 Minutes,
		int32 Samples,
		const TArray<FString>& OptionalTelemetryNames,
		FOnTransformHistoryComplete OnComplete);

	/**
	 * Append window rows to the per-stream series (keyed by stream name), dropping
	 * creation-sentinel rows (event_time == epoch), then sort each touched series by time.
	 * Pure, for tests.
	 */
	static void MergeTransformPoints(
		const TArray<FTTtTransformWindowPointType>& Rows,
		TMap<FString, FTransformHistorySeries>& InOutSeries);

private:
	UFUNCTION()
	void HandleResult(const FTTtProcedureEventContext& Context, TArray<FTTtTransformWindowPointType> Rows, bool bSuccess);

	bool OnTimeout(float DeltaTime);
	void Finish(bool bComplete);

	FOnTransformHistoryComplete Callback;
	TMap<FString, FTransformHistorySeries> Series;
	bool bFinished = false;
	FTSTicker::FDelegateHandle TimeoutHandle;
};
