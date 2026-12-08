// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#include "MCMaintain.h"
#include "MCModels.h"
#include "MCNanite.h"
#include "MCRemove.h"
#include "MCRun.h"
#include "MCSettings.h"
#include "MCTranslucent.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "DatasmithAssetImportData.h"
#include "DatasmithScene.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "FileHelpers.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Subsystems/EditorAssetSubsystem.h"
#include "UObject/Package.h"
#include "UObject/SoftObjectPath.h"

namespace MCMaintain
{
namespace
{
	/** True when a package other than Source refers to Copy on disk. */
	bool UsedElsewhere(const FName& Copy, const FName& Source)
	{
		TArray<FName> Referencers;
		MCModels::Registry().GetReferencers(Copy, Referencers, UE::AssetRegistry::EDependencyCategory::Package);
		return Referencers.ContainsByPredicate([&Copy, &Source](const FName& Referencer) { return Referencer != Copy && Referencer != Source; });
	}
}

int32 RemoveUnusedMaskedCopies(const FString& Folder, FString& OutError)
{
	if (!GEditor || GEditor->IsPlaySessionInProgress())
	{
		OutError = TEXT("Stop Play In Editor before removing masked copies.");
		return 0;
	}

	const MCTranslucent::FMeshUse MeshUse = MCTranslucent::FindMeshUse(Folder);
	int32 OnNanite = 0;
	for (const UStaticMesh* Mesh : MeshUse.Translucent)
	{
		OnNanite += Mesh && MCNanite::Get(Mesh).bEnabled ? 1 : 0;
	}
	if (OnNanite > 0)
	{
		OutError = FString::Printf(TEXT("%d meshes with translucent materials are on Nanite, so the masked copies are in use. Run the passes or re-import with True translucency first."), OnNanite);
		return 0;
	}

	TArray<FString> ToDelete;
	TArray<UPackage*> ChangedSources;
	int32 Kept = 0;
	for (UMaterialInstanceConstant* Copy : MCTranslucent::FindVariants(Folder))
	{
		UMaterialInterface* Source = MCTranslucent::FindVariantSource(Copy);
		const FName SourcePackage = Source ? Source->GetPackage()->GetFName() : NAME_None;
		if (UsedElsewhere(Copy->GetPackage()->GetFName(), SourcePackage))
		{
			++Kept;
			continue;
		}
		if (Source && MCTranslucent::ClearVariantOverride(Source))
		{
			ChangedSources.AddUnique(Source->GetPackage());
		}
		else if (Source && Source->GetNaniteOverride(TMicRecursionGuard()) == Copy)
		{
			++Kept;
			continue;
		}
		ToDelete.Add(Copy->GetPackage()->GetName());
	}
	if (ToDelete.Num() == 0)
	{
		if (Kept > 0)
		{
			OutError = FString::Printf(TEXT("%d masked copies are used by other assets and were kept."), Kept);
		}
		return 0;
	}

	// Saved before the delete, so no file on disk still points at a copy that is gone.
	if (ChangedSources.Num() > 0 && !UEditorLoadingAndSavingUtils::SavePackages(ChangedSources, /*bOnlyDirty*/ false))
	{
		OutError = TEXT("The materials could not be saved, so no copy was deleted. Check that their files are writable.");
		return 0;
	}

	int32 Deleted = 0;
	MCRemove::DeletePackages(ToDelete, Deleted, OutError);
	if (OutError.IsEmpty() && Kept > 0)
	{
		OutError = FString::Printf(TEXT("%d masked copies are used by other assets and were kept."), Kept);
	}
	MCRun::LogStep(FString::Printf(TEXT("Removed %d masked copies from %s"), Deleted, *Folder));
	return Deleted;
}

bool Adopt(const FString& ScenePath, FString& OutError)
{
	const FSoftObjectPath SceneObjectPath(ScenePath);
	const FString ScenePackage = SceneObjectPath.GetLongPackageName();
	UDatasmithScene* Scene = Cast<UDatasmithScene>(SceneObjectPath.TryLoad());
	UEditorAssetSubsystem* Assets = GEditor ? GEditor->GetEditorSubsystem<UEditorAssetSubsystem>() : nullptr;
	if (!Scene || !Assets)
	{
		OutError = FString::Printf(TEXT("Scene not found: %s"), *ScenePath);
		return false;
	}
	if (!MCModels::GetTag(Scene, MCModels::Tags::ImportId).IsEmpty())
	{
		OutError = TEXT("This model is already managed by Model Constructor.");
		return false;
	}

	const FString Folder = FPaths::GetPath(ScenePackage);
	const FString Root = MCModels::RootOf(Folder);
	TArray<FString> Segments;
	Folder.ParseIntoArray(Segments, TEXT("/"));
	if (Segments.Num() < 2 || Root == TEXT("Engine") || Root == TEXT("Script") || Root == TEXT("Temp") || Root == TEXT("Memory"))
	{
		OutError = FString::Printf(TEXT("The scene asset sits in %s, which is a content root. Move the model into a folder of its own first."), *Folder);
		return false;
	}
	if (Folder.Equals(MCModels::NormaliseContentPath(GetDefault<UMCSettings>()->DestinationFolder.Path), ESearchCase::IgnoreCase))
	{
		OutError = FString::Printf(TEXT("%s is the import destination folder, which holds other models. Move this model into a folder of its own first."), *Folder);
		return false;
	}

	TArray<FAssetData> Scenes;
	MCModels::Registry().GetAssetsByClass(UDatasmithScene::StaticClass()->GetClassPathName(), Scenes);
	const FString Prefix = Folder + TEXT("/");
	for (const FAssetData& Other : Scenes)
	{
		const FString OtherPackage = Other.PackageName.ToString();
		if (OtherPackage != ScenePackage && OtherPackage.StartsWith(Prefix))
		{
			OutError = FString::Printf(TEXT("%s holds another Datasmith scene (%s), so the folder cannot be treated as one model."), *Folder, *OtherPackage);
			return false;
		}
	}

	MCModels::SetTag(Scene, MCModels::Tags::ImportId, FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(6).ToLower());
	MCModels::SetTag(Scene, MCModels::Tags::Folder, Folder);
#if WITH_EDITORONLY_DATA
	if (Scene->AssetImportData)
	{
		const FString Source = Scene->AssetImportData->GetFirstFilename();
		if (!Source.IsEmpty())
		{
			MCModels::SetTag(Scene, MCModels::Tags::SourceFile, FPaths::ConvertRelativePathToFull(Source));
		}
	}
#endif
	Scene->MarkPackageDirty();
	if (!Assets->SaveLoadedAsset(Scene, /*bOnlyIfIsDirty*/ false))
	{
		OutError = TEXT("The record was written but the scene asset could not be saved.");
		return false;
	}
	MCRun::LogStep(FString::Printf(TEXT("Adopted %s as a model in %s"), *ScenePackage, *Folder));
	return true;
}
}
