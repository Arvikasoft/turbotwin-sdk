// Copyright 2026 Arvikasoft.

#include "UI/TwinCreationHandler.h"
#include "TwinActor.h"
#include "TurboTwinSubsystem.h"
#include "Widgets/EditTwinWidget.h"
#include "Slate/ModelDragDropOp.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Engine.h"
#include "Framework/Application/SlateApplication.h"
#include "ProjectSettings/TurboTwinSettings.h"

ATwinActor* UTwinCreationHandler::HandleModelDropOnViewport(
	UObject* WorldContext,
	const FString& ConnectionName,
	const FTTcDtdlInterfaceType& ModelData,
	const FVector& WorldLocation)
{
	if (!WorldContext)
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinCreationHandler: WorldContext is null"));
		return nullptr;
	}

	UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull);
	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinCreationHandler: Could not get world from context"));
		return nullptr;
	}

	// Generate a temporary twin ID (not saved to server yet)
	FString TempTwinId = FString::Printf(TEXT("temp_%s"), *FGuid::NewGuid().ToString());

	// Resolve TwinActor class via priority chain, fall back to base class for temp/drag-drop twins
	TSubclassOf<ATwinActor> TwinActorClass = UTurboTwinSubsystem::ResolveTwinActorClass(
		TempTwinId, ModelData.Dtmi, ETTcLocationModeType::Static, ConnectionName);
	if (!TwinActorClass)
	{
		TwinActorClass = ATwinActor::StaticClass();
	}

	// Spawn a TwinActor at the drop location (local only, not in database)
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	ATwinActor* TempTwin = World->SpawnActor<ATwinActor>(TwinActorClass, WorldLocation, FRotator::ZeroRotator, SpawnParams);
	if (TempTwin)
	{
		// Configure the temporary twin. Mark it temporary BEFORE the id is set: SetTwinId
		// registers in the subsystem registry unless the actor is temporary.
		TempTwin->bIsTemporary = true;
		TempTwin->SetTwinId(TempTwinId);
		TempTwin->SetConnectionName(ConnectionName);

		UE_LOG(LogTemp, Log, TEXT("TwinCreationHandler: Created temp twin '%s' at %s from model '%s'"),
			*TempTwinId, *WorldLocation.ToString(), *ModelData.Dtmi);

		// TODO: Open TwinEdit widget for this temp twin
		// This requires integration with the widget management system
		// The widget should call SetIsNew(ModelData.Dtmi) and SetCoordinates(WorldLocation, true)
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("TwinCreationHandler: Failed to spawn TwinActor"));
	}

	return TempTwin;
}

bool UTwinCreationHandler::IsCursorOverViewport()
{
	// Simple heuristic: we rely on the line trace (GetWorldLocationUnderCursor) succeeding
	// to determine if the cursor is over a valid 3D viewport location.
	// If the line trace hits geometry, we're over the viewport.
	// This is more reliable than trying to detect viewport widgets.
	return FSlateApplication::IsInitialized();
}

