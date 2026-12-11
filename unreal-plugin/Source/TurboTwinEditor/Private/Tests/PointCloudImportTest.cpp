// Copyright 2026 Arvikasoft.

#include "Import/PointCloudImport.h"
#include "Async/TaskGraphInterfaces.h"
#include "CookedManifestMeshData.h"
#include "CookedUsdManifest.h"
#include "Editor.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Import/TurboTwinAssetImportSubsystem.h"
#include "Import/TurboTwinImportRecord.h"
#include "Import/TurboTwinImportSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/MemoryWriter.h"
#include "System/AssetMountSubsystem.h"
#include "System/TurboTwinPointCloud.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "TwinAssetActor.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_TURBOTWIN_POINT_CLOUD_IMPORT

#include "LidarPointCloud.h"
#include "LidarPointCloudComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPointCloudImportTest, "TurboTwin.Import.PointCloud",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPointCloudExportManifestTest, "TurboTwin.Export.PointCloudManifest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPointCloudFormatsTest, "TurboTwin.Runtime.PointCloudFormats",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPointCloudManifestDataTest, "TurboTwin.Runtime.PointCloudManifestData",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPointCloudPlacementTest, "TurboTwin.Runtime.PointCloudPlacement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPointCloudAsyncLoadTest, "TurboTwin.Runtime.PointCloudAsyncLoad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

namespace
{
	bool ContainsBytes(const TArray<uint8>& Bytes, const FString& Text)
	{
		const FTCHARToUTF8 Needle(*Text);
		for (int32 Index = 0; Index + Needle.Length() <= Bytes.Num(); ++Index)
		{
			if (FMemory::Memcmp(Bytes.GetData() + Index, Needle.Get(), Needle.Length()) == 0)
			{
				return true;
			}
		}
		return false;
	}

	/** The smallest valid LAS 1.2: point format 0, Count points on a diagonal 10 x 5 x 1 m from
	 *  the given origin, survey coordinates by default. */
	TArray<uint8> MakeLas(int32 Count, double OriginX = 500000.0, double OriginY = 7000000.0, double OriginZ = 300.0)
	{
		const double Scale = 0.001;
		const int32 RowLength = FMath::RoundToInt32(10.0 / Scale);

		TArray<uint8> Bytes;
		FMemoryWriter Ar(Bytes);
		const auto Zeros = [&Ar](int32 Num)
		{
			TArray<uint8> Pad;
			Pad.AddZeroed(Num);
			Ar.Serialize(Pad.GetData(), Num);
		};

		Ar.Serialize(const_cast<ANSICHAR*>("LASF"), 4);
		Zeros(2 + 2 + 16);					// source id, encoding, project GUID
		uint8 Major = 1, Minor = 2;
		Ar << Major << Minor;
		Zeros(32 + 32 + 2 + 2);				// system id, software, day, year
		uint16 HeaderSize = 227;
		uint32 PointOffset = 227, NumVlrs = 0;
		uint8 PointFormat = 0;
		uint16 RecordLength = 20;
		uint32 NumPoints = Count;
		Ar << HeaderSize << PointOffset << NumVlrs << PointFormat << RecordLength << NumPoints;
		uint32 ByReturn[5] = { NumPoints, 0, 0, 0, 0 };
		Ar.Serialize(ByReturn, sizeof(ByReturn));
		double Doubles[12] = { Scale, Scale, Scale, OriginX, OriginY, OriginZ,
			OriginX + 10.0, OriginX, OriginY + 5.0, OriginY, OriginZ + 1.0, OriginZ };
		Ar.Serialize(Doubles, sizeof(Doubles));

		for (int32 Index = 0; Index < Count; ++Index)
		{
			int32 X = RowLength * Index / (Count - 1), Y = X / 2, Z = X / 10;
			Ar << X << Y << Z;
			Zeros(8);						// intensity, flags, class, angle, user data, source id
		}
		return Bytes;
	}
}

