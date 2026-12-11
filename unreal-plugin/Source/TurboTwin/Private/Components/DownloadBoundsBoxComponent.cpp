// Copyright 2026 Arvikasoft.

#include "Components/DownloadBoundsBoxComponent.h"

#include "System/AssetMountSubsystem.h"
#include "System/TurboTwinVisualLoadQueueSubsystem.h"
#include "TurboTwinToolsFrameworkSubsystem.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "DrawDebugHelpers.h"

UDownloadBoundsBoxComponent::UDownloadBoundsBoxComponent()
{
	// Ticks only while a box is showing (Show enables, Hide disables).
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

UTurboTwinAssetMountSubsystem* UDownloadBoundsBoxComponent::GetMountSubsystem() const
{
	const UWorld* World = GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UTurboTwinAssetMountSubsystem>() : nullptr;
}

void UDownloadBoundsBoxComponent::ApplyMaterialParams(UMaterialInstanceDynamic* MID, float Stage, float Progress,
	float Dissolve, float Highlight, float FillMinZ, float FillHeight, float Fade)
{
	if (!MID)
	{
		return;
	}
	MID->SetScalarParameterValue(TEXT("Fade"), Fade);
	MID->SetScalarParameterValue(TEXT("Stage"), Stage);
	MID->SetScalarParameterValue(TEXT("Progress"), Progress);
	MID->SetScalarParameterValue(TEXT("Dissolve"), Dissolve);
	MID->SetScalarParameterValue(TEXT("Highlight"), Highlight);
	MID->SetScalarParameterValue(TEXT("FillMinZ"), FillMinZ);
	MID->SetScalarParameterValue(TEXT("FillHeight"), FMath::Max(FillHeight, 1.f));
}

void UDownloadBoundsBoxComponent::SetBounds(const FVector& BoundsMinCm, const FVector& BoundsMaxCm)
{
	Center = (BoundsMaxCm + BoundsMinCm) * 0.5;
	HalfExtent = ((BoundsMaxCm - BoundsMinCm) * 0.5).ComponentMax(FVector(1.0)); // avoid zero volume
}

void UDownloadBoundsBoxComponent::GetDrawnBox(FVector& OutCenter, FVector& OutHalfExtent) const
{
	OutCenter = Center;
	OutHalfExtent = HalfExtent;
	if (bFootprintOnly)
	{
		const double Floor = Center.Z - HalfExtent.Z;
		OutHalfExtent.Z = FootprintHalfHeightCm;
		OutCenter.Z = Floor + FootprintHalfHeightCm;
	}
}

void UDownloadBoundsBoxComponent::ApplyTransform()
{
	if (!BoxComp)
	{
		return;
	}
	FVector DrawCenter, DrawExtent;
	GetDrawnBox(DrawCenter, DrawExtent);
	// Engine cube is 100uu (±50 local): scale so its half-extent matches ours.
	BoxComp->SetRelativeLocation(DrawCenter);
	BoxComp->SetRelativeRotation(FRotator::ZeroRotator);
	BoxComp->SetRelativeScale3D(DrawExtent / 50.0);
}

void UDownloadBoundsBoxComponent::Show(const FVector& BoundsMinCm, const FVector& BoundsMaxCm, int64 InAssetId,
	const FLinearColor& InColor, bool bInFootprintOnly)
{
	AssetId = InAssetId;
	bFootprintOnly = bInFootprintOnly;
	bWaiting = false;
	bFailed = false;
	bPlaceholder = false;
	DissolveT = -1.f;
	FailedSec = 0.f;
	FadeAlpha = 1.f;
	SetBounds(BoundsMinCm, BoundsMaxCm);

	AActor* Owner = GetOwner();
	USceneComponent* OwnerRoot = Owner ? Owner->GetRootComponent() : nullptr;
	if (!OwnerRoot)
	{
		return;
	}

	if (!BoxComp && !bDebugBox)
	{
		const UTurboTwinSettings* Settings = GetDefault<UTurboTwinSettings>();
		UMaterialInterface* FillMat = Settings ? Settings->DownloadBoundsMaterial.LoadSynchronous() : nullptr;
		UStaticMesh* Cube = FillMat ? LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")) : nullptr;
		UMaterialInstanceDynamic* MID = Cube ? UMaterialInstanceDynamic::Create(FillMat, this) : nullptr;
		if (!MID)
		{
			// No fill material configured / engine cube not cooked: wireframe
			// DrawDebugBox instead (a dev/editor affordance, no-op in Shipping).
			UE_LOG(LogTemp, Verbose,
				TEXT("[DownloadBoundsBox] no fill material or engine cube — debug wireframe for asset_id=%lld."),
				(long long)AssetId);
			bDebugBox = true;
		}
		else
		{
			BoxComp = NewObject<UStaticMeshComponent>(Owner);
			BoxComp->SetStaticMesh(Cube);
			BoxComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			BoxComp->SetCastShadow(false);
			BoxComp->SetupAttachment(OwnerRoot);
			BoxComp->RegisterComponent();
			BoxComp->SetMaterial(0, MID);
			BoxMID = MID;

			TextComp = NewObject<UTextRenderComponent>(Owner);
			TextComp->SetHorizontalAlignment(EHTA_Center);
			TextComp->SetVerticalAlignment(EVRTA_TextCenter);
			TextComp->SetTextRenderColor(FColor::White);
			TextComp->SetText(FText::FromString(TEXT("0%")));
			TextComp->SetCastShadow(false);
			TextComp->SetupAttachment(OwnerRoot);
			TextComp->RegisterComponent();
		}
	}

	if (BoxMID)
	{
		BoxMID->SetVectorParameterValue(TEXT("BoxColor"), InColor);
		BoxMID->SetScalarParameterValue(TEXT("Progress"), 0.f);
	}
	if (BoxComp)
	{
		BoxComp->SetVisibility(true); // a re-shown box may have faded out as not loaded
	}
	ApplyTransform();
	SetComponentTickEnabled(true);
}

void UDownloadBoundsBoxComponent::MarkFailed()
{
	bFailed = true;
	FailedSec = 0.f;
	FadeAlpha = 1.f;
}

void UDownloadBoundsBoxComponent::SetPlaceholderBounds(const FVector& Scale)
{
	bPlaceholder = true;
	PlaceholderScale = Scale.IsNearlyZero() ? FVector::OneVector : Scale;
	RetryAccumSec = 0.f;
}

void UDownloadBoundsBoxComponent::SetColorResolver(TFunction<bool(FLinearColor&)> InResolver)
{
	ColorResolver = MoveTemp(InResolver);
	RetryAccumSec = 0.f;
}

void UDownloadBoundsBoxComponent::FinishLoaded()
{
	if (!IsShowing())
	{
		return;
	}
	// Ask the PARENT material: the MID reports any parameter we ever set on it.
	const UMaterialInterface* Parent = BoxMID ? BoxMID->Parent.Get() : nullptr;
	float Unused = 0.f;
	if (Parent && Parent->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("Dissolve"))), Unused))
	{
		DissolveT = 0.f; // Tick ramps Dissolve 0 -> 1 over DissolveSeconds, then hides
		bWaiting = false;
		bFailed = false;
		return;
	}
	Hide(); // the material predates the Dissolve parameter: vanish at once, as before
}

