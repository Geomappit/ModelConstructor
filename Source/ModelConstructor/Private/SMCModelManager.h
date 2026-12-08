// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#pragma once

#include "CoreMinimal.h"
#include "MCTypes.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"

class SMCReimportPanel;
class SScrollBox;
struct FSlateBrush;

/** Checks on a model's source file, shared by the list and the details. */
namespace MCModelList
{
	/** Group key for scenes that were not imported with this tool. The slashes keep it apart from any category a user types. */
	inline const TCHAR* OtherImportsGroup = TEXT("/OtherImports/");

	/** The heading a model is listed under: the built-in group for other imports, else its category. */
	FString GroupOf(const FMCSceneEntry& Entry);

	FText GroupLabel(const FString& Group);
	FLinearColor GroupColor(const FString& Group);

	/** True when the source file on disk is newer than the import. */
	bool SourceChanged(const FMCSceneEntry& Entry);

	/** True when a source file is recorded but is no longer there. */
	bool SourceMissing(const FMCSceneEntry& Entry);

	/** True for the heading row of a category in the list. */
	bool IsHeading(const FMCSceneEntry& Entry);
}

/**
 * Model Manager page: every Datasmith scene in the project on the left; the selected model's details,
 * levels and actions on the right, with a re-import section that opens under the details.
 */
class SMCModelManager : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnTemplateNamed, const FString& /*Name*/);

	SLATE_BEGIN_ARGS(SMCModelManager) : _Icon(nullptr) {}
		/** Shown in the title card. */
		SLATE_ARGUMENT(const FSlateBrush*, Icon)
		SLATE_EVENT(FSimpleDelegate, OnImportNew)
		/** Opens the Settings page, on a template when the name is not empty. */
		SLATE_EVENT(FOnTemplateNamed, OnOpenSettings)
		SLATE_EVENT(FSimpleDelegate, OnOpenGuide)
		/** Fires after this page adds a template. */
		SLATE_EVENT(FSimpleDelegate, OnTemplatesChanged)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SMCModelManager() override;

	void Refresh();
	void RefreshIfStale();
	void MarkStale() { bStale = true; }
	void RefreshTemplates();

private:
	using FEntry = TSharedPtr<FMCSceneEntry>;

	TSharedRef<SWidget> BuildSidebar();
	TSharedRef<SWidget> BuildTitleCard();
	TSharedRef<SWidget> BuildActions();
	TSharedRef<SWidget> BuildModelList();
	TSharedRef<SWidget> BuildDetails();
	TSharedRef<SWidget> BuildDetailRows();
	TSharedRef<SWidget> BuildButtonRow();
	TSharedRef<SWidget> BuildLevels();
	TSharedRef<SWidget> MakeMoreMenu();
	TSharedRef<SWidget> MakeCategoryMenu();
	TSharedRef<SWidget> BuildCategoryRow();
	TSharedRef<ITableRow> MakeListRow(FEntry Item, const TSharedRef<STableViewBase>& OwnerTable);

	void ApplyFilter();
	void OnSelectionChanged(FEntry Item, ESelectInfo::Type SelectInfo);
	FEntry Selected() const;
	void SelectScene(const FString& ScenePath);
	FText GetCountText() const;
	FText GetStatusText() const;
	bool CanReimport() const;
	bool CanRemove() const;

	void OpenReimport();
	void OnShowInContentBrowser();
	bool CanShowSource() const;
	void OnShowSource();
	void OnOpenLevel();
	void OnRename();
	void OnRemove();
	void OnSaveAsTemplate();
	void OnAssess();
	void OnRemoveMaskedCopies();
	void OnAdopt();
	/** Offers to open the model's level when it is not the open one. False when the user declines or it cannot be opened. */
	bool OpenModelLevel(const FMCSceneEntry& Entry, const FText& Reason);
	void SetCategory(const FString& Category);
	void ToggleGroup(const FString& Category);
	void OnAssetRegistryLoaded();

	FSimpleDelegate OnImportNew;
	FOnTemplateNamed OnOpenSettings;
	FSimpleDelegate OnOpenGuide;
	FSimpleDelegate OnTemplatesChanged;
	const FSlateBrush* Icon = nullptr;

	bool bIncludePlugins = false;
	bool bStale = true;
	bool bReimportOpen = false;
	FString FilterText;

	TArray<FEntry> AllItems;
	/** Models that pass the search, under one heading row per category. A heading row has an empty scene path. */
	TArray<FEntry> FilteredItems;
	int32 ShownModels = 0;
	TMap<FString, int32> GroupCounts;
	/** Other imports start folded: they are listed for reference, not managed here. */
	TSet<FString> CollapsedGroups = { FString(MCModelList::OtherImportsGroup) };
	/** The verdict of the last assessment of each scene in this editor session. */
	TMap<FString, FString> Verdicts;
	FDelegateHandle RegistryLoadedHandle;
	TArray<TSharedPtr<FString>> LevelItems;

	TSharedPtr<SListView<FEntry>> List;
	TSharedPtr<SListView<TSharedPtr<FString>>> LevelList;
	TSharedPtr<SMCReimportPanel> ReimportPanel;
	TSharedPtr<SScrollBox> DetailsScroll;
};
