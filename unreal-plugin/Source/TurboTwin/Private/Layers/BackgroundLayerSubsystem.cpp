// Copyright 2026 Arvikasoft.

#include "Layers/BackgroundLayerSubsystem.h"
#include "GeoreferencingFunctionLib.h"
#include "Helpers/STDBHelperUtilities.h"
#include "TurboTwinSubsystem.h"
#include "ModuleBindings/Tables/TTcProjectBackgroundLayerTable.g.h"
#include "ModuleBindings/Tables/TTcMyProjectBackgroundLayerKeysTable.g.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "System/AssetMountSubsystem.h"
#include "TimerManager.h"
#include "Misc/AutomationTest.h"

bool UBackgroundLayerSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UBackgroundLayerSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	UTurboTwinSubsystem* Backend = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	if (!Backend)
	{
		return;
	}
	Backend->OnSessionReady.AddDynamic(this, &UBackgroundLayerSubsystem::HandleSessionReady);

	// An `asset:` row can arrive before the asset tables, and its asset can get a new version.
	if (UGameInstance* GameInstance = InWorld.GetGameInstance())
	{
		if (UTurboTwinAssetMountSubsystem* Mount = GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>())
		{
			Mount->OnAssetTablesApplied.AddUObject(this, &UBackgroundLayerSubsystem::Sync);
			Mount->OnAssetVersionChanged.AddUObject(this, &UBackgroundLayerSubsystem::HandleAssetVersionChanged);
		}
	}

	// A world that arrives by travel after the session came up gets no OnSessionReady.
	if (Backend->IsSessionReady())
	{
		HandleSessionReady(Backend->GetCurrentConnectionName());
	}
}

