#pragma once

#include "IPropertyTypeCustomization.h"

// --- 마커 설정 구조체의 Category 경로를 실제 접이식 Details 그룹으로 표시한다.
class FTerTargetInfoDetails final : public IPropertyTypeCustomization
{
public:
    static TSharedRef<IPropertyTypeCustomization> MakeInstance();
    virtual void CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle,
        FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils) override;
    virtual void CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle,
        IDetailChildrenBuilder& Children, IPropertyTypeCustomizationUtils& Utils) override;
};
