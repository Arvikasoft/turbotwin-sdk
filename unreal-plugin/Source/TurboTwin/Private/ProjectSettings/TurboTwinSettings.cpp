// Copyright 2026 Arvikasoft.

#include "ProjectSettings/TurboTwinSettings.h"

#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/App.h"

UTurboTwinSettings::UTurboTwinSettings()
	: bAutoSpawnTwinsOnSessionReady(true)
	, bAutoSetupGeoReferencingOnSessionReady(true)
	// Remote avatar defaults: engine sphere + BasicShapeMaterial (has the "Color" param).
	, RemoteAvatarMesh(FSoftObjectPath(TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	, RemoteAvatarMaterial(FSoftObjectPath(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	, RemoteAvatarScale(0.7, 0.7, 1.8)
	// Order matches the header declaration order (RelationshipLineMaterial is declared
	// in the Relationships section, before the Materials section) to avoid C5038.
	, RelationshipLineMaterial(FSoftObjectPath(TEXT("/TurboTwin/Materials/M_HighlightOverlay_DepthTestOff.M_HighlightOverlay_DepthTestOff")))
	// Geospatial section sits between Relationships and Materials in the header.
	, GeoLineMaterial(FSoftObjectPath(TEXT("/TurboTwin/Materials/M_Cable.M_Cable")))
	, GeoLineDepthTestedMaterial(FSoftObjectPath(TEXT("/TurboTwin/Materials/M_Cable_DepthTested.M_Cable_DepthTested")))
	, CascadeTransparentMaterial(FSoftObjectPath(TEXT("/TurboTwin/Materials/M_Transparant.M_Transparant")))
	, CascadeWireframeMaterial(FSoftObjectPath(TEXT("/TurboTwin/Materials/M_Wireframe.M_Wireframe")))
	, GeoLineHighlightMaterial(FSoftObjectPath(TEXT("/TurboTwin/Materials/M_HighlightOverlay_DepthTestOff.M_HighlightOverlay_DepthTestOff")))
	, LocationTrailLineMaterial(FSoftObjectPath(TEXT("/TurboTwin/Materials/LocationLine/M_LocationLines.M_LocationLines")))
	, LocationTrailGhostMaterial(FSoftObjectPath(TEXT("/TurboTwin/Materials/LocationLine/M_LocationGhost.M_LocationGhost")))
	, TwinHighlightPostProcessMaterial(FSoftObjectPath(TEXT("/TurboTwin/Materials/PP_TwinHighlight.PP_TwinHighlight")))
	, SelectionOutlinePostProcessMaterial(FSoftObjectPath(TEXT("/TurboTwin/Materials/PP_SelectionOutline.PP_SelectionOutline")))
	// Default download bounds-box fill material (per-model translucent preview shown
	// while a pak downloads). Resolves once the asset exists; the component falls back
	// to a wireframe debug box when it's missing/unset. Declared last in the header.
	, DownloadBoundsMaterial(FSoftObjectPath(TEXT("/TurboTwin/Materials/M_DownloadBoundsFill.M_DownloadBoundsFill")))
{
	// A new project shows its twins with no setup. Set in the body, not the initializer
	// list, so the header's declaration order does not matter (C5038). An ini line with
	// an empty value still means "do not spawn twins of this location mode".
	DefaultStaticTwinClass = TSoftClassPtr<ATwinActor>(FSoftObjectPath(TEXT("/Script/TurboTwin.TTwinActor")));
	DefaultDynamicTwinClass = TSoftClassPtr<ATwinActor>(FSoftObjectPath(TEXT("/Script/TurboTwin.TTwinActor")));

	// Relationship line colors — match the web client graph palette by default.
	RelationshipIncomingColor = FLinearColor(FColor::FromHex(TEXT("14b8a6FF"))); // muted teal
	RelationshipOutgoingColor = FLinearColor(FColor::FromHex(TEXT("e07012FF"))); // industrial orange
}

UTurboTwinSettings* UTurboTwinSettings::Get()
{
	UTurboTwinSettings* Settings = GetMutableDefault<UTurboTwinSettings>();

	static bool bPakDirChecked = false;
	if (!bPakDirChecked)
	{
		bPakDirChecked = true;

		// Ensure the pak directory exists so users can drop paks there without manual setup.
		const FString PakDir = Settings->GetPakDirectory();
		if (!FPaths::DirectoryExists(PakDir))
		{
			if (IFileManager::Get().MakeDirectory(*PakDir, /*Tree=*/true))
			{
				UE_LOG(LogTemp, Log, TEXT("[TurboTwin] Created pak directory: %s"), *PakDir);
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("[TurboTwin] Failed to create pak directory: %s"), *PakDir);
			}
		}
	}

	return Settings;
}

FString UTurboTwinSettings::GetPakDirectory() const
{
	// Fixed location: {ProjectDir}/TurboTwin/Paks. Living outside Content/
	// keeps these external mod paks out of the cooker's asset-registry scan,
	// which rejects unversioned cooked artifacts.
	return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("TurboTwin"), TEXT("Paks")));
}

FString UTurboTwinSettings::GetDownloadCacheDirectory() const
{
	// Runtime download cache root: %LOCALAPPDATA%/{ProjectName}/Saved/TurboTwin, the
	// Saved dir Unreal itself uses for installed builds (FApp::IsInstalled, true for
	// Shipping desktop builds). Spelled out here so every build configuration shares
	// it: a Development package keeps Saved/ inside its install folder, and the
	// launcher installs every app version into its own Apps/{app_id}/v{N}/, so a
	// cache under ProjectSavedDir re-downloaded every level pak and model on each
	// app update. Entries are content-addressed ({asset_id}/{hash}.ext), so
	// versions share them safely.
	//
	// Deliberately NOT under {ProjectDir}/TurboTwin/. That whole tree is staged
	// into packaged builds (DirectoriesToAlwaysStageAsNonUFS), and its Paks/
	// subtree is also what the launcher's `package-on-demand` publisher walks, so
	// a cache living there ships every downloaded pak/model inside the build AND
	// offers them back to the publisher as sidecar-less upload candidates, which
	// fail the mandatory .mount check.
	return FPaths::ConvertRelativePathToFull(FPaths::Combine(
		FPlatformProcess::UserSettingsDir(), FApp::GetProjectName(), TEXT("Saved"), TEXT("TurboTwin")));
}

FString UTurboTwinSettings::GetLegacyInProjectCacheDirectory() const
{
	// Where the download caches lived before they moved under Saved/. Kept only so
	// the runtime can name it in a "delete this" warning: leftovers here are still
	// staged into packaged builds by any project that stages TurboTwin/.
	return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("TurboTwin")));
}
