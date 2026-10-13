#include "Boss/Ability/TerBossRearSweepAbility.h"

#include "Animation/AnimMontage.h"

UAnimMontage* UBossRearSweepAbility::SelectAttackMontage(float TargetAngle) const
{
	return RightTargetMontage && TargetAngle > 0.0f ? RightTargetMontage.Get() : Super::SelectAttackMontage(TargetAngle);
}
