// Copyright 2026 Arvikasoft.

#include "System/TurboTwinSavedViewsSubsystem.h"

#include "Camera/TurboTwinCameraController.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GeoreferencingFunctionLib.h"
#include "Helpers/STDBHelperUtilities.h"
#include "HttpModule.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "ImageUtils.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/Guid.h"
#include "Modules/ModuleManager.h"
#include "STDBOrganizationSubsystem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TimerManager.h"
#include "TurboTwinSubsystem.h"
#include "UnrealClient.h"

// Core module bindings: saved_view, project_config and the saved-view reducers.
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "Algo/AnyOf.h"
#include "ModuleBindings/Tables/TTcSavedViewTable.g.h"
#include "ModuleBindings/Tables/TTcProjectConfigTable.g.h"

#define LOCTEXT_NAMESPACE "SavedViews"

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinSavedViews, Log, All);

namespace
{
	/** Screenshot size: the plan's 640x360 JPEG, same as the web capture. */
	constexpr int32 SavedViewShotWidth = 640;
	constexpr int32 SavedViewShotHeight = 360;
	constexpr int32 SavedViewJpegQuality = 85;

	/** How far the look-at trace reaches (cm), and where the look-at lands on a miss (cm). */
	constexpr double SavedViewTraceDistanceCm = 500000.0; // 5 km
	constexpr double SavedViewMissDistanceCm = 10000.0;   // 100 m

	/** Retake: fixed settle delay after the teleport before the screenshot. A fixed
	 *  wait, not "tiles idle": on a slow link an image can come out half-loaded. */
	constexpr float SavedViewSettleSeconds = 2.0f;

	/** A screenshot that never arrives (no game viewport) fails the capture instead of keeping it busy. */
	constexpr float SavedViewScreenshotTimeoutSeconds = 5.0f;

	/** Presign plus PUT: a reply lost to an asset-module disconnect fails the capture instead of
	 *  leaving the panel busy for the rest of the session. */
	constexpr float SavedViewUploadTimeoutSeconds = 60.0f;

	const TCHAR* SavedViewClientName = TEXT("unreal");

	/** Prefixed: unity builds merge this module's .cpps. */
	UTTcDbConnection* SavedViewsCoreConnection()
	{
		UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection();
		return (Conn && Conn->Db) ? Conn : nullptr;
	}

	/** The current project's org row, through the project name the core connection is named after. */
	bool SavedViewsCurrentProject(FOrgProject& OutProject)
	{
		const UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
		const USTDBOrganizationSubsystem* Org = GEngine ? GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>() : nullptr;
		return Twins && Org && Org->GetProjectByName(Twins->GetCurrentConnectionName(), OutProject);
	}

	/** Geo point in the twins' elevation datum to world space. */
	FVector SavedViewGeoToWorld(const UObject* WorldContext, double Lat, double Lon, double Elev)
	{
		FGeographicCoordinates Geo;
		Geo.Latitude = Lat;
		Geo.Longitude = Lon;
		Geo.Altitude = Elev;
		return UCoordinateConversionLibrary::GeoToUnreal(WorldContext, Geo);
	}

	/** World space to a geo point in the twins' elevation datum. */
	FGeographicCoordinates SavedViewWorldToGeo(const UObject* WorldContext, const FVector& World)
	{
		return UCoordinateConversionLibrary::UnrealToGeo(WorldContext, World);
	}
}

void UTurboTwinSavedViewUploadWaiter::OnComplete(const FTTaProcedureEventContext& /*Context*/, const FString& Result, bool bSuccess)
{
	if (UTurboTwinSavedViewsSubsystem* S = Owner.Get())
	{
		S->HandlePresignResult(Result, bSuccess);
	}
}

void UTurboTwinSavedViewsSubsystem::Deinitialize()
{
	if (ScreenshotHandle.IsValid())
	{
		UGameViewportClient::OnScreenshotCaptured().Remove(ScreenshotHandle);
		ScreenshotHandle.Reset();
	}
	if (FTimerManager* Timers = CaptureTimers())
	{
		Timers->ClearTimer(CaptureTimer);
	}
	if (Waiter)
	{
		Waiter->Owner.Reset();
		Waiter = nullptr;
	}
	Pending.Reset();
	Super::Deinitialize();
}

