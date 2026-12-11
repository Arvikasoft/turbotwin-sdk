// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MarkerActor.generated.h"

class UWidgetComponent;

/**
 * @brief An actor with a screen-space marker icon that UTwinIconClusterManager clusters.
 *
 * Owns the ActorUI widget component the cluster manager attaches its icon widget to, plus the
 * marker's resting anchor. The manager only talks to markers through this class, so any actor
 * that needs a clustered, spiderfied marker (twins, globe project pins) derives from it and
 * registers with UTwinIconClusterManager::RegisterMarker.
 *
 * The virtuals below have neutral defaults (a still, always-positioned marker with no extra
 * geometry). ATwinActor overrides them with its twin logic.
 */
UCLASS(Abstract, BlueprintType, Blueprintable)
class TURBOTWIN_API AMarkerActor : public AActor
{
	GENERATED_BODY()

public:
	AMarkerActor();

	/** The marker icon: a class-less screen-space widget component the cluster manager attaches
	 *  its icon widget to while the marker is on screen. Subclasses attach it to their root. */
	//@Todo - Should probably not be public
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category = "Mesh")
	class UWidgetComponent* ActorUI;

	/** The marker's *resting* (un-clustered) world location: the actor transform applied to
	 *  the marker's cached relative offset. Unlike reading ActorUI's location, this ignores any
	 *  live reposition of the ActorUI component by the icon-cluster manager (which moves icons
	 *  into screen/camera space when they cluster or spiderfy), so it stays anchored at the
	 *  marker's real world spot while still tracking an actor that physically moves. Used as the
	 *  relationship-line endpoint. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Twin Marker")
	FVector GetStableMarkerWorldLocation() const;

	/** Marker's resting relative offset from the pivot. Lets GetStableMarkerWorldLocation()
	 *  recompute the un-clustered marker anchor from the actor transform without reading the
	 *  live ActorUI location (which clustering may move). Zero unless a subclass anchors the
	 *  marker elsewhere (ATwinActor::UpdateMarkerAnchorOffset). */
	FVector MarkerRestRelativeLocation = FVector::ZeroVector;

	/** @brief Called by the cluster manager right after it attaches a fresh icon widget to
	 *  ActorUI. Marker widgets exist only while the marker is on screen (the cluster
	 *  manager creates them on demand and drops them off screen), so every per-marker state a widget carries (name, tint, shape, icon) must be
	 *  applied again here, not only pushed on change events, or a marker that re-appears comes
	 *  back blank. Subclasses override to apply their icon state and must call Super. */
	virtual void NotifyIconWidgetAcquired() {}

	/** @brief False while the marker has no place in the world yet (no location), so it is
	 *  neither clustered nor shown. Default: always positioned. */
	virtual bool IsMarkerPositioned() const { return true; }

	/** @brief True while the marker is moving right now. Moving markers are never clustered.
	 *  Default: never moving. */
	virtual bool IsMarkerMoving() const { return false; }

	/** @brief True when the marker can move without the camera moving, so its occlusion must be
	 *  re-traced every tick instead of only after a camera move. Default: false. */
	virtual bool IsMarkerDynamic() const { return false; }

	/** @brief An extra actor the occlusion trace ignores besides this one (the marker's own
	 *  geometry, which must not occlude its own icon). Default: this actor, i.e. nothing extra. */
	virtual const AActor* GetOcclusionIgnoreActor() const { return this; }

	/** @brief Identifier shown in cluster debug output. Default: the actor name. */
	virtual FString GetMarkerId() const { return GetName(); }

	/** @brief Name shown for the marker in lists such as the cluster popup. Default: the marker id. */
	virtual FText GetMarkerLabel() const { return FText::FromString(GetMarkerId()); }

	/** @brief The marker's row in the cluster popup was clicked. Twins are picked through the
	 *  active tool instead and never get this. Default: nothing. */
	virtual void NotifyMarkerListPicked() {}

	/** @brief True for the marker the user selected; an open spiderfy draws it above its
	 *  siblings. Default: false. */
	virtual bool IsMarkerSelected() const { return false; }
};
