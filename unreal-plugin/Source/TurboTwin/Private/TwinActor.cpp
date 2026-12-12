// Copyright 2026 Arvikasoft.


#include "TwinActor.h"
#include "DrawDebugHelpers.h"
#include "TurboTwinSubsystem.h"
#include "Clustering/TwinIconClusterManager.h"
#include "Helpers/STDBHelperUtilities.h"
#include "STDBFunctionLibrary.h"
#include "ModuleBindings/Tables/TTcTurbotwinMetadataTable.g.h"
#include "ModuleBindings/Tables/TTcTwinPositionTable.g.h"
#include "Engine/World.h"
#include "Handlers/LogHandler.h"
#include "TurboTwinInterface.h"
#include "Kismet/KismetMathLibrary.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"
#include "Widgets/TwinManagerWidget.h"
#include "Handlers/TwinFunctionLibrary.h"
#include "JsonHelperDTDL.h"
#include "DigitalTwinManager.h"
#include "Handlers/WorkspaceUtility.h"
#include "GeoreferencingFunctionLib.h"
#include "GeoReferencingSystem.h"
#include "Misc/TransactionObjectEvent.h"
#include "TurboTwinListener.h"
#include "ModuleBindings/Types/TTcComplexValueType.g.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "Components/TwinVisualModelComponent.h"
#include "UI/Widgets/DefaultIconWidget.h"
#include "Components/Geospatial/GeoVisualComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Widgets/TwinIconWidget.h"
#include "System/AssetMountSubsystem.h"
#include "Engine/GameInstance.h"

#if WITH_EDITOR
#include <Selection.h>
#include "Editor/EditorEngine.h"
#include "Events/TurboTwinEditorEvents.h"
#endif

// Sets default values
ATwinActor::ATwinActor()
{
 	// Tick enabled on-demand for Dynamic twins (transform playback).
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	// Scene root at scale 1.0 — attached actors (USD models) inherit this, not the mesh scale
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

	// No mesh component: the twin's visual is always a separate
	// asset actor attached to SceneRoot, and picking goes through the marker.

	// ActorUI is created and configured by AMarkerActor (screen space, no overlaps, tick
	// off until an icon attaches); it only needs a parent here.
	ActorUI->SetupAttachment(SceneRoot);

	RelationshipVisualiser = CreateDefaultSubobject<URelationshipVisualiserComponent>(TEXT("RelationshipVisualiser"));
}

void ATwinActor::BeginDestroy()
{
	Super::BeginDestroy();
}

void ATwinActor::SetActorHiddenInGame(bool bNewHidden)
{
	Super::SetActorHiddenInGame(bNewHidden);

	// Propagate to attached child actors (e.g. ATwinAssetActor)
	TArray<AActor*> AttachedActors;
	GetAttachedActors(AttachedActors);
	for (AActor* Child : AttachedActors)
	{
		if (Child)
		{
			Child->SetActorHiddenInGame(bNewHidden);
		}
	}

	// Geo shapes are not attached (absolute geo coordinates), so propagate explicitly.
	if (UGeoVisualComponent* GeoVisualComp = FindComponentByClass<UGeoVisualComponent>())
	{
		GeoVisualComp->RefreshVisibility();
	}
}

bool ATwinActor::Interact()
{
	return true;
}

void ATwinActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Unsubscribe from metadata updates
	UnsubscribeFromTwinUpdates();

	if (GEngine)
	{
		if (USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>())
		{
			SubManager->OnTableSubscriptionApplied.RemoveDynamic(this, &ATwinActor::HandleTwinDataSubscriptionApplied);
			SubManager->UnsubscribeFromTwinData(this->TwinId, this);
			// Unregister from transform updates via unified ITurboTwinListener interface
			SubManager->UnregisterListener(this);
		}

		// Leave the registry entry alone when a replacement actor already claimed this id.
		if (UTurboTwinSubsystem* TurboTwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
		{
			TurboTwinSubsystem->UnregisterTwinActorIfCurrent(TwinId, this);
		}
	}

	if (bBoundSceneNodeRefresh)
	{
		if (UGameInstance* GameInstance = GetGameInstance())
		{
			if (UTurboTwinAssetMountSubsystem* MountSubsystem = GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>())
			{
				MountSubsystem->OnAssetSceneNodesReady.RemoveAll(this);
			}
		}
	}

	Super::EndPlay(EndPlayReason);
}

FString ATwinActor::GetListenerTwinId() const
{
	return TwinId;
}

void ATwinActor::OnTwinDataUpdated_Implementation(const FTTcDigitalTwinType& TwinData)
{
	UE_LOG(LogTemp, Verbose, TEXT("Actor for TwinId %s was updated."), *TwinId);
	//TwinId_s = TwinData.UserDefinedId;
}

void ATwinActor::OnTwinDataDeleted_Implementation(const FTTcDigitalTwinType& OldData)
{
	//UE_LOG(LogTemp, Log, TEXT("Actor for TwinId %llu is being destroyed."), OldData.twin_id);
	Destroy();
}

void ATwinActor::OnTwinPropertyInserted_Implementation(const FString& PropertyName, const FTTcSchemaValueType& SchemaType)
{
	UE_LOG(LogTemp, Log, TEXT("New property %s added to Twin %s"), *PropertyName, *TwinId);
		/*if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Boolean) {
			DebugTwinData.Properties.Add(Param);
		}*/
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Byte) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_byte"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Bytes) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_bytes"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Date) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_date"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::DateTime) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_datetime"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Decimal) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_decimal"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Double) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_double"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Duration) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_duration"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Float) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_float"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Long) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_long"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Short) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_short"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Integer) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_integer"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Long) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_long"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::String) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_string"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Time) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_time"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::UnsignedShort) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_unsigned_short"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::UnsignedInteger) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_unsigned_integer"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::UnsignedLong) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_unsigned_long"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::UnsignedByte) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_unsigned_byte"));
		//}
		//else if (SchemaType.GetAsPrimitive() == ETTcPrimitiveSchemaTypeType::Uuid) {
		//	OutCapabilities.RequiredPropertyTables.Add(TEXT("primitive_property_uuid"));
		//}
		//// --- TODO: Add logic for complex types (Object, Map, Enum) ---
		//// else if (Prop.Schema == TEXT("Object")) { ... }
		//else {
		//	UE_LOG(LogTemp, Warning, TEXT("GetModelCapabilities: Unhandled property schema type for DTMI '%s'"), *Dtmi);
		//}
}

void ATwinActor::OnStringPropertyChanged_Implementation(const FString& InTwinId, FName PropertyName, const FString& NewValue)
{
	UE_LOG(LogTemp, Verbose, TEXT("Actor for TwinId %s was updated. New value is %s"), *InTwinId, *NewValue);

	// Broadcast to any listeners (e.g., Slate/UMG widgets for real-time UI updates)
	OnPropertyUpdated.Broadcast(PropertyName.ToString(), NewValue);

	// Update the icon widget label when a display-name candidate property changes.
	// Re-resolve instead of using NewValue directly so the candidate priority order
	// holds when a twin has more than one of them.
	if (USTDBFunctionLibrary::GetDisplayNamePropertyCandidates().Contains(PropertyName.ToString()))
	{
		RefreshDisplayNameLabel();
	}
}

void ATwinActor::RefreshDisplayNameLabel()
{
	if (!ActorUI)
	{
		return;
	}
	if (UTwinIconWidget* IconWidget = Cast<UTwinIconWidget>(ActorUI->GetUserWidgetObject()))
	{
		const FString DisplayName = USTDBFunctionLibrary::GetTwinDisplayName(TwinId);
		IconWidget->TwinName = FText::FromString(DisplayName.IsEmpty() ? TwinId : DisplayName);
		IconWidget->OnTwinNameFetched.Broadcast(IconWidget->TwinName);
	}
}

void ATwinActor::HandleTwinDataSubscriptionApplied(const FString& AppliedTwinId)
{
	if (AppliedTwinId == TwinId)
	{
		bTwinDataSubscribed = true;
		RefreshDisplayNameLabel();
	}
}

bool ATwinActor::IsReady() const
{
	if (!bTwinDataSubscribed)
	{
		return false;
	}
	const UTwinVisualModelComponent* Visual = FindComponentByClass<UTwinVisualModelComponent>();
	return !Visual || Visual->IsVisualSettled();
}

//~ Begin Telemetry Interface Implementation
void ATwinActor::OnTelemetryDoubleReceived_Implementation(const FString& TelemetryName, double Value, const FSpacetimeDBTimestamp& EventTime)
{
	UE_LOG(LogTemp, Verbose, TEXT("TwinActor %s: Received telemetry '%s' = %f"), *TwinId, *TelemetryName, Value);

	// Broadcast to any listeners (e.g., Slate widgets for real-time UI updates)
	OnTelemetryUpdated.Broadcast(TelemetryName, Value, EventTime);
}
//~ End Telemetry Interface Implementation

//~ Begin Complex Property Interface Implementation
void ATwinActor::OnComplexPropertyArrayReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcArrayValueType& Value)
{
	UE_LOG(LogTemp, Log, TEXT("TwinActor %s: Received Array property '%s'"), *TwinId, *PropertyName.ToString());
	// TODO: Implement Array property handling

	// Broadcast to notify listeners of property change
	OnPropertyUpdated.Broadcast(PropertyName.ToString(), TEXT("[Array]"));
}

void ATwinActor::OnComplexPropertyEnumReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcEnumValueType& Value)
{
	UE_LOG(LogTemp, Log, TEXT("TwinActor %s: Received Enum property '%s' (Tag: %d)"), *TwinId, *PropertyName.ToString(), static_cast<int32>(Value.Tag));
	// TODO: Implement Enum property handling - Value can be String or Integer type

	// Broadcast to notify listeners of property change
	OnPropertyUpdated.Broadcast(PropertyName.ToString(), TEXT("[Enum]"));
}

void ATwinActor::OnComplexPropertyMapReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcMapValueType& Value)
{
	UE_LOG(LogTemp, Log, TEXT("TwinActor %s: Received Map property '%s'"), *TwinId, *PropertyName.ToString());
	// TODO: Implement Map property handling

	// Broadcast to notify listeners of property change
	OnPropertyUpdated.Broadcast(PropertyName.ToString(), TEXT("[Map]"));
}

void ATwinActor::OnComplexPropertyObjectReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcObjectValueType& Value)
{
	UE_LOG(LogTemp, Log, TEXT("TwinActor %s: Received Object property '%s'"), *TwinId, *PropertyName.ToString());
	// TODO: Implement Object property handling

	// Broadcast to notify listeners of property change
	OnPropertyUpdated.Broadcast(PropertyName.ToString(), TEXT("[Object]"));
}

void ATwinActor::OnComplexPropertyGeospatialReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcGeospatialValueType& Value)
{
	UE_LOG(LogTemp, Log, TEXT("TwinActor %s: Received Geospatial property '%s'"), *TwinId, *PropertyName.ToString());

	// Lazy-init GeoVisualComponent (same pattern as UTwinVisualModelComponent)
	UGeoVisualComponent* GeoVisualComp = FindComponentByClass<UGeoVisualComponent>();
	if (!GeoVisualComp)
	{
		GeoVisualComp = NewObject<UGeoVisualComponent>(this);
		GeoVisualComp->RegisterComponent();
	}
	GeoVisualComp->HandleGeospatialProperty(PropertyName, Value);

	// Broadcast to notify listeners of property change
	OnPropertyUpdated.Broadcast(PropertyName.ToString(), TEXT("[Geospatial]"));
}

