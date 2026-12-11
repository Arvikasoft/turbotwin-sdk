// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

class UScriptableToolLineSet;
class UMaterialInterface;
class ULineSetComponent;

/**
 * Helper class for accessing and modifying UScriptableToolLineSet internals.
 * Provides functionality not exposed by the base engine class.
 */
class TOOLSFRAMEWORK_API FLineSetMaterialHelper
{
public:
	/**
	 * Set a custom material on a UScriptableToolLineSet.
	 * Uses reflection to access the protected LineSetComponent.
	 *
	 * @param LineSet The line set to modify
	 * @param Material The material to apply (should be compatible with line rendering)
	 * @return true if successful, false if LineSet is null or LineSetComponent not found
	 */
	static bool SetLineMaterial(UScriptableToolLineSet* LineSet, UMaterialInterface* Material);

	/**
	 * Get the underlying ULineSetComponent from a UScriptableToolLineSet.
	 * Uses reflection to access the protected member.
	 *
	 * @param LineSet The line set to query
	 * @return The underlying LineSetComponent, or nullptr if not found
	 */
	static ULineSetComponent* GetLineSetComponent(UScriptableToolLineSet* LineSet);

	/**
	 * Create a material instance that renders through objects (depth test disabled).
	 * This material will be visible even when occluded by other geometry.
	 *
	 * @param Outer The outer object to own the material instance
	 * @param BaseColor The color for the lines (default white)
	 * @return A new material instance with depth testing disabled
	 */
	static UMaterialInterface* CreateDepthTestDisabledMaterial(UObject* Outer, FLinearColor BaseColor = FLinearColor::White);
};
