// Copyright 2026 Arvikasoft.

#include "System/ThumbnailSubsystem.h"

#include "System/AssetDownloadSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Modules/ModuleManager.h"
#include "TextureResource.h"

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinThumbnail, Log, All);

namespace
{
	/** Output resolution of the composited marker thumbnail. 128 matches
	    HexagonMaskTexture and is plenty for the 24-50 px marker draw size. */
	constexpr int32 ThumbOutSize = 128;

	/** Edge ring thickness as a fraction of the half-extent (normalized units). */
	constexpr float RingThicknessN = 0.13f;

	/** Shape extent (normalized half-size); < 1 leaves a small transparent margin. */
	constexpr float ShapeExtentN = 0.94f;

	/**
	 * Signed distance to the shape boundary in normalized [-1,1] coords (y down).
	 * Negative inside, positive outside. Units are normalized half-extents.
	 */
	float ShapeSignedDistance(EThumbnailShape Shape, float NX, float NY)
	{
		switch (Shape)
		{
		case EThumbnailShape::Diamond:
			return (FMath::Abs(NX) + FMath::Abs(NY)) - ShapeExtentN;

		case EThumbnailShape::Hexagon:
		{
			// Flat-top hexagon matching the webclient HEX_CLIP, vertices in
			// [-1,1] (y down). Signed distance = max over edges of the outward
			// half-plane distance (positive outside), same construction as
			// HexagonMaskTexture::FillHexPattern.
			const FVector2D V[6] = {
				FVector2D(-0.5f, -1.0f) * ShapeExtentN,
				FVector2D( 0.5f, -1.0f) * ShapeExtentN,
				FVector2D( 1.0f,  0.0f) * ShapeExtentN,
				FVector2D( 0.5f,  1.0f) * ShapeExtentN,
				FVector2D(-0.5f,  1.0f) * ShapeExtentN,
				FVector2D(-1.0f,  0.0f) * ShapeExtentN,
			};
			const FVector2D P(NX, NY);
			float MaxDist = -FLT_MAX;
			for (int32 i = 0; i < 6; ++i)
			{
				const FVector2D D = V[(i + 1) % 6] - V[i];
				const FVector2D N(D.Y, -D.X); // outward normal (clockwise, y down)
				const float InvLen = 1.0f / D.Size();
				const float Dist = FVector2D::DotProduct(P - V[i], N) * InvLen;
				MaxDist = FMath::Max(MaxDist, Dist);
			}
			return MaxDist;
		}

		case EThumbnailShape::Rect:
			return -1.0f; // inside everywhere, deeper than the ring: the whole picture, no edge

		case EThumbnailShape::Circle:
		default:
			return FMath::Sqrt(NX * NX + NY * NY) - ShapeExtentN;
		}
	}

	/** Bilinear sample of source BGRA bytes at normalized uv (clamped). */
	FColor SampleSourceBGRA(const TArray64<uint8>& Raw, int32 SrcW, int32 SrcH, float U, float V)
	{
		const float FX = FMath::Clamp(U, 0.0f, 1.0f) * (SrcW - 1);
		const float FY = FMath::Clamp(V, 0.0f, 1.0f) * (SrcH - 1);
		const int32 X0 = FMath::FloorToInt(FX);
		const int32 Y0 = FMath::FloorToInt(FY);
		const int32 X1 = FMath::Min(X0 + 1, SrcW - 1);
		const int32 Y1 = FMath::Min(Y0 + 1, SrcH - 1);
		const float TX = FX - X0;
		const float TY = FY - Y0;

		auto Texel = [&Raw, SrcW](int32 X, int32 Y) -> FColor
		{
			const int64 Idx = (static_cast<int64>(Y) * SrcW + X) * 4;
			// Source is BGRA8.
			return FColor(Raw[Idx + 2], Raw[Idx + 1], Raw[Idx + 0], Raw[Idx + 3]);
		};

		const FColor C00 = Texel(X0, Y0);
		const FColor C10 = Texel(X1, Y0);
		const FColor C01 = Texel(X0, Y1);
		const FColor C11 = Texel(X1, Y1);

		auto Lerp = [](uint8 A, uint8 B, float T) -> float { return FMath::Lerp(static_cast<float>(A), static_cast<float>(B), T); };
		auto Bilerp = [&](uint8 A00, uint8 A10, uint8 A01, uint8 A11) -> uint8
		{
			const float Top = Lerp(A00, A10, TX);
			const float Bot = Lerp(A01, A11, TX);
			return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(FMath::Lerp(Top, Bot, TY)), 0, 255));
		};

		return FColor(
			Bilerp(C00.R, C10.R, C01.R, C11.R),
			Bilerp(C00.G, C10.G, C01.G, C11.G),
			Bilerp(C00.B, C10.B, C01.B, C11.B),
			Bilerp(C00.A, C10.A, C01.A, C11.A));
	}
}

