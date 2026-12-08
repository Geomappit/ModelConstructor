// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#include "MCVirtualTextures.h"
#include "MCSettings.h"
#include "MCTranslucent.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialExpressionTextureSampleParameter.h"

namespace MCPasses
{
namespace
{
	using MCTranslucent::IsInFolder;

	/** The sampler type that matches a texture's streaming mode. False when the type has no counterpart. */
	bool MatchingSamplerType(EMaterialSamplerType Type, bool bVirtual, EMaterialSamplerType& Out)
	{
		static const EMaterialSamplerType Pairs[][2] = {
			{ SAMPLERTYPE_Color, SAMPLERTYPE_VirtualColor },
			{ SAMPLERTYPE_Grayscale, SAMPLERTYPE_VirtualGrayscale },
			{ SAMPLERTYPE_Alpha, SAMPLERTYPE_VirtualAlpha },
			{ SAMPLERTYPE_Normal, SAMPLERTYPE_VirtualNormal },
			{ SAMPLERTYPE_Masks, SAMPLERTYPE_VirtualMasks },
			{ SAMPLERTYPE_LinearColor, SAMPLERTYPE_VirtualLinearColor },
			{ SAMPLERTYPE_LinearGrayscale, SAMPLERTYPE_VirtualLinearGrayscale },
		};
		for (const auto& Pair : Pairs)
		{
			if (Type == Pair[0] || Type == Pair[1])
			{
				Out = Pair[bVirtual ? 1 : 0];
				return true;
			}
		}
		return false;
	}

	/**
	 * A virtual texture needs a virtual sampler and a regular texture a regular one, in every material
	 * that samples it. Textures and the samplers they reach are grouped, and a group switches only when
	 * all of it is in the model folder and every sampler type has a counterpart. Anything else is left as
	 * it is, because switching half a group gives the materials sampler errors.
	 */
	FVirtualTexturePlan PlanVirtualTextures(const FString& Folder, bool bVirtual, const TArray<UMaterial*>& Materials,
		const TArray<UMaterialInstanceConstant*>& Instances, const TArray<UTexture2D*>& Textures)
	{
		TArray<int32> Parent;
		TArray<bool> Locked;
		TMap<UObject*, int32> Ids;

		auto Node = [&](UObject* Key) -> int32
		{
			if (const int32* Found = Ids.Find(Key))
			{
				return *Found;
			}
			const int32 Id = Parent.Num();
			Parent.Add(Id);
			Locked.Add(false);
			Ids.Add(Key, Id);
			return Id;
		};
		auto Root = [&](int32 Id) -> int32
		{
			while (Parent[Id] != Id)
			{
				Parent[Id] = Parent[Parent[Id]];
				Id = Parent[Id];
			}
			return Id;
		};
		auto Join = [&](int32 A, int32 B)
		{
			A = Root(A);
			B = Root(B);
			if (A != B)
			{
				Parent[B] = A;
				Locked[A] = Locked[A] || Locked[B];
			}
		};
		auto Lock = [&](int32 Id) { Locked[Root(Id)] = true; };
		auto AddTexture = [&](UTexture* Texture) -> int32
		{
			const int32 Id = Node(Texture);
			if (!Texture->IsA<UTexture2D>() || !IsInFolder(Texture, Folder))
			{
				Lock(Id);
			}
			return Id;
		};

		for (UTexture2D* Texture : Textures)
		{
			AddTexture(Texture);
		}

		TMultiMap<TPair<UMaterial*, FName>, UMaterialExpressionTextureBase*> ByParameter;
		for (UMaterial* Material : Materials)
		{
			for (UMaterialExpression* Expression : Material->GetExpressions())
			{
				UMaterialExpressionTextureBase* Sampler = Cast<UMaterialExpressionTextureBase>(Expression);
				if (!Sampler)
				{
					continue;
				}
				const int32 Id = Node(Sampler);
				EMaterialSamplerType Unused;
				if (!MatchingSamplerType(Sampler->SamplerType, bVirtual, Unused))
				{
					Lock(Id);
				}
				if (UTexture* Texture = Sampler->Texture.Get())
				{
					Join(Id, AddTexture(Texture));
				}
				else
				{
					// An empty sampler draws the engine default texture, which is never virtual.
					Lock(Id);
				}
				if (const UMaterialExpressionTextureSampleParameter* Param = Cast<UMaterialExpressionTextureSampleParameter>(Sampler))
				{
					ByParameter.Add(TPair<UMaterial*, FName>(Material, Param->ParameterName), Sampler);
				}
			}
		}

		for (UMaterialInstanceConstant* Instance : Instances)
		{
			UMaterial* Base = Instance->GetMaterial();
			const bool bLocalBase = IsInFolder(Base, Folder);
			for (const FTextureParameterValue& Value : Instance->TextureParameterValues)
			{
				UTexture* Texture = Value.ParameterValue.Get();
				if (!Texture)
				{
					continue;
				}
				const int32 TextureId = AddTexture(Texture);
				TArray<UMaterialExpressionTextureBase*> Targets;
				if (bLocalBase && Value.ParameterInfo.Association == EMaterialParameterAssociation::GlobalParameter)
				{
					ByParameter.MultiFind(TPair<UMaterial*, FName>(Base, Value.ParameterInfo.Name), Targets);
				}
				if (Targets.Num() == 0)
				{
					// The sampler is in a parent outside the folder, or in a layer or function this pass does not edit.
					Lock(TextureId);
					continue;
				}
				for (UMaterialExpressionTextureBase* Sampler : Targets)
				{
					Join(TextureId, Node(Sampler));
				}
			}
		}

		FVirtualTexturePlan Plan;
		for (const TPair<UObject*, int32>& Pair : Ids)
		{
			UTexture* Texture = Cast<UTexture>(Pair.Key);
			if (Locked[Root(Pair.Value)])
			{
				if (Texture && IsInFolder(Texture, Folder) && static_cast<bool>(Texture->VirtualTextureStreaming) != bVirtual)
				{
					Plan.Locked.Add(Texture->GetName());
				}
				continue;
			}
			if (Texture)
			{
				Plan.Textures.Add(Texture);
			}
			else if (UMaterialExpressionTextureBase* Sampler = Cast<UMaterialExpressionTextureBase>(Pair.Key))
			{
				EMaterialSamplerType Target;
				if (MatchingSamplerType(Sampler->SamplerType, bVirtual, Target) && Target != Sampler->SamplerType)
				{
					Plan.Samplers.Add(Sampler, Target);
				}
			}
		}
		Plan.Locked.Sort();
		return Plan;
	}
}

bool ProjectUsesVirtualTextures()
{
	const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VirtualTextures"));
	return Variable && Variable->GetInt() != 0;
}

FVirtualTexturePlan PlanVirtualTexturesFor(const FContext& Context, const TArray<UMaterial*>& Materials,
	const TArray<UMaterialInstanceConstant*>& Instances, const TArray<UTexture2D*>& Textures)
{
	const bool bVirtual = Context.Settings.bVirtualTextureStreaming;
	if (bVirtual && !ProjectUsesVirtualTextures())
	{
		return {};
	}
	return PlanVirtualTextures(Context.Folder, bVirtual, Materials, Instances, Textures);
}
}
