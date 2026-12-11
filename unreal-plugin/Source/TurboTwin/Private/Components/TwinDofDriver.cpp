// Copyright 2026 Arvikasoft.

#include "Components/TwinDofDriver.h"

#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Helpers/STDBHelperUtilities.h"
#include "ModuleBindings/Tables/TTcDigitalTwinTable.g.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "System/AssetMountSubsystem.h"
#include "TurboTwinListenerLibrary.h"
#include "TurboTwinSubsystem.h"
#include "TwinActor.h"
#include "TwinAssetActor.h"

DEFINE_LOG_CATEGORY_STATIC(LogTwinDofDriver, Log, All);

namespace
{
	/** The DoF bevy's locomotion driver rolls from movement when nothing binds it. */
	const TCHAR* const AutoWheelSpinDof = TEXT("wheel_spin");
	/** bevy's DEFAULT_WHEEL_DIAMETER_M: a rig imported before the importer
	 *  measured wheels, or whose wheels carry no geometry. */
	constexpr double DefaultWheelDiameterM = 1.0;
	/** Motion links re-read the twin's speed this often. The rate holds in
	 *  between, which is invisible on a wheel. */
	constexpr float MotionTickSeconds = 0.1f;
	/** A twin must move this far between samples before its travel direction
	 *  says anything: a parked or crawling twin keeps its last verdict instead
	 *  of reading GPS noise as reversing. */
	constexpr double MinReverseStepM = 0.5;
	/** Consecutive against-the-facing samples before the wheels turn backwards. */
	constexpr int32 ReverseConfirmSamples = 2;
	constexpr double MetresPerDegree = 111320.0;
}

