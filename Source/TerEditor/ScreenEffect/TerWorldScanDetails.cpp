#include "TerWorldScanDetails.h"

#include "Camera/ScreenEffect/TerDodgeWorldScanSettings.h"
#include "DetailWidgetRow.h"
#include "IDetailChildrenBuilder.h"
#include "PropertyHandle.h"
#include "UObject/UnrealType.h"

TSharedRef<IPropertyTypeCustomization> FTerWorldScanSettingsDetails::MakeInstance()
{
    return MakeShared<FTerWorldScanSettingsDetails>();
}

void FTerWorldScanSettingsDetails::CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle,
    FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils)
{
    HeaderRow.NameContent()[PropertyHandle->CreatePropertyNameWidget()]
        .ValueContent()[PropertyHandle->CreatePropertyValueWidget()];
}

void FTerWorldScanSettingsDetails::CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle,
    IDetailChildrenBuilder& Children, IPropertyTypeCustomizationUtils& Utils)
{
    const FProperty* SettingsProperty = PropertyHandle->GetProperty();
    const bool bDerivedHold = SettingsProperty && SettingsProperty->HasMetaData(TEXT("ScreenEffectTotalDuration"));
    uint32 Count = 0;
    PropertyHandle->GetNumChildren(Count);
    for (uint32 Index = 0; Index < Count; ++Index)
    {
        const TSharedPtr<IPropertyHandle> Child = PropertyHandle->GetChildHandle(Index);
        if (!Child.IsValid() || !Child->GetProperty() || !Child->GetProperty()->HasAnyPropertyFlags(CPF_Edit))
        {
            continue;
        }
        if (bDerivedHold && Child->GetProperty()->GetFName() == GET_MEMBER_NAME_CHECKED(FTerDodgeWorldScanSettings, HoldDuration))
        {
            continue;
        }
        Children.AddProperty(Child.ToSharedRef());
    }
}