void ATwinActor::OnComplexPropertyScaledDecimalReceived_Implementation(const FString& InTwinId, FName PropertyName, const FTTcScaledDecimalValueType& Value)
{
	UE_LOG(LogTemp, Log, TEXT("TwinActor %s: Received ScaledDecimal property '%s'"), *TwinId, *PropertyName.ToString());
	// TODO: Implement ScaledDecimal property handling

	// Broadcast to notify listeners of property change
	OnPropertyUpdated.Broadcast(PropertyName.ToString(), TEXT("[ScaledDecimal]"));
}
//~ End Complex Property Interface Implementation

void ATwinActor::SetConnectionName(FString NewConnectionName)
{
	ConnectionName = NewConnectionName;
}

FString ATwinActor::GetConnectionName()
{
	return ConnectionName;
}

// Called when the game starts or when spawned
void ATwinActor::BeginPlay()
{
	Super::BeginPlay();

	// No marker for a twin with no location: no metadata row at all, or LocationMode
	// None. Such twins all sit at the project origin, and on a 10k project their 9k
	// markers clustered into one badge on top of a real asset. GetLocationMode()
	// defaults a missing row to Static, so check the row itself. The metadata insert
	// or update (-> Static) and first-transform (-> Dynamic) paths un-hide the marker
	// once a row with a location lands, so a spawn that beats the metadata sync is fine.
	{
		const FTTcTurboTwinMetadataType Metadata = GetMetadataFromCache();
		const bool bHasLocation = !Metadata.TwinId.IsEmpty()
			&& Metadata.LocationMode != ETTcLocationModeType::None;
		if (!bHasLocation && ActorUI)
		{
			ActorUI->SetVisibility(false);
		}
	}

	// Anchor the marker to the top of the twin's bounds (placeholder mesh for now;
	// re-runs via OnVisualModelLoaded once the visual model loads). Lives on the
	// base class so every twin subclass gets it, not just ATTwinActor.
	UpdateMarkerAnchorOffset();

	USTDBBackendSubsystem* BackendSubsystem = GEngine->GetEngineSubsystem<USTDBBackendSubsystem>();
	if (!ensure(BackendSubsystem)) return;

	// Check if the session is already ready (connected AND global subscriptions applied).
	// This is critical - we must wait for OnSessionReady, not just OnConnected,
	// because SubscribeToTwinData needs the DTDL cache to be populated by global subscription.
	if (BackendSubsystem->IsSessionReady())
	{
		// Session is ready, we can subscribe right away.
		UE_LOG(LogTemp, Verbose, TEXT("Actor %s: Session is already ready. Subscribing immediately."), *TwinId);
		InitiateSubscription();
	}
	else
	{
		// If not, we need to wait for OnSessionReady (fires after global DTDL subscription applies).
		UE_LOG(LogTemp, Verbose, TEXT("Actor %s: Session not ready. Waiting for OnSessionReady signal."), *TwinId);
		BackendSubsystem->OnSessionReady.AddDynamic(this, &ATwinActor::OnSTDBSessionReady);
	}
}

#if WITH_EDITOR
void ATwinActor::PostTransacted(const FTransactionObjectEvent& TransactionEvent)
{
	Super::PostTransacted(TransactionEvent);

	if (TransactionEvent.HasPendingKillChange())
	{
		return;
	}

	UpdateTwinCoordinates();
}
#endif

void ATwinActor::OnSTDBSessionReady(const FString& InConnectionName)
{
	UE_LOG(LogTemp, Verbose, TEXT("Actor %s: Received OnSessionReady signal. Now initiating subscription."), *TwinId);

	// The session is now ready (connected + global subscriptions applied), so we can subscribe.
	InitiateSubscription();

	// IMPORTANT: Clean up the binding so this function isn't called again unnecessarily.
	USTDBBackendSubsystem* BackendSubsystem = GEngine->GetEngineSubsystem<USTDBBackendSubsystem>();
	if (BackendSubsystem)
	{
		BackendSubsystem->OnSessionReady.RemoveDynamic(this, &ATwinActor::OnSTDBSessionReady);
	}
}

void ATwinActor::InitiateSubscription()
{
	USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
	if (ensure(SubManager))
	{
		// Refresh the icon label once this twin's per-twin data has fully
		// applied — per-row property events can beat the twin_property cache
		// (see RefreshDisplayNameLabel). AddUnique: Resubscribe re-enters here.
		SubManager->OnTableSubscriptionApplied.AddUniqueDynamic(this, &ATwinActor::HandleTwinDataSubscriptionApplied);
		SubManager->SubscribeToTwinData(this->TwinId, this);
	}

	// Subscribe to metadata updates for coordinate changes
	SubscribeToTwinUpdates();

	// Handle metadata that already exists in cache. The global subscription fires OnInsert
	// before actors are spawned, so OnMetadataInserted_Implementation is never called for
	// pre-existing twins. Process cached metadata now to register Dynamic twins for transform
	// updates and set Static twin positions.
	FTTcTurboTwinMetadataType CachedMetadata = GetMetadataFromCache();
	if (!CachedMetadata.TwinId.IsEmpty())
	{
		UE_LOG(LogTemp, Log, TEXT("[TwinActor %s] Found existing metadata in cache, processing as insert"), *TwinId);
		OnMetadataInserted_Implementation(TwinId, CachedMetadata);
	}

	// Load visual model from Spacetime associations (if configured)
	LoadVisualModel();
}

void ATwinActor::ResubscribeToTwinData()
{
	UE_LOG(LogTemp, Log, TEXT("[TwinActor %s] Re-subscribing to per-twin data after reconnect"), *TwinId);

	// Re-subscribe to per-twin tables (properties, complex properties, telemetry) on the new connection.
	// This is the same logic as InitiateSubscription but without the visual model reload
	// (the mesh/model is already loaded and doesn't depend on the DB connection).
	USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>();
	if (SubManager)
	{
		SubManager->SubscribeToTwinData(this->TwinId, this);
	}

	// Re-subscribe to metadata updates
	SubscribeToTwinUpdates();
}

// Forward declaration — defined below OnMetadataInserted
static bool ClampToTerrain(const UWorld* World, const AActor* IgnoreActor, FVector& InOutLocation, const FString& DebugLabel, float PivotOffset = 0.0f, const AActor* IgnoreVisualModel = nullptr);

// The visual model's world box, measured from its MESHES. A skeletal component with a physics
// asset reports bounds built from its posed physics bodies, and the auto-generated capsules on our
// vehicle rigs overhang the tyres by up to ~70 cm and change shape as the wheels spin. Measured
// that way, terrain-clamped vehicles floated, their markers hung metres above the roof and the
// follow camera bobbed. Skinned components count with their asset's imported bounds instead (the
// engine's own fixed-skel-bounds branch), placed at the component's CURRENT transform so rendition
// corrections and clamp moves still register. Rendering keeps the posed bounds, so a raised tray
// is never culled. Same component filter as AActor::GetComponentsBoundingBox(bNonColliding=true).
// WorldToSpace measures in another frame (the twin's own, for the terrain clamp); null = world.
// Ignores root-bone translation; a rig whose clip moves its root would need RootOffset.
static FBox MeasureVisualGeometry(const AActor* VisualActor, const FTransform* WorldToSpace = nullptr)
{
	FBox Box(ForceInit);
	if (!VisualActor)
	{
		return Box;
	}
	VisualActor->ForEachComponent<UPrimitiveComponent>(false, [&Box, WorldToSpace](const UPrimitiveComponent* Prim)
	{
		if (!Prim->IsRegistered())
		{
			return;
		}
		const FTransform ComponentToSpace = WorldToSpace
			? Prim->GetComponentTransform() * *WorldToSpace
			: Prim->GetComponentTransform();
		const USkinnedMeshComponent* Skinned = Cast<USkinnedMeshComponent>(Prim);
		// World space reads the bounds the engine already keeps; another frame recomputes
		// them, which only the once-per-model terrain measurement asks for.
		const FBox PrimBox = (Skinned && Skinned->GetSkinnedAsset())
			? Skinned->GetSkinnedAsset()->GetBounds().TransformBy(ComponentToSpace).GetBox()
			: (WorldToSpace ? Prim->CalcBounds(ComponentToSpace) : Prim->Bounds).GetBox();
		// A mesh with a broken description (a runtime glTF import Interchange rejected) reports
		// garbage bounds around 1e21 cm. Unioned in, it sent the focus camera past the world
		// limit and the renderer's view-matrix precision check fired.
		if (PrimBox.ContainsNaN() || PrimBox.GetExtent().GetMax() > UE_LARGE_HALF_WORLD_MAX)
		{
			// Bounds are measured often (centre, camera, clamp), so warn once per session.
			static bool bWarned = false;
			UE_CLOG(!bWarned, LogTemp, Warning, TEXT("TwinActor: ignoring out-of-world bounds of %s (extent %s)"),
				*Prim->GetPathName(), *PrimBox.GetExtent().ToString());
			bWarned = true;
			return;
		}
		Box += PrimBox;
	});
	return Box;
}

// Pivot-to-mesh-bottom distance along the twin's OWN up axis, for the terrain clamp. Measured in the
// twin's frame, not as a world-Z difference: a twin tilted by its stream's pitch/roll when this runs
// hangs a corner low, and since the offset is measured once and reused, a world-Z measurement left
// that twin floating by the tilt's drop (14-32 cm on identical haul trucks) on level ground.
// Zeroes the model's relative location first, as both clamp paths always did.
static bool MeasureTerrainPivotOffset(const AActor* Twin, AActor* ModelActor, float& OutOffset)
{
	ModelActor->SetActorRelativeLocation(FVector::ZeroVector);
	const FTransform WorldToTwin = FTransform(Twin->GetActorQuat(), Twin->GetActorLocation()).Inverse();
	const FBox LocalBounds = MeasureVisualGeometry(ModelActor, &WorldToTwin);
	if (!LocalBounds.IsValid || LocalBounds.GetSize().Z <= 1.0f)
	{
		return false;
	}
	OutOffset = -LocalBounds.Min.Z;
	return true;
}

// ----- FTwinTransformPlayback (the same rule as the Bevy viewer's StreamState) -----

