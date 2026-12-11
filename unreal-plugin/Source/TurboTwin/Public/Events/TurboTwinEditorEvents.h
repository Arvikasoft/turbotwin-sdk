// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "TurboTwinEditorEvents.generated.h"


DECLARE_MULTICAST_DELEGATE_OneParam(FOnSelectActorInEditorDelegate, AActor*);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnSetActorLabelInEditorDelegate, AActor*, const FString&);

/**
 * A global event class for handling TurboTwin-related events to Editor module.
 * This class provides delegates that can be used to communicate between the editor module and runtime module.
 * The primary use case is to trigger events in the editor module when an action occur in runtime.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinEditorEvents : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * Delegate triggered when an actor should be selected in the editor.
	 * @param AActor* - The actor that will be selected.
	 */
	static FOnSelectActorInEditorDelegate OnSelectActorInEditor;


	// 
	/**
	 * Broadcast this event whenever an actor needs a label in the editor
	 * @param AActor* - The actor that will have a new label.
	 * @param FString - The new label.
	 */
	static FOnSetActorLabelInEditorDelegate OnSetActorLabelInEditor;
	
};
