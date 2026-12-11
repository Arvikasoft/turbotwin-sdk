// Copyright 2026 Arvikasoft.

#include "System/TurboTwinGltfMaterials.h"

#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshUVChannelInfo.h"
#include "StaticMeshResources.h"

DEFINE_LOG_CATEGORY_STATIC(LogTurboTwinGltfMaterials, Log, All);

namespace TurboTwinGltfMaterials
{
	EVariant VariantForParent(const FString& ParentName, bool& bOutKnown)
	{
		// Interchange names its glTF parents MI_<Model>_<Opaque|Mask|Blend>[_DS]
		// (InterchangeGLTFMaterial.cpp GetIdentifier). Only the metallic-roughness model is mapped.
		bOutKnown = false;
		static const FString Prefix = TEXT("MI_Default_");
		if (!ParentName.StartsWith(Prefix))
		{
			return EVariant::Opaque;
		}
		FString Rest = ParentName.RightChop(Prefix.Len());
		const bool bTwoSided = Rest.EndsWith(TEXT("_DS"));
		if (bTwoSided)
		{
			Rest.LeftChopInline(3);
		}
		if (Rest == TEXT("Opaque"))
		{
			bOutKnown = true;
			return bTwoSided ? EVariant::OpaqueTwoSided : EVariant::Opaque;
		}
		if (Rest == TEXT("Mask"))
		{
			bOutKnown = true;
			return bTwoSided ? EVariant::MaskedTwoSided : EVariant::Masked;
		}
		if (Rest == TEXT("Blend"))
		{
			bOutKnown = true;
			return bTwoSided ? EVariant::TranslucentTwoSided : EVariant::Translucent;
		}
		return EVariant::Opaque;
	}

	const TCHAR* MaterialPath(EVariant Variant)
	{
		// Six copies of one graph that differ only in blend mode and two-sidedness. Instances
		// overriding those on one master crashed the editor (the translucent pass bound an
		// opaque shader), so each variant is its own material. Change the graph in all six.
		switch (Variant)
		{
		case EVariant::Masked:              return TEXT("/TurboTwin/Materials/Gltf/M_GltfRuntime_Masked.M_GltfRuntime_Masked");
		case EVariant::Translucent:         return TEXT("/TurboTwin/Materials/Gltf/M_GltfRuntime_Translucent.M_GltfRuntime_Translucent");
		case EVariant::OpaqueTwoSided:      return TEXT("/TurboTwin/Materials/Gltf/M_GltfRuntime_Opaque_DS.M_GltfRuntime_Opaque_DS");
		case EVariant::MaskedTwoSided:      return TEXT("/TurboTwin/Materials/Gltf/M_GltfRuntime_Masked_DS.M_GltfRuntime_Masked_DS");
		case EVariant::TranslucentTwoSided: return TEXT("/TurboTwin/Materials/Gltf/M_GltfRuntime_Translucent_DS.M_GltfRuntime_Translucent_DS");
		case EVariant::Opaque:
		default:                            return TEXT("/TurboTwin/Materials/Gltf/M_GltfRuntime_Opaque.M_GltfRuntime_Opaque");
		}
	}

	/** A texture bound to a colour sampler must be sRGB and not a normal map, or it draws wrong. */
	static void WarnIfTextureDoesNotFit(const FName ParameterName, const UTexture* Texture)
	{
		if (Texture && ParameterName == TEXT("BaseColorTexture")
			&& (!Texture->SRGB || Texture->CompressionSettings == TC_Normalmap))
		{
			UE_LOG(LogTurboTwinGltfMaterials, Warning,
				TEXT("%s on %s: sRGB %d, compression %d; the master samples it as an sRGB colour, so it may draw wrong."),
				*ParameterName.ToString(), *Texture->GetName(), Texture->SRGB ? 1 : 0, static_cast<int32>(Texture->CompressionSettings));
		}
	}

