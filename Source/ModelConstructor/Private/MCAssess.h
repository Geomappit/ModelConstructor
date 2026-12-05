// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#pragma once

#include "CoreMinimal.h"
#include "MCTypes.h"

class UMaterial;
class UMCSettings;

/**
 * Reads the open level and says how much of a model could be instanced and how its translucent
 * geometry is laid out. Nothing here edits an actor, a component or an asset.
 */
namespace MCAssess
{
	/** Assesses the mesh components in the open level whose mesh lives under Folder. */
	FMCAssessment Run(const FString& Folder, const UMCSettings& Settings);

	/** Parent materials under Folder that an instanced component in the open level draws with. */
	TSet<UMaterial*> FindInstancedParents(const FString& Folder);

	/** Parent materials outside Folder that an instanced component uses and that lack the instanced usage flag. */
	TArray<FString> FindOutsideParentsWithoutInstancedUsage(const FString& Folder);

	/** Writes the lines to Saved/ModelConstructor/Reports and returns the file, or empty when it could not be written. */
	FString WriteReport(const FMCAssessment& Assessment, const FString& ModelName);
}
