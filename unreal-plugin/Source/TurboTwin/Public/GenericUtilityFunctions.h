// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/UserWidget.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Templates/SubclassOf.h"


#include "GenericUtilityFunctions.generated.h"

/**
 * 
 */
UCLASS()
class TURBOTWIN_API UGenericUtilityFunctions : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

	//General @Todo
	//@Todo - Move this file under folder category

private:
	static int32 CountLeadingSpaces(const FString& Line);
	static FString ReplaceStringBeforeColon(const FString& Input);
	static FString ReplaceStringAfterColon(const FString& Input);
	static FString ReplaceStringsAroundColon(const FString& Input);

public:

	/**
	 * Retrieves the editor or game world, depending on the runtime context.
	 * @param ContextObject - A UObject that provides a potential world context (e.g., a subsystem or actor).
	 * @return UWorld* - The active world context. Returns the editor world if running in the editor,
	 *         or the game world during runtime. Returns nullptr if no valid world is found.
	 */
	UFUNCTION(BlueprintCallable, Category = "World Helpers")
	static UWorld* GetEditorOrGameWorld(const UObject* ContextObject);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Utility")
	static FText FormatJson(const FString& InputText);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Utility")
	static FText FormatSearchTermRichText(const FString& OriginalText, const FString& SearchTerm);

	UFUNCTION(BlueprintCallable, Category = "Utility")
	static bool RemoveTopLevelWidget(UObject* WorldContextObject, TSubclassOf<UUserWidget> WidgetClass);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Utility")
	bool IsPrecededOrSucceededByAlnum(const FString& SourceString, const FString& SubString);


	/**
	* Spawns a widget as a context menu
	*
	* This function is useful for spawning context menus through Blueprints.
	*
	* @param Widget The UMG widget that needs to be spawned as context menu.
	* @param Parent The UMG widget that is the parent widget of the context menu.
	* @param Position The position where the context menu should be spawned.
	*/
	UFUNCTION(BlueprintCallable, Category = "Utility")
	static void SpawnWidgetContextMenu(UUserWidget* Widget, UUserWidget* Parent, FVector2D Position);


	/**
	* Closes all open context menus
	*
	* This function is useful for closing context menus through Blueprints.
	*/
	UFUNCTION(BlueprintCallable, Category = "Utility")
	static void CloseWidgetContextMenu();

	/**
	* Validates a text string against a specified regular expression pattern.
	*
	* @param RegexPattern The regular expression pattern to validate against.
	* @param TextToValidate The text string that needs to be validated.
	* @param NonMatchingText Outputs the portion of TextToValidate that does not match the RegexPattern.
	* @return Returns true if the entire TextToValidate matches the RegexPattern, otherwise false.
	*/
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Utility")
	static bool RegexValidator(FString RegexPattern, FString TextToValidate, FString& NonMatchingText);

	/**
	* Retrieves all assets that are referenced by the specified asset.
	*
	* This function can be particularly useful for asset management tasks, ensuring that
	* dependencies are tracked and managed correctly within Unreal Engine.
	*
	* @param Asset The asset for which to retrieve referenced assets.
	* @return Returns an array of UObject pointers that represent all assets directly referenced by the given asset.
	*/
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Utility")
	static TArray<UObject*> GetReferencedAssets(UObject* Asset);


	/**
	* Retrieves all assets that the specified asset depends on.
	*
	* @param Asset The asset for which to find dependent assets.
	* @return An array of assets that the specified asset depends on.
	*/
	UFUNCTION(BlueprintCallable, Category = "Utility")
	static TArray<UObject*> GetDependentAssets(UObject* Asset);

	/**
	* Sets visibility of widget
	*
	* @param bVisible Whether the widget should be visible or not
	*/
	UFUNCTION(BlueprintCallable, Category = "Utility")
	static void SetWidgetVisibility(UWidget* Widget, bool bVisible);

	/**
	 * Spawns a widget in a standalone window.
	 *
	 * This function is useful for spawning a window with a widget through C++ code.
	 *
	 * @param Widget The widget to display inside the window.
	 * @param Title The title to display in the window's title bar.
	 * @param bSupportMaximize Whether the window should support maximize functionality (default is false).
	 * @param bSupportMinimize Whether the window should support minimize functionality (default is true).
	 *
	 * @return A shared pointer to the spawned window.
	 */
	static TSharedPtr<SWindow> SpawnWindow(TSharedRef<SWidget> Widget,
		FText Title, bool bSupportMaximize = false, bool bSupportMinimize = true);

	/**
	 * Spawns a widget in a standalone window with alignment options.
	 *
	 * @param Widget The widget to display inside the window.
	 * @param Title The title to display in the window's title bar.
	 * @param HAlign Horizontal alignment of the window (Left, Center, Right).
	 * @param bSupportMaximize Whether the window should support maximize functionality (default is false).
	 * @param bSupportMinimize Whether the window should support minimize functionality (default is true).
	 *
	 * @return A shared pointer to the spawned window.
	 */
	static TSharedPtr<SWindow> SpawnWindowEx(TSharedRef<SWidget> Widget,
		FText Title, EHorizontalAlignment HAlign, bool bSupportMaximize = false, bool bSupportMinimize = true);

	/**
	* Closes the given standalone window
	*
	* This function is useful for closing standalone windows
	*
	* @param Size The size of the window.
	* @param Position The position where the window should be spawned.
	*/
	static void CloseWindow(TSharedPtr<SWindow> WindowRef);

	/**
	 * Adds a Slate widget to the game viewport as an overlay.
	 *
	 * @param Widget The widget to add to the viewport.
	 * @param HAlign Horizontal alignment within the viewport.
	 * @param VAlign Vertical alignment within the viewport.
	 * @param Padding Padding from the viewport edges.
	 * @param ZOrder Viewport z-order. 100 is the plugin's dialog layer; the startup screen
	 *        sits at 200 and the load bar at 150, so anything that must show over them goes higher.
	 * @return A shared pointer to a container widget that can be used to remove the widget later.
	 * HAlign_Fill with VAlign_Fill stretches the widget over the whole viewport (Padding as insets).
	 */
	static TSharedPtr<SWidget> AddToViewport(TSharedRef<SWidget> Widget,
		EHorizontalAlignment HAlign = EHorizontalAlignment::HAlign_Left,
		EVerticalAlignment VAlign = EVerticalAlignment::VAlign_Top,
		FMargin Padding = FMargin(10.0f),
		int32 ZOrder = 100);

	/**
	 * Removes a widget from the game viewport.
	 *
	 * @param Widget The container widget returned from AddToViewport.
	 */
	static void RemoveFromViewport(TSharedPtr<SWidget> Widget);

	/**
	 * Compares two strings and logs output the first difference (if any), including index and character mismatch.
	 * @param StringA The first string to compare
	 * @param StringB The second string to compare
	 * @param Mismatch Output error if any
	 * @return True if the strings are equal after normalization; false otherwise
	 */
	UFUNCTION(BlueprintCallable, Category = "Utility")
	static bool CompareStringsDetailed(const FString& StringA, const FString& StringB, FString& Mismatch);

	/**
	 * Spawns a widget in a standalone window from a Blueprint.
	 *
	 * This function is useful for spawning windows with a widget through Blueprints.
	 *
	 * @param Widget The widget to display inside the window.
	 * @param Title The title to display in the window's title bar.
	 * @param bSupportMaximize Whether the window should support maximize functionality (default is false).
	 * @param bSupportMinimize Whether the window should support minimize functionality (default is true).
	 */
	UFUNCTION(BlueprintCallable, Category = "Utility")
	static void SpawnWindow(UWidget* Widget, FText Title, bool bResizable, FVector2D InitialSizeIfResizable = FVector2D(300.f, 200.f),
		bool bSupportMaximize = false, bool bSupportMinimize = true);

	/**
	 * Closes a standalone window based on its title.
	 *
	 * This function is useful for closing windows that were spawned through Blueprints by their title.
	 *
	 * @param Title The title of the window to close.
	 */
	UFUNCTION(BlueprintCallable, Category = "Utility")
	static void CloseWindow(FText Title);
};