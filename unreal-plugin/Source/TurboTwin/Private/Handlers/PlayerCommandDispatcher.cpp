// Copyright 2026 Arvikasoft.

#include "Handlers/PlayerCommandDispatcher.h"
#include "STDBMultiplayerSubsystem.h"
#include "Highlight/TwinHighlightSubsystem.h"
#include "Highlight/TwinRelationshipCascadeSubsystem.h"
#include "Camera/TurboTwinCameraController.h"
#include "Camera/TurboTwinCameraFlightComponent.h"
#include "TurboTwinSubsystem.h"
#include "TurboTwinToolsFrameworkSubsystem.h"
#include "Tools/TwinSelectionToolBase.h"
#include "TwinActor.h"
#include "TwinInfo/TwinInfoPanelSubsystem.h"
#include "Clustering/TwinIconClusterManager.h"
#include "Effects/TurboTwinEffectSubsystem.h"
#include "GeoreferencingFunctionLib.h" // UCoordinateConversionLibrary::GeoToUnreal (captured-view fly-to-location)

DEFINE_LOG_CATEGORY_STATIC(LogPlayerCommandDispatcher, Log, All);

namespace
{
	/** HighlightGeo colour (#FF3DE8), the same in every viewer, whoever sent the command. */
	const FColor GeoHighlightColor(0xFF, 0x3D, 0xE8);
}

void UPlayerCommandDispatcher::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	if (!GI)
	{
		return;
	}

	USTDBMultiplayerSubsystem* MpSub = GI->GetSubsystem<USTDBMultiplayerSubsystem>();
	if (!MpSub)
	{
		return;
	}

	MpSub->OnPlayerCommandReceived.AddDynamic(this, &UPlayerCommandDispatcher::HandlePlayerCommand);
	MpSub->OnPresenceReady.AddDynamic(this, &UPlayerCommandDispatcher::HandlePresenceReady);
	MpSub->OnSessionLeft.AddDynamic(this, &UPlayerCommandDispatcher::HandleSessionLeft);
	bBound = true;

	UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("Initialize: Bound to OnPlayerCommandReceived, OnPresenceReady and OnSessionLeft"));

	// Per-world subsystem: when this world arrives by travel mid-session, presence
	// came up in the previous world and OnPresenceReady will not fire again.
	if (MpSub->IsPresenceReady())
	{
		HandlePresenceReady(MpSub->GetPresenceId());
	}
}

void UPlayerCommandDispatcher::Deinitialize()
{
	if (bBound)
	{
		if (UWorld* World = GetWorld())
		{
			if (UGameInstance* GI = World->GetGameInstance())
			{
				if (USTDBMultiplayerSubsystem* MpSub = GI->GetSubsystem<USTDBMultiplayerSubsystem>())
				{
					MpSub->OnPlayerCommandReceived.RemoveAll(this);
					MpSub->OnPresenceReady.RemoveAll(this);
					MpSub->OnSessionLeft.RemoveAll(this);
				}
			}
		}
		bBound = false;
	}

	Super::Deinitialize();
}

