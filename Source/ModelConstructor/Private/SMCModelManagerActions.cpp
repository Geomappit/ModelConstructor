// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

// The Model Manager's actions on the selected model, kept apart from the layout in SMCModelManager.cpp.

#include "SMCModelManager.h"
#include "SMCDialogs.h"
#include "SMCFields.h"
#include "MCLibrary.h"
#include "MCModels.h"
#include "MCSettings.h"
#include "MCTemplates.h"
#include "ContentBrowserModule.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "IContentBrowserSingleton.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "ModelConstructor"

TSharedRef<SWidget> SMCModelManager::MakeMoreMenu()
{
	auto Action = [this](TFunction<void()> Run, TFunction<bool()> CanRun)
	{
		return FUIAction(FExecuteAction::CreateLambda([Run]() { Run(); }), FCanExecuteAction::CreateLambda([CanRun]() { return CanRun(); }));
	};
	auto HasSelection = [this]() { return Selected().IsValid(); };
	auto HasSource = [this]() { const FEntry Item = Selected(); return Item.IsValid() && !Item->SourceFile.IsEmpty(); };
	auto HasSettings = [this]() { const FEntry Item = Selected(); return Item.IsValid() && Item->bHasSettings; };
	auto IsManaged = [this]() { const FEntry Item = Selected(); return Item.IsValid() && !Item->ImportId.IsEmpty(); };
	auto IsOtherImport = [this]() { const FEntry Item = Selected(); return Item.IsValid() && Item->ImportId.IsEmpty(); };

	FMenuBuilder Menu(true, nullptr);
	Menu.AddMenuEntry(LOCTEXT("CopyPath", "Copy scene path"), LOCTEXT("CopyPathTip", "Copy the scene asset's object path."), FSlateIcon(),
		Action([this]() { if (const FEntry Item = Selected()) { FPlatformApplicationMisc::ClipboardCopy(*Item->ScenePath); } }, HasSelection));
	Menu.AddMenuEntry(LOCTEXT("CopySource", "Copy source path"), LOCTEXT("CopySourceTip", "Copy the path of the file the model was imported from."), FSlateIcon(),
		Action([this]() { if (const FEntry Item = Selected()) { FPlatformApplicationMisc::ClipboardCopy(*Item->SourceFile); } }, HasSource));
	Menu.AddSeparator();
	Menu.AddMenuEntry(LOCTEXT("RenameModel", "Rename..."), LOCTEXT("RenameModelTip", "Change the name shown for this model. No asset or folder is renamed."), FSlateIcon(),
		Action([this]() { OnRename(); }, HasSelection));
	Menu.AddMenuEntry(LOCTEXT("SaveAsTemplate", "Save import settings as template..."),
		LOCTEXT("SaveAsTemplateTip", "Make a project template from the settings this model was imported with, then open it on the Settings page."), FSlateIcon(),
		Action([this]() { OnSaveAsTemplate(); }, HasSettings));
	Menu.AddSeparator();
	Menu.AddMenuEntry(LOCTEXT("RemoveCopies", "Remove unused masked copies..."),
		LOCTEXT("RemoveCopiesTip", "Delete the _Dithered material copies left by an earlier Masked run. Only for a model that is now in True translucency, where nothing draws them."), FSlateIcon(),
		Action([this]() { OnRemoveMaskedCopies(); }, IsManaged));
	Menu.AddMenuEntry(LOCTEXT("Adopt", "Adopt into Model Constructor..."),
		LOCTEXT("AdoptTip", "Record a scene that was imported another way as a model, so it can be given a category and removed here."), FSlateIcon(),
		Action([this]() { OnAdopt(); }, IsOtherImport));
	return Menu.MakeWidget();
}

TSharedRef<SWidget> SMCModelManager::BuildCategoryRow()
{
	auto Category = [this]() { const FEntry Item = Selected(); return Item.IsValid() ? MCModelList::GroupOf(*Item) : FString(); };
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
		[
			SNew(STextBlock)
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			.Text(LOCTEXT("CategoryLabel", "Category"))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SComboButton)
			.ToolTipText(LOCTEXT("CategoryTip", "A label of your own that groups the model list. Pick one or type a new one. It is stored on the scene asset and changes nothing else."))
			.IsEnabled_Lambda([this]() { const FEntry Item = Selected(); return Item.IsValid() && !Item->ImportId.IsEmpty(); })
			.OnGetMenuContent(this, &SMCModelManager::MakeCategoryMenu)
			.ButtonContent()
			[
				MCFields::Pill(
					TAttribute<FText>::CreateLambda([Category]() { const FString Name = Category(); return Name.IsEmpty() ? LOCTEXT("CategoryNone", "Set a category") : MCModelList::GroupLabel(Name); }),
					TAttribute<FSlateColor>::CreateLambda([Category]() { return FSlateColor(MCModelList::GroupColor(Category())); }))
			]
		];
}

