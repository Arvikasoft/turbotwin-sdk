// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

/**
 * Rigid node animation of a runtime glTF twin: the node tree, each node's rest transform, and the
 * clips as per-node translation, rotation and scale keys, all in Unreal axes and centimetres.
 * Pure data and math, no glTF types: TurboTwinGltf (TurboTwin module) fills it from the file,
 * ATwinAssetActor plays it on the parts a runtime glTF import made (one per mesh node,
 * each baked at its node's rest global transform).
 */
namespace TurboTwinRigid
{
	enum class EPath : uint8
	{
		Translation,
		Rotation,
		Scale,
	};

	/** One animated property of one node. Values: xyz for translation and scale, a quaternion (xyzw) for rotation. */
	struct FChannel
	{
		int32 Node = INDEX_NONE;
		EPath Path = EPath::Translation;
		bool bStep = false;
		TArray<float> Times;
		TArray<FVector4f> Values;
	};

	/** One clip: its DoF key (the clip name with every non-alphanumeric character an underscore, as UTwinDofDriver::SanitizeClipKey). */
	struct FClip
	{
		FString Key;
		float Duration = 0.f;
		TArray<FChannel> Channels;
	};

	struct FNode
	{
		int32 Parent = INDEX_NONE;
		FTransform Rest;
	};

	/** One model's clips. Shared and immutable once built: every twin of the model reads the same set. */
	struct TURBOTWINASSETS_API FClipSet
	{
		TArray<FNode> Nodes;
		/** File order. Clips meant for one node each (as the web viewer); where two touch one node, the later wins. */
		TArray<FClip> Clips;

		/** Clip index for @p Key (case-insensitive), INDEX_NONE when none. */
		int32 FindClip(const FString& Key) const;

		/** Nodes some clip can move: every channel's node and all its descendants. */
		TBitArray<> MovedNodes() const;

		/**
		 * Global transform of every node, as matrices (Unreal applies row vectors: local * parent),
		 * with each clip of @p ClipTimes at that time; a negative time leaves the clip out. Clips
		 * apply in file order. With every time negative it is the rest pose.
		 */
		void Pose(TConstArrayView<float> ClipTimes, TArray<FMatrix>& OutGlobal) const;
	};

	/** @p Channel's value at @p Time (clamped to its keys): LINEAR (slerp for rotation) or STEP. */
	TURBOTWINASSETS_API FVector4f Sample(const FChannel& Channel, float Time);

	/** The playback of one DoF clip, the same rules as UTwinDofAnimInstance's FTwinDofState. */
	struct FDofState
	{
		float CurrentTime = 0.f;
		float TargetTime = 0.f;
		float PlayRate = 0.f;
		float TransitionSpeed = 0.f;
		float IdleTimeoutSeconds = 0.f;
		float TimeSinceRateSet = 0.f;
		bool bActive = false;
	};

	/** Seek to @p Normalized (0..1) of @p Duration, easing at constant speed over @p TransitionSeconds (0 = snap). */
	TURBOTWINASSETS_API void SetValue(FDofState& State, float Normalized, float TransitionSeconds, float Duration);

	/** Loop @p Rate times per second (negative reverses, 0 holds); after @p IdleTimeoutSeconds without a new rate it eases to 0. */
	TURBOTWINASSETS_API void SetRate(FDofState& State, float Rate, float IdleTimeoutSeconds);

	/** Advance by @p DeltaSeconds. True while it still moves (a rate other than 0, or short of its target). */
	TURBOTWINASSETS_API bool Advance(FDofState& State, float DeltaSeconds, float Duration);
}
