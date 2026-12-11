// Copyright 2026 Arvikasoft.

#include "UI/Helpers/HexagonMaskTexture.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "Math/Vector2D.h"

namespace
{
	TObjectPtr<UTexture2D> GCachedHexMask = nullptr;

	// Fraction of the base texture size occupied by the black outline band.
	// Matches the circle's OutlineSettings.Width = 1 at typical marker draw
	// sizes (~24-50 slate-px against a 128-px texture).
	constexpr float OutlineWidthFraction = 4.0f / 128.0f;

	// Floor on the per-mip outline width. Below this, trilinear AA dilutes
	// the outline into the gradient and distant markers look spotty.
	constexpr float MinOutlineTexPx = 1.5f;

	void FillHexPattern(FTexture2DMipMap& Mip, int32 Size)
	{
		const float S = static_cast<float>(Size);

		// Flat-top hexagon vertices, matching webclient HEX_CLIP:
		//   polygon(25% 0%, 75% 0%, 100% 50%, 75% 100%, 25% 100%, 0% 50%)
		// Vertices listed clockwise in y-down pixel coordinates.
		const FVector2D V[6] = {
			FVector2D(0.25f * S, 0.00f * S),
			FVector2D(0.75f * S, 0.00f * S),
			FVector2D(1.00f * S, 0.50f * S),
			FVector2D(0.75f * S, 1.00f * S),
			FVector2D(0.25f * S, 1.00f * S),
			FVector2D(0.00f * S, 0.50f * S),
		};

		// Outward normal for each edge. Clockwise polygon in y-down coords:
		// rotate edge direction (dx, dy) by -90° to get (dy, -dx).
		FVector2D Normals[6];
		float InvLens[6];
		for (int32 i = 0; i < 6; ++i)
		{
			const FVector2D D = V[(i + 1) % 6] - V[i];
			Normals[i] = FVector2D(D.Y, -D.X);
			InvLens[i] = 1.0f / D.Size();
		}

		// Floor keeps the outline visible at small mips where the proportional
		// width would drop below a tex-pixel and trilinear AA washes it out.
		const float OutlineWidth = FMath::Max(MinOutlineTexPx, OutlineWidthFraction * S);

		// Allocate (or resize, for mip 0 which CreateTransient pre-allocated)
		// and write the pixels in a single Lock cycle. Realloc returns the
		// untyped element pointer (uint8*), so reinterpret_cast to FColor*.
		Mip.BulkData.Lock(LOCK_READ_WRITE);
		FColor* Pixels = reinterpret_cast<FColor*>(
			Mip.BulkData.Realloc(static_cast<int64>(Size) * Size * sizeof(FColor)));

		for (int32 y = 0; y < Size; ++y)
		{
			// Match the T_GradientLinearSharp shading the circle markers get.
			const float YNorm = static_cast<float>(y) / S;
			const float InteriorBrightness = 0.65f + 0.35f * YNorm;

			for (int32 x = 0; x < Size; ++x)
			{
				const FVector2D P(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);

				// Signed distance to the polygon: max over all edges. Positive
				// outside, negative inside.
				float MaxSignedDist = -FLT_MAX;
				for (int32 i = 0; i < 6; ++i)
				{
					const float Dist = FVector2D::DotProduct(P - V[i], Normals[i]) * InvLens[i];
					if (Dist > MaxSignedDist) MaxSignedDist = Dist;
				}

				const float Alpha = FMath::Clamp(0.5f - MaxSignedDist, 0.0f, 1.0f);

				// 1-px AA at the outline/interior boundary; without it bilinear
				// sampling smears the hard step into a muddy ring.
				const float DistFromOutline = -MaxSignedDist - OutlineWidth;
				const float InteriorFactor = FMath::Clamp(DistFromOutline + 0.5f, 0.0f, 1.0f);

				const uint8 Level = static_cast<uint8>(FMath::RoundToInt(
					InteriorBrightness * InteriorFactor * 255.0f));
				const uint8 A = static_cast<uint8>(FMath::RoundToInt(Alpha * 255.0f));

				FColor& Px = Pixels[y * Size + x];
				Px.B = Level;
				Px.G = Level;
				Px.R = Level;
				Px.A = A;
			}
		}

		Mip.BulkData.Unlock();
	}

	UTexture2D* GenerateHexMask(int32 BaseSize)
	{
		UTexture2D* Tex = UTexture2D::CreateTransient(BaseSize, BaseSize, PF_B8G8R8A8);
		if (!Tex) return nullptr;

		Tex->CompressionSettings = TextureCompressionSettings::TC_EditorIcon;
		Tex->SRGB = true;
		// Trilinear over a manually-built mip chain. Without mips, distant
		// markers (24-px screen, 5x downsample) bilinear-sample a 4-tex-px
		// outline band and miss it on some strides, giving a spotty edge.
#if WITH_EDITORONLY_DATA
		// Asset-pipeline hint: don't regenerate mips during cook. Editor-only
		// in UE 5.6; cooked builds rely entirely on the PlatformData->Mips
		// chain we populate below.
		Tex->MipGenSettings = TextureMipGenSettings::TMGS_LeaveExistingMips;
#endif
		Tex->Filter = TF_Trilinear;
		Tex->AddressX = TA_Clamp;
		Tex->AddressY = TA_Clamp;

		FTexturePlatformData* PlatformData = Tex->GetPlatformData();
		const int32 NumMips = FMath::FloorLog2(BaseSize) + 1;

		// CreateTransient already allocated mip 0; add the rest down to 1x1.
		// PlatformData->Mips is a TIndirectArray that takes ownership of each
		// pointer and deletes it on texture destruction. FillHexPattern below
		// allocates the BulkData buffer on the first Lock+Realloc.
		for (int32 MipIdx = 1; MipIdx < NumMips; ++MipIdx)
		{
			FTexture2DMipMap* Mip = new FTexture2DMipMap();
			Mip->SizeX = BaseSize >> MipIdx;
			Mip->SizeY = BaseSize >> MipIdx;
			PlatformData->Mips.Add(Mip);
		}

		// Re-rasterize the hex pattern at each mip resolution rather than
		// averaging mip 0 down — keeps the outline crisp and the gradient
		// smooth at every level.
		for (int32 MipIdx = 0; MipIdx < NumMips; ++MipIdx)
		{
			FillHexPattern(PlatformData->Mips[MipIdx], BaseSize >> MipIdx);
		}

		Tex->UpdateResource();
		return Tex;
	}
}

UTexture2D* FHexagonMaskTexture::Get()
{
	// Plain null check (not IsValid) because AddToRoot pins the texture for
	// the module's lifetime; a false IsValid here would silently regenerate
	// the 16k-pixel mask.
	if (GCachedHexMask == nullptr)
	{
		// 128 px gives crisp edges at the marker's typical 24-50 px draw size.
		UTexture2D* Tex = GenerateHexMask(128);
		if (Tex)
		{
			Tex->AddToRoot();
			GCachedHexMask = Tex;
		}
	}
	return GCachedHexMask;
}
