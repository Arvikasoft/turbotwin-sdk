// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ProjectSettings/TurboTwinSettings.h"  // FTwinVisualRegion
#include "TurboTwinProjectSettings.generated.h"

class ATwinActor;

/**
 * Per-project settings for the TurboTwin plugin: the connection target and the
 * local fallbacks keyed by project data (DTMIs, twin ids). One app build opens
 * many projects, so these are the only values that change per project, and the
 * only section a connection profile (Config/TurboTwinProfiles) carries.
 * Configure in Project Settings > Plugins > TurboTwin Project.
 *
 * App-wide settings (visuals, camera, materials) are UTurboTwinSettings.
 */
UCLASS(config=Game, defaultconfig, meta=(DisplayName="TurboTwin Project"))
class TURBOTWIN_API UTurboTwinProjectSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UTurboTwinProjectSettings();

	//~ Begin UDeveloperSettings Interface
	virtual FName GetCategoryName() const override { return FName("Plugins"); }
	virtual FName GetSectionName() const override { return FName("TurboTwinProject"); }
	//~ End UDeveloperSettings Interface

	/** Get the settings instance, with launch-argument overrides applied (see TurboTwinConfigOverrides.h). */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Settings", meta = (DisplayName = "Get TurboTwin Project Settings"))
	static UTurboTwinProjectSettings* Get();

	//~ Begin Connection Settings
	// These are fallback defaults: the launcher overrides them via command-line arguments
	// when launching through the webclient. See TurboTwinConfigOverrides.h for resolution order.

	/** Fallback SpacetimeDB server URL. Overridden by -TurboTwinServerURL= launch argument. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Connection|Fallback Defaults",
		meta = (DisplayName = "Server URL (-TurboTwinServerURL=)"))
	FString DefaultServerURL;

	/** Local SpacetimeDB server URL for development. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Connection|Fallback Defaults")
	FString LocalServerURL;

	/** Fallback project name. Overridden by -TurboTwinProject= launch argument.
	 *  Used with DefaultOrganizationName to derive database prefixes ({org}-{project}-{type}).
	 *  When empty AND no launch arg, ShowLoginUI() displays a project selector instead of auto-connecting. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Connection|Fallback Defaults",
		meta = (DisplayName = "Project Name (-TurboTwinProject=)"))
	FString DefaultProjectName;

	/** Fallback organization name. Overridden by -TurboTwinOrg= launch argument.
	 *  Used to derive org database ({org}-org) and project database prefixes ({org}-{project}-{type}). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Connection|Fallback Defaults",
		meta = (DisplayName = "Organization Name (-TurboTwinOrg=)"))
	FString DefaultOrganizationName;

	/** Fallback WorkOS organization ID for auth. Overridden by -TurboTwinWorkOSOrgId= launch argument.
	 *  When set, forces authentication into this specific org so the JWT org_id matches the target database. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Connection|Fallback Defaults",
		meta = (DisplayName = "WorkOS Org ID (-TurboTwinWorkOSOrgId=)"))
	FString WorkOSOrganizationId;

	/** Your instance URL: the address of your TurboTwin web console (for example
	 *  https://<name>.turbotwin.cloud). Overridden by -TurboTwinInstanceURL= launch argument.
	 *  At the first sign-in the plugin reads the instance's sign-in client from
	 *  <instance>/config.json, unless WorkOSClientId is set. It is not the server URL: one
	 *  server can host several instances. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Connection|Fallback Defaults",
		meta = (DisplayName = "Instance URL (-TurboTwinInstanceURL=)"))
	FString InstanceURL;

	/** WorkOS Desktop client ID. Overridden by -TurboTwinWorkOSClientId= launch argument.
	 *  Leave empty: the plugin reads it from the Instance URL. Set it only to sign in without
	 *  that lookup (offline tests); it must belong to the same instance as WorkOSOrganizationId. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Connection|Fallback Defaults",
		meta = (DisplayName = "WorkOS Client ID (-TurboTwinWorkOSClientId=)"))
	FString WorkOSClientId;

	//~ End Connection Settings

	//~ Begin Spawning Fallbacks

	/**
	 * Local fallback: override twin actor class by DTDL model.
	 * Key: DTMI string (e.g., "dtmi:acme:UserTwin;1")
	 * Value: ATwinActor subclass to use for all twins of that model.
	 * Only used when SpacetimeDB has no model_ue_class or twin_ue_class entry.
	 * Prefer setting UE class in the DTDL $turboTwin.ueClass extension instead.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Spawning|Local Fallbacks",
		meta = (AllowAbstract = "false", DisplayName = "Model Class Fallbacks (prefer web: model_ue_class)"))
	TMap<FString, TSoftClassPtr<ATwinActor>> ModelClassFallbacks;

	/**
	 * Local fallback: override twin actor class by specific twin ID.
	 * Key: TwinId string (e.g., "USER-a1b2c3d4")
	 * Value: ATwinActor subclass to use for that twin.
	 * Only used when SpacetimeDB has no twin_ue_class entry for this twin.
	 * Prefer setting UE class in the DTDL $turboTwin.ueClass extension instead.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Spawning|Local Fallbacks",
		meta = (AllowAbstract = "false", DisplayName = "Twin Class Fallbacks (prefer web: twin_ue_class)"))
	TMap<FString, TSoftClassPtr<ATwinActor>> TwinClassFallbacks;

	//~ End Spawning Fallbacks

	//~ Begin Visual Regions

	/**
	 * Maps location-less component twins to sub-regions of another twin's cooked
	 * visual model (see FTwinVisualRegion). Lets twins that are physically part of
	 * a larger model be selected/highlighted as a region of that model instead of
	 * focusing an empty actor at the origin. Keyed by this project's twin ids.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Visual Models")
	TArray<FTwinVisualRegion> TwinVisualRegions;

	/** Find the visual-region mapping for a twin id, or nullptr if none configured. */
	const FTwinVisualRegion* FindVisualRegion(const FString& InTwinId) const
	{
		for (const FTwinVisualRegion& Region : TwinVisualRegions)
		{
			if (Region.TwinId == InTwinId)
			{
				return &Region;
			}
		}
		return nullptr;
	}

	//~ End Visual Regions
};
