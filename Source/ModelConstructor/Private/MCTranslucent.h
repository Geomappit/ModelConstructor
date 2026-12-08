// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#pragma once

#include "CoreMinimal.h"

class UMaterial;
class UMaterialInstanceConstant;
class UMaterialInterface;
class UStaticMesh;

/**
 * What Nanite can and cannot draw in a model, and the masked copies that stand in for translucent
 * materials on Nanite meshes. Shared by the mesh pass, the material pass and the report, so all three
 * agree on which materials and meshes count as translucent.
 */
namespace MCTranslucent
{
	/** Suffix of the masked copy made beside a translucent material or instance. */
	extern const TCHAR* const VariantSuffix;

	bool IsInFolder(const UObject* Object, const FString& Folder);

	/** Nanite draws opaque and masked materials only. Null counts as drawable: the engine shows the default material. */
	bool DrawsOnNanite(const UMaterialInterface* Material);

	/** The material a Nanite mesh draws in place of this one: its Nanite override when one is set, else itself. */
	UMaterialInterface* NaniteMaterial(UMaterialInterface* Material);

	struct FMeshUse
	{
		/** Meshes with at least one slot whose own material Nanite cannot draw, on the asset or on a component in the open level. */
		TSet<const UStaticMesh*> Translucent;
		/** The subset of Translucent that also has a slot Nanite can draw. */
		TSet<const UStaticMesh*> Mixed;
		/** Components in the open level that use a mesh in Translucent. */
		int32 Components = 0;
		/** Materials on those slots that have no drawable Nanite override either, by name. */
		TArray<FString> WithoutOverride;
	};

	/** Reads the folder's meshes and the open level. Component overrides count, so a mesh that is glass on one actor only is still found. */
	FMeshUse FindMeshUse(const FString& Folder);

	/** The masked copy made for a material or instance, or null when there is none. */
	UMaterialInstanceConstant* FindVariant(const UMaterialInterface* Source);

	/** True when Instance is a copy made by this pass rather than part of the import. */
	bool IsVariant(const UMaterialInstanceConstant* Instance);

	/** Every masked copy in the folder. */
	TArray<UMaterialInstanceConstant*> FindVariants(const FString& Folder);

	/** The material or instance a copy was made for, or null when it is gone. */
	UMaterialInterface* FindVariantSource(const UMaterialInstanceConstant* Variant);

	/**
	 * Takes the masked copy off the material or instance it was made for, so nothing refers to the copy.
	 * True when the override was changed. An override that points anywhere else is left as it is.
	 */
	bool ClearVariantOverride(UMaterialInterface* Source);

	/**
	 * Makes or updates the masked copy of a translucent material in the folder and sets it as that
	 * material's Nanite override. The material itself stays translucent, so meshes off Nanite and the
	 * fallback mesh still draw it as glass. Returns false when the copy could not be made.
	 */
	bool SetMaterialVariant(UMaterial* Material, bool& bOutChanged);

	enum class EInstanceResult : uint8
	{
		/** Not translucent, already has its own override, or is itself a copy. */
		NotNeeded,
		Unchanged,
		Changed,
		/** The parent has no masked form to draw: its mask is not driven, or it is outside the folder with no Nanite override. */
		NoMaskedParent,
		Failed
	};

	/**
	 * Gives a translucent instance its own masked copy, so the copy carries the instance's parameter
	 * values. Without it the instance inherits its parent's override, which draws with the parent's values.
	 * MaskedParents are the folder materials whose opacity mask is driven.
	 */
	EInstanceResult SetInstanceVariant(UMaterialInstanceConstant* Instance, const FString& Folder, const TSet<UMaterial*>& MaskedParents);
}
