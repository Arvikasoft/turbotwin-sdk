// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Actors/MarkerActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/SceneComponent.h"
#include "ModuleBindings/Types/TTcDigitalTwinType.g.h"
#include "ModuleBindings/Types/TTcTwinRelationshipInstanceType.g.h"
#include "ModuleBindings/Types/TTcTurboTwinMetadataType.g.h"
#include "ModuleBindings/Types/TTtTwinTransformType.g.h"
#include "StructsEnums/STDBTypeHolder.h"
#include "StructsEnum/UtilityEnums.h"
#include "Components/RelationshipVisualiserComponent.h"
#include "Templates/Tuple.h"
#include "TurboTwinInterface.h"
#include "Widgets/RelationshipItemWidget.h"
#include "Tools/TwinInteractionInterface.h"
#include "STDBConnectionManager.h"
#include "STDBBackendSubsystem.h"
#include "TurboTwinListener.h"
#include "STDBSubscriptionManager.h"
#include "STDBFunctionLibrary.h"
class UTwinVisualModelComponent;

#include "TwinActor.generated.h"

/** Delegate for telemetry update notifications (native, bindable from Slate) */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnTelemetryUpdated, const FString& /*TelemetryName*/, double /*Value*/, const FSpacetimeDBTimestamp& /*EventTime*/);

/** Delegate for property update notifications (native, bindable from Slate/UMG) */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnPropertyUpdated, const FString& /*PropertyName*/, const FString& /*NewValue*/);

/** Delegate for transform update notifications (dynamic location mode) */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnTransformUpdated, double /*Latitude*/, double /*Longitude*/, double /*Elevation*/);

/** Fires whenever the twin's world location gets set from its metadata row — both from
 *  the cached-replay path in InitiateSubscription and from the per-twin subscription's insert/update
 *  event. Downstream placement (terrain snap, elevation offset) needs this to re-run after each update
 *  or the raw geo coord wins. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTwinLocationAppliedFromMetadata, const FString&, TwinIdRef);

// ----- Telemetry Transform Playback -----

/** Jitter-buffer playback of a Dynamic twin's twin_transform stream: the moving-twin rule
 *  shared with the Bevy viewer's StreamState.
 *
 *  Samples are kept by EVENT TIME and drawn by a playback clock that runs a per-stream delay
 *  behind the live edge: 1.25 x the longest event-time gap of the last minute, between 2.5 s and
 *  15 s, so a 5 s stream is drawn about 6 s behind and still between real samples. The delay is
 *  raised at once and lowered only once the gaps call for less than 0.8 x of it, so it cannot flap.
 *  The clock is steered only through its RATE (plus or minus 10 %), so the drawn motion never jumps
 *  or reverses. Past the newest sample the clock brakes while the next sample is not yet overdue,
 *  and coasts (10 s at most, then holds) only in an outage. When data returns after a coast, the
 *  drawn pose becomes a knot the twin heads on from, so the coast's error is never snapped away.
 *
 *  A repeated position is a real sample: the twin stood still until that event time.
 *
 *  This replaced dead reckoning ahead of the data (EMA velocity times age, chased by a spring),
 *  which overshot every stop, rolled back, and swung wide in turns. Do not bring it back. */
struct FTwinTransformPlayback
{
	/** Take one live sample. EventTime: seconds on the event timeline. Now: the local clock. */
	void Push(double EventTime, const FVector& Position, const FQuat& Rotation, double Now);

	/** Advance the playback clock by Dt seconds at local time Now and update the drawn pose. */
	void Advance(double Dt, double Now);

	/** Longest live event-time gap of the last minute, 0 before the second sample. */
	double Cadence() const;

	bool HasSamples() const { return Samples.Num() > 0; }

	/** Buffered samples, at most 64. */
	int32 NumSamples() const { return Samples.Num(); }

	/** The pose drawn this frame (before any terrain clamp), and its velocity in cm/s. */
	FVector DrawnPosition = FVector::ZeroVector;
	FQuat DrawnRotation = FQuat::Identity;
	FVector DrawnVelocity = FVector::ZeroVector;

	/** Current playback delay behind the live edge, seconds. */
	double Delay = 2.5;

private:
	struct FSample
	{
		double EventTime;
		FVector Position;
		FQuat Rotation;
	};

	void Append(const FSample& Sample, double Now);
	void ObserveGap(double EventTime, double Gap);
	FSample SampleAt(double T) const;

