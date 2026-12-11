// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/System/BPFL_ScriptableUtility

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "InputState.h"
#include "ScriptableUtilityLib.generated.h"

/**
 * Utility function library for scriptable tools and interactions
 * Converted from: /TurboTwin/Blueprints/System/BPFL_ScriptableUtility
 */
UCLASS()
class TURBOTWIN_API UScriptableUtilityLib : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Performs a line trace using an input device ray
	 * @param WorldContextObject - World context
	 * @param Ray - The input device ray to trace from
	 * @param ObjectTypes - Object types to trace against
	 * @param EndDistance - Maximum trace distance
	 * @param ActorsToIgnore - Actors to exclude from trace
	 * @param DrawDebugType - Debug visualization type
	 * @param TraceColor - Color for debug trace line
	 * @param TraceHitColor - Color for debug hit point
	 * @param DrawTime - Duration to display debug visualization
	 * @param OutHit - Result hit information
	 * @return True if the trace hit something
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Scriptable", meta = (WorldContext = "WorldContextObject"))
	static bool DoLineTrace(
		UObject* WorldContextObject,
		const FInputDeviceRay& Ray,
		const TArray<TEnumAsByte<EObjectTypeQuery>>& ObjectTypes,
		float EndDistance,
		const TArray<AActor*>& ActorsToIgnore,
		EDrawDebugTrace::Type DrawDebugType,
		FLinearColor TraceColor,
		FLinearColor TraceHitColor,
		float DrawTime,
		FHitResult& OutHit
	);

	/**
	 * Gets all actors and widgets implementing a specified interface
	 * @param WorldContextObject - World context
	 * @param Interface - The interface class to search for
	 * @param bTopLevelWidgetsOnly - If true, only return top-level widgets
	 * @param OutActors - Found actors implementing the interface
	 * @param OutWidgets - Found widgets implementing the interface
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Scriptable", meta = (WorldContext = "WorldContextObject"))
	static void GetInterfaceWidgetsAndActors(
		UObject* WorldContextObject,
		TSubclassOf<UInterface> Interface,
		bool bTopLevelWidgetsOnly,
		TArray<AActor*>& OutActors,
		TArray<UUserWidget*>& OutWidgets
	);
};