// --- Reads -------------------------------------------------------------------

TArray<FTTcSavedViewType> UTurboTwinSavedViewsSubsystem::GetViews()
{
	TArray<FTTcSavedViewType> Views;
	if (UTTcDbConnection* Conn = SavedViewsCoreConnection())
	{
		if (Conn->Db->SavedView)
		{
			Views = Conn->Db->SavedView->Iter();
		}
	}
	Views.Sort([](const FTTcSavedViewType& A, const FTTcSavedViewType& B) { return A.ViewId < B.ViewId; });
	return Views;
}

TOptional<uint64> UTurboTwinSavedViewsSubsystem::GetStartViewId()
{
	UTTcDbConnection* Conn = SavedViewsCoreConnection();
	if (!Conn || !Conn->Db->ProjectConfig)
	{
		return {};
	}
	const FTTcProjectConfigType Config = Conn->Db->ProjectConfig->ConfigId->Find(0);
	return Config.StartViewId.IsSet() ? TOptional<uint64>(Config.StartViewId.Value) : TOptional<uint64>();
}

bool UTurboTwinSavedViewsSubsystem::FindView(uint64 ViewId, FTTcSavedViewType& OutView)
{
	UTTcDbConnection* Conn = SavedViewsCoreConnection();
	if (!Conn || !Conn->Db->SavedView || ViewId == 0)
	{
		return false;
	}
	OutView = Conn->Db->SavedView->ViewId->Find(ViewId);
	return OutView.ViewId == ViewId;
}

bool UTurboTwinSavedViewsSubsystem::FindStartView(FTTcSavedViewType& OutView)
{
	const TOptional<uint64> StartId = GetStartViewId();
	return StartId.IsSet() && FindView(StartId.GetValue(), OutView);
}

bool UTurboTwinSavedViewsSubsystem::TeleportToView(UWorld* World, const FTTcSavedViewType& View)
{
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return false;
	}

	const FVector Eye = SavedViewGeoToWorld(World, View.EyeLat, View.EyeLon, View.EyeElev);
	const FVector Look = SavedViewGeoToWorld(World, View.LookLat, View.LookLon, View.LookElev);
	const FRotator Rotation = (Look - Eye).Rotation();

	if (ATurboTwinCameraController* CC = Cast<ATurboTwinCameraController>(PC))
	{
		// FreeLook, so an airborne eye point does not drop a walking pawn.
		CC->TeleportToLocation(Eye, Rotation);
	}
	else
	{
		// A host controller without the TurboTwin camera: move its pawn the plain way.
		if (APawn* Pawn = PC->GetPawn())
		{
			Pawn->TeleportTo(Eye, Rotation);
		}
		PC->SetControlRotation(Rotation);
	}

	UE_LOG(LogTurboTwinSavedViews, Log, TEXT("Teleported to saved view %llu '%s'"), View.ViewId, *View.Name);
	return true;
}

bool UTurboTwinSavedViewsSubsystem::CanEdit()
{
	const USTDBOrganizationSubsystem* Org = GEngine ? GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>() : nullptr;
	if (!Org)
	{
		return false;
	}
	if (Org->GetUserRole() == ETToAdminRoleType::OrgAdmin)
	{
		return true;
	}
	FOrgProject Project;
	if (!SavedViewsCurrentProject(Project))
	{
		return false;
	}
	const EProjectUserRole Role = Org->GetProjectRole(Project.Id);
	return Role == EProjectUserRole::ProjectWriter || Role == EProjectUserRole::ProjectAdmin;
}

// --- Writes without a capture ------------------------------------------------

UTTcDbConnection* UTurboTwinSavedViewsSubsystem::CoreConnectionForWrite()
{
	UTTcDbConnection* Conn = SavedViewsCoreConnection();
	if (Conn)
	{
		// Unique: every write passes here, and a reconnect swaps the connection object.
		Conn->OnUnhandledReducerError.AddUniqueDynamic(this, &UTurboTwinSavedViewsSubsystem::HandleReducerRefused);
	}
	return Conn;
}