	/** Oldest first. */
	TArray<FSample> Samples;
	/** Recent live (event time, gap to the sample before). */
	TArray<TPair<double, double>> Gaps;
	/** Local-clock arrival of the newest sample: projects the live edge between samples. */
	double NewestArrival = 0.0;
	/** Playback clock on the event timeline, unset until the first Advance. */
	TOptional<double> Cursor;
	/** Last trusted velocity, cm/s, for the coast past the newest sample in an outage. */
	FVector CoastVelocity = FVector::ZeroVector;
};

UCLASS(Blueprintable, BlueprintType)
class TURBOTWIN_API ATwinActor : public AMarkerActor, public ITurboTwinInterface,public ITwinInteractionInterface, public ITurboTwinListener
{
	GENERATED_BODY()
	
public:	
	// Sets default values for this actor's properties
	ATwinActor();

	// Release refrences on begin destroy
	virtual void BeginDestroy() override;

	/** Propagate hidden state to attached child actors (e.g. USD mesh instances). */
	virtual void SetActorHiddenInGame(bool bNewHidden) override;

	/** Re-run the one-shot terrain clamp. For twins whose visual model loaded before the
	 *  ground surface's pak-streamed geometry existed, so their post-load clamp traced
	 *  nothing. Self-gating: respects the per-mode clamp settings and the dynamic
	 *  no-location-yet deferral, so calling it on every twin is safe.
	 *  Fired by UTurboTwinSurfaceSubsystem when a ground surface becomes traceable. */
	void ReclampToTerrain() { OnVisualModelLoadedClampToTerrain(); }

	virtual bool Interact() override;

	//General @Todo
	//@Todo - Avoid direct public member variable access. Provide getters and setters where necessary GetTwinRef/SetTwinRef.
	//@Todo - Implement error handling, logging and return success/false where function can fail
	//@Todo - Use a private/protected section for internal state and mark internal variables with appropriate prefixes (e.g., mTwinRef).
	//@Todo - Avoid Manual Memory Management? Prefer TSharedPtr or TUniquePtr for dynamic memory where applicable, objects like RelationshipWidgetRef
	//@Todo - Move this file under folder category


	/** Scene root at scale 1.0. A twin actor owns nothing physical: its visual is always a
	 *  separate asset actor attached here (UTwinVisualModelComponent), and its marker is the
	 *  screen-space ActorUI. Picking a twin with no visual goes through the marker. */
	UPROPERTY(VisibleDefaultsOnly, Category = "Mesh")
	class USceneComponent* SceneRoot;

	// ActorUI (the marker widget component) lives on AMarkerActor.

	// @Todo - Is this function ever used? Remove if not necessary or rename for clarity.
	UFUNCTION()
	void CallUpdateRelationships(int32 LastTwinIndex, bool bEditor);

	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Setup")
	void UpdateRelationships();

	// @Todo - Consider error handling for SetSimplePropertyValue functions (e.g., validate PropertyName and Value).
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Setup")
	void SetSimplePropertyValueByName(const FString& PropertyName, const FString& Value);

	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Setup")
	void SetSimplePropertyValueByPropertyAndValueName(const FString& PropertyName, const FString& ValueName, const FString& Value);

	UFUNCTION(BlueprintCallable, Category = "Setup")
	void SetStatus(EFileTreeChange newStatus);

	UFUNCTION(BlueprintPure, CallInEditor, Category = "Setup")
	EFileTreeChange GetStatus() const;

