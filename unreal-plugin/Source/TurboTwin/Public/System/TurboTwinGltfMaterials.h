// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMesh;

/**
 * Runtime glTF materials. Interchange's runtime material instances carry every texture and
 * factor of a glTF material, but their parents sample a texture only behind a static switch,
 * which a dynamic instance cannot change. So each imported material is replaced by a dynamic
 * instance of a TurboTwin master material that samples its textures unconditionally, with the
 * values copied over.
 */
namespace TurboTwinGltfMaterials
{
	/** The master material a glTF material maps to: alpha mode and double-sidedness. */
	enum class EVariant : uint8
	{
		Opaque,
		Masked,
		Translucent,
		OpaqueTwoSided,
		MaskedTwoSided,
		TranslucentTwoSided,
	};

	/**
	 * @brief The variant for the parent of an Interchange glTF material instance, named
	 * MI_<Model>_<Opaque|Mask|Blend>[_DS]. Only the metallic-roughness model (Default) is known;
	 * any other name, or none, maps to Opaque with @p bOutKnown false.
	 */
	TURBOTWIN_API EVariant VariantForParent(const FString& ParentName, bool& bOutKnown);

	/** @brief Object path of the master material for @p Variant. */
	TURBOTWIN_API const TCHAR* MaterialPath(EVariant Variant);

	/**
	 * @brief A dynamic instance of the master material for @p Imported, with every texture,
	 * vector and scalar parameter of @p Imported that the master also has copied over. A null
	 * import, or the engine default material, gets the master's defaults (white times the vertex
	 * colour) with metallic 0. Null when the master material is missing.
	 */
	TURBOTWIN_API UMaterialInstanceDynamic* MakeInstance(UMaterialInterface* Imported, UObject* Outer);

	/**
	 * @brief Grows @p Mesh's material slots to at least @p NumSlots, adding empty ones, and points
	 * every section whose slot does not exist at slot 0.
	 */
	TURBOTWIN_API void EnsureSlots(UStaticMesh& Mesh, int32 NumSlots);
}
