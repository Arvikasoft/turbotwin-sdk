// Copyright 2026 Arvikasoft.


#include "Widgets/TwinIconWidget.h"
#include "STDBFunctionLibrary.h"
#include "Handlers/LogHandler.h"
#include "TurboTwinInterface.h"
#include "Tools/TwinInteractionInterface.h"
#include "TurboTwinToolsFrameworkSubsystem.h"
#include "ToolsFrameworkSubsystem.h"


void UTwinIconWidget::NativeConstruct()
{
	IsSelected = false;

	// Only set default if TwinName wasn't already set by SetTwinRef() before NativeConstruct
	if (TwinName.IsEmpty())
	{
		TwinName = FText::FromString(TEXT("Twin name not available"));
	}
	IconButton = (UButton*)GetWidgetFromName(TEXT("Icon_Button"));
	if (IconButton != nullptr) {
		//UE_LOG(LogTemp, Warning, TEXT("TwinIconWidget: Icon_Button FOUND - binding OnClicked"));
		IconButton->OnClicked.AddDynamic(this, &UTwinIconWidget::OnTwinClicked);
	}
	else {
		UE_LOG(LogTemp, Error, TEXT("TwinIconWidget: Icon_Button NOT FOUND!"));
	}
}

void UTwinIconWidget::NativeDestruct()
{
	if (IconButton)
	{
		IconButton->OnClicked.RemoveDynamic(this, &UTwinIconWidget::OnTwinClicked);
	}

	Super::NativeDestruct();
}

FReply UTwinIconWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	UE_LOG(LogTemp, Warning, TEXT("TwinIconWidget::NativeOnMouseButtonDown CALLED - Button: %s"), *InMouseEvent.GetEffectingButton().ToString());

	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		UE_LOG(LogTemp, Warning, TEXT("TwinIconWidget: Right mouse button detected!"));
		OnIconRightClicked();
		if (!ParentTwinActor || !IsValid(ParentTwinActor))
		{
			UE_LOG(LogTemp, Warning, TEXT("TwinIconWidget: Invalid ParentTwinActor"));
			return FReply::Unhandled();
		}

		UE_LOG(LogTemp, Warning, TEXT("TwinIconWidget: ParentTwinActor is valid: %s"), *ParentTwinActor->GetName());

		// Get the world from the parent actor (NOT from the widget!)
		UWorld* ActorWorld = ParentTwinActor->GetWorld();
		if (!ActorWorld)
		{
			UE_LOG(LogTemp, Warning, TEXT("TwinIconWidget: ParentTwinActor has no world"));
			return FReply::Unhandled();
		}

		UE_LOG(LogTemp, Warning, TEXT("TwinIconWidget: World found: %s"), *ActorWorld->GetName());

		// Get the ToolsFrameworkSubsystem for THIS specific world
		UToolsFrameworkSubsystem* ToolsSubsystem = UToolsFrameworkSubsystem::GetForWorld(ActorWorld);
		if (!ToolsSubsystem)
		{
			UE_LOG(LogTemp, Warning, TEXT("TwinIconWidget: No ToolsFrameworkSubsystem found for world %s"),
				*ActorWorld->GetName());
			return FReply::Unhandled();
		}

		UE_LOG(LogTemp, Warning, TEXT("TwinIconWidget: ToolsSubsystem found"));

		// Get the active tool from the subsystem (this ensures we get the correct tool instance)
		UInteractiveTool* ActiveTool = ToolsSubsystem->GetActiveTool();
		if (!ActiveTool)
		{
			UE_LOG(LogTemp, Warning, TEXT("TwinIconWidget: No active tool in world %s"),
				*ActorWorld->GetName());
			return FReply::Unhandled();
		}

		UE_LOG(LogTemp, Warning, TEXT("TwinIconWidget: Active tool found: %s"), *ActiveTool->GetClass()->GetName());

		// Check if the active tool implements ITwinInteractionInterface
		ITwinInteractionInterface* TwinInteractionTool = Cast<ITwinInteractionInterface>(ActiveTool);
		if (TwinInteractionTool)
		{
			UE_LOG(LogTemp, Warning, TEXT("TwinIconWidget: Calling TwinIconRightClicked on tool"));
			TwinInteractionTool->TwinIconRightClicked(ParentTwinActor);
			return FReply::Handled();
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("TwinIconWidget: Active tool doesn't implement ITwinInteractionInterface"));
		}
	}
	return FReply::Unhandled();
}

