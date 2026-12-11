// Copyright 2026 Arvikasoft.

#include "Tools/OverlayWidgetTool.h"

#include "Blueprint/UserWidget.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
//#include "Utility/ScriptableToolsUtilityLibrary.h"

void UOverlayWidgetTool::Setup()
{
	Super::Setup();

	FTestIfHitByClickDelegate HitTestDelegate;
	HitTestDelegate.BindUFunction(this, TEXT("HandleClickHitTest"));

	FOnHitByClickDelegate OnClickDelegate;
	OnClickDelegate.BindUFunction(this, TEXT("HandleClick"));

	AddSingleClickBehavior(
		HitTestDelegate,
		OnClickDelegate,
		FMouseBehaviorModiferCheckDelegate(),
		/*CapturePriority*/100,
		EScriptableToolMouseButton::LeftButton,
		/*bHitTestOnRelease*/true);
}

void UOverlayWidgetTool::Shutdown(EToolShutdownType ShutdownType)
{
	ClearOverlayWidget();

	Super::Shutdown(ShutdownType);
}

FInputRayHit UOverlayWidgetTool::HandleClickHitTest(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton) const
{
	// Always allow the click while the tool is active so the overlay can be toggled on demand.
	FInputRayHit Hit = UScriptableToolsUtilityLibrary::MakeInputRayHit(0.0, const_cast<UOverlayWidgetTool*>(this));
	Hit.bHit = true;
	return Hit;
}

void UOverlayWidgetTool::HandleClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton)
{
	if (!OverlayWidgetClass)
	{
		return;
	}

	EnsureOverlayWidget();

	if (OverlayWidgetInstance)
	{
		SetOverlayWidget(OverlayWidgetInstance, bMakeOverlayDraggable);
	}
}

void UOverlayWidgetTool::EnsureOverlayWidget()
{
	if (OverlayWidgetInstance || !OverlayWidgetClass)
	{
		return;
	}

	UWorld* World = GetToolWorld();
	if (!World)
	{
		return;
	}

#if WITH_EDITOR
	if (World->WorldType == EWorldType::Editor)
	{
		OverlayWidgetInstance = CreateWidget<UUserWidget>(World, OverlayWidgetClass);
	}
	else
	{
		APlayerController* PlayerController = World->GetFirstPlayerController();
		if (!PlayerController)
		{
			return;
		}

		OverlayWidgetInstance = CreateWidget<UUserWidget>(PlayerController, OverlayWidgetClass);
	}
#else
	APlayerController* PlayerController = World->GetFirstPlayerController();
	if (!PlayerController)
	{
		return;
	}

	OverlayWidgetInstance = CreateWidget<UUserWidget>(PlayerController, OverlayWidgetClass);
#endif

	
}

void UOverlayWidgetTool::ClearOverlayWidget()
{
	UScriptableInteractiveTool::ClearOverlayWidget();

	if (OverlayWidgetInstance)
	{
		OverlayWidgetInstance->RemoveFromParent();
		OverlayWidgetInstance = nullptr;
	}
}
