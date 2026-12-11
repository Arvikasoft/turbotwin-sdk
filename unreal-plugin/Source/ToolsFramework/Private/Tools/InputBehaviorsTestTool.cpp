// Copyright 2026 Arvikasoft.

#include "Tools/InputBehaviorsTestTool.h"
#include "Engine/Engine.h"
#include "ToolContextInterfaces.h"
#include "InteractiveToolManager.h"
#include "Behaviors/ScriptableToolBehaviorDelegates.h"

void UInputBehaviorsTestTool::Setup()
{
	Super::Setup();

	UE_LOG(LogTemp, Warning, TEXT("InputBehaviorsTestTool::Setup() - Initializing comprehensive Input Behaviors test tool"));

	// 1. Setup Single Click Behavior (Left Mouse Button)
	FTestIfHitByClickDelegate SingleClickHitDelegate;
	SingleClickHitDelegate.BindDynamic(this, &UInputBehaviorsTestTool::TestSingleClickHit);

	FOnHitByClickDelegate SingleClickDelegate;
	SingleClickDelegate.BindDynamic(this, &UInputBehaviorsTestTool::OnSingleClick);

	FMouseBehaviorModiferCheckDelegate ModifierCheckDelegate;
	ModifierCheckDelegate.BindDynamic(this, &UInputBehaviorsTestTool::CheckModifiers);

	AddSingleClickBehavior(SingleClickHitDelegate, SingleClickDelegate, ModifierCheckDelegate, 100,
		EScriptableToolMouseButton::LeftButton, true);

	UE_LOG(LogTemp, Log, TEXT("InputBehaviorsTestTool::Setup() - Added Single Click Behavior"));

	// 2. Setup Double Click Behavior (Right Mouse Button)
	FTestIfHitByClickDelegate DoubleClickHitDelegate;
	DoubleClickHitDelegate.BindDynamic(this, &UInputBehaviorsTestTool::TestDoubleClickHit);

	FOnHitByClickDelegate DoubleClickDelegate;
	DoubleClickDelegate.BindDynamic(this, &UInputBehaviorsTestTool::OnDoubleClick);

	AddDoubleClickBehavior(DoubleClickHitDelegate, DoubleClickDelegate, ModifierCheckDelegate, 90,
		EScriptableToolMouseButton::RightButton, true);

	UE_LOG(LogTemp, Log, TEXT("InputBehaviorsTestTool::Setup() - Added Double Click Behavior"));

	// 3. Setup Click Drag Behavior (Middle Mouse Button)
	FTestCanBeginClickDragSequenceDelegate CanBeginDragDelegate;
	CanBeginDragDelegate.BindDynamic(this, &UInputBehaviorsTestTool::TestCanBeginDrag);

	FOnClickPressDelegate OnDragPressDelegate;
	OnDragPressDelegate.BindDynamic(this, &UInputBehaviorsTestTool::OnDragPress);

	FOnClickDragDelegate OnDragDelegate;
	OnDragDelegate.BindDynamic(this, &UInputBehaviorsTestTool::OnDrag);

	FOnClickReleaseDelegate OnDragReleaseDelegate;
	OnDragReleaseDelegate.BindDynamic(this, &UInputBehaviorsTestTool::OnDragRelease);

	FOnTerminateDragSequenceDelegate OnDragTerminateDelegate;
	OnDragTerminateDelegate.BindDynamic(this, &UInputBehaviorsTestTool::OnDragTerminate);

	AddClickDragBehavior(CanBeginDragDelegate, OnDragPressDelegate, OnDragDelegate, OnDragReleaseDelegate,
		OnDragTerminateDelegate, ModifierCheckDelegate, 80, EScriptableToolMouseButton::MiddleButton, false);

	UE_LOG(LogTemp, Log, TEXT("InputBehaviorsTestTool::Setup() - Added Click Drag Behavior"));

	// 4. Setup Mouse Wheel Behavior
	FTestShouldRespondToMouseWheelDelegate MouseWheelHitDelegate;
	MouseWheelHitDelegate.BindDynamic(this, &UInputBehaviorsTestTool::TestMouseWheelHit);

	FOnMouseWheelScrollUpDelegate MouseWheelUpDelegate;
	MouseWheelUpDelegate.BindDynamic(this, &UInputBehaviorsTestTool::OnMouseWheelUp);

	FOnMouseWheelScrollDownDelegate MouseWheelDownDelegate;
	MouseWheelDownDelegate.BindDynamic(this, &UInputBehaviorsTestTool::OnMouseWheelDown);

	AddMouseWheelBehavior(MouseWheelHitDelegate, MouseWheelUpDelegate, MouseWheelDownDelegate,
		ModifierCheckDelegate, 70);

	UE_LOG(LogTemp, Log, TEXT("InputBehaviorsTestTool::Setup() - Added Mouse Wheel Behavior"));

	// 5. Setup Mouse Hover Behavior
	FBeginHoverSequenceHitTestDelegate BeginHoverDelegate;
	BeginHoverDelegate.BindDynamic(this, &UInputBehaviorsTestTool::TestBeginHover);

	FOnBeginHoverDelegate OnBeginHoverDelegate;
	OnBeginHoverDelegate.BindDynamic(this, &UInputBehaviorsTestTool::OnHoverBegin);

	FOnUpdateHoverDelegate OnUpdateHoverDelegate;
	OnUpdateHoverDelegate.BindDynamic(this, &UInputBehaviorsTestTool::OnHoverUpdate);

	FOnEndHoverDelegate OnEndHoverDelegate;
	OnEndHoverDelegate.BindDynamic(this, &UInputBehaviorsTestTool::OnHoverEnd);

	AddMouseHoverBehavior(BeginHoverDelegate, OnBeginHoverDelegate, OnUpdateHoverDelegate,
		OnEndHoverDelegate, ModifierCheckDelegate, 50);

	UE_LOG(LogTemp, Log, TEXT("InputBehaviorsTestTool::Setup() - Added Mouse Hover Behavior"));

	// 6. Setup Single Key Input Behavior (Q key)
	FOnKeyStateToggleDelegate QKeyPressedDelegate;
	QKeyPressedDelegate.BindDynamic(this, &UInputBehaviorsTestTool::OnKey_Q_Pressed);

	FOnKeyStateToggleDelegate QKeyReleasedDelegate;
	QKeyReleasedDelegate.BindDynamic(this, &UInputBehaviorsTestTool::OnKey_Q_Released);

	FOnForceEndCaptureDelegate_ScriptableTools ForceEndDelegate;
	ForceEndDelegate.BindDynamic(this, &UInputBehaviorsTestTool::OnForceEndCapture);

	AddSingleKeyInputBehavior(QKeyPressedDelegate, QKeyReleasedDelegate, ForceEndDelegate,
		EKeys::Q, ModifierCheckDelegate, 40);

	UE_LOG(LogTemp, Log, TEXT("InputBehaviorsTestTool::Setup() - Added Single Key Input Behavior (Q)"));

	UE_LOG(LogTemp, Warning, TEXT("InputBehaviorsTestTool::Setup() - Setup complete with 6 input behaviors"));

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.0f, FColor::Green,
			TEXT("Input Behaviors Test Tool Activated!"));
		GEngine->AddOnScreenDebugMessage(-1, 5.0f, FColor(0, 255, 255),
			TEXT("Left Click, Right DblClick, Middle Drag, Wheel, Hover, Q=Key"));
	}
}

