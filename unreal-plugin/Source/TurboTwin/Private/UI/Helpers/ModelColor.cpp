// Copyright 2026 Arvikasoft.

#include "UI/Helpers/ModelColor.h"
#include "Helpers/DtdlHelperFunctionLibrary.h"
#include "ModuleBindings/TTcSpacetimeDBClient.g.h"
#include "ModuleBindings/Tables/TTcDtdlInterfaceTable.g.h"

namespace
{
	// Port of webclient HSL: chroma C = (1 - |2L - 1|) * S, hue-sector blend, m = L - C/2.
	// All inputs/outputs in [0, 1]. H in degrees (0..360).
	FLinearColor HslToLinear(float H, float S, float L)
	{
		const float C = (1.0f - FMath::Abs(2.0f * L - 1.0f)) * S;
		const float Hp = H / 60.0f;
		const float X = C * (1.0f - FMath::Abs(FMath::Fmod(Hp, 2.0f) - 1.0f));

		float R1 = 0.0f, G1 = 0.0f, B1 = 0.0f;
		if      (Hp < 1.0f) { R1 = C; G1 = X; }
		else if (Hp < 2.0f) { R1 = X; G1 = C; }
		else if (Hp < 3.0f) { G1 = C; B1 = X; }
		else if (Hp < 4.0f) { G1 = X; B1 = C; }
		else if (Hp < 5.0f) { R1 = X; B1 = C; }
		else                { R1 = C; B1 = X; }

		const float M = L - C * 0.5f;
		// HSL is sRGB-space (matches CSS hsl()): round to sRGB bytes like the browser,
		// then decode the gamma. ReinterpretAsLinear skipped the decode, so every
		// model color rendered lighter and paler than on web.
		auto ToByte = [](float V) { return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(V * 255.0f), 0, 255)); };
		return FLinearColor::FromSRGBColor(FColor(ToByte(R1 + M), ToByte(G1 + M), ToByte(B1 + M), 255));
	}
}

namespace
{
	// Mirror of webclient `dtmiHash` in colorMaps.ts.
	// hash = char + ((hash << 5) - hash), 32-bit signed wraparound.
	int32 DtmiHash(const FString& S)
	{
		int32 H = 0;
		for (int32 i = 0; i < S.Len(); ++i)
		{
			H = static_cast<int32>(S[i]) + ((H << 5) - H);
		}
		return H;
	}
}

namespace
{
	// Rank hue: the webclient's `registerModelHues` and bevy's `ModelHues`.
	// The model set sorted by code unit, hue = round(rank * 137.508 mod 360),
	// so registered models are spread by the golden angle instead of colliding
	// on a hash. Rank = number of models that sort before this one
	// (case-SENSITIVE: FString::operator< is not, and the JS/Rust sorts are).
	// The set is unique already (dtmi is the table's unique key); a TSet would
	// dedupe case-insensitively, which is wrong here.
	bool RankHue(const FString& Dtmi, const TArray<FString>& Models, int32& OutHue)
	{
		int32 Rank = 0;
		bool bRegistered = false;
		for (const FString& Model : Models)
		{
			const int32 Cmp = Model.Compare(Dtmi, ESearchCase::CaseSensitive);
			if (Cmp == 0)
			{
				bRegistered = true;
			}
			else if (Cmp < 0)
			{
				++Rank;
			}
		}
		if (!bRegistered)
		{
			return false;
		}
		OutHue = FMath::RoundToInt(FMath::Fmod(Rank * 137.508, 360.0));
		return true;
	}

	// Copies the table per call. Cheap at the model counts a project has; a cache
	// keyed by table generation would help only at thousands of models.
	TArray<FString> RegisteredModels()
	{
		TArray<FString> Out;
		UTTcDbConnection* Conn = FSTDBHelperUtilities::GetCoreConnection();
		if (Conn && Conn->Db && Conn->Db->DtdlInterface)
		{
			for (const FTTcDtdlInterfaceType& Row : Conn->Db->DtdlInterface->Iter())
			{
				Out.Add(Row.Dtmi);
			}
		}
		return Out;
	}
}

FModelColor FModelColor::Generate(const FString& Dtmi, const FString& ParentDtmi, bool bDark)
{
	const FModelHsl Hsl = ComputeHsl(Dtmi, ParentDtmi, bDark, RegisteredModels());
	FModelColor Out;
	Out.Bg = HslToLinear(static_cast<float>(Hsl.Hue), Hsl.Saturation / 100.0f, Hsl.Lightness / 100.0f);
	Out.Border = HslToLinear(static_cast<float>(Hsl.Hue), Hsl.Saturation / 100.0f, Hsl.BorderLightness / 100.0f);
	return Out;
}

FModelHsl FModelColor::ComputeHsl(const FString& Dtmi, const FString& ParentDtmi, bool bDark, const TArray<FString>& Models)
{
	const bool bHasFamily = !ParentDtmi.IsEmpty() && !ParentDtmi.Equals(Dtmi, ESearchCase::CaseSensitive);
	const FString& FamilyDtmi = bHasFamily ? ParentDtmi : Dtmi;

	// Registered model: golden-angle rank hue (parity with web + bevy).
	// Unregistered: the family-hash fallback all three clients share.
	FModelHsl Out;
	if (!RankHue(Dtmi, Models, Out.Hue))
	{
		Out.Hue = FMath::Abs(DtmiHash(FamilyDtmi) % 360);
	}

	// Shade variation only when family != self. The uint32 cast on the shifted
	// leaf hash matches JS `leafHash >>> 8` so both clients land on the same
	// offset for negative hashes.
	int32 SatShift = 0;
	int32 LigShift = 0;
	if (bHasFamily)
	{
		const uint32 ULeaf = static_cast<uint32>(DtmiHash(Dtmi));
		SatShift = static_cast<int32>(ULeaf % 21u) - 10;
		LigShift = static_cast<int32>((ULeaf >> 8) % 21u) - 10;
	}

	Out.Saturation = FMath::Clamp((bDark ? 65 : 70) + SatShift, 40, 90);
	Out.Lightness = FMath::Clamp((bDark ? 55 : 50) + LigShift, 25, 75);
	Out.BorderLightness = bDark
		? FMath::Min(90, Out.Lightness + 15)
		: FMath::Max(10, Out.Lightness - 15);
	return Out;
}

FString FModelColor::ResolveParentDtmi(const FString& Dtmi)
{
	return PickParent(UDtdlHelperFunctionLibrary::GetDirectParents(Dtmi));
}

FString FModelColor::PickParent(const TArray<FString>& Parents)
{
	// Code-unit order, as web and Bevy sort: TArray::Sort uses FString's
	// case-insensitive operator<, which picked `asset` over `Base`.
	const FString* Smallest = nullptr;
	for (const FString& Parent : Parents)
	{
		if (!Smallest || Parent.Compare(*Smallest, ESearchCase::CaseSensitive) < 0)
		{
			Smallest = &Parent;
		}
	}
	return Smallest ? *Smallest : FString();
}
