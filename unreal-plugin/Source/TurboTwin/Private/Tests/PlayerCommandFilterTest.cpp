// Copyright 2026 Arvikasoft.

#include "STDBMultiplayerSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerCommandFilterTest, "TurboTwin.Multiplayer.PlayerCommandFilter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPlayerCommandFilterTest::RunTest(const FString& Parameters)
{
	constexpr uint64 Me = 5;
	constexpr uint64 Other = 6;
	constexpr uint64 Lobby = 1;
	constexpr uint64 Room = 7;
	constexpr uint64 Elsewhere = 9;
	constexpr uint64 None = 0;
	const TOptional<uint64> Untargeted;

	// The active session keeps working as before.
	TestTrue(TEXT("a command targeted at us in the active session runs"),
		USTDBMultiplayerSubsystem::AcceptsPlayerCommand(Lobby, Me, Me, Lobby, Room));
	TestTrue(TEXT("an untargeted command in the active session runs"),
		USTDBMultiplayerSubsystem::AcceptsPlayerCommand(Lobby, Untargeted, Me, Lobby, Room));

	// The chat room's agent answers from there.
	TestTrue(TEXT("a command targeted at us from the chat room runs"),
		USTDBMultiplayerSubsystem::AcceptsPlayerCommand(Room, Me, Me, Lobby, Room));
	TestTrue(TEXT("an untargeted command from the chat room runs (the module refuses sending one)"),
		USTDBMultiplayerSubsystem::AcceptsPlayerCommand(Room, Untargeted, Me, Lobby, Room));

	// Someone else's command, or a session we are in neither way, is dropped.
	TestFalse(TEXT("a command targeted at someone else is dropped"),
		USTDBMultiplayerSubsystem::AcceptsPlayerCommand(Room, Other, Me, Lobby, Room));
	TestFalse(TEXT("a command targeted at someone else in the active session is dropped"),
		USTDBMultiplayerSubsystem::AcceptsPlayerCommand(Lobby, Other, Me, Lobby, Room));
	TestFalse(TEXT("a command from another session is dropped"),
		USTDBMultiplayerSubsystem::AcceptsPlayerCommand(Elsewhere, Me, Me, Lobby, Room));
	TestFalse(TEXT("a room not joined yet matches no command"),
		USTDBMultiplayerSubsystem::AcceptsPlayerCommand(Elsewhere, Me, Me, Lobby, None));

	// Before our session is set, any session passes; the target rule still holds.
	TestTrue(TEXT("with no active session yet, any session passes"),
		USTDBMultiplayerSubsystem::AcceptsPlayerCommand(Elsewhere, Untargeted, Me, None, None));
	TestFalse(TEXT("with no active session yet, someone else's command is still dropped"),
		USTDBMultiplayerSubsystem::AcceptsPlayerCommand(Elsewhere, Other, Me, None, None));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
