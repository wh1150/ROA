#include "UI/TargetInfo/TerTargetInfoWidget.h"

#include "UI/TargetInfo/TerTargetInfoComponent.h"

void UTerTargetInfoWidget::SetLockOnTarget(UTerTargetInfoComponent* NewTarget)
{
    if (!IsValid(NewTarget))
    {
        NewTarget = nullptr;
    }
    if (UTerTargetInfoComponent* PreviousTarget = GetLockOnTarget())
    {
        PreviousTarget->OnInfoChanged.RemoveDynamic(this, &ThisClass::HandleInfoChanged);
    }
    LockOnTarget = NewTarget;
    if (NewTarget)
    {
        NewTarget->OnInfoChanged.AddUniqueDynamic(this, &ThisClass::HandleInfoChanged);
    }
    HandleInfoChanged();
}

void UTerTargetInfoWidget::ClearLockOnTarget()
{
    SetLockOnTarget(nullptr);
}

UTerTargetInfoComponent* UTerTargetInfoWidget::GetLockOnTarget() const
{
    return LockOnTarget.Get();
}

void UTerTargetInfoWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (UTerTargetInfoComponent* Target = GetLockOnTarget())
    {
        Target->OnInfoChanged.AddUniqueDynamic(this, &ThisClass::HandleInfoChanged);
    }
    HandleInfoChanged();
}

void UTerTargetInfoWidget::NativeDestruct()
{
    if (UTerTargetInfoComponent* Target = GetLockOnTarget())
    {
        Target->OnInfoChanged.RemoveDynamic(this, &ThisClass::HandleInfoChanged);
    }
    Super::NativeDestruct();
}

void UTerTargetInfoWidget::HandleInfoChanged()
{
    OnTargetInfoChanged(GetLockOnTarget());
}
