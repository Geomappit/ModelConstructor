// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Map.h"
#include "Containers/Set.h"
#include "MCPasses.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionTextureBase.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Engine/Texture2D.h"

namespace MCPasses
{
	/** Whether virtual texture support is on in the project. */
	bool ProjectUsesVirtualTextures();

	/** Textures and samplers that can be switched to the requested streaming mode. */
	struct FVirtualTexturePlan
	{
		TSet<UTexture*> Textures;
		TMap<UMaterialExpressionTextureBase*, EMaterialSamplerType> Samplers;
		TArray<FString> Locked;
	};

	/** Builds the plan for a pass, or an empty one when virtual textures are asked for but the project has them off. */
	FVirtualTexturePlan PlanVirtualTexturesFor(const FContext& Context, const TArray<UMaterial*>& Materials,
		const TArray<UMaterialInstanceConstant*>& Instances, const TArray<UTexture2D*>& Textures);
}