	UPROPERTY(VisibleDefaultsOnly, Category = "Mesh")
	class URelationshipVisualiserComponent* RelationshipVisualiser;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Meta = (ExposeOnSpawn = true), Category = "Twin Relationships")
	bool bRelationshipsHighlighted = false;

	/** Backing flag for IsRelationshipLinkable(); see SetRelationshipLinkable(). */
	UPROPERTY()
	bool bRelationshipLinkable = true;

	UFUNCTION(BlueprintCallable, Category = "Twin Relationships")
	void RemoveRelationshipVisuals();

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Twin Relationships")
	bool IsRelationshipsHighlighted();

	/** Whether relationship lines may terminate on this twin. Point-like physical assets
	 *  (equipment, vehicles, buildings) are linkable; non-spatial twins (departments,
	 *  orientation steps) and spatial zones (areas) are not. Set by the project's asset /
	 *  model system, which knows what each twin actually represents. Defaults true so a
	 *  consumer that never sets it keeps drawing lines to every twin (no behavior change). */
	UFUNCTION(BlueprintCallable, Category = "Twin Relationships")
	void SetRelationshipLinkable(bool bInLinkable) { bRelationshipLinkable = bInLinkable; }

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Twin Relationships")
	bool IsRelationshipLinkable() const { return bRelationshipLinkable; }

	/** World location of this twin's marker icon (the ActorUI widget, which sits above the
	 *  model). Used as the relationship-line endpoint so lines connect the twins' icons
	 *  rather than their model bases. Falls back to the actor location if there's no marker. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Twin Marker")
	FVector GetMarkerWorldLocation() const;

	// GetStableMarkerWorldLocation() (the resting, un-clustered marker anchor) lives on AMarkerActor.

	//~ Begin AMarkerActor Interface
	/** Positioned unless the twin's location mode is None (no marker). */
	virtual bool IsMarkerPositioned() const override;
	/** IsTwinMoving(): a moving twin is never clustered. */
	virtual bool IsMarkerMoving() const override { return IsTwinMoving(); }
	/** Dynamic location mode: the twin moves itself, so occlusion is re-traced every tick. */
	virtual bool IsMarkerDynamic() const override;
	/** The twin's visual model actor, which must not occlude its own marker. */
	virtual const AActor* GetOcclusionIgnoreActor() const override { return GetVisualModelActor(); }
	/** The twin id. */
	virtual FString GetMarkerId() const override { return GetTwinId(); }
	//~ End AMarkerActor Interface

	/**
	 * Simple check to see if input twin data is valid
	 * @param InTwinData The twin data to validate
	 * @return true if valid (has a non-empty TwinId)
	 */
	UFUNCTION(Category = "Data")
	bool IsTwinDataValid(const FTTcDigitalTwinType& InTwinData) const;

	/**
	 * Get twin data from Spacetime cache.
	 * @param bSuccess Output parameter indicating if the twin was found in cache
	 * @return The twin data from Spacetime cache
	 */
	UFUNCTION(BlueprintCallable, Category = "Data")
	FTTcDigitalTwinType GetTwinData(bool& bSuccess) const;


	// Called every frame
	virtual void Tick(float DeltaTime) override;

	// @Todo - Investigate if ShouldTickIfViewportsOnly is needed; minimize viewport-only ticking.
	virtual bool ShouldTickIfViewportsOnly() const override;

	UFUNCTION()
	void ToggleHighlight(bool bHighlight, const FString& TwinIdRef);


	//@Todo - Replace public access with getter/setter methods.


	//@Todo - Should not be public
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup")
	AActor* MeshActor;

	//@Todo - Should not be public
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup")
	UStaticMesh* VisualizerMesh;

	//@Todo - Should not be public
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup")
	TArray<AActor*> ChildActors;

	void OnActorSelected(int32 SelectedActorsCount);

	void OnSelectionNone();

	UFUNCTION()
	virtual void OnHideWidget_Implementation() override;

	UFUNCTION()
	UStaticMesh* GetVisualizerMesh();

	UFUNCTION(BlueprintCallable, Category = "Twin Relationships")
	void VisualizeRelationships(bool bSingleTwin);

	UFUNCTION(BlueprintCallable, Category = "Twin Relationships")
	void VisualizeRelationship(const FString& TargetTwinActorId);

	void Relocate();

	/**
	* Event fires when twin selected
	* @param FString - InTwinId selected twin's ID
	*/
	UFUNCTION(BlueprintNativeEvent, Category = "Events")
	void OnTwinSelectedEvent(const FString& InTwinId);
	virtual void OnTwinSelectedEvent_Implementation(const FString& InTwinId);

	//Helper functions

	/**
	 * @brief Sets the twin ID and (re-)registers this actor in the subsystem's twin registry.
	 *
	 * Temporary actors are not registered, so clear bIsTemporary before the final SetTwinId
	 * on a preview actor that is being promoted to the real twin.
	 *
	 * @param InTwinId The new twin ID
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Id")
	void SetTwinId(const FString InTwinId);

	/**
	 * Get Twin Id 
	 * @return The twin ID
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Id")
	FString GetTwinId() const;

	/**
	 * Get Model ID used by the twin
	 * @return The model Id used
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Model")
	FString GetModelId() const;

	// ========================================================================
	// Relationship Accessors (STDB-based)
	// ========================================================================

	/**
	 * Get relationships for this twin from Spacetime cache.
	 * @param TargetingType Filter for incoming, outgoing, or all relationships
	 * @return Array of relationships
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Relationships")
	TArray<FTTcTwinRelationshipInstanceType> GetRelationships(ERelationshipTargetingType TargetingType) const;

	/**
	 * Check if a relationship with the given name exists.
	 * @param RelationshipName The name of the relationship to check
	 * @param TargetingType Filter for incoming, outgoing, or all relationships
	 * @return true if relationship exists
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Relationships")
	bool DoesRelationshipExist(const FString& RelationshipName, ERelationshipTargetingType TargetingType) const;

	/**
	 * Get all relationships of a specific name/type.
	 * @param RelationshipName The name to filter by
	 * @param TargetingType Filter for incoming, outgoing, or all relationships
	 * @param bSuccess Output parameter indicating if any relationships were found
	 * @return Array of matching relationships
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Relationships")
	TArray<FTTcTwinRelationshipInstanceType> GetRelationshipsByName(const FString& RelationshipName, ERelationshipTargetingType TargetingType, bool& bSuccess) const;

	// ========================================================================
	// Property Accessors (STDB-based)
	// ========================================================================

	/**
	 * Get all properties for this twin from Spacetime cache.
	 * @param bSuccess Output parameter indicating if properties were found
	 * @return FSTDBTypeHolder containing all properties organized by type
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Property")
	FSTDBTypeHolder GetProperties(bool& bSuccess) const;

	/**
	 * Get the geospatial coordinates for this twin from Spacetime metadata.
	 * @param bSuccess Output parameter indicating if coordinates were found
	 * @return FVector with X=Longitude, Y=Latitude, Z=Altitude
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Location")
	FVector GetGeospatialCoordinates(bool& bSuccess) const;

	/**
	 * Updates Twin coordinates.
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Location")
	void UpdateTwinCoordinates();

	/**
	 * Get the current geographic coordinates by converting the actor's world location.
	 * Uses the GeoReferencingSystem to convert from Unreal coordinates to geographic (Longitude, Latitude, Elevation).
	 * @param bSuccess Output parameter indicating if the conversion was successful
	 * @return FVector with X=Longitude, Y=Latitude, Z=Elevation (or ZeroVector if failed)
	 */
	UFUNCTION(BlueprintCallable, Category = "Twin Location")
	FVector GetCurrentGeoCoordinates(bool& bSuccess) const;

	UPROPERTY()
	bool bSelected = false;

	URelationshipItemWidget* RelationshipWidgetRef;

	/** Subscribe to updates for this twin */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB Twin")
	void SubscribeToTwinUpdates();

	/** Unsubscribe from all twin-related updates */
	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB Twin")
	void UnsubscribeFromTwinUpdates();

	//~ Begin ITurboTwinListener Interface
	// ========================================================================
	virtual FString GetListenerTwinId() const override;
	// ========================================================================

	virtual void OnTwinDataUpdated_Implementation(const FTTcDigitalTwinType& TwinData);
	virtual void OnTwinDataDeleted_Implementation(const FTTcDigitalTwinType& OldData);
	virtual void OnTwinPropertyInserted_Implementation(const FString& PropertyName, const FTTcSchemaValueType& SchemaType) override;
	virtual void OnStringPropertyChanged_Implementation(const FString& TwinId, FName PropertyName, const FString& NewValue);

	/**
	 * @brief Re-resolve + apply the icon's display-name label (id fallback).
	 * Called from the live string-property path AND from
	 * HandleTwinDataSubscriptionApplied: during the initial per-twin apply the
	 * per-row property events can fire before this twin's twin_property rows
	 * are cached (name resolves to "UnknownProperty"), so the label must be
	 * settled once the whole subscription has applied.
	 */
	void RefreshDisplayNameLabel();

	/** @brief OnTableSubscriptionApplied handler — refreshes the label once this twin's data is fully cached. */
	UFUNCTION()
	void HandleTwinDataSubscriptionApplied(const FString& AppliedTwinId);

	/** @brief Fully up: the per-twin subscription applied and the visual model
	 *  (if any) reached a terminal state. Counted by the load bar's "twins ready". */
	bool IsReady() const;

	/** Set by HandleTwinDataSubscriptionApplied for this twin's id. */
	bool bTwinDataSubscribed = false;

	//~ Begin Telemetry Interface Implementation
	virtual void OnTelemetryDoubleReceived_Implementation(const FString& TelemetryName, double Value, const FSpacetimeDBTimestamp& EventTime);

	/** Native delegate that fires when telemetry is received (bindable from Slate widgets) */
	FOnTelemetryUpdated OnTelemetryUpdated;
	//~ End Telemetry Interface Implementation

	/** Native delegate that fires when a property is updated (bindable from Slate/UMG widgets) */
	FOnPropertyUpdated OnPropertyUpdated;

	/** Native delegate that fires when dynamic location transform is updated */
	FOnTransformUpdated OnTransformUpdated;


	//~ Begin Complex Property Interface Implementation
	virtual void OnComplexPropertyArrayReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcArrayValueType& Value);
	virtual void OnComplexPropertyEnumReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcEnumValueType& Value);
	virtual void OnComplexPropertyMapReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcMapValueType& Value);
	virtual void OnComplexPropertyObjectReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcObjectValueType& Value);
	virtual void OnComplexPropertyGeospatialReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcGeospatialValueType& Value);
	virtual void OnComplexPropertyScaledDecimalReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcScaledDecimalValueType& Value);
	//~ End Complex Property Interface Implementation

	//~ Begin Transform Interface Implementation
	virtual void OnTransformUpdated_Implementation(const FString& InTwinId, double Latitude, double Longitude, double Elevation, float Roll, float Pitch, float Yaw);
	//~ End Transform Interface Implementation

	//~ Begin Metadata Interface Implementation
	virtual void OnMetadataInserted_Implementation(const FString& InTwinId, const FTTcTurboTwinMetadataType& MetadataData);
	virtual void OnMetadataUpdated_Implementation(const FString& InTwinId, const FTTcTurboTwinMetadataType& OldData, const FTTcTurboTwinMetadataType& NewData);
	//~ End Metadata Interface Implementation

	//~ End ITurboTwinListener Interface

	/** The ID of the twin - used by GetTwinId(), SetTwinId(), and GetListenerTwinId() */
	UPROPERTY(VisibleAnywhere, Category = "Twin Data")
	FString TwinId;

	/** True if this twin is temporary (created via drag-drop but not yet saved to database) */
	UPROPERTY(BlueprintReadWrite, Category = "Twin Data")
	bool bIsTemporary = false;

	/** Get whether this twin is temporary */
	UFUNCTION(BlueprintPure, Category = "Twin Data")
	bool GetIsTemporary() const { return bIsTemporary; }

	/** Set whether this twin is temporary */
	UFUNCTION(BlueprintCallable, Category = "Twin Data")
	void SetIsTemporary(bool bInIsTemporary) { bIsTemporary = bInIsTemporary; }

	/** The model DTMI this twin is based on (used for temporary twins) */
	UPROPERTY(BlueprintReadWrite, Category = "Twin Data")
	FString ModelDtmi;

	/** Get the location mode for this twin (reads from Spacetime cache) */
	UFUNCTION(BlueprintPure, Category = "Twin Location")
	ETTcLocationModeType GetLocationMode() const;

	/** Broadcast after SetActorLocation inside OnMetadataInserted_Implementation and
	 *  OnMetadataUpdated_Implementation. Bind to re-apply placement after the SDK applies raw geo coords. */
	UPROPERTY(BlueprintAssignable, Category = "Twin Location")
	FOnTwinLocationAppliedFromMetadata OnLocationAppliedFromMetadata;

	/** Get the dynamic location stream name (reads from Spacetime cache) */
	UFUNCTION(BlueprintPure, Category = "Twin Location")
	FString GetDynamicLocationStreamName() const;

	UFUNCTION(BlueprintCallable, Category = "SpacetimeDB Twin")
	void SetConnectionName(FString NewConnectionName);

	UFUNCTION(BlueprintPure, Category = "SpacetimeDB Twin")
	FString GetConnectionName();
	 
	/**
	 * Loads and attaches a visual model (USD) based on Spacetime associations.
	 * Dynamically creates a UTwinVisualModelComponent if one doesn't already exist.
	 * Override in subclasses for custom model loading behavior.
	 */
	virtual void LoadVisualModel();

	/** Get the spawned visual model actor (may be null if not loaded). Delegates to the component. */
	UFUNCTION(BlueprintPure, Category = "Visual Model")
	AActor* GetVisualModelActor() const;

	/** True once this twin has real geometry bounds (a visual model loaded with valid bounds). */
	UFUNCTION(BlueprintPure, Category = "Visual Model")
	bool HasGeometryBounds() const { return GeometryLocalBounds.IsValid != 0; }

	/**
	 * The twin's geometry bounds in WORLD space — the box enclosing every mesh of its visual
	 * model. Returns an invalid box when no visual model has loaded. Skeletal meshes count with
	 * their imported bounds, not their physics-asset bounds, so a rig's animation (spinning
	 * wheels, a tipping tray) never changes this box.
	 *
	 * Prefer this over AActor::GetActorBounds() for anything that wants to frame or measure the
	 * twin: GetActorBounds() does NOT cross the AttachToActor boundary to the visual model actor
	 * (bIncludeFromChildActors covers UChildActorComponent, which this is not), so it sees only
	 * the hidden placeholder sphere and the marker widget.
	 */
	UFUNCTION(BlueprintPure, Category = "Visual Model")
	FBox GetGeometryWorldBounds() const;

	/**
	 * The centre of the twin's geometry in world space — the point a camera should frame or orbit.
	 * Falls back to GetActorLocation() when no visual model has loaded.
	 *
	 * Deliberately a NEW accessor rather than a redefinition of GetActorLocation(): the actor pivot
	 * remains the twin's authoritative georeferenced identity — it is what the gizmo edits and what
	 * gets written back to Spacetime via UpdateTwinStaticLocation. Authoring and write-back paths must
	 * keep using GetActorLocation(), or a twin would start persisting its mesh centroid as its
	 * own location.
	 */
	UFUNCTION(BlueprintPure, Category = "Visual Model")
	FVector GetGeometryCentreWorldLocation() const;

	/** Bind this twin's marker re-anchor to the component's OnVisualModelLoaded. Called from
	 *  UTwinVisualModelComponent::OnRegister so the binding happens no matter which code path
	 *  creates and loads the component (ATwinActor::LoadVisualModel, or a consumer subsystem
	 *  such as a manifest loader). Terrain clamping is bound separately on the
	 *  TurboTwin load path so it is not double-applied for consumers that snap themselves. */
	void BindVisualModelComponent(class UTwinVisualModelComponent* Comp);

	/** @brief Called by the cluster manager right after it attaches a fresh icon widget to
	 *  ActorUI. Marker widgets exist only while the marker is on screen (the cluster
	 *  manager creates them on demand and drops them off screen), so every per-twin state a widget carries (name, DTMI tint, location-mode
	 *  shape, thumbnail) must be applied again here, not only pushed on change events, or a
	 *  marker that re-appears comes back blank. Subclasses override to apply their icon
	 *  state and must call Super. */
	virtual void NotifyIconWidgetAcquired() override;

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

	// Called when destroyed
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Handle property updates for this twin */
	UFUNCTION()
	void OnTwinPropertyInsert(const FString& TableName, const FString& RowData);

	UFUNCTION()
	void OnTwinPropertyUpdate(const FString& TableName, const FString& RowData);

	UFUNCTION()
	void OnTwinPropertyDelete(const FString& TableName, const FString& RowId);

	/** Handle component updates for this twin */
	UFUNCTION()
	void OnTwinComponentInsert(const FString& TableName, const FString& RowData);

	UFUNCTION()
	void OnTwinComponentUpdate(const FString& TableName, const FString& RowData);

	UFUNCTION()
	void OnTwinComponentDelete(const FString& TableName, const FString& RowId);

	/** Handle transform updates from telemetry stream (dynamic location mode) */
	UFUNCTION()
	virtual void HandleTransformUpdate(const FTTtTwinTransformType& TransformData);

	/** Callback: clamp static twin to terrain after visual model finishes loading */
	UFUNCTION()
	void OnVisualModelLoadedClampToTerrain();

	/** Recompute the marker (ActorUI) anchor so it sits just above the top-centre of the twin's
	 *  geometry. Uses the spawned visual model's bounds, or MarkerDefaultZOffset when no
	 *  visual is loaded (the marker then sits at the twin location).
	 *  Bound to UTwinVisualModelComponent::OnVisualModelLoaded so it re-runs once the real
	 *  mesh is available; also called once from BeginPlay.
	 *
	 *  Anchor tiers, most specific first:
	 *   1. mesh_section -> AssetSceneNode offset, when the twin tags a section of a composite
	 *      asset and that asset's scene-node hierarchy is available (glTF/GLB uploads only).
	 *   2. Geometry bounds centre XY, when the geometry sits further than
	 *      MarkerHorizontalAnchorDeadzone from the pivot. This is the case for assets authored
	 *      relative to a shared USD scene root: the actor pivot sits at the scene root while the
	 *      meshes are displaced across the level, so a pivot-anchored marker would pile every
	 *      icon onto one point.
	 *   3. Pivot XY (historical behaviour) — what per-twin-geolocated projects get, since their
	 *      cook centres each group's AABB on the pivot and tier 2 therefore never engages. */
	UFUNCTION()
	void UpdateMarkerAnchorOffset();

	/** Re-attempt the marker's thumbnail once the visual model has resolved which
	 *  asset it loaded. Bound to UTwinVisualModelComponent::OnVisualModelLoaded
	 *  next to UpdateMarkerAnchorOffset, for the same reason: the marker needs the
	 *  RESOLVED asset id (GetResolvedAssetModuleAssetId), which is not known when
	 *  the icon widget is first set up. The thumbnail is a property of that asset,
	 *  so without this the marker would be stuck on a model-level (DTMI) lookup
	 *  that misses every per-twin-bound twin. Also pushes the hollow pin (twin with
	 *  no visual asset, UTwinVisualModelComponent::HasNoVisualAsset), which the
	 *  component calls this for when its resolve settles or a binding comes or goes.
	 *  No-op if there is no icon widget. */
