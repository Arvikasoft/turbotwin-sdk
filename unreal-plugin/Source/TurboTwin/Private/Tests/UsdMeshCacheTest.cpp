// Copyright 2026 Arvikasoft.

// UUSDMeshCache with a file that is not USD: the load fails, and a valid file queued
// behind it still loads. AUsdStageActor::SetRootLayer opens the stage synchronously and
// never broadcasts OnStageLoaded when the open fails, so before ExecuteLoad checked the
// stage, that load never ended and (throttled) every later load waited behind it.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_USD_SUPPORT

#include "USDMeshCache.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUsdMeshCacheCorruptFileTest, "TurboTwin.Runtime.UsdMeshCache.CorruptFileDoesNotBlock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FUsdMeshCacheCorruptFileTest::RunTest(const FString& Parameters)
{
#if !USE_USD_SDK
	AddInfo(TEXT("This target has the USD SDK disabled; nothing to test."));
	return true;
#else
	UUSDMeshCache* Cache = GEngine ? GEngine->GetEngineSubsystem<UUSDMeshCache>() : nullptr;
	if (!TestNotNull(TEXT("USDMeshCache subsystem"), Cache))
	{
		return false;
	}

	// Fresh names per run: the cache keys on the path, and a cached path never loads again.
	const FString Dir = FPaths::ConvertRelativePathToFull(
		FPaths::Combine(FPaths::AutomationTransientDir(), TEXT("UsdMeshCache"), FGuid::NewGuid().ToString()));
	const FString Corrupt = Dir / TEXT("corrupt.usdz");
	const FString Valid = Dir / TEXT("triangle.usda");
	const bool bWrote =
		FFileHelper::SaveStringToFile(TEXT("this is not a usd archive\n"), *Corrupt) &&
		FFileHelper::SaveStringToFile(TEXT(
			"#usda 1.0\n"
			"(\n    defaultPrim = \"Root\"\n    metersPerUnit = 0.01\n    upAxis = \"Z\"\n)\n"
			"def Xform \"Root\"\n{\n"
			"    def Mesh \"Triangle\"\n    {\n"
			"        int[] faceVertexCounts = [3]\n"
			"        int[] faceVertexIndices = [0, 1, 2]\n"
			"        point3f[] points = [(0, 0, 0), (100, 0, 0), (0, 100, 0)]\n"
			"    }\n}\n"), *Valid);
	if (!TestTrue(TEXT("test files written"), bWrote))
	{
		return false;
	}

	// The corrupt file logs errors on purpose; an unexpected logged error fails the test.
	// Exactly one of ours: the fixed path in ExecuteLoad ran, once.
	AddExpectedError(TEXT("[USDMeshCache] ExecuteLoad: could not open the USD stage"), EAutomationExpectedErrorFlags::Contains, 1, /*IsRegex=*/false);
	AddExpectedError(TEXT("Failed to open USD stage"), EAutomationExpectedErrorFlags::Contains, 1, /*IsRegex=*/false);
	// Logged only when the cache is throttled (MaxConcurrentUSDLoads > 0).
	AddExpectedError(TEXT("[USDMeshCache] ExecuteLoad failed for queued request"), EAutomationExpectedErrorFlags::Contains, -1, /*IsRegex=*/false);

	// Its own throwaway world, so no hidden stage actor lands in the level open in the editor.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, /*bInformEngineOfWorld=*/false);

	struct FOutcome
	{
		bool bDone = false;
		bool bLoaded = false;
		bool bHasMesh = false;
	};
	TSharedRef<FOutcome> CorruptResult = MakeShared<FOutcome>();
	TSharedRef<FOutcome> ValidResult = MakeShared<FOutcome>();

	// Corrupt first, so the valid load waits behind it when the cache is throttled (the default).
	auto Begin = [this, Cache, World](const FString& Path, const TSharedRef<FOutcome>& Result)
	{
		if (!Cache->BeginLoad(World, Path, FTurboTwinUSDSettings()))
		{
			// Unthrottled (MaxConcurrentUSDLoads=0) the open runs inside BeginLoad and fails there.
			Result->bDone = true;
			return;
		}
		Cache->RegisterLoadCallback(Path, FOnMeshCacheLoadComplete::CreateLambda(
			[Result](bool bSuccess, const FUSDMeshData& MeshData)
			{
				Result->bDone = true;
				Result->bLoaded = bSuccess;
				Result->bHasMesh = MeshData.bIsValid && MeshData.MeshEntries.Num() > 0;
			}));
	};
	Begin(Corrupt, CorruptResult);
	Begin(Valid, ValidResult);

	// An empty stage takes the cache's retries (about 12 s), so 60 s only trips on a hang.
	const double Deadline = FPlatformTime::Seconds() + 60.0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, CorruptResult, ValidResult, Deadline, World, Dir]()
	{
		const bool bBothDone = CorruptResult->bDone && ValidResult->bDone;
		if (!bBothDone && FPlatformTime::Seconds() < Deadline)
		{
			return false; // keep ticking
		}

		TestTrue(TEXT("the corrupt file's load ended (it used to hang)"), CorruptResult->bDone);
		TestFalse(TEXT("the corrupt file did not load"), CorruptResult->bLoaded);
		TestTrue(TEXT("the valid file queued behind it ended"), ValidResult->bDone);
		TestTrue(TEXT("the valid file loaded"), ValidResult->bLoaded);
		TestTrue(TEXT("the valid file has a mesh"), ValidResult->bHasMesh);

		// World cleanup evicts this world's entries and destroys their hidden stage actors.
		World->DestroyWorld(/*bInformEngineOfWorld=*/false);
		IFileManager::Get().DeleteDirectory(*Dir, /*RequireExists=*/false, /*Tree=*/true);
		return true;
	}));
	return true;
#endif
}

#endif
