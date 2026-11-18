#include "TerTimeValueDetails.h"

#include "DetailWidgetRow.h"
#include "PropertyHandle.h"
#include "Combat/TerTimeTypes.h"
#include "Widgets/SBoxPanel.h"

TSharedRef<IPropertyTypeCustomization> FTerTimeValueDetails::MakeInstance()
{
	return MakeShared<FTerTimeValueDetails>();
}

void FTerTimeValueDetails::CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle,
	FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils)
{
	const auto Seconds = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FTerTimeValue, Seconds)).ToSharedRef();
	const auto Basis = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FTerTimeValue, Basis)).ToSharedRef();
	HeaderRow.NameContent()[PropertyHandle->CreatePropertyNameWidget()]
		.ValueContent().MinDesiredWidth(240.0f).MaxDesiredWidth(400.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.55f)
			[
				Seconds->CreatePropertyValueWidget()
			]
			+ SHorizontalBox::Slot().FillWidth(0.45f).Padding(6.0f, 0.0f)
			[
				Basis->CreatePropertyValueWidget()
			]
		];
}

void FTerTimeValueDetails::CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle,
	IDetailChildrenBuilder& Children, IPropertyTypeCustomizationUtils& Utils)
{
}
