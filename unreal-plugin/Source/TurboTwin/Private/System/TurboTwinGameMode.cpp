// Copyright 2026 Arvikasoft.

#include "System/TurboTwinGameMode.h"
#include "TurboTwinToolsFrameworkSubsystem.h"
#include "TurboTwinSubsystem.h"
#include "Camera/TurboTwinCameraController.h"
#include "Camera/TurboTwinCameraPawn.h"
#include "Components/Widget.h"
#include "Engine/GameViewportClient.h"

#include "TurboTwinHUD.h"
#include "Tools/TwinInteractionToolProgrammatic.h"
#include "Widgets/TurboTwinConnectionStatusWidget.h"
#include "Widgets/TurboTwinPlayerListWidget.h"
#include "Clustering/TwinIconClusterManager.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"

ATurboTwinGameMode::ATurboTwinGameMode()
{
	// Use the TurboTwin camera pawn + camera controller by default 
	// so the FreeLook drone controls (WASD + arrow keys
	// + RMB-look + scroll-zoom) and the orbit modes work out of the box. Consumer
	// projects can subclass and override these in their own GameMode.
	DefaultPawnClass = ATurboTwinCameraPawn::StaticClass();
	PlayerControllerClass = ATurboTwinCameraController::StaticClass();
	HUDClass = ATurboTwinHUD::StaticClass();
}

void ATurboTwinGameMode::BeginPlay()
{
	Super::BeginPlay();

	// Cache world context in subsystem for later twin spawning
	UTurboTwinSubsystem* TwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();
	if (TwinSubsystem)
	{
		TwinSubsystem->SetCachedWorldContext(this);
	}

	const bool bAlreadyConnected =
		TwinSubsystem && TwinSubsystem->GetSessionFlowState() == ESessionFlowState::Connected;
	UE_LOG(LogTemp, Log, TEXT("TurboTwinGameMode::BeginPlay - World=%s, AlreadyConnected=%s"),
		*GetNameSafe(GetWorld()), bAlreadyConnected ? TEXT("true") : TEXT("false"));

	// Start the login flow for this world: the direct-login widget when a project is
	// preset, else the bootstrap menu's sign-in and globe project selector. Arriving
	// already connected (the project startup map, post world-travel) does NOT restart the
	// login flow. The direct-login widget is per world; EndPlay tears it down.
	LoginWidget = TwinSubsystem ? TwinSubsystem->ShowLoginUI() : nullptr;
	ShowConnectionStatus();

	// Arrived already connected (project startup map after world travel). The twin actors
	// lived in the previous world and were destroyed on travel, and the per-row
	// HandleSTDBTwinAdded delegate only fires for NEWLY-synced rows — not the ones already
	// cached. So re-spawn every cached twin into this world, then re-init the cluster
	// manager (its per-world timer died with the old world) so the twin icons are
	// declustered and shown here.
	if (bAlreadyConnected)
	{
		TwinSubsystem->SpawnTwinsFromSTDB(this, TwinSubsystem->GetCurrentConnectionName());

		if (UTwinIconClusterManager* ClusterMgr = TwinSubsystem->GetClusterManager())
		{
			ClusterMgr->Initialize(TwinSubsystem);
		}
	}

	// Tool Framework and main tool setup
	UTurboTwinToolsFrameworkSubsystem* TurboTwinSubsystem = GetWorld()->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>();

	if (!TurboTwinSubsystem)
	{
		UE_LOG(LogTemp, Warning, TEXT("TurboTwinToolEdMode: Failed to get TurboTwinToolsFrameworkSubsystem"));
		return;
	}

	// Register and start the C++ TwinInteractionTool (programmatic) as the main tool
	TurboTwinSubsystem->RegisterAndStartMainToolScriptable(
		UTwinInteractionToolProgrammatic::StaticClass(),
		TEXT("TwinInteractionTool")
	);
}

void ATurboTwinGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UTurboTwinSubsystem* TwinSubsystem = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>())
	{
		TwinSubsystem->SetCachedWorldContext(nullptr);
	}

	// Tear down this world's login widget before travel. It's added straight to the game
	// viewport (which persists across world travel), so without removal it lingers into
	// the next world as a duplicate. Dismiss menus first: the project-picker SComboBox
	// leaves its dropdown in the menu stack, and that menu re-prepassed in the next world
	// recurses (FMenuStack::PrePush -> SlatePrepass) and overflows the stack.
	FSlateApplication::Get().DismissAllMenus();
	if (LoginWidget)
	{
		if (UGameViewportClient* GameViewport = GEngine ? GEngine->GameViewport : nullptr)
		{
			GameViewport->RemoveViewportWidgetContent(LoginWidget->TakeWidget());
		}
		LoginWidget = nullptr;
	}

	if (ConnectionStatusContainer.IsValid())
	{
		if (UGameViewportClient* GameViewport = GEngine ? GEngine->GameViewport : nullptr)
		{
			GameViewport->RemoveViewportWidgetContent(ConnectionStatusContainer.ToSharedRef());
		}
		ConnectionStatusContainer.Reset();
	}
	ConnectionStatusWidget = nullptr;
	PlayerListWidget = nullptr;

	Super::EndPlay(EndPlayReason);
}

void ATurboTwinGameMode::ShowConnectionStatus()
{
	UWorld* World = GetWorld();
	UGameViewportClient* GameViewport = World ? World->GetGameViewport() : nullptr;
	if (!GameViewport)
	{
		UE_LOG(LogTemp, Error, TEXT("GameMode::ShowConnectionStatus - GameViewport not available!"));
		return;
	}

	ConnectionStatusWidget = NewObject<UTurboTwinConnectionStatusWidget>(GetTransientPackage());
	PlayerListWidget = NewObject<UTurboTwinPlayerListWidget>(GetTransientPackage());

	// Upper-left, out of the way of the bottom-left HUD panels. The strip is a separate
	// viewport widget rather than part of a login widget so its corner never depends on
	// which login flow started the session.
	ConnectionStatusContainer =
		SNew(SOverlay)
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(FMargin(10.0f, 10.0f, 0.0f, 0.0f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Left)
			.Padding(FMargin(0.0f, 0.0f, 0.0f, 5.0f))
			[
				ConnectionStatusWidget->TakeWidget()
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Left)
			[
				PlayerListWidget->TakeWidget()
			]
		];

	GameViewport->AddViewportWidgetContent(ConnectionStatusContainer.ToSharedRef());
}

