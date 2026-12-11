// Copyright 2026 Arvikasoft.

#include "ToolsFrameworkEdMode.h"

#include "ToolsFrameworkSubsystem.h"
#include "ToolsFrameworkRenderAPI.h"
#include "EditorModes.h"
#include "EditorModeManager.h"
#include "Modules/ModuleManager.h"

#include "LevelEditor.h"
#include "SLevelViewport.h"
#include "LevelEditorViewport.h" // TODO: Might not need this
#include "Utility/ScriptableToolContextObjects.h"
#include "ContextObjectStore.h"


const FEditorModeID UToolsFrameworkEdMode::EM_ToolsFrameworkMode(TEXT("EM_ToolsFrameworkMode"));

namespace
{
	TSharedPtr<SLevelViewport> GetActiveLevelViewport()
	{
		return FModuleManager::GetModuleChecked<FLevelEditorModule>("LevelEditor").GetFirstActiveLevelViewport();
	}
}

UToolsFrameworkEdMode::UToolsFrameworkEdMode()
{
	Info = FEditorModeInfo(
		EM_ToolsFrameworkMode,
		NSLOCTEXT("ToolsFrameworkEdMode", "DisplayName", "ToolsFramework"),
		FSlateIcon(),
		false, // Not visible in the toolbar - this is an internal bridge mode
		1000   // High priority to ensure we get input when active
	);
}



void UToolsFrameworkEdMode::Enter()
{
	UE_LOG(LogTemp, Log, TEXT("ToolsFrameworkEdMode::Enter()"));
	Super::Enter();

	UToolsFrameworkSubsystem* Subsystem = GetToolsFrameworkSubsystem();
	if (!Subsystem || !Subsystem->GetToolManager())
	{
		return;
	}

	// Recompiling a tool's Blueprint swaps its class out from under the running instance, so end that tool first.
	BlueprintPreCompileHandle = GEditor->OnBlueprintPreCompile().AddWeakLambda(Subsystem, [Subsystem](UBlueprint* Blueprint)
	{
		UInteractiveTool* Tool = Subsystem->GetActiveTool();
		if (Tool && Blueprint && Blueprint->GeneratedClass && Tool->IsA(Blueprint->GeneratedClass))
		{
			Subsystem->ShutdownActiveTool();
		}
	});

	UContextObjectStore* ContextStore = Subsystem->GetToolManager()->GetContextObjectStore();
	if (!ContextStore)
	{
		return;
	}

	// Scriptable tools find this in the context store to put widgets over the level viewport.
	UScriptableToolViewportWidgetAPI* WidgetAPI = NewObject<UScriptableToolViewportWidgetAPI>();
	WidgetAPI->Initialize(
		[](TSharedRef<SWidget> Widget)
		{
			if (TSharedPtr<SLevelViewport> Viewport = GetActiveLevelViewport())
			{
				Viewport->AddOverlayWidget(Widget);
			}
		},
		[](TSharedRef<SWidget> Widget)
		{
			if (TSharedPtr<SLevelViewport> Viewport = GetActiveLevelViewport())
			{
				Viewport->RemoveOverlayWidget(Widget);
			}
		});
	if (ensure(ContextStore->AddContextObject(WidgetAPI)))
	{
		ViewportWidgetAPI = WidgetAPI;
	}
}


void UToolsFrameworkEdMode::Exit()
{
	UE_LOG(LogTemp, Log, TEXT("ToolsFrameworkEdMode::Exit()"));

	if (GEditor)
	{
		GEditor->OnBlueprintPreCompile().Remove(BlueprintPreCompileHandle);
	}
	BlueprintPreCompileHandle.Reset();

	UToolsFrameworkSubsystem* Subsystem = GetToolsFrameworkSubsystem();
	UInteractiveToolManager* ToolManager = Subsystem ? Subsystem->GetToolManager() : nullptr;
	if (ToolManager)
	{
		Subsystem->ShutdownActiveTool();
	}

	if (UScriptableToolViewportWidgetAPI* WidgetAPI = ViewportWidgetAPI.Get())
	{
		WidgetAPI->Shutdown();
		if (ToolManager && ToolManager->GetContextObjectStore())
		{
			ToolManager->GetContextObjectStore()->RemoveContextObject(WidgetAPI);
		}
	}
	ViewportWidgetAPI.Reset();

	Super::Exit();
}

