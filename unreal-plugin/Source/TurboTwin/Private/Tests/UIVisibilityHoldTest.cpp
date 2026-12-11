// Copyright 2026 Arvikasoft.

#include "UI/TurboTwinUIVisibilitySubsystem.h"
#include "Misc/AutomationTest.h"
#include "Widgets/SOverlay.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUIVisibilityHoldTest, "TurboTwin.UI.VisibilityHold",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FUIVisibilityHoldTest::RunTest(const FString& Parameters)
{
	// The subsystem touches no world in these paths, so a bare object is enough.
	UTurboTwinUIVisibilitySubsystem* Sub = NewObject<UTurboTwinUIVisibilitySubsystem>();
	// Showing restores each widget's own visibility, which for an SOverlay is
	// SelfHitTestInvisible rather than Visible.
	const TSharedPtr<SWidget> Hud = SNew(SOverlay);
	const EVisibility HudInitial = Hud->GetVisibility();
	Sub->RegisterViewportWidget(Hud);

	// The bootstrap menu holds the HUD on the project selector.
	Sub->SetUIHeld(true);
	TestTrue(TEXT("hold collapses the HUD"), Hud->GetVisibility() == EVisibility::Collapsed);
	TestTrue(TEXT("hold leaves the user's toggle alone"), Sub->IsUIVisible());

	// H on the project selector must not reveal the HUD under the menu.
	Sub->ToggleUIVisible();
	TestTrue(TEXT("toggle ignored while held"), Sub->IsUIVisible());
	TestTrue(TEXT("HUD stays collapsed under the hold"), Hud->GetVisibility() == EVisibility::Collapsed);

	// A widget registering under the hold is collapsed at once.
	const TSharedPtr<SWidget> Late = SNew(SOverlay);
	const EVisibility LateInitial = Late->GetVisibility();
	Sub->RegisterViewportWidget(Late);
	TestTrue(TEXT("late registration collapsed under the hold"), Late->GetVisibility() == EVisibility::Collapsed);

	// Ready: the hold releases and the HUD comes back.
	Sub->SetUIHeld(false);
	TestTrue(TEXT("release shows the HUD"), Hud->GetVisibility() == HudInitial);
	TestTrue(TEXT("release shows the late widget"), Late->GetVisibility() == LateInitial);

	// The user hides with H; a later hold and release keep it hidden.
	Sub->ToggleUIVisible();
	TestFalse(TEXT("toggle works once released"), Sub->IsUIVisible());
	Sub->SetUIHeld(true);
	Sub->SetUIHeld(false);
	TestFalse(TEXT("user hide survives a hold"), Sub->IsUIVisible());
	TestTrue(TEXT("HUD still collapsed after the hold"), Hud->GetVisibility() == EVisibility::Collapsed);

	Sub->ToggleUIVisible();
	TestTrue(TEXT("H shows again"), Hud->GetVisibility() == HudInitial);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