	UMaterialInstanceDynamic* MakeInstance(UMaterialInterface* Imported, UObject* Outer)
	{
		const bool bNoMaterial = !Imported || Imported == UMaterial::GetDefaultMaterial(MD_Surface);
		const UMaterialInstance* Source = Cast<UMaterialInstance>(Imported);

		bool bKnown = false;
		const FString ParentName = Source && Source->Parent ? Source->Parent->GetName() : FString();
		const EVariant Variant = VariantForParent(ParentName, bKnown);
		if (!bKnown && !bNoMaterial)
		{
			UE_LOG(LogTurboTwinGltfMaterials, Verbose, TEXT("%s: parent '%s' is not a known glTF variant, drawn opaque."),
				*Imported->GetName(), *ParentName);
		}

		UMaterialInterface* Master = LoadObject<UMaterialInterface>(nullptr, MaterialPath(Variant));
		if (!Master)
		{
			UE_LOG(LogTurboTwinGltfMaterials, Warning, TEXT("%s is missing, so glTF meshes keep their imported materials."), MaterialPath(Variant));
			return nullptr;
		}
		UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(Master, Outer);
		if (!Instance)
		{
			return nullptr;
		}
#if !WITH_EDITOR
		// glTF normal maps are +Y up, Unreal's are -Y. The editor's runtime import flips green
		// while decoding (bFlipGreenChannel, editor-only data); a packaged build does not.
		Instance->SetVectorParameterValue(TEXT("NormalChannelScale"), FLinearColor(1.f, -1.f, 1.f, 1.f));
#endif

		if (bNoMaterial)
		{
			// glTF's default material is metallic 1; the web viewer and the pak path draw a
			// material-less primitive as a plain dielectric, so match them.
			Instance->SetScalarParameterValue(TEXT("MetallicFactor"), 0.f);
			return Instance;
		}
		if (!Source)
		{
			return Instance; // a non-instance material: nothing to copy, master defaults
		}

		// Copy from the instance's own arrays, not GetXParameterValue: a value behind a disabled
		// static switch in the glTF parent is still set there. Only names the master has.
		for (const FTextureParameterValue& Value : Source->TextureParameterValues)
		{
			UTexture* Existing = nullptr;
			if (Master->GetTextureParameterValue(Value.ParameterInfo, Existing))
			{
				WarnIfTextureDoesNotFit(Value.ParameterInfo.Name, Value.ParameterValue);
				Instance->SetTextureParameterValue(Value.ParameterInfo.Name, Value.ParameterValue);
			}
		}
		for (const FVectorParameterValue& Value : Source->VectorParameterValues)
		{
			FLinearColor Existing;
			if (Master->GetVectorParameterValue(Value.ParameterInfo, Existing))
			{
				Instance->SetVectorParameterValue(Value.ParameterInfo.Name, Value.ParameterValue);
			}
		}
		for (const FScalarParameterValue& Value : Source->ScalarParameterValues)
		{
			float Existing = 0.f;
			if (Master->GetScalarParameterValue(Value.ParameterInfo, Existing))
			{
				Instance->SetScalarParameterValue(Value.ParameterInfo.Name, Value.ParameterValue);
			}
		}
		return Instance;
	}

	void EnsureSlots(UStaticMesh& Mesh, int32 NumSlots)
	{
		TArray<FStaticMaterial>& Slots = Mesh.GetStaticMaterials();
		while (Slots.Num() < NumSlots)
		{
			FStaticMaterial& Slot = Slots.Emplace_GetRef(nullptr, *FString::Printf(TEXT("Slot%d"), Slots.Num()));
			Slot.UVChannelData = FMeshUVChannelInfo(1.f);
		}

		// The runtime fast build (UStaticMesh::BuildFromMeshDescriptions) looks each section's slot
		// up by name, so a mesh imported with no slots gets sections on INDEX_NONE. They draw the
		// engine default material, not the slot added above: a material-less glb drew dark grey in
		// packaged builds. The editor's full build does not use that path.
		if (FStaticMeshRenderData* RenderData = Mesh.GetRenderData())
		{
			for (FStaticMeshLODResources& Lod : RenderData->LODResources)
			{
				for (FStaticMeshSection& Section : Lod.Sections)
				{
					if (!Slots.IsValidIndex(Section.MaterialIndex))
					{
						Section.MaterialIndex = 0;
					}
				}
			}
		}
	}
}
