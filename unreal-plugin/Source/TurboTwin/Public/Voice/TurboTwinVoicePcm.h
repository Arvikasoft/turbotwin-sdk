// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

namespace TurboTwinVoice
{
	/** @brief Sample rate of every push-to-talk clip the plugin uploads. */
	constexpr int32 UploadSampleRate = 16000;

	/**
	 * @brief Convert microphone audio to what the transcriber expects: mono,
	 * `OutRate` Hz, 16-bit little-endian PCM.
	 *
	 * Channels are averaged. Downsampling averages the input samples each output
	 * sample spans (a box filter), so speech energy above the new Nyquist
	 * frequency is damped instead of folding back as noise; upsampling (an 8 kHz
	 * headset) interpolates linearly. Samples are clamped to [-1, 1].
	 *
	 * @param Interleaved Float samples, `NumChannels` interleaved per frame.
	 * @param NumSamples  Total float count (frames x channels).
	 */
	TURBOTWIN_API TArray<uint8> ToMonoPcm16(const float* Interleaved, int32 NumSamples, int32 NumChannels, int32 InRate, int32 OutRate = UploadSampleRate);

	/** @brief The same mono PCM16 with a 44-byte RIFF/WAVE header in front, for players and transcription APIs. */
	TURBOTWIN_API TArray<uint8> WrapWav(const TArray<uint8>& MonoPcm16, int32 SampleRate = UploadSampleRate);
}
