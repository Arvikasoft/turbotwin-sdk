// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

/**
 * A wrapper widget that allows its content to be dragged by the mouse.
 * Uses RenderTransform to apply the displacement.
 */
class TURBOTWIN_API STurboTwinDraggablePanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STurboTwinDraggablePanel)
	{}
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	//~ SWidget interface
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	//~ End SWidget interface

private:
	bool bIsDragging = false;
	FVector2D CurrentOffset = FVector2D::ZeroVector;
};