public:
	UFUNCTION()
	void RefreshMarkerThumbnail();

protected:
#if WITH_EDITOR
	virtual void PostTransacted(const FTransactionObjectEvent& TransactionEvent) override;
#endif

	int32 TwinIndex = 0;

	bool bIsEditor = false;

	/** True while waiting for terrain to load so we can clamp a static twin. Set false after success. */
	bool bPendingTerrainClamp = false;

	FVector LastPosition;

	/** Transform playback for Dynamic twins. Null for Static/None (zero cost). */
	TUniquePtr<FTwinTransformPlayback> Playback;

	/** True once a Dynamic twin has received its first transform update (and is now visible). */
	bool bDynamicLocationReceived = false;

	/** Stream this actor is currently registered on in the DynamicTwinRegistry. Lets a
	    re-delivered metadata INSERT (reconnect initial sync) be told apart from a genuine
	    stream re-point: same stream + bDynamicLocationReceived -> keep the twin visible. */
	FString ActiveDynamicStreamName;

	/** Hysteresis for distance LOD — prevents oscillation at the FarDistanceThreshold boundary. */
	bool bWasFarAway = false;

	/** True once this twin bound UTurboTwinAssetMountSubsystem::OnAssetSceneNodesReady
	 *  (see BindVisualModelComponent) — guards against a double-bind if the visual
	 *  model component re-registers, since the native delegate has no AddUnique. */
	bool bBoundSceneNodeRefresh = false;