void UTurboTwinSavedViewsSubsystem::HandleReducerRefused(const FTTcReducerEventContext& Context, const FString& /*Error*/)
{
	// The delegate fires for every reducer event without a handler of its own, successes
	// included, and its Error is a placeholder: the status holds the outcome and the reason.
	static const TCHAR* const SavedViewReducers[] = {
		TEXT("create_saved_view"), TEXT("update_saved_view"), TEXT("delete_saved_view"),
		TEXT("set_start_view"), TEXT("set_saved_view_capture") };
	const FString& Name = Context.Event.Reducer.ReducerName;
	if (!Context.Event.Status.IsFailed()
		|| !Algo::AnyOf(SavedViewReducers, [&Name](const TCHAR* Known) { return Name == Known; }))
	{
		return;
	}
	const FString Reason = Context.Event.Status.GetAsFailed();
	UE_LOG(LogTurboTwinSavedViews, Warning, TEXT("%s refused: %s"), *Name, *Reason);
	SetStatus(FText::Format(LOCTEXT("Refused", "Not saved: {0}"), FText::FromString(Reason)));
}

void UTurboTwinSavedViewsSubsystem::EditText(uint64 ViewId, const FString& Name, const FString& Notes)
{
	if (UTTcDbConnection* Conn = CoreConnectionForWrite())
	{
		Conn->Reducers->UpdateSavedView(ViewId, Name.TrimStartAndEnd(), Notes);
		SetStatus(LOCTEXT("Edited", "Saved the text."));
	}
}

void UTurboTwinSavedViewsSubsystem::DeleteView(uint64 ViewId)
{
	UTTcDbConnection* Conn = CoreConnectionForWrite();
	if (!Conn)
	{
		return;
	}
	const TOptional<uint64> StartId = GetStartViewId();
	Conn->Reducers->DeleteSavedView(ViewId);
	// The reducer clears start_view_id itself; the org card copy is the client's job.
	if (StartId.IsSet() && StartId.GetValue() == ViewId)
	{
		SetOrgStartThumbnail({});
	}
	SetStatus(LOCTEXT("Deleted", "Deleted the view."));
}

void UTurboTwinSavedViewsSubsystem::SetStartView(TOptional<uint64> ViewId)
{
	UTTcDbConnection* Conn = CoreConnectionForWrite();
	if (!Conn)
	{
		return;
	}
	Conn->Reducers->SetStartView(ViewId.IsSet()
		? FStdbCoreModuleBindingsOptionalUInt64(ViewId.GetValue())
		: FStdbCoreModuleBindingsOptionalUInt64());

	TOptional<FString> Thumbnail;
	FTTcSavedViewType View;
	if (ViewId.IsSet() && FindView(ViewId.GetValue(), View) && View.ThumbnailPath.IsSet())
	{
		Thumbnail = View.ThumbnailPath.Value;
	}
	SetOrgStartThumbnail(Thumbnail);
	SetStatus(ViewId.IsSet() ? LOCTEXT("StartSet", "Set the start view.") : LOCTEXT("StartCleared", "Cleared the start view."));
}

void UTurboTwinSavedViewsSubsystem::SetOrgStartThumbnail(const TOptional<FString>& Path)
{
	// Not atomic with the core write: a crash in between leaves the old card image until
	// the next change (accepted in the plan).
	const USTDBOrganizationSubsystem* Org = GEngine ? GEngine->GetEngineSubsystem<USTDBOrganizationSubsystem>() : nullptr;
	UTToDbConnection* OrgConn = Org ? Org->GetOrgConnection() : nullptr;
	FOrgProject Project;
	if (!OrgConn || !OrgConn->Reducers || !SavedViewsCurrentProject(Project))
	{
		UE_LOG(LogTurboTwinSavedViews, Warning, TEXT("No org connection or project row: the project card thumbnail is not updated"));
		return;
	}
	OrgConn->Reducers->SetProjectStartViewThumbnail(static_cast<uint32>(Project.Id),
		Path.IsSet() ? FStdbOrgModuleBindingsOptionalString(Path.GetValue()) : FStdbOrgModuleBindingsOptionalString());
}

