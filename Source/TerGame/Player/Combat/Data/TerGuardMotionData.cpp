#include "TerGuardMotionData.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "TerGuardMotionData"

#if WITH_EDITOR
EDataValidationResult UTerGuardMotionData::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	if (!StartMontage)
	{
		Context.AddError(LOCTEXT("MissingStartMontage", "StartMontage is required to start guarding."));
		Result = EDataValidationResult::Invalid;
	}
	if (!EndMontage)
	{
		Context.AddError(LOCTEXT("MissingEndMontage", "EndMontage is required to release guard."));
		Result = EDataValidationResult::Invalid;
	}
	if (PerfectGuardMontages.IsEmpty())
	{
		Context.AddWarning(LOCTEXT("MissingPerfectGuardMontages", "PerfectGuardMontages is empty; a Perfect Guard plays no success animation."));
	}
	for (const UAnimMontage* Montage : PerfectGuardMontages)
	{
		if (!Montage)
		{
			Context.AddError(LOCTEXT("EmptyPerfectGuardMontage", "PerfectGuardMontages contains an unset montage."));
			Result = EDataValidationResult::Invalid;
			break;
		}
	}
	if (GuardHitMontages.IsEmpty())
	{
		Context.AddWarning(LOCTEXT("MissingGuardHitMontages", "GuardHitMontages is empty; a guarded hit causes no guard stun."));
	}
	for (const UAnimMontage* Montage : GuardHitMontages)
	{
		if (!Montage)
		{
			Context.AddError(LOCTEXT("EmptyGuardHitMontage", "GuardHitMontages contains an unset montage."));
			Result = EDataValidationResult::Invalid;
			break;
		}
	}
	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
