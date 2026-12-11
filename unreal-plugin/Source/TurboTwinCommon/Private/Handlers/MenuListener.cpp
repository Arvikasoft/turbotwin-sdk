// Copyright 2026 Arvikasoft.


#include "Handlers/MenuListener.h"
#include "Framework/Application/SlateApplication.h"

bool UMenuListener::IsContextMenuVisible()
{
    return FSlateApplication::Get().AnyMenusVisible();
}
