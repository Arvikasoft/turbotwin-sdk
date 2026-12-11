// Copyright 2026 Arvikasoft.

#include "System/ScriptableUtilityLib.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/UserWidget.h"

bool UScriptableUtilityLib::DoLineTrace(
	UObject* WorldContextObject,
	const FInputDeviceRay& Ray,
	const TArray<TEnumAsByte<EObjectTypeQuery>>& ObjectTypes,
	float EndDistance,
	const TArray<AActor*>& ActorsToIgnore,
	EDrawDebugTrace::Type DrawDebugType,
	FLinearColor TraceColor,
	FLinearColor TraceHitColor,
	float DrawTime,
	FHitResult& OutHit)
{
	if (!WorldContextObject)
	{
		return false;
	}

	// Extract world ray from input device ray
	const FRay& WorldRay = Ray.WorldRay;

	// Calculate start and end points
	FVector StartPoint = WorldRay.Origin;
	FVector EndPoint = WorldRay.Origin + (WorldRay.Direction * EndDistance);

	// Perform the line trace
	return UKismetSystemLibrary::LineTraceSingleForObjects(
		WorldContextObject,
		StartPoint,
		EndPoint,
		ObjectTypes,
		false,  // bTraceComplex
		ActorsToIgnore,
		DrawDebugType,
		OutHit,
		true,   // bIgnoreSelf
		TraceColor,
		TraceHitColor,
		DrawTime
	);
}

void UScriptableUtilityLib::GetInterfaceWidgetsAndActors(
	UObject* WorldContextObject,
	TSubclassOf<UInterface> Interface,
	bool bTopLevelWidgetsOnly,
	TArray<AActor*>& OutActors,
	TArray<UUserWidget*>& OutWidgets)
{
	if (!WorldContextObject || !Interface)
	{
		return;
	}

	// Get all widgets implementing the interface
	UWidgetBlueprintLibrary::GetAllWidgetsWithInterface(WorldContextObject, OutWidgets, Interface, bTopLevelWidgetsOnly);

	// Get all actors implementing the interface
	UGameplayStatics::GetAllActorsWithInterface(WorldContextObject, Interface, OutActors);
}
