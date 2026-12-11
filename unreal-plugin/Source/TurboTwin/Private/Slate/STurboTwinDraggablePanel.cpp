// Copyright 2026 Arvikasoft.

#include "Slate/STurboTwinDraggablePanel.h"

void STurboTwinDraggablePanel::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		InArgs._Content.Widget
	];
}

FReply STurboTwinDraggablePanel::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		bIsDragging = true;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	return FReply::Unhandled();
}

FReply STurboTwinDraggablePanel::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && bIsDragging)
	{
		bIsDragging = false;
		return FReply::Handled().ReleaseMouseCapture();
	}
	return FReply::Unhandled();
}

FReply STurboTwinDraggablePanel::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (bIsDragging)
	{
		CurrentOffset += MouseEvent.GetCursorDelta();
		SetRenderTransform(FSlateRenderTransform(CurrentOffset));
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void STurboTwinDraggablePanel::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	bIsDragging = false;
	SCompoundWidget::OnMouseCaptureLost(CaptureLostEvent);
}
