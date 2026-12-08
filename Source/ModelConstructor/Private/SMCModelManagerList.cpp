// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

// The Model Manager's list: models grouped under category headings, the search and the refresh.

#include "SMCModelManager.h"
#include "SMCDialogs.h"
#include "SMCFields.h"
#include "SMCReimportPanel.h"
#include "MCLibrary.h"
#include "MCModels.h"
#include "MCSettings.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Modules/ModuleManager.h"
#include "Styling/AppStyle.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SHeaderRow.h"
#include "Widgets/Views/STableRow.h"

#define LOCTEXT_NAMESPACE "ModelConstructor"

bool MCModelList::SourceChanged(const FMCSceneEntry& Entry)
{
	return Entry.bTimeIsImport && Entry.SourceModified.GetTicks() > 0 && Entry.SourceModified > Entry.Time;
}

bool MCModelList::SourceMissing(const FMCSceneEntry& Entry)
{
	return !Entry.SourceFile.IsEmpty() && Entry.SourceModified.GetTicks() == 0;
}

bool MCModelList::IsHeading(const FMCSceneEntry& Entry)
{
	return Entry.ScenePath.IsEmpty();
}

FString MCModelList::GroupOf(const FMCSceneEntry& Entry)
{
	return Entry.ImportId.IsEmpty() ? FString(OtherImportsGroup) : Entry.Category;
}

FText MCModelList::GroupLabel(const FString& Group)
{
	if (Group == OtherImportsGroup)
	{
		return LOCTEXT("OtherImports", "Other imports");
	}
	return Group.IsEmpty() ? LOCTEXT("NoCategory", "No category") : FText::FromString(Group);
}

FLinearColor MCModelList::GroupColor(const FString& Group)
{
	// Near black, so it reads as apart from the grey of No category and from every category colour.
	return Group == OtherImportsGroup ? FLinearColor(0.004f, 0.004f, 0.005f) : MCFields::CategoryColor(Group);
}

namespace
{
	const FName ColName(TEXT("Name"));
	const FName ColUpdated(TEXT("Updated"));
	const FName ColCategory(TEXT("Category"));

	/** The import or save date in local time. The entry holds UTC. */
	FString FormatDate(const FDateTime& Time)
	{
		return Time.GetTicks() > 0 ? (Time + (FDateTime::Now() - FDateTime::UtcNow())).ToString(TEXT("%Y-%m-%d")) : FString();
	}

	class SMCSceneRow : public SMultiColumnTableRow<TSharedPtr<FMCSceneEntry>>
	{
	public:
		SLATE_BEGIN_ARGS(SMCSceneRow) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, const TSharedRef<STableViewBase>& OwnerTable, TSharedPtr<FMCSceneEntry> InItem)
		{
			Item = InItem;
			SMultiColumnTableRow<TSharedPtr<FMCSceneEntry>>::Construct(FSuperRowType::FArguments().Padding(FMargin(0.f, 3.f)), OwnerTable);
		}

		virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& Column) override
		{
			if (Column == ColName)
			{
				return MakeName();
			}
			if (Column == ColCategory)
			{
				const FString Group = MCModelList::GroupOf(*Item);
				return SNew(SBox)
					.Padding(FMargin(4.f, 0.f))
					.HAlign(HAlign_Left)
					.VAlign(VAlign_Center)
					.Visibility(Group.IsEmpty() ? EVisibility::Hidden : EVisibility::Visible)
					[
						MCFields::Pill(MCModelList::GroupLabel(Group), FSlateColor(MCModelList::GroupColor(Group)))
					];
			}
			const FText Date = FText::FromString(FormatDate(Item->Time));
			return SNew(SBox)
				.Padding(FMargin(4.f, 1.f))
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(Date)
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.ToolTipText(Item->bTimeIsImport ? LOCTEXT("UpdatedImportTip", "When the model was last imported or re-imported.") : LOCTEXT("UpdatedSavedTip", "When the scene asset was last saved. The import time was not recorded."))
				];
		}

	private:
		TSharedRef<SWidget> MakeName() const
		{
			const bool bMissing = MCModelList::SourceMissing(*Item);
			const bool bChanged = !bMissing && MCModelList::SourceChanged(*Item);
			const FText Tip = bMissing ? LOCTEXT("RowMissingTip", "The source file is not where it was.")
				: bChanged ? LOCTEXT("RowChangedTip", "The source file is newer than this import. Re-import to update the model.")
				: FText::FromString(Item->Folder);

			// Indented so the models read as belonging to the heading above them.
			return SNew(SHorizontalBox)
				.ToolTipText(Tip)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(22.f, 1.f, 4.f, 1.f)
				[
					SNew(STextBlock).Text(FText::FromString(Item->DisplayName))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SImage)
					.Visibility(bMissing || bChanged ? EVisibility::Visible : EVisibility::Collapsed)
					.Image(FAppStyle::GetBrush(bMissing ? "Icons.Warning" : "Icons.Refresh"))
					.DesiredSizeOverride(FVector2D(14.f, 14.f))
					.ColorAndOpacity(MCDialogs::WarningColor())
				];
		}

		TSharedPtr<FMCSceneEntry> Item;
	};
}

SMCModelManager::~SMCModelManager()
{
	if (RegistryLoadedHandle.IsValid() && FModuleManager::Get().IsModuleLoaded(TEXT("AssetRegistry")))
	{
		MCModels::Registry().OnFilesLoaded().Remove(RegistryLoadedHandle);
	}
}

