// Copyright 2026 Arvikasoft.

#include "Components/Geospatial/GeoLineStringVisualActor.h"
#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "RenderingThread.h"
#include "EngineUtils.h"

namespace
{
	/** A closed line: at least 4 positions, the last equal to the first in latitude
	 *  and longitude (altitude is not compared). A, B, A is an out and back line. */
	bool IsClosedLine(const TArray<FTTcGeoPositionType>& Coordinates)
	{
		if (Coordinates.Num() < 4)
		{
			return false;
		}
		const FTTcGeoPositionType& First = Coordinates[0];
		const FTTcGeoPositionType& Last = Coordinates.Last();
		return First.Latitude == Last.Latitude && First.Longitude == Last.Longitude;
	}
}

TArray<FVector> AGeoLineStringVisualActor::ClampedCurveTangents(const TArray<FVector>& Points, bool bClosed)
{
	const int32 N = Points.Num();
	auto At = [&Points, N, bClosed](int32 i) -> const FVector&
	{
		return Points[bClosed ? (i + N) % N : FMath::Clamp(i, 0, N - 1)];
	};
	TArray<FVector> Tangents;
	Tangents.Reserve(N);
	for (int32 i = 0; i < N; ++i)
	{
		const FVector& Prev = At(i - 1);
		const FVector& Cur = At(i);
		const FVector& Next = At(i + 1);
		FVector Tangent = 0.5 * (Next - Prev);
		// The shorter of the two segments at the point; an open end has only one.
		double Limit = TNumericLimits<double>::Max();
		for (const double SegmentLength : {FVector::Dist(Prev, Cur), FVector::Dist(Cur, Next)})
		{
			if (SegmentLength > 0.0)
			{
				Limit = FMath::Min(Limit, SegmentLength);
			}
		}
		const double Length = Tangent.Size();
		if (Length > Limit)
		{
			Tangent *= Limit / Length;
		}
		Tangents.Add(Tangent);
	}
	return Tangents;
}

AGeoLineStringVisualActor::AGeoLineStringVisualActor()
{
	SplineComp = CreateDefaultSubobject<USplineComponent>(TEXT("SplineComp"));
	SplineComp->SetupAttachment(SceneRoot);
	SplineComp->ClearSplinePoints();
}

void AGeoLineStringVisualActor::BuildVisualization(const FTTcGeospatialValueType& Value)
{
	if (Value.IsLineString())
	{
		BuildLineString(Value.GetAsLineString());
	}
	// MultiLineString support planned for future
}

void AGeoLineStringVisualActor::UpdateFromValue(const FTTcGeospatialValueType& Value)
{
	// Override the base clear-then-rebuild: BuildLineString reconciles the segment
	// pool in place (reusing USplineMeshComponents), so do not destroy them first.
	// Only a geo-type change (a property should not change type) needs the full reset.
	if (Value.IsLineString())
	{
		BuildLineString(Value.GetAsLineString());
	}
	else
	{
		Super::UpdateFromValue(Value);
	}
}

void AGeoLineStringVisualActor::ClearVisualization()
{
	// Destroy existing spline mesh segments
	for (USplineMeshComponent* Segment : SplineMeshSegments)
	{
		if (Segment && IsValid(Segment))
		{
			Segment->DestroyComponent();
		}
	}
	SplineMeshSegments.Empty();
	LineMaterial = nullptr;
	PathPointsWS.Reset();

	if (SplineComp)
	{
		SplineComp->ClearSplinePoints();
	}
}

