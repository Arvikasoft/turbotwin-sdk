// Copyright 2026 Arvikasoft.

#include "Highlight/TwinHighlightSubsystem.h"
#include "TwinActor.h"
#include "TurboTwinSubsystem.h"
#include "UI/Widgets/DefaultIconWidget.h"
#include "Components/Geospatial/GeoVisualComponent.h"
#include "Components/Geospatial/GeoVisualActor.h"
#include "Components/Geospatial/GeoPolygonVisualActor.h"
#include "Components/Geospatial/GeoLineStringVisualActor.h"
#include "Components/Geospatial/GeoPointVisualActor.h"
#include "Components/TwinVisualModelComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/MeshComponent.h"
#include "TurboTwinToolsFrameworkSubsystem.h"
#include "ProjectSettings/TurboTwinProjectSettings.h"
#include "ModuleBindings/Types/TmpElementTypeType.g.h"
#include "ModuleBindings/Tables/TTcDigitalTwinTable.g.h"
#include "Helpers/STDBHelperUtilities.h"
#include "Helpers/DtdlHelperFunctionLibrary.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogTwinHighlight, Log, All);

namespace
{
	/** The property's DTDL display name, else the property name. */
	FString ResolveGeoPropertyLabel(ATwinActor* TwinActor, FName PropertyName)
	{
		const FString Name = PropertyName.ToString();
		const FString ConnectionName = TwinActor->GetConnectionName();
		UTTcDbConnection* CoreConn = FSTDBHelperUtilities::GetCoreConnection(ConnectionName);
		if (!CoreConn || !CoreConn->Db || !CoreConn->Db->DigitalTwin)
		{
			return Name;
		}
		const FTTcDigitalTwinType TwinData = CoreConn->Db->DigitalTwin->TwinId->Find(TwinActor->GetTwinId());
		FPropertyWithSource Found;
		if (TwinData.Dtmi.IsEmpty()
			|| !UDtdlHelperFunctionLibrary::GetPropertyWithSource(TwinData.Dtmi, Name, true, Found, ConnectionName))
		{
			return Name;
		}
		for (const auto& Entry : Found.Property.DisplayName.Entries)
		{
			if (!Entry.Value.IsEmpty())
			{
				return Entry.Value;
			}
		}
		return Name;
	}
}

void UTwinHighlightSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UE_LOG(LogTwinHighlight, Log, TEXT("TwinHighlightSubsystem initialized"));
}

void UTwinHighlightSubsystem::Deinitialize()
{
	ClearAllHighlights();
	Super::Deinitialize();
}

TStatId UTwinHighlightSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTwinHighlightSubsystem, STATGROUP_Tickables);
}

void UTwinHighlightSubsystem::Tick(float DeltaTime)
{
	if (ActiveHighlights.Num() == 0) return;

	AccumulatedTime += DeltaTime;

	for (auto& Pair : ActiveHighlights)
	{
		FActiveHighlight& Highlight = Pair.Value;
		const float Elapsed = AccumulatedTime - Highlight.StartTime;
		// Cosine starts at 1.0 so highlight begins at full brightness with no flicker
		const float Alpha = Highlight.Params.bPulse
			? (FMath::Cos(Elapsed * Highlight.Params.PulseFrequencyHz * 2.0f * PI) + 1.0f) * 0.5f
			: 1.0f;
		ApplyHighlightVisuals(Highlight, Alpha);
	}
}

int32 UTwinHighlightSubsystem::HighlightTwin(const FString& TwinId, const FHighlightParams& Params)
{
	return CreateHighlight(TwinId, ETwinHighlightMode::TwinMarker, Params);
}

int32 UTwinHighlightSubsystem::HighlightArea(const FString& TwinId, const FHighlightParams& Params)
{
	return CreateHighlight(TwinId, ETwinHighlightMode::Area, Params);
}

int32 UTwinHighlightSubsystem::HighlightRoute(const FString& TwinId, const FHighlightParams& Params)
{
	return CreateHighlight(TwinId, ETwinHighlightMode::Route, Params);
}

int32 UTwinHighlightSubsystem::HighlightGeo(const FString& TwinId, const TArray<FString>& PropertyNames,
	const FHighlightParams& Params)
{
	TArray<FName> Names;
	Names.Reserve(PropertyNames.Num());
	for (const FString& PropertyName : PropertyNames)
	{
		Names.Add(FName(*PropertyName));
	}
	return CreateHighlight(TwinId, ETwinHighlightMode::Geo, Params, Names);
}

