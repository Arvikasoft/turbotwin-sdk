// Copyright 2026 Arvikasoft.

#include "System/WorkspaceDragDrop.h"

void UWorkspaceDragDrop::DragCancelled_Implementation(const FPointerEvent& PointerEvent)
{
	Super::DragCancelled_Implementation(PointerEvent);

	// Broadcast the delegate with the model data
	OnMouseButtonReleased.Broadcast(STDBModel);
}
