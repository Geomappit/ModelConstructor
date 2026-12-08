// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMesh.h"
#include "Misc/EngineVersionComparison.h"

// 5.7 deprecated direct access to UStaticMesh::NaniteSettings and replaced bPreserveArea with the
// ShapePreservation enum, so all Nanite settings access goes through here.
namespace MCNanite
{
	inline const FMeshNaniteSettings& Get(const UStaticMesh* Mesh)
	{
#if UE_VERSION_OLDER_THAN(5, 7, 0)
		return Mesh->NaniteSettings;
#else
		return Mesh->GetNaniteSettings();
#endif
	}

	inline void Set(UStaticMesh* Mesh, const FMeshNaniteSettings& Settings)
	{
#if UE_VERSION_OLDER_THAN(5, 7, 0)
		Mesh->NaniteSettings = Settings;
#else
		Mesh->SetNaniteSettings(Settings);
#endif
	}

	inline void SetPreserveArea(FMeshNaniteSettings& Settings, bool bPreserveArea)
	{
#if UE_VERSION_OLDER_THAN(5, 7, 0)
		Settings.bPreserveArea = bPreserveArea;
#else
		// Turning the option off clears only PreserveArea, so a Voxelize choice made on the mesh is kept.
		if (bPreserveArea)
		{
			Settings.ShapePreservation = ENaniteShapePreservation::PreserveArea;
		}
		else if (Settings.ShapePreservation == ENaniteShapePreservation::PreserveArea)
		{
			Settings.ShapePreservation = ENaniteShapePreservation::None;
		}
#endif
	}
}
