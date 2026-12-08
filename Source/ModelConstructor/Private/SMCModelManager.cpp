// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#include "SMCModelManager.h"
#include "SMCDialogs.h"
#include "SMCFields.h"
#include "SMCReimportPanel.h"
#include "MCLibrary.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserSingleton.h"
#include "Modules/ModuleManager.h"
#include "Styling/AppStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SHeaderRow.h"

#define LOCTEXT_NAMESPACE "ModelConstructor"

using MCModelList::SourceChanged;
using MCModelList::SourceMissing;

namespace
{
	constexpr float ActionWidth = 240.f;
	constexpr float LevelsHeight = 96.f;

	FString FormatTime(const FDateTime& Time)
	{
		return Time.GetTicks() > 0 ? Time.ToString(TEXT("%Y-%m-%d %H:%M UTC")) : FString(TEXT("unknown"));
	}
}

void SMCModelManager::Construct(const FArguments& InArgs)
{
	Icon = InArgs._Icon;
	OnImportNew = InArgs._OnImportNew;
	OnOpenSettings = InArgs._OnOpenSettings;
	OnOpenGuide = InArgs._OnOpenGuide;
	OnTemplatesChanged = InArgs._OnTemplatesChanged;

	ChildSlot
	[
		SNew(SSplitter)
		.Orientation(Orient_Horizontal)
		+ SSplitter::Slot().Value(0.36f).MinSize(MCFields::MinSidePanelWidth)
		[
			BuildSidebar()
		]
		+ SSplitter::Slot().Value(0.64f).MinSize(MCFields::MinMainPanelWidth)
		[
			BuildDetails()
		]
	];
}

TSharedRef<SWidget> SMCModelManager::BuildSidebar()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(MCFields::Gap, MCFields::Gap, 0.f, 0.f)
		[
			BuildTitleCard()
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(MCFields::Gap, MCFields::Gap, 0.f, 0.f)
		[
			BuildActions()
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(MCFields::Gap, MCFields::Gap, 0.f, MCFields::Gap)
		[
			BuildModelList()
		];
}

TSharedRef<SWidget> SMCModelManager::BuildTitleCard()
{
	return MCFields::Panel(
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Top)
		[
			MCFields::PageHeader(LOCTEXT("ManagerTitle", "Model Constructor"),
				LOCTEXT("ManagerIntro", "Imports Datasmith files into their own folder and level, ready for Nanite. Pick a model below to see where it came from, then re-import or remove it. Imported models don't need this plugin, so you can share and package them without it."))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(12.f, 2.f, 0.f, 0.f)
		[
			SNew(SImage)
			.Visibility(Icon ? EVisibility::Visible : EVisibility::Collapsed)
			.Image(Icon)
		],
		FMargin(12.f, 10.f));
}

TSharedRef<SWidget> SMCModelManager::BuildActions()
{
	return MCFields::Panel(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			MCFields::Section(LOCTEXT("ActionsHeading", "Actions"))
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 2.f)
		[
			MCFields::IconButton("Icons.Plus", LOCTEXT("ActionImport", "Import a new model..."), LOCTEXT("ActionImportTip", "Go to the Import page."),
				[this]() { OnImportNew.ExecuteIfBound(); }, true, /*bPrimary*/ true, ActionWidth)
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 2.f)
		[
			MCFields::IconButton("Icons.Settings", LOCTEXT("ActionSettings", "Edit import settings..."), LOCTEXT("ActionSettingsTip", "Go to the Settings page to view and edit templates."),
				[this]() { OnOpenSettings.ExecuteIfBound(FString()); }, true, /*bPrimary*/ false, ActionWidth)
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 2.f)
		[
			MCFields::IconButton("Icons.Help", LOCTEXT("ActionGuide", "Read the guide"), LOCTEXT("ActionGuideTip", "How each page works, what the settings mean, and examples."),
				[this]() { OnOpenGuide.ExecuteIfBound(); }, true, /*bPrimary*/ false, ActionWidth)
		],
		FMargin(12.f, 8.f));
}

