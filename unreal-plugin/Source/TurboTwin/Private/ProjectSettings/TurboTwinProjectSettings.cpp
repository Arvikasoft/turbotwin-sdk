// Copyright 2026 Arvikasoft.

#include "ProjectSettings/TurboTwinProjectSettings.h"

#include "TurboTwinConfigOverrides.h"
#include "Misc/CommandLine.h"

UTurboTwinProjectSettings::UTurboTwinProjectSettings()
	// The server, organization and project have no built-in default: they come from the
	// connection profile of the project (or the launch arguments). A made-up default would
	// send a new project to a server and an organization that are not its own.
	: LocalServerURL(TEXT("http://localhost"))
{
}

UTurboTwinProjectSettings* UTurboTwinProjectSettings::Get()
{
	UTurboTwinProjectSettings* Settings = GetMutableDefault<UTurboTwinProjectSettings>();

	// Sync CDO with the effective values from TurboTwinConfig:: (cmdline > ini > fallback) once
	// per process, so consumers reading via Settings->DefaultOrganizationName etc. see overrides
	// passed by the launcher via per-app launch_args.
	static bool bOverridesApplied = false;
	if (!bOverridesApplied)
	{
		bOverridesApplied = true;
		Settings->DefaultOrganizationName = TurboTwinConfig::GetOrganizationName();
		const FString ProjectOverride = TurboTwinConfig::GetProjectName();
#if WITH_EDITOR
		if (!ProjectOverride.IsEmpty())
		{
			Settings->DefaultProjectName = ProjectOverride;
		}
#else
		// Packaged: the cmdline is the only project source (GetProjectName() skips the
		// ini there). Assign unconditionally so the baked ini value cannot resurface
		// through CDO fallback readers after the user picked a project in the selector;
		// empty means "no default", which those readers treat as "current connection".
		Settings->DefaultProjectName = ProjectOverride;
#endif
		const FString WorkOSOverride = TurboTwinConfig::GetWorkOSOrganizationId();
		if (!WorkOSOverride.IsEmpty())
		{
			Settings->WorkOSOrganizationId = WorkOSOverride;
		}
		const FString ServerOverride = TurboTwinConfig::GetServerURL();
		if (!ServerOverride.IsEmpty())
		{
			Settings->DefaultServerURL = ServerOverride;
		}
		// Unconditional: the CDO mirrors what WorkOSAuthSubsystem reads (empty = ask the instance).
		Settings->WorkOSClientId = TurboTwinConfig::GetWorkOSClientId();
		Settings->InstanceURL = TurboTwinConfig::GetInstanceURL();

		UE_LOG(LogTemp, Log,
			TEXT("[TurboTwin] Connection settings resolved: Org=%s Project=%s WorkOSOrgId=%s WorkOSClientId=%s Instance=%s Server=%s (raw cmdline: %s)"),
			*Settings->DefaultOrganizationName,
			*Settings->DefaultProjectName,
			*Settings->WorkOSOrganizationId,
			*Settings->WorkOSClientId,
			*Settings->InstanceURL,
			*Settings->DefaultServerURL,
			FCommandLine::Get());
	}

	return Settings;
}
