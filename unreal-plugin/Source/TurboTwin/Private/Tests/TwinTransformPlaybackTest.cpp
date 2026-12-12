// Copyright 2026 Arvikasoft.

#include "TwinActor.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// Moving-twin playback at any data cadence (the same cases as the Bevy viewer's
// cadence_tests): a repeated position is a real standstill, timing follows the stream's own
// cadence, the twin is drawn between real samples, not ahead of them. Units are metres here:
// X north, Y east.
namespace TwinTransformPlaybackTest
{
	/** Deterministic jitter in [-1, 1]. */
	double Jit(uint64 I, uint64 Salt)
	{
		uint64 X = (I + 1) * 0x9E3779B97F4A7C15ull ^ Salt;
		X ^= X >> 31;
		X *= 0xBF58476D1CE4E5B9ull;
		X ^= X >> 29;
		return static_cast<double>(X % 2001) / 1000.0 - 1.0;
	}

	struct FArrival
	{
		double Arrival;
		double EventTime;
		FVector Position;
	};

	struct FPlayedFrame
	{
		double T;
		FVector Position;
		double Speed;
	};

	/** Feed the samples in arrival order and play at 60 fps. */
	TArray<FPlayedFrame> Play(TArray<FArrival> Arrivals, double RunSecs)
	{
		Arrivals.Sort([](const FArrival& A, const FArrival& B) { return A.Arrival < B.Arrival; });
		FTwinTransformPlayback P;
		const double Dt = 1.0 / 60.0;
		int32 Next = 0;
		TArray<FPlayedFrame> Out;
		for (int32 Step = 0; Step < static_cast<int32>(RunSecs / Dt); ++Step)
		{
			const double Now = Step * Dt;
			while (Next < Arrivals.Num() && Arrivals[Next].Arrival <= Now)
			{
				P.Push(Arrivals[Next].EventTime, Arrivals[Next].Position, FQuat::Identity, Now);
				++Next;
			}
			if (P.HasSamples())
			{
				P.Advance(Dt, Now);
				Out.Add({Now, P.DrawnPosition, P.DrawnVelocity.Size2D()});
			}
		}
		return Out;
	}