void UTurboTwinThumbnailSubsystem::Deinitialize()
{
	for (TPair<FString, TArray<FOnThumbnailReady>>& Pair : Pending)
	{
		for (FOnThumbnailReady& Callback : Pair.Value)
		{
			Callback.ExecuteIfBound(false, nullptr);
		}
	}
	Pending.Empty();
	TextureCache.Empty();
	FailedKeys.Empty();

	Super::Deinitialize();
}

FString UTurboTwinThumbnailSubsystem::MakeKey(const FString& Url, EThumbnailShape Shape, const FLinearColor& RingColor)
{
	// The ring color is part of the key: it is baked into the texture, so without it
	// the first model to request a shared thumbnail colored every twin's ring.
	return FString::Printf(TEXT("%d|%s|%s"), static_cast<int32>(Shape), *RingColor.ToFColor(/*bSRGB=*/true).ToHex(), *Url);
}

UTurboTwinAssetDownloadSubsystem* UTurboTwinThumbnailSubsystem::GetDownloadSubsystem() const
{
	if (UGameInstance* GI = GetGameInstance())
	{
		return GI->GetSubsystem<UTurboTwinAssetDownloadSubsystem>();
	}
	return nullptr;
}

void UTurboTwinThumbnailSubsystem::RequestThumbnail(const FString& Url, EThumbnailShape Shape, const FLinearColor& RingColor, FOnThumbnailReady Callback)
{
	if (Url.IsEmpty())
	{
		Callback.ExecuteIfBound(false, nullptr);
		return;
	}

	const FString Key = MakeKey(Url, Shape, RingColor);

	// Fast path: already composited + cached.
	if (const TObjectPtr<UTexture2D>* Cached = TextureCache.Find(Key))
	{
		Callback.ExecuteIfBound(true, Cached->Get());
		return;
	}

	// Dedup: a download/decode is already in flight for this (URL, shape).
	if (TArray<FOnThumbnailReady>* Queue = Pending.Find(Key))
	{
		Queue->Add(MoveTemp(Callback));
		return;
	}

	FailedKeys.Remove(Key);
	Pending.Add(Key).Add(MoveTemp(Callback));

	UTurboTwinAssetDownloadSubsystem* Download = GetDownloadSubsystem();
	if (!Download)
	{
		UE_LOG(LogTurboTwinThumbnail, Warning, TEXT("RequestThumbnail: download subsystem unavailable for %s"), *Url);
		FailedKeys.Add(Key);
		ResolvePending(Key, nullptr);
		return;
	}

	const FLinearColor RingColorCopy = RingColor;
	Download->RequestBytes(Url, FOnAssetBytesReady::CreateWeakLambda(this,
		[this, Key, Shape, RingColorCopy](bool bSuccess, const TArray<uint8>& Bytes)
		{
			HandleBytesReady(Key, Shape, RingColorCopy, bSuccess, Bytes);
		}));
}

void UTurboTwinThumbnailSubsystem::HandleBytesReady(FString Key, EThumbnailShape Shape, FLinearColor RingColor, bool bSuccess, const TArray<uint8>& Bytes)
{
	if (!bSuccess)
	{
		UE_LOG(LogTurboTwinThumbnail, Warning, TEXT("Thumbnail download failed: %s"), *Key);
		FailedKeys.Add(Key);
		ResolvePending(Key, nullptr);
		return;
	}

	UTexture2D* Texture = DecodeAndShapeTexture(Bytes, Shape, RingColor);
	if (!Texture)
	{
		FailedKeys.Add(Key);
		ResolvePending(Key, nullptr);
		return;
	}

	TextureCache.Add(Key, Texture);
	FailedKeys.Remove(Key);
	ResolvePending(Key, Texture);
}

