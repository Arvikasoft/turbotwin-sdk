// Copyright 2026 Arvikasoft.

#include "TurboTwinRichTextSettings.h"
#include "Engine/DataTable.h"

void UTurboTwinRichTextSettings::PostInitProperties()
{
	Super::PostInitProperties();

	if (!SearchTextStyle && SearchTextStylePath.IsValid())
	{
		SearchTextStyle = Cast<UDataTable>(SearchTextStylePath.TryLoad());
	}
	if (!JsonSyntax && JsonSyntaxPath.IsValid())
	{
		JsonSyntax = Cast<UDataTable>(JsonSyntaxPath.TryLoad());
	}
}
