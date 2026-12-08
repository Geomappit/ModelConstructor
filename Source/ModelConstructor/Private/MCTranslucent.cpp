// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#include "MCTranslucent.h"
#include "MCPasses.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialOverrideNanite.h"
#include "Misc/PackageName.h"
#include "Subsystems/UnrealEditorSubsystem.h"
#include "UObject/Package.h"

namespace MCTranslucent
{
const TCHAR* const VariantSuffix = TEXT("_Dithered");

namespace
{
	FString VariantPackageName(const UMaterialInterface* Source)
	{
		return Source->GetPackage()->GetName() + VariantSuffix;
	}

	FString VariantObjectPath(const UMaterialInterface* Source)
	{
		return VariantPackageName(Source) + TEXT(".") + Source->GetName() + VariantSuffix;
	}

	UMaterialInstanceConstant* FindOrCreateVariant(const UMaterialInterface* Source, bool& bOutCreated)
	{
		bOutCreated = false;
		if (UMaterialInstanceConstant* Existing = FindVariant(Source))
		{
			return Existing;
		}
		const FString PackageName = VariantPackageName(Source);
		// Something else already has the name, so it is left alone rather than replaced.
		if (FindObject<UObject>(nullptr, *VariantObjectPath(Source)) || FPackageName::DoesPackageExist(PackageName))
		{
			return nullptr;
		}
		UPackage* Package = CreatePackage(*PackageName);
		if (!Package)
		{
			return nullptr;
		}
		UMaterialInstanceConstant* Variant = NewObject<UMaterialInstanceConstant>(Package, *(Source->GetName() + VariantSuffix), RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(Variant);
		bOutCreated = true;
		return Variant;
	}

	/** The override stored on the material itself. Read through reflection so it does not depend on the member's access in a given engine version. */
	FMaterialOverrideNanite* OwnOverride(UMaterial* Material)
	{
		const FStructProperty* Property = FindFProperty<FStructProperty>(UMaterial::StaticClass(), TEXT("NaniteOverrideMaterial"));
		return Property ? Property->ContainerPtrToValuePtr<FMaterialOverrideNanite>(Material) : nullptr;
	}

	/**
	 * Writes the Nanite override stored on a material or material instance.
	 * The engine's own setters are not exported from its module, so the fields are written as properties.
	 */
	bool WriteOverride(UMaterialInterface* Owner, UMaterialInterface* OverrideMaterial, bool bEnable)
	{
		const FStructProperty* Property = FindFProperty<FStructProperty>(Owner->GetClass(), TEXT("NaniteOverrideMaterial"));
		if (!Property || !Property->Struct)
		{
			return false;
		}
		void* Value = Property->ContainerPtrToValuePtr<void>(Owner);
		const FBoolProperty* Enable = FindFProperty<FBoolProperty>(Property->Struct, TEXT("bEnableOverride"));
		// The editor reads the override from the editor field and saves that one; the plain field is the cooked copy.
		const FObjectPropertyBase* EditorValue = FindFProperty<FObjectPropertyBase>(Property->Struct, TEXT("OverrideMaterialEditor"));
		const FObjectPropertyBase* CookedValue = FindFProperty<FObjectPropertyBase>(Property->Struct, TEXT("OverrideMaterial"));
		if (!Enable || !EditorValue)
		{
			return false;
		}
		Enable->SetPropertyValue_InContainer(Value, bEnable);
		EditorValue->SetObjectPropertyValue_InContainer(Value, OverrideMaterial);
		if (CookedValue)
		{
			CookedValue->SetObjectPropertyValue_InContainer(Value, OverrideMaterial);
		}
		return true;
	}

	bool StoreOverride(UMaterialInterface* Owner, UMaterialInterface* OverrideMaterial)
	{
		// Read back through the engine, so a field that does not take effect is reported instead of passing silently.
		return WriteOverride(Owner, OverrideMaterial, /*bEnable*/ true) && Owner->GetNaniteOverride(TMicRecursionGuard()) == OverrideMaterial;
	}

	bool HasMaskedBlendOverride(const UMaterialInstanceConstant* Instance)
	{
		return Instance->BasePropertyOverrides.bOverride_BlendMode && Instance->BasePropertyOverrides.BlendMode == BLEND_Masked;
	}

	void SetMaskedBlendOverride(UMaterialInstanceConstant* Instance)
	{
		Instance->BasePropertyOverrides.bOverride_BlendMode = true;
		Instance->BasePropertyOverrides.BlendMode = BLEND_Masked;
	}

	/** A copy is a child of the material it stands in for, so without this it would inherit itself as its own override. */
	void ClearInheritedOverride(UMaterialInstanceConstant* Variant)
	{
		if (Variant->GetNaniteOverride(TMicRecursionGuard()) != nullptr)
		{
			Variant->Modify();
			StoreOverride(Variant, nullptr);
		}
	}
}

bool IsInFolder(const UObject* Object, const FString& Folder)
{
	if (!Object)
	{
		return false;
	}
	const FString Package = Object->GetPackage()->GetName();
	return Package == Folder || Package.StartsWith(Folder + TEXT("/"));
}

bool DrawsOnNanite(const UMaterialInterface* Material)
{
	if (!Material)
	{
		return true;
	}
	const EBlendMode Mode = Material->GetBlendMode();
	return Mode == BLEND_Opaque || Mode == BLEND_Masked;
}

UMaterialInterface* NaniteMaterial(UMaterialInterface* Material)
{
	if (!Material)
	{
		return nullptr;
	}
	UMaterialInterface* Override = Material->GetNaniteOverride(TMicRecursionGuard());
	return Override ? Override : Material;
}

FMeshUse FindMeshUse(const FString& Folder)
{
	FMeshUse Use;
	TSet<const UStaticMesh*> WithDrawable;
	TSet<const UMaterialInterface*> Listed;

	auto Visit = [&](const UStaticMesh* Mesh, UMaterialInterface* Material)
	{
		if (DrawsOnNanite(Material))
		{
			WithDrawable.Add(Mesh);
			return;
		}
		Use.Translucent.Add(Mesh);
		if (!DrawsOnNanite(NaniteMaterial(Material)) && !Listed.Contains(Material))
		{
			Listed.Add(Material);
			Use.WithoutOverride.Add(Material->GetName());
		}
	};

	for (UStaticMesh* Mesh : MCPasses::LoadAssets<UStaticMesh>(Folder))
	{
		for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials())
		{
			Visit(Mesh, Slot.MaterialInterface);
		}
	}