int32 UTwinHighlightSubsystem::ApplyHighlightFromDB(const FTmpHighlightStateType& HighlightState)
{
	// Parse color string (expected format: "#RRGGBB" or "R,G,B" or color name)
	FLinearColor Color = FLinearColor::White;
	const FString& ColorStr = HighlightState.Color;
	if (ColorStr.StartsWith(TEXT("#")) && ColorStr.Len() >= 7)
	{
		FColor ParsedColor = FColor::FromHex(ColorStr);
		Color = FLinearColor(ParsedColor);
	}
	else
	{
		// Try comma-separated R,G,B
		TArray<FString> Parts;
		ColorStr.ParseIntoArray(Parts, TEXT(","));
		if (Parts.Num() >= 3)
		{
			Color = FLinearColor(FCString::Atof(*Parts[0]), FCString::Atof(*Parts[1]), FCString::Atof(*Parts[2]));
		}
	}

	// Determine mode from ElementType — currently only Twin is defined,
	// so default to TwinMarker for all element types
	ETwinHighlightMode Mode = ETwinHighlightMode::TwinMarker;

	FHighlightParams Params;
	Params.Color = Color;
	Params.DurationMs = HighlightState.DurationMs.bHasValue ? static_cast<int32>(HighlightState.DurationMs.Value) : 3000;
	Params.bPulse = HighlightState.Pulse;
	Params.Message = HighlightState.Message.bHasValue ? HighlightState.Message.Value : TEXT("");

	return CreateHighlight(HighlightState.ElementId, Mode, Params);
}

int32 UTwinHighlightSubsystem::CreateHighlight(const FString& TwinId, ETwinHighlightMode Mode,
	const FHighlightParams& Params, const TArray<FName>& GeoPropertyNames)
{
	FActiveHighlight Highlight;
	Highlight.ElementId = TwinId;
	Highlight.Mode = Mode;
	Highlight.Params = Params;
	Highlight.StartTime = AccumulatedTime;
	Highlight.GeoPropertyNames = GeoPropertyNames;

	if (!ResolveTwinActor(Highlight))
	{
		UE_LOG(LogTwinHighlight, Warning, TEXT("Could not find twin actor for '%s'"), *TwinId);
		return -1;
	}

	if (Mode == ETwinHighlightMode::Area || Mode == ETwinHighlightMode::Route)
	{
		ResolveGeoActors(Highlight);
		if (Highlight.CachedGeoActors.Num() == 0)
		{
			UE_LOG(LogTwinHighlight, Warning, TEXT("No matching geo actors found for twin '%s' mode=%d"), *TwinId, static_cast<int32>(Mode));
			return -1;
		}
	}
	else if (Mode == ETwinHighlightMode::Geo)
	{
		// The shapes build as their values arrive. Missing ones keep the highlight
		// waiting: Tick re-resolves until they show up or the duration ends.
		ResolveGeoActors(Highlight, /*bAllowBuild=*/true);
		if (Highlight.CachedGeoActors.Num() > 0)
		{
			BeginGeoHighlight(Highlight);
		}
		else
		{
			UE_LOG(LogTwinHighlight, Log, TEXT("Geo highlight for twin '%s': no matching geo shapes yet, waiting for them"), *TwinId);
		}
	}

	const int32 Handle = NextHandle++;
	ActiveHighlights.Add(Handle, MoveTemp(Highlight));

	// Apply initial visuals
	ApplyHighlightVisuals(ActiveHighlights[Handle], 1.0f);

	// Schedule auto-clear if duration is set
	if (Params.DurationMs > 0)
	{
		const float DurationSeconds = static_cast<float>(Params.DurationMs) / 1000.0f;
		ScheduleAutoClear(Handle, DurationSeconds);
	}

	UE_LOG(LogTwinHighlight, Log, TEXT("Created highlight %d for twin '%s' mode=%d duration=%dms"),
		Handle, *TwinId, static_cast<int32>(Mode), Params.DurationMs);

	if (!Params.bSuppressCascade)
	{
		OnHighlightCreated.Broadcast(Handle, TwinId);
	}

	return Handle;
}

