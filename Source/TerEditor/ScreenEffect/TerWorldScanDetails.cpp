#include "TerWorldScanDetails.h"

#include "Camera/Effect/TerDodgeWorldScanSettings.h"
#include "Camera/ScreenEffect/TerScreenEffectSpecialized.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "IDetailChildrenBuilder.h"
#include "PropertyHandle.h"
#include "PropertyRestriction.h"
#include "UObject/UnrealType.h"

TSharedRef<IDetailCustomization> FTerWorldScanElementDetails::MakeInstance()
{
    return MakeShared<FTerWorldScanElementDetails>();
}

void FTerWorldScanElementDetails::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
{
    const TSharedRef<IPropertyHandle> Length = DetailBuilder.GetProperty(
        GET_MEMBER_NAME_CHECKED(UTerScreenEffectElement, LengthMode));
    const TSharedRef<FPropertyRestriction> Restriction = MakeShared<FPropertyRestriction>(
        NSLOCTEXT("TerWorldScanDetails", "FiniteOnly", "WorldScan supports Fixed or Request duration only."));
    Restriction->AddHiddenValue(TEXT("Persistent"));
    Length->AddRestriction(Restriction);

    DetailBuilder.HideProperty(GET_MEMBER_NAME_CHECKED(UTerScreenEffectElement, StartDuration));
    DetailBuilder.HideProperty(GET_MEMBER_NAME_CHECKED(UTerScreenEffectElement, LoopPeriod));
    DetailBuilder.HideProperty(GET_MEMBER_NAME_CHECKED(UTerScreenEffectElement, StartCurve));
}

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