void AGeoLineStringVisualActor::BuildLineString(const FTTcGeoLineStringType& LineString)
{
	if (LineString.Coordinates.Num() < 2)
	{
		UE_LOG(LogTemp, Warning, TEXT("[GeoLine %s:%s] Need at least 2 coordinates for a line string"),
			*TwinId, *PropertyName.ToString());
		// Was a valid line before, is not now: drop the stale segments, since
		// UpdateFromValue no longer clears up front and nothing else will.
		ClearVisualization();
		return;
	}

	// Convert all positions to Unreal world coordinates
	TArray<FVector> WorldPositions;
	WorldPositions.Reserve(LineString.Coordinates.Num());
	for (const FTTcGeoPositionType& Pos : LineString.Coordinates)
	{
		WorldPositions.Add(ConvertPosition(Pos));
	}
	// A closed line loops: drop the closing copy and let the spline close itself, so
	// the seam has no kink. The closing segment is in GetSplineLength, so the
	// subdivisions below cover it.
	const bool bClosed = IsClosedLine(LineString.Coordinates);
	if (bClosed)
	{
		WorldPositions.Pop();
	}

	// Place actor at first point
	SetActorLocation(WorldPositions[0]);

	// Add spline points in local space
	const FTransform ActorTransform = GetActorTransform();
	TArray<FVector> LocalPositions;
	LocalPositions.Reserve(WorldPositions.Num());
	for (const FVector& WorldPos : WorldPositions)
	{
		LocalPositions.Add(ActorTransform.InverseTransformPosition(WorldPos));
	}
	SplineComp->ClearSplinePoints();
	for (const FVector& LocalPos : LocalPositions)
	{
		SplineComp->AddSplinePoint(LocalPos, ESplineCoordinateSpace::Local, false);
	}
	SplineComp->SetClosedLoop(bClosed, false);

	// A smooth curve whose tangents cannot overshoot a short segment (the spline's
	// own Curve tangents loop at uneven corners). A set tangent makes the point
	// CurveCustomTangent, so UpdateSpline keeps it.
	const TArray<FVector> Tangents = ClampedCurveTangents(LocalPositions, bClosed);
	for (int32 i = 0; i < Tangents.Num(); ++i)
	{
		SplineComp->SetTangentsAtSplinePoint(i, Tangents[i], Tangents[i], ESplineCoordinateSpace::Local, false);
	}
	SplineComp->UpdateSpline();

	// Find the engine cylinder mesh for spline mesh segments
	UStaticMesh* CylinderMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (!CylinderMesh)
	{
		UE_LOG(LogTemp, Error, TEXT("[GeoLine %s:%s] Could not load engine cylinder mesh for spline segments"),
			*TwinId, *PropertyName.ToString());
		return;
	}

	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();

	// Reuse the existing MID across updates: an in-place rebuild keeps its segments,
	// which already point at it. Only create one on the first build.
	if (!LineMaterial)
	{
		CreateLineMaterial();
	}
	RefreshLineParams();

	// Get tube radius from settings if not explicitly set
	float EffectiveRadius = TubeRadius;
	if (EffectiveRadius <= 0.0f)
	{
		EffectiveRadius = Settings ? Settings->RouteHighlightThickness : 30.0f;
	}

	// Subdivide the spline for smoother rendering
	// Calculate number of subdivisions based on spline length
	const float SplineLength = SplineComp->GetSplineLength();
	// Target segment length (smaller = smoother, more draw calls) and draw distance; the
	// graphics tier writes both (UTurboTwinGameUserSettings::ApplyPluginTier).
	const float SegmentLength = Settings ? FMath::Max(Settings->GeoLineSegmentLengthCm, 10.0f) : 200.0f;
	const float CullDistance = Settings ? Settings->GeoLineCullDistanceCm : 0.0f;
	const int32 NumSubdivisions = FMath::Max(1, FMath::CeilToInt(SplineLength / SegmentLength));

	const float MeshScale = EffectiveRadius / 50.0f; // Default cylinder is 100 units diameter = 50 radius

	BuiltRadius = EffectiveRadius;
	PathPointsWS.Reset(NumSubdivisions + 1);
	for (int32 i = 0; i <= NumSubdivisions; ++i)
	{
		PathPointsWS.Add(SplineComp->GetLocationAtDistanceAlongSpline(
			(static_cast<float>(i) / NumSubdivisions) * SplineLength, ESplineCoordinateSpace::World));
	}

	// Reconcile the spline-mesh segment pool in place. A changed line string (a
	// re-planned route, a streamed geometry update) used to run ClearVisualization ->
	// destroy every USplineMeshComponent, then NewObject + RegisterComponent the whole
	// chain again: a frame hitch and GC spike proportional to the line length. Instead
	// reuse the segments already present, updating only each one's endpoints and scale,
	// and create or destroy only the difference when the subdivision count changes.
	// (Identical re-deliveries never reach here -- UGeoVisualComponent::
	// HandleGeospatialProperty gates them out before UpdateFromValue runs.)
	for (int32 i = 0; i < NumSubdivisions; ++i)
	{
		USplineMeshComponent* SplineMesh = nullptr;
		if (SplineMeshSegments.IsValidIndex(i))
		{
			SplineMesh = SplineMeshSegments[i];
		}
		const bool bNewSegment = !(SplineMesh && IsValid(SplineMesh));
		if (bNewSegment)
		{
			SplineMesh = NewObject<USplineMeshComponent>(this);
			SplineMesh->SetStaticMesh(CylinderMesh);
			SplineMesh->SetMobility(EComponentMobility::Movable);
			SplineMesh->SetForwardAxis(ESplineMeshAxis::Z); // Cylinder mesh is Z-up
			// Spline meshes are non-Nanite; route tubes don't need to cast shadows.
			// Disabling shadow casting keeps them out of the Virtual Shadow Map
			// non-Nanite marking pass (avoids the "marking job overflow" message).
			SplineMesh->SetCastShadow(false);
			// M_Cable widens the tube with World Position Offset (camera distance x ScreenScale),
			// which the mesh bounds don't include. A thin tube near the ground then flickers in
			// and out of occlusion culling. Inflate the bounds instead of the mesh.
			// A fixed scale: covers ~5 km at ScreenScale 0.003 on 200 cm segments,
			// doubled because a highlight draws the line at 2x ScreenScale
			// (HighlightEmphasisScale). Derive it from the material's ScreenScale if that
			// gets tuned much higher.
			SplineMesh->BoundsScale = 16.0f * HighlightEmphasisScale;
			if (CullDistance > 0.0f)
			{
				SplineMesh->SetCullDistance(CullDistance);
			}
			SplineMesh->AttachToComponent(SceneRoot, FAttachmentTransformRules::KeepRelativeTransform);
			if (LineMaterial)
			{
				SplineMesh->SetMaterial(0, LineMaterial);
			}
		}

		// Defer the mesh proxy rebuild to the single SetStartAndEnd below.
		SplineMesh->SetStartScale(FVector2D(MeshScale, MeshScale), /*bUpdateMesh=*/false);
		SplineMesh->SetEndScale(FVector2D(MeshScale, MeshScale), /*bUpdateMesh=*/false);

		// Get positions and tangents at subdivision points along the spline
		const float StartDistance = (static_cast<float>(i) / NumSubdivisions) * SplineLength;
		const float EndDistance = (static_cast<float>(i + 1) / NumSubdivisions) * SplineLength;

		const FVector StartPos = SplineComp->GetLocationAtDistanceAlongSpline(StartDistance, ESplineCoordinateSpace::Local);
		const FVector EndPos = SplineComp->GetLocationAtDistanceAlongSpline(EndDistance, ESplineCoordinateSpace::Local);

		// Get tangents scaled to segment length for smooth interpolation
		const FVector StartTangent = SplineComp->GetTangentAtDistanceAlongSpline(StartDistance, ESplineCoordinateSpace::Local).GetSafeNormal() * (EndDistance - StartDistance);
		const FVector EndTangent = SplineComp->GetTangentAtDistanceAlongSpline(EndDistance, ESplineCoordinateSpace::Local).GetSafeNormal() * (EndDistance - StartDistance);

		SplineMesh->SetStartAndEnd(StartPos, StartTangent, EndPos, EndTangent, /*bUpdateMesh=*/true);

		if (bNewSegment)
		{
			SplineMesh->RegisterComponent();
			if (SplineMeshSegments.IsValidIndex(i))
			{
				SplineMeshSegments[i] = SplineMesh;
			}
			else
			{
				SplineMeshSegments.Add(SplineMesh);
			}
		}
	}

	// Destroy any segments left over when the new line needs fewer than before.
	for (int32 i = SplineMeshSegments.Num() - 1; i >= NumSubdivisions; --i)
	{
		if (USplineMeshComponent* Extra = SplineMeshSegments[i])
		{
			if (IsValid(Extra))
			{
				Extra->DestroyComponent();
			}
		}
		SplineMeshSegments.RemoveAt(i);
	}

	UE_LOG(LogTemp, Log, TEXT("[GeoLine %s:%s] Built line string with %d subdivided segments (from %d points), tube radius=%.1f"),
		*TwinId, *PropertyName.ToString(), NumSubdivisions, LineString.Coordinates.Num(), EffectiveRadius);
}