bool UTwinHighlightSubsystem::ResolveRegionMeshes(const FString& ComponentTwinId,
	TArray<TWeakObjectPtr<UMeshComponent>>& OutMeshes, FBox& OutWorldBounds) const
{
	OutMeshes.Reset();
	OutWorldBounds.Init();

	const UTurboTwinProjectSettings* Settings = GetDefault<UTurboTwinProjectSettings>();
	if (!Settings) return false;

	const FTwinVisualRegion* MyRegion = Settings->FindVisualRegion(ComponentTwinId);
	if (!MyRegion || MyRegion->PrimSegment.IsEmpty())
	{
		return false;
	}

	// Resolve the model twin (e.g. "iss-station") that owns the geometry, then its
	// spawned visual model actor (ATwinAssetActor — reached generically as an
	// AActor* so this stays free of a TurboTwinAssets dependency).
	UTurboTwinSubsystem* TTSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!TTSubsystem) return false;

	ATwinActor* ModelTwin = nullptr;
	if (!TTSubsystem->GetTwinActorInSceneById(MyRegion->ModelTwinId, ModelTwin) || !ModelTwin)
	{
		UE_LOG(LogTwinHighlight, Warning, TEXT("HighlightTwinRegion: model twin '%s' not found (region twin '%s')"),
			*MyRegion->ModelTwinId, *ComponentTwinId);
		return false;
	}

	AActor* ModelActor = ModelTwin->GetVisualModelActor();
	if (!ModelActor)
	{
		UE_LOG(LogTwinHighlight, Warning, TEXT("HighlightTwinRegion: model twin '%s' has no visual model actor yet (region twin '%s')"),
			*MyRegion->ModelTwinId, *ComponentTwinId);
		return false;
	}

	// Only regions targeting the SAME model can compete for a component, so build
	// that sibling set once for the deepest-segment test below.
	TArray<const FTwinVisualRegion*> SiblingRegions;
	for (const FTwinVisualRegion& R : Settings->TwinVisualRegions)
	{
		if (!R.PrimSegment.IsEmpty() && R.ModelTwinId == MyRegion->ModelTwinId)
		{
			SiblingRegions.Add(&R);
		}
	}

	TArray<UMeshComponent*> MeshComps;
	ModelActor->GetComponents<UMeshComponent>(MeshComps);

	for (UMeshComponent* MeshComp : MeshComps)
	{
		if (!MeshComp) continue;

		// The full USD prim path was tagged onto the component at spawn (the one
		// tag that starts with '/'). Component names only carry the leaf filename.
		FString PrimPath;
		for (const FName& Tag : MeshComp->ComponentTags)
		{
			const FString TagStr = Tag.ToString();
			if (TagStr.StartsWith(TEXT("/")))
			{
				PrimPath = TagStr;
				break;
			}
		}
		if (PrimPath.IsEmpty()) continue;

		// Deepest-segment match: prim paths are hierarchical left→right, so the
		// region whose segment appears at the greatest index is the most specific
		// (closest to the leaf). That component belongs to that region's twin,
		// which keeps a parent module (Unity) from claiming a child's (Destiny)
		// geometry.
		const FTwinVisualRegion* Best = nullptr;
		int32 BestPos = -1;
		for (const FTwinVisualRegion* R : SiblingRegions)
		{
			const int32 Pos = PrimPath.Find(R->PrimSegment, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
			if (Pos > BestPos)
			{
				BestPos = Pos;
				Best = R;
			}
		}

		if (Best == MyRegion)
		{
			OutMeshes.Add(MeshComp);
			OutWorldBounds += MeshComp->Bounds.GetBox();
		}
	}

	return OutMeshes.Num() > 0;
}

