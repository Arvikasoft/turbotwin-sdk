// Copyright 2026 Arvikasoft.

#include "UI/Styles/TurboTwinThemeLibrary.h"

namespace TurboTwinThemeLibrary
{
	FTurboTwinTheme& Current()
	{
		static FTurboTwinTheme Theme;
		return Theme;
	}
}

const FTurboTwinTheme& UTurboTwinThemeLibrary::Get()
{
	return TurboTwinThemeLibrary::Current();
}

FTurboTwinTheme UTurboTwinThemeLibrary::GetTheme()
{
	return TurboTwinThemeLibrary::Current();
}

void UTurboTwinThemeLibrary::SetTheme(const FTurboTwinTheme& InTheme)
{
	TurboTwinThemeLibrary::Current() = InTheme;
}

void UTurboTwinThemeLibrary::ResetTheme()
{
	TurboTwinThemeLibrary::Current() = FTurboTwinTheme();
}

void UTurboTwinThemeLibrary::Resolve(FTurboTwinTheme& InOutTheme, bool bWidgetHasOwnTheme)
{
	if (!bWidgetHasOwnTheme)
	{
		InOutTheme = TurboTwinThemeLibrary::Current();
	}
}
