// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Engine/TimerHandle.h"
#include "ModuleBindings/TTaSpacetimeDBClient.g.h" // FTTaProcedureEventContext (waiter delegate parameter)
#include "ModuleBindings/TTcSpacetimeDBClient.g.h" // FTTcReducerEventContext (refusal delegate parameter)
#include "ModuleBindings/Types/TTcSavedViewType.g.h"
#include "ModuleBindings/Types/TTcSavedViewPoseType.g.h"
#include "TurboTwinSavedViewsSubsystem.generated.h"

class UTurboTwinSavedViewsSubsystem;
class UWorld;
class FTimerManager;

/**
 * @brief Keeps one get_asset_upload_url round trip alive for a saved-view capture.
 *
 * The generated procedure callback is a dynamic delegate, so it needs a UFUNCTION
 * on a UObject. Held by the subsystem for the round trip; the weak owner makes a
 * reply after teardown a no-op.
 */
UCLASS()
class UTurboTwinSavedViewUploadWaiter : public UObject
{
	GENERATED_BODY()

public:
	TWeakObjectPtr<UTurboTwinSavedViewsSubsystem> Owner;

	UFUNCTION()
	void OnComplete(const FTTaProcedureEventContext& Context, const FString& Result, bool bSuccess);
};

/**
 * @brief Saved views in Unreal: read the project's views, teleport to one, capture new
 * ones (pose plus a 640x360 JPEG screenshot without UI), and keep the org card
 * thumbnail (org `project.start_view_thumbnail`) in step with the start view.
 *
 * A view's pose is two geo points, eye and look-at, in the twins' elevation datum.
 * Reads are static so UTurboTwinSubsystem::ApplyProjectStartPose can use them without
 * a game instance. One capture runs at a time: the screenshot delegate is global.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinSavedViewsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;

	/** The project's saved views, oldest first. Empty before the saved_view subscription applied. */
	static TArray<FTTcSavedViewType> GetViews();

	/** project_config.start_view_id, unset when the project has no start view. */
	static TOptional<uint64> GetStartViewId();

	/** The view with @p ViewId from the local cache. */
	static bool FindView(uint64 ViewId, FTTcSavedViewType& OutView);

	/** The start view, when one is set and its row is in the cache. */
	static bool FindStartView(FTTcSavedViewType& OutView);

	/**
	 * Teleport the local camera to @p View: ATurboTwinCameraController::TeleportToLocation
	 * (FreeLook) when the player runs the TurboTwin camera, a plain pawn teleport otherwise.
	 * Needs final geo-referencing, or GeoToUnreal is wrong.
	 * @return False when there is no player controller.
	 */
	static bool TeleportToView(UWorld* World, const FTTcSavedViewType& View);

	/** True when the user may write views (project Writer or Admin, or org admin). The reducers check again. */
	static bool CanEdit();

	/** Capture the current pose and screenshot, then create_saved_view. */
	void CreateFromCurrentView(const FString& Name, const FString& Notes);

	/** Capture the current pose and screenshot, then set_saved_view_capture with the pose. */
	void UpdateToCurrentView(uint64 ViewId);

	/** Teleport to the stored pose, wait for the scene to settle, capture, set_saved_view_capture without a pose. */
	void RetakeScreenshot(uint64 ViewId);

	/** update_saved_view (text only). */
	void EditText(uint64 ViewId, const FString& Name, const FString& Notes);

	/** delete_saved_view; clears the org card thumbnail when it was the start view. */
	void DeleteView(uint64 ViewId);

	/** set_start_view (unset clears) and the org card thumbnail with it. */
	void SetStartView(TOptional<uint64> ViewId);

	/** A capture is in flight. */
	bool IsBusy() const { return Pending.IsSet(); }

	/** Last progress or error line, for the panel. */
	const FText& GetStatus() const { return Status; }

private:
	enum class ECaptureKind : uint8
	{
		Create,
		UpdatePose,
		Retake
	};

	struct FPendingCapture
	{
		ECaptureKind Kind = ECaptureKind::Create;
		uint64 ViewId = 0;
		FString Name;
		FString Notes;
		FTTcSavedViewPoseType Pose;
		TArray<uint8> Jpeg;
		bool bOwnerRetried = false;
		/** Tells a late HTTP reply of a timed-out capture from the current one. */
		uint32 Serial = 0;
	};

	friend class UTurboTwinSavedViewUploadWaiter;

	/** Eye = the player view point, look-at = a visibility trace along the view (fixed distance on a miss). */
	bool CapturePose(FTTcSavedViewPoseType& OutPose) const;

	/** Bind the screenshot delegate and request one frame without UI. */
	void RequestScreenshot();
	void HandleScreenshotCaptured(int32 Width, int32 Height, const TArray<FColor>& Colors);
	/** The screenshot (5 s) or the upload (60 s) did not finish: fail instead of staying busy. */
	void HandleCaptureTimeout();

	/** The game instance's timers: they survive a level travel, a world's do not. */
	FTimerManager* CaptureTimers() const;

	void StartPresign(const FString& BlobPath);
	void HandlePresignResult(const FString& Result, bool bSuccess);
	void PutJpeg(const FString& Url, const FString& BlobPath);

	/** The reducer call that ends a capture, after the upload. */
	void FinishCapture(const FString& BlobPath);
	void FailCapture(const FText& Reason);

	/** set_project_start_view_thumbnail on the org module for the current project. */
	void SetOrgStartThumbnail(const TOptional<FString>& Path);

	void SetStatus(const FText& InStatus);

	/** The core connection for a reducer call, with HandleReducerRefused bound to it. Null while offline. */
	UTTcDbConnection* CoreConnectionForWrite();

	/** A saved-view reducer the server refused (a Reader, a bad pose): the status says why. */
	UFUNCTION()
	void HandleReducerRefused(const FTTcReducerEventContext& Context, const FString& Error);

	TOptional<FPendingCapture> Pending;

	/** blob_owner from the last presign answer, stable for the life of the asset database. */
	FString CachedBlobOwner;

	FDelegateHandle ScreenshotHandle;
	FTimerHandle CaptureTimer;
	uint32 NextCaptureSerial = 0;

	UPROPERTY(Transient)
	TObjectPtr<UTurboTwinSavedViewUploadWaiter> Waiter;

	FText Status;
};