void UInputBehaviorsTestTool::OnTick(float DeltaTime)
{
	Super::OnTick(DeltaTime);
	if (bIsHovering) HoverUpdateCount++;
}

void UInputBehaviorsTestTool::Render(IToolsContextRenderAPI* RenderAPI)
{
	Super::Render(RenderAPI);
}

void UInputBehaviorsTestTool::LogBehaviorStats()
{
	UE_LOG(LogTemp, Warning, TEXT("=== Input Behavior Statistics ==="));
	UE_LOG(LogTemp, Warning, TEXT("Single Clicks: %d"), SingleClickCount);
	UE_LOG(LogTemp, Warning, TEXT("Double Clicks: %d"), DoubleClickCount);
	UE_LOG(LogTemp, Warning, TEXT("Drag Operations: %d"), DragCount);
	UE_LOG(LogTemp, Warning, TEXT("Mouse Wheel Up: %d"), MouseWheelUpCount);
	UE_LOG(LogTemp, Warning, TEXT("Mouse Wheel Down: %d"), MouseWheelDownCount);
	UE_LOG(LogTemp, Warning, TEXT("Hover Updates: %d"), HoverUpdateCount);
	UE_LOG(LogTemp, Warning, TEXT("Key Presses: %d"), KeyPressCount);
	UE_LOG(LogTemp, Warning, TEXT("================================"));
}