TSharedRef<SWidget> SMCModelManager::MakeCategoryMenu()
{
	TArray<FString> Names;
	for (const FEntry& Item : AllItems)
	{
		if (!Item->Category.IsEmpty() && !Names.ContainsByPredicate([&Item](const FString& Name) { return Name.Equals(Item->Category, ESearchCase::IgnoreCase); }))
		{
			Names.Add(Item->Category);
		}
	}
	Names.Sort([](const FString& A, const FString& B) { return A.Compare(B, ESearchCase::IgnoreCase) < 0; });

	FMenuBuilder Menu(true, nullptr);
	Menu.BeginSection(NAME_None, LOCTEXT("CategoryNewSection", "New category"));
	Menu.AddWidget(
		SNew(SBox)
		.WidthOverride(200.f)
		.Padding(FMargin(8.f, 2.f))
		[
			SNew(SEditableTextBox)
			.HintText(LOCTEXT("CategoryNewHint", "Type a name and press Enter"))
			.OnTextCommitted_Lambda([this](const FText& Text, ETextCommit::Type Commit)
			{
				if (Commit == ETextCommit::OnEnter && !Text.ToString().TrimStartAndEnd().IsEmpty())
				{
					FSlateApplication::Get().DismissAllMenus();
					SetCategory(Text.ToString());
				}
			})
		],
		FText::GetEmpty(), /*bNoIndent*/ true);
	Menu.EndSection();

	if (Names.Num() > 0)
	{
		Menu.BeginSection(NAME_None, LOCTEXT("CategoryExistingSection", "Categories"));
		for (const FString& Name : Names)
		{
			Menu.AddMenuEntry(FUIAction(FExecuteAction::CreateLambda([this, Name]() { SetCategory(Name); })),
				SNew(SBox)
				.HAlign(HAlign_Left)
				[
					MCFields::Pill(FText::FromString(Name), FSlateColor(MCFields::CategoryColor(Name)))
				]);
		}
		Menu.EndSection();
	}

	Menu.AddSeparator();
	Menu.AddMenuEntry(LOCTEXT("CategoryClear", "No category"), LOCTEXT("CategoryClearTip", "Take this model out of its category."), FSlateIcon(),
		FUIAction(FExecuteAction::CreateLambda([this]() { SetCategory(FString()); }),
			FCanExecuteAction::CreateLambda([this]() { const FEntry Item = Selected(); return Item.IsValid() && !Item->Category.IsEmpty(); })));
	return Menu.MakeWidget();
}

void SMCModelManager::SetCategory(const FString& Category)
{
	const FEntry Item = Selected();
	if (!Item.IsValid())
	{
		return;
	}
	// A new name that differs only by case joins the category that is already there.
	FString Name = Category.TrimStartAndEnd();
	for (const FEntry& Other : AllItems)
	{
		if (Other->Category.Equals(Name, ESearchCase::IgnoreCase))
		{
			Name = Other->Category;
			break;
		}
	}
	FString Error;
	if (!UMCLibrary::SetModelCategory(Item->ScenePath, Name, Error))
	{
		FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Error));
	}
	CollapsedGroups.Remove(Name);
	Refresh();
}

bool SMCModelManager::OpenModelLevel(const FMCSceneEntry& Entry, const FText& Reason)
{
	const FString Level = !Entry.LevelPath.IsEmpty() ? Entry.LevelPath : (Entry.Levels.Num() > 0 ? Entry.Levels[0] : FString());
	if (Level.IsEmpty() || MCModels::CurrentMapPackage() == Level)
	{
		return true;
	}
	const FText Question = FText::Format(LOCTEXT("OpenModelLevel", "{0}\n\nOpen {1} now? You are asked to save unsaved level changes first."), Reason, FText::FromString(Level));
	return FMessageDialog::Open(EAppMsgType::YesNo, Question) == EAppReturnType::Yes && UMCLibrary::OpenLevel(Level);
}

