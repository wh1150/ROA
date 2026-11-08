#include "TerHitVFXEntryDetails.h"

#include "DetailWidgetRow.h"
#include "IDetailChildrenBuilder.h"
#include "IDetailGroup.h"
#include "IDetailPropertyRow.h"
#include "PropertyHandle.h"
#include "VFX/Hit/TerHitVFXTypes.h"

TSharedRef<IPropertyTypeCustomization> FTerHitVFXEntryDetails::MakeInstance()
{
	return MakeShared<FTerHitVFXEntryDetails>();
}

void FTerHitVFXEntryDetails::CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle,
	FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils)
{
	HeaderRow.NameContent()[PropertyHandle->CreatePropertyNameWidget()]
		.ValueContent()[PropertyHandle->CreatePropertyValueWidget()];
}

void FTerHitVFXEntryDetails::CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle,
	IDetailChildrenBuilder& Children, IPropertyTypeCustomizationUtils& Utils)
{
	Children.AddProperty(PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FTerHitVFXEntry, AttackEffect)).ToSharedRef());
	Children.AddProperty(PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FTerHitVFXEntry, ReceiveEffect)).ToSharedRef());

	IDetailGroup& Scratch = Children.AddGroup(TEXT("ScratchEffect"),
		NSLOCTEXT("TerHitVFX", "ScratchEffect", "Scratch Effect"));
	Scratch.AddPropertyRow(PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FTerHitVFXEntry, ScratchSystem)).ToSharedRef())
		.DisplayName(NSLOCTEXT("TerHitVFX", "ScratchSystem", "System"));
	Scratch.AddPropertyRow(PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FTerHitVFXEntry, bAttachScratchToTarget)).ToSharedRef())
		.DisplayName(NSLOCTEXT("TerHitVFX", "AttachScratchToTarget", "Attach to Target"));
	Scratch.AddPropertyRow(PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FTerHitVFXEntry, ScratchDirection)).ToSharedRef())
		.DisplayName(NSLOCTEXT("TerHitVFX", "ScratchDirection", "Direction"));
}