namespace TwinPlayback
{
	/** Sample buffer depth: at 5 s cadence about 5 min, more than delay + velocity window need. */
	constexpr int32 MaxSamples = 64;
	/** Coast velocity: newest sample vs the oldest one within this window. */
	constexpr double VelWindowSecs = 12.0;
	/** Below this event-time span a finite difference is mostly jitter: keep the last velocity. */
	constexpr double MinVelSpanSecs = 0.4;
	/** Playback delay floor and ceiling behind the live edge. */
	constexpr double MinDelaySecs = 2.5;
	constexpr double MaxDelaySecs = 15.0;
	/** Delay = this x the longest recent gap: the 25 % covers write and arrival jitter, so the
	    clock reaches the newest sample only when the next one is overdue. */
	constexpr double DelayPerGap = 1.25;
	/** Gaps older than this (event-time seconds behind the newest sample) no longer count. */
	constexpr double CadenceWindowSecs = 60.0;
	/** The delay is lowered only once the gaps call for less than this fraction of it. */
	constexpr double DelayLowerBelow = 0.8;
	/** While the next sample is not yet overdue, the clock brakes over this many seconds before
	    the newest sample instead of running past it on a guess. */
	constexpr double BrakeSecs = 0.5;
	/** Rate-servo authority: playback runs within plus or minus this fraction of real time. */
	constexpr double ServoGain = 0.1;
	/** Clock error (seconds) at which the servo reaches full authority. */
	constexpr double ServoHorizonSecs = 2.0;
	/** Coast past the newest sample in an outage at most this far, then hold. */
	constexpr double MaxCoastSecs = 10.0;
	/** Short blend rounding the velocity corners at samples (and after a coast). */
	constexpr double CornerTauSecs = 0.15;
}

void FTwinTransformPlayback::Push(double EventTime, const FVector& Position, const FQuat& Rotation, double Now)
{
	if (Samples.Num() == 0)
	{
		DrawnPosition = Position;
		DrawnRotation = Rotation;
		Append({EventTime, Position, Rotation}, Now);
		return;
	}
	const FSample& Newest = Samples.Last();
	if (EventTime == Newest.EventTime)
	{
		// The same instant rewritten (an idempotent re-send): take the pose.
		Samples.Last().Position = Position;
		Samples.Last().Rotation = Rotation;
		return;
	}
	if (EventTime < Newest.EventTime)
	{
		// A late replay of an older row: merging it would pull the playback backward.
		return;
	}
	// An unchanged position is kept: the twin stood still until this event time.
	const double PrevTime = Newest.EventTime;
	ObserveGap(EventTime, EventTime - PrevTime);
	// Back from a coast past the newest sample: the drawn pose becomes a knot, so the twin heads
	// from where it IS to the new sample instead of being pulled back onto the old track.
	if (Cursor.IsSet() && Cursor.GetValue() > PrevTime && Cursor.GetValue() < EventTime)
	{
		Samples.Add({Cursor.GetValue(), DrawnPosition, DrawnRotation});
	}
	Append({EventTime, Position, Rotation}, Now);
}

void FTwinTransformPlayback::Append(const FSample& Sample, double Now)
{
	Samples.Add(Sample);
	NewestArrival = Now;
	// A while, not an if: Push can add a knot with Samples.Add before this sample.
	while (Samples.Num() > TwinPlayback::MaxSamples)
	{
		Samples.RemoveAt(0);
	}
}

void FTwinTransformPlayback::ObserveGap(double EventTime, double Gap)
{
	Gaps.Emplace(EventTime, Gap);
	while (Gaps.Num() > 0 && EventTime - Gaps[0].Key > TwinPlayback::CadenceWindowSecs)
	{
		Gaps.RemoveAt(0);
	}
	// Only the servo's set-point moves, never the clock, so the drawn position cannot jump.
	const double Want = FMath::Clamp(TwinPlayback::DelayPerGap * Cadence(), TwinPlayback::MinDelaySecs, TwinPlayback::MaxDelaySecs);
	if (Want > Delay || Want < TwinPlayback::DelayLowerBelow * Delay)
	{
		Delay = Want;
	}
}

double FTwinTransformPlayback::Cadence() const
{
	double Longest = 0.0;
	for (const TPair<double, double>& G : Gaps)
	{
		Longest = FMath::Max(Longest, G.Value);
	}
	return Longest;
}

FTwinTransformPlayback::FSample FTwinTransformPlayback::SampleAt(double T) const
{
	if (T <= Samples[0].EventTime)
	{
		return Samples[0];
	}
	for (int32 i = 1; i < Samples.Num(); ++i)
	{
		const FSample& B = Samples[i];
		if (T <= B.EventTime)
		{
			const FSample& A = Samples[i - 1];
			const double Span = B.EventTime - A.EventTime;
			const double Alpha = Span <= UE_DOUBLE_SMALL_NUMBER ? 1.0 : (T - A.EventTime) / Span;
			return {T, FMath::Lerp(A.Position, B.Position, Alpha), FQuat::Slerp(A.Rotation, B.Rotation, Alpha)};
		}
	}
	return Samples.Last();
}

void FTwinTransformPlayback::Advance(double Dt, double Now)
{
	if (Samples.Num() == 0 || Dt <= 0.0)
	{
		return;
	}
	const FSample& Newest = Samples.Last();

	// Coast velocity, for an outage only: newest sample vs the oldest inside the window.
	for (const FSample& S : Samples)
	{
		if (Newest.EventTime - S.EventTime <= TwinPlayback::VelWindowSecs)
		{
			const double Span = Newest.EventTime - S.EventTime;
			if (Span >= TwinPlayback::MinVelSpanSecs)
			{
				CoastVelocity = (Newest.Position - S.Position) / Span;
			}
			break;
		}
	}

	// The delayed live edge on the event timeline. It jumps with arrival jitter, so it is only
	// the servo's set-point, never a position.
	const double Age = Now - NewestArrival;
	const double TargetTime = Newest.EventTime + Age - Delay;
	// The next sample is overdue (an outage): only then may the clock run past the newest
	// sample. An unknown cadence counts as not overdue.
	const double Gap = Cadence();
	const bool bOverdue = Gap > 0.0 && Age > TwinPlayback::DelayPerGap * Gap;
	double C;
	if (!Cursor.IsSet())
	{
		C = TargetTime; // first frame: place the clock
	}
	else
	{
		C = Cursor.GetValue();
		const double Err = TargetTime - C;
		double Speed = 1.0 + TwinPlayback::ServoGain * FMath::Clamp(Err / TwinPlayback::ServoHorizonSecs, -1.0, 1.0);
		if (!bOverdue)
		{
			// Out of data but the next sample is on its way: slow down into the newest sample.
			Speed = FMath::Min(Speed, FMath::Max((Newest.EventTime - C) / TwinPlayback::BrakeSecs, 0.0));
		}
		C += Dt * Speed; // Speed in [0, 1.1]: monotone by construction
	}
	Cursor = C;

	FVector TargetPos;
	FQuat TargetRot;
	if (C <= Newest.EventTime)
	{
		const FSample S = SampleAt(C);
		TargetPos = S.Position;
		TargetRot = S.Rotation;
	}
	else
	{
		TargetPos = Newest.Position + CoastVelocity * FMath::Min(C - Newest.EventTime, TwinPlayback::MaxCoastSecs);
		TargetRot = Newest.Rotation;
	}

	const double Alpha = 1.0 - FMath::Exp(-Dt / TwinPlayback::CornerTauSecs);
	const FVector Next = FMath::Lerp(DrawnPosition, TargetPos, Alpha);
	DrawnVelocity = (Next - DrawnPosition) / Dt;
	DrawnPosition = Next;
	DrawnRotation = FQuat::Slerp(DrawnRotation, TargetRot, Alpha);
}

void ATwinActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// Transform playback for Dynamic twins.
	// The flag is cleared HERE rather than unconditionally at the top of Tick: without playback
	// (Static twins) there is nothing displacing the actor, while every other path below ends in
	// UpdateMovementFlag, which recomputes the flag for this frame anyway. Clearing it
	// unconditionally first would make every moving frame look like a stop followed by a start,
	// and OnTwinMovingChanged fires on transitions.
	if (!Playback || !Playback->HasSamples())
	{
		SetTwinMoving(false);
		return;
	}

	FTwinTransformPlayback& P = *Playback;
	P.Advance(DeltaTime, FPlatformTime::Seconds());
	FVector CurrentPos = P.DrawnPosition;

	// Distance LOD: beyond FarDistanceThreshold, skip the terrain clamp (saves perf at scale).
	// Hysteresis: once far, must come within 90% of threshold to become near again (prevents oscillation)
	bool bFarAway = false;
	if (const UWorld* World = GetWorld())
	{
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			if (const APawn* ViewPawn = PC->GetPawn())
			{
				const float DistSq = FVector::DistSquared(GetActorLocation(), ViewPawn->GetActorLocation());
				const float Threshold = UTurboTwinSettings::Get()->FarDistanceThreshold * 3.0f; // TODO: We are using this as it didn't look pretty in one of the project. We might wanna revert it to only use FarDistanceThreshold.
				const float EffectiveThreshold = bWasFarAway ? Threshold * 0.9f : Threshold;
				bFarAway = DistSq > FMath::Square(EffectiveThreshold);
				bWasFarAway = bFarAway;
			}
		}
	}

	// Terrain clamp: after playback, snap Z to terrain every frame (no Z interpolation)
	// Keep last good Z if clamp fails (Cesium tile LOD change)
	const UTurboTwinSettings* TTSettings = GetDefault<UTurboTwinSettings>();
	if (!bFarAway && TTSettings && TTSettings->bEffectiveClampDynamicTwinsToTerrain)
	{
		// Lazy-compute the pivot-to-bottom offset once per model (same measurement as the load path).
		if (!bTerrainPivotOffsetValid)
		{
			if (AActor* ModelActor = GetVisualModelActor())
			{
				bTerrainPivotOffsetValid = MeasureTerrainPivotOffset(this, ModelActor, TerrainPivotOffset);
			}
		}

		if (!ClampToTerrain(GetWorld(), this, CurrentPos, TwinId, TerrainPivotOffset, GetVisualModelActor()))
		{
			CurrentPos.Z = GetActorLocation().Z;
		}
	}

	const FVector PrevPos = GetActorLocation();
	SetActorLocation(CurrentPos);
	UpdateMovementFlag(PrevPos, CurrentPos);
	SetActorRotation(P.DrawnRotation);

	// Update relationship visuals if selected
	if (bSelected && RelationshipVisualiser)
	{
		RelationshipVisualiser->UpdateVisualMeshCoordinates(CurrentPos);
	}
}

void ATwinActor::UpdateMovementFlag(const FVector& OldPos, const FVector& NewPos)
{
	const double Now = FPlatformTime::Seconds();

	// XY only: the terrain clamp rewrites Z every frame, and a Cesium tile LOD swap
	// can pop the clamped Z without the twin actually going anywhere.
	if (FVector::DistSquared2D(OldPos, NewPos) > FMath::Square(1.0f))
	{
		LastMovementTime = Now;
	}

	// Hold the flag for about one sample interval, so a short brake into the newest
	// sample (while the next one is on its way) does not flicker it false mid-journey.
	const double Grace = FMath::Max(0.5, Playback->Cadence());
	SetTwinMoving((LastMovementTime >= 0.0) && (Now - LastMovementTime) < Grace);
}

