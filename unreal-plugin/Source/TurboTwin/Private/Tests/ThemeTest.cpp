// Copyright 2026 Arvikasoft.

#include "UI/Styles/TurboTwinThemeLibrary.h"
#include "UI/Widgets/TurboTwinHudTriggerButtonWidget.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FThemeTest, "TurboTwin.UI.Theme",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FThemeTest::RunTest(const FString& Parameters)
{
	UTurboTwinThemeLibrary::ResetTheme();

	// The defaults are the web console's tokens (webclient/src/theme/tokens.ts).
	const FTurboTwinTheme Default = UTurboTwinThemeLibrary::GetTheme();
	TestEqual(TEXT("primary is the console's orange #e07012"), Default.PrimaryMain.ToFColor(true), FColor(0xe0, 0x70, 0x12));
	TestEqual(TEXT("panels are #161616"), Default.BgPaper.ToFColor(true), FColor(0x16, 0x16, 0x16));
	TestEqual(TEXT("the second accent is teal #14b8a6"), Default.SecondaryMain.ToFColor(true), FColor(0x14, 0xb8, 0xa6));
	TestEqual(TEXT("warning is amber #f59e0b"), Default.StatusWarning.ToFColor(true), FColor(0xf5, 0x9e, 0x0b));
	TestEqual(TEXT("error is red #ef4444"), Default.StatusError.ToFColor(true), FColor(0xef, 0x44, 0x44));

	// A project sets its theme once; a widget built afterwards takes it.
	FTurboTwinTheme Project;
	Project.PrimaryMain = FLinearColor(FColor(0x11, 0x22, 0x33));
	UTurboTwinThemeLibrary::SetTheme(Project);
	TestEqual(TEXT("GetTheme returns the project's theme"), UTurboTwinThemeLibrary::GetTheme().PrimaryMain, Project.PrimaryMain);

	UTurboTwinHudTriggerButtonWidget* Plain = NewObject<UTurboTwinHudTriggerButtonWidget>();
	Plain->TakeWidget();
	TestEqual(TEXT("a widget with no theme of its own takes the project's"), Plain->Theme.PrimaryMain, Project.PrimaryMain);

	// A widget given a theme with SetTheme keeps it (a project that themes its widgets one by one).
	FTurboTwinTheme Own;
	Own.PrimaryMain = FLinearColor(FColor(0x44, 0x55, 0x66));
	UTurboTwinHudTriggerButtonWidget* Themed = NewObject<UTurboTwinHudTriggerButtonWidget>();
	Themed->SetTheme(Own);
	Themed->TakeWidget();
	TestEqual(TEXT("a widget's own theme wins over the project's"), Themed->Theme.PrimaryMain, Own.PrimaryMain);

	UTurboTwinThemeLibrary::ResetTheme();
	TestEqual(TEXT("ResetTheme restores the defaults"), UTurboTwinThemeLibrary::GetTheme().PrimaryMain, Default.PrimaryMain);
	return true;
}

#endif
