// Copyright 2026 Arvikasoft.

// UTurboTwinAssetMountSubsystem's glTF mesh cache (RequestGltfMesh): one runtime Interchange
// import per asset, format and version, shared by every twin.

#include "System/AssetMountSubsystem.h"

#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "System/TurboTwinGltf.h"
#include "UObject/Package.h"
#include "UObject/UObjectHash.h"
#include "USDMeshCacheTypes.h"

// A named namespace, not an anonymous one: a unity build puts this file and
// AssetMountSubsystem.cpp in one translation unit, where same-named anonymous helpers collide.
namespace AssetMountGltf
{
	/** Key of a per-(asset, format) map entry.
	 *  A copy of RenditionKey in AssetMountSubsystem.cpp (anonymous namespace, not visible
	 *  here); keep the copies in step. */
	FString RenditionKey(int64 AssetId, const FString& Format)
	{
		return FString::Printf(TEXT("%lld|%s"), AssetId, *Format.ToLower());
	}

	/** Key of an import: a combined one (surfaces) and a per-node one (twins) are separate. */
	FString DecodeKey(int64 AssetId, const FString& Format, bool bCombined)
	{
		return RenditionKey(AssetId, Format) + (bCombined ? TEXT("|combined") : TEXT(""));
	}

	/** The RenditionKey a decode key was made from (downloads and FailedLoads use it). */
	FString RenditionKeyOf(const FString& DecodeKey)
	{
		return DecodeKey.EndsWith(TEXT("|combined")) ? DecodeKey.LeftChop(9) : DecodeKey;
	}

	/** Let GC free a glTF import: Interchange makes every mesh, texture and material
	 *  RF_Standalone, which no UPROPERTY release undoes. Everything under @p ContentPath goes
	 *  once nothing references it any more (the old twins tear down on the version event). */
	void ReleaseGltfImport(const FString& ContentPath)
	{
		// Collected first, so the per-package walk does not run inside the class walk.
		const FString Prefix = ContentPath + TEXT("/");
		TArray<UObject*> Packages;
		GetObjectsOfClass(UPackage::StaticClass(), Packages, /*bIncludeDerivedClasses=*/false);
		for (UObject* Object : Packages)
		{
			UPackage* Package = static_cast<UPackage*>(Object);
			if (!Package->GetName().StartsWith(Prefix))
			{
				continue;
			}
			ForEachObjectWithPackage(Package, [](UObject* Inner)
			{
				Inner->ClearFlags(RF_Standalone);
				return true;
			});
		}
	}
}