void UTwinDofDriver::Init(const FString& InTwinId, ATwinAssetActor* InInstanceActor, int64 InAssetId)
{
	TwinId = InTwinId;
	InstanceActor = InInstanceActor;
	AssetId = InAssetId;
	// Outer is the UTwinVisualModelComponent, whose outer is its twin actor.
	TwinActor = GetTypedOuter<ATwinActor>();

	ResolveLinks();

	BindRowDelegates();
	// Twin actors survive auto-reconnect, but the connection object does not:
	// rebind on the session-ready broadcast that follows a reconnect.
	if (UTurboTwinSubsystem* TTSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
	{
		TTSubsystem->OnSessionReady.AddUniqueDynamic(this, &UTwinDofDriver::HandleSessionReady);
	}

	// Replay on: bindings should drive the pose from current state where a
	// stream retains one (telemetry itself never replays; the twin starts
	// animating on its first live sample). Property sources DO replay, so a
	// property-bound DoF poses correctly at spawn.
	UTurboTwinListenerLibrary::RegisterTwinListener(this, TwinId, /*bReplayCurrentState=*/true);
}

void UTwinDofDriver::Shutdown()
{
	UTurboTwinListenerLibrary::UnregisterTwinListener(this);
	if (GEngine)
	{
		if (UTurboTwinSubsystem* TTSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
		{
			TTSubsystem->OnSessionReady.RemoveDynamic(this, &UTwinDofDriver::HandleSessionReady);
		}
	}
	UnbindRowDelegates();
	FTSTicker::GetCoreTicker().RemoveTicker(MotionTickHandle);
	MotionTickHandle.Reset();
	Links.Reset();
}

void UTwinDofDriver::BindRowDelegates()
{
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection();
	if (!Conn || !Conn->Db || BoundConnection.Get() == Conn)
	{
		return;
	}
	UnbindRowDelegates();

	if (Conn->Db->TwinDofLink)
	{
		Conn->Db->TwinDofLink->OnInsert.AddDynamic(this, &UTwinDofDriver::HandleDofLinkInsert);
		Conn->Db->TwinDofLink->OnUpdate.AddDynamic(this, &UTwinDofDriver::HandleDofLinkUpdate);
		Conn->Db->TwinDofLink->OnDelete.AddDynamic(this, &UTwinDofDriver::HandleDofLinkDelete);
	}
	if (Conn->Db->ModelDofLink)
	{
		Conn->Db->ModelDofLink->OnInsert.AddDynamic(this, &UTwinDofDriver::HandleModelDofLinkInsert);
		Conn->Db->ModelDofLink->OnUpdate.AddDynamic(this, &UTwinDofDriver::HandleModelDofLinkUpdate);
		Conn->Db->ModelDofLink->OnDelete.AddDynamic(this, &UTwinDofDriver::HandleModelDofLinkDelete);
	}
	if (Conn->Db->TwinDofBinding)
	{
		Conn->Db->TwinDofBinding->OnInsert.AddDynamic(this, &UTwinDofDriver::HandleTwinDofBindingInsert);
		Conn->Db->TwinDofBinding->OnUpdate.AddDynamic(this, &UTwinDofDriver::HandleTwinDofBindingUpdate);
		Conn->Db->TwinDofBinding->OnDelete.AddDynamic(this, &UTwinDofDriver::HandleTwinDofBindingDelete);
	}
	BoundConnection = Conn;
}

void UTwinDofDriver::UnbindRowDelegates()
{
	if (UTTcDbConnection* Conn = BoundConnection.Get();
		Conn && Conn->Db)
	{
		if (Conn->Db->TwinDofLink)
		{
			Conn->Db->TwinDofLink->OnInsert.RemoveDynamic(this, &UTwinDofDriver::HandleDofLinkInsert);
			Conn->Db->TwinDofLink->OnUpdate.RemoveDynamic(this, &UTwinDofDriver::HandleDofLinkUpdate);
			Conn->Db->TwinDofLink->OnDelete.RemoveDynamic(this, &UTwinDofDriver::HandleDofLinkDelete);
		}
		if (Conn->Db->ModelDofLink)
		{
			Conn->Db->ModelDofLink->OnInsert.RemoveDynamic(this, &UTwinDofDriver::HandleModelDofLinkInsert);
			Conn->Db->ModelDofLink->OnUpdate.RemoveDynamic(this, &UTwinDofDriver::HandleModelDofLinkUpdate);
			Conn->Db->ModelDofLink->OnDelete.RemoveDynamic(this, &UTwinDofDriver::HandleModelDofLinkDelete);
		}
		if (Conn->Db->TwinDofBinding)
		{
			Conn->Db->TwinDofBinding->OnInsert.RemoveDynamic(this, &UTwinDofDriver::HandleTwinDofBindingInsert);
			Conn->Db->TwinDofBinding->OnUpdate.RemoveDynamic(this, &UTwinDofDriver::HandleTwinDofBindingUpdate);
			Conn->Db->TwinDofBinding->OnDelete.RemoveDynamic(this, &UTwinDofDriver::HandleTwinDofBindingDelete);
		}
	}
	BoundConnection.Reset();
}

void UTwinDofDriver::HandleSessionReady(const FString& /*ConnectionName*/)
{
	if (BoundConnection.Get() != FSTDBHelperUtilities::GetCoreConnection())
	{
		BindRowDelegates();
		// Link rows may have changed while disconnected.
		ResolveLinks();
	}
}

UTwinDofDriver::EDofSource UTwinDofDriver::ParseSourceKind(const FString& SourceKind)
{
	if (SourceKind.Equals(TEXT("constant"), ESearchCase::IgnoreCase))
	{
		return EDofSource::Constant;
	}
	if (SourceKind.Equals(TEXT("property"), ESearchCase::IgnoreCase))
	{
		return EDofSource::Property;
	}
	if (SourceKind.Equals(TEXT("motion"), ESearchCase::IgnoreCase))
	{
		return EDofSource::Motion;
	}
	return EDofSource::Telemetry;
}

FString UTwinDofDriver::SanitizeClipKey(const FString& In)
{
	FString Out = In;
	for (TCHAR& C : Out)
	{
		if (!FChar::IsAlnum(C))
		{
			C = TEXT('_');
		}
	}
	return Out;
}

void UTwinDofDriver::ResolveLinks()
{
	Links.Reset();

	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection();
	if (!Conn || !Conn->Db)
	{
		return;
	}

	// The twin's model dtmi, for model_dof_link defaults. Cached for the row
	// event filters.
	Dtmi.Empty();
	if (Conn->Db->DigitalTwin && Conn->Db->DigitalTwin->TwinId)
	{
		Dtmi = Conn->Db->DigitalTwin->TwinId->Find(TwinId).Dtmi;
	}

	// dof_name -> glTF clip name from the rig manifest (
	// AssetMetadata key="rig"). Absent manifest: the `dof.<name>` convention.
	// Motion links also need the DoF's measured `wheel_diameter_m`.
	TMap<FString, FString> ClipByDofName;
	TMap<FString, double> WheelDiameterByDofName;
	{
		FString RigJson;
		const UWorld* World = GetWorld();
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		UTurboTwinAssetMountSubsystem* MountSubsystem =
			GameInstance ? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>() : nullptr;
		if (MountSubsystem && AssetId >= 0 && MountSubsystem->TryGetRigManifest(AssetId, RigJson))
		{
			TSharedPtr<FJsonObject> Root;
			const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(RigJson);
			if (FJsonSerializer::Deserialize(Reader, Root) && Root.IsValid())
			{
				const TArray<TSharedPtr<FJsonValue>>* Dofs = nullptr;
				if (Root->TryGetArrayField(TEXT("dofs"), Dofs))
				{
					for (const TSharedPtr<FJsonValue>& DofValue : *Dofs)
					{
						const TSharedPtr<FJsonObject> Dof = DofValue->AsObject();
						if (!Dof.IsValid())
						{
							continue;
						}
						FString Name, Clip;
						if (Dof->TryGetStringField(TEXT("name"), Name) && Dof->TryGetStringField(TEXT("clip"), Clip))
						{
							ClipByDofName.Add(Name, Clip);
						}
						double WheelDiameterM = 0.0;
						if (!Name.IsEmpty() && Dof->TryGetNumberField(TEXT("wheel_diameter_m"), WheelDiameterM) && WheelDiameterM > 0.0)
						{
							WheelDiameterByDofName.Add(Name, WheelDiameterM);
						}
					}
				}
			}
		}
	}

	// The clips this instance actually spawned with, for a resolve-time
	// mismatch log (SetDofValue itself no-ops safely on absent clips).
	TArray<FString> SpawnedClips;
	if (const ATwinAssetActor* Instance = InstanceActor.Get())
	{
		SpawnedClips = Instance->GetDofNames();
	}

	// Clip resolution order: manifest mapping wins; else try the dof name AS
	// the clip (marketplace assets: dof_name IS the raw clip name, e.g.
	// anim_track_01, promoted by hand); else the dof.<name> convention.
	const auto ResolveClipKey = [&](const FString& DofName) -> FString
	{
		if (const FString* ManifestClip = ClipByDofName.Find(DofName))
		{
			return SanitizeClipKey(*ManifestClip);
		}
		const FString DirectKey = SanitizeClipKey(DofName);
		return (SpawnedClips.Num() == 0 || SpawnedClips.Contains(DirectKey))
			? DirectKey
			: SanitizeClipKey(TEXT("dof.") + DofName);
	};

	// Layer 1: model_dof_link defaults for this twin's dtmi (bound by
	// telemetry/property NAME — streams are per-twin and cannot generalize).
	TMap<FString, FResolvedDofLink> ByDofName;
	if (!Dtmi.IsEmpty() && Conn->Db->ModelDofLink && Conn->Db->ModelDofLink->Dtmi)
	{
		for (const FTTcModelDofLinkType& Row : Conn->Db->ModelDofLink->Dtmi->Filter(Dtmi))
		{
			FResolvedDofLink Link;
			Link.Source = ParseSourceKind(Row.SourceKind);
			Link.SourceName = Row.SourceName;
			Link.ClipKey = ResolveClipKey(Row.DofName);
			Link.bVelocity = Row.Kind.Equals(TEXT("velocity"), ESearchCase::IgnoreCase);
			Link.InMin = Row.InMin;
			Link.InMax = Row.InMax;
			Link.OutMin = Row.OutMin;
			Link.OutMax = Row.OutMax;
			Link.ConstantValue = Row.ConstantValue;
			Link.TransitionSeconds = static_cast<float>(Row.TransitionSeconds);
			Link.IdleTimeoutSeconds = static_cast<float>(Row.IdleTimeoutSeconds);
			ByDofName.Add(Row.DofName, MoveTemp(Link));
		}
	}

	// Layer 2: twin_dof_link overrides. The twin row replaces the data
	// binding (source, kind, ranges) but keeps the model row's transition/
	// idle timing — twin rows cannot express them (schema untouched for bevy
	// compatibility). Direct-telemetry streams are `{twin_id}_{telemetry_name}`
	// with the twin id SANITIZED (dashes to underscores: twin
	// `TRK-777-01` streams as `TRK_777_01_speed_kmh`), so strip
	// both the raw and the sanitized prefix. Listener callbacks deliver the
	// SHORT telemetry name.
	const FString RawPrefix = TwinId + TEXT("_");
	const FString SanitizedPrefix = SanitizeClipKey(TwinId) + TEXT("_");
	if (Conn->Db->TwinDofLink)
	{
		for (const FTTcTwinDofLinkType& Row : Conn->Db->TwinDofLink->Iter())
		{
			if (Row.TwinId != TwinId)
			{
				continue;
			}

			FResolvedDofLink Link;
			if (const FResolvedDofLink* ModelDefault = ByDofName.Find(Row.DofName))
			{
				Link.TransitionSeconds = ModelDefault->TransitionSeconds;
				Link.IdleTimeoutSeconds = ModelDefault->IdleTimeoutSeconds;
			}
			Link.Source = EDofSource::Telemetry;
			if (Row.StreamName.StartsWith(RawPrefix))
			{
				Link.SourceName = Row.StreamName.RightChop(RawPrefix.Len());
			}
			else if (Row.StreamName.StartsWith(SanitizedPrefix))
			{
				Link.SourceName = Row.StreamName.RightChop(SanitizedPrefix.Len());
			}
			else
			{
				Link.SourceName = Row.StreamName;
			}
			Link.ClipKey = ResolveClipKey(Row.DofName);
			Link.bVelocity = Row.Kind.Equals(TEXT("velocity"), ESearchCase::IgnoreCase);
			Link.InMin = Row.InMin;
			Link.InMax = Row.InMax;
			Link.OutMin = Row.OutMin;
			Link.OutMax = Row.OutMax;
			ByDofName.Add(Row.DofName, MoveTemp(Link));
		}
	}

	// Layer 3 (highest): twin_dof_binding — per-twin rows with the full
	// source model (telemetry/property NAME, constant, own timing). The
	// server mirrors telemetry-source rows into legacy twin_dof_link for
	// bevy, so the same dof may appear in both; this layer simply wins.
	if (Conn->Db->TwinDofBinding)
	{
		for (const FTTcTwinDofBindingType& Row : Conn->Db->TwinDofBinding->Iter())
		{
			if (Row.TwinId != TwinId)
			{
				continue;
			}

			FResolvedDofLink Link;
			Link.Source = ParseSourceKind(Row.SourceKind);
			Link.SourceName = Row.SourceName;
			Link.ClipKey = ResolveClipKey(Row.DofName);
			Link.bVelocity = Row.Kind.Equals(TEXT("velocity"), ESearchCase::IgnoreCase);
			Link.InMin = Row.InMin;
			Link.InMax = Row.InMax;
			Link.OutMin = Row.OutMin;
			Link.OutMax = Row.OutMax;
			Link.ConstantValue = Row.ConstantValue;
			Link.TransitionSeconds = static_cast<float>(Row.TransitionSeconds);
			Link.IdleTimeoutSeconds = static_cast<float>(Row.IdleTimeoutSeconds);
			ByDofName.Add(Row.DofName, MoveTemp(Link));
		}
	}

	// Nothing binds wheel_spin: roll it from the twin's movement, as bevy does.
	// Any explicit binding (even a telemetry one) wins.
	if (!ByDofName.Contains(AutoWheelSpinDof))
	{
		const FString WheelClipKey = ResolveClipKey(AutoWheelSpinDof);
		if (SpawnedClips.Contains(WheelClipKey))
		{
			FResolvedDofLink Link;
			Link.Source = EDofSource::Motion;
			Link.ClipKey = WheelClipKey;
			Link.bVelocity = true;
			ByDofName.Add(AutoWheelSpinDof, MoveTemp(Link));
		}
	}

	int32 MotionLinkCount = 0;
	for (TPair<FString, FResolvedDofLink>& Pair : ByDofName)
	{
		if (Pair.Value.Source == EDofSource::Motion)
		{
			const double* WheelDiameterM = WheelDiameterByDofName.Find(Pair.Key);
			Pair.Value.WheelDiameterM = WheelDiameterM ? *WheelDiameterM : DefaultWheelDiameterM;
			++MotionLinkCount;
		}
		if (SpawnedClips.Num() > 0 && !SpawnedClips.Contains(Pair.Value.ClipKey))
		{
			UE_LOG(LogTwinDofDriver, Warning,
				TEXT("[%s] DoF link '%s' resolves to clip '%s' which this asset did not spawn (available: %s)."),
				*TwinId, *Pair.Key, *Pair.Value.ClipKey, *FString::Join(SpawnedClips, TEXT(", ")));
		}
		Links.Add(MoveTemp(Pair.Value));
	}

	UE_LOG(LogTwinDofDriver, Log, TEXT("[%s] Resolved %d DoF link(s), %d from motion (asset %lld, dtmi %s, rig manifest %s)."),
		*TwinId, Links.Num(), MotionLinkCount, AssetId, Dtmi.IsEmpty() ? TEXT("<none>") : *Dtmi,
		ClipByDofName.Num() > 0 ? TEXT("present") : TEXT("absent"));

	if (MotionLinkCount > 0 && !MotionTickHandle.IsValid())
	{
		MotionTickHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateUObject(this, &UTwinDofDriver::TickMotion), MotionTickSeconds);
	}
	else if (MotionLinkCount == 0 && MotionTickHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(MotionTickHandle);
		MotionTickHandle.Reset();
	}

	// Constant sources have no event to wait for: apply now. The constant IS
	// the output (position: normalized 0..1; velocity: clip loops/sec) — no
	// range mapping, matching the server's validation (in range unchecked).
	if (ATwinAssetActor* Instance = InstanceActor.Get())
	{
		for (const FResolvedDofLink& Link : Links)
		{
			if (Link.Source != EDofSource::Constant)
			{
				continue;
			}
			if (Link.bVelocity)
			{
				// No idle timeout: a constant never re-sends the rate, so a
				// timeout would just stop the spin once and for all.
				Instance->SetDofRate(Link.ClipKey, static_cast<float>(Link.ConstantValue), 0.0f);
			}
			else
			{
				Instance->SetDofValue(Link.ClipKey,
					static_cast<float>(FMath::Clamp(Link.ConstantValue, 0.0, 1.0)), Link.TransitionSeconds);
			}
		}
	}
}

void UTwinDofDriver::ApplyValue(EDofSource Source, const FString& SourceName, double Value)
{
	ATwinAssetActor* Instance = InstanceActor.Get();
	if (!Instance)
	{
		return;
	}

	for (const FResolvedDofLink& Link : Links)
	{
		if (Link.Source != Source || !Link.SourceName.Equals(SourceName, ESearchCase::IgnoreCase))
		{
			continue;
		}
		const double Span = Link.InMax - Link.InMin;
		if (FMath::IsNearlyZero(Span))
		{
			continue;
		}
		const double Alpha = FMath::Clamp((Value - Link.InMin) / Span, 0.0, 1.0);
		if (Link.bVelocity)
		{
			Instance->SetDofRate(Link.ClipKey,
				static_cast<float>(FMath::Lerp(Link.OutMin, Link.OutMax, Alpha)), Link.IdleTimeoutSeconds);
		}
		else
		{
			Instance->SetDofValue(Link.ClipKey, static_cast<float>(Alpha), Link.TransitionSeconds);
		}
	}
}

bool UTwinDofDriver::TickMotion(float /*DeltaTime*/)
{
	ATwinAssetActor* Instance = InstanceActor.Get();
	const ATwinActor* Twin = TwinActor.Get();
	if (!Instance || !Twin)
	{
		return true;
	}

	// The body's rendered ground speed (cm/s -> m/s), so the wheels keep up
	// with what is on screen; a parked or Static twin reports zero. The sign is
	// NOT this velocity's direction: the actor's spring chases an arrival-time
	// prediction that retreats when a sample is late, so it points backwards for
	// a moment on every delivery hiccup while the truck drives forwards. It
	// comes from the samples instead (OnTransformUpdated).
	const double GroundSpeedMps = Twin->GetTwinVelocity().Size2D() / 100.0;
	const double SignedSpeedMps = bReversing ? -GroundSpeedMps : GroundSpeedMps;
	for (const FResolvedDofLink& Link : Links)
	{
		if (Link.Source == EDofSource::Motion && Link.bVelocity)
		{
			const double RevPerSec = SignedSpeedMps / (UE_DOUBLE_PI * FMath::Max(Link.WheelDiameterM, 0.01));
			Instance->SetDofRate(Link.ClipKey, static_cast<float>(RevPerSec), 0.0f);
		}
	}
	return true;
}

void UTwinDofDriver::OnTransformUpdated_Implementation(const FString& /*InTwinId*/, double Latitude, double Longitude,
	double /*Elevation*/, float /*Roll*/, float /*Pitch*/, float Yaw)
{
	// Reversing = where the twin went since the reference sample points against
	// the way this sample says it faces (compass yaw, 0 = north, clockwise),
	// for ReverseConfirmSamples samples in a row. Samples are in commit order,
	// so delivery timing cannot flip this. One sample is never enough: a
	// simulated truck's lane offset follows the new road segment, so its
	// reported position swings backwards for exactly one sample after a corner.
	if (!bHasReverseRef)
	{
		bHasReverseRef = true;
		ReverseRefLatitude = Latitude;
		ReverseRefLongitude = Longitude;
		return;
	}
	const double NorthM = (Latitude - ReverseRefLatitude) * MetresPerDegree;
	const double EastM = FMath::UnwindDegrees(Longitude - ReverseRefLongitude) * MetresPerDegree
		* FMath::Cos(FMath::DegreesToRadians(Latitude));
	if (FMath::Square(NorthM) + FMath::Square(EastM) < FMath::Square(MinReverseStepM))
	{
		return;
	}
	ReverseRefLatitude = Latitude;
	ReverseRefLongitude = Longitude;
	const double YawRad = FMath::DegreesToRadians(static_cast<double>(Yaw));
	const bool bAgainstFacing = NorthM * FMath::Cos(YawRad) + EastM * FMath::Sin(YawRad) < 0.0;
	ReverseStreak = bAgainstFacing ? FMath::Min(ReverseStreak + 1, 255) : 0;
	bReversing = ReverseStreak >= ReverseConfirmSamples;
}

void UTwinDofDriver::OnTelemetryDoubleReceived_Implementation(const FString& TelemetryName, double Value, const FSpacetimeDBTimestamp& /*EventTime*/)
{
	ApplyValue(EDofSource::Telemetry, TelemetryName, Value);
}

void UTwinDofDriver::OnTelemetryFloatReceived_Implementation(const FString& TelemetryName, float Value, const FSpacetimeDBTimestamp& /*EventTime*/)
{
	ApplyValue(EDofSource::Telemetry, TelemetryName, Value);
}

void UTwinDofDriver::OnTelemetryIntegerReceived_Implementation(const FString& TelemetryName, int32 Value, const FSpacetimeDBTimestamp& /*EventTime*/)
{
	ApplyValue(EDofSource::Telemetry, TelemetryName, Value);
}

void UTwinDofDriver::OnDoublePropertyChanged_Implementation(const FString& /*InTwinId*/, FName PropertyName, double NewValue)
{
	ApplyValue(EDofSource::Property, PropertyName.ToString(), NewValue);
}

void UTwinDofDriver::OnFloatPropertyChanged_Implementation(const FString& /*InTwinId*/, FName PropertyName, float NewValue)
{
	ApplyValue(EDofSource::Property, PropertyName.ToString(), NewValue);
}

void UTwinDofDriver::OnIntegerPropertyChanged_Implementation(const FString& /*InTwinId*/, FName PropertyName, int32 NewValue)
{
	ApplyValue(EDofSource::Property, PropertyName.ToString(), NewValue);
}

void UTwinDofDriver::OnLongPropertyChanged_Implementation(const FString& /*InTwinId*/, FName PropertyName, int64 NewValue)
{
	ApplyValue(EDofSource::Property, PropertyName.ToString(), static_cast<double>(NewValue));
}

void UTwinDofDriver::OnBoolPropertyChanged_Implementation(const FString& /*InTwinId*/, FName PropertyName, bool NewValue)
{
	ApplyValue(EDofSource::Property, PropertyName.ToString(), NewValue ? 1.0 : 0.0);
}

void UTwinDofDriver::HandleDofLinkInsert(const FTTcEventContext& /*Context*/, const FTTcTwinDofLinkType& NewRow)
{
	if (NewRow.TwinId == TwinId)
	{
		ResolveLinks();
	}
}

void UTwinDofDriver::HandleDofLinkUpdate(const FTTcEventContext& /*Context*/, const FTTcTwinDofLinkType& OldRow, const FTTcTwinDofLinkType& NewRow)
{
	if (OldRow.TwinId == TwinId || NewRow.TwinId == TwinId)
	{
		ResolveLinks();
	}
}

void UTwinDofDriver::HandleDofLinkDelete(const FTTcEventContext& /*Context*/, const FTTcTwinDofLinkType& DeletedRow)
{
	if (DeletedRow.TwinId == TwinId)
	{
		ResolveLinks();
	}
}

void UTwinDofDriver::HandleModelDofLinkInsert(const FTTcEventContext& /*Context*/, const FTTcModelDofLinkType& NewRow)
{
	if (!Dtmi.IsEmpty() && NewRow.Dtmi == Dtmi)
	{
		ResolveLinks();
	}
}

void UTwinDofDriver::HandleModelDofLinkUpdate(const FTTcEventContext& /*Context*/, const FTTcModelDofLinkType& OldRow, const FTTcModelDofLinkType& NewRow)
{
	if (!Dtmi.IsEmpty() && (OldRow.Dtmi == Dtmi || NewRow.Dtmi == Dtmi))
	{
		ResolveLinks();
	}
}

void UTwinDofDriver::HandleModelDofLinkDelete(const FTTcEventContext& /*Context*/, const FTTcModelDofLinkType& DeletedRow)
{
	if (!Dtmi.IsEmpty() && DeletedRow.Dtmi == Dtmi)
	{
		ResolveLinks();
	}
}

void UTwinDofDriver::HandleTwinDofBindingInsert(const FTTcEventContext& /*Context*/, const FTTcTwinDofBindingType& NewRow)
{
	if (NewRow.TwinId == TwinId)
	{
		ResolveLinks();
	}
}

void UTwinDofDriver::HandleTwinDofBindingUpdate(const FTTcEventContext& /*Context*/, const FTTcTwinDofBindingType& OldRow, const FTTcTwinDofBindingType& NewRow)
{
	if (OldRow.TwinId == TwinId || NewRow.TwinId == TwinId)
	{
		ResolveLinks();
	}
}

void UTwinDofDriver::HandleTwinDofBindingDelete(const FTTcEventContext& /*Context*/, const FTTcTwinDofBindingType& DeletedRow)
{
	if (DeletedRow.TwinId == TwinId)
	{
		ResolveLinks();
	}
}