// --- Captures ----------------------------------------------------------------

void UTurboTwinSavedViewsSubsystem::CreateFromCurrentView(const FString& Name, const FString& Notes)
{
	if (IsBusy())
	{
		return;
	}
	FPendingCapture Capture;
	Capture.Kind = ECaptureKind::Create;
	Capture.Name = Name.TrimStartAndEnd();
	Capture.Notes = Notes;
	if (!CapturePose(Capture.Pose))
	{
		SetStatus(LOCTEXT("NoPose", "No camera to capture."));
		return;
	}
	Capture.Serial = ++NextCaptureSerial;
	Pending = MoveTemp(Capture);
	RequestScreenshot();
}

void UTurboTwinSavedViewsSubsystem::UpdateToCurrentView(uint64 ViewId)
{
	if (IsBusy())
	{
		return;
	}
	FPendingCapture Capture;
	Capture.Kind = ECaptureKind::UpdatePose;
	Capture.ViewId = ViewId;
	if (!CapturePose(Capture.Pose))
	{
		SetStatus(LOCTEXT("NoPose", "No camera to capture."));
		return;
	}
	Capture.Serial = ++NextCaptureSerial;
	Pending = MoveTemp(Capture);
	RequestScreenshot();
}

void UTurboTwinSavedViewsSubsystem::RetakeScreenshot(uint64 ViewId)
{
	FTTcSavedViewType View;
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (IsBusy() || !World || !FindView(ViewId, View) || !TeleportToView(World, View))
	{
		return;
	}
	FPendingCapture Capture;
	Capture.Kind = ECaptureKind::Retake;
	Capture.ViewId = ViewId;
	Capture.Serial = ++NextCaptureSerial;
	Pending = MoveTemp(Capture);
	SetStatus(LOCTEXT("Settling", "Waiting for the scene to load..."));
	// The game instance's timers, not the world's: a level travel during the wait would drop a
	// world timer and leave the capture pending, the panel busy, for the rest of the session.
	CaptureTimers()->SetTimer(CaptureTimer,
		FTimerDelegate::CreateUObject(this, &UTurboTwinSavedViewsSubsystem::RequestScreenshot),
		SavedViewSettleSeconds, false);
}

bool UTurboTwinSavedViewsSubsystem::CapturePose(FTTcSavedViewPoseType& OutPose) const
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return false;
	}

	FVector EyeWorld;
	FRotator ViewRot;
	PC->GetPlayerViewPoint(EyeWorld, ViewRot);
	const FVector Dir = ViewRot.Vector();

	FVector LookWorld = EyeWorld + Dir * SavedViewMissDistanceCm;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SavedViewLookAt), /*bTraceComplex=*/false);
	if (APawn* Pawn = PC->GetPawn())
	{
		Params.AddIgnoredActor(Pawn);
	}
	FHitResult Hit;
	// A hit closer than a metre would make the two points nearly equal, which the reducer refuses.
	if (World->LineTraceSingleByChannel(Hit, EyeWorld, EyeWorld + Dir * SavedViewTraceDistanceCm, ECC_Visibility, Params)
		&& Hit.Distance > 100.0)
	{
		LookWorld = Hit.ImpactPoint;
	}

	const FGeographicCoordinates Eye = SavedViewWorldToGeo(World, EyeWorld);
	const FGeographicCoordinates Look = SavedViewWorldToGeo(World, LookWorld);
	OutPose.EyeLat = Eye.Latitude;
	OutPose.EyeLon = Eye.Longitude;
	OutPose.EyeElev = Eye.Altitude;
	OutPose.LookLat = Look.Latitude;
	OutPose.LookLon = Look.Longitude;
	OutPose.LookElev = Look.Altitude;
	return true;
}

