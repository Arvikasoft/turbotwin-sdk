// Copyright 2026 Arvikasoft.

#include "Tools/AddRelationshipTool.h"
#include "TwinActor.h"
#include "Actors/TTwinActor.h"
#include "Interfaces/BlueprintConvertedInterfaces.h"
#include "System/ScriptableUtilityLib.h"
#include "STDBConnectionManager.h"
#include "TurboTwinToolsFrameworkSubsystem.h"
#include "TurboTwinSubsystem.h"
#include "Helpers/DtdlHelperFunctionLibrary.h"
#include "Handlers/LogHandler.h"
#include "Behaviors/ScriptableToolBehaviorDelegates.h"
#include "InteractiveToolManager.h"
#include "ToolContextInterfaces.h"
#include "Components/WidgetComponent.h"
#include "UI/Widgets/DefaultIconWidget.h"
#include "Drawing/PreviewGeometryActor.h"
#include "Engine/World.h"

void UAddRelationshipTool::Setup()
{
	Super::Setup();

	// Register single click behavior for mesh raycasting (same pattern as TwinInteractionTool)
	FTestIfHitByClickDelegate SingleClickHitDelegate;
	SingleClickHitDelegate.BindDynamic(this, &UAddRelationshipTool::TestSingleClickHit);

	FOnHitByClickDelegate SingleClickDelegate;
	SingleClickDelegate.BindDynamic(this, &UAddRelationshipTool::OnSingleClick);

	FMouseBehaviorModiferCheckDelegate ModifierCheckDelegate;
	ModifierCheckDelegate.BindDynamic(this, &UAddRelationshipTool::CheckModifiers);

	AddSingleClickBehavior(SingleClickHitDelegate, SingleClickDelegate, ModifierCheckDelegate, 100,
		EScriptableToolMouseButton::LeftButton, true);
}

void UAddRelationshipTool::Shutdown(EToolShutdownType ShutdownType)
{
	// Only unbind if we're not waiting — if we ARE waiting, the callback hasn't fired
	// and we need it to still fire (tool object persists until GC).
	// When bWaitingForCallback is true and Shutdown is called (from the callback's
	// EndContextualTool), the delegate has already fired so unbinding is unnecessary.
	if (!bWaitingForCallback && CachedConnection && CachedConnection->Reducers)
	{
		CachedConnection->Reducers->OnAddRelationship.RemoveDynamic(this, &UAddRelationshipTool::OnAddRelationshipCallback);
	}
	CachedConnection = nullptr;

	RestoreAllTwinVisuals();

	DragStartActor = nullptr;
	PendingTargetActor.Reset();
	SelectedRelationshipName.Empty();
	SelectedTargetDtmi.Empty();

	Super::Shutdown(ShutdownType);
}

void UAddRelationshipTool::BeginDestroy()
{
	// See UTwinSelectionToolBase::BeginDestroy — Live Coding GCs old instances
	// without calling Shutdown(), tripping UPreviewGeometry's destructor ensure.
	if (ToolDrawableGeometry && ToolDrawableGeometry->ParentActor)
	{
		ToolDrawableGeometry->Disconnect();
	}

	Super::BeginDestroy();
}

// ============================================
// ITwinInteractionInterface
// ============================================

void UAddRelationshipTool::TwinIconClicked(AActor* TwinActorRef, bool bSelected)
{
	ATTwinActor* ClickedTwin = Cast<ATTwinActor>(TwinActorRef);
	if (!ClickedTwin || !DragStartActor || ClickedTwin == DragStartActor)
	{
		return;
	}

	ATwinActor* ClickedAsTwinActor = Cast<ATwinActor>(ClickedTwin);
	if (!IsTwinValidTarget(ClickedAsTwinActor))
	{
		return;
	}

	// Cache target for callback — callback only receives string IDs, not the actor pointer
	PendingTargetActor = ClickedTwin;

	// Fire reducer — completion moves to OnAddRelationshipCallback
	CreateRelationship(DragStartActor->GetTwinId(), ClickedTwin->GetTwinId(), SelectedRelationshipName);
	bWaitingForCallback = true;
}

