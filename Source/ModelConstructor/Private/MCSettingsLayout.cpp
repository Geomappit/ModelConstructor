// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#include "MCSettingsLayout.h"
#include "MCSettings.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "IDetailPropertyRow.h"
#include "PropertyHandle.h"
#include "UObject/UnrealType.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	/** The bool a property's EditCondition names, when the condition is a single bool. */
	const FBoolProperty* EditConditionOf(const FProperty& Property)
	{
		const FString Condition = Property.GetMetaData(TEXT("EditCondition")).TrimStartAndEnd();
		return Condition.IsEmpty() ? nullptr : FindFProperty<FBoolProperty>(UMCSettings::StaticClass(), *Condition);
	}
}

TSharedRef<IDetailCustomization> FMCSettingsLayout::Make(FArgs InArgs)
{
	return MakeShareable(new FMCSettingsLayout(MoveTemp(InArgs)));
}

void FMCSettingsLayout::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
{
	const MCTemplates::EGroup Shown = Args.GetGroup ? Args.GetGroup() : MCTemplates::EGroup::Template;
	const TFunction<bool()> IsEditable = Args.IsEditable;
	const TWeakObjectPtr<UMCSettings> Object = Args.Object;

	// Declaration order, so the groups and rows read the same as the settings class.
	for (TFieldIterator<FProperty> It(UMCSettings::StaticClass()); It; ++It)
	{
		const FProperty* Property = *It;
		if (!Property->HasAnyPropertyFlags(CPF_Edit))
		{
			continue;
		}
		const TSharedRef<IPropertyHandle> Handle = DetailBuilder.GetProperty(Property->GetFName(), UMCSettings::StaticClass());
		if (!Handle->IsValidHandle())
		{
			continue;
		}
		if (MCTemplates::GroupOf(*Property) != Shown)
		{
			DetailBuilder.HideProperty(Handle);
			continue;
		}

		IDetailCategoryBuilder& Category = DetailBuilder.EditCategory(FName(*Property->GetMetaData(TEXT("Category"))));
		IDetailPropertyRow& Row = Category.AddProperty(Handle);
		Row.OverrideResetToDefault(FResetToDefaultOverride::Hide());

		TSharedPtr<SWidget> NameWidget;
		TSharedPtr<SWidget> ValueWidget;
		Row.GetDefaultWidgets(NameWidget, ValueWidget);

		const FBoolProperty* Condition = EditConditionOf(*Property);
		auto IsEnabled = [IsEditable, Object, Condition]()
		{
			if (IsEditable && !IsEditable())
			{
				return false;
			}
			const UMCSettings* Settings = Object.Get();
			return !Condition || !Settings || Condition->GetPropertyValue_InContainer(Settings);
		};

		// Arrays keep their element rows under the header.
		const bool bShowChildren = Property->IsA<FArrayProperty>();
		const FText Help = FText::FromString(Property->GetMetaData(TEXT("ShortHelp")));

		// The description sits under the name, where it has the width to wrap, and the value keeps a
		// fixed width so the rows line up whatever the panel size.
		Row.CustomWidget(bShowChildren)
			.NameContent()
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
				[
					NameWidget.ToSharedRef()
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 8.f, 5.f)
				[
					SNew(STextBlock)
					.Visibility(Help.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible)
					.Text(Help)
					.ToolTipText(Property->GetToolTipText())
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Font(IDetailLayoutBuilder::GetDetailFont())
					.AutoWrapText(true)
				]
			]
			.ValueContent()
			.MinDesiredWidth(ValueMinWidth)
			.MaxDesiredWidth(ValueWidth)
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.IsEnabled_Lambda(IsEnabled)
				[
					ValueWidget.ToSharedRef()
				]
			];
	}
}
