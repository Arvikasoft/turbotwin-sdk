// Copyright 2026 Arvikasoft.
//
// TurboTwin.CI.AssetGlb and TurboTwin.CI.AssetTileset: the game signs in as the CI user, finds a test
// asset of the unreal-ci-testing project by name and loads its rendition from the dev cloud through
// the calls a twin's visual makes, not through the format resolve (the org's format row decides that).
//   - AssetGlb: downloads the glb, reads its nodes and, where the build renders, imports it.
//   - AssetTileset: opens the packed 3D Tiles archive behind the loopback proxy, reads tileset.json
//     through it and, where the build renders, streams it with Cesium.
// The nightly's packaged run has no renderer (-nullrhi): a runtime mesh import crashes there
// (TurboTwinGltf::IsAvailable is false), so that run checks the download, that the import is
// refused, and the proxy.
// With no -TurboTwinProject= on the command line the tests skip, as TurboTwin.CI.AssetPaks does.

#include "CIAssetLive.h"
#include "Misc/App.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/AutomationTest.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "System/TurboTwinGltf.h"
#include "System/TurboTwinTileset.h"
#include "TurboTwinConfigOverrides.h"
#include "USDMeshCacheTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CIAssetRenditionsTest
{
	using CIAssetLive::ConnectTimeoutSeconds;
	using CIAssetLive::FindMountSubsystem;
	using CIAssetLive::FindAssetId;

	/** The download and the load of one rendition. */
	constexpr double LoadTimeoutSeconds = 240.0;

	// Assets of the unreal-ci-testing project.
	const TCHAR* const GlbAssetName = TEXT("house-5-3");
	const TCHAR* const TilesetAssetName = TEXT("house-5-3-tiles-only");

	/** What the callbacks of one load found. They outlive a timed-out test, so they never touch the test itself. */
	struct FOutcome
	{
		bool bDone = false;
		TArray<FString> Errors;
		TArray<FString> Infos;
		TSharedPtr<TurboTwinTileset::FLoad> TilesetLoad; // dropping the handle cancels the load
		TWeakObjectPtr<AActor> Parent;

		void Fail(const FString& Why) { Errors.Add(Why); bDone = true; }
	};

	using FStart = TFunction<void(UTurboTwinAssetMountSubsystem& Mounts, int64 AssetId, TSharedRef<FOutcome> Out)>;

	void StartGlb(UTurboTwinAssetMountSubsystem& Mounts, int64 AssetId, TSharedRef<FOutcome> Out)
	{
		const TWeakObjectPtr<UTurboTwinAssetMountSubsystem> WeakMounts(&Mounts);
		Mounts.RequestRenditionFile(AssetId, TEXT("glb"), FOnAssetMountReady::CreateLambda([WeakMounts, AssetId, Out](bool bOk, const FString& Error)
		{
			UTurboTwinAssetMountSubsystem* M = WeakMounts.Get();
			FString Path;
			if (!bOk || !M || !M->GetRenditionFilePath(AssetId, TEXT("glb"), Path))
			{
				Out->Fail(TEXT("the glb did not download: ") + Error);
				return;
			}
			TArray<TurboTwinGltf::FGltfNode> Nodes;
			if (!TurboTwinGltf::ReadNodes(Path, Nodes) || Nodes.IsEmpty())
			{
				Out->Fail(TEXT("the downloaded glb has no readable nodes: ") + Path);
				return;
			}
			Out->Infos.Add(FString::Printf(TEXT("glb downloaded, %d nodes: %s"), Nodes.Num(), *Path));
			if (!TurboTwinGltf::IsAvailable())
			{
				// A twin of this project asks for the import in this build too: it must be refused, not end the process.
				M->RequestGltfMesh(AssetId, TEXT("glb"), FOnAssetMountReady::CreateLambda([Out](bool bImported, const FString& Why)
				{
					if (bImported)
					{
						Out->Errors.Add(TEXT("a cooked build without a renderer imported a glb"));
					}
					Out->Infos.Add(TEXT("No renderer in this cooked build, the import is refused: ") + Why);
					Out->bDone = true;
				}));
				return;
			}
			M->RequestGltfMesh(AssetId, TEXT("glb"), FOnAssetMountReady::CreateLambda([WeakMounts, AssetId, Out](bool bImported, const FString& ImportError)
			{
				UTurboTwinAssetMountSubsystem* M2 = WeakMounts.Get();
				FUSDMeshData Data;
				if (!bImported || !M2 || !M2->GetLoadedGltfMesh(AssetId, TEXT("glb"), Data) || Data.MeshEntries.IsEmpty())
				{
					Out->Fail(TEXT("the glb did not import into meshes: ") + ImportError);
					return;
				}
				Out->Infos.Add(FString::Printf(TEXT("glb imported, %d mesh parts"), Data.MeshEntries.Num()));
				Out->bDone = true;
			}));
		}));
	}

	/** Streams the tileset under a throwaway actor, as a twin's visual does. */
	void StreamTileset(UTurboTwinAssetMountSubsystem& Mounts, int64 AssetId, TSharedRef<FOutcome> Out)
	{
		UWorld* World = Mounts.GetGameInstance() ? Mounts.GetGameInstance()->GetWorld() : nullptr;
		AActor* Parent = World ? World->SpawnActor<AActor>() : nullptr;
		if (!Parent)
		{
			Out->Fail(TEXT("no game world to spawn the tileset in"));
			return;
		}
		Out->Parent = Parent;
		TurboTwinTileset::FRequest Request;
		Request.AssetId = AssetId;
		Request.AttachParent = Parent;
		Out->TilesetLoad = TurboTwinTileset::Load(Request, [Out](AActor* Tileset, const FString& Error)
		{
			if (!Tileset)
			{
				Out->Fail(TEXT("Cesium did not load the tileset: ") + Error);
				return;
			}
			Out->Infos.Add(TEXT("Cesium loaded the tileset root"));
			Tileset->Destroy();
			Out->bDone = true;
		});
	}

	void StartTileset(UTurboTwinAssetMountSubsystem& Mounts, int64 AssetId, TSharedRef<FOutcome> Out)
	{
		const TWeakObjectPtr<UTurboTwinAssetMountSubsystem> WeakMounts(&Mounts);
		Mounts.OpenTileset(AssetId, [WeakMounts, AssetId, Out](bool bOk, const FString& Url, const TMap<FString, FString>& Headers, const FString& Error)
		{
			if (!bOk)
			{
				Out->Fail(TEXT("the tileset archive did not open: ") + Error);
				return;
			}
			const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Get = FHttpModule::Get().CreateRequest();
			Get->SetVerb(TEXT("GET"));
			Get->SetURL(Url);
			for (const TPair<FString, FString>& Header : Headers)
			{
				Get->SetHeader(Header.Key, Header.Value);
			}
			Get->OnProcessRequestComplete().BindLambda([WeakMounts, AssetId, Out, Url](FHttpRequestPtr, FHttpResponsePtr Response, bool bProcessed)
			{
				const int32 Code = bProcessed && Response.IsValid() ? Response->GetResponseCode() : -1;
				TSharedPtr<FJsonObject> Json;
				if (Code != 200
					|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Json)
					|| !Json.IsValid() || !Json->HasField(TEXT("root")))
				{
					Out->Fail(FString::Printf(TEXT("the proxy did not serve a tileset.json with a root (HTTP %d): %s"), Code, *Url));
					return;
				}
				Out->Infos.Add(FString::Printf(TEXT("the proxy served tileset.json, %lld bytes"), static_cast<int64>(Response->GetContent().Num())));
				UTurboTwinAssetMountSubsystem* M = WeakMounts.Get();
				if (!FApp::CanEverRender() || !TurboTwinTileset::IsAvailable() || !M)
				{
					Out->Infos.Add(TEXT("No renderer, or no Cesium for Unreal, in this build: the tileset is not streamed."));
					Out->bDone = true;
					return;
				}
				StreamTileset(*M, AssetId, Out);
			});
			Get->ProcessRequest();
		});
	}

	/** Waits for the connection, finds the asset by name, starts the load and reports what it found. */
	class FLiveLoad : public IAutomationLatentCommand
	{
	public:
		FLiveLoad(FAutomationTestBase& InTest, const TCHAR* InName, FStart InStart)
			: Test(InTest), Name(InName), Start(MoveTemp(InStart)), StartedAt(FPlatformTime::Seconds()) {}

		virtual bool Update() override
		{
			return bStarted ? UpdateLoad() : UpdateConnect();
		}

	private:
		bool UpdateConnect()
		{
			UTurboTwinAssetMountSubsystem* Mounts = FindMountSubsystem();
			if (!Mounts || !Mounts->AreAssetTablesApplied())
			{
				if (FPlatformTime::Seconds() - StartedAt > ConnectTimeoutSeconds)
				{
					Test.AddError(FString::Printf(TEXT("no asset-module connection within %.0f s: the sign-in or the connect to '%s' failed (see LogWorkOSAuth and LogTurboTwinAssetMount)"),
						ConnectTimeoutSeconds, *TurboTwinConfig::GetProjectName()));
					return true;
				}
				return false;
			}

			int32 Matches = 0;
			const int64 AssetId = FindAssetId(Name, Matches);
			if (!Test.TestTrue(FString::Printf(TEXT("the CI user sees the asset '%s'"), Name), AssetId >= 0))
			{
				return true;
			}
			Test.TestEqual(FString::Printf(TEXT("one asset is named '%s'"), Name), Matches, 1);

			bStarted = true;
			StartedAt = FPlatformTime::Seconds();
			Start(*Mounts, AssetId, Outcome);
			return false;
		}

		bool UpdateLoad()
		{
			const bool bTimedOut = FPlatformTime::Seconds() - StartedAt > LoadTimeoutSeconds;
			if (!Outcome->bDone && !bTimedOut)
			{
				return false;
			}
			for (const FString& Info : Outcome->Infos)
			{
				Test.AddInfo(Info);
			}
			for (const FString& Error : Outcome->Errors)
			{
				Test.AddError(Error);
			}
			if (!Outcome->bDone)
			{
				Test.AddError(FString::Printf(TEXT("%s: not loaded within %.0f s"), Name, LoadTimeoutSeconds));
			}
			TurboTwinTileset::Cancel(Outcome->TilesetLoad);
			if (AActor* Parent = Outcome->Parent.Get())
			{
				Parent->Destroy();
			}
			return true;
		}

		FAutomationTestBase& Test;
		const TCHAR* Name;
		FStart Start;
		double StartedAt = 0.0;
		bool bStarted = false;
		TSharedRef<FOutcome> Outcome = MakeShared<FOutcome>();
	};

	bool RunLive(FAutomationTestBase& Test, const TCHAR* Name, FStart Start)
	{
		if (TurboTwinConfig::GetProjectName().IsEmpty())
		{
			Test.AddWarning(TEXT("SKIPPED: no -TurboTwinProject= on the command line, so no live sign-in."));
			return true;
		}
		ADD_LATENT_AUTOMATION_COMMAND(FLiveLoad(Test, Name, MoveTemp(Start)));
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCIAssetGlbTest, "TurboTwin.CI.AssetGlb",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCIAssetGlbTest::RunTest(const FString& Parameters)
{
	return CIAssetRenditionsTest::RunLive(*this, CIAssetRenditionsTest::GlbAssetName, &CIAssetRenditionsTest::StartGlb);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCIAssetTilesetTest, "TurboTwin.CI.AssetTileset",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCIAssetTilesetTest::RunTest(const FString& Parameters)
{
	return CIAssetRenditionsTest::RunLive(*this, CIAssetRenditionsTest::TilesetAssetName, &CIAssetRenditionsTest::StartTileset);
}

#endif