void ATwinActor::SetTwinMoving(bool bNewMoving)
{
	if (bIsTwinMoving == bNewMoving)
	{
		return;
	}

	bIsTwinMoving = bNewMoving;

	if (TwinId.IsEmpty())
	{
		return;
	}

	// Route the transition through the subscription manager so it reaches this twin's listeners
	// through the same dispatch as every other twin event, instead of a second event path.
	if (GEngine)
	{
		if (USTDBSubscriptionManager* SubManager = GEngine->GetEngineSubsystem<USTDBSubscriptionManager>())
		{
			SubManager->NotifyTwinMovingChanged(TwinId, bIsTwinMoving);
		}
	}
}

FVector ATwinActor::GetTwinVelocity() const
{
	// No playback means nothing is driving this actor (Static/None location mode, or a Dynamic
	// twin still waiting for its first transform), so the rendered velocity is exactly zero.
	if (!Playback)
	{
		return FVector::ZeroVector;
	}

	FVector Velocity = Playback->DrawnVelocity;

	// With the terrain clamp on, Tick rewrites Z after the playback on every frame, so the drawn
	// Z is terrain noise rather than motion. Report planar velocity only in that configuration.
	const UTurboTwinSettings* TTSettings = GetDefault<UTurboTwinSettings>();
	if (TTSettings && TTSettings->bEffectiveClampDynamicTwinsToTerrain)
	{
		Velocity.Z = 0.0;
	}

	return Velocity;
}

bool ATwinActor::ShouldTickIfViewportsOnly() const
{
	return true;
}

void ATwinActor::ToggleHighlight(bool bHighlight, const FString& TwinIdRef)
{
}

void ATwinActor::OnActorSelected(int32 SelectedActorsCount)
{
//
//	FDTDLTwin& DTDLTwinData = GetMutableTwinData();
//	if (IsTwinDataValid(DTDLTwinData))
//	{
//		VisualizeRelationships(true);
//		bSelected = true;
//
//		OnTwinSelectedEvent(DTDLTwinData.TwinId);
//
//#if WITH_EDITOR
//		if (SelectedActorsCount == 1)
//		{
//			AActor* ManagerActor = UGameplayStatics::GetActorOfClass(this, ADigitalTwinManager::StaticClass());
//			if (ManagerActor != nullptr)
//			{
//				ADigitalTwinManager* Manager = Cast<ADigitalTwinManager>(ManagerActor);
//				if (Manager != nullptr)
//				{
//					Manager->SetTwinSelected(DTDLTwinData.TwinId);
//				}
//			}
//		}
//#endif
//	}
//	else
//	{
//		Handlers::LogHandler::AddMessageToLog("OnActorSelected::Failed to get valid Twin Data from twin:" + GetTwinId(), ELogMessageType::Error);
//	}
}

void ATwinActor::OnSelectionNone()
{
	RelationshipVisualiser->OnUnVisualize();
	bSelected = false;
}

void ATwinActor::CallUpdateRelationships(int32 LastTwinIndex, bool bEditor)
{
	TwinIndex = LastTwinIndex;
	bIsEditor = bEditor;
}

void ATwinActor::UpdateRelationships()
{
	// With Spacetime, relationships are fetched directly from cache via GetRelationships()
	// This function is kept for API compatibility but refreshes visualization
	VisualizeRelationships(true);
}

void ATwinActor::SetSimplePropertyValueByName(const FString& PropertyName, const FString& Value)
{
	// With Spacetime, property updates should be done via Spacetime reducers
	// TODO: Implement using USTDBFunctionLibrary::UpdateTwinProperty or similar reducer call
	Handlers::LogHandler::AddMessageToLog("SetSimplePropertyValueByName::Not yet implemented for Spacetime - use Spacetime reducers directly", ELogMessageType::Warning);
}

void ATwinActor::SetSimplePropertyValueByPropertyAndValueName(const FString& PropertyName, const FString& ValueName, const FString& Value)
{
	// With Spacetime, property updates should be done via Spacetime reducers
	// TODO: Implement using USTDBFunctionLibrary::UpdateTwinProperty or similar reducer call
	Handlers::LogHandler::AddMessageToLog("SetSimplePropertyValueByPropertyAndValueName::Not yet implemented for Spacetime - use Spacetime reducers directly", ELogMessageType::Warning);
}

void ATwinActor::SetStatus(EFileTreeChange newStatus)
{
	Status = newStatus;
}

EFileTreeChange ATwinActor::GetStatus() const
{
	return Status;
}

void ATwinActor::RemoveRelationshipVisuals()
{
	RelationshipVisualiser->OnUnVisualize();
	bRelationshipsHighlighted = false;
}

bool ATwinActor::IsRelationshipsHighlighted()
{
	return bRelationshipsHighlighted;
}

bool ATwinActor::IsTwinDataValid(const FTTcDigitalTwinType& InTwinData) const
{
	return !InTwinData.TwinId.IsEmpty();
}

FTTcDigitalTwinType ATwinActor::GetTwinData(bool& bSuccess) const
{
	FTTcDigitalTwinType OutTwin;
	bSuccess = USTDBFunctionLibrary::GetTwinById(TwinId, OutTwin, ConnectionName);

	if (!bSuccess)
	{
		Handlers::LogHandler::AddMessageToLog("GetTwinData::Twin not found in Spacetime cache: " + TwinId, ELogMessageType::Warning);
	}

	return OutTwin;
}

void ATwinActor::OnHideWidget_Implementation()
{
	ToggleHighlight(false, "");
}

UStaticMesh* ATwinActor::GetVisualizerMesh()
{
	return VisualizerMesh;
}

void ATwinActor::VisualizeRelationships(bool bSingleTwin)
{
	RelationshipVisualiser->OnUnVisualize();

	if (RelationshipVisualiser)
	{
		// Load default cylinder mesh if VisualizerMesh is not set
		UStaticMesh* MeshToUse = VisualizerMesh;
		if (!MeshToUse)
		{
			MeshToUse = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
			if (!MeshToUse)
			{
				Handlers::LogHandler::AddMessageToLog("VisualizeRelationships::Failed to load default cylinder mesh", ELogMessageType::Error);
				return;
			}
		}

		RelationshipVisualiser->UpdateVisualMeshCoordinates(GetActorLocation());
		RelationshipVisualiser->GenerateVisualization(this, ConnectionName, TwinId, MeshToUse, bSingleTwin);
		bRelationshipsHighlighted = true;
	}
}

void ATwinActor::VisualizeRelationship(const FString& TargetTwinActorId)
{
	RelationshipVisualiser->OnUnVisualize();
	UTurboTwinSubsystem* TurboTwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();
	ATwinActor* TargetTwinActor;

	if (TurboTwinSubsystem && TurboTwinSubsystem->GetTwinActorInSceneById(TargetTwinActorId, TargetTwinActor))
	{
		// Load default cylinder mesh if VisualizerMesh is not set
		UStaticMesh* MeshToUse = VisualizerMesh;
		if (!MeshToUse)
		{
			MeshToUse = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
			if (!MeshToUse)
			{
				Handlers::LogHandler::AddMessageToLog("VisualizeRelationship::Failed to load default cylinder mesh", ELogMessageType::Error);
				return;
			}
		}

		bool bSuccess;
		FTTcDigitalTwinType TwinData = GetTwinData(bSuccess);
		if (bSuccess && IsTwinDataValid(TwinData))
		{
			RelationshipVisualiser->GenerateVisualizationSingle(this, TargetTwinActor, TwinData, MeshToUse);
		}
		else
		{
			Handlers::LogHandler::AddMessageToLog("VisualizeRelationship::Failed to get valid Twin Data from twin: " + GetTwinId(), ELogMessageType::Error);
		}
	}
	else
	{
		Handlers::LogHandler::AddMessageToLog("VisualizeRelationship::Failed to find TwinActor with ID: " + TargetTwinActorId, ELogMessageType::Error);
	}
}

void ATwinActor::Relocate()
{
	// Get coordinates from Spacetime metadata
	FVector TwinCoordinates = USTDBFunctionLibrary::GetTwinMetadataLocation(TwinId, ConnectionName);

	if (TwinCoordinates != FVector::ZeroVector)
	{
		AActor* ManagerActor = UGameplayStatics::GetActorOfClass(this, ADigitalTwinManager::StaticClass());
		if (ManagerActor != nullptr)
		{
			ADigitalTwinManager* Manager = Cast<ADigitalTwinManager>(ManagerActor);
			if (Manager != nullptr)
			{
				// Converting coordinates and relocating actor using new WorldContext-based API
			FGeographicCoordinates GeoCoords = UCoordinateConversionLibrary::VectorToGeo(TwinCoordinates);
			FVector TargetCoordinates = UCoordinateConversionLibrary::GeoToUnreal(this, GeoCoords);
			SetActorLocation(TargetCoordinates);
			}
		}
	}
	else
	{
		Handlers::LogHandler::AddMessageToLog("Relocate::No coordinates found for twin: " + GetTwinId(), ELogMessageType::Warning);
	}
}



//Helper functions


void ATwinActor::SetTwinId(const FString InTwinId)
{
	// Unified: Use single TwinId variable (TwinId_s is deprecated)
	const FString PreviousTwinId = TwinId;
	TwinId = InTwinId;

	// The subsystem's TwinActorMap is the authoritative registry of runtime twin actors, so
	// registration lives here rather than in each spawn path: every path sets the id, and
	// non-deferred spawns set it after BeginPlay has already run.
	if (!GEngine)
	{
		return;
	}

	UTurboTwinSubsystem* TurboTwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();
	if (!TurboTwinSubsystem)
	{
		return;
	}

	if (!PreviousTwinId.IsEmpty() && PreviousTwinId != InTwinId)
	{
		TurboTwinSubsystem->UnregisterTwinActorIfCurrent(PreviousTwinId, this);
	}

	// Temporary actors (drag-drop preview / new-twin editor) are NOT twins: the row that
	// commits their id spawns the real actor, and the preview is destroyed or abandoned
	// afterwards. Registering one either clobbers the real actor's entry or blocks it from
	// spawning at all, so a preview stays out of the registry until it is promoted
	// (SetIsTemporary(false) before the final SetTwinId).
	if (bIsTemporary)
	{
		return;
	}

	// Idempotent: re-setting the same id just overwrites this actor's own entry.
	TurboTwinSubsystem->RegisterTwinActor(InTwinId, this);
}

FString ATwinActor::GetTwinId() const {
	// Unified: Use single TwinId variable (TwinId_s is deprecated)
	return TwinId;
}

FString ATwinActor::GetModelId() const
{
	bool bSuccess;
	FTTcDigitalTwinType TwinData = GetTwinData(bSuccess);
	if (bSuccess && IsTwinDataValid(TwinData))
	{
		return TwinData.Dtmi;
	}
	else
	{
		Handlers::LogHandler::AddMessageToLog("GetModelId::Failed to get valid Twin Data from twin: " + GetTwinId(), ELogMessageType::Error);
		return FString();
	}
}