void AGeoLineStringVisualActor::CreateLineMaterial()
{
	// Line material from Project Settings > TurboTwin > Geospatial (default M_Cable;
	// supports Color, Emissive parameters). Depth tested: its depth-tested twin, or the
	// on-top material when that one is unset.
	const UTurboTwinSettings* Settings = UTurboTwinSettings::Get();
	UMaterialInterface* BaseMaterial = (Settings && bDepthTested) ? Settings->GeoLineDepthTestedMaterial.LoadSynchronous() : nullptr;
	if (!BaseMaterial)
	{
		BaseMaterial = Settings ? Settings->GeoLineMaterial.LoadSynchronous() : nullptr;
	}
	if (!BaseMaterial)
	{
		// Fallback to engine's widget material which supports color tinting
		BaseMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/Widget3DPassThrough.Widget3DPassThrough"));
	}
	if (!BaseMaterial)
	{
		BaseMaterial = UMaterial::GetDefaultMaterial(MD_Surface);
	}

	LineMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
	if (LineMaterial)
	{
		// The material's authored strength is the baseline highlight/suppression scale from.
		DefaultEmissiveStrength = LineMaterial->K2_GetScalarParameterValue(TEXT("EmissiveStrength"));
		ScreenScale = LineMaterial->K2_GetScalarParameterValue(TEXT("ScreenScale"));
	}
}