	UUnrealEditorSubsystem* EditorSubsystem = GEditor ? GEditor->GetEditorSubsystem<UUnrealEditorSubsystem>() : nullptr;
	UWorld* World = EditorSubsystem ? EditorSubsystem->GetEditorWorld() : nullptr;
	TArray<const UStaticMeshComponent*> Components;
	if (World)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			TInlineComponentArray<UStaticMeshComponent*> ActorComponents(*It);
			for (const UStaticMeshComponent* Component : ActorComponents)
			{
				const UStaticMesh* Mesh = Component->GetStaticMesh();
				if (!Mesh || !IsInFolder(Mesh, Folder))
				{
					continue;
				}
				Components.Add(Component);
				// The slot's own material, not GetMaterial: on a Nanite mesh that returns the override.
				for (UMaterialInterface* Override : Component->OverrideMaterials)
				{
					if (Override)
					{
						Visit(Mesh, Override);
					}
				}
			}
		}
	}
	for (const UStaticMeshComponent* Component : Components)
	{
		Use.Components += Use.Translucent.Contains(Component->GetStaticMesh()) ? 1 : 0;
	}
	Use.Mixed = Use.Translucent.Intersect(WithDrawable);
	Use.WithoutOverride.Sort();
	return Use;
}

UMaterialInstanceConstant* FindVariant(const UMaterialInterface* Source)
{
	if (!Source)
	{
		return nullptr;
	}
	const FString Path = VariantObjectPath(Source);
	if (UMaterialInstanceConstant* Loaded = FindObject<UMaterialInstanceConstant>(nullptr, *Path))
	{
		return Loaded;
	}
	return FPackageName::DoesPackageExist(VariantPackageName(Source)) ? LoadObject<UMaterialInstanceConstant>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
}

bool IsVariant(const UMaterialInstanceConstant* Instance)
{
	const FString Name = Instance->GetName();
	if (!Name.EndsWith(VariantSuffix))
	{
		return false;
	}
	// A copy sits beside the asset it was made for, under that asset's name plus the suffix.
	const FString SourceName = Name.LeftChop(FCString::Strlen(VariantSuffix));
	const FString SourcePackage = Instance->GetPackage()->GetName().LeftChop(FCString::Strlen(VariantSuffix));
	const FString SourcePath = SourcePackage + TEXT(".") + SourceName;
	return FindObject<UMaterialInterface>(nullptr, *SourcePath) != nullptr || FPackageName::DoesPackageExist(SourcePackage);
}

TArray<UMaterialInstanceConstant*> FindVariants(const FString& Folder)
{
	return MCPasses::LoadAssets<UMaterialInstanceConstant>(Folder).FilterByPredicate(
		[](const UMaterialInstanceConstant* Instance) { return IsVariant(Instance); });
}