void UAddRelationshipTool::TwinIconRightClicked(AActor* TwinActorRef)
{
	// Don't cancel while Spacetime call is in-flight
	if (bWaitingForCallback)
	{
		return;
	}

	// Right-click cancels the tool
	if (UTurboTwinToolsFrameworkSubsystem* ToolsSubsystem = GetWorld()->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
	{
		ToolsSubsystem->EndContextualTool(EToolShutdownType::Cancel);
	}
}

bool UAddRelationshipTool::ShouldDisableClusterItem(ATwinActor* TwinActor) const
{
	if (!bTargetFilteringActive)
	{
		return false;
	}
	return !IsTwinValidTarget(TwinActor);
}

// ============================================
// Spacetime
// ============================================

void UAddRelationshipTool::OnAddRelationshipCallback(
	const FTTcReducerEventContext& Context,
	const FString& SourceTwinId,
	const FString& TargetTwinId,
	const FString& RelationshipName,
	const TArray<FTTcRelationshipPropertyValueDataType>& Properties)
{
	if (Context.Event.Status.IsCommitted())
	{
		UE_LOG(LogTemp, Log, TEXT("[AddRelationshipTool] SUCCESS - Relationship created: %s -> %s (%s)"), *SourceTwinId, *TargetTwinId, *RelationshipName);

		// Log success to ULogWidget
		Handlers::LogHandler::AddMessageToLog(
			FString::Printf(TEXT("Relationship added: %s -> %s (%s)"), *SourceTwinId, *TargetTwinId, *RelationshipName),
			ELogMessageType::Success);

		// Show relationship lines on source twin
		if (DragStartActor)
		{
			Cast<ATwinActor>(DragStartActor)->VisualizeRelationships(false);
		}

		// Broadcast CompleteAddRelationship to all BI_ScriptableCommunicationInterface implementors
		ATTwinActor* TargetTTwin = PendingTargetActor.Get();
		if (DragStartActor && TargetTTwin)
		{
			TArray<AActor*> InterfaceActors;
			TArray<UUserWidget*> InterfaceWidgets;
			UScriptableUtilityLib::GetInterfaceWidgetsAndActors(
				this,
				UBIScriptableCommunicationInterface::StaticClass(),
				true,
				InterfaceActors,
				InterfaceWidgets
			);

			for (UUserWidget* Widget : InterfaceWidgets)
			{
				if (Widget->GetClass()->ImplementsInterface(UBIScriptableCommunicationInterface::StaticClass()))
				{
					IBIScriptableCommunicationInterface::Execute_CompleteAddRelationship(Widget, DragStartActor, TargetTTwin);
				}
			}

			for (AActor* Actor : InterfaceActors)
			{
				if (Actor->GetClass()->ImplementsInterface(UBIScriptableCommunicationInterface::StaticClass()))
				{
					IBIScriptableCommunicationInterface::Execute_CompleteAddRelationship(Actor, DragStartActor, TargetTTwin);
				}
			}
		}
	}
	else if (Context.Event.Status.IsFailed())
	{
		FString Error = Context.Event.Status.GetAsFailed();
		UE_LOG(LogTemp, Error, TEXT("[AddRelationshipTool] FAILED - AddRelationship %s -> %s (%s): %s"), *SourceTwinId, *TargetTwinId, *RelationshipName, *Error);

		Handlers::LogHandler::AddMessageToLog(
			FString::Printf(TEXT("Failed to add relationship %s -> %s: %s"), *SourceTwinId, *TargetTwinId, *Error),
			ELogMessageType::Error);
	}
	else if (Context.Event.Status.IsOutOfEnergy())
	{
		UE_LOG(LogTemp, Error, TEXT("[AddRelationshipTool] OUT OF ENERGY - AddRelationship %s -> %s (%s)"), *SourceTwinId, *TargetTwinId, *RelationshipName);

		Handlers::LogHandler::AddMessageToLog(
			FString::Printf(TEXT("Out of energy adding relationship %s -> %s"), *SourceTwinId, *TargetTwinId),
			ELogMessageType::Error);
	}

	// End the tool now that callback has fired
	bWaitingForCallback = false;
	if (UWorld* World = GetWorld())
	{
		if (UTurboTwinToolsFrameworkSubsystem* ToolsSubsystem = World->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
		{
			ToolsSubsystem->EndContextualTool(EToolShutdownType::Cancel);
		}
	}
}

void UAddRelationshipTool::CreateRelationship(const FString& SourceId, const FString& TargetId, const FString& InRelationshipName)
{
	if (USTDBConnectionManager* ConnectionManager = GEngine->GetEngineSubsystem<USTDBConnectionManager>())
	{
		FString ConnName = DragStartActor ? DragStartActor->GetConnectionName() : FString();
		if (UTTcDbConnection* CoreConnection = ConnectionManager->GetCoreConnection(ConnName))
		{
			// Store connection for cleanup in Shutdown
			CachedConnection = CoreConnection;

			// Bind the reducer callback so we can see success/failure
			CoreConnection->Reducers->OnAddRelationship.AddDynamic(this, &UAddRelationshipTool::OnAddRelationshipCallback);

			UE_LOG(LogTemp, Log, TEXT("[AddRelationshipTool] Calling AddRelationship: %s -> %s (%s)"), *SourceId, *TargetId, *InRelationshipName);
			CoreConnection->Reducers->AddRelationship(SourceId, TargetId, InRelationshipName, {});
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("[AddRelationshipTool] Failed to get CoreConnection for: %s"), *ConnName);
		}
	}
}

// ============================================
// Mesh Click Input Behavior
// ============================================

FInputRayHit UAddRelationshipTool::TestSingleClickHit(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton)
{
	FHitResult HitResult;
	AActor* HitActor = PerformTwinRaycast(ClickPos.WorldRay, HitResult);

	if (HitActor && Cast<ATwinActor>(HitActor))
	{
		return FInputRayHit(HitResult.Distance);
	}

	return FInputRayHit();
}

void UAddRelationshipTool::OnSingleClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton)
{
	if (MouseButton != EScriptableToolMouseButton::LeftButton)
	{
		return;
	}

	FHitResult HitResult;
	AActor* HitActor = PerformTwinRaycast(ClickPos.WorldRay, HitResult);

	if (HitActor)
	{
		// Route mesh click through the same path as icon click
		TwinIconClicked(HitActor, true);
	}
}

