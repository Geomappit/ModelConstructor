// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#include "MCAssess.h"
#include "MCPasses.h"
#include "MCSettings.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DatasmithAssetUserData.h"
#include "DatasmithContentBlueprintLibrary.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "StaticMeshComponentLODInfo.h"
#include "StaticMeshResources.h"
#include "Subsystems/UnrealEditorSubsystem.h"

namespace MCAssess
{
namespace
{
	UWorld* EditorWorld()
	{
		UUnrealEditorSubsystem* Subsystem = GEditor ? GEditor->GetEditorSubsystem<UUnrealEditorSubsystem>() : nullptr;
		return Subsystem ? Subsystem->GetEditorWorld() : nullptr;
	}

	bool IsUnder(const UObject* Object, const FString& Folder)
	{
		return Object && Object->GetOutermost()->GetName().StartsWith(Folder + TEXT("/"));
	}

	/** Calls Visit for every static mesh component in the level whose mesh is under Folder. */
	void ForEachModelComponent(UWorld* World, const FString& Folder, TFunctionRef<void(AActor&, UStaticMeshComponent&, int32 MeshComponentsOnActor)> Visit)
	{
		TInlineComponentArray<UStaticMeshComponent*> Components;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			Components.Reset();
			It->GetComponents(Components);
			for (UStaticMeshComponent* Component : Components)
			{
				if (Component && IsUnder(Component->GetStaticMesh(), Folder))
				{
					Visit(**It, *Component, Components.Num());
				}
			}
		}
	}

	bool IsTranslucent(const UMaterialInterface* Material)
	{
		if (!Material)
		{
			return false;
		}
		const EBlendMode Mode = Material->GetBlendMode();
		return Mode != BLEND_Opaque && Mode != BLEND_Masked;
	}

	/** Two components can share one instanced component only when everything here matches. */
	struct FGroupKey
	{
		const UStaticMesh* Mesh = nullptr;
		TArray<const UMaterialInterface*> Materials;
		TArray<FName> ActorTags;
		TArray<FName> ComponentTags;
		FName CollisionProfile;
		uint8 Mobility = 0;
		bool bCastShadow = false;
		/** A mirrored transform flips the winding, which instances of an unmirrored mesh cannot share. */
		bool bMirrored = false;

		bool operator==(const FGroupKey& Other) const
		{
			return Mesh == Other.Mesh && Mobility == Other.Mobility && bCastShadow == Other.bCastShadow && bMirrored == Other.bMirrored
				&& CollisionProfile == Other.CollisionProfile && Materials == Other.Materials && ActorTags == Other.ActorTags && ComponentTags == Other.ComponentTags;
		}

		friend uint32 GetTypeHash(const FGroupKey& Key)
		{
			uint32 Hash = HashCombine(GetTypeHash(Key.Mesh), GetTypeHash(Key.CollisionProfile));
			Hash = HashCombine(Hash, (Key.Mobility << 2) | (Key.bCastShadow ? 2 : 0) | (Key.bMirrored ? 1 : 0));
			for (const UMaterialInterface* Material : Key.Materials)
			{
				Hash = HashCombine(Hash, GetTypeHash(Material));
			}
			for (const FName& Tag : Key.ActorTags)
			{
				Hash = HashCombine(Hash, GetTypeHash(Tag));
			}
			for (const FName& Tag : Key.ComponentTags)
			{
				Hash = HashCombine(Hash, GetTypeHash(Tag));
			}
			return Hash;
		}
	};

	struct FGroup
	{
		int32 Members = 0;
		/** Members that are the only mesh component on their actor, so instancing them removes the actor. */
		int32 SoleMembers = 0;
	};

	struct FMeshSplit
	{
		int64 Opaque = 0;
		int64 Translucent = 0;
		bool bKnown = false;
	};