public:
	/** Cached distance from the actor pivot down to the mesh bottom, along the twin's own up axis.
	 *  Measured once per model by whichever terrain-clamp path runs first, in the twin's frame so a
	 *  tilt at that moment doesn't count. Used by ClampToTerrain to place the mesh bottom on the
	 *  ground, not the pivot. */
	float TerrainPivotOffset = 0.0f;

	/** Whether TerrainPivotOffset has been measured. A separate flag, not a zero test: a mesh whose
	 *  pivot sits exactly at its bottom has a real offset of 0. */
	bool bTerrainPivotOffsetValid = false;

	/** Gap (cm) left between the top of the twin's bounds and the marker icon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Twin Marker")
	float MarkerVerticalPadding = 50.0f;

	/** Marker Z offset (cm) used when no mesh/visual-model bounds are available. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Twin Marker")
	float MarkerDefaultZOffset = 100.0f;

	/** Horizontal distance (cm) the geometry centre must sit from the actor pivot before the marker
	 *  anchors over the geometry instead of over the pivot. Below this the marker keeps the pivot's
	 *  XY, so a twin whose mesh is already centred on its own pivot is completely unaffected.
	 *  Set to 0 to always anchor to the geometry. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Twin Marker")
	float MarkerHorizontalAnchorDeadzone = 100.0f;

	// MarkerRestRelativeLocation (AMarkerActor) is cached by UpdateMarkerAnchorOffset: Z is the
	// height above the geometry's top; XY is zero unless an anchor tier moved it.

	/** The twin's geometry bounds in ACTOR-LOCAL space, cached by UpdateMarkerAnchorOffset from
	 *  the spawned visual model. Invalid until a visual model with real bounds loads.
	 *
	 *  Stored local rather than world deliberately: a twin re-applies its own transform from Spacetime on
	 *  every metadata insert/update — and a reconnect's initial sync re-delivers the whole metadata
	 *  snapshot to surviving actors — so a cached world point would go stale on every reconnect.
	 *  A local box also swings correctly when the actor's rotation is set again, because the
	 *  geometry is an attached child that swings with it. */
	FBox GeometryLocalBounds = FBox(ForceInit);