TSharedRef<ITableRow> SMCModelManager::MakeListRow(FEntry Item, const TSharedRef<STableViewBase>& OwnerTable)
{
	if (!MCModelList::IsHeading(*Item))
	{
		return SNew(SMCSceneRow, OwnerTable, Item);
	}

	const FString Category = Item->Category;
	return SNew(STableRow<FEntry>, OwnerTable)
		.ShowSelection(false)
		.Padding(FMargin(0.f, 5.f, 0.f, 1.f))
		[
			// The button takes the click, so a heading folds and unfolds instead of becoming the selection.
			SNew(SButton)
			.ButtonStyle(&FAppStyle::Get(), "SimpleButton")
			.ContentPadding(FMargin(2.f, 2.f))
			.ToolTipText(Category == MCModelList::OtherImportsGroup
				? LOCTEXT("GroupOtherTip", "Datasmith scenes that were not imported with Model Constructor. They are listed for reference and can't be re-imported or removed here.")
				: LOCTEXT("GroupTip", "Show or hide the models in this category."))
			.OnClicked_Lambda([this, Category]() { ToggleGroup(Category); return FReply::Handled(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(SImage)
					.Image_Lambda([this, Category]() { return FAppStyle::GetBrush(CollapsedGroups.Contains(Category) ? "Icons.ChevronRight" : "Icons.ChevronDown"); })
					.DesiredSizeOverride(FVector2D(12.f, 12.f))
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MCFields::Pill(MCModelList::GroupLabel(Category), FSlateColor(MCModelList::GroupColor(Category)))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text_Lambda([this, Category]() { return FText::AsNumber(GroupCounts.FindRef(Category)); })
				]
			]
		];
}

TSharedRef<SWidget> SMCModelManager::BuildModelList()
{
	return MCFields::Panel(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				MCFields::Section(LOCTEXT("ModelsHeading", "Models"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(this, &SMCModelManager::GetCountText)
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SSearchBox)
				.HintText(LOCTEXT("SearchHint", "Search by name, category, folder or id"))
				.OnTextChanged_Lambda([this](const FText& Text)
				{
					FilterText = Text.ToString();
					ApplyFilter();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 0.f, 0.f)
			[
				MCFields::IconButton("Icons.Refresh", LOCTEXT("Refresh", "Refresh"),
					LOCTEXT("RefreshTip", "Read the model list again and check each source file for a newer version."), [this]() { Refresh(); })
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SAssignNew(List, SListView<FEntry>)
			.ListItemsSource(&FilteredItems)
			.SelectionMode(ESelectionMode::Single)
			.OnGenerateRow(this, &SMCModelManager::MakeListRow)
			.OnSelectionChanged(this, &SMCModelManager::OnSelectionChanged)
			.HeaderRow
			(
				SNew(SHeaderRow)
				+ SHeaderRow::Column(ColName).DefaultLabel(LOCTEXT("ColName", "Name")).FillWidth(0.5f)
				+ SHeaderRow::Column(ColUpdated).DefaultLabel(LOCTEXT("ColUpdated", "Updated")).FillWidth(0.22f)
				+ SHeaderRow::Column(ColCategory).DefaultLabel(LOCTEXT("ColCategory", "Category")).FillWidth(0.28f)
			)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(SCheckBox)
			.ToolTipText(LOCTEXT("IncludePluginsTip", "Also list scenes in project and marketplace content plugins. Engine plugins are never listed."))
			.IsChecked_Lambda([this]() { return bIncludePlugins ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
			{
				bIncludePlugins = State == ECheckBoxState::Checked;
				Refresh();
			})
			[
				SNew(STextBlock).Text(LOCTEXT("IncludePlugins", "Include models in plugins"))
			]
		],
		FMargin(8.f));
}

void SMCModelManager::Refresh()
{
	bStale = false;
	const FEntry Previous = Selected();
	const FString PreviousPath = Previous.IsValid() ? Previous->ScenePath : FString();

	// The registry is still reading the project just after the editor starts, and lists nothing until it is done.
	IAssetRegistry& Registry = MCModels::Registry();
	if (Registry.IsLoadingAssets() && !RegistryLoadedHandle.IsValid())
	{
		RegistryLoadedHandle = Registry.OnFilesLoaded().AddSP(this, &SMCModelManager::OnAssetRegistryLoaded);
	}

	AllItems.Reset();
	for (const FMCSceneEntry& Entry : UMCLibrary::FindScenes(bIncludePlugins))
	{
		AllItems.Add(MakeShared<FMCSceneEntry>(Entry));
	}
	ApplyFilter();
	SelectScene(PreviousPath);
}

void SMCModelManager::OnAssetRegistryLoaded()
{
	MCModels::Registry().OnFilesLoaded().Remove(RegistryLoadedHandle);
	RegistryLoadedHandle.Reset();
	Refresh();
}

void SMCModelManager::RefreshIfStale()
{
	if (bStale)
	{
		Refresh();
	}
}

void SMCModelManager::RefreshTemplates()
{
	if (ReimportPanel.IsValid())
	{
		ReimportPanel->RefreshTemplates();
	}
}

void SMCModelManager::SelectScene(const FString& ScenePath)
{
	const FEntry* Match = ScenePath.IsEmpty() ? nullptr
		: FilteredItems.FindByPredicate([&ScenePath](const FEntry& Item) { return Item->ScenePath == ScenePath; });
	if (Match)
	{
		List->SetSelection(*Match);
	}
	else
	{
		List->ClearSelection();
		OnSelectionChanged(nullptr, ESelectInfo::Direct);
	}
}

void SMCModelManager::ToggleGroup(const FString& Category)
{
	const FEntry Previous = Selected();
	const FString PreviousPath = Previous.IsValid() ? Previous->ScenePath : FString();
	if (CollapsedGroups.Contains(Category))
	{
		CollapsedGroups.Remove(Category);
	}
	else
	{
		CollapsedGroups.Add(Category);
	}
	ApplyFilter();
	SelectScene(PreviousPath);
}

void SMCModelManager::ApplyFilter()
{
	const FString Needle = FilterText.TrimStartAndEnd();
	TArray<FEntry> Shown;
	for (const FEntry& Item : AllItems)
	{
		if (Needle.IsEmpty() || Item->DisplayName.Contains(Needle) || MCModelList::GroupLabel(MCModelList::GroupOf(*Item)).ToString().Contains(Needle) || Item->Folder.Contains(Needle)
			|| Item->AssetName.Contains(Needle) || Item->ImportId.Contains(Needle))
		{
			Shown.Add(Item);
		}
	}
	// Categories in name order, then the models with none, then other imports; models in name order inside each.
	auto Rank = [](const FString& Group) { return Group == MCModelList::OtherImportsGroup ? 2 : Group.IsEmpty() ? 1 : 0; };
	Shown.StableSort([&Rank](const FEntry& A, const FEntry& B)
	{
		const FString GroupA = MCModelList::GroupOf(*A);
		const FString GroupB = MCModelList::GroupOf(*B);
		if (Rank(GroupA) != Rank(GroupB))
		{
			return Rank(GroupA) < Rank(GroupB);
		}
		const int32 ByGroup = GroupA.Compare(GroupB, ESearchCase::IgnoreCase);
		return ByGroup != 0 ? ByGroup < 0 : A->DisplayName.Compare(B->DisplayName, ESearchCase::IgnoreCase) < 0;
	});

	ShownModels = Shown.Num();
	GroupCounts.Reset();
	FilteredItems.Reset();
	// One heading per group. With no category in use and no other imports the list stays flat.
	const bool bGrouped = Shown.ContainsByPredicate([](const FEntry& Item) { return !MCModelList::GroupOf(*Item).IsEmpty(); });
	FString Current;
	bool bFirst = true;
	for (const FEntry& Item : Shown)
	{
		const FString Group = MCModelList::GroupOf(*Item);
		if (bGrouped && (bFirst || !Group.Equals(Current, ESearchCase::IgnoreCase)))
		{
			Current = Group;
			bFirst = false;
			const FEntry Heading = MakeShared<FMCSceneEntry>();
			Heading->Category = Current;
			FilteredItems.Add(Heading);
		}
		++GroupCounts.FindOrAdd(bGrouped ? Current : FString());
		// A search opens every group, so a match is never hidden inside a folded one.
		if (!bGrouped || !Needle.IsEmpty() || !CollapsedGroups.Contains(Current))
		{
			FilteredItems.Add(Item);
		}
	}
	if (List.IsValid())
	{
		List->RequestListRefresh();
	}
}

void SMCModelManager::OnSelectionChanged(FEntry Item, ESelectInfo::Type SelectInfo)
{
	if (Item.IsValid() && MCModelList::IsHeading(*Item))
	{
		Item.Reset();
	}
	LevelItems.Reset();
	if (Item.IsValid())
	{
		// Models saved before the mode had its own tag: read it from the settings record, once per refresh.
		if (Item->TranslucentMode.IsEmpty() && Item->bHasSettings)
		{
			TStrongObjectPtr<UMCSettings> Recorded(NewObject<UMCSettings>(GetTransientPackage(), NAME_None, RF_Transient));
			if (MCModels::ReadRecordedSettings(Item->ScenePath, *Recorded))
			{
				Item->TranslucentMode = MCModels::TranslucentLabel(Recorded->TranslucentHandling);
			}
		}
		for (const FString& Level : Item->Levels)
		{
			LevelItems.Add(MakeShared<FString>(Level));
		}
	}
	if (LevelList.IsValid())
	{
		LevelList->RequestListRefresh();
	}
	// The section only follows the selection while open, because loading the settings record reads the scene asset.
	if (bReimportOpen && ReimportPanel.IsValid())
	{
		ReimportPanel->SetModel(Item);
	}
}

SMCModelManager::FEntry SMCModelManager::Selected() const
{
	if (!List.IsValid())
	{
		return nullptr;
	}
	const TArray<FEntry> Items = List->GetSelectedItems();
	return Items.Num() > 0 && !MCModelList::IsHeading(*Items[0]) ? Items[0] : nullptr;
}

FText SMCModelManager::GetCountText() const
{
	if (ShownModels == AllItems.Num())
	{
		return FText::Format(LOCTEXT("CountAll", "{0} {0}|plural(one=model,other=models)"), AllItems.Num());
	}
	return FText::Format(LOCTEXT("CountFiltered", "{0} of {1} models"), FText::AsNumber(ShownModels), FText::AsNumber(AllItems.Num()));
}

#undef LOCTEXT_NAMESPACE
