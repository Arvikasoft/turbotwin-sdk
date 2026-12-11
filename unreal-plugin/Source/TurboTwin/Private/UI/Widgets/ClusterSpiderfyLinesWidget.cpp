// Copyright 2026 Arvikasoft.

#include "UI/Widgets/ClusterSpiderfyLinesWidget.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Engine.h"

UClusterSpiderfyLinesWidget::UClusterSpiderfyLinesWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UClusterSpiderfyLinesWidget::UpdateLines(const FVector2D& InCenterPos, const TArray<FVector2D>& InMemberPositions)
{
	CenterPos = InCenterPos;
	MemberPositions = InMemberPositions;
}

int32 UClusterSpiderfyLinesWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	if (MemberPositions.Num() == 0) return LayerId;

	// Screen coordinates from ProjectWorldLocationToScreen are in viewport pixels.
	// The paint geometry's local space may differ due to DPI scaling.
	// Scale screen coords to match the paint geometry's local coordinate system.
	FVector2D LocalSize = AllottedGeometry.GetLocalSize();
	FVector2D ViewportSize = FVector2D::ZeroVector;
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(ViewportSize);
	}

	// Compute scale factor: local paint space vs viewport screen space
	FVector2D CoordScale = (ViewportSize.X > 0.0f && ViewportSize.Y > 0.0f)
		? LocalSize / ViewportSize
		: FVector2D(1.0f, 1.0f);

	FVector2D LocalCenter = CenterPos * CoordScale;

	TArray<FVector2D> Points;
	Points.Reserve(2);

	for (const FVector2D& MemberPos : MemberPositions)
	{
		FVector2D LocalMember = MemberPos * CoordScale;

		// A zero-length leg (every member still sits on the centroid in the first fan-out frame)
		// gives the anti-aliased line builder nothing to emit, so the batch is empty. This widget
		// sits under every other viewport widget, so that empty batch sorts first, and the engine
		// then draws it anyway: check(RenderBatch.NumIndices > 0) in SlateRHIRenderingPolicy (UE-221591).
		if (LocalMember.Equals(LocalCenter, 0.5))
		{
			continue;
		}

		Points.Reset();
		Points.Add(LocalCenter);
		Points.Add(LocalMember);

		FSlateDrawElement::MakeLines(
			OutDrawElements,
			LayerId,
			AllottedGeometry.ToPaintGeometry(),
			Points,
			ESlateDrawEffect::None,
			LineColor,
			true,
			LineThickness
		);
	}

	return LayerId;
}
