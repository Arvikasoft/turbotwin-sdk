// Copyright 2026 Arvikasoft.

#include "Helpers/TransformHistoryRequest.h"
#include "Helpers/STDBHelperUtilities.h"
#include "Helpers/TelemetryHelperFunctionLibrary.h"
#include "Helpers/TelemetryHistoryRequest.h"
#include "ModuleBindings/Types/TTtWindowTimebaseType.g.h"

namespace
{
	// A fixed timeout, the same as the telemetry request's.
	constexpr float TimeoutSeconds = 10.f;
}

void UTransformHistoryRequest::MergeTransformPoints(
	const TArray<FTTtTransformWindowPointType>& Rows,
	TMap<FString, FTransformHistorySeries>& InOutSeries)
{
	TSet<FString> Touched;
	for (const FTTtTransformWindowPointType& R : Rows)
	{
		if (R.EventTime.MicrosecondsSinceEpoch == 0)
		{
			continue; // creation sentinel: the stream had no observation yet
		}
		FTransformHistorySeries& S = InOutSeries.FindOrAdd(R.StreamName);
		S.StreamName = R.StreamName;
		FTransformHistoryPoint& P = S.Points.AddDefaulted_GetRef();
		P.Time.MicrosecondsSinceEpoch = R.EffectiveMicros;
		P.Latitude = R.Latitude;
		P.Longitude = R.Longitude;
		P.Elevation = R.Elevation;
		P.Roll = R.Roll;
		P.Pitch = R.Pitch;
		P.Yaw = R.Yaw;
		Touched.Add(R.StreamName);
	}
	for (const FString& Name : Touched)
	{
		InOutSeries[Name].Points.Sort([](const FTransformHistoryPoint& A, const FTransformHistoryPoint& B)
		{
			return A.Time.MicrosecondsSinceEpoch < B.Time.MicrosecondsSinceEpoch;
		});
	}
}

void UTransformHistoryRequest::Start(
	const FString& TwinId,
	int32 Minutes,
	int32 Samples,
	const TArray<FString>& OptionalTelemetryNames,
	FOnTransformHistoryComplete OnComplete)
{
	TMap<FString, FTransformHistorySeries> Preset; // one entry per matched stream, delivered even when empty
	TArray<FString> StreamNames;
	for (const FTTcTwinTelemetryLinkType& Link : UTelemetryHelperFunctionLibrary::GetTelemetryLinksForTwin(TwinId))
	{
		if (OptionalTelemetryNames.Num() > 0
			&& !OptionalTelemetryNames.Contains(Link.TelemetryName) && !OptionalTelemetryNames.Contains(Link.StreamName))
		{
			continue;
		}
		if (!UTelemetryHelperFunctionLibrary::IsLocationStream(Link.StreamName))
		{
			continue;
		}
		StreamNames.Add(Link.StreamName);
		FTransformHistorySeries& S = Preset.Add(Link.StreamName);
		S.StreamName = Link.StreamName;
		S.TelemetryName = Link.TelemetryName;
	}

	UTTtDbConnection* Conn = FSTDBHelperUtilities::GetTelemetryConnection();
	if (StreamNames.Num() == 0 || !Conn || !Conn->Procedures)
	{
		if (!Conn || !Conn->Procedures)
		{
			UE_LOG(LogTemp, Warning, TEXT("Transform history for twin %s: no telemetry connection"), *TwinId);
		}
		OnComplete.ExecuteIfBound({}, Conn && Conn->Procedures);
		return;
	}

	UTransformHistoryRequest* Request = NewObject<UTransformHistoryRequest>(GetTransientPackage());
	Request->AddToRoot();
	Request->Callback = MoveTemp(OnComplete);
	Request->Series = MoveTemp(Preset);
	Request->TimeoutHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(Request, &UTransformHistoryRequest::OnTimeout), TimeoutSeconds);

	const int64 EndMicros = UTelemetryHistoryRequest::UnixMicrosNow();
	const int64 StartMicros = EndMicros - static_cast<int64>(FMath::Max(Minutes, 0)) * 60 * 1000000;

	FTTtOnTransformWindowComplete LegCallback;
	LegCallback.BindDynamic(Request, &UTransformHistoryRequest::HandleResult);
	Conn->Procedures->TransformWindow(
		{}, StreamNames, StartMicros, EndMicros, static_cast<uint32>(FMath::Max(Samples, 0)),
		ETTtWindowTimebaseType::System, LegCallback);
}

void UTransformHistoryRequest::HandleResult(
	const FTTtProcedureEventContext& Context,
	TArray<FTTtTransformWindowPointType> Rows,
	bool bSuccess)
{
	if (bFinished)
	{
		return; // arrived after the timeout already delivered
	}
	if (bSuccess)
	{
		MergeTransformPoints(Rows, Series);
	}
	else
	{
		const FString Reason = Context.Event.Status.IsInternalError()
			? Context.Event.Status.GetAsInternalError() : TEXT("unknown");
		UE_LOG(LogTemp, Warning, TEXT("transform_window failed: %s"), *Reason);
	}
	Finish(bSuccess);
}

bool UTransformHistoryRequest::OnTimeout(float)
{
	if (!bFinished)
	{
		UE_LOG(LogTemp, Warning, TEXT("transform_window timed out"));
		Finish(false);
	}
	return false;
}

void UTransformHistoryRequest::Finish(bool bComplete)
{
	bFinished = true;
	FTSTicker::GetCoreTicker().RemoveTicker(TimeoutHandle);
	TArray<FTransformHistorySeries> Out;
	Series.GenerateValueArray(Out);
	Callback.ExecuteIfBound(Out, bComplete);
	RemoveFromRoot();
}
