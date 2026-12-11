// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ModuleBindings/Types/TTcLocationModeType.g.h"
#include "Camera/TurboTwinCameraController.h"
#include "DTDLStructsEnums.h"  // ERelationshipTargetingType
#include "GeoTypes.h"  // EGeoreferencingMode (always available via TurboTwinCommon)
#if GEOREF_AVAILABLE
#include "GeoreferencingUtilLib.h"
#endif
#include "TurboTwinSettings.generated.h"

class ATwinActor;
class UMaterialInterface;
class UStaticMesh;

/** @brief Strategy for loading twin visual models at runtime. */
UENUM(BlueprintType)
enum class ETwinVisualModelLoadingMode : uint8
{
	/** Legacy: parse raw USD files from {ProjectDir}/TurboTwin/{ModelsRootPath}/ at runtime via UUSDMeshCache. Used by the upstream TurboTwin editor workflow. */
	RuntimeUSD UMETA(DisplayName = "Runtime USD (legacy)"),

	/** Load pre-cooked UStaticMesh assets from mounted .pak files. Faster, Nanite-ready, meant for TurboTwinStandalone packaged builds where models ship in per-project paks. */
	CookedPak UMETA(DisplayName = "Cooked PAK")
};

/** @brief Action that triggers a relationship cascade rule. */
UENUM(BlueprintType)
enum class ECascadeTrigger : uint8
{
	/** Triggered when a twin is highlighted (e.g. via agent command). */
	Highlight UMETA(DisplayName = "Highlight"),

	/** Triggered when a twin is selected (click in viewport). */
	Select UMETA(DisplayName = "Select")
};

/** @brief Visual effect applied to related twins by a cascade rule. */
UENUM(BlueprintType)
enum class ECascadeEffect : uint8
{
	/** Make the related twin's mesh semi-transparent. */
	Transparent UMETA(DisplayName = "Transparent"),

	/** Apply a pulsating highlight overlay (same as regular highlight). */
	Highlight UMETA(DisplayName = "Highlight"),

	/** Hide the related twin's visual model entirely. */
	Hide UMETA(DisplayName = "Hide"),

	/** Render the related twin's mesh as wireframe (Nanite meshes get the Highlight effect instead unless CascadeWireframeMaterial is Nanite-safe). */
	Wireframe UMETA(DisplayName = "Wireframe")
};

// FRelationshipCascadeRule was removed — cascade rules are now stored in the
// SpacetimeDB core module (relationship_cascade_rule table) and read at runtime
// by UTwinRelationshipCascadeSubsystem. See FCascadeRule in
// TwinRelationshipCascadeSubsystem.h for the runtime struct.

/** Rendering method for route/road highlighting. */
UENUM(BlueprintType)
enum class ERouteHighlightRenderMethod : uint8
{
	/** Use SplineMesh with cylinder geometry (3D tube, more visible). */
	SplineMesh UMETA(DisplayName = "Spline Mesh (3D Tube)"),

	/** Use Tool Framework LineSet (cleaner anti-aliased lines). */
	ToolFrameworkLines UMETA(DisplayName = "Tool Framework Lines")
};

/**
 * @brief Maps a location-less ("None" location-mode) twin to a sub-region of
 * another twin's cooked visual model, identified by a USD prim-path segment.
 *
 * Used for digital twins that have no model/position of their own but represent
 * a physical part of a larger model (e.g. the ISS modules / solar arrays inside
 * the single ISS_stationary model). Selecting such a twin highlights that part
 * of the parent model and frames the parent, instead of focusing an empty actor
 * at the project origin (0,0,0).
 *
 * Populated per-project (e.g. ISSDemo's DefaultGame.ini) — core stays generic.
 */
USTRUCT(BlueprintType)
struct FTwinVisualRegion
{
	GENERATED_BODY()

	/** The location-less component twin id (e.g. "iss-module-destiny"). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Visual Region")
	FString TwinId;

	/** The twin whose cooked visual model contains this region (e.g. "iss-station"). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Visual Region")
	FString ModelTwinId;

	/**
	 * A USD prim-path segment identifying this region inside the model, e.g.
	 * "_9_Destiny_Space_Laboratory" or "panel_01_p". A model mesh component
	 * belongs to this region when one of its prim-path segments contains this
	 * string AND no other region's segment matches deeper (closer to the leaf).
	 * That deepest-match rule keeps nested modules from over-selecting their
	 * children (Unity contains Destiny contains Harmony…).
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Visual Region")
	FString PrimSegment;
};

/**
 * Global settings for the TurboTwin plugin: everything that belongs to the
 * application build (visuals, camera, materials, pak loading) and is the same
 * for every project the app opens. Configure in Project Settings > Plugins > TurboTwin.
 *
 * Per-project values (connection target, class fallbacks keyed by project data)
 * live in UTurboTwinProjectSettings (Project Settings > Plugins > TurboTwin Project).
 * Values the project owns in SpacetimeDB (ue_project_config) have no ini field at
 * all; see the Effective* block below.
 */
UCLASS(config=Game, defaultconfig, meta=(DisplayName="TurboTwin"))
class TURBOTWIN_API UTurboTwinSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UTurboTwinSettings();

	//~ Begin UDeveloperSettings Interface
	virtual FName GetCategoryName() const override { return FName("Plugins"); }
	virtual FName GetSectionName() const override { return FName("TurboTwin"); }
	//~ End UDeveloperSettings Interface

	/** Get the settings instance. */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Settings", meta = (DisplayName = "Get TurboTwin Settings"))
	static UTurboTwinSettings* Get();

	/** Master switch for spawning payload actors from OnDemand asset paks
	 *  ("pak as prefab"). A payload-bearing pak is CODE — this is the
	 *  client-side kill switch of the payload trust model (today all
	 *  publishers are first-party; a server-driven per-org flag is a hard
	 *  precondition before any non-first-party publisher exists). Even when
	 *  enabled, payload classes only spawn from assets stamped
	 *  `AssetMetadata key="payload"` (or from local dev exports). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Asset Paks")
	bool bAllowPakPayloadActors = true;

	//~ Begin Effective values (ue_project_config)
	// Project-owned settings. They have NO ini field: the project's ue_project_config row in
	// SpacetimeDB is the only source, and UTurboTwinProjectConfigSubsystem writes it here at
	// session-ready and on every table event. An unset field (or no row) means the default
	// below. Transient and not Config on purpose: a settings-panel save must never bake one
	// project's values into the tracked DefaultGame.ini. Blueprint-readable, not shown in
	// the settings panel.

	/** Yaw correction in degrees composed onto twin orientations (ue_project_config.scene_yaw_offset_deg, default 90).
	 *  Default 90 because imported meshes are baked in the site's own frame (UE X = East), while
	 *  GeoOrientationToUnreal turns +X toward the heading (Heading - 90 in ESU); 90 cancels that so
	 *  heading 0 leaves the mesh as baked, matching the Bevy client. 0 suits only actors modelled
	 *  forward = +X. Orientation only, positions are never rotated. Also read by name via
	 *  reflection in GeoreferencingFunctionLib; rename in both places. */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Effective")
	double EffectiveSceneYawOffsetDegrees = 90.0;