void UTurboTwinSavedViewsSubsystem::RequestScreenshot()
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!Pending.IsSet() || !World)
	{
		return;
	}
	SetStatus(LOCTEXT("Capturing", "Taking the screenshot..."));
	if (!ScreenshotHandle.IsValid())
	{
		ScreenshotHandle = UGameViewportClient::OnScreenshotCaptured().AddUObject(
			this, &UTurboTwinSavedViewsSubsystem::HandleScreenshotCaptured);
	}
	// bShowUI=false: the views panel and the HUD stay out of the image (the bug report
	// grabs the widget with its UMG on purpose, this does not).
	FScreenshotRequest::RequestScreenshot(/*bInShowUI=*/false);
	CaptureTimers()->SetTimer(CaptureTimer,
		FTimerDelegate::CreateUObject(this, &UTurboTwinSavedViewsSubsystem::HandleCaptureTimeout),
		SavedViewScreenshotTimeoutSeconds, false);
}

void UTurboTwinSavedViewsSubsystem::HandleCaptureTimeout()
{
	FailCapture(ScreenshotHandle.IsValid()
		? LOCTEXT("ShotTimeout", "The screenshot did not arrive.")
		: LOCTEXT("UploadTimeout", "The upload did not finish."));
}

FTimerManager* UTurboTwinSavedViewsSubsystem::CaptureTimers() const
{
	UGameInstance* GI = GetGameInstance();
	return GI ? &GI->GetTimerManager() : nullptr;
}

void UTurboTwinSavedViewsSubsystem::HandleScreenshotCaptured(int32 Width, int32 Height, const TArray<FColor>& Colors)
{
	UGameViewportClient::OnScreenshotCaptured().Remove(ScreenshotHandle);
	ScreenshotHandle.Reset();
	if (FTimerManager* Timers = CaptureTimers())
	{
		Timers->ClearTimer(CaptureTimer);
	}
	if (!Pending.IsSet())
	{
		return; // someone else's screenshot, or ours after a timeout
	}
	if (Width <= 0 || Height <= 0 || Colors.Num() < Width * Height)
	{
		FailCapture(LOCTEXT("ShotEmpty", "The screenshot was empty."));
		return;
	}

	// Centre crop to 16:9, then scale: a viewport of any shape gives the same card shape.
	TArray<FColor> Scaled;
	FImageUtils::CropAndScaleImage(Width, Height, SavedViewShotWidth, SavedViewShotHeight, Colors, Scaled);

	IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName("ImageWrapper"));
	const TSharedPtr<IImageWrapper> Wrapper = Module.CreateImageWrapper(EImageFormat::JPEG);
	// FColor is BGRA in memory. JPEG, not WebP: IImageWrapper decodes no WebP, and the web capture is JPEG too.
	if (!Wrapper.IsValid() || !Wrapper->SetRaw(Scaled.GetData(), Scaled.Num() * sizeof(FColor),
		SavedViewShotWidth, SavedViewShotHeight, ERGBFormat::BGRA, 8))
	{
		FailCapture(LOCTEXT("EncodeFailed", "Could not encode the screenshot."));
		return;
	}
	const TArray64<uint8> Compressed = Wrapper->GetCompressed(SavedViewJpegQuality);
	Pending->Jpeg.Append(Compressed.GetData(), Compressed.Num());

	// A new name per capture, never an overwrite, so no cached image outlives a retake.
	// The superseded image stays in storage (nothing deletes old files under thumbnails/), and the
	// asset module's referenced-path refusal does not know saved-view paths.
	CaptureTimers()->SetTimer(CaptureTimer,
		FTimerDelegate::CreateUObject(this, &UTurboTwinSavedViewsSubsystem::HandleCaptureTimeout),
		SavedViewUploadTimeoutSeconds, false);
	const FString Name = FString::Printf(TEXT("view-%s.jpg"), *FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower));
	StartPresign(CachedBlobOwner.IsEmpty()
		? FString::Printf(TEXT("thumbnails/%s"), *Name)
		: FString::Printf(TEXT("%s/thumbnails/%s"), *CachedBlobOwner, *Name));
}

