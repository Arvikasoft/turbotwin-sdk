// Copyright 2026 Arvikasoft.

#include "UI/TurboTwinUIVisibilitySubsystem.h"
#include "Blueprint/UserWidget.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Widgets/SWidget.h"
#include "HAL/IConsoleManager.h"

void UTurboTwinUIVisibilitySubsystem::RegisterViewportWidget(TSharedPtr<SWidget> Container)
{
	if (!Container.IsValid())
	{
		return;
	}

	// Skip duplicates by pointer identity.
	for (const FRegisteredSlate& Existing : RegisteredSlate)
	{
		if (Existing.Widget.Pin() == Container)
		{
			return;
		}
	}

	FRegisteredSlate Entry;
	Entry.Widget = Container;
	Entry.VisibilityBeforeHide = Container->GetVisibility();
	RegisteredSlate.Add(MoveTemp(Entry));

	// If UI is currently hidden when a new widget registers, hide it immediately
	// so newly-spawned widgets don't pop in mid-recording.
	if (bHiddenApplied)
	{
		Container->SetVisibility(EVisibility::Collapsed);
	}
}

void UTurboTwinUIVisibilitySubsystem::UnregisterViewportWidget(TSharedPtr<SWidget> Container)
{
	if (!Container.IsValid())
	{
		return;
	}

	RegisteredSlate.RemoveAll([&](const FRegisteredSlate& Entry)
	{
		return Entry.Widget.Pin() == Container;
	});
}

void UTurboTwinUIVisibilitySubsystem::RegisterUserWidget(UUserWidget* Widget)
{
	if (!Widget)
	{
		return;
	}

	for (const FRegisteredUMG& Existing : RegisteredUMG)
	{
		if (Existing.Widget.Get() == Widget)
		{
			return;
		}
	}

	FRegisteredUMG Entry;
	Entry.Widget = Widget;
	Entry.VisibilityBeforeHide = Widget->GetVisibility();
	RegisteredUMG.Add(MoveTemp(Entry));

	if (bHiddenApplied)
	{
		Widget->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UTurboTwinUIVisibilitySubsystem::UnregisterUserWidget(UUserWidget* Widget)
{
	if (!Widget)
	{
		return;
	}

	RegisteredUMG.RemoveAll([&](const FRegisteredUMG& Entry)
	{
		return Entry.Widget.Get() == Widget;
	});
}

void UTurboTwinUIVisibilitySubsystem::SetUIVisible(bool bVisible)
{
	if (bUIVisible == bVisible)
	{
		return;
	}
	bUIVisible = bVisible;
	ApplyShown();
	OnUIVisibilityChanged.Broadcast(bUIVisible);
}

void UTurboTwinUIVisibilitySubsystem::ToggleUIVisible()
{
	if (bUIHeld)
	{
		UE_LOG(LogTemp, Log, TEXT("TurboTwinUIVisibility: UI is held hidden, toggle ignored"));
		return;
	}
	SetUIVisible(!bUIVisible);
}

void UTurboTwinUIVisibilitySubsystem::SetUIHeld(bool bHeld)
{
	if (bUIHeld == bHeld)
	{
		return;
	}
	bUIHeld = bHeld;
	ApplyShown();
}

void UTurboTwinUIVisibilitySubsystem::ApplyShown()
{
	const bool bVisible = IsUIShown();
	if (bHiddenApplied == !bVisible)
	{
		return;
	}
	bHiddenApplied = !bVisible;

	for (int32 i = RegisteredSlate.Num() - 1; i >= 0; --i)
	{
		TSharedPtr<SWidget> Pinned = RegisteredSlate[i].Widget.Pin();
		if (!Pinned.IsValid())
		{
			RegisteredSlate.RemoveAt(i);
			continue;
		}

		if (!bVisible)
		{
			RegisteredSlate[i].VisibilityBeforeHide = Pinned->GetVisibility();
			Pinned->SetVisibility(EVisibility::Collapsed);
		}
		else
		{
			Pinned->SetVisibility(RegisteredSlate[i].VisibilityBeforeHide);
		}
	}

	for (int32 i = RegisteredUMG.Num() - 1; i >= 0; --i)
	{
		UUserWidget* W = RegisteredUMG[i].Widget.Get();
		if (!W)
		{
			RegisteredUMG.RemoveAt(i);
			continue;
		}

		if (!bVisible)
		{
			RegisteredUMG[i].VisibilityBeforeHide = W->GetVisibility();
			W->SetVisibility(ESlateVisibility::Collapsed);
		}
		else
		{
			W->SetVisibility(RegisteredUMG[i].VisibilityBeforeHide);
		}
	}
}

void UTurboTwinUIVisibilitySubsystem::ReapplyHide()
{
	if (!bHiddenApplied)
	{
		return;
	}
	for (FRegisteredSlate& Entry : RegisteredSlate)
	{
		const TSharedPtr<SWidget> Pinned = Entry.Widget.Pin();
		if (Pinned.IsValid() && Pinned->GetVisibility() != EVisibility::Collapsed)
		{
			Entry.VisibilityBeforeHide = Pinned->GetVisibility();
			Pinned->SetVisibility(EVisibility::Collapsed);
		}
	}
	for (FRegisteredUMG& Entry : RegisteredUMG)
	{
		UUserWidget* W = Entry.Widget.Get();
		if (W && W->GetVisibility() != ESlateVisibility::Collapsed)
		{
			Entry.VisibilityBeforeHide = W->GetVisibility();
			W->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

namespace
{
	static FAutoConsoleCommand GToggleUICmd(
		TEXT("TurboTwin.ToggleUI"),
		TEXT("Toggle visibility of all registered TurboTwin viewport UI."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			if (!GEngine)
			{
				return;
			}
			UWorld* World = GEngine->GetCurrentPlayWorld();
			if (!World)
			{
				return;
			}
			if (auto* Sub = World->GetSubsystem<UTurboTwinUIVisibilitySubsystem>())
			{
				Sub->ToggleUIVisible();
			}
		}));
}