	/** Triangles per blend type, from LOD 0 sections scaled to the source triangle count. Nanite keeps the source, LOD 0 is its fallback. */
	FMeshSplit SplitTriangles(const UStaticMesh* Mesh, const UStaticMeshComponent& Component)
	{
		FMeshSplit Split;
		const FStaticMeshRenderData* RenderData = Mesh->IsCompiling() ? nullptr : Mesh->GetRenderData();
		if (!RenderData || RenderData->LODResources.Num() == 0)
		{
			return Split;
		}
		int64 Opaque = 0;
		int64 Translucent = 0;
		for (const FStaticMeshSection& Section : RenderData->LODResources[0].Sections)
		{
			(IsTranslucent(Component.GetMaterial(Section.MaterialIndex)) ? Translucent : Opaque) += Section.NumTriangles;
		}
		const int64 Total = Opaque + Translucent;
		if (Total <= 0)
		{
			return Split;
		}
		const double Scale = static_cast<double>(FMath::Max<int64>(MCPasses::SourceTriangles(Mesh), Total)) / static_cast<double>(Total);
		Split.Opaque = FMath::RoundToInt64(Opaque * Scale);
		Split.Translucent = FMath::RoundToInt64(Translucent * Scale);
		Split.bKnown = true;
		return Split;
	}

	FString Number(int64 Value)
	{
		return FText::AsNumber(Value).ToString();
	}

	bool TagListHas(const TArray<FName>& Tags, const AActor& Actor, TFunctionRef<bool(const FString&)> Matches)
	{
		for (const FName& Tag : Tags)
		{
			if (Matches(Tag.ToString()) && Actor.ActorHasTag(Tag))
			{
				return true;
			}
		}
		return false;
	}
}

