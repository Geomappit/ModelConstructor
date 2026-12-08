// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#include "MCPasses.h"
#include "ComponentRecreateRenderStateContext.h"
#include "MCAssess.h"
#include "MCRun.h"
#include "MCSchedule.h"
#include "MCSettings.h"
#include "MCTranslucent.h"
#include "MCVirtualTextures.h"
#include "Editor.h"
#include "EditorSupportDelegates.h"
#include "Engine/Texture2D.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureBase.h"
#include "Materials/MaterialFunctionInterface.h"
#include "Materials/MaterialInstanceConstant.h"
#include "MaterialShared.h"
#include "Misc/ScopedSlowTask.h"

namespace MCPasses
{
namespace
{
	const TCHAR* DitherFunctionPath = TEXT("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA.DitherTemporalAA");
	const TCHAR* DitherFunctionName = TEXT("DitherTemporalAA");

	bool IsDither(const UMaterialExpression* Expression)
	{
		const UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expression);
		return Call && Call->MaterialFunction && Call->MaterialFunction->GetName().Contains(DitherFunctionName);
	}

	int32 FindAlphaThresholdInput(const UMaterialExpressionMaterialFunctionCall* Call)
	{
		for (int32 Index = 0; Index < Call->FunctionInputs.Num(); ++Index)
		{
			const UMaterialExpressionFunctionInput* Input = Call->FunctionInputs[Index].ExpressionInput;
			if (Input && Input->InputName.ToString().Replace(TEXT(" "), TEXT("")).Equals(TEXT("AlphaThreshold"), ESearchCase::IgnoreCase))
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	struct FMaterialPlan
	{
		TArray<TPair<UMaterialExpressionTextureBase*, EMaterialSamplerType>> Samplers;
		UMaterialExpressionMaterialFunctionCall* ExistingDither = nullptr;
		bool bWireDither = false;
		/** Translucent with a driven opacity mask, so a masked copy of it dithers. */
		bool bVariant = false;
		/** The masked copy is missing or is not yet the material's Nanite override. */
		bool bSetVariant = false;
		bool bSetNanite = false;
		bool bSetInstanced = false;
		/** The schedule function call whose own outputs drive the material, with the exact output names to connect. Empty names are left alone. */
		UMaterialExpressionMaterialFunctionCall* Schedule = nullptr;
		FString ScheduleOpacity;
		FString ScheduleMask;

		bool HasWork() const
		{
			return Samplers.Num() > 0 || bWireDither || bSetVariant || bSetNanite || bSetInstanced || !ScheduleOpacity.IsEmpty() || !ScheduleMask.IsEmpty();
		}
	};

	struct FOpacitySource
	{
		UMaterialExpression* Expression = nullptr;
		FString Output;
	};

	/**
	 * Where the dither gets its opacity, first match wins: the schedule function's Opacity output (only
	 * with schedule support on), then a scalar parameter named like opacity or alpha, then whatever is
	 * wired into Opacity.
	 */
	FOpacitySource FindOpacitySource(UMaterial* Material, const UMCSettings& Settings)
	{
		const FString FunctionName = Settings.ScheduleFunctionNameContains.TrimStartAndEnd();
		if (Settings.bScheduleAnimationSupport && !FunctionName.IsEmpty())
		{
			for (UMaterialExpression* Expression : Material->GetExpressions())
			{
				const UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expression);
				if (Call && Call->MaterialFunction && Call->MaterialFunction->GetName().Contains(FunctionName))
				{
					return { Expression, TEXT("Opacity") };
				}
			}
		}

		for (UMaterialExpression* Expression : Material->GetExpressions())
		{
			if (const UMaterialExpressionScalarParameter* Param = Cast<UMaterialExpressionScalarParameter>(Expression))
			{
				const FString Name = Param->ParameterName.ToString();
				if (Name.Contains(TEXT("opacity")) || Name.Contains(TEXT("alpha")))
				{
					return { Expression, FString() };
				}
			}
		}

		if (UMaterialExpression* Driver = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_Opacity))
		{
			return { Driver, UMaterialEditingLibrary::GetMaterialPropertyInputNodeOutputName(Material, MP_Opacity) };
		}
		return {};
	}