bool UToolsFrameworkEdMode::InputKey(FEditorViewportClient* ViewportClient, FViewport* Viewport, FKey Key, EInputEvent Event)
{
	bool bHandled = false;
	if (UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsFrameworkSubsystem())
	{
		if (ToolsSubsystem->HaveActiveTool())
		{
			bHandled = ToolsSubsystem->EditorInputKey(ViewportClient, Key, Event);
			if (bHandled)
			{
				UE_LOG(LogTemp, VeryVerbose, TEXT("ToolsFrameworkEdMode handled InputKey: %s"), *Key.ToString());
			}
		}
	}
	return bHandled ? true : Super::InputKey(ViewportClient, Viewport, Key, Event);
}

bool UToolsFrameworkEdMode::MouseMove(FEditorViewportClient* ViewportClient, FViewport* Viewport, int32 x, int32 y)
{
	bool bHandled = false;
	if (UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsFrameworkSubsystem())
	{
		if (ToolsSubsystem->HaveActiveTool())
		{
			bHandled = ToolsSubsystem->EditorMouseMove(ViewportClient, x, y);
		}
	}
	return bHandled ? true : Super::MouseMove(ViewportClient, Viewport, x, y);
}

bool UToolsFrameworkEdMode::CapturedMouseMove(FEditorViewportClient* InViewportClient, FViewport* InViewport, int32 InMouseX, int32 InMouseY)
{
	bool bHandled = false;
	if (UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsFrameworkSubsystem())
	{
		if (ToolsSubsystem->HaveActiveTool())
		{
			bHandled = ToolsSubsystem->EditorCapturedMouseMove(InViewportClient, InMouseX, InMouseY);
		}
	}
	return bHandled ? true : Super::CapturedMouseMove(InViewportClient, InViewport, InMouseX, InMouseY);
}

void UToolsFrameworkEdMode::Tick(FEditorViewportClient* ViewportClient, float DeltaTime)
{
	Super::Tick(ViewportClient, DeltaTime);
	
	// Update viewport state for any active tools
	if (IsToolActive())
	{
		if (UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsFrameworkSubsystem())
		{
			ToolsSubsystem->UpdateEditorViewportState(ViewportClient);
		}
	}
}

void UToolsFrameworkEdMode::Render(const FSceneView* View, FViewport* Viewport, FPrimitiveDrawInterface* PDI)
{
	Super::Render(View, Viewport, PDI);

	// Only render when we have active tools
	if (IsToolActive())
	{
		if (UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsFrameworkSubsystem())
		{
			// Forward rendering to the ToolsFramework subsystem
			ToolsSubsystem->RenderTools(View, Viewport, PDI);
		}
	}
}

void UToolsFrameworkEdMode::DrawHUD(FEditorViewportClient* ViewportClient, FViewport* Viewport, const FSceneView* View, FCanvas* Canvas)
{
	Super::DrawHUD(ViewportClient, Viewport, View, Canvas);

	// Only draw HUD when we have active tools
	if (IsToolActive())
	{
		if (UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsFrameworkSubsystem())
		{
			// Create a render API wrapper to pass to the subsystem
			FToolsFrameworkRenderImpl RenderContext(nullptr, View, ToolsSubsystem->GetEditorViewCameraState());

			// Forward HUD drawing to the ToolsFramework subsystem
			ToolsSubsystem->DrawHUDTools(Canvas, &RenderContext);
		}
	}
}

bool UToolsFrameworkEdMode::ShouldDrawWidget() const
{
	if (UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsFrameworkSubsystem())
	{
		if (ToolsSubsystem->HaveActiveTool() && ToolsSubsystem->IsCapturingMouse())
		{
			return false;
		}
	}

	return Super::ShouldDrawWidget();
}

UToolsFrameworkSubsystem* UToolsFrameworkEdMode::GetToolsFrameworkSubsystem() const
{
	if (UWorld* World = GetWorld())
	{
		return World->GetSubsystem<UToolsFrameworkSubsystem>();
	}
	return nullptr;
}

bool UToolsFrameworkEdMode::IsToolActive() const
{
	// Only intercept input when we have active tools in our ToolsFramework
	if (UToolsFrameworkSubsystem* ToolsSubsystem = GetToolsFrameworkSubsystem())
	{
		return ToolsSubsystem->HaveActiveTool();
	}
	return false;
}