bool FPointCloudImportTest::RunTest(const FString& Parameters)
{
	const FString Marker = TEXT("path_marker_survey");
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("PointCloudImportTest"));
	const FString Source = Dir / (Marker + TEXT(".las"));
	const int32 PointCount = 1000;
	const FString DestPath = TEXT("/Temp/TurboTwinPointCloudImportTest");

	TestTrue(TEXT("this build linked the plugin"), TurboTwinPointCloudImport::IsAvailable());
	TestTrue(TEXT("wrote the test file"), FFileHelper::SaveArrayToFile(MakeLas(PointCount), *Source));

	FString Error;
	ULidarPointCloud* Cloud = Cast<ULidarPointCloud>(TurboTwinPointCloudImport::ImportFile(Source, DestPath, Error));
	if (!TestNotNull(FString::Printf(TEXT("imported a cloud (%s)"), *Error), Cloud))
	{
		return false;
	}
	TestEqual(TEXT("every point arrived"), Cloud->GetNumPoints(), int64(PointCount));
	TestEqual(TEXT("10 m in the file is 1000 cm in Unreal"), Cloud->GetBounds().GetSize().X, 1000.0, 1.0);
	TestTrue(TEXT("the source path is cleared"), Cloud->GetSourcePath().IsEmpty());

	// A saved asset must not carry the source path: it would survive the cook into every pak.
	FString SavedFile;
	TestTrue(TEXT("the package has a file name"), FPackageName::TryConvertLongPackageNameToFilename(
		Cloud->GetOutermost()->GetName(), SavedFile, FPackageName::GetAssetPackageExtension()));
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	TestTrue(TEXT("the asset saves"), UPackage::Save(Cloud->GetOutermost(), nullptr, *SavedFile, SaveArgs).Result == ESavePackageResult::Success);
	TArray<uint8> SavedBytes;
	TestTrue(TEXT("the saved file reads back"), FFileHelper::LoadFileToArray(SavedBytes, *SavedFile));
	TestTrue(TEXT("the byte search can find text (the asset's own name)"), ContainsBytes(SavedBytes, FPackageName::GetShortName(DestPath)));
	TestFalse(TEXT("the saved file does not name the source"), ContainsBytes(SavedBytes, Marker));

	// The Assets tab's Reimport lands here again with the asset already in memory, on a later
	// frame. This test runs inside one frame, so drain what a frame end would (see ImportFile).
	FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
	ULidarPointCloud* Again = Cast<ULidarPointCloud>(TurboTwinPointCloudImport::ImportFile(Source, DestPath, Error));
	if (TestNotNull(FString::Printf(TEXT("reimported (%s)"), *Error), Again))
	{
		TestEqual(TEXT("a reimport replaces the points instead of adding to them"), Again->GetNumPoints(), int64(PointCount));
	}

	Error.Empty();
	AddExpectedError(TEXT("provided source path"), EAutomationExpectedErrorFlags::Contains, 1);
	TestNull(TEXT("a missing file fails"), TurboTwinPointCloudImport::ImportFile(Dir / TEXT("missing.laz"), DestPath / TEXT("Missing"), Error));
	TestFalse(TEXT("a failure says why"), Error.IsEmpty());

	IFileManager::Get().DeleteDirectory(*Dir, /*RequireExists=*/false, /*Tree=*/true);
	IFileManager::Get().DeleteDirectory(*FPaths::GetPath(SavedFile), /*RequireExists=*/false, /*Tree=*/true);
	return true;
}

