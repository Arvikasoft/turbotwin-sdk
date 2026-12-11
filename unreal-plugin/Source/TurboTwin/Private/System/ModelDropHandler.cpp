// Copyright 2026 Arvikasoft.

#include "System/ModelDropHandler.h"
#include "Slate/ModelDragDropOp.h"
#include "UI/TwinCreationHandler.h"
#include "SlateWidgetHostManager.h"
#include "TwinActor.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

void UModelDropHandler::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// Subscribe to the model drag-drop ended event
	DragDropEndedHandle = FModelDragDropOp::OnDragDropEnded().AddUObject(
		this, &UModelDropHandler::HandleDragDropEnded);

	UE_LOG(LogTemp, Log, TEXT("ModelDropHandler: Initialized and listening for model drag-drop events"));
}

void UModelDropHandler::Deinitialize()
{
	// Unsubscribe from the delegate
	if (DragDropEndedHandle.IsValid())
	{
		FModelDragDropOp::OnDragDropEnded().Remove(DragDropEndedHandle);
		DragDropEndedHandle.Reset();
	}

	UE_LOG(LogTemp, Log, TEXT("ModelDropHandler: Deinitialized"));

	Super::Deinitialize();
}

void UModelDropHandler::HandleDragDropEnded(const FTTcDtdlInterfaceType& ModelData, const FString& ConnectionName, const FString& Dtmi)
{
	// Get display name string from localized string type
	FString DisplayNameStr = ModelData.DisplayName.Entries.Num() > 0
		? ModelData.DisplayName.Entries[0].Value
		: TEXT("Unknown");

	UE_LOG(LogTemp, Log, TEXT("ModelDropHandler: Drag-drop ended for model '%s' (DTMI: %s)"),
		*DisplayNameStr, *Dtmi);

	// Get the game instance and world
	UGameInstance* GameInstance = GetGameInstance();
	if (!GameInstance)
	{
		UE_LOG(LogTemp, Warning, TEXT("ModelDropHandler: No game instance available"));
		return;
	}

	UWorld* World = GameInstance->GetWorld();
	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("ModelDropHandler: No world available"));
		return;
	}

	// Get the player controller and camera
	APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
	if (!PC)
	{
		UE_LOG(LogTemp, Warning, TEXT("ModelDropHandler: No player controller available"));
		return;
	}

	// Calculate spawn location: fixed distance in front of camera
	FVector CameraLocation;
	FRotator CameraRotation;
	PC->GetPlayerViewPoint(CameraLocation, CameraRotation);

	// Spawn 600 units in front of the camera
	const float SpawnDistance = 600.0f;
	FVector CameraForward = CameraRotation.Vector();
	FVector WorldLocation = CameraLocation + (CameraForward * SpawnDistance);

	UE_LOG(LogTemp, Log, TEXT("ModelDropHandler: Spawning twin at %s (%.0f units in front of camera)"),
		*WorldLocation.ToString(), SpawnDistance);

	// Create the temporary twin at the drop location
	ATwinActor* TempTwin = UTwinCreationHandler::HandleModelDropOnViewport(
		World,
		ConnectionName,
		ModelData,
		WorldLocation);

	if (TempTwin)
	{
		UE_LOG(LogTemp, Log, TEXT("ModelDropHandler: Created temporary twin at %s"), *WorldLocation.ToString());

		// Note: Camera focusing is disabled by default since we spawn in front of camera
		// Enable bAutoFocusCamera if you want to refocus after spawning
		if (bAutoFocusCamera)
		{
			FocusCameraOnLocation(WorldLocation, CameraFocusDistance);
		}

		// Open the edit widget for the new twin
		if (bAutoOpenEditWidget)
		{
			OpenEditWidgetForTwin(TempTwin, Dtmi);
		}

		// Fire the event for Blueprint listeners
		OnTemporaryTwinCreated.Broadcast(TempTwin);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("ModelDropHandler: Failed to create temporary twin"));
	}
}

void UModelDropHandler::FocusCameraOnLocation(const FVector& TargetLocation, float Distance)
{
	UGameInstance* GameInstance = GetGameInstance();
	if (!GameInstance)
	{
		return;
	}

	UWorld* World = GameInstance->GetWorld();
	if (!World)
	{
		return;
	}

	APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
	if (!PC)
	{
		return;
	}

	APawn* PlayerPawn = PC->GetPawn();
	if (!PlayerPawn)
	{
		return;
	}

	// Calculate camera position: offset from target looking at it
	// Get the current camera forward direction to determine approach angle
	FVector CameraForward = PC->GetControlRotation().Vector();

	// Position camera at Distance units away from target, along the negative forward direction
	FVector NewLocation = TargetLocation - (CameraForward * Distance);

	// Calculate rotation to look at target
	FRotator NewRotation = (TargetLocation - NewLocation).Rotation();

	// Move the pawn to the new location
	PlayerPawn->SetActorLocation(NewLocation);
	PC->SetControlRotation(NewRotation);

	UE_LOG(LogTemp, Log, TEXT("ModelDropHandler: Focused camera on location %s"), *TargetLocation.ToString());
}

void UModelDropHandler::OpenEditWidgetForTwin(ATwinActor* TwinActor, const FString& ModelDtmi)
{
	if (!TwinActor)
	{
		return;
	}

	USlateWidgetHostManager* HostManager = USlateWidgetHostManager::Get();
	if (HostManager)
	{
		HostManager->ShowNewTwinEditor(ModelDtmi, TwinActor);
		UE_LOG(LogTemp, Log, TEXT("ModelDropHandler: Opened new twin dialog with model %s"), *ModelDtmi);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("ModelDropHandler: Could not get SlateWidgetHostManager"));
	}
}
