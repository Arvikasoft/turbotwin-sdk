// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "TurboTwinListener.h"
#include "ModuleBindings/Tables/TTcTwinDofLinkTable.g.h"
#include "ModuleBindings/Tables/TTcModelDofLinkTable.g.h"
#include "ModuleBindings/Tables/TTcTwinDofBindingTable.g.h"
#include "TwinDofDriver.generated.h"

class ATwinAssetActor;
class ATwinActor;

/**
 * @brief Declarative DoF driver: applies `twin_dof_link` rows to a twin's
 * spawned visual instance.
 *
 * One driver per animated twin, created by UTwinVisualModelComponent when the
 * spawned ATwinAssetActor reports DoF clips. It registers as a twin
 * listener (replay on) and, on every telemetry sample, maps the value through
 * the link's linear range onto the clip: `position` seeks
 * (SetDofValue, normalized 0..1), `velocity` loops (SetDofRate, clip
 * loops/sec). The SAME `twin_dof_link` rows drive the bevy viewer, so a
 * webclient binding edit animates both renderers.
 *
 * Extensions: `model_dof_link` rows supply per-DTMI defaults for
 * every twin of a model — bound by telemetry/property NAME (streams are
 * per-twin and cannot generalize), with `property` and `constant` sources
 * plus transition smoothing and idle timeout. `twin_dof_binding` is the
 * twin-level table with the SAME full source model. Resolution precedence
 * per dof_name: twin_dof_binding > legacy twin_dof_link (stream-keyed,
 * frozen for bevy; its rows keep the model row's timing since they cannot
 * express it) > model_dof_link.
 *
 * `motion` sources (velocity DoFs only) roll a wheel from the twin's own
 * rendered movement instead of a stream: rev/s = forward speed / (pi x the
 * DoF's `wheel_diameter_m` from the rig manifest), so no range is typed and
 * the wheels match the ground. An UNBOUND `wheel_spin` DoF is driven the same
 * way, which is what bevy's locomotion driver does (`locomotion.rs`).
 *
 * Link rows hot-reload: table insert/update/delete events for this twin (or
 * its dtmi) rebuild the resolved list, so a portal edit is live on the next
 * sample.
 *
 * Clip resolution: the asset's rig manifest (`AssetMetadata key="rig"`,
 * written at upload) maps `dof_name` to a glTF clip name (`dof.wheel_spin`);
 * Unreal's imported sequence carries the sanitized form (`dof_wheel_spin`).
 * Both sides sanitize to underscores before matching. Without a manifest the
 * `dof.<name>` convention is assumed.
 */
UCLASS(Transient)
class TURBOTWIN_API UTwinDofDriver : public UObject, public ITurboTwinListener
{
	GENERATED_BODY()

public:
	/** Resolve links + rig, bind row delegates, register as listener. */
	void Init(const FString& InTwinId, ATwinAssetActor* InInstanceActor, int64 InAssetId);

	/** Unregister + unbind. Call from the owning component's EndPlay. */
	void Shutdown();

	//~ Begin ITurboTwinListener
	virtual FString GetListenerTwinId() const override { return TwinId; }
	virtual void OnTelemetryDoubleReceived_Implementation(const FString& TelemetryName, double Value, const FSpacetimeDBTimestamp& EventTime) override;
	virtual void OnTelemetryFloatReceived_Implementation(const FString& TelemetryName, float Value, const FSpacetimeDBTimestamp& EventTime) override;
	virtual void OnTelemetryIntegerReceived_Implementation(const FString& TelemetryName, int32 Value, const FSpacetimeDBTimestamp& EventTime) override;
	virtual void OnDoublePropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, double NewValue) override;
	virtual void OnFloatPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, float NewValue) override;
	virtual void OnIntegerPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, int32 NewValue) override;
	virtual void OnLongPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, int64 NewValue) override;
	virtual void OnBoolPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, bool NewValue) override;
	virtual void OnTransformUpdated_Implementation(const FString& InTwinId, double Latitude, double Longitude, double Elevation, float Roll, float Pitch, float Yaw) override;
	//~ End ITurboTwinListener

