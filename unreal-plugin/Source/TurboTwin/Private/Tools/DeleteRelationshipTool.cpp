// Copyright 2026 Arvikasoft.

#include "Tools/DeleteRelationshipTool.h"
#include "STDBConnectionManager.h"
#include "Helpers/STDBHelperUtilities.h"
#include "InteractiveToolManager.h"
#include "TurboTwinToolsFrameworkSubsystem.h"

#include "Drawing/PreviewGeometryActor.h"
#include "Engine/Engine.h"

void UDeleteRelationshipTool::Setup()
{
	Super::Setup();

	UE_LOG(LogTemp, Log, TEXT("DeleteRelationshipTool: Setup started"));
	UE_LOG(LogTemp, Log, TEXT("  SourceTwinId: %s"), *SourceTwinId);
	UE_LOG(LogTemp, Log, TEXT("  TargetTwinId: %s"), *TargetTwinId);

}

void UDeleteRelationshipTool::Shutdown(EToolShutdownType ShutdownType)
{
	UE_LOG(LogTemp, Log, TEXT("DeleteRelationshipTool: Shutdown"));

	if (CachedConnection && CachedConnection->Reducers)
	{
		CachedConnection->Reducers->OnDeleteRelationshipByTwins.RemoveDynamic(this, &UDeleteRelationshipTool::OnRelationshipDeletedByTwins);
		CachedConnection->Reducers->OnDeleteAllRelationshipsForTwin.RemoveDynamic(this, &UDeleteRelationshipTool::OnAllRelationshipsDeleted);
		CachedConnection = nullptr;
	}

	Super::Shutdown(ShutdownType);
}

void UDeleteRelationshipTool::BeginDestroy()
{
	// See UTwinSelectionToolBase::BeginDestroy — Live Coding GCs old instances
	// without calling Shutdown(), tripping UPreviewGeometry's destructor ensure.
	if (ToolDrawableGeometry && ToolDrawableGeometry->ParentActor)
	{
		ToolDrawableGeometry->Disconnect();
	}

	Super::BeginDestroy();
}


void UDeleteRelationshipTool::ExecuteDeletion(bool bDeleteAllRelationships)
{
	// Get world context
	UWorld* World = GetToolManager()->GetContextQueriesAPI()->GetCurrentEditingWorld();
	if (!World)
	{
		UE_LOG(LogTemp, Error, TEXT("DeleteRelationshipTool: No world context available"));
		return;
	}

	// Only execute in PIE/Game mode (runtime with Spacetime connection)
	if (World->WorldType != EWorldType::PIE && World->WorldType != EWorldType::Game)
	{
		UE_LOG(LogTemp, Warning, TEXT("DeleteRelationshipTool: Not in runtime mode (PIE/Game). Spacetime operations skipped."));
		// TODO: For editor mode, you might want to delete locally without Spacetime
		return;
	}

	// Get Spacetime connection using helper (auto-resolves to current connection)
	UTTcDbConnection* Connection = FSTDBHelperUtilities::GetCoreConnection(FString());
	if (!Connection)
	{
		UE_LOG(LogTemp, Error, TEXT("DeleteRelationshipTool: No Spacetime connection available"));
		return;
	}

	// Access reducers
	auto& Reducers = Connection->Reducers;
	if (!Reducers)
	{
		UE_LOG(LogTemp, Error, TEXT("DeleteRelationshipTool: Reducers not available"));
		return;
	}

	// Store connection for cleanup in Shutdown
	CachedConnection = Connection;

	// Execute appropriate reducer based on bDeleteAllRelationships flag
	if (bDeleteAllRelationships)
	{
		// Delete all relationships for the source twin
		if (SourceTwinId.IsEmpty())
		{
			UE_LOG(LogTemp, Error, TEXT("DeleteRelationshipTool: SourceTwinId is empty for DeleteAllRelationships"));
			return;
		}

		UE_LOG(LogTemp, Log, TEXT("DeleteRelationshipTool: Calling DeleteAllRelationshipsForTwin for TwinId: %s"), *SourceTwinId);

		// Bind callback
		Reducers->OnDeleteAllRelationshipsForTwin.AddDynamic(this, &UDeleteRelationshipTool::OnAllRelationshipsDeleted);

		// Call reducer
		Reducers->DeleteAllRelationshipsForTwin(SourceTwinId);
	}
	else
	{
		// Delete specific relationship between two twins
		if (SourceTwinId.IsEmpty() || TargetTwinId.IsEmpty())
		{
			UE_LOG(LogTemp, Error, TEXT("DeleteRelationshipTool: SourceTwinId or TargetTwinId is empty for DeleteRelationshipByTwins"));
			return;
		}

		UE_LOG(LogTemp, Log, TEXT("DeleteRelationshipTool: Calling DeleteRelationshipByTwins (Source: %s, Target: %s)"),
			*SourceTwinId, *TargetTwinId);

		// Bind callback
		Reducers->OnDeleteRelationshipByTwins.AddDynamic(this, &UDeleteRelationshipTool::OnRelationshipDeletedByTwins);

		// Call reducer
		Reducers->DeleteRelationshipByTwins(SourceTwinId, TargetTwinId, RelationshipName);
	}
}

void UDeleteRelationshipTool::OnRelationshipDeletedByTwins(
	const FTTcReducerEventContext& Context,
	const FString& SourceId,
	const FString& TargetId,
	const FString& InRelationshipName
	)
{
	if (Context.Event.Status.IsCommitted())
	{
		UE_LOG(LogTemp, Log, TEXT("[DeleteRelationshipTool] SUCCESS - Deleted relationship: %s -> %s (%s)"),
			*SourceId, *TargetId, *InRelationshipName);
	}
	else if (Context.Event.Status.IsFailed())
	{
		FString Error = Context.Event.Status.GetAsFailed();
		UE_LOG(LogTemp, Error, TEXT("[DeleteRelationshipTool] FAILED - DeleteRelationship %s -> %s (%s): %s"),
			*SourceId, *TargetId, *InRelationshipName, *Error);
	}
	else if (Context.Event.Status.IsOutOfEnergy())
	{
		UE_LOG(LogTemp, Error, TEXT("[DeleteRelationshipTool] OUT OF ENERGY - DeleteRelationship %s -> %s (%s)"),
			*SourceId, *TargetId, *InRelationshipName);
	}

	// Auto-shutdown the tool after operation completes
	GetToolManager()->DeactivateTool(EToolSide::Mouse, EToolShutdownType::Completed);
}

void UDeleteRelationshipTool::OnAllRelationshipsDeleted(
	const FTTcReducerEventContext& Context,
	const FString& TwinId)
{
	if (Context.Event.Status.IsCommitted())
	{
		UE_LOG(LogTemp, Log, TEXT("[DeleteRelationshipTool] SUCCESS - Deleted all relationships for: %s"), *TwinId);
	}
	else if (Context.Event.Status.IsFailed())
	{
		FString Error = Context.Event.Status.GetAsFailed();
		UE_LOG(LogTemp, Error, TEXT("[DeleteRelationshipTool] FAILED - DeleteAllRelationships for %s: %s"), *TwinId, *Error);
	}
	else if (Context.Event.Status.IsOutOfEnergy())
	{
		UE_LOG(LogTemp, Error, TEXT("[DeleteRelationshipTool] OUT OF ENERGY - DeleteAllRelationships for: %s"), *TwinId);
	}

	// Ending the tool to start the main tool again
	if (UTurboTwinToolsFrameworkSubsystem* ToolsSubsystem = GetWorld()->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>())
	{
		ToolsSubsystem->EndContextualTool(EToolShutdownType::Cancel);
	}
}