bool FPointCloudExportManifestTest::RunTest(const FString& Parameters)
{
	// A scratch import root, so the test never writes into the project's Content folder.
	UTurboTwinImportSettings* Settings = GetMutableDefault<UTurboTwinImportSettings>();
	const FString RealRoot = Settings->DestinationRoot;
	const FString TestRoot = TEXT("/Temp/TurboTwinPointCloudExportTest");
	FString TestRootOnDisk;
	TestTrue(TEXT("the scratch root has a disk path"), FPackageName::TryConvertLongPackageNameToFilename(TestRoot, TestRootOnDisk));
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("PointCloudExportTest"));
	Settings->DestinationRoot = TestRoot;
	ON_SCOPE_EXIT
	{
		Settings->DestinationRoot = RealRoot;
		IFileManager::Get().DeleteDirectory(*Dir, /*RequireExists=*/false, /*Tree=*/true);
		IFileManager::Get().DeleteDirectory(*TestRootOnDisk, /*RequireExists=*/false, /*Tree=*/true);
	};

	const uint64 AssetId = 987654321;
	const FString Format = TEXT("las");
	const FString DestPath = TestRoot / FString::Printf(TEXT("Survey_%llu"), AssetId);
	const FString Source = Dir / TEXT("survey.las");
	TestTrue(TEXT("wrote the test file"), FFileHelper::SaveArrayToFile(MakeLas(1000), *Source));

	FString Error;
	ULidarPointCloud* Cloud = Cast<ULidarPointCloud>(TurboTwinPointCloudImport::ImportFile(Source, DestPath, Error));
	if (!TestNotNull(FString::Printf(TEXT("imported a cloud (%s)"), *Error), Cloud))
	{
		return false;
	}

	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	const auto SaveToDisk = [this, &SaveArgs](UPackage* Package)
	{
		FString File;
		TestTrue(TEXT("the package has a file name"), FPackageName::TryConvertLongPackageNameToFilename(Package->GetName(), File, FPackageName::GetAssetPackageExtension()));
		TestTrue(TEXT("the package saves"), UPackage::Save(Package, nullptr, *File, SaveArgs).Result == ESavePackageResult::Success);
	};
	SaveToDisk(Cloud->GetOutermost());

	// The import record the Assets tab writes after an import, which is what export reads.
	const FString RecordName = TEXT("ImportRecord_") + Format;
	UPackage* RecordPackage = CreatePackage(*(DestPath / RecordName));
	UTurboTwinImportRecord* Record = NewObject<UTurboTwinImportRecord>(RecordPackage, *RecordName, RF_Public | RF_Standalone);
	Record->AssetId = AssetId;
	Record->RenditionFormat = Format;
	Record->SourceCachePath = Source;
	Record->ImportedObjectPaths.Add(Cloud->GetPathName());
	SaveToDisk(RecordPackage);

	UTurboTwinAssetImportSubsystem* Subsystem = GEditor->GetEditorSubsystem<UTurboTwinAssetImportSubsystem>();
	FString ManifestPackagePath;
	FBox BoundsCm(ForceInit);
	if (!TestTrue(TEXT("export accepts an import that is only a point cloud"), Subsystem->BuildExportManifest(AssetId, Format, ManifestPackagePath, BoundsCm)))
	{
		return false;
	}

	const UCookedUsdManifest* Manifest = LoadObject<UCookedUsdManifest>(nullptr, *(ManifestPackagePath + TEXT(".CookedManifest")));
	if (!TestNotNull(TEXT("the manifest loads"), Manifest))
	{
		return false;
	}
	TestEqual(TEXT("the manifest lists the cloud once"), Manifest->PointClouds.Num(), 1);
	if (Manifest->PointClouds.Num() == 1)
	{
		TestEqual(TEXT("the entry points at the cloud"), Manifest->PointClouds[0].ToSoftObjectPath().ToString(), Cloud->GetPathName());
	}
	TestEqual(TEXT("a cloud is not a mesh entry"), Manifest->PrimEntries.Num(), 0);
	TestEqual(TEXT("the manifest keeps only the source's file name"), Manifest->SourceUsdPath, FString(TEXT("survey.las")));

	// The runtime sizes its download proxy from these, and the box must be where the plugin draws.
	TestTrue(TEXT("the sidecar bounds are the cloud's bounds"), BoundsCm.IsValid && BoundsCm.Equals(Cloud->GetBounds(), 1.0));
	TestEqual(TEXT("10 m in the file is 1000 cm in the sidecar"), BoundsCm.GetSize().X, 1000.0, 1.0);

	// The cook only follows what the saved file names, not what the object in memory holds.
	// Searches for the folder: an FName stores a trailing _123 as a number, so the package's full
	// name is not in the file as one string.
	FString ManifestFile;
	TestTrue(TEXT("the manifest has a file name"), FPackageName::TryConvertLongPackageNameToFilename(ManifestPackagePath, ManifestFile, FPackageName::GetAssetPackageExtension()));
	TArray<uint8> ManifestBytes;
	TestTrue(TEXT("the saved manifest reads back"), FFileHelper::LoadFileToArray(ManifestBytes, *ManifestFile));
	TestTrue(TEXT("the saved manifest names the cloud's folder"), ContainsBytes(ManifestBytes, DestPath / TEXT("Survey")));

	// The manifest ships in the pak, so it must not carry the exporting machine's folders.
	TestFalse(TEXT("the saved manifest does not name the source's folder"), ContainsBytes(ManifestBytes, Dir));
	return true;
}

