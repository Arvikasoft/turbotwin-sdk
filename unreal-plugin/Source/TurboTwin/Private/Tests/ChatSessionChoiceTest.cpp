// Copyright 2026 Arvikasoft.

#include "STDBMultiplayerSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChatSessionChoiceTest, "TurboTwin.Multiplayer.ChatSessionChoice",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FChatSessionChoiceTest::RunTest(const FString& Parameters)
{
	constexpr uint64 Lobby = 1;
	constexpr uint64 Room = 7;
	constexpr uint64 Onboarding = 9;
	constexpr uint64 None = 0;
	const TOptional<ETmpSessionTypeType> Unknown;

	// The lobby is every org member's room: a project's chat never falls back to it.
	TestEqual(TEXT("in the lobby, chat shows the project's room"),
		USTDBMultiplayerSubsystem::PickChatSessionId(Lobby, Lobby, ETmpSessionTypeType::Default, Room), Room);
	TestEqual(TEXT("a room not joined yet shows nothing, not the lobby"),
		USTDBMultiplayerSubsystem::PickChatSessionId(Lobby, Lobby, ETmpSessionTypeType::Default, None), None);
	TestEqual(TEXT("the lobby whose row has not arrived still counts as the lobby"),
		USTDBMultiplayerSubsystem::PickChatSessionId(Lobby, Lobby, Unknown, Room), Room);
	TestEqual(TEXT("no active session shows the room"),
		USTDBMultiplayerSubsystem::PickChatSessionId(None, Lobby, Unknown, Room), Room);

	// A session with its own chat keeps it, also when it was cached as the default.
	TestEqual(TEXT("an onboarding session shows its own chat"),
		USTDBMultiplayerSubsystem::PickChatSessionId(Onboarding, Lobby, ETmpSessionTypeType::Onboarding, Room), Onboarding);
	TestEqual(TEXT("an onboarding session cached as the default shows its own chat"),
		USTDBMultiplayerSubsystem::PickChatSessionId(Onboarding, Onboarding, ETmpSessionTypeType::Onboarding, Room), Onboarding);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