int32 UTwinHighlightSubsystem::HighlightTwinRegion(const FString& ComponentTwinId,
	const FHighlightParams& Params, FBox* OutRegionBounds)
{
	TArray<TWeakObjectPtr<UMeshComponent>> RegionMeshes;
	FBox RegionBounds(ForceInit);
	if (!ResolveRegionMeshes(ComponentTwinId, RegionMeshes, RegionBounds))
	{
		UE_LOG(LogTwinHighlight, Warning, TEXT("HighlightTwinRegion: no region meshes resolved for '%s'"), *ComponentTwinId);
		return -1;
	}

	if (OutRegionBounds)
	{
		*OutRegionBounds = RegionBounds;
	}

	FActiveHighlight Highlight;
	Highlight.ElementId = ComponentTwinId;
	Highlight.Mode = ETwinHighlightMode::Region;
	Highlight.Params = Params;
	Highlight.StartTime = AccumulatedTime;
	Highlight.CachedHighlightedMeshes = MoveTemp(RegionMeshes);

	const int32 Handle = NextHandle++;
	const int32 NumMeshes = Highlight.CachedHighlightedMeshes.Num();
	ActiveHighlights.Add(Handle, MoveTemp(Highlight));

	ApplyHighlightVisuals(ActiveHighlights[Handle], 1.0f);

	if (Params.DurationMs > 0)
	{
		ScheduleAutoClear(Handle, static_cast<float>(Params.DurationMs) / 1000.0f);
	}

	UE_LOG(LogTwinHighlight, Log, TEXT("Created region highlight %d for twin '%s' (%d mesh component(s))"),
		Handle, *ComponentTwinId, NumMeshes);

	if (!Params.bSuppressCascade)
	{
		OnHighlightCreated.Broadcast(Handle, ComponentTwinId);
	}

	return Handle;
}

bool UTwinHighlightSubsystem::ResolveTwinActor(FActiveHighlight& Highlight)
{
	if (!GEngine) return false;

	UTurboTwinSubsystem* TTSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();
	if (!TTSubsystem) return false;

	ATwinActor* TwinActor = nullptr;
	if (TTSubsystem->GetTwinActorInSceneById(Highlight.ElementId, TwinActor) && TwinActor)
	{
		Highlight.CachedTwinActor = TwinActor;
		return true;
	}
	return false;
}

void UTwinHighlightSubsystem::ResolveGeoActors(FActiveHighlight& Highlight, bool bAllowBuild)
{
	ATwinActor* TwinActor = Highlight.CachedTwinActor.Get();
	if (!TwinActor) return;

	UGeoVisualComponent* GeoComp = TwinActor->FindComponentByClass<UGeoVisualComponent>();
	if (!GeoComp) return;

	// Re-resolving (a Geo highlight still waiting for its shapes) starts from scratch.
	Highlight.CachedGeoActors.Reset();
	Highlight.DimmedGeoActors.Reset();

	if (Highlight.Mode == ETwinHighlightMode::Geo && bAllowBuild)
	{
		// A requested shape with a stored value but no actor (its spawn failed earlier):
		// build the pending shapes once.
		bool bMissing = GeoComp->GetGeoActors().Num() == 0;
		for (const FName& Name : Highlight.GeoPropertyNames)
		{
			bMissing |= !GeoComp->GetGeoActors().Contains(Name);
		}
		if (bMissing)
		{
			GeoComp->BuildVisualizations();
		}
	}

	const TMap<FName, TObjectPtr<AGeoVisualActor>>& GeoActors = GeoComp->GetGeoActors();
	for (const auto& Pair : GeoActors)
	{
		AGeoVisualActor* Actor = Pair.Value;
		if (!Actor) continue;

		if (Highlight.Mode == ETwinHighlightMode::Geo)
		{
			// Any geometry. Empty list = every geo property; the rest of the twin's shapes dim.
			if (Highlight.GeoPropertyNames.Num() == 0 || Highlight.GeoPropertyNames.Contains(Pair.Key))
			{
				Highlight.CachedGeoActors.Add(Actor);
			}
			else
			{
				Highlight.DimmedGeoActors.Add(Actor);
			}
		}
		else if (Highlight.Mode == ETwinHighlightMode::Area && Actor->IsA<AGeoPolygonVisualActor>())
		{
			Highlight.CachedGeoActors.Add(Actor);
		}
		else if (Highlight.Mode == ETwinHighlightMode::Route && Actor->IsA<AGeoLineStringVisualActor>())
		{
			Highlight.CachedGeoActors.Add(Actor);
		}
	}
}

