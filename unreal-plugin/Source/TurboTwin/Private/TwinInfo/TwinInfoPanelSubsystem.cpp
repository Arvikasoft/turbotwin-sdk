// Copyright 2026 Arvikasoft.

#include "TwinInfo/TwinInfoPanelSubsystem.h"

#include "Slate/STwinInfoPanel.h"
#include "TwinActor.h"
#include "TurboTwinSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Layout/Margin.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogTwinInfoPanel, Log, All);

namespace
{
	/** Tidy a double for display: whole numbers print without a decimal; otherwise
	 *  up to 3 dp with trailing zeros trimmed. Mirrors the web card's formatting. */
	FString FormatTwinInfoDouble(double D)
	{
		const double Rounded = FMath::RoundToDouble(D);
		if (FMath::IsNearlyEqual(D, Rounded))
		{
			return FString::Printf(TEXT("%lld"), static_cast<long long>(Rounded));
		}

		FString S = FString::Printf(TEXT("%.3f"), D);
		while (S.EndsWith(TEXT("0")))
		{
			S.LeftChopInline(1);
		}
		if (S.EndsWith(TEXT(".")))
		{
			S.LeftChopInline(1);
		}
		return S;
	}

	const TCHAR* EmDash() { return TEXT("—"); }
}

void UTwinInfoPanelSubsystem::Deinitialize()
{
	HideTwinInfo();
	Super::Deinitialize();
}

TArray<FString> UTwinInfoPanelSubsystem::GetShownTwinIds() const
{
	TArray<FString> Ids;
	Panels.GetKeys(Ids);
	return Ids;
}

void UTwinInfoPanelSubsystem::ShowTwinInfo(const FString& TwinId, const TArray<FString>& InPropertyNames, const TArray<FString>& InTelemetryNames, float DurationSeconds)
{
	// Clear semantics: an empty twin hides every panel. Both name lists empty means
	// "show every property and telemetry of the twin" (see bShowAll below).
	if (TwinId.IsEmpty())
	{
		HideTwinInfo();
		return;
	}

	// Resolve the twin actor via the engine-wide registry.
	ATwinActor* Actor = nullptr;
	if (UTurboTwinSubsystem* TTSub = GEngine ? GEngine->GetEngineSubsystem<UTurboTwinSubsystem>() : nullptr)
	{
		TTSub->GetTwinActorInSceneById(TwinId, Actor);
	}
	if (!Actor)
	{
		UE_LOG(LogTwinInfoPanel, Warning, TEXT("ShowTwinInfo: twin '%s' not found in scene"), *TwinId);
		HideTwinInfoFor(TwinId);
		return;
	}

	TSharedPtr<FTwinInfoPanelEntry>& PanelPtr = Panels.FindOrAdd(TwinId);
	if (!PanelPtr.IsValid())
	{
		PanelPtr = MakeShared<FTwinInfoPanelEntry>();
		PanelPtr->TwinId = TwinId;
	}
	FTwinInfoPanelEntry& Entry = *PanelPtr;

	// An external renderer (e.g. a host project's own DTDL+telemetry+sparkline
	// panel) owns the visuals when registered: hand off the twin + chosen rows and
	// let it draw/anchor, while this subsystem keeps owning the auto-hide duration.
	// The built-in STwinInfoPanel path below is the fallback for projects without one.
	if (OnShowTwinInfoRequested.IsBound())
	{
		Entry.Twin = Actor;
		Entry.PropertyNames = InPropertyNames;
		Entry.TelemetryNames = InTelemetryNames;
		OnShowTwinInfoRequested.Broadcast(TwinId, InPropertyNames, InTelemetryNames, DurationSeconds);
		ArmAutoHide(Entry, DurationSeconds);
		return;
	}

	// The twin's actor changed (respawned): drop the old bindings first.
	if (Entry.Twin.Get() != Actor)
	{
		UnbindTwin(Entry);
	}

	Entry.Twin = Actor;
	Entry.PropertyNames = InPropertyNames;
	Entry.TelemetryNames = InTelemetryNames;
	Entry.bShowAll = (InPropertyNames.Num() == 0 && InTelemetryNames.Num() == 0);
	Entry.PropertyValues.Reset();
	Entry.TelemetryValues.Reset();

	// Live updates: subscribe the twin and bind our handlers (once per twin). The
	// handlers find the panel by twin id, so a panel torn down in between is a no-op.
	Actor->SubscribeToTwinUpdates();
	if (!Entry.PropertyHandle.IsValid())
	{
		Entry.PropertyHandle = Actor->OnPropertyUpdated.AddWeakLambda(this, [this, TwinId](const FString& Name, const FString& Value)
		{
			const TSharedPtr<FTwinInfoPanelEntry>* Found = Panels.Find(TwinId);
			if (Found && Found->IsValid() && ((*Found)->bShowAll || (*Found)->PropertyNames.Contains(Name)))
			{
				(*Found)->PropertyValues.Add(Name, Value);
				RebuildPanelContent(**Found);
			}
		});
	}
	if (!Entry.TelemetryHandle.IsValid())
	{
		Entry.TelemetryHandle = Actor->OnTelemetryUpdated.AddWeakLambda(this, [this, TwinId](const FString& Name, double Value, const FSpacetimeDBTimestamp& /*EventTime*/)
		{
			const TSharedPtr<FTwinInfoPanelEntry>* Found = Panels.Find(TwinId);
			if (Found && Found->IsValid() && ((*Found)->bShowAll || (*Found)->TelemetryNames.Contains(Name)))
			{
				(*Found)->TelemetryValues.Add(Name, FormatTwinInfoDouble(Value));
				RebuildPanelContent(**Found);
			}
		});
	}

	SeedPropertyValues(Entry);

	// Build this twin's floating host + panel on first use and add it to the viewport.
	if (!Entry.Host.IsValid())
	{
		UWorld* World = GetWorld();
		UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
		if (!Viewport)
		{
			// No game viewport (pure editor) — nowhere to draw.
			return;
		}

		const TWeakObjectPtr<ATwinActor> WeakTwin = Actor;
		SAssignNew(Entry.Host, SConstraintCanvas)
		+ SConstraintCanvas::Slot()
		.Anchors(FAnchors(0.0f, 0.0f))
		.Alignment(FVector2D(0.5f, 1.0f)) // pivot bottom-centre so the panel floats above the point
		.AutoSize(true)
		.Offset(MakeAttributeLambda([this, WeakTwin]() -> FMargin
		{
			FVector2D Pos;
			if (ComputePanelScreenPos(WeakTwin.Get(), Pos))
			{
				return FMargin(Pos.X, Pos.Y, 0.0f, 0.0f);
			}
			// Off-screen / behind camera: park it far outside the viewport.
			return FMargin(-10000.0f, -10000.0f, 0.0f, 0.0f);
		}))
		[
			SAssignNew(Entry.Panel, STwinInfoPanel)
		];

		Viewport->AddViewportWidgetContent(Entry.Host.ToSharedRef(), 100);
	}

	RebuildPanelContent(Entry);

	ArmAutoHide(Entry, DurationSeconds);
}