TArray<FTTcTwinRelationshipInstanceType> ATwinActor::GetRelationships(ERelationshipTargetingType TargetingType) const
{
	TArray<FTTcTwinRelationshipInstanceType> AllRelationships;
	USTDBFunctionLibrary::GetTwinRelationships(TwinId, AllRelationships, ConnectionName);

	TArray<FTTcTwinRelationshipInstanceType> FilteredRelationships;

	switch (TargetingType)
	{
	case ERelationshipTargetingType::All:
		// Return all relationships
		return AllRelationships;

	case ERelationshipTargetingType::Outgoing:
		// Include only outgoing relationships (this twin is the source)
		for (const auto& Relationship : AllRelationships)
		{
			if (Relationship.SourceTwinId == TwinId)
			{
				FilteredRelationships.Add(Relationship);
			}
		}
		break;

	case ERelationshipTargetingType::Incoming:
		// Include only incoming relationships (this twin is the target)
		for (const auto& Relationship : AllRelationships)
		{
			if (Relationship.TargetTwinId == TwinId)
			{
				FilteredRelationships.Add(Relationship);
			}
		}
		break;

	default:
		Handlers::LogHandler::AddMessageToLog("GetRelationships::Invalid TargetingType passed for twin: " + GetTwinId(), ELogMessageType::Warning);
		break;
	}

	return FilteredRelationships;
}

bool ATwinActor::DoesRelationshipExist(const FString& RelationshipName, ERelationshipTargetingType TargetingType) const
{
	TArray<FTTcTwinRelationshipInstanceType> Relationships = GetRelationships(TargetingType);

	for (const auto& Relationship : Relationships)
	{
		if (Relationship.Name == RelationshipName)
		{
			return true;
		}
	}

	return false;
}

TArray<FTTcTwinRelationshipInstanceType> ATwinActor::GetRelationshipsByName(const FString& RelationshipName, ERelationshipTargetingType TargetingType, bool& bSuccess) const
{
	TArray<FTTcTwinRelationshipInstanceType> AllRelationships = GetRelationships(TargetingType);
	TArray<FTTcTwinRelationshipInstanceType> FilteredRelationships;

	for (const auto& Relationship : AllRelationships)
	{
		if (Relationship.Name == RelationshipName)
		{
			FilteredRelationships.Add(Relationship);
		}
	}

	bSuccess = FilteredRelationships.Num() > 0;
	return FilteredRelationships;
}

FSTDBTypeHolder ATwinActor::GetProperties(bool& bSuccess) const
{
	FSTDBTypeHolder Properties;

	bool bTwinSuccess;
	FTTcDigitalTwinType TwinData = GetTwinData(bTwinSuccess);

	if (bTwinSuccess && IsTwinDataValid(TwinData))
	{
		USTDBFunctionLibrary::GetTwinPrimitiveProperties(TwinId, TwinData.Dtmi, Properties, ConnectionName);
		bSuccess = true;
	}
	else
	{
		bSuccess = false;
		Handlers::LogHandler::AddMessageToLog("GetProperties::Failed to get valid Twin Data from twin: " + GetTwinId(), ELogMessageType::Error);
	}

	return Properties;
}

FVector ATwinActor::GetGeospatialCoordinates(bool& bSuccess) const
{
	// Get coordinates from Spacetime metadata location
	FVector Coordinates = USTDBFunctionLibrary::GetTwinMetadataLocation(TwinId, ConnectionName);

	bSuccess = (Coordinates != FVector::ZeroVector);
	if (!bSuccess)
	{
		Handlers::LogHandler::AddMessageToLog("GetGeospatialCoordinates::No coordinates found for twin: " + GetTwinId(), ELogMessageType::Warning);
	}

	return Coordinates;
}

void ATwinActor::UpdateTwinCoordinates()
{
	// We need to check if current actor is not origin twin. Otherwise we don't need to update its coordinates
	AActor* DTManagerActor = UGameplayStatics::GetActorOfClass(GetWorld(), ADigitalTwinManager::StaticClass());
	ADigitalTwinManager* DTManager = Cast<ADigitalTwinManager>(DTManagerActor);
	if (DTManager != nullptr && TwinId == DTManager->OriginTwinId)
		return;

	if (DTManager != nullptr)
	{
		// Get current coordinates from Spacetime
		FVector LongLat = USTDBFunctionLibrary::GetTwinMetadataLocation(TwinId, ConnectionName);

		if (LongLat == FVector::ZeroVector)
		{
			// Converting coordinates from actor location using WorldContext-based API
			FGeographicCoordinates GeoCoord = UCoordinateConversionLibrary::UnrealToGeo(this, GetActorLocation());
			LongLat = UCoordinateConversionLibrary::GeoToVector(GeoCoord);
		}

		if (LongLat != FVector::ZeroVector)
		{
			if (LastPosition != LongLat)
			{
				LastPosition = LongLat;

				// Update location in Spacetime via reducer
				USTDBFunctionLibrary::UpdateTwinLocation(TwinId, LongLat.Y, LongLat.X, LongLat.Z, ConnectionName);

				if (bSelected && RelationshipVisualiser)
				{
					RelationshipVisualiser->UpdateVisualMeshCoordinates(GetActorLocation());
				}
			}
		}
		else
		{
			Handlers::LogHandler::AddMessageToLog("UpdateTwinCoordinates::New coordinates was zero vector for twin: " + GetTwinId(), ELogMessageType::Error);
		}
	}
	else
	{
		Handlers::LogHandler::AddMessageToLog("UpdateTwinCoordinates::DigitalTwinManager not found", ELogMessageType::Error);
	}
}

FVector ATwinActor::GetCurrentGeoCoordinates(bool& bSuccess) const
{
	// TODO: We might wanna pass this on to the Conversion Library.
	bSuccess = true;

	FGeographicCoordinates GeoCoords = UCoordinateConversionLibrary::UnrealToGeo(this, GetActorLocation());

	return FVector(GeoCoords.Longitude, GeoCoords.Latitude, GeoCoords.Altitude);
}

// Spacetime related functions

void ATwinActor::SubscribeToTwinUpdates()
{
	// Register with the subscription manager to receive metadata updates via ITurboTwinListener interface
	// The subscription manager handles deduplication via weak pointers
	USTDBSubscriptionManager* SubManager = GEngine ? GEngine->GetEngineSubsystem<USTDBSubscriptionManager>() : nullptr;
	if (SubManager)
	{
		SubManager->RegisterToTwin(TwinId, this);
		UE_LOG(LogTemp, Verbose, TEXT("[TwinActor %s] Registered for metadata updates via interface"), *TwinId);
	}
}

void ATwinActor::UnsubscribeFromTwinUpdates()
{
	// Unregister from subscription manager
	USTDBSubscriptionManager* SubManager = GEngine ? GEngine->GetEngineSubsystem<USTDBSubscriptionManager>() : nullptr;
	if (SubManager)
	{
		SubManager->UnregisterListener(this);
		SubManager->UnregisterDynamicTwin(this);
	}
	UE_LOG(LogTemp, Verbose, TEXT("[TwinActor %s] Unsubscribed from metadata and telemetry updates"), *TwinId);
}

void ATwinActor::OnTwinPropertyInsert(const FString& TableName, const FString& RowData)
{
	UE_LOG(LogTemp, Verbose, TEXT("[%s] Property Insert: %s"), *GetName(), *RowData);
}

void ATwinActor::OnTwinPropertyUpdate(const FString& TableName, const FString& RowData)
{
	UE_LOG(LogTemp, Verbose, TEXT("[%s] Property Update: %s"), *GetName(), *RowData);
}

void ATwinActor::OnTwinPropertyDelete(const FString& TableName, const FString& RowId)
{
	UE_LOG(LogTemp, Verbose, TEXT("[%s] Property Delete: %s"), *GetName(), *RowId);
}

void ATwinActor::OnTwinComponentInsert(const FString& TableName, const FString& RowData)
{
	UE_LOG(LogTemp, Verbose, TEXT("[%s] Component Insert: %s"), *GetName(), *RowData);
}

void ATwinActor::OnTwinComponentUpdate(const FString& TableName, const FString& RowData)
{
	UE_LOG(LogTemp, Verbose, TEXT("[%s] Component Update: %s"), *GetName(), *RowData);
}

void ATwinActor::OnTwinComponentDelete(const FString& TableName, const FString& RowId)
{
	UE_LOG(LogTemp, Verbose, TEXT("[%s] Component Delete: %s"), *GetName(), *RowId);
}

FTTcTurboTwinMetadataType ATwinActor::GetMetadataFromCache() const
{
	UTTcDbConnection* CoreConn = FSTDBHelperUtilities::GetCoreConnection(ConnectionName);
	if (CoreConn && CoreConn->Db && CoreConn->Db->TurbotwinMetadata)
	{
		return CoreConn->Db->TurbotwinMetadata->TwinId->Find(TwinId);
	}
	return FTTcTurboTwinMetadataType();
}

bool ATwinActor::ApplyStaticPoseFromCache()
{
	UTTcDbConnection* CoreConn = FSTDBHelperUtilities::GetCoreConnection(ConnectionName);
	if (!CoreConn || !CoreConn->Db || !CoreConn->Db->TwinPosition)
	{
		return false;
	}

	const FTTcTwinPositionType Pose = CoreConn->Db->TwinPosition->TwinId->Find(TwinId);
	if (Pose.TwinId != TwinId)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[TwinActor %s] No twin_position row yet — pose not applied"), *TwinId);
		return false;
	}

	// Update LastPosition to prevent re-saving the same coordinates
	LastPosition = FVector(Pose.Latitude, Pose.Longitude, Pose.Elevation);

	// Convert geo coordinates to Unreal world location using GeoReferencingSystem
	// (matches the same method used in TurboTwinSubsystem::SpawnTwinsFromSTDB)
	FGeographicCoordinates GeoCoordinates;
	GeoCoordinates.Longitude = Pose.Longitude;
	GeoCoordinates.Latitude = Pose.Latitude;
	GeoCoordinates.Altitude = Pose.Elevation;

	// Use WorldContext-based API - automatically routes to Cesium or GeoRefSystem
	const FVector NewLocation = UCoordinateConversionLibrary::GeoToUnreal(this, GeoCoordinates);
	SetActorLocation(NewLocation);

	// Orientation: heading is geographic (clockwise from north), converted in the
	// ENU frame of the coordinate we just applied.
	SetActorRotation(UCoordinateConversionLibrary::GeoOrientationToUnreal(
		this, GeoCoordinates, Pose.Yaw, Pose.Pitch, Pose.Roll));

	if (bSelected && RelationshipVisualiser)
	{
		RelationshipVisualiser->UpdateVisualMeshCoordinates(NewLocation);
	}

	// Notify listeners that location has been set — lets downstream placement
	// (e.g. terrain snap) re-apply on top of the raw geo coordinate that was just set.
	OnLocationAppliedFromMetadata.Broadcast(TwinId);
	return true;
}

FVector ATwinActor::GetMarkerWorldLocation() const
{
	// The marker icon is the ActorUI widget component, anchored above the model by
	// UpdateMarkerAnchorOffset. Fall back to the actor origin if it isn't present.
	if (ActorUI)
	{
		return ActorUI->GetComponentLocation();
	}
	return GetActorLocation();
}

bool ATwinActor::IsMarkerPositioned() const
{
	// Same test the cluster manager ran before markers had a base class: None-location
	// twins have no marker (their icons are hidden in BeginPlay).
	return GetLocationMode() != ETTcLocationModeType::None;
}

