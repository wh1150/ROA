// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "IDetailCustomization.h"

/**
 * Decal Material picker of a Ter Decal: lists only instances of the family Use Graffiti selects
 * (Project Settings > Ter Decal: Graffiti Parent / Decal Parent).
 */
class FTerDecalComponentDetails final : public IDetailCustomization
{
public:
	static TSharedRef<IDetailCustomization> MakeInstance();
	virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override;
};
