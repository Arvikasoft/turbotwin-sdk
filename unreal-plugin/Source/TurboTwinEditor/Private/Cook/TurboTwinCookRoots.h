// Copyright 2026 Arvikasoft.

#pragma once

/**
 * Adds engine content that the runtime loaders reach only by path (so the cooker never sees a
 * reference) to every cook of a project with this plugin. Table in TurboTwinCookRoots.cpp.
 */
namespace TurboTwinCookRoots
{
	/** Hook the cook. Called from FTurboTwinEditorModule::StartupModule. */
	void Register();

	/** Unhook it. Called from FTurboTwinEditorModule::ShutdownModule. */
	void Unregister();
}
