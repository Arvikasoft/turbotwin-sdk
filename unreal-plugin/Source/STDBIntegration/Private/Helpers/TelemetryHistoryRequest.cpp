// Copyright 2026 Arvikasoft.

#include "Helpers/TelemetryHistoryRequest.h"
#include "Helpers/STDBHelperUtilities.h"
#include "Helpers/TelemetryHelperFunctionLibrary.h"
#include "ModuleBindings/Types/TTtWindowTimebaseType.g.h"

namespace
{
	// A fixed timeout, the same for every caller.
	constexpr float TimeoutSeconds = 10.f;

	// DTDL schema tag -> telemetry_window stream type. Same names except Boolean/Bool.
	bool ToWindowStreamType(ETTcPrimitiveSchemaTypeType In, ETTtTelemetryStreamTypeType& Out)
	{
		switch (In)
		{
		case ETTcPrimitiveSchemaTypeType::Boolean:         Out = ETTtTelemetryStreamTypeType::Bool; return true;
		case ETTcPrimitiveSchemaTypeType::String:          Out = ETTtTelemetryStreamTypeType::String; return true;
		case ETTcPrimitiveSchemaTypeType::Byte:            Out = ETTtTelemetryStreamTypeType::Byte; return true;
		case ETTcPrimitiveSchemaTypeType::Short:           Out = ETTtTelemetryStreamTypeType::Short; return true;
		case ETTcPrimitiveSchemaTypeType::Integer:         Out = ETTtTelemetryStreamTypeType::Integer; return true;
		case ETTcPrimitiveSchemaTypeType::Long:            Out = ETTtTelemetryStreamTypeType::Long; return true;
		case ETTcPrimitiveSchemaTypeType::UnsignedByte:    Out = ETTtTelemetryStreamTypeType::UnsignedByte; return true;
		case ETTcPrimitiveSchemaTypeType::UnsignedShort:   Out = ETTtTelemetryStreamTypeType::UnsignedShort; return true;
		case ETTcPrimitiveSchemaTypeType::UnsignedInteger: Out = ETTtTelemetryStreamTypeType::UnsignedInteger; return true;
		case ETTcPrimitiveSchemaTypeType::UnsignedLong:    Out = ETTtTelemetryStreamTypeType::UnsignedLong; return true;
		case ETTcPrimitiveSchemaTypeType::Float:           Out = ETTtTelemetryStreamTypeType::Float; return true;
		case ETTcPrimitiveSchemaTypeType::Double:          Out = ETTtTelemetryStreamTypeType::Double; return true;
		case ETTcPrimitiveSchemaTypeType::Decimal:         Out = ETTtTelemetryStreamTypeType::Decimal; return true;
		case ETTcPrimitiveSchemaTypeType::Bytes:           Out = ETTtTelemetryStreamTypeType::Bytes; return true;
		case ETTcPrimitiveSchemaTypeType::Date:            Out = ETTtTelemetryStreamTypeType::Date; return true;
		case ETTcPrimitiveSchemaTypeType::DateTime:        Out = ETTtTelemetryStreamTypeType::DateTime; return true;
		case ETTcPrimitiveSchemaTypeType::Time:            Out = ETTtTelemetryStreamTypeType::Time; return true;
		case ETTcPrimitiveSchemaTypeType::Duration:        Out = ETTtTelemetryStreamTypeType::Duration; return true;
		case ETTcPrimitiveSchemaTypeType::Uuid:            Out = ETTtTelemetryStreamTypeType::Uuid; return true;
		default: return false;
		}
	}