void UTurboTwinSavedViewsSubsystem::StartPresign(const FString& BlobPath)
{
	UTTaDbConnection* Conn = FSTDBHelperUtilities::GetAssetConnection();
	if (!Conn || !Conn->Procedures)
	{
		FailCapture(LOCTEXT("NoAssets", "No asset module connection for the upload."));
		return;
	}
	SetStatus(LOCTEXT("Uploading", "Uploading the screenshot..."));
	if (Waiter)
	{
		Waiter->Owner.Reset(); // a stray reply to an older call is ignored
	}
	Waiter = NewObject<UTurboTwinSavedViewUploadWaiter>(this);
	Waiter->Owner = this;
	FTTaOnGetAssetUploadUrlComplete Callback;
	Callback.BindDynamic(Waiter.Get(), &UTurboTwinSavedViewUploadWaiter::OnComplete);
	Conn->Procedures->GetAssetUploadUrl(BlobPath, Callback);
}

void UTurboTwinSavedViewsSubsystem::HandlePresignResult(const FString& Result, bool bSuccess)
{
	if (!Pending.IsSet())
	{
		return;
	}
	if (!bSuccess)
	{
		FailCapture(LOCTEXT("PresignFailed", "get_asset_upload_url failed."));
		return;
	}

	// The module's {success, data:{url | exists, blob_path, blob_owner}} envelope.
	TSharedPtr<FJsonObject> Json;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Result);
	bool bOk = false;
	const TSharedPtr<FJsonObject>* Data = nullptr;
	if (!FJsonSerializer::Deserialize(Reader, Json) || !Json.IsValid()
		|| !Json->TryGetBoolField(TEXT("success"), bOk) || !bOk
		|| !Json->TryGetObjectField(TEXT("data"), Data) || !Data || !Data->IsValid())
	{
		FString Error;
		if (Json.IsValid())
		{
			Json->TryGetStringField(TEXT("error"), Error);
		}
		UE_LOG(LogTurboTwinSavedViews, Warning, TEXT("get_asset_upload_url refused: %s"), *Error);
		FailCapture(FText::Format(LOCTEXT("PresignRefused", "Upload refused: {0}"), FText::FromString(Error)));
		return;
	}

	FString Url, BlobPath, Owner;
	bool bExists = false;
	(*Data)->TryGetStringField(TEXT("url"), Url);
	(*Data)->TryGetStringField(TEXT("blob_path"), BlobPath);
	(*Data)->TryGetStringField(TEXT("blob_owner"), Owner);
	(*Data)->TryGetBoolField(TEXT("exists"), bExists);
	CachedBlobOwner = Owner;

	if (bExists)
	{
		FinishCapture(BlobPath); // a row already references the path: register it as it is
		return;
	}
	// The first upload went out without the owner: presign once more with the owned path,
	// as the webclient does, rather than spend the upload on a root path.
	if (!Owner.IsEmpty() && !BlobPath.StartsWith(Owner + TEXT("/")) && !Pending->bOwnerRetried)
	{
		Pending->bOwnerRetried = true;
		StartPresign(FString::Printf(TEXT("%s/%s"), *Owner, *BlobPath));
		return;
	}
	if (Url.IsEmpty())
	{
		FailCapture(LOCTEXT("NoUrl", "get_asset_upload_url answered no URL."));
		return;
	}
	PutJpeg(Url, BlobPath);
}