	/** Teleport the player to the project origin on session ready (ue_project_config.auto_teleport_player_to_project_origin, default true). */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Effective")
	bool bEffectiveAutoTeleportPlayerToProjectOrigin = true;

	/** Clamp dynamic twins to the terrain surface (ue_project_config.clamp_dynamic_twins_to_terrain, default false). */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Effective")
	bool bEffectiveClampDynamicTwinsToTerrain = false;

	/** Clamp static twins to the terrain once their visual model loads (ue_project_config.clamp_static_twins_to_terrain, default false). */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Effective")
	bool bEffectiveClampStaticTwinsToTerrain = false;

	//~ End Effective values

	//~ Begin Spawning Settings

	/**
	 * Default class for twins with LocationMode = Static (fixed geo-coordinates).
	 * Defaults to ATTwinActor. Clear it to skip spawning Static twins.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Spawning|Defaults",
		meta = (AllowAbstract = "false"))
	TSoftClassPtr<ATwinActor> DefaultStaticTwinClass;

	/**
	 * Default class for twins with LocationMode = Dynamic (position from telemetry).
	 * Defaults to ATTwinActor. Clear it to skip spawning Dynamic twins.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Spawning|Defaults",
		meta = (AllowAbstract = "false"))
	TSoftClassPtr<ATwinActor> DefaultDynamicTwinClass;

	/**
	 * Default class for twins with LocationMode = None (no physical location).
	 * Leave empty to skip spawning these twins entirely.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Spawning|Defaults",
		meta = (AllowAbstract = "false"))
	TSoftClassPtr<ATwinActor> DefaultNoneTwinClass;

	/** Whether to automatically spawn twins when session becomes ready. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Spawning")
	bool bAutoSpawnTwinsOnSessionReady = true;

	/** Game-thread time budget (milliseconds per frame) for the time-sliced twin spawn
	 *  queue. Larger = faster bulk load, smaller = smoother frames while loading.
	 *  Calibration knob for slower hardware; spawn cost per twin varies wildly with
	 *  visual model loads, which is why this is a time budget and not a count. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Spawning",
		meta = (ClampMin = "0.5", ClampMax = "20.0"))
	float TwinSpawnTimeBudgetMs = 3.0f;

	/** Whether to automatically setup geo-referencing when session becomes ready. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Spawning")
	bool bAutoSetupGeoReferencingOnSessionReady = true;

	/** Offset (cm) from the project origin where the player spawns. Use Z for height above ground. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Spawning")
	FVector PlayerSpawnOffset = FVector::ZeroVector;

	/** Random radius (cm) applied on XY plane after the spawn offset. Each player gets a random position within this circle to avoid spawning on top of each other in multiplayer. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Spawning",
		meta = (ClampMin = "0.0"))
	float PlayerSpawnRandomRadius = 0.0f;

	//~ End Spawning Settings

	//~ Begin Multiplayer Settings

	/** Mesh used for remote multiplayer avatars. Read by the project's remote pawn (the class passed to SetRemotePawnClass). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Multiplayer|Avatar")
	TSoftObjectPtr<UStaticMesh> RemoteAvatarMesh;

	/** Material used for remote multiplayer avatars. Should expose a "Color" vector parameter for the per-player tint. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Multiplayer|Avatar",
		meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	TSoftObjectPtr<UMaterialInterface> RemoteAvatarMaterial;

	/** Relative scale applied to the remote avatar mesh. Default stretches the engine sphere into a tall capsule. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Multiplayer|Avatar")
	FVector RemoteAvatarScale;

	//~ End Multiplayer Settings

	//~ Begin Georeferencing Settings

	/**
	 * Selects which georeferencing system to use for coordinate conversions.
	 * - AutoDetect: Tries Cesium first (if installed and actor present), falls back to GeoReferencingSystem.
	 * - UseCesium: Force Cesium only. Logs error if Cesium unavailable.
	 * - UseGeoRefSystem: Force Epic's GeoReferencingSystem only.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Georeferencing")
	EGeoreferencingMode GeoreferencingMode = EGeoreferencingMode::AutoDetect;

	//~ End Georeferencing Settings

	//~ Begin Subscription Settings

	/**
	 * When enabled, subscribes to the digital_twin table globally on connection.
	 * This is required if you want to display a list of all twins in the UI.
	 * When disabled, only DTDL model definitions are subscribed globally,
	 * and twin data is loaded per-twin when actors are spawned.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Subscription")
	bool bEnableGlobalDigitalTwinSubscription = true;

	//~ End Subscription Settings

	//~ Begin Editor Pak Loading

	/** Returns the fixed editor pak directory: {ProjectDir}/TurboTwin/Paks.
	 *  Consumer projects drop cooked per-model .pak files there — the editor
	 *  mounts them automatically at startup (see FTurboTwinEditorPakLoader),
	 *  and the directory is watched for drag-and-drop additions.
	 *  Lives outside Content/ to avoid the cooker's asset-registry scan. */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Settings")
	FString GetPakDirectory() const;

	/** Root for RUNTIME DOWNLOAD caches: %LOCALAPPDATA%/{ProjectName}/Saved/TurboTwin
	 *  (Unreal's installed-build Saved dir, used for every build configuration so the
	 *  cache survives launcher app updates). On-demand paks land in
	 *  @c <root>/PakCache/{asset_id}/, as do the other stored renditions (point clouds).
	 *  Never under {ProjectDir}/TurboTwin: that is staged into packaged builds and its Paks/ subtree is what
	 *  `launcher package-on-demand` publishes, so a cache there would both bloat every
	 *  build and be re-uploaded as sidecar-less garbage. */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Settings")
	FString GetDownloadCacheDirectory() const;

	/** Pre-move cache root ({ProjectDir}/TurboTwin) (only for the "leftovers here still
	 *  get packaged, delete them" startup warning). Never write here. */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Settings")
	FString GetLegacyInProjectCacheDirectory() const;

	//~ End Editor Pak Loading

	//~ Begin Visual Model Settings

