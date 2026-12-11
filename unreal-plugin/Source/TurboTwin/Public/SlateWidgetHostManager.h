// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SWidget.h"
#include "SlateWidgetHostManager.generated.h"

class ATwinActor;
class UTwinManagerProgrammaticWidget;

/**
 * Hosts the UMG twin manager for a model dropped into the viewport.
 *
 * At runtime (game or PIE) the panel sits on the viewport's left edge; in the editor
 * outside play it opens as its own window.
 */
UCLASS(BlueprintType)
class TURBOTWIN_API USlateWidgetHostManager : public UObject
{
	GENERATED_BODY()

public:
	/** Get the singleton instance */
	static USlateWidgetHostManager* Get();

	/**
	 * Shows the Twins panel with the new twin dialog open (from a viewport drop).
	 * Same dialog as the twin list's add buttons: cancel destroys the temporary actor, save creates the twin.
	 * @param ModelId The model DTMI for the new twin
	 * @param TwinActor Temporary TwinActor to adopt and track; nullptr spawns one in front of the camera
	 */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|UI")
	void ShowNewTwinEditor(const FString& ModelId, ATwinActor* TwinActor = nullptr);

private:
	/** True in the editor outside play (PIE or game worlds count as runtime). */
	static bool IsEditorContext();

	/** Creates the twin manager if needed and shows it in the current context. */
	bool ShowTwinsPanel();

	/** Viewport container of the runtime Twins panel (for removal before re-adding). */
	TSharedPtr<SWidget> RuntimeTwinsContainer;

	/** UMG Twins widget (TwinManagerProgrammaticWidget) - kept alive to prevent GC */
	UPROPERTY()
	TObjectPtr<UTwinManagerProgrammaticWidget> UMGTwinsWidget;

	/** Singleton instance */
	static USlateWidgetHostManager* Instance;
};
