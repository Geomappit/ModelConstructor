// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

// The report: reads the finished model and the open level, and warns about anything a pass left behind.

#include "MCPasses.h"
#include "MCAssess.h"
#include "MCModels.h"
#include "MCNanite.h"
#include "MCSchedule.h"
#include "MCSettings.h"
#include "MCTranslucent.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/StaticMeshComponent.h"
#include "DatasmithScene.h"
#include "DatasmithSceneActor.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialFunctionInterface.h"
#include "Materials/MaterialInstanceConstant.h"
#include "PhysicsEngine/BodySetup.h"
#include "Subsystems/UnrealEditorSubsystem.h"
#include "UObject/SoftObjectPath.h"

namespace MCPasses
{
namespace
{
	/** Report thresholds. Above them a model is likely to be slow to save or to hit engine size limits. */
	constexpr int32 LargeLevelActorCount = 100000;
	constexpr int64 LargeMeshTriangles = 20000000;
	constexpr double LargeMeshExtentCm = 1.0e7;

	bool CallsFunction(UMaterial* Material, const FString& NameContains)
	{
		if (NameContains.IsEmpty())
		{
			return false;
		}
		for (UMaterialExpression* Expression : Material->GetExpressions())
		{
			const UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expression);
			if (Call && Call->MaterialFunction && Call->MaterialFunction->GetName().Contains(NameContains))
			{
				return true;
			}
		}
		return false;
	}

	using MCTranslucent::IsInFolder;
}

