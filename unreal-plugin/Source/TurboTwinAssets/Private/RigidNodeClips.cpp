// Copyright 2026 Arvikasoft.

#include "RigidNodeClips.h"

#include "Algo/BinarySearch.h"

namespace TurboTwinRigid
{
	int32 FClipSet::FindClip(const FString& Key) const
	{
		return Clips.IndexOfByPredicate([&Key](const FClip& Clip) { return Clip.Key.Equals(Key, ESearchCase::IgnoreCase); });
	}

	TBitArray<> FClipSet::MovedNodes() const
	{
		TBitArray<> Moved(false, Nodes.Num());
		for (const FClip& Clip : Clips)
		{
			for (const FChannel& Channel : Clip.Channels)
			{
				if (Nodes.IsValidIndex(Channel.Node))
				{
					Moved[Channel.Node] = true;
				}
			}
		}
		// Descendants: a node moves when any ancestor does. Walk up from each node.
		for (int32 Index = 0; Index < Nodes.Num(); ++Index)
		{
			for (int32 Up = Nodes[Index].Parent, Guard = 0; Up != INDEX_NONE && Guard < Nodes.Num() && !Moved[Index]; Up = Nodes[Up].Parent, ++Guard)
			{
				Moved[Index] = static_cast<bool>(Moved[Up]);
			}
		}
		return Moved;
	}

	void FClipSet::Pose(TConstArrayView<float> ClipTimes, TArray<FMatrix>& OutGlobal) const
	{
		TArray<FTransform> Local;
		Local.Reserve(Nodes.Num());
		for (const FNode& Node : Nodes)
		{
			Local.Add(Node.Rest);
		}
		for (int32 ClipIndex = 0; ClipIndex < Clips.Num() && ClipIndex < ClipTimes.Num(); ++ClipIndex)
		{
			if (ClipTimes[ClipIndex] < 0.f)
			{
				continue;
			}
			for (const FChannel& Channel : Clips[ClipIndex].Channels)
			{
				if (!Local.IsValidIndex(Channel.Node))
				{
					continue;
				}
				const FVector4f V = Sample(Channel, ClipTimes[ClipIndex]);
				FTransform& T = Local[Channel.Node];
				switch (Channel.Path)
				{
				case EPath::Translation: T.SetTranslation(FVector(V.X, V.Y, V.Z)); break;
				case EPath::Rotation:    T.SetRotation(FQuat(V.X, V.Y, V.Z, V.W).GetNormalized()); break;
				case EPath::Scale:       T.SetScale3D(FVector(V.X, V.Y, V.Z)); break;
				}
			}
		}
		// Matrices, not FTransform products: a parent's rotation over a child's non-uniform scale
		// stays exact. Parents are resolved on demand, so the node order does not matter.
		OutGlobal.SetNumUninitialized(Nodes.Num());
		TBitArray<> Done(false, Nodes.Num());
		TFunction<const FMatrix&(int32, int32)> Global = [&](int32 Index, int32 Depth) -> const FMatrix&
		{
			if (!Done[Index])
			{
				const int32 Parent = Nodes[Index].Parent;
				const bool bParent = Nodes.IsValidIndex(Parent) && Depth < Nodes.Num();
				OutGlobal[Index] = bParent ? Local[Index].ToMatrixWithScale() * Global(Parent, Depth + 1) : Local[Index].ToMatrixWithScale();
				Done[Index] = true;
			}
			return OutGlobal[Index];
		};
		for (int32 Index = 0; Index < Nodes.Num(); ++Index)
		{
			Global(Index, 0);
		}
	}

	FVector4f Sample(const FChannel& Channel, float Time)
	{
		const int32 Num = FMath::Min(Channel.Times.Num(), Channel.Values.Num());
		if (Num == 0)
		{
			return FVector4f(0.f, 0.f, 0.f, 1.f);
		}
		if (Num == 1 || Time <= Channel.Times[0])
		{
			return Channel.Values[0];
		}
		if (Time >= Channel.Times[Num - 1])
		{
			return Channel.Values[Num - 1];
		}
		// The last key at or before Time.
		const int32 Upper = Algo::UpperBound(TArrayView<const float>(Channel.Times.GetData(), Num), Time);
		const int32 Key = FMath::Clamp(Upper - 1, 0, Num - 2);
		if (Channel.bStep)
		{
			return Channel.Values[Key];
		}
		const float Span = Channel.Times[Key + 1] - Channel.Times[Key];
		const float Alpha = Span > 0.f ? (Time - Channel.Times[Key]) / Span : 0.f;
		const FVector4f& A = Channel.Values[Key];
		const FVector4f& B = Channel.Values[Key + 1];
		if (Channel.Path == EPath::Rotation)
		{
			const FQuat4f Q = FQuat4f::Slerp(FQuat4f(A.X, A.Y, A.Z, A.W), FQuat4f(B.X, B.Y, B.Z, B.W), Alpha);
			return FVector4f(Q.X, Q.Y, Q.Z, Q.W);
		}
		return A + (B - A) * Alpha;
	}

	void SetValue(FDofState& State, float Normalized, float TransitionSeconds, float Duration)
	{
		State.PlayRate = 0.f;
		State.TargetTime = FMath::Clamp(Normalized, 0.f, 1.f) * Duration;
		if (TransitionSeconds > 0.f && Duration > 0.f)
		{
			// A full 0..1 sweep takes TransitionSeconds; shorter moves finish sooner (constant speed).
			State.TransitionSpeed = Duration / TransitionSeconds;
		}
		else
		{
			State.TransitionSpeed = 0.f;
			State.CurrentTime = State.TargetTime;
		}
		State.bActive = true;
	}

	void SetRate(FDofState& State, float Rate, float IdleTimeoutSeconds)
	{
		State.PlayRate = Rate;
		State.IdleTimeoutSeconds = IdleTimeoutSeconds;
		State.TimeSinceRateSet = 0.f;
		State.bActive = true;
	}

	bool Advance(FDofState& State, float DeltaSeconds, float Duration)
	{
		if (!State.bActive || Duration <= 0.f)
		{
			return false;
		}
		if (State.PlayRate != 0.f)
		{
			// Idle timeout (offline-truck rule), the same fixed ease as UTwinDofAnimInstance.
			State.TimeSinceRateSet += DeltaSeconds;
			if (State.IdleTimeoutSeconds > 0.f && State.TimeSinceRateSet > State.IdleTimeoutSeconds)
			{
				State.PlayRate = FMath::FInterpTo(State.PlayRate, 0.f, DeltaSeconds, 2.f);
				if (FMath::IsNearlyZero(State.PlayRate, 0.001f))
				{
					State.PlayRate = 0.f;
				}
			}
			// Loops per second, scaled by the clip length; a wrap that stays positive for negative rates.
			State.CurrentTime = FMath::Fmod(State.CurrentTime + DeltaSeconds * State.PlayRate * Duration, Duration);
			if (State.CurrentTime < 0.f)
			{
				State.CurrentTime += Duration;
			}
			State.TargetTime = State.CurrentTime;
			return true;
		}
		if (State.TransitionSpeed > 0.f && !FMath::IsNearlyEqual(State.CurrentTime, State.TargetTime))
		{
			State.CurrentTime = FMath::FInterpConstantTo(State.CurrentTime, State.TargetTime, DeltaSeconds, State.TransitionSpeed);
			return !FMath::IsNearlyEqual(State.CurrentTime, State.TargetTime);
		}
		return false;
	}
}