void UInputBehaviorsTestTool::ClearAllTracking()
{
	SingleClickCount = 0;
	DoubleClickCount = 0;
	DragCount = 0;
	MouseWheelUpCount = 0;
	MouseWheelDownCount = 0;
	SequenceClickCount = 0;
	HoverUpdateCount = 0;
	KeyPressCount = 0;
	SequencePoints.Empty();
	UE_LOG(LogTemp, Warning, TEXT("InputBehaviorsTestTool::ClearAllTracking - All stats reset"));
}

// Callback implementations
FInputRayHit UInputBehaviorsTestTool::TestSingleClickHit(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton)
{
	return FInputRayHit(0.0f);
}

void UInputBehaviorsTestTool::OnSingleClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton)
{
	SingleClickCount++;
	LastClickLocation = ClickPos.WorldRay.Origin + ClickPos.WorldRay.Direction * 1000.0f;
	UE_LOG(LogTemp, Log, TEXT("Single Click #%d (Shift:%d Ctrl:%d Alt:%d)"),
		SingleClickCount, Modifiers.bShiftDown, Modifiers.bCtrlDown, Modifiers.bAltDown);
	if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Green, FString::Printf(TEXT("Single Click #%d"), SingleClickCount));
}

FInputRayHit UInputBehaviorsTestTool::TestDoubleClickHit(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton)
{
	return FInputRayHit(0.0f);
}

void UInputBehaviorsTestTool::OnDoubleClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton)
{
	DoubleClickCount++;
	UE_LOG(LogTemp, Log, TEXT("Double Click #%d"), DoubleClickCount);
	if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Yellow, FString::Printf(TEXT("Double Click #%d"), DoubleClickCount));
}

FInputRayHit UInputBehaviorsTestTool::TestCanBeginDrag(FInputDeviceRay PressPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton)
{
	return FInputRayHit(0.0f);
}

void UInputBehaviorsTestTool::OnDragPress(FInputDeviceRay PressPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton)
{
	bIsDragging = true;
	DragCount++;
	CurrentDragLocation = PressPos.WorldRay.Origin + PressPos.WorldRay.Direction * 1000.0f;
	UE_LOG(LogTemp, Log, TEXT("Drag Started #%d"), DragCount);
}

void UInputBehaviorsTestTool::OnDrag(FInputDeviceRay DragPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton)
{
	CurrentDragLocation = DragPos.WorldRay.Origin + DragPos.WorldRay.Direction * 1000.0f;
}

void UInputBehaviorsTestTool::OnDragRelease(FInputDeviceRay ReleasePos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton)
{
	bIsDragging = false;
	UE_LOG(LogTemp, Log, TEXT("Drag #%d Released"), DragCount);
	if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor(0, 255, 255), FString::Printf(TEXT("Drag #%d Complete"), DragCount));
}

void UInputBehaviorsTestTool::OnDragTerminate(FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton)
{
	bIsDragging = false;
	UE_LOG(LogTemp, Warning, TEXT("Drag Terminated"));
}

FInputRayHit UInputBehaviorsTestTool::TestMouseWheelHit(FInputDeviceRay CurrentPos)
{
	return FInputRayHit(0.0f);
}

void UInputBehaviorsTestTool::OnMouseWheelUp(FInputDeviceRay CurrentPos, FScriptableToolModifierStates Modifiers)
{
	MouseWheelUpCount++;
	UE_LOG(LogTemp, Log, TEXT("Mouse Wheel Up #%d"), MouseWheelUpCount);
	if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 1.0f, FColor::Green, FString::Printf(TEXT("Wheel Up #%d"), MouseWheelUpCount));
}

void UInputBehaviorsTestTool::OnMouseWheelDown(FInputDeviceRay CurrentPos, FScriptableToolModifierStates Modifiers)
{
	MouseWheelDownCount++;
	UE_LOG(LogTemp, Log, TEXT("Mouse Wheel Down #%d"), MouseWheelDownCount);
	if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 1.0f, FColor::Red, FString::Printf(TEXT("Wheel Down #%d"), MouseWheelDownCount));
}

