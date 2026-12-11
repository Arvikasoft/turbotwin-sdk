// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "UI/Styles/TurboTwinTheme.h"
#include "TurboTwinThemeLibrary.generated.h"

/**
 * The one theme of the TurboTwin viewport UI.
 *
 * Every plugin viewport widget reads its colors from here when it builds. A project sets its
 * theme once, before the HUD is created (for example in its game mode's BeginPlay or its game
 * instance's Init), instead of calling SetTheme on each widget. A widget that was given a
 * theme with its own SetTheme keeps that one.
 */
UCLASS()
class TURBOTWIN_API UTurboTwinThemeLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** The current theme: the web console's colors unless a project set its own. */
	UFUNCTION(BlueprintPure, Category = "TurboTwin|Theme")
	static FTurboTwinTheme GetTheme();

	/** Replaces the theme. Widgets built after this call use it. */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Theme")
	static void SetTheme(const FTurboTwinTheme& InTheme);

	/** Back to the default theme (the web console's colors). */
	UFUNCTION(BlueprintCallable, Category = "TurboTwin|Theme")
	static void ResetTheme();

	/** The current theme without a copy, for C++ code that reads it often (a Slate attribute). */
	static const FTurboTwinTheme& Get();

	/** For a widget that holds a theme: takes the current one unless the widget was given its own. */
	static void Resolve(FTurboTwinTheme& InOutTheme, bool bWidgetHasOwnTheme);
};