UMaterialInterface* FindVariantSource(const UMaterialInstanceConstant* Variant)
{
	const int32 SuffixLength = FCString::Strlen(VariantSuffix);
	const FString SourcePackage = Variant->GetPackage()->GetName().LeftChop(SuffixLength);
	const FString SourcePath = SourcePackage + TEXT(".") + Variant->GetName().LeftChop(SuffixLength);
	if (UMaterialInterface* Loaded = FindObject<UMaterialInterface>(nullptr, *SourcePath))
	{
		return Loaded;
	}
	return FPackageName::DoesPackageExist(SourcePackage) ? LoadObject<UMaterialInterface>(nullptr, *SourcePath, nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
}

bool ClearVariantOverride(UMaterialInterface* Source)
{
	const UMaterialInstanceConstant* Variant = FindVariant(Source);
	if (!Variant || Source->GetNaniteOverride(TMicRecursionGuard()) != Variant)
	{
		return false;
	}
	Source->Modify();
	if (!WriteOverride(Source, nullptr, /*bEnable*/ false))
	{
		return false;
	}
	Source->MarkPackageDirty();
	return true;
}

bool SetMaterialVariant(UMaterial* Material, bool& bOutChanged)
{
	bOutChanged = false;
	FMaterialOverrideNanite* Override = OwnOverride(Material);
	if (!Override)
	{
		return false;
	}
	bool bCreated = false;
	UMaterialInstanceConstant* Variant = FindOrCreateVariant(Material, bCreated);
	if (!Variant)
	{
		return false;
	}
	if (bCreated || Variant->Parent != Material || !HasMaskedBlendOverride(Variant))
	{
		Variant->Modify();
		// The caller updates the material and its instances in one batch, so nothing is compiled here.
		Variant->SetParentEditorOnly(Material, /*RecacheShader*/ false);
		SetMaskedBlendOverride(Variant);
		Variant->MarkPackageDirty();
		bOutChanged = true;
	}
	if (Override->GetOverrideMaterial() != Variant)
	{
		Material->Modify();
		if (!StoreOverride(Material, Variant))
		{
			return false;
		}
		bOutChanged = true;
	}
	ClearInheritedOverride(Variant);
	return true;
}

EInstanceResult SetInstanceVariant(UMaterialInstanceConstant* Instance, const FString& Folder, const TSet<UMaterial*>& MaskedParents)
{
	if (!Instance || !Instance->Parent || DrawsOnNanite(Instance) || IsVariant(Instance))
	{
		return EInstanceResult::NotNeeded;
	}

	UMaterialInterface* Current = Instance->GetNaniteOverride(TMicRecursionGuard());
	UMaterialInterface* Inherited = Instance->Parent->GetNaniteOverride(TMicRecursionGuard());
	UMaterialInstanceConstant* Existing = FindVariant(Instance);
	// An override set on the instance by hand is a choice, so it stays.
	if (Current && Current != Inherited && Current != Existing)
	{
		return EInstanceResult::NotNeeded;
	}

	// In the folder the copy is a child of the instance, so it follows every later edit to the
	// instance. A parent outside the folder is never edited, so there the copy is a child of the
	// parent's own override and takes the instance's values once.
	UMaterial* Base = Instance->GetMaterial();
	const bool bOwnParent = Base && IsInFolder(Base, Folder);
	UMaterialInterface* VariantParent = nullptr;
	if (bOwnParent)
	{
		VariantParent = MaskedParents.Contains(Base) ? Instance : nullptr;
	}
	else if (Inherited && Inherited != Existing && DrawsOnNanite(Inherited))
	{
		VariantParent = Inherited;
	}
	if (!VariantParent)
	{
		return EInstanceResult::NoMaskedParent;
	}

	bool bCreated = false;
	UMaterialInstanceConstant* Variant = FindOrCreateVariant(Instance, bCreated);
	if (!Variant)
	{
		return EInstanceResult::Failed;
	}

	bool bChanged = bCreated || Variant->Parent != VariantParent || (bOwnParent && !HasMaskedBlendOverride(Variant));
	if (bChanged || !bOwnParent)
	{
		Variant->Modify();
		if (Variant->Parent != VariantParent)
		{
			Variant->SetParentEditorOnly(VariantParent, /*RecacheShader*/ false);
		}
		if (bOwnParent)
		{
			SetMaskedBlendOverride(Variant);
		}
		else
		{
			Variant->CopyMaterialUniformParametersEditorOnly(Instance, /*bIncludeStaticParams*/ true);
		}
		UMaterialEditingLibrary::UpdateMaterialInstance(Variant);
		Variant->MarkPackageDirty();
	}
	if (Current != Variant)
	{
		Instance->Modify();
		if (!StoreOverride(Instance, Variant))
		{
			return EInstanceResult::Failed;
		}
		Instance->MarkPackageDirty();
		bChanged = true;
	}
	ClearInheritedOverride(Variant);
	return bChanged ? EInstanceResult::Changed : EInstanceResult::Unchanged;
}
}