FMCAssessment Run(const FString& Folder, const UMCSettings& Settings)
{
	FMCAssessment Out;
	UWorld* World = EditorWorld();
	if (!World)
	{
		Out.Error = TEXT("No level is open in the editor.");
		return Out;
	}

	const int32 MinimumGroup = FMath::Max(2, Settings.InstancingMinimumGroupSize);
	const bool bSchedule = Settings.bScheduleAnimationSupport;
	const FName TransformKey(*Settings.ScheduleTransformMetadataKey.TrimStartAndEnd());

	TMap<FGroupKey, FGroup> Groups;
	TMap<const UStaticMesh*, FMeshSplit> Splits;
	TSet<const AActor*> Actors;
	TSet<const UStaticMesh*> MixedOnInstanced;
	int32 Components = 0;
	int32 InstancedComponents = 0;
	int64 Instances = 0;
	int32 ExportInstancedActors = 0;
	int32 Clustered = 0;
	int32 Moved = 0;
	int32 Painted = 0;
	int32 MixedComponents = 0;
	int32 TranslucentComponents = 0;

	ForEachModelComponent(World, Folder, [&](AActor& Actor, UStaticMeshComponent& Component, int32 MeshComponentsOnActor)
	{
		++Components;
		const UStaticMesh* Mesh = Component.GetStaticMesh();
		bool bActorSeen = false;
		Actors.Add(&Actor, &bActorSeen);

		FMeshSplit* Split = Splits.Find(Mesh);
		if (!Split)
		{
			Split = &Splits.Add(Mesh, SplitTriangles(Mesh, Component));
		}
		const bool bMixed = Split->Opaque > 0 && Split->Translucent > 0;
		MixedComponents += bMixed ? 1 : 0;
		TranslucentComponents += (Split->Opaque == 0 && Split->Translucent > 0) ? 1 : 0;

		if (const UInstancedStaticMeshComponent* Instanced = Cast<UInstancedStaticMeshComponent>(&Component))
		{
			++InstancedComponents;
			Instances += Instanced->GetInstanceCount();
			if (bMixed)
			{
				MixedOnInstanced.Add(Mesh);
			}
			if (!bActorSeen && bSchedule && TagListHas(Settings.ScheduleActorTags, Actor, [](const FString& Tag) { return Tag.Contains(TEXT("Instanced")); }))
			{
				++ExportInstancedActors;
			}
			return;
		}
		if (bSchedule && TagListHas(Settings.ScheduleActorTags, Actor, [](const FString& Tag) { return Tag.Contains(TEXT("Cluster")) && !Tag.Contains(TEXT("Unclustered")); }))
		{
			++Clustered;
			return;
		}
		if (bSchedule && !TransformKey.IsNone())
		{
			const UDatasmithAssetUserData* UserData = UDatasmithContentBlueprintLibrary::GetDatasmithUserData(&Actor);
			const FString* Value = UserData ? UserData->MetaData.Find(TransformKey) : nullptr;
			if (Value && !Value->IsEmpty())
			{
				++Moved;
				return;
			}
		}
		if (Component.LODData.Num() > 0 && Component.LODData[0].OverrideVertexColors != nullptr)
		{
			++Painted;
			return;
		}

		FGroupKey Key;
		Key.Mesh = Mesh;
		for (int32 Index = 0; Index < Component.GetNumMaterials(); ++Index)
		{
			Key.Materials.Add(Component.GetMaterial(Index));
		}
		Key.ActorTags = Actor.Tags;
		Key.ActorTags.Sort(FNameLexicalLess());
		Key.ComponentTags = Component.ComponentTags;
		Key.ComponentTags.Sort(FNameLexicalLess());
		Key.CollisionProfile = Component.GetCollisionProfileName();
		Key.Mobility = static_cast<uint8>(Component.Mobility);
		Key.bCastShadow = Component.CastShadow;
		Key.bMirrored = Component.GetComponentTransform().GetDeterminant() < 0.f;

		FGroup& Group = Groups.FindOrAdd(MoveTemp(Key));
		++Group.Members;
		Group.SoleMembers += MeshComponentsOnActor == 1 ? 1 : 0;
	});

	Out.bSucceeded = true;
	if (Components == 0)
	{
		Out.Verdict = TEXT("The open level has no mesh components from this model, so there is nothing to assess.");
		Out.Lines.Add(Out.Verdict);
		return Out;
	}

	struct FCandidate
	{
		FString Name;
		int32 Members = 0;
	};
	TArray<FCandidate> Candidates;
	int32 CandidateComponents = 0;
	int32 SmallGroupComponents = 0;
	int32 ActorsRemoved = 0;
	for (const TPair<FGroupKey, FGroup>& Pair : Groups)
	{
		if (Pair.Value.Members < MinimumGroup)
		{
			SmallGroupComponents += Pair.Value.Members;
			continue;
		}
		CandidateComponents += Pair.Value.Members;
		ActorsRemoved += FMath::Max(0, Pair.Value.SoleMembers - 1);
		Candidates.Add({ Pair.Key.Mesh->GetName(), Pair.Value.Members });
	}
	Candidates.Sort([](const FCandidate& A, const FCandidate& B) { return A.Members != B.Members ? A.Members > B.Members : A.Name < B.Name; });

	int32 MixedMeshes = 0;
	int32 TranslucentMeshes = 0;
	int32 UnknownMeshes = 0;
	int64 MixedOpaque = 0;
	int64 MixedTranslucent = 0;
	int64 FullyTranslucent = 0;
	int64 ModelTriangles = 0;
	for (const TPair<const UStaticMesh*, FMeshSplit>& Pair : Splits)
	{
		const FMeshSplit& Split = Pair.Value;
		ModelTriangles += Split.Opaque + Split.Translucent;
		if (!Split.bKnown)
		{
			++UnknownMeshes;
		}
		else if (Split.Opaque > 0 && Split.Translucent > 0)
		{
			++MixedMeshes;
			MixedOpaque += Split.Opaque;
			MixedTranslucent += Split.Translucent;
		}
		else if (Split.Translucent > 0)
		{
			++TranslucentMeshes;
			FullyTranslucent += Split.Translucent;
		}
	}

	const int32 Percent = FMath::RoundToInt(100.0 * CandidateComponents / Components);
	const int32 ActorsNow = Actors.Num();
	const int32 ActorsAfter = ActorsNow - ActorsRemoved;
	Out.bWorthwhile = Percent >= Settings.InstancingWorthwhilePercent && Candidates.Num() > 0;

	if (Out.bWorthwhile)
	{
		Out.Verdict = FString::Printf(TEXT("Instancing is worth doing: %d%% of the model's mesh components repeat a mesh, and instancing them would leave about %s actors instead of %s."),
			Percent, *Number(ActorsAfter), *Number(ActorsNow));
	}
	else if (InstancedComponents > 0 && Candidates.Num() == 0)
	{
		Out.Verdict = TEXT("The model is already instanced where it can be. Nothing more to gain.");
	}
	else
	{
		Out.Verdict = FString::Printf(TEXT("Instancing is not worth doing: only %d%% of the model's mesh components repeat a mesh often enough, under the %d%% set in the template."),
			Percent, Settings.InstancingWorthwhilePercent);
	}

	TArray<FString>& L = Out.Lines;
	L.Add(TEXT("Instancing assessment. Read only: nothing in the model was changed."));
	L.Add(Out.Verdict);
	L.Add(FString::Printf(TEXT("Model in the open level: %s mesh components on %s actors."), *Number(Components), *Number(ActorsNow)));
	if (InstancedComponents > 0)
	{
		L.Add(FString::Printf(TEXT("Already instanced: %s components holding %s instances."), *Number(InstancedComponents), *Number(Instances)));
	}
	L.Add(FString::Printf(TEXT("Could be instanced: %s components in %s groups of %d or more that share a mesh, materials, tags, shadow and collision settings."),
		*Number(CandidateComponents), *Number(Candidates.Num()), MinimumGroup));
	if (Candidates.Num() > 0)
	{
		TArray<FString> Top;
		for (int32 Index = 0; Index < FMath::Min(5, Candidates.Num()); ++Index)
		{
			Top.Add(FString::Printf(TEXT("%s x %s"), *Candidates[Index].Name, *Number(Candidates[Index].Members)));
		}
		L.Add(TEXT("Largest groups: ") + FString::Join(Top, TEXT(", ")) + TEXT("."));
	}
	{
		TArray<FString> Parts;
		Parts.Add(FString::Printf(TEXT("%s in groups smaller than %d"), *Number(SmallGroupComponents), MinimumGroup));
		if (Clustered > 0)
		{
			Parts.Add(FString::Printf(TEXT("%s merged into clusters by the export"), *Number(Clustered)));
		}
		if (Moved > 0)
		{
			Parts.Add(FString::Printf(TEXT("%s moved by the schedule"), *Number(Moved)));
		}
		if (Painted > 0)
		{
			Parts.Add(FString::Printf(TEXT("%s with their own vertex colours"), *Number(Painted)));
		}
		L.Add(TEXT("Not candidates: ") + FString::Join(Parts, TEXT(", ")) + TEXT("."));
	}
	if (bSchedule && Out.bWorthwhile)
	{
		L.Add(ExportInstancedActors > 0
			? FString::Printf(TEXT("The export instanced %s actors and left the groups above as single actors. Check the instancing options in the exporting application and export again. Model Constructor does not instance actors itself, because the schedule reads per-instance data only the export can write."), *Number(ExportInstancedActors))
			: FString(TEXT("The export has no instanced actors. Turn instancing on in the exporting application and export again. Model Constructor does not instance actors itself, because the schedule reads per-instance data only the export can write.")));
	}
	else if (Out.bWorthwhile)
	{
		L.Add(TEXT("To act on this, turn instancing on in the exporting application and export again, or merge the groups in the editor. Model Constructor does not instance actors itself."));
	}

	L.Add(TEXT("Translucent geometry. Triangle counts are approximate and count each mesh once, however many components use it."));
	L.Add(FString::Printf(TEXT("Meshes in the level: %s, with about %s triangles."), *Number(Splits.Num() - UnknownMeshes), *Number(ModelTriangles)));
	if (MixedMeshes == 0 && TranslucentMeshes == 0)
	{
		L.Add(TEXT("No mesh in the level draws with a translucent material."));
	}
	else
	{
		if (MixedMeshes > 0)
		{
			L.Add(FString::Printf(TEXT("Mixed meshes, with opaque and translucent parts in one mesh: %s meshes on %s components, about %s opaque and %s translucent triangles."),
				*Number(MixedMeshes), *Number(MixedComponents), *Number(MixedOpaque), *Number(MixedTranslucent)));
		}
		else
		{
			L.Add(TEXT("Mixed meshes, with opaque and translucent parts in one mesh: none."));
		}
		L.Add(FString::Printf(TEXT("Fully translucent meshes: %s meshes on %s components, about %s triangles."), *Number(TranslucentMeshes), *Number(TranslucentComponents), *Number(FullyTranslucent)));
		if (MixedOnInstanced.Num() > 0)
		{
			L.Add(FString::Printf(TEXT("%s mixed meshes are on instanced components. Splitting those needs a matching instanced component for the translucent part."), *Number(MixedOnInstanced.Num())));
		}
		if (Settings.bEnableNanite)
		{
			L.Add(TEXT("Nanite does not draw translucent materials. With True translucency these meshes are left off Nanite and draw in full, opaque parts included. With Masked they stay on Nanite and draw with a masked, dithered copy of the material."));
		}
	}
	if (UnknownMeshes > 0)
	{
		L.Add(FString::Printf(TEXT("%s meshes were still building and were not counted."), *Number(UnknownMeshes)));
	}

	Out.Counters.Add(TEXT("AssessMeshComponents"), Components);
	Out.Counters.Add(TEXT("AssessActors"), ActorsNow);
	Out.Counters.Add(TEXT("AssessActorsAfterInstancing"), ActorsAfter);
	Out.Counters.Add(TEXT("AssessInstancedComponents"), InstancedComponents);
	Out.Counters.Add(TEXT("AssessInstances"), static_cast<int32>(FMath::Min<int64>(Instances, MAX_int32)));
	Out.Counters.Add(TEXT("AssessCandidateGroups"), Candidates.Num());
	Out.Counters.Add(TEXT("AssessCandidateComponents"), CandidateComponents);
	Out.Counters.Add(TEXT("AssessCandidatePercent"), Percent);
	Out.Counters.Add(TEXT("AssessClustered"), Clustered);
	Out.Counters.Add(TEXT("AssessMovedBySchedule"), Moved);
	Out.Counters.Add(TEXT("AssessOwnVertexColours"), Painted);
	Out.Counters.Add(TEXT("MixedMeshes"), MixedMeshes);
	Out.Counters.Add(TEXT("TranslucentMeshes"), TranslucentMeshes);
	Out.Counters.Add(TEXT("MixedMeshComponents"), MixedComponents);
	Out.Counters.Add(TEXT("MixedMeshesOnInstancedComponents"), MixedOnInstanced.Num());
	return Out;
}