void UTwinIconWidget::OnTwinClicked()
{
	UE_LOG(LogTemp, Warning, TEXT("=== TwinIconWidget::OnTwinClicked CALLED (base class handler) === TwinId: %s"), *TwinRef.TwinId);
	Handlers::LogHandler::AddMessageToLog("Twin " + TwinRef.TwinId + " clicked.", ELogMessageType::Default);

	auto Interface = Cast<ITurboTwinInterface>(ParentTwinActor);
	if (Interface)
	{
		Interface->Execute_OnTwinSelected(ParentTwinActor, TwinRef.TwinId);
	}
}

void UTwinIconWidget::SetTwinRef(const FTTcDigitalTwinType& Twin)
{
	TwinRef = Twin;
	if (!Twin.TwinId.IsEmpty())
	{
		// Resolved display name (configured property -> displayName -> name),
		// twin id fallback — same rule as every other label path.
		const FString DisplayName = USTDBFunctionLibrary::GetTwinDisplayName(Twin.TwinId);
		TwinName = FText::FromString(DisplayName.IsEmpty() ? Twin.TwinId : DisplayName);
	}
	OnTwinNameFetched.Broadcast(TwinName);
}

void UTwinIconWidget::ButtonClicked(bool bSelected)
{
	UE_LOG(LogTemp, Verbose, TEXT("=== TwinIconWidget::ButtonClicked CALLED === bSelected: %s"), bSelected ? TEXT("true") : TEXT("false"));

	if (!ParentTwinActor)
	{
		UE_LOG(LogTemp, Error, TEXT("ButtonClicked: ParentTwinActor is NULL"));
		return;
	}

	if (!IsValid(ParentTwinActor))
	{
		UE_LOG(LogTemp, Error, TEXT("ButtonClicked: ParentTwinActor is INVALID (pending kill?)"));
		return;
	}

	UE_LOG(LogTemp, Verbose, TEXT("ButtonClicked: ParentTwinActor is valid: %s"), *ParentTwinActor->GetName());

	// Get the world from the parent actor (NOT from the widget!)
	UWorld* ActorWorld = ParentTwinActor->GetWorld();
	if (!ActorWorld)
	{
		UE_LOG(LogTemp, Error, TEXT("ButtonClicked: ParentTwinActor has no world"));
		return;
	}

	UE_LOG(LogTemp, Verbose, TEXT("ButtonClicked: World found: %s"), *ActorWorld->GetName());

	// Get the ToolsFrameworkSubsystem for THIS specific world
	UToolsFrameworkSubsystem* ToolsSubsystem = UToolsFrameworkSubsystem::GetForWorld(ActorWorld);
	if (!ToolsSubsystem)
	{
		UE_LOG(LogTemp, Error, TEXT("ButtonClicked: No ToolsFrameworkSubsystem found for world %s"),
			*ActorWorld->GetName());
		return;
	}

	UE_LOG(LogTemp, Verbose, TEXT("ButtonClicked: ToolsSubsystem found"));

	// Get the active tool from the subsystem (this ensures we get the correct tool instance)
	UInteractiveTool* ActiveTool = ToolsSubsystem->GetActiveTool();
	if (!ActiveTool)
	{
		UE_LOG(LogTemp, Error, TEXT("ButtonClicked: No active tool in world %s"),
			*ActorWorld->GetName());
		return;
	}

	UE_LOG(LogTemp, Verbose, TEXT("ButtonClicked: ActiveTool found: %s"), *ActiveTool->GetClass()->GetName());

	// Check if the active tool implements ITwinInteractionInterface
	ITwinInteractionInterface* TwinInteractionTool = Cast<ITwinInteractionInterface>(ActiveTool);
	if (TwinInteractionTool)
	{
		UE_LOG(LogTemp, Verbose, TEXT("ButtonClicked: SUCCESS - Calling TwinIconClicked on tool"));
		TwinInteractionTool->TwinIconClicked(ParentTwinActor, bSelected);
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("ButtonClicked: Active tool %s doesn't implement ITwinInteractionInterface"),
			*ActiveTool->GetClass()->GetName());
	}
}