void UTwinHighlightSubsystem::BeginGeoHighlight(FActiveHighlight& Highlight)
{
	for (const TWeakObjectPtr<AGeoVisualActor>& WeakActor : Highlight.DimmedGeoActors)
	{
		if (AGeoVisualActor* Actor = WeakActor.Get())
		{
			Actor->SetDimmed(true);
		}
	}

	// Name label at each highlighted shape: the command's message, else the property's display name.
	ATwinActor* TwinActor = Highlight.CachedTwinActor.Get();
	const FLinearColor TextColor(Highlight.Params.Color.R, Highlight.Params.Color.G, Highlight.Params.Color.B, 1.0f);
	for (const TWeakObjectPtr<AGeoVisualActor>& WeakActor : Highlight.CachedGeoActors)
	{
		AGeoVisualActor* Actor = WeakActor.Get();
		if (!Actor) continue;

		const FString LabelText = !Highlight.Params.Message.IsEmpty()
			? Highlight.Params.Message
			: (TwinActor ? ResolveGeoPropertyLabel(TwinActor, Actor->GetPropertyName()) : Actor->GetPropertyName().ToString());

		// Screen space, the mechanism twin icons use: constant pixel size at any distance.
		UWidgetComponent* Label = NewObject<UWidgetComponent>(Actor);
		Label->SetWidgetSpace(EWidgetSpace::Screen);
		Label->SetDrawAtDesiredSize(true);
		Label->SetPivot(FVector2D(0.5f, 1.0f)); // bottom centre on the anchor: text sits just above the shape
		Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Label->SetGenerateOverlapEvents(false);
		Label->SetCastShadow(false);
		Label->SetupAttachment(Actor->GetRootComponent());
		Label->RegisterComponent();
		Label->SetWorldLocation(Actor->GetLabelAnchor());
		Label->SetSlateWidget(
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.6f))
			.Padding(FMargin(6.0f, 2.0f))
			.Visibility(EVisibility::HitTestInvisible)
			[
				SNew(STextBlock)
				.Text(FText::FromString(LabelText))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
				.ColorAndOpacity(FSlateColor(TextColor))
			]);
		Highlight.GeoLabels.Add(Label);
	}
}

void UTwinHighlightSubsystem::ApplyHighlightVisuals(FActiveHighlight& Highlight, float PulseAlpha)
{
	switch (Highlight.Mode)
	{
	case ETwinHighlightMode::TwinMarker:
		ApplyTwinMarkerHighlight(Highlight, PulseAlpha);
		break;

	case ETwinHighlightMode::Geo:
		// Still waiting for the twin's shapes to build: try again.
		if (Highlight.CachedGeoActors.Num() == 0)
		{
			ResolveGeoActors(Highlight);
			if (Highlight.CachedGeoActors.Num() == 0)
			{
				break;
			}
			BeginGeoHighlight(Highlight);
		}
		[[fallthrough]]; // same per-actor pulse as Area/Route
	case ETwinHighlightMode::Area:
	// Route: M_Cable is translucent with depth test off, so line segments never reach
	// CustomDepth and PP_TwinHighlight cannot draw them. Highlight through the line's
	// own material instead, like Area.
	case ETwinHighlightMode::Route:
		for (const TWeakObjectPtr<AGeoVisualActor>& WeakActor : Highlight.CachedGeoActors)
		{
			if (AGeoVisualActor* Actor = WeakActor.Get())
			{
				Actor->SetHighlight(true, Highlight.Params.Color, PulseAlpha);
			}
		}
		break;

	case ETwinHighlightMode::Region:
		// Region meshes belong to ANOTHER twin's visual model and are pre-resolved
		// at creation (ResolveRegionMeshes). Drive the same stencil pulse as the
		// marker path. Stencil bit 1 only (the region twin is the selected element,
		// but the highlighted meshes are the model twin's — no per-mesh selection
		// outline to preserve).
		PushHighlightToPostProcess(Highlight.Params, Highlight.CachedHighlightedMeshes, PulseAlpha, 2u);
		break;
	}
}

