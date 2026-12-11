// Copyright 2026 Arvikasoft.

#include "TurboTwinLoadBar.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "System/TurboTwinSurfaceSubsystem.h"
#include "TurboTwinSubsystem.h"

FLinearColor STurboTwinLoadBar::Srgb(uint8 R, uint8 G, uint8 B)
{
	return FLinearColor::FromSRGBColor(FColor(R, G, B));
}

FString STurboTwinLoadBar::ShortStage(const FTurboTwinLoadEntry& E)
{
	switch (E.Stage)
	{
	case ETurboTwinLoadStage::Waiting:     return TEXT("Waiting");
	case ETurboTwinLoadStage::Downloading: return FString::Printf(TEXT("%d%%"), FMath::FloorToInt(FMath::Clamp(E.Progress, 0.f, 1.f) * 100.f));
	case ETurboTwinLoadStage::Unpacking:   return TEXT("Unpacking");
	case ETurboTwinLoadStage::Loaded:      return TEXT("Loaded");
	default:                               return TEXT("Not loaded");
	}
}

FVector2D STurboTwinLoadBar::ComputeDesiredSize(float /*LayoutScaleMultiplier*/) const
{
	return FVector2D(MaxWidth, PanelH + TipGap + TipH);
}

void STurboTwinLoadBar::Refresh() const
{
	const double Now = FPlatformTime::Seconds();
	if (Now - LastRefresh < RefreshSeconds)
	{
		return;
	}
	LastRefresh = Now;
	if (const UTurboTwinVisualLoadQueueSubsystem* Q = Queue.Get())
	{
		Q->GetLoadEntries(Entries);
		Q->GetTwinReadiness(TwinsReady, TwinsTotal);
		bGateOpen = Q->IsGateOpen();
		const UWorld* World = Q->GetWorld();
		const UTurboTwinSurfaceSubsystem* Surfaces = World ? World->GetSubsystem<UTurboTwinSurfaceSubsystem>() : nullptr;
		bHasSurfaceStage = Surfaces != nullptr;
		SurfacesSettled = SurfacesTotal = 0;
		if (Surfaces)
		{
			Surfaces->GetGroundSurfaceCounts(SurfacesSettled, SurfacesTotal);
		}
	}
	else
	{
		Entries.Reset();
		TwinsReady = TwinsTotal = 0;
		bHasSurfaceStage = false;
		SurfacesSettled = SurfacesTotal = 0;
	}
	const UTurboTwinSubsystem* Twins = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr;
	bLevelOpened = Twins && Twins->DidOpenStartupMap();
}

FReply STurboTwinLoadBar::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2D Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	HoverLocal = FVector2f(Local);

	// Tell the queue which asset is under the cursor so its boxes in the scene highlight.
	int64 HoveredAsset = -1;
	for (int32 i = 0; i < SegmentRects.Num() && i < Entries.Num(); ++i)
	{
		const FSlateRect& R = SegmentRects[i];
		if (HoverLocal->Y >= R.Top - 4.f && HoverLocal->Y <= R.Bottom + 4.f &&
			HoverLocal->X >= R.Left - Gap * 0.5f && HoverLocal->X < R.Right + Gap * 0.5f)
		{
			HoveredAsset = Entries[i].AssetId;
			break;
		}
	}
	if (UTurboTwinVisualLoadQueueSubsystem* Q = Queue.Get())
	{
		Q->SetHoveredAssetId(HoveredAsset);
	}
	return FReply::Unhandled(); // hover only; camera input keeps flowing
}

void STurboTwinLoadBar::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SLeafWidget::OnMouseLeave(MouseEvent);
	HoverLocal.Reset();
	if (UTurboTwinVisualLoadQueueSubsystem* Q = Queue.Get())
	{
		Q->SetHoveredAssetId(-1);
	}
}