void UTwinInfoPanelSubsystem::ArmAutoHide(FTwinInfoPanelEntry& Entry, float DurationSeconds)
{
	// Auto-hide this panel after the command's duration. 0 / negative keeps it up
	// indefinitely (until HideTwinInfoFor / HideTwinInfo). Re-arming replaces any
	// prior timer so a refresh resets the countdown.
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(Entry.AutoHideTimer);
		if (DurationSeconds > 0.0f)
		{
			const FString TwinId = Entry.TwinId;
			World->GetTimerManager().SetTimer(
				Entry.AutoHideTimer,
				FTimerDelegate::CreateWeakLambda(this, [this, TwinId]() { HideTwinInfoFor(TwinId); }),
				DurationSeconds,
				/*bLoop*/ false);
		}
	}
}

void UTwinInfoPanelSubsystem::HideTwinInfo()
{
	for (TPair<FString, TSharedPtr<FTwinInfoPanelEntry>>& Pair : Panels)
	{
		if (Pair.Value.IsValid())
		{
			TearDown(*Pair.Value);
		}
	}
	Panels.Reset();

	// Let an external renderer tear down its panels (no-op if none is bound).
	OnHideTwinInfoRequested.Broadcast();
}

void UTwinInfoPanelSubsystem::HideTwinInfoFor(const FString& TwinId)
{
	TSharedPtr<FTwinInfoPanelEntry> Entry;
	if (!Panels.RemoveAndCopyValue(TwinId, Entry))
	{
		return;
	}
	if (Entry.IsValid())
	{
		TearDown(*Entry);
	}

	if (OnHideTwinInfoForTwinRequested.IsBound())
	{
		OnHideTwinInfoForTwinRequested.Broadcast(TwinId);
	}
	else if (Panels.Num() == 0)
	{
		// A renderer that keeps one panel and only hears "hide all": its panel is
		// this one, so the last panel going is its hide.
		OnHideTwinInfoRequested.Broadcast();
	}
}

void UTwinInfoPanelSubsystem::TearDown(FTwinInfoPanelEntry& Entry)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(Entry.AutoHideTimer);
	}

	UnbindTwin(Entry);

	if (Entry.Host.IsValid())
	{
		UWorld* World = GetWorld();
		UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
		if (!Viewport && GEngine)
		{
			Viewport = GEngine->GameViewport;
		}
		if (Viewport)
		{
			Viewport->RemoveViewportWidgetContent(Entry.Host.ToSharedRef());
		}
	}

	Entry.Panel.Reset();
	Entry.Host.Reset();
	Entry.PropertyValues.Reset();
	Entry.TelemetryValues.Reset();
}

void UTwinInfoPanelSubsystem::UnbindTwin(FTwinInfoPanelEntry& Entry)
{
	if (ATwinActor* Actor = Entry.Twin.Get())
	{
		if (Entry.PropertyHandle.IsValid())
		{
			Actor->OnPropertyUpdated.Remove(Entry.PropertyHandle);
		}
		if (Entry.TelemetryHandle.IsValid())
		{
			Actor->OnTelemetryUpdated.Remove(Entry.TelemetryHandle);
		}
	}
	Entry.PropertyHandle.Reset();
	Entry.TelemetryHandle.Reset();
	Entry.Twin.Reset();
}

