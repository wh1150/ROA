#include "UI/FrontEnd/TerInventoryModuleSocketListWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/ListView.h"
#include "Components/PanelWidget.h"
#include "Components/SizeBox.h"

UListView* UTerInventoryModuleSocketListWidget::GetListView() const
{
    return SocketList;
}

void UTerInventoryModuleSocketListWidget::NativePreConstruct()
{
    TerInventoryModulePlacement::ApplySize(ListBounds, ListSize);
    Super::NativePreConstruct();
}

TArray<FString> UTerInventoryModuleSocketListWidget::GetLayoutWidgetNames() const
{
    return TerInventoryModulePlacement::GetOwnerWidgetNames(*this);
}

namespace TerInventoryModulePlacement
{
    bool PlaceToTarget(UWidget& Widget, const UWidget* Target, float Progress)
    {
        const UWidget* Parent = Widget.GetParent();
        const FGeometry& Self = Widget.GetCachedGeometry();
        if (!Parent || Self.GetLocalSize().IsNearlyZero())
        {
            return false;
        }
        FWidgetTransform Transform = Widget.GetRenderTransform();
        Transform.Translation = FVector2D::ZeroVector;
        Transform.Scale = FVector2D::UnitVector;
        if (Target && Progress > 0.0f)
        {
            const FGeometry& TargetGeometry = Target->GetCachedGeometry();
            if (TargetGeometry.GetLocalSize().IsNearlyZero())
            {
                return false;
            }
            // --- 부모 로컬 공간에서 자기 레이아웃 박스(렌더 변환 제외)와 대상의 표시 박스를 비교한다.
            const FGeometry& ParentGeometry = Parent->GetCachedGeometry();
            const FSlateLayoutTransform SelfToParent = Concatenate(Self.GetAccumulatedLayoutTransform(),
                Inverse(ParentGeometry.GetAccumulatedLayoutTransform()));
            const FVector2D SelfMin(TransformPoint(SelfToParent, FVector2f::ZeroVector));
            const FVector2D SelfSize = Self.GetLocalSize() * SelfToParent.GetScale();
            const FVector2D TargetMin = ParentGeometry.AbsoluteToLocal(TargetGeometry.LocalToAbsolute(FVector2D::ZeroVector));
            const FVector2D TargetSize = ParentGeometry.AbsoluteToLocal(
                TargetGeometry.LocalToAbsolute(TargetGeometry.GetLocalSize())) - TargetMin;
            const FVector2D TargetScale(SelfSize.X > UE_SMALL_NUMBER ? TargetSize.X / SelfSize.X : 1.0,
                SelfSize.Y > UE_SMALL_NUMBER ? TargetSize.Y / SelfSize.Y : 1.0);
            Transform.Scale = FMath::Lerp(FVector2D::UnitVector, TargetScale, Progress);
            // --- 피벗 기준 배율로 생기는 좌상단 이동을 상쇄해 좌상단이 대상 좌상단으로 보간되게 한다.
            const FVector2D Pivot = Widget.GetRenderTransformPivot() * SelfSize;
            const FVector2D ScaledMin = SelfMin + Pivot - Pivot * Transform.Scale;
            Transform.Translation = (FMath::Lerp(SelfMin, TargetMin, Progress) - ScaledMin) / SelfToParent.GetScale();
        }
        if (Widget.GetRenderTransform() != Transform)
        {
            Widget.SetRenderTransform(Transform);
        }
        return true;
    }

    void ApplySize(USizeBox* Box, const FVector2D& Size)
    {
        if (!Box)
        {
            return;
        }
        if (Size.X > 0.0) { Box->SetWidthOverride(Size.X); } else { Box->ClearWidthOverride(); }
        if (Size.Y > 0.0) { Box->SetHeightOverride(Size.Y); } else { Box->ClearHeightOverride(); }
    }

    TArray<FString> GetOwnerWidgetNames(const UWidget& Widget)
    {
        TArray<FString> Names;
        if (const UWidgetTree* Tree = Widget.GetTypedOuter<UWidgetTree>())
        {
            Tree->ForEachWidget([&Widget, &Names](UWidget* Candidate)
            {
                if (Candidate != &Widget)
                {
                    Names.Add(Candidate->GetName());
                }
            });
        }
        Names.Sort();
        Names.Insert(FName(NAME_None).ToString(), 0);
        return Names;
    }
}