int32 STurboTwinLoadBar::OnPaint(const FPaintArgs& /*Args*/, const FGeometry& AllottedGeometry, const FSlateRect& /*MyCullingRect*/,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool /*bParentEnabled*/) const
{
	Refresh();

	const double Now = FPlatformTime::Seconds();
	// Quiet at rest so the 3D scene stays the focus; full strength while hovered.
	const float Dt = LastPaintTime > 0.0 ? static_cast<float>(Now - LastPaintTime) : 0.f;
	LastPaintTime = Now;
	Opacity = FMath::FInterpTo(Opacity, IsHovered() ? 1.f : RestOpacity, Dt, 10.f);
	const float PanelW = static_cast<float>(AllottedGeometry.GetLocalSize().X); // parent may give less than MaxWidth
	float Alpha = InWidgetStyle.GetColorAndOpacityTint().A * Opacity;
	if (SettledSince > 0.0)
	{
		Alpha *= 1.f - FMath::Clamp(static_cast<float>((Now - SettledSince - Hold) / FadeSeconds), 0.f, 1.f);
	}
	const int32 N = Entries.Num();
	if (Alpha <= 0.f || (N == 0 && TwinsTotal == 0))
	{
		return LayerId; // with no assets the panel still shows the twins row
	}

	static const FSlateRoundedBoxBrush PanelBrush(FLinearColor::White, 5.f);
	static const FSlateRoundedBoxBrush SegBrush(FLinearColor::White, 2.f);
	static const FSlateRoundedBoxBrush SegOutline(FLinearColor::Transparent, 2.f, FLinearColor::White, 1.f);
	static const FSlateRoundedBoxBrush HoverOutline(FLinearColor::Transparent, 3.f, FLinearColor::White, 2.f);
	static const FSlateRoundedBoxBrush StageDisc(FLinearColor::White, StageIcon * 0.5f);
	static const FSlateRoundedBoxBrush StageRing(FLinearColor::Transparent, StageIcon * 0.5f, FLinearColor::White, 2.f);

	const FLinearColor Bad = Srgb(255, 90, 95);
	const FLinearColor BadText = Srgb(255, 179, 181);
	const FLinearColor TextColor = Srgb(241, 241, 239);
	const FLinearColor Muted = Srgb(156, 158, 166);
	// HUD scheme: orange carries progress (solid = loaded, half = in progress);
	// the model colour is only the stripe under each segment.
	const FLinearColor Accent = Srgb(224, 112, 18);      // HUD orange (#e07012)
	const FLinearColor AccentEdge = Srgb(255, 178, 122); // leading edge / sweep
	const FLinearColor Track = Srgb(36, 38, 44);
	const FLinearColor Outline = Srgb(58, 61, 69);
	constexpr float StripeH = 3.f;

	auto Tint = [Alpha](FLinearColor C, float A = 1.f) { C.A *= A * Alpha; return C; };
	auto Box = [&](float L, float T, float W, float H, const FSlateBrush* Brush, const FLinearColor& Color, int32 Layer)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer,
			AllottedGeometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(L, T))),
			Brush, ESlateDrawEffect::None, Color);
	};
	auto Text = [&](float L, float T, const FString& S, const FSlateFontInfo& Font, const FLinearColor& Color, int32 Layer)
	{
		FSlateDrawElement::MakeText(OutDrawElements, Layer,
			AllottedGeometry.ToPaintGeometry(FVector2f(PanelW, 16.f), FSlateLayoutTransform(FVector2f(L, T))),
			S, Font, ESlateDrawEffect::None, Color);
	};
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FSlateFontInfo Regular = FCoreStyle::GetDefaultFontStyle("Regular", 9);
	const FSlateFontInfo Bold = FCoreStyle::GetDefaultFontStyle("Bold", 9);

	Box(0.f, 0.f, PanelW, PanelH, &PanelBrush, Tint(Srgb(18, 19, 22), 0.9f), LayerId);

	// Widths: every segment gets MinSegW, the rest is shared by weight (pak size).
	// Unknown weights stay at the minimum; all-unknown falls back to equal widths.
	const float Inner = PanelW - 2.f * PadX;
	const float Avail = Inner - Gap * FMath::Max(N - 1, 0);
	double TotalWeight = 0.0;
	for (const FTurboTwinLoadEntry& E : Entries)
	{
		TotalWeight += FMath::Max(E.Weight, 0.0);
	}
	const float Spare = FMath::Max(Avail - MinSegW * N, 0.f);
	SegmentRects.SetNum(N);
	float X = PadX;
	for (int32 i = 0; i < N; ++i)
	{
		const float W = (MinSegW * N > Avail)
			? Avail / N
			: MinSegW + (TotalWeight > 0.0 ? Spare * static_cast<float>(FMath::Max(Entries[i].Weight, 0.0) / TotalWeight) : Spare / N);
		SegmentRects[i] = FSlateRect(X, PadTop, X + W, PadTop + BarH);
		X += W + Gap;
	}

	int32 Hovered = INDEX_NONE;
	int32 NumLoaded = 0, NumFailed = 0, NumActive = 0, NumWaiting = 0;
	bool bTwinAssetsBusy = false; // a model (not surface) entry is still waiting or loading
	for (int32 i = 0; i < N; ++i)
	{
		const FTurboTwinLoadEntry& E = Entries[i];
		const FSlateRect& R = SegmentRects[i];
		const float W = R.Right - R.Left;
		const int32 L = LayerId + 1;
		if (!E.bSurface && IsLoadBusy(E.Stage))
		{
			bTwinAssetsBusy = true;
		}
		switch (E.Stage)
		{
		case ETurboTwinLoadStage::Waiting:
			Box(R.Left, R.Top, W, BarH, &SegOutline, Tint(Outline), L);
			++NumWaiting;
			break;
		case ETurboTwinLoadStage::Downloading:
		{
			// Half-strength orange with a bright leading edge, so 99% never
			// reads as done (only "loaded" is solid orange).
			const float FillW = W * FMath::Clamp(E.Progress, 0.f, 1.f);
			Box(R.Left, R.Top, W, BarH, &SegBrush, Tint(Track), L);
			Box(R.Left, R.Top, FillW, BarH, &SegBrush, Tint(Accent, 0.5f), L);
			if (FillW > 2.f)
			{
				Box(R.Left + FillW - 2.f, R.Top, 2.f, BarH, &SegBrush, Tint(AccentEdge), L + 1);
			}
			Box(R.Left, R.Top, W, BarH, &SegOutline, Tint(Outline), L);
			++NumActive;
			break;
		}
		case ETurboTwinLoadStage::Unpacking:
		{
			// Busy, not done: half-strength orange with a brighter band sweeping
			// across. Offset per segment so neighbours don't sweep in lockstep.
			// Double math: Now is large.
			Box(R.Left, R.Top, W, BarH, &SegBrush, Tint(Accent, 0.45f), L);
			const float Band = FMath::Min(14.f, W * 0.6f);
			const float Pos = static_cast<float>(FMath::Fmod(Now * 45.0 + i * 11.0, static_cast<double>(W + Band))) - Band;
			const float B0 = FMath::Max(Pos, 0.f);
			const float B1 = FMath::Min(Pos + Band, W);
			if (B1 > B0)
			{
				Box(R.Left + B0, R.Top, B1 - B0, BarH, &SegBrush, Tint(AccentEdge, 0.8f), L + 1);
			}
			++NumActive;
			break;
		}
		case ETurboTwinLoadStage::Loaded:
			Box(R.Left, R.Top, W, BarH, &SegBrush, Tint(Accent), L);
			++NumLoaded;
			break;
		case ETurboTwinLoadStage::Failed:
			Box(R.Left, R.Top, W, BarH, &SegBrush, Tint(Bad, 0.35f), L);
			Box(R.Left, R.Top, W, BarH, &SegOutline, Tint(Bad), L);
			++NumFailed;
			break;
		}
		// Model colour as an accent only: a thin stripe under the segment (like the
		// twins dropdown's row stripe), tying it to the asset's box in the scene.
		Box(R.Left, R.Bottom - StripeH, W, StripeH, &SegBrush, Tint(E.Color), L + 1);
		if (HoverLocal.IsSet() && HoverLocal->Y >= R.Top - 4.f && HoverLocal->Y <= R.Bottom + 4.f &&
			HoverLocal->X >= R.Left - Gap * 0.5f && HoverLocal->X < R.Right + Gap * 0.5f)
		{
			Hovered = i;
		}
	}
	if (Hovered != INDEX_NONE)
	{
		const FSlateRect& R = SegmentRects[Hovered];
		Box(R.Left - 2.f, R.Top - 2.f, R.Right - R.Left + 4.f, BarH + 4.f, &HoverOutline, Tint(FLinearColor::White), LayerId + 2);
	}

	// Stages, in load order: Level (only after a startup-map travel, and done
	// by the time this world draws), Surfaces (the terrain gate), Twins.
	const bool bSurfacesDone = SurfacesTotal > 0 ? SurfacesSettled >= SurfacesTotal : bGateOpen;
	const bool bSurfacesRunning = bHasSurfaceStage && !bSurfacesDone;
	const bool bTwinsRunning = !bSurfacesRunning && (bTwinAssetsBusy || TwinsReady < TwinsTotal);

	// Status row, right side: counts, not a single fill, since several loads run at once.
	const int32 Total = N - NumFailed;
	FString Head, Tail;
	if (N == 0)
	{
		Head = TwinsReady < TwinsTotal ? FString(TEXT("Spawning twins")) : FString::Printf(TEXT("All %d twins ready"), TwinsTotal);
	}
	else if (NumActive + NumWaiting == 0)
	{
		Head = FString::Printf(TEXT("All %d assets loaded"), NumLoaded);
	}
	else
	{
		Head = bGateOpen ? FString::Printf(TEXT("Loading %d"), NumActive) : FString(TEXT("Waiting for the landscape"));
		Tail = FString::Printf(TEXT("  ·  %d of %d assets"), NumLoaded, Total);
	}
	// Only the running stage's counter; its label on the left carries no count.
	if (bSurfacesRunning && SurfacesTotal > 0)
	{
		Tail += FString::Printf(TEXT("  ·  %d/%d surfaces ready"), SurfacesSettled, SurfacesTotal);
	}
	else if (bTwinsRunning && TwinsTotal > 0)
	{
		Tail += FString::Printf(TEXT("  ·  %d/%d twins ready"), TwinsReady, TwinsTotal);
	}
	const FString NotLoaded = NumFailed > 0 ? FString::Printf(TEXT("  ·  %d not loaded"), NumFailed) : FString();
	const float HeadW = static_cast<float>(Measure->Measure(Head, Bold).X);
	const float TailW = Tail.IsEmpty() ? 0.f : static_cast<float>(Measure->Measure(Tail, Regular).X);
	const float NotLoadedW = NotLoaded.IsEmpty() ? 0.f : static_cast<float>(Measure->Measure(NotLoaded, Regular).X);
	const float RightX = PanelW - PadX - HeadW - TailW - NotLoadedW;
	Text(RightX, MetaTop, Head, Bold, Tint(TextColor), LayerId + 1);
	if (!Tail.IsEmpty())
	{
		Text(RightX + HeadW, MetaTop, Tail, Regular, Tint(Muted), LayerId + 1);
	}
	if (!NotLoaded.IsEmpty())
	{
		Text(RightX + HeadW + TailW, MetaTop, NotLoaded, Regular, Tint(BadText), LayerId + 1);
	}

	// Status row, left side: stage labels with a state icon only. Done = green
	// disc with a check, running = orange ring, pending = grey ring.
	struct FStageItem { FString Label; EStageState State; };
	TArray<FStageItem, TInlineAllocator<3>> Stages;
	if (bLevelOpened)
	{
		Stages.Add({ TEXT("Level"), EStageState::Done });
	}
	if (bHasSurfaceStage)
	{
		Stages.Add({ TEXT("Surfaces"), bSurfacesRunning ? EStageState::Running : EStageState::Done });
	}
	Stages.Add({ TEXT("Twins"), bSurfacesRunning ? EStageState::Pending : bTwinsRunning ? EStageState::Running : EStageState::Done });
	const FLinearColor DoneGreen = Srgb(22, 163, 74);
	const FLinearColor CheckColor = Srgb(220, 252, 231);
	const float LineH = static_cast<float>(Measure->Measure(TEXT("Twins"), Regular).Y);
	const float IconT = MetaTop + (LineH - StageIcon) * 0.5f; // centred on the text line
	// The right-side run wins the row: labels only when the whole cluster fits
	// left of it, else icons only, and no icon that would reach it.
	const float StageLimit = RightX - StageItemGap;
	float LabelledW = PadX - StageItemGap;
	for (const FStageItem& Stage : Stages)
	{
		LabelledW += StageIcon + StageLabelGap + static_cast<float>(Measure->Measure(Stage.Label, Regular).X) + StageItemGap;
	}
	const bool bStageLabels = LabelledW <= StageLimit;
	float StageX = PadX;
	for (const FStageItem& Stage : Stages)
	{
		if (StageX + StageIcon > StageLimit)
		{
			break;
		}
		switch (Stage.State)
		{
		case EStageState::Done:
		{
			Box(StageX, IconT, StageIcon, StageIcon, &StageDisc, Tint(DoneGreen), LayerId + 1);
			// Check mark as one 2 px polyline (two short strokes), in local space.
			TArray<FVector2f> Check;
			Check.Add(FVector2f(StageX + 3.5f, IconT + 7.f));
			Check.Add(FVector2f(StageX + 6.f, IconT + 9.5f));
			Check.Add(FVector2f(StageX + 10.5f, IconT + 4.5f));
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(), MoveTemp(Check),
				ESlateDrawEffect::None, Tint(CheckColor), /*bAntialias=*/true, 2.f);
			break;
		}
		case EStageState::Running:
			Box(StageX, IconT, StageIcon, StageIcon, &StageRing, Tint(Accent), LayerId + 1);
			break;
		case EStageState::Pending:
			Box(StageX, IconT, StageIcon, StageIcon, &StageRing, Tint(Outline), LayerId + 1);
			break;
		}
		const float LabelX = StageX + StageIcon + StageLabelGap;
		if (!bStageLabels)
		{
			StageX = LabelX;
			continue;
		}
		Text(LabelX, MetaTop, Stage.Label, Regular, Tint(Stage.State == EStageState::Pending ? Muted : TextColor), LayerId + 1);
		StageX = LabelX + static_cast<float>(Measure->Measure(Stage.Label, Regular).X) + StageItemGap;
	}

	// Thin twins-ready bar right under the segments: one fill, twins come up in
	// bulk. Too thin for an outline (it would be all border), so hover brightens it.
	const bool bTwinBarHovered = TwinsTotal > 0 && HoverLocal.IsSet() && Hovered == INDEX_NONE // segments win the overlap
		&& HoverLocal->Y >= TwinBarTop - 3.f && HoverLocal->Y <= TwinBarTop + TwinBarH + 3.f
		&& HoverLocal->X >= PadX && HoverLocal->X <= PanelW - PadX;
	if (TwinsTotal > 0)
	{
		const float FillW = Inner * static_cast<float>(TwinsReady) / static_cast<float>(TwinsTotal);
		const bool bDone = TwinsReady >= TwinsTotal;
		Box(PadX, TwinBarTop, Inner, TwinBarH, &SegBrush, Tint(bTwinBarHovered ? Outline : Track), LayerId + 1);
		Box(PadX, TwinBarTop, FillW, TwinBarH, &SegBrush, Tint(Accent, bDone || bTwinBarHovered ? 1.f : 0.6f), LayerId + 1);
		if (FillW > 2.f && !bDone)
		{
			Box(PadX + FillW - 2.f, TwinBarTop, 2.f, TwinBarH, &SegBrush, Tint(AccentEdge), LayerId + 2);
		}
	}

	if (Hovered == INDEX_NONE && !bTwinBarHovered)
	{
		return LayerId + 2;
	}

	// Compact one-line tooltip under the hovered thing: dot, name, stage.
	const FSlateFontInfo Mono = FCoreStyle::GetDefaultFontStyle("Mono", 9);
	FString Name, Stage;
	FLinearColor Dot = Accent, StageColor = Muted;
	float AnchorX = 0.f;
	if (Hovered != INDEX_NONE)
	{
		const FTurboTwinLoadEntry& E = Entries[Hovered];
		Name = !E.Name.IsEmpty() ? E.Name
			: E.bSurface ? FString(TEXT("Landscape")) : FString::Printf(TEXT("asset %lld"), E.AssetId);
		Stage = ShortStage(E);
		Dot = E.Color;
		if (E.Stage == ETurboTwinLoadStage::Failed)
		{
			StageColor = BadText;
		}
		AnchorX = (SegmentRects[Hovered].Left + SegmentRects[Hovered].Right) * 0.5f;
	}
	else
	{
		Name = TEXT("Twins ready");
		Stage = FString::Printf(TEXT("%d of %d spawned, subscribed, visual settled"), TwinsReady, TwinsTotal);
		Dot = Accent;
		AnchorX = HoverLocal->X;
	}
	const float NameW = static_cast<float>(Measure->Measure(Name, Mono).X);
	const float StageW = static_cast<float>(Measure->Measure(Stage, Regular).X);
	const float TipW = 8.f + 8.f + 7.f + NameW + 8.f + StageW + 8.f;
	const float CenterX = FMath::Clamp(AnchorX, TipW * 0.5f, FMath::Max(PanelW - TipW * 0.5f, TipW * 0.5f));
	const float TipL = CenterX - TipW * 0.5f;
	const float TipT = PanelH + TipGap;
	const int32 TipLayer = LayerId + 3;
	Box(TipL, TipT, TipW, TipH, &PanelBrush, Tint(Srgb(11, 12, 14), 0.96f), TipLayer);
	Box(TipL + 8.f, TipT + (TipH - 8.f) * 0.5f, 8.f, 8.f, &SegBrush, Tint(Dot), TipLayer + 1);
	Text(TipL + 23.f, TipT + 4.f, Name, Mono, Tint(FLinearColor::White), TipLayer + 1);
	Text(TipL + 23.f + NameW + 8.f, TipT + 4.f, Stage, Regular, Tint(StageColor), TipLayer + 1);
	return TipLayer + 1;
}
