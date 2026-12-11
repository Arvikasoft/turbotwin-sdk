// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ModuleBindings/Types/TTcDigitalTwinType.g.h"
#include "Engine/StaticMesh.h"
#include "Tools/TwinInteractionInterface.h"
#include "ModuleBindings/Types/TTcTwinRelationshipInstanceType.g.h"
#include "RelationshipVisualiserComponent.generated.h"


UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class TURBOTWIN_API URelationshipVisualiserComponent : public UActorComponent, public ITwinInteractionInterface
{

	//General @Todo
	//@Todo - Remove tick

	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	URelationshipVisualiserComponent();

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

public:	
	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void OnUnVisualize();

	void SetupLineMesh(FVector StartPoint, FVector EndPoint, UStaticMesh* LineMeshObject, bool bIsIncoming,
					bool bSingleTwin, const FTTcTwinRelationshipInstanceType& RelationshipRef, AActor* TargetActor = nullptr);

	void GenerateVisualization(AActor* Owner, FString ConnectionName, FString& TwinId, UStaticMesh* LineMesh, bool bSingleTwin);

	void GenerateVisualizationSingle(UObject* Object, AActor* TargetActor, const FTTcDigitalTwinType& TwinRef, UStaticMesh* LineMesh);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Colors")
	FLinearColor RedColor;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Colors")
	FLinearColor GreenColor;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Colors")
	TMap<FString, FLinearColor> RelationshipColors;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Setup")
	float LineMeshThickness = 1.0f;

	UFUNCTION()
	void UpdateVisualMeshCoordinates(FVector NewCoordinate);

	/** One relationship line hovered under the cursor, plus the data needed to describe it. */
	struct FHoveredRelationship
	{
		FTTcTwinRelationshipInstanceType Data;
		bool bIncoming = false;   // true = selected twin is the relationship target
		float RayDistance = 0.0f; // distance from ray origin to the closest point (depth sort)
		FLinearColor Color = FLinearColor::White; // the line's drawn color (incl. name overrides)
		TWeakObjectPtr<AActor> FarActor; // the twin actor at the line's far end (the related twin)
		TWeakObjectPtr<AActor> NearActor; // the source twin that owns/drew this line (the visualiser owner)
	};

	/**
	 * Geometric hover test: does the cursor ray pass close enough to one of this
	 * component's relationship lines? Uses the live per-tick endpoints (owner marker
	 * + cached target locations) so it tracks moving twins. Tolerance grows with
	 * distance so far lines stay hoverable at a roughly constant on-screen width.
	 * Returns the closest qualifying line (by ray distance) in OutHit.
	 */
	bool QueryHoveredLine(const FVector& RayOrigin, const FVector& RayDir, const FVector& CamLoc,
						FHoveredRelationship& OutHit) const;

	/** Closest hovered relationship line across every component that currently has lines. */
	static bool FindHoveredLineGlobal(const FVector& RayOrigin, const FVector& RayDir, const FVector& CamLoc,
						FHoveredRelationship& OutHit);

private:
	/** Position + scale + orient a single line mesh to span Start -> End. LineIndex drives the
	 *  per-line arc height in declutter mode (ignored for straight lines). */
	void ApplyLineTransform(UStaticMeshComponent* LineMesh, const FVector& StartPoint, const FVector& EndPoint, int32 LineIndex) const;

	/** Create the flowing direction-pulse dot meshes for one line (count/size from settings). */
	void CreatePulsesForLine(UMaterialInterface* BaseMaterial, const FLinearColor& Color);

	TArray<UStaticMeshComponent*> RelationshipMeshComps;

	UPROPERTY()
	TArray<FTTcTwinRelationshipInstanceType> RelationshipData; // Parallel to RelationshipMeshComps

	/** Drawn color per line (after settings/name-override resolution), parallel to
	 *  RelationshipMeshComps. Lets the hover tooltip title match the line exactly. */
	TArray<FLinearColor> LineColors;

	/** Live target actor for each line (parallel to RelationshipMeshComps). Lets the
	 *  per-frame tick follow dynamic twins on the far end, not just the selected source. */
	TArray<TWeakObjectPtr<AActor>> TargetActors;

	/** Last-known target world location per line (fallback when the actor is gone). */
	TArray<FVector> TargetLocations;

	/** Direction per line: true = incoming (flow toward owner), false = outgoing (flow toward target).
	 *  Parallel to RelationshipMeshComps. */
	TArray<bool> RelationshipIncoming;

	/** Flowing direction-pulse dot meshes per line (parallel to RelationshipMeshComps). */
	TArray<TArray<UStaticMeshComponent*>> LinePulses;

	/** Accumulated 0..1 flow phase advanced each tick; drives pulse travel along the lines. */
	float PulsePhase = 0.0f;

	/** Components that currently have visible lines, so hover can be tested without scanning
	 *  every twin in the scene. Maintained in SetupLineMesh (add) and OnUnVisualize (remove). */
	static TArray<TWeakObjectPtr<URelationshipVisualiserComponent>> ActiveVisualisers;
};