	float ConstantOpacity(UMaterial* Material)
	{
		if (const UMaterialEditorOnlyData* EditorData = Material->GetEditorOnlyData())
		{
			if (EditorData->Opacity.UseConstant)
			{
				return EditorData->Opacity.Constant;
			}
		}
		return 1.f;
	}
}

void RunMaterial(const FContext& Context, FMCStageResult& Stage)
{
	const UMCSettings& S = Context.Settings;
	const bool bConvert = S.TranslucentHandling == EMCTranslucentHandling::Dither;
	const bool bNanite = S.bSetUsedWithNanite;

	const TArray<UMaterial*> Materials = LoadAssets<UMaterial>(Context.Folder);
	// Masked copies from an earlier run are instances too, but they are made here rather than imported.
	const TArray<UMaterialInstanceConstant*> Instances = LoadAssets<UMaterialInstanceConstant>(Context.Folder).FilterByPredicate(
		[](const UMaterialInstanceConstant* Instance) { return !MCTranslucent::IsVariant(Instance); });
	const FVirtualTexturePlan VirtualPlan = PlanVirtualTexturesFor(Context, Materials, Instances, LoadAssets<UTexture2D>(Context.Folder));
	const bool bSamplers = VirtualPlan.Samplers.Num() > 0;
	const bool bConnectSchedule = S.bScheduleAnimationSupport && S.bConnectScheduleOpacityOutputs;
	const TSet<UMaterial*> InstancedParents = S.bSetUsedWithInstancedMeshes ? MCAssess::FindInstancedParents(Context.Folder) : TSet<UMaterial*>();

	if (!bConvert && !bSamplers && !bNanite && !bConnectSchedule && InstancedParents.Num() == 0)
	{
		Stage.State = EMCStageState::Skipped;
		Stage.Detail = TEXT("No material option is on");
		return;
	}

	UMaterialFunctionInterface* DitherFunction = bConvert ? LoadObject<UMaterialFunctionInterface>(nullptr, DitherFunctionPath) : nullptr;
	if (bConvert && !DitherFunction)
	{
		AddWarning(Context.Warnings, FString::Printf(TEXT("Engine material function %s not found, so translucent materials without their own opacity mask got no masked copy"), DitherFunctionPath));
	}
	const bool bCanConvert = bConvert && DitherFunction;

	const int32 BatchSize = FMath::Max(1, S.MaterialBatchSize);
	TMap<UMaterial*, FMaterialPlan> Plans;
	TArray<FString> Blocked;
	TArray<FString> ConstantFallback;
	TArray<FString> Incomplete;
	TArray<FString> ScheduleMaskBusy;
	TArray<FString> ScheduleIncomplete;
	TArray<FString> VariantFailed;
	TArray<UMaterialInstanceConstant*> PendingVariants;
	TSet<UMaterial*> MaskedParents;
	int32 ScheduleConnected = 0;
	int32 CopiesMade = 0;
	int32 CopiesReused = 0;
	int32 CopiesFailed = 0;

	auto MakePlan = [&](UMaterial* Material) -> FMaterialPlan&
	{
		if (FMaterialPlan* Existing = Plans.Find(Material))
		{
			return *Existing;
		}
		FMaterialPlan& Plan = Plans.Add(Material);

		for (UMaterialExpression* Expression : Material->GetExpressions())
		{
			if (bSamplers)
			{
				UMaterialExpressionTextureBase* Sampler = Cast<UMaterialExpressionTextureBase>(Expression);
				if (const EMaterialSamplerType* Target = Sampler ? VirtualPlan.Samplers.Find(Sampler) : nullptr)
				{
					Plan.Samplers.Emplace(Sampler, *Target);
				}
			}
			if (!Plan.ExistingDither && IsDither(Expression))
			{
				Plan.ExistingDither = Cast<UMaterialExpressionMaterialFunctionCall>(Expression);
			}
		}

		const bool bTranslucent = Material->BlendMode == BLEND_Translucent;
		const bool bMasked = Material->BlendMode == BLEND_Masked;
		const bool bSelected = bTranslucent || (bMasked && Plan.ExistingDither);

		// A schedule function with its own Opacity Mask output already dithers, so its outputs go straight
		// to the material and a dither node is never added behind it.
		UMaterialExpressionMaterialFunctionCall* Schedule = bConnectSchedule ? MCSchedule::FindCall(Material, S) : nullptr;
		const FString ScheduleMask = MCSchedule::FindOutput(Schedule, MCSchedule::OpacityMaskOutput);
		if (!ScheduleMask.IsEmpty())
		{
			Plan.Schedule = Schedule;
			UMaterialExpression* MaskDriver = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_OpacityMask);
			if (!MaskDriver)
			{
				Plan.ScheduleMask = ScheduleMask;
			}
			else if (MaskDriver != Schedule)
			{
				ScheduleMaskBusy.Add(Material->GetName());
			}
			if (!UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_Opacity))
			{
				Plan.ScheduleOpacity = MCSchedule::FindOutput(Schedule, MCSchedule::OpacityOutput);
			}
			Plan.bVariant = bConvert && bTranslucent && (!MaskDriver || MaskDriver == Schedule);
		}
		else if (bCanConvert && bSelected)
		{
			UMaterialExpression* MaskDriver = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_OpacityMask);
			if (MaskDriver && !IsDither(MaskDriver))
			{
				Blocked.Add(Material->GetName());
			}
			else
			{
				Plan.bWireDither = MaskDriver == nullptr;
				Plan.bVariant = bTranslucent;
			}
		}
		if (Plan.bVariant)
		{
			MaskedParents.Add(Material);
			const UMaterialInstanceConstant* Variant = MCTranslucent::FindVariant(Material);
			Plan.bSetVariant = !Variant || Material->GetNaniteOverride(TMicRecursionGuard()) != Variant;
		}

		Plan.bSetNanite = bNanite && !UMaterialEditingLibrary::HasMaterialUsage(Material, MATUSAGE_Nanite);
		Plan.bSetInstanced = InstancedParents.Contains(Material) && !UMaterialEditingLibrary::HasMaterialUsage(Material, MATUSAGE_InstancedStaticMeshes);
		return Plan;
	};

	auto WireDither = [&](UMaterial* Material, FMaterialPlan& Plan)
	{
		UMaterialExpressionMaterialFunctionCall* Dither = Plan.ExistingDither;
		const bool bNewNode = Dither == nullptr;
		int32 InputIndex = bNewNode ? INDEX_NONE : FindAlphaThresholdInput(Dither);
		const bool bInputFree = bNewNode || (InputIndex != INDEX_NONE && Dither->FunctionInputs[InputIndex].Input.Expression == nullptr);

		FOpacitySource Source;
		if (bInputFree)
		{
			Source = FindOpacitySource(Material, S);
			if (!Source.Expression)
			{
				UMaterialExpressionConstant* Constant = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionConstant::StaticClass(), -640, 320));
				Constant->R = ConstantOpacity(Material);
				Source.Expression = Constant;
				ConstantFallback.Add(Material->GetName());
			}
		}

		if (bNewNode)
		{
			int32 X = 0;
			int32 Y = 0;
			UMaterialEditingLibrary::GetMaterialExpressionNodePosition(Source.Expression, X, Y);
			Dither = Cast<UMaterialExpressionMaterialFunctionCall>(
				UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionMaterialFunctionCall::StaticClass(), X + 320, Y));
			Dither->SetMaterialFunction(DitherFunction);
			InputIndex = FindAlphaThresholdInput(Dither);
		}

		bool bOk = InputIndex != INDEX_NONE;
		if (bOk && bInputFree)
		{
			const FString InputName = Dither->FunctionInputs[InputIndex].ExpressionInput->InputName.ToString();
			bOk = UMaterialEditingLibrary::ConnectMaterialExpressions(Source.Expression, Source.Output, Dither, InputName);
		}
		bOk = UMaterialEditingLibrary::ConnectMaterialProperty(Dither, FString(), MP_OpacityMask) && bOk;
		if (!bOk)
		{
			Incomplete.Add(Material->GetName());
		}
	};

	// Changed materials are updated together: one update per batch refreshes their instances and the
	// actors using them once, instead of once per material.
	TArray<UMaterial*> Batch;
	int32 BatchNumber = 0;
	auto UpdateBatch = [&]()
	{
		if (Batch.Num() == 0)
		{
			return;
		}
		++BatchNumber;
		MCRun::LogStep(FString::Printf(TEXT("Updating material batch %d (%d materials)"), BatchNumber, Batch.Num()));
		{
			FMaterialUpdateContext UpdateContext;
			const TSet<UMaterial*> InBatch(Batch);
			for (UMaterial* Material : Batch)
			{
				UpdateContext.AddMaterial(Material);
				Material->PreEditChange(nullptr);
				Material->PostEditChange();
				Material->MarkPackageDirty();
			}
			for (UMaterialInstanceConstant* Instance : Instances)
			{
				if (InBatch.Contains(Instance->GetMaterial()))
				{
					UpdateContext.AddMaterialInstance(Instance);
				}
			}
		}
		// A copy's blend mode differs from its parent's, so it needs shaders of its own. They are
		// compiled once the parent has its final graph.
		for (UMaterialInstanceConstant* Variant : PendingVariants)
		{
			UMaterialEditingLibrary::UpdateMaterialInstance(Variant);
		}
		PendingVariants.Reset();
		Batch.Reset();
	};

	Stage.Total += Materials.Num();
	{
		FScopedSlowTask Task(static_cast<float>(Materials.Num()), FText::FromString(Stage.Name));
		for (int32 Index = 0; Index < Materials.Num(); ++Index)
		{
			Task.EnterProgressFrame(1.f, FText::FromString(FString::Printf(TEXT("Material %d/%d"), Index + 1, Materials.Num())));
			if (Task.ShouldCancel())
			{
				UpdateBatch();
				Stage.State = EMCStageState::Cancelled;
				return;
			}

			UMaterial* Material = Materials[Index];
			FMaterialPlan& Plan = MakePlan(Material);
			if (!Plan.HasWork())
			{
				CopiesReused += Plan.bVariant ? 1 : 0;
				++Stage.AlreadyOk;
				continue;
			}

			Material->Modify();
			for (const TPair<UMaterialExpressionTextureBase*, EMaterialSamplerType>& Sampler : Plan.Samplers)
			{
				Sampler.Key->Modify();
				Sampler.Key->SamplerType = Sampler.Value;
			}
			if (Plan.bWireDither)
			{
				WireDither(Material, Plan);
			}
			if (Plan.Schedule && (!Plan.ScheduleOpacity.IsEmpty() || !Plan.ScheduleMask.IsEmpty()))
			{
				bool bOk = true;
				if (!Plan.ScheduleOpacity.IsEmpty())
				{
					bOk = UMaterialEditingLibrary::ConnectMaterialProperty(Plan.Schedule, Plan.ScheduleOpacity, MP_Opacity) && bOk;
				}
				if (!Plan.ScheduleMask.IsEmpty())
				{
					bOk = UMaterialEditingLibrary::ConnectMaterialProperty(Plan.Schedule, Plan.ScheduleMask, MP_OpacityMask) && bOk;
				}
				if (bOk)
				{
					++ScheduleConnected;
				}
				else
				{
					ScheduleIncomplete.Add(Material->GetName());
				}
			}
			if (Plan.bSetVariant)
			{
				const bool bHadCopy = MCTranslucent::FindVariant(Material) != nullptr;
				bool bVariantChanged = false;
				if (!MCTranslucent::SetMaterialVariant(Material, bVariantChanged))
				{
					VariantFailed.Add(Material->GetName());
					++CopiesFailed;
				}
				else
				{
					++(bHadCopy ? CopiesReused : CopiesMade);
					if (bVariantChanged)
					{
						PendingVariants.Add(MCTranslucent::FindVariant(Material));
					}
				}
			}
			else if (Plan.bVariant)
			{
				++CopiesReused;
			}
			if (Plan.bSetNanite)
			{
				// Set directly: the usage setter compiles shaders straight away, and the batch update compiles again.
				Material->bUsedWithNanite = true;
			}
			if (Plan.bSetInstanced)
			{
				Material->bUsedWithInstancedStaticMeshes = true;
			}
			++Stage.Changed;

			Batch.Add(Material);
			if (Batch.Num() >= BatchSize)
			{
				UpdateBatch();
			}
		}
		UpdateBatch();
	}

	// Instances come after their parents, so a parent in the folder already has its mask and its own copy.
	TArray<FString> NoMaskedParent;
	if (Stage.State != EMCStageState::Cancelled && bConvert)
	{
		Stage.Total += Instances.Num();
		for (UMaterialInstanceConstant* Instance : Instances)
		{
			const bool bHadCopy = MCTranslucent::FindVariant(Instance) != nullptr;
			const MCTranslucent::EInstanceResult InstanceResult = MCTranslucent::SetInstanceVariant(Instance, Context.Folder, MaskedParents);
			if (InstanceResult == MCTranslucent::EInstanceResult::Changed || InstanceResult == MCTranslucent::EInstanceResult::Unchanged)
			{
				++(bHadCopy ? CopiesReused : CopiesMade);
			}
			switch (InstanceResult)
			{
			case MCTranslucent::EInstanceResult::Changed:
				++Stage.Changed;
				break;
			case MCTranslucent::EInstanceResult::NoMaskedParent:
				NoMaskedParent.Add(Instance->GetName());
				++Stage.AlreadyOk;
				break;
			case MCTranslucent::EInstanceResult::Failed:
				VariantFailed.Add(Instance->GetName());
				++CopiesFailed;
				++Stage.AlreadyOk;
				break;
			default:
				++Stage.AlreadyOk;
				break;
			}
		}
	}

	if (Stage.Changed > 0)
	{
		if (bConvert)
		{
			// Components in the open level picked their Nanite material before the overrides were set.
			FGlobalComponentRecreateRenderStateContext RecreateRenderState;
		}
		FEditorDelegates::RefreshEditor.Broadcast();
		FEditorSupportDelegates::RedrawAllViewports.Broadcast();
	}

	AddListWarning(Context.Warnings, TEXT("translucent materials got no masked copy because their opacity mask is already driven by something else"), Blocked);
	AddListWarning(Context.Warnings, FString::Printf(TEXT("translucent materials got no masked copy because an asset named <material>%s already exists or could not be made"), MCTranslucent::VariantSuffix), VariantFailed);
	AddListWarning(Context.Warnings, TEXT("translucent material instances got no masked copy because their parent has no masked form: its opacity mask is not driven, or it is outside the model folder and has no Nanite Override Material"), NoMaskedParent);
	AddListWarning(Context.Warnings, TEXT("materials had no opacity source, so a constant drives the dither"), ConstantFallback);
	AddListWarning(Context.Warnings, TEXT("materials where the dither was only partly connected"), Incomplete);
	AddListWarning(Context.Warnings, TEXT("schedule materials kept their own opacity mask wiring, so the function's Opacity Mask output was not connected"), ScheduleMaskBusy);
	AddListWarning(Context.Warnings, TEXT("schedule materials where the function's opacity outputs could not be connected"), ScheduleIncomplete);
	if (ScheduleConnected > 0)
	{
		Context.Counters.Add(TEXT("ScheduleMaterialsConnected"), ScheduleConnected);
	}
	if (bConvert)
	{
		Context.Counters.Add(TEXT("MaskedCopiesMade"), CopiesMade);
		Context.Counters.Add(TEXT("MaskedCopiesReused"), CopiesReused);
		Context.Counters.Add(TEXT("MaskedCopiesFailed"), CopiesFailed);
	}
	SetCountDetail(Stage);
}
}