bool ATwinActor::IsMarkerDynamic() const
{
	return GetLocationMode() == ETTcLocationModeType::Dynamic;
}

FBox ATwinActor::GetGeometryWorldBounds() const
{
	// Prefer the live mesh bounds: a cheap union of per-component boxes that tracks the model's
	// current placement and any geometry that streamed in after the last anchor pass. Measured
	// from the meshes, not physics bodies, so a rig's animation never moves it (MeasureVisualGeometry).
	if (const AActor* VisualActor = GetVisualModelActor())
	{
		const FBox Live = MeasureVisualGeometry(VisualActor);
		if (Live.IsValid)
		{
			return Live;
		}
	}

	// No live model — rebuild from the cached local box. Note this is an AABB of a rotated AABB,
	// so a rotated twin gets a slightly conservative (never undersized) box.
	if (GeometryLocalBounds.IsValid)
	{
		return GeometryLocalBounds.TransformBy(GetActorTransform());
	}

	return FBox(ForceInit);
}

FVector ATwinActor::GetGeometryCentreWorldLocation() const
{
	const FBox WorldBounds = GetGeometryWorldBounds();
	return WorldBounds.IsValid ? WorldBounds.GetCenter() : GetActorLocation();
}

ETTcLocationModeType ATwinActor::GetLocationMode() const
{
	FTTcTurboTwinMetadataType Metadata = GetMetadataFromCache();
	// Default-constructed metadata has empty TwinId — means row not found
	if (!Metadata.TwinId.IsEmpty())
	{
		return Metadata.LocationMode;
	}
	return ETTcLocationModeType::Static;
}

FString ATwinActor::GetDynamicLocationStreamName() const
{
	FTTcTurboTwinMetadataType Metadata = GetMetadataFromCache();
	return Metadata.StreamName.bHasValue ? Metadata.StreamName.Value : TEXT("");
}

/** Snap a location's Z to the terrain surface below it.
 *  Uses the TerrainTraceChannel configured in TurboTwinSettings — only actors that Block this channel are hit.
 *  Consumer projects must define the trace channel in DefaultEngine.ini and configure
 *  terrain actors (Cesium tilesets, FBX terrain meshes) to Block on it. */

 static bool ClampToTerrain(const UWorld* World, const AActor* IgnoreActor, FVector& InOutLocation, const FString& DebugLabel, float PivotOffset, const AActor* IgnoreVisualModel)
{
	if (!World) return false;

	const UTurboTwinSettings* TTSettings = GetDefault<UTurboTwinSettings>();
	if (!TTSettings || TTSettings->TerrainTraceChannel == ECC_MAX)
	{
		return false;
	}

	const ECollisionChannel TraceChannel = TTSettings->TerrainTraceChannel;
	const FVector TraceStart = FVector(InOutLocation.X, InOutLocation.Y, InOutLocation.Z + 50000.0);
	const FVector TraceEnd   = FVector(InOutLocation.X, InOutLocation.Y, InOutLocation.Z - 50000.0);

	FCollisionQueryParams Params;
	Params.bTraceComplex = true;
	Params.bReturnPhysicalMaterial = false;
	if (IgnoreActor)
	{
		Params.AddIgnoredActor(IgnoreActor);
	}
	// Also ignore the twin's own loaded visual model. The mesh lives on a separate
	// child actor (GetVisualModelActor()), which AddIgnoredActor(IgnoreActor) does NOT
	// cover. Without this the sphere sweep can hit the twin's own model surface and,
	// because we pick the hit closest to the current Z, snap the twin onto itself.
	if (IgnoreVisualModel)
	{
		Params.AddIgnoredActor(IgnoreVisualModel);
	}

	// Sphere sweep (radius 25) for more reliable terrain hit — matches
	// a consumer's manifest-driven placement approach.
	// A thin line trace can miss between terrain mesh triangles or hit a
	// lower-LOD collision surface.
	const FCollisionShape SweepShape = FCollisionShape::MakeSphere(25.0f);
	TArray<FHitResult> Hits;
	bool bHit = World->SweepMultiByChannel(Hits, TraceStart, TraceEnd, FQuat::Identity, TraceChannel, SweepShape, Params);

	if (bHit && Hits.Num() > 0)
	{
		// Pick the hit closest to the actor's current Z
		const float OriginalZ = InOutLocation.Z;
		float BestZ = 0.0f;
		float BestDist = FLT_MAX;
		bool bFound = false;

		for (const FHitResult& Hit : Hits)
		{
			const float Dist = FMath::Abs(Hit.ImpactPoint.Z - OriginalZ);
			if (Dist < BestDist)
			{
				BestDist = Dist;
				BestZ = Hit.ImpactPoint.Z;
				bFound = true;
			}
		}

		if (bFound)
		{
			InOutLocation.Z = BestZ + PivotOffset;
			return true;
		}
	}

	// Log miss (throttled)
	static double LastMissLog = 0;
	if (FPlatformTime::Seconds() - LastMissLog > 2.0)
	{
		LastMissLog = FPlatformTime::Seconds();
		//UE_LOG(LogTemp, Warning, TEXT("[ClampToTerrain %s] NO HIT — TraceChannel=%d Start=(%.0f,%.0f,%.0f) End=(%.0f,%.0f,%.0f)"),
			//*DebugLabel, (int32)TraceChannel,
			//TraceStart.X, TraceStart.Y, TraceStart.Z,
			//TraceEnd.X, TraceEnd.Y, TraceEnd.Z);
	}

	return false;
}

void ATwinActor::OnVisualModelLoadedClampToTerrain()
{
	UE_LOG(LogTemp, Log, TEXT("[TwinActor %s] OnVisualModelLoadedClampToTerrain ENTERED — current TerrainPivotOffset=%.1f"), *TwinId, TerrainPivotOffset);

	// Each location mode has its own clamp setting. Orbital/airborne twins (e.g. the ISS)
	// run with clamp_dynamic_twins_to_terrain=false so they keep their georeferenced altitude;
	// without this gate the one-time post-load clamp snapped them onto the globe surface,
	// burying the model in terrain (camera goes black/inside the globe when focusing it).
	// Static (and None-mode) twins are governed by clamp_static_twins_to_terrain instead.
	const UTurboTwinSettings* ClampSettings = GetDefault<UTurboTwinSettings>();
	const bool bIsDynamic = GetLocationMode() == ETTcLocationModeType::Dynamic;
	const bool bClampEnabled = ClampSettings &&
		(bIsDynamic ? ClampSettings->bEffectiveClampDynamicTwinsToTerrain
		            : ClampSettings->bEffectiveClampStaticTwinsToTerrain);
	if (!bClampEnabled)
	{
		UE_LOG(LogTemp, Log, TEXT("[TwinActor %s] Terrain clamp disabled (effective %s=False) — keeping georeferenced altitude"),
			*TwinId, bIsDynamic ? TEXT("clamp_dynamic_twins_to_terrain") : TEXT("clamp_static_twins_to_terrain"));
		return;
	}

	// A Dynamic twin is spawned HIDDEN at the world origin and only moves once its first
	// transform row arrives. If the visual model finishes loading before that, clamping here
	// traces terrain under (0,0) and writes a garbage Z (observed: FinalZ=-1754.5, the ground
	// height at the origin, vs a real 1682.7). Skip it — Tick() re-clamps every frame once
	// Playback exists, so the twin gets a correct Z the moment it is actually placed.
	if (bIsDynamic && !bDynamicLocationReceived)
	{
		UE_LOG(LogTemp, Log, TEXT("[TwinActor %s] Deferring terrain clamp — Dynamic twin has no location yet (would sample terrain at world origin)"), *TwinId);
		return;
	}

	// Compute pivot-to-bottom offset from the child ModelActor's bounds (if not already set)
	if (!bTerrainPivotOffsetValid)
	{
		if (AActor* ModelActor = GetVisualModelActor())
		{
			bTerrainPivotOffsetValid = MeasureTerrainPivotOffset(this, ModelActor, TerrainPivotOffset);
		}
	}

	FVector Loc = GetActorLocation();
	if (ClampToTerrain(GetWorld(), this, Loc, TwinId, TerrainPivotOffset, GetVisualModelActor()))
	{
		SetActorLocation(Loc);
		UE_LOG(LogTemp, Log, TEXT("[TwinActor %s] Clamped to terrain after model load: PivotOffset=%.1f FinalZ=%.1f"), *TwinId, TerrainPivotOffset, Loc.Z);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[TwinActor %s] ClampToTerrain FAILED after model load"), *TwinId);
	}
}

