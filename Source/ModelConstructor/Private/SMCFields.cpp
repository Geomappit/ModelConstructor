// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#include "SMCFields.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Misc/Crc.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "ModelConstructor"

namespace
{
	constexpr float ValueNameWidth = 130.f;
	constexpr float DescriptionMaxWidth = 900.f;
}

FSlateFontInfo MCFields::TitleFont() { return FCoreStyle::GetDefaultFontStyle("Bold", 18); }
FSlateFontInfo MCFields::HeadingFont() { return FCoreStyle::GetDefaultFontStyle("Bold", 14); }
FSlateFontInfo MCFields::SectionFont() { return FCoreStyle::GetDefaultFontStyle("Bold", 11); }

TSharedRef<SWidget> MCFields::Label(const FText& Text)
{
	return SNew(SBox)
		.WidthOverride(LabelWidth)
		[
			SNew(STextBlock).Text(Text).ToolTipText(Text).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
		];
}

TSharedRef<SWidget> MCFields::Group(const FText& Title, const TSharedRef<SWidget>& Content)
{
	return Panel(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(STextBlock).Text(Title).Font(SectionFont()).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Content
		],
		FMargin(8.f, 6.f, 8.f, 8.f));
}

TSharedRef<SWidget> MCFields::Panel(const TSharedRef<SWidget>& Content, FMargin Padding)
{
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(Padding)
		[
			Content
		];
}

TSharedRef<SWidget> MCFields::PageHeader(const FText& Title, const FText& Description)
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Text(Title).Font(TitleFont()).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
		[
			// The slot's width does not depend on the text's own wrapped size, so the text widens again
			// when the page does. Left-aligning a wrapped block would keep it at its narrowest wrap.
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).MaxWidth(DescriptionMaxWidth)
			[
				SNew(STextBlock)
				.Text(Description)
				.AutoWrapText(true)
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			]
		];
}

TSharedRef<SWidget> MCFields::Section(const FText& Title)
{
	return SNew(STextBlock).Text(Title).Font(SectionFont()).OverflowPolicy(ETextOverflowPolicy::Ellipsis);
}

TSharedRef<SWidget> MCFields::ValueRow(const FText& Name, TAttribute<FText> Value, TAttribute<FSlateColor> Color)
{
	return SNew(SHorizontalBox)
		.Visibility_Lambda([Value]() { return Value.Get().IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 2.f, 8.f, 2.f)
		[
			SNew(SBox)
			.WidthOverride(ValueNameWidth)
			[
				SNew(STextBlock)
				.Text(Name)
				.ToolTipText(Name)
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 2.f)
		[
			SNew(STextBlock)
			.Text(Value)
			.ToolTipText(Value)
			.ColorAndOpacity(Color)
			.AutoWrapText(true)
		];
}

TSharedRef<SWidget> MCFields::IconButton(FName Icon, const FText& LabelText, const FText& ToolTip, TFunction<void()> OnClick, TAttribute<bool> IsEnabled, bool bPrimary, float Width)
{
	return SNew(SBox)
		.WidthOverride(Width > 0.f ? FOptionalSize(Width) : FOptionalSize())
		[
			SNew(SButton)
			.ButtonStyle(&FAppStyle::Get(), bPrimary ? "PrimaryButton" : "Button")
			.ContentPadding(Width > 0.f ? FMargin(8.f, 4.f) : FMargin(4.f, 2.f))
			.ToolTipText(ToolTip)
			.IsEnabled(IsEnabled)
			.OnClicked_Lambda([OnClick]()
			{
				OnClick();
				return FReply::Handled();
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(SImage).Image(FAppStyle::GetBrush(Icon)).ColorAndOpacity(FSlateColor::UseForeground())
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(LabelText).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
			]
		];
}

FLinearColor MCFields::CategoryColor(const FString& Category)
{
	if (Category.IsEmpty())
	{
		return FLinearColor(0.08f, 0.08f, 0.08f);
	}
	// The golden angle spreads neighbouring hash values far apart on the colour wheel.
	const float Hue = FMath::Fmod(static_cast<float>(FCrc::StrCrc32(*Category.ToLower()) % 360u) * 137.508f, 360.f);
	return FLinearColor(Hue, 0.62f, 0.42f).HSVToLinearRGB();
}

TSharedRef<SWidget> MCFields::Pill(TAttribute<FText> Text, TAttribute<FSlateColor> Background)
{
	static const FSlateRoundedBoxBrush Brush(FLinearColor::White, 9.f);
	return SNew(SBorder)
		.BorderImage(&Brush)
		.BorderBackgroundColor(Background)
		.Padding(FMargin(9.f, 1.f, 9.f, 2.f))
		.VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(Text)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
			.ColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.95f))
		];
}

TSharedRef<SWidget> MCFields::TranslucentRow(TAttribute<EMCTranslucentHandling> Value, TFunction<void(EMCTranslucentHandling)> OnChanged)
{
	using FOption = TSharedPtr<EMCTranslucentHandling>;
	// The combo box keeps a pointer to its options, so they live for the whole session.
	static TArray<FOption> Options = {
		MakeShared<EMCTranslucentHandling>(EMCTranslucentHandling::KeepTranslucent),
		MakeShared<EMCTranslucentHandling>(EMCTranslucentHandling::Dither) };

	auto NameOf = [](EMCTranslucentHandling Handling)
	{
		return StaticEnum<EMCTranslucentHandling>()->GetDisplayNameTextByValue(static_cast<int64>(Handling));
	};
	auto TipOf = [](EMCTranslucentHandling Handling)
	{
		const UEnum* Enum = StaticEnum<EMCTranslucentHandling>();
		return Enum->GetToolTipTextByIndex(Enum->GetIndexByValue(static_cast<int64>(Handling)));
	};

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
		[
			Label(LOCTEXT("TranslucentLabel", "Translucent"))
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(SComboBox<FOption>)
			.OptionsSource(&Options)
			.ToolTipText_Lambda([Value, TipOf]() { return TipOf(Value.Get()); })
			.OnGenerateWidget_Lambda([NameOf, TipOf](FOption Item) -> TSharedRef<SWidget>
			{
				return SNew(STextBlock).Text(NameOf(*Item)).ToolTipText(TipOf(*Item));
			})
			.OnSelectionChanged_Lambda([OnChanged](FOption Item, ESelectInfo::Type)
			{
				if (Item.IsValid())
				{
					OnChanged(*Item);
				}
			})
			[
				// Shows the value rather than the picked item, so a value set elsewhere is shown too.
				SNew(STextBlock)
				.Text_Lambda([Value, NameOf]() { return NameOf(Value.Get()); })
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
		];
}

TSharedRef<SWidget> MCFields::PathRow(const FText& LabelText, TAttribute<FText> Value, TFunction<void(const FString&)> OnCommitted, TFunction<void()> OnBrowse, TAttribute<bool> IsEnabled)
{
	return SNew(SHorizontalBox)
		.IsEnabled(IsEnabled)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
		[
			Label(LabelText)
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(SEditableTextBox)
			.Text(Value)
			.OnTextCommitted_Lambda([OnCommitted](const FText& Text, ETextCommit::Type) { OnCommitted(Text.ToString()); })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 0.f, 0.f)
		[
			SNew(SButton)
			.Text(LOCTEXT("BrowseButton", "..."))
			.ToolTipText(LOCTEXT("BrowseButtonTip", "Browse"))
			.OnClicked_Lambda([OnBrowse]()
			{
				OnBrowse();
				return FReply::Handled();
			})
		];
}

#undef LOCTEXT_NAMESPACE
