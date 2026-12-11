// Copyright 2026 Arvikasoft.

#include "Voice/TurboTwinVoicePcm.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVoicePcmTest, "TurboTwin.Voice.PcmConversion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

namespace
{
	int16 SampleAt(const TArray<uint8>& Pcm, int32 I)
	{
		return static_cast<int16>(Pcm[I * 2] | (Pcm[I * 2 + 1] << 8));
	}

	/** Peak absolute 16-bit sample, skipping the first and last `Edge` samples. */
	int32 Peak(const TArray<uint8>& Pcm, int32 Edge = 4)
	{
		int32 Max = 0;
		for (int32 I = Edge; I < Pcm.Num() / 2 - Edge; ++I)
		{
			Max = FMath::Max(Max, FMath::Abs(static_cast<int32>(SampleAt(Pcm, I))));
		}
		return Max;
	}

	TArray<float> Tone(float Hz, int32 Rate, int32 Frames, int32 Channels)
	{
		TArray<float> Out;
		for (int32 F = 0; F < Frames; ++F)
		{
			const float V = FMath::Sin(2.0f * PI * Hz * F / Rate);
			for (int32 C = 0; C < Channels; ++C)
			{
				Out.Add(V);
			}
		}
		return Out;
	}
}

bool FVoicePcmTest::RunTest(const FString& Parameters)
{
	// 48 kHz stereo, one second: 16000 mono frames of little-endian int16.
	TArray<float> Stereo;
	for (int32 F = 0; F < 48000; ++F)
	{
		Stereo.Add(0.25f);
		Stereo.Add(0.75f);
	}
	TArray<uint8> Pcm = TurboTwinVoice::ToMonoPcm16(Stereo.GetData(), Stereo.Num(), 2, 48000);
	TestEqual(TEXT("one second at 16 kHz"), Pcm.Num(), 16000 * 2);
	TestEqual(TEXT("channels averaged"), static_cast<int32>(SampleAt(Pcm, 100)), 16384);

	// Out of range input clamps instead of wrapping.
	const float Loud[] = { 2.0f, -3.0f };
	Pcm = TurboTwinVoice::ToMonoPcm16(Loud, 2, 1, 16000);
	TestEqual(TEXT("clamped high"), static_cast<int32>(SampleAt(Pcm, 0)), 32767);
	TestEqual(TEXT("clamped low"), static_cast<int32>(SampleAt(Pcm, 1)), -32767);

	// Speech band passes; a tone above the new 8 kHz Nyquist is damped, not kept.
	TArray<float> Speech = Tone(1000.0f, 48000, 4800, 1);
	TestTrue(TEXT("1 kHz keeps its level"), Peak(TurboTwinVoice::ToMonoPcm16(Speech.GetData(), Speech.Num(), 1, 48000)) > 30000);
	TArray<float> High = Tone(12000.0f, 48000, 4800, 1);
	TestTrue(TEXT("12 kHz is damped"), Peak(TurboTwinVoice::ToMonoPcm16(High.GetData(), High.Num(), 1, 48000)) < 12000);

	// 44.1 kHz (a non-integer ratio) and an 8 kHz headset (upsampling).
	TArray<float> Cd = Tone(500.0f, 44100, 44100, 1);
	TestEqual(TEXT("44.1 kHz length"), TurboTwinVoice::ToMonoPcm16(Cd.GetData(), Cd.Num(), 1, 44100).Num(), 16000 * 2);
	TArray<float> Phone = Tone(500.0f, 8000, 8000, 1);
	Pcm = TurboTwinVoice::ToMonoPcm16(Phone.GetData(), Phone.Num(), 1, 8000);
	TestEqual(TEXT("8 kHz doubles"), Pcm.Num(), 16000 * 2);
	TestTrue(TEXT("upsampled tone keeps its level"), Peak(Pcm) > 30000);

	TestEqual(TEXT("no channels"), TurboTwinVoice::ToMonoPcm16(Loud, 2, 0, 16000).Num(), 0);

	// WAV wrap: 44-byte PCM header, 16 kHz mono 16-bit, data length matches.
	const TArray<uint8> Wav = TurboTwinVoice::WrapWav(Pcm);
	auto U32At = [&Wav](int32 I) { return static_cast<uint32>(Wav[I] | (Wav[I + 1] << 8) | (Wav[I + 2] << 16) | (Wav[I + 3] << 24)); };
	auto U16At = [&Wav](int32 I) { return static_cast<uint32>(Wav[I] | (Wav[I + 1] << 8)); };
	TestEqual(TEXT("wav size"), Wav.Num(), 44 + Pcm.Num());
	TestTrue(TEXT("RIFF/WAVE"), FMemory::Memcmp(Wav.GetData(), "RIFF", 4) == 0 && FMemory::Memcmp(Wav.GetData() + 8, "WAVE", 4) == 0);
	TestEqual(TEXT("riff size"), U32At(4), static_cast<uint32>(36 + Pcm.Num()));
	TestEqual(TEXT("pcm format"), U16At(20), 1u);
	TestEqual(TEXT("mono"), U16At(22), 1u);
	TestEqual(TEXT("16 kHz"), U32At(24), 16000u);
	TestEqual(TEXT("byte rate"), U32At(28), 32000u);
	TestEqual(TEXT("16 bit"), U16At(34), 16u);
	TestTrue(TEXT("data tag"), FMemory::Memcmp(Wav.GetData() + 36, "data", 4) == 0);
	TestEqual(TEXT("data size"), U32At(40), static_cast<uint32>(Pcm.Num()));
	return true;
}

#endif