void ATwinActor::UpdateMarkerAnchorOffset()
{
	if (!ActorUI)
	{
		return;
	}

	// The spawned visual model's world bounds, if any. Same measurement as the terrain clamp
	// above (MeasureVisualGeometry), so the marker sits over the mesh, not its physics bodies.
	FBox Bounds(ForceInit);
	if (AActor* VisualActor = GetVisualModelActor())
	{
		Bounds = MeasureVisualGeometry(VisualActor);
	}

	float ZOffset = MarkerDefaultZOffset;
	if (Bounds.IsValid)
	{
		// Bounds are world space; twins are effectively unrotated, so the world Z
		// delta is the marker's relative Z above the pivot.
		ZOffset = (Bounds.Max.Z - GetActorLocation().Z) + MarkerVerticalPadding;
	}

	FVector RestRelative(0.0f, 0.0f, ZOffset);

	// Cache the geometry's extent in ACTOR-LOCAL space. Local, not world, because the twin
	// re-applies its own transform from Spacetime on every metadata insert/update (and a reconnect's
	// initial sync re-delivers the whole snapshot), so a cached world box would go stale on
	// every reconnect — whereas a local box stays correct through any number of re-applies and
	// swings with the actor's rotation, because the geometry is an attached child.
	// Only the real visual model feeds this: the placeholder-sphere fallback above must not
	// masquerade as geometry, or HasGeometryBounds() would be true for every twin.
	if (Bounds.IsValid && GetVisualModelActor())
	{
		GeometryLocalBounds = Bounds.InverseTransformBy(GetActorTransform());
	}

	// Horizontal anchor: sit the marker over the geometry rather than over the pivot.
	//
	// Assets authored relative to a shared USD scene root keep their site layout inside the mesh
	// transforms, so every twin's pivot lands on the scene root while its geometry is displaced
	// across the level — without this, every icon piles onto that one point. Projects that place
	// each twin by its own geolocation cook with the group AABB centred on the pivot, so the
	// delta is ~0 there and the deadzone keeps the emitted vector bit-for-bit what it was.
	//
	// The delta must be taken in local space, NOT as a raw world subtraction: this vector is
	// re-expanded through the actor rotation by GetStableMarkerWorldLocation(), and twins do
	// carry a real rotation (geographic heading composed with the project's scene-yaw). Using
	// the matching inverse of that expansion makes the round-trip exact.
	if (GeometryLocalBounds.IsValid)
	{
		const FVector LocalCentre = GetActorTransform().InverseTransformPositionNoScale(Bounds.GetCenter());
		if (FVector2D(LocalCentre.X, LocalCentre.Y).SizeSquared() > FMath::Square(MarkerHorizontalAnchorDeadzone))
		{
			RestRelative.X = LocalCentre.X;
			RestRelative.Y = LocalCentre.Y;
		}
	}

	// Tag anchoring: a composite asset imports as one actor
	// with a single root origin, so every section twin's tag would otherwise
	// stack at the same mesh-bounds anchor computed above. When this twin binds
	// a mesh_section and its asset's scene-node hierarchy is available, anchor
	// the tag to that node's position instead — the mesh itself never moves,
	// only where the marker/tag sits above it.
	const FTTcTurboTwinMetadataType Metadata = GetMetadataFromCache();
	const FString MeshSection = Metadata.MeshSection.bHasValue ? Metadata.MeshSection.Value : FString();
	if (!MeshSection.IsEmpty())
	{
		const UTwinVisualModelComponent* VisualModelComp = FindComponentByClass<UTwinVisualModelComponent>();
		const int64 BoundAssetId = VisualModelComp ? VisualModelComp->GetResolvedAssetModuleAssetId() : -1;
		UTurboTwinAssetMountSubsystem* MountSubsystem = nullptr;
		if (BoundAssetId >= 0)
		{
			if (UGameInstance* GameInstance = GetGameInstance())
			{
				MountSubsystem = GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>();
			}
		}

		FVector NodeOffsetCm;
		if (MountSubsystem && MountSubsystem->TryResolveMeshSectionOffset(
				BoundAssetId, VisualModelComp->GetResolvedAssetModuleFormat(), MeshSection, NodeOffsetCm))
		{
			RestRelative = NodeOffsetCm + FVector(0.0f, 0.0f, MarkerVerticalPadding);
			UE_LOG(LogTemp, Verbose,
				TEXT("[TwinActor %s] Tag anchor resolved via mesh_section '%s' -> local offset (%.1f, %.1f, %.1f)"),
				*TwinId, *MeshSection, RestRelative.X, RestRelative.Y, RestRelative.Z);
		}
		else
		{
			// Normal for a legacy/unbound twin, or a bound asset whose scene-node
			// subscription hasn't landed yet — OnAssetSceneNodesReady re-runs this
			// once it does. Not a Warning: most twins with mesh_section set today
			// bind a pak/USD asset, which never populates asset_scene_node (only
			// glTF/GLB uploads do — see AssetMountSubsystem::TryResolveMeshSectionOffset).
			UE_LOG(LogTemp, VeryVerbose,
				TEXT("[TwinActor %s] mesh_section '%s' set but no scene-node match yet — using mesh-bounds anchor"),
				*TwinId, *MeshSection);
		}
	}

	const bool bAnchorMoved = !RestRelative.Equals(MarkerRestRelativeLocation);

	ActorUI->SetRelativeLocation(RestRelative);

	// Cache the resting offset so GetStableMarkerWorldLocation() can rebuild the un-clustered
	// marker anchor from the actor transform, even after the cluster manager moves ActorUI.
	MarkerRestRelativeLocation = RestRelative;

	// Clustering caches screen positions and only recomputes when the camera moves past
	// CameraMovementThreshold. An anchor that moves on its own — an OnDemand pak landing can
	// shift a marker hundreds of metres the moment its bounds become known — would otherwise
	// leave the clusters stale until the player happens to move. Nothing else dirties on this
	// path, so do it here.
	// UTurboTwinSubsystem is a UEngineSubsystem (not a world subsystem), so it must be fetched
	// via GEngine — World->GetSubsystem<> static-asserts.
	if (bAnchorMoved)
	{
		if (UTurboTwinSubsystem* TTSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
		{
			if (UTwinIconClusterManager* ClusterMgr = TTSubsystem->GetClusterManager())
			{
				ClusterMgr->MarkDirty();
			}
		}
	}
}

void ATwinActor::OnMetadataInserted_Implementation(const FString& InTwinId, const FTTcTurboTwinMetadataType& MetadataData)
{
	// Only process inserts for this twin (interface routing already filters, but double-check)
	if (InTwinId != TwinId)
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[TwinActor %s] Metadata insert received via interface - applying initial coordinates"), *TwinId);

	const FString StreamName = MetadataData.StreamName.bHasValue ? MetadataData.StreamName.Value : TEXT("");

	UE_LOG(LogTemp, Log, TEXT("[TwinActor %s] LocationMode=%d, StreamName=%s"),
		*TwinId, static_cast<int32>(MetadataData.LocationMode), *StreamName);

	// Handle position updates based on location mode
	USTDBSubscriptionManager* SubManager = GEngine ? GEngine->GetEngineSubsystem<USTDBSubscriptionManager>() : nullptr;

	if (MetadataData.LocationMode == ETTcLocationModeType::Dynamic)
	{
		// A metadata INSERT is not only first-spawn: a reconnect's initial sync re-delivers
		// the whole metadata snapshot to the surviving actors. Resetting/hiding here
		// unconditionally made every live dynamic twin vanish on reconnect — and stay
		// hidden, because the re-reveal needs a transform EVENT and a re-subscribe on a
		// warm cache doesn't emit one for rows it already holds. Only arm the
		// hide-until-first-transform state when the twin is NOT already live on this
		// same stream (first spawn, or the stream was re-pointed).
		const bool bAlreadyLiveOnThisStream =
			bDynamicLocationReceived && !StreamName.IsEmpty() && StreamName == ActiveDynamicStreamName;
		if (!bAlreadyLiveOnThisStream)
		{
			// Dynamic mode: hide until first transform update arrives
			bDynamicLocationReceived = false;
			SetActorHiddenInGame(true);
			if (ActorUI)
			{
				ActorUI->SetVisibility(false);
			}
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("[TwinActor %s] Metadata re-delivered (reconnect) - keeping twin visible on stream '%s'"),
				*TwinId, *StreamName);
		}

		// Register for telemetry/transform updates (only if stream name is set).
		// Idempotent — safe on re-delivery.
		if (SubManager && !StreamName.IsEmpty())
		{
			SubManager->RegisterDynamicTwin(this, StreamName);
			ActiveDynamicStreamName = StreamName;
		}
		else if (StreamName.IsEmpty())
		{
			UE_LOG(LogTemp, Warning, TEXT("[TwinActor %s] Dynamic mode but StreamName is empty — twin will remain hidden until stream is configured"), *TwinId);
		}

		UE_LOG(LogTemp, Verbose, TEXT("[TwinActor %s] Dynamic mode - hidden until first transform (StreamName='%s')"),
			*TwinId, *StreamName);
		return;
	}
	else if (MetadataData.LocationMode == ETTcLocationModeType::None)
	{
		// None mode: no position updates at all (twin has no actor representation)
		if (SubManager)
		{
			SubManager->UnregisterDynamicTwin(this);
		}
		Playback.Reset();
		PrimaryActorTick.SetTickFunctionEnable(false);
		// Hide overlay widget — no physical representation
		if (ActorUI)
		{
			ActorUI->SetVisibility(false);
		}

		UE_LOG(LogTemp, Verbose, TEXT("[TwinActor %s] None mode - no position updates"), *TwinId);
		return;
	}
	else
	{
		// Static mode: unregister from any previous dynamic subscription
		if (SubManager)
		{
			SubManager->UnregisterDynamicTwin(this);
		}
		Playback.Reset();
		PrimaryActorTick.SetTickFunctionEnable(false);
		// BeginPlay hid the marker if this row was not in cache yet (spawn can beat the
		// metadata sync). A Static row means the twin has a location: show it. Skip
		// actors that are deliberately hidden (AHiddenStaticTwinActor).
		if (ActorUI && !IsHidden())
		{
			ActorUI->SetVisibility(true);
		}
	}

	// Static mode: apply the pose from twin_position. A twin with no position
	// row is simply unplaced and keeps whatever transform it spawned with.
	ApplyStaticPoseFromCache();
}

void ATwinActor::OnMetadataUpdated_Implementation(const FString& InTwinId, const FTTcTurboTwinMetadataType& OldData, const FTTcTurboTwinMetadataType& NewData)
{
	// Only process updates for this twin (interface routing already filters, but double-check)
	if (InTwinId != TwinId)
	{
		return;
	}

	UE_LOG(LogTemp, Verbose, TEXT("[TwinActor %s] Metadata update received via interface"), *TwinId);

	const FString StreamName = NewData.StreamName.bHasValue ? NewData.StreamName.Value : TEXT("");
	const FString OldStreamName = OldData.StreamName.bHasValue ? OldData.StreamName.Value : TEXT("");

	// Handle position updates based on location mode
	USTDBSubscriptionManager* SubManager = GEngine ? GEngine->GetEngineSubsystem<USTDBSubscriptionManager>() : nullptr;

	if (NewData.LocationMode == ETTcLocationModeType::Dynamic)
	{
		// Dynamic mode: register for telemetry/transform updates
		if (SubManager)
		{
			// Unregister from old stream if it changed
			if (!OldStreamName.IsEmpty() && OldStreamName != StreamName)
			{
				SubManager->UnregisterDynamicTwin(this);
			}

			if (!StreamName.IsEmpty())
			{
				// Register in DynamicTwinRegistry for routing transform data to this actor
				SubManager->RegisterDynamicTwin(this, StreamName);
				ActiveDynamicStreamName = StreamName;
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("[TwinActor %s] Dynamic mode but StreamName is empty — twin will remain hidden until stream is configured"), *TwinId);
			}
		}

		// Hide actor and marker until first transform update (unless already receiving data)
		if (!bDynamicLocationReceived)
		{
			SetActorHiddenInGame(true);
			if (ActorUI)
			{
				ActorUI->SetVisibility(false);
			}
		}

		UE_LOG(LogTemp, Verbose, TEXT("[TwinActor %s] Dynamic mode - %s (StreamName='%s')"),
			*TwinId, bDynamicLocationReceived ? TEXT("visible (has location)") : TEXT("hidden until first transform"), *StreamName);
		return;
	}
	else if (NewData.LocationMode == ETTcLocationModeType::None)
	{
		// None mode: no position updates at all (twin has no actor representation)
		bDynamicLocationReceived = false;
		if (SubManager)
		{
			SubManager->UnregisterDynamicTwin(this);
		}
		Playback.Reset();
		PrimaryActorTick.SetTickFunctionEnable(false);
		// Hide actor and overlay widget — no physical representation
		SetActorHiddenInGame(true);
		if (ActorUI)
		{
			ActorUI->SetVisibility(false);
		}

		UE_LOG(LogTemp, Verbose, TEXT("[TwinActor %s] None mode - no position updates"), *TwinId);
		return;
	}
	else
	{
		// Static mode: unregister from any previous dynamic subscription
		bDynamicLocationReceived = false;
		if (SubManager)
		{
			SubManager->UnregisterDynamicTwin(this);
		}
		Playback.Reset();
		PrimaryActorTick.SetTickFunctionEnable(false);
		// Restore visibility when switching to Static
		SetActorHiddenInGame(false);
		if (ActorUI)
		{
			ActorUI->SetVisibility(true);
		}
	}

	// Static mode: re-apply the pose from twin_position. Pose edits arrive on
	// that table, not on this row (the metadata geo_location_* / orientation_*
	// columns are unwritten), and USTDBCoreTwinEventHandler re-dispatches a
	// metadata update on every twin_position insert/update to land here. Reading
	// the cache is cheap and idempotent, so there is no diff to compute.
	ApplyStaticPoseFromCache();

	// mesh_section changed — re-anchor the tag;
	// same targeted-recompute shape as bCoordinatesChanged/bOrientationChanged above.
	const bool bMeshSectionChanged =
		OldData.MeshSection.bHasValue != NewData.MeshSection.bHasValue ||
		(NewData.MeshSection.bHasValue && OldData.MeshSection.Value != NewData.MeshSection.Value);
	if (bMeshSectionChanged)
	{
		UpdateMarkerAnchorOffset();
	}
}

