// Copyright 2026 Arvikasoft.

#include "GeoreferencingHelper.h"
#include "Interfaces/IPluginManager.h"

namespace GeoreferencingHelper
{
	bool IsCesiumEnabled = false;
}

void FGeoreferencingHelperModule::StartupModule()
{
#if CESIUM_INSTALLED || CESIUM_PRESENT
	// Compile-time gate already passed (Cesium was present when UBT ran).
	// Now check whether it's actually enabled in this run's .uproject —
	// Optional plugins can be installed-but-disabled.
	if (TSharedPtr<IPlugin> CesiumPlugin = IPluginManager::Get().FindPlugin("CesiumForUnreal"))
	{
		GeoreferencingHelper::IsCesiumEnabled = CesiumPlugin->IsEnabled();
	}
#endif
}

void FGeoreferencingHelperModule::ShutdownModule()
{
}

IMPLEMENT_MODULE(FGeoreferencingHelperModule, GeoreferencingHelper)
