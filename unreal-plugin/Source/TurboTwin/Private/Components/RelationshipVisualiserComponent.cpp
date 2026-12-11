// Copyright 2026 Arvikasoft.


#include "Components/RelationshipVisualiserComponent.h"
#include "Kismet/KismetMathLibrary.h"
#include "Handlers/LogHandler.h"
#include "TwinActor.h"
#include "TurboTwinSubsystem.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "STDBIntegration/Public/STDBFunctionLibrary.h"
#include "Components/SplineMeshComponent.h"
#include <Kismet/GameplayStatics.h>

namespace
{
	// Relationship lines connect twins at their MARKER ICON, not the model base, so use the
	// twin's marker world location. Use the STABLE (un-clustered) anchor: the icon-cluster
	// manager moves the live ActorUI component into screen space when icons cluster, which
	// would otherwise drag the line endpoints to the cluster instead of the twin's real spot.
	// Falls back to the plain actor location for a non-twin actor (or a null pointer).
	FVector GetLineAnchor(const AActor* Actor)
	{
		if (const ATwinActor* Twin = Cast<const ATwinActor>(Actor))
		{
			return Twin->GetStableMarkerWorldLocation();
		}
		return Actor ? Actor->GetActorLocation() : FVector::ZeroVector;
	}

	// ---- Declutter "arc" mode ----------------------------------------------------------
	// In dense hubs many lines to nearby targets overlap into a flat starburst. Bowing each
	// line into a vertical arc separates them in 3D. The arc is a quadratic bezier whose
	// control point sits above the chord midpoint by 2*ArcHeight (so the curve peaks exactly
	// ArcHeight above the midpoint). The SAME arc definition is shared by the spline-mesh
	// visual, the flowing pulses, and the hover hit-test so all three stay aligned.

	bool IsArcMode()
	{
		const UTurboTwinSettings* S = UTurboTwinSettings::Get();
		return S && S->bRelationshipArcedLines;
	}

	// Apex height for line `Index` whose straight span is `ChordLen`. 0 when arc mode is off.
	float ComputeArcHeight(int32 Index, float ChordLen)
	{
		const UTurboTwinSettings* S = UTurboTwinSettings::Get();
		if (!S || !S->bRelationshipArcedLines || ChordLen <= KINDA_SMALL_NUMBER)
		{
			return 0.0f;
		}

		float H = FMath::Min(ChordLen * S->RelationshipArcHeightFactor, S->RelationshipArcMaxHeightCm);

		// Deterministic per-line stagger so neighbouring lines bow to different heights
		// (a fixed repeating pattern in [-1..1], scaled by the variance setting).
		if (S->RelationshipArcHeightVariance > 0.0f)
		{
			static const float Pattern[5] = { 0.0f, 0.6f, -0.4f, 1.0f, -0.8f };
			H *= 1.0f + S->RelationshipArcHeightVariance * Pattern[Index % 5];
		}
		return FMath::Max(H, 0.0f);
	}

	FVector ArcControlPoint(const FVector& Start, const FVector& End, float H)
	{
		return (Start + End) * 0.5f + FVector(0.0f, 0.0f, 2.0f * H);
	}

	// Point on the arc at parameter T in [0,1]. Straight lerp when H ~ 0.
	FVector EvalArc(const FVector& Start, const FVector& End, float H, float T)
	{
		if (H <= KINDA_SMALL_NUMBER)
		{
			return FMath::Lerp(Start, End, T);
		}
		const FVector C = ArcControlPoint(Start, End, H);
		const float U = 1.0f - T;
		return (U * U) * Start + (2.0f * U * T) * C + (T * T) * End;
	}

	// Unnormalized tangent (travel direction) on the arc at parameter T.
	FVector EvalArcTangent(const FVector& Start, const FVector& End, float H, float T)
	{
		if (H <= KINDA_SMALL_NUMBER)
		{
			return End - Start;
		}
		const FVector C = ArcControlPoint(Start, End, H);
		return 2.0f * (1.0f - T) * (C - Start) + 2.0f * T * (End - C);
	}
}

TArray<TWeakObjectPtr<URelationshipVisualiserComponent>> URelationshipVisualiserComponent::ActiveVisualisers;