void UPlayerCommandDispatcher::HandlePlayerCommand(const FTmpPlayerCommandEventType& Cmd)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Resolve source player color from the MP subsystem
	FString SourceColor;
	if (UGameInstance* GI = World->GetGameInstance())
	{
		if (USTDBMultiplayerSubsystem* MpSub = GI->GetSubsystem<USTDBMultiplayerSubsystem>())
		{
			SourceColor = MpSub->GetAvatarColorForPresence(Cmd.SourcePresenceId);
		}
	}

	// Camera commands are refused as a group when the local controller has opted out of remote
	// control (e.g. a group leader with Participate off). Highlight and selection still apply.
	switch (Cmd.CommandType)
	{
	case ETmpCommandTypeType::FlyToTwin:
	case ETmpCommandTypeType::FlyToLocation:
	case ETmpCommandTypeType::FlyAlongPath:
	case ETmpCommandTypeType::LookAtTwin:
	case ETmpCommandTypeType::LookAtLocation:
	case ETmpCommandTypeType::FlyAndLookAt:
	case ETmpCommandTypeType::OrbitTwin:
	case ETmpCommandTypeType::FollowTwin:
	case ETmpCommandTypeType::StopCamera:
	case ETmpCommandTypeType::SetCameraMode:
		if (const ATurboTwinCameraController* CameraPC = Cast<ATurboTwinCameraController>(World->GetFirstPlayerController()))
		{
			if (!CameraPC->AcceptsRemoteCameraCommands())
			{
				UE_LOG(LogPlayerCommandDispatcher, Verbose, TEXT("Ignoring remote camera command %d - local camera refuses remote control"), (int32)Cmd.CommandType);
				return;
			}
		}
		break;
	default:
		break;
	}

	switch (Cmd.CommandType)
	{
	case ETmpCommandTypeType::HighlightTwin:
	{
		UTwinHighlightSubsystem* HighlightSub = World->GetSubsystem<UTwinHighlightSubsystem>();
		if (!HighlightSub)
		{
			break;
		}

		FHighlightParams Params;
		Params.DurationMs = 5000;          // slow + long, matches the old selection feel
		Params.PulseFrequencyHz = 0.75f;   // slower breath than the FHighlightParams default
		if (!SourceColor.IsEmpty())
		{
			FColor ParsedColor = FColor::FromHex(SourceColor);
			Params.Color = FLinearColor(ParsedColor);
		}
		if (Cmd.DurationMs.bHasValue)
		{
			Params.DurationMs = static_cast<int32>(Cmd.DurationMs.Value);
		}
		if (Cmd.Message.bHasValue)
		{
			Params.Message = Cmd.Message.Value;
		}

		for (const FString& TwinId : Cmd.TwinIds)
		{
			CommandHighlightHandles.Add(HighlightSub->HighlightTwin(TwinId, Params));
		}

		UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("HighlightTwin: %d twins highlighted"), Cmd.TwinIds.Num());
		break;
	}

	case ETmpCommandTypeType::HighlightGeo:
	{
		UTwinHighlightSubsystem* HighlightSub = World->GetSubsystem<UTwinHighlightSubsystem>();
		if (!HighlightSub)
		{
			break;
		}

		FHighlightParams Params;
		Params.DurationMs = 5000;          // slow + long, matches the old selection feel
		Params.PulseFrequencyHz = 0.75f;   // slower breath than the FHighlightParams default
		Params.Color = FLinearColor(GeoHighlightColor); // fixed, not the sender's avatar colour
		if (Cmd.DurationMs.bHasValue)
		{
			Params.DurationMs = static_cast<int32>(Cmd.DurationMs.Value);
		}
		if (Cmd.Message.bHasValue)
		{
			Params.Message = Cmd.Message.Value;
		}

		// Every geometry (polygon, line string, point); empty PropertyNames = all of the twin's geo.
		for (const FString& TwinId : Cmd.TwinIds)
		{
			CommandHighlightHandles.Add(HighlightSub->HighlightGeo(TwinId, Cmd.PropertyNames, Params));
		}

		UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("HighlightGeo: %d twins highlighted"), Cmd.TwinIds.Num());
		break;
	}

	case ETmpCommandTypeType::FlyToTwin:
	{
		if (Cmd.TwinIds.Num() == 0)
		{
			break;
		}

		// Use 0 for auto-calculated duration, or the specified duration if provided
		float FlyDuration = 0.0f;
		if (Cmd.DurationMs.bHasValue && Cmd.DurationMs.Value > 0)
		{
			FlyDuration = static_cast<float>(Cmd.DurationMs.Value) / 1000.0f;
		}

		ATurboTwinCameraController* CameraPC = Cast<ATurboTwinCameraController>(World->GetFirstPlayerController());
		if (CameraPC)
		{
			CameraPC->FlyToTwin(Cmd.TwinIds[0], FlyDuration);
			UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("FlyToTwin: Flying to '%s' (%s)"), *Cmd.TwinIds[0],
				FlyDuration > 0.0f ? *FString::Printf(TEXT("%.1fs"), FlyDuration) : TEXT("auto"));
		}
		break;
	}

	case ETmpCommandTypeType::FlyToLocation:
	{
		if (!Cmd.Latitude.bHasValue || !Cmd.Longitude.bHasValue)
		{
			break;
		}

		// Use 0 for auto-calculated duration, or the specified duration if provided
		float FlyDuration = 0.0f;
		if (Cmd.DurationMs.bHasValue && Cmd.DurationMs.Value > 0)
		{
			FlyDuration = static_cast<float>(Cmd.DurationMs.Value) / 1000.0f;
		}

		ATurboTwinCameraController* CameraPC = Cast<ATurboTwinCameraController>(World->GetFirstPlayerController());
		if (CameraPC)
		{
			double Alt = Cmd.Altitude.bHasValue ? Cmd.Altitude.Value : 0.0;
			CameraPC->FlyToGeoCoordinate(Cmd.Latitude.Value, Cmd.Longitude.Value, Alt, FlyDuration);
			UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("FlyToLocation: Flying to (%.6f, %.6f, %.1f) (%s)"),
				Cmd.Latitude.Value, Cmd.Longitude.Value, Alt,
				FlyDuration > 0.0f ? *FString::Printf(TEXT("%.1fs"), FlyDuration) : TEXT("auto"));
		}
		break;
	}

	case ETmpCommandTypeType::FlyAlongPath:
	{
		// Phase C-2: fly the camera along the authored waypoint path. The agent
		// has already reversed the path when the authoring `reverse` flag was set,
		// so we fly `Cmd.Path` exactly as received. Waypoints arrive as geo
		// (CommandLocation); convert each to world and hand to the spline flight.
		//
		// NOTE: `Cmd.Path` is the new `PlayerCommandEvent.path` column
		// (Option<Vec<CommandLocation>>). The exact accessor below (.bHasValue /
		// .Value as a TArray<FTmpCommandLocationType>) must match the REGENERATED
		// mp binding — this compiles only once STDBMultiplayerModuleBindings is
		// regenerated for the new FlyAlongPath variant + path column.
		if (!Cmd.Path.bHasValue || Cmd.Path.Value.Num() < 2)
		{
			UE_LOG(LogPlayerCommandDispatcher, Warning,
				TEXT("FlyAlongPath: fewer than 2 waypoints — skipping"));
			break;
		}

		float Duration = 0.0f; // 0 => flight derives from path length
		if (Cmd.DurationMs.bHasValue && Cmd.DurationMs.Value > 0)
		{
			Duration = static_cast<float>(Cmd.DurationMs.Value) / 1000.0f;
		}

		ATurboTwinCameraController* CameraPC = Cast<ATurboTwinCameraController>(World->GetFirstPlayerController());
		if (CameraPC)
		{
			TArray<FVector> WorldWaypoints;
			WorldWaypoints.Reserve(Cmd.Path.Value.Num());
			for (const FTmpCommandLocationType& P : Cmd.Path.Value)
			{
				FGeographicCoordinates Geo;
				Geo.Latitude = P.Latitude;
				Geo.Longitude = P.Longitude;
				Geo.Altitude = P.Altitude.bHasValue ? P.Altitude.Value : 0.0;
				WorldWaypoints.Add(UCoordinateConversionLibrary::GeoToUnreal(CameraPC, Geo));
			}
			CameraPC->FlyAlongPath(WorldWaypoints, Duration);
			UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("FlyAlongPath: %d waypoints (%s)"),
				WorldWaypoints.Num(),
				Duration > 0.0f ? *FString::Printf(TEXT("%.1fs"), Duration) : TEXT("auto"));
		}
		break;
	}

	case ETmpCommandTypeType::LookAtTwin:
	{
		if (Cmd.TwinIds.Num() == 0)
		{
			break;
		}

		float Duration = 0.5f;
		if (Cmd.DurationMs.bHasValue && Cmd.DurationMs.Value > 0)
		{
			Duration = static_cast<float>(Cmd.DurationMs.Value) / 1000.0f;
		}

		ATurboTwinCameraController* CameraPC = Cast<ATurboTwinCameraController>(World->GetFirstPlayerController());
		if (CameraPC)
		{
			CameraPC->LookAtTwin(Cmd.TwinIds[0], Duration);
			UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("LookAtTwin: Looking at '%s' (%.1fs)"), *Cmd.TwinIds[0], Duration);
		}
		break;
	}

	case ETmpCommandTypeType::LookAtLocation:
	{
		if (!Cmd.Latitude.bHasValue || !Cmd.Longitude.bHasValue)
		{
			break;
		}

		float Duration = 0.5f;
		if (Cmd.DurationMs.bHasValue && Cmd.DurationMs.Value > 0)
		{
			Duration = static_cast<float>(Cmd.DurationMs.Value) / 1000.0f;
		}

		ATurboTwinCameraController* CameraPC = Cast<ATurboTwinCameraController>(World->GetFirstPlayerController());
		if (CameraPC)
		{
			double Alt = Cmd.Altitude.bHasValue ? Cmd.Altitude.Value : 0.0;
			CameraPC->LookAtLocation(Cmd.Latitude.Value, Cmd.Longitude.Value, Alt, Duration);
			UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("LookAtLocation: Looking at (%.6f, %.6f, %.1f) (%.1fs)"),
				Cmd.Latitude.Value, Cmd.Longitude.Value, Alt, Duration);
		}
		break;
	}

	case ETmpCommandTypeType::FlyAndLookAt:
	{
		if (!Cmd.FlyTarget.bHasValue || !Cmd.LookAtTarget.bHasValue)
		{
			break;
		}

		float FlyDuration = 5.0f;
		if (Cmd.DurationMs.bHasValue && Cmd.DurationMs.Value > 0)
		{
			FlyDuration = static_cast<float>(Cmd.DurationMs.Value) / 1000.0f;
		}

		float BlendStart = 0.0f;
		if (Cmd.LookAtBlendStart.bHasValue)
		{
			BlendStart = Cmd.LookAtBlendStart.Value;
		}

		ATurboTwinCameraController* CameraPC = Cast<ATurboTwinCameraController>(World->GetFirstPlayerController());
		if (!CameraPC)
		{
			break;
		}

		const FTmpCommandTargetType& FlyTarget = Cmd.FlyTarget.Value;
		const FTmpCommandTargetType& LookTarget = Cmd.LookAtTarget.Value;

		// Both targets are twins
		if (FlyTarget.IsTwin() && LookTarget.IsTwin())
		{
			CameraPC->FlyToTwinLookAtTwin(FlyTarget.GetAsTwin(), LookTarget.GetAsTwin(), FlyDuration, BlendStart);
			UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("FlyAndLookAt: Fly to twin '%s', look at twin '%s' (%.1fs, blend=%.2f)"),
				*FlyTarget.GetAsTwin(), *LookTarget.GetAsTwin(), FlyDuration, BlendStart);
		}
		// Fly to twin, look at location
		else if (FlyTarget.IsTwin() && LookTarget.IsLocation())
		{
			FTmpCommandLocationType Loc = LookTarget.GetAsLocation();
			double Alt = Loc.Altitude.bHasValue ? Loc.Altitude.Value : 0.0;
			CameraPC->FlyToTwinLookAtLocation(FlyTarget.GetAsTwin(), Loc.Latitude, Loc.Longitude, Alt, FlyDuration, BlendStart);
			UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("FlyAndLookAt: Fly to twin '%s', look at location (%.1fs)"),
				*FlyTarget.GetAsTwin(), FlyDuration);
		}
		// Fly to a LOCATION (the "Capture current view" case: fly = the captured camera
		// position), looking at a location (captured focus point) or a twin. Compose from
		// geo->world + the FlyToLocation(FVector, LookRotation) API so no flight-component
		// change is needed. Without this arm a captured view logged "Unsupported ..." and
		// the camera never moved in a real Unreal run (it only replayed in the web preview).
		else if (FlyTarget.IsLocation())
		{
			const FTmpCommandLocationType FlyLoc = FlyTarget.GetAsLocation();
			FGeographicCoordinates FlyGeo;
			FlyGeo.Latitude = FlyLoc.Latitude;
			FlyGeo.Longitude = FlyLoc.Longitude;
			FlyGeo.Altitude = FlyLoc.Altitude.bHasValue ? FlyLoc.Altitude.Value : 0.0;
			const FVector FlyWorld = UCoordinateConversionLibrary::GeoToUnreal(CameraPC, FlyGeo);

			// Resolve the look-at world position: a twin's geometry centre (its pivot can sit far
			// from its meshes), or another location.
			bool bHaveLook = false;
			FVector LookWorld = FVector::ZeroVector;
			if (LookTarget.IsTwin())
			{
				UTurboTwinSubsystem* TwinSub = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
				ATwinActor* LookTwinActor = nullptr;
				if (TwinSub && TwinSub->GetTwinActorInSceneById(LookTarget.GetAsTwin(), LookTwinActor) && LookTwinActor)
				{
					LookWorld = LookTwinActor->GetGeometryCentreWorldLocation();
					bHaveLook = true;
				}
			}
			else if (LookTarget.IsLocation())
			{
				const FTmpCommandLocationType LookLoc = LookTarget.GetAsLocation();
				FGeographicCoordinates LookGeo;
				LookGeo.Latitude = LookLoc.Latitude;
				LookGeo.Longitude = LookLoc.Longitude;
				LookGeo.Altitude = LookLoc.Altitude.bHasValue ? LookLoc.Altitude.Value : 0.0;
				LookWorld = UCoordinateConversionLibrary::GeoToUnreal(CameraPC, LookGeo);
				bHaveLook = true;
			}

			if (bHaveLook)
			{
				// Use the look-at API, NOT bare FlyToLocation: FlyToLocation focuses the
				// destination for the whole flight (bHasFocusTarget) and never honours a
				// passed look rotation, so the camera ended facing where it flew TO, not the
				// look target. FlyToLocationWithLookAt clears that focus and steers at the
				// look-at point (blend from travel direction at BlendStart).
				CameraPC->FlyToLocationWithLookAt(FlyWorld, LookWorld, FlyDuration, BlendStart);
				UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("FlyAndLookAt: Fly to location, look at %s (%.1fs, blend=%.2f)"),
					LookTarget.IsTwin() ? *LookTarget.GetAsTwin() : TEXT("location"), FlyDuration, BlendStart);
			}
			else
			{
				UE_LOG(LogPlayerCommandDispatcher, Warning,
					TEXT("FlyAndLookAt: fly-to-location look target unresolved (twin '%s' not in scene?)"),
					LookTarget.IsTwin() ? *LookTarget.GetAsTwin() : TEXT("(location)"));
			}
		}
		else
		{
			UE_LOG(LogPlayerCommandDispatcher, Warning, TEXT("FlyAndLookAt: Unsupported target combination (fly=%d, look=%d)"),
				static_cast<int32>(FlyTarget.Tag), static_cast<int32>(LookTarget.Tag));
		}
		break;
	}

	case ETmpCommandTypeType::OrbitTwin:
	{
		if (Cmd.TwinIds.Num() == 0)
		{
			break;
		}

		UTurboTwinSubsystem* TwinSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
		if (!TwinSubsystem)
		{
			break;
		}

		ATwinActor* TwinActor = nullptr;
		if (!TwinSubsystem->GetTwinActorInSceneById(Cmd.TwinIds[0], TwinActor) || !TwinActor)
		{
			UE_LOG(LogPlayerCommandDispatcher, Warning, TEXT("OrbitTwin: Twin '%s' not found in scene"), *Cmd.TwinIds[0]);
			break;
		}

		float OrbitDistance = Cmd.Distance.bHasValue ? Cmd.Distance.Value : 0.0f;
		float OrbitPitch = Cmd.Pitch.bHasValue ? Cmd.Pitch.Value : 30.0f;
		float OrbitRotateSpeed = Cmd.RotateSpeed.bHasValue ? Cmd.RotateSpeed.Value : 20.0f;
		float OrbitDuration = 0.0f;
		if (Cmd.DurationMs.bHasValue && Cmd.DurationMs.Value > 0)
		{
			OrbitDuration = static_cast<float>(Cmd.DurationMs.Value) / 1000.0f;
		}

		ATurboTwinCameraController* CameraPC = Cast<ATurboTwinCameraController>(World->GetFirstPlayerController());
		if (CameraPC)
		{
			CameraPC->FlyToTwinThenOrbit(Cmd.TwinIds[0], /*FlyDuration=*/0.0f, OrbitDistance, OrbitPitch, OrbitRotateSpeed, OrbitDuration);
			UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("OrbitTwin: Flying to then orbiting '%s' (dist=%.0f, pitch=%.0f, speed=%.1f, dur=%.1fs)"),
				*Cmd.TwinIds[0], OrbitDistance, OrbitPitch, OrbitRotateSpeed, OrbitDuration);
		}
		break;
	}

	case ETmpCommandTypeType::FollowTwin:
	{
		if (Cmd.TwinIds.Num() == 0)
		{
			break;
		}

		UTurboTwinSubsystem* TwinSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
		if (!TwinSubsystem)
		{
			break;
		}

		ATwinActor* TwinActor = nullptr;
		if (!TwinSubsystem->GetTwinActorInSceneById(Cmd.TwinIds[0], TwinActor) || !TwinActor)
		{
			UE_LOG(LogPlayerCommandDispatcher, Warning, TEXT("FollowTwin: Twin '%s' not found in scene"), *Cmd.TwinIds[0]);
			break;
		}

		float FollowDistance = Cmd.Distance.bHasValue ? Cmd.Distance.Value : 0.0f;
		float FollowPitch = Cmd.Pitch.bHasValue ? Cmd.Pitch.Value : 30.0f;

		ATurboTwinCameraController* CameraPC = Cast<ATurboTwinCameraController>(World->GetFirstPlayerController());
		if (CameraPC)
		{
			CameraPC->FlyToTwinThenOrbit(Cmd.TwinIds[0], /*FlyDuration=*/0.0f, FollowDistance, FollowPitch, /*AutoRotateSpeed=*/0.0f, /*Duration=*/0.0f);
			UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("FollowTwin: Flying to then following '%s' (dist=%.0f, pitch=%.0f)"),
				*Cmd.TwinIds[0], FollowDistance, FollowPitch);
		}
		break;
	}

	case ETmpCommandTypeType::StopCamera:
	{
		ATurboTwinCameraController* CameraPC = Cast<ATurboTwinCameraController>(World->GetFirstPlayerController());
		if (CameraPC)
		{
			// Cancels the flight, a pending fly-then-orbit and any orbit, back to FreeLook
			CameraPC->ForceReturnToFreeLook();

			UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("StopCamera: Stopped all camera actions"));
		}
		break;
	}

	case ETmpCommandTypeType::SelectTwins:
	{
		if (Cmd.TwinIds.Num() == 0)
		{
			break;
		}

		UTurboTwinSubsystem* TwinSubsystem = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
		UTurboTwinToolsFrameworkSubsystem* ToolsSub = World->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>();
		if (!TwinSubsystem || !ToolsSub)
		{
			break;
		}

		// Resolve twin IDs to actors
		TArray<AActor*> Actors;
		for (const FString& TwinId : Cmd.TwinIds)
		{
			ATwinActor* TwinActor = nullptr;
			if (TwinSubsystem->GetTwinActorInSceneById(TwinId, TwinActor) && TwinActor)
			{
				Actors.Add(TwinActor);
			}
			else
			{
				UE_LOG(LogPlayerCommandDispatcher, Warning, TEXT("SelectTwins: Twin '%s' not found in scene"), *TwinId);
			}
		}

		if (Actors.Num() > 0)
		{
			// Try to go through the active selection tool so project-specific
			// handlers fire (e.g., a consumer's highlight + property widget).
			// SelectTwinActor handles SetSelected + OnTwinSelected virtual.
			UTwinSelectionToolBase* SelectionTool = nullptr;
			if (UInteractiveToolManager* ToolManager = ToolsSub->GetToolManager())
			{
				SelectionTool = Cast<UTwinSelectionToolBase>(ToolManager->GetActiveTool(EToolSide::Left));
			}

			if (SelectionTool)
			{
				// Use the tool's selection flow (first twin triggers full selection)
				SelectionTool->SelectTwinActor(Actors[0]);
				UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("SelectTwins: Selected '%s' via active tool"), *Cmd.TwinIds[0]);
			}
			else
			{
				// Fallback: no active selection tool, set selection directly
				ToolsSub->SetSelection(Actors);
				UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("SelectTwins: Selected %d twins (direct, no active tool)"), Actors.Num());
			}
		}
		break;
	}

	case ETmpCommandTypeType::ClearSelection:
	{
		UTurboTwinToolsFrameworkSubsystem* ToolsSub = World->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>();
		if (ToolsSub)
		{
			// Route through the active selection tool so project-specific deselect
			// handlers fire (e.g. a consumer's info/property panel closes via
			// OnTwinDeselected). ClearTwinSelection() mirrors the ESC-key flow.
			// Calling ToolsSub->ClearSelection() directly only drops the outline
			// and leaves project UI stuck open — symmetric to SelectTwins above.
			UTwinSelectionToolBase* SelectionTool = nullptr;
			if (UInteractiveToolManager* ToolManager = ToolsSub->GetToolManager())
			{
				SelectionTool = Cast<UTwinSelectionToolBase>(ToolManager->GetActiveTool(EToolSide::Left));
			}

			if (SelectionTool)
			{
				SelectionTool->ClearTwinSelection();
				UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("ClearSelection: Cleared via active tool"));
			}
			else
			{
				ToolsSub->ClearSelection();
				UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("ClearSelection: Selection cleared (direct, no active tool)"));
			}
		}
		break;
	}

	case ETmpCommandTypeType::SetTransparency:
	{
		UTwinRelationshipCascadeSubsystem* CascadeSub = World->GetSubsystem<UTwinRelationshipCascadeSubsystem>();
		if (!CascadeSub)
		{
			break;
		}

		// Opacity defaults to 0.25 (matches the onboarding {{transparent:TWIN:0.25}} scripts).
		const float Opacity = Cmd.Opacity.bHasValue ? Cmd.Opacity.Value : 0.25f;

		// Duration omitted / 0 = indefinite (stays faded until an explicit restore).
		const float DurationSec = (Cmd.DurationMs.bHasValue && Cmd.DurationMs.Value > 0)
			? static_cast<float>(Cmd.DurationMs.Value) / 1000.0f
			: 0.0f;

		for (const FString& TwinId : Cmd.TwinIds)
		{
			// Opacity >= 1.0 means "restore" — route to the clear path.
			if (Opacity >= 1.0f)
			{
				CascadeSub->ClearCommandTransparency(TwinId);
			}
			else
			{
				CascadeSub->SetCommandTransparency(TwinId, Opacity, DurationSec);
				CommandTransparentTwins.Add(TwinId);
			}
		}

		UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("SetTransparency: %d twins to opacity %.2f (%s)"),
			Cmd.TwinIds.Num(), Opacity,
			DurationSec > 0.0f ? *FString::Printf(TEXT("%.1fs"), DurationSec) : TEXT("indefinite"));
		break;
	}
	case ETmpCommandTypeType::SetCameraMode:
	{
		ATurboTwinCameraController* CameraPC = Cast<ATurboTwinCameraController>(World->GetFirstPlayerController());
		if (!CameraPC)
		{
			break;
		}
		// Authoring vocabulary (freeFly / orbit / walk) -> the local camera modes.
		// Absent (shouldn't happen for this command) defaults to free-look.
		const FString ModeStr = Cmd.CameraMode.bHasValue ? Cmd.CameraMode.Value : FString(TEXT("freeFly"));
		ETurboTwinCameraMode NewMode = ETurboTwinCameraMode::FreeLook;
		if (ModeStr == TEXT("orbit"))
		{
			NewMode = ETurboTwinCameraMode::FreeOrbit;
		}
		else if (ModeStr == TEXT("walk"))
		{
			NewMode = ETurboTwinCameraMode::FirstPerson;
		}
		// The mode changes under the user's hands: flash the HUD indicator so they notice.
		const bool bModeChanges = CameraPC->GetTurboTwinCameraMode() != NewMode;
		CameraPC->SetTurboTwinCameraMode(NewMode);
		if (bModeChanges)
		{
			CameraPC->NotifyCameraModeCommanded();
		}
		UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("SetCameraMode: '%s' -> camera mode %d"), *ModeStr, (int32)NewMode);
		break;
	}
	case ETmpCommandTypeType::ShowTwinInfo:
	{
		UTwinInfoPanelSubsystem* InfoSub = World->GetSubsystem<UTwinInfoPanelSubsystem>();
		if (!InfoSub)
		{
			break;
		}
		// No twin = hide every panel: the module's cmd_hide_twin_info, sent at a new
		// beat so the previous beat's panels go.
		if (Cmd.TwinIds.Num() == 0)
		{
			InfoSub->HideTwinInfo();
			UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("ShowTwinInfo: no twin, hiding every panel"));
			break;
		}
		// telemetry_names is Option<Vec<String>> on the module; absent => no telemetry rows.
		const TArray<FString> TelemetryNames = Cmd.TelemetryNames.bHasValue ? Cmd.TelemetryNames.Value : TArray<FString>();
		// duration_ms (Option<u32>): >0 auto-hides the panel after that long; absent/0 = indefinite.
		const float DurationSec = (Cmd.DurationMs.bHasValue && Cmd.DurationMs.Value > 0)
			? static_cast<float>(Cmd.DurationMs.Value) / 1000.0f
			: 0.0f;
		// One panel per twin, kept alongside the others' (the module sends one twin
		// per command; a list gets a panel each).
		for (const FString& TwinId : Cmd.TwinIds)
		{
			InfoSub->ShowTwinInfo(TwinId, Cmd.PropertyNames, TelemetryNames, DurationSec);
			UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("ShowTwinInfo: '%s' (%d prop, %d tele, %s)"),
				*TwinId, Cmd.PropertyNames.Num(), TelemetryNames.Num(),
				DurationSec > 0.0f ? *FString::Printf(TEXT("%.1fs"), DurationSec) : TEXT("indefinite"));
		}
		break;
	}
	case ETmpCommandTypeType::ShowRelationships:
	{
		// Show the relationship lines for the named twins (reuses twin_ids). An empty
		// list means "all twins", matching the web viewer's setRelationships([]) / the
		// Links toggle. Per-twin we use VisualizeRelationships(true) — the single-twin
		// mode used everywhere a specific twin's own links are drawn.
		UTurboTwinSubsystem* TTSub = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
		if (!TTSub)
		{
			break;
		}
		if (Cmd.TwinIds.Num() == 0)
		{
			TTSub->ShowRelationshipHighlight();
			UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("ShowRelationships: all twins"));
			break;
		}
		int32 Shown = 0;
		for (const FString& Id : Cmd.TwinIds)
		{
			ATwinActor* Actor = nullptr;
			if (TTSub->GetTwinActorInSceneById(Id, Actor) && Actor)
			{
				Actor->VisualizeRelationships(/*bSingleTwin*/ true);
				++Shown;
			}
			else
			{
				UE_LOG(LogPlayerCommandDispatcher, Warning, TEXT("ShowRelationships: twin '%s' not found in scene"), *Id);
			}
		}
		UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("ShowRelationships: %d/%d twins"), Shown, Cmd.TwinIds.Num());
		break;
	}
	case ETmpCommandTypeType::HideRelationships:
	{
		// Hide relationship lines for the named twins (reuses twin_ids). An empty list
		// means "all twins" — clear every visible relationship visualiser in the scene.
		UTurboTwinSubsystem* TTSub = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
		if (!TTSub)
		{
			break;
		}
		if (Cmd.TwinIds.Num() == 0)
		{
			TArray<ATwinActor*> AllTwins;
			TTSub->GetAllTwinActorsInScene(AllTwins);
			for (ATwinActor* Actor : AllTwins)
			{
				if (Actor)
				{
					Actor->RemoveRelationshipVisuals();
				}
			}
			UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("HideRelationships: all twins (%d)"), AllTwins.Num());
			break;
		}
		for (const FString& Id : Cmd.TwinIds)
		{
			ATwinActor* Actor = nullptr;
			if (TTSub->GetTwinActorInSceneById(Id, Actor) && Actor)
			{
				Actor->RemoveRelationshipVisuals();
			}
		}
		UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("HideRelationships: %d twins"), Cmd.TwinIds.Num());
		break;
	}
	case ETmpCommandTypeType::PlayEffect:
	{
		UTurboTwinEffectSubsystem* EffectSub = World->GetSubsystem<UTurboTwinEffectSubsystem>();
		if (!EffectSub || !Cmd.EffectName.bHasValue)
		{
			break;
		}
		// The module sends latitude, longitude and altitude together or not at all: a missing
		// altitude would be sea level, underground at most sites.
		TOptional<FGeographicCoordinates> Place;
		if (Cmd.Latitude.bHasValue && Cmd.Longitude.bHasValue && Cmd.Altitude.bHasValue)
		{
			FGeographicCoordinates Geo;
			Geo.Latitude = Cmd.Latitude.Value;
			Geo.Longitude = Cmd.Longitude.Value;
			Geo.Altitude = Cmd.Altitude.Value;
			Place = Geo;
		}
		// Names stay strings here: the subsystem trims them and only looks them up as FNames.
		TMap<FString, float> Params;
		if (Cmd.EffectParams.bHasValue)
		{
			for (const FTmpEffectParamType& Param : Cmd.EffectParams.Value)
			{
				Params.Add(Param.Name, Param.Value);
			}
		}
		// The caption (Cmd.Message) travels with the command; nothing shows it yet. The shake also
		// plays for a client that refuses remote camera control: it is part of the effect.
		EffectSub->PlayEffect(Cmd.EffectName.Value, Cmd.TwinIds.Num() > 0 ? Cmd.TwinIds[0] : FString(), Place, Params);
		break;
	}
	default:
		// Any command type without a case above lands here. It used to fall through
		// SILENTLY (the switch had no default), so a command the client doesn't yet
		// handle looked like a no-op with no trace. Log it so the next unhandled
		// command is obvious.
		UE_LOG(LogPlayerCommandDispatcher, Warning,
			TEXT("PlayerCommandDispatcher: no handler for command type %d - dropping it (not implemented in the Unreal client yet)."),
			(int32)Cmd.CommandType);
		break;
	}
}

