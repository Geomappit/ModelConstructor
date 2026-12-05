// Copyright 2026 GeoMappit. Licensed under the Apache License, Version 2.0. See LICENSE in the plugin root.

#pragma once

#include "CoreMinimal.h"
#include "IDetailCustomization.h"
#include "MCTemplates.h"
#include "UObject/WeakObjectPtrTemplates.h"

class UMCSettings;

/**
 * Details layout for the Settings page: shows one group of settings, each row as a name with a short
 * description under it, taken from the ShortHelp metadata, and the value beside them. Reset-to-default is hidden, because the archetype of an
 * edited copy is the Import page settings, not the template's own defaults.
 */
class FMCSettingsLayout : public IDetailCustomization
{
public:
	struct FArgs
	{
		/** The settings object the view edits. Read for edit conditions. */
		TWeakObjectPtr<UMCSettings> Object;
		/** The group to show. Read each time the view refreshes. */
		TFunction<MCTemplates::EGroup()> GetGroup;
		/** False while a built-in template is shown. */
		TFunction<bool()> IsEditable;
	};

	static TSharedRef<IDetailCustomization> Make(FArgs InArgs);

	virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override;

	/** The value control is kept between these widths, so it neither stretches across the panel nor collapses. */
	static constexpr float ValueMinWidth = 140.f;
	static constexpr float ValueWidth = 260.f;

private:
	explicit FMCSettingsLayout(FArgs InArgs) : Args(MoveTemp(InArgs)) {}

	FArgs Args;
};