	// Value tag -> DTDL schema tag, for the series Type. Same names except Bool/Boolean.
	ETTcPrimitiveSchemaTypeType ToSchemaType(ETTtTelemetryValueTag Tag)
	{
		switch (Tag)
		{
		case ETTtTelemetryValueTag::Bool:            return ETTcPrimitiveSchemaTypeType::Boolean;
		case ETTtTelemetryValueTag::String:          return ETTcPrimitiveSchemaTypeType::String;
		case ETTtTelemetryValueTag::Byte:            return ETTcPrimitiveSchemaTypeType::Byte;
		case ETTtTelemetryValueTag::Short:           return ETTcPrimitiveSchemaTypeType::Short;
		case ETTtTelemetryValueTag::Integer:         return ETTcPrimitiveSchemaTypeType::Integer;
		case ETTtTelemetryValueTag::Long:            return ETTcPrimitiveSchemaTypeType::Long;
		case ETTtTelemetryValueTag::UnsignedByte:    return ETTcPrimitiveSchemaTypeType::UnsignedByte;
		case ETTtTelemetryValueTag::UnsignedShort:   return ETTcPrimitiveSchemaTypeType::UnsignedShort;
		case ETTtTelemetryValueTag::UnsignedInteger: return ETTcPrimitiveSchemaTypeType::UnsignedInteger;
		case ETTtTelemetryValueTag::UnsignedLong:    return ETTcPrimitiveSchemaTypeType::UnsignedLong;
		case ETTtTelemetryValueTag::Float:           return ETTcPrimitiveSchemaTypeType::Float;
		case ETTtTelemetryValueTag::Decimal:         return ETTcPrimitiveSchemaTypeType::Decimal;
		case ETTtTelemetryValueTag::Bytes:           return ETTcPrimitiveSchemaTypeType::Bytes;
		case ETTtTelemetryValueTag::Date:            return ETTcPrimitiveSchemaTypeType::Date;
		case ETTtTelemetryValueTag::DateTime:        return ETTcPrimitiveSchemaTypeType::DateTime;
		case ETTtTelemetryValueTag::Time:            return ETTcPrimitiveSchemaTypeType::Time;
		case ETTtTelemetryValueTag::Duration:        return ETTcPrimitiveSchemaTypeType::Duration;
		case ETTtTelemetryValueTag::Uuid:            return ETTcPrimitiveSchemaTypeType::Uuid;
		default:                                     return ETTcPrimitiveSchemaTypeType::Double;
		}
	}

}

int64 UTelemetryHistoryRequest::UnixMicrosNow()
{
	return (FDateTime::UtcNow() - FDateTime(1970, 1, 1)).GetTicks() / ETimespan::TicksPerMicrosecond;
}

TMap<ETTtTelemetryStreamTypeType, TArray<FString>> UTelemetryHistoryRequest::GroupStreamsByType(
	const TMap<FString, ETTcPrimitiveSchemaTypeType>& StreamTypes)
{
	TMap<ETTtTelemetryStreamTypeType, TArray<FString>> Groups;
	for (const auto& Pair : StreamTypes)
	{
		ETTtTelemetryStreamTypeType WindowType;
		if (ToWindowStreamType(Pair.Value, WindowType))
		{
			Groups.FindOrAdd(WindowType).Add(Pair.Key);
		}
	}
	return Groups;
}

void UTelemetryHistoryRequest::MergeWindowPoints(
	const TArray<FTTtTelemetryWindowPointType>& Points,
	FRawSeriesMap& InOutSeries)
{
	TSet<FString> Touched;
	for (const FTTtTelemetryWindowPointType& P : Points)
	{
		if (P.EventTime.MicrosecondsSinceEpoch == 0)
		{
			continue; // creation sentinel: the stream had no observation yet
		}
		FTelemetryHistorySeries& Series = InOutSeries.FindOrAdd(P.StreamName);
		if (Series.Points.Num() == 0)
		{
			Series.Type = ToSchemaType(P.Value.Tag);
		}
		Series.Points.Add(P);
		Touched.Add(P.StreamName);
	}
	for (const FString& Name : Touched)
	{
		InOutSeries[Name].Points.Sort([](const FTTtTelemetryWindowPointType& A, const FTTtTelemetryWindowPointType& B)
		{
			return A.EffectiveMicros < B.EffectiveMicros;
		});
	}
}

