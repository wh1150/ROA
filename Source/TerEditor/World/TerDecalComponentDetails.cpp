// Copyright Epic Games, Inc. All Rights Reserved.
#include "TerDecalComponentDetails.h"

#include "AssetRegistry/IAssetRegistry.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "IDetailPropertyRow.h"
#include "Map/TerDecalComponent.h"
#include "Map/TerDecalSettings.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "PropertyCustomizationHelpers.h"
#include "PropertyHandle.h"

namespace TerDecalDetails
{
	/** Follows the "Parent" asset registry tag up the instance chain, so nothing has to be loaded to filter the list. */
	static bool IsAssetInFamily(const FAssetData& Asset, const FSoftObjectPath& FamilyParent)
	{
		if (FamilyParent.IsNull())
		{
			return true;
		}
		const IAssetRegistry& AssetRegistry = IAssetRegistry::GetChecked();
		FAssetData Current = Asset;
		for (int32 Depth = 0; Current.IsValid() && Depth < 16; ++Depth)
		{
			if (Current.GetSoftObjectPath() == FamilyParent)
			{
				return true;
			}
			FString ParentText;
			if (!Current.GetTagValue(TEXT("Parent"), ParentText) || ParentText.IsEmpty() || ParentText == TEXT("None"))
			{
				return false;
			}
			const FSoftObjectPath ParentPath(FPackageName::ExportTextPathToObjectPath(ParentText));
			if (ParentPath == FamilyParent)
			{
				return true;
			}
			Current = AssetRegistry.GetAssetByObjectPath(ParentPath);
		}
		return false;
	}
}

TSharedRef<IDetailCustomization> FTerDecalComponentDetails::MakeInstance()
{
	return MakeShared<FTerDecalComponentDetails>();
}

void FTerDecalComponentDetails::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
{
	const TSharedRef<IPropertyHandle> UseGraffiti = DetailBuilder.GetProperty(
		GET_MEMBER_NAME_CHECKED(UTerDecalComponent, bUseGraffiti), UTerDecalComponent::StaticClass());
	// DecalMaterial is protected in UDecalComponent, so it is looked up by name.
	const TSharedRef<IPropertyHandle> DecalMaterial = DetailBuilder.GetProperty(
		FName(TEXT("DecalMaterial")), UDecalComponent::StaticClass());
	if (!DecalMaterial->IsValidHandle() || !UseGraffiti->IsValidHandle())
	{
		return;
	}

	IDetailPropertyRow* Row = DetailBuilder.EditDefaultProperty(DecalMaterial);
	if (!Row)
	{
		return;
	}

	// Hide assets outside the selected family. With several components that disagree on Use Graffiti, show everything.
	const auto ShouldFilter = [UseGraffiti](const FAssetData& Asset)
	{
		bool bGraffiti = false;
		if (UseGraffiti->GetValue(bGraffiti) != FPropertyAccess::Success)
		{
			return false;
		}
		return !TerDecalDetails::IsAssetInFamily(Asset, GetDefault<UTerDecalSettings>()->GetFamilyParent(bGraffiti));
	};

	Row->CustomWidget()
		.NameContent()
		[
			DecalMaterial->CreatePropertyNameWidget()
		]
		.ValueContent()
		.MinDesiredWidth(250.0f)
		.MaxDesiredWidth(0.0f)
		[
			SNew(SObjectPropertyEntryBox)
			.PropertyHandle(DecalMaterial)
			.AllowedClass(UMaterialInterface::StaticClass())
			.ThumbnailPool(DetailBuilder.GetThumbnailPool())
			.OnShouldFilterAsset_Lambda(ShouldFilter)
		];
}
