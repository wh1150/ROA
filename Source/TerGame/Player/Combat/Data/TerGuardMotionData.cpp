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
	if (!PerfectGuardMontage)
	{
		Context.AddWarning(LOCTEXT("MissingPerfectGuardMontage", "PerfectGuardMontage is unset; a Perfect Guard plays no success animation."));
	}
	if (!GuardHitMontage)
	{
		Context.AddWarning(LOCTEXT("MissingGuardHitMontage", "GuardHitMontage is unset; a guarded hit causes no guard stun."));
	}
	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