// Sets default values for this component's properties
URelationshipVisualiserComponent::URelationshipVisualiserComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = true;
	// Idle until lines exist. GenerateVisualization's Activate()
	// turns the tick on, OnUnVisualize's Deactivate() turns it off; before this every
	// twin ticked an empty visualiser every frame (10k ticks/frame on the 10k project).
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// Twin actors tick in the editor viewport (ShouldTickIfViewportsOnly), so the
	// relationship lines must follow suit to track moving twins outside of PIE too.
	// (bTickInEditor lives on UActorComponent, not on the tick function.)
	bTickInEditor = true;

	LineMeshThickness = 1.f;

	// Match the webclient graph palette (tokens.ts: industrialColors.primary / .secondary).
	// Incoming relationships: muted teal #14b8a6. Outgoing: industrial orange #e07012.
	RedColor = FLinearColor(FColor::FromHex(TEXT("14b8a6FF")));
	GreenColor = FLinearColor(FColor::FromHex(TEXT("e07012FF")));
}


// Called when the game starts
void URelationshipVisualiserComponent::BeginPlay()
{
	Super::BeginPlay();

	// ...
	
}


// Called every frame
void URelationshipVisualiserComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// Nothing to do unless this twin is currently showing its relationship lines.
	if (RelationshipMeshComps.Num() == 0)
	{
		return;
	}

	const AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		return;
	}

	// Advance the flow phase (wrapped to 0..1). RelationshipFlowSpeed is end-to-end
	// traversals per second.
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	const float FlowSpeed = Settings ? Settings->RelationshipFlowSpeed : 0.4f;
	const float PulseSizeCm = Settings ? Settings->RelationshipFlowPulseSizeCm : 50.0f;
	PulsePhase = FMath::Frac(PulsePhase + DeltaTime * FlowSpeed);

	// Camera location, used to scale each pulse by distance so it keeps a roughly
	// constant on-screen size (world-space meshes otherwise shrink to nothing far away —
	// the line stays visible because it's long, but the small pulses don't).
	FVector CamLoc = FVector::ZeroVector;
	bool bHaveCam = false;
	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			FRotator CamRot;
			PC->GetPlayerViewPoint(CamLoc, CamRot);
			bHaveCam = true;
		}
	}
	// Distance at which a pulse is drawn at its nominal RelationshipFlowPulseSizeCm; beyond
	// this it grows proportionally to hold a constant apparent size. Matches the close
	// icon-scaling threshold so pulses read at the same scale as the twin markers.
	constexpr float PulseRefDistanceCm = 2500.0f;

	// Re-read BOTH ends every frame so lines follow dynamic twins: the source twin
	// (this owner) AND each target twin, which may be moving independently. The far
	// end was previously frozen at the location captured when the line was created.
	// Endpoints are the twins' marker icons (GetLineAnchor), not their model bases.
	const FVector StartPoint = GetLineAnchor(OwnerActor);
	for (int32 i = 0; i < RelationshipMeshComps.Num(); ++i)
	{
		UStaticMeshComponent* LineMesh = RelationshipMeshComps[i];
		if (!LineMesh)
		{
			continue;
		}

		// Prefer the live target marker location; fall back to the last-known location
		// if the target actor was destroyed (e.g. twin removed from the scene).
		FVector EndPoint = TargetLocations.IsValidIndex(i) ? TargetLocations[i] : StartPoint;
		if (TargetActors.IsValidIndex(i) && TargetActors[i].IsValid())
		{
			EndPoint = GetLineAnchor(TargetActors[i].Get());
			if (TargetLocations.IsValidIndex(i))
			{
				TargetLocations[i] = EndPoint; // keep cache in sync
			}
		}

		ApplyLineTransform(LineMesh, StartPoint, EndPoint, i);

		// Arc apex height for this line (0 in straight mode) — shared by the pulse path below
		// so pulses ride the curve instead of floating under it.
		const float ArcH = ComputeArcHeight(i, FVector::Dist(StartPoint, EndPoint));

		// Slide this line's flowing pulses along it. Outgoing flows owner -> target
		// (along 0..1); incoming flows target -> owner (reversed). Pulses are evenly
		// spaced by their index so they trail each other down the line.
		if (LinePulses.IsValidIndex(i))
		{
			const TArray<UStaticMeshComponent*>& Pulses = LinePulses[i];
			const int32 NumPulses = Pulses.Num();
			const bool bIncoming = RelationshipIncoming.IsValidIndex(i) && RelationshipIncoming[i];

			// Outgoing (selected is source) flows OUTWARD owner -> related; incoming
			// (selected is target) flows the opposite way, INWARD related -> owner. So the
			// two read as opposite motion. Arrowhead cones point the way they travel — on an
			// arc the direction is the curve's local tangent, evaluated per pulse below.
			for (int32 p = 0; p < NumPulses; ++p)
			{
				if (!Pulses[p])
				{
					continue;
				}
				float Along = FMath::Frac(PulsePhase + static_cast<float>(p) / static_cast<float>(NumPulses));
				if (bIncoming)
				{
					Along = 1.0f - Along;
				}
				const FVector PulseLoc = EvalArc(StartPoint, EndPoint, ArcH, Along);
				FVector TravelDir = EvalArcTangent(StartPoint, EndPoint, ArcH, Along);
				if (bIncoming)
				{
					TravelDir = -TravelDir;
				}
				const FRotator PulseRotation = UKismetMathLibrary::MakeRotFromZ(TravelDir);
				Pulses[p]->SetWorldLocationAndRotation(PulseLoc, PulseRotation);

				// Distance-proportional scale: nominal up close, growing with distance so
				// the pulse holds a roughly constant on-screen size instead of vanishing far away.
				float WorldScale = PulseSizeCm / 100.0f; // cone base mesh is 100 cm
				if (bHaveCam)
				{
					const float Factor = FMath::Max(FVector::Dist(CamLoc, PulseLoc) / PulseRefDistanceCm, 1.0f);
					WorldScale *= Factor;
				}
				Pulses[p]->SetWorldScale3D(FVector(WorldScale));
			}
		}
	}
}