void UPlayerCommandDispatcher::HandleSessionLeft()
{
	// Commands belong to the session that sent them: leaving it (e.g. exiting an orientation
	// mid fly-to) must not leave the camera flying/orbiting or twins highlighted or faded.
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (ATurboTwinCameraController* CameraPC = Cast<ATurboTwinCameraController>(World->GetFirstPlayerController()))
	{
		// A walking user keeps their pawn; no command puts the camera in FirstPerson.
		if (CameraPC->GetTurboTwinCameraMode() != ETurboTwinCameraMode::FirstPerson)
		{
			CameraPC->ForceReturnToFreeLook();
		}
	}

	if (UTwinHighlightSubsystem* HighlightSub = World->GetSubsystem<UTwinHighlightSubsystem>())
	{
		for (const int32 Handle : CommandHighlightHandles)
		{
			HighlightSub->ClearHighlight(Handle); // no-op for an already expired handle
		}
	}
	CommandHighlightHandles.Reset();

	if (UTwinRelationshipCascadeSubsystem* CascadeSub = World->GetSubsystem<UTwinRelationshipCascadeSubsystem>())
	{
		for (const FString& TwinId : CommandTransparentTwins)
		{
			CascadeSub->ClearCommandTransparency(TwinId); // no-op for an already restored twin
		}
	}
	CommandTransparentTwins.Reset();

	// ShowTwinInfo panels belong to the session's beats too; they stack per twin now
	// so leaving the session must not leave them on screen.
	if (UTwinInfoPanelSubsystem* InfoSub = World->GetSubsystem<UTwinInfoPanelSubsystem>())
	{
		InfoSub->HideTwinInfo();
	}

	UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("HandleSessionLeft: Stopped camera commands, cleared command highlights, transparency and twin info panels"));
}

void UPlayerCommandDispatcher::HandlePresenceReady(int64 InPresenceId)
{
	UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	if (!GI) return;

	USTDBMultiplayerSubsystem* MpSub = GI->GetSubsystem<USTDBMultiplayerSubsystem>();
	if (!MpSub) return;

	FString AvatarColor = MpSub->GetAvatarColorForPresence(static_cast<uint64>(InPresenceId));
	if (AvatarColor.IsEmpty()) return;

	FColor ParsedColor = FColor::FromHex(AvatarColor);
	FLinearColor SelectionColor = FLinearColor(ParsedColor);

	UTurboTwinSubsystem* TTSub = GEngine->GetEngineSubsystem<UTurboTwinSubsystem>();
	if (!TTSub) return;

	UTwinIconClusterManager* CM = TTSub->GetClusterManager();
	if (CM)
	{
		CM->SetSelectedIconColor(SelectionColor);
		UE_LOG(LogPlayerCommandDispatcher, Log, TEXT("HandlePresenceReady: Set selection color to avatar color '%s'"), *AvatarColor);
	}
}