bool FPointCloudFormatsTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("this build linked the plugin at runtime too"), TurboTwinPointCloud::IsAvailable());
	TestTrue(TEXT("a pak loads from the store"), UTurboTwinAssetMountSubsystem::CanLoadRendition(TEXT("pak")));
	TestTrue(TEXT("a laz loads from the store"), UTurboTwinAssetMountSubsystem::CanLoadRendition(TEXT("laz")));
	TestTrue(TEXT("a las loads from the store"), UTurboTwinAssetMountSubsystem::CanLoadRendition(TEXT("LAS")));
	TestTrue(TEXT("a glb loads from the store"), UTurboTwinAssetMountSubsystem::CanLoadRendition(TEXT("glb")));
	TestFalse(TEXT("a pak is mounted, not decoded"), TurboTwinPointCloud::IsFileFormat(TEXT("pak")));

	const int64 Limit = 2LL * 1024 * 1024 * 1024;
	TestTrue(TEXT("a file of exactly 2 GB decodes"), TurboTwinPointCloud::IsFileSizeAllowed(Limit));
	TestFalse(TEXT("one byte over 2 GB does not"), TurboTwinPointCloud::IsFileSizeAllowed(Limit + 1));
	TestTrue(TEXT("an unknown size (an older row) still loads"), TurboTwinPointCloud::IsFileSizeAllowed(0));
	return true;
}

bool FPointCloudManifestDataTest::RunTest(const FString& Parameters)
{
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("PointCloudManifestDataTest"));
	const FString Source = Dir / TEXT("survey.las");
	const FString DestPath = TEXT("/Temp/TurboTwinPointCloudManifestDataTest");
	TestTrue(TEXT("wrote the test file"), FFileHelper::SaveArrayToFile(MakeLas(1000), *Source));
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Dir, /*RequireExists=*/false, /*Tree=*/true); };

	FString Error;
	ULidarPointCloud* Cloud = Cast<ULidarPointCloud>(TurboTwinPointCloudImport::ImportFile(Source, DestPath, Error));
	if (!TestNotNull(FString::Printf(TEXT("imported a cloud (%s)"), *Error), Cloud))
	{
		return false;
	}

	UCookedUsdManifest* Manifest = NewObject<UCookedUsdManifest>();
	Manifest->PointClouds.Add(TSoftObjectPtr<UObject>(Cloud));

	// /Temp is never in the asset registry, so an editor session sees what it sees of a cloud that
	// only exists cooked: no loose copy on disk, so it stays out rather than risk the extract path.
	TestFalse(TEXT("an editor session refuses a cloud with no loose copy"), TurboTwinCookedManifest::ToMeshData(*Manifest).bIsValid);
	TestFalse(TEXT("the cache's gate agrees"), TurboTwinCookedManifest::CanLoadPath(FSoftObjectPath(Cloud)));

	{
		// A packaged build has no such gate.
		TGuardValue<bool> Packaged(GIsEditor, false);
		const FUSDMeshData Data = TurboTwinCookedManifest::ToMeshData(*Manifest);
		TestTrue(TEXT("a manifest holding only a cloud is valid"), Data.bIsValid);
		TestEqual(TEXT("it hands the cloud over"), Data.PointClouds.Num(), 1);
		if (Data.PointClouds.Num() == 1)
		{
			TestTrue(TEXT("the same cloud"), Data.PointClouds[0] == Cloud);
		}
		TestFalse(TEXT("an empty manifest stays invalid"), TurboTwinCookedManifest::ToMeshData(*NewObject<UCookedUsdManifest>()).bIsValid);
	}
	return true;
}

