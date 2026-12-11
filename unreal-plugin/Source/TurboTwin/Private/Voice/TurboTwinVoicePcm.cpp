// Copyright 2026 Arvikasoft.

#include "Voice/TurboTwinVoicePcm.h"

TArray<uint8> TurboTwinVoice::ToMonoPcm16(const float* Interleaved, int32 NumSamples, int32 NumChannels, int32 InRate, int32 OutRate)
{
	TArray<uint8> Out;
	if (!Interleaved || NumChannels <= 0 || InRate <= 0 || OutRate <= 0)
	{
		return Out;
	}
	const int32 NumFrames = NumSamples / NumChannels;

	TArray<float> Mono;
	Mono.SetNumUninitialized(NumFrames);
	for (int32 F = 0; F < NumFrames; ++F)
	{
		float Sum = 0.0f;
		for (int32 C = 0; C < NumChannels; ++C)
		{
			Sum += Interleaved[F * NumChannels + C];
		}
		Mono[F] = Sum / NumChannels;
	}

	const int32 OutFrames = static_cast<int32>(static_cast<int64>(NumFrames) * OutRate / InRate);
	const double Ratio = static_cast<double>(InRate) / OutRate;
	Out.SetNumUninitialized(OutFrames * 2);
	for (int32 I = 0; I < OutFrames; ++I)
	{
		float Sample;
		if (Ratio > 1.0)
		{
			// Average the input span this output sample covers.
			const int32 Begin = static_cast<int32>(I * Ratio);
			const int32 End = FMath::Clamp(static_cast<int32>((I + 1) * Ratio), Begin + 1, NumFrames);
			float Sum = 0.0f;
			for (int32 J = Begin; J < End; ++J)
			{
				Sum += Mono[J];
			}
			Sample = Sum / (End - Begin);
		}
		else
		{
			const double Pos = I * Ratio;
			const int32 J = static_cast<int32>(Pos);
			const float Next = Mono[FMath::Min(J + 1, NumFrames - 1)];
			Sample = FMath::Lerp(Mono[J], Next, static_cast<float>(Pos - J));
		}
		const int16 Pcm = static_cast<int16>(FMath::RoundToInt(FMath::Clamp(Sample, -1.0f, 1.0f) * 32767.0f));
		Out[I * 2] = static_cast<uint8>(Pcm & 0xFF);
		Out[I * 2 + 1] = static_cast<uint8>((Pcm >> 8) & 0xFF);
	}
	return Out;
}

TArray<uint8> TurboTwinVoice::WrapWav(const TArray<uint8>& MonoPcm16, int32 SampleRate)
{
	TArray<uint8> Out;
	Out.Reserve(44 + MonoPcm16.Num());
	auto Tag = [&Out](const char* Four) { Out.Append(reinterpret_cast<const uint8*>(Four), 4); };
	auto U32 = [&Out](uint32 V) { for (int32 B = 0; B < 4; ++B) { Out.Add(static_cast<uint8>((V >> (8 * B)) & 0xFF)); } };
	auto U16 = [&Out](uint16 V) { Out.Add(static_cast<uint8>(V & 0xFF)); Out.Add(static_cast<uint8>(V >> 8)); };

	const uint32 DataBytes = static_cast<uint32>(MonoPcm16.Num());
	Tag("RIFF"); U32(36 + DataBytes); Tag("WAVE");
	Tag("fmt "); U32(16); U16(1 /* PCM */); U16(1 /* mono */);
	U32(static_cast<uint32>(SampleRate)); U32(static_cast<uint32>(SampleRate) * 2 /* byte rate */);
	U16(2 /* block align */); U16(16 /* bits */);
	Tag("data"); U32(DataBytes);
	Out.Append(MonoPcm16);
	return Out;
}