	FVector Circle(double T)
	{
		const double R = 100.0, V = 10.0;
		return FVector(FMath::Sin(V / R * T) * R, (1.0 - FMath::Cos(V / R * T)) * R, 0.0);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTwinTransformPlaybackStopAndGoTest, "TurboTwin.TwinActor.Playback.StopAndGo",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTwinTransformPlaybackStopAndGoTest::RunTest(const FString& Parameters)
{
	using namespace TwinTransformPlaybackTest;
	// A tram at 5 s cadence: drives north at 10 m/s for 30 s, waits at a stop for 20 s (the feed
	// repeats the bit-identical position), drives on. The drawn twin must reach the stop, wait
	// there and never pass it or roll back.
	auto Truth = [](double T) { return FMath::FloorToDouble(T / 50.0) * 300.0 + FMath::Min(FMath::Fmod(T, 50.0), 30.0) * 10.0; };
	TArray<FArrival> Arrivals;
	for (int32 K = 0; K < 40; ++K)
	{
		const double Et = K * 5.0;
		Arrivals.Add({Et + 0.2 + 0.2 * Jit(K, 7), Et, FVector(Truth(Et), 0.0, 0.0)});
	}
	const TArray<FPlayedFrame> Frames = Play(Arrivals, 200.0);

	double Prev = -1e9;
	double WorstParked = 0.0;
	int32 Parked = 0;
	for (const FPlayedFrame& F : Frames)
	{
		if (F.T <= 30.0)
		{
			continue;
		}
		if (Prev > -1e9 && F.Position.X < Prev - 1e-6)
		{
			AddError(FString::Printf(TEXT("t=%.2f: moved backward %.3f m"), F.T, Prev - F.Position.X));
			return false;
		}
		Prev = F.Position.X;
		if (F.Speed < 0.05)
		{
			// A parked frame sits exactly on a stop (stops are 300 m apart).
			++Parked;
			WorstParked = FMath::Max(WorstParked, FMath::Abs(FMath::RoundToDouble(F.Position.X / 300.0) * 300.0 - F.Position.X));
		}
	}
	TestTrue(TEXT("the twin waited at a stop"), Parked > 0);
	TestTrue(FString::Printf(TEXT("parked %.2f m away from the stop"), WorstParked), WorstParked < 0.05);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTwinTransformPlaybackSteadyTest, "TurboTwin.TwinActor.Playback.SteadyAtAnyCadence",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTwinTransformPlaybackSteadyTest::RunTest(const FString& Parameters)
{
	using namespace TwinTransformPlaybackTest;
	// A vehicle on a 100 m circle at 10 m/s, sampled every Cadence s with 0.2 s of write jitter
	// and up to 0.4 s of arrival jitter.
	for (const double Cadence : {1.0, 2.0, 5.0, 8.0})
	{
		TArray<FArrival> Arrivals;
		for (int32 K = 0; K < static_cast<int32>(240.0 / Cadence); ++K)
		{
			const double Et = K * Cadence + 0.2 * Jit(K, 3);
			Arrivals.Add({Et + 0.2 + 0.2 * Jit(K, 11), Et, Circle(Et)});
		}
		const TArray<FPlayedFrame> Frames = Play(Arrivals, 240.0);
		double Lo = TNumericLimits<double>::Max(), Hi = 0.0, Step = 0.0;
		for (int32 i = 1; i < Frames.Num(); ++i)
		{
			if (Frames[i - 1].T <= 90.0)
			{
				continue;
			}
			Lo = FMath::Min(Lo, Frames[i].Speed);
			Hi = FMath::Max(Hi, Frames[i].Speed);
			Step = FMath::Max(Step, FVector::DistXY(Frames[i].Position, Frames[i - 1].Position));
		}
		// True speed 10 m/s; the servo trims plus or minus 10 %, corners shave a bit.
		TestTrue(FString::Printf(TEXT("cadence %.0f s: drawn speed %.1f..%.1f m/s (true 10)"), Cadence, Lo, Hi), Lo > 7.5 && Hi < 12.5);
		TestTrue(FString::Printf(TEXT("cadence %.0f s: one frame stepped %.2f m"), Cadence, Step), Step < 12.5 / 60.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTwinTransformPlaybackCadenceChangeTest, "TurboTwin.TwinActor.Playback.CadenceChangeNoJump",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTwinTransformPlaybackCadenceChangeTest::RunTest(const FString& Parameters)
{
	using namespace TwinTransformPlaybackTest;
	// The circle at 10 m/s with data every 1 s, then every 6 s, then every 1 s again. The first
	// 6 s gap looks like an outage (the twin coasts on), so a speed bump is allowed there, a jump
	// is not: no frame may step further than twice the true speed.
	TArray<FArrival> Arrivals;
	double Et = 0.0;
	for (int32 K = 0; Et < 300.0; ++K)
	{
		Arrivals.Add({Et + 0.2 + 0.2 * Jit(K, 5), Et, Circle(Et)});
		Et += (Et >= 100.0 && Et < 200.0) ? 6.0 : 1.0;
	}
	const TArray<FPlayedFrame> Frames = Play(Arrivals, 300.0);
	for (int32 i = 1; i < Frames.Num(); ++i)
	{
		if (Frames[i - 1].T <= 10.0)
		{
			continue;
		}
		const double D = FVector::DistXY(Frames[i].Position, Frames[i - 1].Position);
		if (D >= 2.0 * 10.0 / 60.0)
		{
			AddError(FString::Printf(TEXT("t=%.2f: jumped %.2f m in one frame"), Frames[i].T, D));
			return false;
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTwinTransformPlaybackBufferCapTest, "TurboTwin.TwinActor.Playback.BufferCapAfterCoast",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTwinTransformPlaybackBufferCapTest::RunTest(const FString& Parameters)
{
	// A full buffer (64 samples at 1 s), then an outage the clock coasts through: the sample after
	// it adds a knot AND the sample, and the buffer must still hold at most 64.
	FTwinTransformPlayback P;
	for (int32 K = 0; K < 70; ++K)
	{
		P.Push(K, FVector(K * 10.0, 0.0, 0.0), FQuat::Identity, K);
	}
	TestEqual(TEXT("buffer full before the outage"), P.NumSamples(), 64);
	// 20 s after the newest sample: the clock is placed at 69 + 20 - 2.5 = 86.5, past the newest.
	P.Advance(1.0 / 60.0, 89.0);
	P.Push(90.0, FVector(900.0, 0.0, 0.0), FQuat::Identity, 90.0);
	TestEqual(TEXT("buffer after the knot and the returning sample"), P.NumSamples(), 64);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