bool FPointCloudPlacementTest::RunTest(const FString& Parameters)
{
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("PointCloudPlacementTest"));
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Dir, /*RequireExists=*/false, /*Tree=*/true); };

	const auto Import = [this, &Dir](const TCHAR* Name, const TArray<uint8>& Las) -> ULidarPointCloud*
	{
		const FString Source = Dir / (FString(Name) + TEXT(".las"));
		TestTrue(TEXT("wrote the test file"), FFileHelper::SaveArrayToFile(Las, *Source));
		FString Error;
		return Cast<ULidarPointCloud>(TurboTwinPointCloudImport::ImportFile(Source, FString(TEXT("/Temp/TurboTwinPointCloudPlacementTest/")) + Name, Error));
	};

	// What pc_ingest writes: file zero is near the middle of the cloud, in LAS axes (Y north).
	ULidarPointCloud* Recentred = Import(TEXT("Recentred"), MakeLas(1000, -5.0, -2.5, -0.5));
	ULidarPointCloud* Offset = Import(TEXT("Offset"), MakeLas(1000, 100.0, 200.0, 30.0));
	ULidarPointCloud* Survey = Import(TEXT("Survey"), MakeLas(1000));
	if (!TestNotNull(TEXT("imported the recentred file"), Recentred) || !TestNotNull(TEXT("imported the offset file"), Offset) || !TestNotNull(TEXT("imported the survey file"), Survey))
	{
		return false;
	}

	// The web viewer draws file coordinates as they are, so the component carries what the plugin took out.
	const FVector RecentredOffset = TurboTwinPointCloud::GetFileOriginOffset(Recentred);
	TestTrue(FString::Printf(TEXT("a centred file barely moves (%s)"), *RecentredOffset.ToString()), RecentredOffset.IsNearlyZero(1.0));

	// Bounds centre of the offset file: (105, 202.5, 30.5) m in the file, with Y mirrored into Unreal.
	const FVector OffsetOffset = TurboTwinPointCloud::GetFileOriginOffset(Offset);
	TestTrue(FString::Printf(TEXT("the file's origin lands on the actor (%s)"), *OffsetOffset.ToString()),
		OffsetOffset.Equals(FVector(10500.0, -20250.0, 3050.0), 1.0));

	AddExpectedError(TEXT("not recentred"), EAutomationExpectedErrorFlags::Contains, 1);
	TestTrue(TEXT("survey coordinates stay centred, not thousands of kilometres away"), TurboTwinPointCloud::GetFileOriginOffset(Survey).IsZero());

	UWorld* World = GEditor->GetEditorWorldContext().World();
	FUSDMeshData Data;
	Data.bIsValid = true;
	Data.PointClouds.Add(Offset);
	ATwinAssetActor* Instance = ATwinAssetActor::SpawnInstance(World, Data, FTransform::Identity);
	if (!TestNotNull(TEXT("the spawner takes mesh data holding only a cloud"), Instance))
	{
		return false;
	}
	ON_SCOPE_EXIT { Instance->Destroy(); };
	TurboTwinPointCloud::AddComponents(*Instance, Data);

	const ULidarPointCloudComponent* Component = Instance->FindComponentByClass<ULidarPointCloudComponent>();
	if (TestNotNull(TEXT("the actor has a cloud component"), Component))
	{
		TestTrue(TEXT("it draws this cloud"), Component->GetPointCloud() == Offset);
		TestTrue(TEXT("it is registered"), Component->IsRegistered());
		TestTrue(TEXT("it sits where the file's origin says"), Component->GetRelativeLocation().Equals(OffsetOffset, 1.0));
		TestTrue(TEXT("the draw bounds surround the cloud, not the actor origin"), Component->Bounds.GetBox().IsInsideOrOn(OffsetOffset));
	}
	return true;
}

