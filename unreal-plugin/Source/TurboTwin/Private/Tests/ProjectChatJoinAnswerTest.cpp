// Copyright 2026 Arvikasoft.

#include "STDBMultiplayerSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectChatJoinAnswerTest, "TurboTwin.Multiplayer.ProjectChatJoinAnswer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FProjectChatJoinAnswerTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("the answer for the project the join asked for is kept"),
		USTDBMultiplayerSubsystem::IsJoinAnswerForProject(TEXT("project:4"), 4));

	// The user switched from project 3 to 4 inside one round trip: 3's late answer
	// must not become 4's chat room.
	TestFalse(TEXT("a late answer for the previous project is dropped"),
		USTDBMultiplayerSubsystem::IsJoinAnswerForProject(TEXT("project:3"), 4));
	TestFalse(TEXT("a room whose id only starts with the project's id is dropped"),
		USTDBMultiplayerSubsystem::IsJoinAnswerForProject(TEXT("project:12"), 1));
	TestFalse(TEXT("with no join pending, every answer is dropped"),
		USTDBMultiplayerSubsystem::IsJoinAnswerForProject(TEXT("project:4"), 0));
	TestFalse(TEXT("an empty room key is dropped"),
		USTDBMultiplayerSubsystem::IsJoinAnswerForProject(FString(), 4));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