void UDownloadBoundsBoxComponent::Hide()
{
	SetComponentTickEnabled(false);
	if (BoxComp)
	{
		BoxComp->DestroyComponent();
		BoxComp = nullptr;
	}
	if (TextComp)
	{
		TextComp->DestroyComponent();
		TextComp = nullptr;
	}
	BoxMID = nullptr;
	AssetId = -1;
	bDebugBox = false;
	bWaiting = false;
	bFailed = false;
	bPlaceholder = false;
	ColorResolver = nullptr;
	DissolveT = -1.f;
	FailedSec = 0.f;
	FadeAlpha = 1.f;
}

void UDownloadBoundsBoxComponent::OnUnregister()
{
	Hide();
	Super::OnUnregister();
}

void UDownloadBoundsBoxComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World || AssetId < 0)
	{
		return;
	}
	UTurboTwinAssetMountSubsystem* Mount = GetMountSubsystem();

	// Late data: the real bounds and the twin's DTMI colour can both sync after the
	// box appears. Re-check on a throttle; each retry clears itself once satisfied.
	if (bPlaceholder || ColorResolver)
	{
		RetryAccumSec += DeltaTime;
		if (RetryAccumSec >= RetrySeconds)
		{
			RetryAccumSec = 0.f;
			FLinearColor Resolved;
			if (ColorResolver && ColorResolver(Resolved))
			{
				if (BoxMID)
				{
					BoxMID->SetVectorParameterValue(TEXT("BoxColor"), Resolved);
				}
				ColorResolver = nullptr;
			}
			FVector RealMin, RealMax;
			if (bPlaceholder && Mount && Mount->TryGetBounds(AssetId, RealMin, RealMax))
			{
				SetBounds(RealMin * PlaceholderScale, RealMax * PlaceholderScale);
				bPlaceholder = false;
				ApplyTransform();
			}
		}
	}

	// Loaded: dissolve out over the real model, then go.
	if (DissolveT >= 0.f)
	{
		DissolveT += DeltaTime / DissolveSeconds;
		if (DissolveT >= 1.f)
		{
			Hide();
			return;
		}
	}

	const float Raw = Mount ? Mount->GetDownloadProgress(AssetId) : 0.f;
	const float Stage = DissolveT >= 0.f ? 4.f
		: bFailed ? 3.f
		: bWaiting ? 0.f
		: Raw >= 1.f ? 2.f
		: 1.f;

	FVector DrawCenter, DrawExtent;
	GetDrawnBox(DrawCenter, DrawExtent);
	const FQuat OwnerRot = Owner->GetActorQuat();
	const FVector WorldCenter = Owner->GetActorLocation() + OwnerRot.RotateVector(DrawCenter);

	// Not loaded: shown for FailedHoldSeconds, then faded out so failures don't clutter
	// the site; back while the asset's load-bar segment is hovered or the twin is selected.
	const UTurboTwinVisualLoadQueueSubsystem* Queue = World->GetSubsystem<UTurboTwinVisualLoadQueueSubsystem>();
	const bool bHovered = Queue && Queue->GetHoveredAssetId() == AssetId;
	if (bFailed)
	{
		FailedSec += DeltaTime;
		const UTurboTwinToolsFrameworkSubsystem* Tools = World->GetSubsystem<UTurboTwinToolsFrameworkSubsystem>();
		const bool bWanted = FailedSec < FailedHoldSeconds || bHovered
			|| (Tools && Tools->GetSelection().Contains(Owner));
		FadeAlpha = bWanted
			? FMath::Min(FadeAlpha + DeltaTime / FailedFadeInSeconds, 1.f)
			: FMath::Max(FadeAlpha - DeltaTime / FailedFadeOutSeconds, 0.f);
	}
	const bool bVisible = FadeAlpha > 0.f;
	if (BoxComp && BoxComp->IsVisible() != bVisible)
	{
		BoxComp->SetVisibility(bVisible);
	}

	if (BoxMID)
	{
		// Progress keeps its original semantics so a material that only reads it
		// still animates: ramp with bytes, pulse while the size is unknown and
		// through the unpack tail. Stage / Highlight / Dissolve drive newer materials.
		const float PulseT = World->GetRealTimeSeconds();
		const float Fill = bWaiting ? 0.f
			: Raw < 0.f ? 0.5f + 0.4f * FMath::Sin(PulseT * 4.f)
			: Raw >= 1.f ? 0.9f + 0.1f * FMath::Sin(PulseT * 4.f)
			: Raw;
		// The waterline maps onto the drawn box's world-Z span (bottom -> top fill).
		ApplyMaterialParams(BoxMID, Stage, Fill, FMath::Max(DissolveT, 0.f), bHovered ? 1.f : 0.f,
			static_cast<float>(WorldCenter.Z - DrawExtent.Z), 2.f * static_cast<float>(DrawExtent.Z), FadeAlpha);
	}
	else if (bDebugBox && bVisible)
	{
		DrawDebugBox(World, WorldCenter, DrawExtent, OwnerRot, FColor::Green,
			/*bPersistentLines=*/false, /*LifeTime=*/-1.f, /*DepthPriority=*/0, /*Thickness=*/3.0f);
	}

	// % label only while downloading: the load bar carries progress the rest of the time.
	if (TextComp)
	{
		const bool bShowText = Stage == 1.f;
		TextComp->SetVisibility(bShowText);
		if (bShowText)
		{
			const float TextSize = FMath::Clamp(static_cast<float>(DrawExtent.GetMax()) * 0.18f, 40.f, 1500.f);
			TextComp->SetWorldSize(TextSize);
			TextComp->SetRelativeLocation(DrawCenter + FVector(0.f, 0.f, DrawExtent.Z + TextSize));
			TextComp->SetText(FText::FromString(Raw < 0.f
				? FString(TEXT("…"))
				: FString::Printf(TEXT("%d%%"), FMath::Clamp(FMath::RoundToInt(Raw * 100.f), 0, 100))));

			if (APlayerController* PC = World->GetFirstPlayerController())
			{
				if (PC->PlayerCameraManager)
				{
					FVector ToCam = PC->PlayerCameraManager->GetCameraLocation() - TextComp->GetComponentLocation();
					ToCam.Z = 0.f; // keep the label upright
					if (!ToCam.IsNearlyZero())
					{
						// TextRender reads from the +X side: point +X at the camera.
						TextComp->SetWorldRotation(ToCam.Rotation());
					}
				}
			}
		}
	}
}
