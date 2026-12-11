// Copyright 2026 Arvikasoft.

#include "TransactionTestHelper.h"
#include "ToolsFrameworkSubsystem.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"

#define LOCTEXT_NAMESPACE "TransactionTestHelper"

void UTransactionTestHelper::Initialize(UObject* WorldContext)
{
	if (WorldContext)
	{
		CachedWorld = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::LogAndReturnNull);
		UE_LOG(LogTemp, Log, TEXT("[TransactionTestHelper] Initialized with world: %s"),
			CachedWorld ? *CachedWorld->GetName() : TEXT("None"));
	}
}

bool UTransactionTestHelper::RegisterTestTools()
{
	UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsSubsystem();
	if (!ToolsSubsystem)
	{
		UE_LOG(LogTemp, Error, TEXT("[TransactionTestHelper] No ToolsFrameworkSubsystem found"));
		return false;
	}

	// bool bSuccess = ToolsSubsystem->RegisterMoveObjectTool();  // Temporarily commented out
	// UE_LOG(LogTemp, Log, TEXT("[TransactionTestHelper] RegisterTestTools result: %s"), bSuccess ? TEXT("Success") : TEXT("Failed"));
	// return bSuccess;

	// Temporarily return true since MoveObjectTool is commented out
	UE_LOG(LogTemp, Log, TEXT("[TransactionTestHelper] RegisterTestTools: MoveObjectTool temporarily disabled"));
	return true;
}

bool UTransactionTestHelper::StartMoveObjectTool()
{
	UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsSubsystem();
	if (!ToolsSubsystem)
	{
		UE_LOG(LogTemp, Error, TEXT("[TransactionTestHelper] No ToolsFrameworkSubsystem found"));
		return false;
	}

	UInteractiveTool* Tool = ToolsSubsystem->BeginToolByName(TEXT("MoveObject"));
	bool bSuccess = Tool != nullptr;

	UE_LOG(LogTemp, Log, TEXT("[TransactionTestHelper] StartMoveObjectTool result: %s"),
		bSuccess ? TEXT("Success") : TEXT("Failed"));
	return bSuccess;
}

bool UTransactionTestHelper::CanUndo() const
{
	UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsSubsystem();
	return ToolsSubsystem ? ToolsSubsystem->CanUndo() : false;
}

bool UTransactionTestHelper::CanRedo() const
{
	UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsSubsystem();
	return ToolsSubsystem ? ToolsSubsystem->CanRedo() : false;
}

void UTransactionTestHelper::Undo()
{
	UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsSubsystem();
	if (ToolsSubsystem)
	{
		ToolsSubsystem->Undo();
		UE_LOG(LogTemp, Log, TEXT("[TransactionTestHelper] Undo performed"));
	}
}

void UTransactionTestHelper::Redo()
{
	UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsSubsystem();
	if (ToolsSubsystem)
	{
		ToolsSubsystem->Redo();
		UE_LOG(LogTemp, Log, TEXT("[TransactionTestHelper] Redo performed"));
	}
}

FText UTransactionTestHelper::GetUndoDescription() const
{
	UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsSubsystem();
	return ToolsSubsystem ? ToolsSubsystem->GetUndoDescription() : FText::GetEmpty();
}

FText UTransactionTestHelper::GetRedoDescription() const
{
	UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsSubsystem();
	return ToolsSubsystem ? ToolsSubsystem->GetRedoDescription() : FText::GetEmpty();
}

void UTransactionTestHelper::ClearHistory()
{
	UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsSubsystem();
	if (ToolsSubsystem)
	{
		ToolsSubsystem->ClearHistory();
		UE_LOG(LogTemp, Log, TEXT("[TransactionTestHelper] History cleared"));
	}
}

AActor* UTransactionTestHelper::CreateTestObject()
{
	if (!CachedWorld)
	{
		UE_LOG(LogTemp, Error, TEXT("[TransactionTestHelper] No cached world"));
		return nullptr;
	}

	// Create a test static mesh actor
	FActorSpawnParameters SpawnParams;
	SpawnParams.Name = FName(TEXT("TransactionTestActor"));

	AActor* TestActor = CachedWorld->SpawnActor<AActor>(
		FVector(0, 0, 100),
		FRotator::ZeroRotator,
		SpawnParams
	);

	if (TestActor)
	{
		UE_LOG(LogTemp, Log, TEXT("[TransactionTestHelper] Created test actor: %s"), *TestActor->GetName());
	}

	return TestActor;
}

FString UTransactionTestHelper::GetStatusInfo() const
{
	UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsSubsystem();
	if (!ToolsSubsystem)
	{
		return TEXT("No ToolsFrameworkSubsystem");
	}

	FString Status = FString::Printf(TEXT("Tools Framework Status:\n"));
	Status += FString::Printf(TEXT("Can Undo: %s\n"), CanUndo() ? TEXT("Yes") : TEXT("No"));
	Status += FString::Printf(TEXT("Can Redo: %s\n"), CanRedo() ? TEXT("Yes") : TEXT("No"));

	FText UndoDesc = GetUndoDescription();
	FText RedoDesc = GetRedoDescription();

	if (!UndoDesc.IsEmpty())
	{
		Status += FString::Printf(TEXT("Undo: %s\n"), *UndoDesc.ToString());
	}

	if (!RedoDesc.IsEmpty())
	{
		Status += FString::Printf(TEXT("Redo: %s\n"), *RedoDesc.ToString());
	}

	Status += FString::Printf(TEXT("Active Tool: %s"),
		ToolsSubsystem->HaveActiveTool() ? TEXT("Yes") : TEXT("No"));

	return Status;
}

UToolsFrameworkSubsystem* UTransactionTestHelper::GetToolsSubsystem() const
{
	if (!CachedWorld)
	{
		return nullptr;
	}

	return UToolsFrameworkSubsystem::GetForWorld(CachedWorld);
}

void UTransactionTestWidget::InitializeWidget(UObject* WorldContext)
{
	if (!TestHelper)
	{
		TestHelper = NewObject<UTransactionTestHelper>(this);
	}

	if (TestHelper)
	{
		TestHelper->Initialize(WorldContext);
	}
}

#undef LOCTEXT_NAMESPACE