void ATwinActor::OnTransformUpdated_Implementation(const FString& InTwinId, double Latitude, double Longitude, double Elevation, float Roll, float Pitch, float Yaw)
{
	// Only process if in Dynamic mode
	if (GetLocationMode() != ETTcLocationModeType::Dynamic)
	{
		return;
	}

	// Build transform data struct for internal handler
	FTTtTwinTransformType TransformData;
	TransformData.StreamName = GetDynamicLocationStreamName();
	TransformData.Latitude = Latitude;
	TransformData.Longitude = Longitude;
	TransformData.Elevation = Elevation;
	TransformData.Roll = Roll;
	TransformData.Pitch = Pitch;
	TransformData.Yaw = Yaw;
	// The listener event carries no event time; the subscription manager kept the routed row's.
	if (const USTDBSubscriptionManager* SubManager = GEngine ? GEngine->GetEngineSubsystem<USTDBSubscriptionManager>() : nullptr)
	{
		TransformData.EventTime = FSpacetimeDBTimestamp(SubManager->GetLatestTransformEventMicros(TransformData.StreamName));
	}

	HandleTransformUpdate(TransformData);
}

void ATwinActor::HandleTransformUpdate(const FTTtTwinTransformType& TransformData)
{
	if (GetLocationMode() != ETTcLocationModeType::Dynamic) return;

	UE_LOG(LogTemp, Verbose, TEXT("[TwinActor %s] Transform update: Lat=%f, Lon=%f, Elev=%f"),
		*TwinId, TransformData.Latitude, TransformData.Longitude, TransformData.Elevation);

	LastPosition = FVector(TransformData.Latitude, TransformData.Longitude, TransformData.Elevation);

	// Convert geo → Unreal world space (once per update, not per frame)
	FGeographicCoordinates GeoCoordinates;
	GeoCoordinates.Longitude = TransformData.Longitude;
	GeoCoordinates.Latitude = TransformData.Latitude;
	GeoCoordinates.Altitude = TransformData.Elevation;
	FVector NewLocation = UCoordinateConversionLibrary::GeoToUnreal(this, GeoCoordinates);
	// Note: terrain clamp for dynamic twins happens in Tick() AFTER playback
	// Stream yaw is a GEOGRAPHIC compass heading (0° = North, clockwise) — the same
	// convention as metadata OrientationYaw and what the Bevy client assumes. Route it
	// through the same converter as the static path so both frames agree; this also
	// picks up the per-project EffectiveSceneYawOffsetDegrees correction, which raw FRotator
	// assignment bypassed.
	const FRotator NewRotation = UCoordinateConversionLibrary::GeoOrientationToUnreal(
		this, GeoCoordinates, TransformData.Yaw, TransformData.Pitch, TransformData.Roll);
	const double Now = FPlatformTime::Seconds();

	// Allocate playback on first Dynamic update
	if (!Playback)
	{
		Playback = MakeUnique<FTwinTransformPlayback>();
		PrimaryActorTick.SetTickFunctionEnable(true);

		// First transform received — make the actor visible
		if (!bDynamicLocationReceived)
		{
			bDynamicLocationReceived = true;
			SetActorHiddenInGame(false);
			if (ActorUI)
			{
				ActorUI->SetVisibility(true);
			}

			// The twin was hidden while waiting for this first transform, so the
			// cluster manager skipped it during distance scaling and has since
			// cleared its dirty flag. Re-dirty it now that the twin is visible and
			// positioned, otherwise the marker keeps its default draw size until
			// the player next moves the camera.
			// UTurboTwinSubsystem is a UEngineSubsystem (not a world subsystem), so it
			// must be fetched via GEngine — World->GetSubsystem<> static-asserts.
			if (UTurboTwinSubsystem* TTSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
			{
				if (UTwinIconClusterManager* ClusterMgr = TTSubsystem->GetClusterManager())
				{
					ClusterMgr->MarkDirty();
				}
			}

			UE_LOG(LogTemp, Log, TEXT("[TwinActor %s] First dynamic location received - now visible"), *TwinId);
		}
	}

	// Samples are kept by event time; a row without one (a caller other than the subscription
	// manager) is keyed by its arrival, which keeps the stream's own order.
	const int64 EventMicros = TransformData.EventTime.MicrosecondsSinceEpoch;
	const double EventTime = EventMicros != 0 ? EventMicros / 1e6 : Now;
	const bool bFirstSample = !Playback->HasSamples();
	Playback->Push(EventTime, NewLocation, NewRotation.Quaternion(), Now);
	if (bFirstSample)
	{
		SetActorLocation(NewLocation);
		SetActorRotation(NewRotation);
	}

	UE_LOG(LogTemp, Verbose, TEXT("[TwinActor %s] Playback: Cadence=%.1fs, Delay=%.1fs"),
		*TwinId, Playback->Cadence(), Playback->Delay);

	// Broadcast to listeners (coordinate display, etc.)
	OnTransformUpdated.Broadcast(TransformData.Latitude, TransformData.Longitude, TransformData.Elevation);
}

void ATwinActor::LoadVisualModel()
{
	// Check master toggle
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	if (!Settings)
	{
		UE_LOG(LogTemp, Error, TEXT("[TwinActor %s] LoadVisualModel: TurboTwinSettings not available"), *TwinId);
		return;
	}
	if (!Settings->bAutoLoadVisualModels)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[TwinActor %s] LoadVisualModel: Skipped — bAutoLoadVisualModels is disabled in Project Settings > Plugins > TurboTwin"), *TwinId);
		return;
	}

	// Reuse existing component if present, otherwise create one dynamically.
	// The terrain-clamp and marker-anchor callbacks are bound from the
	// component's OnRegister (see BindVisualModelComponent), so they attach
	// regardless of who creates the component.
	UTwinVisualModelComponent* VisualModelComp = FindComponentByClass<UTwinVisualModelComponent>();
	if (!VisualModelComp)
	{
		VisualModelComp = NewObject<UTwinVisualModelComponent>(this);
		VisualModelComp->RegisterComponent();
	}

	// Snap twin to terrain after visual model loads: corrects Spacetime altitude vs
	// Cesium terrain mismatch so the mesh bottom sits on the ground. Bound only on
	// the TurboTwin-managed load path (some consumers do their own snapping, so we
	// do not attach this from the component's OnRegister).
	//
	// Skip entirely when the component does its own terrain snap (e.g. a
	// manifest-driven placement). Running both produces two competing line traces:
	// the consumer snap correctly seats the mesh on the terrain, then this second
	// trace re-snaps and can hit a neighbouring model that blocks the terrain
	// channel, floating the twin thousands of units into the air.
	if (!VisualModelComp->ManagesOwnTerrainSnap())
	{
		VisualModelComp->OnVisualModelLoaded.AddUniqueDynamic(this, &ATwinActor::OnVisualModelLoadedClampToTerrain);
	}

	VisualModelComp->LoadVisualModel();

	// If the model was already loaded before we got here (synchronous path or a
	// pre-existing, already-loaded component), OnVisualModelLoaded will not fire
	// again, so anchor the marker now rather than leaving it on placeholder bounds.
	if (VisualModelComp->GetVisualModelActor())
	{
		UpdateMarkerAnchorOffset();
		RefreshMarkerThumbnail();
	}
}

void ATwinActor::NotifyIconWidgetAcquired()
{
	// Base twin state that lives on the widget: the thumbnail. Name/DTMI/shape
	// stamping is the ATTwinActor override's job (SetupIconWidget).
	RefreshMarkerThumbnail();
}

void ATwinActor::RefreshMarkerThumbnail()
{
	if (!ActorUI)
	{
		return;
	}
	if (UDefaultIconWidget* IconWidget = Cast<UDefaultIconWidget>(ActorUI->GetUserWidgetObject()))
	{
		IconWidget->RefreshThumbnail();

		// Hollow pin: no binding for the twin or its model. A section twin draws
		// from another twin's asset, so its mesh_section counts as one (as in Bevy).
		const UTwinVisualModelComponent* Visual = FindComponentByClass<UTwinVisualModelComponent>();
		const FTTcTurboTwinMetadataType Metadata = GetMetadataFromCache();
		const bool bSectionTwin = Metadata.MeshSection.bHasValue && !Metadata.MeshSection.Value.IsEmpty();
		IconWidget->SetNoVisualAsset(Visual && Visual->HasNoVisualAsset() && !bSectionTwin);
	}
}

void ATwinActor::BindVisualModelComponent(UTwinVisualModelComponent* Comp)
{
	if (!Comp)
	{
		return;
	}

	// Re-anchor the marker to the real mesh bounds once the model loads. Bound here
	// (called from the component's OnRegister) so it fires regardless of which code
	// path creates and loads the component. AddUnique guards against duplicates.
	Comp->OnVisualModelLoaded.AddUniqueDynamic(this, &ATwinActor::UpdateMarkerAnchorOffset);

	// Same hook, same reason: the marker's thumbnail hangs off the asset the model
	// just resolved, which isn't known when the icon widget is set up.
	Comp->OnVisualModelLoaded.AddUniqueDynamic(this, &ATwinActor::RefreshMarkerThumbnail);

	// React to late-arriving asset_scene_node rows (tag anchoring
	// pass): the scene-node subscription resolves independently of the visual
	// model load, so a mesh_section binding can go from unmatched to matched
	// after the marker already anchored on mesh bounds alone.
	if (!bBoundSceneNodeRefresh)
	{
		if (UGameInstance* GameInstance = GetGameInstance())
		{
			if (UTurboTwinAssetMountSubsystem* MountSubsystem = GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>())
			{
				MountSubsystem->OnAssetSceneNodesReady.AddUObject(this, &ATwinActor::UpdateMarkerAnchorOffset);
				bBoundSceneNodeRefresh = true;
			}
		}
	}
}

AActor* ATwinActor::GetVisualModelActor() const
{
	if (const UTwinVisualModelComponent* VisualModelComp = FindComponentByClass<UTwinVisualModelComponent>())
	{
		return VisualModelComp->GetVisualModelActor();
	}
	return nullptr;
}

void ATwinActor::OnTwinSelectedEvent_Implementation(const FString& InTwinId)
{
	// Fallback only: geo shapes build as their values arrive (UGeoVisualComponent).
	if (UGeoVisualComponent* GeoVisualComp = FindComponentByClass<UGeoVisualComponent>())
	{
		if (!GeoVisualComp->HasBuiltVisualizations())
		{
			GeoVisualComp->BuildVisualizations();
		}
	}
}