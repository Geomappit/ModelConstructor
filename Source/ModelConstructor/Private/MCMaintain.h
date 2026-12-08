// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#pragma once

#include "CoreMinimal.h"

/** Upkeep of models after import: clearing masked copies that are no longer drawn, and taking on scenes imported another way. */
namespace MCMaintain
{
	/**
	 * Deletes the masked copies in Folder and takes them off the materials they were made for.
	 * Refuses while a translucent mesh of the model is on Nanite, because the copies are what Nanite draws there.
	 * The model's level should be open, so materials set on actors are seen. Returns the number of copies deleted;
	 * OutError is set when nothing or only part could be done.
	 */
	int32 RemoveUnusedMaskedCopies(const FString& Folder, FString& OutError);

	/**
	 * Records a Datasmith scene that was imported another way as a model, so it can be given a category and removed here.
	 * The model folder is the folder the scene asset is in. Only the assets the scene lists count as the model's.
	 */
	bool Adopt(const FString& ScenePath, FString& OutError);
}
