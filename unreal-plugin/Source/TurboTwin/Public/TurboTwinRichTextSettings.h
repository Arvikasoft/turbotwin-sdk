// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/SoftObjectPath.h"
#include "TurboTwinRichTextSettings.generated.h"

class UDataTable;

/**
 * Plugin-level references to the rich-text style DataTables used by TurboTwin list widgets.
 * The *Path properties are config-driven (editable via Project Settings, defaulted in the
 * plugin's Config/Game.ini; a plugin file named DefaultGame.ini is never read). PostInitProperties resolves each path into the matching
 * hard TObjectPtr UPROPERTY so the CDO holds a live reference — this is what pins the
 * DataTables (and their transitive font assets) into the cook for packaged builds.
 */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="TurboTwin Rich Text"))
class TURBOTWIN_API UTurboTwinRichTextSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Style set used by search-highlight rich text in Twins / Models / Workspace lists. Must contain a row named "H". */
	UPROPERTY(Config, EditAnywhere, Category="Rich Text", meta=(AllowedClasses="/Script/Engine.DataTable"))
	FSoftObjectPath SearchTextStylePath;

	/** Style set used by the JSON viewer. */
	UPROPERTY(Config, EditAnywhere, Category="Rich Text", meta=(AllowedClasses="/Script/Engine.DataTable"))
	FSoftObjectPath JsonSyntaxPath;

	/** Resolved hard reference — pins the asset for the cooker. Populated in PostInitProperties from SearchTextStylePath. */
	UPROPERTY()
	TObjectPtr<UDataTable> SearchTextStyle;

	UPROPERTY()
	TObjectPtr<UDataTable> JsonSyntax;

	virtual void PostInitProperties() override;
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
};