private:

	/** Look up this twin's metadata row from the Spacetime client cache */
	FTTcTurboTwinMetadataType GetMetadataFromCache() const;

	/**
	 * Re-apply this actor's world transform from the twin's `twin_position` row
	 * (the authoritative pose table — turbotwin_metadata's geo_location_* /
	 * orientation_* columns still exist but nothing writes them).
	 *
	 * Static mode only; the caller owns the mode gate. Broadcasts
	 * OnLocationAppliedFromMetadata on success so downstream placement (terrain
	 * snap) re-applies on top of the raw geo coordinate.
	 *
	 * @return false when the twin has no position row yet (unplaced, or the row
	 *         hasn't arrived over the subscription) — the actor is left alone.
	 */
	bool ApplyStaticPoseFromCache();

	/** Current status of the twin (Added, Modified, Removed, etc.) */
	UPROPERTY(VisibleAnywhere, Category = "Twin Data")
	EFileTreeChange Status = EFileTreeChange::None;

	/** Subscription handles for this twin */
	UPROPERTY()
	TArray<FString> SubscriptionHandles;

	/** Cached manager reference */
	UPROPERTY()
	USTDBConnectionManager* STDBManager;

	// This function will be called when the session is fully ready (connected + global subscriptions applied).
	UFUNCTION()
	void OnSTDBSessionReady(const FString& InConnectionName);

	// A helper function to avoid duplicating the subscription logic.
	void InitiateSubscription();

