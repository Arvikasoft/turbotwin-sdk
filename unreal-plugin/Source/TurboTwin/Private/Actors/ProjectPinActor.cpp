// Copyright 2026 Arvikasoft.

#include "Actors/ProjectPinActor.h"
#include "Clustering/TwinIconClusterManager.h"
#include "Components/SceneComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GeoreferencingFunctionLib.h"
#include "TurboTwinSubsystem.h"
#include "UI/Widgets/DefaultIconWidget.h"

namespace
{
	/** Height (m) of the second sample SetupPin converts to find the local "up". */
	constexpr double SurfaceNormalProbeMeters = 1000.0;

	UTurboTwinSubsystem* GetTurboTwinSubsystem()
	{
		return GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	}
}

AProjectPinActor::AProjectPinActor()
{
	// Ticks for the back-of-globe test, which follows the camera every frame.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;
	ActorUI->SetupAttachment(SceneRoot);

	PinIcon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/TurboTwin/Textures/T_Marker_512.T_Marker_512")));
}

bool AProjectPinActor::SetupPin(const FString& InProjectId, const FText& InLabel, double Latitude, double Longitude, double Altitude)
{
	ProjectId = InProjectId;
	Label = InLabel;

	// Same conversion the camera's fly-to uses, so pins and camera agree on the globe.
	const FVector Surface = UCoordinateConversionLibrary::GeoToUnreal(this, FGeographicCoordinates(Longitude, Latitude, Altitude));
	const FVector Above = UCoordinateConversionLibrary::GeoToUnreal(this, FGeographicCoordinates(Longitude, Latitude, Altitude + SurfaceNormalProbeMeters));
	const FVector Up = (Above - Surface).GetSafeNormal();

	// GeoToUnreal answers zero without a georeference; two equal answers mean the same.
	bPlaced = !Up.IsNearlyZero();
	if (bPlaced)
	{
		SurfaceNormal = Up;
		SetActorLocation(Surface);
	}

	// Refresh a widget that is already attached (a pin re-pointed at another project).
	NotifyIconWidgetAcquired();

	if (UTwinIconClusterManager* ClusterManager = GetTurboTwinSubsystem() ? GetTurboTwinSubsystem()->GetClusterManager() : nullptr)
	{
		ClusterManager->MarkDirty();
	}
	return bPlaced;
}

void AProjectPinActor::SetPinSelected(bool bInSelected)
{
	bPinSelected = bInSelected;
	ApplySelectionToWidget();
}

void AProjectPinActor::NotifyIconWidgetAcquired()
{
	Super::NotifyIconWidgetAcquired();

	UDefaultIconWidget* IconWidget = GetIconWidget();
	if (!IconWidget)
	{
		return;
	}

	// Label and tooltip. ParentTwinActor stays null on purpose: it would tie the icon to
	// the tools framework's twin selection, which a project pin is not part of.
	IconWidget->TwinName = Label;
	IconWidget->OnTwinNameFetched.Broadcast(Label);

	if (UTexture2D* Icon = PinIcon.LoadSynchronous())
	{
		IconWidget->SetMarkerIcon(Icon);
	}

	// Clicks go to OnPinClicked instead of the twin-selection toggle.
	IconWidget->OnMarkerClicked = [WeakPin = TWeakObjectPtr<AProjectPinActor>(this)]()
	{
		if (AProjectPinActor* Pin = WeakPin.Get())
		{
			Pin->OnPinClicked.Broadcast(Pin);
		}
	};

	ApplySelectionToWidget();
}

void AProjectPinActor::BeginPlay()
{
	Super::BeginPlay();

	if (UTurboTwinSubsystem* Subsystem = GetTurboTwinSubsystem())
	{
		Subsystem->EnsureClusterManager()->RegisterMarker(this);
	}
}

void AProjectPinActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UTurboTwinSubsystem* Subsystem = GetTurboTwinSubsystem())
	{
		if (UTwinIconClusterManager* ClusterManager = Subsystem->GetClusterManager())
		{
			ClusterManager->UnregisterMarker(this);
		}
	}

	Super::EndPlay(EndPlayReason);
}

void AProjectPinActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateBackOfGlobeCulling();
}

UDefaultIconWidget* AProjectPinActor::GetIconWidget() const
{
	return ActorUI ? Cast<UDefaultIconWidget>(ActorUI->GetUserWidgetObject()) : nullptr;
}

void AProjectPinActor::ApplySelectionToWidget() const
{
	UDefaultIconWidget* IconWidget = GetIconWidget();
	if (!IconWidget)
	{
		return;
	}

	// IsSelected covers a widget that is not constructed yet (the detail-level pass reads
	// it); OnSelectRequested runs the full SetSelected once the widget has bound it.
	IconWidget->IsSelected = bPinSelected;
	IconWidget->OnSelectRequested.Broadcast(bPinSelected);

	// The selected project's name stands out; the others stay readable but quiet.
	IconWidget->LabelOpacity = bPinSelected ? 1.0f : 0.55f;
	IconWidget->RefreshLabelVisibility();
}

void AProjectPinActor::UpdateBackOfGlobeCulling()
{
	if (!bPlaced)
	{
		return;
	}

	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);

	// The camera sees the pin only from above the pin's horizon plane.
	const bool bBehind = FVector::DotProduct(SurfaceNormal, CamLoc - GetActorLocation()) <= 0.0;
	if (bBehind == bCulledBehindGlobe)
	{
		return;
	}
	bCulledBehindGlobe = bBehind;

	// Actor-hidden markers are skipped by clustering, the same way a dynamic twin waiting
	// for its first position is. The marker component is shown again here because the
	// cluster manager only re-shows markers it clustered away itself (as ATwinActor does).
	SetActorHiddenInGame(bBehind);

	UTurboTwinSubsystem* Subsystem = GetTurboTwinSubsystem();
	UTwinIconClusterManager* ClusterManager = Subsystem ? Subsystem->GetClusterManager() : nullptr;
	if (ActorUI)
	{
		const bool bManagerHidesIt = ClusterManager
			&& (ClusterManager->GetHideAllMarkers() || ClusterManager->IsTwinHiddenByCluster(this));
		ActorUI->SetVisibility(!bBehind && !bManagerHidesIt);
	}
	if (ClusterManager)
	{
		ClusterManager->MarkDirty();
	}
}
