// Copyright 2026 Arvikasoft.

#include "WorkOSAuthSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOrgSwitchFailureMessageTest, "TurboTwin.Auth.OrgSwitchFailureMessage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FOrgSwitchFailureMessageTest::RunTest(const FString& Parameters)
{
	const FString NotFound = UWorkOSAuthSubsystem::OrgSwitchFailureMessage(
		TEXT("Token refresh failed with status 400: {\"error\":\"organization_not_found\",\"error_description\":\"Organization not found.\"}"));
	TestTrue(TEXT("an org from another WorkOS environment is not called a membership problem"), !NotFound.Contains(TEXT("not a member")));
	TestTrue(TEXT("it names the sign-in service"), NotFound.Contains(TEXT("different sign-in service")));

	const FString Offline = UWorkOSAuthSubsystem::OrgSwitchFailureMessage(TEXT("HTTP request failed"));
	TestTrue(TEXT("no response is a network problem"), Offline.Contains(TEXT("Could not reach")));

	const FString Other = UWorkOSAuthSubsystem::OrgSwitchFailureMessage(
		TEXT("Token refresh failed with status 400: {\"error\":\"invalid_grant\"}"));
	TestTrue(TEXT("any other refusal keeps the membership message"), Other.Contains(TEXT("not a member")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