bool UAddRelationshipTool::CheckModifiers(const FInputDeviceState& InputDeviceState)
{
	// Always capture left clicks on twin meshes
	return true;
}

AActor* UAddRelationshipTool::PerformTwinRaycast(const FRay& WorldRay, FHitResult& OutHitResult)
{
	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (!World)
	{
		return nullptr;
	}

	FVector RayStart = WorldRay.Origin;
	FVector RayEnd = RayStart + (WorldRay.Direction * 100000.0f);

	FCollisionQueryParams QueryParams;
	QueryParams.bTraceComplex = false;

	bool bHit = World->LineTraceSingleByChannel(
		OutHitResult,
		RayStart,
		RayEnd,
		ECC_Visibility,
		QueryParams
	);

	if (bHit)
	{
		return OutHitResult.GetActor();
	}

	return nullptr;
}

// ============================================
// Icon-Based Detection
// ============================================

FVector UAddRelationshipTool::GetIconWorldLocation(const ATwinActor* TwinActor) const
{
	if (TwinActor && TwinActor->ActorUI)
	{
		return TwinActor->ActorUI->GetComponentLocation();
	}
	return TwinActor ? TwinActor->GetActorLocation() : FVector::ZeroVector;
}

// ============================================
// Target Filtering Implementation
// ============================================