void RunReport(const FContext& Context, FMCImportResult& Result, FMCStageResult& Stage)
{
	const UMCSettings& S = Context.Settings;
	const TArray<UStaticMesh*> Meshes = LoadAssets<UStaticMesh>(Context.Folder);
	const TArray<UMaterial*> Materials = LoadAssets<UMaterial>(Context.Folder);
	const TArray<UTexture2D*> Textures = LoadAssets<UTexture2D>(Context.Folder);
	const int32 InstanceCount = FindAssets(Context.Folder, UMaterialInstanceConstant::StaticClass()).Num();
	const bool bKeepTranslucent = S.TranslucentHandling == EMCTranslucentHandling::KeepTranslucent;
	const MCTranslucent::FMeshUse MeshUse = MCTranslucent::FindMeshUse(Context.Folder);

	TArray<FString> NaniteOff;
	TArray<FString> SimpleLeft;
	TArray<FString> HugeMeshes;
	TArray<FString> FarMeshes;
	for (UStaticMesh* Mesh : Meshes)
	{
		// With true translucency a mesh that uses glass is off Nanite on purpose.
		if (S.bEnableNanite && !MCNanite::Get(Mesh).bEnabled && !(bKeepTranslucent && MeshUse.Translucent.Contains(Mesh)))
		{
			NaniteOff.Add(Mesh->GetName());
		}
		const UBodySetup* Body = Mesh->GetBodySetup();
		const int32 ExpectedShapes = S.CollisionMode == EMCCollisionMode::SimpleBox ? 1 : 0;
		if (S.CollisionMode != EMCCollisionMode::KeepImported && Body && Body->AggGeom.GetElementCount() > ExpectedShapes)
		{
			SimpleLeft.Add(Mesh->GetName());
		}
		const int64 Triangles = SourceTriangles(Mesh);
		if (Triangles > LargeMeshTriangles)
		{
			HugeMeshes.Add(FString::Printf(TEXT("%s (%lld)"), *Mesh->GetName(), Triangles));
		}
		if (Mesh->GetBounds().BoxExtent.GetMax() > LargeMeshExtentCm)
		{
			FarMeshes.Add(Mesh->GetName());
		}
	}

	TArray<FString> Translucent;
	int32 ScheduleMaterials = 0;
	const FString ScheduleFunction = S.ScheduleFunctionNameContains.TrimStartAndEnd();
	for (UMaterial* Material : Materials)
	{
		if (Material->BlendMode == BLEND_Translucent)
		{
			Translucent.Add(Material->GetName());
		}
		ScheduleMaterials += CallsFunction(Material, ScheduleFunction) ? 1 : 0;
	}

	// A parent outside the folder is never edited, so it can lack the Nanite usage. What counts is the
	// material Nanite draws, which for a translucent instance is its override. With true translucency
	// those instances sit on meshes that are off Nanite, so they are not checked.
	TArray<FString> ExternalNoNanite;
	if (S.bEnableNanite && S.bSetUsedWithNanite)
	{
		TSet<UMaterial*> CheckedParents;
		for (UMaterialInstanceConstant* Instance : LoadAssets<UMaterialInstanceConstant>(Context.Folder))
		{
			if (bKeepTranslucent && !MCTranslucent::DrawsOnNanite(Instance))
			{
				continue;
			}
			UMaterialInterface* Drawn = MCTranslucent::NaniteMaterial(Instance);
			UMaterial* Base = Drawn ? Drawn->GetMaterial() : nullptr;
			if (!Base || IsInFolder(Base, Context.Folder) || CheckedParents.Contains(Base))
			{
				continue;
			}
			CheckedParents.Add(Base);
			if (!UMaterialEditingLibrary::HasMaterialUsage(Base, MATUSAGE_Nanite))
			{
				ExternalNoNanite.Add(Base->GetPathName());
			}
		}
	}

	TArray<FString> OverCap;
	if (S.MaxTextureSize > 0)
	{
		for (UTexture2D* Texture : Textures)
		{
			if (!Texture->Source.IsValid())
			{
				continue;
			}
			const int64 Largest = FMath::Max<int64>(Texture->Source.GetSizeX(), Texture->Source.GetSizeY());
			if (Largest > S.MaxTextureSize && (Texture->MaxTextureSize <= 0 || Texture->MaxTextureSize > S.MaxTextureSize))
			{
				OverCap.Add(Texture->GetName());
			}
		}
	}

	int32 LevelActors = 0;
	int32 SceneActors = 0;
	int32 OwnSceneActors = 0;
	int32 MeshActors = 0;
	FBox Bounds(ForceInit);
	const FSoftObjectPath ScenePath(Result.ScenePath);

	UUnrealEditorSubsystem* EditorSubsystem = GEditor ? GEditor->GetEditorSubsystem<UUnrealEditorSubsystem>() : nullptr;
	UWorld* World = EditorSubsystem ? EditorSubsystem->GetEditorWorld() : nullptr;
	if (World)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			++LevelActors;
		}
		for (TActorIterator<ADatasmithSceneActor> It(World); It; ++It)
		{
			++SceneActors;
			if (!It->Scene || FSoftObjectPath(It->Scene.Get()) != ScenePath)
			{
				continue;
			}
			++OwnSceneActors;
			for (const TPair<FName, TSoftObjectPtr<AActor>>& Pair : It->RelatedActors)
			{
				const AActor* Actor = Pair.Value.Get();
				if (Actor && Actor->FindComponentByClass<UStaticMeshComponent>())
				{
					++MeshActors;
					Bounds += Actor->GetComponentsBoundingBox(/*bNonColliding*/ true);
				}
			}
		}
	}

	int32 ScheduleActors = 0;
	int32 TaggedActors = 0;
	const FString ScheduleClass = S.ScheduleActorClassName.TrimStartAndEnd();
	if (World && !ScheduleClass.IsEmpty())
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->GetClass()->GetName() == ScheduleClass)
			{
				++ScheduleActors;
			}
			if (S.bScheduleAnimationSupport && S.ScheduleActorTags.ContainsByPredicate([&It](const FName& Tag) { return It->ActorHasTag(Tag); }))
			{
				++TaggedActors;
			}
		}
	}
	// Schedule checks only apply to models that use schedule materials, so other models get no schedule warnings.
	Result.Counters.Add(TEXT("ScheduleMaterials"), ScheduleMaterials);
	if (S.bScheduleAnimationSupport)
	{
		Result.Counters.Add(TEXT("ScheduleActors"), ScheduleActors);
		Result.Counters.Add(TEXT("ScheduleTaggedActors"), TaggedActors);
		if (ScheduleMaterials > 0 && OwnSceneActors > 0 && ScheduleActors == 0)
		{
			AddWarning(Context.Warnings, FString::Printf(TEXT("%d materials use schedule animation, but there is no %s actor in the level. The importer drops it when the schedule plugin is not enabled in this project; enable that plugin and import again"),
				ScheduleMaterials, *ScheduleClass));
		}
	}
	else if (ScheduleActors > 0 || ScheduleMaterials > 0)
	{
		AddWarning(Context.Warnings, TEXT("This model uses schedule animation, but Schedule Animation Support is off. Turn it on for the next import if the schedule should still play"));
	}

	if (LevelActors > LargeLevelActorCount)
	{
		AddWarning(Context.Warnings, FString::Printf(TEXT("The level has %d actors. Levels this large are slow to save and load and can reach engine size limits; consider exporting the model in parts"), LevelActors));
	}

	if (OwnSceneActors == 0)
	{
		AddWarning(Context.Warnings, TEXT("The open level has no Datasmith scene actor for this model; level checks were skipped"));
	}
	else if (OwnSceneActors > 1)
	{
		AddWarning(Context.Warnings, FString::Printf(TEXT("The open level has %d scene actors for this model; expected 1"), OwnSceneActors));
	}

	AddListWarning(Context.Warnings, TEXT("meshes with Nanite off"), NaniteOff);
	AddListWarning(Context.Warnings, TEXT("meshes still with simple collision shapes"), SimpleLeft);
	if (S.bEnableNanite && !bKeepTranslucent)
	{
		AddListWarning(Context.Warnings, TEXT("translucent materials are on Nanite meshes with no masked Nanite Override Material, so Nanite does not draw those parts. Give the material or its parent a masked override, or import with True translucency"), MeshUse.WithoutOverride);
	}
	AddListWarning(Context.Warnings, TEXT("parent materials outside the model folder are not set Used With Nanite. The editor sets it the first time they draw, but a packaged build can show the default material until the parent is saved with it"), ExternalNoNanite);
	AddListWarning(Context.Warnings, TEXT("parent materials outside the model folder are used by instanced actors but are not set Used With Instanced Static Meshes. A packaged build can show the default material on those actors until the parent is saved with it"),
		MCAssess::FindOutsideParentsWithoutInstancedUsage(Context.Folder));
	AddListWarning(Context.Warnings, TEXT("textures still over the size cap"), OverCap);
	AddListWarning(Context.Warnings, FString::Printf(TEXT("meshes have over %lld triangles; very large meshes are slow to build and save"), LargeMeshTriangles), HugeMeshes);
	AddListWarning(Context.Warnings, TEXT("meshes are over 100 km across, which usually means stray geometry far from the model"), FarMeshes);

	Result.Counters.Add(TEXT("LevelActors"), LevelActors);
	Result.Counters.Add(TEXT("SceneActors"), SceneActors);
	Result.Counters.Add(TEXT("ModelMeshActors"), MeshActors);
	Result.Counters.Add(TEXT("Meshes"), Meshes.Num());
	Result.Counters.Add(TEXT("Materials"), Materials.Num());
	Result.Counters.Add(TEXT("MaterialInstances"), InstanceCount);
	Result.Counters.Add(TEXT("Textures"), Textures.Num());
	Result.Counters.Add(TEXT("NaniteOff"), NaniteOff.Num());
	Result.Counters.Add(TEXT("SimpleCollisionLeft"), SimpleLeft.Num());
	Result.Counters.Add(TEXT("Translucent"), Translucent.Num());
	Result.Counters.Add(TEXT("TexturesOverCap"), OverCap.Num());
	Result.Counters.Add(TEXT("MeshesWithTranslucentMaterial"), MeshUse.Translucent.Num());
	Result.Counters.Add(TEXT("TranslucentWithoutNaniteOverride"), MeshUse.WithoutOverride.Num());
	Result.Counters.Add(TEXT("ExternalParentsWithoutNanite"), ExternalNoNanite.Num());
	Result.Bounds = Bounds;

	if (S.bEnableNanite && MeshUse.Translucent.Num() > 0)
	{
		if (bKeepTranslucent)
		{
			Result.Notes.Add(FString::Printf(TEXT("Translucent materials: True translucency. %d meshes that use a translucent material were left off Nanite so they draw as glass, on %d components in the level. Every other mesh uses Nanite."),
				MeshUse.Translucent.Num(), MeshUse.Components));
			if (MeshUse.Mixed.Num() > 0)
			{
				Result.Notes.Add(FString::Printf(TEXT("%d of those meshes also have opaque parts, which are off Nanite with them. Choose Masked on the Re-import section to keep whole meshes on Nanite."), MeshUse.Mixed.Num()));
			}
		}
		else
		{
			Result.Notes.Add(FString::Printf(TEXT("Translucent materials: Masked. %d meshes that use a translucent material are on Nanite, on %d components in the level. %s The translucent original is still used by anything off Nanite."),
				MeshUse.Translucent.Num(), MeshUse.Components,
				MeshUse.WithoutOverride.Num() == 0
					? TEXT("Each of their translucent materials has a masked, dithered copy that Nanite draws.")
					: *FString::Printf(TEXT("%d of their translucent materials have no masked copy and are listed in the warnings; the rest draw with a masked, dithered copy."), MeshUse.WithoutOverride.Num())));
		}
	}

	if (!bKeepTranslucent)
	{
		const int32 Made = Context.Counters.FindRef(TEXT("MaskedCopiesMade"));
		const int32 Reused = Context.Counters.FindRef(TEXT("MaskedCopiesReused"));
		const int32 Failed = Context.Counters.FindRef(TEXT("MaskedCopiesFailed"));
		if (Made + Reused + Failed > 0)
		{
			Result.Notes.Add(FString::Printf(TEXT("Masked copies: %d made, %d reused from an earlier run, %d failed."), Made, Reused, Failed));
		}
	}

	if (S.bScheduleAnimationSupport && (ScheduleMaterials > 0 || ScheduleActors > 0))
	{
		const UMaterialFunctionInterface* Function = nullptr;
		for (UMaterial* Material : Materials)
		{
			if (const UMaterialExpressionMaterialFunctionCall* Call = MCSchedule::FindCall(Material, S))
			{
				Function = Call->MaterialFunction;
				break;
			}
		}
		Result.Notes.Add(MCSchedule::FindPlugin(S, Function).Describe());
	}
	if (S.bAssessInstancing && OwnSceneActors > 0)
	{
		const FMCAssessment Assessment = MCAssess::Run(Context.Folder, S);
		Result.Notes.Append(Assessment.Lines);
		Result.Counters.Append(Assessment.Counters);
	}

	Stage.Total = Meshes.Num() + Materials.Num() + InstanceCount + Textures.Num();
	Stage.Detail = FString::Printf(TEXT("%d meshes, %d materials, %d instances, %d textures, %d mesh actors"),
		Meshes.Num(), Materials.Num(), InstanceCount, Textures.Num(), MeshActors);
	if (Bounds.IsValid)
	{
		const FVector Size = Bounds.GetSize() / 100.0;
		Stage.Detail += FString::Printf(TEXT(", %.1f x %.1f x %.1f m"), Size.X, Size.Y, Size.Z);
	}
}

