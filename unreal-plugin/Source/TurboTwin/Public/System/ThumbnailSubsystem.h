// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ThumbnailSubsystem.generated.h"

class UTexture2D;
class UTurboTwinAssetDownloadSubsystem;

/**
 * @brief Fired once when a RequestThumbnail call resolves.
 *
 * @param bSuccess True when @p Texture is a valid shaped thumbnail.
 * @param Texture  The cached, GC-rooted UTexture2D on success; nullptr on
 *                 failure. Owned by the subsystem — re-query if needed later.
 */
DECLARE_DELEGATE_TwoParams(FOnThumbnailReady, bool /*bSuccess*/, UTexture2D* /*Texture*/);

/**
 * @brief Marker silhouette, mirroring the webclient map encoding by location mode:
 *        Static = circle, Dynamic = hexagon, None = diamond.
 */
UENUM()
enum class EThumbnailShape : uint8
{
	Circle,
	Hexagon,
	Diamond,
	/** No clip and no ring, 16:9 (256x144): a picture, such as a saved view's screenshot. */
	Rect
};

/** Lifecycle state of a (URL, shape) thumbnail in the cache. */
UENUM()
enum class EThumbnailState : uint8
{
	NotRequested,
	Loading,
	Ready,
	Failed
};

/**
 * @brief Thumbnail texture layer: URL -> shape-clipped UTexture2D.
 *
 * Consumer of UTurboTwinAssetDownloadSubsystem. Given a thumbnail URL and a
 * silhouette, it downloads the bytes, decodes them (PNG), and composites them
 * into a fixed-size BGRA texture clipped to the requested shape (circle / hex /
 * diamond) with a model-colored ring baked around the edge — matching the
 * webclient's shaped thumbnails. The composite is procedural (no material asset),
 * in the same family as UI/Helpers/HexagonMaskTexture.
 *
 * Cache + dedup are keyed by (URL, shape); the ring color is assumed consistent
 * for a URL (a thumbnail URL maps to one model, which maps to one model color).
 *
 * GC: textures are held in a UPROPERTY map. Threading: download completion +
 * decode + UTexture2D creation all run on the game thread.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinThumbnailSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	//~ Begin USubsystem interface
	virtual void Deinitialize() override;
	//~ End USubsystem interface

	/**
	 * @brief Request a shape-clipped, ring-bordered thumbnail for @p Url.
	 *
	 * Cache hit fires synchronously; concurrent requests for the same (URL, shape,
	 * ring color) share one download + decode. The ring is baked into the texture,
	 * so two models sharing a thumbnail get one texture each. Failure (empty URL, no download subsystem,
	 * undecodable bytes, download error) resolves with (false, nullptr).
	 *
	 * @param Url       Absolute, directly-fetchable thumbnail URL (SAS embedded).
	 * @param Shape     Silhouette to clip to (from the twin's location mode).
	 * @param RingColor Model color (linear) baked as the edge ring.
	 * @param Callback  Fired once. Bind via CreateUObject / CreateWeakLambda.
	 */
	void RequestThumbnail(const FString& Url, EThumbnailShape Shape, const FLinearColor& RingColor, FOnThumbnailReady Callback);

	/** @return The cached shaped texture for (@p Url, @p Shape, @p RingColor), or nullptr. */
	UTexture2D* GetCachedThumbnail(const FString& Url, EThumbnailShape Shape, const FLinearColor& RingColor = FLinearColor::Transparent) const;

	/** @return The state of (@p Url, @p Shape, @p RingColor). */
	EThumbnailState GetState(const FString& Url, EThumbnailShape Shape, const FLinearColor& RingColor = FLinearColor::Transparent) const;

private:
	/** Cache/dedup key for a (URL, shape, ring color) triple: the ring is baked into the texture. */
	static FString MakeKey(const FString& Url, EThumbnailShape Shape, const FLinearColor& RingColor);

	/** Resolve the sibling download subsystem via the GameInstance. */
	UTurboTwinAssetDownloadSubsystem* GetDownloadSubsystem() const;

	/** Game-thread callback from the download subsystem for one (URL, shape). */
	void HandleBytesReady(FString Key, EThumbnailShape Shape, FLinearColor RingColor, bool bSuccess, const TArray<uint8>& Bytes);

	/** Decode @p Bytes (PNG) and composite into a shape-clipped, ringed texture. */
	UTexture2D* DecodeAndShapeTexture(const TArray<uint8>& Bytes, EThumbnailShape Shape, const FLinearColor& RingColor) const;

	/** Fire + clear all queued callbacks for @p Key with @p Texture (nullptr = failure). */
	void ResolvePending(const FString& Key, UTexture2D* Texture);

	/** Shaped textures, keyed by (URL, shape). UPROPERTY roots them against GC. */
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UTexture2D>> TextureCache;

	/** In-flight (URL, shape) downloads -> queued ready callbacks. */
	TMap<FString, TArray<FOnThumbnailReady>> Pending;

	/** (URL, shape) keys whose last request sequence failed. */
	TSet<FString> FailedKeys;
};