public:
	/** Re-subscribes to per-twin data on the current connection. Called after token-refresh reconnect. */
	void ResubscribeToTwinData();

	UPROPERTY()
	FString ConnectionName;

	UFUNCTION()
	bool IsTwinMoving() const { return bIsTwinMoving; }

	/**
	 * @brief How fast this twin is moving on screen, in Unreal world units per second (cm/s).
	 *
	 * Nothing is computed here: the value is read straight off the dynamic-twin transform
	 * playback, so it is the RENDERED motion (the velocity of the drawn pose that actually drives
	 * the actor), not a raw telemetry-derived estimate. That is what animation should match: wheel
	 * spin or tread scroll driven by this value stays in step with what the viewer sees.
	 *
	 * Returns a zero vector for twins that have no playback (Static or None location mode, and
	 * Dynamic twins that have not received a transform update yet): nothing is moving them.
	 *
	 * The Z component is zeroed while dynamic twins are clamped to the terrain, because the clamp
	 * rewrites Z after the playback on every frame, which makes the drawn Z terrain noise (and
	 * Cesium tile LOD pops) rather than motion. XY is unaffected.
	 *
	 * For start/stop state (motion badges, idle particles) prefer the
	 * ITurboTwinListener::OnTwinMovingChanged event over polling this.
	 *
	 * @return The twin's rendered velocity in cm/s.
	 */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Twins", meta = (DisplayName = "Get Twin Velocity", Keywords = "turbotwin twin velocity speed motion moving rendered playback"))
	FVector GetTwinVelocity() const;

private:
	/** True while the actor is displacing in XY. Held for ~one transform-update
	    interval after the last displacement so it doesn't flicker false between
	    updates (the far-path snap only moves the actor on the frame a new target
	    arrives, and the cluster manager samples this on its own timer). */
	bool bIsTwinMoving = false;

	/** FPlatformTime timestamp of the last frame the actor displaced in XY. */
	double LastMovementTime = -1.0;

	/** Recompute bIsTwinMoving from this frame's XY displacement. */
	void UpdateMovementFlag(const FVector& OldPos, const FVector& NewPos);

	/**
	 * @brief The single writer of bIsTwinMoving, so every transition is observable.
	 *
	 * Assigning the flag directly would make the ITurboTwinListener::OnTwinMovingChanged event
	 * miss transitions, so all writes go through here. Returns immediately when the value is
	 * unchanged (which is the common case, every frame of a steady state), and otherwise hands
	 * the transition to USTDBSubscriptionManager for routing to this twin's listeners. No polling
	 * and no per-frame dispatch.
	 *
	 * @param bNewMoving The freshly computed movement state.
	 */
	void SetTwinMoving(bool bNewMoving);
};
