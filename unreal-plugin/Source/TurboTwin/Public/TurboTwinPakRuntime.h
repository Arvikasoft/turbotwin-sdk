// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"
#include "TurboTwinPakRuntime.generated.h"

DECLARE_DELEGATE_OneParam(FOnPakReady, bool /*bSuccess*/);

/**
 * On-demand, refcounted pak runtime. Twin actors call AcquirePakForStem on
 * BeginPlay (via UTwinVisualModelComponent) to mount the pak that holds their
 * cooked model, and ReleasePakForStem on EndPlay. The first acquire mounts
 * the pak via FTurboTwinPakLoader::MountSinglePak; subsequent acquires for
 * the same stem just bump the refcount. Reaching refcount=0 unmounts.
 *
 * Stem -> pak path resolution: <PakDirectory>/<Stem>.pak. The stem comes
 * from the asset record (twin_asset_binding / model_asset_binding), keyed
 * identically to the cook output (post stem-key migration).
 *
 * UEngineSubsystem lifetime is intentional: it survives PIE end so a
 * subsequent PIE run reuses already-mounted paks if anything still holds
 * them, but in normal flow every acquire is paired with a release on twin
 * EndPlay, so the refcount returns to 0 and paks unmount cleanly.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinPakRuntime : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/**
	 * Acquire the pak named "<Stem>.pak". Mounts on the 0->1 refcount
	 * transition; subsequent acquires share the mount. Callback fires
	 * synchronously on the calling thread (mount is sync; the async
	 * manifest load happens downstream in UCookedMeshCache).
	 */
	void AcquirePakForStem(const FString& Stem, FOnPakReady Callback);

	/**
	 * Release a previously-acquired pak. Unmounts on the 1->0 transition.
	 * Mismatched releases (without prior acquire) log a warning and no-op.
	 */
	void ReleasePakForStem(const FString& Stem);

	/** Diagnostics: current refcount for a stem (0 if not acquired). */
	int32 GetRefcount(const FString& Stem) const;

	/** Diagnostics: total number of stems with refcount > 0. */
	int32 GetMountedPakCount() const { return Refcounts.Num(); }

private:
	struct FPakEntry
	{
		FString PakPath;
		int32 Refcount = 0;
	};

	TMap<FString, FPakEntry> Refcounts;

	FString ResolvePakPathForStem(const FString& Stem) const;
};