void URelationshipVisualiserComponent::OnUnVisualize()
{
	for (int32 i = 0; i < RelationshipMeshComps.Num(); i++) {
		if (RelationshipMeshComps[i]) {
			RelationshipMeshComps[i]->DestroyComponent();
		}
	}
	for (TArray<UStaticMeshComponent*>& Pulses : LinePulses)
	{
		for (UStaticMeshComponent* Dot : Pulses)
		{
			if (Dot)
			{
				Dot->DestroyComponent();
			}
		}
	}
	LinePulses.Empty();
	RelationshipIncoming.Empty();
	PulsePhase = 0.0f;

	RelationshipMeshComps.Empty();
	TargetLocations.Empty();
	TargetActors.Empty();
	RelationshipData.Empty();
	LineColors.Empty();

	// No more lines on this component — drop it from the hover registry.
	ActiveVisualisers.Remove(this);
	Deactivate();
}

void URelationshipVisualiserComponent::SetupLineMesh(FVector StartPoint, FVector EndPoint, UStaticMesh* LineMeshObject,
				bool bIsIncoming, bool bSingleTwin, const FTTcTwinRelationshipInstanceType& RelationshipRef, AActor* TargetActor)
{
	if (LineMeshObject == nullptr) {
		return;
	}

	// Track the live target actor (if any) so the per-frame tick can follow it when it
	// moves; TargetLocations keeps the last-known position as a fallback.
	TargetLocations.Add(EndPoint);
	TargetActors.Add(TargetActor);
	RelationshipIncoming.Add(bIsIncoming);

	// Determine the line color. Source the incoming/outgoing colors and any per-relationship-name
	// overrides from Project Settings > Plugins > TurboTwin > Relationships, falling back to this
	// component's own defaults if the settings are unavailable. Precedence: a project-settings
	// name override, then this component's RelationshipColors name override, then direction color.
	FLinearColor IncomingColor = RedColor;   // teal default
	FLinearColor OutgoingColor = GreenColor;  // orange default
	const TMap<FString, FLinearColor>* SettingsOverrides = nullptr;
	if (const UTurboTwinSettings* Settings = UTurboTwinSettings::Get())
	{
		IncomingColor = Settings->RelationshipIncomingColor;
		OutgoingColor = Settings->RelationshipOutgoingColor;
		SettingsOverrides = &Settings->RelationshipColorOverrides;
	}

	FLinearColor LineColor;
	if (const FLinearColor* SettingOverride = SettingsOverrides ? SettingsOverrides->Find(RelationshipRef.Name) : nullptr)
	{
		LineColor = *SettingOverride;
	}
	else if (const FLinearColor* FoundColor = RelationshipColors.Find(RelationshipRef.Name))
	{
		LineColor = *FoundColor;
	}
	else
	{
		LineColor = bIsIncoming ? IncomingColor : OutgoingColor;
	}
	LineColors.Add(LineColor); // parallel to RelationshipMeshComps; used by the hover tooltip

	// Prefer the depth-test-disabled overlay material so relationship lines render
	// THROUGH occluding geometry (terrain, buildings, equipment). The lines are an
	// annotation overlay: they should stay visible even when something is in front of
	// them. Relationship lines are a distinct concern from geo line-string highlights
	// (roads/routes), so they have their own RelationshipLineMaterial setting under
	// Project Settings > Plugins > TurboTwin > Relationships. If it is unset we fall back
	// to the geo-line highlight material, then the cable material, then an engine material.
	UMaterialInterface* BaseMaterial = nullptr;
	if (const UTurboTwinSettings* Settings = UTurboTwinSettings::Get())
	{
		BaseMaterial = Settings->RelationshipLineMaterial.LoadSynchronous();
		if (!BaseMaterial)
		{
			BaseMaterial = Settings->GeoLineHighlightMaterial.LoadSynchronous();
		}
	}
	if (!BaseMaterial)
	{
		BaseMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/TurboTwin/Materials/M_Cable.M_Cable"));
	}
	if (!BaseMaterial)
	{
		// Fallback to engine's widget material which supports color tinting
		BaseMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/Widget3DPassThrough.Widget3DPassThrough"));
	}
	if (!BaseMaterial)
	{
		BaseMaterial = LineMeshObject->GetMaterial(0);
	}

	// Declutter mode lowers the glow so dense overlapping bundles don't bloom to white, and
	// makes the lines translucent so overlaps blend. Straight mode keeps the bright HDR look.
	const UTurboTwinSettings* GlareSettings = UTurboTwinSettings::Get();
	const bool bArc = GlareSettings && GlareSettings->bRelationshipArcedLines;
	const float EmissiveMul = bArc ? GlareSettings->RelationshipArcEmissiveIntensity : 8.0f;
	const float Intensity = bArc ? GlareSettings->RelationshipArcEmissiveIntensity : 40.0f;
	const float Opacity = bArc ? GlareSettings->RelationshipArcLineOpacity : 1.0f;

	UMaterialInstanceDynamic* DynMat = UMaterialInstanceDynamic::Create(BaseMaterial, GetOwner());

	// Try various parameter names that materials might use
	FLinearColor EmissiveColor = LineColor * EmissiveMul; // Boost for glow
	DynMat->SetVectorParameterValue(TEXT("Color"), LineColor);
	DynMat->SetVectorParameterValue(TEXT("BaseColor"), LineColor);
	DynMat->SetVectorParameterValue(TEXT("Emissive"), EmissiveColor);
	DynMat->SetVectorParameterValue(TEXT("EmissiveColor"), EmissiveColor);
	DynMat->SetVectorParameterValue(TEXT("GlowColor"), EmissiveColor);
	DynMat->SetScalarParameterValue(TEXT("EmissiveStrength"), EmissiveMul);
	DynMat->SetScalarParameterValue(TEXT("GlowIntensity"), EmissiveMul);
	// Params actually present on the depth-test-off highlight material
	// (M_HighlightOverlay_DepthTestOff): Color, Opacity, Intensity, FresnelPower, ScreenScale.
	// `Intensity` is the emissive multiplier (default 2) — too dim, so in a bright,
	// auto-exposed scene the line tonemaps to ~black. Push it well into HDR so the
	// colored line survives exposure in any scene. FresnelPower=0 removes the rim
	// falloff so the whole tube is colored (not just its silhouette).
	DynMat->SetScalarParameterValue(TEXT("Intensity"), Intensity);
	DynMat->SetScalarParameterValue(TEXT("Opacity"), Opacity);
	DynMat->SetScalarParameterValue(TEXT("FresnelPower"), 0.0f);

	// In declutter mode the line is a spline mesh (deformed into an arc); otherwise a plain
	// straight cylinder. USplineMeshComponent derives from UStaticMeshComponent, so both live
	// in RelationshipMeshComps and share the rest of the pipeline.
	UStaticMeshComponent* LineMesh = nullptr;
	if (bArc)
	{
		USplineMeshComponent* Spline = NewObject<USplineMeshComponent>(GetOwner());
		Spline->SetMobility(EComponentMobility::Movable);
		Spline->SetForwardAxis(ESplineMeshAxis::Z, false); // cylinder's long axis is Z
		LineMesh = Spline;
	}
	else
	{
		LineMesh = NewObject<UStaticMeshComponent>(GetOwner());
	}
	LineMesh->SetMaterial(0, DynMat);
	LineMesh->CastShadow = false;
	LineMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); // visual overlay, not a raycast target
	LineMesh->CreationMethod = EComponentCreationMethod::Instance;
	LineMesh->SetStaticMesh(LineMeshObject);
	LineMesh->RegisterComponent();

	// Position/scale/orient the line to span Start -> End (shared with the tick update). The
	// new line's index is the current count (it's appended just below).
	ApplyLineTransform(LineMesh, StartPoint, EndPoint, RelationshipMeshComps.Num());

	RelationshipMeshComps.Add(LineMesh);
	RelationshipData.Add(RelationshipRef);

	// Flowing direction pulses that travel along this line (kept parallel to the line).
	CreatePulsesForLine(BaseMaterial, LineColor);

	// This component now has at least one line — make it discoverable to the hover test.
	ActiveVisualisers.AddUnique(this);
}