void UTurboTwinAssetMountSubsystem::RequestGltfMesh(int64 AssetId, const FString& Format, FOnAssetMountReady Callback, bool bCombined)
{
	if (!TurboTwinGltf::IsFormat(Format))
	{
		Callback.ExecuteIfBound(false, FString::Printf(TEXT("'%s' is not a glTF rendition."), *Format));
		return;
	}
	if (!TurboTwinGltf::IsAvailable())
	{
		// The choke point of every import: a caller that skipped CanLoadRendition must not end the process.
		Callback.ExecuteIfBound(false, TEXT("this build has no renderer, so it cannot import a glTF at runtime."));
		return;
	}
	const FString Key = AssetMountGltf::DecodeKey(AssetId, Format, bCombined);

	// Fast path: imported, and still the version the store serves (0 = the rows are mid-reconnect).
	const uint64* DecodedVersion = GltfMeshVersionIds.Find(Key);
	const uint64 CurrentVersion = GetCurrentVersionId(AssetId, Format);
	if (DecodedVersion && GltfMeshes.Contains(Key) && (CurrentVersion == 0 || *DecodedVersion == CurrentVersion))
	{
		Callback.ExecuteIfBound(true, FString());
		return;
	}

	// One import per key. A request for another version than the running one waits for it, then
	// asks again: that misses the fast path and imports the version the store serves now.
	if (FGltfDecode* Existing = GltfDecodes.Find(Key))
	{
		if (Existing->VersionId != 0 && CurrentVersion != 0 && Existing->VersionId != CurrentVersion)
		{
			Existing->Waiters.Add(FOnAssetMountReady::CreateWeakLambda(this,
				[this, AssetId, Format, bCombined, Callback = MoveTemp(Callback)](bool, const FString& Error)
				{
					if (bDraining)
					{
						Callback.ExecuteIfBound(false, Error);
					}
					else
					{
						RequestGltfMesh(AssetId, Format, Callback, bCombined);
					}
				}));
			return;
		}
		Existing->Waiters.Add(MoveTemp(Callback));
		return;
	}
	FGltfDecode& Decode = GltfDecodes.Add(Key);
	Decode.VersionId = CurrentVersion;
	Decode.Waiters.Add(MoveTemp(Callback));

	FOnAssetMountReady OnFile = FOnAssetMountReady::CreateWeakLambda(this,
		[this, AssetId, Format, Key, bCombined](bool bSuccess, const FString& Error)
		{
			if (!bSuccess)
			{
				FinishGltfDecode(Key, false, Error, /*bPermanent=*/false); // the download layer notes its own permanent failures
				return;
			}
			StartGltfDecode(AssetId, Format, bCombined);
		});
	// A glb is one file; a gltf reads its .bin and textures from beside it.
	if (Format.Equals(TEXT("gltf"), ESearchCase::IgnoreCase))
	{
		RequestRenditionFolder(AssetId, Format, MoveTemp(OnFile));
	}
	else
	{
		RequestRenditionFile(AssetId, Format, MoveTemp(OnFile));
	}
}

bool UTurboTwinAssetMountSubsystem::GetLoadedGltfMesh(int64 AssetId, const FString& Format, FUSDMeshData& OutMeshData, bool bCombined) const
{
	const FString Key = AssetMountGltf::DecodeKey(AssetId, Format, bCombined);
	const FUSDMeshData* Mesh = GltfMeshes.Find(Key);
	if (!Mesh || !GltfMeshVersionIds.Contains(Key))
	{
		return false;
	}
	OutMeshData = *Mesh;
	return true;
}

