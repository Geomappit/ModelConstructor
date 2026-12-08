// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#include "MCPasses.h"
#include "MCModels.h"
#include "MCRun.h"
#include "MCSettings.h"
#include "MCVirtualTextures.h"
#include "AssetCompilingManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/StaticMeshComponent.h"
#include "DatasmithScene.h"
#include "DatasmithSceneActor.h"
#include "DistanceFieldAtlas.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
// 5.6 declares the card build queue in MeshCardBuild.h, earlier versions in MeshCardRepresentation.h.
#if __has_include("MeshCardBuild.h")
#include "MeshCardBuild.h"
#else
#include "MeshCardRepresentation.h"
#endif
#include "Misc/ScopedSlowTask.h"
#include "PhysicsEngine/BodySetup.h"
#include "ShaderCompiler.h"
#include "StaticMeshCompiler.h"
#include "Subsystems/UnrealEditorSubsystem.h"
#include "TextureCompiler.h"
#include "UObject/SoftObjectPath.h"

#define LOCTEXT_NAMESPACE "ModelConstructor"

namespace MCPasses
{
namespace
{
	constexpr int32 MaxNamesPerWarning = 10;

	FString JoinNames(const TArray<FString>& Names)
	{
		if (Names.Num() <= MaxNamesPerWarning)
		{
			return FString::Join(Names, TEXT(", "));
		}
		TArray<FString> Head(Names.GetData(), MaxNamesPerWarning);
		return FString::Printf(TEXT("%s and %d more"), *FString::Join(Head, TEXT(", ")), Names.Num() - MaxNamesPerWarning);
	}