TSharedRef<SWidget> SMCModelManager::BuildDetails()
{
	auto HasSelection = [this]() { return Selected().IsValid() ? EVisibility::Visible : EVisibility::Collapsed; };

	const TSharedRef<SWidget> Header = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock)
			.Font(MCFields::HeadingFont())
			.Text_Lambda([this]() { const FEntry Item = Selected(); return Item.IsValid() ? FText::FromString(Item->DisplayName) : FText::GetEmpty(); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
		[
			SNew(STextBlock)
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			.Text_Lambda([this]() { const FEntry Item = Selected(); return Item.IsValid() ? FText::FromString(Item->Folder) : FText::GetEmpty(); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
		[
			BuildCategoryRow()
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			.Visibility_Lambda([this]() { return GetStatusText().IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0.f, 1.f, 6.f, 0.f)
			[
				SNew(SImage)
				.Image(FAppStyle::GetBrush("Icons.Warning"))
				.DesiredSizeOverride(FVector2D(14.f, 14.f))
				.ColorAndOpacity(MCDialogs::WarningColor())
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.ColorAndOpacity(MCDialogs::WarningColor())
				.Text(this, &SMCModelManager::GetStatusText)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
		[
			BuildButtonRow()
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)
		[
			BuildDetailRows()
		];

	// The column scrolls as a whole, so the re-import section and its results are never squeezed off the bottom.
	return SAssignNew(DetailsScroll, SScrollBox)
		+ SScrollBox::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(MCFields::Gap, MCFields::Gap, MCFields::Gap, 0.f)
			[
				MCFields::Panel(
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Visibility_Lambda([this]() { return Selected().IsValid() ? EVisibility::Collapsed : EVisibility::Visible; })
						.ColorAndOpacity(FSlateColor::UseSubduedForeground())
						.Text_Lambda([this]()
						{
							return AllItems.Num() > 0 ? LOCTEXT("NoSelection", "Select a model in the list to see its details.")
								: LOCTEXT("NoModels", "No models yet. Use Import a new model to bring in a Datasmith file.");
						})
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox)
						.Visibility_Lambda(HasSelection)
						[
							Header
						]
					],
					FMargin(14.f, 12.f))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(MCFields::Gap, MCFields::Gap, MCFields::Gap, 0.f)
			[
				SNew(SBox)
				.Visibility_Lambda(HasSelection)
				[
					BuildLevels()
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(MCFields::Gap)
			[
				SAssignNew(ReimportPanel, SMCReimportPanel)
				.Visibility_Lambda([this]() { return bReimportOpen && Selected().IsValid() ? EVisibility::Visible : EVisibility::Collapsed; })
				.OnClose_Lambda([this]() { bReimportOpen = false; })
				.OnReimported_Lambda([this]()
				{
					const FEntry Item = Selected();
					const FString ScenePath = Item.IsValid() ? Item->ScenePath : FString();
					Refresh();
					SelectScene(ScenePath);
					if (DetailsScroll.IsValid())
					{
						DetailsScroll->ScrollToEnd();
					}
				})
			]
		];
}

TSharedRef<SWidget> SMCModelManager::BuildButtonRow()
{
	// Wraps, so a narrow panel shows every button on a second line instead of clipping the last ones.
	return SNew(SWrapBox)
		.UseAllottedSize(true)
		.InnerSlotPadding(FVector2D(4.f, 4.f))
		+ SWrapBox::Slot().VAlign(VAlign_Center)
		[
			SNew(SButton)
			.ButtonStyle(&FAppStyle::Get(), "PrimaryButton")
			.ContentPadding(FMargin(16.f, 4.f))
			.Text(LOCTEXT("ReimportOpen", "Re-import..."))
			.ToolTipText(LOCTEXT("ReimportOpenTip", "Open the re-import section below: choose the source and settings, then run it."))
			.IsEnabled_Lambda([this]() { return CanReimport(); })
			.OnClicked_Lambda([this]() { OpenReimport(); return FReply::Handled(); })
		]
		+ SWrapBox::Slot().VAlign(VAlign_Center)
		[
			SNew(SButton)
			.Text(LOCTEXT("ShowButton", "Show in Content Browser"))
			.OnClicked_Lambda([this]() { OnShowInContentBrowser(); return FReply::Handled(); })
		]
		+ SWrapBox::Slot().VAlign(VAlign_Center)
		[
			SNew(SButton)
			.Text(LOCTEXT("ShowSourceButton", "Show source file"))
			.ToolTipText_Lambda([this]()
			{
				return CanShowSource() ? LOCTEXT("ShowSourceTip", "Open the folder that holds the source file in the system file browser.")
					: LOCTEXT("ShowSourceNoneTip", "The source file was not recorded, or its folder is no longer there.");
			})
			.IsEnabled_Lambda([this]() { return CanShowSource(); })
			.OnClicked_Lambda([this]() { OnShowSource(); return FReply::Handled(); })
		]
		+ SWrapBox::Slot().VAlign(VAlign_Center)
		[
			SNew(SButton)
			.Text(LOCTEXT("AssessButton", "Assess instancing..."))
			.ToolTipText(LOCTEXT("AssessTip", "Count how many actors share a mesh and could be instanced, and how the model's translucent geometry is laid out. Reads the model's level and changes nothing."))
			.OnClicked_Lambda([this]() { OnAssess(); return FReply::Handled(); })
		]
		+ SWrapBox::Slot().VAlign(VAlign_Center)
		[
			SNew(SButton)
			.Text(LOCTEXT("RemoveButton", "Remove..."))
			.ToolTipText(LOCTEXT("RemoveTip", "Delete this model's folder and the assets its import created. Shows what will be deleted first. Only for models imported with this tool."))
			.IsEnabled_Lambda([this]() { return CanRemove(); })
			.OnClicked_Lambda([this]() { OnRemove(); return FReply::Handled(); })
		]
		+ SWrapBox::Slot().VAlign(VAlign_Center)
		[
			SNew(SComboButton)
			.HasDownArrow(true)
			.ToolTipText(LOCTEXT("ManagerMoreTip", "Copy paths, rename the model, or save its settings as a template."))
			.ButtonContent()
			[
				SNew(STextBlock).Text(LOCTEXT("ManagerMore", "More"))
			]
			.OnGetMenuContent(this, &SMCModelManager::MakeMoreMenu)
		];
}

TSharedRef<SWidget> SMCModelManager::BuildDetailRows()
{
	auto Value = [this](TFunction<FString(const FMCSceneEntry&)> Get)
	{
		return TAttribute<FText>::CreateLambda([this, Get]() { const FEntry Item = Selected(); return Item.IsValid() ? FText::FromString(Get(*Item)) : FText::GetEmpty(); });
	};
	auto Orange = [this](TFunction<bool(const FMCSceneEntry&)> Test)
	{
		return TAttribute<FSlateColor>::CreateLambda([this, Test]()
		{
			const FEntry Item = Selected();
			return Item.IsValid() && Test(*Item) ? MCDialogs::WarningColor() : FSlateColor::UseForeground();
		});
	};

	const TSharedRef<SWidget> ModelRows = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			MCFields::Section(LOCTEXT("ModelRowsHeading", "Model"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MCFields::ValueRow(LOCTEXT("InfoLevel", "Level"), Value([](const FMCSceneEntry& E)
			{
				if (E.LevelPath.IsEmpty())
				{
					return FString();
				}
				return E.bCreatedLevel ? E.LevelPath : E.LevelPath + TEXT("   (an existing level)");
			}))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MCFields::ValueRow(LOCTEXT("InfoScene", "Scene asset"), Value([](const FMCSceneEntry& E) { return E.ScenePath; }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MCFields::ValueRow(LOCTEXT("InfoTemplate", "Template"), Value([](const FMCSceneEntry& E) { return E.TemplateName; }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MCFields::ValueRow(LOCTEXT("InfoTranslucent", "Translucent"), Value([](const FMCSceneEntry& E) { return E.TranslucentMode; }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MCFields::ValueRow(LOCTEXT("InfoRoot", "Root"), Value([](const FMCSceneEntry& E) { return E.Root; }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MCFields::ValueRow(LOCTEXT("InfoId", "Import id"), Value([](const FMCSceneEntry& E) { return E.ImportId; }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MCFields::ValueRow(LOCTEXT("InfoInstancing", "Instancing"), Value([this](const FMCSceneEntry& E) { return Verdicts.FindRef(E.ScenePath); }))
		];

	const TSharedRef<SWidget> SourceRows = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			MCFields::Section(LOCTEXT("SourceRowsHeading", "Source"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MCFields::ValueRow(LOCTEXT("InfoSource", "File"),
				Value([](const FMCSceneEntry& E) { return E.SourceFile.IsEmpty() ? FString(TEXT("not recorded")) : E.SourceFile; }),
				Orange([](const FMCSceneEntry& E) { return SourceMissing(E); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MCFields::ValueRow(LOCTEXT("InfoImported", "Imported"),
				Value([](const FMCSceneEntry& E) { return E.bTimeIsImport ? FormatTime(E.Time) : FString(); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MCFields::ValueRow(LOCTEXT("InfoSaved", "Last saved"),
				Value([](const FMCSceneEntry& E) { return E.bTimeIsImport ? FString() : FormatTime(E.Time); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MCFields::ValueRow(LOCTEXT("InfoModified", "File modified"),
				Value([](const FMCSceneEntry& E) { return E.SourceModified.GetTicks() > 0 ? FormatTime(E.SourceModified) : FString(); }),
				Orange([](const FMCSceneEntry& E) { return SourceChanged(E); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MCFields::ValueRow(LOCTEXT("InfoSettings", "Settings"),
				Value([](const FMCSceneEntry& E) { return E.ImportId.IsEmpty() || E.bHasSettings ? FString() : FString(TEXT("not recorded (imported with an older version)")); }))
		];

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 16.f, 0.f)
		[
			ModelRows
		]
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			SourceRows
		];
}

TSharedRef<SWidget> SMCModelManager::BuildLevels()
{
	return MCFields::Panel(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				MCFields::Section(LOCTEXT("LevelsHeading", "Levels that use this model"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SButton)
				.Text(LOCTEXT("OpenLevel", "Open level"))
				.ToolTipText(LOCTEXT("OpenLevelTip", "Open the selected level, or the only one listed."))
				.IsEnabled_Lambda([this]() { return LevelItems.Num() == 1 || (LevelList.IsValid() && LevelList->GetNumItemsSelected() > 0); })
				.OnClicked_Lambda([this]() { OnOpenLevel(); return FReply::Handled(); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock)
			.Visibility_Lambda([this]() { return LevelItems.Num() == 0 ? EVisibility::Visible : EVisibility::Collapsed; })
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			.Text(LOCTEXT("NoLevels", "No saved level uses this model."))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox)
			.Visibility_Lambda([this]() { return LevelItems.Num() == 0 ? EVisibility::Collapsed : EVisibility::Visible; })
			.MaxDesiredHeight(LevelsHeight)
			[
				SAssignNew(LevelList, SListView<TSharedPtr<FString>>)
				.ListItemsSource(&LevelItems)
				.SelectionMode(ESelectionMode::Single)
				.OnGenerateRow_Lambda([](TSharedPtr<FString> Item, const TSharedRef<STableViewBase>& OwnerTable) -> TSharedRef<ITableRow>
				{
					return SNew(STableRow<TSharedPtr<FString>>, OwnerTable)
						.Padding(FMargin(4.f, 1.f))
						[
							SNew(STextBlock).Text(FText::FromString(*Item))
						];
				})
				.OnMouseButtonDoubleClick_Lambda([this](TSharedPtr<FString>) { OnOpenLevel(); })
			]
		],
		FMargin(10.f, 8.f));
}

FText SMCModelManager::GetStatusText() const
{
	const FEntry Item = Selected();
	if (!Item.IsValid())
	{
		return FText::GetEmpty();
	}
	if (Item->ImportId.IsEmpty())
	{
		return LOCTEXT("StatusNotOurs", "Not imported with Model Constructor, so it can't be re-imported or removed here.");
	}
	TArray<FText> Lines;
	if (!Item->bCreatedLevel)
	{
		Lines.Add(LOCTEXT("StatusNoOwnLevel", "Imported into an existing level, so it can't be re-imported. Remove it and import it again instead."));
	}
	if (SourceMissing(*Item))
	{
		Lines.Add(LOCTEXT("StatusSourceMissing", "The source file is not where it was. Choose its new place when you re-import."));
	}
	else if (SourceChanged(*Item))
	{
		Lines.Add(LOCTEXT("StatusSourceChanged", "The source file is newer than this import. Re-import to update the model."));
	}
	return FText::Join(FText::FromString(TEXT("\n")), Lines);
}

bool SMCModelManager::CanReimport() const
{
	const FEntry Item = Selected();
	return Item.IsValid() && !Item->ImportId.IsEmpty() && Item->bCreatedLevel;
}

bool SMCModelManager::CanRemove() const
{
	const FEntry Item = Selected();
	return Item.IsValid() && !Item->ImportId.IsEmpty();
}

void SMCModelManager::OpenReimport()
{
	bReimportOpen = true;
	ReimportPanel->RefreshTemplates();
	ReimportPanel->SetModel(Selected());
	if (DetailsScroll.IsValid())
	{
		DetailsScroll->ScrollDescendantIntoView(ReimportPanel, true, EDescendantScrollDestination::TopOrLeft);
	}
}

#undef LOCTEXT_NAMESPACE
