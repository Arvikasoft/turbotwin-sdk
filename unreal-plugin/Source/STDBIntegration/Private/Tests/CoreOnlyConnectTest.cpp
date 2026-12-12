// Copyright 2026 Arvikasoft.

#include "STDBBackendSubsystem.h"
#include "STDBConnectionManager.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoreOnlyConnectTest, "TurboTwin.Multiplayer.CoreOnlyConnect",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCoreOnlyConnectTest::RunTest(const FString& Parameters)
{
	// A project with no Telemetry deployment is connected with Core and Multiplayer.
	FPendingModuleConnection Pending;
	Pending.bCoreConnected = true;
	Pending.bMultiplayerConnected = true;
	TestTrue(TEXT("a pending connect with Telemetry required waits for Telemetry"), !Pending.IsFullyConnected());
	Pending.bTelemetryRequired = false;
	TestTrue(TEXT("a pending connect without Telemetry completes on Core and Multiplayer"), Pending.IsFullyConnected());
	Pending.bMultiplayerConnected = false;
	TestTrue(TEXT("a pending connect without Telemetry still waits for Multiplayer"), !Pending.IsFullyConnected());

	FSTDBModuleHealthState Health;
	Health.bCoreConnected = true;
	Health.bMultiplayerConnected = true;
	TestTrue(TEXT("session health with Telemetry deployed waits for Telemetry"), !Health.IsFullyConnected());
	Health.bTelemetryConnected = true;
	TestTrue(TEXT("session health with all three modules is fully connected"), Health.IsFullyConnected());
	Health.bTelemetryConnected = false;
	Health.bTelemetryDeployed = false;
	TestTrue(TEXT("session health without Telemetry is fully connected on Core and Multiplayer"), Health.IsFullyConnected());
	Health.bCoreConnected = false;
	TestTrue(TEXT("session health without Telemetry still needs Core"), !Health.IsFullyConnected());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
