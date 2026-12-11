// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "TwinIconClusterTypes.generated.h"

class AMarkerActor;

/**
 * Detail level for distance-adaptive twin icon scaling.
 * Controls which visual elements are shown based on camera distance.
 */
UENUM()
enum class ETwinIconDetailLevel : uint8
{
	Far,   // Small dot, minimal visual
	Mid,   // Medium, shows colored ring
	Close  // Full widget with all elements
};

/**
 * Union-Find (Disjoint Set) data structure for clustering overlapping icons.
 * Groups icons that are connected via overlapping pairs, handling transitivity
 * (A overlaps B, B overlaps C → A, B, C in same cluster).
 */
struct TURBOTWIN_API FUnionFind
{
	void Init(int32 Count)
	{
		Parent.SetNum(Count);
		Rank.SetNum(Count);
		for (int32 i = 0; i < Count; ++i)
		{
			Parent[i] = i;
			Rank[i] = 0;
		}
	}

	int32 Find(int32 X)
	{
		if (Parent[X] != X)
		{
			Parent[X] = Find(Parent[X]); // Path compression
		}
		return Parent[X];
	}

	void Union(int32 A, int32 B)
	{
		int32 RootA = Find(A);
		int32 RootB = Find(B);
		if (RootA == RootB) return;

		// Union by rank
		if (Rank[RootA] < Rank[RootB])
		{
			Parent[RootA] = RootB;
		}
		else if (Rank[RootA] > Rank[RootB])
		{
			Parent[RootB] = RootA;
		}
		else
		{
			Parent[RootB] = RootA;
			Rank[RootA]++;
		}
	}

	TArray<int32> Parent;
	TArray<int32> Rank;
};

/**
 * Tracks a single twin's merge/split animation.
 * Merge: twin slides toward the cluster representative and fades out.
 * Split: twin appears at the representative and slides back to its real position while fading in.
 */
struct TURBOTWIN_API FClusterAnimation
{
	TWeakObjectPtr<AMarkerActor> TwinActor;
	TWeakObjectPtr<AMarkerActor> RepresentativeActor;
	float StartOpacity;
	float EndOpacity;
	float ElapsedTime = 0.0f;
	float Duration = 0.3f;
	bool bIsMerge; // true = merging into cluster, false = splitting out
};

/**
 * Tracks a single twin's spiderfy fan-out/fan-in animation.
 * Fan-out: twin slides from representative to its circle slot.
 * Fan-in: twin slides from circle slot back toward representative.
 */
struct TURBOTWIN_API FSpiderfyEntry
{
	TWeakObjectPtr<AMarkerActor> TwinActor;
	FVector2D TargetScreenOffset;  // Screen offset from twin's projected pos to circle slot
	float ElapsedTime = 0.0f;
	float Duration = 0.35f;
	bool bFanningOut = true;  // true=expanding, false=collapsing
};

/**
 * Represents a cluster of overlapping twin icons in screen space.
 */
USTRUCT()
struct TURBOTWIN_API FTwinCluster
{
	GENERATED_BODY()

	/** Unique cluster ID for this frame */
	int32 ClusterId = -1;

	/** Twin actors in this cluster */
	UPROPERTY()
	TArray<TObjectPtr<AMarkerActor>> Members;

	/** Screen-space centroid (average of member screen positions) */
	FVector2D ScreenCentroid = FVector2D::ZeroVector;

	/** World-space centroid (average of member world positions) */
	FVector WorldCentroid = FVector::ZeroVector;

	/** The twin acting as the visible representative for this cluster. */
	UPROPERTY()
	TObjectPtr<AMarkerActor> Representative = nullptr;

	/** Whether this cluster is currently expanded (hover popup visible) */
	bool bIsExpanded = false;

	/** Whether this is a proximity cluster (twins close in world space, not just screen overlap). */
	bool bIsProximityCluster = false;
};