void UTurboTwinSavedViewsSubsystem::PutJpeg(const FString& Url, const FString& BlobPath)
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetVerb(TEXT("PUT"));
	Req->SetURL(Url);
	Req->SetHeader(TEXT("x-ms-blob-type"), TEXT("BlockBlob"));
	Req->SetHeader(TEXT("Content-Type"), TEXT("image/jpeg"));
	Req->SetContent(Pending->Jpeg);

	TWeakObjectPtr<UTurboTwinSavedViewsSubsystem> WeakSelf(this);
	const uint32 Serial = Pending->Serial;
	Req->OnProcessRequestComplete().BindLambda(
		[WeakSelf, BlobPath, Serial](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
		{
			UTurboTwinSavedViewsSubsystem* Self = WeakSelf.Get();
			if (!Self || !Self->Pending.IsSet() || Self->Pending->Serial != Serial)
			{
				return; // a capture that already timed out: never finish a newer one with this path
			}
			const int32 Code = Response.IsValid() ? Response->GetResponseCode() : 0;
			if (!bConnected || Code < 200 || Code >= 300)
			{
				UE_LOG(LogTurboTwinSavedViews, Warning, TEXT("Screenshot PUT failed (HTTP %d)"), Code);
				Self->FailCapture(FText::Format(LOCTEXT("PutFailed", "Upload failed (HTTP {0})."), Code));
				return;
			}
			Self->FinishCapture(BlobPath);
		});
	Req->ProcessRequest();
}

void UTurboTwinSavedViewsSubsystem::FinishCapture(const FString& BlobPath)
{
	UTTcDbConnection* Conn = CoreConnectionForWrite();
	if (!Pending.IsSet() || !Conn)
	{
		FailCapture(LOCTEXT("NoCore", "No project connection."));
		return;
	}
	const FPendingCapture Capture = MoveTemp(Pending.GetValue());
	Pending.Reset();
	if (FTimerManager* Timers = CaptureTimers())
	{
		Timers->ClearTimer(CaptureTimer);
	}

	switch (Capture.Kind)
	{
	case ECaptureKind::Create:
		Conn->Reducers->CreateSavedView(Capture.Name, Capture.Notes, Capture.Pose,
			FStdbCoreModuleBindingsOptionalString(BlobPath),
			FStdbCoreModuleBindingsOptionalString(SavedViewClientName));
		SetStatus(LOCTEXT("Created", "Saved the view."));
		return;
	case ECaptureKind::UpdatePose:
		Conn->Reducers->SetSavedViewCapture(Capture.ViewId,
			FStdbCoreModuleBindingsOptionalTTcSavedViewPose(Capture.Pose), BlobPath, SavedViewClientName);
		SetStatus(LOCTEXT("Updated", "Updated the view to the current camera."));
		break;
	case ECaptureKind::Retake:
		Conn->Reducers->SetSavedViewCapture(Capture.ViewId,
			FStdbCoreModuleBindingsOptionalTTcSavedViewPose(), BlobPath, SavedViewClientName);
		SetStatus(LOCTEXT("Retaken", "Retook the screenshot."));
		break;
	}

	// A new image on the start view is a new project card image.
	const TOptional<uint64> StartId = GetStartViewId();
	if (StartId.IsSet() && StartId.GetValue() == Capture.ViewId)
	{
		SetOrgStartThumbnail(BlobPath);
	}
}

void UTurboTwinSavedViewsSubsystem::FailCapture(const FText& Reason)
{
	if (ScreenshotHandle.IsValid())
	{
		UGameViewportClient::OnScreenshotCaptured().Remove(ScreenshotHandle);
		ScreenshotHandle.Reset();
	}
	if (FTimerManager* Timers = CaptureTimers())
	{
		Timers->ClearTimer(CaptureTimer);
	}

	if (Waiter)
	{
		Waiter->Owner.Reset(); // a late presign reply must not drive the next capture
	}

	// A new view is still worth keeping without its picture; a retake or an update is not
	// (set_saved_view_capture needs a path).
	if (Pending.IsSet() && Pending->Kind == ECaptureKind::Create)
	{
		if (UTTcDbConnection* Conn = CoreConnectionForWrite())
		{
			Conn->Reducers->CreateSavedView(Pending->Name, Pending->Notes, Pending->Pose,
				FStdbCoreModuleBindingsOptionalString(), FStdbCoreModuleBindingsOptionalString());
		}
	}
	Pending.Reset();
	UE_LOG(LogTurboTwinSavedViews, Warning, TEXT("Saved view capture failed: %s"), *Reason.ToString());
	SetStatus(Reason);
}

void UTurboTwinSavedViewsSubsystem::SetStatus(const FText& InStatus)
{
	Status = InStatus;
}

#undef LOCTEXT_NAMESPACE