void UTurboTwinAssetMountSubsystem::StartGltfDecode(int64 AssetId, const FString& Format, bool bCombined)
{
	const FString Key = AssetMountGltf::DecodeKey(AssetId, Format, bCombined);
	const FString FileKey = AssetMountGltf::RenditionKey(AssetId, Format);
	FGltfDecode* Decode = GltfDecodes.Find(Key);
	if (!Decode)
	{
		return;
	}
	const bool bFolder = Format.Equals(TEXT("gltf"), ESearchCase::IgnoreCase);
	const FRenditionFile* File = (bFolder ? RenditionFolders : RenditionFiles).Find(FileKey);
	if (!File || !FPaths::FileExists(File->Path))
	{
		FinishGltfDecode(Key, false, FString::Printf(TEXT("asset %lld: the %s file is gone from disk."), AssetId, *Format), /*bPermanent=*/false);
		return;
	}
	// The version on disk is the one imported, and the one a failure is noted against.
	Decode->VersionId = File->VersionId;
	const uint64 VersionId = File->VersionId;
	const FString FilePath = File->Path;
	// /Temp is an engine-mounted transient root (FLongPackagePathsSingleton), never saved. The
	// serial makes the path unique in the process: Interchange turns an import onto a package
	// still in memory (an earlier PIE session, a version switched back) into a reimport of it.
	const FString ContentPath = FString::Printf(TEXT("/Temp/TurboTwinGltf/a%lld_%s_v%llu_%d"), AssetId, *Format.ToLower(), VersionId, ++GltfImportSerial);
	// A folder short of a sibling a retry may fetch (a missing .bin makes no mesh) is not a
	// permanent failure: the next request stages it again.
	const bool bFailureIsPermanent = !(bFolder && IncompleteFolders.Contains(FileKey));

	UE_LOG(LogTurboTwinAssetMount, Log, TEXT("RequestGltfMesh(%lld): importing %s (version %llu) into %s."), AssetId, *FilePath, VersionId, *ContentPath);
	const double StartSeconds = FPlatformTime::Seconds();
	TWeakObjectPtr<UTurboTwinAssetMountSubsystem> Self(this);
	TurboTwinGltf::LoadFile(FilePath, ContentPath, /*bPerNode=*/!bCombined,
		[Self, Key, AssetId, VersionId, FilePath, ContentPath, StartSeconds, bFailureIsPermanent](bool bSuccess, FUSDMeshData&& MeshData, const FString& Error)
		{
			UTurboTwinAssetMountSubsystem* Subsystem = Self.Get();
			if (!Subsystem || !Subsystem->GltfDecodes.Contains(Key))
			{
				AssetMountGltf::ReleaseGltfImport(ContentPath); // torn down mid-import: nobody holds these
				return;
			}
			if (!bSuccess || !MeshData.bIsValid || MeshData.MeshEntries.Num() == 0)
			{
				AssetMountGltf::ReleaseGltfImport(ContentPath); // whatever a partial import made
				Subsystem->FinishGltfDecode(Key, false, FString::Printf(TEXT("asset %lld: the glTF import of %s made no mesh%s%s"),
					AssetId, *FilePath, Error.IsEmpty() ? TEXT(".") : TEXT(": "), *Error), bFailureIsPermanent);
				return;
			}
			// Replaces an older version's meshes, whose twins tore down on the version event:
			// release them so GC frees them once those twins let go.
			if (const FString* OldContentPath = Subsystem->GltfContentPaths.Find(Key))
			{
				AssetMountGltf::ReleaseGltfImport(*OldContentPath);
			}
			Subsystem->GltfContentPaths.Add(Key, ContentPath);
			Subsystem->GltfMeshes.Add(Key, MoveTemp(MeshData));
			Subsystem->GltfMeshVersionIds.Add(Key, VersionId);
			UE_LOG(LogTurboTwinAssetMount, Log, TEXT("RequestGltfMesh(%lld): imported %d mesh(es) in %.1f s."),
				AssetId, Subsystem->GltfMeshes[Key].MeshEntries.Num(), FPlatformTime::Seconds() - StartSeconds);
			Subsystem->FinishGltfDecode(Key, true, FString(), /*bPermanent=*/false);
		});
}

void UTurboTwinAssetMountSubsystem::FinishGltfDecode(const FString& Key, bool bSuccess, const FString& Error, bool bPermanent)
{
	FGltfDecode Finished;
	if (!GltfDecodes.RemoveAndCopyValue(Key, Finished))
	{
		return;
	}
	if (!bSuccess)
	{
		UE_LOG(LogTurboTwinAssetMount, Warning, TEXT("RequestGltfMesh: %s"), *Error);
	}
	// NoteLoadFailed before the waiters run, against the version imported (see ResolveInFlight).
	if (!bSuccess && bPermanent)
	{
		FailedLoads.Add(AssetMountGltf::RenditionKeyOf(Key), Finished.VersionId);
	}
	for (FOnAssetMountReady& Waiter : Finished.Waiters)
	{
		Waiter.ExecuteIfBound(bSuccess, Error);
	}
}

void UTurboTwinAssetMountSubsystem::TeardownGltfMeshes()
{
	// The InFlight drain in Deinitialize already failed most imports through their file's
	// waiter; fail what is left (an import running).
	TMap<FString, FGltfDecode> DrainedDecodes = MoveTemp(GltfDecodes);
	GltfDecodes.Reset();
	for (TPair<FString, FGltfDecode>& Pair : DrainedDecodes)
	{
		for (FOnAssetMountReady& Waiter : Pair.Value.Waiters)
		{
			Waiter.ExecuteIfBound(false, TEXT("Subsystem deinitialized while request was in flight."));
		}
	}
	for (const TPair<FString, FString>& Pair : GltfContentPaths)
	{
		AssetMountGltf::ReleaseGltfImport(Pair.Value);
	}
	GltfContentPaths.Empty();
	GltfMeshes.Empty();
	GltfMeshVersionIds.Empty();
}
