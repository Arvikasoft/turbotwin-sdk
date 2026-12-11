// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DownloadBoxPreviewActor.generated.h"

class UStaticMeshComponent;
class UTextRenderComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

UENUM()
enum class EDownloadBoxPreviewMode : uint8
{
	/** Four boxes side by side: waiting, downloading, not loaded, loaded. */
	Lineup,
	/** One box running the whole lifecycle (or driven by hand with Animate off). */
	Lifecycle,
};

/**
 * @brief Editor test bench for the download bounds box material.
 *
 * Drop it in a level to see M_DownloadBoundsFill (or any material under test) in
 * every load stage without PIE or real downloads. It ticks in the editor viewport
 * (enable Realtime), and sets exactly the parameters UDownloadBoundsBoxComponent
 * sets in game, through the same UDownloadBoundsBoxComponent::ApplyMaterialParams.
 * Editor-only: never cooked into builds.
 */
UCLASS(hidecategories = (Collision, Physics, LOD, Cooking, Replication, Input, HLOD, Networking))
class TURBOTWIN_API ADownloadBoxPreviewActor : public AActor
{
	GENERATED_BODY()

public:
	ADownloadBoxPreviewActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }

	/** Material under test. Empty = the project's UTurboTwinSettings::DownloadBoundsMaterial. */
	UPROPERTY(EditAnywhere, Category = "Download Box Preview")
	TObjectPtr<UMaterialInterface> Material;

	UPROPERTY(EditAnywhere, Category = "Download Box Preview")
	EDownloadBoxPreviewMode Mode = EDownloadBoxPreviewMode::Lineup;

	/** Full box size, centimeters. */
	UPROPERTY(EditAnywhere, Category = "Download Box Preview", meta = (ClampMin = "10"))
	FVector BoxSize = FVector(1000.0, 800.0, 700.0);

	/** Gap between boxes in Lineup, centimeters. */
	UPROPERTY(EditAnywhere, Category = "Download Box Preview", meta = (ClampMin = "0"))
	float Spacing = 600.f;

	/** Model colours (BoxColor), used in order and repeated. */
	UPROPERTY(EditAnywhere, Category = "Download Box Preview")
	TArray<FLinearColor> Colors;

	/** Flatten to the thin footprint slab landscape surfaces use. */
	UPROPERTY(EditAnywhere, Category = "Download Box Preview")
	bool bFootprintOnly = false;

	/** Show a grey stand-in model under the "loaded" dissolve. */
	UPROPERTY(EditAnywhere, Category = "Download Box Preview")
	bool bShowModel = true;

	/** Pulse Highlight on the Lineup's downloading box, as if its bar segment were hovered. */
	UPROPERTY(EditAnywhere, Category = "Download Box Preview")
	bool bHighlightDownloading = false;

	/** Animate progress and the dissolve. Off: drive the Lifecycle box by hand below. */
	UPROPERTY(EditAnywhere, Category = "Download Box Preview")
	bool bAnimate = true;

	UPROPERTY(EditAnywhere, Category = "Download Box Preview", meta = (ClampMin = "0.1", ClampMax = "4"))
	float Speed = 1.f;

	/** Manual drive (Lifecycle mode with Animate off): 0 waiting, 1 downloading, 2 unpacking (drawn as a full download), 3 not loaded, 4 loaded. */
	UPROPERTY(EditAnywhere, Category = "Download Box Preview|Manual", meta = (ClampMin = "0", ClampMax = "4"))
	float Stage = 1.f;

	UPROPERTY(EditAnywhere, Category = "Download Box Preview|Manual", meta = (ClampMin = "0", ClampMax = "1"))
	float Progress = 0.5f;

	UPROPERTY(EditAnywhere, Category = "Download Box Preview|Manual", meta = (ClampMin = "0", ClampMax = "1"))
	float Dissolve = 0.f;

	UPROPERTY(EditAnywhere, Category = "Download Box Preview|Manual", meta = (ClampMin = "0", ClampMax = "1"))
	float Highlight = 0.f;

private:
	static constexpr int32 NumBoxes = 4;

	/** Build (or rebuild on a material change) one MID per box. */
	void EnsureMIDs();
	/** Place boxes, stand-in models and labels for the current mode and size. */
	void Layout();
	/** Push the current stage values (animated or manual) onto every box. */
	void UpdateBoxes();

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	// Transient: the constructor rebuilds these from the default subobjects on every
	// load. Serialized, an instance saved with a different NumBoxes restores the old
	// count over the new one and Layout/UpdateBoxes bail out (white, frozen boxes).
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Boxes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Models;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextRenderComponent>> Labels;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> MIDs;

	/** The material the current MIDs were made from. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> MIDParent;

	float Time = 0.f;
};