bool UTwinCreationHandler::GetWorldLocationUnderCursor(UObject* WorldContext, FVector& OutLocation, FVector& OutNormal)
{
	if (!WorldContext)
	{
		UE_LOG(LogTemp, Warning, TEXT("GetWorldLocationUnderCursor: WorldContext is null"));
		return false;
	}

	UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull);
	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("GetWorldLocationUnderCursor: Could not get World from context"));
		return false;
	}

	APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
	if (!PC)
	{
		UE_LOG(LogTemp, Warning, TEXT("GetWorldLocationUnderCursor: No PlayerController found"));
		return false;
	}

	// Use line trace with custom collision query to hit Cesium tiles and other geometry
	FHitResult HitResult;

	// Get mouse position - try PlayerController first, then fall back to Slate cursor position
	float MouseX, MouseY;
	if (!PC->GetMousePosition(MouseX, MouseY))
	{
		// During Slate drag-drop, PlayerController may not have access to mouse position
		// Get cursor position from Slate and convert to viewport coordinates
		if (!FSlateApplication::IsInitialized())
		{
			UE_LOG(LogTemp, Warning, TEXT("GetWorldLocationUnderCursor: Slate not initialized"));
			return false;
		}

		FVector2D CursorPos = FSlateApplication::Get().GetCursorPos();

		// Get the game viewport
		UGameViewportClient* ViewportClient = World->GetGameViewport();
		if (!ViewportClient)
		{
			UE_LOG(LogTemp, Warning, TEXT("GetWorldLocationUnderCursor: No viewport client"));
			return false;
		}

		FViewport* Viewport = ViewportClient->Viewport;
		if (!Viewport)
		{
			UE_LOG(LogTemp, Warning, TEXT("GetWorldLocationUnderCursor: No viewport"));
			return false;
		}

		// Get viewport size and position
		FVector2D ViewportSize;
		ViewportClient->GetViewportSize(ViewportSize);

		// Get the viewport window position (top-left corner in screen space)
		FVector2D ViewportOrigin = FVector2D::ZeroVector;
		if (Viewport)
		{
			// Get the window position from the viewport
			FIntPoint WindowPos = Viewport->ViewportToVirtualDesktopPixel(FIntPoint(0, 0));
			ViewportOrigin = FVector2D(WindowPos.X, WindowPos.Y);
		}

		// Convert absolute cursor position to viewport-relative position
		MouseX = CursorPos.X - ViewportOrigin.X;
		MouseY = CursorPos.Y - ViewportOrigin.Y;

		UE_LOG(LogTemp, Log, TEXT("GetWorldLocationUnderCursor: Using Slate cursor pos (%f, %f), viewport origin (%f, %f) -> viewport (%f, %f)"),
			CursorPos.X, CursorPos.Y, ViewportOrigin.X, ViewportOrigin.Y, MouseX, MouseY);
	}

	FVector WorldLocation, WorldDirection;
	if (!PC->DeprojectScreenPositionToWorld(MouseX, MouseY, WorldLocation, WorldDirection))
	{
		UE_LOG(LogTemp, Warning, TEXT("GetWorldLocationUnderCursor: Could not deproject screen position (%f, %f)"), MouseX, MouseY);
		return false;
	}

	UE_LOG(LogTemp, Log, TEXT("GetWorldLocationUnderCursor: Trace from %s direction %s"), *WorldLocation.ToString(), *WorldDirection.ToString());

	// Perform line trace - use a very long distance
	FVector TraceStart = WorldLocation;
	FVector TraceEnd = WorldLocation + (WorldDirection * 1000000.0f); // 10km trace

	FCollisionQueryParams QueryParams;
	QueryParams.bTraceComplex = true; // Required for Cesium tiles
	QueryParams.bReturnPhysicalMaterial = false;

	// Ignore the player pawn so we trace through it
	if (APawn* PlayerPawn = PC->GetPawn())
	{
		QueryParams.AddIgnoredActor(PlayerPawn);
	}

	// Trace against all object types
	if (World->LineTraceSingleByChannel(HitResult, TraceStart, TraceEnd, ECC_Visibility, QueryParams))
	{
		OutLocation = HitResult.Location;
		OutNormal = HitResult.Normal;
		UE_LOG(LogTemp, Log, TEXT("GetWorldLocationUnderCursor: Hit %s at %s"), *HitResult.GetActor()->GetName(), *OutLocation.ToString());
		return true;
	}

	// Try with WorldStatic channel
	if (World->LineTraceSingleByChannel(HitResult, TraceStart, TraceEnd, ECC_WorldStatic, QueryParams))
	{
		OutLocation = HitResult.Location;
		OutNormal = HitResult.Normal;
		UE_LOG(LogTemp, Log, TEXT("GetWorldLocationUnderCursor: Hit WorldStatic %s at %s"),
			HitResult.GetActor() ? *HitResult.GetActor()->GetName() : TEXT("Unknown"), *OutLocation.ToString());
		return true;
	}

	// Try with object type query (hits static and dynamic world geometry, but not pawns)
	FCollisionObjectQueryParams ObjectQueryParams;
	ObjectQueryParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectQueryParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	ObjectQueryParams.AddObjectTypesToQuery(ECC_PhysicsBody);
	ObjectQueryParams.AddObjectTypesToQuery(ECC_Destructible);

	if (World->LineTraceSingleByObjectType(HitResult, TraceStart, TraceEnd, ObjectQueryParams, QueryParams))
	{
		OutLocation = HitResult.Location;
		OutNormal = HitResult.Normal;
		UE_LOG(LogTemp, Log, TEXT("GetWorldLocationUnderCursor: Hit by ObjectType %s at %s"),
			HitResult.GetActor() ? *HitResult.GetActor()->GetName() : TEXT("Unknown"), *OutLocation.ToString());
		return true;
	}

	// Try custom game trace channels (Cesium may use these)
	for (int32 ChannelIdx = 0; ChannelIdx < 18; ++ChannelIdx)
	{
		ECollisionChannel Channel = static_cast<ECollisionChannel>(ECC_GameTraceChannel1 + ChannelIdx);
		if (World->LineTraceSingleByChannel(HitResult, TraceStart, TraceEnd, Channel, QueryParams))
		{
			OutLocation = HitResult.Location;
			OutNormal = HitResult.Normal;
			UE_LOG(LogTemp, Log, TEXT("GetWorldLocationUnderCursor: Hit on GameTraceChannel%d: %s at %s"),
				ChannelIdx + 1,
				HitResult.GetActor() ? *HitResult.GetActor()->GetName() : TEXT("Unknown"),
				*OutLocation.ToString());
			return true;
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("GetWorldLocationUnderCursor: Line trace found no hit on any channel. Make sure Cesium tileset has 'Create Physics Meshes' enabled."));
	return false;
}

bool UTwinCreationHandler::HandleSlateDragDrop(UObject* WorldContext)
{
	if (!FSlateApplication::IsInitialized())
	{
		return false;
	}

	FSlateApplication& SlateApp = FSlateApplication::Get();

	// Check if there's an active drag-drop operation
	TSharedPtr<FDragDropOperation> DragDropOp = SlateApp.GetDragDroppingContent();
	if (!DragDropOp.IsValid())
	{
		return false;
	}

	// Check if it's our model drag operation
	TSharedPtr<FModelDragDropOp> ModelDragOp = StaticCastSharedPtr<FModelDragDropOp>(DragDropOp);
	if (!ModelDragOp.IsValid())
	{
		return false;
	}

	// Try to get the world location under cursor
	FVector WorldLocation;
	FVector WorldNormal;
	if (!GetWorldLocationUnderCursor(WorldContext, WorldLocation, WorldNormal))
	{
		UE_LOG(LogTemp, Log, TEXT("TwinCreationHandler: No valid drop location found"));
		return false;
	}

	// Handle the drop
	ATwinActor* TempTwin = HandleModelDropOnViewport(
		WorldContext,
		ModelDragOp->ConnectionName,
		ModelDragOp->ModelData,
		WorldLocation);

	return TempTwin != nullptr;
}
