// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#pragma once

#include "CoreMinimal.h"

class UMaterial;
class UMaterialExpressionMaterialFunctionCall;
class UMaterialFunctionInterface;
class UMCSettings;

/**
 * Schedule animation lookups shared by the material pass, the report and the Settings page. Nothing here
 * names a plugin: the function and the actor class are found by the names in the settings, and the plugin
 * that owns them is read from the plugin manager.
 */
namespace MCSchedule
{
	inline const TCHAR* OpacityOutput = TEXT("Opacity");
	inline const TCHAR* OpacityMaskOutput = TEXT("Opacity Mask");

	/** The first call to the schedule function in a material. Null when there is none or schedule support is off. */
	UMaterialExpressionMaterialFunctionCall* FindCall(UMaterial* Material, const UMCSettings& Settings);

	/** The exact name of an output on the call, matched without spaces or case. Empty when the call has no such output. */
	FString FindOutput(UMaterialExpressionMaterialFunctionCall* Call, const TCHAR* Name);

	/** True when the function declares an output with this name, matched without spaces or case. */
	bool HasOutput(const UMaterialFunctionInterface* Function, const TCHAR* Name);

	/** The plugin that supplies schedule animation in this project, and what its material function offers. */
	struct FPluginInfo
	{
		bool bFound = false;
		FString Name;
		FString Version;
		/** The schedule material function, when one was given or found in the plugin's content. */
		FString FunctionName;
		/** True when that function has its own dithered Opacity Mask output. */
		bool bHasMaskOutput = false;

		/** One line for the report and the Settings page. */
		FString Describe() const;
	};

	/**
	 * Finds the plugin from the material function when one is given, else from the schedule actor class.
	 * Without a function, the plugin's content is searched for one by name; that loads one small asset.
	 */
	FPluginInfo FindPlugin(const UMCSettings& Settings, const UMaterialFunctionInterface* Function = nullptr);
}