void UTwinHighlightSubsystem::ApplyTwinMarkerHighlight(FActiveHighlight& Highlight, float PulseAlpha)
{
	ATwinActor* TwinActor = Highlight.CachedTwinActor.Get();
	if (!TwinActor) return;

	// Icon widget highlight
	if (UDefaultIconWidget* IconWidget = GetIconWidget(TwinActor))
	{
		IconWidget->SetAgentHighlight(true, Highlight.Params.Color, PulseAlpha);
	}

	// Visual model highlight via CustomDepth stencil + global post-process material.
	// The mesh's own material is untouched — the highlight visual is rendered as a
	// full-screen pass that reads CustomStencil and tints pixels where bit 1 is set
	// (stencil values 2 or 3). The PP material's Color/Intensity/Opacity/FresnelPower
	// parameters are pushed once per tick to the tools-subsystem-owned MID. Since
	// the PP material is global, multiple simultaneous highlights share one set of
	// params (last writer wins on color).
	AActor* VisualModelActor = TwinActor->GetVisualModelActor();
	if (!VisualModelActor) return;

	RefreshHighlightedMeshes(*VisualModelActor, Highlight.CachedHighlightedMeshes);

	// If the twin is currently selected, keep stencil bit 0 set as well so the
	// selection outline (PP_SelectionOutline) keeps rendering alongside the pulse.
	// Re-evaluated each tick, so selecting/deselecting while highlighted updates
	// the outline live.
	bool bSelected = false;
	if (UWorld* World = GetWorld())
	{
		if (UTurboTwinToolsFrameworkSubsystem* Tools = World->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
		{
			bSelected = Tools->GetSelection().Contains(TwinActor);
		}
	}

	PushHighlightToPostProcess(Highlight.Params, Highlight.CachedHighlightedMeshes, PulseAlpha,
		bSelected ? 3u : 2u);
}

void UTwinHighlightSubsystem::RefreshHighlightedMeshes(const AActor& VisualModelActor, TArray<TWeakObjectPtr<UMeshComponent>>& InOutMeshes)
{
	TArray<UMeshComponent*> MeshComps;
	VisualModelActor.GetComponents<UMeshComponent>(MeshComps);
	const TSet<UMeshComponent*> Current(MeshComps);
	for (const TWeakObjectPtr<UMeshComponent>& Weak : InOutMeshes)
	{
		UMeshComponent* Left = Weak.Get();
		if (Left && !Current.Contains(Left))
		{
			// No longer part of the twin's visual model: drop the stencil this highlight wrote.
			Left->SetCustomDepthStencilValue(0u);
			Left->SetRenderCustomDepth(false);
		}
	}
	InOutMeshes.Reset(MeshComps.Num());
	for (UMeshComponent* MeshComp : MeshComps)
	{
		InOutMeshes.Add(MeshComp);
	}
}

void UTwinHighlightSubsystem::PushHighlightToPostProcess(const FHighlightParams& Params,
	const TArray<TWeakObjectPtr<UMeshComponent>>& Meshes, float PulseAlpha, uint8 StencilValue)
{
	if (UWorld* World = GetWorld())
	{
		if (UTurboTwinToolsFrameworkSubsystem* Tools = World->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
		{
			Tools->SetTwinHighlightParams(
				Params.Color,
				Params.Intensity * PulseAlpha,
				Params.Opacity   * PulseAlpha,
				Params.FresnelPower);
		}
	}

	// Write the caller's stencil value: bit 1 drives PP_TwinHighlight, and bit 0
	// (when set) keeps PP_SelectionOutline rendering for an already-selected twin.
	// RemoveHighlightVisuals restores the post-clear stencil once the highlight ends.
	for (const TWeakObjectPtr<UMeshComponent>& WeakMesh : Meshes)
	{
		if (UMeshComponent* MeshComp = WeakMesh.Get())
		{
			MeshComp->SetCustomDepthStencilValue(StencilValue);
			MeshComp->SetCustomDepthStencilWriteMask(ERendererStencilMask::ERSM_255);
			MeshComp->SetRenderCustomDepth(true);
		}
	}
}

void UTwinHighlightSubsystem::RemoveHighlightVisuals(FActiveHighlight& Highlight)
{
	switch (Highlight.Mode)
	{
	case ETwinHighlightMode::TwinMarker:
	{
		ATwinActor* TwinActor = Highlight.CachedTwinActor.Get();

		// Clear icon widget
		if (TwinActor)
		{
			if (UDefaultIconWidget* IconWidget = GetIconWidget(TwinActor))
			{
				IconWidget->SetAgentHighlight(false);
			}
		}

		// Highlight is ending — compute post-clear stencil based on selection state.
		// Keeps selection's outline intact if the twin is still selected.
		bool bSelected = false;
		if (TwinActor)
		{
			if (UWorld* World = GetWorld())
			{
				if (UTurboTwinToolsFrameworkSubsystem* Tools = World->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
				{
					bSelected = Tools->GetSelection().Contains(TwinActor);
				}
			}
		}
		const uint8 PostClearValue = bSelected ? 1u : 0u;
		for (const TWeakObjectPtr<UMeshComponent>& WeakMesh : Highlight.CachedHighlightedMeshes)
		{
			UMeshComponent* MeshComp = WeakMesh.Get();
			if (!MeshComp) continue;

			MeshComp->SetCustomDepthStencilValue(PostClearValue);
			MeshComp->SetCustomDepthStencilWriteMask(ERendererStencilMask::ERSM_255);
			MeshComp->SetRenderCustomDepth(PostClearValue != 0);
		}
		break;
	}

	case ETwinHighlightMode::Area:
	case ETwinHighlightMode::Route:
	case ETwinHighlightMode::Geo:
		for (const TWeakObjectPtr<AGeoVisualActor>& WeakActor : Highlight.CachedGeoActors)
		{
			if (AGeoVisualActor* Actor = WeakActor.Get())
			{
				Actor->SetHighlight(false);
			}
		}
		// Geo only (empty for Area/Route): undim the twin's other shapes, drop the labels.
		// A Geo highlight that never resolved its shapes never dimmed anything.
		if (Highlight.CachedGeoActors.Num() > 0)
		{
			for (const TWeakObjectPtr<AGeoVisualActor>& WeakActor : Highlight.DimmedGeoActors)
			{
				if (AGeoVisualActor* Actor = WeakActor.Get())
				{
					Actor->SetDimmed(false);
				}
			}
		}
		for (const TWeakObjectPtr<UWidgetComponent>& WeakLabel : Highlight.GeoLabels)
		{
			if (UWidgetComponent* Label = WeakLabel.Get())
			{
				Label->DestroyComponent();
			}
		}
		break;

	case ETwinHighlightMode::Region:
		// Region highlights the model twin's own mesh components via the stencil.
		// Clear it back to 0 (the region twin has no selection outline of its own).
		for (const TWeakObjectPtr<UMeshComponent>& WeakMesh : Highlight.CachedHighlightedMeshes)
		{
			if (UMeshComponent* MeshComp = WeakMesh.Get())
			{
				MeshComp->SetCustomDepthStencilValue(0u);
				MeshComp->SetCustomDepthStencilWriteMask(ERendererStencilMask::ERSM_255);
				MeshComp->SetRenderCustomDepth(false);
			}
		}
		break;

	}
}

void UTwinHighlightSubsystem::ClearHighlight(int32 HighlightHandle)
{
	if (FActiveHighlight* Highlight = ActiveHighlights.Find(HighlightHandle))
	{
		const FString TwinId = Highlight->ElementId;
		const bool bSuppressCascade = Highlight->Params.bSuppressCascade;

		// Clear timer if active
		if (Highlight->ClearTimerHandle.IsValid())
		{
			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().ClearTimer(Highlight->ClearTimerHandle);
			}
		}

		if (!bSuppressCascade)
		{
			OnHighlightCleared.Broadcast(HighlightHandle, TwinId);
		}

		RemoveHighlightVisuals(*Highlight);
		ActiveHighlights.Remove(HighlightHandle);

		if (UWorld* World = GetWorld())
		{
			if (UTurboTwinToolsFrameworkSubsystem* Tools = World->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
			{
				Tools->UpdatePostProcessWeights();
			}
		}

		UE_LOG(LogTwinHighlight, Log, TEXT("Cleared highlight %d"), HighlightHandle);
	}
}

void UTwinHighlightSubsystem::ClearAllHighlights()
{
	TArray<int32> Handles;
	ActiveHighlights.GetKeys(Handles);
	for (int32 Handle : Handles)
	{
		ClearHighlight(Handle);
	}
}

bool UTwinHighlightSubsystem::IsTwinHighlighted(const FString& TwinId) const
{
	for (const auto& Pair : ActiveHighlights)
	{
		if (Pair.Value.ElementId == TwinId)
		{
			return true;
		}
	}
	return false;
}

void UTwinHighlightSubsystem::ScheduleAutoClear(int32 Handle, float DurationSeconds)
{
	UWorld* World = GetWorld();
	if (!World) return;

	FActiveHighlight* Highlight = ActiveHighlights.Find(Handle);
	if (!Highlight) return;

	FTimerDelegate TimerDel;
	TimerDel.BindWeakLambda(this, [this, Handle]()
	{
		ClearHighlight(Handle);
	});

	World->GetTimerManager().SetTimer(Highlight->ClearTimerHandle, TimerDel, DurationSeconds, false);
}

UDefaultIconWidget* UTwinHighlightSubsystem::GetIconWidget(ATwinActor* TwinActor) const
{
	if (!TwinActor || !TwinActor->ActorUI) return nullptr;
	return Cast<UDefaultIconWidget>(TwinActor->ActorUI->GetUserWidgetObject());
}
