// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "TwinInteractionInterface.generated.h"

// This class does not need to be modified.
UINTERFACE(MinimalAPI)
class UTwinInteractionInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * 
 */
class TURBOTWIN_API ITwinInteractionInterface
{
	GENERATED_BODY()

	// Add interface functions to this class. This is the class that will be inherited to implement this interface.
public:

	virtual bool Interact();
	virtual void TwinIconClicked(AActor* TwinActorRef, bool bSelected);
	virtual void TwinIconRightClicked(AActor* TwinActorRef);

	/** A twin was picked from a list (global search, cluster popup) by id. Single click
	 *  semantics: no double-click fly. The twin may have no actor (no location). */
	virtual void TwinPickedById(const FString& TwinId);
};