void SMCModelManager::OnRemoveMaskedCopies()
{
	const FEntry Item = Selected();
	if (!Item.IsValid())
	{
		return;
	}
	const FText Question = FText::Format(LOCTEXT("RemoveCopiesAsk", "Delete the masked (_Dithered) material copies of {0}?\n\nThey are only deleted when the model is in True translucency, so nothing draws them. A later Masked run makes them again."),
		FText::FromString(Item->DisplayName));
	// Materials set on actors only show in the level, so the check for copies in use needs it open.
	if (FMessageDialog::Open(EAppMsgType::YesNo, Question) != EAppReturnType::Yes
		|| !OpenModelLevel(*Item, LOCTEXT("RemoveCopiesOpenLevel", "The check for copies still in use reads the model in its level, which is not the open one.")))
	{
		return;
	}
	FString Error;
	const int32 Deleted = UMCLibrary::RemoveUnusedMaskedCopies(Item->ScenePath, Error);
	FText Message = Deleted > 0
		? FText::Format(LOCTEXT("RemoveCopiesDone", "{0} masked copies deleted."), FText::AsNumber(Deleted))
		: LOCTEXT("RemoveCopiesNone", "This model has no masked copies to delete.");
	if (!Error.IsEmpty())
	{
		Message = Deleted > 0 ? FText::Format(LOCTEXT("RemoveCopiesPartial", "{0}\n\n{1}"), Message, FText::FromString(Error)) : FText::FromString(Error);
	}
	FMessageDialog::Open(EAppMsgType::Ok, Message);
	Refresh();
}

void SMCModelManager::OnAdopt()
{
	const FEntry Item = Selected();
	if (!Item.IsValid())
	{
		return;
	}
	const FText Question = FText::Format(LOCTEXT("AdoptAsk", "Adopt {0} as a Model Constructor model?\n\nThis writes a record on the scene asset and saves it. {1} becomes the model folder: the model can then be given a category and removed here. Remove deletes only the assets the Datasmith scene lists, and stops if the folder holds anything else.\n\nRe-import stays unavailable, because the tool did not create the model's level."),
		FText::FromString(Item->DisplayName), FText::FromString(Item->Folder));
	if (FMessageDialog::Open(EAppMsgType::YesNo, Question) != EAppReturnType::Yes)
	{
		return;
	}
	FString Error;
	const FString ScenePath = Item->ScenePath;
	if (!UMCLibrary::AdoptModel(ScenePath, Error))
	{
		FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Error));
		return;
	}
	CollapsedGroups.Remove(FString());
	Refresh();
	SelectScene(ScenePath);
}

void SMCModelManager::OnAssess()
{
	const FEntry Item = Selected();
	if (!Item.IsValid())
	{
		return;
	}
	// The assessment reads actors, so the model's level has to be the open one.
	if (!OpenModelLevel(*Item, LOCTEXT("AssessOpenLevel", "The assessment reads the model in its level, which is not the open one.")))
	{
		return;
	}

	const FMCAssessment Assessment = UMCLibrary::AssessModel(Item->ScenePath, /*bWriteReport*/ true);
	if (!Assessment.bSucceeded)
	{
		FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Assessment.Error));
		return;
	}
	Verdicts.Add(Item->ScenePath, Assessment.Verdict);

	TArray<FString> Lines = Assessment.Lines;
	if (!Assessment.ReportFile.IsEmpty())
	{
		Lines.Add(FString());
		Lines.Add(TEXT("Saved to ") + Assessment.ReportFile);
	}
	const FString Text = FString::Join(Lines, LINE_TERMINATOR);
	const TSharedRef<SWidget> Content = SNew(SMultiLineEditableTextBox)
		.IsReadOnly(true)
		.AutoWrapText(true)
		.Text(FText::FromString(Text));
	if (MCDialogs::RunModal(FText::Format(LOCTEXT("AssessTitle", "Instancing assessment: {0}"), FText::FromString(Item->DisplayName)), Content,
		LOCTEXT("AssessCopy", "Copy and close"), nullptr, FVector2D(720.f, 460.f)))
	{
		FPlatformApplicationMisc::ClipboardCopy(*Text);
	}
}

void SMCModelManager::OnShowInContentBrowser()
{
	if (const FEntry Item = Selected())
	{
		FContentBrowserModule& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"));
		ContentBrowser.Get().SyncBrowserToFolders({ Item->Folder });
	}
}

bool SMCModelManager::CanShowSource() const
{
	const FEntry Item = Selected();
	return Item.IsValid() && !Item->SourceFile.IsEmpty() && FPaths::DirectoryExists(FPaths::GetPath(Item->SourceFile));
}

void SMCModelManager::OnShowSource()
{
	const FEntry Item = Selected();
	if (!Item.IsValid() || Item->SourceFile.IsEmpty())
	{
		return;
	}
	// With the file there the file browser opens on it; when it has moved, its folder is still the place to look.
	const FString Target = FPaths::FileExists(Item->SourceFile) ? Item->SourceFile : FPaths::GetPath(Item->SourceFile);
	FPlatformProcess::ExploreFolder(*FPaths::ConvertRelativePathToFull(Target));
}