void UAddRelationshipTool::ApplyTargetFilteringForSource()
{
	if (!DragStartActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("ApplyTargetFilteringForSource: DragStartActor is null — skipping filtering"));
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("ApplyTargetFilteringForSource: Source=%s, TargetDtmi='%s', RelName='%s'"),
		*DragStartActor->GetName(), *SelectedTargetDtmi, *SelectedRelationshipName);

	ApplyTargetFiltering();

	// Highlight the source twin's icon as selected
	if (DragStartActor && DragStartActor->ActorUI)
	{
		UDefaultIconWidget* SourceIcon = Cast<UDefaultIconWidget>(DragStartActor->ActorUI->GetUserWidgetObject());
		if (SourceIcon)
		{
			SourceIcon->OnSelectRequested.Broadcast(true);
		}
	}
}

bool UAddRelationshipTool::IsTwinValidTarget(const ATwinActor* TwinActor) const
{
	if (!TwinActor)
	{
		return false;
	}

	// Source twin is never a valid target
	if (TwinActor == DragStartActor)
	{
		return false;
	}

	// No target constraint - all twins are valid
	if (SelectedTargetDtmi.IsEmpty())
	{
		return true;
	}

	// Check if the twin's model is compatible with the required target DTMI
	FString TwinDtmi = TwinActor->GetModelId();
	if (TwinDtmi.IsEmpty())
	{
		return false;
	}

	return UDtdlHelperFunctionLibrary::IsModelCompatibleWith(TwinDtmi, SelectedTargetDtmi);
}

void UAddRelationshipTool::ApplyTargetFiltering()
{
	if (SelectedTargetDtmi.IsEmpty())
	{
		return;
	}

	UTurboTwinSubsystem* TurboTwinSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!TurboTwinSubsystem)
	{
		return;
	}

	TArray<ATwinActor*> AllTwins;
	TurboTwinSubsystem->GetAllTwinActorsInScene(AllTwins);

	for (ATwinActor* Twin : AllTwins)
	{
		if (!Twin || Twin == DragStartActor)
		{
			continue;
		}

		if (!IsTwinValidTarget(Twin))
		{
			SetTwinDisabledVisual(Twin, true);
			DisabledActors.Add(Twin);
		}
	}

	bTargetFilteringActive = true;
	UE_LOG(LogTemp, Log, TEXT("Target filtering applied: %d twins disabled (TargetDtmi: %s)"),
		DisabledActors.Num(), *SelectedTargetDtmi);
}

void UAddRelationshipTool::RestoreAllTwinVisuals()
{
	if (!bTargetFilteringActive)
	{
		return;
	}

	for (ATwinActor* Actor : DisabledActors)
	{
		if (Actor)
		{
			SetTwinDisabledVisual(Actor, false);
		}
	}

	DisabledActors.Empty();
	bTargetFilteringActive = false;

	// Deselect the source twin's icon
	if (DragStartActor && DragStartActor->ActorUI)
	{
		UDefaultIconWidget* SourceIcon = Cast<UDefaultIconWidget>(DragStartActor->ActorUI->GetUserWidgetObject());
		if (SourceIcon)
		{
			SourceIcon->OnSelectRequested.Broadcast(false);
		}
	}
}

void UAddRelationshipTool::SetTwinDisabledVisual(ATwinActor* TwinActor, bool bDisabled)
{
	if (!TwinActor || !TwinActor->ActorUI)
	{
		return;
	}

	UDefaultIconWidget* IconWidget = Cast<UDefaultIconWidget>(TwinActor->ActorUI->GetUserWidgetObject());
	if (IconWidget)
	{
		IconWidget->SetDisabledVisual(bDisabled);
	}
}
