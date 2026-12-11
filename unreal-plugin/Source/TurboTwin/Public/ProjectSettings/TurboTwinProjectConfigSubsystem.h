// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"
#include "ModuleBindings/Types/TTcUeProjectConfigType.g.h"
#include "TurboTwinProjectConfigSubsystem.generated.h"

struct FTTcEventContext;

/**
 * @brief Resolves the Effective* settings on the UTurboTwinSettings CDO from the
 * per-project ue_project_config row in SpacetimeDB.
 *
 * The core module's ue_project_config singleton is the ONLY source for these
 * Unreal-only, project-owned settings (elevation offset, scene yaw, teleport-on-ready,
 * terrain clamps); there is no ini field for them. Every column is optional: a set
 * column is applied, an unset column (or no row at all) means the plugin default.
 *
 * Only the Transient Effective* fields are written, so nothing a settings-panel
 * save serializes to DefaultGame.ini can ever carry one project's values.
 *
 * Timing: STDBSubscriptionManager subscribes ue_project_config BEFORE the model
 * batch and only starts the batch from its applied/error callback, so the row is
 * deterministically in the client cache when session-ready fires and twins spawn
 * with the Effective* values (the un-sequenced version lost that race by ~50 ms
 * and spawned every twin with the defaults). Table events re-apply live.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinProjectConfigSubsystem : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Re-resolve the Effective* values (plugin defaults, then the DB row). Called from
	 *  table events and session-ready. */
	void Reapply();

private:
	UFUNCTION()
	void HandleSessionReady(const FString& ConnectionName);

	/** Bound to both OnInsert and OnDelete (same signature, same reaction). */
	UFUNCTION()
	void HandleConfigRowChanged(const FTTcEventContext& Context, const FTTcUeProjectConfigType& Row);

	UFUNCTION()
	void HandleConfigUpdate(const FTTcEventContext& Context, const FTTcUeProjectConfigType& OldRow, const FTTcUeProjectConfigType& NewRow);

	/** Bind table delegates on the current core connection (rebinds after reconnect). */
	void BindTableDelegates();

	/** Connection whose table delegates are currently bound; rebind when it changes. */
	TWeakObjectPtr<class UTTcDbConnection> BoundConnection;
};