private:
	/** Where a resolved link's value comes from. */
	enum class EDofSource : uint8
	{
		Telemetry,
		Property,
		Constant,
		/** The twin's own rendered movement (ATwinActor::GetTwinVelocity). */
		Motion,
	};

	/** One usable binding: link row x rig manifest x spawned clips. */
	struct FResolvedDofLink
	{
		EDofSource Source = EDofSource::Telemetry;
		/** Short telemetry name (stream name minus its `{twin_id}_` prefix)
		 *  or property name, matched against listener callbacks. Empty for
		 *  constant sources. */
		FString SourceName;
		/** Sanitized clip key as the anim instance knows it. */
		FString ClipKey;
		/** kind == "velocity" (else position/seek). */
		bool bVelocity = false;
		double InMin = 0.0;
		double InMax = 1.0;
		double OutMin = 0.0;
		double OutMax = 1.0;
		/** Constant sources: applied directly at resolve (position: normalized
		 *  0..1; velocity: clip loops/sec) — no range mapping. */
		double ConstantValue = 0.0;
		float TransitionSeconds = 0.0f;
		float IdleTimeoutSeconds = 0.0f;
		/** Motion sources: the rolling diameter, from the DoF's manifest
		 *  `wheel_diameter_m` (the importer measures it off the mesh). */
		double WheelDiameterM = 1.0;
	};

	/** Rebuild Links from model_dof_link defaults + twin_dof_link overrides
	 *  + the rig manifest; applies constant sources immediately. */
	void ResolveLinks();

	void ApplyValue(EDofSource Source, const FString& SourceName, double Value);

	/** Ticker: feed every motion link the twin's current forward speed. */
	bool TickMotion(float DeltaTime);

	/** `source_kind` column -> source; anything unknown reads as telemetry. */
	static EDofSource ParseSourceKind(const FString& SourceKind);

	/** Bind the row delegates to the current core connection if not already
	 *  bound to it; drops the previous connection's bindings first. */
	void BindRowDelegates();
	void UnbindRowDelegates();

	/** UTurboTwinSubsystem::OnSessionReady, also broadcast after a reconnect. */
	UFUNCTION()
	void HandleSessionReady(const FString& ConnectionName);

	UFUNCTION()
	void HandleDofLinkInsert(const FTTcEventContext& Context, const FTTcTwinDofLinkType& NewRow);
	UFUNCTION()
	void HandleDofLinkUpdate(const FTTcEventContext& Context, const FTTcTwinDofLinkType& OldRow, const FTTcTwinDofLinkType& NewRow);
	UFUNCTION()
	void HandleDofLinkDelete(const FTTcEventContext& Context, const FTTcTwinDofLinkType& DeletedRow);
	UFUNCTION()
	void HandleModelDofLinkInsert(const FTTcEventContext& Context, const FTTcModelDofLinkType& NewRow);
	UFUNCTION()
	void HandleModelDofLinkUpdate(const FTTcEventContext& Context, const FTTcModelDofLinkType& OldRow, const FTTcModelDofLinkType& NewRow);
	UFUNCTION()
	void HandleModelDofLinkDelete(const FTTcEventContext& Context, const FTTcModelDofLinkType& DeletedRow);
	UFUNCTION()
	void HandleTwinDofBindingInsert(const FTTcEventContext& Context, const FTTcTwinDofBindingType& NewRow);
	UFUNCTION()
	void HandleTwinDofBindingUpdate(const FTTcEventContext& Context, const FTTcTwinDofBindingType& OldRow, const FTTcTwinDofBindingType& NewRow);
	UFUNCTION()
	void HandleTwinDofBindingDelete(const FTTcEventContext& Context, const FTTcTwinDofBindingType& DeletedRow);

	/** Interchange-style sanitize: every non-alphanumeric to '_'. */
	static FString SanitizeClipKey(const FString& In);

	TArray<FResolvedDofLink> Links;
	FString TwinId;
	/** The twin's model dtmi (digital_twin row), for model_dof_link matching. */
	FString Dtmi;
	int64 AssetId = -1;
	TWeakObjectPtr<ATwinAssetActor> InstanceActor;
	/** The twin actor whose movement feeds motion links. */
	TWeakObjectPtr<ATwinActor> TwinActor;
	/** Registered only while at least one motion link exists. */
	FTSTicker::FDelegateHandle MotionTickHandle;
	/** Motion links: is the twin travelling against the way it faces? Decided
	 *  per transform SAMPLE (see OnTransformUpdated), never from the rendered
	 *  velocity, which points backwards on every late sample. */
	bool bReversing = false;
	/** Consecutive samples travelling against the facing. */
	int32 ReverseStreak = 0;
	/** The sample the next travel direction is measured from. */
	bool bHasReverseRef = false;
	double ReverseRefLatitude = 0.0;
	double ReverseRefLongitude = 0.0;
	/** Connection the row delegates live on; reconnects replace the object. */
	TWeakObjectPtr<class UTTcDbConnection> BoundConnection;
};
