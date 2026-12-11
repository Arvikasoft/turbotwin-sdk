// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

/**
 * How the HUD offers bug reporting without linking the module that does it.
 *
 * The TurboTwinBugReport module (in-house builds only) binds Open while its game instance
 * subsystem lives and fires OnClosed when the form closes. In a build without that module
 * Open stays unbound and the HUD shows no Report Bug trigger.
 */
struct TURBOTWIN_API FTurboTwinBugReportHook
{
	/** Opens the bug-report form. Unbound when the build has no bug reporting. */
	static FSimpleDelegate Open;

	/** Fired when the bug-report form closes. */
	static FSimpleMulticastDelegate OnClosed;
};