void URelationshipVisualiserComponent::CreatePulsesForLine(UMaterialInterface* BaseMaterial, const FLinearColor& Color)
{
	TArray<UStaticMeshComponent*> Pulses;

	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	const bool bFlow = Settings ? Settings->bRelationshipFlowEnabled : true;
	const int32 Count = Settings ? Settings->RelationshipFlowPulseCount : 3;
	const float DiameterCm = Settings ? Settings->RelationshipFlowPulseSizeCm : 30.0f;

	// Match the line's reduced glow/opacity when in declutter mode (see SetupLineMesh).
	const bool bArc = Settings && Settings->bRelationshipArcedLines;
	const float PulseIntensity = bArc ? Settings->RelationshipArcEmissiveIntensity : 40.0f;
	const float PulseOpacity = bArc ? Settings->RelationshipArcLineOpacity : 1.0f;

	if (bFlow && Count > 0 && BaseMaterial)
	{
		// Cone (apex along +Z) so each pulse is an arrowhead pointing in its travel
		// direction — the tick orients it each frame.
		if (UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone")))
		{
			// Darker than the line (same hue) so the arrowhead reads as a distinct pulse
			// riding on the brighter line rather than washing out to white.
			const FLinearColor PulseColor = Color * 0.4f;
			const FLinearColor Emissive = PulseColor * 4.0f;
			const float MeshScale = DiameterCm / 100.0f; // cone base mesh is 100 cm
			for (int32 i = 0; i < Count; ++i)
			{
				UStaticMeshComponent* Dot = NewObject<UStaticMeshComponent>(GetOwner());
				Dot->SetStaticMesh(Cone);
				Dot->CastShadow = false;
				Dot->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Dot->CreationMethod = EComponentCreationMethod::Instance;

				if (UMaterialInstanceDynamic* DotMat = UMaterialInstanceDynamic::Create(BaseMaterial, GetOwner()))
				{
					DotMat->SetVectorParameterValue(TEXT("Color"), PulseColor);
					DotMat->SetVectorParameterValue(TEXT("BaseColor"), PulseColor);
					DotMat->SetVectorParameterValue(TEXT("Emissive"), Emissive);
					DotMat->SetVectorParameterValue(TEXT("EmissiveColor"), Emissive);
					DotMat->SetVectorParameterValue(TEXT("GlowColor"), Emissive);
					DotMat->SetScalarParameterValue(TEXT("EmissiveStrength"), 4.0f);
					DotMat->SetScalarParameterValue(TEXT("GlowIntensity"), 4.0f);
					// Real param on M_HighlightOverlay_DepthTestOff (see SetupLineMesh).
					DotMat->SetScalarParameterValue(TEXT("Intensity"), PulseIntensity);
					DotMat->SetScalarParameterValue(TEXT("Opacity"), PulseOpacity);
					DotMat->SetScalarParameterValue(TEXT("FresnelPower"), 0.0f);
					Dot->SetMaterial(0, DotMat);
				}

				Dot->RegisterComponent();
				Dot->SetWorldScale3D(FVector(MeshScale));
				Pulses.Add(Dot);
			}
		}
	}

	LinePulses.Add(Pulses); // may be empty (flow disabled) — kept parallel either way
}

void URelationshipVisualiserComponent::ApplyLineTransform(UStaticMeshComponent* LineMesh, const FVector& StartPoint, const FVector& EndPoint, int32 LineIndex) const
{
	if (!LineMesh)
	{
		return;
	}

	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	const float XYScale = Settings ? (Settings->RelationshipLineThicknessCm / 100.0f) : (LineMeshThickness * 0.02f);

	// Declutter mode: the line is a spline mesh bowed into a vertical arc. Drive it from the
	// shared arc definition (quadratic bezier endpoint tangents) so it matches the pulses and
	// hover test exactly. The spline auto-stretches the mesh along its length, so only the
	// cross-section (X/Y) needs scaling for thickness.
	if (USplineMeshComponent* Spline = Cast<USplineMeshComponent>(LineMesh))
	{
		const float H = ComputeArcHeight(LineIndex, FVector::Dist(StartPoint, EndPoint));
		const FVector StartTan = EvalArcTangent(StartPoint, EndPoint, H, 0.0f);
		const FVector EndTan = EvalArcTangent(StartPoint, EndPoint, H, 1.0f);
		Spline->SetStartScale(FVector2D(XYScale, XYScale), false);
		Spline->SetEndScale(FVector2D(XYScale, XYScale), false);
		Spline->SetStartAndEnd(StartPoint, StartTan, EndPoint, EndTan, /*bUpdateMesh=*/true);
		return;
	}

	const FVector Midpoint = (StartPoint + EndPoint) * 0.5f;
	const FVector Direction = EndPoint - StartPoint; // MakeRotFromZ normalizes internally
	const float Distance = FVector::Dist(StartPoint, EndPoint);

	// UE default cylinder is 100 units tall / 100 cm across: position at the midpoint,
	// scale Z by Distance/100 for length, X/Y to the configured tube diameter (cm/100).
	const float ZScale = Distance / 100.0f;
	LineMesh->SetWorldLocation(Midpoint);
	LineMesh->SetWorldScale3D(FVector(XYScale, XYScale, ZScale));
	LineMesh->SetWorldRotation(UKismetMathLibrary::MakeRotFromZ(Direction));
}

void URelationshipVisualiserComponent::GenerateVisualization(AActor* Owner, FString ConnectionName, FString& TwinId, UStaticMesh* LineMesh, bool bSingleTwin)
{
	FlushPersistentDebugLines(GetWorld());

	/** Gettin reference to TurboTwinSubsystem */
	UTurboTwinSubsystem* TurboTwinSubSystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();
	if (!TurboTwinSubSystem) {
		return;
	}

	TArray<FTTcTwinRelationshipInstanceType> OutRelationships;

	/** Filling out relationships from client cache */
	USTDBFunctionLibrary::GetTwinRelationships(TwinId, OutRelationships, ConnectionName);

	/** Visualizing relationships */
	for (const FTTcTwinRelationshipInstanceType& RelationshipRef : OutRelationships)
	{
		// Resolve which twin on the other end of this relationship to connect to, and
		// whether it's incoming (this twin is the target) or outgoing (this twin is the source).
		FString RelatedTwinId;
		bool bIsIncoming;
		if (RelationshipRef.SourceTwinId == TwinId)
		{
			RelatedTwinId = RelationshipRef.TargetTwinId;
			bIsIncoming = false; // outgoing: this twin -> target
		}
		else
		{
			RelatedTwinId = RelationshipRef.SourceTwinId;
			bIsIncoming = true;  // incoming: source -> this twin
		}

		// Resolve the related twin by its authoritative TwinId (ATwinActor::GetTwinId()).
		// The previous UGameplayStatics::GetAllActorsWithTag(...)[0] lookup could return a
		// stale, duplicate, or otherwise wrong actor that still carried the TwinId tag,
		// drawing the line to an unrelated twin / empty space. GetTwinActorInSceneById
		// matches the live twin actor deterministically (and skips if it isn't spawned).
		ATwinActor* TargetTwinActor = nullptr;
		if (!TurboTwinSubSystem->GetTwinActorInSceneById(RelatedTwinId, TargetTwinActor) || !TargetTwinActor)
		{
			continue; // target twin not spawned in the scene
		}

		// Only draw lines to twins that are valid relationship endpoints — point-like
		// physical assets (equipment, vehicles, buildings). The project's asset/model
		// system marks abstract twins (departments, orientation steps) and spatial zones
		// (areas) as non-linkable, since a 3D connector to those is meaningless (they have
		// no point in the world, or sit at an odd zone centroid). This is load-independent,
		// so lazy-loaded equipment still gets a line even before its mesh streams in.
		if (!TargetTwinActor->IsRelationshipLinkable())
		{
			continue;
		}

		// Secondary guard: a linkable twin that somehow never got positioned (still at the
		// world origin) — don't draw a line into the ground at (0,0,0). Guard on the real
		// actor position (the marker would sit at origin + offset, not exactly zero).
		//
		// A twin whose geometry is authored relative to a shared USD scene root sits at the
		// origin BY DESIGN — its layout lives in the mesh transforms, not in its pivot — so
		// having loaded geometry is proof of placement and overrides the origin test. Without
		// this exemption every line in such a project is silently dropped.
		if (TargetTwinActor->GetActorLocation().IsNearlyZero() && !TargetTwinActor->HasGeometryBounds())
		{
			continue;
		}

		// Connect the twins at their marker icons rather than their model bases.
		SetupLineMesh(GetLineAnchor(Owner), GetLineAnchor(TargetTwinActor), LineMesh, bIsIncoming, bSingleTwin, RelationshipRef, TargetTwinActor);
	}

	

	////Relationship incoming
	//for (FDTDLRelationship IncomingRel : TwinRef.IncomingRelationships) 
	//{
	//	ATwinActor* TwinActor;
	//	TurboTwinSubSystem->GetTwinActorInSceneById(IncomingRel.SourceId, TwinActor);
	//	if (TwinActor != nullptr) 
	//	{
	//		SetupLineMesh(GetOwner(), TwinActor, LineMesh, true, bSingleTwin, IncomingRel);
	//	}
	//}

	////Relationship Outgoing
	//for (FDTDLRelationship OutgoingRel : TwinRef.OutgoingRelationships) 
	//{
	//	ATwinActor* TwinActor;
	//	TurboTwinSubSystem->GetTwinActorInSceneById(OutgoingRel.TargetId, TwinActor);
	//	if (TwinActor != nullptr) {
	//		SetupLineMesh(GetOwner(), TwinActor, LineMesh, false, bSingleTwin, OutgoingRel);
	//	}
	//}

	Activate();
}

void URelationshipVisualiserComponent::GenerateVisualizationSingle(UObject* Object, AActor* TargetActor, const FTTcDigitalTwinType& TwinRef, UStaticMesh* LineMesh)
{
	if (!TargetActor)
	{
		return;
	}
	SetupLineMesh(GetLineAnchor(GetOwner()), GetLineAnchor(TargetActor), LineMesh, false, true, FTTcTwinRelationshipInstanceType(), TargetActor);
}

bool URelationshipVisualiserComponent::QueryHoveredLine(const FVector& RayOrigin, const FVector& RayDir,
	const FVector& CamLoc, FHoveredRelationship& OutHit) const
{
	if (RelationshipMeshComps.Num() == 0)
	{
		return false;
	}

	const AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		return false;
	}

	// Same anchor + endpoints the tick uses, so the hover line matches what's drawn.
	const FVector StartPoint = GetLineAnchor(OwnerActor);

	// Build the cursor ray as a long segment for the segment-segment closest-point test.
	const FVector RayEnd = RayOrigin + RayDir.GetSafeNormal() * 1.0e7f;

	// Reference distance at which BaseToleranceCm applies; beyond it the tolerance grows so a
	// far line keeps roughly the same clickable on-screen width. Mirrors the pulse scaling.
	constexpr float HoverRefDistanceCm = 2500.0f;
	constexpr float BaseToleranceCm = 30.0f;

	bool bFound = false;
	float BestRayDist = TNumericLimits<float>::Max();

	for (int32 i = 0; i < RelationshipMeshComps.Num(); ++i)
	{
		if (!RelationshipMeshComps[i] || !RelationshipData.IsValidIndex(i))
		{
			continue;
		}

		const FVector EndPoint = TargetLocations.IsValidIndex(i) ? TargetLocations[i] : StartPoint;

		// In arc mode the drawn line is curved, so test the cursor ray against the arc sampled
		// as a short polyline (matching the spline visual); straight lines use a single segment.
		const float ArcH = ComputeArcHeight(i, FVector::Dist(StartPoint, EndPoint));
		const int32 NumSamples = (ArcH > KINDA_SMALL_NUMBER) ? 12 : 1;

		FVector PrevPoint = StartPoint;
		for (int32 s = 1; s <= NumSamples; ++s)
		{
			const float T = static_cast<float>(s) / static_cast<float>(NumSamples);
			const FVector CurPoint = EvalArc(StartPoint, EndPoint, ArcH, T);

			FVector ClosestOnRay, ClosestOnLine;
			FMath::SegmentDistToSegmentSafe(RayOrigin, RayEnd, PrevPoint, CurPoint, ClosestOnRay, ClosestOnLine);
			PrevPoint = CurPoint;

			const float GapCm = FVector::Dist(ClosestOnRay, ClosestOnLine);
			const float RayDist = FVector::Dist(RayOrigin, ClosestOnRay);

			// Distance-scaled tolerance: a far line is thinner on screen, so widen the world
			// threshold proportionally (using the actual camera, not the ray origin which may be
			// the near plane) to keep the hover target a constant apparent thickness.
			const float CamDist = FVector::Dist(CamLoc, ClosestOnLine);
			const float Tolerance = BaseToleranceCm * FMath::Max(CamDist / HoverRefDistanceCm, 1.0f);

			if (GapCm <= Tolerance && RayDist < BestRayDist)
			{
				BestRayDist = RayDist;
				OutHit.Data = RelationshipData[i];
				OutHit.bIncoming = RelationshipIncoming.IsValidIndex(i) && RelationshipIncoming[i];
				OutHit.RayDistance = RayDist;
				OutHit.Color = LineColors.IsValidIndex(i) ? LineColors[i] : FLinearColor::White;
				OutHit.FarActor = TargetActors.IsValidIndex(i) ? TargetActors[i] : nullptr;
				OutHit.NearActor = const_cast<AActor*>(OwnerActor); // source twin that drew this line
				bFound = true;
			}
		}
	}

	return bFound;
}

