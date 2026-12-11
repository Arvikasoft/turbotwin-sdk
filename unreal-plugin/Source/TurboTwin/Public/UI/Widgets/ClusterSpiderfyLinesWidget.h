// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ClusterSpiderfyLinesWidget.generated.h"

/**
 * Viewport overlay that draws connecting lines from cluster center to each
 * fanned-out spiderfy member. Added to viewport at Z-order 99 (below icons)
 * with SelfHitTestInvisible so it doesn't intercept clicks.
 */
UCLASS()
class TURBOTWIN_API UClusterSpiderfyLinesWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UClusterSpiderfyLinesWidget(const FObjectInitializer& ObjectInitializer);

	/** Update line endpoints each frame. */
	void UpdateLines(const FVector2D& InCenterPos, const TArray<FVector2D>& InMemberPositions);

	/** Color of the connecting lines. */
	FLinearColor LineColor = FLinearColor(0.3f, 0.8f, 0.3f, 0.6f);

	/** Thickness of the connecting lines (px). */
	float LineThickness = 1.5f;

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	FVector2D CenterPos = FVector2D::ZeroVector;
	TArray<FVector2D> MemberPositions;
};