	/**
	 * Each pass picks assets, checks them (Needs) and fixes them (Apply). Needs must not change the
	 * asset, so a second run over the same folder reports everything as already OK.
	 */
	template <typename T>
	void RunAssetPass(FMCStageResult& Stage, const TArray<T*>& Assets, TFunctionRef<bool(T*)> Needs, TFunctionRef<void(T*)> Apply)
	{
		Stage.Total += Assets.Num();

		FScopedSlowTask Task(static_cast<float>(Assets.Num()), FText::FromString(Stage.Name));
		for (int32 Index = 0; Index < Assets.Num(); ++Index)
		{
			Task.EnterProgressFrame(1.f, FText::FromString(FString::Printf(TEXT("%s %d/%d"), *Stage.Name, Index + 1, Assets.Num())));
			if (Task.ShouldCancel())
			{
				Stage.State = EMCStageState::Cancelled;
				return;
			}

			T* Asset = Assets[Index];
			if (Needs(Asset))
			{
				Apply(Asset);
				++Stage.Changed;
			}
			else
			{
				++Stage.AlreadyOk;
			}
		}
	}
}

void AddWarning(TArray<FString>& Warnings, const FString& Message)
{
	UE_LOG(LogModelConstructor, Warning, TEXT("%s"), *Message);
	Warnings.Add(Message);
}

void AddListWarning(TArray<FString>& Warnings, const FString& What, const TArray<FString>& Names)
{
	if (Names.Num() > 0)
	{
		AddWarning(Warnings, FString::Printf(TEXT("%d %s: %s"), Names.Num(), *What, *JoinNames(Names)));
	}
}

void SetCountDetail(FMCStageResult& Stage)
{
	if (Stage.Detail.IsEmpty())
	{
		Stage.Detail = FString::Printf(TEXT("%d changed, %d already correct"), Stage.Changed, Stage.AlreadyOk);
	}
}

TArray<FAssetData> FindAssets(const FString& Folder, const UClass* Class)
{
	FARFilter Filter;
	Filter.PackagePaths.Add(FName(*Folder));
	Filter.bRecursivePaths = true;
	Filter.ClassPaths.Add(Class->GetClassPathName());
	Filter.bRecursiveClasses = true;

	TArray<FAssetData> Found;
	MCModels::Registry().GetAssets(Filter, Found);
	Found.Sort([](const FAssetData& A, const FAssetData& B) { return A.PackageName.LexicalLess(B.PackageName); });
	return Found;
}

void RunTexture(const FContext& Context, FMCStageResult& Stage)
{
	const int32 Cap = Context.Settings.MaxTextureSize;
	const bool bVirtual = Context.Settings.bVirtualTextureStreaming;
	const int32 BatchSize = FMath::Max(1, Context.Settings.TextureBatchSize);
	FProperty* VirtualProperty = FindFProperty<FProperty>(UTexture::StaticClass(), TEXT("VirtualTextureStreaming"));
	FProperty* SizeProperty = FindFProperty<FProperty>(UTexture::StaticClass(), TEXT("MaxTextureSize"));

	// Uses the source size, because a texture that is still compiling reports a placeholder size.
	auto NeedsCap = [Cap](const UTexture2D* Texture)
	{
		if (Cap <= 0 || !Texture->Source.IsValid())
		{
			return false;
		}
		const int64 Largest = FMath::Max<int64>(Texture->Source.GetSizeX(), Texture->Source.GetSizeY());
		const bool bLimitMissing = Texture->MaxTextureSize <= 0 || Texture->MaxTextureSize > Cap;
		return Largest > Cap && bLimitMissing;
	};

	// Each batch is waited for before the next starts, so only a batch of texture builds is in memory at once.
	TArray<UTexture*> Batch;
	auto FinishBatch = [&Batch]()
	{
		if (Batch.Num() > 0)
		{
			FTextureCompilingManager::Get().FinishCompilation(Batch);
			Batch.Reset();
		}
	};

	const TArray<UTexture2D*> Textures = LoadAssets<UTexture2D>(Context.Folder);
	const FVirtualTexturePlan Plan = PlanVirtualTexturesFor(Context, LoadAssets<UMaterial>(Context.Folder),
		LoadAssets<UMaterialInstanceConstant>(Context.Folder), Textures);
	if (bVirtual && !ProjectUsesVirtualTextures())
	{
		AddWarning(Context.Warnings, TEXT("Virtual Texture Streaming is on in the template, but virtual textures are off in this project, so no texture was switched. Turn on Enable virtual texture support in Project Settings and run again"));
	}
	AddListWarning(Context.Warnings, TEXT("textures kept their virtual texture setting because a material outside the model folder, or a sampler with no matching type, also uses them"), Plan.Locked);

	auto NeedsVirtual = [&Plan, bVirtual](UTexture2D* Texture)
	{
		return Plan.Textures.Contains(Texture) && static_cast<bool>(Texture->VirtualTextureStreaming) != bVirtual;
	};

	RunAssetPass<UTexture2D>(Stage, Textures,
		[&](UTexture2D* Texture)
		{
			return NeedsCap(Texture) || NeedsVirtual(Texture);
		},
		[&](UTexture2D* Texture)
		{
			const bool bVirtualChanges = NeedsVirtual(Texture);
			Texture->Modify();
			if (NeedsCap(Texture))
			{
				Texture->MaxTextureSize = Cap;
			}
			if (bVirtualChanges)
			{
				Texture->VirtualTextureStreaming = bVirtual;
			}

			// Naming the changed property keeps the update small: only a streaming change updates the materials using the texture.
			FPropertyChangedEvent Event(bVirtualChanges ? VirtualProperty : SizeProperty);
			Texture->PostEditChangeProperty(Event);

			Batch.Add(Texture);
			if (Batch.Num() >= BatchSize)
			{
				FinishBatch();
			}
		});
	FinishBatch();

	SetCountDetail(Stage);
}

void FinishBuilds(FMCStageResult& Stage)
{
	FAssetCompilingManager& Manager = FAssetCompilingManager::Get();
	const int32 Remaining = Manager.GetNumRemainingAssets();
	Stage.Total = Remaining;
	Stage.Detail = FString::Printf(TEXT("%d assets were still building"), Remaining);
	if (Remaining <= 0)
	{
		return;
	}

	// Distance fields and mesh cards are queued after each mesh build finishes, so a finished
	// mesh batch can still leave them pending. Waiting on each queue in turn shows which one the
	// time went to.
	TArray<FString> Parts;
	auto Wait = [&Parts](const TCHAR* Label, int32 Count, TFunctionRef<void()> Finish)
	{
		if (Count <= 0)
		{
			return;
		}
		const double Start = FPlatformTime::Seconds();
		Finish();
		Parts.Add(FString::Printf(TEXT("%s %d (%.1f s)"), Label, Count, FPlatformTime::Seconds() - Start));
	};

	FStaticMeshCompilingManager& MeshCompiler = FStaticMeshCompilingManager::Get();
	Wait(TEXT("meshes"), MeshCompiler.GetNumRemainingMeshes(), [&MeshCompiler]() { MeshCompiler.FinishAllCompilation(); });

	FTextureCompilingManager& TextureCompiler = FTextureCompilingManager::Get();
	Wait(TEXT("textures"), TextureCompiler.GetNumRemainingTextures(), [&TextureCompiler]() { TextureCompiler.FinishAllCompilation(); });

	if (GDistanceFieldAsyncQueue)
	{
		Wait(TEXT("distance fields"), GDistanceFieldAsyncQueue->GetNumOutstandingTasks(), []() { GDistanceFieldAsyncQueue->BlockUntilAllBuildsComplete(); });
	}
	if (GCardRepresentationAsyncQueue)
	{
		Wait(TEXT("mesh cards"), GCardRepresentationAsyncQueue->GetNumOutstandingTasks(), []() { GCardRepresentationAsyncQueue->BlockUntilAllBuildsComplete(); });
	}
	if (GShaderCompilingManager)
	{
		Wait(TEXT("shader jobs"), GShaderCompilingManager->GetNumRemainingJobs(), []() { GShaderCompilingManager->FinishAllCompilation(); });
	}
	Wait(TEXT("other"), Manager.GetNumRemainingAssets(), [&Manager]() { Manager.FinishAllCompilation(); });

	if (Parts.Num() > 0)
	{
		Stage.Detail += TEXT(": ") + FString::Join(Parts, TEXT(", "));
	}
	UE_LOG(LogModelConstructor, Log, TEXT("%s"), *Stage.Detail);
}
}

#undef LOCTEXT_NAMESPACE