UTexture2D* UTurboTwinThumbnailSubsystem::DecodeAndShapeTexture(const TArray<uint8>& Bytes, EThumbnailShape Shape, const FLinearColor& RingColor) const
{
	if (Bytes.Num() == 0)
	{
		return nullptr;
	}

	// ── Decode the compressed image to raw BGRA. ────────────────────────────
	IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName("ImageWrapper"));
	const EImageFormat Format = Module.DetectImageFormat(Bytes.GetData(), Bytes.Num());
	if (Format == EImageFormat::Invalid)
	{
		UE_LOG(LogTurboTwinThumbnail, Warning, TEXT("Thumbnail decode: unrecognized image format (%d bytes)"), Bytes.Num());
		return nullptr;
	}

	const TSharedPtr<IImageWrapper> Wrapper = Module.CreateImageWrapper(Format);
	if (!Wrapper.IsValid() || !Wrapper->SetCompressed(Bytes.GetData(), Bytes.Num()))
	{
		UE_LOG(LogTurboTwinThumbnail, Warning, TEXT("Thumbnail decode: SetCompressed failed"));
		return nullptr;
	}

	TArray64<uint8> Raw;
	if (!Wrapper->GetRaw(ERGBFormat::BGRA, 8, Raw))
	{
		UE_LOG(LogTurboTwinThumbnail, Warning, TEXT("Thumbnail decode: GetRaw(BGRA) failed"));
		return nullptr;
	}

	const int32 SrcW = Wrapper->GetWidth();
	const int32 SrcH = Wrapper->GetHeight();
	if (SrcW <= 0 || SrcH <= 0 || Raw.Num() < static_cast<int64>(SrcW) * SrcH * 4)
	{
		UE_LOG(LogTurboTwinThumbnail, Warning, TEXT("Thumbnail decode: bad dimensions %dx%d"), SrcW, SrcH);
		return nullptr;
	}

	// ── Composite into a shape-clipped, ring-bordered BGRA texture. ─────────
	// A picture keeps its 16:9; the marker shapes are square.
	const int32 OutW = Shape == EThumbnailShape::Rect ? 256 : ThumbOutSize;
	const int32 OutH = Shape == EThumbnailShape::Rect ? 144 : ThumbOutSize;
	UTexture2D* Texture = UTexture2D::CreateTransient(OutW, OutH, PF_B8G8R8A8);
	if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.Num() == 0)
	{
		return nullptr;
	}
	Texture->SRGB = true;
	Texture->NeverStream = true;
	Texture->Filter = TF_Bilinear;
#if WITH_EDITORONLY_DATA
	Texture->MipGenSettings = TextureMipGenSettings::TMGS_NoMipmaps;
#endif

	const FColor RingByte = RingColor.ToFColor(/*bSRGB=*/true);
	const float PixelN = 2.0f / OutW; // one output pixel in normalized units

	FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
	FColor* Out = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));

	for (int32 Y = 0; Y < OutH; ++Y)
	{
		const float NY = (Y + 0.5f) * PixelN - 1.0f;
		for (int32 X = 0; X < OutW; ++X)
		{
			const float NX = (X + 0.5f) * PixelN - 1.0f;

			const float SignedDist = ShapeSignedDistance(Shape, NX, NY);

			// Edge anti-aliasing: full coverage well inside, 0 outside, ~1px ramp.
			const float Coverage = FMath::Clamp(0.5f - SignedDist / PixelN, 0.0f, 1.0f);

			FColor& Px = Out[Y * OutW + X];
			if (Coverage <= 0.0f)
			{
				Px = FColor(0, 0, 0, 0);
				continue;
			}

			// Inside distance from boundary (positive inside); blend ring -> interior.
			const float InsideDist = -SignedDist;
			const float InteriorFactor = FMath::Clamp((InsideDist - RingThicknessN) / PixelN + 0.5f, 0.0f, 1.0f);

			const FColor Src = SampleSourceBGRA(Raw, SrcW, SrcH,
				(X + 0.5f) / OutW, (Y + 0.5f) / OutH);

			auto Blend = [InteriorFactor](uint8 Ring, uint8 Interior) -> uint8
			{
				return static_cast<uint8>(FMath::Clamp(
					FMath::RoundToInt(FMath::Lerp(static_cast<float>(Ring), static_cast<float>(Interior), InteriorFactor)), 0, 255));
			};

			Px.B = Blend(RingByte.B, Src.B);
			Px.G = Blend(RingByte.G, Src.G);
			Px.R = Blend(RingByte.R, Src.R);
			Px.A = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Coverage * 255.0f), 0, 255));
		}
	}

	Mip.BulkData.Unlock();
	Texture->UpdateResource();
	return Texture;
}

void UTurboTwinThumbnailSubsystem::ResolvePending(const FString& Key, UTexture2D* Texture)
{
	TArray<FOnThumbnailReady> Callbacks;
	if (!Pending.RemoveAndCopyValue(Key, Callbacks))
	{
		return;
	}

	const bool bSuccess = (Texture != nullptr);
	for (FOnThumbnailReady& Callback : Callbacks)
	{
		Callback.ExecuteIfBound(bSuccess, Texture);
	}
}

UTexture2D* UTurboTwinThumbnailSubsystem::GetCachedThumbnail(const FString& Url, EThumbnailShape Shape, const FLinearColor& RingColor) const
{
	if (const TObjectPtr<UTexture2D>* Cached = TextureCache.Find(MakeKey(Url, Shape, RingColor)))
	{
		return Cached->Get();
	}
	return nullptr;
}

EThumbnailState UTurboTwinThumbnailSubsystem::GetState(const FString& Url, EThumbnailShape Shape, const FLinearColor& RingColor) const
{
	const FString Key = MakeKey(Url, Shape, RingColor);
	if (TextureCache.Contains(Key))
	{
		return EThumbnailState::Ready;
	}
	if (Pending.Contains(Key))
	{
		return EThumbnailState::Loading;
	}
	if (FailedKeys.Contains(Key))
	{
		return EThumbnailState::Failed;
	}
	return EThumbnailState::NotRequested;
}