void AGeoLineStringVisualActor::SetDepthTested(bool bInDepthTested)
{
	if (bDepthTested == bInDepthTested) return;
	bDepthTested = bInDepthTested;
	if (!LineMaterial) return; // Not built yet: the first build picks the material.

	// Depth test is a material property, not a parameter, and a MID cannot change its
	// parent at runtime: replace the MID. Drain parameter updates queued against the
	// old one first (see EndPlay).
	FlushRenderingCommands();
	CreateLineMaterial();
	for (USplineMeshComponent* Segment : SplineMeshSegments)
	{
		if (Segment && IsValid(Segment))
		{
			Segment->SetMaterial(0, LineMaterial);
		}
	}
	RefreshLineParams();
}

FVector AGeoLineStringVisualActor::GetLabelAnchor() const
{
	if (SplineComp && SplineComp->GetNumberOfSplinePoints() > 0)
	{
		return SplineComp->GetLocationAtDistanceAlongSpline(SplineComp->GetSplineLength() * 0.5f, ESplineCoordinateSpace::World);
	}
	return Super::GetLabelAnchor();
}

TArray<FVector> AGeoLineStringVisualActor::GetWaypointsWorld() const
{
	TArray<FVector> Out;
	if (SplineComp)
	{
		const int32 NumPts = SplineComp->GetNumberOfSplinePoints();
		Out.Reserve(NumPts + 1); // room for the closing point
		for (int32 i = 0; i < NumPts; ++i)
		{
			Out.Add(SplineComp->GetLocationAtSplinePoint(i, ESplineCoordinateSpace::World));
		}
		// A closed line ends where it started, so a flight along it runs the whole loop.
		if (SplineComp->IsClosedLoop() && NumPts > 0)
		{
			Out.Add(FVector(Out[0])); // a copy: TArray::Add asserts on a reference into itself
		}
	}
	return Out;
}