void UTwinInfoPanelSubsystem::SeedPropertyValues(FTwinInfoPanelEntry& Entry)
{
	ATwinActor* Actor = Entry.Twin.Get();
	if (!Actor)
	{
		return;
	}

	bool bOk = false;
	const FSTDBTypeHolder Props = Actor->GetProperties(bOk);
	if (!bOk)
	{
		return;
	}

	auto Want = [&Entry](const FString& N) { return Entry.bShowAll || Entry.PropertyNames.Contains(N); };
	TMap<FString, FString>& Values = Entry.PropertyValues;

	for (const FSTDBStringProperty& P : Props.GetStringProperties())
	{
		if (Want(P.Name)) { Values.Add(P.Name, P.Data.Value); }
	}
	for (const FSTDBDoubleProperty& P : Props.GetDoubleProperties())
	{
		if (Want(P.Name)) { Values.Add(P.Name, FormatTwinInfoDouble(P.Data.Value)); }
	}
	for (const FSTDBFloatProperty& P : Props.GetFloatProperties())
	{
		if (Want(P.Name)) { Values.Add(P.Name, FormatTwinInfoDouble(static_cast<double>(P.Data.Value))); }
	}
	for (const FSTDBIntegerProperty& P : Props.GetIntegerProperties())
	{
		if (Want(P.Name)) { Values.Add(P.Name, FString::Printf(TEXT("%d"), P.Data.Value)); }
	}
	for (const FSTDBLongProperty& P : Props.GetLongProperties())
	{
		if (Want(P.Name)) { Values.Add(P.Name, FString::Printf(TEXT("%lld"), static_cast<long long>(P.Data.Value))); }
	}
	for (const FSTDBShortProperty& P : Props.GetShortProperties())
	{
		if (Want(P.Name)) { Values.Add(P.Name, FString::Printf(TEXT("%d"), static_cast<int32>(P.Data.Value))); }
	}
	for (const FSTDBBoolProperty& P : Props.GetBoolProperties())
	{
		if (Want(P.Name)) { Values.Add(P.Name, P.Data.Value ? TEXT("true") : TEXT("false")); }
	}
}

void UTwinInfoPanelSubsystem::RebuildPanelContent(FTwinInfoPanelEntry& Entry)
{
	if (!Entry.Panel.IsValid())
	{
		return;
	}

	// Show-all mode has no authored order: list whatever values have arrived,
	// sorted by name. Telemetry rows in that mode appear as streams tick.
	TArray<FString> PropNamesToShow = Entry.PropertyNames;
	TArray<FString> TeleNamesToShow = Entry.TelemetryNames;
	if (Entry.bShowAll)
	{
		Entry.PropertyValues.GetKeys(PropNamesToShow);
		PropNamesToShow.Sort();
		Entry.TelemetryValues.GetKeys(TeleNamesToShow);
		TeleNamesToShow.Sort();
	}

	TArray<STwinInfoPanel::FRow> PropRows;
	PropRows.Reserve(PropNamesToShow.Num());
	for (const FString& Name : PropNamesToShow)
	{
		const FString* Found = Entry.PropertyValues.Find(Name);
		STwinInfoPanel::FRow Row;
		Row.Label = FText::FromString(Name);
		Row.bPresent = (Found != nullptr);
		Row.Value = FText::FromString(Found ? *Found : EmDash());
		PropRows.Add(MoveTemp(Row));
	}

	TArray<STwinInfoPanel::FRow> TeleRows;
	TeleRows.Reserve(TeleNamesToShow.Num());
	for (const FString& Name : TeleNamesToShow)
	{
		const FString* Found = Entry.TelemetryValues.Find(Name);
		STwinInfoPanel::FRow Row;
		Row.Label = FText::FromString(Name);
		Row.bPresent = (Found != nullptr);
		Row.Value = FText::FromString(Found ? *Found : EmDash());
		TeleRows.Add(MoveTemp(Row));
	}

	Entry.Panel->SetContent(FText::FromString(Entry.TwinId), PropRows, TeleRows);
}

bool UTwinInfoPanelSubsystem::ComputePanelScreenPos(const ATwinActor* Actor, FVector2D& OutPos) const
{
	UWorld* World = GetWorld();
	if (!Actor || !World)
	{
		return false;
	}

	APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
	if (!PC)
	{
		return false;
	}

	FVector2D ScreenPos = FVector2D::ZeroVector;
	const FVector WorldPos = Actor->GetMarkerWorldLocation();
	if (!PC->ProjectWorldLocationToScreen(WorldPos, ScreenPos, /*bPlayerViewportRelative*/ true))
	{
		return false; // behind the camera / not on screen
	}

	// ScreenPos is in pixels; the viewport overlay works in DPI-scaled slate units.
	const float DPIScale = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(World), 0.01f);
	OutPos = FVector2D(ScreenPos.X / DPIScale, ScreenPos.Y / DPIScale - 12.0f);
	return true;
}
