// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "ModuleBindings/TTtSpacetimeDBClient.g.h"
#include "ModuleBindings/Types/TTcPrimitiveSchemaTypeType.g.h"
#include "ModuleBindings/Types/TTtTelemetryStreamTypeType.g.h"
#include "ModuleBindings/Types/TTtTelemetryWindowPointType.g.h"
#include "TelemetryHistoryRequest.generated.h"

// ---------------------------------------------------------------------------------------------
// Typed history for Blueprint. One point struct and one series struct per Unreal value type,
// mirroring what ITurboTwinListener::OnTelemetry<Schema>Received hands to Blueprint live:
// double, float, int32, int64, string, bool, FSpacetimeDBTimestamp, FSpacetimeDBTimeDuration.
// Time is the sample's commit time (System timebase), the same FSpacetimeDBTimestamp type live
// passes as EventTime. The seven schemas Blueprint cannot carry (short, byte, bytes, unsigned
// family) are reached from C++ through UTelemetryHistoryRequest::Start with the raw rows.
// ---------------------------------------------------------------------------------------------

// Eight instantiations written out by hand: UHT does not expand macros.

USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTelemetryHistoryDoublePoint
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FSpacetimeDBTimestamp Time;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") double Value = 0.0;
};
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTelemetryDoubleHistorySeries
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString StreamName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString TelemetryName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") TArray<FTelemetryHistoryDoublePoint> Points;
};
DECLARE_DYNAMIC_DELEGATE_TwoParams(FOnTelemetryDoubleHistoryComplete, const TArray<FTelemetryDoubleHistorySeries>&, Series, bool, bComplete);

USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTelemetryHistoryFloatPoint
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FSpacetimeDBTimestamp Time;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") float Value = 0.f;
};
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTelemetryFloatHistorySeries
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString StreamName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString TelemetryName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") TArray<FTelemetryHistoryFloatPoint> Points;
};
DECLARE_DYNAMIC_DELEGATE_TwoParams(FOnTelemetryFloatHistoryComplete, const TArray<FTelemetryFloatHistorySeries>&, Series, bool, bComplete);

USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTelemetryHistoryIntegerPoint
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FSpacetimeDBTimestamp Time;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") int32 Value = 0;
};
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTelemetryIntegerHistorySeries
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString StreamName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString TelemetryName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") TArray<FTelemetryHistoryIntegerPoint> Points;
};
DECLARE_DYNAMIC_DELEGATE_TwoParams(FOnTelemetryIntegerHistoryComplete, const TArray<FTelemetryIntegerHistorySeries>&, Series, bool, bComplete);

USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTelemetryHistoryLongPoint
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FSpacetimeDBTimestamp Time;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") int64 Value = 0;
};
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTelemetryLongHistorySeries
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString StreamName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString TelemetryName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") TArray<FTelemetryHistoryLongPoint> Points;
};
DECLARE_DYNAMIC_DELEGATE_TwoParams(FOnTelemetryLongHistoryComplete, const TArray<FTelemetryLongHistorySeries>&, Series, bool, bComplete);

USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTelemetryHistoryStringPoint
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FSpacetimeDBTimestamp Time;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString Value;
};
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTelemetryStringHistorySeries
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString StreamName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString TelemetryName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") TArray<FTelemetryHistoryStringPoint> Points;
};
DECLARE_DYNAMIC_DELEGATE_TwoParams(FOnTelemetryStringHistoryComplete, const TArray<FTelemetryStringHistorySeries>&, Series, bool, bComplete);

USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTelemetryHistoryBoolPoint
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FSpacetimeDBTimestamp Time;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") bool Value = false;
};
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTelemetryBoolHistorySeries
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString StreamName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString TelemetryName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") TArray<FTelemetryHistoryBoolPoint> Points;
};
DECLARE_DYNAMIC_DELEGATE_TwoParams(FOnTelemetryBoolHistoryComplete, const TArray<FTelemetryBoolHistorySeries>&, Series, bool, bComplete);

USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTelemetryHistoryTimestampPoint
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FSpacetimeDBTimestamp Time;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FSpacetimeDBTimestamp Value;
};
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTelemetryTimestampHistorySeries
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString StreamName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString TelemetryName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") TArray<FTelemetryHistoryTimestampPoint> Points;
};
DECLARE_DYNAMIC_DELEGATE_TwoParams(FOnTelemetryTimestampHistoryComplete, const TArray<FTelemetryTimestampHistorySeries>&, Series, bool, bComplete);

USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTelemetryHistoryDurationPoint
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FSpacetimeDBTimestamp Time;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FSpacetimeDBTimeDuration Value;
};
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FTelemetryDurationHistorySeries
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString StreamName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") FString TelemetryName;
	UPROPERTY(BlueprintReadOnly, Category = "SpacetimeDB|Telemetry") TArray<FTelemetryHistoryDurationPoint> Points;
};
DECLARE_DYNAMIC_DELEGATE_TwoParams(FOnTelemetryDurationHistoryComplete, const TArray<FTelemetryDurationHistorySeries>&, Series, bool, bComplete);

/** Raw history of one stream, C++ only: the window rows as served (sentinel rows dropped, sorted). */
struct STDBINTEGRATION_API FTelemetryHistorySeries
{
	ETTcPrimitiveSchemaTypeType Type = ETTcPrimitiveSchemaTypeType::Double;
	FString TelemetryName;
	TArray<FTTtTelemetryWindowPointType> Points;
};

/**
 * Transient fan-in object for one history request: one telemetry_window call per primitive
 * stream type, merged into one completion. Created by the Request*TelemetryHistoryForTwin
 * entry points on UTelemetryHelperFunctionLibrary; rooted until it finishes or times out.
 */
UCLASS()
class STDBINTEGRATION_API UTelemetryHistoryRequest : public UObject
{
	GENERATED_BODY()

public:
	using FRawSeriesMap = TMap<FString, FTelemetryHistorySeries>;
	using FOnRawComplete = TFunction<void(FRawSeriesMap&&, bool bComplete)>;

	/**
	 * C++ entry point. OnlyType unset = every primitive stream of the twin (one call per type);
	 * set = that schema only (one call). TelemetryNames empty = all, else only streams whose
	 * DTDL telemetry name or stream name is listed. OnDone gets the raw rows keyed by stream
	 * name; a matched stream with no rows in the window is delivered with empty Points.
	 */
	static void Start(
		const FString& TwinId,
		int32 Minutes,
		int32 Samples,
		TOptional<ETTcPrimitiveSchemaTypeType> OnlyType,
		const TArray<FString>& TelemetryNames,
		FOnRawComplete OnDone);

	/** Raw series of one schema -> typed Blueprint series. Series of other schemas are skipped. */
	template <typename TSeries, typename TRead>
	static TArray<TSeries> ToTyped(const FRawSeriesMap& Raw, ETTcPrimitiveSchemaTypeType Schema, TRead Read)
	{
		TArray<TSeries> Out;
		for (const auto& Pair : Raw)
		{
			if (Pair.Value.Type != Schema)
			{
				continue;
			}
			TSeries& S = Out.AddDefaulted_GetRef();
			S.StreamName = Pair.Key;
			S.TelemetryName = Pair.Value.TelemetryName;
			S.Points.Reserve(Pair.Value.Points.Num());
			for (const FTTtTelemetryWindowPointType& Row : Pair.Value.Points)
			{
				auto& P = S.Points.AddDefaulted_GetRef();
				P.Time.MicrosecondsSinceEpoch = Row.EffectiveMicros;
				P.Value = Read(Row.Value);
			}
		}
		return Out;
	}

	/** Microseconds since the Unix epoch, now. Shared by the history requests. */
	static int64 UnixMicrosNow();

	/** Group streams by the telemetry_window stream type. Every primitive type maps. Pure, for tests. */
	static TMap<ETTtTelemetryStreamTypeType, TArray<FString>> GroupStreamsByType(
		const TMap<FString, ETTcPrimitiveSchemaTypeType>& StreamTypes);

	/**
	 * Append window rows to the per-stream series, dropping creation-sentinel rows
	 * (event_time == epoch), then sort each touched series by time. A series takes its Type from
	 * its first row's value tag. Pure, for tests.
	 */
	static void MergeWindowPoints(
		const TArray<FTTtTelemetryWindowPointType>& Points,
		FRawSeriesMap& InOutSeries);

private:
	UFUNCTION()
	void HandleLeg(const FTTtProcedureEventContext& Context, TArray<FTTtTelemetryWindowPointType> Points, bool bSuccess);

	bool OnTimeout(float DeltaTime);
	void Finish();

	FOnRawComplete OnDone;
	FRawSeriesMap Series;
	int32 Pending = 0;
	bool bAllLegsOk = true;
	bool bFinished = false;
	FTSTicker::FDelegateHandle TimeoutHandle;
};