namespace
{
	void ForEachInstancedParent(const FString& Folder, TFunctionRef<void(UMaterial&)> Visit)
	{
		UWorld* World = EditorWorld();
		if (!World)
		{
			return;
		}
		TSet<UMaterial*> Seen;
		ForEachModelComponent(World, Folder, [&](AActor&, UStaticMeshComponent& Component, int32)
		{
			if (!Component.IsA<UInstancedStaticMeshComponent>())
			{
				return;
			}
			for (int32 Index = 0; Index < Component.GetNumMaterials(); ++Index)
			{
				UMaterialInterface* Material = Component.GetMaterial(Index);
				UMaterial* Base = Material ? Material->GetMaterial() : nullptr;
				bool bSeen = false;
				if (Base)
				{
					Seen.Add(Base, &bSeen);
					if (!bSeen)
					{
						Visit(*Base);
					}
				}
			}
		});
	}
}

TSet<UMaterial*> FindInstancedParents(const FString& Folder)
{
	TSet<UMaterial*> Out;
	ForEachInstancedParent(Folder, [&](UMaterial& Material)
	{
		if (IsUnder(&Material, Folder))
		{
			Out.Add(&Material);
		}
	});
	return Out;
}

TArray<FString> FindOutsideParentsWithoutInstancedUsage(const FString& Folder)
{
	TArray<FString> Out;
	ForEachInstancedParent(Folder, [&](UMaterial& Material)
	{
		if (!IsUnder(&Material, Folder) && !UMaterialEditingLibrary::HasMaterialUsage(&Material, MATUSAGE_InstancedStaticMeshes))
		{
			Out.Add(Material.GetPathName());
		}
	});
	Out.Sort();
	return Out;
}

FString WriteReport(const FMCAssessment& Assessment, const FString& ModelName)
{
	const FString Directory = FPaths::ProjectSavedDir() / TEXT("ModelConstructor") / TEXT("Reports");
	const FString File = Directory / FString::Printf(TEXT("%s_Assessment_%s.txt"), *FPaths::MakeValidFileName(ModelName, TEXT('_')), *FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")));
	IFileManager::Get().MakeDirectory(*Directory, /*Tree*/ true);
	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("%s, assessed %s"), *ModelName, *FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M"))));
	Lines.Append(Assessment.Lines);
	return FFileHelper::SaveStringArrayToFile(Lines, *File) ? FPaths::ConvertRelativePathToFull(File) : FString();
}
}
