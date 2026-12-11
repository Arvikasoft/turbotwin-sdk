// Copyright 2026 Arvikasoft.

#include "TwinDofAnimInstance.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"
#include "Animation/AnimNodeBase.h"
#include "BonePose.h"

void FTwinDofAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	if (const UTwinDofAnimInstance* Instance = Cast<UTwinDofAnimInstance>(InAnimInstance))
	{
		DofSnapshot = Instance->DofStates;
	}
}

bool FTwinDofAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();

	const FBoneContainer& BoneContainer = Output.Pose.GetBoneContainer();
	bool bAnyApplied = false;

	for (const FTwinDofState& Clip : DofSnapshot)
	{
		if (!Clip.bActive || !Clip.Sequence)
		{
			continue;
		}

		// Sample the whole clip at its own time into a scratch pose.
		FCompactPose SamplePose;
		SamplePose.SetBoneContainer(&BoneContainer);
		FBlendedCurve SampleCurve;
		SampleCurve.InitFrom(BoneContainer);
		UE::Anim::FStackAttributeContainer SampleAttributes;
		FAnimationPoseData SampleData(SamplePose, SampleCurve, SampleAttributes);
		FAnimExtractContext Extract(static_cast<double>(Clip.CurrentTime), /*bExtractRootMotion=*/false);
		Clip.Sequence->GetAnimationPose(SampleData, Extract);

		// Copy ONLY the bones this clip animates. The compressed track map is
		// the runtime source of truth (cooked data always has it; on the
		// authoring machine loose sequences compress on load). 5.8 gates the
		// compressed data behind a stack-scoped shared lock; keep the scope
		// alive for the whole loop below.
		const UAnimSequence::FScopedCompressedAnimSequence ScopedData = Clip.Sequence->GetCompressedData();
		const TArray<FTrackToSkeletonMap>& TrackMap = ScopedData.Get().CompressedTrackToSkeletonMapTable;
		if (TrackMap.Num() > 0)
		{
			for (const FTrackToSkeletonMap& Track : TrackMap)
			{
				const FCompactPoseBoneIndex CompactIdx =
					BoneContainer.GetCompactPoseIndexFromSkeletonIndex(Track.BoneTreeIndex);
				if (CompactIdx != INDEX_NONE)
				{
					Output.Pose[CompactIdx] = SamplePose[CompactIdx];
					bAnyApplied = true;
				}
			}
		}
		else
		{
			// No track map (seen only for uncompressed editor-transient data):
			// degrade to whole-pose copy. Correct for a single clip, and the
			// authoring machine recompresses on save, so this is a stopgap,
			// not the shipping path.
			Output.Pose.CopyBonesFrom(SamplePose);
			bAnyApplied = true;
		}
	}

	return bAnyApplied;
}

void UTwinDofAnimInstance::SetDofSequences(const TMap<FString, TObjectPtr<UAnimSequence>>& InSequences)
{
	DofNames.Reset();
	DofStates.Reset();
	InSequences.GetKeys(DofNames);
	DofNames.Sort();
	DofStates.Reserve(DofNames.Num());
	for (const FString& Name : DofNames)
	{
		FTwinDofState State;
		State.Sequence = InSequences[Name];
		DofStates.Add(MoveTemp(State));
	}
}

void UTwinDofAnimInstance::SetDofValue(const FString& DofName, float Normalized, float TransitionSeconds)
{
	const int32 Idx = FindDofIndex(DofName);
	if (Idx == INDEX_NONE || !DofStates[Idx].Sequence)
	{
		return;
	}
	FTwinDofState& State = DofStates[Idx];
	State.PlayRate = 0.0f;
	State.TargetTime = FMath::Clamp(Normalized, 0.0f, 1.0f) * State.Sequence->GetPlayLength();
	if (TransitionSeconds > 0.0f)
	{
		// Full-range ease rate: a full 0..1 sweep takes TransitionSeconds,
		// shorter moves finish proportionally sooner (constant speed, so a
		// repeated small correction never crawls).
		State.TransitionSpeed = State.Sequence->GetPlayLength() / TransitionSeconds;
	}
	else
	{
		State.TransitionSpeed = 0.0f;
		State.CurrentTime = State.TargetTime;
	}
	State.bActive = true;
}

void UTwinDofAnimInstance::SetDofRate(const FString& DofName, float Rate, float IdleTimeoutSeconds)
{
	const int32 Idx = FindDofIndex(DofName);
	if (Idx == INDEX_NONE || !DofStates[Idx].Sequence)
	{
		return;
	}
	FTwinDofState& State = DofStates[Idx];
	State.PlayRate = Rate;
	State.IdleTimeoutSeconds = IdleTimeoutSeconds;
	State.TimeSinceRateSet = 0.0f;
	State.bActive = true;
}

TArray<FString> UTwinDofAnimInstance::GetDofNames() const
{
	return DofNames;
}

bool UTwinDofAnimInstance::HasDof(const FString& DofName) const
{
	return FindDofIndex(DofName) != INDEX_NONE;
}

int32 UTwinDofAnimInstance::FindDofIndex(const FString& DofName) const
{
	for (int32 i = 0; i < DofNames.Num(); ++i)
	{
		if (DofNames[i].Equals(DofName, ESearchCase::IgnoreCase))
		{
			return i;
		}
	}
	return INDEX_NONE;
}

void UTwinDofAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	for (FTwinDofState& State : DofStates)
	{
		if (!State.bActive || !State.Sequence)
		{
			continue;
		}
		const float Length = State.Sequence->GetPlayLength();
		if (Length <= 0.0f)
		{
			continue;
		}

		if (State.PlayRate != 0.0f)
		{
			// Idle timeout (offline-truck rule): after IdleTimeoutSeconds
			// without a fresh SetDofRate, ease the rate to zero.
			// A fixed 2.0 interp speed for the ease, the same for every
			// binding.
			State.TimeSinceRateSet += DeltaSeconds;
			if (State.IdleTimeoutSeconds > 0.0f && State.TimeSinceRateSet > State.IdleTimeoutSeconds)
			{
				State.PlayRate = FMath::FInterpTo(State.PlayRate, 0.0f, DeltaSeconds, 2.0f);
				if (FMath::IsNearlyZero(State.PlayRate, 0.001f))
				{
					State.PlayRate = 0.0f;
				}
			}
			// PlayRate is loops/sec (one loop = one wheel revolution), the
			// binding tables' unit and bevy's: scale by the clip length so a
			// clip that isn't exactly 1 s long turns at the same rate.
			// Looping wrap that stays positive for negative rates.
			State.CurrentTime = FMath::Fmod(State.CurrentTime + DeltaSeconds * State.PlayRate * Length, Length);
			if (State.CurrentTime < 0.0f)
			{
				State.CurrentTime += Length;
			}
			State.TargetTime = State.CurrentTime;
		}
		else if (State.TransitionSpeed > 0.0f && !FMath::IsNearlyEqual(State.CurrentTime, State.TargetTime))
		{
			// Scrub ease: constant-speed move toward the target (no wrap:
			// scrub clips sweep a mechanical range, shortest path IS the
			// linear path).
			State.CurrentTime = FMath::FInterpConstantTo(
				State.CurrentTime, State.TargetTime, DeltaSeconds, State.TransitionSpeed);
		}
	}
}