void UBackgroundLayerSubsystem::Deinitialize()
{
	if (UTurboTwinSubsystem* Backend = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
	{
		Backend->OnSessionReady.RemoveDynamic(this, &UBackgroundLayerSubsystem::HandleSessionReady);
	}
	if (UTTcDbConnection* Conn = BoundConnection.Get(); Conn && Conn->Db && Conn->Db->ProjectBackgroundLayer)
	{
		Conn->Db->ProjectBackgroundLayer->OnInsert.RemoveDynamic(this, &UBackgroundLayerSubsystem::HandleLayerInsert);
		Conn->Db->ProjectBackgroundLayer->OnUpdate.RemoveDynamic(this, &UBackgroundLayerSubsystem::HandleLayerUpdate);
		Conn->Db->ProjectBackgroundLayer->OnDelete.RemoveDynamic(this, &UBackgroundLayerSubsystem::HandleLayerDelete);
		if (UTTcMyProjectBackgroundLayerKeysTable* Keys = Conn->Db->MyProjectBackgroundLayerKeys)
		{
			Keys->OnInsert.RemoveDynamic(this, &UBackgroundLayerSubsystem::HandleKeyInsert);
			Keys->OnUpdate.RemoveDynamic(this, &UBackgroundLayerSubsystem::HandleKeyUpdate);
			Keys->OnDelete.RemoveDynamic(this, &UBackgroundLayerSubsystem::HandleKeyDelete);
		}
	}
	BoundConnection.Reset();
	UCoordinateConversionLibrary::SyncWorldLayerCredits(GetWorld(), {});
	if (const UWorld* World = GetWorld())
	{
		if (UGameInstance* GameInstance = World->GetGameInstance())
		{
			if (UTurboTwinAssetMountSubsystem* Mount = GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>())
			{
				Mount->OnAssetTablesApplied.RemoveAll(this);
				Mount->OnAssetVersionChanged.RemoveAll(this);
			}
		}
	}

	Super::Deinitialize();
}

void UBackgroundLayerSubsystem::HandleSessionReady(const FString& /*ConnectionName*/)
{
	UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection(FString());
	if (!Conn || !Conn->Db || !Conn->Db->ProjectBackgroundLayer)
	{
		return;
	}
	// Once per connection object: a reconnect or a project switch makes a new one, and the
	// Sync below then replaces the tilesets of the old project.
	if (BoundConnection.Get() != Conn)
	{
		Conn->Db->ProjectBackgroundLayer->OnInsert.AddDynamic(this, &UBackgroundLayerSubsystem::HandleLayerInsert);
		Conn->Db->ProjectBackgroundLayer->OnUpdate.AddDynamic(this, &UBackgroundLayerSubsystem::HandleLayerUpdate);
		Conn->Db->ProjectBackgroundLayer->OnDelete.AddDynamic(this, &UBackgroundLayerSubsystem::HandleLayerDelete);
		if (UTTcMyProjectBackgroundLayerKeysTable* Keys = Conn->Db->MyProjectBackgroundLayerKeys)
		{
			Keys->OnInsert.AddDynamic(this, &UBackgroundLayerSubsystem::HandleKeyInsert);
			Keys->OnUpdate.AddDynamic(this, &UBackgroundLayerSubsystem::HandleKeyUpdate);
			Keys->OnDelete.AddDynamic(this, &UBackgroundLayerSubsystem::HandleKeyDelete);
		}
		BoundConnection = Conn;
		AssetLayers.Reset(); // the proxy URLs of the old session
	}
	Sync();
}

void UBackgroundLayerSubsystem::HandleLayerInsert(const FTTcEventContext& /*Context*/, const FTTcProjectBackgroundLayerType& /*NewRow*/)
{
	Sync();
}

void UBackgroundLayerSubsystem::HandleLayerUpdate(const FTTcEventContext& /*Context*/, const FTTcProjectBackgroundLayerType& /*OldRow*/, const FTTcProjectBackgroundLayerType& /*NewRow*/)
{
	Sync();
}

void UBackgroundLayerSubsystem::HandleLayerDelete(const FTTcEventContext& /*Context*/, const FTTcProjectBackgroundLayerType& /*DeletedRow*/)
{
	Sync();
}

void UBackgroundLayerSubsystem::HandleKeyInsert(const FTTcEventContext& /*Context*/, const FTTcProjectBackgroundLayerKeyType& /*NewRow*/)
{
	Sync();
}

void UBackgroundLayerSubsystem::HandleKeyUpdate(const FTTcEventContext& /*Context*/, const FTTcProjectBackgroundLayerKeyType& /*OldRow*/, const FTTcProjectBackgroundLayerKeyType& /*NewRow*/)
{
	Sync();
}

void UBackgroundLayerSubsystem::HandleKeyDelete(const FTTcEventContext& /*Context*/, const FTTcProjectBackgroundLayerKeyType& /*DeletedRow*/)
{
	Sync();
}

TMap<FString, FString> UBackgroundLayerSubsystem::TilesetLayersOf(const TArray<FTTcProjectBackgroundLayerType>& Rows,
	const TMap<uint64, FString>& KeyBySelectionId)
{
	TMap<FString, FString> Layers;
	for (const FTTcProjectBackgroundLayerType& Row : Rows)
	{
		if (!Row.Enabled)
		{
			continue;
		}
		const FString LayerId = FString::Printf(TEXT("%llu"), Row.SelectionId);
		// An `asset:` row's URL is the packed archive of an asset, which Cesium cannot read from a URL.
		if (Row.Kind == ETTcBackgroundLayerKindType::Tiles3D && !Row.SourceUrl.IsEmpty() && !Row.CatalogRef.StartsWith(TEXT("asset:")))
		{
			Layers.Add(LayerId, Row.SourceUrl);
		}
		else if (Row.Kind == ETTcBackgroundLayerKindType::GoogleP3Dt)
		{
			// The key rides in the root URL; Cesium carries it, and the session Google answers with, to every tile request.
			const FString Key = KeyBySelectionId.FindRef(Row.SelectionId);
			if (!Key.IsEmpty())
			{
				const FString Root = Row.SourceUrl.TrimStartAndEnd().IsEmpty()
					? FString(TEXT("https://tile.googleapis.com/v1/3dtiles/root.json")) : Row.SourceUrl.TrimStartAndEnd();
				Layers.Add(LayerId, Root + (Root.Contains(TEXT("?")) ? TEXT("&key=") : TEXT("?key=")) + Key);
			}
		}
	}
	return Layers;
}

FString UBackgroundLayerSubsystem::ImageryTemplateOf(const TArray<FTTcProjectBackgroundLayerType>& Rows,
	const TMap<uint64, FString>& KeyBySelectionId, int32& OutMaxZoom)
{
	// The reducers keep one imagery row enabled; the order decides while two coexist mid-swap.
	const FTTcProjectBackgroundLayerType* Shown = nullptr;
	for (const FTTcProjectBackgroundLayerType& Row : Rows)
	{
		if (Row.Enabled && Row.Kind == ETTcBackgroundLayerKindType::Imagery && !Row.SourceUrl.IsEmpty()
			&& (!Shown || Row.LayerOrder < Shown->LayerOrder))
		{
			Shown = &Row;
		}
	}
	OutMaxZoom = Shown ? static_cast<int32>(Shown->MaxZoom) : 0;
	if (!Shown)
	{
		return FString();
	}
	const FString Template = Shown->SourceUrl.Replace(TEXT("{api_key}"), *KeyBySelectionId.FindRef(Shown->SelectionId), ESearchCase::CaseSensitive);
	// A keyed provider whose key has not arrived (or that this user may not read) would only draw errors.
	return Shown->SourceUrl.Contains(TEXT("{api_key}")) && !KeyBySelectionId.Contains(Shown->SelectionId) ? FString() : Template;
}

TArray<FString> UBackgroundLayerSubsystem::AttributionsOf(const TArray<FTTcProjectBackgroundLayerType>& Rows)
{
	TArray<FString> Texts;
	for (const FTTcProjectBackgroundLayerType& Row : Rows)
	{
		const FString Text = Row.Attribution.TrimStartAndEnd();
		if (Row.Enabled && Row.Kind != ETTcBackgroundLayerKindType::Terrain && !Text.IsEmpty())
		{
			Texts.AddUnique(Text);
		}
	}
	Texts.Sort();
	return Texts;
}

void UBackgroundLayerSubsystem::HandleAssetVersionChanged(int64 AssetId, const FString& /*Format*/)
{
	bool bDropped = false;
	for (auto It = AssetLayers.CreateIterator(); It; ++It)
	{
		if (It.Value().AssetId == AssetId)
		{
			It.RemoveCurrent();
			bDropped = true;
		}
	}
	// Next tick, as the event asks of its handlers. The sync opens the new version, and the
	// new proxy URL replaces the old tileset.
	if (UWorld* World = bDropped ? GetWorld() : nullptr)
	{
		World->GetTimerManager().SetTimerForNextTick(this, &UBackgroundLayerSubsystem::Sync);
	}
}

void UBackgroundLayerSubsystem::Sync()
{
	UTTcDbConnection* Conn = BoundConnection.Get();
	if (!Conn || !Conn->Db || !Conn->Db->ProjectBackgroundLayer)
	{
		return;
	}
	TMap<uint64, FString> Keys;
	if (const UTTcMyProjectBackgroundLayerKeysTable* KeyTable = Conn->Db->MyProjectBackgroundLayerKeys)
	{
		for (const FTTcProjectBackgroundLayerKeyType& Key : KeyTable->Iter())
		{
			Keys.Add(Key.SelectionId, Key.ApiKey);
		}
	}
	const TArray<FTTcProjectBackgroundLayerType> Rows = Conn->Db->ProjectBackgroundLayer->Iter();
	TMap<FString, FString> Layers = TilesetLayersOf(Rows, Keys);

	// `asset:<asset id>` rows: open each once, show it when the proxy has answered.
	static const FString AssetPrefix(TEXT("asset:"));
	TMap<uint64, int64> WantedAssets;
	for (const FTTcProjectBackgroundLayerType& Row : Rows)
	{
		if (Row.Enabled && Row.Kind == ETTcBackgroundLayerKindType::Tiles3D && Row.CatalogRef.StartsWith(AssetPrefix))
		{
			WantedAssets.Add(Row.SelectionId, FCString::Atoi64(*Row.CatalogRef + AssetPrefix.Len()));
		}
	}
	for (auto It = AssetLayers.CreateIterator(); It; ++It)
	{
		if (WantedAssets.FindRef(It.Key()) != It.Value().AssetId)
		{
			It.RemoveCurrent();
		}
	}
	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	UTurboTwinAssetMountSubsystem* Mount = GameInstance ? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>() : nullptr;
	for (const TPair<uint64, int64>& Wanted : WantedAssets)
	{
		if (!Mount || Wanted.Value <= 0 || AssetLayers.Contains(Wanted.Key))
		{
			continue;
		}
		AssetLayers.Add(Wanted.Key).AssetId = Wanted.Value;
		Mount->OpenTileset(Wanted.Value,
			[WeakThis = TWeakObjectPtr<UBackgroundLayerSubsystem>(this), SelectionId = Wanted.Key, AssetId = Wanted.Value]
			(bool bOk, const FString& TilesetUrl, const TMap<FString, FString>& RequestHeaders, const FString& Error)
			{
				UBackgroundLayerSubsystem* Self = WeakThis.Get();
				FAssetLayer* Layer = Self ? Self->AssetLayers.Find(SelectionId) : nullptr;
				if (!Layer || Layer->AssetId != AssetId || !Layer->Url.IsEmpty())
				{
					return; // the row went away, or changed, while the open ran
				}
				if (!bOk)
				{
					// Forgotten, so the next sync (a row event, the asset tables arriving) tries again.
					UE_LOG(LogTemp, Verbose, TEXT("World layers: asset layer %llu not shown: %s"), SelectionId, *Error);
					Self->AssetLayers.Remove(SelectionId);
					return;
				}
				Layer->Url = TilesetUrl;
				Layer->RequestHeaders = RequestHeaders;
				// Next tick: the answer can come from inside the loop that asked.
				if (UWorld* World = Self->GetWorld())
				{
					World->GetTimerManager().SetTimerForNextTick(Self, &UBackgroundLayerSubsystem::Sync);
				}
			});
	}
	TMap<FString, TMap<FString, FString>> Headers;
	for (const TPair<uint64, FAssetLayer>& Asset : AssetLayers)
	{
		if (!Asset.Value.Url.IsEmpty())
		{
			const FString LayerId = FString::Printf(TEXT("%llu"), Asset.Key);
			Layers.Add(LayerId, Asset.Value.Url);
			Headers.Add(LayerId, Asset.Value.RequestHeaders);
		}
	}
	UCoordinateConversionLibrary::SyncWorldLayerTilesets(GetWorld(), Layers, Headers);
	int32 MaxZoom = 0;
	const FString Imagery = ImageryTemplateOf(Rows, Keys, MaxZoom);
	UCoordinateConversionLibrary::SyncWorldLayerImagery(GetWorld(), Imagery, MaxZoom);
	UCoordinateConversionLibrary::SyncWorldLayerCredits(GetWorld(), AttributionsOf(Rows));
}

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBackgroundLayerRowFilterTest, "TurboTwin.Layers.TilesetLayersOf",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBackgroundLayerRowFilterTest::RunTest(const FString& /*Parameters*/)
{
	auto Row = [](uint64 Id, const TCHAR* Ref, ETTcBackgroundLayerKindType Kind, const TCHAR* Url, bool bEnabled)
	{
		FTTcProjectBackgroundLayerType R;
		R.SelectionId = Id;
		R.CatalogRef = Ref;
		R.Kind = Kind;
		R.SourceUrl = Url;
		R.Enabled = bEnabled;
		return R;
	};
	const TMap<FString, FString> Layers = UBackgroundLayerSubsystem::TilesetLayersOf({
		Row(1, TEXT("platform:world"), ETTcBackgroundLayerKindType::Tiles3D, TEXT("https://a/tileset.json"), true),
		Row(2, TEXT("url:b"), ETTcBackgroundLayerKindType::Tiles3D, TEXT("https://b/tileset.json"), false),
		Row(3, TEXT("asset:c"), ETTcBackgroundLayerKindType::Tiles3D, TEXT("https://c/whole/x.3tz"), true),
		Row(4, TEXT("platform:esri"), ETTcBackgroundLayerKindType::Imagery, TEXT("https://d/{z}/{y}/{x}"), true),
		Row(5, TEXT("platform:p3dt"), ETTcBackgroundLayerKindType::GoogleP3Dt, TEXT(""), true),
	});
	TestEqual(TEXT("only the enabled, non-asset Tiles3D row"), Layers.Num(), 1);
	TestEqual(TEXT("keyed by selection id"), Layers.FindRef(TEXT("1")), FString(TEXT("https://a/tileset.json")));

	// The same rows with keys: the Google row shows, and the imagery row is picked.
	const TArray<FTTcProjectBackgroundLayerType> Rows = {
		Row(4, TEXT("platform:esri"), ETTcBackgroundLayerKindType::Imagery, TEXT("https://d/{z}/{y}/{x}"), true),
		Row(5, TEXT("platform:p3dt"), ETTcBackgroundLayerKindType::GoogleP3Dt, TEXT(""), true),
		Row(6, TEXT("url:keyed"), ETTcBackgroundLayerKindType::Imagery, TEXT("https://k/{z}/{x}/{y}?key={api_key}"), false),
	};
	const TMap<uint64, FString> Keys = { { 5, TEXT("G") }, { 6, TEXT("K") } };
	TestEqual(TEXT("a Google row carries its key"), UBackgroundLayerSubsystem::TilesetLayersOf(Rows, Keys).FindRef(TEXT("5")),
		FString(TEXT("https://tile.googleapis.com/v1/3dtiles/root.json?key=G")));
	int32 MaxZoom = -1;
	TestEqual(TEXT("the enabled imagery row"), UBackgroundLayerSubsystem::ImageryTemplateOf(Rows, Keys, MaxZoom), FString(TEXT("https://d/{z}/{y}/{x}")));
	TArray<FTTcProjectBackgroundLayerType> Keyed = { Rows[2] };
	Keyed[0].Enabled = true;
	TestEqual(TEXT("a keyed imagery row gets its key"), UBackgroundLayerSubsystem::ImageryTemplateOf(Keyed, Keys, MaxZoom), FString(TEXT("https://k/{z}/{x}/{y}?key=K")));
	TArray<FTTcProjectBackgroundLayerType> Credited = Rows;
	Credited[0].Attribution = TEXT("B");
	Credited[1].Attribution = TEXT(" A ");
	Credited[2].Attribution = TEXT("off"); // a disabled row
	TestEqual(TEXT("attributions of the enabled rows, sorted"), UBackgroundLayerSubsystem::AttributionsOf(Credited), TArray<FString>({ TEXT("A"), TEXT("B") }));
	TestEqual(TEXT("and is not shown without it"), UBackgroundLayerSubsystem::ImageryTemplateOf(Keyed, TMap<uint64, FString>(), MaxZoom), FString());
	return true;
}

#endif
