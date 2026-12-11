// Copyright 2026 Arvikasoft.


#include "UI/UiUtilities.h"

UiUtilities::UiUtilities()
{
}

UiUtilities::~UiUtilities()
{
}

EVisibility UiUtilities::GetVisibilityFromBoolean(bool Visible)
{
	return Visible ? EVisibility::Visible : EVisibility::Collapsed;
}