void UInputBehaviorsTestTool::OnSequenceBeginPreview(FInputDeviceRay PreviewPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton) {}

bool UInputBehaviorsTestTool::TestCanBeginSequence(FInputDeviceRay ClickPos, EScriptableToolMouseButton MouseButton)
{
	return IsShiftDown();
}

void UInputBehaviorsTestTool::OnSequenceBegin(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton)
{
	bIsInSequence = true;
	SequencePoints.Empty();
	FVector Location = ClickPos.WorldRay.Origin + ClickPos.WorldRay.Direction * 1000.0f;
	SequencePoints.Add(Location);
	SequenceClickCount++;
	UE_LOG(LogTemp, Warning, TEXT("Sequence Started"));
}

void UInputBehaviorsTestTool::OnSequenceNextPreview(FInputDeviceRay PreviewPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton) {}

bool UInputBehaviorsTestTool::OnSequenceNextClick(FInputDeviceRay ClickPos, FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton)
{
	FVector Location = ClickPos.WorldRay.Origin + ClickPos.WorldRay.Direction * 1000.0f;
	SequencePoints.Add(Location);
	SequenceClickCount++;
	UE_LOG(LogTemp, Log, TEXT("Sequence Point #%d"), SequencePoints.Num());
	return false;
}

void UInputBehaviorsTestTool::OnSequenceTerminate(FScriptableToolModifierStates Modifiers, EScriptableToolMouseButton MouseButton)
{
	bIsInSequence = false;
	UE_LOG(LogTemp, Warning, TEXT("Sequence Terminated with %d points"), SequencePoints.Num());
}

bool UInputBehaviorsTestTool::RequestSequenceAbort()
{
	return false;
}

FInputRayHit UInputBehaviorsTestTool::TestBeginHover(FInputDeviceRay HoverPos, FScriptableToolModifierStates Modifiers)
{
	return FInputRayHit(0.0f);
}

void UInputBehaviorsTestTool::OnHoverBegin(FInputDeviceRay HoverPos, FScriptableToolModifierStates Modifiers)
{
	bIsHovering = true;
	CurrentHoverLocation = HoverPos.WorldRay.Origin + HoverPos.WorldRay.Direction * 1000.0f;
	UE_LOG(LogTemp, Log, TEXT("Hover Begin"));
}

bool UInputBehaviorsTestTool::OnHoverUpdate(FInputDeviceRay HoverPos, FScriptableToolModifierStates Modifiers)
{
	CurrentHoverLocation = HoverPos.WorldRay.Origin + HoverPos.WorldRay.Direction * 1000.0f;
	return true;
}

void UInputBehaviorsTestTool::OnHoverEnd()
{
	bIsHovering = false;
	UE_LOG(LogTemp, Log, TEXT("Hover End (Updates: %d)"), HoverUpdateCount);
}

void UInputBehaviorsTestTool::OnKey_Q_Pressed(FKey Key, FScriptableToolModifierStates Modifiers)
{
	KeyPressCount++;
	UE_LOG(LogTemp, Log, TEXT("Q Key Pressed #%d"), KeyPressCount);
	if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::White, FString::Printf(TEXT("Q Pressed #%d"), KeyPressCount));
}

void UInputBehaviorsTestTool::OnKey_Q_Released(FKey Key, FScriptableToolModifierStates Modifiers)
{
	UE_LOG(LogTemp, Log, TEXT("Q Key Released"));
}

void UInputBehaviorsTestTool::OnKey_Ctrl_Shift_Pressed(FKey Key, FScriptableToolModifierStates Modifiers)
{
	UE_LOG(LogTemp, Log, TEXT("Ctrl+Shift Pressed"));
	if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor(128, 0, 128), TEXT("Ctrl+Shift Combo Pressed"));
}

void UInputBehaviorsTestTool::OnKey_Ctrl_Shift_Released(FKey Key, FScriptableToolModifierStates Modifiers)
{
	UE_LOG(LogTemp, Log, TEXT("Ctrl+Shift Released"));
}

void UInputBehaviorsTestTool::OnForceEndCapture()
{
	UE_LOG(LogTemp, Warning, TEXT("Force End Capture Called"));
}

bool UInputBehaviorsTestTool::CheckModifiers(const FInputDeviceState& InputDeviceState)
{
	return true; // Always allow input
}