void SMCModelManager::OnOpenLevel()
{
	TSharedPtr<FString> Level = LevelItems.Num() == 1 ? LevelItems[0] : nullptr;
	if (LevelList.IsValid() && LevelList->GetNumItemsSelected() > 0)
	{
		Level = LevelList->GetSelectedItems()[0];
	}
	if (Level.IsValid())
	{
		UMCLibrary::OpenLevel(*Level);
	}
}

void SMCModelManager::OnRename()
{
	const FEntry Item = Selected();
	if (!Item.IsValid())
	{
		return;
	}
	TSharedRef<FString> Name = MakeShared<FString>(Item->DisplayName);
	const TSharedRef<SWidget> Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(STextBlock)
			.AutoWrapText(true)
			.Text(LOCTEXT("RenameBody", "The name is a label on the scene asset. Assets and folders keep their names. Leave it empty to show the folder name."))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SEditableTextBox)
			.Text(FText::FromString(*Name))
			.SelectAllTextWhenFocused(true)
			.OnTextChanged_Lambda([Name](const FText& Text) { *Name = Text.ToString(); })
		];

	if (MCDialogs::RunModal(LOCTEXT("RenameTitle", "Rename model"), Content, LOCTEXT("RenameAccept", "Rename"), nullptr, FVector2D(420.f, 160.f)))
	{
		FString Error;
		if (!UMCLibrary::SetModelDisplayName(Item->ScenePath, *Name, Error))
		{
			FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Error));
		}
		Refresh();
	}
}

void SMCModelManager::OnRemove()
{
	const FEntry Item = Selected();
	if (!Item.IsValid())
	{
		return;
	}
	const FMCRemovalPlan Plan = UMCLibrary::PlanRemoveModel(Item->ScenePath);
	const FText Heading = FText::Format(LOCTEXT("RemoveHeading", "Remove {0}?"), FText::FromString(Plan.DisplayName.IsEmpty() ? Item->DisplayName : Plan.DisplayName));
	if (!MCDialogs::ConfirmPlan(Plan, LOCTEXT("RemoveTitle", "Remove model"), Heading, LOCTEXT("RemoveAccept", "Remove"), {}))
	{
		return;
	}

	const FMCRemovalResult Result = UMCLibrary::RemoveModel(Plan.ScenePath, Plan.Fingerprint);
	FText Message;
	if (!Result.bSucceeded)
	{
		Message = FText::FromString(Result.Error);
	}
	else if (Result.bFolderRemoved)
	{
		Message = FText::Format(LOCTEXT("Removed", "Removed {0}: {1} assets deleted in {2} s."), FText::FromString(Plan.Folder),
			FText::AsNumber(Result.DeletedAssets), FText::AsNumber(FMath::RoundToInt(Result.Seconds)));
	}
	else
	{
		Message = FText::Format(LOCTEXT("RemovedFolderKept", "{1} assets deleted. {0} was kept on disk because it still holds files that are not assets."),
			FText::FromString(Plan.Folder), FText::AsNumber(Result.DeletedAssets));
	}
	FMessageDialog::Open(EAppMsgType::Ok, Message);
	bReimportOpen = false;
	Refresh();
}

void SMCModelManager::OnSaveAsTemplate()
{
	const FEntry Item = Selected();
	if (!Item.IsValid())
	{
		return;
	}
	TStrongObjectPtr<UMCSettings> Recorded(NewObject<UMCSettings>(GetTransientPackage(), NAME_None, RF_Transient));
	if (!MCTemplates::ApplyRecorded(Item->ScenePath, *Recorded))
	{
		FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("NoRecord", "This model has no recorded settings. It was imported with an older version."));
		return;
	}
	FString Description = FString::Printf(TEXT("Settings %s was imported with."), *Item->DisplayName);
	const FString Name = MCDialogs::AskTemplateName(LOCTEXT("SaveRecordTitle", "Save import settings as template"), LOCTEXT("SaveRecordAccept", "Save"),
		Item->DisplayName + TEXT(" settings"), FString(), &Description);
	if (Name.IsEmpty())
	{
		return;
	}
	FString Error;
	if (!MCTemplates::Save(Name, Description, /*bIncludeDestination*/ false, *Recorded, Error))
	{
		FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Error));
		return;
	}
	OnTemplatesChanged.ExecuteIfBound();
	OnOpenSettings.ExecuteIfBound(Name);
}

#undef LOCTEXT_NAMESPACE
