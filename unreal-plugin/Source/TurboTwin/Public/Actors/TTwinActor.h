// Copyright 2026 Arvikasoft.
// Converted from: /TurboTwin/Blueprints/Actors/BP_TwinActor

#pragma once

#include "CoreMinimal.h"
#include "TwinActor.h"
#include "TTwinActor.generated.h"

class UDefaultIconWidget;
class UBillboardComponent;

/**
 * C++ implementation of BP_TwinActor.
 * Initializes the ActorUI widget component with twin data.
 *
 * Converted from: /TurboTwin/Blueprints/Actors/BP_TwinActor
 */
UCLASS(Blueprintable, BlueprintType)
class TURBOTWIN_API ATTwinActor : public ATwinActor
{
	GENERATED_BODY()

public:
	ATTwinActor();

	/** Billboard component for editor visualization (from BP_TwinActor) */
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBillboardComponent> Billboard;

	/** Applies name, DTMI tint and location-mode shape onto a freshly attached icon
	 *  widget (see ATwinActor::NotifyIconWidgetAcquired). */
	virtual void NotifyIconWidgetAcquired() override;

	/** The marker widget from ActorUI (cast to UDefaultIconWidget per BP_TwinActor JSON), or null. */
	UDefaultIconWidget* GetIconWidget();

protected:
	virtual void BeginPlay() override;

	// Override from ATwinActor - called when twin is selected
	virtual void OnTwinSelectedEvent_Implementation(const FString& InTwinId) override;

	// Re-shape the icon when the twin's metadata (and therefore LocationMode)
	// becomes known. GetLocationMode() returns Static by default while the
	// Spacetime cache is empty, so the BeginPlay-time SetLocationMode call would
	// otherwise leave Dynamic twins drawing as circles.
	virtual void OnMetadataInserted_Implementation(const FString& InTwinId, const FTTcTurboTwinMetadataType& MetadataData) override;
	virtual void OnMetadataUpdated_Implementation(const FString& InTwinId, const FTTcTurboTwinMetadataType& OldData, const FTTcTurboTwinMetadataType& NewData) override;

private:
	/** Helper to set up icon widget with this actor as parent */
	void SetupIconWidget(UDefaultIconWidget* IconWidget);
};