void AGeoLineStringVisualActor::SetHighlight(bool bEnable, const FLinearColor& HighlightColor, float PulseAlpha)
{
	Super::SetHighlight(bEnable, HighlightColor, PulseAlpha);
	HighlightPulse = PulseAlpha;
	RefreshLineParams();
}

void AGeoLineStringVisualActor::ApplyVisualizationColor()
{
	RefreshLineParams();
}

void AGeoLineStringVisualActor::SetHovered(bool bInHovered)
{
	if (bHovered == bInHovered) return;
	bHovered = bInHovered;
	RefreshLineParams();
}

AGeoLineStringVisualActor* AGeoLineStringVisualActor::FindHoveredLine(const UWorld* World, const FVector& RayOrigin,
	const FVector& RayDir, const FVector& CamLoc, float& OutRayDistance)
{
	// Pick margin over the drawn width, so a thin line is not fiddly to hit.
	constexpr float PickScale = 1.5f;

	AGeoLineStringVisualActor* Best = nullptr;
	OutRayDistance = TNumericLimits<float>::Max();
	if (!World)
	{
		return nullptr;
	}

	const FVector RayEnd = RayOrigin + RayDir.GetSafeNormal() * 1.0e7f;
	// Brute force over every segment of every line per hover tick (~1k
	// segments per site). Add a coarse bounds reject per line if sites grow far larger.
	for (TActorIterator<AGeoLineStringVisualActor> It(World); It; ++It)
	{
		AGeoLineStringVisualActor* Line = *It;
		if (Line->IsHidden() || Line->PathPointsWS.Num() < 2)
		{
			continue;
		}
		const TArray<FVector>& P = Line->PathPointsWS;
		for (int32 i = 1; i < P.Num(); ++i)
		{
			FVector OnRay, OnLine;
			FMath::SegmentDistToSegmentSafe(RayOrigin, RayEnd, P[i - 1], P[i], OnRay, OnLine);
			// What M_Cable draws: mesh radius plus WPO widening (camera distance x ScreenScale).
			const float Tolerance = (Line->BuiltRadius + FVector::Dist(CamLoc, OnLine) * Line->ScreenScale) * PickScale;
			const float RayDist = FVector::Dist(RayOrigin, OnRay);
			if (FVector::Dist(OnRay, OnLine) <= Tolerance && RayDist < OutRayDistance)
			{
				OutRayDistance = RayDist;
				Best = Line;
			}
		}
	}
	return Best;
}

void AGeoLineStringVisualActor::RefreshLineParams()
{
	if (!LineMaterial) return;

	// M_Cable exposes Color and EmissiveStrength (emissive = Color * EmissiveStrength), and
	// ScreenScale, the on-screen width it adds with World Position Offset.
	auto Apply = [this](const FLinearColor& Color, float StrengthScale, float WidthScale)
	{
		LineMaterial->SetVectorParameterValue(TEXT("Color"), Color);
		LineMaterial->SetScalarParameterValue(TEXT("EmissiveStrength"), DefaultEmissiveStrength * StrengthScale);
		LineMaterial->SetScalarParameterValue(TEXT("ScreenScale"), ScreenScale * WidthScale);
	};

	if (bIsHighlighted)
	{
		// Pulse between the authored strength and double it, drawn wider. Width comes from
		// ScreenScale alone (one material parameter, no segment rebuild); the mesh radius
		// stays, so the line reads about 2x wide from a distance, less up close.
		Apply(CurrentHighlightColor, 1.0f + HighlightPulse, HighlightEmphasisScale);
	}
	else
	{
		// Hover brightens, like a marker icon under the cursor; a dimmed line (another
		// shape of its twin is highlighted) fades.
		Apply(VisualizationColor, (bHovered ? 2.0f : 1.0f) * GetDimFactor(), 1.0f);
	}
}

void AGeoLineStringVisualActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// UE 5.6's render command pipe fatal-asserts if a queued parameter-update lambda
	// runs against a MID whose render proxy is already marked deleted. Drain any
	// in-flight commands targeting LineMaterial before it gets GC'd along with this actor.
	if (LineMaterial)
	{
		FlushRenderingCommands();
	}
	Super::EndPlay(EndPlayReason);
}