bool URelationshipVisualiserComponent::FindHoveredLineGlobal(const FVector& RayOrigin, const FVector& RayDir,
	const FVector& CamLoc, FHoveredRelationship& OutHit)
{
	bool bFound = false;
	float BestRayDist = TNumericLimits<float>::Max();

	// Compact dead weak pointers as we go so the registry doesn't grow stale.
	for (int32 i = ActiveVisualisers.Num() - 1; i >= 0; --i)
	{
		URelationshipVisualiserComponent* Comp = ActiveVisualisers[i].Get();
		if (!Comp)
		{
			ActiveVisualisers.RemoveAt(i);
			continue;
		}

		FHoveredRelationship Candidate;
		if (Comp->QueryHoveredLine(RayOrigin, RayDir, CamLoc, Candidate) && Candidate.RayDistance < BestRayDist)
		{
			BestRayDist = Candidate.RayDistance;
			OutHit = Candidate;
			bFound = true;
		}
	}

	return bFound;
}

void URelationshipVisualiserComponent::UpdateVisualMeshCoordinates(FVector NewCoordinate)
{
	if (RelationshipMeshComps.IsEmpty())
	{
		return;
	}

	// Called from the owner twin's tick as it moves. Anchor the source end at the owner's
	// marker icon (NewCoordinate — the owner's actor location — is the fallback), and
	// re-read each line's far end from its live target marker so dynamic twins on either
	// end stay connected. The per-frame tick does the same; this path keeps lines correct
	// on the exact frame the owner moves.
	const AActor* OwnerActor = GetOwner();
	const FVector StartPoint = OwnerActor ? GetLineAnchor(OwnerActor) : NewCoordinate;
	for (int32 i = 0; i < RelationshipMeshComps.Num(); i++)
	{
		UStaticMeshComponent* LineMesh = RelationshipMeshComps[i];
		if (!LineMesh)
		{
			continue;
		}

		FVector EndPoint = TargetLocations.IsValidIndex(i) ? TargetLocations[i] : StartPoint;
		if (TargetActors.IsValidIndex(i) && TargetActors[i].IsValid())
		{
			EndPoint = GetLineAnchor(TargetActors[i].Get());
			if (TargetLocations.IsValidIndex(i))
			{
				TargetLocations[i] = EndPoint;
			}
		}

		ApplyLineTransform(LineMesh, StartPoint, EndPoint, i);
	}
}