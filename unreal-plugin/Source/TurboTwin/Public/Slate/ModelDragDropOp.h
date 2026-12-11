// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Input/DragAndDrop.h"
#include "ModuleBindings/Types/TTcDtdlInterfaceType.g.h"

/** Delegate fired when a model drag-drop operation ends */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnModelDragDropEnded, const FTTcDtdlInterfaceType& /*ModelData*/, const FString& /*ConnectionName*/, const FString& /*Dtmi*/);

/**
 * Slate-level drag-drop operation for model items.
 * Used for dragging from Slate widgets (SWorkspaceItemWidget) to the viewport.
 *
 * This is different from UWorkspaceDragDrop which is a UMG-based drag operation.
 * Slate drag operations use FDragDropOperation, while UMG uses UDragDropOperation.
 *
 * To handle drops on the viewport:
 * 1. Subscribe to FModelDragDropOp::OnDragDropEnded()
 * 2. When the delegate fires, check cursor position and line trace to world
 * 3. Create the temporary twin at the drop location
 */
class TURBOTWIN_API FModelDragDropOp : public FDragDropOperation
{
public:
	DRAG_DROP_OPERATOR_TYPE(FModelDragDropOp, FDragDropOperation)

	/** The model data being dragged */
	FTTcDtdlInterfaceType ModelData;

	/** Connection name for database operations */
	FString ConnectionName;

	/** The DTMI of the model */
	FString Dtmi;

	/** Visual widget shown during drag */
	TSharedPtr<SWidget> DefaultDragVisual;

	/** Global delegate fired when any model drag-drop operation ends (dropped or cancelled) */
	static FOnModelDragDropEnded& OnDragDropEnded()
	{
		static FOnModelDragDropEnded Delegate;
		return Delegate;
	}

	//~ Begin FDragDropOperation Interface
	virtual TSharedPtr<SWidget> GetDefaultDecorator() const override
	{
		return DefaultDragVisual;
	}

	virtual void OnDragged(const FDragDropEvent& DragDropEvent) override
	{
		// Update cursor position for visual feedback if needed
		FDragDropOperation::OnDragged(DragDropEvent);
	}

	virtual void OnDrop(bool bDropWasHandled, const FPointerEvent& MouseEvent) override
	{
		// Fire the delegate so listeners can handle the drop
		OnDragDropEnded().Broadcast(ModelData, ConnectionName, Dtmi);
		FDragDropOperation::OnDrop(bDropWasHandled, MouseEvent);
	}
	//~ End FDragDropOperation Interface

	/** Factory method to create a new drag operation */
	static TSharedRef<FModelDragDropOp> New(
		const FTTcDtdlInterfaceType& InModelData,
		const FString& InConnectionName,
		const FString& InDtmi)
	{
		TSharedRef<FModelDragDropOp> Operation = MakeShareable(new FModelDragDropOp());
		Operation->ModelData = InModelData;
		Operation->ConnectionName = InConnectionName;
		Operation->Dtmi = InDtmi;
		return Operation;
	}
};