void UTelemetryHistoryRequest::Start(
	const FString& TwinId,
	int32 Minutes,
	int32 Samples,
	TOptional<ETTcPrimitiveSchemaTypeType> OnlyType,
	const TArray<FString>& TelemetryNames,
	FOnRawComplete OnDone)
{
	// Always the active connection; the per-project override the other helpers carry is not
	// offered here.
	TMap<FString, ETTcPrimitiveSchemaTypeType> StreamTypes;
	FRawSeriesMap Preset; // one entry per matched stream, so a stream with no rows still comes back
	for (const FTTcTwinTelemetryLinkType& Link :
		UTelemetryHelperFunctionLibrary::GetTelemetryLinksForTwin(TwinId))
	{
		if (TelemetryNames.Num() > 0
			&& !TelemetryNames.Contains(Link.TelemetryName) && !TelemetryNames.Contains(Link.StreamName))
		{
			continue;
		}
		bool bIsPrimitive = false;
		const ETTcPrimitiveSchemaTypeType Type =
			UTelemetryHelperFunctionLibrary::GetPrimitiveTelemetryType(Link.StreamName, bIsPrimitive);
		if (bIsPrimitive && (!OnlyType.IsSet() || Type == OnlyType.GetValue()))
		{
			StreamTypes.Add(Link.StreamName, Type);
			FTelemetryHistorySeries& S = Preset.Add(Link.StreamName);
			S.Type = Type;
			S.TelemetryName = Link.TelemetryName;
		}
	}

	const TMap<ETTtTelemetryStreamTypeType, TArray<FString>> Groups = GroupStreamsByType(StreamTypes);
	UTTtDbConnection* Conn = FSTDBHelperUtilities::GetTelemetryConnection();

	if (Groups.Num() == 0 || !Conn || !Conn->Procedures)
	{
		if (!Conn || !Conn->Procedures)
		{
			UE_LOG(LogTemp, Warning, TEXT("Telemetry history for twin %s: no telemetry connection"), *TwinId);
		}
		OnDone(FRawSeriesMap(), Conn && Conn->Procedures);
		return;
	}

	UTelemetryHistoryRequest* Request = NewObject<UTelemetryHistoryRequest>(GetTransientPackage());
	Request->AddToRoot();
	Request->OnDone = MoveTemp(OnDone);
	Request->Series = MoveTemp(Preset);
	Request->Pending = Groups.Num();
	Request->TimeoutHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(Request, &UTelemetryHistoryRequest::OnTimeout), TimeoutSeconds);

	const int64 EndMicros = UnixMicrosNow();
	const int64 StartMicros = EndMicros - static_cast<int64>(FMath::Max(Minutes, 0)) * 60 * 1000000;
	const uint32 SampleCount = static_cast<uint32>(FMath::Max(Samples, 0));

	for (const auto& Group : Groups)
	{
		FTTtOnTelemetryWindowComplete LegCallback;
		LegCallback.BindDynamic(Request, &UTelemetryHistoryRequest::HandleLeg);
		Conn->Procedures->TelemetryWindow(
			Group.Key, {}, Group.Value, StartMicros, EndMicros, SampleCount,
			ETTtWindowTimebaseType::System, LegCallback);
	}
}

void UTelemetryHistoryRequest::HandleLeg(
	const FTTtProcedureEventContext& Context,
	TArray<FTTtTelemetryWindowPointType> Points,
	bool bSuccess)
{
	if (bFinished)
	{
		return; // arrived after the timeout already delivered
	}
	if (bSuccess)
	{
		MergeWindowPoints(Points, Series);
	}
	else
	{
		bAllLegsOk = false;
		const FString Reason = Context.Event.Status.IsInternalError()
			? Context.Event.Status.GetAsInternalError() : TEXT("unknown");
		UE_LOG(LogTemp, Warning, TEXT("telemetry_window failed: %s"), *Reason);
	}
	if (--Pending <= 0)
	{
		Finish();
	}
}

bool UTelemetryHistoryRequest::OnTimeout(float)
{
	if (!bFinished)
	{
		UE_LOG(LogTemp, Warning, TEXT("telemetry_window timed out with %d call(s) outstanding"), Pending);
		bAllLegsOk = false;
		Finish();
	}
	return false;
}

void UTelemetryHistoryRequest::Finish()
{
	bFinished = true;
	FTSTicker::GetCoreTicker().RemoveTicker(TimeoutHandle);
	OnDone(MoveTemp(Series), bAllLegsOk);
	RemoveFromRoot();
}
