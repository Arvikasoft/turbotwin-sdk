// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Actors/MarkerActor.h"
#include "ProjectPinActor.generated.h"

class USceneComponent;
class UTexture2D;
class UDefaultIconWidget;
class AProjectPinActor;

/** A project pin's marker was clicked (the pin on its own, or as a spider leg). */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnProjectPinClicked, AProjectPinActor* /*Pin*/);

/**
 * @brief A project's marker on the globe of the bootstrap map.
 *
 * Sits on the globe surface at the project's latitude/longitude and shows the same
 * UDefaultIconWidget as a twin marker (one generic project icon, the project name as label
 * and tooltip, the cluster badge), so the icon-cluster manager merges, splits and
 * spiderfies pins exactly like twins. No twin components and no Spacetime lifecycle.
 *
 * Registers itself with the subsystem's cluster manager in BeginPlay (creating one through
 * UTurboTwinSubsystem::EnsureClusterManager if needed) and unregisters in EndPlay.
 *
 * A pin on the far side of the planet is hidden (back-of-globe culling): screen-space
 * widgets would otherwise show through the Earth.
 */
UCLASS(BlueprintType, Blueprintable)
class TURBOTWIN_API AProjectPinActor : public AMarkerActor
{
	GENERATED_BODY()

public:
	AProjectPinActor();

	/**
	 * @brief Point the pin at a project and place it on the globe.
	 *
	 * Converts the coordinate through the world's georeference (Cesium or the engine's
	 * GeoReferencingSystem, as the camera code does). Without a georeference the pin stays
	 * unpositioned and is never shown.
	 * @param InProjectId Project identifier, returned by GetMarkerId and GetProjectId.
	 * @param InLabel     Name shown on the marker label and tooltip.
	 * @param Latitude    Degrees, WGS84.
	 * @param Longitude   Degrees, WGS84.
	 * @param Altitude    Meters above the ellipsoid.
	 * @return True when the pin was placed.
	 */
	UFUNCTION(BlueprintCallable, Category = "Project Pin")
	bool SetupPin(const FString& InProjectId, const FText& InLabel, double Latitude, double Longitude, double Altitude = 0.0);

	/** @brief Show or clear the selected state on the marker (the widget's selection ring and
	 *  highlight; its color is the cluster manager's selected icon color). */
	UFUNCTION(BlueprintCallable, Category = "Project Pin")
	void SetPinSelected(bool bInSelected);

	/** @brief Whether the pin is shown as selected. */
	UFUNCTION(BlueprintPure, Category = "Project Pin")
	bool IsPinSelected() const { return bPinSelected; }

	virtual bool IsMarkerSelected() const override { return bPinSelected; }

	/** @brief The project this pin stands for. */
	UFUNCTION(BlueprintPure, Category = "Project Pin")
	FString GetProjectId() const { return ProjectId; }

	/** @brief Fired when the marker is clicked. The pin does not select itself: the
	 *  listener (the globe project selector) owns the selection and calls SetPinSelected. */
	FOnProjectPinClicked OnPinClicked;

	/** Icon drawn inside the marker circle. One generic icon for every project. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Project Pin")
	TSoftObjectPtr<UTexture2D> PinIcon;

	/** Scene root the marker widget attaches to. */
	UPROPERTY(VisibleDefaultsOnly, Category = "Project Pin")
	TObjectPtr<USceneComponent> SceneRoot;

	//~ Begin AMarkerActor Interface
	virtual void NotifyIconWidgetAcquired() override;
	virtual bool IsMarkerPositioned() const override { return bPlaced; }
	virtual FString GetMarkerId() const override { return ProjectId; }
	virtual FText GetMarkerLabel() const override { return Label.IsEmpty() ? Super::GetMarkerLabel() : Label; }
	/** A popup row click selects the project, like a click on the pin itself. */
	virtual void NotifyMarkerListPicked() override { OnPinClicked.Broadcast(this); }
	//~ End AMarkerActor Interface

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** The marker's icon widget, when the cluster manager has one attached. */
	UDefaultIconWidget* GetIconWidget() const;

	/** Push the selected state onto the current icon widget, if any. */
	void ApplySelectionToWidget() const;

	/** Hide the pin while the camera sees the far side of the globe from it, show it again
	 *  when it rotates back into view. */
	void UpdateBackOfGlobeCulling();

	FString ProjectId;

	FText Label;

	/** Outward surface normal at the pin, in Unreal world space (set by SetupPin). */
	FVector SurfaceNormal = FVector::UpVector;

	bool bPlaced = false;

	bool bPinSelected = false;

	/** True while UpdateBackOfGlobeCulling has the pin hidden. */
	bool bCulledBehindGlobe = false;
};