void CheckSelfContained(const FString& Folder, TArray<FString>& Warnings)
{
	IAssetRegistry& AssetRegistry = MCModels::Registry();
	AssetRegistry.ScanPathsSynchronous({ Folder }, /*bForceRescan*/ true);

	FARFilter Filter;
	Filter.PackagePaths.Add(FName(*Folder));
	Filter.bRecursivePaths = true;
	TArray<FAssetData> Assets;
	AssetRegistry.GetAssets(Filter, Assets);

	TSet<FName> Seen;
	TArray<FString> Offenders;
	for (const FAssetData& Asset : Assets)
	{
		if (Seen.Contains(Asset.PackageName))
		{
			continue;
		}
		Seen.Add(Asset.PackageName);

		TArray<FName> Dependencies;
		AssetRegistry.GetDependencies(Asset.PackageName, Dependencies, UE::AssetRegistry::EDependencyCategory::Package);
		for (const FName& Dependency : Dependencies)
		{
			if (Dependency.ToString().StartsWith(TEXT("/Game/")))
			{
				Offenders.Add(FString::Printf(TEXT("%s -> %s"), *Asset.PackageName.ToString(), *Dependency.ToString()));
			}
		}
	}
	AddListWarning(Warnings, TEXT("references to project content, so the folder cannot be copied on its own"), Offenders);
}
}
