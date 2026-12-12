// Copyright 2026 Arvikasoft.

#include "Actors/TTwinActor.h"
#include "UI/Widgets/DefaultIconWidget.h"
#include "UI/Widgets/TwinManagerCoreProgrammaticWidget.h"
#include "Helpers/STDBHelperUtilities.h"
#include "Components/WidgetComponent.h"
#include "Components/BillboardComponent.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Engine/Texture2D.h"
#include "STDBFunctionLibrary.h"

ATTwinActor::ATTwinActor()
{
	// ===== ActorUI Configuration (from BP_TwinActor JSON) =====
	// No widget class here: the cluster manager attaches a
	// UDefaultIconWidget only while the marker is actually on screen, so 10k twins do
	// not construct 10k UMG widgets at spawn. A Blueprint subclass that sets its own
	// WidgetClass opts out of that and keeps an always-live widget.
	// The relative Z is no longer hardcoded here. UpdateMarkerAnchorOffset() (base
	// class) anchors the marker to the top of the twin's bounds at BeginPlay and
	// again once the visual model loads.
	if (ActorUI)
	{
		ActorUI->SetDrawAtDesiredSize(false);
		ActorUI->SetDrawSize(FVector2D(50.0f, 50.0f));
		ActorUI->SetWidgetSpace(EWidgetSpace::Screen);
	}

	// ===== Billboard Configuration (from BP_TwinActor JSON) =====
	// Sprite: /TurboTwin/Textures/T_Circle.T_Circle
	// RelativeScale3D: (0.25, 0.25, 0.25)
	// bAbsoluteScale: true
	// bVisible: false
	// bHiddenInGame: true
	Billboard = CreateDefaultSubobject<UBillboardComponent>(TEXT("Billboard"));
	if (Billboard)
	{
		Billboard->SetupAttachment(SceneRoot);

		// Set the sprite texture
		static ConstructorHelpers::FObjectFinder<UTexture2D> CircleTexture(TEXT("/TurboTwin/Textures/T_Circle.T_Circle"));
		if (CircleTexture.Succeeded())
		{
			Billboard->SetSprite(CircleTexture.Object);
		}

		// Set scale with absolute scaling
		Billboard->SetRelativeScale3D(FVector(0.25f, 0.25f, 0.25f));
		Billboard->SetAbsolute(false, false, true); // Only absolute scale

		// Hidden by default (editor-only visualization)
		Billboard->SetVisibility(false);
		Billboard->SetHiddenInGame(true);
	}
}

void ATTwinActor::BeginPlay()
{
	Super::BeginPlay();

	// The base class already hides the marker for twins with no location.

	// No widget exists at BeginPlay any more; stamping happens in
	// NotifyIconWidgetAcquired when the cluster manager attaches one. This call
	// only covers a Blueprint subclass that supplies its own widget class.
	if (UDefaultIconWidget* IconWidget = GetIconWidget())
	{
		SetupIconWidget(IconWidget);
	}
}

void ATTwinActor::NotifyIconWidgetAcquired()
{
	SetupIconWidget(GetIconWidget());
	Super::NotifyIconWidgetAcquired();
}

void ATTwinActor::OnMetadataInserted_Implementation(const FString& InTwinId, const FTTcTurboTwinMetadataType& MetadataData)
{
	Super::OnMetadataInserted_Implementation(InTwinId, MetadataData);
	if (UDefaultIconWidget* IconWidget = GetIconWidget())
	{
		IconWidget->SetLocationMode(MetadataData.LocationMode);
	}
}

void ATTwinActor::OnMetadataUpdated_Implementation(const FString& InTwinId, const FTTcTurboTwinMetadataType& OldData, const FTTcTurboTwinMetadataType& NewData)
{
	Super::OnMetadataUpdated_Implementation(InTwinId, OldData, NewData);
	if (UDefaultIconWidget* IconWidget = GetIconWidget())
	{
		IconWidget->SetLocationMode(NewData.LocationMode);
	}
}

void ATTwinActor::OnTwinSelectedEvent_Implementation(const FString& InTwinId)
{
	// JSON: Event OnTwinSelectedEvent -> Get All Widgets Of Class (WBP_TwinManagerCore) -> ForEachLoop -> SelectTwinByTwinId
	TArray<UUserWidget*> FoundWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this, FoundWidgets, UTwinManagerCoreProgrammaticWidget::StaticClass(), false);

	for (UUserWidget* Widget : FoundWidgets)
	{
		if (UTwinManagerCoreProgrammaticWidget* TwinManagerWidget = Cast<UTwinManagerCoreProgrammaticWidget>(Widget))
		{
			TwinManagerWidget->SelectTwinByTwinId(InTwinId);
		}
	}
}

UDefaultIconWidget* ATTwinActor::GetIconWidget()
{
	if (ActorUI)
	{
		return Cast<UDefaultIconWidget>(ActorUI->GetUserWidgetObject());
	}
	return nullptr;
}

void ATTwinActor::SetupIconWidget(UDefaultIconWidget* IconWidget)
{
	if (!IconWidget)
	{
		return;
	}

	IconWidget->ParentTwinActor = this;

	FString ActorTwinId = GetTwinId();
	if (ActorTwinId.IsEmpty())
	{
		return;
	}

	// Tint the marker by DTMI so models match the webclient graph colors.
	// Prefer the actor's cached ModelDtmi (cheap) and fall back to Spacetime lookup.
	{
		FString Dtmi = GetModelId();
		if (Dtmi.IsEmpty())
		{
			Dtmi = USTDBFunctionLibrary::GetTwinDtmi(ActorTwinId);
		}
		if (!Dtmi.IsEmpty() && Dtmi != TEXT("Model not found!"))
		{
			IconWidget->SetDtmi(Dtmi);
		}
	}

	// Shape the marker by location mode so it reads the same as the webclient
	// map (Static = circle, Dynamic = hex, None = diamond).
	IconWidget->SetLocationMode(GetLocationMode());

	// Prefer the project's display-name property (see GetDisplayNamePropertyCandidates),
	// fall back to TwinId. The broadcast's tooltip handler composes "name\nid" —
	// do NOT set the tooltip here, the handler is the single writer.
	FString DisplayName = USTDBFunctionLibrary::GetTwinDisplayName(ActorTwinId);
	IconWidget->TwinName = FText::FromString(DisplayName.IsEmpty() ? ActorTwinId : DisplayName);
	IconWidget->OnTwinNameFetched.Broadcast(IconWidget->TwinName);
}

