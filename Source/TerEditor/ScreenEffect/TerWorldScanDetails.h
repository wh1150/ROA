#pragma once

#include "IPropertyTypeCustomization.h"

/** Hides derived Hold only on Settings authored with an explicit element total duration. */
class FTerWorldScanSettingsDetails final : public IPropertyTypeCustomization
{
public:
    static TSharedRef<IPropertyTypeCustomization> MakeInstance();
    virtual void CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle,
        FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils) override;
    virtual void CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle,
        IDetailChildrenBuilder& Children, IPropertyTypeCustomizationUtils& Utils) override;
};
