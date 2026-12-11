// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "TwinDofAnimInstance.generated.h"

class UAnimSequence;

/** @brief Playback state for one named degree of freedom.
 *  Game thread writes via the UTwinDofAnimInstance API; the proxy
 *  snapshots it in PreUpdate and consumes it on the worker in Evaluate. */
USTRUCT()
struct FTwinDofState
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> Sequence = nullptr;

	/** Seconds into the sequence. Scrub mode sets it; rate mode advances it. */
	float CurrentTime = 0.0f;

	/** Looping rate in clip loops/sec. 0 = hold current time (scrub).
	 *  Negative reverses. */
	float PlayRate = 0.0f;

	/** Scrub target in seconds. NativeUpdateAnimation eases CurrentTime
	 *  toward it at TransitionSpeed; equal to CurrentTime when settled. */
	float TargetTime = 0.0f;

	/** Seconds-per-second ease rate toward TargetTime; <=0 = snap. */
	float TransitionSpeed = 0.0f;

	/** Rate mode: seconds of source SILENCE after which PlayRate eases to
	 *  zero (the offline-truck rule); <=0 = hold forever. */
	float IdleTimeoutSeconds = 0.0f;

	/** Seconds since SetDofRate last touched this clip. */
	float TimeSinceRateSet = 0.0f;

	/** Set once SetDofValue/SetDofRate touched this clip. Inactive clips cost
	 *  nothing in Evaluate and leave their bones at reference pose. */
	bool bActive = false;
};

/** @brief Worker-side proxy: composes the reference pose, then overlays each
 *  active clip sampled at that clip's own time, writing ONLY the
 *  bones the sequence animates (per-bone masking from the track map). The
 *  supplier rigs keep per-clip bone sets disjoint; on overlap the
 *  name-sorted later clip wins deterministically. */
struct FTwinDofAnimInstanceProxy : public FAnimInstanceProxy
{
	FTwinDofAnimInstanceProxy() = default;
	explicit FTwinDofAnimInstanceProxy(UAnimInstance* InInstance)
		: FAnimInstanceProxy(InInstance)
	{
	}

	virtual bool Evaluate(FPoseContext& Output) override;
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void UpdateAnimationNode(const FAnimationUpdateContext& InContext) override {}

	/** Snapshot of the instance's DofStates, copied on the game thread in
	 *  PreUpdate. Name order (= evaluation order) matches the instance. */
	TArray<FTwinDofState> DofSnapshot;
};

/**
 * @brief Generic multi-clip driver for pak-delivered animations.
 *
 * No per-asset AnimBlueprint: ATwinAssetActor assigns this instance to
 * each spawned skeletal component whose skeleton matches at least one of the
 * manifest's DofSequences, hands the clips over via SetDofSequences, and
 * forwards SetDofValue / SetDofRate from Blueprint or the binding driver.
 * Unlike single-node playback, every active clip animates SIMULTANEOUSLY
 * (wheels spin while the tray raises).
 */
UCLASS(Transient, NotBlueprintable)
class TURBOTWINASSETS_API UTwinDofAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Install the named clips this instance drives. Name-sorted internally so
	 *  overlap resolution is deterministic. Resets all playback state. */
	void SetDofSequences(const TMap<FString, TObjectPtr<UAnimSequence>>& InSequences);

	/** Scrub: move the clip to Normalized [0..1] of the sequence length.
	 *  TransitionSeconds > 0 eases there over that time (full-range ease;
	 *  shorter moves finish proportionally sooner); 0 snaps. */
	void SetDofValue(const FString& DofName, float Normalized, float TransitionSeconds = 0.0f);

	/** Rate: loop the clip Rate times per second, whatever its length (0
	 *  pauses, negative reverses). IdleTimeoutSeconds > 0 eases the rate to zero after that
	 *  many seconds without a new SetDofRate (the offline-truck rule); 0
	 *  holds forever. Time accumulates in NativeUpdateAnimation. */
	void SetDofRate(const FString& DofName, float Rate, float IdleTimeoutSeconds = 0.0f);

	/** Names installed on this instance, sorted. */
	TArray<FString> GetDofNames() const;

	/** True when the named clip exists on this instance. */
	bool HasDof(const FString& DofName) const;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override
	{
		return new FTwinDofAnimInstanceProxy(this);
	}
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override
	{
		delete InProxy;
	}
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

private:
	int32 FindDofIndex(const FString& DofName) const;

	/** Parallel to DofStates; sorted at SetDofSequences time. */
	TArray<FString> DofNames;

	/** Game-thread authoritative playback state; proxy snapshots in PreUpdate. */
	UPROPERTY(Transient)
	TArray<FTwinDofState> DofStates;

	friend struct FTwinDofAnimInstanceProxy;
};