namespace
{
	class FWaitForPointCloudDecode : public IAutomationLatentCommand
	{
	public:
		FWaitForPointCloudDecode(FAutomationTestBase* InTest, TSharedRef<TStrongObjectPtr<UObject>> InCloud, TSharedRef<TOptional<bool>> InResult, FString InDir)
			: Test(InTest), Cloud(InCloud), Result(InResult), Dir(MoveTemp(InDir)), Deadline(FPlatformTime::Seconds() + 60.0)
		{
		}

		virtual bool Update() override
		{
			if (!Result->IsSet() && FPlatformTime::Seconds() < Deadline)
			{
				return false;
			}
			Test->TestTrue(TEXT("the decode finished, and reported success on the game thread"), Result->Get(false));
			Test->TestTrue(TEXT("the cloud holds the file's points"), TurboTwinPointCloud::HasPoints(Cloud->Get()));
			if (const ULidarPointCloud* Lidar = Cast<ULidarPointCloud>(Cloud->Get()))
			{
				Test->TestEqual(TEXT("every point arrived"), Lidar->GetNumPoints(), int64(1000));
			}
			IFileManager::Get().DeleteDirectory(*Dir, /*RequireExists=*/false, /*Tree=*/true);
			return true;
		}

	private:
		FAutomationTestBase* Test;
		TSharedRef<TStrongObjectPtr<UObject>> Cloud;
		TSharedRef<TOptional<bool>> Result;
		FString Dir;
		double Deadline;
	};
}

bool FPointCloudAsyncLoadTest::RunTest(const FString& Parameters)
{
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("PointCloudAsyncLoadTest"));
	const FString Source = Dir / TEXT("survey.las");
	TestTrue(TEXT("wrote the test file"), FFileHelper::SaveArrayToFile(MakeLas(1000), *Source));

	FString Error;
	TSharedRef<TOptional<bool>> Result = MakeShared<TOptional<bool>>();
	UObject* Cloud = TurboTwinPointCloud::LoadFile(Source, [this, Result](bool bSuccess)
	{
		TestTrue(TEXT("the callback is on the game thread"), IsInGameThread());
		*Result = bSuccess;
	}, Error);
	if (!TestNotNull(FString::Printf(TEXT("the decode started (%s)"), *Error), Cloud))
	{
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FWaitForPointCloudDecode(this, MakeShared<TStrongObjectPtr<UObject>>(Cloud), Result, Dir));

	FString MissingError;
	bool bMissingCalledBack = false;
	TestNull(TEXT("a missing file fails at once"), TurboTwinPointCloud::LoadFile(Dir / TEXT("missing.laz"), [&bMissingCalledBack](bool) { bMissingCalledBack = true; }, MissingError));
	TestFalse(TEXT("and says why"), MissingError.IsEmpty());

	const FString NonAsciiSource = Dir / TEXT("survéy.las");
	TestTrue(TEXT("wrote the file with a non-ASCII name"), FFileHelper::SaveArrayToFile(MakeLas(1000), *NonAsciiSource));
	FString AnsiError;
	TestNull(TEXT("a path the plugin would narrow to ANSI fails at once"),
		TurboTwinPointCloud::LoadFile(NonAsciiSource, [&bMissingCalledBack](bool) { bMissingCalledBack = true; }, AnsiError));
	TestTrue(FString::Printf(TEXT("and names the reason (%s)"), *AnsiError), AnsiError.Contains(TEXT("non-ASCII")));
	TestFalse(TEXT("a failure at the start makes no callback"), bMissingCalledBack);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_TURBOTWIN_POINT_CLOUD_IMPORT
