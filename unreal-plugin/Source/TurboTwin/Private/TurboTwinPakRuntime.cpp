// Copyright 2026 Arvikasoft.

#include "TurboTwinPakRuntime.h"
#include "TurboTwinPakLoader.h"
#include "ProjectSettings/TurboTwinSettings.h"

#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinPakRuntime, Log, All);

void UTurboTwinPakRuntime::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void UTurboTwinPakRuntime::Deinitialize()
{
	// Defensive cleanup. In normal flow every acquire is paired with a
	// release on twin EndPlay, so this loop is a no-op. It catches the case
	// where the engine subsystem tears down with stale refcounts (e.g. PIE
	// crash or editor force-quit mid-load).
	for (const TPair<FString, FPakEntry>& Pair : Refcounts)
	{
		UE_LOG(LogTurboTwinPakRuntime, Warning,
			TEXT("Deinitialize: %s still held with refcount=%d, force-unmounting %s"),
			*Pair.Key, Pair.Value.Refcount, *Pair.Value.PakPath);
		FTurboTwinPakLoader::UnmountSinglePak(Pair.Value.PakPath);
	}
	Refcounts.Empty();
	Super::Deinitialize();
}

FString UTurboTwinPakRuntime::ResolvePakPathForStem(const FString& Stem) const
{
	const UTurboTwinSettings* Settings = GetDefault<UTurboTwinSettings>();
	if (!Settings)
	{
		return FString();
	}
	return Settings->GetPakDirectory() / (Stem + TEXT(".pak"));
}

void UTurboTwinPakRuntime::AcquirePakForStem(const FString& Stem, FOnPakReady Callback)
{
	if (Stem.IsEmpty())
	{
		UE_LOG(LogTurboTwinPakRuntime, Warning, TEXT("Acquire: empty stem"));
		Callback.ExecuteIfBound(false);
		return;
	}

	if (FPakEntry* Entry = Refcounts.Find(Stem))
	{
		++Entry->Refcount;
		UE_LOG(LogTurboTwinPakRuntime, Log,
			TEXT("Acquire %s: refcount %d -> %d (already mounted)"),
			*Stem, Entry->Refcount - 1, Entry->Refcount);
		Callback.ExecuteIfBound(true);
		return;
	}

	const FString PakPath = ResolvePakPathForStem(Stem);
	if (PakPath.IsEmpty())
	{
		UE_LOG(LogTurboTwinPakRuntime, Warning, TEXT("Acquire %s: pak directory unavailable"), *Stem);
		Callback.ExecuteIfBound(false);
		return;
	}

	// In editor, skip per-pak UFS registration: the broader /USDToNaniteImports/
	// mount + the editor extract step handle reads, and a per-pak mount would
	// shadow the broader mount and route LoadObject through the unreliable
	// editor pak overlay (results in "summary invalid" linker crashes). In
	// packaged builds the per-pak UFS register is the correct flow.
	const bool bRegisterUFSRoot = !GIsEditor;
	FString AbsoluteMount;
	if (!FTurboTwinPakLoader::MountSinglePak(PakPath, &AbsoluteMount, bRegisterUFSRoot))
	{
		UE_LOG(LogTurboTwinPakRuntime, Warning,
			TEXT("Acquire %s: mount failed (%s)"), *Stem, *PakPath);
		Callback.ExecuteIfBound(false);
		return;
	}

	// AssetRegistry rescan + shader libs are needed once per mount so
	// FStreamableManager can resolve packages from the new pak. Cheap when
	// nothing changed; mandatory on the first acquire of a stem.
	FTurboTwinPakLoader::RescanAssetRegistry();
	FTurboTwinPakLoader::LoadShaderLibraries();

	FPakEntry& NewEntry = Refcounts.Add(Stem);
	NewEntry.PakPath = PakPath;
	NewEntry.Refcount = 1;

	UE_LOG(LogTurboTwinPakRuntime, Log,
		TEXT("Acquire %s: refcount 0 -> 1, mounted %s"),
		*Stem, *PakPath);
	Callback.ExecuteIfBound(true);
}

void UTurboTwinPakRuntime::ReleasePakForStem(const FString& Stem)
{
	FPakEntry* Entry = Refcounts.Find(Stem);
	if (!Entry)
	{
		UE_LOG(LogTurboTwinPakRuntime, Warning,
			TEXT("Release %s: no acquire on record (mismatched release)"), *Stem);
		return;
	}

	--Entry->Refcount;
	if (Entry->Refcount > 0)
	{
		UE_LOG(LogTurboTwinPakRuntime, Log,
			TEXT("Release %s: refcount %d -> %d"),
			*Stem, Entry->Refcount + 1, Entry->Refcount);
		return;
	}

	const FString PakPath = Entry->PakPath;
	Refcounts.Remove(Stem);
	FTurboTwinPakLoader::UnmountSinglePak(PakPath);

	UE_LOG(LogTurboTwinPakRuntime, Log,
		TEXT("Release %s: refcount 1 -> 0, unmounted %s"),
		*Stem, *PakPath);
}

int32 UTurboTwinPakRuntime::GetRefcount(const FString& Stem) const
{
	if (const FPakEntry* Entry = Refcounts.Find(Stem))
	{
		return Entry->Refcount;
	}
	return 0;
}