	/** Subfolder within the TurboTwin/ project directory for 3D model files. Visual asset paths from SpacetimeDB resolve as {ProjectDir}/TurboTwin/{ModelsRootPath}/{asset_path}. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Visual Models")
	FString ModelsRootPath = TEXT("Models");

	/** How twin visual models are resolved at runtime. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Visual Models")
	ETwinVisualModelLoadingMode VisualModelLoadingMode = ETwinVisualModelLoadingMode::CookedPak;

	/** Cooked UStaticMesh package root inside a mounted pak. Only used when VisualModelLoadingMode = CookedPak. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Visual Models", meta = (EditCondition = "VisualModelLoadingMode == ETwinVisualModelLoadingMode::CookedPak"))
	FString CookedMeshPackageRoot;

	/** When enabled, twin actors automatically load visual models from SpacetimeDB associations on spawn. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Visual Models")
	bool bAutoLoadVisualModels = true;

	/** When enabled (default), `core.project_surface` rows render as ASurfaceActors —
	 *  georeferenced terrain, pit shells and haul roads that no twin places. The one
	 *  kill switch for the surface stack; layer order, enabled and clipping are all row
	 *  data and must not grow a second opinion in the client. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Visual Models")
	bool bSpawnProjectSurfaces = true;

	/** Maximum number of USD files to load concurrently. Higher values finish faster but cause longer frame hitches. Lower values keep the UI responsive with a progress indicator between loads. Set to 0 for unlimited (all files load simultaneously). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Visual Models",
		meta = (ClampMin = "0", UIMin = "0", UIMax = "10"))
	int32 MaxConcurrentUSDLoads = 1;

	//~ End Visual Model Settings

	//~ Begin Terrain Settings

	/** Collision channel used for terrain trace queries (snap/clamp to ground).
	 *  The plugin ships the "TerrainTrace" channel on GameTraceChannel1 (Config/Engine.ini),
	 *  so consumer projects need no DefaultEngine.ini entry; ground surfaces block it
	 *  automatically, other terrain actors (Cesium tilesets, FBX meshes) must be set to Block.
	 *  Set to None to disable terrain tracing. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Terrain")
	TEnumAsByte<ECollisionChannel> TerrainTraceChannel = ECC_GameTraceChannel1;

	//~ End Terrain Settings

	//~ Begin Camera Settings

	/** Default camera mode when the game starts. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera")
	ETurboTwinCameraMode DefaultCameraMode = ETurboTwinCameraMode::FreeLook;

	/**
	 * When enabled, MMB-pan input switches between ActorOrbit and FreeOrbit:
	 * - In ActorOrbit, pressing MMB unlocks to FreeOrbit (preserving the look-at point).
	 * - In FreeOrbit, releasing MMB after a pan that ends on a TwinActor snaps to it
	 *   via FlyToTwinThenOrbit (same path as click-twin -> orbit button).
	 * Disabled by default while the feel is being validated.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Camera")
	bool bEnableOrbitPanModeSwitch = true;

	//~ Begin Camera|Earth Orbit Settings

	/** Default orbit distance from Earth center (cm). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Earth Orbit")
	float EarthOrbitDefaultDistance = 1500000000.0f;

	/** Minimum orbit distance from Earth center (cm). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Earth Orbit")
	float EarthOrbitMinDistance = 700000000.0f;

	/** Maximum orbit distance from Earth center (cm). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Earth Orbit")
	float EarthOrbitMaxDistance = 5000000000.0f;

	/** How quickly position interpolates toward target (higher = snappier). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Earth Orbit")
	float EarthOrbitPositionInterpSpeed = 3.0f;

	/** Mouse input sensitivity for orbit rotation. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Earth Orbit")
	float EarthOrbitInputSensitivity = 1.0f;

	/** Exponential zoom rate — fraction per scroll tick. One tick scales distance by exp(+/-value). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Earth Orbit")
	float EarthOrbitZoomSensitivity = 0.15f;

	//~ End Camera|Earth Orbit Settings

	//~ Begin Globe Selector Settings (the bootstrap map's project selector and its dive)

	/** Seconds the Earth Orbit camera takes to turn to a project picked with the arrows or a pin
	 *  (sets the orbit's interpolation speed while the selector shows; the orbit distance stays). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Globe Selector", meta = (ClampMin = "0.1", Units = "s"))
	float GlobeRefocusSeconds = 1.5f;

	/** Earth Orbit auto-rotation (degrees per second) once the selector has been idle for GlobeIdleRotateDelaySeconds. Any input stops it. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Globe Selector")
	float GlobeIdleRotateSpeed = 2.0f;

	/** Seconds without any input (key, mouse move, click, wheel) before the selector starts turning the globe. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Globe Selector", meta = (ClampMin = "0.0", Units = "s"))
	float GlobeIdleRotateDelaySeconds = 10.0f;

	/** Seconds the idle turn takes to ease a zoomed-in camera back out to the Earth Orbit default distance (the start-of-play zoom). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Globe Selector", meta = (ClampMin = "0.1", Units = "s"))
	float GlobeIdleZoomOutSeconds = 10.0f;

	/** Seconds the camera takes after Confirm to turn straight down over the site, at its current
	 *  height; the loading-driven descent starts from there. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Globe Selector", meta = (ClampMin = "0.1", Units = "s"))
	float GlobeDiveFlyInSeconds = 1.5f;

	/** Altitude above the site (m) the descent reaches when loading is done (log scale from the camera's height at Confirm). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Globe Selector", meta = (ClampMin = "1.0", Units = "m"))
	float GlobeDiveBottomAltitude = 2000.0f;

	/** Seconds of the final approach once the level is ready, from GlobeDiveBottomAltitude to GlobeDiveFinalAltitude. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Globe Selector", meta = (ClampMin = "0.1", Units = "s"))
	float GlobeDiveFinalApproachSeconds = 2.0f;

	/** Altitude above the site's elevation (m) where the final approach ends: the site is recognizable, the missing buildings are not. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Globe Selector", meta = (ClampMin = "1.0", Units = "m"))
	float GlobeDiveFinalAltitude = 500.0f;

	/** Camera pitch (degrees, negative looks down) at the end of the final approach. The dive looks straight down until then. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Globe Selector", meta = (ClampMin = "-89.0", ClampMax = "-1.0"))
	float GlobeDiveFinalPitch = -45.0f;

	/** Seconds the screen takes to fade to black before the project level opens. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Globe Selector", meta = (ClampMin = "0.0", Units = "s"))
	float GlobeFadeOutSeconds = 0.6f;

	/** Seconds the project level takes to fade in once its map is up. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Globe Selector", meta = (ClampMin = "0.0", Units = "s"))
	float GlobeFadeInSeconds = 0.8f;

	/** Field of view (degrees) the dive brakes back to in the final approach. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Globe Selector", meta = (ClampMin = "5.0", ClampMax = "170.0"))
	float GlobeDiveFovMin = 70.0f;

	/** Field of view (degrees) of the fast phase: the fly-in widens to it and the descent keeps it (the speed effect). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Globe Selector", meta = (ClampMin = "5.0", ClampMax = "170.0"))
	float GlobeDiveFovMax = 100.0f;

	//~ End Globe Selector Settings

	//~ Begin Camera|Actor Orbit Settings

	/** Default orbit distance from target actor (cm). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Actor Orbit")
	float ActorOrbitDefaultDistance = 50000.0f;

	/** Minimum orbit distance from target actor (cm). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Actor Orbit")
	float ActorOrbitMinDistance = 10000.0f;

	/** Maximum orbit distance from target actor (cm). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Actor Orbit")
	float ActorOrbitMaxDistance = 500000.0f;

	/** How quickly position interpolates toward target (higher = snappier). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Actor Orbit")
	float ActorOrbitPositionInterpSpeed = 3.0f;

	/** Mouse input sensitivity for orbit rotation. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Actor Orbit")
	float ActorOrbitInputSensitivity = 1.0f;

	/** Exponential zoom rate — fraction per scroll tick. One tick scales distance by exp(+/-value). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Actor Orbit")
	float ActorOrbitZoomSensitivity = 0.15f;

	/** Minimum pitch angle for actor orbit (degrees). Use values > -89 to prevent camera going underground. Ignored when bActorOrbitClampPitch is false. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Actor Orbit",
		meta = (ClampMin = "-89", ClampMax = "89", EditCondition = "bActorOrbitClampPitch"))
	float ActorOrbitMinPitchAngle = -89.0f;

	/** Maximum pitch angle for actor orbit (degrees). Ignored when bActorOrbitClampPitch is false. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Actor Orbit",
		meta = (ClampMin = "-89", ClampMax = "89", EditCondition = "bActorOrbitClampPitch"))
	float ActorOrbitMaxPitchAngle = 89.0f;

	/**
	 * When true, actor-orbit pitch is clamped to [ActorOrbitMinPitchAngle, ActorOrbitMaxPitchAngle].
	 * Disable for full 360-degree rotation around floating targets (e.g. a spacecraft) where there's
	 * no ground plane to keep the camera above. The camera will appear inverted briefly when crossing
	 * the poles since roll stays at 0.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Actor Orbit")
	bool bActorOrbitClampPitch = true;

	//~ End Camera|Actor Orbit Settings

	//~ Begin Camera|Free Orbit Settings

	/** Default orbit distance from the pivot (cm) when entering FreeOrbit mode. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Free Orbit")
	float FreeOrbitDefaultDistance = 50000.0f;

	/** Minimum orbit distance from the pivot (cm). User-zoom limit; the active orbit can land outside this if needed. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Free Orbit")
	float FreeOrbitMinDistance = 1000.0f;

	/** Maximum orbit distance from the pivot (cm). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Free Orbit")
	float FreeOrbitMaxDistance = 5000000.0f;

	/** How quickly position interpolates toward target (higher = snappier). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Free Orbit")
	float FreeOrbitPositionInterpSpeed = 3.0f;

	/** Mouse input sensitivity for orbit yaw/pitch input. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Free Orbit")
	float FreeOrbitInputSensitivity = 1.0f;

	/** Exponential zoom rate — fraction per scroll tick. One tick scales distance by exp(+/-value). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Free Orbit")
	float FreeOrbitZoomSensitivity = 0.15f;

	/** Minimum pitch angle for free orbit (degrees). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Free Orbit",
		meta = (ClampMin = "-89", ClampMax = "89"))
	float FreeOrbitMinPitchAngle = -89.0f;

	/** Maximum pitch angle for free orbit (degrees). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Free Orbit",
		meta = (ClampMin = "-89", ClampMax = "89"))
	float FreeOrbitMaxPitchAngle = 89.0f;

	/** Pivot depth (cm) used when the cursor raycast misses the TerrainTraceChannel. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Free Orbit",
		meta = (ClampMin = "1.0"))
	float FreeOrbitFallbackDepth = 50000.0f;

	/** Pan sensitivity multiplier — how fast the pivot slides per input unit on MMB drag. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Free Orbit",
		meta = (ClampMin = "0.0"))
	float FreeOrbitPanSensitivity = 1.0f;

	/** Maximum trace distance (cm) for the cursor pivot raycast. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Free Orbit",
		meta = (ClampMin = "1000.0"))
	float FreeOrbitMaxTraceDistance = 100000000.0f;

	/** Whether the Free Orbit pivot dot marker is shown. Toggled live via the camera panel; per-user persistence goes through UCameraSettingsSaveGame, this ini value is only the project default. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|Free Orbit")
	bool bShowFreeOrbitPivotMarker = true;

	//~ End Camera|Free Orbit Settings

	//~ Begin Camera|FreeLook Settings

	/** Base WASD / scroll move speed in cm/s before the runtime speed multiplier is applied. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|FreeLook")
	float FreeLookBaseMoveSpeed = 2400.0f;

	/** Mouse look sensitivity multiplier applied to yaw / pitch input. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|FreeLook")
	float FreeLookMouseSensitivity = 1.0f;

	/** Scroll-wheel forward/back distance per tick = BaseMoveSpeed * SpeedMultiplier * ScrollMoveScale. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|FreeLook", meta = (ClampMin = "0.01"))
	float FreeLookScrollMoveScale = 0.5f;

	/** Lower bound for the runtime speed multiplier (adjusted via +/- keys or scroll in FreeLook). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|FreeLook", meta = (ClampMin = "0.001"))
	float FreeLookMinSpeedMultiplier = 0.1f;

	/** Upper bound for the runtime speed multiplier. Max effective speed = BaseMoveSpeed * this value. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|FreeLook", meta = (ClampMin = "1.0"))
	float FreeLookMaxSpeedMultiplier = 10.0f;

	/** Geometric factor applied per +/- key press (or scroll tick). E.g. 1.2 = +20% per press. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|FreeLook", meta = (ClampMin = "1.001"))
	float FreeLookSpeedAdjustFactor = 1.2f;

	//~ End Camera|FreeLook Settings

	//~ Begin Camera|First Person Settings

	/** Walk speed (cm/s) of the FirstPerson character pawn. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|First Person", meta = (ClampMin = "10.0"))
	float FirstPersonWalkSpeed = 1200.0f;

	/** Initial vertical velocity (cm/s) when the player presses Space to jump. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|First Person", meta = (ClampMin = "0.0"))
	float FirstPersonJumpVelocity = 600.0f;

	/** Capsule half-height (cm) — combined with radius defines the collision capsule. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|First Person", meta = (ClampMin = "10.0"))
	float FirstPersonCapsuleHalfHeight = 88.0f;

	/** Capsule radius (cm). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|First Person", meta = (ClampMin = "5.0"))
	float FirstPersonCapsuleRadius = 34.0f;

	/**
	 * Vertical offset (cm) from the capsule center to the camera (eye height). Total eye
	 * height above ground = HalfHeight + EyeHeightOffset; with the defaults this puts the
	 * camera ~152 cm above the floor (HalfHeight=88 + EyeOffset=64).
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|First Person")
	float FirstPersonEyeHeightOffset = 64.0f;

	/**
	 * Per-character gravity multiplier applied to UCharacterMovementComponent::GravityScale.
	 * 1.0 = real Earth gravity (-9.8 m/s²); higher values make jumps shorter and falls
	 * snappier. Cesium-georeferenced scenes often feel "floaty" at 1.0 because km-scale
	 * terrain dwarfs a realistic ~1.8 m jump — bump to ~2.5 for a crisper digital-twin
	 * walking feel without changing world gravity for other actors.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Camera|First Person", meta = (ClampMin = "0.1"))
	float FirstPersonGravityScale = 2.5f;

	//~ End Camera|First Person Settings

	//~ End Camera Settings

	//~ Begin Icon Clustering Settings

	/** Screen distance threshold to merge overlapping icons into a cluster (pixels). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Clustering")
	float ClusterMergeDistance = 10.0f;

	/** Screen distance threshold to split icons from a cluster (pixels). Should be larger than merge distance for hysteresis. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Clustering")
	float ClusterSplitDistance = 15.0f;

	/** Timer interval for cluster and distance-scaling updates (seconds). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Clustering",
		meta = (ClampMin = "0.05", ClampMax = "2.0"))
	float ClusterUpdateInterval = 0.25f;

	/** Minimum camera movement (world units) to trigger a cluster recompute. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Clustering")
	float ClusterCameraMovementThreshold = 5.0f;

	/** Draw size multiplier for cluster representative icons (relative to Far icon size). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Clustering",
		meta = (ClampMin = "1.0", ClampMax = "3.0"))
	float ClusterRepresentativeDrawSizeMultiplier = 1.25f;

	/** World-space radius (cm) within which twins are always clustered regardless of camera distance. Set to 0 to disable. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Clustering",
		meta = (ClampMin = "0.0"))
	float ClusterProximityRadius = 50.0f;

	/** Duration (seconds) for merge/split cluster animations. Set to 0 to disable animation. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Clustering",
		meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float ClusterAnimationDuration = 0.3f;

	/** Render opacity applied to every twin icon NOT in the expanded cluster while a
	    cluster is expanded (spiderfy or grid), so the fan-out reads clearly against
	    surrounding markers. 1.0 disables the dimming. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Clustering",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ExpandedClusterDimOpacity = 0.5f;

	//~ End Icon Clustering Settings

	//~ Begin Spiderfy Settings

	/** Max cluster size for spiderfy circle. Larger clusters use filterable grid popup. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Clustering|Spiderfy",
		meta = (ClampMin = "2", ClampMax = "20"))
	int32 SpiderfyMaxCount = 8;

	/** Screen-space radius (px) for spiderfy circle. Scaled with SpiderfyIconDrawSize
	    so the fanned-out 40px thumbnail icons don't overlap each other or the center. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Clustering|Spiderfy",
		meta = (ClampMin = "20.0", ClampMax = "200.0"))
	float SpiderfyRadius = 90.0f;

	/** Color of lines connecting cluster center to fanned-out members. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Clustering|Spiderfy")
	FLinearColor SpiderfyLineColor = FLinearColor(0.748775f, 0.8f, 0.766994f, 0.6f);

	/** Thickness of spiderfy connecting lines (px). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Clustering|Spiderfy",
		meta = (ClampMin = "0.5", ClampMax = "5.0"))
	float SpiderfyLineThickness = 1.5f;

	/** Duration (seconds) for spiderfy fan-out/fan-in animation. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Clustering|Spiderfy",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SpiderfyAnimationDuration = 0.35f;

	/** Draw size (pixels) for all icons when fanned out in spiderfy mode. Overrides
	    distance-based sizing for consistency. Sized so the model thumbnails shown on
	    fanned-out members are legible. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Clustering|Spiderfy",
		meta = (ClampMin = "8.0", ClampMax = "128.0"))
	float SpiderfyIconDrawSize = 40.0f;

	//~ End Spiderfy Settings

	//~ Begin Icon Distance Scaling Settings

	/** Beyond this distance (world units), icons shrink to the Far detail level. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Distance Scaling",
		meta = (ClampMin = "0.0"))
	float FarDistanceThreshold = 15000.0f;

	/** Within this distance (world units), icons use the Close detail level (full size). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Distance Scaling",
		meta = (ClampMin = "0.0"))
	float CloseDistanceThreshold = 5000.0f;

	/** Draw size (pixels) for icons at Far distance. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Distance Scaling",
		meta = (ClampMin = "8.0", ClampMax = "128.0"))
	float FarIconDrawSize = 18.0f;

	/** Draw size (pixels) for icons at Mid distance. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Distance Scaling",
		meta = (ClampMin = "8.0", ClampMax = "128.0"))
	float MidIconDrawSize = 25.0f;

	/** Draw size (pixels) for icons at Close distance. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Distance Scaling",
		meta = (ClampMin = "8.0", ClampMax = "128.0"))
	float CloseIconDrawSize = 35.0f;

	/** Icon color at Far distance. Also used for cluster indicator icons. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Distance Scaling")
	FLinearColor FarIconColor = FLinearColor(0.144128f, 0.630757f, 0.337164f, 0.15f);

	/** Icon color at Mid distance. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Distance Scaling")
	FLinearColor MidIconColor = FLinearColor(0.144128f, 0.630757f, 0.337164f, 0.5f);

	/** Icon color at Close distance. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Distance Scaling")
	FLinearColor CloseIconColor = FLinearColor(0.144128f, 0.630757f, 0.337164f, 1.0f);

	//~ End Icon Distance Scaling Settings

	//~ Begin Relationship Visualization Settings

	/** Color of INCOMING relationship lines — relationships where the selected twin is the
	 *  target (something points to it). Default: muted teal (#14b8a6), matching the web client. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Relationships")
	FLinearColor RelationshipIncomingColor = FLinearColor(FColor::FromHex(TEXT("14b8a6FF")));

	/** Color of OUTGOING relationship lines — relationships where the selected twin is the
	 *  source (it points to something). Default: industrial orange (#e07012), matching the web client. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Relationships")
	FLinearColor RelationshipOutgoingColor = FLinearColor(FColor::FromHex(TEXT("e07012FF")));

	/** Optional per-relationship-name color overrides, keyed by relationship name (e.g. "contains",
	 *  "locatedIn"). When a relationship's name has an entry here it wins over the incoming/outgoing
	 *  color. Leave empty to color purely by direction. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Relationships")
	TMap<FString, FLinearColor> RelationshipColorOverrides;

	/** Diameter (cm) of the relationship line tube. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Relationships",
		meta = (ClampMin = "0.5"))
	float RelationshipLineThicknessCm = 10.0f;

	/**
	 * Material used to draw in-world relationship lines (and their direction-flow
	 * pulses). Relationship lines annotate which twins relate to which; this is a
	 * separate concern from geo line-string highlights (e.g. roads/routes), so it
	 * has its own setting (`GeoLineHighlightMaterial`) even though both may point
	 * at the same depth-test-off overlay material if you want them to match.
	 * Slot-swapped onto the generated line/pulse meshes and wrapped in a dynamic
	 * material instance that drives Color/Emissive/Opacity parameters.
	 * Leave unset (None) to fall back to `GeoLineHighlightMaterial`, then the
	 * cable material, then an engine material.
	 * Default: /TurboTwin/Materials/M_HighlightOverlay_DepthTestOff
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Relationships")
	TSoftObjectPtr<UMaterialInterface> RelationshipLineMaterial;

	/** Animate bright pulses flowing ALONG each relationship line to show direction —
	 *  toward the related twin for outgoing, toward the selected twin for incoming. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Relationships|Direction Flow")
	bool bRelationshipFlowEnabled = true;

	/** Flow speed in full traversals per second (a pulse goes end-to-end this many times/sec). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Relationships|Direction Flow",
		meta = (ClampMin = "0.05", ClampMax = "5.0", EditCondition = "bRelationshipFlowEnabled"))
	float RelationshipFlowSpeed = 0.25f;

	/** Number of evenly-spaced pulses travelling along each line. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Relationships|Direction Flow",
		meta = (ClampMin = "1", ClampMax = "8", EditCondition = "bRelationshipFlowEnabled"))
	int32 RelationshipFlowPulseCount = 3;

	/** Diameter (cm) of each flowing pulse. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Relationships|Direction Flow",
		meta = (ClampMin = "1.0", EditCondition = "bRelationshipFlowEnabled"))
	float RelationshipFlowPulseSizeCm = 30.0f;

	/** Declutter mode for dense hubs: bow each relationship line into a vertical arc (instead of a
	 *  flat straight tube) and render it translucent with reduced glow. When one twin links to many
	 *  targets that sit close together, flat lines overlap into a bright starburst; arcs separate them
	 *  in 3D and the lower glow stops overlaps washing out to white. Toggle to A/B against straight lines. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Relationships|Declutter (Arcs)")
	bool bRelationshipArcedLines = false;

	/** Arc apex height as a fraction of the line's straight length — how high the bow rises at its
	 *  midpoint. 0.15 = a gentle 15%% bow; larger values arc higher. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Relationships|Declutter (Arcs)",
		meta = (ClampMin = "0.0", ClampMax = "1.0", EditCondition = "bRelationshipArcedLines"))
	float RelationshipArcHeightFactor = 0.15f;

	/** Upper clamp (cm) on the arc apex height, so very long lines don't bow absurdly high. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Relationships|Declutter (Arcs)",
		meta = (ClampMin = "10.0", EditCondition = "bRelationshipArcedLines"))
	float RelationshipArcMaxHeightCm = 2000.0f;

	/** Per-line height stagger (0..1): neighbouring lines bow to different heights so lines heading to
	 *  nearby targets separate vertically instead of stacking. 0 = every arc the same height. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Relationships|Declutter (Arcs)",
		meta = (ClampMin = "0.0", ClampMax = "1.0", EditCondition = "bRelationshipArcedLines"))
	float RelationshipArcHeightVariance = 0.5f;

	/** Line opacity in arc/declutter mode (0..1). Below 1 the depth-test-off lines become translucent
	 *  so overlaps blend instead of saturating to solid white. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Relationships|Declutter (Arcs)",
		meta = (ClampMin = "0.05", ClampMax = "1.0", EditCondition = "bRelationshipArcedLines"))
	float RelationshipArcLineOpacity = 0.55f;

	/** Emissive intensity in arc/declutter mode. The straight-line look uses ~40 (HDR glow); this
	 *  lowers it so dense bundles don't bloom into a white blob. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Relationships|Declutter (Arcs)",
		meta = (ClampMin = "1.0", ClampMax = "40.0", EditCondition = "bRelationshipArcedLines"))
	float RelationshipArcEmissiveIntensity = 8.0f;

	//~ End Relationship Visualization Settings

	//~ Begin Icon Occlusion Settings

	/**
	 * Max camera->twin line traces performed per occlusion update tick. Twins beyond
	 * this count are evaluated on later ticks (round-robin), so a higher value makes
	 * occlusion more responsive in dense scenes at a small CPU cost. Occlusion culling
	 * itself is toggled at runtime via the marker controls.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Icon Occlusion",
		meta = (ClampMin = "1", ClampMax = "1024"))
	int32 MaxOcclusionTracesPerTick = 64;

	//~ End Icon Occlusion Settings

	//~ Begin Route Highlighting Settings

	/** Rendering method for route/road highlights (e.g., road centerlines). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Route Highlighting")
	ERouteHighlightRenderMethod RouteHighlightRenderMethod = ERouteHighlightRenderMethod::SplineMesh;

	/**
	 * Tube radius (cm) of geospatial line strings (roads, routes).
	 * Shown under "Geospatial"; the config key keeps its historical name so
	 * existing ini overrides still apply.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Geospatial",
		meta = (DisplayName = "Line Radius", ClampMin = "1.0", ClampMax = "1000.0"))
	float RouteHighlightThickness = 30.0f;

	/** Height offset above terrain for route highlights (cm). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Route Highlighting",
		meta = (ClampMin = "0.0"))
	float RouteHighlightHeightOffset = 50.0f;

	//~ End Route Highlighting Settings

	//~ Begin Geospatial Settings

	/**
	 * Default colour of twins' geospatial shapes (lines, points, polygons) when the
	 * twin is not selected; a selected twin uses its model colour instead.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Geospatial")
	FLinearColor GeoDefaultColor = FLinearColor(0.0f, 0.6f, 1.0f, 0.5f);

	/** Sphere radius (cm) of geospatial point markers. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Geospatial",
		meta = (ClampMin = "1.0", ClampMax = "10000.0"))
	float GeoPointRadius = 50.0f;

	/**
	 * Material for geospatial line strings. Code drives its `Color` (vector) and
	 * `EmissiveStrength` (scalar, the authored value is the baseline) parameters.
	 * Leave unset (None) to fall back to an engine material.
	 * Default: /TurboTwin/Materials/M_Cable
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Geospatial")
	TSoftObjectPtr<UMaterialInterface> GeoLineMaterial;

	/**
	 * `GeoLineMaterial` with the depth test on, same parameters. Lines use it while the
	 * marker panel's occlusion setting hides markers behind geometry, so a line behind a
	 * wall or a hillside is not drawn. Depth test is a material property, not a
	 * parameter, hence a second material.
	 * Leave unset (None) to keep lines on top in every mode.
	 * Default: /TurboTwin/Materials/M_Cable_DepthTested
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Geospatial")
	TSoftObjectPtr<UMaterialInterface> GeoLineDepthTestedMaterial;

	/** Length (cm) of one spline mesh segment of a geo line string; every segment is a draw
	 *  call. The Low and Medium graphics presets raise it at runtime. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Geospatial",
		meta = (ClampMin = "10.0"))
	float GeoLineSegmentLengthCm = 200.0f;

	/** Camera distance (cm) beyond which geo line segments are not drawn. 0 = no limit.
	 *  The Low and Medium graphics presets cap it at runtime. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Geospatial",
		meta = (ClampMin = "0.0"))
	float GeoLineCullDistanceCm = 0.0f;

	//~ End Geospatial Settings

	//~ Begin Relationship Cascade Settings

	// RelationshipCascadeRules removed: rules now live in the SpacetimeDB
	// core module table (relationship_cascade_rule) and are read at runtime
	// by UTwinRelationshipCascadeSubsystem.

	//~ End Relationship Cascade Settings

	//~ Begin Materials Settings

	// Policy: every material below can be left unset (None). When unset, the
	// corresponding visual effect skips its slot-swap / load step and the
	// underlying mesh material is left untouched. This applies even to
	// effects whose entire purpose is the swap (Transparent / Wireframe
	// cascades) -- the rule still fires (traversal, logs) but no material
	// change is applied.

	/**
	 * Material applied to twins when the relationship cascade Transparent effect fires.
	 * Slot-swapped onto every UMeshComponent of the visual model. Authored opacity
	 * and color are kept unless the cascade rule overrides them.
	 * Leave unset (None) to skip the slot swap entirely.
	 * Default: /TurboTwin/Materials/M_Transparant
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Cascade Effects")
	TSoftObjectPtr<UMaterialInterface> CascadeTransparentMaterial;

	/**
	 * Material applied to twins when the relationship cascade Wireframe effect fires.
	 * Slot-swapped onto every UMeshComponent of the visual model.
	 * On targets with a Nanite mesh it is used only when it is Nanite-safe: opaque or
	 * masked, with the material Wireframe flag off (Nanite ignores that flag and drops
	 * translucency). Otherwise those targets get the Highlight effect instead.
	 * Leave unset (None) to skip the slot swap entirely.
	 * Default: /TurboTwin/Materials/M_Wireframe
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Cascade Effects")
	TSoftObjectPtr<UMaterialInterface> CascadeWireframeMaterial;

	/**
	 * Fallback material for in-world relationship lines when
	 * `RelationshipLineMaterial` is unset (see there). Geo line strings no longer
	 * use it: they have their own materials (`GeoLineMaterial`, `GeoLineDepthTestedMaterial`).
	 * Exposes Color/Opacity/Intensity/FresnelPower parameters.
	 * Default: /TurboTwin/Materials/M_HighlightOverlay_DepthTestOff
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Highlight")
	TSoftObjectPtr<UMaterialInterface> GeoLineHighlightMaterial;

	/**
	 * Material for the line a client draws along a dynamic twin's recent location history
	 * (where it has driven). The client drives a vector "Color" and a scalar "Opacity" through a
	 * dynamic instance; a material without them still renders, untinted and unfaded.
	 * Age fade: the line is one instanced mesh, one instance per segment, and each segment's
	 * opacity (LocationTrailLineMinOpacity at the oldest end to LocationTrailLineMaxOpacity at the
	 * vehicle) is written to per-instance custom data float 0. Read it with a PerInstanceCustomData
	 * node (Data Index 0) and use it as the opacity. A material that does not read it gets the
	 * uniform "Opacity" parameter, set to LocationTrailLineMaxOpacity.
	 * Needs the usage flag "Used with Instanced Static Meshes" (the line is one instanced mesh);
	 * without it the line renders in the grey default material.
	 * Default: /TurboTwin/Materials/LocationLine/M_LocationLines
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Location Trail")
	TSoftObjectPtr<UMaterialInterface> LocationTrailLineMaterial;

	/**
	 * Material for the ghost copies of a twin's asset placed along its location trail. Applied to
	 * every material slot of every copied mesh; "Color" and "Opacity" as for the line (older
	 * ghosts get a lower Opacity).
	 * Needs the usage flags "Used with Skeletal Mesh" (rigged assets) and "Used with Instanced
	 * Static Meshes" (instanced assets); without them those parts render in the grey default
	 * material. Nanite is not needed: ghost copies render their non-Nanite fallback mesh.
	 * Default: /TurboTwin/Materials/LocationLine/M_LocationGhost
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Location Trail")
	TSoftObjectPtr<UMaterialInterface> LocationTrailGhostMaterial;

	/**
	 * Tint of the location trail line (the line material's "Color" parameter) until the twin's
	 * model colour (the one its map marker uses) is known, and on the look-dev preview.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Location Trail")
	FLinearColor LocationTrailLineColor = FLinearColor(FColor(0xE0, 0x70, 0x12));

	/**
	 * Opacity of the line at the vehicle (newest segment). Older segments lerp down to
	 * LocationTrailLineMinOpacity; delivered per segment as custom data float 0 (see
	 * LocationTrailLineMaterial), and as the uniform "Opacity" parameter for materials that do not read it.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Location Trail", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LocationTrailLineMaxOpacity = 0.35f;

	/**
	 * Opacity of the line's oldest segment. At 0 the tail dissolves: a segment is already
	 * invisible when its points age out of the window, so it is never cut off visibly.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Location Trail", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LocationTrailLineMinOpacity = 0.0f;

	/**
	 * Tint of the ghost copies along the trail (the ghost material's "Color" parameter) until the
	 * twin's model colour (the one its map marker uses) is known, and on the look-dev preview.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Location Trail")
	FLinearColor LocationTrailGhostColor = FLinearColor(FColor(0xE0, 0x70, 0x12));

	/**
	 * Opacity of the newest ghost (the ghost material's "Opacity" parameter). Ghosts in between
	 * are lerped by age down to LocationTrailGhostMinOpacity at the oldest, so recent positions
	 * stand out and old ones recede. Fading in and out of existence multiplies on top.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Location Trail", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LocationTrailGhostMaxOpacity = 0.5f;

	/** Opacity of the oldest ghost on the trail; see LocationTrailGhostMaxOpacity. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Location Trail", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LocationTrailGhostMinOpacity = 0.1f;

	/** Emissive multiplier for line and ghosts (the materials' "Intensity" parameter; HDR so the tint survives exposure). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Location Trail", meta = (ClampMin = "0.0"))
	float LocationTrailEmissiveIntensity = 6.0f;

	/** Thickness of the location trail line (cm). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Location Trail|Line", meta = (ClampMin = "1.0"))
	float LocationTrailLineThicknessCm = 15.0f;

	/** Trail points closer than this (m) are merged into one line vertex, so a parked vehicle does not stack segments. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Location Trail|Line", meta = (ClampMin = "0.0"))
	float LocationTrailLineVertexSpacingMeters = 2.0f;

	/** Place ghost copies of the twin's asset along its trail. Off: the line only. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Location Trail|Ghost Spawning")
	bool bLocationTrailSpawnGhosts = true;

	/**
	 * Most ghosts one trail shows. New ghosts are dropped at the newest positions as the vehicle
	 * moves on; over the cap the oldest ghosts disappear. Placed ghosts never move.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Location Trail|Ghost Spawning", meta = (ClampMin = "0", EditCondition = "bLocationTrailSpawnGhosts"))
	int32 LocationTrailMaxGhosts = 20;

	/**
	 * Distance (m) a ghost keeps from every other ghost on top of the asset's size (its bounds
	 * diameter), so a vehicle reversing in one spot leaves one ghost there, not a heap.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Location Trail|Ghost Spawning", meta = (ClampMin = "0.0", EditCondition = "bLocationTrailSpawnGhosts"))
	float LocationTrailGhostMarginMeters = 3.0f;

	/**
	 * A ghost only blocks a new one nearby when their headings are within this many degrees, so a
	 * vehicle reversing or idling in one spot leaves one ghost, while one coming back the other
	 * way after a U-turn still gets ghosts on the return lane. 180 = distance alone decides.
	 * Whatever the headings, two ghosts whose asset footprints would overlap never both stand.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Location Trail|Ghost Spawning", meta = (ClampMin = "0.0", ClampMax = "180.0", EditCondition = "bLocationTrailSpawnGhosts"))
	float LocationTrailGhostHeadingToleranceDegrees = 90.0f;

	/** Fixed ghost spacing (m) instead of asset size + margin. 0 = derive it from the asset. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Location Trail|Ghost Spawning", meta = (ClampMin = "0.0", EditCondition = "bLocationTrailSpawnGhosts"))
	float LocationTrailFixedGhostSpacingMeters = 0.0f;

	/**
	 * Seconds a ghost takes to fade in when placed and to fade out when it is dropped (aged out,
	 * pushed out by the cap, ghosts switched off) or the vehicle stands on it. 0 = appear and vanish at once.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Location Trail|Ghost Spawning", meta = (ClampMin = "0.0", EditCondition = "bLocationTrailSpawnGhosts"))
	float LocationTrailGhostFadeSeconds = 1.0f;

	/** Hide a ghost while the live vehicle stands within the ghost spacing of it (shown again when it drives on). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Location Trail|Ghost Spawning", meta = (EditCondition = "bLocationTrailSpawnGhosts"))
	bool bLocationTrailHideGhostsUnderVehicle = true;

	/**
	 * Window a client requests for a twin's telemetry history (telemetry_window), in minutes
	 * back from now. Drives e.g. the sparklines of a twin info panel.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Telemetry History", meta = (ClampMin = "1"))
	int32 TelemetryHistoryMinutes = 10;

	/** Points per stream requested over that window, evenly spaced (0 = every change). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Telemetry History", meta = (ClampMin = "0"))
	int32 TelemetryHistorySamples = 60;

	/** Window a client requests for a twin's location history (transform_window), in minutes; e.g. a location trail. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Telemetry History", meta = (ClampMin = "1"))
	int32 LocationHistoryMinutes = 10;

	/** Location points requested over that window, evenly spaced (0 = every change). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Telemetry History", meta = (ClampMin = "0"))
	int32 LocationHistorySamples = 300;

	/**
	 * Post-process material that draws the twin highlight visual. Reads
	 * CustomDepth + Stencil (highlight writes stencil bit 1, so values 2 or 3
	 * — value 3 means highlighted AND selected). The TwinHighlightSubsystem
	 * pushes these parameters to the MID every tick (missing ones are
	 * silently ignored):
	 *   - Color         (Vector)  per-highlight tint from FHighlightParams::Color
	 *   - Intensity     (Scalar)  FHighlightParams::Intensity * PulseAlpha
	 *   - Opacity       (Scalar)  FHighlightParams::Opacity   * PulseAlpha
	 *   - FresnelPower  (Scalar)  FHighlightParams::FresnelPower
	 * PulseAlpha is a cosine 0..1 driven by FHighlightParams::PulseFrequencyHz
	 * (1.0 when bPulse is false). Multiplying it into Intensity and Opacity
	 * inside the material gives the pulse without a Time node in the graph.
	 *
	 * NOTE: this is a global post-process material — all active highlights
	 * share one set of parameters. If multiple highlights are active in the
	 * same frame, whichever is iterated last per tick wins on color and
	 * intensity. The material is responsible for masking against the stencil
	 * so non-highlighted meshes are untouched.
	 *
	 * Leave unset (None) to skip the highlight post-process entirely (no
	 * visible effect even though the stencil still gets written).
	 * Default: /TurboTwin/Materials/PP_TwinHighlight
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Highlight")
	TSoftObjectPtr<UMaterialInterface> TwinHighlightPostProcessMaterial;

	/**
	 * Material slot-swapped onto a twin's visual model meshes when the twin is
	 * SELECTED (in addition to the outline post-process). Mirrors the highlight
	 * subsystem's swap pattern -- originals are snapshotted on select and
	 * restored on deselect. Exposes a SelectionColor vector parameter if the
	 * material defines one (otherwise the swap just changes appearance to the
	 * material's authored look).
	 * Leave unset (None) to render selection as outline-only with no material
	 * change. This is the recommended default.
	 * Default: None (outline-only).
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Selection")
	TSoftObjectPtr<UMaterialInterface> SelectionMaterial;

	/**
	 * Post-process material that draws the selection outline. Reads CustomDepth +
	 * Stencil (selection writes stencil bit 0). Exposes an OutlineColor vector
	 * parameter set via SetSelectionOutlineColor.
	 * Leave unset (None) to skip the outline post-process entirely.
	 * Default: /TurboTwin/Materials/PP_SelectionOutline
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Selection")
	TSoftObjectPtr<UMaterialInterface> SelectionOutlinePostProcessMaterial;

	/**
	 * Translucent fill material for the on-demand download bounds box (the preview
	 * shown while a pak downloads). Tinted per-model (the map-icon color) via a
	 * `BoxColor` vector param and filled 0→1 via a `Progress` scalar param. Leave
	 * unset to fall back to the wireframe debug box.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Visual Model",
		meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	TSoftObjectPtr<UMaterialInterface> DownloadBoundsMaterial;

	//~ End Materials Settings

	/**
	 * Push-to-talk voice input (UTurboTwinVoiceCaptureSubsystem). When off,
	 * StartCapture refuses, so a project can ship the capture code before every
	 * multiplayer database it talks to has the voice procedures.
	 * Default: off.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Voice Input")
	bool bVoiceInputEnabled = false;

	/**
	 * The admin UI: the menu (World, Models, Twins) and the log panel of the default
	 * HUD (ATurboTwinHUD), and the move gizmo of UTwinInteractionTool on a selected
	 * twin. Off gives the minimal viewer UI: connection strip, player list, HUD
	 * options and the twin details panel.
	 * Default: off.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "UI")
	bool bEnableAdminUI = false;
};
