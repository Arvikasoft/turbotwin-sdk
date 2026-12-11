// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "System/TurboTwinGltf.h"

namespace GltfTestFixtures
{
	/** A cooked build without rendering (the nightly's packaged run, -nullrhi): the engine refuses
	 *  to set up render data there (FStaticMeshRenderData::InitResources checks this), so a runtime
	 *  glb import would crash the game and end the whole packaged test run. */
	inline bool IsHeadlessCooked()
	{
		return !TurboTwinGltf::IsAvailable();
	}

	/** tools/verify-gates/fixtures/formats in the monorepo: the folder TURBOTWIN_TEST_FORMAT_FIXTURES
	 *  names (the nightly's packaged build, which sits outside the checkout), above the project, or in
	 *  a sibling TurboTwin checkout next to a consumer project. Empty when none exists, and in a
	 *  headless cooked run (IsHeadlessCooked), where the imports cannot run. */
	inline FString Find()
	{
		if (IsHeadlessCooked())
		{
			return FString();
		}

		const FString FromEnv = FPlatformMisc::GetEnvironmentVariable(TEXT("TURBOTWIN_TEST_FORMAT_FIXTURES"));
		if (!FromEnv.IsEmpty() && FPaths::DirectoryExists(FromEnv))
		{
			return FromEnv;
		}

		FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
		for (int32 Up = 0; Up < 6 && !Dir.IsEmpty(); ++Up)
		{
			for (const TCHAR* Repo : { TEXT(""), TEXT("TurboTwin") })
			{
				const FString Candidate = FPaths::Combine(Dir, Repo, TEXT("tools/verify-gates/fixtures/formats"));
				if (FPaths::DirectoryExists(Candidate))
				{
					return Candidate;
				}
			}
			Dir = FPaths::GetPath(Dir);
		}
		return FString();
	}

	/** What a fixture test logs when it cannot run: UE automation has no skipped state, so a Warning says it. */
	inline const TCHAR* SkippedWarning()
	{
		if (IsHeadlessCooked())
		{
			return TEXT("SKIPPED: a cooked build without rendering (-nullrhi) cannot build runtime meshes.");
		}
		return TEXT("SKIPPED: tools/verify-gates/fixtures/formats not found above the project (no monorepo checkout).");
	}
}
