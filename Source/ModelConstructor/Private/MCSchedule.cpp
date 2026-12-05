// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#include "MCSchedule.h"
#include "MCModels.h"
#include "MCSettings.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "GameFramework/Actor.h"
#include "Interfaces/IPluginManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialFunctionInterface.h"
#include "UObject/UObjectIterator.h"

namespace MCSchedule
{
namespace
{
	bool SameName(const FString& A, const TCHAR* B)
	{
		return A.Replace(TEXT(" "), TEXT("")).Equals(FString(B).Replace(TEXT(" "), TEXT("")), ESearchCase::IgnoreCase);
	}

	TSharedPtr<IPlugin> PluginForPackage(const FString& Package)
	{
		for (const TSharedRef<IPlugin>& Plugin : IPluginManager::Get().GetEnabledPluginsWithContent())
		{
			if (Package.StartsWith(Plugin->GetMountedAssetPath()))
			{
				return Plugin;
			}
		}
		return nullptr;
	}

	TSharedPtr<IPlugin> PluginForModule(const FName Module)
	{
		for (const TSharedRef<IPlugin>& Plugin : IPluginManager::Get().GetEnabledPlugins())
		{
			if (Plugin->GetDescriptor().Modules.ContainsByPredicate([Module](const FModuleDescriptor& Descriptor) { return Descriptor.Name == Module; }))
			{
				return Plugin;
			}
		}
		return nullptr;
	}

	TSharedPtr<IPlugin> PluginForActorClass(const FString& ClassName)
	{
		if (ClassName.IsEmpty())
		{
			return nullptr;
		}
		const FString ScriptPrefix = TEXT("/Script/");
		for (TObjectIterator<UClass> It; It; ++It)
		{
			if (It->GetName() != ClassName || !It->IsChildOf(AActor::StaticClass()))
			{
				continue;
			}
			const FString Package = It->GetOutermost()->GetName();
			if (Package.StartsWith(ScriptPrefix))
			{
				if (const TSharedPtr<IPlugin> Plugin = PluginForModule(FName(*Package.RightChop(ScriptPrefix.Len()))))
				{
					return Plugin;
				}
			}
		}
		return nullptr;
	}

	/** The schedule function in a plugin's content: the shortest asset name that contains the text, which is the wrapper rather than a part of it. */
	const UMaterialFunctionInterface* FindFunctionIn(const IPlugin& Plugin, const FString& NameContains)
	{
		if (NameContains.IsEmpty() || !Plugin.CanContainContent())
		{
			return nullptr;
		}
		FARFilter Filter;
		Filter.PackagePaths.Add(FName(*Plugin.GetMountedAssetPath().LeftChop(1)));
		Filter.bRecursivePaths = true;
		Filter.ClassPaths.Add(UMaterialFunction::StaticClass()->GetClassPathName());
		TArray<FAssetData> Found;
		MCModels::Registry().GetAssets(Filter, Found);

		const FAssetData* Best = nullptr;
		for (const FAssetData& Data : Found)
		{
			const FString Name = Data.AssetName.ToString();
			if (Name.Contains(NameContains) && (!Best || Name.Len() < Best->AssetName.ToString().Len()))
			{
				Best = &Data;
			}
		}
		return Best ? Cast<UMaterialFunctionInterface>(Best->GetAsset()) : nullptr;
	}
}

UMaterialExpressionMaterialFunctionCall* FindCall(UMaterial* Material, const UMCSettings& Settings)
{
	const FString NameContains = Settings.ScheduleFunctionNameContains.TrimStartAndEnd();
	if (!Material || !Settings.bScheduleAnimationSupport || NameContains.IsEmpty())
	{
		return nullptr;
	}
	for (UMaterialExpression* Expression : Material->GetExpressions())
	{
		UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expression);
		if (Call && Call->MaterialFunction && Call->MaterialFunction->GetName().Contains(NameContains))
		{
			return Call;
		}
	}
	return nullptr;
}

FString FindOutput(UMaterialExpressionMaterialFunctionCall* Call, const TCHAR* Name)
{
	if (Call)
	{
		for (const FExpressionOutput& Output : Call->GetOutputs())
		{
			const FString OutputName = Output.OutputName.ToString();
			if (SameName(OutputName, Name))
			{
				return OutputName;
			}
		}
	}
	return FString();
}

bool HasOutput(const UMaterialFunctionInterface* Function, const TCHAR* Name)
{
	if (!Function)
	{
		return false;
	}
	TArray<FFunctionExpressionInput> Inputs;
	TArray<FFunctionExpressionOutput> Outputs;
	Function->GetInputsAndOutputs(Inputs, Outputs);
	return Outputs.ContainsByPredicate([Name](const FFunctionExpressionOutput& Output)
	{
		return Output.ExpressionOutput && SameName(Output.ExpressionOutput->OutputName.ToString(), Name);
	});
}

FString FPluginInfo::Describe() const
{
	if (!bFound)
	{
		return TEXT("No enabled plugin supplies the schedule actor class or the schedule material function in this project.");
	}
	FString Line = FString::Printf(TEXT("Schedule plugin: %s, version %s."), *Name, Version.IsEmpty() ? TEXT("not stated") : *Version);
	if (FunctionName.IsEmpty())
	{
		Line += TEXT(" Its schedule material function was not found.");
	}
	else if (bHasMaskOutput)
	{
		Line += FString::Printf(TEXT(" %s has an Opacity Mask output, so the function supplies the dither and no dither node is added."), *FunctionName);
	}
	else
	{
		Line += FString::Printf(TEXT(" %s has no Opacity Mask output, so a dithered look needs the dither option."), *FunctionName);
	}
	return Line;
}

FPluginInfo FindPlugin(const UMCSettings& Settings, const UMaterialFunctionInterface* Function)
{
	FPluginInfo Info;
	TSharedPtr<IPlugin> Plugin = Function ? PluginForPackage(Function->GetOutermost()->GetName()) : nullptr;
	if (!Plugin.IsValid())
	{
		Plugin = PluginForActorClass(Settings.ScheduleActorClassName.TrimStartAndEnd());
	}
	if (Plugin.IsValid())
	{
		Info.bFound = true;
		Info.Name = Plugin->GetFriendlyName();
		Info.Version = Plugin->GetDescriptor().VersionName;
		if (!Function)
		{
			Function = FindFunctionIn(*Plugin, Settings.ScheduleFunctionNameContains.TrimStartAndEnd());
		}
	}
	if (Function)
	{
		Info.FunctionName = Function->GetName();
		Info.bHasMaskOutput = HasOutput(Function, OpacityMaskOutput);
	}
	return Info;
}
}
