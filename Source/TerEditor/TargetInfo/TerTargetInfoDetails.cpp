#include "TerTargetInfoDetails.h"

#include "DetailWidgetRow.h"
#include "IDetailChildrenBuilder.h"
#include "IDetailGroup.h"
#include "PropertyHandle.h"
#include "UObject/UnrealType.h"
#include "UI/TargetInfo/TerTargetInfoWidget.h"

TSharedRef<IPropertyTypeCustomization> FTerTargetInfoDetails::MakeInstance()
{
    return MakeShared<FTerTargetInfoDetails>();
}

void FTerTargetInfoDetails::CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle,
    FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils)
{
    HeaderRow.NameContent()[PropertyHandle->CreatePropertyNameWidget()]
        .ValueContent()[PropertyHandle->CreatePropertyValueWidget()];
}

void FTerTargetInfoDetails::CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle,
    IDetailChildrenBuilder& Children, IPropertyTypeCustomizationUtils& Utils)
{
    TMap<FString, IDetailGroup*> Groups;
    TArray<UObject*> Owners;
    PropertyHandle->GetOuterObjects(Owners);
    uint32 Count = 0;
    PropertyHandle->GetNumChildren(Count);
    for (uint32 Index = 0; Index < Count; ++Index)
    {
        const TSharedPtr<IPropertyHandle> Child = PropertyHandle->GetChildHandle(Index);
        if (!Child.IsValid()) continue;
        const FProperty* Property = Child->GetProperty();
        if (!Property || !Property->HasAnyPropertyFlags(CPF_Edit)) continue;
        const FName PropertyName = Property->GetFName();
        const FString Category = Property->GetMetaData(TEXT("Category"));

        // 중첩 설정도 소유 위젯의 역할을 따른다. 선택된 모든 위젯에서 쓰는 값만 표시한다.
        bool bUsedByOwners = true;
        for (UObject* Owner : Owners)
        {
            const UTerTargetInfoWidget* Widget = Cast<UTerTargetInfoWidget>(Owner);
            if (!Widget) continue;
            const bool bArmor = Widget->InfoKind == ETerTargetInfoKind::Armor;
            if ((PropertyName == TEXT("ArmorInterval") && !bArmor)
                || (PropertyName == TEXT("ScanInfoFadeCurve") && bArmor)
                || (Category.StartsWith(TEXT("Presentation|Scale"))
                    && Widget->MarkerAnimation != ETerTargetMarkerAnimation::Scale))
            {
                bUsedByOwners = false;
                break;
            }
        }
        if (!bUsedByOwners) continue;

        // 기본 구조체 행은 Category를 무시하므로 경로별 그룹을 직접 생성한다.
        TArray<FString> Path;
        Category.ParseIntoArray(Path, TEXT("|"));
        IDetailGroup* Group = nullptr;
        FString Key;
        for (int32 Part = 1; Part < Path.Num(); ++Part)
        {
            Key += TEXT("|") + Path[Part];
            IDetailGroup** Existing = Groups.Find(Key);
            if (Existing)
            {
                Group = *Existing;
                continue;
            }
            IDetailGroup& NewGroup = Group
                ? Group->AddGroup(FName(*Key), FText::FromString(Path[Part]))
                : Children.AddGroup(FName(*Key), FText::FromString(Path[Part]));
            Groups.Add(Key, &NewGroup);
            Group = &NewGroup;
        }
        if (Group) Group->AddPropertyRow(Child.ToSharedRef());
        else Children.AddProperty(Child.ToSharedRef());
    }
}
